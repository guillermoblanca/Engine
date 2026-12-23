#include "IslandShape.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <queue>

namespace GB::Incremental
{
	namespace
	{
		float Smooth(float e0, float e1, float x)
		{
			if (e1 == e0) return x < e0 ? 0.0f : 1.0f;
			const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}

		float Hash01(unsigned n)
		{
			n = (n << 13u) ^ n;
			n = n * (n * n * 15731u + 789221u) + 1376312589u;
			return static_cast<float>(n & 0x7fffffffu) / 2147483647.0f;
		}

		// A small bump field (value noise on a grid of `cell` metres), in [-1, 1].
		float Bumps(float x, float z, float cell, unsigned seed)
		{
			const float fx = x / cell, fz = z / cell;
			const int ix = static_cast<int>(std::floor(fx)), iz = static_cast<int>(std::floor(fz));
			const float tx = fx - static_cast<float>(ix), tz = fz - static_cast<float>(iz);
			auto v = [&](int a, int b) { return Hash01(static_cast<unsigned>(a * 73856093) ^ static_cast<unsigned>(b * 19349663) ^ (seed * 83492791u)) * 2.0f - 1.0f; };
			const float sx = tx * tx * (3.0f - 2.0f * tx), sz = tz * tz * (3.0f - 2.0f * tz);
			const float a = v(ix, iz) + (v(ix + 1, iz) - v(ix, iz)) * sx;
			const float b = v(ix, iz + 1) + (v(ix + 1, iz + 1) - v(ix, iz + 1)) * sx;
			return a + (b - a) * sz;
		}

		// Distance from p to the segment ab, and where along it (0..1).
		float SegmentDistance(glm::vec2 p, glm::vec2 a, glm::vec2 b, float& t)
		{
			const glm::vec2 ab = b - a;
			const float len2 = glm::dot(ab, ab);
			t = len2 > 0.0f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
			return glm::length(p - (a + ab * t));
		}

		float ZoneInside(const Zone& z, glm::vec2 p) { return z.Inside(p); }

		// The zones from the lowest to the highest: the higher shelf wins where two meet (its cliff stands over the lower one).
		std::vector<const Zone*> ByHeight(const IslandDesc& desc)
		{
			std::vector<const Zone*> zones;
			for (const Zone& z : desc.Zones) zones.push_back(&z);
			// the shelves of the ellipses first (they share the island out among them), the terraces (rect) after, laid over them
			std::stable_sort(zones.begin(), zones.end(), [](const Zone* a, const Zone* b) { if (a->Rect != b->Rect) return b->Rect; return std::max(a->Height, a->Height2) < std::max(b->Height, b->Height2); });
			return zones;
		}

		float PlanHeight(const IslandDesc& desc, const std::vector<const Zone*>& zones, glm::vec2 p)
		{
			// terraces: every point belongs to the zone it lies deepest in (or nearest to), so the island is a set of shelves; where two shelves
			// meet, the step between them spans the narrower of their edges: a step of a metre or more over an edge of 2 m or less is a cliff
			// the player cannot climb (the engine walks up to ~40 degrees), a smaller one is a gentle rise. The paths carve their ramps through.
			const Zone* first = nullptr;
			const Zone* second = nullptr;
			float d1 = -1e9f, d2 = -1e9f;
			for (const Zone* z : zones)
			{
				if (z->Rect) continue;
				const float d = ZoneInside(*z, p);
				if (d > d1) { second = first; d2 = d1; first = z; d1 = d; }
				else if (d > d2) { second = z; d2 = d; }
			}
			float h = first->HeightAt(p);
			if (second)
			{
				// metres from the boundary: d1 - d2 over its gradient. Between two zones it grows about 2 m per metre, but beside both of them
				// (two shelves seen from the same flank) it grows slowly, and taken raw it would spread the step into a walkable ramp
				const float e = 0.25f;
				auto gap = [&](glm::vec2 q) { return ZoneInside(*first, q) - ZoneInside(*second, q); };
				const glm::vec2 grad{ (gap(p + glm::vec2(e, 0.0f)) - gap(p - glm::vec2(e, 0.0f))) / (2.0f * e), (gap(p + glm::vec2(0.0f, e)) - gap(p - glm::vec2(0.0f, e))) / (2.0f * e) };
				const float across = (d1 - d2) / std::max(glm::length(grad), 0.25f);
				const float edge = std::min(first->Edge, second->Edge);
				const float t = 0.5f + 0.5f * Smooth(0.0f, edge * 0.5f, across);
				h = second->HeightAt(p) + (h - second->HeightAt(p)) * t;
			}
			// the terraces (plan-isla-referencia phase 1), lowest first: a flat platform over whatever the shelves do, its rim a wall over
			// Edge metres outside its outline (the paths carve their steps through it below)
			float rough = first->Rough;
			for (const Zone* z : zones)
			{
				if (!z->Rect) continue;
				const float w = Smooth(z->Edge, 0.0f, -ZoneInside(*z, p));
				if (w <= 0.0f) continue;
				h += (z->HeightAt(p) - h) * w;
				rough += (z->Rough - rough) * w;
			}
			// small unevenness, none on the paths
			float pathH = 0.0f;
			const float path = PathInfluence(desc, p, &pathH);
			h += (1.0f - path) * rough * (0.12f * Bumps(p.x, p.y, 6.0f, desc.Seed) + 0.05f * Bumps(p.x, p.y, 2.3f, desc.Seed + 7u));
			// the paths carved into it: the walked grade, whatever the shelves do
			h += (pathH - h) * path;
			// the stream's channel
			if (desc.Stream.size() >= 2)
			{
				float d = 1e9f, t = 0.0f;
				for (size_t i = 1; i < desc.Stream.size(); ++i) d = std::min(d, SegmentDistance(p, desc.Stream[i - 1], desc.Stream[i], t));
				const float half = desc.StreamWidth * 0.5f;
				// a path crosses it on a ford level with the path (map v3: the bridge of the vega)
				if (desc.StreamWater.empty()) h -= desc.StreamDepth * Smooth(half + 0.9f, half * 0.4f, d) * (1.0f - path);
			}

			// the coast: beaches where a zone says so, cliffs elsewhere
			float beach = 0.0f, shoal = 0.0f;   // shoal: the sandy shelf off a beach, fading out wide so its edge draws no line in the water
			for (const Zone* z : zones)   // (the terraces may be beaches too)
				if (z->Beach)
				{
					beach = std::max(beach, Smooth(desc.BeachWidth * 1.5f, 0.0f, z->Outside(p)));
					shoal = std::max(shoal, z->Shoal * Smooth(desc.BeachWidth * 6.0f, 0.0f, z->Outside(p)));
				}
			// (RaggedCoast: a cliff coast reaches farther out in noses and notches; the beaches and the paths keep their line)
			const float ragged = desc.RaggedCoast ? (1.0f - beach) * (1.0f - path) : 0.0f;
			float dc = CoastDistance(desc, p);
			if (ragged > 0.0f) dc += ragged * std::max(1.8f - 1.4f * Bumps(p.x, p.y, 5.0f, desc.Seed + 71u) - 0.9f * Bumps(p.x, p.y, 2.0f, desc.Seed + 73u), 0.0f);
			const float sea = desc.SeaLevel;
			if (ragged > 0.0f && dc >= 0.0f)
			{
				// three uneven ledges down the sea cliff instead of one smooth curve
				const float u = std::clamp(dc / 5.0f, 0.0f, 1.0f), k = std::floor(u * 3.0f), f = u * 3.0f - k;
				const float stepped = std::min((k + Smooth(0.25f, 0.75f, f)) / 3.0f, 1.0f);
				const float ledges = sea + 0.04f + (std::max(h, sea) - sea) * stepped + (1.0f - u) * 0.6f * Bumps(p.x, p.y, 1.7f, desc.Seed + 77u);
				const float smooth = sea + 0.04f + (std::max(h, sea) - sea) * Smooth(0.0f, desc.Cliff, dc);
				// (never under the coast as island.json draws it: the walls that close a zone by the sea, the lighthouse on its rocks)
				const float width = desc.Cliff + (desc.BeachWidth - desc.Cliff) * beach, line = CoastDistance(desc, p);
				const float drawn = line >= 0.0f ? sea + 0.04f + (std::max(h, sea) - sea) * Smooth(0.0f, width, line) : -1e9f;
				return std::max(smooth + (ledges - smooth) * ragged, drawn);
			}
			if (dc >= 0.0f)
			{
				const float width = desc.Cliff + (desc.BeachWidth - desc.Cliff) * beach;
				return sea + 0.04f + (std::max(h, sea) - sea) * Smooth(0.0f, width, dc);
			}
			// the sea bed: a shallow sandy shelf off the beaches, deep water at the foot of the cliffs
			const float shelf = 8.0f + 22.0f * shoal;
			// at the foot of a cliff the bed drops at once past wading depth, so the sea is the edge and nobody walks round to the closed coasts
			const float drop = 0.25f + 0.95f * (1.0f - beach);
			// (RaggedCoast: and dark water before the map ends, so its square does not show)
			const float abyss = desc.RaggedCoast ? 18.0f * Smooth(9.0f, 24.0f, -dc) : 0.0f;
			return sea + 0.04f - abyss - (sea - desc.SeaFloor) * Smooth(0.0f, shelf, -dc) - drop * Smooth(0.0f, 2.0f, -dc) + 0.12f * Bumps(p.x, p.y, 8.0f, desc.Seed + 3u);
		}
	}

	float CoastDistance(const IslandDesc& desc, glm::vec2 p)
	{
		const std::vector<glm::vec2>& c = desc.Coast;
		float d = 1e9f, t = 0.0f;
		bool inside = false;
		for (size_t i = 0, j = c.size() - 1; i < c.size(); j = i++)
		{
			d = std::min(d, SegmentDistance(p, c[j], c[i], t));
			if ((c[i].y > p.y) != (c[j].y > p.y) && p.x < (c[j].x - c[i].x) * (p.y - c[i].y) / (c[j].y - c[i].y) + c[i].x)
				inside = !inside;
		}
		float s = (inside ? d : -d) + desc.CoastWander * (0.7f * Bumps(p.x, p.y, 11.0f, desc.Seed + 51u) + 0.3f * Bumps(p.x, p.y, 4.0f, desc.Seed + 53u));
		for (const Zone& z : desc.Zones)
			if (z.Island) s = std::max(s, ZoneInside(z, p) + z.Edge);
		return s;
	}

	float PathInfluence(const IslandDesc& desc, glm::vec2 p, float* height)
	{
		// the nearest path's edge claims the point (map v3: each path has its own width, so the metres past its edge are compared, not to its
		// line); where two paths meet, the heights of the ones whose edges lie within a metre of the nearest are blended, so a junction of a
		// wide path and a narrow one has no step. Within one path the nearest segment wins (a zigzag's legs keep their own heights)
		// at a hito's pass the path goes through a gorge: no shoulder, so the shelves' cliffs stand on both sides of the rubble and the only
		// way on is through it (incremental_data walks the island to check that the closed zones stay closed)
		float narrow = 1.0f;
		for (const Feature& pass : desc.Passes) narrow = std::min(narrow, Smooth(3.0f, 9.0f, glm::length(p - pass.At)));
		float shoulder = desc.PathShoulder;
		constexpr size_t kMost = 64;   // paths blended (more are still claimed, unblended)
		constexpr float kBlend = 1.0f;
		std::array<float, kMost> pathD{}, pathH{};
		size_t count = 0;
		float bestD = 1e9f, bestH = 0.0f;
		for (const Path& path : desc.Paths)
		{
			const float half = desc.WidthOf(path) * 0.5f;
			float d = 1e9f, h = 0.0f;
			for (size_t i = 1; i < path.Points.size(); ++i)
			{
				float t = 0.0f;
				const float di = SegmentDistance(p, path.Points[i - 1].At, path.Points[i].At, t) - half;
				if (di >= d) continue;
				d = di;
				h = path.Points[i - 1].Height + (path.Points[i].Height - path.Points[i - 1].Height) * t;
			}
			if (d < bestD) { bestD = d; bestH = h; shoulder = path.Shoulder > 0.0f ? path.Shoulder : desc.PathShoulder; }
			if (count < kMost) { pathD[count] = d; pathH[count] = h; ++count; }
		}
		shoulder = std::max(shoulder * narrow, 0.25f);
		if (bestD >= shoulder + kBlend)
		{
			if (height) *height = bestH;
			return 0.0f;
		}
		float sumW = 0.0f, sumH = 0.0f;
		for (size_t k = 0; k < count; ++k)
		{
			const float w = pathD[k] <= bestD ? 1.0f : Smooth(bestD + kBlend, bestD, pathD[k]);
			sumW += w;
			sumH += w * pathH[k];
		}
		if (height) *height = sumW > 0.0f ? sumH / sumW : bestH;
		return bestD <= 0.0f ? 1.0f : Smooth(shoulder, 0.0f, bestD);
	}

	// The metres of crag over a plan point (IslandDesc::CragHeight), 0 on all the ground in use.
	float CragAt(const IslandDesc& desc, glm::vec2 p)
	{
		const float coast = CoastDistance(desc, p);
		if (coast <= 0.5f) return 0.0f;
		// (terraces: a wall, a flat to stand a pine on, the next wall; the first wall at once and steep, so nobody climbs what was closed)
		const auto tiers = [&](float in, float most, float tier)
		{
			const float rise = std::min(std::max(in - 1.2f, 0.0f) * 0.95f, most), k = std::floor(rise / tier), f = rise / tier - k;
			return std::max(tier * (k + 0.94f * Smooth(0.0f, 0.36f, f) + 0.06f * f) + 0.35f * Bumps(p.x, p.y, 3.1f, desc.Seed + 89u) * std::min(rise, 1.0f), 0.0f);
		};
		const float ragged = 1.1f * Bumps(p.x, p.y, 4.3f, desc.Seed + 81u) + 0.5f * Bumps(p.x, p.y, 1.7f, desc.Seed + 83u);
		// metres to the nearest thing in use
		float d = 1e9f, t = 0.0f;
		for (const glm::vec3& k : desc.CragKeeps) d = std::min(d, glm::length(p - glm::vec2(k)) - k.z);
		if (d <= 0.0f) return 0.0f;
		for (const Path& path : desc.Paths)
			for (size_t i = 1; i < path.Points.size(); ++i)
				d = std::min(d, SegmentDistance(p, path.Points[i - 1].At, path.Points[i].At, t) - 0.5f * desc.WidthOf(path) - desc.PathShoulder);
		for (size_t i = 1; i < desc.Stream.size(); ++i) d = std::min(d, SegmentDistance(p, desc.Stream[i - 1], desc.Stream[i], t) - desc.StreamWidth - 1.0f);
		if (!desc.StreamWater.empty()) d = std::min(d, StreamSide(desc, p) - 1.4f);
		if (d <= 0.0f) return 0.0f;
		// the cliffs set by hand, on a terrace too
		float cliff = 0.0f;
		const float uneven = 0.88f + 0.24f * Bumps(p.x, p.y, 6.0f, desc.Seed + 91u);
		for (const IslandDesc::CragBlock& c : desc.CragBlocks)
		{
			const glm::vec2 q = glm::abs(p - c.At) - c.Half;
			const float in = -(glm::length(glm::max(q, glm::vec2(0.0f))) + std::min(std::max(q.x, q.y), 0.0f));
			const float high = c.Height * uneven;   // (one wall and its flat: a second one on so small a base is a tower)
			if (in > -2.0f) cliff = std::max(cliff, tiers(1.2f + 2.4f * std::min(in + 0.5f * ragged, d + 0.3f * ragged), high, 1.02f * high));
		}
		for (const Zone& z : desc.Zones)
		{
			if (z.Beach) d = std::min(d, z.Outside(p) - 3.0f);
			else if (desc.CragFree.count(z.Id)) d = std::min(d, z.Outside(p));
			else if (z.Rect && std::min(z.Radii.x, z.Radii.y) > 2.0f) d = std::min(d, -z.Inside(p) - z.Edge - 0.8f);
			if (d <= 0.0f) return cliff;
		}
		// the island climbs from the cove: so do its crags; highest over the two coasts, where they close the view
		const float back = Smooth(10.0f, 85.0f, p.y), side = Smooth(22.0f, 48.0f, std::abs(p.x + 3.0f));
		const float most = desc.CragHeight * (0.22f + 0.48f * back + 0.30f * side * Smooth(25.0f, 60.0f, p.y)) * (0.78f + 0.32f * Bumps(p.x, p.y, 13.0f, desc.Seed + 85u));
		return std::max(tiers(d + ragged, most, 5.6f + 1.8f * Bumps(p.x, p.y, 16.0f, desc.Seed + 87u)) * Smooth(0.5f, 3.0f, coast), cliff);
	}

	// The ground at a plan point with the hillside brought up to the paths over it (IslandDesc::PathBed), never lower than `ground`.
	float PathBedAt(const IslandDesc& desc, glm::vec2 p, float ground)
	{
		constexpr float kReach = 14.0f;
		const float steep = desc.PathBed * (1.0f + 0.35f * Bumps(p.x, p.y, 9.0f, desc.Seed + 95u));
		// from the highest path near: level at its edge, then down the hill; and at a path under it, a bank over that one (a zigzag's legs)
		float over = -1e9f, under = 1e9f, nearest = 1e9f, t = 0.0f;
		for (const Path& path : desc.Paths)
			for (size_t i = 1; i < path.Points.size(); ++i)
			{
				const PathPoint &a = path.Points[i - 1], &b = path.Points[i];
				const float d = std::max(SegmentDistance(p, a.At, b.At, t) - 0.5f * desc.WidthOf(path), 0.0f);
				if (d > kReach) continue;
				nearest = std::min(nearest, d);
				const float h = a.Height + (b.Height - a.Height) * t;
				// (a low uneven lip along it: a path wears down into its ground)
				const bool end = (i == 1 && t <= 0.0f) || (i + 1 == path.Points.size() && t >= 1.0f);
				const float lip = end ? 0.0f : (0.08f + 0.05f * Bumps(p.x, p.y, 2.7f, desc.Seed + 96u)) * Smooth(0.15f, 1.5f, d);
				over = std::max(over, h + lip - steep * (d - 0.75f * (1.0f - std::exp(-d))) - 2.0f * Smooth(kReach - 4.0f, kReach, d));
				under = std::min(under, h + 0.75f * d);
			}
		const float bed = std::min(over, under);
		if (bed <= ground) return ground;
		float w = std::min(Smooth(0.5f, 3.0f, CoastDistance(desc, p)), Smooth(0.0f, 0.5f, nearest));   // (the paths themselves stay as they are)
		for (const glm::vec3& k : desc.PathBedKeeps) w = std::min(w, Smooth(0.0f, 1.8f, glm::length(p - glm::vec2(k)) - k.z));
		// nor against the step between two zones that do not open together: that cliff is what keeps the closed one closed
		float own = -1e9f, other = -1e9f;
		const Zone* mine = nullptr;
		for (const Zone& z : desc.Zones) if (const float in = z.Rect ? -1e9f : ZoneInside(z, p); in > own) { own = in; mine = &z; }
		for (const Zone& z : desc.Zones) if (!z.Rect && mine && z.Opens != mine->Opens) other = std::max(other, ZoneInside(z, p));
		w = std::min(w, Smooth(2.0f, 5.0f, 0.5f * (own - other)));
		for (size_t i = 1; i < desc.Stream.size(); ++i) w = std::min(w, Smooth(0.4f, 2.2f, SegmentDistance(p, desc.Stream[i - 1], desc.Stream[i], t) - 0.5f * desc.StreamWidth));
		if (!desc.StreamWater.empty()) w = std::min(w, Smooth(0.8f, 3.0f, StreamSide(desc, p)));
		return ground + (bed - ground) * w;
	}

	namespace
	{
		// The stretch of the stream a plan point belongs to: how far out of its water it is, the level there, and how steep the banks stand (over a
		// waterfall and round its pool, rock). A fall is a cliff across the stream: what is over its lip belongs to the water above it, what is
		// under it to the pool, however near the other is.
		struct StreamSpot { float Side = 1e9f, Level = 0.0f, Half = 1.0f, Steep = 0.0f; };
		StreamSpot SpotOnStream(const IslandDesc& desc, glm::vec2 p)
		{
			StreamSpot spot;
			const std::vector<IslandDesc::WaterPoint>& w = desc.StreamWater;
			struct Lip { size_t Point; float Along; };
			std::array<Lip, 8> lips{};
			size_t falls = 0;
			for (size_t i = 1; i < w.size() && falls < lips.size(); ++i)
			{
				if (w[i - 1].Level - w[i].Level < IslandDesc::kWaterfall) continue;
				const glm::vec2 lip = glm::mix(w[i - 1].At, w[i].At, 0.42f), way = glm::normalize(w[i].At - w[i - 1].At);
				if (glm::length(p - lip) < 14.0f) lips[falls++] = { i, glm::dot(p - lip, way) + 0.22f * Bumps(p.x, p.y, 0.9f, desc.Seed + 103u) };
			}
			for (size_t i = 1; i < w.size(); ++i)
			{
				if (w[i - 1].Level - w[i].Level >= IslandDesc::kWaterfall) continue;
				bool mine = true;
				float steep = 0.0f;
				for (size_t k = 0; k < falls; ++k)
				{
					mine = mine && (i < lips[k].Point ? lips[k].Along < 0.0f : lips[k].Along >= 0.0f);
					steep = std::max(steep, i < lips[k].Point ? Smooth(4.0f, 1.0f, std::fabs(lips[k].Along)) : Smooth(9.0f, 4.0f, lips[k].Along));
				}
				if (!mine) continue;
				float t = 0.0f;
				const float d = SegmentDistance(p, w[i - 1].At, w[i].At, t), half = glm::mix(w[i - 1].Half, w[i].Half, t);
				if (d - half < spot.Side) spot = { d - half, glm::mix(w[i - 1].Level, w[i].Level, t), half, steep };
			}
			return spot;
		}

		// The ground with the stream's bed and banks carved in it (and built up where it lies under the water).
		float StreamCut(const IslandDesc& desc, glm::vec2 p, float ground)
		{
			if (desc.StreamWater.empty()) return ground;
			const StreamSpot s = SpotOnStream(desc, p);
			if (s.Side > 14.0f) return ground;
			const float side = s.Side + (0.10f + 0.12f * s.Half) * Bumps(p.x, p.y, 1.6f, desc.Seed + 101u);
			float h = ground;
			if (side <= 0.0f)
				h = s.Level - (0.22f + 0.16f * s.Half) * Smooth(0.0f, -0.8f * s.Half, side) + 0.05f * Bumps(p.x, p.y, 0.8f, desc.Seed + 105u);
			else
			{
				const float rise = 0.75f + 1.75f * s.Steep;
				h = std::min(h, s.Level + 0.04f + rise * side + 0.25f * s.Steep * Bumps(p.x, p.y, 1.3f, desc.Seed + 107u) * std::min(side, 1.0f));
				h = std::max(h, glm::mix(s.Level + 0.04f + 0.25f * std::min(side, 0.6f), ground, Smooth(0.7f, 2.0f, side)));
				h = std::max(h, s.Level + 0.04f + 0.25f * std::min(side, 0.6f) - 0.6f * std::max(side - 2.0f, 0.0f));   // (over lower ground, a low bank that slopes away)
			}
			return h + (ground - h) * PathInfluence(desc, p);
		}
	}

	float StreamSide(const IslandDesc& desc, glm::vec2 plan, float* level)
	{
		if (desc.StreamWater.empty()) return 1e9f;
		const StreamSpot s = SpotOnStream(desc, plan);
		if (level) *level = s.Level;
		return s.Side;
	}

	RiverData StreamRiver(const IslandDesc& desc)
	{
		RiverData river;
		const std::vector<IslandDesc::WaterPoint>& w = desc.StreamWater;
		if (w.size() < 2) return river;
		river.HalfWidth = 0.0f;
		river.Depth = 0.4f;
		river.MouthLength = 6.0f;
		river.Sea = true;
		for (size_t i = 0; i < w.size(); ++i)
		{
			const glm::vec2 at = PlanToWorld(w[i].At);
			river.Points.push_back({ at.x, w[i].Level, at.y });
			river.HalfWidths.push_back(w[i].Half);
			river.HalfWidth = std::max(river.HalfWidth, w[i].Half);
			const size_t a = i > 0 ? i - 1 : 0, b = i > 0 ? i : 1;
			const float drop = w[a].Level - w[b].Level;
			// (the narrower and the steeper, the faster; a pool hardly moves)
			river.Speed.push_back(std::clamp((0.25f + 5.0f * drop / std::max(glm::length(w[b].At - w[a].At), 0.1f)) * 0.8f / std::max(w[i].Half, 0.4f), 0.15f, 2.4f));
			if (i == 0 || drop < IslandDesc::kWaterfall) continue;
			const glm::vec2 lip = PlanToWorld(w[a].At);
			river.Falls.push_back({ { lip.x, w[a].Level, lip.y }, glm::normalize(at - lip), drop, w[a].Half, i });
		}
		return river;
	}

	float IslandHeight(const IslandDesc& desc, float x, float z)
	{
		const glm::vec2 p = WorldToPlan(x, z);
		const float h = PlanHeight(desc, ByHeight(desc), p) + (desc.CragHeight > 0.0f ? CragAt(desc, p) : 0.0f);
		return StreamCut(desc, p, desc.PathBed > 0.0f ? PathBedAt(desc, p, h) : h);
	}

	Heightmap BuildIslandHeightmap(const IslandDesc& desc)
	{
		Heightmap hm(desc.Resolution, desc.Size, PlanToWorld(desc.Center));
		const std::vector<const Zone*> zones = ByHeight(desc);
		for (uint32_t j = 0; j < desc.Resolution; ++j)
			for (uint32_t i = 0; i < desc.Resolution; ++i)
			{
				const glm::vec2 w = hm.SamplePosition(i, j);
				hm.At(i, j) = PlanHeight(desc, zones, WorldToPlan(w.x, w.y));
				if (desc.CragHeight > 0.0f) hm.At(i, j) += CragAt(desc, WorldToPlan(w.x, w.y));
				if (desc.PathBed > 0.0f) hm.At(i, j) = PathBedAt(desc, WorldToPlan(w.x, w.y), hm.At(i, j));
				hm.At(i, j) = StreamCut(desc, WorldToPlan(w.x, w.y), hm.At(i, j));
			}
		return hm;
	}

	LakeBody BuildSea(const IslandDesc& desc, const Heightmap& ground)
	{
		const int n = static_cast<int>(ground.GetResolution());
		std::vector<uint8_t> sea(static_cast<size_t>(n) * static_cast<size_t>(n), 0);
		std::queue<int> open;
		auto push = [&](int i, int j)
		{
			const size_t c = static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(i);
			if (sea[c] || ground.At(static_cast<uint32_t>(i), static_cast<uint32_t>(j)) >= desc.SeaLevel) return;
			sea[c] = 1;
			open.push(static_cast<int>(c));
		};
		for (int k = 0; k < n; ++k) { push(k, 0); push(k, n - 1); push(0, k); push(n - 1, k); }
		while (!open.empty())
		{
			const int c = open.front();
			open.pop();
			const int i = c % n, j = c / n;
			if (i > 0) push(i - 1, j);
			if (i < n - 1) push(i + 1, j);
			if (j > 0) push(i, j - 1);
			if (j < n - 1) push(i, j + 1);
		}

		LakeBody body;
		body.Present = true;
		body.Sea = true;
		body.Level = desc.SeaLevel;
		body.Mask.Origin = ground.SamplePosition(0, 0);
		body.Mask.Spacing = ground.GetSpacing();
		body.Mask.W = n;
		body.Mask.H = n;
		body.Mask.Cells = sea;
		body.Center = PlanToWorld(desc.Center);
		body.Radius = ground.GetSize() * 0.75f;
		size_t cells = 0;
		float maxDepth = 0.0f;
		for (int j = 0; j < n; ++j)
			for (int i = 0; i < n; ++i)
				if (sea[static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(i)])
				{
					++cells;
					maxDepth = std::max(maxDepth, desc.SeaLevel - ground.At(static_cast<uint32_t>(i), static_cast<uint32_t>(j)));
				}
		body.Area = static_cast<float>(cells) * body.Mask.Spacing * body.Mask.Spacing;
		body.MaxDepth = maxDepth;
		return body;
	}

	float MeadowGreen(const IslandDesc& desc, glm::vec2 p)
	{
		// patches of ~26 m and ~9 m; with the banks about a third of the meadow green
		const float field = 0.5f + 0.5f * (0.7f * Bumps(p.x, p.y, 26.0f, desc.Seed + 41u) + 0.3f * Bumps(p.x - 5.3f, p.y + 2.1f, 9.0f, desc.Seed + 43u));
		float green = Smooth(0.58f, 0.78f, field);
		if (!desc.StreamWater.empty()) green = std::max(green, 0.95f * Smooth(5.5f, 1.5f, StreamSide(desc, p)));
		else if (desc.Stream.size() >= 2)   // the stream's banks
		{
			float d = 1e9f, t = 0.0f;
			for (size_t i = 1; i < desc.Stream.size(); ++i) d = std::min(d, SegmentDistance(p, desc.Stream[i - 1], desc.Stream[i], t));
			green = std::max(green, 0.9f * Smooth(desc.StreamWidth * 0.5f + 5.0f, desc.StreamWidth * 0.5f + 1.0f, d));
		}
		return green;
	}

	// How far a point is out of a trodden patch, its rim ragged.
	static float WornRim(const IslandDesc& desc, glm::vec2 p) { return 1.5f * Bumps(p.x, p.y, 3.4f, desc.Seed + 91u) + 0.5f * Bumps(p.x, p.y, 1.1f, desc.Seed + 93u); }

	float TroddenAt(const IslandDesc& desc, glm::vec2 p)
	{
		float most = 0.0f;
		for (const Zone& z : desc.Trodden)
			if (const float out = (glm::length((p - z.Center) / z.Radii) - 1.0f) * std::min(z.Radii.x, z.Radii.y); out < 3.0f)
				most = std::max(most, Smooth(0.7f, -0.9f, out + WornRim(desc, p)));
		if (!desc.RaggedCoast) return most;
		// a path does not stop at a line: its earth goes on past its end, narrower and broken, where the feet part
		for (const Path& path : desc.Paths)
			for (const bool last : { false, true })
			{
				const size_t n = path.Points.size();
				if (n < 2) break;
				const glm::vec2 end = path.Points[last ? n - 1 : 0].At, way = end - path.Points[last ? n - 2 : 1].At;
				const float width = desc.WidthOf(path);
				if (glm::length(p - end) > 3.0f * width + 3.0f || glm::length(way) < 0.01f) continue;
				const glm::vec2 d = glm::normalize(way), q = p - end - d * (0.6f * width);
				const float out = (glm::length(glm::vec2(glm::dot(q, d) / 1.5f, glm::dot(q, glm::vec2(-d.y, d.x)))) - 0.75f * width);
				most = std::max(most, 0.9f * Smooth(0.6f, -0.9f, out + 0.6f * WornRim(desc, p)));
			}
		return most;
	}

	std::vector<SurfaceLayer> BuildIslandLayers(const IslandDesc& desc, const Heightmap& ground)
	{
		const uint32_t n = ground.GetResolution();
		const size_t count = static_cast<size_t>(n) * n;
		SurfaceLayer dry{ SurfaceLayerKind::Dry, std::vector<float>(count, 0.0f) };
		SurfaceLayer sand{ SurfaceLayerKind::Sand, std::vector<float>(count, 0.0f) };
		SurfaceLayer rock{ SurfaceLayerKind::Rock, std::vector<float>(count, 0.0f) };
		// the walked paths: the engine's path layer (a kind after Forest makes the layers a partition)
		SurfaceLayer path{ SurfaceLayerKind::Path, std::vector<float>(count, 0.0f) };
		SurfaceLayer green{ SurfaceLayerKind::Grass, std::vector<float>(count, 0.0f) };
		const bool stony = desc.Seabed > 0.0f || !desc.StreamWater.empty();
		SurfaceLayer bed{ SurfaceLayerKind::Gravel, std::vector<float>(stony ? count : 0, 0.0f) };
		SurfaceLayer litter{ SurfaceLayerKind::MudDry, std::vector<float>(desc.Litter.empty() && desc.LitterPatches.empty() ? 0 : count, 0.0f) };
		std::vector<const Zone*> pines;
		for (const Zone& z : desc.Zones) if (desc.Litter.count(z.Id)) pines.push_back(&z);
		for (const Zone& z : desc.LitterPatches) pines.push_back(&z);
		for (uint32_t j = 0; j < n; ++j)
			for (uint32_t i = 0; i < n; ++i)
			{
				const size_t c = static_cast<size_t>(j) * n + i;
				const glm::vec2 w = ground.SamplePosition(i, j);
				const glm::vec2 p = WorldToPlan(w.x, w.y);
				const float above = ground.At(i, j) - desc.SeaLevel;
				// the beach: low ground by the water, its upper edge wandering so the sand comes in tongues; all of the sea bed
				const float edge = desc.SandRise * (1.0f + 0.45f * Bumps(p.x, p.y, 5.0f, desc.Seed + 11u));
				float s = 1.0f - Smooth(edge * 0.6f, edge, above);
				if (desc.RaggedCoast && above > -1.5f) s *= 1.0f - Smooth(0.08f, 0.2f, 1.0f - ground.GetNormal(w.x, w.y).y);   // (no sand on a wall)
				// (the steepest of the sample and its neighbours: the rock reaches the brink of a cliff, so the meadow's blades are not smeared
				// down its face by the splat's blend, which spans about a sample)
				float slope = 1.0f - ground.GetNormal(w.x, w.y).y;
				const float step = ground.GetSpacing();
				for (const glm::vec2 o : { glm::vec2(step, 0.0f), glm::vec2(-step, 0.0f), glm::vec2(0.0f, step), glm::vec2(0.0f, -step) })
					slope = std::max(slope, 1.0f - ground.GetNormal(w.x + o.x, w.y + o.y).y);
				// limestone: the cliffs, and patches showing through (two scales of noise, so the patches are rounded)
				const float field = 0.5f + 0.5f * (0.65f * Bumps(p.x, p.y, 7.0f, desc.Seed + 23u) + 0.35f * Bumps(p.x + 3.1f, p.y - 1.7f, 2.9f, desc.Seed + 29u));
				const float patch = Smooth(1.0f - 1.6f * desc.RockPatches, 1.0f - desc.RockPatches, field);
				const float r = std::max(Smooth(desc.RockSlope * 0.7f, desc.RockSlope, slope), 0.85f * patch);
				const glm::vec2 stray = desc.RaggedCoast ? 0.38f * glm::vec2(Bumps(p.x, p.y, 2.7f, desc.Seed + 95u), Bumps(p.x, p.y, 2.7f, desc.Seed + 97u)) : glm::vec2(0.0f);   // (a path's edge is not ruled)
				float walked = Smooth(0.7f, 0.97f, PathInfluence(desc, p + stray)) * (1.0f - s);
				if (desc.RaggedCoast) walked *= 1.0f - Smooth(0.05f, 0.14f, 1.0f - ground.GetNormal(w.x, w.y).y);   // (nor trodden earth down the bank of a path)
				if (const float bare = TroddenAt(desc, p); bare > 0.0f) walked = std::max(walked, bare * (1.0f - s) * Smooth(0.3f, 0.16f, 1.0f - ground.GetNormal(w.x, w.y).y));
				// a partition: sand first, the path out of what is left, then rock, dry grass the rest
				sand.Weights[c] = s;
				if (desc.Seabed > 0.0f && above < -0.05f)   // (stones from the foot of the beach down, in patches with the sand between them)
				{
					const float stones = 0.5f + 0.5f * (0.6f * Bumps(p.x, p.y, 4.6f, desc.Seed + 61u) + 0.4f * Bumps(p.x, p.y, 1.9f, desc.Seed + 63u));
					bed.Weights[c] = s * Smooth(-0.05f, -0.4f, above) * Smooth(0.95f - 0.75f * desc.Seabed, 1.15f - 0.75f * desc.Seabed, stones);
					sand.Weights[c] = s - bed.Weights[c];
				}
				path.Weights[c] = walked;
				// the stream's bed: stones, out to a ragged edge on its banks
				const float bare = desc.StreamWater.empty() ? 0.0f : (1.0f - s - walked) * (1.0f - r) * Smooth(0.75f, 0.1f, StreamSide(desc, p) + 0.35f * Bumps(p.x, p.y, 1.2f, desc.Seed + 109u));
				if (bare > 0.0f) bed.Weights[c] += bare;
				rock.Weights[c] = (1.0f - s - walked) * r;
				// the meadow: straw and green by MeadowGreen
				const float meadow = (1.0f - s - walked) * (1.0f - r) - bare, g = MeadowGreen(desc, p);
				green.Weights[c] = meadow * g;
				dry.Weights[c] = meadow * (1.0f - g);
				if (pines.empty()) continue;
				// the needles under the pines, thinning out past the zone's rim, with holes where the meadow comes through; a veil of them on the paths
				float under = 0.0f;
				for (const Zone* z : pines) under = std::max(under, Smooth(4.0f, -1.0f, z->Outside(p)));
				const float clear = 0.5f + 0.5f * (0.6f * Bumps(p.x, p.y, 6.5f, desc.Seed + 71u) + 0.4f * Bumps(p.x, p.y, 2.3f, desc.Seed + 73u));
				const float roof = under;   // (a path under pines is earth and needles all along)
				under *= Smooth(0.10f, 0.34f, clear);
				const float strewn = roof * (0.62f + 0.3f * Smooth(0.35f, 0.65f, clear)) * (1.0f - 0.45f * Smooth(0.55f, 0.95f, walked + 0.25f * (clear - 0.5f)));   // (trodden thin along its middle)
				litter.Weights[c] = under * meadow + strewn * walked;
				green.Weights[c] *= 1.0f - under;
				dry.Weights[c] *= 1.0f - under;
				path.Weights[c] *= 1.0f - strewn;
			}
		std::vector<SurfaceLayer> layers{ std::move(dry), std::move(green), std::move(sand), std::move(rock), std::move(path) };
		if (stony) layers.push_back(std::move(bed));
		if (!pines.empty()) layers.push_back(std::move(litter));
		return layers;
	}

	IslandGround BuildIslandGround(const IslandDesc& desc)
	{
		IslandGround g;
		const Heightmap ground = BuildIslandHeightmap(desc);
		g.Water.SetLake(BuildSea(desc, ground));
		if (desc.StreamWater.size() >= 2) g.Water.SetRiver(StreamRiver(desc));
		HillParams recipe;
		recipe.Seed = desc.Seed;
		recipe.WaterLevel = desc.SeaLevel;
		g.TerrainPtr = Terrain::CreateFromHeightmap(ground, g.Water, recipe, TerrainStyle::Meadow);
		g.TerrainPtr->SetSurfaceLayers(BuildIslandLayers(desc, ground));
		if (!desc.Tint.empty())
		{
			auto tintOf = [&](const char* key, glm::vec3 fallback) { const auto it = desc.Tint.find(key); return it == desc.Tint.end() ? fallback : glm::vec3(it->second[0], it->second[1], it->second[2]); };
			const glm::vec3 sand = tintOf("sand", glm::vec3(1.0f)), dry = tintOf("dry", glm::vec3(1.0f)), rock = tintOf("rock", glm::vec3(1.0f)), path = tintOf("path", glm::vec3(1.0f));
			// (the green patches: a warm olive green, not the colony's lush one; island.json may set "grass")
			const glm::vec3 grass = tintOf("grass", glm::vec3(1.12f, 0.9f, 1.0f));
			g.TerrainPtr->SetGroundTint([=, &desc](float x, float z, SurfaceLayerKind kind)
			{
				switch (kind)
				{
				case SurfaceLayerKind::Sand: return sand;
				case SurfaceLayerKind::Dry: return dry;
				case SurfaceLayerKind::Rock: return rock;
				case SurfaceLayerKind::Path:
				{
					glm::vec3 earth = path;
					const glm::vec2 p = WorldToPlan(x, z);
					for (size_t i = 0; i < desc.TroddenTint.size(); ++i)
					{
						const Zone& patch = desc.Trodden[i];
						earth = glm::mix(earth, path * desc.TroddenTint[i], Smooth(1.5f, -2.0f, (glm::length((p - patch.Center) / patch.Radii) - 1.0f) * std::min(patch.Radii.x, patch.Radii.y)));
					}
					return earth;
				}
				case SurfaceLayerKind::Grass: return grass;
				default: return glm::vec3(1.0f);
				}
			});
		}
		return g;
	}
}
