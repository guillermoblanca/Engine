#include "MineShape.h"
#include "GB/Core/Jobs.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace GB::Incremental
{
	namespace
	{
		constexpr float kPi = 3.14159265f;
		constexpr float kCell = 0.25f;   // the wall grid's
		float Smooth(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
		float SmoothMin(float a, float b, float k)
		{
			const float h = std::clamp(0.5f + 0.5f * (b - a) / k, 0.0f, 1.0f);
			return b + (a - b) * h - k * h * (1.0f - h);
		}
		float Hash(int x, int y, int z, uint32_t seed)
		{
			uint32_t h = seed ^ (static_cast<uint32_t>(x) * 0x8DA6B343u) ^ (static_cast<uint32_t>(y) * 0xD8163841u) ^ (static_cast<uint32_t>(z) * 0xCB1AB31Fu);
			h ^= h >> 13; h *= 0x5BD1E995u; h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12;
			return static_cast<float>(h >> 8) * (1.0f / 8388608.0f) - 1.0f;
		}
		// Smooth value noise, -1..1
		float Noise(const glm::vec3& p, uint32_t seed)
		{
			const glm::vec3 f = glm::floor(p), t = p - f, u = t * t * (3.0f - 2.0f * t);
			const int x = static_cast<int>(f.x), y = static_cast<int>(f.y), z = static_cast<int>(f.z);
			const auto row = [&](int j, int k) { return glm::mix(Hash(x, y + j, z + k, seed), Hash(x + 1, y + j, z + k, seed), u.x); };
			return glm::mix(glm::mix(row(0, 0), row(1, 0), u.y), glm::mix(row(0, 1), row(1, 1), u.y), u.z);
		}
		// Blocks of broken rock: 0 at a joint, up to 1 at the middle of a block
		float Blocks(const glm::vec3& p, uint32_t seed)
		{
			const glm::vec3 f = glm::floor(p);
			float a = 9.0f, b = 9.0f;
			for (int k = -1; k <= 1; ++k) for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i)
			{
				const int x = static_cast<int>(f.x) + i, y = static_cast<int>(f.y) + j, z = static_cast<int>(f.z) + k;
				const glm::vec3 c = glm::vec3(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)) + 0.5f +
					0.42f * glm::vec3(Hash(x, y, z, seed), Hash(x, y, z, seed + 11u), Hash(x, y, z, seed + 23u));
				const float d = glm::length(p - c);
				if (d < a) { b = a; a = d; } else b = std::min(b, d);
			}
			return std::min((b - a) * 1.6f, 1.0f);
		}
		struct Rng
		{
			uint32_t S;
			float U() { S = S * 1664525u + 1013904223u; uint32_t h = S; h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 13; return static_cast<float>(h >> 8) * (1.0f / 16777216.0f); }
			float In(float a, float b) { return a + (b - a) * U(); }
			float N() { return (U() + U() + U() + U() - 2.0f) * 0.9f; }   // about a normal's
			glm::vec3 Dir() { for (;;) { const glm::vec3 v(In(-1, 1), In(-1, 1), In(-1, 1)); const float l = glm::length(v); if (l > 0.1f && l < 1.0f) return v / l; } }
		};
		float SegmentDistance(glm::vec2 p, glm::vec2 a, glm::vec2 b, float& t)
		{
			const glm::vec2 d = b - a;
			t = std::clamp(glm::dot(p - a, d) / std::max(glm::dot(d, d), 1e-6f), 0.0f, 1.0f);
			return glm::length(p - a - d * t);
		}

		// A box centred on the origin, each face mapped in metres (CPU, of its own: the shapes of GB/Visual are a layer above this library)
		MeshData Box(const glm::vec3& size)
		{
			MeshData m;
			const glm::vec3 h = size * 0.5f;
			for (int axis = 0; axis < 3; ++axis)
				for (const float s : { -1.0f, 1.0f })
				{
					glm::vec3 n(0.0f), u(0.0f), v(0.0f);
					n[axis] = s;
					u[(axis + 1) % 3] = 1.0f;
					v[(axis + 2) % 3] = s;   // (u x v = n)
					const uint32_t base = static_cast<uint32_t>(m.Vertices.size());
					for (const glm::vec2& c : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) })
					{
						const glm::vec3 p = (n + u * c.x + v * c.y) * h;
						const glm::vec2 uv = axis == 0 ? glm::vec2(p.z, p.y) : axis == 1 ? glm::vec2(p.x, p.z) : glm::vec2(p.x, p.y);
						m.Vertices.push_back({ p, n, uv, glm::vec4(1, 0, 0, 1) });
					}
					for (const uint32_t i : { 0u, 1u, 2u, 0u, 2u, 3u }) m.Indices.push_back(base + i);
				}
			return m;
		}
		// A ball's directions and triangles: an octahedron cut twice in four
		const MeshData& Ball()
		{
			static const MeshData ball = []
			{
				std::vector<std::array<glm::vec3, 3>> t;
				for (const float x : { -1.0f, 1.0f }) for (const float y : { -1.0f, 1.0f }) for (const float z : { -1.0f, 1.0f })
				{
					const glm::vec3 a(x, 0, 0), b(0, y, 0), c(0, 0, z);
					if (x * y * z > 0.0f) t.push_back({ a, b, c }); else t.push_back({ a, c, b });
				}
				for (int k = 0; k < 2; ++k)
				{
					std::vector<std::array<glm::vec3, 3>> next;
					for (const auto& q : t)
					{
						const glm::vec3 ab = glm::normalize(q[0] + q[1]), bc = glm::normalize(q[1] + q[2]), ca = glm::normalize(q[2] + q[0]);
						next.push_back({ q[0], ab, ca }); next.push_back({ ab, q[1], bc }); next.push_back({ ca, bc, q[2] }); next.push_back({ ab, bc, ca });
					}
					t = next;
				}
				MeshData m;
				for (const auto& q : t) for (const glm::vec3& p : q) { m.Indices.push_back(static_cast<uint32_t>(m.Vertices.size())); m.Vertices.push_back({ p, p, glm::vec2(0.0f), glm::vec4(1, 0, 0, 1) }); }
				return m;
			}();
			return ball;
		}

		using Part = MineShape::Part;
		// (a deque: the references it gave stay good while it grows)
		MeshData& Of(std::deque<Part>& out, const std::string& material, int vein = -1, bool barrier = false)
		{
			for (Part& p : out) if (p.Material == material && p.Vein == vein && p.Barrier == barrier) return p.Mesh;
			out.push_back({ material, {}, vein, barrier, true });
			return out.back().Mesh;
		}
		// A box from a to b (its long axis), `wide` along `side` and `high` across; the UVs run along it.
		void Beam(MeshData& m, const glm::vec3& a, const glm::vec3& b, float wide, float high, const glm::vec3& side, Rng& rng)
		{
			const float l = glm::length(b - a);
			if (l < 1e-3f) return;
			const glm::vec3 d = (b - a) / l, s = glm::normalize(side - d * glm::dot(side, d)), u = glm::cross(s, d);
			MeshData box = Box({ wide, l, high });
			const glm::vec2 shift(rng.U(), rng.U());
			for (Vertex& v : box.Vertices) v.UV = (std::abs(v.Normal.y) < 0.5f ? glm::vec2(v.UV.y, v.UV.x) : v.UV) + shift;   // the grain along the beam
			box.ComputeTangents();
			m.Append(box, glm::mat4(glm::vec4(s, 0), glm::vec4(d, 0), glm::vec4(u, 0), glm::vec4((a + b) * 0.5f, 1)));
		}
		// A hewn timber: three boxes let into one another, a little out of true, so its corners are worn.
		void Timber(MeshData& m, const glm::vec3& a, const glm::vec3& b, float wide, float high, const glm::vec3& side, Rng& rng)
		{
			const std::array<glm::vec2, 3> cut{ glm::vec2(1.0f, 0.74f), glm::vec2(0.74f, 1.0f), glm::vec2(0.9f, 0.9f) };
			for (const glm::vec2& c : cut)
				Beam(m, a + glm::vec3(rng.In(-0.012f, 0.012f), 0, rng.In(-0.012f, 0.012f)), b + glm::vec3(rng.In(-0.012f, 0.012f), 0, rng.In(-0.012f, 0.012f)), wide * c.x, high * c.y, side, rng);
		}
	}

	// ---- the line

	void MineLine::Set(const std::vector<glm::vec2>& points, float step)
	{
		m_At.clear();
		m_Step = step;
		if (points.size() < 2) return;
		std::vector<glm::vec2> fine;
		const int n = static_cast<int>(points.size());
		const auto pt = [&](int i) { return i < 0 ? points[0] * 2.0f - points[1] : i >= n ? points[static_cast<size_t>(n - 1)] * 2.0f - points[static_cast<size_t>(n - 2)] : points[static_cast<size_t>(i)]; };
		for (int i = 0; i + 1 < n; ++i)
			for (int k = 0; k < 40; ++k)
			{
				const float t = static_cast<float>(k) / 40.0f;
				const glm::vec2 a = pt(i - 1), b = pt(i), c = pt(i + 1), d = pt(i + 2);
				fine.push_back(0.5f * (2.0f * b + (c - a) * t + (2.0f * a - 5.0f * b + 4.0f * c - d) * t * t + (3.0f * b - a - 3.0f * c + d) * t * t * t));
			}
		fine.push_back(points.back());
		m_At.push_back(fine[0]);
		float left = step;
		for (size_t i = 1; i < fine.size(); ++i)
		{
			glm::vec2 a = fine[i - 1];
			float l = glm::length(fine[i] - a);
			while (l >= left) { a += (fine[i] - a) * (left / l); l = glm::length(fine[i] - a); m_At.push_back(a); left = step; }
			left -= l;
		}
	}

	glm::vec2 MineLine::At(float s) const
	{
		if (m_At.empty()) return glm::vec2(0.0f);
		const float f = std::clamp(s / m_Step, 0.0f, static_cast<float>(m_At.size() - 1));
		const size_t i = std::min(static_cast<size_t>(f), m_At.size() - 1), j = std::min(i + 1, m_At.size() - 1);
		return glm::mix(m_At[i], m_At[j], f - static_cast<float>(i));
	}
	glm::vec2 MineLine::Dir(float s) const
	{
		const float a = std::clamp(s - 0.3f, 0.0f, std::max(Length() - 0.6f, 0.0f));
		const glm::vec2 d = At(a + 0.6f) - At(a);
		return glm::length(d) > 1e-5f ? glm::normalize(d) : glm::vec2(0.0f, 1.0f);
	}
	float MineLine::Nearest(glm::vec2 p, float* distance) const
	{
		float best = 1e9f, s = 0.0f;
		for (size_t i = 0; i + 1 < m_At.size(); ++i)
		{
			float t = 0.0f;
			const float d = SegmentDistance(p, m_At[i], m_At[i + 1], t);
			if (d < best) { best = d; s = m_Step * (static_cast<float>(i) + t); }
		}
		if (distance) *distance = best;
		return s;
	}

	// ---- the bore

	void MineShape::Build(const MineDef& def)
	{
		m_Def = &def;
		m_Halls.clear();
		m_Min = glm::vec2(1e9f);
		m_Max = glm::vec2(-1e9f);
		for (const MineDef::Hall& h : def.Halls)
		{
			MineLine l;
			l.Set(h.Line, 0.5f);
			m_Halls.push_back(l);
			for (const glm::vec2& p : h.Line) { m_Min = glm::min(m_Min, p - h.Half); m_Max = glm::max(m_Max, p + h.Half); }
		}
		m_Min = glm::min(m_Min, def.ChamberAt - def.ChamberRadii) - 2.0f;
		m_Max = glm::max(m_Max, def.ChamberAt + def.ChamberRadii) + 2.0f;
		m_Track.Set(def.Track);
		m_Branch.Set(def.Branch);
		m_Deck.Set(def.Deck);
		m_BarrierS = m_Track.Nearest(def.BarrierAt);
		m_WallW = static_cast<int>(std::ceil((m_Max.x - m_Min.x) / kCell)) + 1;
		m_WallH = static_cast<int>(std::ceil((m_Max.y - m_Min.y) / kCell)) + 1;
		m_Wall.assign(static_cast<size_t>(m_WallW) * static_cast<size_t>(m_WallH), 0.0f);
		Jobs::ForEach(static_cast<size_t>(m_WallH), [&](size_t j)
		{
			for (int i = 0; i < m_WallW; ++i)
			{
				const glm::vec2 p = m_Min + kCell * glm::vec2(static_cast<float>(i), static_cast<float>(j));
				float r = -1e9f;
				for (const float h : { 0.5f, 1.1f, 1.7f }) r = std::max(r, Rock({ p.x, h, p.y }));   // (what the head and the knees touch)
				m_Wall[j * static_cast<size_t>(m_WallW) + static_cast<size_t>(i)] = r;
			}
		}, 8);

		// the frames: every so many metres of each hall, where its floor is open to both sides
		m_Frames.clear();
		for (size_t k = 0; k < def.Halls.size(); ++k)
		{
			const MineDef::Hall& h = def.Halls[k];
			const MineLine& l = m_Halls[k];
			const float straight = h.Tall - h.Half, up = 0.6f * h.Half;
			const float every = h.Half > 3.0f ? 6.0f : 3.4f;
			for (float s = h.Half > 3.0f ? 1.4f : 1.2f; s < l.Length() - 0.2f; s += every)
			{
				Frame f;
				f.At = l.At(s);
				f.Dir = l.Dir(s);
				f.Thick = h.Half > 3.0f ? 0.44f : 0.25f;
				f.Cap = straight + up;
				f.Half = std::sqrt(h.Half * h.Half - up * up) - 0.15f - 0.5f * f.Thick;
				f.Behind = m_Track.Nearest(f.At) > m_BarrierS && f.At.y > def.BarrierAt.y;
				const glm::vec2 r(f.Dir.y, -f.Dir.x);
				// (not where another hall crosses it: a post would stand in the open)
				bool standing = true;
				for (const float side : { -1.0f, 1.0f })
				{
					const glm::vec2 q = f.At + r * (side * (f.Half + 1.5f));
					if (Bore({ q.x, 1.0f, q.y }) < 0.0f) standing = false;
				}
				float away = 0.0f;
				const glm::vec2 c = (f.At - def.ChamberAt) / def.ChamberRadii;
				if (glm::length(c) < 1.02f) standing = false;
				m_Track.Nearest(f.At, &away);
				if (standing || h.Half > 3.0f) m_Frames.push_back(f);
			}
		}

		// the lanterns: those near a post of the walkway hang from it
		m_Lamps = def.Lamps;
		const std::vector<glm::vec2> posts = DeckPosts();
		for (glm::vec3& l : m_Lamps)
		{
			if (l.z > def.DeckHeight) continue;
			const glm::vec2* best = nullptr;
			for (const glm::vec2& p : posts) if (glm::length(p - glm::vec2(l)) < (best ? glm::length(*best - glm::vec2(l)) : 2.6f)) best = &p;
			if (!best) continue;
			const glm::vec2 in = *best + glm::normalize(def.ChamberAt - *best) * 0.34f;
			l = glm::vec3(in, l.z);
		}

		m_Veins.clear();
		for (const MineDef::Vein& v : def.Veins)
		{
			const float a = v.Face * kPi / 180.0f;
			const glm::vec3 dir(std::sin(a), 0.0f, std::cos(a)), from(v.At.x, v.Height, v.At.y);
			glm::vec3 hit = from + dir * 1.5f;
			Cast(from, dir, 9.0f, hit);
			VeinSpot spot;
			spot.At = World({ hit.x, hit.z }, hit.y);
			spot.Out = { -dir.x, 0.0f, dir.z };
			const glm::vec2 stand = glm::vec2(hit.x, hit.z) - glm::vec2(dir.x, dir.z) * 1.05f;
			spot.Stand = stand;
			spot.StandHeight = v.Deck ? def.DeckHeight : Floor(stand);
			m_Veins.push_back(spot);
		}
	}

	bool MineShape::Contains(glm::vec2 xz) const
	{
		if (!m_Def) return false;
		const glm::vec2 p = Plan(xz);
		return p.x > m_Min.x - 20.0f && p.y > m_Min.y - 20.0f && p.x < m_Max.x + 20.0f && p.y < m_Max.y + 20.0f;
	}

	float MineShape::Bore(const glm::vec3& p) const
	{
		const glm::vec2 q(p.x, p.z);
		float r = 1e9f;
		for (size_t k = 0; k < m_Halls.size(); ++k)
		{
			const MineDef::Hall& h = m_Def->Halls[k];
			float d = 0.0f;
			m_Halls[k].Nearest(q, &d);
			const float over = p.y - (h.Tall - h.Half);
			r = SmoothMin(r, (over > 0.0f ? std::sqrt(d * d + over * over) : d) - h.Half, 0.7f);
		}
		{
			const glm::vec2 e = (q - m_Def->ChamberAt) / m_Def->ChamberRadii;
			const float over = std::max(p.y - m_Def->ChamberWall, 0.0f) / (m_Def->ChamberTall - m_Def->ChamberWall);
			const float d = (std::sqrt(glm::dot(e, e) + over * over) - 1.0f) * std::min(m_Def->ChamberRadii.x, m_Def->ChamberRadii.y) * (over > 0.6f ? 0.75f : 1.0f);
			r = SmoothMin(r, d, 1.0f);
		}
		if (p.y > m_Def->SkyFrom - 3.0f)
		{
			const float wide = m_Def->SkyRadius + 0.07f * std::max(p.y - m_Def->SkyFrom, 0.0f);
			r = SmoothMin(r, std::max(glm::length(q - m_Def->SkyAt) - wide, m_Def->SkyFrom - p.y), 1.6f);
		}
		return r;
	}

	float MineShape::Rock(const glm::vec3& p) const
	{
		const float b = Bore(p);
		if (b > 4.2f || b < -3.6f) return b;
		const uint32_t s = m_Def->Seed;
		// big swellings, blocks with their joints (longer than tall: the beds of the rock) and a fine grain; the rock only comes in where there is room
		const float big = Noise(p * glm::vec3(0.34f, 0.42f, 0.34f), s) * 0.75f;
		const float block = Blocks(p * glm::vec3(0.72f, 1.15f, 0.72f) + 0.35f * big, s + 5u);
		const float small = Blocks(p * glm::vec3(1.9f, 2.7f, 1.9f), s + 9u);
		const float fine = Noise(p * 3.7f, s + 3u);
		const float in = 0.5f * big + 0.95f * (block - 0.55f) + 0.32f * (small - 0.5f) + 0.1f * fine;
		// the chamber is a great hollow, not a drum: deep bays at its foot, overhangs and buttresses above the walkway
		float bay = 0.0f;
		const float room = 1.25f - glm::length((glm::vec2(p.x, p.z) - m_Def->ChamberAt) / m_Def->ChamberRadii);
		if (room > 0.0f)
		{
			const float n = Noise(p * glm::vec3(0.21f, 0.17f, 0.21f), s + 41u), over = Smooth(m_Def->DeckHeight + 2.6f, m_Def->DeckHeight + 5.0f, p.y) * Smooth(2.2f, 5.0f, glm::length(glm::vec2(p.x, p.z) - m_Def->SkyAt));
			// (at the foot they come in too, clear of the line and the stairs)
			float under = 1.0f - Smooth(m_Def->DeckHeight - 1.2f, m_Def->DeckHeight - 0.3f, p.y);
			if (under > 0.0f && n > 0.0f)
			{
				const glm::vec2 q(p.x, p.z);
				float line = 9.0f, t = 0.0f;
				m_Track.Nearest(q, &line);
				for (const MineDef::Stair& st : m_Def->Stairs) line = std::min(line, SegmentDistance(q, st.From, st.To, t) + 0.5f);
				under *= Smooth(2.0f, 4.0f, line);
			}
			bay = Smooth(0.0f, 0.15f, room) * (n < 0.0f ? 2.3f * n : 2.6f * n * over + 2.0f * n * under);
		}
		return b + bay + m_Def->Rough * (in > 0.0f ? 0.75f * in : 1.15f * in);
	}

	float MineShape::Floor(glm::vec2 q) const
	{
		float d = 9.0f, e = 9.0f;
		m_Track.Nearest(q, &d);
		m_Branch.Nearest(q, &e);
		const float flat = Smooth(0.7f, 2.2f, std::min(d, e));
		const glm::vec3 p(q.x, 0.0f, q.y);
		const float rise = Smooth(-1.3f, 0.2f, Bore({ q.x, 0.4f, q.y }));   // the broken rock at the foot of the walls
		return flat * (0.045f * Noise(p * 0.9f, m_Def->Seed + 31u) + 0.02f * Noise(p * 3.1f, m_Def->Seed + 32u) + 0.22f * rise);
	}

	float MineShape::WallAt(glm::vec2 plan) const
	{
		const glm::vec2 f = glm::clamp((plan - m_Min) / kCell, glm::vec2(0.0f), glm::vec2(static_cast<float>(m_WallW) - 1.001f, static_cast<float>(m_WallH) - 1.001f));
		const int i = static_cast<int>(f.x), j = static_cast<int>(f.y);
		const glm::vec2 t = f - glm::vec2(static_cast<float>(i), static_cast<float>(j));
		const auto at = [&](int x, int y) { return m_Wall[static_cast<size_t>(y) * static_cast<size_t>(m_WallW) + static_cast<size_t>(x)]; };
		return glm::mix(glm::mix(at(i, j), at(i + 1, j), t.x), glm::mix(at(i, j + 1), at(i + 1, j + 1), t.x), t.y);
	}

	float MineShape::DeckGround(glm::vec2 p) const
	{
		constexpr float kRail = 6.0f, kBody = 0.32f;
		float d = 0.0f;
		m_Deck.Nearest(p, &d);
		float g = m_Def->DeckHeight + kRail * std::max(0.0f, d - (0.5f * m_Def->DeckWidth - kBody));
		for (const MineDef::Stair& s : m_Def->Stairs)
		{
			float t = 0.0f;
			const float e = SegmentDistance(p, s.From, s.To, t);
			g = std::min(g, m_Def->DeckHeight * t + kRail * std::max(0.0f, e - (0.5f * s.Width - 0.5f * kBody)));
		}
		return g;
	}

	float MineShape::Ground(glm::vec2 xz, float feet, const MineOpenings& open) const
	{
		const glm::vec2 p = Plan(xz);
		if (feet > 0.42f) { const float g = DeckGround(p); if (g < feet + 40.0f) return g; }   // up on the stairs or the walkway
		constexpr float kSteep = 6.0f, kBody = 0.38f;
		float g = Floor(p) + kSteep * std::max(0.0f, WallAt(p) + kBody);
		for (const MineDef::Stair& s : m_Def->Stairs)
		{
			float t = 0.0f;
			const float e = SegmentDistance(p, s.From, s.To, t);
			if (e < 0.5f * s.Width + 0.1f && t > 0.0f && m_Def->DeckHeight * t < 2.0f) g = std::max(g, m_Def->DeckHeight * t);   // its foot is a step; under it, only where one fits
		}
		if (!open.Chamber)
		{
			const float a = m_Def->BarrierFace * kPi / 180.0f;
			const glm::vec2 q = p - m_Def->BarrierAt;
			const float past = glm::dot(q, glm::vec2(std::sin(a), std::cos(a)));
			if (past > -0.7f && past < 6.0f && glm::length(q) < 8.0f) g += kSteep * (past + 0.7f);
		}
		const float out = m_Def->Inside.y - 1.6f - p.y;   // the mouth: one leaves by the door
		return g + kSteep * std::max(0.0f, out);
	}

	bool MineShape::Cast(const glm::vec3& from, const glm::vec3& dir, float reach, glm::vec3& hit) const
	{
		float t = 0.0f, before = 0.0f;
		while (t < reach)
		{
			const float r = Rock(from + dir * t);
			if (r > 0.0f)
			{
				float a = before, b = t;
				for (int k = 0; k < 8; ++k) { const float m = 0.5f * (a + b); (Rock(from + dir * m) > 0.0f ? b : a) = m; }
				hit = from + dir * b;
				return true;
			}
			before = t;
			t += std::max(0.05f, -0.4f * r);
		}
		return false;
	}

	glm::vec3 MineShape::Inward(const glm::vec3& p) const
	{
		constexpr float e = 0.12f;
		const glm::vec3 g(Rock(p + glm::vec3(e, 0, 0)) - Rock(p - glm::vec3(e, 0, 0)), Rock(p + glm::vec3(0, e, 0)) - Rock(p - glm::vec3(0, e, 0)), Rock(p + glm::vec3(0, 0, e)) - Rock(p - glm::vec3(0, 0, e)));
		return glm::length(g) > 1e-6f ? -glm::normalize(g) : glm::vec3(0, 1, 0);
	}

	std::vector<glm::vec2> MineShape::DeckPosts() const
	{
		std::vector<glm::vec2> out;
		for (float s = 0.4f; s < m_Deck.Length(); s += 2.7f)
		{
			const glm::vec2 a = m_Deck.At(s), d = m_Deck.Dir(s), r(d.y, -d.x);
			const glm::vec2 q = a + r * ((glm::dot(r, m_Def->ChamberAt - a) > 0.0f ? 1.0f : -1.0f) * (0.5f * m_Def->DeckWidth - 0.12f));
			float away = 9.0f;
			m_Track.Nearest(q, &away);
			if (away < 1.35f || Bore({ q.x, 1.0f, q.y }) > -0.2f) continue;   // (the line passes under: the bridge)
			bool stair = false;
			for (const MineDef::Stair& st : m_Def->Stairs) { float t = 0.0f; if (SegmentDistance(q, st.From, st.To, t) < 0.9f) stair = true; }
			if (!stair) out.push_back(q);
		}
		return out;
	}

	void MineShape::Solids(std::vector<SolidObstacle>& out) const
	{
		const auto post = [&](glm::vec2 plan, float radius, float top)
		{
			SolidObstacle s;
			const glm::vec3 w = World(plan);
			s.Center = { w.x, w.z };
			s.Round = true;
			s.HalfSize = glm::vec2(radius);
			s.Bottom = -0.5f;
			s.Top = top;
			out.push_back(s);
		};
		for (const Frame& f : m_Frames)
			for (const float side : { -1.0f, 1.0f }) post(f.At + glm::vec2(f.Dir.y, -f.Dir.x) * (side * (f.Half + 0.05f)), 0.5f * f.Thick, f.Cap);
		for (const glm::vec2& p : DeckPosts()) post(p, 0.12f, m_Def->DeckHeight - 0.2f);
		for (const MineDef::Prop& p : m_Def->Props)
		{
			if (p.Solid.z <= 0.0f) continue;
			SolidObstacle s;
			const glm::vec3 w = World(p.At);
			s.Center = { w.x, w.z };
			s.HalfSize = { p.Solid.x, p.Solid.y };
			s.Yaw = p.Yaw * kPi / 180.0f;
			s.Bottom = p.Height - 0.3f;
			s.Top = p.Height + p.Solid.z;
			out.push_back(s);
		}
	}

	// ---- the meshes

	MeshData MineLump(unsigned seed, float size)
	{
		Rng rng{ seed * 7919u + 17u };
		MeshData ball = Ball();
		std::array<glm::vec4, 11> cuts;
		for (glm::vec4& c : cuts) c = glm::vec4(rng.Dir(), rng.In(0.56f, 0.84f));
		const glm::vec3 shape(rng.In(0.8f, 1.2f), rng.In(0.7f, 1.05f), rng.In(0.8f, 1.2f));
		for (Vertex& v : ball.Vertices)
		{
			glm::vec3 q = glm::normalize(v.Position);
			for (const glm::vec4& c : cuts) q -= glm::vec3(c) * std::max(0.0f, glm::dot(q, glm::vec3(c)) - c.w);
			v.Position = q * shape * size;
		}
		MeshData m;
		const glm::vec2 shift(rng.U(), rng.U());
		for (size_t i = 0; i + 2 < ball.Indices.size(); i += 3)
		{
			std::array<glm::vec3, 3> p;
			for (size_t k = 0; k < 3; ++k) p[k] = ball.Vertices[ball.Indices[i + k]].Position;
			glm::vec3 n = glm::cross(p[1] - p[0], p[2] - p[0]);
			if (glm::length(n) < 1e-9f) continue;
			n = glm::normalize(n);
			const glm::vec3 a = glm::abs(n);
			for (const glm::vec3& q : p)
			{
				const glm::vec2 uv = a.y > a.x && a.y > a.z ? glm::vec2(q.x, q.z) : a.x > a.z ? glm::vec2(q.z, q.y) : glm::vec2(q.x, q.y);
				m.Indices.push_back(static_cast<uint32_t>(m.Vertices.size()));
				m.Vertices.push_back({ q, n, uv + shift, glm::vec4(1, 0, 0, 1) });
			}
		}
		m.ComputeTangents();
		return m;
	}

	MeshData MineCrystal(unsigned seed, float radius, float height)
	{
		Rng rng{ seed * 104729u + 5u };
		MeshData m;
		std::array<float, 6> r;
		for (float& x : r) x = radius * rng.In(0.78f, 1.12f);
		const float shoulder = height * rng.In(0.68f, 0.82f);
		const glm::vec3 tip(rng.In(-0.25f, 0.25f) * radius, height, rng.In(-0.25f, 0.25f) * radius);
		const auto ring = [&](int k, float y, float s) { const float a = kPi / 3.0f * static_cast<float>(k); const float w = r[static_cast<size_t>(k % 6)] * s; return glm::vec3(w * std::cos(a), y, w * std::sin(a)); };
		const auto face = [&](const std::vector<glm::vec3>& p)
		{
			glm::vec3 n = glm::normalize(glm::cross(p[1] - p[0], p[2] - p[0]));
			const glm::vec3 mid = (p[0] + p[1] + p[2]) / 3.0f;
			const bool turn = glm::dot(n, glm::vec3(mid.x, 0.2f * radius, mid.z)) < 0.0f;
			if (turn) n = -n;
			const uint32_t base = static_cast<uint32_t>(m.Vertices.size());
			for (const glm::vec3& q : p) m.Vertices.push_back({ q, n, glm::vec2(std::atan2(q.z, q.x) * radius, q.y), glm::vec4(1, 0, 0, 1) });
			for (uint32_t k = 1; k + 1 < p.size(); ++k)
				for (const uint32_t i : { 0u, turn ? k + 1 : k, turn ? k : k + 1 }) m.Indices.push_back(base + i);
		};
		for (int k = 0; k < 6; ++k)
		{
			const float a = shoulder * rng.In(0.94f, 1.06f);
			face({ ring(k, 0.0f, 0.86f), ring(k + 1, 0.0f, 0.86f), ring(k + 1, a, 1.0f), ring(k, a, 1.0f) });
			face({ ring(k, a, 1.0f), ring(k + 1, a, 1.0f), tip });
		}
		m.ComputeTangents();
		return m;
	}

	MeshData MineHeap(unsigned seed, glm::vec2 half, float rise, int count, float size)
	{
		Rng rng{ seed * 31u + 7u };
		MeshData m;
		for (int i = 0; i < count; ++i)
		{
			const glm::vec2 q(rng.In(-1, 1), rng.In(-1, 1));
			const float y = rise * (1.0f - 0.75f * std::max(q.x * q.x, q.y * q.y)) * rng.In(0.75f, 1.0f);
			glm::mat4 t(1.0f);
			t[3] = glm::vec4(q.x * half.x, y, q.y * half.y, 1.0f);
			m.Append(MineLump(seed * 100u + static_cast<unsigned>(i), size * rng.In(0.75f, 1.25f)), t);
		}
		return m;
	}

	void MineShape::RockMeshes(float cell, std::deque<Part>& out) const
	{
		const MineDef& d = *m_Def;
		// a grid of the field; surface nets: a vertex in every cell the surface crosses, a quad on every edge it crosses
		const glm::vec3 lo(m_Min.x, -0.75f, m_Min.y);
		const glm::ivec3 n(static_cast<int>((m_Max.x - m_Min.x) / cell) + 1, static_cast<int>((d.SkyTo - lo.y) / cell) + 1, static_cast<int>((m_Max.y - m_Min.y) / cell) + 1);
		const auto id = [&](int x, int y, int z) { return (static_cast<size_t>(z) * static_cast<size_t>(n.y) + static_cast<size_t>(y)) * static_cast<size_t>(n.x) + static_cast<size_t>(x); };
		std::vector<float> f(static_cast<size_t>(n.x) * static_cast<size_t>(n.y) * static_cast<size_t>(n.z));
		Jobs::ForEach(static_cast<size_t>(n.z), [&](size_t z)
		{
			for (int x = 0; x < n.x; ++x)
			{
				const glm::vec2 plan(lo.x + cell * static_cast<float>(x), lo.z + cell * static_cast<float>(z));
				const float ground = Floor(plan);
				for (int y = 0; y < n.y; ++y)
				{
					const float h = lo.y + cell * static_cast<float>(y);
					// (over the floor the rock's; at the floor the plane of the ground)
					f[id(x, y, static_cast<int>(z))] = h < ground - 1.0f ? ground - h : std::max(Rock({ plan.x, h, plan.y }), ground - h);
				}
			}
		}, 2);
		struct Slice { std::vector<glm::vec3> P; };
		std::vector<Slice> slices(static_cast<size_t>(n.z));
		std::vector<int> vertex(f.size(), -1);
		Jobs::ForEach(static_cast<size_t>(n.z - 1), [&](size_t zz)
		{
			const int z = static_cast<int>(zz);
			for (int y = 0; y + 1 < n.y; ++y)
				for (int x = 0; x + 1 < n.x; ++x)
				{
					std::array<float, 8> v;
					int inside = 0;
					for (int k = 0; k < 8; ++k) { v[static_cast<size_t>(k)] = f[id(x + (k & 1), y + ((k >> 1) & 1), z + (k >> 2))]; inside += v[static_cast<size_t>(k)] < 0.0f; }
					if (inside == 0 || inside == 8) continue;
					glm::vec3 sum(0.0f);
					int crossings = 0;
					for (int a = 0; a < 8; ++a)
						for (const int bit : { 1, 2, 4 })
						{
							const int b = a | bit;
							if (b == a) continue;
							const float va = v[static_cast<size_t>(a)], vb = v[static_cast<size_t>(b)];
							if ((va < 0.0f) == (vb < 0.0f)) continue;
							const glm::vec3 pa(a & 1, (a >> 1) & 1, a >> 2), pb(b & 1, (b >> 1) & 1, b >> 2);
							sum += glm::mix(pa, pb, va / (va - vb));
							++crossings;
						}
					vertex[id(x, y, z)] = static_cast<int>(slices[zz].P.size());
					slices[zz].P.push_back(lo + cell * (glm::vec3(x, y, z) + sum / static_cast<float>(crossings)));
				}
		}, 4);
		std::vector<glm::vec3> points;
		std::vector<int> first(slices.size(), 0);
		for (size_t z = 0; z < slices.size(); ++z) { first[z] = static_cast<int>(points.size()); points.insert(points.end(), slices[z].P.begin(), slices[z].P.end()); }
		const auto at = [&](int x, int y, int z) { const int v = vertex[id(x, y, z)]; return v < 0 ? -1 : v + first[static_cast<size_t>(z)]; };
		// (triangles in plan axes x, h, y: turned to the world's, z = -y, their winding turns over)
		std::vector<std::array<uint32_t, 3>> tris;
		const auto quad = [&](int a, int b, int c, int e, bool turn)
		{
			if (a < 0 || b < 0 || c < 0 || e < 0) return;
			const uint32_t i = static_cast<uint32_t>(a), j = static_cast<uint32_t>(b), k = static_cast<uint32_t>(c), l = static_cast<uint32_t>(e);
			if (turn) { tris.push_back({ i, k, j }); tris.push_back({ i, l, k }); }
			else { tris.push_back({ i, j, k }); tris.push_back({ i, k, l }); }
		};
		for (int z = 1; z + 1 < n.z; ++z)
			for (int y = 1; y + 1 < n.y; ++y)
				for (int x = 1; x + 1 < n.x; ++x)
				{
					const bool in = f[id(x, y, z)] < 0.0f;
					if (in != (f[id(x + 1, y, z)] < 0.0f)) quad(at(x, y - 1, z - 1), at(x, y, z - 1), at(x, y, z), at(x, y - 1, z), in);
					if (in != (f[id(x, y + 1, z)] < 0.0f)) quad(at(x - 1, y, z - 1), at(x - 1, y, z), at(x, y, z), at(x, y, z - 1), in);
					if (in != (f[id(x, y, z + 1)] < 0.0f)) quad(at(x - 1, y - 1, z), at(x, y - 1, z), at(x, y, z), at(x - 1, y, z), in);
				}
		std::vector<glm::vec3> normal(points.size(), glm::vec3(0.0f));
		for (const auto& t : tris)
		{
			const glm::vec3 g = glm::cross(points[t[1]] - points[t[0]], points[t[2]] - points[t[0]]);
			for (const uint32_t i : t) normal[i] += g;
		}
		// which face: the floor, the wall, the clay round a vein; mapped in metres from the side it looks to
		struct Clay { glm::vec3 At; float Reach; std::string Material; };
		std::vector<Clay> clay;
		for (size_t i = 0; i < d.Veins.size(); ++i)
		{
			const glm::vec2 p = Plan({ m_Veins[i].At.x, m_Veins[i].At.z });
			clay.push_back({ { p.x, m_Veins[i].At.y, p.y }, std::max(d.Veins[i].Size.x, d.Veins[i].Size.y), d.Ores.at(d.Veins[i].Resource).Clay });
		}
		std::map<std::string, std::map<std::pair<uint32_t, int>, uint32_t>> used;
		for (const auto& t : tris)
		{
			const glm::vec3 mid = (points[t[0]] + points[t[1]] + points[t[2]]) / 3.0f;
			glm::vec3 g = glm::cross(points[t[1]] - points[t[0]], points[t[2]] - points[t[0]]);
			if (glm::length(g) < 1e-10f) continue;
			g = glm::normalize(g);
			std::string material = "mine_rock";
			const float ground = Floor({ mid.x, mid.z });
			if (mid.y < ground + 0.14f && std::abs(g.y) > 0.55f)
				material = Noise(mid * 0.55f, d.Seed + 79u) + 0.5f * Noise(mid * 1.9f, d.Seed + 80u) > 0.02f ? "mine_gravel" : "mine_floor";
			else
				for (const Clay& c : clay)
				{
					const float away = glm::length((mid - c.At) * glm::vec3(1.0f, 1.0f, 1.0f)) / c.Reach;
					if (away < 1.25f && away + 0.5f * Noise(mid * 1.7f, d.Seed + 77u) < 0.92f) { material = c.Material; break; }
				}
			if (material == "mine_rock" && mid.y > 4.6f + 1.3f * Noise(mid * 0.5f, d.Seed + 78u)) material = "mine_rock_high";   // (bigger grain far overhead: it does not repeat)
			// (the side from the rounded normals: fewer seams than each facet's own)
			glm::vec3 round(0.0f);
			for (const uint32_t i : t) round += normal[i] / std::max(glm::length(normal[i]), 1e-9f);
			const glm::vec3 a = glm::abs(round);
			const bool floor = material == "mine_floor" || material == "mine_gravel";
			const int axis = floor || (a.y > a.x && a.y > a.z) ? 1 : a.x > a.z ? 0 : 2;
			MeshData& m = Of(out, material);
			auto& seen = used[material];
			for (const uint32_t i : { t[0], t[2], t[1] })
			{
				const auto [it, fresh] = seen.try_emplace({ i, axis }, static_cast<uint32_t>(m.Vertices.size()));
				if (fresh)
				{
					const glm::vec3& p = points[i];
					const glm::vec3 nn = glm::length(normal[i]) > 1e-9f ? glm::normalize(normal[i]) : g;
					const glm::vec2 uv = axis == 1 ? glm::vec2(p.x, p.z) : axis == 0 ? glm::vec2(p.z, -p.y) : glm::vec2(p.x, -p.y);
					m.Vertices.push_back({ World({ p.x, p.z }, p.y), glm::vec3(nn.x, nn.y, -nn.z), uv, glm::vec4(1, 0, 0, 1) });
				}
				m.Indices.push_back(it->second);
			}
		}
		for (Part& p : out) if (p.Mesh.Vertices.size() > 0) p.Mesh.ComputeTangents();
	}

	void MineShape::WoodMeshes(std::deque<Part>& out) const
	{
		const MineDef& d = *m_Def;
		Rng rng{ d.Seed * 977u + 3u };
		const glm::vec3 up(0, 1, 0);
		const auto w3 = [&](glm::vec2 dir) { return glm::vec3(dir.x, 0.0f, -dir.y); };   // a plan direction in the world
		const auto right = [](glm::vec2 dir) { return glm::vec2(dir.y, -dir.x); };

		// the sets of timbers: two posts, the cap over them, braces, straps on the big ones; between two sets of a narrow gallery, lagging overhead
		for (const Frame& f : m_Frames)
		{
			MeshData& wood = Of(out, "mine_timber");
			const glm::vec2 r = right(f.Dir);
			const glm::vec3 along = w3(f.Dir), side = w3(r);
			for (const float s : { -1.0f, 1.0f })
			{
				const glm::vec3 foot = World(f.At + r * (s * (f.Half + 0.08f)), -0.25f), head = World(f.At + r * (s * f.Half), f.Cap);
				Timber(wood, foot, head, f.Thick, f.Thick * 0.95f, side, rng);
				const float reach = 0.42f * f.Half;
				Timber(wood, World(f.At + r * (s * (f.Half - 0.1f)), f.Cap - reach * 1.05f), World(f.At + r * (s * (f.Half - reach)), f.Cap - 0.02f), 0.62f * f.Thick, 0.7f * f.Thick, along, rng);
				if (f.Thick > 0.35f)
				{
					MeshData& iron = Of(out, "mine_iron_work");
					for (const float y : { 1.3f, f.Cap - 0.55f }) Beam(iron, World(f.At + r * (s * (f.Half + 0.05f)), y), World(f.At + r * (s * (f.Half + 0.05f)), y + 0.08f), f.Thick + 0.05f, f.Thick + 0.05f, side, rng);
				}
			}
			Timber(wood, World(f.At - r * (f.Half + 0.42f), f.Cap + 0.42f * f.Thick), World(f.At + r * (f.Half + 0.42f), f.Cap + 0.42f * f.Thick), f.Thick, f.Thick, up, rng);
			if (f.Thick > 0.35f)
				for (const float s : { -1.0f, 1.0f })   // rafters from the cap up to the middle of the arch
					Timber(wood, World(f.At + r * (s * (f.Half + 0.1f)), f.Cap + 0.45f), World(f.At + r * (s * 0.5f), f.Cap + 1.18f), 0.3f, 0.34f, along, rng);
			else if (rng.U() < 0.6f)
				for (int b = -2; b <= 2; ++b)
					if (rng.U() < 0.75f)
					{
						const glm::vec2 q = f.At + r * (0.42f * static_cast<float>(b));
						Beam(wood, World(q - f.Dir * 1.3f, f.Cap + f.Thick + 0.02f), World(q + f.Dir * 1.3f, f.Cap + f.Thick + 0.02f), 0.24f, 0.05f, side, rng);
					}
		}

		// the rails: two bars on split sleepers
		const auto rails = [&](const MineLine& line, float from, float to)
		{
			MeshData& bar = Of(out, "mine_rail");
			MeshData& wood = Of(out, "mine_sleeper");
			for (float s = from; s < to - 0.01f; s += 0.5f)
			{
				const float e = std::min(s + 0.5f, to);
				const glm::vec2 a = line.At(s), b = line.At(e), ra = right(line.Dir(s)), rb = right(line.Dir(e));
				for (const float k : { -0.4f, 0.4f })
				{
					Beam(bar, World(a + ra * k, 0.1f), World(b + rb * k, 0.1f), 0.05f, 0.11f, w3(ra), rng);
					Beam(bar, World(a + ra * k, 0.055f), World(b + rb * k, 0.055f), 0.11f, 0.015f, w3(ra), rng);
				}
			}
			for (float s = from + 0.25f; s < to; s += 0.68f)
			{
				const glm::vec2 a = line.At(s), r = right(line.Dir(s));
				const float turn = rng.In(-0.04f, 0.04f);
				Timber(wood, World(a - r * rng.In(0.6f, 0.74f) + line.Dir(s) * turn, 0.0f), World(a + r * rng.In(0.6f, 0.74f) - line.Dir(s) * turn, 0.0f), rng.In(0.09f, 0.11f), rng.In(0.15f, 0.21f), up, rng);
			}
		};
		rails(m_Track, 0.0f, m_Track.Length());
		if (m_Branch.Length() > 2.0f) rails(m_Branch, 0.6f, m_Branch.Length());
		{
			// the buffers: a beam across at the entrance's end
			MeshData& wood = Of(out, "mine_timber");
			const glm::vec2 a = m_Track.At(0.0f) - m_Track.Dir(0.0f) * 0.35f, r = right(m_Track.Dir(0.0f));
			for (const float k : { -0.5f, 0.5f }) Timber(wood, World(a + r * k, -0.2f), World(a + r * k, 0.75f), 0.2f, 0.2f, w3(r), rng);
			Timber(wood, World(a - r * 0.8f, 0.62f), World(a + r * 0.8f, 0.62f), 0.22f, 0.24f, up, rng);
		}

		// a walkway: planks across, two beams under them, joists, posts to the floor, the rail on its open side
		const auto deck = [&](const MineLine& line, float height, float width, const std::vector<glm::vec2>& posts, float floor, bool gap)
		{
			MeshData& wood = Of(out, "mine_timber");
			MeshData& plank = Of(out, "mine_plank");
			const auto open = [&](float s)   // where the stairs come up
			{
				if (!gap) return false;
				for (const MineDef::Stair& st : d.Stairs) if (glm::length(line.At(s) - st.To) < 0.5f * width + 0.55f) return true;
				return false;
			};
			const auto inner = [&](float s) { const glm::vec2 r = right(line.Dir(s)); return glm::dot(r, d.ChamberAt - line.At(s)) > 0.0f ? r : -r; };
			for (float s = 0.0f; s < line.Length(); s += 0.235f)
			{
				const glm::vec2 a = line.At(s), r = inner(s);
				const float over = rng.In(0.0f, 0.12f), y = height - 0.03f + rng.In(-0.008f, 0.008f);
				Beam(plank, World(a - r * (0.5f * width + 0.5f), y), World(a + r * (0.5f * width + over), y), 0.05f, 0.2f, up, rng);
			}
			const float step = 1.35f;
			for (float s = 0.0f; s < line.Length() - 0.05f; s += step)
			{
				const float e = std::min(s + step, line.Length());
				for (const float k : { 0.5f * width - 0.12f, -0.5f * width + 0.1f })
					Timber(wood, World(line.At(s) + inner(s) * k, height - 0.17f), World(line.At(e) + inner(e) * k, height - 0.17f), 0.2f, 0.16f, up, rng);
				Beam(wood, World(line.At(s) - inner(s) * (0.5f * width + 0.4f), height - 0.32f), World(line.At(s) + inner(s) * (0.5f * width + 0.1f), height - 0.32f), 0.12f, 0.12f, up, rng);
				if (!open(s))
				{
					const glm::vec2 q = line.At(s) + inner(s) * (0.5f * width - 0.06f);
					Timber(wood, World(q, height - 0.3f), World(q, height + 1.08f), 0.11f, 0.11f, w3(inner(s)), rng);
				}
				if (!open(s) && !open(e) && !open(0.5f * (s + e)))
					for (const float y : { 1.02f, 0.55f })
						Beam(wood, World(line.At(s) + inner(s) * (0.5f * width - 0.06f), height + y + rng.In(-0.03f, 0.03f)), World(line.At(e) + inner(e) * (0.5f * width - 0.06f), height + y + rng.In(-0.03f, 0.03f)), 0.1f, 0.05f, up, rng);
			}
			for (const glm::vec2& p : posts)
			{
				Timber(wood, World(p, floor - 0.2f), World(p, height - 0.2f), 0.22f, 0.22f, glm::vec3(1, 0, 0), rng);
				const float s = line.Nearest(p);
				for (const float k : { -0.75f, 0.75f }) Beam(wood, World(p, height - 1.0f), World(p + line.Dir(s) * k, height - 0.25f), 0.12f, 0.12f, up, rng);
			}
		};
		deck(m_Deck, d.DeckHeight, d.DeckWidth, DeckPosts(), 0.0f, true);
		for (const MineDef::Upper& u : d.Uppers)
		{
			MineLine l;
			l.Set(u.Line);
			std::vector<glm::vec2> posts;
			for (float s = 0.1f; s <= l.Length(); s += std::max(1.0f, (l.Length() - 0.2f) / std::max(1.0f, std::round(l.Length() / 2.2f))))
			{
				const glm::vec2 a = l.At(s), r = right(l.Dir(s));
				posts.push_back(a + r * ((glm::dot(r, d.ChamberAt - a) > 0.0f ? 1.0f : -1.0f) * (0.5f * u.Width - 0.15f)));
			}
			deck(l, u.Height, u.Width, posts, d.DeckHeight, false);
		}
		for (const MineDef::Ladder& l : d.Ladders)
		{
			MeshData& wood = Of(out, "mine_timber");
			const float a = l.Yaw * kPi / 180.0f;
			const glm::vec2 f(std::sin(a), std::cos(a)), r = right(f);
			for (const float k : { -0.24f, 0.24f }) Beam(wood, World(l.At + r * k - f * 0.6f, l.From), World(l.At + r * k, l.To + 0.7f), 0.06f, 0.09f, w3(r), rng);
			for (float y = l.From + 0.3f; y < l.To + 0.6f; y += 0.32f)
			{
				const glm::vec2 q = l.At - f * (0.6f * (1.0f - (y - l.From) / (l.To + 0.7f - l.From)));
				Beam(wood, World(q - r * 0.26f, y), World(q + r * 0.26f, y), 0.05f, 0.05f, up, rng);
			}
		}
		for (const MineDef::Stair& s : d.Stairs)
		{
			MeshData& wood = Of(out, "mine_timber");
			MeshData& plank = Of(out, "mine_plank");
			const float run = glm::length(s.To - s.From);
			const glm::vec2 f = (s.To - s.From) / run, r = right(f);
			const int steps = std::max(2, static_cast<int>(std::round(d.DeckHeight / 0.21f)));
			for (int k = 0; k < steps; ++k)
			{
				const float t = (static_cast<float>(k) + 0.6f) / static_cast<float>(steps);
				const glm::vec2 q = s.From + f * (run * t);
				const float y = d.DeckHeight * t;
				Beam(plank, World(q - r * 0.5f * s.Width, y), World(q + r * 0.5f * s.Width, y), 0.055f, 0.33f, up, rng);
			}
			for (const float k : { -1.0f, 1.0f })
			{
				const glm::vec2 e = r * (k * 0.5f * s.Width);
				Timber(wood, World(s.From + e - f * 0.15f, -0.15f), World(s.To + e, d.DeckHeight - 0.15f), 0.09f, 0.3f, w3(r), rng);
				Beam(wood, World(s.From + e, 0.98f), World(s.To + e, d.DeckHeight + 1.02f), 0.1f, 0.06f, w3(r), rng);
				Beam(wood, World(s.From + e, 0.5f), World(s.To + e, d.DeckHeight + 0.54f), 0.08f, 0.05f, w3(r), rng);
				for (int n = 0; n <= 5; ++n)
				{
					const float t = static_cast<float>(n) / 5.0f;
					Timber(wood, World(s.From + e + f * (run * t), std::max(d.DeckHeight * t - 0.3f, -0.1f)), World(s.From + e + f * (run * t), d.DeckHeight * t + 1.04f), 0.1f, 0.1f, w3(r), rng);
				}
				for (const float t : { 0.45f, 0.78f })
					Timber(wood, World(s.From + e + f * (run * t), -0.2f), World(s.From + e + f * (run * t), d.DeckHeight * t - 0.1f), 0.16f, 0.16f, w3(r), rng);
			}
		}

		// what the lanterns hang from: an arm of iron out of the nearest wall, or a chain from the roof
		const std::vector<glm::vec2> deckPosts = DeckPosts();
		for (const glm::vec3& l : m_Lamps)
		{
			MeshData& iron = Of(out, "mine_iron_work");
			const glm::vec3 ring(l.x, l.z + 0.46f, l.y);
			float near = 1.9f;
			glm::vec3 to(0.0f);
			for (const glm::vec2& p : deckPosts)
				if (l.z < d.DeckHeight && glm::length(p - glm::vec2(l)) < 0.5f) { to = glm::vec3(p.x, ring.y, p.y); near = 0.34f; }
			for (const Frame& f : m_Frames)
				for (const float side : { -1.0f, 1.0f })
				{
					const glm::vec2 q = f.At + right(f.Dir) * (side * f.Half);
					const float away = glm::length(q - glm::vec2(l));
					if (away < 0.9f && away < near) { near = away; to = glm::vec3(q.x, ring.y, q.y); }
				}
			if (near > 1.0f)
			for (int k = 0; k < 16; ++k)
			{
				const float a = kPi / 8.0f * static_cast<float>(k);
				glm::vec3 hit;
				if (Cast(ring, { std::sin(a), 0.0f, std::cos(a) }, near, hit)) { to = hit; near = glm::length(hit - ring); }
			}
			if (near < 1.89f)
			{
				const glm::vec3 d3 = glm::normalize(to - ring);
				Beam(iron, World({ ring.x - 0.05f * d3.x, ring.z - 0.05f * d3.z }, ring.y), World({ to.x + 0.3f * d3.x, to.z + 0.3f * d3.z }, ring.y), 0.028f, 0.028f, up, rng);
				Beam(iron, World({ ring.x + 0.45f * near * d3.x, ring.z + 0.45f * near * d3.z }, ring.y), World({ to.x + 0.2f * d3.x, to.z + 0.2f * d3.z }, ring.y - 0.4f), 0.022f, 0.022f, w3(right({ d3.x, d3.z })), rng);
			}
			else
			{
				glm::vec3 roof = ring + glm::vec3(0.0f, 1.0f, 0.0f);
				Cast(ring, { 0.0f, 1.0f, 0.0f }, 14.0f, roof);
				Beam(iron, World({ ring.x, ring.z }, ring.y), World({ ring.x, ring.z }, roof.y + 0.2f), 0.016f, 0.016f, glm::vec3(1, 0, 0), rng);
			}
		}

		// what closes the gallery before the shoring: planks across, props leaning, broken rock
		{
			const float a = d.BarrierFace * kPi / 180.0f;
			const glm::vec2 f(std::sin(a), std::cos(a)), r = right(f);
			{
				MeshData& wood = Of(out, "mine_plank", -1, true);
				for (int k = 0; k < 6; ++k)
				{
					const float y = 0.35f + 0.42f * static_cast<float>(k), tilt = rng.In(-0.28f, 0.28f);
					Beam(wood, World(d.BarrierAt - r * 1.95f, y - tilt), World(d.BarrierAt + r * 1.95f, y + tilt), 0.045f, 0.24f, w3(f), rng);
				}
				for (const float k : { -1.3f, 0.1f, 1.4f }) Beam(wood, World(d.BarrierAt + r * k + f * 0.1f, -0.1f), World(d.BarrierAt + r * (k + 0.1f) + f * 0.1f, 2.7f), 0.2f, 0.1f, w3(r), rng);
			}
			MeshData& stone = Of(out, "mine_rock", -1, true);
			for (int k = 0; k < 46; ++k)
			{
				const float across = rng.In(-1.0f, 1.0f), deep = rng.In(0.4f, 3.4f), size = rng.In(0.18f, 0.62f);
				glm::mat4 t(1.0f);
				t[3] = glm::vec4(World(d.BarrierAt + r * (across * 2.0f) + f * deep, std::min(2.6f, 0.8f * deep) * rng.In(0.0f, 1.0f)), 1.0f);
				stone.Append(MineLump(900u + static_cast<unsigned>(k), size), t);
			}
			// and the end of the gallery beyond the chamber, fallen in for good
			const glm::vec2 end = m_Track.At(m_Track.Length()), ef = m_Track.Dir(m_Track.Length()), er = right(ef);
			MeshData& fallen = Of(out, "mine_rock");
			for (int k = 0; k < 60; ++k)
			{
				const float across = rng.In(-1.0f, 1.0f), deep = rng.In(0.6f, 4.2f), size = rng.In(0.2f, 0.75f);
				glm::mat4 t(1.0f);
				t[3] = glm::vec4(World(end + er * (across * 2.1f) + ef * deep, std::min(3.0f, 0.9f * deep) * rng.In(0.0f, 1.0f)), 1.0f);
				fallen.Append(MineLump(1200u + static_cast<unsigned>(k), size), t);
			}
		}
		// broken rock at the foot of the walls
		{
			MeshData& stone = Of(out, "mine_rubble");
			for (int k = 0, put = 0; k < 30000 && put < 1700; ++k)
			{
				const glm::vec2 q(rng.In(m_Min.x, m_Max.x), rng.In(m_Min.y, m_Max.y));
				const float b = Bore({ q.x, 0.3f, q.y });
				if (b > 0.1f || rng.U() > Smooth(-2.4f, -0.2f, b) * 0.9f + 0.1f) continue;
				float away = 9.0f, side = 9.0f;
				m_Track.Nearest(q, &away);
				m_Branch.Nearest(q, &side);
				const float size = b > -0.7f ? rng.In(0.08f, 0.34f) : rng.In(0.018f, 0.075f);
				if (std::min(away, side) < 0.75f + size) continue;
				glm::mat4 t(1.0f);
				t[3] = glm::vec4(World(q, Floor(q) + 0.25f * size), 1.0f);
				stone.Append(MineLump(3000u + static_cast<unsigned>(k), size), t);
				++put;
			}
		}
	}

	// Water that drips from the roof: puddles between the rails and in the low places; and ivy, let down from the skylight and in at the mouth.
	void MineShape::WetMeshes(std::deque<Part>& out) const
	{
		const MineDef& d = *m_Def;
		Rng rng{ d.Seed * 53u + 9u };
		MeshData& water = Of(out, "mine_puddle");
		for (int k = 0, put = 0; k < 4000 && put < 90; ++k)
		{
			const bool rails = put % 5 < 3;
			const float s = rng.In(0.5f, m_Track.Length());
			glm::vec2 c = m_Track.At(s) + glm::vec2(rng.In(-1.0f, 1.0f), rng.In(-1.0f, 1.0f)) * (rails ? 0.9f : 7.0f);
			const float r = rails ? rng.In(0.18f, 0.5f) : rng.In(0.25f, 0.9f);
			if (Bore({ c.x, 0.3f, c.y }) > -r - 0.5f) continue;
			float level = 1e9f;
			for (int i = 0; i < 8; ++i) level = std::min(level, Floor(c + 0.6f * r * glm::vec2(std::cos(0.7854f * static_cast<float>(i)), std::sin(0.7854f * static_cast<float>(i)))));
			level = std::max(level, Floor(c)) + 0.012f;
			const uint32_t base = static_cast<uint32_t>(water.Vertices.size());
			const float turn = rng.In(0.0f, 6.28f), wide = rng.In(0.6f, 1.0f);
			water.Vertices.push_back({ World(c, level), { 0, 1, 0 }, c, glm::vec4(1, 0, 0, 1) });
			for (int i = 0; i < 28; ++i)
			{
				const float a = 2.0f * kPi * static_cast<float>(i) / 28.0f;
				const glm::vec2 u(std::cos(a), std::sin(a) * wide);
				const float w = r * (1.0f + 0.38f * Noise(glm::vec3(u * 1.7f, static_cast<float>(k)), d.Seed + 61u));
				const glm::vec2 q = c + w * glm::vec2(u.x * std::cos(turn) - u.y * std::sin(turn), u.x * std::sin(turn) + u.y * std::cos(turn));
				water.Vertices.push_back({ World(q, level), { 0, 1, 0 }, q, glm::vec4(1, 0, 0, 1) });
				const uint32_t i0 = base + 1 + static_cast<uint32_t>(i), i1 = base + 1 + static_cast<uint32_t>((i + 1) % 28);
				for (const uint32_t v : { base, i0, i1 }) water.Indices.push_back(v);
			}
			++put;
		}
		MeshData& ivy = Of(out, "mine_ivy");
		const auto strand = [&](const glm::vec3& at, const glm::vec3& outw, float length)   // plan axes
		{
			glm::vec3 p = at;
			for (float y = 0.0f; y < length; y += 0.3f)
			{
				const float size = 0.62f * (1.0f - 0.55f * y / length);
				const glm::vec3 n = glm::normalize(outw + 0.5f * rng.Dir()), side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), n)), upw = glm::cross(n, side);
				const glm::vec3 c = p + outw * 0.12f + 0.1f * rng.Dir();
				const uint32_t base = static_cast<uint32_t>(ivy.Vertices.size());
				for (const glm::vec2& k : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) })
				{
					const glm::vec3 q = c + 0.5f * size * (side * k.x + upw * k.y);
					ivy.Vertices.push_back({ World({ q.x, q.z }, q.y), glm::vec3(n.x, n.y, -n.z), 0.5f * k + 0.5f, glm::vec4(1, 0, 0, 1) });
				}
				for (const uint32_t v : { 0u, 1u, 2u, 0u, 2u, 3u }) ivy.Indices.push_back(base + v);
				p += glm::vec3(rng.In(-0.07f, 0.07f), -0.3f, rng.In(-0.07f, 0.07f));
			}
		};
		for (int k = 0; k < 70; ++k)
		{
			const float a = rng.In(0.0f, 2.0f * kPi), h = rng.In(d.SkyFrom + 0.6f, d.SkyFrom + 9.0f);
			glm::vec3 hit;
			const glm::vec3 dir(std::cos(a), 0.0f, std::sin(a));
			if (Cast({ d.SkyAt.x, h, d.SkyAt.y }, dir, 7.0f, hit)) strand(hit, -dir, rng.In(0.8f, 3.4f));
		}
		for (int k = 0; k < 46; ++k)
		{
			const glm::vec3 from(rng.In(-2.5f, 2.5f), 1.6f, rng.In(0.4f, 6.0f));
			const float a = rng.In(0.15f, 1.0f) * (k % 2 ? 1.0f : -1.0f);
			glm::vec3 hit;
			const glm::vec3 dir(std::sin(a) , std::cos(a), 0.0f);
			if (Cast(from, dir, 7.0f, hit)) strand(hit, -dir, rng.In(0.3f, 1.5f));
		}
		water.ComputeTangents();
		ivy.ComputeTangents();
	}

	void MineShape::VeinMeshes(std::deque<Part>& out) const
	{
		for (size_t i = 0; i < m_Def->Veins.size(); ++i)
		{
			const MineDef::Vein& v = m_Def->Veins[i];
			const MineDef::Ore& ore = m_Def->Ores.at(v.Resource);
			Rng rng{ m_Def->Seed * 131u + 1009u * static_cast<uint32_t>(i) };
			MeshData& m = Of(out, ore.Material, static_cast<int>(i));
			const float a = v.Face * kPi / 180.0f;
			const glm::vec3 dir(std::sin(a), 0.0f, std::cos(a)), side(std::cos(a), 0.0f, -std::sin(a)), from(v.At.x, v.Height, v.At.y);
			const int count = v.Crystals ? 90 : 400;
			const std::array<float, 3> slant{ rng.In(-0.35f, 0.35f), rng.In(0.35f, 0.8f), rng.In(-0.8f, -0.35f) };
			for (int k = 0; k < count; ++k)
			{
				// gathered along a slanting seam; the big ones in its middle
				const float t = rng.In(-1.0f, 1.0f), off = 0.42f * rng.N();
				const size_t seam = static_cast<size_t>(k % 5 < 3 ? 0 : k % 5 - 2);
				const glm::vec2 q(v.Size.x * (0.9f * t * slant[seam] + off * (seam == 0 ? 1.0f : 0.7f) + (seam == 0 ? 0.0f : seam == 1 ? 0.35f : -0.35f)), v.Size.y * t);
				const float centre = std::max(0.0f, 1.0f - std::abs(off) * 1.6f) * (1.0f - 0.5f * std::abs(t));
				const glm::vec3 start = from + side * q.x + glm::vec3(0.0f, q.y, 0.0f);
				if (start.y < (v.Deck ? m_Def->DeckHeight : 0.0f) + 0.1f || Bore(start) > -0.1f) continue;
				glm::vec3 hit;
				if (!Cast(start, dir, 7.0f, hit)) continue;
				const glm::vec3 in = Inward(hit), out3 = glm::normalize(in * 0.6f - dir * 0.4f);
				const glm::vec3 w = World({ hit.x, hit.z }, hit.y), o(out3.x, out3.y, -out3.z);
				if (v.Crystals)
				{
					const float tall = rng.In(0.3f, 0.6f) + 1.5f * centre * rng.In(0.3f, 1.0f), r = tall * rng.In(0.13f, 0.19f);
					const glm::vec3 axis = glm::normalize(o + 0.55f * rng.Dir() + glm::vec3(0.0f, 0.55f, 0.0f));
					const glm::vec3 x = glm::normalize(glm::cross(axis, glm::vec3(0.31f, 0.12f, 0.94f)));
					m.Append(MineCrystal(static_cast<unsigned>(k) + 100u * static_cast<unsigned>(i), r, tall), glm::mat4(glm::vec4(x, 0), glm::vec4(axis, 0), glm::vec4(glm::cross(x, axis), 0), glm::vec4(w - axis * (0.12f * tall), 1)));
				}
				else
				{
					const float size = rng.In(0.05f, 0.13f) + 0.3f * centre * rng.U() * rng.U();
					glm::mat4 at(1.0f);
					at[3] = glm::vec4(w + o * (0.12f * size), 1.0f);
					(k % 7 == 3 && !ore.With.empty() ? Of(out, ore.With, static_cast<int>(i)) : m).Append(MineLump(static_cast<unsigned>(k) + 500u * static_cast<unsigned>(i + 1), size), at);
				}
			}
		}
	}

	std::vector<MineShape::Part> MineShape::Meshes(float cell) const
	{
		std::deque<Part> out;
		if (!m_Def) return {};
		RockMeshes(cell, out);
		WoodMeshes(out);
		WetMeshes(out);
		VeinMeshes(out);
		std::vector<Part> made;
		for (Part& p : out) if (!p.Mesh.Empty()) made.push_back(std::move(p));
		return made;
	}
}
