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
		size_t best = 0;
		for (size_t k = 1; k < Weights.size(); ++k)
			if (Weights[k] > Weights[best]) best = k;
		return static_cast<ClimateZone>(best);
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
		s.Variant = std::clamp(0.5f + 1.8f * (TerrainNoise::Fbm(p.x / std::max(c.VariantPatch, 1.0f), p.y / std::max(c.VariantPatch, 1.0f), 3, seed * 41u + 13u) - 0.5f), 0.0f, 1.0f);
		const float T = s.Temperature;
		// from cold to hot, each zone taking what the colder ones left: tundra, taiga, (temperate), steppe, desert. Dry country turns to steppe
		// sooner and wet country later; only dry country turns to desert.
		const float tundra = 1.0f - Smooth(c.TundraBelow - c.Band, c.TundraBelow + c.Band, T);
		const float taiga = (1.0f - tundra) * (1.0f - Smooth(c.TaigaBelow - c.Band, c.TaigaBelow + c.Band, T));
		const float steppeLine = c.SteppeAbove + 0.25f * (0.5f - s.Dryness);
		const float warm = (1.0f - tundra - taiga) * Smooth(steppeLine - c.Band, steppeLine + c.Band, T);
		const float desertLine = c.DesertAbove + 0.5f * (0.55f - s.Dryness);
		const float desert = warm * Smooth(desertLine - c.Band, desertLine + c.Band, T) * Smooth(0.35f, 0.55f, s.Dryness);
		s.Of(ClimateZone::Tundra) = tundra;
		s.Of(ClimateZone::Taiga) = taiga;
		s.Of(ClimateZone::Steppe) = warm - desert;
		s.Of(ClimateZone::Desert) = desert;
		s.Of(ClimateZone::Wetland) = 0.0f;
		s.Of(ClimateZone::Temperate) = std::max(1.0f - tundra - taiga - warm, 0.0f);
		return s;
	}

	void AddWetland(ClimateSample& s, float amount)
	{
		amount = std::clamp(amount, 0.0f, 1.0f);
		for (ClimateZone z : { ClimateZone::Temperate, ClimateZone::Taiga, ClimateZone::Tundra })
		{
			const float moved = s.Of(z) * amount;
			s.Of(z) -= moved;
			s.Of(ClimateZone::Wetland) += moved;
		}
	}
}
