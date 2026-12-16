#pragma once
#include "GB/Game/Nomads.h"
#include "GB/Gameplay/Items.h"
#include "GB/World/Plan/PlanChunks.h"
#include "GB/World/Plan/WorldPlan.h"
#include "GB/World/WorldGen.h"
#include <map>
#include <string>
#include <vector>

namespace GB
{
	// The bridge between the two levels of detail (H2 of the plan of 2026-12-08): the abstract world of the nomad phase (the plan, its summary
	// and the bands of NomadWorld) and the full simulation of one clan on a local map (the generator of WorldGen.h, the Tribe and its members:
	// GB/Game/SimQA.h, the editor's play mode). When a band settles, the place it chose becomes a local map made by the existing generator,
	// fed by what the plan says there: the biome and the climate (the type of world and how wooded it is), the river and the lake, and the
	// ground (the resource nodes of the content grow richer where the plan holds their material and grow scarce, or not at all for the ores,
	// where it does not). The band becomes the clan: its people, its stores and the techniques it learned on the way.
	//
	// The far clans stay abstract (NomadWorld keeps running them); the settled one is marked detailed there (NomadWorld::SetDetailed) and its
	// numbers come back from the full simulation (SyncDetailed), so both levels keep one state.

	struct LocalWorldSpec
	{
		WorldDesc Desc;                     // the local map (its seed comes from the plan's and the place)
		glm::vec2 Site{ 0.0f };             // where on the plan (world metres)
		std::string Biome;                  // the plan's biome there (catalogue id: "temperate_forest", "taiga"...)
		float Temperature = 0.0f;           // yearly mean, degrees C
		float WinterTemperature = 0.0f, SummerTemperature = 0.0f;
		float Precipitation = 0.0f;         // mm a year
		float Fertility = 0.0f;             // 0..1, the mean over the map
		MaterialMask Materials = 0;         // what the land the village works holds (3 km around, or the map if larger)
		bool Coast = false;                 // the sea within the map
	};

	// The local map for a site of the plan: `size` metres a side (the generator's), `tiles` a side (WorldDesc::Tiles).
	LocalWorldSpec LocalWorldFor(const WorldPlan& plan, const WorldBiomeCatalog& catalog, glm::vec2 site, float size = 360.0f, int tiles = 1);

	// The plan's own ground for the map (WorldDesc::Ground: its relief, rivers, lakes, sea, biomes and groves, GB/World/Plan/PlanChunks.h)
	// instead of the generator's terrain for the type: cut from the plan at the site, Extent() metres a side, at the desc's samples. Some
	// tenths of a second for a 360 m map (it runs on GB/Core/Jobs.h). The map is a continent: the climate zones of the plan's biomes choose its trees, rocks, grass and air.
	// (`village`: what villages made of the ground there, PlanWorld.h's PlanVillageGround: laid on it before the trees are counted)
	struct PlanVillageGround;
	void UsePlanGround(LocalWorldSpec& spec, const WorldPlan& plan, const WorldBiomeCatalog& catalog, const PlanVillageGround* village = nullptr);
	// A plan map's ground made again from its desc (a saved game): the plan of PlanSeed and PlanKm, the map at NoiseOrigin, as UsePlanGround
	// made it. "" or why not (no plan in the desc).
	std::string RestorePlanGround(WorldDesc& desc, const WorldBiomeCatalog& catalog);

	// The content's resource nodes as the local ground holds them: the nodes of a material the plan has there grow in more zones and more
	// thickly; those of a material it lacks grow in one small zone at most (clay, flint, reeds, sand, wild grain: a trace a clan can still
	// find) or not at all (the ores, coal and salt: a clan must trade for them or go where they are). Nodes of no material are kept as they are.
	std::map<std::string, ResourceNodeDef> NodesForGround(const std::map<std::string, ResourceNodeDef>& nodes, MaterialMask present);

	// The clan a band becomes: how many members (the full simulation is capped: it simulates each of them), the techniques it knows (the
	// first ones of the tech tree every clan knows, and those the band learned) and the days of food it carries.
	struct SettlerSeed
	{
		std::string Name;
		int Members = 0;
		float People = 0.0f;                // the band's people (Members stand for them)
		float FoodDays = 0.0f;
		std::vector<std::string> Know;      // tech ids
	};
	SettlerSeed SettlersOf(const Band& band, int maxMembers = 12);
	// The same with the technologies of the ages it has reached on the large map (alloying...: NomadParams::Ages), so the clan played in full
	// starts in the age its village had reached.
	SettlerSeed SettlersOf(const NomadWorld& world, const Band& band, int maxMembers = 12);

	// The GBSim arguments that run the full simulation of a settled band (GBSim's --from-plan): what the nomad phase hands over.
	std::string HandoffArgs(const WorldPlanDesc& plan, const Band& band, const SettlerSeed& seed, int days);
}
