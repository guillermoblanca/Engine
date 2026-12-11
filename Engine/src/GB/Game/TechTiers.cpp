#include "GB/Game/TechTiers.h"
#include "GB/Game/Tribe.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	namespace
	{
		const std::vector<TierStep>* Steps(const TribeContext& ctx)
		{
			const TechTree* tree = ctx.Knowledge.Techs();
			return tree && !tree->Rules.Tiers.empty() ? &tree->Rules.Tiers : nullptr;
		}

		int Living(const TribeContext& ctx)
		{
			return static_cast<int>(std::count_if(ctx.Members.begin(), ctx.Members.end(), [](const TribeMember& m) { return !m.Dead; }));
		}

		// How many times a period of `length` seconds ended between the clan's founding (the world's clock less the clan's own) and now.
		int Ended(const TribeContext& ctx, double length)
		{
			if (!(length > 0.0)) return 0;
			const double now = ctx.Do.WorldSeconds();
			const double founded = std::max(0.0, now - ctx.Time);
			return static_cast<int>(std::floor(now / length) - std::floor(founded / length));
		}

		std::string Words(const TierGoal& g)
		{
			if (g.Type == "building") return g.Building;
			if (g.Type == "population") return "people";
			return g.Type;
		}

		bool StepMet(const TribeContext& ctx, const TierStep& step)
		{
			int met = 0;
			for (const TierGoal& g : step.Goals) if (TechTiers::Met(ctx, g)) ++met;
			const int need = step.Need > 0 ? step.Need : static_cast<int>(step.Goals.size());
			return met >= need;
		}
	}

	int TechTiers::Open(const TribeContext& ctx)
	{
		return ctx.Knowledge.OpenTier();
	}
	int TechTiers::Open(const Tribe& tribe) { return Open(tribe.Context()); }

	int TechTiers::Missing(const TribeContext& ctx, const std::string& tech)
	{
		const int tier = ctx.Knowledge.TierOf(tech);
		return tier > Open(ctx) ? tier : 0;
	}
	int TechTiers::Missing(const Tribe& tribe, const std::string& tech) { return Missing(tribe.Context(), tech); }

	bool TechTiers::Met(const TribeContext& ctx, const TierGoal& g, int* value)
	{
		int v = 0;
		int target = g.Count;
		if (g.Type == "population") v = Living(ctx);
		else if (g.Type == "building" || g.Type == "buildings")
		{
			std::string name = g.Building;   // the sites name the building by its def's name
			if (g.Type == "building")
			{
				const std::map<std::string, BuildingDef>* defs = ctx.World.Buildings;
				const BuildingDef* def = nullptr;
				if (defs)
					if (const auto it = defs->find(g.Building); it != defs->end()) def = &it->second;
				if (!def) { if (value) *value = 0; return false; }   // a building this world does not have: never met
				name = def->Name;
			}
			for (const TribeSettlementSite& s : ctx.ColonyDo->SettlementSites())
				if (s.State.Done && (g.Type == "buildings" || s.Building == name)) ++v;
		}
		else if (g.Type == "techs") v = static_cast<int>(ctx.Knowledge.Clan().size());
		else if (g.Type == "fire") { v = ctx.Do.HasFire() ? 1 : 0; target = 1; }
		else if (g.Type == "seasons") v = Ended(ctx, static_cast<double>(ctx.Config.Seasons.SeasonSeconds));
		else if (g.Type == "winters") v = Ended(ctx, 4.0 * static_cast<double>(ctx.Config.Seasons.SeasonSeconds));   // (the clock starts in spring: a year ends with a winter)
		if (value) *value = v;
		return v >= target;
	}
	bool TechTiers::Met(const Tribe& tribe, const TierGoal& goal, int* value) { return Met(tribe.Context(), goal, value); }

	int TechTiers::Reached(const TribeContext& ctx)
	{
		const std::vector<TierStep>* steps = Steps(ctx);
		if (!steps) return kNoTierGate;
		int reached = 0;
		for (const TierStep& step : *steps)
		{
			if (step.Tier > reached + 1) break;
			if (step.Tier <= ctx.Knowledge.OpenTier()) { reached = step.Tier; continue; }   // (open stays open: no need to meet it again)
			if (!StepMet(ctx, step)) break;
			reached = step.Tier;
		}
		return reached;
	}

	void TechTiers::Update(TribeContext& ctx, std::vector<std::string>& goals)
	{
		if (!Steps(ctx)) return;
		Raise(ctx);
		const ClanKnowledge& k = ctx.Knowledge;
		goals.erase(std::remove_if(goals.begin(), goals.end(), [&](const std::string& id) { return !k.TierOpen(id); }), goals.end());
	}

	void TechTiers::Raise(TribeContext& ctx)
	{
		if (!Steps(ctx)) return;
		ClanKnowledge& k = ctx.Knowledge;
		const int was = k.OpenTier();
		if (const int now = Reached(ctx); k.RaiseTier(now))
			for (int n = was + 1; n <= now; ++n)
			{
				const std::string text = "opens tier " + std::to_string(n) + " of the tree of technologies";
				ctx.Do.TellClan(text);
				ctx.ColonyDo->EmitEvent("tier", std::string(), std::string(), std::to_string(n), text);
			}
	}

	bool TechTiers::Refresh(TribeContext& ctx)
	{
		const int was = Open(ctx);
		Raise(ctx);
		ctx.ColonyDo->UpdateGoals();
		return Open(ctx) != was;
	}
	bool TechTiers::Refresh(Tribe& tribe) { TribeContext ctx = tribe.Context(); return Refresh(ctx); }

	std::string TechTiers::Text(const TribeContext& ctx)
	{
		const std::vector<TierStep>* steps = Steps(ctx);
		if (!steps) return "no tiers";
		const int open = Open(ctx);
		std::string s = "tier " + std::to_string(open) + " open";
		for (const TierStep& step : *steps)
		{
			if (step.Tier != open + 1) continue;
			int met = 0;
			std::string parts;
			for (const TierGoal& g : step.Goals)
			{
				int v = 0;
				if (Met(ctx, g, &v)) ++met;
				const int target = g.Type == "fire" ? 1 : g.Count;
				parts += (parts.empty() ? "" : ", ") + Words(g) + " " + std::to_string(std::min(v, target)) + "/" + std::to_string(target);
			}
			const int need = step.Need > 0 ? step.Need : static_cast<int>(step.Goals.size());
			s += "; tier " + std::to_string(step.Tier) + ": " + std::to_string(met) + "/" + std::to_string(need) + " goals (" + parts + ")";
		}
		return s;
	}
	std::string TechTiers::Text(const Tribe& tribe) { return Text(tribe.Context()); }
}
