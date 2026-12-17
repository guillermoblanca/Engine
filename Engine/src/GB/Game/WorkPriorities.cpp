// T306: the table of work priorities of each person of the player's clan (see WorkPriorities.h).
#include "GB/Game/WorkPriorities.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/ColonyDesignations.h"
#include "GB/Game/PostDuty.h"
#include "GB/Game/ResearchQueue.h"
#include "GB/Game/ResearchSeats.h"
#include "GB/Game/Workshops.h"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace GB
{
	using Json = nlohmann::json;

	namespace
	{
		constexpr int kRankStep = 16;   // rank = category x this + job (both 1..10)

		const WorkCategories& CategoriesOf(const TribeContext& ctx) { return ctx.Config.Work.Categories; }

		// T424: what a person with a post leaves while its post has work: the leisure that is nothing in particular (not a need)
		bool Leisure(const std::string& kind)
		{
			return kind == "talk" || kind == "socialize" || kind == "rite" || kind == "wander" || kind == "regroup";
		}

		bool Boosted(const UtilityOption& o)   // the pyramid of needs made it worth more (food when the clan is short of it, or the person hungry)
		{
			return std::any_of(o.Factors.begin(), o.Factors.end(), [](const ScoreFactor& f) { return f.Name == "survival" && f.Value > 1.0f; });
		}
	}

	bool WorkPriorities::Parse(const std::string& word, int& number)
	{
		if (word == "-" || word == "off") { number = kOff; return true; }
		if (word.empty() || word.size() > 2 || word.find_first_not_of("0123456789") != std::string::npos) return false;
		const int n = std::stoi(word);
		if (n < 1 || n > kMax) return false;
		number = n;
		return true;
	}

	const WorkPriorities::Table* WorkPriorities::Of(const std::string& member) const
	{
		const auto it = m_Tables.find(member);
		return it == m_Tables.end() ? nullptr : &it->second;
	}

	WorkPriorities::Table WorkPriorities::Suggested(const TribeContext& ctx, const TribeMember& m)
	{
		Table t;
		for (const WorkCategoryDef& c : CategoriesOf(ctx).List)
		{
			const auto s = c.Suggest.find(m.Role);
			t.Categories[c.Id] = s != c.Suggest.end() ? s->second : c.Default;
		}
		return t;
	}
	WorkPriorities::Table WorkPriorities::Suggested(const Tribe& tribe, const TribeMember& m) { return Suggested(tribe.Context(), m); }

	bool WorkPriorities::Rules(const TribeMember& m) const
	{
		return m_Active && !m.Player && !m.Dead && m_Tables.count(m.Name) != 0;
	}

	bool WorkPriorities::Posted(const TribeMember& m) const
	{
		return m_Active && !m.Player && !m.Dead && !m_Posts.Of(m.Name).empty();
	}

	bool WorkPriorities::Ranked(const TribeContext& ctx, const TribeMember& m) const
	{
		if ((Rules(m) || Posted(m)) && !CategoriesOf(ctx).Empty()) return true;   // (T424: a post, table or not)
		if (!m.Player && !m.Dead && !ctx.Colony.Research.Posts().empty() && ResearchSeats::PostSeat(ctx, m).Found()) return true;   // T412: a research seat's, too
		return !m.Player && !m.Dead && !ctx.Colony.Shops.Empty() && !ctx.Colony.Shops.WorkplaceOf(ctx, m.Name).empty();   // TL3: a workshop's worker, table or not
	}

	WorkPriorities::Table& WorkPriorities::TableFor(const TribeContext& ctx, const TribeMember& m)
	{
		auto it = m_Tables.find(m.Name);
		if (it == m_Tables.end()) it = m_Tables.emplace(m.Name, Suggested(ctx, m)).first;
		return it->second;
	}

	int WorkPriorities::Number(const TribeContext& ctx, const std::string& member, const std::string& job) const
	{
		const WorkCategoryDef* cat = CategoriesOf(ctx).CategoryOfJob(job);
		const TribeMember* m = ctx.Do.FindMember(member);
		if (!cat || !m) return -1;
		const auto own = m_Tables.find(member);
		const Table t = own != m_Tables.end() ? own->second : Suggested(ctx, *m);
		const auto c = t.Categories.find(cat->Id);
		const int catNumber = c != t.Categories.end() ? c->second : Suggested(ctx, *m).Categories[cat->Id];   // (a category the data added since)
		if (catNumber == kOff) return kOff;
		const auto j = t.Jobs.find(job);
		return j != t.Jobs.end() ? j->second : catNumber;
	}
	int WorkPriorities::Number(const Tribe& tribe, const std::string& member, const std::string& job) const { return Number(tribe.Context(), member, job); }

	int WorkPriorities::Rank(const TribeContext& ctx, const TribeMember& m, const std::string& job) const
	{
		if (Posted(m) && m_Posts.Covers(ctx, m.Name, job)) return WorkPosts::kRank;   // T424: the work of its post first
		const auto own = m_Tables.find(m.Name);
		if (own == m_Tables.end()) return kFree;
		return RankIn(ctx, own->second, m, job);
	}

	int WorkPriorities::RankIn(const TribeContext& ctx, const Table& t, const TribeMember& m, const std::string& job)
	{
		const WorkCategoryDef* cat = CategoriesOf(ctx).CategoryOfJob(job);
		if (!cat) return kFree;
		const auto c = t.Categories.find(cat->Id);
		const int catNumber = c != t.Categories.end() ? c->second : Suggested(ctx, m).Categories[cat->Id];
		if (catNumber == kOff) return -1;
		const auto j = t.Jobs.find(job);
		const int jobNumber = j != t.Jobs.end() ? j->second : catNumber;
		if (jobNumber == kOff) return -1;
		return catNumber * kRankStep + jobNumber;
	}

	int WorkPriorities::EffectiveRank(const TribeContext& ctx, const TribeMember& m, const std::string& kind, const std::string& target) const
	{
		const std::string job = JobOf(ctx, &m, kind, target);
		if (job.empty()) return kFree;
		if (Posted(m) && m_Posts.Covers(ctx, m.Name, job)) return WorkPosts::kRank;   // T424
		const auto own = m_Tables.find(m.Name);
		return own != m_Tables.end() ? RankIn(ctx, own->second, m, job) : RankIn(ctx, Suggested(ctx, m), m, job);
	}

	std::string WorkPriorities::JobOf(const TribeContext& ctx, const TribeMember* m, const std::string& kind, const std::string& target)
	{
		const WorkCategories& cats = CategoriesOf(ctx);
		if (cats.Empty()) return {};
		// the item the work is about: the target itself, a recipe's output, a node kind's item, or the item of the node it names
		std::string item;
		if (ctx.World.Items && !target.empty())
		{
			if (ctx.World.Items->Find(target)) item = target;
			else if (const Recipe* r = ctx.World.Recipes ? ctx.World.Recipes->Find(target) : nullptr) item = r->Output;
			else if (const auto d = ctx.Defs.find(target); d != ctx.Defs.end()) item = d->second.Item;
			else
			{
				std::string node;
				if (m)
					if (const MemoryEntry* e = m->Mind.Memory.Find(target)) node = e->Kind;
				if (node.empty() && (kind == "gather" || kind == "designate")) node = ColonyDesignations::KindOf(ctx, target);
				if (const auto n = ctx.Defs.find(node); n != ctx.Defs.end()) item = n->second.Item;
			}
		}
		static const std::vector<std::string> none;
		const ItemDef* def = item.empty() || !ctx.World.Items ? nullptr : ctx.World.Items->Find(item);
		return cats.JobOf(kind, target, item, def ? def->Tags : none);
	}
	std::string WorkPriorities::JobOf(const Tribe& tribe, const TribeMember* m, const std::string& kind, const std::string& target) { return JobOf(tribe.Context(), m, kind, target); }

	int WorkPriorities::JobRank(const TribeContext& ctx, const TribeMember& m, const Job& job) const
	{
		if (ctx.Colony.Shops.Mine(ctx, m, job.Kind, job.Target)) return Workshops::kRank;   // TL3: its workshop first, even with its category at "-" (TA-2)
		const std::string id = JobOf(ctx, &m, job.Kind, job.Target);
		if (id.empty()) return kFree;
		const int rank = Rank(ctx, m, id);
		const bool food = job.Kind == "hunt" || ctx.Do.IsFood(job.Target);
		// the needs first: any food job for a person critically hungry or thirsty, even one at "-"; a food job with a number the pyramid
		// boosts (the clan short of food) before the table's order. "-" is never otherwise: the clan's shortage does not undo it.
		if (food && Critical(ctx, m)) return 0;
		if (Posted(m))   // T424: a mark of priority 1 goes before its post; the clan's shortage of food does not take it off its post
		{
			if (job.Kind == "designate")
				if (const ColonyDesignations::Mark* mark = ctx.Colony.Designations.MarkOf(job.Target); mark && mark->Priority <= 1) return Workshops::kRank;
			return rank;
		}
		if (rank < 0) return -1;
		return ctx.ColonyDo->SurvivalFactor(job) > 1.0f ? 0 : rank;
	}

	bool WorkPriorities::Critical(const TribeContext& ctx, const TribeMember& m)
	{
		const AbilitySystemComponent* asc = ctx.World.Gameplay ? ctx.World.Gameplay->Find(m.Name) : nullptr;
		auto level = [&](const char* need) { return asc && asc->Attributes().Has(need) ? asc->Attribute(need) : 100.0f; };
		const float critical = ctx.Config.Work.Jobs.CriticalHunger;
		return level(NeedName::Hunger) < critical || level(NeedName::Thirst) < critical;
	}

	int WorkPriorities::Choose(const std::vector<Candidate>& c, int held, float margin)
	{
		int best = -1;
		for (int i = 0; i < static_cast<int>(c.size()); ++i)
		{
			if (i == held) continue;
			if (best < 0 || c[i].Rank < c[best].Rank || (c[i].Rank == c[best].Rank && c[i].Score > c[best].Score)) best = i;
		}
		if (held < 0 || held >= static_cast<int>(c.size())) return best;
		if (best < 0) return held;
		const Candidate& h = c[static_cast<size_t>(held)];
		const Candidate& b = c[static_cast<size_t>(best)];
		return b.Rank < h.Rank || (b.Rank == h.Rank && b.Score > h.Score + margin) ? best : held;
	}

	bool WorkPriorities::Claim(TribeContext& ctx, TribeMember& m, const std::function<float(const Job&)>& score)
	{
		if (!Ranked(ctx, m)) return false;   // (no table set and no workshop: the usual claim)
		const JobRules& rules = ctx.Config.Work.Jobs;
		const Job* held = ctx.Board.ClaimOf(m.Name);
		std::vector<Candidate> candidates;
		std::vector<const Job*> jobs;
		int heldAt = -1;
		for (const auto& [id, job] : ctx.Board.Jobs())
		{
			const bool mine = &job == held;
			if (!mine && !ctx.Board.HasRoom(job)) continue;
			const float s = score(job);
			if (s <= 0.0f) continue;
			const int rank = JobRank(ctx, m, job);
			if (rank < 0) continue;   // "-"
			if (!mine && s < rules.MinScore) continue;
			if (mine) heldAt = static_cast<int>(candidates.size());
			candidates.push_back({ rank, s });
			jobs.push_back(&job);
		}
		if (held && heldAt < 0) { ctx.Board.Release(m.Name); held = nullptr; }   // it cannot do it now, or the player turned it off
		const int pick = Choose(candidates, heldAt, rules.Switch);
		if (pick < 0 || pick == heldAt) return true;
		const std::string id = jobs[static_cast<size_t>(pick)]->Id;
		if (ctx.Board.Claim(id, m.Name, ctx.Time)) ctx.Do.Say(m, "takes the job " + id + " from the board");
		return true;
	}

	void WorkPriorities::Options(const TribeContext& ctx, const TribeMember& m, std::vector<UtilityOption>& options) const
	{
		if (!Ranked(ctx, m)) return;
		PostDuty::Floor(ctx, m, options);   // T431: an on-duty researcher's try is worth its post, after every factor
		std::vector<int> ranks(options.size(), 0);
		int best = -1;
		const bool critical = Critical(ctx, m);
		const bool posted = Posted(m);
		// T424: the node of a mark of priority 1 it holds goes before its post
		std::string marked;
		if (posted)
			if (const Job* held = ctx.Board.ClaimOf(m.Name); held && held->Kind == "designate")
				if (const ColonyDesignations::Mark* mark = ctx.Colony.Designations.MarkOf(held->Target); mark && mark->Priority <= 1) marked = held->Target;
		for (size_t i = 0; i < options.size(); ++i)
		{
			UtilityOption& o = options[i];
			if (o.Kind == "rest") continue;   // nothing to do is always there
			if (ctx.Colony.Shops.Mine(ctx, m, o.Kind, o.Target) || ResearchSeats::Mine(ctx, m, o.Kind)) { ranks[i] = Workshops::kRank; if (o.Score > 0.0f) best = Workshops::kRank; continue; }   // TL3: its workshop first (TA-2)
			if (!marked.empty() && o.Target == marked) { ranks[i] = Workshops::kRank; if (o.Score > 0.0f) best = Workshops::kRank; continue; }   // T424
			const std::string job = JobOf(ctx, &m, o.Kind, o.Target);
			if (job.empty()) continue;   // free: eating, sleeping, talking...
			const int rank = Rank(ctx, m, job);
			// the needs win over the table: what the pyramid boosts (food) goes out of the order; at "-" only for a person critically hungry or thirsty
			// (T424: and a person with a post leaves it for food only when it is itself critically hungry or thirsty)
			if (Boosted(o) && (posted ? critical : (rank >= 0 || critical))) continue;
			ranks[i] = rank;
			if (ranks[i] < 0)
			{
				o.Score = 0.0f;
				o.Factors.push_back({ "priority -", 0.0f });
				continue;
			}
			if (o.Score > 0.0f && (best < 0 || ranks[i] < best)) best = ranks[i];
		}
		if (best < 0) return;
		for (size_t i = 0; i < options.size(); ++i)
			if (ranks[i] > best)
			{
				options[i].Score *= kBelow;
				options[i].Factors.push_back({ "priority", kBelow });
			}
		// T424: while its post (or a mark of priority 1) has work, no idle talk: the needs, the store and the tools are untouched (T431: on its
		// hours; at dusk and at night it talks as anyone)
		if (posted && best <= WorkPosts::kRank && PostDuty::OnDuty(ctx, m))
			for (size_t i = 0; i < options.size(); ++i)
				if (ranks[i] == 0 && Leisure(options[i].Kind))
				{
					options[i].Score *= kBelow;
					options[i].Factors.push_back({ "your post", kBelow });
				}
	}

	float WorkPriorities::MarkFactor(const TribeContext& ctx, const TribeMember& m, const std::string& node) const
	{
		if (!Rules(m)) return 1.0f;
		const std::string job = JobOf(ctx, &m, "designate", node);
		return job.empty() || Rank(ctx, m, job) >= 0 ? 1.0f : 0.0f;
	}

	WorkPriorities::Reply WorkPriorities::Set(const TribeContext& ctx, const std::string& member, const std::string& what, int number)
	{
		const TribeMember* m = ctx.Do.FindMember(member);
		if (!m || m->Dead) return { false, "there is nobody called " + member + " in the clan" };
		if (number < kOff || number > kMax) return { false, "a priority is 1 (first) to 10 (last) or - (never)" };
		const WorkCategories& cats = CategoriesOf(ctx);
		const bool category = cats.Category(what) != nullptr;
		if (!category && !cats.CategoryOfJob(what)) return { false, "there is no category nor job called " + what };
		Table& t = TableFor(ctx, *m);
		if (category) t.Categories[what] = number;
		else t.Jobs[what] = number;
		return { true, member + ": " + what + " " + Text(number) };
	}
	WorkPriorities::Reply WorkPriorities::Set(const Tribe& tribe, const std::string& member, const std::string& what, int number) { return Set(tribe.Context(), member, what, number); }

	WorkPriorities::Reply WorkPriorities::Reset(const TribeContext& ctx, const std::string& member)
	{
		const TribeMember* m = ctx.Do.FindMember(member);
		if (!m || m->Dead) return { false, "there is nobody called " + member + " in the clan" };
		m_Tables.erase(member);   // (no table: it decides as the clan's AI does, and is shown its trade's suggestion)
		return { true, member + ": back to what a " + m->Role + " is suggested" };
	}
	WorkPriorities::Reply WorkPriorities::Reset(const Tribe& tribe, const std::string& member) { return Reset(tribe.Context(), member); }

	std::string WorkPriorities::Show(const TribeContext& ctx, const std::string& member) const
	{
		const TribeMember* m = ctx.Do.FindMember(member);
		if (!m) return "there is nobody called " + member + " in the clan";
		std::string s = member + " (" + m->Role + (m_Tables.count(member) ? "" : ", suggested") + "):";
		bool first = true;
		for (const WorkCategoryDef& c : CategoriesOf(ctx).List)
		{
			const auto own = m_Tables.find(member);
			const Table t = own != m_Tables.end() ? own->second : Suggested(ctx, *m);
			const auto n = t.Categories.find(c.Id);
			s += std::string(first ? " " : ", ") + c.Id + " " + Text(n != t.Categories.end() ? n->second : c.Default) + " [";
			first = false;
			for (size_t i = 0; i < c.Jobs.size(); ++i) s += (i ? ", " : "") + c.Jobs[i].Id + " " + Text(Number(ctx, member, c.Jobs[i].Id));
			s += "]";
		}
		return s;
	}
	std::string WorkPriorities::Show(const Tribe& tribe, const std::string& member) const { return Show(tribe.Context(), member); }

	std::string WorkPriorities::ToJson() const
	{
		Json people = Json::object();
		for (const auto& [name, t] : m_Tables) people[name] = Json{ { "categories", t.Categories }, { "jobs", t.Jobs } };
		return Json{ { "version", 1 }, { "people", people } }.dump();
	}

	bool WorkPriorities::FromJson(const std::string& json)
	{
		const Json j = Json::parse(json, nullptr, false);
		if (j.is_discarded() || !j.is_object() || j.value("version", 0) != 1 || !j.contains("people") || !j["people"].is_object()) return false;
		std::map<std::string, Table> tables;
		auto read = [](const Json& o, std::map<std::string, int>& out)
		{
			if (!o.is_object()) return false;
			for (const auto& [k, v] : o.items())
			{
				if (!v.is_number_integer() || v.get<int>() < kOff || v.get<int>() > kMax) return false;
				out[k] = v.get<int>();
			}
			return true;
		};
		for (const auto& [name, t] : j["people"].items())
		{
			if (!t.is_object() || !t.contains("categories") || !t.contains("jobs")) return false;
			Table table;
			if (!read(t["categories"], table.Categories) || !read(t["jobs"], table.Jobs)) return false;
			tables[name] = std::move(table);
		}
		m_Tables = std::move(tables);
		return true;
	}
}
