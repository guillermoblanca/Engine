#pragma once
#include "GB/World/Plan/WorldPlan.h"
#include <array>
#include <cstdint>
#include <vector>

namespace GB
{
	// The compact summary of a region of a large world (the REGION scale's summary, the architecture review of 2026-12-08): what the abstract
	// simulation of hundreds of tribes needs, and nothing that only a rendered chunk needs. One record per cell of the plan (256 m): the biomes,
	// the water, the climate, what the cell gives season by season (food from plants, game and fish, firewood) and what crossing it costs.
	// A region is RegionCells x RegionCells cells (4 km by default).
	//
	// BuildRegionSummary is a pure function of the plan, the catalogue and the region's key: a region never reads another one, so they can be
	// built in any order, apart or together, and give the same bits (tests/world_plan_test.cpp).

	struct RegionKey
	{
		int32_t X = 0, Z = 0;
		bool operator==(const RegionKey&) const = default;
	};

	struct SummaryCell
	{
		uint8_t Biome = kNoBiome, Biome2 = kNoBiome;
		uint8_t BiomeWeight = 255;            // how much of Biome, 0..255
		WorldWater Water = WorldWater::None;
		MaterialMask Materials = 0;           // WorldMaterial bits
		uint16_t Unused = 0;                  // keeps the record free of padding (WorldSummary::Hash, the tests' memcmp)
		float Height = 0.0f;                  // metres
		float Temperature = 0.0f;             // degrees C, yearly mean
		float SeasonAmplitude = 0.0f;         // degrees: summer is Temperature + this, winter Temperature - this
		float Precipitation = 0.0f;           // mm a year
		float FreshWater = 0.0f;              // metres to a river or a lake
		float Fertility = 0.0f;               // 0..1 (WorldPlan::Fertility)
		// H4: what the local lineages give against the biome's yield (WorldPlan::LifeQuality; 1 = none of that kind lives there). The game and
		// fish yields below already carry theirs; the grain's is for the fields (a richer wild grain makes a better first harvest).
		float GameQuality = 1.0f, FishQuality = 1.0f, GrainQuality = 1.0f;
		float Travel = 0.0f;                  // cost of crossing the cell, in cells of open flat land; 0 = it cannot be crossed (sea, lake)
		// What the whole cell gives in a day, in person-days, by WorldResource and season (spring, summer, autumn, winter).
		std::array<SeasonValues, kWorldResourceCount> Yield{};

		bool Land() const { return Travel > 0.0f; }
		float SeasonTemperature(int season) const;
		float Food(int season) const;         // plants + game + fish
		float MeanFood() const;               // over the year
	};

	struct PlanRegionSummary
	{
		RegionKey Key;
		uint32_t FirstI = 0, FirstJ = 0;      // the plan cell of its corner
		uint32_t Width = 0, Height = 0;       // cells (smaller at the world's far edge)
		std::vector<SummaryCell> Cells;       // Width * Height, row major
	};

	PlanRegionSummary BuildRegionSummary(const WorldPlan& plan, const WorldBiomeCatalog& catalog, RegionKey key);

	// Every region of a world, and a cell lookup over them.
	class WorldSummary
	{
	public:
		static WorldSummary Build(const WorldPlan& plan, const WorldBiomeCatalog& catalog);

		uint32_t N() const { return m_N; }                         // cells a side (the plan's)
		float Cell() const { return m_Cell; }                     // metres
		float CellArea() const { return m_Cell * m_Cell * 1e-6f; }   // km2
		glm::vec2 Min() const { return m_Min; }
		uint32_t Regions() const { return m_Regions; }             // regions a side
		int RegionCells() const { return m_RegionCells; }
		const SummaryCell& At(uint32_t i, uint32_t j) const;
		const PlanRegionSummary& Region(RegionKey key) const;
		glm::vec2 CellCentre(uint32_t i, uint32_t j) const { return m_Min + (glm::vec2(static_cast<float>(i), static_cast<float>(j)) + 0.5f) * m_Cell; }
		size_t Bytes() const;
		uint64_t Hash() const;

	private:
		uint32_t m_N = 0, m_Regions = 0;
		int m_RegionCells = 16;
		float m_Cell = 256.0f;
		glm::vec2 m_Min{ 0.0f };
		std::vector<PlanRegionSummary> m_Data;   // m_Regions * m_Regions, row major
	};
}
