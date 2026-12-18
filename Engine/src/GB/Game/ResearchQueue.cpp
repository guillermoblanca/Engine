// T324: the player's research queue (see ResearchQueue.h).
#include "GB/Game/ResearchQueue.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/UseLearning.h"
#include "GB/Gameplay/Techs.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <nlohmann/json.hpp>

namespace GB
{
	using Json = nlohmann::json;

	namespace
	{
		std::string Percent(float p) { return std::to_string(static_cast<int>(std::floor(std::clamp(p, 0.0f, 1.0f) * 100.0f + 0.5f))) + "%"; }
	}

	std::string ResearchQueue::Name(const TribeContext& ctx, const std::string& tech)
	{
		return ctx.Knowledge.Name(tech);
	}

	bool ResearchQueue::Researchable(const TribeContext& ctx, const std::string& tech)
	{
		const ClanKnowledge& k = ctx.Knowledge;
		const TechTree* tree = k.Techs();
		const TechDef* t = tree ? tree->Find(tech) : nullptr;
		if (!t || k.Clan().count(tech) || t->Discovery.Experiment <= 0.0f || !k.Physical(tech) || !k.TierOpen(tech)) return false;   // (T323: its step open)
		return std::all_of(t->Requires.begin(), t->Requires.end(), [&](const std::string& r) { return k.Clan().count(r) != 0; });
	}
	bool ResearchQueue::Researchable(const Tribe& tribe, const std::string& tech) { return Researchable(tribe.Context(), tech); }

	std::string ResearchQueue::Current(const TribeContext& ctx) const
	{
		for (const std::string& tech : m_Queue) if (Researchable(ctx, tech)) return tech;
		return {};
	}
	std::string ResearchQueue::Current(const Tribe& tribe) const { return Current(tribe.Context()); }

	std::vector<std::string> ResearchQueue::Open(const TribeContext& ctx, const std::vector<std::string>& except)
	{
		std::vector<std::string> out;
		const TechTree* tree = ctx.Knowledge.Techs();
		if (!tree) return out;
		for (const auto& [id, t] : tree->Techs)
			if (Researchable(ctx, id) && std::find(except.begin(), except.end(), id) == except.end()) out.push_back(id);
		return out;
	}
	std::vector<std::string> ResearchQueue::Open(const Tribe& tribe, const std::vector<std::string>& except) { return Open(tribe.Context(), except); }

	int ResearchQueue::Hidden(const TribeContext& ctx, const std::function<bool(const std::string&)>& shown)
	{
		const ClanKnowledge& k = ctx.Knowledge;
		const TechTree* tree = k.Techs();
		if (!tree) return 0;
		int n = 0;
		for (const auto& [id, t] : tree->Techs)
			if (!k.Clan().count(id) && !Researchable(ctx, id) && (!shown || shown(id))) ++n;
		return n;
	}
	int ResearchQueue::Hidden(const Tribe& tribe, const std::function<bool(const std::string&)>& shown) { return Hidden(tribe.Context(), shown); }

	std::string ResearchQueue::Status(const TribeContext& ctx, const std::string& tech, bool current)
	{
		const ClanKnowledge& k = ctx.Knowledge;
		const TechDef* t = k.Techs() ? k.Techs()->Find(tech) : nullptr;
		if (!t) return "not in the tree";
		if (k.Clan().count(tech)) return "known";
		for (const std::string& r : t->Requires)
			if (!k.Clan().count(r)) return "waits for " + r;
		if (t->Discovery.Experiment <= 0.0f) return "cannot be found by trying";
		if (!k.Physical(tech)) return "the world does not let it";
		if (!k.TierOpen(tech)) return "needs tier " + std::to_string(k.TierOf(tech));   // T323 (GB/Game/TechTiers.h)
		return current ? "researching" : "next";
	}

	ResearchQueue::Reply ResearchQueue::Add(TribeContext& ctx, const std::string& tech)
	{
		const TechTree* tree = ctx.Knowledge.Techs();
		if (!tree) return { false, "this world has no technologies" };
		if (!tree->Find(tech)) return { false, "no technology '" + tech + "'" };
		if (ctx.Knowledge.Clan().count(tech)) return { false, "the clan already knows " + tech };
		if (std::find(m_Queue.begin(), m_Queue.end(), tech) != m_Queue.end()) return { false, tech + " is already in the research queue" };
		if (m_Queue.size() >= kMost) return { false, "the research queue is full (" + std::to_string(kMost) + ")" };
		if (m_Queue.empty()) m_Since = ctx.Time;   // T432: the clock of Quiet starts with the first entry
		m_Queue.push_back(tech);
		ctx.ColonyDo->UpdateGoals();
		std::string text = "research queue: " + tech + " added (" + std::to_string(m_Queue.size()) + " in the queue)";
		if (const std::string s = Status(ctx, tech, Current(ctx) == tech); s != "researching" && s != "next") text += "; " + s;
		return { true, text };
	}
	ResearchQueue::Reply ResearchQueue::Add(Tribe& tribe, const std::string& tech) { TribeContext ctx = tribe.Context(); return Add(ctx, tech); }

	ResearchQueue::Reply ResearchQueue::Remove(TribeContext& ctx, const std::string& tech)
	{
		const auto it = std::find(m_Queue.begin(), m_Queue.end(), tech);
		if (it == m_Queue.end()) return { false, tech + " is not in the research queue" };
		m_Queue.erase(it);
		ctx.ColonyDo->UpdateGoals();
		return { true, "research queue: " + tech + " removed" };
	}
	ResearchQueue::Reply ResearchQueue::Remove(Tribe& tribe, const std::string& tech) { TribeContext ctx = tribe.Context(); return Remove(ctx, tech); }

	ResearchQueue::Reply ResearchQueue::Clear(TribeContext& ctx)
	{
		const bool had = !m_Queue.empty();
		m_Queue.clear();
		ctx.ColonyDo->UpdateGoals();
		// T377: the player's clan of the colony learns only what is queued (Allows): with nothing queued nobody researches
		if (m_Player) return { true, had ? "research queue cleared: nobody researches; choose what to research in the tree" : "the research queue is empty" };
		return { true, had ? "research queue cleared: the clan chooses what to seek" : "the research queue is empty" };
	}
	ResearchQueue::Reply ResearchQueue::Clear(Tribe& tribe) { TribeContext ctx = tribe.Context(); return Clear(ctx); }

	ResearchQueue::Reply ResearchQueue::Top(TribeContext& ctx, const std::string& tech)
	{
		const auto it = std::find(m_Queue.begin(), m_Queue.end(), tech);
		if (it == m_Queue.end())
		{
			Reply r = Add(ctx, tech);
			if (!r.Ok) return r;
			std::rotate(m_Queue.begin(), m_Queue.end() - 1, m_Queue.end());
			ctx.ColonyDo->UpdateGoals();
			return { true, "research queue: " + tech + " added first" };
		}
		std::rotate(m_Queue.begin(), it, it + 1);
		ctx.ColonyDo->UpdateGoals();
		return { true, "research queue: " + tech + " first" };
	}
	ResearchQueue::Reply ResearchQueue::Top(Tribe& tribe, const std::string& tech) { TribeContext ctx = tribe.Context(); return Top(ctx, tech); }

	ResearchQueue::Reply ResearchQueue::Move(TribeContext& ctx, const std::string& tech, int place)
	{
		const auto it = std::find(m_Queue.begin(), m_Queue.end(), tech);
		if (it == m_Queue.end()) return { false, tech + " is not in the research queue" };
		const int to = std::clamp(place, 1, static_cast<int>(m_Queue.size())) - 1;
		const int from = static_cast<int>(it - m_Queue.begin());
		if (from < to) std::rotate(m_Queue.begin() + from, m_Queue.begin() + from + 1, m_Queue.begin() + to + 1);
		else if (from > to) std::rotate(m_Queue.begin() + to, m_Queue.begin() + from, m_Queue.begin() + from + 1);
		ctx.ColonyDo->UpdateGoals();
		return { true, "research queue: " + tech + " moved to " + std::to_string(to + 1) };
	}
	ResearchQueue::Reply ResearchQueue::Move(Tribe& tribe, const std::string& tech, int place) { TribeContext ctx = tribe.Context(); return Move(ctx, tech, place); }

	std::string ResearchQueue::List(const TribeContext& ctx, const std::function<bool(const std::string&)>& shown) const
	{
		std::string text;
		if (m_Queue.empty()) text = m_Player ? "research queue empty: nobody researches; choose what to research in the tree"   // (T377: Allows)
			: "research queue empty: the clan chooses what to seek";
		else
		{
			std::map<std::string, float> progress;
			for (const ClanKnowledge::ResearchLine& l : ctx.Knowledge.Research()) progress[l.Tech] = l.Progress;
			const std::string current = Current(ctx);
			text = "research queue:";
			for (size_t i = 0; i < m_Queue.size(); ++i)
			{
				const std::string& tech = m_Queue[i];
				const auto p = progress.find(tech);
				text += (i == 0 ? " " : "; ") + std::to_string(i + 1) + ". " + tech + " " + Percent(p == progress.end() ? 0.0f : p->second) + " "
					+ Status(ctx, tech, tech == current);
			}
		}
		const std::vector<std::string> open = Open(ctx, m_Queue);
		text += " | can research:";
		if (open.empty()) text += " nothing now";
		for (size_t i = 0; i < open.size(); ++i) text += (i == 0 ? " " : ", ") + open[i];
		if (const int hidden = Hidden(ctx, shown); hidden > 0) text += "; ? " + std::to_string(hidden) + " more";
		return text;
	}
	std::string ResearchQueue::List(const Tribe& tribe, const std::function<bool(const std::string&)>& shown) const { return List(tribe.Context(), shown); }

	void ResearchQueue::SetPlayer(TribeContext& ctx, bool on)
	{
		if (m_Player == on) return;
		m_Player = on;
		ctx.ColonyDo->UpdateGoals();   // (the goals it may pursue change: ClanKnowledge::SetGoals drops what it may not learn)
	}
	void ResearchQueue::SetPlayer(Tribe& tribe, bool on) { TribeContext ctx = tribe.Context(); SetPlayer(ctx, on); }

	bool ResearchQueue::Allows(const TribeContext& ctx, const std::string& tech) const
	{
		if (!m_Player) return true;
		if (std::find(m_Queue.begin(), m_Queue.end(), tech) == m_Queue.end()) return false;
		const ClanKnowledge& k = ctx.Knowledge;
		const TechDef* t = k.Techs() ? k.Techs()->Find(tech) : nullptr;
		return t && std::all_of(t->Requires.begin(), t->Requires.end(), [&](const std::string& r) { return k.Clan().count(r) != 0; });   // ("waits for" first)
	}
	bool ResearchQueue::Allows(const Tribe& tribe, const std::string& tech) const { return Allows(tribe.Context(), tech); }

	std::string ResearchQueue::ForNode(const TribeContext& ctx, const std::string& kind)
	{
		const ClanKnowledge& k = ctx.Knowledge;
		const TechTree* tree = k.Techs();
		const auto def = ctx.Defs.find(kind);
		if (!tree || def == ctx.Defs.end()) return {};
		const std::string& item = def->second.Item;
		std::vector<std::string> ways = tree->ForNode(kind);   // what lets the clan gather it
		if (!item.empty())
		{
			if (const auto leads = tree->Rules.Use.Materials.find(item); leads != tree->Rules.Use.Materials.end())
			{
				std::vector<std::pair<float, std::string>> by;   // the strongest first, by id among equals
				for (const auto& [tech, rate] : leads->second) if (rate > 0.0f) by.emplace_back(-rate, tech);
				std::sort(by.begin(), by.end());
				for (const auto& entry : by) ways.push_back(entry.second);
			}
			if (ctx.World.Recipes)   // then what makes something of it
				for (const auto& [id, t] : tree->Techs)
					for (const std::string& rid : t.Recipes)
						if (const Recipe* r = ctx.World.Recipes->Find(rid); r && r->Inputs.count(item)) { ways.push_back(id); break; }
		}
		const std::vector<std::string>& queue = ctx.Colony.Research.All();
		for (const std::string& tech : ways)
			if (!k.Clan().count(tech) && (Researchable(ctx, tech) || std::find(queue.begin(), queue.end(), tech) != queue.end())) return tech;
		return {};
	}
	std::string ResearchQueue::ForNode(const Tribe& tribe, const std::string& kind) { return ForNode(tribe.Context(), kind); }

	void ResearchQueue::Lead(TribeContext& ctx, std::vector<std::string>& goals)
	{
		if (m_Queue.empty()) return;
		const ClanKnowledge& k = ctx.Knowledge;
		const TechTree* tree = k.Techs();
		if (!tree) return;
		for (auto it = m_Queue.begin(); it != m_Queue.end();)
		{
			if (!tree->Find(*it)) { it = m_Queue.erase(it); continue; }
			if (k.Clan().count(*it))
			{
				ctx.ColonyDo->NoteClan("has learnt " + Name(ctx, *it) + ", from the research queue");
				it = m_Queue.erase(it);
				continue;
			}
			++it;
		}
		for (const std::string& tech : m_Queue)
			if (Researchable(ctx, tech) && std::find(goals.begin(), goals.end(), tech) == goals.end()) goals.push_back(tech);
	}

	bool ResearchQueue::Want(const TribeContext& ctx, const std::string& tech, bool trade, float& want, float& room) const
	{
		if (!m_Player || std::find(m_Queue.begin(), m_Queue.end(), tech) == m_Queue.end()) return false;
		// (the technology offered is the first of the queue this member can try now: ClanKnowledge::NextExperiment goes through the goals, the
		// queue's entries first and in order, and skips those whose materials it lacks)
		want = trade ? std::max(want, kWant) : kWant;   // (the need of its trade's tool, worth more, stays)
		if (UseLearning::Fed(ctx)) room = std::max(room, kRoomFloor);   // (with food short, survival first as before)
		return true;
	}

	double ResearchQueue::Quiet(const TribeContext& ctx) const
	{
		if (!m_Player || m_Queue.empty() || Current(ctx).empty()) return 0.0;
		double last = m_Since;
		for (const TribeMember& m : ctx.Members)
			if (!m.Dead)
				if (const AgentKnowledge* a = ctx.Knowledge.Of(m.Name)) last = std::max(last, a->NextTry);
		return std::max(0.0, ctx.Time - last);
	}

	std::string ResearchQueue::ToJson() const
	{
		Json j{ { "version", 1 }, { "queue", m_Queue } };
		if (!m_Queue.empty()) j["since"] = m_Since;   // T432
		if (!m_Posts.empty())   // T412 (absent in older saves: nobody posted)
		{
			Json posts = Json::array();
			for (const auto& [member, post] : m_Posts) posts.push_back(Json{ { "member", member }, { "building", post.Building }, { "seat", post.Seat } });
			j["posts"] = posts;
		}
		return j.dump();
	}

	bool ResearchQueue::FromJson(const std::string& json)
	{
		const Json j = Json::parse(json, nullptr, false);
		if (j.is_discarded() || !j.is_object() || j.value("version", 0) != 1 || !j.contains("queue") || !j["queue"].is_array() || j["queue"].size() > kMost) return false;
		std::vector<std::string> queue;
		for (const Json& t : j["queue"])
		{
			if (!t.is_string() || t.get<std::string>().empty()) return false;
			if (std::find(queue.begin(), queue.end(), t.get<std::string>()) != queue.end()) return false;
			queue.push_back(t.get<std::string>());
		}
		std::map<std::string, Post> posts;
		if (const auto p = j.find("posts"); p != j.end())
		{
			if (!p->is_array()) return false;
			for (const Json& o : *p)
			{
				if (!o.is_object() || !o.contains("member") || !o["member"].is_string() || !o.contains("building") || !o["building"].is_string()
					|| !o.contains("seat") || !o["seat"].is_number_integer()) return false;
				const std::string member = o["member"].get<std::string>();
				Post post{ o["building"].get<std::string>(), o["seat"].get<int>() };
				if (member.empty() || post.Building.empty() || post.Seat < 0 || posts.count(member)) return false;
				posts[member] = std::move(post);
			}
		}
		double since = 0.0;
		if (const auto at = j.find("since"); at != j.end())   // T432 (absent in older saves: from the start of the clock)
		{
			if (!at->is_number()) return false;
			since = at->get<double>();
		}
		m_Queue = std::move(queue);
		m_Posts = std::move(posts);
		m_Since = since;
		return true;
	}
}
