// A continent's climate (GB/World/Climate.h, the "climate" node, WorldType::Continent): the zones' weights are a partition, they change by
// broad bands (no hard line between neighbouring samples), the climate of a place depends only on where it is and the seed (so regions made
// apart agree on their border), a continent map holds all three zones, and its trees follow them (thorn trees in the steppe, conifers and
// birches in the taiga). The colder zones (tundra), the hotter (desert) and the marsh (wetland) appear on some seeds; a desert holds oases
// (ponds with palms round them). Every other world is temperate everywhere.
#include "GB/World/Climate.h"
#include "GB/World/WorldGen.h"
#include "GB/World/Terrain.h"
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
		bool sawTaiga = false, sawSteppe = false, sawTemperate = false, sawDesert = false, sawTundra = false;
		for (int j = -60; j <= 60; ++j)
			for (int i = -60; i <= 60; ++i)
			{
				const glm::vec2 p(static_cast<float>(i) * 20.0f, static_cast<float>(j) * 20.0f);
				const ClimateSample s = SampleClimate(p, 5.0f, 7u);
				float sum = 0.0f;
				for (float v : s.Weights) sum += v;
				worstSum = std::max(worstSum, std::abs(sum - 1.0f));
				const ClimateSample n = SampleClimate(p + glm::vec2(2.0f, 0.0f), 5.0f, 7u);
				for (size_t k = 0; k < n.Weights.size(); ++k) worstStep = std::max(worstStep, std::abs(n.Weights[k] - s.Weights[k]));
				sawTemperate |= s.Dominant() == ClimateZone::Temperate;
				sawTaiga |= s.Dominant() == ClimateZone::Taiga;
				sawSteppe |= s.Dominant() == ClimateZone::Steppe;
				sawDesert |= s.Dominant() == ClimateZone::Desert;
				sawTundra |= s.Dominant() == ClimateZone::Tundra;
			}
		Check(worstSum < 1e-4f, "the zones' weights sum to 1");
		Check(worstStep < 0.08f, "two metres never jump from one zone to another (worst " + std::to_string(worstStep) + ")");
		Check(sawTemperate && sawTaiga && sawSteppe && sawDesert && sawTundra, "a few kilometres hold the zones of temperature, from tundra to desert");
		ClimateSample marsh = SampleClimate({ 0.0f, 0.0f }, 0.0f, 7u);
		AddWetland(marsh, 0.6f);
		float sum = 0.0f;
		for (float v : marsh.Weights) sum += v;
		Check(std::abs(sum - 1.0f) < 1e-5f && marsh.Of(ClimateZone::Wetland) > 0.0f, "a marsh takes its share and the weights still sum to 1");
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
		Check(w.HasClimate() && w.TemperatureField.N > 1 && w.VariantField.N > 1, "a continent publishes its climate");
		float share[kClimateZoneCount] = {};
		int n = 0;
		for (float z = -170.0f; z <= 170.0f; z += 10.0f)
			for (float x = -170.0f; x <= 170.0f; x += 10.0f, ++n)
			{
				const ClimateSample c = w.ClimateAt(x, z);
				for (int k = 0; k < kClimateZoneCount; ++k) share[k] += c.Weights[static_cast<size_t>(k)];
			}
		for (float& s : share) s /= static_cast<float>(n);
		std::printf("continent 5: temperate %.2f taiga %.2f steppe %.2f desert %.2f\n", share[0], share[1], share[2], share[3]);
		Check(share[0] > 0.08f && share[1] > 0.08f && share[2] > 0.08f && share[3] > 0.03f, "continent 5 holds temperate, taiga, steppe and desert");
		int thornOutOfSteppe = 0, thorn = 0, taigaTrees = 0, taigaConiferOrBirch = 0;
		for (const TreePlacement& t : w.Trees)
		{
			const ClimateSample c = w.ClimateAt(t.Position.x, t.Position.z);
			if (t.Variant >= 7 && t.Variant <= 9) { ++thorn; if (c.Of(ClimateZone::Steppe) < 0.02f) ++thornOutOfSteppe; }
			if (c.Of(ClimateZone::Taiga) > 0.9f) { ++taigaTrees; if ((t.Variant >= 3 && t.Variant <= 5) || (t.Variant >= 10 && t.Variant <= 15)) ++taigaConiferOrBirch; }
		}
		Check(thorn > 5 && thornOutOfSteppe == 0, "thorn trees grow in the steppe only (" + std::to_string(thorn) + ", " + std::to_string(thornOutOfSteppe) + " outside)");
		Check(taigaTrees > 20 && taigaConiferOrBirch * 10 >= taigaTrees * 9, "the deep taiga is conifers and birches");
		// its desert's oasis: a pond, palms round it, green
		const auto& ponds = w.TerrainRef->Water().MoreLakes();
		int oases = 0;
		for (const LakeBody& pond : ponds)
		{
			if (w.ClimateAt(pond.Center.x, pond.Center.y).Of(ClimateZone::Desert) < 0.3f) continue;
			++oases;
			int palms = 0;
			for (const TreePlacement& t : w.Trees)
				if (t.Variant >= 20 && t.Variant <= 22 && glm::distance(glm::vec2(t.Position.x, t.Position.z), pond.Center) < pond.Radius + 20.0f) ++palms;
			Check(palms >= 6, "an oasis has a grove of palms (" + std::to_string(palms) + ")");
			const glm::vec2 shore = pond.Center + glm::vec2(pond.Radius + 4.0f, 0.0f);
			Check(w.GrassDensityAt(shore.x, shore.y) > 0.05f, "grass grows by an oasis");
		}
		Check(oases >= 1, "continent 5's desert has an oasis");
	}

	// a desert world: oases in the hollows between its dunes, each with its palms; none of them on a crest
	{
		WorldDesc desc;
		desc.Type = WorldType::Desert;
		desc.Seed = 3;
		desc.Resolution = 257;
		const GeneratedWorld w = WorldGenerator().GenerateData(desc);
		const auto& ponds = w.TerrainRef->Water().MoreLakes();
		Check(!ponds.empty(), "a desert has oases");
		for (const LakeBody& pond : ponds)
		{
			Check(w.BiomeAt(pond.Center.x, pond.Center.y) == Biome::Water, "an oasis's pond is water");
			int palms = 0;
			for (const TreePlacement& t : w.Trees)
				if (glm::distance(glm::vec2(t.Position.x, t.Position.z), pond.Center) < pond.Radius + 20.0f) ++palms;
			Check(palms >= 6, "a desert oasis has palms (" + std::to_string(palms) + ")");
		}
	}

	// any other world is temperate everywhere
	{
		WorldDesc desc;
		desc.Seed = 5;
		desc.Resolution = 161;
		const GeneratedWorld w = WorldGenerator().GenerateData(desc);
		Check(!w.HasClimate() && w.ClimateAt(10.0f, 10.0f).Of(ClimateZone::Temperate) == 1.0f, "a temperate world has no zones");
	}
	return failures == 0 ? 0 : 1;
}
