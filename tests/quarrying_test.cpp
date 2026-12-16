// D0: any rock of the world is stone (GB/Game/Quarrying.h). A rock of the scenery becomes the node its size says (nodes.json: the sizes each rock
// node is drawn at), the player's `quarry` makes the rock nearest a point a node and marks it, and a clan that knows too few stones by its camp
// makes the nearest of the world's rocks into nodes (economy.quarry). On a generated world run as GBSim runs it (SimRun). CPU only.
#include "GB/Game/ColonyDesignations.h"
#include "GB/Game/GameContent.h"
#include "GB/Game/Quarrying.h"
#include "GB/Game/Scenery.h"
#include "GB/Game/SimQA.h"
#include "GB/Game/Tribe.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/ContentPack.h"
#include "GB/Gameplay/Resources.h"
#include "GB/Gameplay/ShippedContent.h"
#include "GB/World/WorldGen.h"
#include <algorithm>
#include <cstdio>
#include <map>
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

int GBTest_quarrying(int, char**)
{
	using namespace GB;
	ContentTargets to;
	ItemLibrary items;
	RecipeBook recipes;
	std::map<std::string, ResourceNodeDef> nodes;
	TribeConfig config;
	TechTree techs;
	std::map<std::string, BuildingDef> buildings;
	to.Items = &items; to.Recipes = &recipes; to.Nodes = &nodes; to.Techs = &techs; to.Buildings = &buildings;
	to.Roles = &config.Roles; to.Agenda = &config.Agenda; to.Economy = &config.Economy; to.Work = &config.Work;
	to.Explore = &config.Explore; to.Econ = &config.Econ; to.Player = &config.Player; to.Social = &config.Social; to.Society = &config.Society;
	to.Needs = &config.DataNeeds; to.Climate = &config.Seasons.Climate; to.Founding = &config.Founding;
	ContentPacks packs;
	AddContentSections(packs, to);
	Check(packs.Load(GamePack(), std::string(GB_ASSETS_DIR) + "/data").empty(), "the game's pack loads");

	// ---- which node a rock becomes: by its size, from the sizes nodes.json draws each rock node at
	auto rockOf = [&](float radius)
	{
		SceneryProp p;
		p.Kind = PropKind::Rock;
		p.Radius = radius * Quarrying::kWallShare;
		const ResourceNodeDef* def = Quarrying::RockDef(nodes, p);
		return def ? def->Id : std::string("none");
	};
	std::fprintf(stderr, "  by size: 0.3 m %s, 0.5 m %s, 1.0 m %s, 2.5 m %s, 6 m %s\n", rockOf(0.3f).c_str(), rockOf(0.5f).c_str(), rockOf(1.0f).c_str(),
		rockOf(2.5f).c_str(), rockOf(6.0f).c_str());
	Check(rockOf(0.3f) == "loose_stones" && rockOf(0.5f) == "rock_small" && rockOf(1.0f) == "rock" && rockOf(2.5f) == "boulder" && rockOf(6.0f) == "boulder",
		"a pebble is loose stones, then a small rock, a rock and a boulder");
	for (const float r : { 0.3f, 0.5f, 1.0f, 2.5f }) Check(nodes.at(rockOf(r)).Item == "stone", "every rock gives stone");
	Check(nodes.at(rockOf(2.5f)).Capacity > nodes.at(rockOf(1.0f)).Capacity, "a boulder holds more stone than a rock");
	{
		SceneryProp tree;
		tree.Kind = PropKind::Tree;
		Check(Quarrying::RockDef(nodes, tree) == nullptr, "a tree is no rock");
	}

	WorldDesc d;   // GB.exe's `generate temperate 5`
	d.Type = WorldType::Temperate;
	d.Seed = 5;
	const GeneratedWorld world = WorldGenerator::GenerateData(d);
	SimSetup setup;
	setup.World = &world;
	setup.Items = &items; setup.Recipes = &recipes; setup.Nodes = &nodes; setup.Config = &config; setup.Techs = &techs; setup.Buildings = &buildings;
	setup.Members = 4;
	SimRun run(setup);
	Check(run.Ok(), "a run on the generated world");
	if (!run.Ok()) { std::fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
	Tribe& t = run.Brain();
	t.Config.Econ.Quarry.Reach = 0.0f;   // (the clan's own supply apart, below)
	const glm::vec2 camp = run.Camp();

	// ---- the rocks of the scenery within the camp's work reach
	std::vector<SceneryProp> round;
	t.Scenery().Around(camp - glm::vec2(34.0f), camp + glm::vec2(34.0f), round);
	const SceneryProp* rock = nullptr;
	int rocks = 0;
	for (const SceneryProp& s : round)
	{
		if (s.Kind != PropKind::Rock || glm::distance(glm::vec2(s.Position.x, s.Position.z), camp) > 32.0f) continue;
		++rocks;
		if (!rock && !Quarrying::NodeFor(t, s).empty()) rock = &s;
	}
	std::fprintf(stderr, "  %d rocks of the world within 32 m of the camp\n", rocks);
	Check(rock != nullptr, "a rock of the world by the camp");
	if (!rock) { std::fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
	const SceneryProp chosen = *rock;
	const std::string node = Quarrying::NodeFor(t, chosen);
	std::fprintf(stderr, "  %s (wall %.2f m) becomes %s\n", chosen.Name.c_str(), static_cast<double>(chosen.Radius), node.c_str());
	Check(node.rfind("scenery ", 0) == 0 && node.find(std::to_string(chosen.Index)) != std::string::npos, "it becomes a node of the scenery named by its number");

	// ---- the player's mark: `quarry x z`
	const glm::vec2 at(chosen.Position.x, chosen.Position.z);
	const size_t walls = run.Ground().Obstacles.size();
	const Quarrying::Reply r = Quarrying::Mark(t, at + glm::vec2(0.4f, 0.0f));
	std::fprintf(stderr, "  quarry %.1f %.1f: %s\n", static_cast<double>(at.x), static_cast<double>(at.y), r.Text.c_str());
	Check(r.Ok, "the rock is marked to quarry");
	const AbilitySystemComponent* made = run.View().Gameplay->Find(node);
	Check(made != nullptr && ResourceSystem::Amount(*made) > 0, "it is a node now, full of stone");
	Check(t.Designations().MarkOf(node) != nullptr, "marked for the clan");
	Check(run.Ground().Obstacles.size() == walls - 1, "its wall went with the rock of the world");
	{
		std::vector<SceneryProp> left;
		t.Scenery().Around(at - glm::vec2(0.5f), at + glm::vec2(0.5f), left);
		bool gone = true;
		for (const SceneryProp& s : left) gone = gone && s.Name != chosen.Name;
		Check(gone, "and the rock is gone from the scenery");
	}
	Check(Quarrying::Mark(t, at).Ok && run.View().Gameplay->Find(node), "marking it again marks the same node");
	Check(!Quarrying::Mark(t, at, 11).Ok, "a priority out of 1..10 is refused");
	Check(!Quarrying::Mark(t, camp + glm::vec2(500.0f, 500.0f)).Ok, "nothing far away");

	// worked by the clan for its stone: the mark goes once it is empty (or the clan holds stone from it)
	const int stoneBefore = t.Store().Count("stone");
	for (const TribeMember& m : t.Members()) if (m.Body) m.Body->Bag().Add(items, "stone_pickaxe", 1);
	for (int i = 0; i < 40 && t.Designations().MarkOf(node); ++i) run.Run(60.0);
	const AbilitySystemComponent* worked = run.View().Gameplay->Find(node);
	int held = t.Store().Count("stone");
	for (const TribeMember& m : t.Members()) if (m.Body) held += m.Body->Bag().Count("stone");
	std::fprintf(stderr, "  after %.0f s: %s amount %d, mark %s, stone %d (store had %d)\n", run.Clock(), node.c_str(), worked ? ResourceSystem::Amount(*worked) : -1,
		t.Designations().MarkOf(node) ? "still there" : "gone", held, stoneBefore);
	Check(!t.Designations().MarkOf(node), "the clan quarries it");

	// ---- the clan's own: too few stones known by the camp and a pickaxe -> the nearest rocks of the world become nodes
	QuarryRules& q = t.Config.Econ.Quarry;
	Check(config.Econ.Quarry.Reach > 0.0f, "economy.quarry is on in the shipped data");
	q.Reach = 32.0f;
	q.Want = 1000;   // (it always wants more)
	q.Batch = 2;
	q.Every = 600.0f;
	auto scenery = [&]
	{
		int n = 0;
		for (const GameplayWorld::Tagged& tg : run.View().Gameplay->WithTag("Resource.Node"))
			if (tg.Name->rfind("scenery ", 0) == 0)
				for (const auto& [id, def] : nodes)
					if (def.Spawn.Prop == "rock" && tg.System->HasTag("Resource.Node." + id)) { ++n; break; }
		return n;
	};
	const int before = scenery();
	run.Run(61.0);
	const int after = scenery();
	std::fprintf(stderr, "  supply: %d rocks of the world made nodes\n", after - before);
	Check(after - before == std::min(2, rocks - 1) && after > before, "a clan that wants stone makes a batch of the world's rocks into nodes (as many as are left within reach)");
	Check(Quarrying::Supply(t) == 0, "and waits before the next");
	q.Want = 0;
	Check(Quarrying::Supply(t) == 0, "a clan that wants none makes none");
	std::string lines;
	for (const std::string& l : t.Log()) if (l.find("of the world is now scenery") != std::string::npos && l.find("Rock ") != std::string::npos) lines += "    " + l + "\n";
	std::fprintf(stderr, "%s", lines.c_str());

	if (failures) std::fprintf(stderr, "%d check(s) failed\n", failures);
	else std::printf("quarrying: ok\n");
	return failures ? 1 : 0;
}
