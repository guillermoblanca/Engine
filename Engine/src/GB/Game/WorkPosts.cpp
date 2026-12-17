// T424: the post the player gives a person of its clan (see WorkPosts.h).
#include "GB/Game/WorkPosts.h"
#include "GB/Game/ColonyObey.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/WorkCategories.h"
#include "GB/Game/WorkPriorities.h"
#include "GB/Gameplay/Resources.h"
#include <algorithm>
#include <cctype>
#include <nlohmann/json.hpp>

namespace GB
{
	using Json = nlohmann::json;

	WorkPosts::Reply WorkPosts::Set(const TribeContext& ctx, const std::string& member, const std::string& post)
	{
		const TribeMember* m = ctx.Do.FindMember(member);
		if (!m || m->Dead) return { false, "there is nobody called " + member + " in the clan" };
		if (m->Player) return { false, member + " is a player's character: the player decides what it does" };
		if (post == "none" || post == "off")
		{
			if (!m_Posts.erase(member)) return { true, member + " has no post" };
			return { true, member + " has no post now: it does what its table says" };
		}
		const WorkPostDef* def = ctx.Config.Work.Categories.Post(post);
		if (!def) return { false, "there is no post called " + post + " (" + Known(ctx) + ", or none)" };
		m_Posts[member] = def->Id;
		std::string jobs;
		for (const std::string& j : def->Jobs) jobs += (jobs.empty() ? "" : ", ") + j;
		std::string name = def->Name;
		for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		return { true, member + " is the clan's " + name + " now: " + jobs + " first, till you take it away" };
	}

	std::string WorkPosts::Of(const std::string& member) const
	{
		const auto it = m_Posts.find(member);
		return it == m_Posts.end() ? std::string() : it->second;
	}

	const WorkPostDef* WorkPosts::DefOf(const TribeContext& ctx, const std::string& member) const
	{
		const auto it = m_Posts.find(member);
		return it == m_Posts.end() ? nullptr : ctx.Config.Work.Categories.Post(it->second);
	}

	bool WorkPosts::Covers(const TribeContext& ctx, const std::string& member, const std::string& job) const
	{
		if (job.empty()) return false;
		const WorkPostDef* def = DefOf(ctx, member);
		return def && ctx.Config.Work.Categories.Covers(*def, job);
	}

	namespace
	{
		constexpr float kOptionWeight = 1.0f;   // the gather a post offers its holder (as the tribe's own gather of a wanted item; the rank does the rest)
	}

	void WorkPosts::Options(TribeContext& ctx, TribeMember& m, std::vector<UtilityOption>& options)
	{
		const WorkPriorities& table = ctx.Colony.WorkTable;
		if (!table.Posted(m) || !m.Body || !ctx.World.Items || !ctx.World.Gameplay) return;
		const WorkPostDef* def = table.Posts().DefOf(ctx, m.Name);
		if (!def) return;
		// the things a node gives that its post covers, with room in the store and in its bag
		std::vector<std::string> items;
		for (const auto& [kind, node] : ctx.Defs)
		{
			if (node.Item.empty() || std::find(items.begin(), items.end(), node.Item) != items.end()) continue;
			if (!ctx.Config.Work.Categories.Covers(*def, WorkPriorities::JobOf(ctx, &m, "gather", kind))) continue;
			if (ctx.Store.Count(node.Item) >= ctx.Do.StoreCap(node.Item)) continue;   // the store is full of it: no work of it now
			Inventory probe = m.Body->Bag();
			if (probe.Add(*ctx.World.Items, node.Item, std::max(1, node.PerGather)) <= 0) continue;   // its bag is full: the store first (the tribe's deposit)
			items.push_back(node.Item);
		}
		if (items.empty()) return;
		std::sort(items.begin(), items.end());
		const ColonyObey::Spot s = ColonyObey::Nearest(ctx, &m, items, ctx.Do.Where(m), true);   // (not the one it failed to reach: the next)
		const auto node = ctx.Defs.find(s.Kind);
		if (s.Node.empty() || node == ctx.Defs.end()) return;   // none at hand: its table says what it does
		const std::string why = "the clan's " + def->Id;
		UtilityOption o;
		if (ColonyObey::GearOption(ctx, m, node->second.RequiresTag, kOptionWeight, s.Kind, o)) { o.Note += " (" + why + ")"; options.push_back(o); return; }
		if (!m.Mind.Memory.Find(s.Node))
			if (const AbilitySystemComponent* a = ctx.World.Gameplay->Find(s.Node)) m.Mind.Memory.Observe({ s.Node, s.Kind, s.Pos, ResourceSystem::Amount(*a), ctx.Time, false });
		o = UtilityOption();
		o.Kind = "gather";
		o.Target = s.Node;
		o.Where = s.Pos;
		const float reach = Falloff(s.Distance, 120.0f);
		const float agenda = ctx.Do.AgendaFactor(m.Role, "gather", ctx.Do.Hour(), ctx.Do.CurrentSeason());
		o.Score = kOptionWeight * reach * agenda;
		o.Factors.push_back({ "your post", kOptionWeight });
		o.Factors.push_back({ "distance", reach });
		if (agenda != 1.0f) o.Factors.push_back({ "agenda", agenda });
		o.Note = s.Node + ": " + why;
		options.push_back(o);
	}

	std::string WorkPosts::List(const TribeContext& ctx) const
	{
		if (Empty()) return "nobody has a post";
		std::string s;
		for (const TribeMember& m : ctx.Members)   // (in the clan's order, the living only)
		{
			if (m.Dead || m.Player) continue;
			const std::string post = Of(m.Name);
			s += (s.empty() ? "" : ", ") + m.Name + " " + (post.empty() ? std::string("none") : post);
		}
		return s;
	}

	std::string WorkPosts::Known(const TribeContext& ctx)
	{
		std::string s;
		for (const WorkPostDef& p : ctx.Config.Work.Categories.Posts) s += (s.empty() ? "" : ", ") + p.Id;
		return s.empty() ? std::string("the data has no posts") : s;
	}

	std::string WorkPosts::ToJson() const
	{
		return Json{ { "version", 1 }, { "posts", m_Posts } }.dump();
	}

	bool WorkPosts::FromJson(const std::string& json)
	{
		const Json j = Json::parse(json, nullptr, false);
		if (j.is_discarded() || !j.is_object() || j.value("version", 0) != 1 || !j.contains("posts") || !j["posts"].is_object()) return false;
		std::map<std::string, std::string> posts;
		for (const auto& [member, post] : j["posts"].items())
		{
			if (member.empty() || !post.is_string() || post.get<std::string>().empty()) return false;
			posts[member] = post.get<std::string>();
		}
		m_Posts = std::move(posts);
		return true;
	}
}
