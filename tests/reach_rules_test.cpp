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
	Check(GB::LoadEconomyRules(R"({ "economy": { "reach": { "camp": 35, "settled": 50, "perHome": 4, "homesMax": 6, "perPathCell": 0.1, "pathMax": 16, "max": 90, "huntBeyond": 30, "perQuality": 16 } } })", e).empty(), "the reach loads");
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
	Check(Near(GB::WorkReach::Compute(r, c, false, 0, 0, 1.0f).Radius, 35.0f), "the quality of life widens no nomad clan: 35");
	Check(Near(GB::WorkReach::Compute(r, c, true, 0, 0, 0.5f).Radius, 58.0f), "settled, half the quality reached (perQuality 16): 58");
	Check(Near(GB::WorkReach::Compute(r, c, true, 9, 1000, 1.0f).Radius, 90.0f), "and within max: 90");
	Check(!GB::LoadEconomyRules(R"({ "economy": { "reach": { "camp": 35, "ai": 70 } } })", e).empty(), "reach.ai is gone (UNI-2: one rule for every clan)");
	Check(GB::LoadEconomyRules(R"({ "economy": { "reach": { "camp": 35, "settled": 50, "perHome": 4, "homesMax": 6, "perPathCell": 0.1, "pathMax": 16, "max": 90, "huntBeyond": 30, "perQuality": 16, "qualityDays": 32 } } })", e).empty()
		&& Near(e.Reach.PerQuality, 16.0f) && Near(e.Reach.QualityDays, 32.0f), "perQuality and qualityDays load");
	const GB::WorkReach::Area a = GB::WorkReach::Compute(r, c, false, 0, 0);
	Check(a.Within(c + glm::vec2(34.0f, 0.0f)) && !a.Within(c + glm::vec2(36.0f, 0.0f)), "within 35, not at 36");
	Check(a.Within(c + glm::vec2(64.0f, 0.0f), a.HuntBeyond) && !a.Within(c + glm::vec2(66.0f, 0.0f), a.HuntBeyond), "a hunt: within 65");
	Check(GB::WorkReach::Why(a, c).empty(), "no reason inside");
	Check(GB::WorkReach::Why(a, c + glm::vec2(40.0f, 0.0f)).rfind(GB::WorkReach::kOutside, 0) == 0, "the reason outside starts with outside_reach");
	const std::string line = GB::WorkReach::Line(1, a);
	Check(line == "reach clan=1 r=35.0 center=10.0,-4.0 settled=0 base=35 homes=0 path=0.0 gather=0", line.c_str());
	// UNI-3: gathering trips past the ring (reach.gatherBeyond; settled, gatherBeyondSettled when given)
	Check(GB::LoadEconomyRules(R"({ "economy": { "reach": { "camp": 35, "settled": 50, "max": 90, "gatherBeyond": 40 } } })", e).empty() && Near(e.Reach.GatherBeyond, 40.0f), "gatherBeyond loads");
	const GB::WorkReach::Area g = GB::WorkReach::Compute(e.Reach, c, false, 0, 0);
	Check(Near(g.GatherBeyond, 40.0f) && g.Within(c + glm::vec2(74.0f, 0.0f), g.GatherBeyond) && !g.Within(c + glm::vec2(76.0f, 0.0f), g.GatherBeyond) && !g.Within(c + glm::vec2(36.0f, 0.0f)), "a gathering trip: within 75, the ring still 35");
	Check(Near(GB::WorkReach::Compute(e.Reach, c, true, 0, 0).GatherBeyond, 40.0f), "settled without gatherBeyondSettled: gatherBeyond");
	Check(GB::LoadEconomyRules(R"({ "economy": { "reach": { "camp": 35, "settled": 50, "max": 90, "gatherBeyond": 40, "gatherBeyondSettled": 60 } } })", e).empty() && Near(GB::WorkReach::Compute(e.Reach, c, true, 0, 0).GatherBeyond, 60.0f) && Near(GB::WorkReach::Compute(e.Reach, c, false, 0, 0).GatherBeyond, 40.0f), "gatherBeyondSettled: settled only");
	Check(GB::WorkReach::Line(1, GB::WorkReach::Compute(e.Reach, c, false, 0, 0)) == "reach clan=1 r=35.0 center=10.0,-4.0 settled=0 base=35 homes=0 path=0.0 gather=40", "the line ends with gather=");
	if (failures == 0) std::printf("reach_rules: ok\n");
	return failures == 0 ? 0 : 1;
}
