// Buildings rebuilt better in place and the village that spreads with its people (GB/Game/BuildingUpgrades.h, VillageLayoutRules::GrowthFor,
// ReachRules::PerPerson). Checked: every in-place upgrade of the data keeps all the old building did; the planner raises the better one
// instead of the old, and not beside an old one it can rebuild; the bands of the outer zones and the reach grow past their people mark. CPU only.
#include "GB/Game/BuildingUpgrades.h"
#include "GB/Game/Economy.h"
#include "GB/Game/SettlementPlanner.h"
#include "GB/Game/VillageLayout.h"
#include "GB/Game/WorkReach.h"
#include "GB/Gameplay/Buildings.h"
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

using namespace GB;

int GBTest_building_upgrades(int, char**)
{
	std::map<std::string, BuildingDef> defs = DefaultBuildings();
	// ---- the data
	{
		int pairs = 0;
		for (const auto& [id, def] : defs)
			for (const std::string& old : def.Supersedes)
			{
				Check(defs.count(old) > 0, "a superseded building exists");
				if (!defs.count(old) || !UpgradesInPlace(defs.at(old))) continue;
				++pairs;
				if (!UpgradeCovers(def, defs.at(old))) std::fprintf(stderr, "FAIL: %s does not do all %s did\n", id.c_str(), old.c_str()), ++failures;
			}
		std::fprintf(stderr, "%d buildings are rebuilt in place\n", pairs);
		Check(pairs >= 4, "the palisade, the workbench, the fishing post and the forge are rebuilt in place");
		const BuildingDef* wall = BetterInPlace(defs, defs.at("palisade"));
		Check(wall && wall->Id == "stone_wall", "the palisade becomes a stone wall");
		Check(BetterInPlace(defs, defs.at("hut")) == nullptr && BetterInPlace(defs, defs.at("cache_pit")) == nullptr, "houses and food stores keep their own way");
		Check(UpgradeGains(defs.at("stone_wall"), defs.at("palisade")) == "defense 1 -> 3", UpgradeGains(defs.at("stone_wall"), defs.at("palisade")).c_str());
		BuildingDef lost = defs.at("craft_lodge");
		lost.Station.clear();
		Check(!UpgradeCovers(lost, defs.at("workbench")), "a building that loses the old one's station is no upgrade");
	}
	// ---- the planner
	{
		SettlementFacts f;
		f.Buildings = &defs;
		f.Alive = 8;
		f.MaxOpenSites = 2;
		for (int i = 0; i < 2; ++i) f.Sites.push_back({ &defs.at("longhouse"), { 30.0f + 9.0f * static_cast<float>(i), 0.0f }, true });   // (beds for all)
		f.Known = [](const BuildingDef& d) { return d.Id == "palisade" || d.Id == "stone_wall" || d.Id == "longhouse"; };
		auto wants = [&](const char* id) { for (const BuildingNeed& n : PlanBuildingNeeds(f)) if (n.Building == id) return true; return false; };
		Check(wants("stone_wall") && !wants("palisade"), "knowing both, the clan raises the stone wall, not the palisade");
		Check(!PlanBuildingNeeds(f).empty() && !PlanBuildingNeeds(f).front().Upgrade, "with nothing to rebuild, a new wall is a plain site");
		f.Sites.push_back({ &defs.at("palisade"), { 0.0f, 20.0f }, true });
		const BuildingNeed* wall = nullptr;
		const std::vector<BuildingNeed> needs = PlanBuildingNeeds(f);
		for (const BuildingNeed& n : needs) if (n.Building == "stone_wall") wall = &n;
		Check(wall && wall->Upgrade && wall->Near == glm::vec2(0.0f, 20.0f), "with a palisade standing, the wall is the palisade rebuilt in its place");
		Check(!wants("palisade"), "and no second palisade");
		f.Sites.push_back({ &defs.at("stone_wall"), { 0.0f, 20.0f }, false });
		Check(!wants("stone_wall"), "one rebuilding at a time");
		f.Sites.erase(f.Sites.end() - 2);   // the palisade came down; the wall stands
		f.Sites.back().Done = true;
		f.Known = [](const BuildingDef& d) { return d.Id == "palisade" || d.Id == "longhouse" || d.Id == "workbench"; };
		f.StationThere = [](const std::string&) { return true; };
		f.StationIsImprovised = [](const std::string&) { return true; };
		Check(!wants("palisade"), "no palisade beside the wall that replaced it, even if the wall cannot be paid now");
		f.Sites.push_back({ &defs.at("craft_lodge"), { 20.0f, 20.0f }, true });
		Check(!wants("workbench"), "no workbench beside the craft lodge that replaced it");
	}
	// ---- growth
	{
		VillageLayoutRules rules;
		rules.GrowFrom = 12;
		rules.GrowPerPerson = 0.5f;
		rules.GrowMost = 10.0f;
		rules.GrowZones = { "homes", "defense" };
		Check(Near(rules.GrowthFor(10), 0.0f) && Near(rules.GrowthFor(20), 4.0f) && Near(rules.GrowthFor(60), 10.0f), "the bands grow past 12 people, at most 10 m");
		VillageGrammar g;
		g.Bands = { { "homes", { 8.0f, 22.0f } }, { "civic", { 6.0f, 16.0f } }, { "defense", { 24.0f, 34.0f } } };
		LayoutFrame frame;
		frame.Grammar = &g;
		frame.Grow = 4.0f;
		frame.GrowZones = rules.GrowZones;
		Check(LayoutBandIn(frame, defs.at("hut")) == glm::vec2(8.0f, 26.0f), "the houses reach further out");
		Check(LayoutBandIn(frame, defs.at("healer_hut")) == glm::vec2(6.0f, 16.0f), "the core stays");
		Check(LayoutBandIn(frame, defs.at("palisade")) == glm::vec2(28.0f, 38.0f), "the walls move out with the edge");
		const VillageLayoutRules& shipped = DefaultVillageLayoutRules();
		Check(shipped.GrowPerPerson > 0.0f && !shipped.GrowZones.empty(), "the data has the village's growth");

		ReachRules r;
		r.Max = 90.0f;
		r.PerPerson = 2.0f;
		r.PeopleFrom = 12;
		r.PeopleMax = 80.0f;
		const WorkReach::Area few = WorkReach::Compute(r, glm::vec2(0.0f), true, 0, 0, 0.0f, 10);
		const WorkReach::Area many = WorkReach::Compute(r, glm::vec2(0.0f), true, 0, 0, 0.0f, 30);
		const WorkReach::Area camp = WorkReach::Compute(r, glm::vec2(0.0f), false, 0, 0, 0.0f, 30);
		Check(Near(few.PeopleMetres, 0.0f) && Near(many.PeopleMetres, 36.0f) && Near(many.Radius - few.Radius, 36.0f), "the reach grows 2 m a person past 12");
		Check(Near(camp.PeopleMetres, 0.0f), "only once settled");
		Check(Near(WorkReach::Compute(r, glm::vec2(0.0f), true, 0, 0, 0.0f, 200).PeopleMetres, 80.0f), "at most 80 m");
	}
	if (failures) std::fprintf(stderr, "%d check(s) failed\n", failures);
	return failures ? 1 : 0;
}
