#include "GB/World/Water/WaterGeometry.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	WaterGeometry MakeLakeGeometry(float size, uint32_t subdivisions)
	{
		WaterGeometry g;
		g.GridSize = size;
		g.GridSubdivisions = subdivisions;
		return g;
	}

	WaterGeometry MakeRiverGeometry(const RiverData& river, float widthScale)
	{
		WaterGeometry g;
		const size_t n = river.Points.size();
		if (n < 2)
			return g;
		constexpr int columns = kRiverColumns;

		// Smooth (Catmull-Rom) resampling of the centerline: position, level and speed at every kRiverStep meters.
		struct Sample { glm::vec3 P; float Speed; float Half; float Fall = 0.0f; };   // Fall: 1 on the sheet of a waterfall   // Half: half-width of the ribbon here (the river can widen downstream)
		std::vector<Sample> path;
		auto cubic = [](const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3, float t)
		{
			return 0.5f * (2.0f * p1 + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t * t + (3.0f * p1 - p0 - 3.0f * p2 + p3) * t * t * t);
		};
		for (size_t i = 0; i + 1 < n; ++i)
		{
			const glm::vec3 p0 = river.Points[i == 0 ? 0 : i - 1], p1 = river.Points[i], p2 = river.Points[i + 1], p3 = river.Points[std::min(i + 2, n - 1)];
			// a waterfall (RiverData::Falls): the water runs flat to the lip, then curls over it and drops, drawn with many rows
			const bool fall = p1.y - p2.y > 0.5f;
			int steps = std::max(1, static_cast<int>(std::ceil(glm::length(glm::vec2(p2.x - p1.x, p2.z - p1.z)) / kRiverStep)));
			if (fall) steps = std::max(steps, 12);
			for (int k = 0; k < steps; ++k)
			{
				const float t = static_cast<float>(k) / static_cast<float>(steps);
				glm::vec3 q = cubic(p0, p1, p2, p3, t);
				q.y = glm::mix(p1.y, p2.y, fall ? glm::smoothstep(0.3f, 0.85f, t) : t);   // the level never overshoots
				path.push_back({ q, glm::mix(river.Speed[i], river.Speed[i + 1], t), river.HalfWidthAt(i, t) * widthScale, fall && t > 0.25f ? 1.0f : 0.0f });
			}
		}
		path.push_back({ river.Points[n - 1], river.Speed[n - 1], river.HalfWidthAt(n - 2, 1.0f) * widthScale });
		if (river.MouthLength > 0.0f)   // continue into the lake at the same level, standing still
		{
			const glm::vec3 end = path.back().P, before = path[path.size() - 2].P;
			const float endHalf = path.back().Half;
			glm::vec2 dir(end.x - before.x, end.z - before.z);
			dir = glm::length(dir) > 1e-6f ? glm::normalize(dir) : glm::vec2(1.0f, 0.0f);
			const int extra = static_cast<int>(std::ceil(river.MouthLength * (river.Sea ? 0.12f : 0.35f) / kRiverStep));
			for (int k = 1; k <= extra; ++k)
				path.push_back({ { end.x + dir.x * kRiverStep * static_cast<float>(k), end.y, end.z + dir.y * kRiverStep * static_cast<float>(k) }, 0.0f, endHalf });
		}

		const size_t count = path.size();
		std::vector<float> arc(count, 0.0f);
		for (size_t i = 1; i < count; ++i)
			arc[i] = arc[i - 1] + glm::length(glm::vec2(path[i].P.x - path[i - 1].P.x, path[i].P.z - path[i - 1].P.z));
		const float total = arc.back();
		// how much each row is a waterfall's: the sheet itself, the churning water under it (over 4 m) and the lip just above it
		std::vector<float> fallAmount(count, 0.0f);
		{
			float last = -1e9f;
			for (size_t i = 0; i < count; ++i)
			{
				if (path[i].Fall > 0.0f) last = arc[i];
				fallAmount[i] = std::max(path[i].Fall, 0.75f * (1.0f - glm::smoothstep(0.0f, 4.0f, arc[i] - last)));
			}
			float next = 1e9f;
			for (size_t i = count; i-- > 0;)
			{
				if (path[i].Fall > 0.0f) next = arc[i];
				fallAmount[i] = std::max(fallAmount[i], 0.35f * (1.0f - glm::smoothstep(0.0f, 1.0f, next - arc[i])));
			}
		}
		for (size_t i = 0; i < count; ++i)
		{
			const Sample& s = path[i];
			const glm::vec3 next = path[std::min(i + 1, count - 1)].P, prev = path[i == 0 ? 0 : i - 1].P;
			glm::vec2 dir(next.x - prev.x, next.z - prev.z);
			dir = glm::length(dir) > 1e-6f ? glm::normalize(dir) : glm::vec2(1.0f, 0.0f);
			const glm::vec2 side(-dir.y, dir.x);
			// 1 along the river, 0 at the very end of the extension: opacity, and how much the mouth opens up.
			const float blend = river.MouthLength > 0.0f ? 1.0f - glm::smoothstep(total - river.MouthLength * 0.65f, total, arc[i]) : 1.0f;
			// the spring: the ribbon rises out of the ground, a rounded tip that comes clear over its first metres (not a cut-off end)
			const float spring = glm::smoothstep(0.0f, 3.0f, arc[i]);
			const float width = s.Half * (1.0f + (river.Sea ? 0.2f : 0.7f) * (1.0f - blend)) * glm::mix(0.3f, 1.0f, std::sqrt(spring));
			for (int c = 0; c < columns; ++c)
			{
				const float u = static_cast<float>(c) / static_cast<float>(columns - 1) * 2.0f - 1.0f;   // -1..1 across
				Vertex v;
				v.Position = { s.P.x + side.x * u * width, s.P.y, s.P.z + side.y * u * width };
				// x = opacity toward the lake (the shader reads it in place of a normal); z = the half-width in metres of this row, widened
				// at the mouth (T139, for the shader's bank foam; no shader reads it yet)
				v.Normal = { blend * glm::smoothstep(0.0f, 5.0f, arc[i]), 1.0f + fallAmount[i], width };   // (y: 1 + how much it is a waterfall)
				v.UV = { u, arc[i] / 4.0f };
				// xy = flow direction (xz), z = speed m/s (slower toward the banks), w = |across|
				v.Tangent = { dir.x, dir.y, s.Speed * (1.0f - 0.55f * u * u), std::fabs(u) };
				g.RiverVertices.push_back(v);
			}
		}
		for (size_t i = 0; i + 1 < count; ++i)
			for (int c = 0; c + 1 < columns; ++c)
			{
				const uint32_t a = static_cast<uint32_t>(i) * columns + static_cast<uint32_t>(c), b = a + 1, d = a + columns, e = d + 1;
				g.RiverIndices.insert(g.RiverIndices.end(), { a, d, b, b, d, e });
			}
		return g;
	}
}
