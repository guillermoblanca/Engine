#include "GB/World/Plan/PlanChunks.h"
#include "GB/Core/Jobs.h"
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

	float ChunkGroundAt(const WorldPlan& plan, const ChunkDesc& desc, glm::vec2 p, uint8_t* water, float* surface, uint8_t* biome)
	{
		const Field f(plan);
		const uint32_t seed = plan.Desc.Seed * 2654435761u ^ 0x6a09e667u;
		// The plan's relief, and the detail it does not hold (more on its slopes, none by the water, where the beds and shores take over).
		float g = f.Bicubic(plan.Height, p);
		if (desc.Detail > 0.0f)
		{
			const float slope = f.Bilinear(plan.Slope, p);
			const float calm = Smoothstep(0.0f, 400.0f, f.Bilinear(plan.FreshWater, p)) * Smoothstep(0.0f, 400.0f, f.Bilinear(plan.Coast, p));
			const float amp = desc.Detail * std::min(28.0f, 1.5f + 0.7f * slope) * calm;
			const float hills = TerrainNoise::Fbm(p.x / desc.DetailScale, p.y / desc.DetailScale, 5, seed) - 0.5f;
			const float bumps = TerrainNoise::Fbm(p.x / 24.0f, p.y / 24.0f, 2, seed + 7u) - 0.5f;
			g += amp * 2.0f * hills + desc.Detail * 0.6f * bumps * calm;
		}
		WorldWater w = WorldWater::None;
		float top = g;
		int ci = 0, cj = 0;
		f.Locate(p, ci, cj);
		// Rivers: a bed along the line from each river cell's centre to where its water goes, as wide and deep as its flow, in a valley floor
		// that slopes with the river (the line's level from the two centres).
		if (f.Bilinear(plan.FreshWater, p) < 700.0f)
		{
			// The bed meanders: the distance is taken at a point the noise moves (up to some 80 m), so the line between centres bends.
			const glm::vec2 q = p + 160.0f * glm::vec2(TerrainNoise::Fbm(p.x / 300.0f, p.y / 300.0f, 3, seed + 21u) - 0.5f,
				TerrainNoise::Fbm(p.x / 300.0f, p.y / 300.0f, 3, seed + 22u) - 0.5f);
			float bestD = 1e30f, bank = 0.0f, half = 0.0f, depth = 0.0f;
			for (int y = -2; y <= 2; ++y)
				for (int x = -2; x <= 2; ++x)
				{
					const int i = ci + x, j = cj + y;
					if (i < 0 || j < 0 || i >= f.N || j >= f.N || f.Water(i, j) != WorldWater::River) continue;
					const glm::vec2 a = plan.CellCentre(static_cast<uint32_t>(i), static_cast<uint32_t>(j));
					int di = i, dj = j;
					glm::vec2 b = a;
					float hb = plan.Height[f.Cell(i, j)];
					if (f.Downstream(i, j, di, dj))
					{
						b = plan.CellCentre(static_cast<uint32_t>(di), static_cast<uint32_t>(dj));
						const WorldWater dw = f.Water(di, dj);
						hb = dw == WorldWater::Ocean ? 0.3f : (dw == WorldWater::Lake ? plan.WaterLevel[f.Cell(di, dj)] : plan.Height[f.Cell(di, dj)]);
					}
					const glm::vec2 ab = b - a;
					const float len2 = glm::dot(ab, ab);
					const float t = len2 > 0.0f ? std::clamp(glm::dot(q - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
					const float d = glm::length(q - (a + ab * t));
					if (d < bestD)
					{
						bestD = d;
						const float flow = plan.Flow[f.Cell(i, j)];
						half = std::clamp(3.0f + 1.2f * std::sqrt(flow), 4.0f, 40.0f);
						depth = std::clamp(1.0f + 0.12f * std::sqrt(flow), 1.2f, 5.0f);
						bank = glm::mix(plan.Height[f.Cell(i, j)], hb, t);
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
			float level = -1e30f;
			const float within = 1.6f * plan.Desc.Cell;
			for (int y = -2; y <= 2; ++y)
				for (int x = -2; x <= 2; ++x)
				{
					const int i = ci + x, j = cj + y;
					if (i < 0 || j < 0 || i >= f.N || j >= f.N || f.Water(i, j) != WorldWater::Lake) continue;
					if (glm::length(p - plan.CellCentre(static_cast<uint32_t>(i), static_cast<uint32_t>(j))) < within) level = std::max(level, plan.WaterLevel[f.Cell(i, j)]);
				}
			if (g < level - 0.2f) { w = WorldWater::Lake; top = level; }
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
}
