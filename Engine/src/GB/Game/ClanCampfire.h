#pragma once
#include "GB/Game/TribeTypes.h"
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <vector>

// D116: the clan's campfire is a building the clan raises like any other (BuildingDef::Fire: the "campfire" of buildings.json, two branches).
// Once it stands the clan's fire (the fire pit interactive, Tribe::BuildFire) is lit on it and the camp gathers round it: the camp's centre moves
// so that the fire stands there (Tribe::FirePos), where the clan sleeps, eats and meets. A clan has one: a new one that stands takes the fire,
// and the old one comes down; a camp that moves (Tribe::MoveCamp) leaves its campfire behind, and the fire goes out. The planner wants one first
// while a clan of the AI has no fire (PlanBuildingNeeds, SettlementFacts::HasFire); the player's clan places its own (D94: nothing for it).
// A content with no such building keeps the old way: the "fire" job lights the fire at the camp from the store's wood and stone.
namespace GB
{
	struct BuildingDef;
	struct TribeContext;

	namespace ClanCampfire
	{
		// The first (by id) building of `defs` that is a campfire; null: none.
		const BuildingDef* Def(const std::map<std::string, BuildingDef>* defs);
		// The campfire whose fire is to be lit now: a standing one the fire is not on (no fire, or the fire elsewhere). Of several, the last in
		// the list (the newest site). Null: none.
		const TribePlaced* ToLight(const std::vector<TribePlaced>& placed, bool hasFire, const glm::vec2& firePos);
		// Pulls down every campfire of the clan, standing or begun, but the one at `keep` (null: all): a site's materials go back to the store,
		// a standing one is gone. Returns how many came down.
		int PullDown(TribeContext& ctx, const glm::vec2* keep);
		// Whether the clan has a campfire site not finished yet (the Fire line of the colony's summary).
		bool Begun(const std::vector<TribeSettlementSite>& sites, const std::map<std::string, BuildingDef>* defs);
	}
}
