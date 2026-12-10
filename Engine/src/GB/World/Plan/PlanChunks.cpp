#include "GB/World/Plan/PlanChunks.h"
#include "GB/Core/Jobs.h"
#include "GB/World/Biome.h"
#include "GB/World/Graph/Nodes/ClimateNode.h"
#include "GB/World/TerrainNoise.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	namespace
	{
		uint64_t SplitMix(uint64_t x)
		{
			x += 0x9E3779B97F4A7C15ull;
			x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
			x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
			return x ^ (x >> 31);
		}
		float Unit(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
		{
			const uint64_t h = SplitMix(a ^ SplitMix(b ^ SplitMix(c ^ SplitMix(d))));
			return static_cast<float>(h >> 40) / static_cast<float>(1ull << 24);
		}
		uint64_t Mix(uint64_t h, const void* data, size_t bytes)
		{
			const auto* p = static_cast<const unsigned char*>(data);
			for (size_t k = 0; k < bytes; ++k) { h ^= p[k]; h *= 1099511628211ull; }
			return h;
		}
		float Smoothstep(float a, float b, float x)
		{
			const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}

		struct Field
		{
			const WorldPlan& Plan;
			int N;
			explicit Field(const WorldPlan& plan) : Plan(plan), N(static_cast<int>(plan.N)) {}
			size_t Cell(int i, int j) const
			{
				i = std::clamp(i, 0, N - 1);
				j = std::clamp(j, 0, N - 1);
				return static_cast<size_t>(j) * static_cast<size_t>(N) + static_cast<size_t>(i);
			}
			// The cell under a point (clamped), and the point in cell units from the centre of cell (0, 0).
			void Locate(glm::vec2 p, int& i, int& j) const
			{
				const glm::vec2 c = (p - Plan.Min) / Plan.Desc.Cell;
				i = std::clamp(static_cast<int>(std::floor(c.x)), 0, N - 1);
				j = std::clamp(static_cast<int>(std::floor(c.y)), 0, N - 1);
			}
			glm::vec2 Centres(glm::vec2 p) const { return (p - Plan.Min) / Plan.Desc.Cell - 0.5f; }
			float Bilinear(const std::vector<float>& f, glm::vec2 p) const
			{
				const glm::vec2 c = Centres(p);
				const int i = static_cast<int>(std::floor(c.x)), j = static_cast<int>(std::floor(c.y));
				const float tx = c.x - static_cast<float>(i), ty = c.y - static_cast<float>(j);
				const float a = f[Cell(i, j)], b = f[Cell(i + 1, j)], d = f[Cell(i, j + 1)], e = f[Cell(i + 1, j + 1)];
				return glm::mix(glm::mix(a, b, tx), glm::mix(d, e, tx), ty);
			}
			// Catmull-Rom through the cell centres: the plan's value at every centre, smooth between.
			float Bicubic(const std::vector<float>& f, glm::vec2 p) const
			{
				const glm::vec2 c = Centres(p);
				const int i = static_cast<int>(std::floor(c.x)), j = static_cast<int>(std::floor(c.y));
				const float tx = c.x - static_cast<float>(i), ty = c.y - static_cast<float>(j);
				auto cr = [](float p0, float p1, float p2, float p3, float t)
				{
					return p1 + 0.5f * t * (p2 - p0 + t * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + t * (3.0f * (p1 - p2) + p3 - p0)));
				};
				float row[4];
				for (int k = 0; k < 4; ++k)
				{
					const int jj = j - 1 + k;
					row[k] = cr(f[Cell(i - 1, jj)], f[Cell(i, jj)], f[Cell(i + 1, jj)], f[Cell(i + 2, jj)], tx);
				}
				return cr(row[0], row[1], row[2], row[3], ty);
			}
			WorldWater Water(int i, int j) const { return static_cast<WorldWater>(Plan.Water[Cell(i, j)]); }
			// Where a river cell's water goes: the neighbour that drains more (or the lake or the sea it ends in); -1 if none.
			bool Downstream(int i, int j, int& di, int& dj) const
			{
				const float own = Plan.Flow[Cell(i, j)];
				float best = own;
				bool found = false;
				for (int y = -1; y <= 1; ++y)
					for (int x = -1; x <= 1; ++x)
					{
						if ((!x && !y) || i + x < 0 || j + y < 0 || i + x >= N || j + y >= N) continue;
						const WorldWater w = Water(i + x, j + y);
						const float f = (w == WorldWater::Lake || w == WorldWater::Ocean) ? 1e30f : Plan.Flow[Cell(i + x, j + y)];
						if (f > best) { best = f; di = i + x; dj = j + y; found = true; }
					}
				return found;
			}
		};

		// The river cell that drains into (i, j) with the most flow, if any.
		bool Upstream(const Field& f, int i, int j, int& ui, int& uj)
		{
			float best = -1.0f;
			for (int y = -1; y <= 1; ++y)
				for (int x = -1; x <= 1; ++x)
				{
					const int a = i + x, b = j + y;
					if ((!x && !y) || a < 0 || b < 0 || a >= f.N || b >= f.N || f.Water(a, b) != WorldWater::River) continue;
					int di = a, dj = b;
					if (!f.Downstream(a, b, di, dj) || di != i || dj != j) continue;
					const float flow = f.Plan.Flow[f.Cell(a, b)];
					if (flow > best) { best = flow; ui = a; uj = b; }
				}
			return best >= 0.0f;
		}

		// The axis of a river cell's reach, from its centre to where its water goes: a Catmull-Rom piece through the centres before and after,
		// so the river turns smoothly at each centre instead of in a kink. kRiverPieces + 1 points.
		constexpr int kRiverPieces = 8;
		struct RiverReach
		{
			glm::vec2 Points[kRiverPieces + 1];
			float HighA = 0.0f, HighB = 0.0f;   // the valley floor at its two ends
			float Half = 0.0f, Depth = 0.0f, Flow = 0.0f;
			bool Down = false;
			int Di = 0, Dj = 0;
			WorldWater Into = WorldWater::None;
		};
		RiverReach ReachOf(const Field& f, int i, int j)
		{
			const WorldPlan& plan = f.Plan;
			RiverReach r;
			const glm::vec2 a = plan.CellCentre(static_cast<uint32_t>(i), static_cast<uint32_t>(j));
			glm::vec2 b = a;
			r.HighA = r.HighB = plan.Height[f.Cell(i, j)];
			r.Di = i; r.Dj = j;
			r.Down = f.Downstream(i, j, r.Di, r.Dj);
			glm::vec2 after = a;
			if (r.Down)
			{
				b = plan.CellCentre(static_cast<uint32_t>(r.Di), static_cast<uint32_t>(r.Dj));
				r.Into = f.Water(r.Di, r.Dj);
				r.HighB = r.Into == WorldWater::Ocean ? 0.3f : (r.Into == WorldWater::Lake ? plan.WaterLevel[f.Cell(r.Di, r.Dj)] : plan.Height[f.Cell(r.Di, r.Dj)]);
				int ei = r.Di, ej = r.Dj;
				after = r.Into == WorldWater::River && f.Downstream(r.Di, r.Dj, ei, ej) ? plan.CellCentre(static_cast<uint32_t>(ei), static_cast<uint32_t>(ej)) : b + (b - a);
			}
			int ui = i, uj = j;
			const glm::vec2 before = Upstream(f, i, j, ui, uj) ? plan.CellCentre(static_cast<uint32_t>(ui), static_cast<uint32_t>(uj)) : a - (b - a);
			for (int k = 0; k <= kRiverPieces; ++k)
			{
				const float t = static_cast<float>(k) / static_cast<float>(kRiverPieces), t2 = t * t, t3 = t2 * t;
				r.Points[k] = 0.5f * (2.0f * a + (b - before) * t + (2.0f * before - 5.0f * a + 4.0f * b - after) * t2 + (3.0f * (a - b) + after - before) * t3);
			}
			r.Flow = plan.Flow[f.Cell(i, j)];
			r.Half = std::clamp(3.0f + 1.2f * std::sqrt(r.Flow), 4.0f, 40.0f);
			r.Depth = std::clamp(1.0f + 0.12f * std::sqrt(r.Flow), 1.2f, 5.0f);
			return r;
		}

		bool HeavyMaterial(WorldMaterial m)
		{
			return m == WorldMaterial::Copper || m == WorldMaterial::Tin || m == WorldMaterial::Iron || m == WorldMaterial::Coal || m == WorldMaterial::Salt;
		}

		float EditAt(const std::vector<ChunkEdit>& edits, glm::vec2 p)
		{
			float sum = 0.0f;
			for (const ChunkEdit& e : edits)
			{
				const float d = glm::length(p - e.Centre);
				if (d < e.Radius) sum += e.Delta * Smoothstep(0.0f, 1.0f, 1.0f - d / e.Radius);
			}
			return sum;
		}
	}

	float WorldChunk::HeightAt(float x, float z) const
	{
		if (Samples < 2 || Height.empty()) return 0.0f;
		const float s = Spacing();
		const float fx = std::clamp((x - Min.x) / s, 0.0f, static_cast<float>(Samples - 1));
		const float fz = std::clamp((z - Min.y) / s, 0.0f, static_cast<float>(Samples - 1));
		const uint32_t i = std::min(Samples - 2, static_cast<uint32_t>(fx)), j = std::min(Samples - 2, static_cast<uint32_t>(fz));
		const float tx = fx - static_cast<float>(i), tz = fz - static_cast<float>(j);
		return glm::mix(glm::mix(Height[Index(i, j)], Height[Index(i + 1, j)], tx), glm::mix(Height[Index(i, j + 1)], Height[Index(i + 1, j + 1)], tx), tz);
	}

	size_t WorldChunk::Bytes() const
	{
		return sizeof(WorldChunk) + (Height.capacity() + Surface.capacity()) * sizeof(float) + Water.capacity() + Biome.capacity() +
			Nodes.capacity() * sizeof(ChunkNode);
	}

	uint64_t ChunkHash(const WorldChunk& c)
	{
		uint64_t h = 14695981039346656037ull;
		h = Mix(h, &c.Key.X, sizeof c.Key.X);
		h = Mix(h, &c.Key.Z, sizeof c.Key.Z);
		if (!c.Height.empty()) h = Mix(h, c.Height.data(), c.Height.size() * sizeof(float));
		if (!c.Surface.empty()) h = Mix(h, c.Surface.data(), c.Surface.size() * sizeof(float));
		if (!c.Water.empty()) h = Mix(h, c.Water.data(), c.Water.size());
		if (!c.Biome.empty()) h = Mix(h, c.Biome.data(), c.Biome.size());
		for (const ChunkNode& n : c.Nodes)
		{
			const float f[] = { n.Position.x, n.Position.y };
			h = Mix(h, f, sizeof f);
			h = Mix(h, &n.Id, sizeof n.Id);
		}
		return h;
	}

	glm::vec2 RiverWarp(const WorldPlan& plan, glm::vec2 p)
	{
		const uint32_t seed = plan.Desc.Seed * 2654435761u ^ 0x6a09e667u;
		return p + 160.0f * glm::vec2(TerrainNoise::Fbm(p.x / 300.0f, p.y / 300.0f, 3, seed + 21u) - 0.5f,
			TerrainNoise::Fbm(p.x / 300.0f, p.y / 300.0f, 3, seed + 22u) - 0.5f);
	}

	std::array<float, kClimateZoneCount> PlanZonesAt(const WorldPlan& plan, glm::vec2 p)
	{
		std::array<float, kClimateZoneCount> z{};
		const Field f(plan);
		const uint32_t seed = plan.Desc.Seed * 2654435761u ^ 0x6a09e667u;
		const glm::vec2 jitter(TerrainNoise::ValueNoise(p.x / 90.0f, p.y / 90.0f, seed + 11u) - 0.5f, TerrainNoise::ValueNoise(p.x / 90.0f, p.y / 90.0f, seed + 12u) - 0.5f);
		const glm::vec2 c = f.Centres(p + jitter * (0.7f * plan.Desc.Cell));
		const int i = static_cast<int>(std::floor(c.x)), j = static_cast<int>(std::floor(c.y));
		const float tx = c.x - static_cast<float>(i), ty = c.y - static_cast<float>(j);
		float total = 0.0f;
		auto add = [&](uint8_t b, float w)
		{
			if (b == kNoBiome || b >= plan.BiomeZones.size() || w <= 0.0f) return;
			z[plan.BiomeZones[b]] += w;
			total += w;
		};
		for (int y = 0; y < 2; ++y)
			for (int x = 0; x < 2; ++x)
			{
				const size_t k = f.Cell(i + x, j + y);
				const float w = (x ? tx : 1.0f - tx) * (y ? ty : 1.0f - ty);
				const float first = static_cast<float>(plan.BiomeWeight[k]) / 255.0f;
				add(plan.Biome[k], w * first);
				add(plan.Biome2[k], w * (1.0f - first));
			}
		if (total <= 0.0f) { z = {}; z[static_cast<size_t>(ClimateZone::Temperate)] = 1.0f; return z; }
		for (float& v : z) v /= total;
		return z;
	}

	float ChunkGroundAt(const WorldPlan& plan, const ChunkDesc& desc, glm::vec2 p, uint8_t* water, float* surface, uint8_t* biome, float* outcrop)
	{
		if (outcrop) *outcrop = 0.0f;
		const Field f(plan);
		const uint32_t seed = plan.Desc.Seed * 2654435761u ^ 0x6a09e667u;
		// The plan's relief, and the detail it does not hold (more on its slopes, none by the water, where the beds and shores take over).
		const float base = f.Bicubic(plan.Height, p);
		float g = base;
		const float calm = Smoothstep(0.0f, 400.0f, f.Bilinear(plan.FreshWater, p)) * Smoothstep(0.0f, 400.0f, f.Bilinear(plan.Coast, p));
		if (desc.Detail > 0.0f)
		{
			const float slope = f.Bilinear(plan.Slope, p);
			const float amp = desc.Detail * std::min(28.0f, 1.5f + 0.7f * slope) * calm;
			const float hills = TerrainNoise::Fbm(p.x / desc.DetailScale, p.y / desc.DetailScale, 5, seed) - 0.5f;
			const float bumps = TerrainNoise::Fbm(p.x / 24.0f, p.y / 24.0f, 2, seed + 7u) - 0.5f;
			g += amp * 2.0f * hills + desc.Detail * 0.6f * bumps * calm;
			// the ground each climate zone gives (the continent graph's zone_relief, the same function): the steppe's worn plains and swells,
			// the taiga's hummocks, the tundra's ridges and knobs, the desert's dunes; none by the water
			if (calm > 0.0f && !plan.BiomeZones.empty())
			{
				const std::array<float, kClimateZoneCount> z = PlanZonesAt(plan, p);
				auto of = [&](ClimateZone c) { return z[static_cast<size_t>(c)]; };
				float rock = 0.0f;
				const float relief = ZoneReliefAt(p, g, base, of(ClimateZone::Taiga), of(ClimateZone::Steppe), of(ClimateZone::Desert), of(ClimateZone::Tundra), ZoneReliefParams(), seed + 41u, &rock);
				g += (relief - g) * calm * desc.Detail;
				if (outcrop) *outcrop = rock * calm;
			}
		}
		int ci = 0, cj = 0;
		f.Locate(p, ci, cj);
		// The coast. The plan's shore (cells of 256 m) is a smooth curve and its slope a ramp into the sea; here, near it (pure functions of the
		// point, so the chunks meet), it wanders into bays and headlands, the headlands the noise picks stand over the sea on cliffs (walls in
		// tiers, a plateau behind them falling back to the land), the sea is deep at their foot with stacks off them, and the coves between
		// keep their low shore (the local map's beaches).
		{
			const bool landHere = base >= 0.0f;
			float nearSea = 0.0f;   // 1 at the shore, 0 far from it on either side
			if (landHere) nearSea = 1.0f - Smoothstep(250.0f, 700.0f, f.Bilinear(plan.Coast, p));
			else
			{
				float toLand = 1e30f;
				for (int y = -3; y <= 3; ++y)
					for (int x = -3; x <= 3; ++x)
					{
						const int i = ci + x, j = cj + y;
						if (i < 0 || j < 0 || i >= f.N || j >= f.N || plan.Height[f.Cell(i, j)] < 0.0f) continue;
						toLand = std::min(toLand, glm::length(p - plan.CellCentre(static_cast<uint32_t>(i), static_cast<uint32_t>(j))));
					}
				nearSea = 1.0f - Smoothstep(350.0f, 800.0f, toLand);
			}
			if (nearSea > 0.0f && desc.Coasts)
			{
				// the shoreline wanders: the plan's relief read at a point moved some 200 m (bays, headlands) and some 60 m (coves on them)
				auto warped = [&](glm::vec2 q)
				{
					const glm::vec2 big(TerrainNoise::Fbm(q.x / 520.0f, q.y / 520.0f, 3, seed + 81u) - 0.5f, TerrainNoise::Fbm(q.x / 520.0f, q.y / 520.0f, 3, seed + 82u) - 0.5f);
					const glm::vec2 small(TerrainNoise::Fbm(q.x / 140.0f, q.y / 140.0f, 2, seed + 83u) - 0.5f, TerrainNoise::Fbm(q.x / 140.0f, q.y / 140.0f, 2, seed + 84u) - 0.5f);
					return f.Bicubic(plan.Height, q + nearSea * (520.0f * big + 170.0f * small));
				};
				const float e = warped(p);
				g += e - base;
				// how far inland of the new shoreline (negative out at sea): the height over the slope, measured a few metres apart
				const float gx = (warped(p + glm::vec2(6.0f, 0.0f)) - e) / 6.0f, gz = (warped(p + glm::vec2(0.0f, 6.0f)) - e) / 6.0f;
				const float slope = std::sqrt(gx * gx + gz * gz);
				const float inland = std::clamp(e / std::max(slope, 0.002f), -600.0f, 600.0f);
				// ... trusted only where it is the sea's shore: down the slope, that far and a little more, the ground is under the sea (out at
				// sea, up the slope it is land); low flat ground inland (a hollow, a plain a few metres up) is no shore and gets no cliff
				// (a weight, not a switch: where it turned on and off at once the cliffs would stand up as walls inland)
				float shore = 0.0f;
				if (slope > 0.0005f && std::abs(inland) < 400.0f)
				{
					const glm::vec2 down = -glm::vec2(gx, gz) / slope;
					const float beyond = warped(p + down * (inland + (inland >= 0.0f ? 14.0f : -14.0f)));
					shore = (inland >= 0.0f ? Smoothstep(0.0f, -3.0f, beyond) : Smoothstep(0.0f, 3.0f, beyond)) * (1.0f - Smoothstep(250.0f, 400.0f, std::abs(inland)));
				}
				// the headlands with cliffs (a third of the coast, in stretches of some hundreds of metres) and their height
				// (not weighed by `shore`: the plateau behind a cliff must not stand up or sink where that estimate changes inland)
				const float cliff = nearSea * Smoothstep(0.52f, 0.66f, TerrainNoise::ValueNoise(p.x / 650.0f, p.y / 650.0f, seed + 91u));
				// the coves: a beach some 35 m wide (sand a little over the sea, rising 4 in 100), where no cliff is
				if (shore > 0.0f && inland > 0.0f && inland < 60.0f)
				{
					const float beach = (0.25f + 0.04f * inland) + Smoothstep(35.0f, 60.0f, inland) * 40.0f;
					g = glm::mix(g, std::min(g, beach), shore * nearSea * (1.0f - Smoothstep(0.2f, 0.5f, cliff)));
				}
				if (cliff > 0.0f)
				{
					const float tall = 14.0f + 36.0f * TerrainNoise::ValueNoise(p.x / 260.0f, p.y / 260.0f, seed + 93u);
					if (e > 0.0f)
					{
						// the plateau: the land lifted, less and less back from the sea (the plan's own distance to it: smooth, so no wall inland);
						// it meets the sea at the shoreline as a wall, in three tiers over its first 18 m where the shore is sure (strata: a rise, a
						// ledge, a rise...), sheer where it is not
						const float back = 1.0f - Smoothstep(140.0f, 420.0f, f.Bilinear(plan.Coast, p));
						// (the ledges are not even: each tier's share of the height wanders along the coast)
						const float t = std::clamp(inland / 18.0f, 0.0f, 1.0f) * 3.0f;
						const float step = std::floor(std::min(t, 2.999f));
						const float lean = 0.25f * (TerrainNoise::ValueNoise(p.x / 90.0f, p.y / 90.0f, seed + 102u) - 0.5f);
						const float tier = std::clamp((step + Smoothstep(0.55f, 1.0f, t - step)) / 3.0f + lean * Smoothstep(0.0f, 1.0f, t) * (1.0f - Smoothstep(2.0f, 3.0f, t)), 0.0f, 1.0f);
						g += cliff * tall * back * glm::mix(1.0f, tier, shore);
						if (outcrop) *outcrop = std::max(*outcrop, cliff * back * shore * (1.0f - Smoothstep(14.0f, 24.0f, inland)));
					}
					else
					{
						// deep water at the foot, and the stacks the sea left: one in some 64 m cells within 170 m of the wall
						g -= cliff * 6.0f * Smoothstep(0.0f, 8.0f, -inland) * (1.0f - Smoothstep(60.0f, 160.0f, -inland));
						if (-inland > 6.0f && -inland < 170.0f)
						{
							const glm::vec2 cell = glm::floor(p / 64.0f);
							for (int y = -1; y <= 1; ++y)
								for (int x = -1; x <= 1; ++x)
								{
									const glm::vec2 c = cell + glm::vec2(static_cast<float>(x), static_cast<float>(y));
									const float roll = TerrainNoise::ValueNoise(c.x + 0.5f, c.y + 0.5f, seed + 95u);
									if (roll > 0.3f) continue;
									const glm::vec2 at = (c + glm::vec2(0.2f + 0.6f * TerrainNoise::ValueNoise(c.x + 0.5f, c.y + 0.5f, seed + 96u),
										0.2f + 0.6f * TerrainNoise::ValueNoise(c.x + 0.5f, c.y + 0.5f, seed + 97u))) * 64.0f;
									// a ragged outline (its radius by the bearing), a broken top and a skirt of fallen rock at its foot; too low a stack is
									// none (a flat rock awash looks like a sandbar)
									const float r = 5.0f + 8.0f * roll / 0.3f;
									const glm::vec2 q = p - at;
									const float d = glm::length(q);
									if (d >= 1.6f * r) continue;
									const float rim = r * (0.7f + 0.6f * TerrainNoise::ValueNoise(q.x / (0.6f * r) + c.x * 7.0f, q.y / (0.6f * r) + c.y * 7.0f, seed + 99u));
									const float stack = cliff * tall * (0.45f + 0.4f * TerrainNoise::ValueNoise(c.x + 0.5f, c.y + 0.5f, seed + 98u));
									if (stack < 6.0f) continue;
									const float crown = 1.0f - 0.18f * TerrainNoise::ValueNoise(p.x / 5.0f, p.y / 5.0f, seed + 100u);
									const float column = stack * crown * (1.0f - Smoothstep(0.75f * rim, rim, d));
									const float skirt = 0.18f * stack * (1.0f - Smoothstep(rim, 1.6f * rim, d)) * (0.6f + 0.8f * TerrainNoise::ValueNoise(p.x / 3.0f, p.y / 3.0f, seed + 101u));
									g = std::max(g, std::max(column, skirt - 1.0f));
									if (outcrop) *outcrop = std::max(*outcrop, cliff);
								}
						}
					}
				}
			}
		}
		WorldWater w = WorldWater::None;
		float top = g;
		// Rivers: a bed along the line from each river cell's centre to where its water goes, as wide and deep as its flow, in a valley floor
		// that slopes with the river (the line's level from the two centres).
		if (f.Bilinear(plan.FreshWater, p) < 700.0f)
		{
			// The bed meanders: the distance is taken at a point the noise moves (up to some 80 m), so the line between centres bends.
			const glm::vec2 q = RiverWarp(plan, p);
			float bestD = 1e30f, bank = 0.0f, half = 0.0f, depth = 0.0f;
			for (int y = -2; y <= 2; ++y)
				for (int x = -2; x <= 2; ++x)
				{
					const int i = ci + x, j = cj + y;
					if (i < 0 || j < 0 || i >= f.N || j >= f.N || f.Water(i, j) != WorldWater::River) continue;
					const RiverReach r = ReachOf(f, i, j);
					for (int k = 0; k < kRiverPieces; ++k)
					{
						const glm::vec2 a = r.Points[k], ab = r.Points[k + 1] - a;
						const float len2 = glm::dot(ab, ab);
						const float t = len2 > 0.0f ? std::clamp(glm::dot(q - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
						const float d = glm::length(q - (a + ab * t));
						if (d < bestD)
						{
							bestD = d;
							half = r.Half;
							depth = r.Depth;
							bank = glm::mix(r.HighA, r.HighB, (static_cast<float>(k) + t) / static_cast<float>(kRiverPieces));
						}
					}
				}
			const float reach = 3.0f * half + 30.0f;
			if (bestD < reach)
			{
				if (bestD < half)
				{
					const float r = bestD / half;
					g = bank - 0.4f - depth * (1.0f - r * r);
					top = bank - 0.4f;
					w = WorldWater::River;
				}
				else
				{
					const float s = Smoothstep(half, reach, bestD);
					g = bank + (g - bank) * s;
				}
			}
		}
		// Lakes: the water stands at its basin's level wherever the ground near a lake cell lies below it.
		if (w == WorldWater::None)
		{
			// (by the distance to the lake cells' centres, not by the cell the point is in: no straight shore along a cell's edge)
			float level = -1e30f, nearest = 1e30f, nearLevel = 0.0f;
			const float within = 1.6f * plan.Desc.Cell;
			for (int y = -2; y <= 2; ++y)
				for (int x = -2; x <= 2; ++x)
				{
					const int i = ci + x, j = cj + y;
					if (i < 0 || j < 0 || i >= f.N || j >= f.N || f.Water(i, j) != WorldWater::Lake) continue;
					const float d = glm::length(p - plan.CellCentre(static_cast<uint32_t>(i), static_cast<uint32_t>(j)));
					if (d < within) level = std::max(level, plan.WaterLevel[f.Cell(i, j)]);
					if (d < nearest) { nearest = d; nearLevel = plan.WaterLevel[f.Cell(i, j)]; }
				}
			if (g < level - 0.2f) { w = WorldWater::Lake; top = level; }
			else if (nearest < 2.4f * plan.Desc.Cell)
			{
				// past the reach of the lake's cells, low ground is held up to a low rim over its level: the water ends on a bank, not on an arc
				const float c = plan.Desc.Cell;
				const float s = Smoothstep(1.2f * c, 1.6f * c, nearest) * (1.0f - Smoothstep(1.6f * c, 2.4f * c, nearest));
				if (g < nearLevel + 0.4f) g = glm::mix(g, nearLevel + 0.4f, s);
			}
		}
		if (w == WorldWater::None && g < 0.0f) { w = WorldWater::Ocean; top = 0.0f; }
		if (w == WorldWater::None) top = g;
		if (water) *water = static_cast<uint8_t>(w);
		if (surface) *surface = top;
		if (biome)
		{
			if (w != WorldWater::None && w != WorldWater::River) *biome = kNoBiome;
			else
			{
				// The plan's two biomes of a cell, mixed by its weight sample by sample, over a wavering border (no square cells on the ground).
				const glm::vec2 jitter(TerrainNoise::ValueNoise(p.x / 90.0f, p.y / 90.0f, seed + 11u) - 0.5f, TerrainNoise::ValueNoise(p.x / 90.0f, p.y / 90.0f, seed + 12u) - 0.5f);
				int bi = 0, bj = 0;
				f.Locate(p + jitter * (0.7f * plan.Desc.Cell), bi, bj);
				size_t k = f.Cell(bi, bj);
				// on a shore the ground may rise above the sea where the plan's cell is still sea: the nearest land cell's biome
				for (int ring = 0; plan.Biome[k] == kNoBiome && ring <= 3; ++ring)
					for (int y = -ring; y <= ring && plan.Biome[k] == kNoBiome; ++y)
						for (int x = -ring; x <= ring; ++x)
							if (std::max(std::abs(x), std::abs(y)) == ring && plan.Biome[f.Cell(ci + x, cj + y)] != kNoBiome) { k = f.Cell(ci + x, cj + y); break; }
				// patches some tens of metres across, not a speckle of samples
				const float patch = 0.75f * TerrainNoise::Fbm(p.x / 60.0f, p.y / 60.0f, 3, seed + 13u) + 0.25f * TerrainNoise::ValueNoise(p.x / 9.0f, p.y / 9.0f, seed + 14u);
				const float pick = std::clamp((patch - 0.5f) * 2.2f + 0.5f, 0.0f, 1.0f) * 255.0f;
				*biome = (plan.Biome2[k] != kNoBiome && pick > static_cast<float>(plan.BiomeWeight[k])) ? plan.Biome2[k] : plan.Biome[k];
			}
		}
		return g;
	}

	int ChunksPerSide(const WorldPlan& plan, const ChunkDesc& desc)
	{
		return static_cast<int>(std::ceil(static_cast<float>(plan.N) * plan.Desc.Cell / desc.Size - 1e-4f));
	}

	ChunkKey ChunkKeyAt(const WorldPlan& plan, const ChunkDesc& desc, glm::vec2 p)
	{
		const glm::vec2 c = (p - plan.Min) / desc.Size;
		return { static_cast<int32_t>(std::floor(c.x)), static_cast<int32_t>(std::floor(c.y)) };
	}

	WorldChunk BuildChunk(const WorldPlan& plan, const ChunkDesc& desc, ChunkKey key, const std::vector<ChunkEdit>& edits)
	{
		WorldChunk c;
		c.Key = key;
		c.Size = desc.Size;
		c.Samples = std::max(2u, desc.Samples);
		c.Min = plan.Min + glm::vec2(static_cast<float>(key.X), static_cast<float>(key.Z)) * desc.Size;
		const size_t count = static_cast<size_t>(c.Samples) * c.Samples;
		c.Height.resize(count);
		c.Surface.resize(count);
		c.Water.resize(count);
		c.Biome.resize(count);
		std::vector<ChunkEdit> near;
		const glm::vec2 lo = c.Min, hi = c.Min + desc.Size;
		for (const ChunkEdit& e : edits)
			if (glm::length(e.Centre - glm::clamp(e.Centre, lo, hi)) < e.Radius) near.push_back(e);
		c.Edits = static_cast<uint32_t>(near.size());
		// Every sample at its global index, so the border samples two chunks share are computed from the same position.
		const double spacing = static_cast<double>(desc.Size) / static_cast<double>(c.Samples - 1);
		const int64_t gx0 = static_cast<int64_t>(key.X) * (c.Samples - 1), gz0 = static_cast<int64_t>(key.Z) * (c.Samples - 1);
		for (uint32_t j = 0; j < c.Samples; ++j)
			for (uint32_t i = 0; i < c.Samples; ++i)
			{
				const glm::vec2 p(static_cast<float>(static_cast<double>(plan.Min.x) + static_cast<double>(gx0 + i) * spacing),
					static_cast<float>(static_cast<double>(plan.Min.y) + static_cast<double>(gz0 + j) * spacing));
				const size_t k = c.Index(i, j);
				float surface = 0.0f;
				c.Height[k] = ChunkGroundAt(plan, desc, p, &c.Water[k], &surface, &c.Biome[k]);
				if (!near.empty())
				{
					const float e = EditAt(near, p);
					c.Height[k] += e;
					if (c.Water[k] == static_cast<uint8_t>(WorldWater::None)) surface = c.Height[k];
					else surface = std::max(surface, c.Height[k]);
				}
				c.Surface[k] = surface;
			}
		// The deposits: per plan cell and material, a number drawn from the cell, the material and the deposit's number (so it is the same
		// whichever chunk asks); a chunk keeps those in it, on dry ground.
		const float cell = plan.Desc.Cell;
		const int i0 = std::max(0, static_cast<int>(std::floor((lo.x - plan.Min.x) / cell))), i1 = std::min(static_cast<int>(plan.N) - 1, static_cast<int>(std::floor((hi.x - plan.Min.x) / cell)));
		const int j0 = std::max(0, static_cast<int>(std::floor((lo.y - plan.Min.y) / cell))), j1 = std::min(static_cast<int>(plan.N) - 1, static_cast<int>(std::floor((hi.y - plan.Min.y) / cell)));
		for (int j = j0; j <= j1 && !plan.Materials.empty(); ++j)
			for (int i = i0; i <= i1; ++i)
			{
				const size_t cellIndex = plan.Index(static_cast<uint32_t>(i), static_cast<uint32_t>(j));
				const MaterialMask mask = plan.Materials[cellIndex];
				if (!mask) continue;
				const glm::vec2 cellMin = plan.Min + glm::vec2(static_cast<float>(i), static_cast<float>(j)) * cell;
				for (int m = 0; m < kWorldMaterialCount; ++m)
				{
					const auto mat = static_cast<WorldMaterial>(m);
					if (!(mask & MaterialBit(mat))) continue;
					const float expected = desc.NodesPerKm2 * plan.CellArea() * (HeavyMaterial(mat) ? 1.0f / 3.0f : 1.0f);
					const int n = static_cast<int>(std::floor(expected + Unit(plan.Desc.Seed, cellIndex, static_cast<uint64_t>(m), 0)));
					for (int k = 0; k < n; ++k)
					{
						const uint64_t id = static_cast<uint64_t>(k) + 1;
						const glm::vec2 pos = cellMin + glm::vec2(Unit(plan.Desc.Seed, cellIndex, static_cast<uint64_t>(m), id * 2),
							Unit(plan.Desc.Seed, cellIndex, static_cast<uint64_t>(m), id * 2 + 1)) * cell;
						if (pos.x < lo.x || pos.y < lo.y || pos.x >= hi.x || pos.y >= hi.y) continue;
						uint8_t w = 0;
						ChunkGroundAt(plan, desc, pos, &w);
						if (w != static_cast<uint8_t>(WorldWater::None)) continue;
						ChunkNode node;
						node.Position = pos;
						node.Material = mat;
						node.Id = static_cast<uint32_t>(SplitMix(cellIndex * 64 + static_cast<uint64_t>(m) * 4 + static_cast<uint64_t>(k)) & 0xffffffffu);
						c.Nodes.push_back(node);
					}
				}
			}
		return c;
	}

	// ---- The streamer ----------------------------------------------------------------------------------------------------------------------

	ChunkStreamer::ChunkStreamer(const WorldPlan& plan, const ChunkDesc& desc) : m_Plan(plan), m_Desc(desc) {}

	bool ChunkStreamer::Inside(ChunkKey key) const
	{
		const int n = ChunksPerSide(m_Plan, m_Desc);
		return key.X >= 0 && key.Z >= 0 && key.X < n && key.Z < n;
	}

	float ChunkStreamer::Distance(ChunkKey key, glm::vec2 p) const
	{
		const glm::vec2 lo = m_Plan.Min + glm::vec2(static_cast<float>(key.X), static_cast<float>(key.Z)) * m_Desc.Size;
		return glm::length(p - glm::clamp(p, lo, lo + m_Desc.Size));
	}

	const WorldChunk* ChunkStreamer::Find(ChunkKey key) const
	{
		const auto it = m_Chunks.find(key.Packed());
		return it == m_Chunks.end() ? nullptr : &it->second;
	}

	const WorldChunk* ChunkStreamer::At(glm::vec2 p) const { return Find(KeyAt(p)); }

	bool ChunkStreamer::HeightAt(glm::vec2 p, float& height) const
	{
		const WorldChunk* c = At(p);
		if (!c) return false;
		height = c->HeightAt(p.x, p.y);
		return true;
	}

	std::vector<ChunkEdit> ChunkStreamer::EditsFor(ChunkKey key) const
	{
		std::vector<ChunkEdit> out;
		for (const ChunkEdit& e : m_Edits)
			if (Distance(key, e.Centre) < e.Radius) out.push_back(e);
		return out;
	}

	ChunkStreamer::Work ChunkStreamer::Update(const std::vector<glm::vec2>& foci, const ChunkStreamConfig& config)
	{
		Work work;
		auto nearest = [&](ChunkKey key)
		{
			float d = 1e30f;
			for (const glm::vec2& f : foci) d = std::min(d, Distance(key, f));
			return d;
		};
		// What is wanted and missing, nearest first (then by key: the same order every time).
		struct Want { float D; uint64_t Packed; ChunkKey Key; };
		std::vector<Want> wants;
		const int reach = static_cast<int>(std::ceil(config.LoadRadius / m_Desc.Size)) + 1;
		for (const glm::vec2& f : foci)
		{
			const ChunkKey c = KeyAt(f);
			for (int z = c.Z - reach; z <= c.Z + reach; ++z)
				for (int x = c.X - reach; x <= c.X + reach; ++x)
				{
					const ChunkKey k{ x, z };
					if (!Inside(k) || m_Chunks.count(k.Packed()) || Distance(k, f) > config.LoadRadius) continue;
					wants.push_back({ nearest(k), k.Packed(), k });
				}
		}
		std::sort(wants.begin(), wants.end(), [](const Want& a, const Want& b) { return a.D < b.D || (a.D == b.D && a.Packed < b.Packed); });
		wants.erase(std::unique(wants.begin(), wants.end(), [](const Want& a, const Want& b) { return a.Packed == b.Packed; }), wants.end());
		work.Wanted = static_cast<int>(wants.size());
		const size_t builds = std::min(wants.size(), static_cast<size_t>(std::max(0, config.MaxBuilds)));
		std::vector<WorldChunk> built(builds);
		std::vector<std::vector<ChunkEdit>> edits(builds);
		for (size_t k = 0; k < builds; ++k) edits[k] = EditsFor(wants[k].Key);
		Jobs::ForEach(builds, [&](size_t k) { built[k] = BuildChunk(m_Plan, m_Desc, wants[k].Key, edits[k]); }, 1);
		for (size_t k = 0; k < builds; ++k)
		{
			work.Built.push_back(wants[k].Key);
			m_Chunks[wants[k].Packed] = std::move(built[k]);
			++m_BuiltCount;
		}
		// What is far from every focus goes; past the cap, the farthest go too.
		std::vector<Want> resident;
		for (const auto& [packed, chunk] : m_Chunks) resident.push_back({ nearest(chunk.Key), packed, chunk.Key });
		std::sort(resident.begin(), resident.end(), [](const Want& a, const Want& b) { return a.D > b.D || (a.D == b.D && a.Packed > b.Packed); });
		size_t left = resident.size();
		for (const Want& r : resident)
		{
			if (r.D <= config.DropRadius && left <= config.MaxResident) break;
			m_Chunks.erase(r.Packed);
			work.Dropped.push_back(r.Key);
			--left;
		}
		return work;
	}

	void ChunkStreamer::Edit(const ChunkEdit& edit)
	{
		m_Edits.push_back(edit);
		std::vector<uint64_t> touched;
		for (const auto& [packed, chunk] : m_Chunks)
			if (Distance(chunk.Key, edit.Centre) < edit.Radius) touched.push_back(packed);
		Jobs::ForEach(touched.size(), [&](size_t k)
		{
			WorldChunk& c = m_Chunks.at(touched[k]);
			c = BuildChunk(m_Plan, m_Desc, c.Key, EditsFor(c.Key));
		}, 1);
		m_BuiltCount += touched.size();
	}

	size_t ChunkStreamer::Bytes() const
	{
		size_t b = 0;
		for (const auto& [packed, chunk] : m_Chunks) b += chunk.Bytes();
		return b;
	}

	Heightmap ChunkStreamer::Stitch(glm::vec2 centre, float size, uint32_t resolution) const
	{
		Heightmap map(std::max(2u, resolution), size, centre);
		const uint32_t n = map.GetResolution();
		Jobs::ForEach(n, [&](size_t row)
		{
			const uint32_t j = static_cast<uint32_t>(row);
			for (uint32_t i = 0; i < n; ++i)
			{
				const glm::vec2 p = map.SamplePosition(i, j);
				float h = 0.0f;
				if (!HeightAt(p, h)) h = ChunkGroundAt(m_Plan, m_Desc, p) + EditAt(m_Edits, p);
				map.At(i, j) = h;
			}
		}, 8);
		return map;
	}
	namespace
	{
		// The point p whose warp is s (RiverWarp(p) == s), from a guess near it: Newton with the Jacobian by differences. False where the warp
		// folds (no single point) or the guess is too far off.
		bool InvertRiverWarp(const WorldPlan& plan, glm::vec2 s, glm::vec2& p)
		{
			for (int it = 0; it < 14; ++it)
			{
				const glm::vec2 w = RiverWarp(plan, p);
				const glm::vec2 r = s - w;
				if (glm::dot(r, r) < 0.04f) return true;
				const glm::vec2 dx = RiverWarp(plan, p + glm::vec2(1.0f, 0.0f)) - w, dz = RiverWarp(plan, p + glm::vec2(0.0f, 1.0f)) - w;
				const float det = dx.x * dz.y - dz.x * dx.y;
				if (det < 0.05f) return false;   // folded (or nearly): the bed has more than one branch here
				glm::vec2 d((r.x * dz.y - dz.x * r.y) / det, (dx.x * r.y - dx.y * r.x) / det);
				const float len = glm::length(d);
				if (len > 40.0f) d *= 40.0f / len;
				p += d;
			}
			return glm::length(RiverWarp(plan, p) - s) < 0.5f;
		}

		// The samples of one connected body of water (4-neighbours of `kind`), as a LakeBody with its mask: those samples and, around them, the
		// ground just under its level (the shore the drawn water reaches).
		LakeBody WaterBody(const Heightmap& hm, const std::vector<uint32_t>& cells, float level, bool sea)
		{
			const uint32_t n = hm.GetResolution();
			uint32_t i0 = n, j0 = n, i1 = 0, j1 = 0;
			for (const uint32_t c : cells)
			{
				const uint32_t i = c % n, j = c / n;
				i0 = std::min(i0, i); i1 = std::max(i1, i); j0 = std::min(j0, j); j1 = std::max(j1, j);
			}
			i0 = i0 > 0 ? i0 - 1 : 0; j0 = j0 > 0 ? j0 - 1 : 0; i1 = std::min(n - 1, i1 + 1); j1 = std::min(n - 1, j1 + 1);
			LakeBody b;
			b.Present = true;
			b.Sea = sea;
			b.Level = level;
			const float sp = hm.GetSpacing();
			b.Mask.Origin = hm.SamplePosition(i0, j0);
			b.Mask.Spacing = sp;
			b.Mask.W = static_cast<int>(i1 - i0 + 1);
			b.Mask.H = static_cast<int>(j1 - j0 + 1);
			b.Mask.Cells.assign(static_cast<size_t>(b.Mask.W) * static_cast<size_t>(b.Mask.H), 0);
			auto at = [&](uint32_t i, uint32_t j) -> uint8_t& { return b.Mask.Cells[static_cast<size_t>(j - j0) * static_cast<size_t>(b.Mask.W) + (i - i0)]; };
			for (const uint32_t c : cells) at(c % n, c / n) = 1;
			std::vector<uint32_t> rim;
			for (const uint32_t c : cells)
			{
				const uint32_t i = c % n, j = c / n;
				for (int y = -1; y <= 1; ++y)
					for (int x = -1; x <= 1; ++x)
					{
						const int ii = static_cast<int>(i) + x, jj = static_cast<int>(j) + y;
						if (ii < static_cast<int>(i0) || jj < static_cast<int>(j0) || ii > static_cast<int>(i1) || jj > static_cast<int>(j1)) continue;
						if (!at(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj)) && hm.At(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj)) < level)
							rim.push_back(static_cast<uint32_t>(jj) * n + static_cast<uint32_t>(ii));
					}
			}
			for (const uint32_t c : rim) at(c % n, c / n) = 1;
			b.Center = 0.5f * (hm.SamplePosition(i0, j0) + hm.SamplePosition(i1, j1));
			float radius = 0.0f, deepest = 0.0f;
			double volume = 0.0;
			for (const uint32_t c : cells)
			{
				const uint32_t i = c % n, j = c / n;
				radius = std::max(radius, glm::distance(b.Center, hm.SamplePosition(i, j)));
				const float depth = std::max(0.0f, level - hm.At(i, j));
				deepest = std::max(deepest, depth);
				volume += static_cast<double>(depth) * sp * sp;
			}
			b.Radius = radius + sp;
			b.Outlet = b.Center;
			b.Area = static_cast<float>(cells.size()) * sp * sp;
			b.Volume = static_cast<float>(volume);
			b.MaxDepth = deepest;
			return b;
		}
	}

	PlanLocalGround BuildPlanLocalGround(const WorldPlan& plan, const WorldBiomeCatalog& catalog, glm::vec2 site, float size, uint32_t resolution,
		const ChunkDesc& desc, const std::vector<ChunkEdit>& edits)
	{
		PlanLocalGround g;
		g.Site = site;
		g.Size = size;
		const uint32_t n = std::max(2u, resolution);
		g.Height = Heightmap(n, size);
		const size_t count = static_cast<size_t>(n) * n;
		std::vector<uint8_t> water(count);
		std::vector<float> surface(count);
		g.PlanBiome.resize(count);
		g.LocalBiome.resize(count);
		g.Moisture.resize(count);
		g.Fertility.resize(count);
		g.Dryness.resize(count);
		g.Wetness.resize(count);
		for (auto& zf : g.Zones) zf.resize(count);
		g.Temperature.resize(count);
		g.Variant.resize(count);
		g.Outcrop.resize(count);
		std::vector<ChunkEdit> near;
		const glm::vec2 lo = site - 0.5f * size, hi = site + 0.5f * size;
		for (const ChunkEdit& e : edits)
			if (glm::length(e.Centre - glm::clamp(e.Centre, lo, hi)) < e.Radius) near.push_back(e);
		float maxWood = 0.0f;
		for (const WorldBiomeDef& b : catalog.Biomes) maxWood = std::max(maxWood, b.Wood);
		const uint32_t seed = plan.Desc.Seed * 2654435761u ^ 0x6a09e667u;
		const Field f(plan);
		Heightmap& hm = g.Height;
		// The samples, as a chunk has them (the same function at the same world points), and the plan's fertility and wood there.
		Jobs::ForEach(n, [&](size_t row)
		{
			const uint32_t j = static_cast<uint32_t>(row);
			for (uint32_t i = 0; i < n; ++i)
			{
				const glm::vec2 p = site + hm.SamplePosition(i, j);
				const size_t k = g.Index(i, j);
				float top = 0.0f;
				float h = ChunkGroundAt(plan, desc, p, &water[k], &top, &g.PlanBiome[k], &g.Outcrop[k]);
				if (!near.empty())
				{
					h += EditAt(near, p);
					top = water[k] == static_cast<uint8_t>(WorldWater::None) ? h : std::max(top, h);
				}
				hm.At(i, j) = h;
				surface[k] = top;
				g.Fertility[k] = plan.Fertility.empty() ? 0.5f : std::clamp(f.Bilinear(plan.Fertility, p), 0.0f, 1.0f);
				std::array<float, kClimateZoneCount> zones = PlanZonesAt(plan, p);
				// The height outweighs the zone (the catalogue's alpine meadow starts at 1 800 m): from 1 100 to 1 500 m the broadleaf wood gives
				// way to conifers, from 1 500 to 1 850 m the conifers to the treeless meadow (the tree line), whatever the zones mixed around say.
				// The temperature, at this very height: its cell's, less 6.5 degrees a kilometre above the cell's mean height.
				const float local = f.Bilinear(plan.Temperature, p) - 0.0065f * (h - f.Bicubic(plan.Height, p));
				const float treeless = Smoothstep(1500.0f, 1850.0f, h);   // (above the tree line: the groves thin out to nothing)
				{
					float& temperate = zones[static_cast<size_t>(ClimateZone::Temperate)];
					float& taiga = zones[static_cast<size_t>(ClimateZone::Taiga)];
					float& tundra = zones[static_cast<size_t>(ClimateZone::Tundra)];
					const float conifer = Smoothstep(1100.0f, 1500.0f, h), bare = treeless;
					const float toTaiga = temperate * conifer;
					temperate -= toTaiga;
					taiga += toTaiga;
					const float toTundra = taiga * bare;
					taiga -= toTundra;
					tundra += toTundra;
				}
				for (int z = 0; z < kClimateZoneCount; ++z) g.Zones[static_cast<size_t>(z)][k] = zones[static_cast<size_t>(z)];
				g.Temperature[k] = std::clamp((local + 8.0f) / 36.0f, 0.0f, 1.0f);
				g.Variant[k] = std::clamp((TerrainNoise::Fbm(p.x / 170.0f, p.y / 170.0f, 3, seed + 33u) - 0.5f) * 2.2f + 0.5f, 0.0f, 1.0f);
				// Groves: clumps some tens of metres across, as many as the biome's wood (its share of the land under trees).
				const uint8_t b = g.PlanBiome[k];
				// (the share under trees grows faster than the wood: a savanna's scattered trees are no wood at all, a taiga is mostly forest)
				const float cover = (1.0f - treeless) * (b < catalog.Biomes.size() && maxWood > 0.0f ? std::clamp(0.9f * std::pow(catalog.Biomes[b].Wood / maxWood, 1.5f), 0.0f, 0.9f) : 0.0f);
				const float grove = 0.75f * TerrainNoise::Fbm(p.x / 70.0f, p.y / 70.0f, 4, seed + 31u) + 0.25f * TerrainNoise::ValueNoise(p.x / 11.0f, p.y / 11.0f, seed + 32u);
				// (Fbm stays mostly in 0.3..0.7: the cover is spread over that span)
				g.Moisture[k] = std::clamp(g.ForestThreshold + (grove - (0.7f - 0.4f * cover)), 0.0f, 1.0f);
			}
		}, 4);

		// The local biomes: water, the shore just above it, bare rock on the steep, snow on a glacier, dunes in a desert, forest or meadow.
		const float sp = hm.GetSpacing();
		const int reach = std::max(1, static_cast<int>(std::ceil(3.0f / sp)));
		int desertSamples = 0, land = 0;
		auto biomeId = [&](uint8_t b) -> const std::string& { static const std::string none; return b < catalog.Biomes.size() ? catalog.Biomes[b].Id : none; };
		for (uint32_t j = 0; j < n; ++j)
			for (uint32_t i = 0; i < n; ++i)
			{
				const size_t k = g.Index(i, j);
				const float h = hm.At(i, j);
				if (water[k] != static_cast<uint8_t>(WorldWater::None) && h < surface[k] - 0.02f) { g.LocalBiome[k] = static_cast<uint8_t>(Biome::Water); continue; }
				++land;
				const std::string& id = biomeId(g.PlanBiome[k]);
				if (id == "desert") ++desertSamples;
				g.Dryness[k] = id == "steppe" || id == "savanna" || id == "desert" ? 1.0f : id == "tundra" || id == "mediterranean" ? 0.45f : 0.0f;
				g.Wetness[k] = id == "wetland" || id == "mangrove" ? 1.0f : 0.0f;
				bool shore = false;
				for (int y = -reach; y <= reach && !shore; ++y)
					for (int x = -reach; x <= reach; ++x)
					{
						const int ii = static_cast<int>(i) + x, jj = static_cast<int>(j) + y;
						if (ii < 0 || jj < 0 || ii >= static_cast<int>(n) || jj >= static_cast<int>(n)) continue;
						const size_t o = g.Index(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj));
						if (water[o] != static_cast<uint8_t>(WorldWater::None) && h < surface[o] + 0.8f) { shore = true; break; }
					}
				// the beach of a cove (ChunkGroundAt's coast): low ground with the sea within some 40 m is sand, not only the water's edge
				if (!shore && h < 1.9f)
				{
					const int beach = std::max(1, static_cast<int>(std::ceil(40.0f / sp)));
					const int stride = std::max(1, beach / 8);
					for (int y = -beach; y <= beach && !shore; y += stride)
						for (int x = -beach; x <= beach; x += stride)
						{
							const int ii = static_cast<int>(i) + x, jj = static_cast<int>(j) + y;
							if (ii < 0 || jj < 0 || ii >= static_cast<int>(n) || jj >= static_cast<int>(n)) continue;
							if (water[g.Index(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj))] == static_cast<uint8_t>(WorldWater::Ocean)) { shore = true; break; }
						}
				}
				const uint32_t il = i > 0 ? i - 1 : i, ir = std::min(n - 1, i + 1), jl = j > 0 ? j - 1 : j, jr = std::min(n - 1, j + 1);
				const float gx = (hm.At(ir, j) - hm.At(il, j)) / (static_cast<float>(ir - il) * sp), gz = (hm.At(i, jr) - hm.At(i, jl)) / (static_cast<float>(jr - jl) * sp);
				const float slopeDeg = glm::degrees(std::atan(std::sqrt(gx * gx + gz * gz)));
				const bool high = id == "alpine" || id == "glacier";
				Biome b = Biome::Meadow;
				if (shore) b = Biome::Shore;
				else if (slopeDeg > (high ? 26.0f : 33.0f)) b = Biome::Rock;
				else if (id == "glacier") b = Biome::Snow;
				else if (id == "desert") b = Biome::Dunes;
				else if (g.Moisture[k] > g.ForestThreshold) b = Biome::Forest;
				g.LocalBiome[k] = static_cast<uint8_t>(b);
			}
		g.Desert = land > 0 && desertSamples * 2 > land;
		size_t forest = 0;
		for (uint8_t b : g.LocalBiome) forest += b == static_cast<uint8_t>(Biome::Forest) ? 1u : 0u;
		g.ForestShare = land > 0 ? static_cast<float>(forest) / static_cast<float>(land) : 0.0f;

		// The lakes and the sea: each connected body of lake samples one lake (at the highest surface in it), all the sea one body.
		{
			std::vector<uint8_t> seen(count, 0);
			std::vector<uint32_t> stack, cells, sea;
			std::vector<LakeBody> lakes;
			for (size_t start = 0; start < count; ++start)
			{
				const WorldWater w = static_cast<WorldWater>(water[start]);
				if (seen[start] || (w != WorldWater::Lake && w != WorldWater::Ocean)) continue;
				if (w == WorldWater::Ocean) { seen[start] = 1; sea.push_back(static_cast<uint32_t>(start)); continue; }
				cells.clear();
				stack.assign(1, static_cast<uint32_t>(start));
				seen[start] = 1;
				float level = -1e30f;
				while (!stack.empty())
				{
					const uint32_t c = stack.back();
					stack.pop_back();
					cells.push_back(c);
					level = std::max(level, surface[c]);
					const uint32_t i = c % n, j = c / n;
					const uint32_t next[4][2] = { { i + 1, j }, { i - 1, j }, { i, j + 1 }, { i, j - 1 } };
					for (const auto& q : next)
					{
						if (q[0] >= n || q[1] >= n) continue;   // (i - 1 at 0 wraps past n)
						const uint32_t o = q[1] * n + q[0];
						if (!seen[o] && water[o] == static_cast<uint8_t>(WorldWater::Lake)) { seen[o] = 1; stack.push_back(o); }
					}
				}
				if (cells.size() >= 4) lakes.push_back(WaterBody(hm, cells, level, false));
			}
			std::sort(lakes.begin(), lakes.end(), [](const LakeBody& a, const LakeBody& b) { return a.Area > b.Area; });
			for (size_t k = 0; k < lakes.size(); ++k)
			{
				if (k == 0) g.Water.SetLake(lakes[k]);
				else g.Water.AddLake(lakes[k]);
			}
			g.Lakes = static_cast<int>(lakes.size());
			if (!sea.empty()) { g.Water.AddLake(WaterBody(hm, sea, 0.0f, true)); g.Sea = true; }
		}

		// The rivers: the plan's river cells near the map, chained downstream from where each starts (or enters the map) to the lake or the
		// sea it reaches, the edge, or the river it joins. Each cell's line is walked in warped space and taken back to the ground.
		{
			const int N = f.N;
			const float cell = plan.Desc.Cell;
			const float margin = 0.5f * size + 2.0f * cell;
			int ci0 = 0, cj0 = 0, ci1 = 0, cj1 = 0;
			f.Locate(site - margin, ci0, cj0);
			f.Locate(site + margin, ci1, cj1);
			auto inSet = [&](int i, int j) { return i >= ci0 && j >= cj0 && i <= ci1 && j <= cj1 && f.Water(i, j) == WorldWater::River; };
			std::vector<uint8_t> hasUp(static_cast<size_t>(N) * N, 0), used(static_cast<size_t>(N) * N, 0);
			for (int j = cj0; j <= cj1; ++j)
				for (int i = ci0; i <= ci1; ++i)
				{
					int di = i, dj = j;
					if (inSet(i, j) && f.Downstream(i, j, di, dj) && inSet(di, dj)) hasUp[f.Cell(di, dj)] = 1;
				}
			// sources first, then (a loop of cells, or what is left) any cell not yet walked; in a fixed order
			std::vector<std::pair<int, int>> starts;
			for (int pass = 0; pass < 2; ++pass)
				for (int j = cj0; j <= cj1; ++j)
					for (int i = ci0; i <= ci1; ++i)
						if (inSet(i, j) && (pass == 1 || !hasUp[f.Cell(i, j)])) starts.emplace_back(i, j);
			const float halfMap = 0.5f * size;
			for (const auto& [si, sj] : starts)
			{
				if (used[f.Cell(si, sj)]) continue;
				RiverData r;
				float widest = 0.0f, deepest = 0.0f;
				glm::vec2 guess(0.0f);
				bool haveGuess = false;
				auto flush = [&]()
				{
					if (r.Points.size() >= 2)
					{
						r.HalfWidth = widest;
						r.Depth = deepest;
						g.Water.AddRiver(r);
						++g.Rivers;
					}
					r = RiverData();
					widest = deepest = 0.0f;
				};
				int i = si, j = sj;
				while (true)
				{
					used[f.Cell(i, j)] = 1;
					const RiverReach reachOf = ReachOf(f, i, j);
					const int di = reachOf.Di, dj = reachOf.Dj;
					const bool down = reachOf.Down;
					const WorldWater dw = reachOf.Into;
					const float ha = reachOf.HighA, hb = reachOf.HighB, flow = reachOf.Flow, half = reachOf.Half, depth = reachOf.Depth;
					float len = 0.0f;
					for (int k = 0; k < kRiverPieces; ++k) len += glm::length(reachOf.Points[k + 1] - reachOf.Points[k]);
					const int steps = std::max(1, static_cast<int>(std::ceil(len / 5.0f)));
					const bool last = !down || dw != WorldWater::River || !inSet(di, dj) || used[f.Cell(di, dj)];
					for (int s = 0; s < steps + (last ? 1 : 0); ++s)
					{
						const float t = static_cast<float>(s) / static_cast<float>(steps);
						const float u = t * static_cast<float>(kRiverPieces);
						const int piece = std::min(kRiverPieces - 1, static_cast<int>(u));
						const glm::vec2 target = glm::mix(reachOf.Points[piece], reachOf.Points[piece + 1], u - static_cast<float>(piece));
						glm::vec2 p = haveGuess ? guess : target - (RiverWarp(plan, target) - target);
						if (!InvertRiverWarp(plan, target, p)) { haveGuess = false; continue; }
						guess = p;
						haveGuess = true;
						const glm::vec2 local = p - site;
						if (std::abs(local.x) > halfMap || std::abs(local.y) > halfMap) { flush(); continue; }
						// (a point that jumped, where the warp nearly folds, starts a new piece rather than drawing water across the land)
						if (!r.Points.empty() && glm::length(glm::vec2(r.Points.back().x, r.Points.back().z) - local) > 30.0f) flush();
						r.Points.emplace_back(local.x, glm::mix(ha, hb, t) - 0.4f, local.y);
						r.Speed.push_back(std::clamp(0.4f + 0.04f * std::sqrt(flow), 0.4f, 1.6f));
						r.HalfWidths.push_back(half);
						widest = std::max(widest, half);
						deepest = std::max(deepest, depth);
					}
					if (last)
					{
						if (down && dw == WorldWater::Lake) r.MouthLength = 3.0f * half;
						r.Sea = down && dw == WorldWater::Ocean;
						break;
					}
					i = di; j = dj;
				}
				flush();
			}
		}
		return g;
	}
}
