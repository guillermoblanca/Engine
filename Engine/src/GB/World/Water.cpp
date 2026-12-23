#include "Water.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	WaterSurface::WaterSurface(float size, uint32_t subdivisions)
		: m_Geometry(std::make_shared<const WaterGeometry>(MakeLakeGeometry(size, subdivisions))) {}

	WaterSurface::WaterSurface(float size, uint32_t subdivisions, const ShoreField& shore, glm::vec2 centre)
	{
		WaterGeometry g = MakeLakeGeometry(size, subdivisions);
		const uint32_t stride = subdivisions + 1;
		g.Shore.reserve(static_cast<size_t>(stride) * stride);
		for (uint32_t j = 0; j < stride; ++j)
			for (uint32_t i = 0; i < stride; ++i)
			{
				const float u = static_cast<float>(i) / static_cast<float>(subdivisions), v = static_cast<float>(j) / static_cast<float>(subdivisions);
				const ShoreSample s = shore.At(centre.x + (u - 0.5f) * size, centre.y + (0.5f - v) * size);
				g.Shore.push_back({ s.Distance, s.Beach, s.Away });
			}
		m_Geometry = std::make_shared<const WaterGeometry>(std::move(g));
		Position = { centre.x, 0.0f, centre.y };
	}

	WaterSurface::WaterSurface(const RiverData& river, float widthScale)
		: m_Geometry(std::make_shared<const WaterGeometry>(MakeRiverGeometry(river, widthScale))) {}

	float WaterSurface::HeightAt(float x, float z, float time) const
	{
		const WaterParams& p = Params;
		const glm::vec2 base = glm::length(p.Direction) > 1e-4f ? glm::normalize(p.Direction) : glm::vec2(1.0f, 0.0f);
		float h = 0.0f;
		for (int i = 0; i < WaveSet::Count; ++i)
		{
			const float a = WaveSet::Angle[i], c = std::cos(a), s = std::sin(a);
			const glm::vec2 d(base.x * c - base.y * s, base.x * s + base.y * c);
			const float len = p.WaveLength * WaveSet::Length[i];
			const float k = 6.2831853f / len;
			const float speed = std::sqrt(9.81f / k);
			const float amp = p.WaveHeight * WaveSet::Amp[i] * (i == 0 ? 1.0f : p.Choppiness);
			h += amp * std::sin(k * (d.x * x + d.y * z) - k * speed * time);
		}
		if (p.Surf > 0.0f && HasShore())
		{
			const float n = static_cast<float>(m_Geometry->GridSubdivisions);
			const float u = std::clamp(((x - Position.x) / m_Geometry->GridSize + 0.5f) * n, 0.0f, n - 0.001f), v = std::clamp((0.5f - (z - Position.z) / m_Geometry->GridSize) * n, 0.0f, n - 0.001f);
			const size_t i = static_cast<size_t>(u), j = static_cast<size_t>(v), stride = m_Geometry->GridSubdivisions + 1;
			const float fu = u - static_cast<float>(i), fv = v - static_cast<float>(j);
			const auto& g = m_Geometry->Shore;
			const glm::vec4 s = glm::mix(glm::mix(g[j * stride + i], g[j * stride + i + 1], fu), glm::mix(g[(j + 1) * stride + i], g[(j + 1) * stride + i + 1], fu), fv);
			h += SurfAt({ s.x, s.y, { s.z, s.w } }, { x, z }, time, p.Surf).Height;
		}
		return h;
	}
}
