#include "MineShape.h"
#include "MineParts.h"
#include "GB/Core/Jobs.h"

// The floor of the mine as one sees it: a fine mesh of trodden earth with the ballast of the line, thousands of stones sunk in it, pools whose shore is the
// ground's own relief, chips of wood, weeds and the ore fallen under the veins. The player walks on Floor, a few centimetres from it.
namespace GB::Incremental
{
	using namespace MineParts;

	namespace
	{
		constexpr float kFine = 0.09f;      // the floor mesh's step
		constexpr float kChunk = 9.0f;      // the stones, in lengths of the mine: what is not in view is not drawn
		glm::vec3 At(glm::vec2 q, float h = 0.0f) { return { q.x, h, q.y }; }

		// How far into a pool a point is: 1 at its middle, 0 at its reach
		float Inside(const MineShape::Puddle& p, glm::vec2 q, uint32_t seed)
		{
			const glm::vec2 d = q - p.At;
			const glm::vec2 u(glm::dot(d, p.Along) / p.Long, glm::dot(d, glm::vec2(-p.Along.y, p.Along.x)) / p.Wide);
			const float l = glm::length(u);
			return l > 1.6f ? 0.0f : std::clamp(1.0f - l + 0.3f * Noise(At(q * 2.3f), seed), 0.0f, 1.0f);
		}
		// A small stone, worn: an octahedron cut once, pushed about and flattened; its normals between the faces' and a ball's
		void Pebble(MeshData& m, const glm::vec3& at, float size, Rng& rng)
		{
			static const std::array<glm::ivec3, 8> kFaces{ glm::ivec3(0, 2, 4), glm::ivec3(2, 1, 4), glm::ivec3(1, 3, 4), glm::ivec3(3, 0, 4), glm::ivec3(2, 0, 5), glm::ivec3(1, 2, 5), glm::ivec3(3, 1, 5), glm::ivec3(0, 3, 5) };
			const std::array<glm::vec3, 6> tip{ glm::vec3(1, 0, 0), glm::vec3(-1, 0, 0), glm::vec3(0, 0, 1), glm::vec3(0, 0, -1), glm::vec3(0, 1, 0), glm::vec3(0, -1, 0) };
			const uint32_t shape = static_cast<uint32_t>(rng.U() * 1e6f);
			const float turn = rng.In(0.0f, 2.0f * kPi), c = std::cos(turn), s = std::sin(turn);
			const glm::vec3 scale(rng.In(0.75f, 1.3f), rng.In(0.45f, 0.8f), rng.In(0.75f, 1.1f));
			const glm::vec2 shift(rng.U(), rng.U());
			const auto point = [&](const glm::vec3& d)
			{
				const glm::vec3 p = d * (1.0f + 0.30f * Hash(static_cast<int>(d.x * 40.0f), static_cast<int>(d.y * 40.0f), static_cast<int>(d.z * 40.0f), shape)) * scale;
				return glm::vec3(p.x * c - p.z * s, p.y, p.x * s + p.z * c) * size;
			};
			const auto face = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& e)
			{
				std::array<glm::vec3, 3> p{ point(a), point(b), point(e) };
				glm::vec3 n = glm::cross(p[1] - p[0], p[2] - p[0]);
				const float l = glm::length(n);
				if (l < 1e-12f) return;
				n /= l;
				if (glm::dot(n, p[0] + p[1] + p[2]) < 0.0f) { n = -n; std::swap(p[1], p[2]); }
				if (n.y < -0.75f) return;   // (its bed)
				for (const glm::vec3& q : p)
				{
					m.Indices.push_back(static_cast<uint32_t>(m.Vertices.size()));
					m.Vertices.push_back({ at + q, glm::normalize(n * 0.72f + glm::normalize(q) * 0.28f), glm::vec2(q.x, q.z) * 1.2f + glm::vec2(q.y * 0.7f) + shift, glm::vec4(1, 0, 0, 1) });
				}
			};
			const bool fine = size > 0.022f;
			for (const glm::ivec3& f : kFaces)
			{
				const glm::vec3 &a = tip[static_cast<size_t>(f.x)], &b = tip[static_cast<size_t>(f.y)], &e = tip[static_cast<size_t>(f.z)];
				if (!fine) { face(a, b, e); continue; }
				const glm::vec3 ab = glm::normalize(a + b), be = glm::normalize(b + e), ea = glm::normalize(e + a);
				face(a, ab, ea); face(ab, b, be); face(ea, be, e); face(ab, be, ea);
			}
		}
		// Moves a stone's copy so that it lies at a place, flattened
		glm::mat4 Lying(const glm::vec3& at, float flat, float turn)
		{
			glm::mat4 t = glm::mat4(glm::vec4(std::cos(turn), 0, std::sin(turn), 0), glm::vec4(0, flat, 0, 0), glm::vec4(-std::sin(turn), 0, std::cos(turn), 0), glm::vec4(at, 1.0f));
			return t;
		}
	}

	void MineShape::MakePuddles()
	{
		const MineDef& d = *m_Def;
		Rng rng{ d.Seed * 53u + 9u };
		m_Puddles.clear();
		const auto put = [&](glm::vec2 c, float along, float across)
		{
			Puddle p;
			p.At = c;
			p.Along = m_Track.Dir(m_Track.Nearest(c));
			p.Long = along;
			p.Wide = across;
			p.Level = Floor(c) - 0.012f;
			m_Puddles.push_back(p);
		};
		for (const glm::vec4& w : d.Wet) put({ w.x, w.y }, w.z, w.w);
		for (int k = 0, made = 0; k < 4000 && made < 46; ++k)
		{
			const bool rails = made % 3 != 0;
			const glm::vec2 c = m_Track.At(rng.In(9.0f, m_Track.Length())) + glm::vec2(rng.In(-1.0f, 1.0f), rng.In(-1.0f, 1.0f)) * (rails ? 0.7f : 8.0f);
			const float a = rails ? rng.In(0.6f, 1.7f) : rng.In(0.4f, 1.3f), b = a * rng.In(0.3f, 0.6f);
			if (Bore({ c.x, 0.3f, c.y }) > -0.8f * a - 0.4f) continue;
			bool clear = true;
			for (const Puddle& p : m_Puddles) clear = clear && glm::length(p.At - c) > p.Long + a;
			if (!clear) continue;
			put(c, a, b);
			++made;
		}
	}

	float MineShape::Relief(glm::vec2 q) const
	{
		float d = 9.0f, e = 9.0f;
		m_Track.Nearest(q, &d);
		m_Branch.Nearest(q, &e);
		const float rail = std::min(d, e);
		const uint32_t s = m_Def->Seed;
		// lumps of trodden earth, finer ones on them, and the hoof of ballast the line lies in with a hollow at each side
		float h = Floor(q) + 0.020f * Noise(At(q * 1.7f), s + 101u) + 0.016f * Noise(At(q * 4.3f), s + 102u) + 0.009f * Noise(At(q * 9.0f), s + 103u);
		h += 0.034f * (1.0f - Smooth(0.55f, 1.0f, rail)) - 0.022f * Smooth(0.8f, 1.05f, rail) * (1.0f - Smooth(1.2f, 1.9f, rail));
		for (const Puddle& p : m_Puddles)
		{
			const float in = Inside(p, q, s + 104u);
			if (in > 0.0f) h -= (0.045f + (rail < 1.0f ? 0.034f * (1.0f - Smooth(0.55f, 1.0f, rail)) : 0.0f)) * Smooth(0.0f, 0.5f, in);
		}
		return h;
	}

	MineShape::FloorTint MineShape::Tint(float texel) const
	{
		FloorTint t;
		t.Width = static_cast<int>((m_Max.x - m_Min.x) / texel);
		t.Height = static_cast<int>((m_Max.y - m_Min.y) / texel);
		// (row 0 is the least world z: the far end of the plan)
		const glm::vec3 first = World({ m_Min.x, m_Max.y });
		t.Rect = { first.x, first.z, texel * static_cast<float>(t.Width), texel * static_cast<float>(t.Height) };
		t.Rgba.assign(static_cast<size_t>(t.Width) * static_cast<size_t>(t.Height) * 4, 255);
		const uint32_t s = m_Def->Seed;
		Jobs::ForEach(static_cast<size_t>(t.Height), [&](size_t row)
		{
			for (int i = 0; i < t.Width; ++i)
			{
				const glm::vec2 q(m_Min.x + texel * (static_cast<float>(i) + 0.5f), m_Max.y - texel * (static_cast<float>(row) + 0.5f));
				const float bore = Bore({ q.x, 0.4f, q.y });
				if (bore > 0.8f) continue;
				float d = 9.0f, e = 9.0f;
				m_Track.Nearest(q, &d);
				m_Branch.Nearest(q, &e);
				const float rail = std::min(d, e), broad = Noise(At(q * 0.42f), s + 111u) + 0.5f * Noise(At(q * 1.3f), s + 112u);
				glm::vec3 c = glm::mix(glm::vec3(0.62f, 0.58f, 0.54f), glm::vec3(0.98f, 0.93f, 0.85f), Smooth(-0.7f, 0.8f, broad));
				// dust where one walks beside the line; soot and rust between the rails; the dark at the foot of the walls
				c = glm::mix(c, glm::vec3(1.0f, 0.94f, 0.84f), 0.6f * Smooth(0.9f, 1.4f, rail) * (1.0f - Smooth(1.8f, 2.9f, rail)));
				c *= glm::mix(glm::vec3(0.70f, 0.62f, 0.56f), glm::vec3(1.0f), Smooth(0.3f, 0.95f, rail));
				c *= 1.0f - 0.45f * Smooth(-1.1f, 0.1f, bore);
				for (size_t k = 0; k < m_Veins.size(); ++k)
				{
					const glm::vec2 v = Plan({ m_Veins[k].At.x, m_Veins[k].At.z });
					const float near = 1.0f - Smooth(0.4f, 2.7f, glm::length(q - v) + 0.7f * Noise(At(q * 1.9f), s + 113u));
					if (near > 0.0f && m_Def->Ores.at(m_Def->Veins[k].Resource).Clay == "mine_clay") c = glm::mix(c, glm::vec3(0.95f, 0.50f, 0.33f), 0.75f * near);
				}
				float wet = 0.0f;
				for (const Puddle& p : m_Puddles)
				{
					if (glm::length(q - p.At) > 1.8f * p.Long + 0.6f) continue;
					Puddle wide = p;
					wide.Long += 0.35f;
					wide.Wide += 0.35f;
					wet = std::max(wet, Smooth(0.0f, 0.42f, Inside(wide, q, s + 104u)));
				}
				c *= glm::mix(glm::vec3(1.0f), glm::vec3(0.42f, 0.38f, 0.35f), wet);
				for (int k = 0; k < 3; ++k) t.Rgba[(row * static_cast<size_t>(t.Width) + static_cast<size_t>(i)) * 4 + static_cast<size_t>(k)] = static_cast<uint8_t>(std::clamp(c[k], 0.0f, 1.0f) * 255.0f + 0.5f);
			}
		}, 4);
		return t;
	}

	void MineShape::FloorMeshes(std::deque<Part>& out) const
	{
		const MineDef& d = *m_Def;
		Rng rng{ d.Seed * 4099u + 11u };
		const int w = static_cast<int>((m_Max.x - m_Min.x) / kFine) + 1, l = static_cast<int>((m_Max.y - m_Min.y) / kFine) + 1;
		const auto id = [&](int x, int y) { return static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x); };
		std::vector<float> high(static_cast<size_t>(w) * static_cast<size_t>(l), 1e9f), open(high.size(), 9.0f);
		Jobs::ForEach(static_cast<size_t>(l), [&](size_t y)
		{
			for (int x = 0; x < w; ++x)
			{
				const glm::vec2 q(m_Min.x + kFine * static_cast<float>(x), m_Min.y + kFine * static_cast<float>(y));
				if (Bore({ q.x, 0.35f, q.y }) > 2.4f) continue;
				const float rock = Rock({ q.x, 0.2f, q.y });
				open[id(x, static_cast<int>(y))] = rock;
				if (rock < 1.5f) high[id(x, static_cast<int>(y))] = Relief(q);
			}
		}, 4);
		const auto ground = [&](glm::vec2 q)   // the drawn floor, from its grid
		{
			const int x = std::clamp(static_cast<int>((q.x - m_Min.x) / kFine + 0.5f), 0, w - 1), y = std::clamp(static_cast<int>((q.y - m_Min.y) / kFine + 0.5f), 0, l - 1);
			const float h = high[id(x, y)];
			return h > 1e8f ? Floor(q) : h;
		};
		const auto chunk = [&](glm::vec2 q) { return -2 - static_cast<int>((q.y - m_Min.y) / kChunk); };
		{
			std::vector<int> index(high.size(), -1);
			for (int row = 0; row * kFine < m_Max.y - m_Min.y; row += static_cast<int>(kChunk / kFine))
			{
				MeshData& m = Of(out, "mine_floor", -2 - row);
				const int to = std::min(row + static_cast<int>(kChunk / kFine), l - 1);
				const auto vertex = [&](int x, int y)
				{
					int& v = index[id(x, y)];
					if (v >= 0) return static_cast<uint32_t>(v);
					v = static_cast<int>(m.Vertices.size());
					const auto h = [&](int i, int j) { const float k = high[id(std::clamp(i, 0, w - 1), std::clamp(j, 0, l - 1))]; return k > 1e8f ? high[id(x, y)] : k; };
					const glm::vec2 q(m_Min.x + kFine * static_cast<float>(x), m_Min.y + kFine * static_cast<float>(y));
					const glm::vec3 n = glm::normalize(glm::vec3(h(x - 1, y) - h(x + 1, y), 2.0f * kFine, h(x, y + 1) - h(x, y - 1)));
					m.Vertices.push_back({ World(q, high[id(x, y)]), n, q, glm::vec4(1, 0, 0, 1) });
					return static_cast<uint32_t>(v);
				};
				for (int y = row; y < to; ++y)
					for (int x = 0; x + 1 < w; ++x)
					{
						const std::array<size_t, 4> k{ id(x, y), id(x + 1, y), id(x + 1, y + 1), id(x, y + 1) };
						if (std::any_of(k.begin(), k.end(), [&](size_t i) { return high[i] > 1e8f; })) continue;
						const uint32_t a = vertex(x, y), b = vertex(x + 1, y), c = vertex(x + 1, y + 1), e = vertex(x, y + 1);
						for (const uint32_t i : { a, b, c, a, c, e }) m.Indices.push_back(i);
					}
				for (int x = 0; x < w; ++x) index[id(x, to)] = -1;   // (the next length has its own copy of the seam)
				m.ComputeTangents();
			}
		}
		// the water: a flat sheet over each hollow, only where the ground is under it
		{
			MeshData& water = Of(out, "mine_puddle");
			for (const Puddle& p : m_Puddles)
			{
				const float r = 1.3f * std::max(p.Long, p.Wide), step = 0.06f;
				const int n = static_cast<int>(2.0f * r / step);
				for (int y = 0; y < n; ++y)
					for (int x = 0; x < n; ++x)
					{
						const glm::vec2 q = p.At + glm::vec2(static_cast<float>(x), static_cast<float>(y)) * step - r;
						if (Inside(p, q + 0.5f * step, d.Seed + 104u) <= 0.0f) continue;
						const auto under = [&](glm::vec2 k) { return Relief(k) < p.Level + 0.004f; };
						if (!under(q) && !under(q + step) && !under(q + glm::vec2(step, 0)) && !under(q + glm::vec2(0, step))) continue;
						const uint32_t base = static_cast<uint32_t>(water.Vertices.size());
						for (const glm::vec2& c : { glm::vec2(0, 0), glm::vec2(1, 0), glm::vec2(1, 1), glm::vec2(0, 1) })
							water.Vertices.push_back({ World(q + c * step, p.Level), { 0, 1, 0 }, q + c * step, glm::vec4(1, 0, 0, 1) });
						for (const uint32_t i : { 0u, 1u, 2u, 0u, 2u, 3u }) water.Indices.push_back(base + i);
					}
			}
			water.ComputeTangents();
		}
		// the stones: most of them a finger's breadth, thick beside the line and at the foot of the walls, thin where one walks
		const std::array<std::string, 3> kinds{ "mine_stone_grey", "mine_stone_pale", "mine_rubble" };
		for (int k = 0, put = 0; k < 400000 && put < 30000; ++k)
		{
			const glm::vec2 q(rng.In(m_Min.x, m_Max.x), rng.In(m_Min.y, m_Max.y));
			const float b = Bore({ q.x, 0.3f, q.y });
			if (b > 0.15f) continue;
			float away = 9.0f, side = 9.0f;
			m_Track.Nearest(q, &away);
			m_Branch.Nearest(q, &side);
			const float rail = std::min(away, side), foot = Smooth(-1.7f, -0.1f, b);
			const float patch = Smooth(-0.35f, 0.75f, Noise(At(q * 0.8f), d.Seed + 121u) + 0.6f * Noise(At(q * 2.6f), d.Seed + 122u));
			const float lane = Smooth(0.95f, 1.3f, rail) * (1.0f - Smooth(1.7f, 2.6f, rail));
			const float dense = std::max({ 0.16f + 0.75f * patch, foot, rail < 0.95f ? 0.8f : 0.0f }) * (1.0f - 0.55f * lane);
			if (rng.U() > dense) continue;
			const float u = rng.U();
			float size = 0.011f + 0.030f * u * u * u + (rng.U() < 0.05f + 0.22f * foot ? rng.In(0.02f, 0.06f + 0.16f * foot) : 0.0f);
			if (rail < 0.85f) size = std::min(size, 0.034f);
			const std::string& kind = kinds[static_cast<size_t>(std::clamp(1.5f + 1.6f * Noise(At(q * 0.6f), d.Seed + 123u) + rng.In(-1.2f, 1.2f), 0.0f, 2.99f))];
			MeshData& m = Of(out, kind, chunk(q));
			const glm::vec3 at = World(q, ground(q) + size * rng.In(-0.05f, 0.28f));
			if (size > 0.075f) m.Append(MineLump(3000u + static_cast<unsigned>(k), size), Lying(at, rng.In(0.55f, 0.95f), rng.In(0.0f, 6.28f)));
			else Pebble(m, at, size, rng);
			++put;
		}
		// flat stones let into the earth, their backs worn even
		for (int k = 0, put = 0; k < 5000 && put < 170; ++k)
		{
			const glm::vec2 q(rng.In(m_Min.x, m_Max.x), rng.In(m_Min.y, m_Max.y));
			float rail = 9.0f;
			m_Track.Nearest(q, &rail);
			if (rail < 1.1f || Bore({ q.x, 0.3f, q.y }) > -0.5f || Noise(At(q * 0.35f), d.Seed + 124u) < 0.05f) continue;
			const float size = rng.In(0.12f, 0.3f);
			Of(out, rng.U() < 0.6f ? "mine_stone_pale" : "mine_stone_grey", chunk(q)).Append(MineLump(9000u + static_cast<unsigned>(k), size), Lying(World(q, ground(q) - 0.02f), 0.16f, rng.In(0.0f, 6.28f)));
			++put;
		}
		// the ore fallen under the veins
		for (size_t v = 0; v < m_Veins.size(); ++v)
		{
			const MineDef::Vein& vein = d.Veins[v];
			if (vein.Deck) continue;
			const MineDef::Ore& ore = d.Ores.at(vein.Resource);
			const glm::vec2 foot = Plan({ m_Veins[v].At.x, m_Veins[v].At.z }), in(m_Veins[v].Out.x, -m_Veins[v].Out.z), across(-in.y, in.x);
			for (int k = 0; k < 90; ++k)
			{
				const glm::vec2 q = foot + in * (0.1f + 1.5f * rng.U() * rng.U()) + across * (vein.Size.x * 0.8f * rng.N());
				if (Bore({ q.x, 0.3f, q.y }) > 0.1f) continue;
				const float size = 0.03f + 0.10f * rng.U() * rng.U();
				const std::string& of = rng.U() < 0.35f ? (ore.With.empty() ? std::string("mine_rubble") : ore.With) : rng.U() < 0.55f ? ore.Material : std::string("mine_rubble");
				Of(out, of == "mine_quartz" ? ore.Loose : of, chunk(q)).Append((ore.Shards && of != "mine_rubble" ? MineShard : MineLump)(12000u + static_cast<unsigned>(v) * 200u + static_cast<unsigned>(k), size), Lying(World(q, ground(q) + 0.25f * size), 0.85f, rng.In(0.0f, 6.28f)));
			}
		}
		// the piles: grey stones laid in courses, or ore let fall in a heap
		for (size_t n = 0; n < d.Piles.size(); ++n)
		{
			const MineDef::Pile& p = d.Piles[n];
			const float a = p.Yaw * kPi / 180.0f;
			const glm::vec2 ex(std::cos(a), std::sin(a)), ey(-ex.y, ex.x);
			const float base = ground(p.At);
			const auto lump = [&](glm::vec2 at, float h, const glm::vec3& size, unsigned seed)
			{
				const glm::vec3 c = World(p.At + ex * at.x + ey * at.y, base + h);
				const float turn = -a + rng.In(-0.16f, 0.16f);
				const glm::mat4 t(glm::vec4(std::cos(turn), rng.In(-0.06f, 0.06f), std::sin(turn), 0) * size.x, glm::vec4(0, size.y, 0, 0), glm::vec4(-std::sin(turn), rng.In(-0.06f, 0.06f), std::cos(turn), 0) * size.z, glm::vec4(c, 1.0f));
				const std::string& of = p.Materials[static_cast<size_t>(rng.U() * static_cast<float>(p.Materials.size()))];
				MeshData stone = (std::any_of(d.Ores.begin(), d.Ores.end(), [&](const auto& o) { return o.second.Shards && o.second.Material == of; }) ? MineShard : MineLump)(seed, 1.0f);
				for (Vertex& x : stone.Vertices) x.UV *= p.Lump;
				Of(out, of, chunk(p.At)).Append(stone, t);
			};
			if (p.Blocks)
			{
				const int rows = std::max(1, static_cast<int>(p.Size.y / (1.4f * p.Lump) + 0.5f));
				for (int r = 0; r < rows; ++r)
				{
					const float half = p.Size.x * (1.0f - 0.62f * static_cast<float>(r) / static_cast<float>(rows));
					for (float back = -0.5f; back <= 0.5f; back += 1.0f)
						for (float x = -half + (r % 2 ? 0.1f : 0.0f); x < half; x += p.Lump * rng.In(1.5f, 2.1f))
							lump({ x, back * p.Lump * 1.7f }, p.Lump * (0.6f + 1.3f * static_cast<float>(r)), p.Lump * glm::vec3(rng.In(1.0f, 1.35f), rng.In(0.8f, 0.98f), rng.In(0.95f, 1.2f)), 20000u + static_cast<unsigned>(n * 400 + static_cast<size_t>(r) * 40) + static_cast<unsigned>((x + 5.0f) * 60.0f) + (back > 0.0f ? 7u : 0u));
				}
			}
			else
			{
				const int count = static_cast<int>(3.4f * p.Size.x * p.Size.x / (p.Lump * p.Lump) * 1.5f);
				for (int k = 0; k < count; ++k)
				{
					const float r = std::sqrt(rng.U()), t = rng.In(0.0f, 6.28f);
					lump(p.Size.x * r * glm::vec2(std::cos(t), 0.8f * std::sin(t)), p.Size.y * (1.0f - r) * rng.In(0.45f, 1.0f) + 0.3f * p.Lump, glm::vec3(p.Lump * rng.In(0.7f, 1.2f)), 30000u + static_cast<unsigned>(n) * 1000u + static_cast<unsigned>(k));
				}
			}
		}
		// splinters and ends of plank by the line and the timbers; weeds where some light or water comes
		for (int k = 0, put = 0; k < 3000 && put < 260; ++k)
		{
			const bool post = !m_Frames.empty() && k % 3 == 0;
			glm::vec2 q;
			if (post) { const Frame& f = m_Frames[static_cast<size_t>(rng.U() * static_cast<float>(m_Frames.size()))]; q = f.At + glm::vec2(f.Dir.y, -f.Dir.x) * ((rng.U() < 0.5f ? -1.0f : 1.0f) * f.Half * rng.In(0.75f, 1.0f)) + f.Dir * rng.In(-0.8f, 0.8f); }
			else { const float s = rng.In(0.0f, m_Track.Length()); q = m_Track.At(s) + glm::vec2(rng.N(), rng.N()) * 1.6f; }
			if (Bore({ q.x, 0.3f, q.y }) > -0.3f) continue;
			const float a = rng.In(0.0f, 6.28f), half = 0.5f * rng.In(0.06f, 0.3f), y = ground(q) + 0.008f;
			const glm::vec2 u(std::cos(a), std::sin(a));
			Beam(Of(out, "mine_sleeper"), World(q - u * half, y), World(q + u * half, y + rng.In(-0.01f, 0.02f)), rng.In(0.012f, 0.05f), rng.In(0.008f, 0.02f), glm::vec3(-u.y, 0.0f, -u.x), rng);
			++put;
		}
		MeshData& weed = Of(out, "mine_weed");
		for (int k = 0, put = 0; k < 9000 && put < 420; ++k)
		{
			const glm::vec2 q(rng.In(m_Min.x, m_Max.x), rng.In(m_Min.y, m_Max.y));
			const float b = Bore({ q.x, 0.3f, q.y });
			if (b > 0.0f) continue;
			float rail = 9.0f, pool = 9.0f;
			m_Track.Nearest(q, &rail);
			for (const Puddle& p : m_Puddles) pool = std::min(pool, glm::length(q - p.At) - p.Long);
			const float light = std::max(1.0f - Smooth(3.0f, 9.0f, glm::length(q - d.SkyAt)), 1.0f - Smooth(4.0f, 11.0f, q.y));
			const float likes = light * std::max({ Smooth(-1.4f, -0.2f, b), 1.0f - Smooth(0.0f, 0.7f, std::abs(rail - 0.85f)), 1.0f - Smooth(0.1f, 0.6f, std::abs(pool)) });
			if (rng.U() > likes || pool < 0.05f || std::abs(rail - 0.4f) < 0.12f) continue;
			const float size = rng.In(0.10f, 0.26f), y = ground(q) - 0.01f;
			for (int c = 0; c < 3; ++c)
			{
				const float a = rng.In(0.0f, kPi);
				const glm::vec3 side(std::cos(a), 0.0f, std::sin(a)), lean(rng.In(-0.25f, 0.25f), 1.0f, rng.In(-0.25f, 0.25f)), at = World(q, y);
				const uint32_t base = static_cast<uint32_t>(weed.Vertices.size());
				for (const glm::vec2& v : { glm::vec2(0, 0), glm::vec2(1, 0), glm::vec2(1, 1), glm::vec2(0, 1) })
					weed.Vertices.push_back({ at + side * (size * (v.x - 0.5f)) + lean * (0.8f * size * v.y), glm::normalize(glm::vec3(side.z * 0.3f, 1.0f, -side.x * 0.3f)), v, glm::vec4(1, 0, 0, 1) });
				for (const uint32_t i : { 0u, 1u, 2u, 0u, 2u, 3u }) weed.Indices.push_back(base + i);
			}
			++put;
		}
		weed.ComputeTangents();
		for (Part& p : out) if (p.Material == "mine_puddle" || p.Material == "mine_weed" || p.Material == "mine_floor") p.Shadow = false;
	}
}
