#include "GB/World/Backdrop.h"
#include "GB/World/TerrainNoise.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	namespace
	{
		float Step(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

		// Ridged fractal noise: sharp crests where the noise crosses its middle, each octave's ridges carved into the last's
		float Ridged(float x, float z, int octaves, uint32_t seed)
		{
			float sum = 0.0f, amp = 0.5f, norm = 0.0f, weight = 1.0f;
			for (int o = 0; o < octaves; ++o, amp *= 0.5f, x *= 2.03f, z *= 2.03f)
			{
				float r = 1.0f - std::abs(2.0f * TerrainNoise::ValueNoise(x, z, seed + static_cast<uint32_t>(o) * 131u) - 1.0f);
				r *= r;
				sum += amp * r * weight;
				norm += amp;
				weight = std::clamp(r * 1.6f, 0.0f, 1.0f);
			}
			return sum / norm;
		}

		struct Place { glm::vec2 Edge; float Out; };   // the nearest point of the square, and how far outside it
		Place Locate(const BackdropDesc& d, float x, float z)
		{
			const glm::vec2 p(x, z), e = glm::clamp(p, d.Min, d.Max);
			return { e, glm::length(p - e) };
		}

		BackdropShape Normalised(BackdropShape s)
		{
			s.Peaks = std::max(s.Peaks, 0.0f); s.Hills = std::max(s.Hills, 0.0f); s.Mesas = std::max(s.Mesas, 0.0f); s.Islets = std::max(s.Islets, 0.0f);
			s.Canyon = std::max(s.Canyon, 0.0f);
			s.Bare = std::clamp(s.Bare, 0.0f, 1.0f);
			const float sum = s.Peaks + s.Hills + s.Mesas + s.Canyon + s.Islets;
			if (sum < 1e-4f) { BackdropShape h; h.Hills = 1.0f; h.Bare = s.Bare; return h; }
			s.Peaks /= sum; s.Hills /= sum; s.Mesas /= sum; s.Canyon /= sum; s.Islets /= sum;
			return s;
		}

		// The three landforms, in metres above the edge's height, at a distance `out` past the edge
		float HillsAt(float x, float z, float out, uint32_t seed)
		{
			const float near = Step(0.0f, 200.0f, out), far = Step(350.0f, 900.0f, out);
			return near * 22.0f * TerrainNoise::Fbm(x / 170.0f, z / 170.0f, 4, seed + 11u)
				+ far * (20.0f + 110.0f * Step(0.3f, 0.75f, TerrainNoise::Fbm(x / 420.0f, z / 420.0f, 4, seed + 13u)));
		}

		float PeaksAt(float x, float z, float out, uint32_t seed)
		{
			const float near = Step(0.0f, 200.0f, out), far = Step(380.0f, 950.0f, out);
			const float r = Ridged(x / 330.0f, z / 330.0f, 6, seed + 17u);
			const float crags = Ridged(x / 95.0f, z / 95.0f, 4, seed + 47u);   // the small ridges and gullies on the big ones' flanks
			return near * 30.0f * TerrainNoise::Fbm(x / 140.0f, z / 140.0f, 4, seed + 19u) + far * (30.0f + 190.0f * std::pow(r, 1.4f) + 45.0f * r * crags);
		}

		float MesaNoise(float x, float z, float out, uint32_t seed)
		{
			return TerrainNoise::Fbm(x / 220.0f, z / 220.0f, 5, seed + 23u) - 0.25f * (1.0f - Step(60.0f, 260.0f, out));
		}
		float RimNoise(float x, float z, float out, uint32_t seed)
		{
			return TerrainNoise::Fbm(x / 600.0f, z / 600.0f, 4, seed + 31u) - 0.3f * (1.0f - Step(300.0f, 700.0f, out));
		}

		float MesasAt(float x, float z, float out, uint32_t seed)
		{
			// the distance decides where a butte may stand, not how tall it is: each keeps a flat top and sheer walls
			const float n = MesaNoise(x, z, out, seed);
			const float top = 35.0f + 50.0f * std::floor(3.0f * TerrainNoise::Fbm(x / 900.0f, z / 900.0f, 3, seed + 29u)) / 2.0f;   // in steps
			const float wall = Step(0.53f, 0.545f, n);                                    // the butte: sheer walls
			const float apron = 0.22f * Step(0.42f, 0.53f, n);                            // the talus round its foot
			const float bench = 0.12f * Step(0.5f, 0.505f, n) * (1.0f - wall);           // a lower step
			const float rim = RimNoise(x, z, out, seed);   // a far escarpment
			const float far = 0.9f * Step(0.5f, 0.512f, rim) + 0.5f * Step(0.58f, 0.592f, rim);
			return top * std::max({ wall, apron + bench, far }) + Step(0.0f, 100.0f, out) * 6.0f * TerrainNoise::Fbm(x / 50.0f, z / 50.0f, 3, seed + 37u);
		}

		// the islets: a sea floor some metres down, and where the noise is high an island of hills, rocks off its points
		float IsletNoise(float x, float z, float out, uint32_t seed)
		{
			return TerrainNoise::Fbm(x / 240.0f, z / 240.0f, 5, seed + 59u) - 0.3f * (1.0f - Step(80.0f, 260.0f, out));
		}
		float IsletsAt(float x, float z, float out, float sea, uint32_t seed)
		{
			const float n = IsletNoise(x, z, out, seed);
			const float land = Step(0.555f, 0.565f, n);                                       // a steep coast
			const float hills = 6.0f + 40.0f * Step(0.56f, 0.72f, n) * (0.5f + TerrainNoise::Fbm(x / 70.0f, z / 70.0f, 4, seed + 61u));
			const float bed = sea - 9.0f + 7.0f * Step(0.45f, 0.555f, n);                       // shallows round each island
			return bed + land * (sea + hills - bed);
		}

		uint8_t ToSrgb8(float linear)
		{
			const float c = std::clamp(linear, 0.0f, 1.0f);
			const float s = c <= 0.0031308f ? 12.92f * c : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
			return static_cast<uint8_t>(std::lround(s * 255.0f));
		}
	}

	float BackdropHeight(const BackdropDesc& desc, float x, float z)
	{
		const Place at = Locate(desc, x, z);
		const float edge = desc.EdgeHeight ? desc.EdgeHeight(at.Edge.x, at.Edge.y) : 0.0f;
		if (at.Out <= 0.0f) return edge - 3.0f;   // under the map: hidden below its ground
		const BackdropShape s = Normalised(desc.ShapeAt ? desc.ShapeAt(at.Edge.x, at.Edge.y) : BackdropShape{});
		if (s.Islets > 0.999f) return IsletsAt(x, z, at.Out, desc.SeaLevel, desc.Seed);   // (no edge to start from: the sea floor)
		float h = edge;
		if (s.Hills > 0.0f) h += s.Hills * (1.0f - 0.55f * s.Bare) * HillsAt(x, z, at.Out, desc.Seed);   // (bare land: low, worn fells)
		if (s.Peaks > 0.0f) h += s.Peaks * PeaksAt(x, z, at.Out, desc.Seed);
		if (s.Mesas > 0.0f) h += s.Mesas * MesasAt(x, z, at.Out, desc.Seed);
		if (s.Canyon > 0.0f)   // (the plateau and the gorge are absolute heights: the map's edge already stands at one or the other)
		{
			const float gorge = desc.Gorge ? desc.Gorge(x, z) : 0.0f;
			// the plateau in tiers: buttes standing on it, side canyons cut into it, both with sheer walls
			const float n = TerrainNoise::Fbm(x / 160.0f, z / 160.0f, 4, desc.Seed + 73u);
			const float depth = desc.PlateauTop - desc.GorgeFloor;
			const float tier = (0.32f * depth * Step(0.6f, 0.61f, n) - 0.45f * depth * Step(0.37f, 0.36f, n)) * Step(200.0f, 380.0f, at.Out);
			const float c = glm::mix(desc.PlateauTop + tier + 3.0f * TerrainNoise::Fbm(x / 60.0f, z / 60.0f, 3, desc.Seed + 71u), desc.GorgeFloor, gorge);
			h = glm::mix(h, c, s.Canyon);
		}
		if (s.Islets > 0.0f) h = glm::mix(h, IsletsAt(x, z, at.Out, desc.SeaLevel, desc.Seed), s.Islets);
		return std::max(h, desc.WaterLevel + 0.5f);
	}

	Backdrop BuildBackdrop(const BackdropDesc& desc)
	{
		Backdrop out;
		const glm::vec2 lo = desc.Min - glm::vec2(desc.Reach), hi = desc.Max + glm::vec2(desc.Reach);
		const int n = std::max(desc.Cells, 8);
		const glm::vec2 cell = (hi - lo) / static_cast<float>(n);
		const int row = n + 1;

		std::vector<float> height(static_cast<size_t>(row) * row);
		std::vector<float> outside(height.size());
		for (int j = 0; j <= n; ++j)
			for (int i = 0; i <= n; ++i)
			{
				const float x = lo.x + cell.x * static_cast<float>(i), z = lo.y + cell.y * static_cast<float>(j);
				height[static_cast<size_t>(j) * row + i] = BackdropHeight(desc, x, z);
				outside[static_cast<size_t>(j) * row + i] = Locate(desc, x, z).Out;
			}
		auto H = [&](int i, int j) { return height[static_cast<size_t>(std::clamp(j, 0, n)) * row + std::clamp(i, 0, n)]; };

		MeshData& mesh = out.Mesh;
		mesh.Vertices.resize(height.size());
		for (int j = 0; j <= n; ++j)
			for (int i = 0; i <= n; ++i)
			{
				Vertex& v = mesh.Vertices[static_cast<size_t>(j) * row + i];
				const float h = H(i, j);
				v.Position = { lo.x + cell.x * static_cast<float>(i), h, lo.y + cell.y * static_cast<float>(j) };
				v.Normal = glm::normalize(glm::vec3((H(i - 1, j) - H(i + 1, j)) / (2.0f * cell.x), 1.0f, (H(i, j - 1) - H(i, j + 1)) / (2.0f * cell.y)));
				v.UV = { v.Position.x / out.StrataHeight, h / out.StrataHeight };
				v.Tangent = { 1.0f, 0.0f, 0.0f, 1.0f };
			}
		for (int j = 0; j < n; ++j)
			for (int i = 0; i < n; ++i)
			{
				const uint32_t a = static_cast<uint32_t>(j * row + i), b = a + 1, c = a + static_cast<uint32_t>(row), d = c + 1;
				if (outside[a] <= 0.0f && outside[b] <= 0.0f && outside[c] <= 0.0f && outside[d] <= 0.0f) continue;   // all under the map
				mesh.Indices.insert(mesh.Indices.end(), { a, c, b, b, c, d });
			}
		mesh.ComputeTangents();

		// the colour, over the whole grid: forest, grass, rock and snow on the ranges; sand, red beds and pale tops on the mesas
		const int size = std::max(desc.ColourSize, 16);
		out.Colour.Width = out.Colour.Height = static_cast<uint32_t>(size);
		out.Colour.Pixels.resize(static_cast<size_t>(size) * size * 4);
		out.ColourRect = { lo.x, lo.y, hi.x - lo.x, hi.y - lo.y };
		const glm::vec2 texel = (hi - lo) / static_cast<float>(size);
		for (int j = 0; j < size; ++j)
			for (int i = 0; i < size; ++i)
			{
				const float x = lo.x + texel.x * (static_cast<float>(i) + 0.5f), z = lo.y + texel.y * (static_cast<float>(j) + 0.5f);
				const Place at = Locate(desc, x, z);
				const float edge = desc.EdgeHeight ? desc.EdgeHeight(at.Edge.x, at.Edge.y) : 0.0f;
				const float h = BackdropHeight(desc, x, z);
				const float dx = BackdropHeight(desc, x + texel.x, z) - BackdropHeight(desc, x - texel.x, z);
				const float dz = BackdropHeight(desc, x, z + texel.y) - BackdropHeight(desc, x, z - texel.y);
				const float slope = std::sqrt(dx * dx + dz * dz) / (2.0f * texel.x);   // rise over run
				const float rel = h - edge;
				const float grain = TerrainNoise::Fbm(x / 90.0f, z / 90.0f, 4, desc.Seed + 41u);
				const BackdropShape s = Normalised(desc.ShapeAt ? desc.ShapeAt(at.Edge.x, at.Edge.y) : BackdropShape{});

				// ranges: forest up to the tree line on the gentler slopes, bare rock above and on the steep, snow high where it can lie
				const float treeLine = 50.0f + 40.0f * grain;
				const float wooded = (1.0f - Step(treeLine - 40.0f, treeLine + 20.0f, rel)) * (1.0f - Step(0.7f, 1.2f, slope));
				const float snow = Step(120.0f + 40.0f * grain, 160.0f + 40.0f * grain, rel) * (1.0f - Step(0.6f, 1.1f, slope));
				glm::vec3 range = glm::mix(desc.Rock * (0.85f + 0.3f * grain), glm::mix(desc.Grass, desc.Forest, Step(0.35f, 0.5f, grain)), wooded);
				range = glm::mix(range, desc.Snow, snow);

				// hills: woods with meadows, bare where steep
				glm::vec3 hills = glm::mix(desc.Grass, desc.Forest, Step(0.38f, 0.55f, grain + 0.15f * Step(0.0f, 300.0f, at.Out)));
				hills = glm::mix(hills, desc.Rock, Step(0.8f, 1.3f, slope));

				// mesas: sand and gravel on the flats, the red beds on the walls and the talus, a paler cap
				// (a wall is a texel wide seen from above: the whole butte, its talus and its top take the beds' red, the floor the sand)
				const float butte = std::max(Step(0.44f, 0.52f, MesaNoise(x, z, at.Out, desc.Seed)), Step(0.47f, 0.51f, RimNoise(x, z, at.Out, desc.Seed)));
				glm::vec3 mesas = glm::mix(desc.Sand, desc.Sand * glm::vec3(0.92f, 0.86f, 0.8f), grain);
				mesas = glm::mix(mesas, desc.Bed * (0.85f + 0.3f * grain), std::max(butte, Step(0.35f, 0.8f, slope)));

				// bare: tawny heath and grey stone, snow lying in patches and hollows
				glm::vec3 bare = glm::mix(glm::vec3(0.36f, 0.31f, 0.2f), glm::vec3(0.3f, 0.29f, 0.27f), Step(0.45f, 0.6f, grain));
				bare = glm::mix(bare, desc.Snow, 0.85f * Step(0.62f, 0.7f, TerrainNoise::Fbm(x / 60.0f, z / 60.0f, 4, desc.Seed + 53u)) * (1.0f - Step(0.5f, 1.0f, slope)));
				range = glm::mix(range, glm::mix(bare, range, snow), s.Bare);
				hills = glm::mix(hills, bare, s.Bare);
				// islets: a pale beach or grey rock at the waterline, woods over the hills, bare rock on the steep
				glm::vec3 islets = glm::mix(desc.Forest * 1.25f, desc.Grass, Step(0.55f, 0.7f, grain));
				islets = glm::mix(islets, glm::mix(desc.Sand, desc.Rock * 1.5f, Step(0.4f, 0.6f, grain)), 1.0f - Step(desc.SeaLevel + 1.5f, desc.SeaLevel + 4.0f, h));
				islets = glm::mix(islets, desc.Rock * 1.4f, Step(0.9f, 1.5f, slope));
				// canyon: the plateau's pale sandstone cap, the red beds down the walls, the gorge floor's sand
				// (the floor only a grid cell or more from a wall: a wall's face spans a cell of the mesh, its colour must not be the floor's)
				const float reach = 1.5f * std::max(cell.x, cell.y);
				float wallAt = 0.0f, floorAt = 0.0f;   // (and the plateau's rim within a cell: the wall's face reaches over it too)
				if (desc.Gorge && s.Canyon > 0.0f)
				{
					const float g[5] = { desc.Gorge(x, z), desc.Gorge(x + reach, z), desc.Gorge(x - reach, z), desc.Gorge(x, z + reach), desc.Gorge(x, z - reach) };
					wallAt = *std::max_element(g, g + 5);
					floorAt = *std::min_element(g, g + 5);
				}
				// (the tiers' walls too: where the tiers' noise crosses its steps)
				const float tn = TerrainNoise::Fbm(x / 160.0f, z / 160.0f, 4, desc.Seed + 73u);
				wallAt = std::max(wallAt, Step(200.0f, 380.0f, at.Out) * std::max(1.0f - Step(0.012f, 0.025f, std::abs(tn - 0.605f)), 1.0f - Step(0.012f, 0.025f, std::abs(tn - 0.365f))));
				glm::vec3 canyon = glm::mix(glm::mix(desc.Bed * 1.25f, desc.Sand, 0.45f) * (0.85f + 0.3f * grain), desc.Bed * (0.8f + 0.3f * grain), Step(0.0f, 0.05f, wallAt));
				canyon = glm::mix(canyon, desc.Sand * 0.75f, Step(0.97f, 1.0f, floorAt));
				if (floorAt > 0.97f)   // the river down the middle of the floor: slow, silty green-grey water
				{
					const float r = 1.7f * reach;
					const float mid = std::min({ desc.Gorge(x + r, z), desc.Gorge(x - r, z), desc.Gorge(x, z + r), desc.Gorge(x, z - r) });
					canyon = glm::mix(canyon, glm::vec3(0.16f, 0.2f, 0.17f), Step(0.97f, 1.0f, mid));
				}
				const glm::vec3 c = s.Peaks * range + s.Hills * hills + s.Mesas * mesas + s.Canyon * canyon + s.Islets * islets;
				uint8_t* px = &out.Colour.Pixels[(static_cast<size_t>(j) * size + i) * 4];
				px[0] = ToSrgb8(c.r); px[1] = ToSrgb8(c.g); px[2] = ToSrgb8(c.b); px[3] = 255;
			}

		// the beds: light and dark bands, a thin dark seam now and then (a 4 x 64 column, repeating every StrataHeight metres)
		out.Strata.Width = 4; out.Strata.Height = 64;
		out.Strata.Pixels.resize(4 * 64 * 4);
		for (int j = 0; j < 64; ++j)
		{
			const float v = static_cast<float>(j) / 64.0f;
			float b = 0.86f + 0.12f * std::sin(v * 6.2832f * 3.0f + 1.3f * std::sin(v * 6.2832f * 2.0f));
			if (TerrainNoise::Hash(j, 0, desc.Seed + 43u) > 0.85f) b *= 0.8f;
			b = 1.0f - desc.StrataContrast * (1.0f - b);
			for (int i = 0; i < 4; ++i)
			{
				uint8_t* px = &out.Strata.Pixels[(static_cast<size_t>(j) * 4 + i) * 4];
				px[0] = px[1] = px[2] = ToSrgb8(b); px[3] = 255;
			}
		}
		return out;
	}
}
