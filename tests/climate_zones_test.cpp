// A continent's climate (GB/World/Climate.h, the "climate" node, WorldType::Continent): the zones' weights are a partition, they change by
// broad bands (no hard line between neighbouring samples), the climate of a place depends only on where it is and the seed (so regions made
// apart agree on their border), a continent map holds all three zones, and its trees follow them (thorn trees in the steppe, conifers and
// birches in the taiga). Every other world is temperate everywhere.
#include "GB/World/Climate.h"
#include "GB/World/WorldGen.h"
#include <cmath>
#include <cstdio>
#include <string>

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
	}
}

using namespace GB;

int GBTest_climate_zones(int, char**)
{
	// the sampler: weights sum to 1, change smoothly, and colder higher up
	{
		float worstSum = 0.0f, worstStep = 0.0f;
		bool sawTaiga = false, sawSteppe = false, sawTemperate = false;
		for (int j = -60; j <= 60; ++j)
			for (int i = -60; i <= 60; ++i)
			{
				const glm::vec2 p(static_cast<float>(i) * 20.0f, static_cast<float>(j) * 20.0f);
				const ClimateSample s = SampleClimate(p, 5.0f, 7u);
				worstSum = std::max(worstSum, std::abs(s.Weights.x + s.Weights.y + s.Weights.z - 1.0f));
				const ClimateSample n = SampleClimate(p + glm::vec2(2.0f, 0.0f), 5.0f, 7u);
				worstStep = std::max(worstStep, glm::length(n.Weights - s.Weights));
				sawTemperate |= s.Dominant() == ClimateZone::Temperate;
				sawTaiga |= s.Dominant() == ClimateZone::Taiga;
				sawSteppe |= s.Dominant() == ClimateZone::Steppe;
			}
		Check(worstSum < 1e-4f, "the zones' weights sum to 1");
		Check(worstStep < 0.08f, "two metres never jump from one zone to another (worst " + std::to_string(worstStep) + ")");
		Check(sawTemperate && sawTaiga && sawSteppe, "a few kilometres hold all three zones");
		Check(SampleClimate({ 100.0f, 40.0f }, 80.0f, 7u).Temperature < SampleClimate({ 100.0f, 40.0f }, 0.0f, 7u).Temperature, "colder higher up");
		Check(SampleClimate({ 100.0f, 40.0f }, 3.0f, 7u).Temperature == SampleClimate({ 100.0f, 40.0f }, 3.0f, 7u).Temperature, "the same place, the same climate");
	}

	// a continent: all three zones on one map, the generated fields agree with the sampler, and the trees follow the zones
	{
		WorldDesc desc;
		desc.Type = WorldType::Continent;
		desc.Seed = 5;
		desc.Resolution = 257;
		const GeneratedWorld w = WorldGenerator().GenerateData(desc);
		Check(w.TaigaField.N > 1 && w.SteppeField.N > 1 && w.TemperatureField.N > 1, "a continent publishes its climate");
		float share[3] = { 0, 0, 0 };
		int n = 0;
		for (float z = -170.0f; z <= 170.0f; z += 10.0f)
			for (float x = -170.0f; x <= 170.0f; x += 10.0f, ++n)
			{
				const glm::vec3 wgt = w.ClimateAt(x, z).Weights;
				share[0] += wgt.x; share[1] += wgt.y; share[2] += wgt.z;
			}
		for (float& s : share) s /= static_cast<float>(n);
		std::printf("continent 5: temperate %.2f taiga %.2f steppe %.2f\n", share[0], share[1], share[2]);
		Check(share[0] > 0.08f && share[1] > 0.08f && share[2] > 0.08f, "a continent map holds all three zones");
		int thornOutOfSteppe = 0, thorn = 0, taigaTrees = 0, taigaConiferOrBirch = 0;
		for (const TreePlacement& t : w.Trees)
		{
			const glm::vec3 wgt = w.ClimateAt(t.Position.x, t.Position.z).Weights;
			if (t.Variant >= 7 && t.Variant <= 9) { ++thorn; if (wgt.z < 0.02f) ++thornOutOfSteppe; }
			if (wgt.y > 0.9f) { ++taigaTrees; if ((t.Variant >= 3 && t.Variant <= 5) || t.Variant >= 10) ++taigaConiferOrBirch; }
		}
		Check(thorn > 5 && thornOutOfSteppe == 0, "thorn trees grow in the steppe only (" + std::to_string(thorn) + ", " + std::to_string(thornOutOfSteppe) + " outside)");
		Check(taigaTrees > 20 && taigaConiferOrBirch * 10 >= taigaTrees * 9, "the deep taiga is conifers and birches");
	}

	// any other world is temperate everywhere
	{
		WorldDesc desc;
		desc.Seed = 5;
		desc.Resolution = 161;
		const GeneratedWorld w = WorldGenerator().GenerateData(desc);
		Check(w.TaigaField.N == 0 && w.ClimateAt(10.0f, 10.0f).Weights == glm::vec3(1.0f, 0.0f, 0.0f), "a temperate world has no zones");
	}
	return failures == 0 ? 0 : 1;
}
