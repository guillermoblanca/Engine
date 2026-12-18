// T464: option A in the player's clan of the colony (see ColonyAutonomy.h).
#include "GB/Game/ColonyAutonomy.h"
#include "GB/Game/ColonyOrders.h"
#include "GB/Game/ResearchSeats.h"
#include "GB/Game/StockGoals.h"
#include "GB/Game/StockKeeper.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/WorkPosts.h"
#include "GB/Game/WorkPriorities.h"
#include <algorithm>
#include <cstdio>
#include <map>

namespace GB
{
	namespace
	{
		constexpr const char* kResearcher = "researcher";   // the post of rules/tribe.json work.categories.posts that studies (T432)

		// a node of the content gives it (as its item or its extra): finding a place of it would help
		bool NodeGives(const TribeContext& ctx, const std::string& item)
		{
			for (const auto& [kind, def] : ctx.Defs) if (def.Item == item || def.ExtraItem == item) return true;
			return false;
		}
	}

	bool ColonyAutonomy::On(const TribeContext& ctx) { return ctx.Colony.WorkTable.Active() && ctx.HomeDo && ctx.HomeDo->PlayerClan(); }

	bool ColonyAutonomy::FreeGather(const TribeContext& ctx, const TribeMember& m, const std::string& item, bool hungry, bool storeFood, bool forResearch)
	{
		if (!On(ctx)) return true;
		if (hungry && !storeFood && ctx.Do.IsFood(item)) return true;   // (eating: nothing in the store to eat)
		if (forResearch && MayExperiment(ctx, m)) return true;   // (the research queue is the player's: its researcher fetches what it needs)
		const Job* held = ctx.Board.ClaimOf(m.Name);
		return held && held->Kind == "gather" && held->Target == item;   // (the raw input of what the player asked: the board's gather it holds)
	}

	bool ColonyAutonomy::FreeTool(const TribeContext& ctx) { return !On(ctx); }

	bool ColonyAutonomy::FreeExplore(const TribeContext& ctx, const std::string& what, bool food, bool lacksFood, bool storeFood)
	{
		if (!On(ctx)) return true;
		return what == "well" || (food && lacksFood && !storeFood);
	}

	bool ColonyAutonomy::MayExperiment(const TribeContext& ctx, const TribeMember& m)
	{
		if (!On(ctx)) return true;
		return ctx.Colony.WorkTable.Posts().Of(m.Name) == kResearcher || !ResearchSeats::PostOf(ctx, m.Name).empty();
	}

	void ColonyAutonomy::Seed(TribeContext& ctx)
	{
		if (!On(ctx)) return;
		StockGoals& goals = ctx.Colony.Goals;
		if (goals.Seeded()) return;
		goals.SetSeeded();
		if (ctx.Time > static_cast<double>(std::max(1.0f, ctx.Config.Seasons.Climate.DaySeconds))) return;   // (an older save of a clan older than a day: not now)
		std::string set;
		for (const auto& [what, n] : ctx.Config.Founding.Goals)
		{
			std::string why;
			if (!ctx.ColonyDo || !ctx.ColonyDo->SetGoal(what, n, why)) { ctx.Do.TellClan("cannot keep the suggested goal of " + std::to_string(n) + " " + what + ": " + why); continue; }
			goals.Suggest(what);
			set += (set.empty() ? "" : ", ") + std::to_string(n) + " " + what;
		}
		if (!set.empty()) ctx.Do.TellClan("keeps the suggested stock goals: " + set + " (change them or take them off in Stock)");
	}

	std::vector<ColonyProposal> ColonyAutonomy::Proposals(const Tribe& tribe)
	{
		std::vector<ColonyProposal> out;
		const TribeContext ctx = tribe.Context();
		if (!On(ctx)) return out;
		std::map<std::string, std::string> lacking;   // item -> why the clan wants it (the first reason, by the order below)
		for (const auto& [what, goal] : tribe.Goals().All())
			if (!StockKeeper::Waits(ctx, what).empty()) lacking.emplace(what, "you keep " + std::to_string(goal) + " " + what);
		for (const auto& [id, job] : ctx.Board.Jobs())
		{
			if ((job.Kind != "supply" && job.Kind != "gather") || job.Target.empty() || tribe.KnowsWhereToGather(job.Target) || !NodeGives(ctx, job.Target)) continue;
			lacking.emplace(job.Target, job.Kind == "supply" ? "a building site of yours needs it" : "what you asked for needs it");
		}
		for (const auto& [item, why] : lacking)
		{
			ColonyProposal p;
			p.Kind = "expedition";
			p.Item = item;
			std::string where;
			p.Region = tribe.ExpeditionRegionFor(item, where);
			p.Text = "nobody knows where there is " + item + " (" + why + ")";
			if (!p.Region.empty())
			{
				p.Text += ": an expedition could look in " + p.Region + " (" + where + ")";
				p.Order = "game expedition " + item;
			}
			else p.Text += ": no region looks worth searching; send someone with Go here";
			out.push_back(std::move(p));
		}
		return out;
	}

	std::vector<std::string> ColonyAutonomy::Idle(const Tribe& tribe)
	{
		std::vector<std::string> out;
		const TribeContext ctx = tribe.Context();
		if (!On(ctx)) return out;
		for (const TribeMember& m : tribe.Members())
		{
			if (m.Dead || !m.Body || m.Player || ctx.People.IsChild(ctx.Config.Society, m.Name)) continue;
			if (ctx.Board.ClaimOf(m.Name) || tribe.Colony().Has(m.Name)) continue;
			if (!m.Job.empty() && m.Job != "rest") continue;
			out.push_back(m.Name);
		}
		std::sort(out.begin(), out.end());
		return out;
	}

	std::string ColonyAutonomy::ProposalsText(const Tribe& tribe)
	{
		const std::vector<ColonyProposal> all = Proposals(tribe);
		if (all.empty()) return "no proposals";
		std::string s = "proposals:";
		for (const ColonyProposal& p : all) s += "\n" + p.Kind + " " + p.Item + ": " + p.Text + (p.Order.empty() ? std::string() : " [" + p.Order + "]");
		return s;
	}

	std::string ColonyAutonomy::IdleText(const Tribe& tribe)
	{
		const std::vector<std::string> all = Idle(tribe);
		if (all.empty()) return "nobody idle";
		std::string s = "idle:";
		for (size_t i = 0; i < all.size(); ++i) s += (i ? ", " : " ") + all[i];
		return s + " (no job: give them a post or a goal)";
	}
}
