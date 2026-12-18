#include "GB/Game/ClanCampfire.h"
#include "GB/Game/ClanJournal.h"
#include "GB/Game/TribeContext.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/GameplayWorld.h"
#include "GB/Scene/Entity.h"
#include <cstdio>

namespace GB
{
	namespace ClanCampfire
	{
		namespace
		{
			constexpr float kOn = 0.5f;   // metres between a campfire and the fire for the fire to be on it
		}

		const BuildingDef* Def(const std::map<std::string, BuildingDef>* defs)
		{
			if (!defs) return nullptr;
			for (const auto& [id, def] : *defs) if (def.Fire) return &def;
			return nullptr;
		}

		const TribePlaced* ToLight(const std::vector<TribePlaced>& placed, bool hasFire, const glm::vec2& firePos)
		{
			const TribePlaced* out = nullptr;
			for (const TribePlaced& p : placed)
			{
				if (!p.Def || !p.Def->Fire || !p.State.Done) continue;
				if (hasFire && glm::distance(p.Pos, firePos) < kOn) return nullptr;   // the fire burns on a standing one: nothing to do
				out = &p;
			}
			return out;
		}

		int PullDown(TribeContext& ctx, const glm::vec2* keep)
		{
			if (!ctx.World.Entities || !ctx.World.Gameplay) return 0;
			std::vector<std::pair<std::string, bool>> down;   // name, done
			for (const TribePlaced& p : ctx.Do.Placements())
				if (p.Def && p.Def->Fire && !(keep && glm::distance(p.Pos, *keep) < kOn)) down.emplace_back(p.Name, p.State.Done);
			for (const auto& [name, done] : down)
			{
				if (!done && ctx.HouseDo && ctx.HouseDo->CancelSite(name, nullptr).empty()) continue;   // (a site: what was brought goes back)
				if (const EntityId e = ctx.World.Entities->FindByName(name); e != NullEntity) ctx.World.Entities->Destroy(e);
				ctx.World.Gameplay->Remove(name);
				char t[48];
				std::snprintf(t, sizeof t, "%6.1f ", ctx.Time);
				ctx.Journal.Lines().push_back(std::string(t) + name + " is left cold: the clan's fire burns elsewhere");
			}
			if (!down.empty() && ctx.ColonyDo) ctx.ColonyDo->ForgetPlacements();
			return static_cast<int>(down.size());
		}

		bool Begun(const std::vector<TribeSettlementSite>& sites, const std::map<std::string, BuildingDef>* defs)
		{
			const BuildingDef* def = Def(defs);
			if (!def) return false;
			for (const TribeSettlementSite& s : sites)
				if (!s.State.Done && (s.Building == def->Name || s.Building == def->Id)) return true;
			return false;
		}
	}
}
