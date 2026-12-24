#include "Occlusion.h"
#include "GB/Scene/Camera.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	GroundOccluder GroundOccluder::Under(const std::function<float(float x, float z)>& height, glm::vec2 min, glm::vec2 max, float cell, float sample)
	{
		GroundOccluder grid;
		grid.Min = min;
		const int per = std::max(1, static_cast<int>(std::ceil(cell / std::max(sample, 1e-3f))));   // samples a cell
		grid.Cell = cell;
		const float side = std::min(max.x - min.x, max.y - min.y);
		grid.Points = static_cast<int>(std::floor(side / cell)) + 1;
		if (grid.Empty()) return {};
		const float step = cell / static_cast<float>(per);
		const int n = (grid.Points - 1) * per + 1;
		const size_t row = static_cast<size_t>(n);
		std::vector<float> fine(row * row);
		grid.Lowest = 1e30f;
		for (int j = 0; j < n; ++j)
			for (int i = 0; i < n; ++i)
				grid.Lowest = std::min(grid.Lowest, fine[static_cast<size_t>(j) * row + static_cast<size_t>(i)] = height(min.x + step * static_cast<float>(i), min.y + step * static_cast<float>(j)));
		// (the lowest within a cell, along x and then along z)
		std::vector<float> across(static_cast<size_t>(grid.Points) * row);
		for (int j = 0; j < n; ++j)
			for (int p = 0; p < grid.Points; ++p)
			{
				float low = 1e30f;
				for (int i = std::max(0, (p - 1) * per); i <= std::min(n - 1, (p + 1) * per); ++i) low = std::min(low, fine[static_cast<size_t>(j) * row + static_cast<size_t>(i)]);
				across[static_cast<size_t>(j) * static_cast<size_t>(grid.Points) + static_cast<size_t>(p)] = low;
			}
		grid.Heights.resize(static_cast<size_t>(grid.Points) * static_cast<size_t>(grid.Points));
		for (int q = 0; q < grid.Points; ++q)
			for (int p = 0; p < grid.Points; ++p)
			{
				float low = 1e30f;
				for (int j = std::max(0, (q - 1) * per); j <= std::min(n - 1, (q + 1) * per); ++j) low = std::min(low, across[static_cast<size_t>(j) * static_cast<size_t>(grid.Points) + static_cast<size_t>(p)]);
				grid.Heights[static_cast<size_t>(q) * static_cast<size_t>(grid.Points) + static_cast<size_t>(p)] = low;
			}
		return grid;
	}

	float GroundOccluder::LowestIn(float x, float z, float radius) const
	{
		const int i0 = static_cast<int>(std::floor((x - radius - Min.x) / Cell)), i1 = static_cast<int>(std::floor((x + radius - Min.x) / Cell)) + 1;
		const int j0 = static_cast<int>(std::floor((z - radius - Min.y) / Cell)), j1 = static_cast<int>(std::floor((z + radius - Min.y) / Cell)) + 1;
		if (i0 < 0 || j0 < 0 || i1 >= Points || j1 >= Points) return -1e30f;
		float low = 1e30f;
		for (int j = j0; j <= j1; ++j)
			for (int i = i0; i <= i1; ++i) low = std::min(low, Heights[static_cast<size_t>(j) * static_cast<size_t>(Points) + static_cast<size_t>(i)]);
		return low;
	}

	void OcclusionBuffer::Draw(const GroundOccluder& grid, const Camera& camera, float aspect)
	{
		m_On = !grid.Empty() && !camera.Orthographic;
		if (!m_On) return;
		m_Eye = camera.Position;
		m_Forward = camera.GetForward();
		m_Right = glm::normalize(glm::cross(m_Forward, camera.Up));
		m_Up = glm::cross(m_Right, m_Forward);
		const float t = std::tan(0.5f * glm::radians(camera.FovYDegrees));
		m_Scale = { 1.0f / (t * aspect), 1.0f / t };
		m_Near = std::max(camera.NearPlane, 0.01f);

		const size_t points = static_cast<size_t>(grid.Points);
		m_Seen.resize(points * points);
		for (size_t j = 0; j < points; ++j)
			for (size_t i = 0; i < points; ++i)
			{
				const glm::vec3 d = glm::vec3(grid.Min.x + grid.Cell * static_cast<float>(i), grid.Heights[j * points + i], grid.Min.y + grid.Cell * static_cast<float>(j)) - m_Eye;
				const float w = glm::dot(d, m_Forward);
				if (w <= m_Near) { m_Seen[j * points + i] = glm::vec3(0.0f); continue; }
				const float k = 1.0f / w;
				m_Seen[j * points + i] = { (glm::dot(d, m_Right) * k * m_Scale.x * 0.5f + 0.5f) * Width, (glm::dot(d, m_Up) * k * m_Scale.y * 0.5f + 0.5f) * Height, k };
			}

		m_Raw.assign(static_cast<size_t>(Width) * Height, 0.0f);
		// The nearest of the ground at each pixel's centre. 1 / depth is linear over a triangle's picture. A triangle that crosses the near plane is left
		// out: it hides nothing.
		const auto triangle = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c)
		{
			if (a.z <= 0.0f || b.z <= 0.0f || c.z <= 0.0f) return;
			const float x0 = std::min({ a.x, b.x, c.x }), x1 = std::max({ a.x, b.x, c.x }), y0 = std::min({ a.y, b.y, c.y }), y1 = std::max({ a.y, b.y, c.y });
			if (x1 <= 0.0f || y1 <= 0.0f || x0 >= static_cast<float>(Width) || y0 >= static_cast<float>(Height)) return;
			const int i0 = std::max(0, static_cast<int>(std::ceil(x0 - 0.5f))), i1 = std::min(Width - 1, static_cast<int>(std::floor(std::min(x1, static_cast<float>(Width)) - 0.5f)));
			const int j0 = std::max(0, static_cast<int>(std::ceil(y0 - 0.5f))), j1 = std::min(Height - 1, static_cast<int>(std::floor(std::min(y1, static_cast<float>(Height)) - 0.5f)));
			if (i0 > i1 || j0 > j1) return;
			const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
			if (std::fabs(area) < 1e-9f) return;
			const float inv = 1.0f / area;
			// (the weights of b and c, and 1 / depth, as planes over the picture)
			const float ubx = (c.y - a.y) * inv, uby = -(c.x - a.x) * inv, ucx = -(b.y - a.y) * inv, ucy = (b.x - a.x) * inv;
			const float kx = ubx * (b.z - a.z) + ucx * (c.z - a.z), ky = uby * (b.z - a.z) + ucy * (c.z - a.z);
			const float lowest = std::min({ a.z, b.z, c.z });
			for (int j = j0; j <= j1; ++j)
			{
				const float py = static_cast<float>(j) + 0.5f - a.y;
				float* out = &m_Raw[static_cast<size_t>(j) * Width];
				for (int i = i0; i <= i1; ++i)
				{
					const float px = static_cast<float>(i) + 0.5f - a.x, ub = ubx * px + uby * py, uc = ucx * px + ucy * py;
					if (ub < 0.0f || uc < 0.0f || ub + uc > 1.0f) continue;
					out[i] = std::max(out[i], std::max(a.z + kx * px + ky * py, lowest));
				}
			}
		};
		for (size_t j = 0; j + 1 < points; ++j)
			for (size_t i = 0; i + 1 < points; ++i)
			{
				const glm::vec3 &a = m_Seen[j * points + i], &b = m_Seen[j * points + i + 1], &c = m_Seen[(j + 1) * points + i], &d = m_Seen[(j + 1) * points + i + 1];
				triangle(a, b, d);
				triangle(a, d, c);
			}

		// the farthest of each pixel and the eight round it (at the picture's edge, of those there are)
		m_Row.resize(m_Raw.size());
		m_Far.resize(m_Raw.size());
		for (int j = 0; j < Height; ++j)
		{
			const float* in = &m_Raw[static_cast<size_t>(j) * Width];
			float* out = &m_Row[static_cast<size_t>(j) * Width];
			for (int i = 0; i < Width; ++i) out[i] = std::min({ in[std::max(i - 1, 0)], in[i], in[std::min(i + 1, Width - 1)] });
		}
		for (int j = 0; j < Height; ++j)
		{
			const float *up = &m_Row[static_cast<size_t>(std::max(j - 1, 0)) * Width], *in = &m_Row[static_cast<size_t>(j) * Width], *down = &m_Row[static_cast<size_t>(std::min(j + 1, Height - 1)) * Width];
			float* out = &m_Far[static_cast<size_t>(j) * Width];
			for (int i = 0; i < Width; ++i) out[i] = std::min({ up[i], in[i], down[i] });
		}
		static_assert(Width % Tile == 0 && Height % Tile == 0);
		m_Tiles.assign(static_cast<size_t>(Width / Tile) * (Height / Tile), 1e30f);
		for (int j = 0; j < Height; ++j)
			for (int i = 0; i < Width; ++i)
			{
				float& low = m_Tiles[static_cast<size_t>(j / Tile) * (Width / Tile) + static_cast<size_t>(i / Tile)];
				low = std::min(low, m_Far[static_cast<size_t>(j) * Width + static_cast<size_t>(i)]);
			}
	}

	bool OcclusionBuffer::Behind(glm::vec2 low, glm::vec2 high, float nearest) const
	{
		// (what is out of the picture is not seen anyway)
		const int i0 = std::max(0, static_cast<int>(std::floor((low.x * 0.5f + 0.5f) * Width))), i1 = std::min(Width - 1, static_cast<int>(std::floor((std::min(high.x, 1.0f) * 0.5f + 0.5f) * Width)));
		const int j0 = std::max(0, static_cast<int>(std::floor((low.y * 0.5f + 0.5f) * Height))), j1 = std::min(Height - 1, static_cast<int>(std::floor((std::min(high.y, 1.0f) * 0.5f + 0.5f) * Height)));
		if (i0 > i1 || j0 > j1) return false;
		const float k = 1.0f / nearest;
		for (int tj = j1 / Tile; tj >= j0 / Tile; --tj)   // (from its top: what shows over a hill shows there first)
			for (int ti = i0 / Tile; ti <= i1 / Tile; ++ti)
			{
				if (m_Tiles[static_cast<size_t>(tj) * (Width / Tile) + static_cast<size_t>(ti)] > k) continue;
				for (int j = std::min(j1, tj * Tile + Tile - 1); j >= std::max(j0, tj * Tile); --j)
				{
					const float* in = &m_Far[static_cast<size_t>(j) * Width];
					for (int i = std::max(i0, ti * Tile); i <= std::min(i1, ti * Tile + Tile - 1); ++i)
						if (in[i] <= k) return false;
				}
			}
		return true;
	}

	bool OcclusionBuffer::Hidden(const glm::vec3& centre, float radius) const
	{
		if (!m_On) return false;
		const glm::vec3 d = centre - m_Eye;
		const float w = glm::dot(d, m_Forward), nearest = w - radius;
		if (nearest <= m_Near) return false;
		const glm::vec2 at(glm::dot(d, m_Right), glm::dot(d, m_Up)), lo = at - radius, hi = at + radius;
		const float close = 1.0f / nearest, away = 1.0f / (w + radius);
		const auto low = [&](float v) { return v * (v < 0.0f ? close : away); };
		const auto high = [&](float v) { return v * (v > 0.0f ? close : away); };
		return Behind({ std::max(low(lo.x) * m_Scale.x, -1.0f), std::max(low(lo.y) * m_Scale.y, -1.0f) }, { high(hi.x) * m_Scale.x, high(hi.y) * m_Scale.y }, nearest);
	}

	bool OcclusionBuffer::HiddenBox(const glm::vec3& min, const glm::vec3& max) const
	{
		if (!m_On) return false;
		glm::vec2 low(1e30f), high(-1e30f);
		float nearest = 1e30f;
		for (int c = 0; c < 8; ++c)
		{
			const glm::vec3 d = glm::vec3((c & 1) ? max.x : min.x, (c & 2) ? max.y : min.y, (c & 4) ? max.z : min.z) - m_Eye;
			const float w = glm::dot(d, m_Forward);
			if (w <= m_Near) return false;
			const glm::vec2 at = glm::vec2(glm::dot(d, m_Right), glm::dot(d, m_Up)) * m_Scale / w;
			low = glm::min(low, at);
			high = glm::max(high, at);
			nearest = std::min(nearest, w);
		}
		return Behind(glm::max(low, glm::vec2(-1.0f)), high, nearest);
	}
}
