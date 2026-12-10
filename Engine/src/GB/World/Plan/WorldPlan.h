#pragma once
#include <cmath>
#include "GB/World/Plan/WorldBiomes.h"
#include <cstdint>
#include <glm/glm.hpp>
#include <array>
#include <string>
#include <vector>

namespace GB
{
	// The plan of a large world (tens to hundreds of kilometres a side): the WORLD scale of the generator v5 (docs: the architecture review of
	// 2026-12-08). One coarse grid over the whole world, made once from the seed: the continents and the ranges, the climate (the temperature
	// by latitude and height, the rain the prevailing wind brings and the mountains wring out of it), the drainage of the whole land (the
	// rivers and the lakes, ComputeDrainage) and the ecological biome of every cell (WorldBiomes.h). The regional summary (RegionSummary.h) and
	// the abstract simulation of the tribes read it; the detail of the ground (regions at 8 m, chunks at 1 m) will refine it later, never
	// recompute it.
	//
	// A pure function of the description and the catalogue: the same seed gives the same plan, bit for bit, on the same platform.

	enum class WorldWater : uint8_t { None, Ocean, Lake, River };
	inline constexpr uint8_t kNoBiome = 255;   // the biome of a cell under water (sea, lake)

	// What the ground of a cell holds that a clan can find and use, from a simple geology (the river plains, the chalk, the ranges, the dry
	// pans...). Each one names the item and the resource node of the era-1 content it stands for (assets/data/items, nodes.json), so a local
	// map made from the plan places those nodes where the plan says (H2).
	enum class WorldMaterial : uint8_t { Clay, Flint, Stone, Salt, Reed, Sand, Copper, Tin, Iron, Coal, WildGrain, Count };
	inline constexpr int kWorldMaterialCount = static_cast<int>(WorldMaterial::Count);
	using MaterialMask = uint16_t;
	inline constexpr MaterialMask MaterialBit(WorldMaterial m) { return static_cast<MaterialMask>(1u << static_cast<unsigned>(m)); }
	const char* WorldMaterialItem(WorldMaterial m);   // "clay", "flint", "copper_ore", "grain"...
	const char* WorldMaterialNode(WorldMaterial m);   // "clay_bank", "flint_outcrop", "copper_vein", "wild_grain"...
	const char* WorldMaterialName(WorldMaterial m);   // English, for logs and reports: "clay", "copper", "wild grain"

	// One isolated population of a lineage (WorldBiomeCatalog::Lineages): the lineage where it lives within one of the world's population
	// regions (a Voronoi cell of WorldBiomeCatalog::PopulationScale), grown apart by the climate of the cells it holds and by chance.
	inline constexpr uint16_t kNoPopulation = 0xffff;
	struct WorldPopulation
	{
		uint16_t Lineage = 0;                 // catalogue index
		uint16_t Region = 0;
		uint32_t Cells = 0;
		float Temperature = 0.0f, Precipitation = 0.0f;   // the means over its cells
		float Size = 1.0f;                    // against the lineage's usual (grain: how well the climate suits it, 0..1)
		float Fat = 0.0f;
		float Nutrition = 1.0f;               // what a kill, a catch or a harvest gives, against the biome's yield
	};

	struct WorldPlanDesc
	{
		uint32_t Seed = 1;
		float Size = 256000.0f;               // metres a side
		float Cell = 256.0f;                  // metres between the centres of two cells
		// Land and relief
		float LandShare = 0.6f;               // part of the world above the sea (the sea level is set to give it)
		float ContinentScale = 80000.0f;      // metres of the broad shapes of the land
		float MountainScale = 26000.0f;       // metres between two ridges of a range
		float MountainHeight = 2800.0f;       // metres a range can rise over the lowland
		float MountainBelt = 0.56f;           // 0..1: the higher, the fewer and thinner the mountain belts
		float LowlandHeight = 420.0f;         // metres the inland plains rise to
		float SeaDepth = 2400.0f;
		// Climate: the temperature goes from ColdEdge at the north edge (-z) to WarmEdge at the south one (+z) at sea level
		float ColdEdge = -11.0f, WarmEdge = 29.0f;   // degrees C, yearly mean
		float TemperatureNoise = 4.5f;        // degrees the broad patches move it
		float Lapse = 6.5f;                   // degrees colder per 1000 m of height
		float MaxRain = 2600.0f;              // mm a year on a windward coast
		float InlandDecay = 380000.0f;        // metres inland over which the wind loses most of its water on flat land
		float Orographic = 0.55f;             // how much of the wind's water a 1000 m climb of the broad relief wrings out (e^-x)
		float UpslopeRain = 14.0f;            // extra rain per unit of upslope gradient (a windward slope is wetter)
		float TradeWindsAbove = 21.0f;        // where the sea-level mean is warmer, the wind comes from the east (trade winds); else from the west
		float DryBelt = 22.0f, DryBeltWidth = 4.0f, DryBeltStrength = 0.6f;   // the subtropical dry belt, by sea-level temperature
		// Water
		float RiverArea = 80.0f;              // km2 of drainage (weighted by the rain, relative to 1000 mm) that make a river
		float LakeDepth = 3.0f;               // metres a hollow must fill to be a lake
		float MaxLakeDepth = 30.0f;           // metres a lake stands at most over the lowest point of its basin
		float LakeRain = 320.0f;              // mm: drier than this, a hollow without a river stays a dry pan
		// Regions (RegionSummary.h)
		int RegionCells = 16;                 // cells a side of a region (16 x 256 m = 4 km)
	};

	struct WorldPlan
	{
		WorldPlanDesc Desc;
		uint32_t N = 0;                       // cells a side
		glm::vec2 Min{ 0.0f };                // world x, z of the corner of cell (0, 0)
		float SeaLevel = 0.0f;                // (0: heights are above the sea)
		// N * N, row major (index = j * N + i), j along z
		std::vector<float> Height;            // metres above the sea (negative under it)
		std::vector<float> Temperature;       // degrees C, yearly mean
		std::vector<float> Precipitation;     // mm a year
		std::vector<float> Slope;             // degrees
		std::vector<float> Flow;              // km2 that drain through the cell, weighted by the rain (relative to 1000 mm)
		std::vector<float> Wetness;           // 0..1
		std::vector<float> Coast;             // metres to the sea
		std::vector<float> FreshWater;        // metres to a river or a lake
		std::vector<uint8_t> Water;           // WorldWater
		std::vector<float> WaterLevel;        // metres: the surface of a lake (its basin's), 0 at sea, the ground elsewhere (H6: the chunks fill lakes to it)
		std::vector<uint8_t> Biome, Biome2;   // WorldBiomeCatalog indices (kNoBiome under water)
		std::vector<uint8_t> BiomeWeight;     // how much of Biome, 0..255 (the rest is Biome2)
		std::vector<uint8_t> BiomeZones;      // per catalogue biome: its ClimateZone (the chunks and the local maps read it without the catalogue)
		std::vector<MaterialMask> Materials;  // WorldMaterial bits (land only)
		std::vector<float> Fertility;         // 0..1: how well crops would grow (rain, warmth, flatness, river silt; 0 under water)
		// H4: the populations of the lineages, and in each cell, by LineageKind, the population there that gives most (kNoPopulation: none)
		std::vector<WorldPopulation> Populations;
		std::array<std::vector<uint16_t>, kLineageKindCount> Life;
		// What a kind gives in a cell against the biome's yield (1 where no lineage of that kind lives).
		float LifeQuality(LineageKind kind, size_t index) const;
		// "ciervo grande de taiga": the lineage's name with its size and fat, and its biome (catalogue names)
		std::string PopulationName(const WorldBiomeCatalog& catalog, uint16_t population) const;

		size_t Index(uint32_t i, uint32_t j) const { return static_cast<size_t>(j) * N + i; }
		float CellArea() const { return Desc.Cell * Desc.Cell * 1e-6f; }   // km2
		glm::vec2 CellCentre(uint32_t i, uint32_t j) const { return Min + (glm::vec2(static_cast<float>(i), static_cast<float>(j)) + 0.5f) * Desc.Cell; }
		bool CellOf(float x, float z, uint32_t& i, uint32_t& j) const;   // false outside the world
		WorldEnv EnvAt(size_t index) const;
		// Land km2 of each biome (by Biome, the dominant one), indexed like the catalogue.
		std::vector<float> BiomeAreas(size_t biomeCount) const;
	};

	// A world smaller than the default 256 km keeps the shapes of the large one: its continents and ranges scale with its Size (GBSim's
	// --world-lab, --nomads and --from-plan all make their plans this way, so a seed and a size name the same world in all three).
	inline void ScalePlanShapes(WorldPlanDesc& desc)
	{
		const float scale = desc.Size / 256000.0f;
		desc.ContinentScale *= scale < 0.35f ? 0.35f : (scale > 1.0f ? 1.0f : scale);
		desc.MountainScale *= scale < 0.5f ? 0.5f : (scale > 1.0f ? 1.0f : scale);
		// a small world is a continent in little: the wind dries over its width as over a big one's (else no desert inland), and the
		// rivers that gather its smaller basins wet its lowlands as much (else hardly a marsh)
		desc.InlandDecay *= scale < 0.25f ? 0.125f : (scale > 1.0f ? 1.0f : scale * std::sqrt(scale));   // (a little faster than the size)
		desc.RiverArea *= scale < 0.25f ? 0.25f : (scale > 1.0f ? 1.0f : scale);
	}

	WorldPlan BuildWorldPlan(const WorldPlanDesc& desc, const WorldBiomeCatalog& catalog);
	// A fingerprint of every field (the determinism tests).
	uint64_t WorldPlanHash(const WorldPlan& plan);
}
