#include "GB/World/Plan/RegionSummary.h"
#include "GB/Core/Jobs.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	float SummaryCell::SeasonTemperature(int season) const
	{
		static constexpr float kSwing[kWorldSeasonCount] = { 0.0f, 1.0f, 0.0f, -1.0f };
		return Temperature + SeasonAmplitude * kSwing[std::clamp(season, 0, kWorldSeasonCount - 1)];
	}

	float SummaryCell::Food(int season) const
	{
		const size_t s = static_cast<size_t>(std::clamp(season, 0, kWorldSeasonCount - 1));
		return Yield[static_cast<size_t>(WorldResource::Plants)][s] + Yield[static_cast<size_t>(WorldResource::Game)][s] +
			Yield[static_cast<size_t>(WorldResource::Fish)][s];
	}

	float SummaryCell::MeanFood() const
	{
		float sum = 0.0f;
		for (int s = 0; s < kWorldSeasonCount; ++s) sum += Food(s);
		return sum / static_cast<float>(kWorldSeasonCount);
	}

	PlanRegionSummary BuildRegionSummary(const WorldPlan& plan, const WorldBiomeCatalog& catalog, RegionKey key)
	{
		PlanRegionSummary r;
		r.Key = key;
		const uint32_t rc = static_cast<uint32_t>(std::max(1, plan.Desc.RegionCells));
		r.FirstI = static_cast<uint32_t>(std::max(0, key.X)) * rc;
		r.FirstJ = static_cast<uint32_t>(std::max(0, key.Z)) * rc;
		if (key.X < 0 || key.Z < 0 || r.FirstI >= plan.N || r.FirstJ >= plan.N) return r;
		r.Width = std::min(rc, plan.N - r.FirstI);
		r.Height = std::min(rc, plan.N - r.FirstJ);
		r.Cells.resize(static_cast<size_t>(r.Width) * r.Height);
		const float area = plan.CellArea();
		const size_t nb = catalog.Biomes.size();
		auto water = [&](int i, int j)
		{
			if (i < 0 || j < 0 || i >= static_cast<int>(plan.N) || j >= static_cast<int>(plan.N)) return WorldWater::Ocean;
			return static_cast<WorldWater>(plan.Water[plan.Index(static_cast<uint32_t>(i), static_cast<uint32_t>(j))]);
		};

		for (uint32_t lj = 0; lj < r.Height; ++lj)
			for (uint32_t li = 0; li < r.Width; ++li)
			{
				const uint32_t i = r.FirstI + li, j = r.FirstJ + lj;
				const size_t k = plan.Index(i, j);
				SummaryCell& c = r.Cells[static_cast<size_t>(lj) * r.Width + li];
				c.Biome = plan.Biome[k];
				c.Biome2 = plan.Biome2[k];
				c.BiomeWeight = plan.BiomeWeight[k];
				c.Water = static_cast<WorldWater>(plan.Water[k]);
				c.Height = plan.Height[k];
				c.Temperature = plan.Temperature[k];
				c.SeasonAmplitude = catalog.SeasonAmplitude(c.Temperature);
				c.Precipitation = plan.Precipitation[k];
				c.FreshWater = plan.FreshWater[k];
				if (!plan.Materials.empty()) c.Materials = plan.Materials[k];
				if (!plan.Fertility.empty()) c.Fertility = plan.Fertility[k];
				c.GameQuality = plan.LifeQuality(LineageKind::Game, k);
				c.FishQuality = plan.LifeQuality(LineageKind::Fish, k);
				c.GrainQuality = plan.LifeQuality(LineageKind::Grain, k);
				if (c.Water == WorldWater::Ocean || c.Water == WorldWater::Lake || c.Biome >= nb) continue;   // Travel 0, nothing to gather

				const float w1 = static_cast<float>(c.BiomeWeight) / 255.0f, w2 = 1.0f - w1;
				const WorldBiomeDef& b1 = catalog.Biomes[c.Biome];
				const WorldBiomeDef& b2 = catalog.Biomes[c.Biome2 < nb ? c.Biome2 : c.Biome];
				const float slope = plan.Slope[k];
				const float steep = 1.0f - std::clamp((slope - 12.0f) / 30.0f, 0.0f, 0.8f);
				const float watered = c.FreshWater < 2000.0f ? 1.25f : 1.0f;

				// fishing: the water of the cell or beside it (a river through it, a lake or the sea next to it)
				float shore = 0.0f;
				if (c.Water == WorldWater::River)
					shore += catalog.FishRiver * std::clamp(1.0f + std::log10(std::max(1.0f, plan.Flow[k] / plan.Desc.RiverArea)), 1.0f, 4.0f);
				bool lake = false, sea = false;
				for (int dj = -1; dj <= 1; ++dj)
					for (int di = -1; di <= 1; ++di)
					{
						const WorldWater n = water(static_cast<int>(i) + di, static_cast<int>(j) + dj);
						lake = lake || n == WorldWater::Lake;
						sea = sea || n == WorldWater::Ocean;
					}
				if (lake) shore += catalog.FishLake;
				if (sea) shore += catalog.FishCoast;
				const float fishBiome = w1 * b1.Fish + w2 * b2.Fish;

				for (int s = 0; s < kWorldSeasonCount; ++s)
				{
					const size_t ss = static_cast<size_t>(s);
					const float frozen = c.SeasonTemperature(s) < -2.0f ? 0.4f : 1.0f;
					c.Yield[static_cast<size_t>(WorldResource::Plants)][ss] = (w1 * b1.Plants[ss] + w2 * b2.Plants[ss]) * area * steep;
					c.Yield[static_cast<size_t>(WorldResource::Game)][ss] = (w1 * b1.Game[ss] + w2 * b2.Game[ss]) * area * steep * watered * c.GameQuality;
					c.Yield[static_cast<size_t>(WorldResource::Fish)][ss] = shore * fishBiome * area * frozen * c.FishQuality;
					c.Yield[static_cast<size_t>(WorldResource::Wood)][ss] = (w1 * b1.Wood + w2 * b2.Wood) * area;
				}
				c.Travel = (w1 * b1.Travel + w2 * b2.Travel) * (1.0f + slope / 12.0f) + (c.Water == WorldWater::River ? 1.5f : 0.0f);
			}
		return r;
	}

	WorldSummary WorldSummary::Build(const WorldPlan& plan, const WorldBiomeCatalog& catalog)
	{
		WorldSummary w;
		w.m_N = plan.N;
		w.m_Cell = plan.Desc.Cell;
		w.m_Min = plan.Min;
		w.m_RegionCells = std::max(1, plan.Desc.RegionCells);
		w.m_Regions = (plan.N + static_cast<uint32_t>(w.m_RegionCells) - 1) / static_cast<uint32_t>(w.m_RegionCells);
		// Each region is a pure function of its key: they are built in parallel, each into its own slot (GB/Core/Jobs.h).
		w.m_Data.resize(static_cast<size_t>(w.m_Regions) * w.m_Regions);
		const uint32_t regions = w.m_Regions;
		Jobs::ForEach(w.m_Data.size(), [&](size_t k)
		{
			w.m_Data[k] = BuildRegionSummary(plan, catalog, { static_cast<int32_t>(k % regions), static_cast<int32_t>(k / regions) });
		}, 4);
		return w;
	}

	const SummaryCell& WorldSummary::At(uint32_t i, uint32_t j) const
	{
		const uint32_t rc = static_cast<uint32_t>(m_RegionCells);
		const PlanRegionSummary& r = m_Data[static_cast<size_t>(j / rc) * m_Regions + i / rc];
		return r.Cells[static_cast<size_t>(j - r.FirstJ) * r.Width + (i - r.FirstI)];
	}

	const PlanRegionSummary& WorldSummary::Region(RegionKey key) const
	{
		return m_Data[static_cast<size_t>(key.Z) * m_Regions + static_cast<size_t>(key.X)];
	}

	size_t WorldSummary::Bytes() const
	{
		size_t b = 0;
		for (const PlanRegionSummary& r : m_Data) b += sizeof(PlanRegionSummary) + r.Cells.size() * sizeof(SummaryCell);
		return b;
	}

	uint64_t WorldSummary::Hash() const
	{
		uint64_t h = 14695981039346656037ull;
		for (const PlanRegionSummary& r : m_Data)
		{
			const auto* p = reinterpret_cast<const unsigned char*>(r.Cells.data());
			const size_t bytes = r.Cells.size() * sizeof(SummaryCell);
			for (size_t k = 0; k < bytes; ++k) { h ^= p[k]; h *= 1099511628211ull; }
		}
		return h;
	}
}
