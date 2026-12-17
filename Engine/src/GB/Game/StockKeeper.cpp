// T424: the stock goals a node gives, worked as the player's own work (see StockKeeper.h).
#include "GB/Game/StockKeeper.h"
#include "GB/Game/ColonyDesignations.h"
#include "GB/Game/ColonyObey.h"
#include "GB/Game/StockGoals.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/WorkPriorities.h"
#include "GB/Gameplay/GameplayTag.h"
#include "GB/Gameplay/Resources.h"
#include <algorithm>
#include <cstdio>

namespace GB
{
	namespace
	{
		constexpr float kKeepBase = 1.5f;      // the board's priority of a keep job when the data says none (jobs.priority "keep")
		constexpr float kSupplyBase = 2.0f;    // ... and the supply's, which its wait never reaches (x kUnder)
		constexpr float kUnder = 0.95f;
		constexpr float kOptionWeight = 1.6f;  // the gather a keep offers its holder (as a mark's and a supply's)
		constexpr int kSlots = 2;              // at most this many people on one goal

		bool IsTag(const std::string& what) { return what.rfind("Item.", 0) == 0; }

		bool Carries(const ItemLibrary& items, const std::string& item, const std::string& what)
		{
			if (!IsTag(what)) return item == what;
			const ItemDef* d = items.Find(item);
			if (!d) return false;
			for (const std::string& t : d->Tags) if (GameplayTag::TagMatches(what, t)) return true;
			return false;
		}

		// A goal as the keep sees it: the things a node gives that count for it, and what the store and the bags of the living hold of the goal.
		struct Need
		{
			std::vector<std::string> Items;   // the node items that count (by id)
			int Goal = 0, Store = 0, Bags = 0;   // Bags: what the holders of its keep job carry
			int Open() const { return Goal - Store; }           // what the store still lacks
			int Units() const { return Goal - Store - Bags; }   // ... less what is on its way in the bags: still to be gathered
		};

		bool NeedOf(const TribeContext& ctx, const std::string& what, int goal, Need& out)
		{
			if (!ctx.World.Items) return false;
			out = Need();
			out.Goal = goal;
			for (const auto& [kind, def] : ctx.Defs)
				if (!def.Item.empty() && Carries(*ctx.World.Items, def.Item, what) && std::find(out.Items.begin(), out.Items.end(), def.Item) == out.Items.end())
					out.Items.push_back(def.Item);
			if (out.Items.empty()) return false;
			std::sort(out.Items.begin(), out.Items.end());
			auto in = [&](const Inventory& inv) { return IsTag(what) ? inv.CountTagged(*ctx.World.Items, what) : inv.Count(what); };
			out.Store = in(ctx.Store);
			if (const Job* job = ctx.Board.Find("keep " + what))
				for (const JobClaim& c : job->Claims)
					if (const TribeMember* m = ctx.Do.FindMember(c.Member); m && !m->Dead && m->Body) out.Bags += in(m->Body->Bag());
			return true;
		}

		int Slack(int goal) { return std::max(1, goal / 10); }

		void Logged(TribeContext& ctx, const std::string& text)
		{
			char t[48];
			std::snprintf(t, sizeof t, "%6.1f ", ctx.Time);
			ctx.Journal.Lines().push_back(std::string(t) + text);
		}

		const std::string& Named(const std::string& what, const Need& n) { return n.Items.size() == 1 ? n.Items.front() : what; }
	}

	int StockKeeper::Has(const TribeContext& ctx, const std::string& what)
	{
		Need n;
		return NeedOf(ctx, what, 1, n) ? n.Store + n.Bags : -1;
	}

	bool StockKeeper::FromNodes(const TribeContext& ctx, const std::string& what)
	{
		Need n;
		return NeedOf(ctx, what, 1, n);
	}

	void StockKeeper::Post(TribeContext& ctx)
	{
		StockGoals& goals = ctx.Colony.Goals;
		if (goals.Empty() || !ctx.Colony.WorkTable.Active() || !ctx.World.Gameplay || !ctx.World.Items) return;
		const JobRules& rules = ctx.Config.Work.Jobs;
		const auto kp = rules.Priority.find("keep");
		const auto sp = rules.Priority.find("supply");
		const float base = kp != rules.Priority.end() ? kp->second : kKeepBase;
		const float cap = std::max(base, (sp != rules.Priority.end() ? sp->second : kSupplyBase) * kUnder);
		const int trip = std::max(1, ctx.Config.HaulAt);
		for (const auto& [what, goal] : goals.All())
		{
			Need n;
			if (!NeedOf(ctx, what, goal, n)) continue;
			const std::string& name = Named(what, n);
			// met: the store holds the goal; once met, not again till it falls Slack below it (the fire burns branches)
			const bool was = goals.Met(what);
			const bool met = n.Store >= goal || (was && n.Store > goal - Slack(goal));
			const ColonyObey::Spot s = met ? ColonyObey::Spot() : ColonyObey::Nearest(ctx, nullptr, n.Items, ctx.Config.Economy.Camp);
			if (met != was || !goals.Seen(what))
			{
				goals.SetMet(what, met);
				const std::string has = "the store has " + std::to_string(n.Store);
				Logged(ctx, met ? has + " " + name + ": the goal of " + std::to_string(goal) + " is met, the clan stops gathering it"
					: has + " of the " + std::to_string(goal) + " " + name + " you keep: " + (s.Node.empty() ? "it waits, nobody knows where there is " + name : std::string("the clan gathers the rest")));
			}
			if (met) continue;
			// (still posted while what was gathered for it is in someone's bag on its way to the store: its holder keeps it till then)
			if (s.Node.empty() && n.Bags == 0) continue;
			const int units = std::max(0, n.Units());
			Job& job = ctx.Board.Post("keep", what, s.Node.empty() ? std::string() : ctx.Do.SkillFamilyOf(s.Kind), static_cast<float>(units), base,
				std::clamp((units + trip - 1) / trip, 1, kSlots), "you keep " + std::to_string(goal) + " " + what + ": the store has " + std::to_string(n.Store), ctx.Time, rules);
			job.Priority = std::min(job.Priority, cap);   // (its wait does not lift it over the supply of the queued sites)
		}
	}

	std::string StockKeeper::Waits(const TribeContext& ctx, const std::string& what)
	{
		if (!ctx.Colony.WorkTable.Active()) return {};
		const auto g = ctx.Colony.Goals.All().find(what);
		Need n;
		if (g == ctx.Colony.Goals.All().end() || !NeedOf(ctx, what, g->second, n) || n.Store + n.Bags >= n.Goal) return {};
		if (!ColonyObey::Nearest(ctx, nullptr, n.Items, ctx.Config.Economy.Camp).Node.empty()) return {};
		return "waits: nobody knows where there is " + Named(what, n);
	}

	float StockKeeper::Score(const TribeContext& ctx, const TribeMember& m, const Job& job)
	{
		if (!m.Body || !ctx.World.Items || !ctx.World.Gameplay) return 0.0f;
		const auto g = ctx.Colony.Goals.All().find(job.Target);
		Need n;
		if (g == ctx.Colony.Goals.All().end() || !NeedOf(ctx, job.Target, g->second, n)) return 0.0f;
		int carries = 0;
		for (const std::string& x : n.Items) carries += m.Body->Bag().Count(x);
		if (carries > 0 && ctx.Board.ClaimOf(m.Name) == &job) return job.Priority;   // its holder, with what it got on its way to the store
		if (n.Units() <= 0) return 0.0f;
		const ColonyObey::Spot s = ColonyObey::Nearest(ctx, &m, n.Items, ctx.Do.Where(m));
		if (s.Node.empty()) return 0.0f;
		const auto def = ctx.Defs.find(s.Kind);
		Inventory probe = m.Body->Bag();
		if (probe.Add(*ctx.World.Items, def->second.Item, std::max(1, def->second.PerGather)) <= 0) return 0.0f;   // its bag is full: the store first
		glm::vec2 stand;
		if (!ColonyDesignations::StandBy(ctx, m, s.Pos, stand) || !m.Body->CanReach(stand)) return 0.0f;
		const AbilitySystemComponent* asc = ctx.World.Gameplay->Find(m.Name);
		const float vigor = asc && asc->Attributes().Has(NeedName::Vigor) ? asc->Attribute(NeedName::Vigor) : 1.0f;
		const float liking = std::max(0.6f, ctx.Do.MemberWeight(m, s.Kind));
		return job.Priority * liking * Falloff(s.Distance, 120.0f) * vigor * ColonyDesignations::MemberPriority(ctx, m, s.Node);
	}

	void StockKeeper::Options(TribeContext& ctx, TribeMember& m, const Job& held, std::vector<UtilityOption>& options)
	{
		if (!m.Body || !ctx.World.Items || !ctx.World.Gameplay || !ctx.ColonyDo) return;
		const auto g = ctx.Colony.Goals.All().find(held.Target);
		Need n;
		const bool goal = g != ctx.Colony.Goals.All().end() && NeedOf(ctx, held.Target, g->second, n);
		Inventory& bag = m.Body->Bag();
		int have = 0;
		for (const std::string& x : goal ? n.Items : std::vector<std::string>{ held.Target }) have += bag.Count(x);
		const ColonyObey::Spot s = goal ? ColonyObey::Nearest(ctx, &m, n.Items, ctx.Do.Where(m)) : ColonyObey::Spot();
		const auto def = ctx.Defs.find(s.Kind);
		bool full = false;
		if (def != ctx.Defs.end())
		{
			Inventory probe = bag;
			full = probe.Add(*ctx.World.Items, def->second.Item, std::max(1, def->second.PerGather)) <= 0;
		}
		const std::string why = goal ? "you keep " + std::to_string(g->second) + " " + held.Target : "you keep " + held.Target;
		// what it got goes to the store: with enough for the goal, the goal met, the bag full or no node left
		if (have > 0 && (!goal || n.Units() <= 0 || full || s.Node.empty()))
		{
			UtilityOption o;
			o.Kind = "deposit";
			o.Where = ctx.Do.CampSpot(m);   // (T424: the main store is at the camp; DepositPlace moves it to a store building)
			o.Target = ctx.ColonyDo->DepositPlace(m, o.Where);
			o.Score = kOptionWeight;
			o.Factors.push_back({ "your goal", kOptionWeight });
			o.Note = "carries it to the store: " + why;
			options.push_back(o);
			return;
		}
		if (!goal || n.Units() <= 0 || s.Node.empty() || def == ctx.Defs.end() || full) return;
		UtilityOption o;
		if (ColonyObey::GearOption(ctx, m, def->second.RequiresTag, kOptionWeight, s.Kind, o)) { options.push_back(o); return; }
		if (!m.Mind.Memory.Find(s.Node))
			if (const AbilitySystemComponent* a = ctx.World.Gameplay->Find(s.Node)) m.Mind.Memory.Observe({ s.Node, s.Kind, s.Pos, ResourceSystem::Amount(*a), ctx.Time, false });
		o = UtilityOption();
		o.Kind = "gather";
		o.Target = s.Node;
		o.Where = s.Pos;
		const float reach = Falloff(s.Distance, 120.0f);
		const float agenda = ctx.Do.AgendaFactor(m.Role, "gather", ctx.Do.Hour(), ctx.Do.CurrentSeason());
		o.Score = kOptionWeight * reach * agenda;
		o.Factors.push_back({ "your goal", kOptionWeight });
		o.Factors.push_back({ "distance", reach });
		if (agenda != 1.0f) o.Factors.push_back({ "agenda", agenda });
		o.Note = s.Node + ": " + why;
		options.push_back(o);
	}
}
