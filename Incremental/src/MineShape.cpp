#include "MineShape.h"
#include "MineParts.h"
#include "GB/Core/Jobs.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace GB::Incremental
{
	using namespace MineParts;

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
		m_Way.Set(def.Way);
		m_Deck.Set(def.Deck);
		m_BarrierS = m_Track.Nearest(def.Barriers.front().At);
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
				if (glm::length(c) < (h.Half < 2.0f ? 1.2f : 1.02f)) standing = false;   // (a narrow way leaves its mouth free)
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

		MakePuddles();
		PlaceLights();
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
		for (const MineDef::Outcrop& o : m_Def->Outcrops)   // rock left standing
		{
			const glm::vec3 k((q.x - o.At.x) / o.Radii.x, std::max(p.y, 0.0f) / o.Tall, (q.y - o.At.y) / o.Radii.y);
			const float in = (1.0f - glm::length(k)) * std::min(o.Radii.x, o.Radii.y);
			r = -SmoothMin(-r, -in, 0.6f);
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
		const float in = 0.5f * big + 1.1f * (block - 0.55f) + 0.42f * (small - 0.5f) + 0.1f * fine;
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
		for (size_t i = 0; i < m_Def->Barriers.size(); ++i)
		{
			if (open.Gone(i)) continue;
			const MineDef::Barrier& b = m_Def->Barriers[i];
			const float a = b.Face * kPi / 180.0f;
			const glm::vec2 q = p - b.At;
			// (a ridge: from either side one stands before it)
			const float past = 2.2f - std::abs(glm::dot(q, glm::vec2(std::sin(a), std::cos(a))) - 1.5f);
			if (past > 0.0f && std::abs(glm::dot(q, glm::vec2(std::cos(a), -std::sin(a)))) < b.Half + 1.6f) g += kSteep * past;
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

	void MineShape::Solids(std::vector<SolidObstacle>& out, const MineOpenings& open) const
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
		for (const MineDef::Arch& g : m_Def->Arches)
			for (const float side : { -1.0f, 1.0f }) post(g.At + glm::vec2(std::cos(g.Face * kPi / 180.0f), -std::sin(g.Face * kPi / 180.0f)) * (side * (g.Half + 0.02f)), 0.55f * g.Thick, g.Spring + 0.5f);
		for (const glm::vec2& p : DeckPosts()) post(p, 0.12f, m_Def->DeckHeight - 0.2f);
		for (const MineDef::Pile& p : m_Def->Piles) if (p.Size.x > 0.4f || p.Blocks) post(p.At, 0.75f * p.Size.x, p.Size.y);
		if (const MineDef::SaleBox& b = m_Def->Box; open.Box && !b.Element.empty())
		{
			const glm::vec3 w = World(b.At);
			SolidObstacle s;
			s.Center = { w.x, w.z };
			s.HalfSize = { b.Solid.x, b.Solid.y };
			s.Yaw = b.Yaw * kPi / 180.0f;
			s.Bottom = -0.3f;
			s.Top = b.Solid.z;
			out.push_back(s);
		}
		for (const MineDef::Prop& p : m_Def->Props)
		{
			if (p.Solid.z <= 0.0f || !open.Restored(p.Section) || (p.Until >= 0 && open.Restored(p.Until))) continue;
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

	MeshData MineShard(unsigned seed, float size)
	{
		Rng rng{ seed * 6151u + 29u };
		std::vector<glm::vec4> planes;
		for (int tries = 0; planes.size() < 13 && tries < 400; ++tries)
		{
			const glm::vec3 n = rng.Dir();   // (no two of them nearly the same face)
			if (std::none_of(planes.begin(), planes.end(), [&](const glm::vec4& o) { return glm::dot(glm::vec3(o), n) > 0.72f; })) planes.emplace_back(n, rng.In(0.55f, 0.9f));
		}
		for (int k = 0; k < 6; ++k) { glm::vec3 n(0.0f); n[k / 2] = k % 2 ? 1.0f : -1.0f; planes.emplace_back(n, 1.15f); }
		const glm::vec3 shape = size * glm::vec3(rng.In(0.75f, 1.05f), rng.In(0.85f, 1.35f), rng.In(0.7f, 1.0f));
		MeshData m;
		for (size_t i = 0; i < planes.size(); ++i)
		{
			const glm::vec3 n(planes[i]), u = glm::normalize(glm::cross(n, std::abs(n.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0))), v = glm::cross(n, u);
			std::vector<glm::vec3> poly;
			for (const glm::vec2& c : { glm::vec2(-3, -3), glm::vec2(3, -3), glm::vec2(3, 3), glm::vec2(-3, 3) }) poly.push_back(n * planes[i].w + u * c.x + v * c.y);
			for (size_t j = 0; j < planes.size() && poly.size() > 2; ++j)
			{
				if (j == i) continue;
				std::vector<glm::vec3> kept;
				for (size_t k = 0; k < poly.size(); ++k)
				{
					const glm::vec3& a = poly[k], & b = poly[(k + 1) % poly.size()];
					const float da = glm::dot(a, glm::vec3(planes[j])) - planes[j].w, db = glm::dot(b, glm::vec3(planes[j])) - planes[j].w;
					if (da <= 0.0f) kept.push_back(a);
					if ((da < 0.0f && db > 0.0f) || (da > 0.0f && db < 0.0f)) kept.push_back(a + (b - a) * (da / (da - db)));
				}
				poly = std::move(kept);
			}
			if (poly.size() < 3) continue;
			const glm::vec3 out = glm::normalize(n / shape);
			const glm::vec2 shift(rng.U(), rng.U());
			const uint32_t base = static_cast<uint32_t>(m.Vertices.size());
			for (const glm::vec3& p : poly) m.Vertices.push_back({ p * shape, out, glm::vec2(glm::dot(p, u), glm::dot(p, v)) * size + shift, glm::vec4(1, 0, 0, 1) });
			for (uint32_t k = 1; k + 1 < poly.size(); ++k) for (const uint32_t x : { 0u, k, k + 1 }) m.Indices.push_back(base + x);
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
		const float first = 6.0f * static_cast<float>(seed % 3);
		const auto face = [&](const std::vector<glm::vec3>& p, const std::vector<glm::vec2>& uv)
		{
			glm::vec3 n = glm::normalize(glm::cross(p[1] - p[0], p[2] - p[0]));
			const glm::vec3 mid = (p[0] + p[1] + p[2]) / 3.0f;
			const bool turn = glm::dot(n, glm::vec3(mid.x, 0.2f * radius, mid.z)) < 0.0f;
			if (turn) n = -n;
			const uint32_t base = static_cast<uint32_t>(m.Vertices.size());
			for (size_t k = 0; k < p.size(); ++k) m.Vertices.push_back({ p[k], n, uv[k], glm::vec4(1, 0, 0, 1) });
			for (uint32_t k = 1; k + 1 < p.size(); ++k)
				for (const uint32_t i : { 0u, turn ? k + 1 : k, turn ? k : k + 1 }) m.Indices.push_back(base + i);
		};
		for (int k = 0; k < 6; ++k)
		{
			const float a = shoulder * rng.In(0.94f, 1.06f);
			const float u = (first + static_cast<float>(k)) / 18.0f, w = 1.0f / 18.0f;
			face({ ring(k, 0.0f, 0.94f), ring(k + 1, 0.0f, 0.94f), ring(k + 1, a, 1.0f), ring(k, a, 1.0f) }, { { u, 0.01f }, { u + w, 0.01f }, { u + w, 0.75f }, { u, 0.75f } });
			face({ ring(k, a, 1.0f), ring(k + 1, a, 1.0f), tip }, { { u, 0.75f }, { u + w, 0.75f }, { u + 0.5f * w, 0.99f } });
		}
		m.ComputeTangents();
		return m;
	}

	MeshData MineHeap(unsigned seed, glm::vec2 half, float rise, int count, float size, bool shards)
	{
		Rng rng{ seed * 31u + 7u };
		MeshData m;
		for (int i = 0; i < count; ++i)
		{
			const glm::vec2 q(rng.In(-1, 1), rng.In(-1, 1));
			const float y = rise * (1.0f - 0.75f * std::max(q.x * q.x, q.y * q.y)) * rng.In(0.75f, 1.0f);
			glm::mat4 t(1.0f);
			t[3] = glm::vec4(q.x * half.x, y, q.y * half.y, 1.0f);
			m.Append((shards ? MineShard : MineLump)(seed * 100u + static_cast<unsigned>(i), size * rng.In(0.75f, 1.25f)), t);
		}
		return m;
	}

	MineShape::Field MineShape::RockMeshes(float cell, std::deque<Part>& out) const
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
		std::string last;
		int lastRow = 0;
		MeshData* into = nullptr;
		for (const auto& t : tris)
		{
			const glm::vec3 mid = (points[t[0]] + points[t[1]] + points[t[2]]) / 3.0f;
			glm::vec3 g = glm::cross(points[t[1]] - points[t[0]], points[t[2]] - points[t[0]]);
			if (glm::length(g) < 1e-10f) continue;
			g = glm::normalize(g);
			std::string material = "mine_rock";
			const float ground = Floor({ mid.x, mid.z });
			if (mid.y < ground + 0.14f && std::abs(g.y) > 0.55f && Rock({ mid.x, 0.3f, mid.z }) < -0.4f) continue;   // (the floor has a finer mesh of its own, FloorMeshes; at the foot of the walls both, or one sees out under them)
			if (material == "mine_rock" && mid.y > 4.6f + 1.3f * Noise(mid * 0.5f, d.Seed + 78u)) material = "mine_rock_high";   // (bigger grain far overhead: it does not repeat)
			glm::vec3 round(0.0f);
			for (const uint32_t i : t) round += normal[i] / std::max(glm::length(normal[i]), 1e-9f);
			round = glm::normalize(round + 1.2f * g + glm::vec3(1e-6f));
			// mapped from the nearest of thirteen directions (the axes and what lies between them): from three alone the picture runs on the slopes
			glm::ivec3 from(0, 1, 0);
			float best = -1.0f;
			for (int z = -1; z <= 1; ++z) for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x)
			{
				if (x == 0 && y == 0 && z == 0) continue;
				const float c = glm::dot(round, glm::normalize(glm::vec3(x, y, z)));
				if (c > best) { best = c; from = { x, y, z }; }
			}
			const glm::vec3 out3 = glm::normalize(glm::vec3(from)), u = glm::normalize(std::abs(from.x) + std::abs(from.z) > 0 ? glm::vec3(out3.z, 0.0f, -out3.x) : glm::vec3(1, 0, 0)), v = glm::cross(out3, u);
			const glm::vec2 shift = glm::vec2(from.x * 0.37f + from.y * 0.61f, from.z * 0.43f + from.y * 0.29f);
			// round a vein the clay is cut finer than the rock's facets: its edge is ragged, not a saw
			std::vector<std::array<glm::vec3, 6>> pieces{ { points[t[0]], points[t[1]], points[t[2]], normal[t[0]], normal[t[1]], normal[t[2]] } };
			const Clay* near = nullptr;
			for (const Clay& c : clay) if (glm::length(mid - c.At) < 1.6f * c.Reach && (!near || glm::length(mid - c.At) / c.Reach < glm::length(mid - near->At) / near->Reach)) near = &c;
			const auto edge = [&](const std::array<glm::vec3, 6>& q)   // < 0 in the clay
			{
				const glm::vec3 c = (q[0] + q[1] + q[2]) / 3.0f;
				return glm::length(c - near->At) / near->Reach + 0.45f * Noise(c * 1.7f, d.Seed + 77u) + 0.28f * Noise(c * 5.5f, d.Seed + 76u) + 0.10f * Noise(c * 17.0f, d.Seed + 75u) - 0.86f;
			};
			for (int cut = 0; near && cut < 4; ++cut)
			{
				std::vector<std::array<glm::vec3, 6>> next;
				for (const auto& q : pieces)
				{
					if (cut > 1 && std::abs(edge(q)) > (cut == 2 ? 0.12f : 0.06f)) { next.push_back(q); continue; }
					const glm::vec3 ab = 0.5f * (q[0] + q[1]), bc = 0.5f * (q[1] + q[2]), ca = 0.5f * (q[2] + q[0]), nab = q[3] + q[4], nbc = q[4] + q[5], nca = q[5] + q[3];
					next.push_back({ q[0], ab, ca, q[3], nab, nca }); next.push_back({ ab, q[1], bc, nab, q[4], nbc }); next.push_back({ ca, bc, q[2], nca, nbc, q[5] }); next.push_back({ ab, bc, ca, nab, nbc, nca });
				}
				pieces = std::move(next);
			}
			const int row = -200 - static_cast<int>((mid.z - m_Min.y) / 12.0f);   // (in stretches: those out of sight are not drawn)
			for (const auto& q : pieces)
			{
				std::string of = material;
				if (near && edge(q) < 0.0f) of = near->Material;
				if (of != last || row != lastRow) { into = &Of(out, of, row); last = of; lastRow = row; }
				MeshData& m = *into;
				for (const int k : { 0, 2, 1 })
				{
					const glm::vec3& p = q[static_cast<size_t>(k)];
					const glm::vec3& r = q[static_cast<size_t>(k) + 3];
					const glm::vec3 nn = glm::normalize((glm::length(r) > 1e-9f ? glm::normalize(r) : g) * 0.45f + g * 0.55f);
					m.Indices.push_back(static_cast<uint32_t>(m.Vertices.size()));
					m.Vertices.push_back({ World({ p.x, p.z }, p.y), glm::vec3(nn.x, nn.y, -nn.z), glm::vec2(glm::dot(p, u), -glm::dot(p, v)) + shift, glm::vec4(1, 0, 0, 1) });
				}
			}
		}
		for (Part& p : out) if (p.Mesh.Vertices.size() > 0) p.Mesh.ComputeTangents();
		return { lo, n, cell, std::move(f) };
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

		// the wedges: from a timber (plan, height) outwards (across, up) to the rock it holds, and a little into it
		Rng split{ d.Seed * 1451u + 7u };   // (their own chance: the rest stays as it was)
		const auto wedge = [&](glm::vec2 at, float h, glm::vec2 across, float up, float thick, const glm::vec3& along)
		{
			float air = 0.0f;
			while (air < 2.4f && Rock({ at.x + across.x * air, h + up * air, at.y + across.y * air }) <= 0.0f) air += 0.05f;
			if (air < 0.12f || air >= 2.4f) return;
			Timber(Of(out, "mine_timber"), World(at - across * 0.06f, h - up * 0.06f), World(at + across * (air + 0.18f), h + up * (air + 0.18f)), thick, thick, along, split);
		};
		for (const Frame& f : m_Frames)
			for (const float s : { -0.55f, 0.5f }) wedge(f.At + right(f.Dir) * (s * f.Half), f.Cap + f.Thick, glm::vec2(0.0f), 1.0f, 0.62f * f.Thick, w3(f.Dir));
		// the rings at the tunnels' mouths: posts, the arch in pieces cut to it with an iron plate over each joint, a tie across its foot at each side
		for (const MineDef::Arch& g : d.Arches)
		{
			MeshData& wood = Of(out, "mine_timber");
			MeshData& iron = Of(out, "mine_iron_work");
			const float a = g.Face * kPi / 180.0f;
			const glm::vec2 f(std::sin(a), std::cos(a)), r = right(f);
			const glm::vec3 along = w3(f), side = w3(r);
			const auto on = [&](float b, float radius) { return World(g.At + r * (radius * std::cos(b)), g.Spring + radius * std::sin(b)); };
			for (const float s : { -1.0f, 1.0f })
			{
				Timber(wood, World(g.At + r * (s * (g.Half + 0.05f)), -0.25f), World(g.At + r * (s * g.Half), g.Spring + 0.1f), g.Thick * 1.15f, g.Thick * 1.1f, side, rng);
				Beam(iron, World(g.At + r * (s * (g.Half + 0.01f)), g.Spring - 0.12f), World(g.At + r * (s * (g.Half + 0.01f)), g.Spring + 0.0f), g.Thick * 1.2f, g.Thick * 1.16f, side, rng);
			}
			const int n = 7;
			for (int k = 0; k < n; ++k)
			{
				const float b0 = kPi * static_cast<float>(k) / static_cast<float>(n), b1 = kPi * static_cast<float>(k + 1) / static_cast<float>(n), over = 0.022f;
				Timber(wood, on(b0 - over, g.Half + 0.02f), on(b1 + over, g.Half + 0.02f), g.Thick, g.Thick * 1.05f, along, rng);
				if (k > 0) wedge(g.At + r * (std::cos(b0) * (g.Half + 0.5f * g.Thick)), g.Spring + std::sin(b0) * (g.Half + 0.5f * g.Thick), r * std::cos(b0), std::sin(b0), 0.55f * g.Thick, along);
				if (k > 0) Beam(iron, on(b0 - 0.05f, g.Half + 0.01f), on(b0 + 0.05f, g.Half + 0.01f), g.Thick * 1.06f, g.Thick * 1.1f, along, rng);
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
		if (m_Way.Length() > 2.0f) rails(m_Way, m_Def->Switch.S + 0.6f, m_Way.Length());
		else if (m_Branch.Length() > 2.0f) rails(m_Branch, 0.6f, m_Branch.Length());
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

		// what closes the ways: planks across and props leaning before the gallery; broken rock
		for (size_t i = 0; i < d.Barriers.size(); ++i)
		{
			const MineDef::Barrier& b = d.Barriers[i];
			const int id = static_cast<int>(i);
			const float a = b.Face * kPi / 180.0f;
			const glm::vec2 f(std::sin(a), std::cos(a)), r = right(f);
			if (b.Planks)
			{
				MeshData& wood = Of(out, "mine_plank", -1, id);
				for (int k = 0; k < 6; ++k)
				{
					const float y = 0.35f + 0.42f * static_cast<float>(k), tilt = rng.In(-0.28f, 0.28f);
					Beam(wood, World(b.At - r * b.Half, y - tilt), World(b.At + r * b.Half, y + tilt), 0.045f, 0.24f, w3(f), rng);
				}
				for (const float k : { -1.3f, 0.1f, 1.4f }) Beam(wood, World(b.At + r * k + f * 0.1f, -0.1f), World(b.At + r * (k + 0.1f) + f * 0.1f, 2.7f), 0.2f, 0.1f, w3(r), rng);
			}
			MeshData& stone = Of(out, "mine_rubble", -1, id);
			for (int k = 0; k < 150; ++k)
			{
				// (a slope of broken rock up to the roof, higher the further in; the big ones below)
				const float across = rng.In(-1.0f, 1.0f), deep = rng.In(0.3f, 3.4f), up1 = rng.U(), size = rng.In(0.16f, 0.62f) * (1.15f - 0.55f * up1);
				glm::mat4 t = glm::rotate(glm::mat4(1.0f), rng.In(0.0f, 6.28f), rng.Dir());
				t[3] = glm::vec4(World(b.At + r * (across * (b.Half + 0.35f)) + f * deep, std::min(3.6f, 1.5f * std::min(deep, 3.6f - deep) + 0.3f) * up1), 1.0f);
				stone.Append(MineLump(900u + 200u * static_cast<unsigned>(i) + static_cast<unsigned>(k), size), t);
			}
		}
	}

	// What lies about each stretch until it is restored: heaps come down from the roof, timbers across, props out of true, planks.
	void MineShape::RuinMeshes(std::deque<Part>& out) const
	{
		unsigned n = 0;
		for (const MineDef::Ruin& u : m_Def->Ruins)
		{
			Rng rng{ m_Def->Seed * 401u + 7919u * ++n };
			const float a = u.Yaw * kPi / 180.0f;
			const glm::vec2 f(std::sin(a), std::cos(a)), r(f.y, -f.x);
			const glm::vec3 side(r.x, 0.0f, -r.y), up(0, 1, 0);
			MeshData& wood = Of(out, "mine_timber", -1, -1, u.Section);
			const float floor = Floor(u.At);
			const auto heap = [&](glm::vec2 at, float reach, int count, float big)
			{
				MeshData& stone = Of(out, "mine_rubble", -1, -1, u.Section);
				for (int k = 0; k < count; ++k)
				{
					const float t = std::sqrt(rng.U()), b = rng.In(0.0f, 2.0f * kPi), size = big * rng.In(0.25f, 1.0f) * (1.15f - 0.6f * t);
					glm::mat4 m = glm::rotate(glm::mat4(1.0f), rng.In(0.0f, 6.28f), rng.Dir());
					m[3] = glm::vec4(World(at + reach * t * glm::vec2(std::cos(b), std::sin(b)), floor + 0.3f * size + 0.55f * reach * (1.0f - t) * rng.U()), 1.0f);
					stone.Append(MineLump(2400u + 131u * n + static_cast<unsigned>(k), size), m);
				}
			};
			if (u.Kind == "rubble") heap(u.At, u.Size, 34 + static_cast<int>(26.0f * u.Size), 0.24f * std::sqrt(u.Size));
			else if (u.Kind == "beams")
			{
				// a cap come down on one end, two more over it, and what came with them
				const glm::vec2 l = u.At - r * (0.5f * u.Size), h = u.At + r * (0.5f * u.Size);
				Timber(wood, World(l, floor + 0.12f), World(h, floor + 0.55f * u.Size), 0.26f, 0.26f, up, rng);
				Timber(wood, World(l - f * 0.5f, floor + 0.1f), World(h + f * 0.7f, floor + 0.22f), 0.2f, 0.22f, up, rng);
				Beam(wood, World(l + f * 0.8f, floor + 0.05f), World(h - f * 0.3f, floor + 0.32f * u.Size), 0.24f, 0.05f, up, rng);
				heap(h, 0.3f * u.Size, 24, 0.2f);
			}
			else if (u.Kind == "post") Timber(wood, World(u.At, floor - 0.1f), World(u.At + r * (0.32f * u.Size), floor + u.Size), 0.18f, 0.18f, side, rng);
			else if (u.Kind == "planks")
				for (int k = 0; k < 5; ++k)
				{
					const glm::vec2 c = u.At + u.Size * glm::vec2(rng.In(-0.4f, 0.4f), rng.In(-0.4f, 0.4f)), w = glm::vec2(std::cos(a + rng.In(-0.7f, 0.7f)), std::sin(a + rng.In(-0.7f, 0.7f))) * (0.5f * u.Size * rng.In(0.6f, 1.0f));
					Beam(Of(out, "mine_plank", -1, -1, u.Section), World(c - w, floor + 0.05f + 0.04f * static_cast<float>(k)), World(c + w, floor + 0.05f + rng.In(0.0f, 0.22f)), 0.22f, 0.04f, up, rng);
				}
		}
	}

	// Ivy, let down from the skylight and in at the mouth.
	void MineShape::IvyMeshes(std::deque<Part>& out) const
	{
		const MineDef& d = *m_Def;
		Rng rng{ d.Seed * 53u + 9u };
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
		ivy.ComputeTangents();
	}

	void MineShape::VeinMeshes(const Field& field, std::deque<Part>& out) const
	{
		for (size_t i = 0; i < m_Def->Veins.size() + m_Def->Clusters.size(); ++i)
		{
			const bool seen = i >= m_Def->Veins.size();   // (crystals only seen: part of the rock)
			const MineDef::Vein& v = seen ? m_Def->Clusters[i - m_Def->Veins.size()] : m_Def->Veins[i];
			const int id = seen ? -1 : static_cast<int>(i);
			const MineDef::Ore& ore = m_Def->Ores.at(v.Resource);
			Rng rng{ m_Def->Seed * 131u + 1009u * static_cast<uint32_t>(i) };
			MeshData& m = Of(out, ore.Material, id);
			const float a = v.Face * kPi / 180.0f;
			const glm::vec3 dir(std::sin(a), 0.0f, std::cos(a)), side(std::cos(a), 0.0f, -std::sin(a)), from(v.At.x, v.Height, v.At.y);
			// (the light does not get in between them: dark at their root, whole at their tips)
			const auto put = [&](MeshData& into, const MeshData& piece, const glm::mat4& at, const glm::vec3& root, const glm::vec3& out3, float deep, float dark)
			{
				const size_t first = into.Vertices.size();
				into.Append(piece, at);
				for (size_t k = first; k < into.Vertices.size(); ++k) into.Vertices[k].Tangent.w *= dark + (1.0f - dark) * Smooth(0.0f, deep, glm::dot(into.Vertices[k].Position - root, out3));
			};
			const auto wall = [&](glm::vec2 q, glm::vec3& at, glm::vec3& out3, float lean)
			{
				const glm::vec3 start = from + side * q.x + glm::vec3(0.0f, q.y, 0.0f);
				if (start.y < (v.Deck ? m_Def->DeckHeight : 0.0f) + 0.1f || Bore(start) > -0.1f) return false;
				glm::vec3 hit;
				if (!Cast(start, dir, 7.0f, hit)) return false;
				// (where the drawn rock is, which is its grid's: the field itself can be a hand behind it)
				float back = 0.45f;
				while (back > -0.4f && field.At(hit - dir * back) < 0.0f) back -= 0.02f;
				hit -= dir * back;
				const glm::vec3 o = glm::normalize(Inward(hit) * lean - dir * (1.0f - lean));
				at = World({ hit.x, hit.z }, hit.y);
				out3 = { o.x, o.y, -o.z };
				return true;
			};
			glm::vec3 w, o;
			if (v.Crystals)
			{
				// a cluster: a few great prisms fanning out of its heart, smaller ones round their feet, a crust of points between
				const glm::vec3 across(side.x, side.y, -side.z);
				MeshData& clear = Of(out, ore.Clear.empty() ? ore.Material : ore.Clear, id);
				MeshData& crust = Of(out, ore.Loose.empty() ? ore.Material : ore.Loose, id);
				for (int k = 0; k < 330; ++k)
				{
					const bool great = k < 7, middle = !great && k < 46;
					const float t = great ? (static_cast<float>(k) + 0.5f) / 7.0f : rng.U(), angle = great ? 2.4f * static_cast<float>(k) + 0.9f : rng.In(0.0f, 2.0f * kPi);
					const float r = great ? 0.36f * std::sqrt(t) : middle ? rng.In(0.25f, 0.8f) : 0.9f * std::sqrt(rng.U());
					const glm::vec2 q = v.Size * 0.62f * r * glm::vec2(std::cos(angle), std::sin(angle)) + glm::vec2(0.0f, -0.12f * v.Size.y);
					if (!wall(q, w, o, 0.35f)) continue;
					if (k >= 170) { const float size = rng.In(0.03f, 0.11f) * (1.3f - 0.6f * r); put(crust, MineShard(700u + static_cast<unsigned>(k), size), glm::translate(glm::mat4(1.0f), w + o * (0.2f * size)), w, o, 1.2f * size, 0.45f); continue; }
					const float tall = great ? rng.In(1.0f, 1.25f) * (1.6f - 0.75f * t) : middle ? rng.In(0.38f, 0.72f) : rng.In(0.12f, 0.3f), thick = tall * (great ? rng.In(0.125f, 0.16f) : rng.In(0.15f, 0.21f));
					const glm::vec3 axis = glm::normalize(o * 0.75f + glm::vec3(0.0f, 0.62f, 0.0f) + (great ? 1.0f : 1.15f) * r * (across * std::cos(angle) + glm::vec3(0.0f, 0.8f * std::sin(angle), 0.0f)) + 0.16f * rng.Dir());
					const glm::vec3 x = glm::normalize(glm::cross(axis, glm::vec3(0.31f, 0.12f, 0.94f)));
					put(great ? clear : m, MineCrystal(static_cast<unsigned>(k) + 100u * static_cast<unsigned>(i), thick, tall), glm::mat4(glm::vec4(x, 0), glm::vec4(axis, 0), glm::vec4(glm::cross(x, axis), 0), glm::vec4(w - axis * ((great ? 0.12f : 0.26f) * tall), 1)), w, axis, 0.5f * tall, 0.4f);
				}
				continue;
			}
			// a seam: broken pieces packed along a slanting, winding line, the big ones in its middle, crumbs beyond; the other mineral in a patch of its own
			const float slant = rng.In(0.35f, 0.75f) * (rng.U() < 0.5f ? -1.0f : 1.0f), bend = rng.In(0.0f, 6.0f);
			const int count = ore.Shards ? 620 : 340;
			for (int k = 0; k < count; ++k)
			{
				const bool other = k % 6 == 5 && !ore.With.empty(), crumb = k % 9 == 4;
				const float t = rng.In(-1.0f, 1.0f), off = (crumb ? 0.55f : ore.Shards ? 0.20f : 0.34f) * rng.N(), swell = 0.55f + 0.6f * (0.5f + 0.5f * std::sin(3.1f * t + bend));
				glm::vec2 q(v.Size.x * (0.8f * slant * t + 0.16f * std::sin(4.0f * t + bend) + off * swell), v.Size.y * t);
				if (other) q = glm::vec2(v.Size.x * ((slant > 0.0f ? -0.55f : 0.55f) + 0.24f * rng.N()), v.Size.y * (0.35f + 0.33f * rng.N()));
				if (!wall(q, w, o, 0.6f)) continue;
				const float centre = std::max(0.0f, 1.0f - std::abs(off) * 2.2f) * (1.0f - 0.55f * std::abs(t));
				const float size = crumb || other ? rng.In(0.03f, 0.13f) : ore.Shards ? rng.In(0.06f, 0.14f) + 0.30f * centre * rng.U() : rng.In(0.05f, 0.13f) + 0.36f * centre * rng.U() * rng.U();
				const unsigned seed = static_cast<unsigned>(k) + 500u * static_cast<unsigned>(i + 1);
				glm::mat4 at = glm::rotate(glm::mat4(1.0f), rng.In(0.0f, 6.28f), rng.Dir());
				at[3] = glm::vec4(w + o * ((ore.Shards ? 0.05f + 0.30f * centre * rng.U() : -0.12f) * size), 1.0f);
				put(other ? Of(out, ore.With, id) : m, ore.Shards || other ? MineShard(seed, size) : MineLump(seed, size), at, w - o * (0.2f * size), o, 1.1f * size, 0.22f);
			}
		}
	}

	std::vector<MineShape::Part> MineShape::Meshes(float cell, LightGrid* grid) const
	{
		std::deque<Part> out;
		if (!m_Def) return {};
		const Field field = RockMeshes(cell, out);
		WoodMeshes(out);
		FloorMeshes(out);
		RuinMeshes(out);
		IvyMeshes(out);
		VeinMeshes(field, out);
		std::vector<Part> made;
		for (Part& p : out) if (!p.Mesh.Empty()) made.push_back(std::move(p));
		LightGrid lights = BakeLight(field, made);
		Relight(lights, made, std::vector<float>(m_Lights.size(), 1.0f));
		if (grid) *grid = std::move(lights);
		return made;
	}
}
