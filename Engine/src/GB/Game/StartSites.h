#pragma once
#include "GB/Game/Exploration.h"
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace GB
{
	struct GeneratedWorld;
	struct SettlementSite;
	struct CharacterWorld;
	struct ResourceGround;
	struct ResourceSpot;

	// T118 (docs GRAFO_TERRENO 14.6): the game on a world whose terrain graph published settlement sites and trails (GeneratedWorld::Settlements,
	// Trails, PathField; GB/World/Settle.h). The clans that start settle on the sites in the order of their Rank, one each, and the camp's ground is
	// the site's levelled platform (PlatformLevel); the clans beyond the sites settle as on any world. The navigation sees a levelled trail as
	// trodden ground. On a world without sites (every generator 1-4 world, a graph that does not publish them) every function here gives what the
	// game did before: no camp, the terrain's height, the undergrowth it was given.

	// The graph's sites as places a clan may settle, best first (the order of Rank). Why says which site it is; Region is -1 (the host sets it).
	std::vector<CampSite> GraphCampSites(const GeneratedWorld& world);

	// The camps of up to `count` starting clans on the graph's sites, in Rank order, skipping a site nearer than `minApart` to a camp already
	// `taken` (a place the player gave). The sites are kept apart by the graph itself (SiteParams::Separation), so they are not checked against
	// each other. Fewer than `count` when the sites run out: the rest is the host's own choice.
	std::vector<glm::vec2> GraphStartCamps(const std::vector<SettlementSite>& sites, int count, const std::vector<glm::vec2>& taken = {}, float minApart = 0.0f);

	// The graph site whose levelled platform holds `at` (within its Radius), or null.
	const SettlementSite* GraphSiteAt(const std::vector<SettlementSite>& sites, const glm::vec2& at);

	// The ground of a camp: the platform's level on a graph site, else the terrain's height there.
	float CampGround(const GeneratedWorld& world, const glm::vec2& at);

	// The undergrowth the navigation should see at x,z (NavConfig::Vegetation): none on a levelled trail (PathField over 0.5, the tread), so the
	// walkers prefer it (NavProfile::VegetationWeight); elsewhere `undergrowth`, as given.
	float TrailUndergrowth(const GeneratedWorld& world, float x, float z, float undergrowth);

	// Where a starting or newly founded clan digs its first well: dry ground clear of trunks and rocks for 1.5 m, by camp + (4, -6). GB.exe and
	// GBSim both call it, so a run has the game's wells.
	glm::vec2 StartWellSpot(const CharacterWorld& ground, const glm::vec2& camp);
	// A new clan's camp at the place it chose (ClanWorld::ChooseHome, a split's place): the nearest spot clear for 2 m.
	glm::vec2 ClanHomeSpot(const CharacterWorld& ground, const glm::vec2& site);

	// ---- D55: is a seed's world playable as the nomad start? (documentation/01_diseno/NIVELES.md)
	// The menu draws a random seed for the nomad preset and throws away the seeds whose world cannot carry the start: fewer graph sites than clans,
	// a camp with no drinkable water within reach of the shore drinking (tribe.shore.maxDistance), or the player's camp with no flint, stone, food
	// or branches near enough. Pure CPU, deterministic; the camps are the graph's sites in Rank order (GraphStartCamps), as GB.exe's `village`
	// and GBSim put the starting clans (the player's clan on Rank 0).
	struct StartViabilityRules
	{
		// The defaults are the measure of seed 5 (the valley was tuned on it, and it is played) with a margin; NIVELES.md gives the table.
		int MinSites = 0;            // the graph's sites the world must publish (0 = one per clan)
		float WaterMax = 75.0f;      // metres from the player's camp to water a member can drink from (depth over DrinkDepth); seed 5: 64
		float OthersWaterMax = 150.0f;   // ... from the other clans' camps (they dig a well when they need it; the graph's SiteParams::WaterMax)
		float DrinkDepth = 0.15f;    // ShoreWater's kDrinkDepth: a wet meadow is not water to drink
		float WaterSearch = 300.0f;  // the farthest the water is looked for (what the measure prints beyond this is "none")
		// the player's camp (and every camp with ResourcesAllClans): the nearest node of each list, in metres
		float FlintMax = 1000.0f;    // seed 5: 791 (no flint near: the band prospects for it)
		float StoneMax = 125.0f;     // seed 5: 99 (a rock of the world or a stone node)
		float FoodMax = 50.0f;       // seed 5: 16
		float FoodRadius = 80.0f;    // ... and at least FoodMin food nodes within FoodRadius (seed 5: 16)
		int FoodMin = 8;
		float WoodMax = 40.0f;       // seed 5: 11
		bool ResourcesAllClans = false;
		bool RocksAreStone = true;   // a rock of the world is stone (Quarrying turns it into a node when wanted)
		std::vector<std::string> Flint{ "flint_outcrop" };
		std::vector<std::string> Stone{ "loose_stones", "rock", "rock_small", "boulder", "rock_pile" };
		std::vector<std::string> Food{ "berry_bush", "root_patch", "nut_tree", "mushroom_ring", "wild_greens", "bird_nest", "oak_acorns", "bee_tree", "tree_acorns", "tree_nuts" };
		std::vector<std::string> Wood{ "young_tree", "fallen_branch", "dead_wood" };   // branches by hand (no axe on day 1)
	};
	// Reads a "viability" object (the keys of the struct in camelCase: minSites, waterMax, drinkDepth, waterSearch, flintMax, stoneMax, foodMax,
	// foodRadius, foodMin, woodMax, resourcesAllClans, rocksAreStone, flint, stone, food, wood); a missing key keeps its default. `json` may be the
	// object itself or a document holding it under "viability" (assets/data/presets.json). "" or what is wrong; `out` is unchanged on a mistake.
	std::string ParseStartViabilityRules(const std::string& json, StartViabilityRules& out);

	// What a starting camp has around it (metres; a value over the search, 1e9, means none on the map).
	struct StartReach
	{
		glm::vec2 Camp{ 0.0f };
		int Site = -1;               // the graph site's Rank
		float SiteWater = 0.0f;      // the graph's own measure (SettlementSite::WaterDistance: the low resolution check)
		float Water = 1e9f, Flint = 1e9f, Stone = 1e9f, Food = 1e9f, Wood = 1e9f;
		int FoodNear = 0;            // food nodes within FoodRadius
	};
	// The camps of `clans` starting clans on the world's graph sites, measured. Fewer than `clans` when the sites run out.
	std::vector<StartReach> MeasureStarts(const GeneratedWorld& world, const std::vector<ResourceSpot>& nodes, int clans, const StartViabilityRules& rules = {});
	// The same over any ground (a test's): `rocks` are the world's rocks (stone when RocksAreStone).
	std::vector<StartReach> MeasureStarts(const std::vector<SettlementSite>& sites, const ResourceGround& ground, const std::vector<glm::vec2>& rocks,
		const std::vector<ResourceSpot>& nodes, int clans, const StartViabilityRules& rules = {});
	// "" when the measured starts are playable, else the first reason, in English ("only 2 graph sites for 3 clans", "camp 1 (site 0): no
	// drinkable water within 55 m (72 m)", "camp 1 (site 0): no flint within 250 m (none)").
	std::string JudgeStarts(const std::vector<StartReach>& starts, int sites, int clans, const StartViabilityRules& rules = {});
	// After the whole world is built (the menu calls it after FinishWorldBuild, with the wild nodes it planted): MeasureStarts + JudgeStarts.
	std::string StartViability(const GeneratedWorld& world, const std::vector<ResourceSpot>& nodes, int clans, const StartViabilityRules& rules = {});
	// The part the graph alone can answer (its sites, before the trees, the rocks and the nodes): enough sites, and each camp's site within
	// WaterMax of the water by the graph's own measure (SettlementSite::WaterDistance). A seed this refuses is refused by StartViability too
	// (when the graph's measure agrees with the baked water); one it passes still needs the full check.
	std::string StartSitesViability(const std::vector<SettlementSite>& sites, int clans, const StartViabilityRules& rules = {});
}
