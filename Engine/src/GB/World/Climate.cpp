#include "GB/World/Climate.h"
#include "GB/World/TerrainNoise.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	namespace
	{
		float Smooth(float a, float b, float x)
		{
			const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}
	}

	ClimateZone ClimateSample::Dominant() const
	{
		if (Weights.y >= Weights.x && Weights.y >= Weights.z) return ClimateZone::Taiga;
		if (Weights.z >= Weights.x) return ClimateZone::Steppe;
		return ClimateZone::Temperate;
	}

	ClimateSample SampleClimate(const glm::vec2& p, float height, uint32_t seed, const ClimateParams& c)
	{
		ClimateSample s;
		// the seed's "north": a direction in the plane, the same everywhere in the world
		const float angle = static_cast<float>(seed % 3600u) * 0.0017453293f + 0.7f;
		const glm::vec2 axis(std::cos(angle), std::sin(angle));
		const float across = glm::dot(p, axis) / std::max(c.Span, 1.0f);
		const float broad = TerrainNoise::Fbm(p.x / std::max(c.Patch, 1.0f), p.y / std::max(c.Patch, 1.0f), 3, seed * 31u + 7u) - 0.5f;
		s.Temperature = 0.5f + c.Offset + across + 2.0f * c.Variation * broad - c.Lapse * std::max(height, 0.0f);
		s.Dryness = std::clamp(0.5f + 1.6f * (TerrainNoise::Fbm(p.x / std::max(c.DryPatch, 1.0f), p.y / std::max(c.DryPatch, 1.0f), 3, seed * 37u + 11u) - 0.5f), 0.0f, 1.0f);
		const float taiga = 1.0f - Smooth(c.TaigaBelow - c.Band, c.TaigaBelow + c.Band, s.Temperature);
		// (dry country turns to steppe sooner, wet country later)
		const float steppeLine = c.SteppeAbove + 0.25f * (0.5f - s.Dryness);
		const float steppe = (1.0f - taiga) * Smooth(steppeLine - c.Band, steppeLine + c.Band, s.Temperature);
		s.Weights = { std::max(1.0f - taiga - steppe, 0.0f), taiga, steppe };
		return s;
	}
}
