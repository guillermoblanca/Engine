// T424: the post the player gives a person of its clan (see WorkPosts.h).
#include "GB/Game/WorkPosts.h"
#include "GB/Game/ColonyObey.h"
#include "GB/Game/PostDuty.h"
#include "GB/Game/ResearchQueue.h"
#include "GB/Game/ResearchSeats.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/WorkCategories.h"
#include "GB/Game/WorkPriorities.h"
#include "GB/Gameplay/Resources.h"
#include <algorithm>
#include <cctype>
#include <cmath>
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
		std::string text = member + " is the clan's " + name + " now: " + jobs + " first, till you take it away";
		if (ctx.Config.Work.Categories.Covers(*def, "research"))   // T431: an assigned research seat (T412) goes first; the queue, if empty, is said
		{
			if (const std::string seat = ResearchSeats::PostOf(ctx, member); !seat.empty()) text += "; its seat at " + seat + " goes first";
			if (ctx.Colony.Research.All().empty()) text += "; the research queue is empty";
		}
		return { true, text };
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

	namespace
	{
		// The things a node gives that a post covers (`all`), and of them those with room in the store and in its bag (`open`); `why`: why
		// none is open ("" when one is, or the post covers none)
		void PostItems(const TribeContext& ctx, const TribeMember& m, const WorkPostDef& def, std::vector<std::string>& all, std::vector<std::string>& open, std::string& why)
		{
			std::string full, load;
			for (const auto& [kind, node] : ctx.Defs)
			{
				if (node.Item.empty() || std::find(all.begin(), all.end(), node.Item) != all.end()) continue;
				if (!ctx.Config.Work.Categories.Covers(def, WorkPriorities::JobOf(ctx, &m, "gather", kind))) continue;
				all.push_back(node.Item);
				if (ctx.Store.Count(node.Item) >= ctx.Do.StoreCap(node.Item)) { if (full.empty()) full = node.Item; continue; }   // the store is full of it: no work of it now
				Inventory probe = m.Body->Bag();
				if (probe.Add(*ctx.World.Items, node.Item, std::max(1, node.PerGather)) <= 0) { if (load.empty()) load = node.Item; continue; }   // its bag is full: the store first (the tribe's deposit)
				open.push_back(node.Item);
			}
			std::sort(all.begin(), all.end());
			std::sort(open.begin(), open.end());
			if (!open.empty() || all.empty()) return;
			why = !load.empty() ? std::string("carries a full load to the store") : "the store is full of " + full;
		}

		long long DayOf(const TribeContext& ctx)   // the day of the clock (it turns at midnight)
		{
			const double day = std::max(1.0, static_cast<double>(ctx.Config.Needs.DaySeconds));
			return static_cast<long long>(std::floor((ctx.Do.WorldSeconds() + static_cast<double>(ctx.Config.Needs.StartHour) / 24.0 * day) / day));
		}
	}

	std::string WorkPosts::NoWork(const TribeContext& ctx, const TribeMember& m, std::vector<std::string>* items)
	{
		const WorkPostDef* def = ctx.Colony.WorkTable.Posts().DefOf(ctx, m.Name);
		if (!def || !m.Body || !ctx.World.Items) return {};
		std::vector<std::string> all, open;
		std::string why;
		PostItems(ctx, m, *def, all, open, why);
		if (items) *items = all;
		if (!why.empty() || open.empty()) return why;
		if (!ColonyObey::Nearest(ctx, &m, open, ctx.Do.Where(m), true).Node.empty()) return {};
		return "nobody knows where there is " + open.front();
	}

	void WorkPosts::Gathered(const TribeContext& ctx, const TribeMember& m, const std::string& item, int n)
	{
		if (n <= 0 || item.empty() || Of(m.Name).empty()) return;
		const long long today = DayOf(ctx);
		if (today != m_Day) { m_Today.clear(); m_Day = today; }
		m_Today[m.Name][item] += n;
	}

	int WorkPosts::Today(const TribeContext& ctx, const std::string& member, const std::string& item) const
	{
		if (DayOf(ctx) != m_Day) return 0;
		const auto who = m_Today.find(member);
		if (who == m_Today.end()) return 0;
		const auto it = who->second.find(item);
		return it == who->second.end() ? 0 : it->second;
	}

	void WorkPosts::Options(TribeContext& ctx, TribeMember& m, std::vector<UtilityOption>& options)
	{
		const WorkPriorities& table = ctx.Colony.WorkTable;
		if (!PostDuty::OnDuty(ctx, m) || !m.Body || !ctx.World.Items || !ctx.World.Gameplay) return;   // (T431: on its hours; the evening is its own)
		const WorkPostDef* def = table.Posts().DefOf(ctx, m.Name);
		if (!def) return;
		PostDuty::Options(ctx, m, options);   // T431: the farmer's care of the fields
		// the things a node gives that its post covers, with room in the store and in its bag
		std::vector<std::string> all, items;
		std::string why;
		PostItems(ctx, m, *def, all, items, why);
		if (items.empty()) return;
		const ColonyObey::Spot s = ColonyObey::Nearest(ctx, &m, items, ctx.Do.Where(m), true);   // (not the one it failed to reach: the next)
		const auto node = ctx.Defs.find(s.Kind);
		if (s.Node.empty() || node == ctx.Defs.end()) return;   // none at hand: its table says what it does
		UtilityOption o;
		if (ColonyObey::GearOption(ctx, m, node->second.RequiresTag, kOptionWeight, s.Kind, o)) { options.push_back(o); return; }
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
		o.Note = s.Node + ": its post";   // (es.json phrases: "<node>: its post")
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
		Json j{ { "version", 1 }, { "posts", m_Posts } };
		if (!m_Today.empty()) j["today"] = Json{ { "day", m_Day }, { "got", m_Today } };   // T431
		return j.dump();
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
		std::map<std::string, std::map<std::string, int>> today;   // T431 (a save of before has none)
		long long day = -1;
		if (const auto t = j.find("today"); t != j.end())
		{
			if (!t->is_object() || !t->contains("day") || !(*t)["day"].is_number_integer() || !t->contains("got") || !(*t)["got"].is_object()) return false;
			day = (*t)["day"].get<long long>();
			for (const auto& [member, got] : (*t)["got"].items())
			{
				if (!got.is_object()) return false;
				for (const auto& [item, n] : got.items()) { if (!n.is_number_integer()) return false; today[member][item] = n.get<int>(); }
			}
		}
		m_Posts = std::move(posts);
		m_Today = std::move(today);
		m_Day = day;
		return true;
	}
}
