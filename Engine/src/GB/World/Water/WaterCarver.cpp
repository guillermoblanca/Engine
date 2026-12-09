#include "GB/World/Water/WaterCarver.h"
#include "GB/World/Water/RiverHydraulics.h"
#include "GB/World/PathGeometry.h"
#include "GB/World/SegmentGrid.h"
#include "GB/World/TerrainNoise.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	float ApplyLakeBasin(float h, const glm::vec2& pos, const LakeShape& lake)
	{
		const float d = lake.Outline.EffectiveDistance(pos, lake.Center);
		if (lake.BankSlope > 0.0f)
		{
			// Hills above the basin are cut down to a cone that rises at most BankSlope away from the shore (smooth minimum,
			// fading out far from the lake): the water gets a gentle bank, not a cliff.
			const float cone = lake.Level + lake.BankLift + std::max(d - lake.Radius, 0.0f) * lake.BankSlope;
			const float k = 2.0f, m = std::max(k - std::abs(h - cone), 0.0f) / k;
			const float cut = std::min(h, cone) - m * m * k * 0.25f;
			h = glm::mix(cut, h, glm::smoothstep(lake.Radius * 3.0f, lake.Radius * 5.0f, d));
		}
		// Banks: lift the ground near the lake above the water, then dig the basin.
		const float bank = glm::smoothstep(lake.Radius * 2.8f, lake.Radius * 1.5f, d);
		h = glm::mix(h, glm::max(h, lake.Level + lake.BankLift), bank);
		const float basin = glm::smoothstep(lake.Radius * 1.15f, lake.Radius * 0.15f, d);
		h = glm::mix(h, lake.Level - lake.Depth, basin);
		return h;
	}

	RiverData CarveRiver(Heightmap& hm, const RiverShape& shape, const LakeShape& lake)
	{
		RiverData river;
		if (shape.Path.size() < 2) return river;
		const bool hasLake = lake.Radius > 0.0f;

		// Dense polyline, about 1.5 m apart.
		std::vector<glm::vec2> pts;
		std::vector<float> discharge;   // relative discharge of each dense point (only when the path comes with one)
		const bool hydraulic = shape.Discharge.size() == shape.Path.size();
		const auto& c = shape.Path;
		for (size_t i = 0; i + 1 < c.size(); ++i)
		{
			const glm::vec2 p0 = c[i == 0 ? 0 : i - 1], p1 = c[i], p2 = c[i + 1], p3 = c[std::min(i + 2, c.size() - 1)];
			const int n = std::max(2, static_cast<int>(glm::length(p2 - p1) / 1.5f));
			for (int k = 0; k < n; ++k)
			{
				const float t = static_cast<float>(k) / static_cast<float>(n);
				pts.push_back(CatmullRom(p0, p1, p2, p3, t));
				if (hydraulic) discharge.push_back(glm::mix(shape.Discharge[i], shape.Discharge[i + 1], t));
			}
		}
		pts.push_back(c.back());
		if (hydraulic) discharge.push_back(shape.Discharge.back());
		const int n = static_cast<int>(pts.size());
		std::vector<float> arc(static_cast<size_t>(n), 0.0f);   // metres along the river from its source
		for (int i = 1; i < n; ++i) arc[static_cast<size_t>(i)] = arc[static_cast<size_t>(i) - 1] + glm::length(pts[static_cast<size_t>(i)] - pts[static_cast<size_t>(i) - 1]);
		const float total = arc.back();
		const bool sea = !hasLake && shape.EndLevel > -1e8f;   // it ends in the still water of EndLevel (the sea)
		// Where it meets the sea: the first point whose ground is under it. The course may run on past it across the shallows (its channel shoals out
		// there), but the river's water ends at the coast and the sea takes over.
		int coast = n - 1;
		if (sea)
			for (int i = 1; i < n; ++i)
				if (hm.GetHeight(pts[static_cast<size_t>(i)].x, pts[static_cast<size_t>(i)].y) < shape.EndLevel - 0.3f) { coast = i; break; }
		const float coastArc = arc[static_cast<size_t>(coast)];
		auto toSea = [&](float a) { return std::max(coastArc - a, 0.0f); };
		// 1 where the river opens out into the still water it ends in (over two mouth lengths), 0 upstream
		std::vector<float> mouth(static_cast<size_t>(n), 0.0f);
		for (int i = 0; i < n; ++i)
		{
			const size_t u = static_cast<size_t>(i);
			if (hasLake) mouth[u] = 1.0f - glm::smoothstep(lake.Radius, lake.Radius + 2.0f * shape.MouthLength, lake.Outline.EffectiveDistance(pts[u], lake.Center));
			else if (sea) mouth[u] = 1.0f - glm::smoothstep(0.0f, 2.0f * shape.MouthLength, toSea(arc[u]));
		}

		// Width and depth at every point. A river with a discharge widens and deepens downstream as the hydraulic geometry says (RiverHydraulics.h);
		// one without keeps the single width and depth of the recipe, exactly as before.
		std::vector<float> halfWidth(static_cast<size_t>(n), shape.Width * 0.5f), depth(static_cast<size_t>(n), shape.Depth);
		if (hydraulic)
			for (int i = 0; i < n; ++i)
			{
				halfWidth[static_cast<size_t>(i)] = shape.Width * 0.5f * HydraulicWidthFactor(discharge[static_cast<size_t>(i)], shape.Hydraulics);
				depth[static_cast<size_t>(i)] = shape.Depth * HydraulicDepthFactor(discharge[static_cast<size_t>(i)], shape.Hydraulics);
				// the spring: narrow and shallow where it rises, the channel growing out of the ground over SpringLength
				if (shape.SpringLength > 0.0f)
				{
					const float t = glm::smoothstep(0.0f, shape.SpringLength, arc[static_cast<size_t>(i)]);
					halfWidth[static_cast<size_t>(i)] *= glm::mix(shape.SourceWidth, 1.0f, t);
					depth[static_cast<size_t>(i)] *= glm::mix(shape.SourceDepth, 1.0f, t);
				}
				// pools and narrows: the width swings along the course (two scales of noise), the depth a little the other way (a narrow run is
				// deeper); none in the spring and the mouth, which keep their own shapes
				if (shape.WidthVariation > 0.0f)
				{
					const float a = arc[static_cast<size_t>(i)];
					const float v = 2.0f * (0.65f * TerrainNoise::Fbm(a / 55.0f, 3.7f, 2, shape.VariationSeed) + 0.35f * TerrainNoise::Fbm(a / 17.0f, 9.1f, 2, shape.VariationSeed + 7u)) - 1.0f;
					const float keep = glm::smoothstep(0.0f, std::max(shape.SpringLength, 1.0f), a) * (1.0f - mouth[static_cast<size_t>(i)]);
					const float k = 1.0f + shape.WidthVariation * std::clamp(v * 1.6f, -1.0f, 1.0f) * keep;
					halfWidth[static_cast<size_t>(i)] *= k;
					depth[static_cast<size_t>(i)] *= glm::mix(1.0f, 1.0f / k, 0.5f);
				}
				if (sea)   // past the coast the channel shoals out into the sea floor
					depth[static_cast<size_t>(i)] *= glm::mix(1.0f, 0.35f, glm::smoothstep(coastArc - 2.0f * shape.MouthLength, coastArc, arc[static_cast<size_t>(i)]))
						* glm::mix(1.0f, 0.3f, glm::smoothstep(coastArc, std::max(total, coastArc + 1.0f), arc[static_cast<size_t>(i)]));
			}

		// Water level: follows the (smoothed) ground but only ever goes down.
		std::vector<float> base(static_cast<size_t>(n)), level(static_cast<size_t>(n));
		for (int i = 0; i < n; ++i) base[static_cast<size_t>(i)] = hm.GetHeight(pts[static_cast<size_t>(i)].x, pts[static_cast<size_t>(i)].y);
		for (int i = 0; i < n; ++i)
		{
			float sum = 0.0f; int cnt = 0;
			const int window = hydraulic ? std::min(12, i) : 12;   // (a spring rises at the ground of its source: its window shrinks there, as on a slope
			                                                       // the mean of the ground below it would sink the source metres into the hill)
			for (int k = std::max(0, i - window); k <= std::min(n - 1, i + window); ++k) { sum += base[static_cast<size_t>(k)]; ++cnt; }
			float smooth = sum / static_cast<float>(cnt) - shape.Depth * 0.3f;
			// (a river with a discharge never stands above the ground of its own axis: where the smoothed ground was higher than a dip, the old
			// level ran over it between raised banks, a dyke across the meadow; now the water comes down into the dip and the valley is cut)
			if (hydraulic) smooth = std::min(smooth, base[static_cast<size_t>(i)] - 0.12f - 0.15f * depth[static_cast<size_t>(i)]);
			level[static_cast<size_t>(i)] = i == 0 ? smooth : std::min(smooth, level[static_cast<size_t>(i) - 1] - 0.0045f * 1.5f);
		}
		if (hasLake)
		{
			// Near the lake the river comes down to the lake level (at most ~0.35 m of drop per meter), cutting a channel through the bank.
			for (int i = 0; i < n; ++i)
			{
				const float dist = lake.Outline.EffectiveDistance(pts[static_cast<size_t>(i)], lake.Center);
				const float d = std::max(dist - lake.Radius, 0.0f);
				// (with a discharge: gently over the last three mouth lengths, no rapid into the lake; steeper above, where the valley comes down)
				const float rise = hydraulic ? 0.12f * d + 0.45f * std::max(d - 3.0f * shape.MouthLength, 0.0f) : 0.35f * d;
				level[static_cast<size_t>(i)] = std::min(level[static_cast<size_t>(i)], lake.Level + rise);
				if (i > 0) level[static_cast<size_t>(i)] = std::min(level[static_cast<size_t>(i)], level[static_cast<size_t>(i) - 1] - 0.0045f * 1.5f);
			}
			// The river meets the lake at exactly the lake level (no step where the two surfaces overlap); never below it before that.
			for (int i = 0; i < n; ++i)
				level[static_cast<size_t>(i)] = lake.Outline.EffectiveDistance(pts[static_cast<size_t>(i)], lake.Center) <= lake.Radius ? lake.Level : std::max(level[static_cast<size_t>(i)], lake.Level);
			for (int i = n - 2; i >= 0; --i)
				level[static_cast<size_t>(i)] = std::max(level[static_cast<size_t>(i)], level[static_cast<size_t>(i) + 1]);
		}
		const bool outflow = shape.FromLake.Radius > 0.0f;
		auto fromLake = [&](const glm::vec2& p) { return outflow ? shape.FromLake.Outline.EffectiveDistance(p, shape.FromLake.Center) : 1e9f; };
		if (outflow)
		{
			// out of the lake at its level (never above it), then down as before
			for (int i = 0; i < n; ++i)
			{
				const size_t u = static_cast<size_t>(i);
				level[u] = fromLake(pts[u]) <= shape.FromLake.Radius ? shape.FromLake.Level : std::min(level[u], shape.FromLake.Level);
				if (i > 0 && fromLake(pts[u]) > shape.FromLake.Radius) level[u] = std::min(level[u], level[u - 1] - 0.0045f * 1.5f);
			}
		}
		if (sea)
		{
			// down to the sea gently, then at its level for the last stretch (the river meets the sea at exactly its level, never below it)
			for (int i = 0; i < n; ++i)
			{
				const size_t u = static_cast<size_t>(i);
				const float d = toSea(arc[u]);
				level[u] = std::min(level[u], shape.EndLevel + 0.08f * d + 0.45f * std::max(d - 3.0f * shape.MouthLength, 0.0f));
				if (i > 0) level[u] = std::min(level[u], level[u - 1] - 0.0045f * 1.5f);
			}
			for (float& l : level) l = std::max(l, shape.EndLevel);
			for (int i = n - 2; i >= 0; --i) level[static_cast<size_t>(i)] = std::max(level[static_cast<size_t>(i)], level[static_cast<size_t>(i) + 1]);
		}
		// Pools and falls: the steep reaches (water falling more than FallSlope per metre over about 9 m) become flat pools, each at the level
		// of its own lowest point (cut into the hill, never standing above it), with a waterfall where one pool gives onto the next. The level
		// still only goes down; the spring and the mouth are left alone.
		std::vector<int> fallAt;   // the first point below each fall
		std::vector<float> poolStart(static_cast<size_t>(n), -1.0f), poolEnd(static_cast<size_t>(n), -1.0f);   // arc of the pool a point is in (-1: none)
		if (hydraulic && shape.FallSlope > 0.0f && n > 8)
		{
			std::vector<uint8_t> steep(static_cast<size_t>(n), 0);
			for (int i = 0; i < n; ++i)
			{
				const int a = std::max(0, i - 3), b = std::min(n - 1, i + 3);
				const float run = std::max(arc[static_cast<size_t>(b)] - arc[static_cast<size_t>(a)], 1e-3f);
				const bool calm = arc[static_cast<size_t>(i)] < shape.SpringLength * 0.5f || mouth[static_cast<size_t>(i)] > 0.05f
					|| (outflow && fromLake(pts[static_cast<size_t>(i)]) < shape.FromLake.Radius * 1.3f);
				steep[static_cast<size_t>(i)] = !calm && (level[static_cast<size_t>(a)] - level[static_cast<size_t>(b)]) / run > shape.FallSlope ? 1 : 0;
			}
			for (int i = 1; i < n; )
			{
				if (!steep[static_cast<size_t>(i)]) { ++i; continue; }
				int end = i;
				while (end + 1 < n && steep[static_cast<size_t>(end) + 1]) ++end;
				// the run i..end: pools of about `step` metres of drop each
				int start = i;
				while (start <= end)
				{
					const float a = arc[static_cast<size_t>(start)];
					const float vary = 0.75f + 0.5f * (0.5f + 0.5f * std::sin(a * 0.71f + 2.1f));
					const float run = std::max(arc[static_cast<size_t>(end)] - arc[static_cast<size_t>(i)], 1.0f);
					const float slope = (level[static_cast<size_t>(i)] - level[static_cast<size_t>(end)]) / run;
					const float step = shape.FallStep * vary * glm::clamp(slope / 0.3f, 0.8f, 1.8f);
					const float top = level[static_cast<size_t>(start)];
					int k = start;
					while (k < end && top - level[static_cast<size_t>(k) + 1] < step) ++k;
					const float pool = level[static_cast<size_t>(k)];
					for (int q = start; q <= k; ++q)
					{
						level[static_cast<size_t>(q)] = pool;
						poolStart[static_cast<size_t>(q)] = arc[static_cast<size_t>(start)];
						poolEnd[static_cast<size_t>(q)] = arc[static_cast<size_t>(k)];
					}
					if (level[static_cast<size_t>(start) - 1] - pool > 0.5f) fallAt.push_back(start);
					start = k + 1;
				}
				i = end + 1;
			}
			for (int q = 1; q < n; ++q) level[static_cast<size_t>(q)] = std::min(level[static_cast<size_t>(q)], level[static_cast<size_t>(q) - 1]);
		}
		river.HalfWidth = shape.Width * 0.5f;
		river.Depth = shape.Depth;
		if (hydraulic)
		{
			river.HalfWidth = *std::max_element(halfWidth.begin(), halfWidth.end());
			river.Depth = *std::max_element(depth.begin(), depth.end());
			river.HalfWidths = halfWidth;
		}
		for (int i = 0; i < n; ++i)
		{
			river.Points.push_back({ pts[static_cast<size_t>(i)].x, level[static_cast<size_t>(i)], pts[static_cast<size_t>(i)].y });
			const int a = std::max(0, i - 6), b = std::min(n - 1, i + 6);
			const float run = std::max(glm::length(pts[static_cast<size_t>(b)] - pts[static_cast<size_t>(a)]), 1e-3f);
			const float slope = (level[static_cast<size_t>(a)] - level[static_cast<size_t>(b)]) / run;
			// With a discharge the speed is Manning's for the channel of this point (its width, its depth, the slope of the water);
			// without one, the old rule of thumb: faster the steeper the reach.
			float speed = hydraulic ? ManningSpeed(2.0f * halfWidth[static_cast<size_t>(i)], depth[static_cast<size_t>(i)], slope, shape.Hydraulics)
				: glm::clamp(0.9f + 18.0f * slope, 0.9f, 4.5f);
			if (hasLake)   // the current dies down as the river reaches the still water of the lake
				speed *= glm::smoothstep(lake.Radius * 0.9f, lake.Radius + shape.MouthLength, lake.Outline.EffectiveDistance(pts[static_cast<size_t>(i)], lake.Center));
			else if (sea)   // ... or of the sea
				speed *= glm::smoothstep(0.0f, shape.MouthLength, toSea(arc[static_cast<size_t>(i)]));
			if (outflow)   // (and it picks up as it leaves its lake)
				speed *= glm::smoothstep(shape.FromLake.Radius * 0.9f, shape.FromLake.Radius + shape.MouthLength, fromLake(pts[static_cast<size_t>(i)]));
			if (poolStart[static_cast<size_t>(i)] >= 0.0f)
			{
				// in a pool: churning under the fall that fills it, calm in the middle, quickening toward the lip of the next
				const float along = arc[static_cast<size_t>(i)];
				const float below = along - poolStart[static_cast<size_t>(i)], toLip = poolEnd[static_cast<size_t>(i)] - along;
				speed = std::max(glm::mix(3.6f, 0.5f, glm::smoothstep(0.0f, 5.0f, below)), glm::mix(2.2f, 0.5f, glm::smoothstep(0.0f, 3.0f, toLip)));
			}
			river.Speed.push_back(speed);
		}
		for (const int f : fallAt)
		{
			const size_t u = static_cast<size_t>(f);
			RiverFall fall;
			fall.Lip = { pts[u - 1].x, level[u - 1], pts[u - 1].y };
			const glm::vec2 d = pts[u] - pts[u - 1];
			fall.Direction = glm::length(d) > 1e-4f ? glm::normalize(d) : glm::vec2(1.0f, 0.0f);
			fall.Drop = level[u - 1] - level[u];
			fall.HalfWidth = halfWidth[u];
			fall.Point = u;
			river.Falls.push_back(fall);
		}
		river.MouthLength = hasLake || sea ? shape.MouthLength : 0.0f;
		river.Sea = sea;

		// Carve the valley: V-shaped slopes down to a flat bed, banks kept above the water.
		const float widest = river.HalfWidth * (hasLake || sea ? 1.9f : 1.0f), farthest = widest * 6.0f;   // (a mouth opens out to 1.9 of the width)
		glm::vec2 lo(1e9f), hi(-1e9f);
		for (const glm::vec2& q : pts) { lo = glm::min(lo, q); hi = glm::max(hi, q); }
		// Only a sample within 6 half-widths of the axis is carved (`reach` below), so it needs the nearest segment only when that is within 6
		// of the widest half-width (a hair more, for the rounding of the interpolated widths): the nearest of the segments filed near it, which
		// is then the whole walk's (the same segment, the first of equals; SegmentGrid.h). Past that the sample is left alone, as the walk would
		// leave it. T125: walking every dense point for every sample of the box was a second of the 3 km valley's time.
		const float carveReach = farthest * 1.001f;
		const SegmentGrid grid(pts, carveReach + 1.0f);
		for (uint32_t j = 0; j < hm.GetResolution(); ++j)
		{
			for (uint32_t i = 0; i < hm.GetResolution(); ++i)
			{
				const glm::vec2 pos = hm.SamplePosition(i, j);
				if (pos.x < lo.x - farthest || pos.x > hi.x + farthest || pos.y < lo.y - farthest || pos.y > hi.y + farthest) continue;
				float bestD = 1e9f, bestLevel = 0.0f, w = river.HalfWidth, bestDepth = shape.Depth, bestMouth = 0.0f, bestArc = 0.0f;
				for (const uint32_t k : grid.Candidates(pos.x, pos.y))
				{
					const glm::vec2 a = pts[static_cast<size_t>(k)], ab = pts[static_cast<size_t>(k) + 1] - a;
					const float tt = SegmentParameter(pos, a, ab);
					const float d = glm::length(pos - (a + ab * tt));
					if (d < bestD)
					{
						bestD = d; bestLevel = glm::mix(level[static_cast<size_t>(k)], level[static_cast<size_t>(k) + 1], tt);
						bestMouth = glm::mix(mouth[static_cast<size_t>(k)], mouth[static_cast<size_t>(k) + 1], tt);
						bestArc = glm::mix(arc[static_cast<size_t>(k)], arc[static_cast<size_t>(k) + 1], tt);
						if (hydraulic)   // the channel here: between the widths and depths of the two ends of the segment
						{
							w = glm::mix(halfWidth[static_cast<size_t>(k)], halfWidth[static_cast<size_t>(k) + 1], tt);
							bestDepth = glm::mix(depth[static_cast<size_t>(k)], depth[static_cast<size_t>(k) + 1], tt);
						}
					}
				}
				if (bestD > carveReach) continue;
				w *= 1.0f + (sea ? 0.35f : 0.9f) * bestMouth;   // the mouth opens out (a little, onto a beach)
				const float reach = w * 6.0f;
				if (bestD > reach) continue;
				const float bed = bestLevel - bestDepth;
				if (!hydraulic)   // (generator 2's uniform river: as it always was)
				{
					const float cap = bed + std::max(bestD - w * 0.55f, 0.0f) * 0.6f;
					const float bank = bestLevel + 0.4f * glm::smoothstep(w * 0.7f, w * 1.4f, bestD);
					float h = hm.At(i, j);
					h -= std::max(h - cap, 0.0f) * (1.0f - glm::smoothstep(reach * 0.5f, reach, bestD));
					const float lakeFree = hasLake ? glm::smoothstep(lake.Radius * 0.85f, lake.Radius * 1.2f, lake.Outline.EffectiveDistance(pos, lake.Center)) : 1.0f;
					if (bestD > w * 0.7f) h = glm::mix(h, std::max(h, bank), lakeFree * (1.0f - glm::smoothstep(reach * 0.62f, reach, bestD)));
					hm.At(i, j) = h;
					continue;
				}
				// The banks wander: where the wall starts and how high the bank stands change along the river and across the ground (two slow
				// waves each), so the channel's edge and the gravel and mud it gets are not ruled lines. At the mouth the walls lie down.
				const float wander = 1.0f + 0.16f * std::sin(bestArc * 0.23f + 1.3f) + 0.09f * std::sin(bestArc * 0.61f + 0.4f);
				const float lumpy = 0.6f + 0.25f * std::sin(pos.x * 0.37f + pos.y * 0.11f) + 0.25f * std::sin(pos.y * 0.29f - pos.x * 0.17f);
				const float wall = glm::mix(0.55f, 0.2f, bestMouth);
				const float cap = bed + std::max(bestD - w * 0.55f * wander, 0.0f) * wall;                                        // valley wall
				const float bank = bestLevel + 0.28f * lumpy * (1.0f - bestMouth) * glm::smoothstep(w * 0.8f * wander, w * 1.5f, bestD);   // above the water on land
				float h = hm.At(i, j);
				// Hills above the valley wall are cut down to it, with the cut fading out toward `reach` (a hard stop there left a cliff along the whole river).
				h -= std::max(h - cap, 0.0f) * (1.0f - glm::smoothstep(reach * 0.5f, reach, bestD));
				// The raised bank must not fill the lake basin where the river arrives (it would cut the lake with a flat shelf and a cliff).
				float lakeFree = hasLake ? glm::smoothstep(lake.Radius * 0.85f, lake.Radius * 1.2f, lake.Outline.EffectiveDistance(pos, lake.Center)) : 1.0f;
				if (outflow) lakeFree *= glm::smoothstep(shape.FromLake.Radius * 0.85f, shape.FromLake.Radius * 1.2f, fromLake(pos));   // (nor the lake it leaves)
				if (sea) lakeFree *= glm::smoothstep(0.5f * shape.MouthLength, 2.0f * shape.MouthLength, toSea(bestArc));   // (nor wall off its mouth from the sea)
				if (bestD > w * 0.7f) h = glm::mix(h, std::max(h, bank), lakeFree * (1.0f - glm::smoothstep(reach * 0.62f, reach, bestD)));   // fades out toward `reach` (a hard stop left a dam along the river)
				hm.At(i, j) = h;
			}
		}
		// the river's water ends at the coast (its channel was carved on across the shallows above)
		if (sea && coast + 2 < n)
		{
			const size_t keep = static_cast<size_t>(std::max(coast + 2, 2));
			river.Points.resize(keep);
			river.Speed.resize(keep);
			while (!river.Falls.empty() && river.Falls.back().Point >= keep) river.Falls.pop_back();
			if (!river.HalfWidths.empty()) river.HalfWidths.resize(keep);
		}
		return river;
	}
}
