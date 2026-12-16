#pragma once
#include "GB/World/Biome.h"
#include "GB/World/Climate.h"
#include "GB/World/Habitat.h"
#include "GB/World/Rocks.h"
#include "GB/World/Settle.h"
#include "GB/World/Terrain.h"
#include "GB/World/Trees.h"
#include "GB/World/WorldGenVersion.h"
#include "GB/World/Graph/TerrainGraph.h"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace GB
{
	struct PlanLocalGround;   // GB/World/Plan/PlanChunks.h

	// Island: an island in the sea (generator 4 and later: island_shape and sea in its graph; older generators build it as Temperate).
	// Continent: one map across climates (GB/World/Climate.h): temperate woods and meadows, cold taiga, dry steppe, with mixed bands between them.
	enum class WorldType { Temperate, Alpine, Desert, Island, Archipelago, Continent };
	inline constexpr int kWorldTypeCount = 6;
	// An island or an archipelago: a world in the sea (its coast, beaches, reef, palms and sea life).
	inline bool IsSeaWorld(WorldType type) { return type == WorldType::Island || type == WorldType::Archipelago; }
	// The lower-case name of a type ("temperate", "alpine", "desert", "island", "archipelago", "continent"): saves, presets and commands use it.
	inline const char* WorldTypeName(WorldType type)
	{
		switch (type)
		{
		case WorldType::Alpine: return "alpine";
		case WorldType::Desert: return "desert";
		case WorldType::Island: return "island";
		case WorldType::Archipelago: return "archipelago";
		case WorldType::Continent: return "continent";
		default: return "temperate";
		}
	}
	// The type of a lower-case name; false (and `type` untouched) for an unknown one.
	inline bool ParseWorldType(const std::string& name, WorldType& type)
	{
		for (int k = 0; k < kWorldTypeCount; ++k)
			if (name == WorldTypeName(static_cast<WorldType>(k))) { type = static_cast<WorldType>(k); return true; }
		return false;
	}

	struct WorldDesc
	{
		WorldType Type = WorldType::Temperate;
		uint32_t Seed = 1;
		// Which generator makes the world (WorldGenVersion.h): a new world uses the newest; a saved one keeps the version it was made with, so the
		// same seed gives it the same trees and rocks forever.
		uint32_t GeneratorVersion = kWorldGeneratorLatest;
		float Size = 360.0f;
		uint32_t Resolution = 641;
		// A map of a large world's plan (SettleBridge's UsePlanGround): where its centre lies on the plan and one seed for every map of it. The
		// ground's visual noises (the tint, the surface maps' patches and mottling) read at the plan's position with that seed, so the chunks
		// and the map played among them continue one another. Zero: the map's own (every other world).
		glm::vec2 NoiseOrigin{ 0.0f };
		uint32_t NoiseSeed = 0;
		// ... and which plan (its seed and size, km; 0 km = no plan): a saved game makes its ground again from these and NoiseOrigin, its site
		// (SettleBridge's RestorePlanGround). Ground itself is not saved.
		uint32_t PlanSeed = 0;
		float PlanKm = 0.0f;
		bool River = true;               // a river from the high ground down to the lake (or across the map)
		bool Lake = true;                // a lake in the lowest basin
		// Hydraulic erosion (GB::HydraulicErosion, GB/World/Erosion.h) carved into the hills after the lake and river, before anything reads the
		// terrain (biomes, spawn, trees, rocks all see the eroded ground). Deterministic for a seed; off for Desert (there is no water to carve with).
		bool Erosion = true;
		// Render-mesh refinement by curvature (Terrain::FlagDetailCells, HillParams/DuneParams::DetailThreshold): metres a flat quad may miss
		// the smooth surface before it is split. Smaller = more detail (and more vertices); <= 0 = off (water-shore refinement only).
		float MeshDetail = 0.08f;
		float ForestAmount = 0.55f;      // 0..1: share of the land covered by forest
		int TreeBudget = 420;            // most trees placed (per tile)
		int RockBudget = 70;             // (per tile)
		// H16, a bigger world: tiles per side (1..4). The world is then Tiles x Tiles maps of Size metres made by the same generator AS ONE (one
		// heightmap of (Resolution - 1) x Tiles + 1 samples, the budgets x Tiles^2), so it is seamless at the borders by construction; GPU meshes
		// and navigation can still be cut by tile (WorldTiles.h). 1, the default, is exactly the world of before. One lake and one river per world.
		int Tiles = 1;
		std::shared_ptr<const TerrainGraph> TerrainGraphDefinition;
		// The node-by-node memo of the graph's evaluation (GB/World/Graph/TerrainGraphCache.h): the editor keeps one across regenerations so a
		// parameter change only runs that node and what depends on it. Null = every node runs. It never changes the world: a reused output is
		// the output the node would give again.
		std::shared_ptr<TerrainGraphCache> GraphCache;
		// The ground cut from a world plan (GB/World/Plan/PlanChunks.h, BuildPlanLocalGround: a settled clan's map, GB/Game/SettleBridge.h): its
		// relief, lakes, sea and rivers, and the biomes and groves it places by, instead of the generator's own terrain (no graph, no erosion).
		// Its Size must be Extent(). Not saved: whoever made it keeps the plan and the site to make it again.
		std::shared_ptr<const PlanLocalGround> Ground;
		float Extent() const { return Size * static_cast<float>(Tiles < 1 ? 1 : Tiles); }   // metres per side of the whole world
	};

	struct RockPlacement
	{
		int Variant = 0;
		glm::vec3 Position{ 0.0f };
		float Yaw = 0.0f;
		float Scale = 1.0f;
	};

	// The biomes and the distance to the water of a world, baked on a regular grid when it is generated. The grass, the resource planner and the
	// AI ask for the biome thousands of times; reading a cell is much cheaper than measuring the river, the normal and the moisture noise each time.
	struct BiomeMap
	{
		glm::vec2 Min{ 0.0f };           // world x,z of sample (0, 0)
		float Cell = 1.0f;               // meters between samples
		int N = 0;                       // samples per side (0 = not baked)
		std::vector<uint8_t> Biomes;     // Biome of each sample, row by row (z), N * N
		// Meters from each sample to the nearest water sample (lake or river): 0 in the water, 1e9 on a map without water. A true Euclidean
		// distance transform of the water, so the banks of a winding river and of an irregular lake shore are measured as they are.
		std::vector<float> WaterDistance;
		// Cover of ground plants (0..1) at each sample: the density of the biome blurred over a few metres, so the grass fades from one zone to the next.
		// Empty on a map without it (the desert).
		std::vector<float> Grass;

		bool Empty() const { return N == 0; }
		size_t Nearest(float x, float z) const;          // index of the sample nearest to a point (clamped to the map)
		glm::vec2 SamplePosition(int i, int j) const { return Min + glm::vec2(static_cast<float>(i), static_cast<float>(j)) * Cell; }
		float WaterDistanceAt(float x, float z) const;   // bilinear between the samples
		float GrassAt(float x, float z) const;           // bilinear between the samples (needs Grass)
	};

	// A whole generated map: terrain with lake and river, biome classification, and the placement of trees and
	// rocks following the biomes. The recipes list the species/rock variants the placements refer to.
	struct GeneratedWorld
	{
		WorldDesc Desc;
		std::unique_ptr<Terrain> TerrainPtr;       // may be moved out; the queries keep working through TerrainRef while it lives
		const Terrain* TerrainRef = nullptr;
		HillParams Hills;
		std::vector<TreeParams> TreeRecipes;
		std::vector<std::string> TreeSpeciesIds;   // the species of each recipe (GB/World/TreeLibrary.h: "oak", "spruce"...; a graph's palette entry)
		std::vector<TreePlacement> Trees;          // Variant indexes TreeRecipes
		// The undergrowth (visual only: not wood, not obstacles, not entities): shrubs under the trees and at the wood's edge, fallen trunks
		// and stumps on the forest floor. Variant indexes UndergrowthRecipes (TreeParams: saplings, FallenTrunk, Stump).
		std::vector<TreeParams> UndergrowthRecipes;
		std::vector<TreePlacement> Undergrowth;
		std::vector<RockParams> RockRecipes;
		// The kind of stone of each rock recipe ("limestone", "granite", "marble"...: rocks.json "stone"; "" = none named): the stone provinces of
		// the world (rocks.json "geology") give its rocks other recipes in patches, and a rock quarried gives its stone (GB/Game/Quarrying.h).
		std::vector<std::string> RockStoneIds;
		std::vector<RockPlacement> Rocks;          // Variant indexes RockRecipes
		float SnowLine = 1e9f;                     // world height above which it is snowy
		glm::vec2 Spawn{ 0.0f };                   // a flat, dry place near the middle
		BiomeMap Maps;                             // baked biomes and distance to the water (see BiomeMap)
		// What a terrain graph published as "biome" (GB::Biome ids) and "moisture" (0..1): empty when the world has no graph or it published
		// neither; then the biome is measured and the moisture is a noise.
		TgField BiomeField;
		TgField MoistureField;
		// The soil's fertility (0..1) the graph published as "fertility" (the "fertility" node, Nodes/SoilNodes.h); empty without it (FertilityAt
		// then makes one up from the biome, the moisture and the water).
		TgField FertilityField;
		// A continent's climate (the "climate" node, GB/World/Climate.h): "temperature", "zone_variant" and "zone_<name>" of each ClimateZone
		// (indexed by it) as the graph published them. Empty on every other world: ClimateAt then answers temperate everywhere.
		TgField TemperatureField;
		TgField VariantField;
		std::array<TgField, kClimateZoneCount> ZoneFields;
		bool HasClimate() const { return ZoneFields[0].N > 1; }
		// Where to settle and the trails, when the graph published them (settlement_sites, route_network, path_grade: GB/World/Settle.h): the
		// output "settlements" (the sites, best first: Rank 0 is the first choice, with their platform level), "trails" with "trail_info"
		// (polylines of the levelled ground, what they join), "fords", and the "path" mask (1 on a tread, 0..1 at its edge) in PathField, for a
		// material layer. Empty on a world whose graph has none of them: every world of before.
		std::vector<SettlementSite> Settlements;
		std::vector<Trail> Trails;
		std::vector<Ford> Fords;
		TgField PathField;

		// The biome at a point: the baked map's nearest sample (ComputeBiome before the map is baked).
		Biome BiomeAt(float x, float z) const;
		// The biome measured at a point (river distance, slope, moisture): what the map bakes, and what generator 1 placed its trees and rocks with.
		Biome ComputeBiome(float x, float z) const;
		// Meters to the lake or the river (0 in the water; large when there is none), from the baked map.
		float WaterDistanceAt(float x, float z) const;
		// 0..1 coverage of ground plants (grass) per biome.
		float GrassDensityAt(float x, float z) const;
		float MoistureAt(float x, float z) const;  // 0..1 noise field (forest clumps)
		// 0..1: how rich the soil is: how lush the grass grows and what a field's plots start with (GB/Gameplay/Farming.h, Tribe::SetSoil).
		float FertilityAt(float x, float z) const;
		// The climate at a point: its temperature (0 cold .. 1 hot), its zones' weights (they sum to 1) and its variant.
		ClimateSample ClimateAt(float x, float z) const;
		// What the habitats ask of a spot (GB/World/Habitat.h): its biome, its climate and the metres to the water (the slope is left to the asker).
		// The probe holds a pointer to this world: it must outlive it.
		HabitatProbe Probe() const;
		// Share of the map of each biome (sampled), indexed by Biome.
		std::vector<float> BiomeShares(int samples = 48) const;
	};

	class WorldGenerator
	{
	public:
		// Pure CPU (no OpenGL, no window): the heights, the lake and river, the baked biome map and the placement of trees and rocks. The terrain
		// has no mesh nor textures yet (PrepareRenderData). What the headless tests, the save baseline and a simulation without a window use.
		static GeneratedWorld GenerateData(const WorldDesc& desc);
		// The CPU half of the terrain's drawing (Terrain::PrepareRenderData: the refined mesh, the images of its textures), still with no OpenGL.
		// The upload is GB/Renderer/TerrainGpu.h's, made by whoever draws the world. Call it before moving TerrainPtr out.
		static void PrepareRenderData(GeneratedWorld& world);
		// GenerateData + PrepareRenderData.
		static GeneratedWorld Generate(const WorldDesc& desc);
	};

	// T84 (docs/GRAFO_TERRENO.md 12.7): a world's own terrain graph as a saved game keeps it (Save::WorldParams::TerrainGraph), the compact JSON of
	// TerrainGraphToJsonCompact; "" when the world has none (generator 4 then makes its graph from the WorldDesc).
	std::string WorldGraphJson(const WorldDesc& desc);
	// Sets desc.TerrainGraphDefinition from that text ("" = none, the generator's own world). "" when done; otherwise why not (the text is not a graph,
	// or the graph has errors against the default node registry) and `desc` is left as it was: a world must not be built from a graph that would
	// fail and fall back to another generator.
	std::string SetWorldGraphJson(WorldDesc& desc, const std::string& json);
	// The world's graph (its own, or generator 4's from the WorldDesc) evaluated exactly as GenerateData evaluates it -- the same context and
	// height_input fields, through desc.GraphCache -- and nothing more: no terrain, biomes nor placement. The editor's quick preview runs it at a
	// low Resolution while a graph is being edited.
	bool EvaluateWorldGraph(const WorldDesc& desc, TgResult& result, std::string& error);
	// The graph generator 4 makes for a WorldDesc that has none of its own (MakeWorldGraph with the options the WorldDesc asks for): what a tool
	// starts from to try new nodes on the world `generate` builds (the terrain probe of TERRENO_V5).
	TerrainGraph WorldGraphFor(const WorldDesc& desc);
}
