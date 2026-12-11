// O5 (ARRANQUE_NOMADA §D3.7): the formula of the work reach (GB/Game/WorkReach.h) on fixed rules, the "reach" part of the economy read from JSON,
// and the reason a place outside it is refused. CPU only, no world.
#include "GB/Game/Economy.h"
#include "GB/Game/WorkReach.h"
#include <cmath>
#include <cstdio>
#include <string>

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
	}
	bool Near(float a, float b) { return std::abs(a - b) < 1e-3f; }
}

int GBTest_reach_rules(int, char**)
{
	GB::EconomyRules e;
	Check(!e.Reach.On(), "without the section there is no reach");
	Check(GB::LoadEconomyRules(R"({ "economy": { "reach": { "camp": 35, "settled": 50, "perHome": 4, "homesMax": 6, "perPathCell": 0.1, "pathMax": 16, "max": 90, "huntBeyond": 30 } } })", e).empty(), "the reach loads");
	Check(e.Reach.On(), "the reach is on");
	Check(!GB::LoadEconomyRules(R"({ "economy": { "reach": { "camp": 35, "nope": 1 } } })", e).empty(), "an unknown key is refused");
	const GB::ReachRules& r = e.Reach;
	const glm::vec2 c(10.0f, -4.0f);
	Check(Near(GB::WorkReach::Compute(r, c, false, 0, 0).Radius, 35.0f), "a nomad clan: 35");
	Check(Near(GB::WorkReach::Compute(r, c, true, 0, 0).Radius, 50.0f), "settled: 50");
	Check(Near(GB::WorkReach::Compute(r, c, true, 1, 0).Radius, 54.0f), "settled with one home: 54");
	Check(Near(GB::WorkReach::Compute(r, c, true, 9, 0).Radius, 74.0f), "the homes count homesMax at most: 74");
	Check(Near(GB::WorkReach::Compute(r, c, true, 6, 100).Radius, 84.0f), "100 path cells: +10");
	Check(Near(GB::WorkReach::Compute(r, c, true, 6, 1000).Radius, 90.0f), "the paths count pathMax at most and R max: 90");
	Check(Near(GB::WorkReach::Compute(r, c, false, 0, 0, 70.0f).Radius, 70.0f), "a base given (reach.ai): 70");
	const GB::WorkReach::Area a = GB::WorkReach::Compute(r, c, false, 0, 0);
	Check(a.Within(c + glm::vec2(34.0f, 0.0f)) && !a.Within(c + glm::vec2(36.0f, 0.0f)), "within 35, not at 36");
	Check(a.Within(c + glm::vec2(64.0f, 0.0f), a.HuntBeyond) && !a.Within(c + glm::vec2(66.0f, 0.0f), a.HuntBeyond), "a hunt: within 65");
	Check(GB::WorkReach::Why(a, c).empty(), "no reason inside");
	Check(GB::WorkReach::Why(a, c + glm::vec2(40.0f, 0.0f)).rfind(GB::WorkReach::kOutside, 0) == 0, "the reason outside starts with outside_reach");
	const std::string line = GB::WorkReach::Line(1, a);
	Check(line == "reach clan=1 r=35.0 center=10.0,-4.0 settled=0 base=35 homes=0 path=0.0", line.c_str());
	if (failures == 0) std::printf("reach_rules: ok\n");
	return failures == 0 ? 0 : 1;
}
