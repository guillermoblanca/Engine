#include "GB/Game/BuildingUpgrades.h"
#include "GB/Scene/Entity.h"
#include "GB/Game/ClanJournal.h"
#include "GB/Game/GroundFootprint.h"
#include "GB/Game/SettlementPlanner.h"
#include "GB/Game/TribeContext.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/GameplayWorld.h"
#include <algorithm>
#include <cstdio>
#include <glm/glm.hpp>

namespace GB
{
	namespace
	{
		constexpr float kSameSpot = 0.75f;   // metres: a new building this near an old one stands on its spot

		bool KeepsFood(const BuildingDef& d) { return d.Works.empty() && (d.FoodCap > 0 || (d.Keep < 1.0f && (d.StoreCap > 0 || !d.Store.empty()))); }

		// How much better: what the log weighs to choose the first upgrade
		float Gain(const BuildingDef& better, const BuildingDef& old)
		{
			return 2.0f * (better.Defense - old.Defense) + (better.Culture - old.Culture) + (better.Healing - old.Healing)
				+ 0.05f * static_cast<float>(better.StoreCap - old.StoreCap) + 0.5f * static_cast<float>(better.Workshop.Workers - old.Workshop.Workers)
				+ (better.Workshop.Speed - old.Workshop.Speed) + 0.1f;
		}

		void Stamp(TribeContext& ctx, const std::string& line)
		{
			char t[48];
			std::snprintf(t, sizeof t, "%6.1f ", ctx.Time);
			ctx.Journal.Lines().push_back(std::string(t) + line);
		}
	}

	bool UpgradeCovers(const BuildingDef& better, const BuildingDef& old)
	{
		if (better.Id == old.Id) return false;
		if (!old.Station.empty() && better.Station != old.Station) return false;
		if (!old.Store.empty() && better.Store != old.Store) return false;
		for (const std::string& w : old.Works)
			if (std::find(better.Works.begin(), better.Works.end(), w) == better.Works.end()) return false;
		return better.Shelter >= old.Shelter && better.StoreCap >= old.StoreCap && better.FoodCap >= old.FoodCap && better.Keep <= old.Keep
			&& better.Defense >= old.Defense && better.Healing >= old.Healing && better.Culture >= old.Culture && better.Warmth >= old.Warmth
			&& better.Workshop.Workers >= old.Workshop.Workers;
	}

	bool UpgradesInPlace(const BuildingDef& old) { return old.Shelter == 0 && !KeepsFood(old); }

	std::string UpgradeGains(const BuildingDef& better, const BuildingDef& old)
	{
		std::string out;
		char b[64];
		const auto add = [&](const char* what, float from, float to)
		{
			if (to <= from + 1e-4f) return;
			std::snprintf(b, sizeof b, "%s%s %g -> %g", out.empty() ? "" : ", ", what, static_cast<double>(from), static_cast<double>(to));
			out += b;
		};
		add("defense", old.Defense, better.Defense);
		add("room", static_cast<float>(old.StoreCap), static_cast<float>(better.StoreCap));
		add("workers", static_cast<float>(old.Workshop.Workers), static_cast<float>(better.Workshop.Workers));
		add("speed", old.Workshop.Speed, better.Workshop.Speed);
		add("culture", old.Culture, better.Culture);
		add("healing", old.Healing, better.Healing);
		add("warmth", old.Warmth, better.Warmth);
		return out.empty() ? std::string("the same, sturdier") : out;
	}

	const BuildingDef* BetterInPlace(const std::map<std::string, BuildingDef>& defs, const BuildingDef& old)
	{
		if (!UpgradesInPlace(old)) return nullptr;
		const BuildingDef* best = nullptr;
		for (const auto& [id, def] : defs)
			if (std::find(def.Supersedes.begin(), def.Supersedes.end(), old.Id) != def.Supersedes.end() && UpgradeCovers(def, old)
				&& (!best || Gain(def, old) > Gain(*best, old))) best = &def;
		return best;
	}

	namespace BuildingUpgrades
	{
		namespace
		{
			bool Payable(const TribeContext& ctx, const BuildingDef& def)
			{
				for (const auto& [item, n] : def.TotalNeeds())
				{
					bool from = ctx.Store.Count(item) > 0;
					for (const auto& [kind, node] : ctx.Defs) from = from || node.Item == item;
					if (!from) return false;
				}
				return true;
			}

			// The better building the clan can raise over `old` now (nullptr: none)
			const BuildingDef* BetterNow(const TribeContext& ctx, const BuildingDef& old)
			{
				if (!UpgradesInPlace(old)) return nullptr;
				const BuildingDef* best = nullptr;
				for (const auto& [id, def] : *ctx.World.Buildings)
					if (std::find(def.Supersedes.begin(), def.Supersedes.end(), old.Id) != def.Supersedes.end() && UpgradeCovers(def, old)
						&& ctx.ColonyDo->ClanKnowsBuilding(def) && Payable(ctx, def) && (!best || Gain(def, old) > Gain(*best, old))) best = &def;
				return best;
			}

			bool UnderWay(const TribeContext& ctx)
			{
				const TribePlacedList placed = ctx.Do.Placements();
				for (const TribePlaced& n : placed)
					if (!n.State.Done && !n.Def->Supersedes.empty())
						for (const TribePlaced& o : placed)
							if (o.State.Done && glm::distance(o.Pos, n.Pos) < kSameSpot && UpgradeCovers(*n.Def, *o.Def)) return true;
				return false;
			}
		}

		std::string Start(TribeContext& ctx, const std::string& site)
		{
			if (!ctx.World.Buildings) return "no buildings";
			const TribePlacedList placed = ctx.Do.Placements();
			const TribePlaced* old = nullptr;
			for (const TribePlaced& p : placed) if (p.Name == site) old = &p;
			if (!old) return "no such building";
			if (!old->State.Done) return "it is not built yet";
			const BuildingDef* better = BetterNow(ctx, *old->Def);
			if (!better) return "nothing better is known for it";
			for (const TribePlaced& p : placed)
				if (!p.State.Done && glm::distance(p.Pos, old->Pos) < kSameSpot) return "it is being rebuilt already";
			// on its spot: the old building is not in the way, everything else is
			SitePlacement where;
			where.Camp = ctx.Config.Economy.Camp;
			where.Fire = ctx.HomeDo->FirePos();
			where.SiteRadius = ctx.Config.SiteRadius;
			where.Def = better;
			where.Yaw = old->Yaw;
			for (const TribePlaced& p : placed) if (p.Name != site) where.Others.push_back({ p.Def, p.Pos, p.State.Done });
			const GroundRect mine = BuildingGround(*old->Def, old->Pos, old->Yaw);
			for (const GroundRect& g : ctx.ColonyDo->TakenGround())
				if (glm::distance(g.Centre, mine.Centre) > 0.01f || glm::distance(g.Half, mine.Half) > 0.01f) where.Taken.push_back(g);
			for (const TribeMember& m : ctx.Members)
				if (!m.Dead && m.Body) { const ITribeBody* body = m.Body; where.WaterDepth = [body](const glm::vec2& p) { return body->WaterDepthAt(p); }; break; }
			// (too near the camp or the fire is no reason: the old one stood there)
			if (const std::string why = SiteFits(where, old->Pos); !why.empty() && why.rfind("too near the", 0) != 0) return why;
			const std::string oldName = old->Name;
			const BuildingDef* was = old->Def;
			const glm::vec2 at = old->Pos;
			const float yaw = old->Yaw;
			std::string name;
			if (std::string why = ctx.ColonyDo->StartSite(better->Id, at, &name, yaw); !why.empty()) return why;
			ctx.Journal.Lines().back() += ": " + oldName + " rebuilt as a " + better->Name + " (" + UpgradeGains(*better, *was) + ")";
			return {};
		}

		bool Plan(TribeContext& ctx)
		{
			if (!ctx.World.Buildings || !ctx.Do.HasFire() || !ctx.WorkDo->ToolsReady() || UnderWay(ctx)) return false;
			int open = 0, alive = 0;
			for (const TribePlaced& p : ctx.Do.Placements()) if (!p.State.Done) ++open;
			for (const TribeMember& m : ctx.Members) if (!m.Dead) ++alive;
			if (open >= std::max(1, ctx.Config.Econ.Construction.SitesFor(alive))) return false;
			const TribePlacedList placed = ctx.Do.Placements();
			std::vector<std::pair<float, std::string>> order;   // the biggest gain first, then by name
			for (const TribePlaced& p : placed)
				if (p.State.Done)
					if (const BuildingDef* better = BetterNow(ctx, *p.Def)) order.emplace_back(-Gain(*better, *p.Def), p.Name);
			std::sort(order.begin(), order.end());
			for (const auto& [gain, site] : order)
				if (Start(ctx, site).empty()) return true;
			return false;
		}

		int Finish(TribeContext& ctx)
		{
			if (!ctx.World.Buildings || !ctx.World.Entities || !ctx.World.Gameplay) return 0;
			std::vector<std::pair<std::string, std::string>> down;   // old, new
			{
				const TribePlacedList placed = ctx.Do.Placements();
				for (const TribePlaced& n : placed)
					if (n.State.Done && !n.Def->Supersedes.empty())
						for (const TribePlaced& o : placed)
							if (o.State.Done && &o != &n && glm::distance(o.Pos, n.Pos) < kSameSpot && UpgradesInPlace(*o.Def) && UpgradeCovers(*n.Def, *o.Def)
								&& std::find(n.Def->Supersedes.begin(), n.Def->Supersedes.end(), o.Def->Id) != n.Def->Supersedes.end())
							{
								Stamp(ctx, o.Name + " becomes " + n.Name + ": " + UpgradeGains(*n.Def, *o.Def));
								down.emplace_back(o.Name, n.Name);
							}
			}
			for (const auto& [old, now] : down)
			{
				if (const EntityId e = ctx.World.Entities->FindByName(old); e != NullEntity) ctx.World.Entities->Destroy(e);
				ctx.World.Gameplay->Remove(old);   // (what it held lies by the fire: ClanStores::Reconcile)
			}
			if (!down.empty()) ctx.ColonyDo->ForgetPlacements();
			return static_cast<int>(down.size());
		}
	}
}
