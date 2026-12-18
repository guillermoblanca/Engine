// D55: the viability of a nomad start (GB/Game/StartSites.h, documentation/01_diseno/NIVELES.md). A small synthetic ground: a lake east of
// x = 40, one graph site by it and one far from it, a few wild nodes. Checked on the CPU:
//  * the camp by the water with flint, stone, food and branches near passes ("");
//  * the camp far from the water fails, and says it is the water;
//  * fewer sites than clans fail, by the graph alone too; no flint fails with "flint"; the rules read from JSON.
#include "GB/Game/StartSites.h"
#include "GB/Gameplay/WorldResources.h"
#include "GB/World/Settle.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
		else std::printf("ok: %s\n", what.c_str());
	}

	GB::SettlementSite Site(int rank, glm::vec2 at, float water)
	{
		GB::SettlementSite s;
		s.Rank = rank;
		s.Position = at;
		s.WaterDistance = water;
		return s;
	}

	GB::ResourceSpot Spot(const char* node, float x, float z)
	{
		GB::ResourceSpot s;
		s.Node = node;
		s.Position = { x, 0.0f, z };
		return s;
	}
}

int GBTest_start_viability(int, char**)
{
	using namespace GB;
	ResourceGround ground;   // 1 km square; a lake 1 m deep east of x = 40
	ground.Min = { -500.0f, -500.0f };
	ground.Max = { 500.0f, 500.0f };
	ground.WaterDepth = [](float x, float) { return x > 40.0f ? 1.0f : 0.0f; };
	const std::vector<glm::vec2> rocks = { { -10.0f, 20.0f } };
	std::vector<ResourceSpot> nodes = { Spot("flint_outcrop", -100.0f, 0.0f), Spot("berry_bush", 10.0f, 10.0f), Spot("berry_bush", -15.0f, 5.0f),
		Spot("root_patch", 0.0f, -30.0f), Spot("young_tree", 5.0f, -5.0f) };
	for (int k = 0; k < 6; ++k) nodes.push_back(Spot("berry_bush", -20.0f - 5.0f * static_cast<float>(k), -20.0f));   // (9 food nodes within 80 m: FoodMin 8)
	StartViabilityRules rules;

	const std::vector<SettlementSite> near = { Site(0, { 0.0f, 0.0f }, 40.0f) };
	const std::vector<StartReach> one = MeasureStarts(near, ground, rocks, nodes, 1, rules);
	Check(one.size() == 1 && one[0].Water > 39.0f && one[0].Water < 42.0f, "the water 40 m east of the camp (" + std::to_string(one.empty() ? -1.0f : one[0].Water) + ")");
	Check(one.size() == 1 && one[0].FoodNear == 9 && one[0].Stone < 23.0f && one[0].Flint < 101.0f, "nine food nodes near, the rock as stone, the flint at 100 m");
	const std::string ok = JudgeStarts(one, 1, 1, rules);
	Check(ok.empty(), "a camp by the water with all it needs is playable (" + ok + ")");

	const std::vector<SettlementSite> far = { Site(0, { -400.0f, 0.0f }, 440.0f) };
	const std::string dry = JudgeStarts(MeasureStarts(far, ground, rocks, nodes, 1, rules), 1, 1, rules);
	Check(dry.find("drinkable water") != std::string::npos, "a camp 440 m from the water is not, and says why (" + dry + ")");
	Check(StartSitesViability(far, 1, rules).find("water") != std::string::npos && StartSitesViability(near, 1, rules).empty(), "the graph alone sees the same water");

	const std::string few = JudgeStarts(one, 1, 3, rules);
	Check(few.find("graph sites") != std::string::npos && StartSitesViability(near, 3, rules).find("graph sites") != std::string::npos, "one site for three clans fails (" + few + ")");

	nodes.erase(nodes.begin());
	const std::string flint = JudgeStarts(MeasureStarts(near, ground, rocks, nodes, 1, rules), 1, 1, rules);
	Check(flint.find("flint") != std::string::npos, "no flint on the map fails (" + flint + ")");

	StartViabilityRules read;
	Check(ParseStartViabilityRules(R"({ "presets": [], "viability": { "waterMax": 30, "flint": [ "x" ] } })", read).empty() && read.WaterMax == 30.0f && read.Flint.size() == 1,
		"the rules read from a presets document");
	Check(!ParseStartViabilityRules(R"({ "waterMax": -1 })", read).empty() && !ParseStartViabilityRules(R"({ "nope": 1 })", read).empty() && read.WaterMax == 30.0f,
		"a bad value or an unknown key is refused and changes nothing");
	Check(JudgeStarts(one, 1, 1, read).find("drinkable water") != std::string::npos, "with waterMax 30 the camp at 40 m fails");

	{   // the shipped thresholds (assets/data/presets.json "viability") read
		std::ifstream in(std::string(GB_ASSETS_DIR) + "/data/presets.json", std::ios::binary);
		const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		StartViabilityRules shipped;
		const std::string error = ParseStartViabilityRules(text, shipped);
		Check(!text.empty() && error.empty(), "assets/data/presets.json's viability block reads" + (error.empty() ? std::string() : ": " + error));
	}

	if (failures) { std::fprintf(stderr, "start_viability: %d failures\n", failures); return 1; }
	std::puts("start_viability: ok");
	return 0;
}
