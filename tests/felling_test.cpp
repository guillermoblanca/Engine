// Any tree of the world is wood (GB/Game/Felling.h): the species of trees.json name their nodes, a tree of the scenery carries its species, the
// player's `fell` makes the tree nearest a point a node of its species and marks it (felled for its wood), and a clan that knows too few trees by
// its camp makes the nearest of the world's own into nodes (economy.forestry). On a generated world run as GBSim runs it (SimRun). CPU only.
#include "GB/Game/ColonyDesignations.h"
#include "GB/Game/Felling.h"
#include "GB/Game/WorkReach.h"
#include "GB/Game/GameContent.h"
#include "GB/Game/SimQA.h"
#include "GB/Game/Tribe.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/ContentPack.h"
#include "GB/Gameplay/Resources.h"
#include "GB/Gameplay/ShippedContent.h"
#include "GB/World/TreeLibrary.h"
#include "GB/World/WorldGen.h"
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

int GBTest_felling(int, char**)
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

	// ---- the data: every species names a node of the content that is felled with an axe, for wood
	SetTreeLibraryDir(std::string(GB_ASSETS_DIR) + "/data");
	const std::shared_ptr<const TreeLibrary> lib = ShippedTreeLibrary();
	Check(!lib->Source.empty(), "the shipped trees.json loads");
	for (const auto& [id, s] : lib->Species)
	{
		const auto def = nodes.find(s.Node);
		Check(def != nodes.end(), "the node of the species " + id + " (" + s.Node + ") is in nodes.json");
		if (def == nodes.end()) continue;
		Check(def->second.Ability == "Chop" && def->second.Item == "wood" && def->second.Spawn.Prop == "tree" && !def->second.Spawn.Placed(),
			"the node " + s.Node + " is felled for wood, drawn as a tree of the world and never spawned by itself");
		Check(TreeNodeOf(id) == s.Node, "TreeNodeOf names it");
	}
	Check(BuiltinTreeLibrary().Species.at("oak").Node == "oak_tree" && lib->Species.at("oak") == BuiltinTreeLibrary().Species.at("oak"), "the built-in library names the same nodes");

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
	const glm::vec2 camp = run.Camp();

	// ---- a tree of the scenery carries its species (the world's name of its recipe)
	std::vector<SceneryProp> round;
	t.Scenery().Around(camp - glm::vec2(90.0f), camp + glm::vec2(90.0f), round);
	const SceneryProp* tree = nullptr;
	const SceneryProp* far = nullptr;   // (UNI-2: one past the clan's work reach, GB/Game/WorkReach.h)
	for (const SceneryProp& s : round)
	{
		if (s.Kind != PropKind::Tree) continue;
		Check(s.Species == world.TreeSpeciesIds[static_cast<size_t>(s.Variant)], "a tree of the scenery carries the species of its recipe");
		const float dist = glm::distance(glm::vec2(s.Position.x, s.Position.z), camp);
		if (!tree && dist > 20.0f && dist < 32.0f) tree = &s;   // (within the camp's work reach of 35 m)
		if (!far && dist > 45.0f && dist < 90.0f) far = &s;
	}
	Check(tree != nullptr, "a tree of the world some way from the camp");
	if (!tree) { std::fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
	const SceneryProp chosen = *tree;
	const std::string node = Felling::NodeFor(t, chosen);
	const std::string own = TreeNodeOf(chosen.Species);
	std::string spaced = own;
	for (char& c : spaced) if (c == '_') c = ' ';
	Check(!own.empty() && node == "scenery " + spaced + " " + std::to_string(chosen.Index), "it becomes the node of its species (" + node + ")");

	// ---- the player's mark: `fell x z` (UNI-2: a tree past the work reach is refused, and stays a tree of the world)
	if (far)
	{
		const Felling::Reply out = Felling::Mark(t, glm::vec2(far->Position.x, far->Position.z));
		std::fprintf(stderr, "  fell past the reach: %s\n", out.Text.c_str());
		Check(!out.Ok && out.Text.find("outside_reach") != std::string::npos && Felling::NodeFor(t, *far) != "" && !run.View().Gameplay->Find(Felling::NodeFor(t, *far)), "a tree past the work reach is refused (outside_reach) and is not made a node");
	}
	const glm::vec2 at(chosen.Position.x, chosen.Position.z);
	const size_t walls = run.Ground().Obstacles.size();
	const Felling::Reply r = Felling::Mark(t, at + glm::vec2(0.5f, 0.0f));
	std::fprintf(stderr, "  fell %.1f %.1f: %s\n", static_cast<double>(at.x), static_cast<double>(at.y), r.Text.c_str());
	Check(r.Ok, "the tree is marked to fell");
	Check(run.View().Gameplay->Find(node) != nullptr && run.View().Entities->FindByName(node) != NullEntity, "it is a node now");
	Check(t.Designations().MarkOf(node) != nullptr, "marked for the clan");
	Check(run.Ground().Obstacles.size() == walls - 1, "its wall went with the tree of the world (the node walls nothing, as any node)");
	{
		std::vector<SceneryProp> left;
		t.Scenery().Around(at - glm::vec2(0.5f), at + glm::vec2(0.5f), left);
		bool gone = true;
		for (const SceneryProp& s : left) gone = gone && s.Name != chosen.Name;
		Check(gone, "and the tree is gone from the scenery");
	}
	Check(Felling::Mark(t, at).Ok && run.View().Gameplay->Find(node), "marking it again marks the same node");
	// what it gives besides its wood: a node of its own at its foot (a beech's nuts, an oak's acorns, a conifer's resin...)
	const std::string yield = Felling::YieldFor(t, chosen);
	const std::string yieldKind = TreeYieldOf(chosen.Species);
	std::fprintf(stderr, "  %s (%s) gives %s\n", chosen.Species.c_str(), node.c_str(), yield.c_str());
	Check(!yieldKind.empty() && nodes.count(yieldKind) && yield == "scenery " + [&] { std::string y = yieldKind; for (char& c : y) if (c == '_') c = ' '; return y; }() + " " + std::to_string(chosen.Index),
		"the species gives something besides its wood, a node of the content");
	Check(run.View().Gameplay->Find(yield) != nullptr && ResourceSystem::Amount(*run.View().Gameplay->Find(yield)) > 0, "made at the tree's foot with it, full");
	const Felling::Reply ry = Felling::Mark(t, at, 2, true);
	std::fprintf(stderr, "  fell %.1f %.1f yield: %s\n", static_cast<double>(at.x), static_cast<double>(at.y), ry.Text.c_str());
	Check(ry.Ok && t.Designations().MarkOf(yield) != nullptr, "and marked to gather by hand (`fell x z 2 yield`)");
	Check(!Felling::Mark(t, at, 11).Ok, "a priority out of 1..10 is refused");

	// felled by the clan for its wood: the mark goes once it is empty
	for (const TribeMember& m : t.Members()) if (m.Body) m.Body->Bag().Add(items, "stone_axe", 1);
	for (int i = 0; i < 2400 && run.View().Gameplay->Find(node); ++i) run.Run(1.0);   // (T419: until it is felled to the end: then a stump, which the clan may dig out soon after)
	const AbilitySystemComponent* felled = run.View().Gameplay->Find(node);
	std::fprintf(stderr, "  after %.0f s: %s amount %d, mark %s\n", run.Clock(), node.c_str(), felled ? ResourceSystem::Amount(*felled) : -1, t.Designations().MarkOf(node) ? "still there" : "gone");
	Check(!t.Designations().MarkOf(node), "the clan fells it");
	// T419 (ARRANQUE_NOMADA §D3.6): felled to the end it does not grow back: a stump stands where it stood, and the clan has its seed
	{
		const std::string stump = ResourceSystem::TurnedName(node, own, "stump");
		const AbilitySystemComponent* left = run.View().Gameplay->Find(stump);
		int seeds = t.Store().Count("tree_seed");
		for (const TribeMember& m : t.Members()) if (m.Body) seeds += m.Body->Bag().Count("tree_seed");
		std::fprintf(stderr, "  felled: %s %s, %d tree seed with the clan\n", stump.c_str(), left ? "stands" : "missing", seeds);
		Check(!felled && left && ResourceSystem::Amount(*left) == 1, "felled to the end, the tree is a stump where it stood (1 wood, dug out with the axe)");
		Check(nodes.at(own).OnEmptyItem == "tree_seed" && seeds >= nodes.at(own).OnEmptyCount, "and whoever felled it got its tree seed");
		Check(nodes.at(own).RegenSeconds <= 0.0f && nodes.at("stump").RegenSeconds <= 0.0f && nodes.at("stump").OnEmptyRemove, "neither the tree nor its stump grows back; the stump goes once dug out");
	}

	// ---- the clan's own: too few trees known by the camp and an axe -> the nearest of the world's trees become nodes
	ForestryRules& f = t.Config.Econ.Forestry;
	Check(f.Reach > 0.0f, "economy.forestry is on in the shipped data");
	f.Reach = 45.0f;
	f.Want = 1000;   // (more than it can ever know: it always wants more)
	f.Batch = 2;   // (UNI-2: the trees it makes nodes of stand within its work reach of 35 m, GB/Game/WorkReach.h: fewer of them than within 45)
	f.Every = 600.0f;
	auto made = [&](bool food)   // trees of the world made nodes (food: those whose yield is food)
	{
		int n = 0;
		for (const GameplayWorld::Tagged& tg : run.View().Gameplay->WithTag("Resource.Node"))
		{
			if (tg.Name->rfind("scenery ", 0) != 0) continue;
			for (const auto& [id, def] : nodes)
				if (tg.System->HasTag("Resource.Node." + id))
					n += food ? (def.Ability != "Chop" && t.IsFood(def.Item) ? 1 : 0) : (def.Ability == "Chop" && !def.OnEmptyRemove ? 1 : 0);   // (T419: a stump, dug out, is no tree)
		}
		return n;
	};
	f.FoodDays = 0.0f;
	const int before = made(false);
	run.Run(61.0);   // (the clan looks at its posting of jobs: once in this minute, then not for `every` seconds)
	const int after = made(false);
	std::fprintf(stderr, "  supply: %d trees of the world made nodes\n", after - before);
	Check(after - before == 2, "a clan that wants trees makes a batch of the world's own into nodes");
	{
		const WorkReach::Area& reach = t.Reach().Now(t.Context());
		bool within = true;
		for (const auto& [name, e] : t.ClanMemory().All())
			if (name.rfind("scenery ", 0) == 0 && run.View().Gameplay->Find(name)) within = within && reach.Within(e.Pos, 1.0f);
		Check(within, "every tree of the world it made a node stands within its work reach");
	}
	Check(Felling::Supply(t) == 0, "and waits before the next");
	int known = 0;
	for (const auto& [name, e] : t.ClanMemory().All())
		if (name.rfind("scenery ", 0) == 0 && glm::distance(e.Pos, camp) <= f.Reach && run.View().Gameplay->Find(name)) ++known;
	Check(known >= 3, "the clan knows of them");
	f.Want = 0;
	Check(Felling::Supply(t) == 0, "a clan that wants none makes none");

	// ---- a clan short of food (a new one, that knows nothing yet): the nearest tree whose yield is food (acorns are no food raw: beech nuts,
	// coconuts, bracket fungus are)
	{
		std::map<std::string, ResourceNodeDef> noWildFood = nodes;   // (no wild nuts nor fungus: the trees are the only ones it could find)
		noWildFood.erase("nut_tree");
		noWildFood.erase("mushroom_ring");
		SimSetup hungry = setup;
		hungry.Nodes = &noWildFood;
		SimRun fresh(hungry);
		Tribe& h = fresh.Brain();
		ForestryRules& hf = h.Config.Econ.Forestry;
		hf.Want = 0;          // (no wood wanted: only food)
		hf.FoodDays = 1e4f;   // (always short)
		hf.Reach = 90.0f;
		hf.Batch = 3;
		fresh.Run(61.0);
		{
			std::map<std::string, int> near;
			for (const auto& [name, e] : h.ClanMemory().All())
				if (const auto d = nodes.find(e.Kind); d != nodes.end() && glm::distance(e.Pos, fresh.Camp()) <= hf.Reach) ++near[d->second.Item];
			std::string known;
			for (const auto& [item, n] : near) known += " " + item + " " + std::to_string(n);
			std::fprintf(stderr, "  fresh clan: %.1f days of food; knows by its camp:%s\n", static_cast<double>(h.FoodDays()), known.c_str());
		}
		std::string lines;
		int food = 0;
		for (const std::string& l : h.Log()) if (l.find("short of food") != std::string::npos) { lines += "    " + l + "\n"; ++food; }
		std::fprintf(stderr, "  short of food: %d trees made nodes\n%s", food, lines.c_str());
		Check(food > 0 && lines.find("tree nuts") != std::string::npos, "a clan short of food makes the beech by its camp its nodes, for the nuts");
	}

	if (failures) std::fprintf(stderr, "%d check(s) failed\n", failures);
	else std::printf("felling: ok\n");
	return failures ? 1 : 0;
}
