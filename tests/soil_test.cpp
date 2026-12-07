// The soil of the fields (GB/Gameplay/Farming.h, SoilRules): a plot grows and yields by its fertility, which starts at its land's own (the
// world's mask), a harvest takes the crop's draw (a legume gives back), the fallow brings it back to its land's own, and an amendment lifts
// it at once and, a little, the land itself: much less on poor land, so poor land is slow to make rich. The rules read from (and write back
// to) the economy's JSON, and a field's soil is saved.
#include "GB/Game/Economy.h"
#include "GB/Gameplay/Farming.h"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
	}
}

using namespace GB;

int GBTest_soil(int, char**)
{
	SoilRules soil;
	soil.On = true;
	CropDef grain;
	grain.Id = "grain"; grain.Seed = "grain_seed"; grain.StageSeconds = 100.0f; grain.Draw = 0.05f;
	const std::map<std::string, CropDef> crops{ { "grain", grain } };

	// 1. a field on poor and rich land: the plots start at the land's own; the rich one grows faster and gives more
	Field field("field 1", { 0.0f, 0.0f }, 2, 2, 2.0f);
	Check(!field.HasSoil() && field.YieldOf(0, 10, soil) == 10, "a field of no known soil yields as before");
	field.SetLand([](float x, float) { return x < 1.0f ? 0.1f : 0.9f; });
	Check(field.HasSoil() && std::fabs(field.Soil[0] - 0.1f) < 1e-6f && std::fabs(field.Land[1] - 0.9f) < 1e-6f, "the plots start at their land's own");
	for (FieldPlot& p : field.Plots) p = FieldPlot{ "sown", "grain", 0.0f, 1e6f };
	field.Update(60.0f, Season::Spring, false, 1e6f, crops, &soil);
	Check(field.Plots[1].Growth > field.Plots[0].Growth * 1.5f, "the rich plot grows faster than the poor one");
	Check(field.YieldOf(1, 10, soil) > field.YieldOf(0, 10, soil) + 5, "and gives more");
	Check(field.YieldOf(0, 10, soil) >= 1, "poor land still gives something");
	{
		Field plain = field;
		for (FieldPlot& p : plain.Plots) p = FieldPlot{ "sown", "grain", 0.0f, 1e6f };
		plain.Update(60.0f, Season::Spring, false, 1e6f, crops, nullptr);
		Check(std::fabs(plain.Plots[0].Growth - plain.Plots[1].Growth) < 1e-6f, "without soil rules both grow alike");
	}

	// 2. a harvest takes the draw; a legume gives back, up to what an amendment would reach; the fallow returns to the land's own
	field.Harvested(1, grain, soil);
	Check(std::fabs(field.Soil[1] - (field.Land[1] - 0.05f)) < 0.01f, "a harvest takes the crop's draw");
	CropDef lentils = grain;
	lentils.Draw = -0.02f;
	const float before = field.Soil[0];
	field.Harvested(0, lentils, soil);
	Check(field.Soil[0] > before, "a legume gives back to the soil");
	for (FieldPlot& p : field.Plots) p = FieldPlot{ "dug", "", 0.0f, 0.0f };
	field.Update(soil.RecoverSeconds * 3.0f, Season::Spring, false, 1.0f, crops, &soil);
	Check(std::fabs(field.Soil[1] - field.Land[1]) < 0.01f && std::fabs(field.Soil[0] - field.Land[0]) < 0.01f, "the fallow brings the plots back to their land's own");

	// 3. amending: the plot rises at once (up to Above over its land); the land itself rises a little, much less on poor land
	float poorSoil = 0.1f, poorLand = 0.1f, richSoil = 0.6f, richLand = 0.6f;
	soil.Amended(0.1f, poorSoil, poorLand);
	soil.Amended(0.1f, richSoil, richLand);
	Check(poorSoil > 0.15f && poorSoil <= 0.1f + soil.Above + 1e-6f, "an amendment lifts a poor plot");
	Check(poorLand > 0.1f && (poorLand - 0.1f) < 0.5f * (richLand - 0.6f), "a little stays in the land, less on poor land");
	float soilNow = 0.1f, land = 0.1f;
	int amendments = 0;
	while (land < 0.5f && amendments < 100000) { soil.Amended(0.1f, soilNow, land); ++amendments; }
	float soilMid = 0.5f, landMid = 0.5f;
	int fromMid = 0;
	while (landMid < 0.9f && fromMid < 100000) { soil.Amended(0.1f, soilMid, landMid); ++fromMid; }
	std::printf("amendments to make land of 0.1 into 0.5: %d; 0.5 into 0.9: %d\n", amendments, fromMid);
	Check(amendments > 60 && amendments < 100000 && amendments > fromMid, "making poor land fertile takes many amendments, more than making middling land rich");
	for (int k = 0; k < 50; ++k) soil.Amended(0.1f, soilNow, land);
	Check(soilNow <= std::min(1.0f, land + soil.Above) + 1e-5f, "a plot is never lifted more than Above over its land");

	// 4. the soil is saved with the field
	std::vector<Field> back;
	Check(FieldsFromJson(FieldsToJson({ field }), back) && back.size() == 1 && back[0].Soil == field.Soil && back[0].Land == field.Land, "the soil is saved and read back");
	Check(field.Report().find("soil ") != std::string::npos, "the field's report says its soil");

	// 5. the rules from the economy's JSON, and back
	EconomyRules rules;
	const std::string e = LoadEconomyRules(R"({ "economy": { "farming": { "soil": { "yieldRich": 1.8, "amend": { "bone": 0.05 } } },
		"crops": [ { "id": "beans", "seed": "bean_seed", "yield": { "beans": 4 }, "draw": -0.03 } ] } })", rules);
	Check(e.empty(), "the soil rules read: " + e);
	Check(rules.Farming.Soil.On && std::fabs(rules.Farming.Soil.YieldRich - 1.8f) < 1e-6f && rules.Farming.Soil.Amend.count("bone"), "with what they say");
	Check(rules.Crops.count("beans") && std::fabs(rules.Crops.at("beans").Draw + 0.03f) < 1e-6f, "a crop's draw reads");
	EconomyRules again;
	const std::string e2 = LoadEconomyRules("{ \"economy\": " + EconomyRulesToJson(rules) + " }", again);
	Check(e2.empty() && again.Farming.Soil == rules.Farming.Soil && again.Crops.at("beans").Draw == rules.Crops.at("beans").Draw, "and write back the same: " + e2);
	EconomyRules bad;
	Check(!LoadEconomyRules(R"({ "economy": { "farming": { "soil": { "amend": { "bone": 2 } } } } })", bad).empty(), "a gain over 1 is refused");
	Check(!LoadEconomyRules(R"({ "economy": { "farming": { "soil": { "fertile": 1 } } } })", bad).empty(), "an unknown soil key is refused");
	return failures == 0 ? 0 : 1;
}
