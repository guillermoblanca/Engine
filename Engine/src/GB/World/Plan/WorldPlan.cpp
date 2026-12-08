#include "GB/World/Plan/WorldPlan.h"
#include "GB/World/Drainage.h"
#include "GB/World/TerrainNoise.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace GB
{
	namespace
	{
		using TerrainNoise::Fbm;
		using TerrainNoise::ValueNoise;

		float SmoothStep(float a, float b, float x)
		{
			const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}

		// Ridged noise in [0,1]: sharp crests where the value noise crosses its middle.
		float Ridged(float x, float y, int octaves, uint32_t seed)
		{
			float sum = 0.0f, amp = 0.5f, norm = 0.0f, f = 1.0f;
			for (int o = 0; o < octaves; ++o)
			{
				const float r = 1.0f - std::abs(2.0f * ValueNoise(x * f, y * f, seed + static_cast<uint32_t>(o) * 131u) - 1.0f);
				sum += amp * r * r;
				norm += amp;
				amp *= 0.5f;
				f *= 2.03f;
			}
			return sum / norm;
		}

		// Metres from every cell to the nearest cell where `source` is set: a two-pass chamfer (1, sqrt 2) over the 8 neighbours.
		std::vector<float> DistanceTo(const std::vector<uint8_t>& source, uint32_t n, float cell)
		{
			const float inf = 1e30f, d1 = cell, d2 = cell * 1.41421356f;
			std::vector<float> d(source.size(), inf);
			for (size_t k = 0; k < source.size(); ++k)
				if (source[k]) d[k] = 0.0f;
			const int N = static_cast<int>(n);
			auto at = [&](int i, int j) -> float& { return d[static_cast<size_t>(j) * n + static_cast<size_t>(i)]; };
			for (int j = 0; j < N; ++j)
				for (int i = 0; i < N; ++i)
				{
					float& v = at(i, j);
					if (i > 0) v = std::min(v, at(i - 1, j) + d1);
					if (j > 0)
					{
						v = std::min(v, at(i, j - 1) + d1);
						if (i > 0) v = std::min(v, at(i - 1, j - 1) + d2);
						if (i + 1 < N) v = std::min(v, at(i + 1, j - 1) + d2);
					}
				}
			for (int j = N - 1; j >= 0; --j)
				for (int i = N - 1; i >= 0; --i)
				{
					float& v = at(i, j);
					if (i + 1 < N) v = std::min(v, at(i + 1, j) + d1);
					if (j + 1 < N)
					{
						v = std::min(v, at(i, j + 1) + d1);
						if (i + 1 < N) v = std::min(v, at(i + 1, j + 1) + d2);
						if (i > 0) v = std::min(v, at(i - 1, j + 1) + d2);
					}
				}
			return d;
		}

		// A box blur of radius r (cells), `passes` times, in place.
		void Blur(std::vector<float>& v, uint32_t n, int r, int passes)
		{
			const int N = static_cast<int>(n);
			std::vector<float> tmp(v.size());
			for (int p = 0; p < passes; ++p)
			{
				for (int j = 0; j < N; ++j)
					for (int i = 0; i < N; ++i)
					{
						float s = 0.0f; int c = 0;
						for (int k = std::max(0, i - r); k <= std::min(N - 1, i + r); ++k) { s += v[static_cast<size_t>(j) * n + static_cast<size_t>(k)]; ++c; }
						tmp[static_cast<size_t>(j) * n + static_cast<size_t>(i)] = s / static_cast<float>(c);
					}
				for (int j = 0; j < N; ++j)
					for (int i = 0; i < N; ++i)
					{
						float s = 0.0f; int c = 0;
						for (int k = std::max(0, j - r); k <= std::min(N - 1, j + r); ++k) { s += tmp[static_cast<size_t>(k) * n + static_cast<size_t>(i)]; ++c; }
						v[static_cast<size_t>(j) * n + static_cast<size_t>(i)] = s / static_cast<float>(c);
					}
			}
		}

		uint64_t Mix(uint64_t h, const void* data, size_t bytes)
		{
			const auto* p = static_cast<const unsigned char*>(data);
			for (size_t k = 0; k < bytes; ++k) { h ^= p[k]; h *= 1099511628211ull; }
			return h;
		}

		// 10. The ground. Fertility: rain enough (and not a drenched forest floor), warmth, flat land, not too high; the silt of a river
		//     plain adds to it, a waterlogged bog takes from it. The materials: a coarse lithology (a broad noise: high = soft sedimentary
		//     rock, chalk and coal measures; low = hard crystalline rock, granite and tin) and the place (river banks for clay and reeds,
		//     slopes and heights for stone, ranges for ores, pans and dry coasts for salt), thinned by a fine noise so they come in patches.
		void Ground(WorldPlan& plan, const std::vector<uint8_t>& pan, uint32_t seed)
		{
			const uint32_t n = plan.N;
			const size_t count = static_cast<size_t>(n) * n;
			plan.Materials.assign(count, 0);
			plan.Fertility.assign(count, 0.0f);
			auto bit = [](WorldMaterial m) { return MaterialBit(m); };
			for (uint32_t j = 0; j < n; ++j)
				for (uint32_t i = 0; i < n; ++i)
				{
					const size_t k = plan.Index(i, j);
					const WorldWater w = static_cast<WorldWater>(plan.Water[k]);
					if (w == WorldWater::Ocean || w == WorldWater::Lake) continue;
					const glm::vec2 p = plan.CellCentre(i, j);
					const float t = plan.Temperature[k], r = plan.Precipitation[k], s = plan.Slope[k], h = plan.Height[k];
					const float wet = plan.Wetness[k], fresh = plan.FreshWater[k], coast = plan.Coast[k];
					const bool river = w == WorldWater::River;

					float f = SmoothStep(220.0f, 700.0f, r) * (1.0f - 0.35f * SmoothStep(1900.0f, 3000.0f, r));
					f *= SmoothStep(-3.0f, 9.0f, t) * (1.0f - SmoothStep(5.0f, 16.0f, s)) * (1.0f - SmoothStep(1400.0f, 2600.0f, h));
					if (fresh < 900.0f && s < 4.0f) f += 0.22f * (1.0f - fresh / 900.0f) * SmoothStep(-2.0f, 6.0f, t);
					if (wet > 0.75f) f *= 0.65f;
					plan.Fertility[k] = std::clamp(f, 0.0f, 1.0f);

					const float litho = Fbm(p.x / 21000.0f, p.y / 21000.0f, 3, seed + 9101u);
					auto patch = [&](uint32_t salt, float scale) { return ValueNoise(p.x / scale, p.y / scale, seed + salt); };
					auto ore = [&](uint32_t salt) { return Fbm(p.x / 5200.0f, p.y / 5200.0f, 3, seed + salt); };
					MaterialMask m = 0;
					if (((fresh < 700.0f && s < 5.0f && h < 900.0f) || wet > 0.55f) && patch(9111u, 1400.0f) > 0.35f) m |= bit(WorldMaterial::Clay);
					if ((river || (fresh < 450.0f && wet > 0.3f)) && t > 1.0f && patch(9121u, 1100.0f) > 0.3f) m |= bit(WorldMaterial::Reed);
					if ((coast < 600.0f || (r < 260.0f && s < 4.0f) || (river && patch(9131u, 900.0f) > 0.6f))) m |= bit(WorldMaterial::Sand);
					if (litho > 0.56f && s > 1.5f && s < 20.0f && h < 1300.0f && patch(9141u, 1600.0f) > 0.42f) m |= bit(WorldMaterial::Flint);
					if (s > 10.0f || h > 750.0f || (litho < 0.42f && s > 5.0f)) m |= bit(WorldMaterial::Stone);
					if ((pan[k] || (coast < 700.0f && t > 14.0f && r < 650.0f) || (r < 220.0f && wet > 0.25f)) && patch(9151u, 1200.0f) > 0.3f)
						m |= bit(WorldMaterial::Salt);
					if (h > 650.0f && s > 7.0f && ore(9161u) > 0.6f) m |= bit(WorldMaterial::Copper);
					if (h > 500.0f && s > 6.0f && litho < 0.48f && ore(9171u) > 0.68f) m |= bit(WorldMaterial::Tin);
					if ((wet > 0.62f && patch(9181u, 1300.0f) > 0.62f) || (h > 350.0f && ore(9191u) > 0.67f)) m |= bit(WorldMaterial::Iron);
					if (litho > 0.6f && h > 80.0f && h < 1300.0f && ore(9201u) > 0.64f) m |= bit(WorldMaterial::Coal);
					if (t > 5.0f && t < 25.0f && r > 330.0f && r < 1400.0f && s < 6.0f && wet < 0.72f && plan.Fertility[k] > 0.42f &&
						patch(9211u, 2200.0f) > 0.42f)
						m |= bit(WorldMaterial::WildGrain);
					plan.Materials[k] = m;
				}
		}
	}

	const char* WorldMaterialItem(WorldMaterial m)
	{
		static const char* const ids[] = { "clay", "flint", "stone", "salt", "reed", "sand", "copper_ore", "tin_ore", "iron_ore", "coal", "grain" };
		const int k = static_cast<int>(m);
		return k >= 0 && k < kWorldMaterialCount ? ids[k] : "";
	}

	const char* WorldMaterialNode(WorldMaterial m)
	{
		static const char* const ids[] = { "clay_bank", "flint_outcrop", "rock", "salt_flat", "reed_bed", "sand_bank", "copper_vein", "tin_vein",
			"iron_vein", "coal_seam", "wild_grain" };
		const int k = static_cast<int>(m);
		return k >= 0 && k < kWorldMaterialCount ? ids[k] : "";
	}

	const char* WorldMaterialName(WorldMaterial m)
	{
		static const char* const names[] = { "clay", "flint", "stone", "salt", "reed", "sand", "copper", "tin", "iron", "coal", "wild grain" };
		const int k = static_cast<int>(m);
		return k >= 0 && k < kWorldMaterialCount ? names[k] : "";
	}

	bool WorldPlan::CellOf(float x, float z, uint32_t& i, uint32_t& j) const
	{
		const float fi = std::floor((x - Min.x) / Desc.Cell), fj = std::floor((z - Min.y) / Desc.Cell);
		if (fi < 0.0f || fj < 0.0f || fi >= static_cast<float>(N) || fj >= static_cast<float>(N)) return false;
		i = static_cast<uint32_t>(fi);
		j = static_cast<uint32_t>(fj);
		return true;
	}

	WorldEnv WorldPlan::EnvAt(size_t k) const
	{
		WorldEnv e;
		e[WorldEnvVar::Temperature] = Temperature[k];
		e[WorldEnvVar::Precipitation] = Precipitation[k];
		e[WorldEnvVar::Height] = Height[k];
		e[WorldEnvVar::Slope] = Slope[k];
		e[WorldEnvVar::Wetness] = Wetness[k];
		e[WorldEnvVar::Coast] = Coast[k];
		return e;
	}

	std::vector<float> WorldPlan::BiomeAreas(size_t biomeCount) const
	{
		std::vector<float> area(biomeCount, 0.0f);
		const float a = CellArea();
		for (const uint8_t b : Biome)
			if (b < biomeCount) area[b] += a;
		return area;
	}

	WorldPlan BuildWorldPlan(const WorldPlanDesc& desc, const WorldBiomeCatalog& catalog)
	{
		WorldPlan plan;
		plan.Desc = desc;
		const uint32_t n = std::max<uint32_t>(8, static_cast<uint32_t>(std::lround(desc.Size / desc.Cell)));
		plan.N = n;
		plan.Min = glm::vec2(-0.5f * static_cast<float>(n) * desc.Cell);
		const size_t count = static_cast<size_t>(n) * n;
		const uint32_t seed = desc.Seed;
		const float half = 0.5f * static_cast<float>(n) * desc.Cell;

		// 1. The continents: a warped fBm, sinking toward the edge so the world is bounded by sea; the sea level is the quantile that leaves
		//    LandShare of the cells above it.
		std::vector<float> c(count);
		for (uint32_t j = 0; j < n; ++j)
			for (uint32_t i = 0; i < n; ++i)
			{
				const glm::vec2 p = plan.CellCentre(i, j);
				const float u = p.x / desc.ContinentScale, v = p.y / desc.ContinentScale;
				const float wu = u + 0.9f * (Fbm(u * 1.3f + 11.3f, v * 1.3f, 5, seed + 7u) - 0.5f);
				const float wv = v + 0.9f * (Fbm(u * 1.3f, v * 1.3f - 5.1f, 5, seed + 8u) - 0.5f);
				float value = Fbm(wu, wv, 7, seed + 1u);
				// toward the edge the land sinks (a rounded square, its rim moved by a noise so the outer coast is not a frame)
				const float ex = std::abs(p.x) / half, ez = std::abs(p.y) / half;
				const float edge = std::pow(std::pow(ex, 4.0f) + std::pow(ez, 4.0f), 0.25f) + 0.18f * (Fbm(u * 2.5f, v * 2.5f, 3, seed + 9u) - 0.5f);
				value -= 0.6f * SmoothStep(0.55f, 1.0f, edge);
				c[plan.Index(i, j)] = value;
			}
		std::vector<float> sorted = c;
		const size_t q = std::min(count - 1, static_cast<size_t>(std::clamp(1.0f - desc.LandShare, 0.0f, 1.0f) * static_cast<float>(count)));
		std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(q), sorted.end());
		const float threshold = sorted[q];
		const float top = *std::max_element(c.begin(), c.end());

		// 2. The relief: plains that rise inland, mountain belts of ridged noise, the sea floor.
		plan.Height.resize(count);
		for (uint32_t j = 0; j < n; ++j)
			for (uint32_t i = 0; i < n; ++i)
			{
				const size_t k = plan.Index(i, j);
				const glm::vec2 p = plan.CellCentre(i, j);
				if (c[k] < threshold)
				{
					plan.Height[k] = -desc.SeaDepth * std::min(1.0f, (threshold - c[k]) * 6.0f) - 5.0f;
					continue;
				}
				const float inland = (c[k] - threshold) / std::max(1e-4f, top - threshold);
				const float hills = 70.0f * (Fbm(p.x / 7000.0f, p.y / 7000.0f, 4, seed + 21u) - 0.5f);
				const float plain = desc.LowlandHeight * std::pow(inland, 1.2f);
				const float beltNoise = Fbm(p.x / (desc.MountainScale * 3.2f), p.y / (desc.MountainScale * 3.2f), 4, seed + 31u);
				const float belt = SmoothStep(desc.MountainBelt - 0.06f, desc.MountainBelt + 0.08f, beltNoise) * SmoothStep(0.02f, 0.2f, inland);
				const float ridge = Ridged(p.x / desc.MountainScale, p.y / desc.MountainScale, 5, seed + 41u);
				const float mountain = desc.MountainHeight * belt * ridge * ridge * (0.55f + 0.45f * ridge);
				plan.Height[k] = std::max(2.0f, 3.0f + plain + hills + mountain);
			}

		// 3. The temperature: latitude, broad patches, and the lapse with height.
		plan.Temperature.resize(count);
		std::vector<float> seaLevelT(n);
		for (uint32_t j = 0; j < n; ++j)
			seaLevelT[j] = desc.ColdEdge + (desc.WarmEdge - desc.ColdEdge) * (static_cast<float>(j) + 0.5f) / static_cast<float>(n);
		for (uint32_t j = 0; j < n; ++j)
			for (uint32_t i = 0; i < n; ++i)
			{
				const size_t k = plan.Index(i, j);
				const glm::vec2 p = plan.CellCentre(i, j);
				const float patch = 2.0f * (Fbm(p.x / 60000.0f, p.y / 60000.0f, 4, seed + 51u) - 0.5f);
				plan.Temperature[k] = seaLevelT[j] + desc.TemperatureNoise * patch - desc.Lapse * std::max(0.0f, plan.Height[k]) * 0.001f;
			}

		// 4. The rain: the wind carries the sea's water inland along the rows (from the west, or from the east where the trade winds blow),
		//    losing it with the distance and, much faster, over every climb of the broad relief; the lee of a range is dry. Warm air carries
		//    more water. Both winds are swept and mixed by the (noisy) latitude, so their border is a band, not a line; then the subtropical
		//    dry belt, broad patches, and a blur so the rows do not show.
		plan.Precipitation.assign(count, 0.0f);
		std::vector<float> latT(count);   // the sea-level temperature with its broad patches: what the winds and the dry belt follow
		for (uint32_t j = 0; j < n; ++j)
			for (uint32_t i = 0; i < n; ++i)
			{
				const size_t k = plan.Index(i, j);
				latT[k] = plan.Temperature[k] + desc.Lapse * std::max(0.0f, plan.Height[k]) * 0.001f;
			}
		std::vector<float> broad(count);
		for (size_t k = 0; k < count; ++k) broad[k] = std::max(0.0f, plan.Height[k]);
		Blur(broad, n, 4, 2);
		const float recharge = 1.0f - std::exp(-desc.Cell / 60000.0f);
		const float flatLoss = 1.0f - std::exp(-desc.Cell / desc.InlandDecay);
		std::vector<float> fromWest(count), fromEast(count);
		for (int dir = 0; dir < 2; ++dir)
		{
			std::vector<float>& out = dir == 0 ? fromWest : fromEast;
			for (uint32_t j = 0; j < n; ++j)
			{
				float m = 1.0f, last = 0.0f;
				for (uint32_t s = 0; s < n; ++s)
				{
					const uint32_t i = dir == 1 ? n - 1 - s : s;
					const size_t k = plan.Index(i, j);
					const float warm = std::clamp(0.55f + 0.022f * latT[k], 0.35f, 1.25f);
					if (plan.Height[k] <= 0.0f)
					{
						m += (1.0f - m) * recharge;
						out[k] = desc.MaxRain * 0.5f * m * warm;
						last = 0.0f;
						continue;
					}
					const float h = broad[k];
					const float climb = std::max(0.0f, h - last);
					out[k] = desc.MaxRain * warm * m * std::min(1.8f, 0.55f + desc.UpslopeRain * climb / desc.Cell);
					m *= (1.0f - flatLoss) * std::exp(-desc.Orographic * climb * 0.001f);
					m = std::max(m, 0.03f);
					last = h;
				}
			}
		}
		for (uint32_t j = 0; j < n; ++j)
			for (uint32_t i = 0; i < n; ++i)
			{
				const size_t k = plan.Index(i, j);
				const glm::vec2 p = plan.CellCentre(i, j);
				const float east = SmoothStep(desc.TradeWindsAbove - 3.0f, desc.TradeWindsAbove + 3.0f, latT[k]);
				const float belt = desc.DryBeltStrength * std::exp(-std::pow((latT[k] - desc.DryBelt) / std::max(0.1f, desc.DryBeltWidth), 2.0f));
				plan.Precipitation[k] = (fromWest[k] * (1.0f - east) + fromEast[k] * east) * (1.0f - belt) *
					(0.7f + 0.6f * Fbm(p.x / 45000.0f, p.y / 45000.0f, 4, seed + 61u));
			}
		Blur(plan.Precipitation, n, 5, 2);

		// 5. The slope, from the ground (the sea floor counts as flat at the sea level).
		plan.Slope.assign(count, 0.0f);
		auto ground = [&](int i, int j)
		{
			i = std::clamp(i, 0, static_cast<int>(n) - 1);
			j = std::clamp(j, 0, static_cast<int>(n) - 1);
			return std::max(0.0f, plan.Height[plan.Index(static_cast<uint32_t>(i), static_cast<uint32_t>(j))]);
		};
		for (uint32_t j = 0; j < n; ++j)
			for (uint32_t i = 0; i < n; ++i)
			{
				const int ii = static_cast<int>(i), jj = static_cast<int>(j);
				const float dx = (ground(ii + 1, jj) - ground(ii - 1, jj)) / (2.0f * desc.Cell);
				const float dz = (ground(ii, jj + 1) - ground(ii, jj - 1)) / (2.0f * desc.Cell);
				plan.Slope[plan.Index(i, j)] = std::atan(std::sqrt(dx * dx + dz * dz)) * 57.2957795f;
			}

		// 6. The drainage of the whole land (Priority-Flood, Drainage.h): the sea is the outlet, the rain weights the area.
		plan.Water.assign(count, static_cast<uint8_t>(WorldWater::None));
		std::vector<uint8_t> sea(count, 0);
		for (size_t k = 0; k < count; ++k)
			if (plan.Height[k] <= 0.0f) { sea[k] = 1; plan.Water[k] = static_cast<uint8_t>(WorldWater::Ocean); }
		std::vector<float> rain(count);
		for (size_t k = 0; k < count; ++k) rain[k] = plan.Precipitation[k] * 0.001f;
		std::vector<float> land(count);
		for (size_t k = 0; k < count; ++k) land[k] = std::max(0.0f, plan.Height[k]);
		DrainageOptions options;
		options.Epsilon = 0.01f;
		options.BorderOutlets = true;
		options.Outlets = sea.data();
		options.Precipitation = rain.data();
		const DrainageResult drainage = ComputeDrainage(land.data(), n, desc.Cell, options);
		plan.Flow.assign(count, 0.0f);
		for (size_t k = 0; k < count && k < drainage.Area.size(); ++k)
			if (!sea[k]) plan.Flow[k] = drainage.Area[k] * 1e-6f;
		std::vector<uint8_t> pan(count, 0);   // dry pans (salt)
		// The lakes: every hollow the fill floods (Level above the ground) is a basin; its water stands at most MaxLakeDepth over its lowest
		// point (a large basin holds a lake at its bottom, not an inland sea up to its rim), and only where the rain or the inflow can keep it.
		{
			std::vector<int32_t> basin(count, -1);
			std::vector<uint32_t> stack, cells;
			const int N = static_cast<int>(n);
			for (size_t seedCell = 0; seedCell < count; ++seedCell)
			{
				if (sea[seedCell] || basin[seedCell] >= 0 || drainage.Level[seedCell] - land[seedCell] <= desc.LakeDepth) continue;
				cells.clear();
				stack.assign(1, static_cast<uint32_t>(seedCell));
				basin[seedCell] = static_cast<int32_t>(seedCell);
				float lowest = land[seedCell], inflow = 0.0f, rainSum = 0.0f;
				while (!stack.empty())
				{
					const uint32_t c0 = stack.back();
					stack.pop_back();
					cells.push_back(c0);
					lowest = std::min(lowest, land[c0]);
					inflow = std::max(inflow, plan.Flow[c0]);
					rainSum += plan.Precipitation[c0];
					const int ci = static_cast<int>(c0 % n), cj = static_cast<int>(c0 / n);
					for (int d = 0; d < 4; ++d)
					{
						const int ii = ci + (d == 0) - (d == 1), jj = cj + (d == 2) - (d == 3);
						if (ii < 0 || jj < 0 || ii >= N || jj >= N) continue;
						const size_t nk = static_cast<size_t>(jj) * n + static_cast<size_t>(ii);
						if (sea[nk] || basin[nk] >= 0 || drainage.Level[nk] - land[nk] <= desc.LakeDepth) continue;
						basin[nk] = static_cast<int32_t>(seedCell);
						stack.push_back(static_cast<uint32_t>(nk));
					}
				}
				const float rain = rainSum / static_cast<float>(cells.size());
				if (rain < desc.LakeRain && inflow < desc.RiverArea * 4.0f)   // a dry pan
				{
					for (const uint32_t c0 : cells) pan[c0] = 1;
					continue;
				}
				for (const uint32_t c0 : cells)
				{
					const float surface = std::min(drainage.Level[c0], lowest + desc.MaxLakeDepth);
					if (surface - land[c0] > desc.LakeDepth) plan.Water[c0] = static_cast<uint8_t>(WorldWater::Lake);
				}
			}
		}
		for (size_t k = 0; k < count; ++k)
			if (!sea[k] && plan.Water[k] == static_cast<uint8_t>(WorldWater::None) && plan.Flow[k] >= desc.RiverArea)
				plan.Water[k] = static_cast<uint8_t>(WorldWater::River);

		// 7. Distances to the sea and to fresh water.
		plan.Coast = DistanceTo(sea, n, desc.Cell);
		std::vector<uint8_t> fresh(count, 0);
		for (size_t k = 0; k < count; ++k)
			fresh[k] = (plan.Water[k] == static_cast<uint8_t>(WorldWater::Lake) || plan.Water[k] == static_cast<uint8_t>(WorldWater::River)) ? 1 : 0;
		plan.FreshWater = DistanceTo(fresh, n, desc.Cell);

		// 8. Wetness: much water draining through a flat, rainy cell (a topographic wetness index, simplified), and the shores of the lakes.
		plan.Wetness.assign(count, 0.0f);
		for (size_t k = 0; k < count; ++k)
		{
			if (sea[k]) continue;
			float w = 0.33f * std::log10(1.0f + plan.Flow[k]) + 0.00035f * plan.Precipitation[k] - 0.22f * plan.Slope[k];
			if (plan.FreshWater[k] < desc.Cell * 1.5f && plan.Slope[k] < 2.0f) w += 0.12f;
			plan.Wetness[k] = std::clamp(w, 0.0f, 1.0f);
		}

		// 9. The biomes.
		plan.Biome.assign(count, kNoBiome);
		plan.Biome2.assign(count, kNoBiome);
		plan.BiomeWeight.assign(count, 255);
		if (!catalog.Biomes.empty())
			for (size_t k = 0; k < count; ++k)
			{
				const WorldWater w = static_cast<WorldWater>(plan.Water[k]);
				if (w == WorldWater::Ocean || w == WorldWater::Lake) continue;
				const BiomeMix mix = catalog.Classify(plan.EnvAt(k));
				plan.Biome[k] = mix.First;
				plan.Biome2[k] = mix.Second;
				plan.BiomeWeight[k] = static_cast<uint8_t>(std::lround(std::clamp(mix.FirstWeight, 0.0f, 1.0f) * 255.0f));
			}

		// 10. The ground: how fertile it is and what it holds.
		Ground(plan, pan, seed);
		return plan;
	}

	uint64_t WorldPlanHash(const WorldPlan& p)
	{
		uint64_t h = 14695981039346656037ull;
		h = Mix(h, &p.N, sizeof p.N);
		for (const std::vector<float>* v : { &p.Height, &p.Temperature, &p.Precipitation, &p.Slope, &p.Flow, &p.Wetness, &p.Coast, &p.FreshWater })
			if (!v->empty()) h = Mix(h, v->data(), v->size() * sizeof(float));
		for (const std::vector<uint8_t>* v : { &p.Water, &p.Biome, &p.Biome2, &p.BiomeWeight })
			if (!v->empty()) h = Mix(h, v->data(), v->size());
		if (!p.Materials.empty()) h = Mix(h, p.Materials.data(), p.Materials.size() * sizeof(MaterialMask));
		if (!p.Fertility.empty()) h = Mix(h, p.Fertility.data(), p.Fertility.size() * sizeof(float));
		return h;
	}
}
