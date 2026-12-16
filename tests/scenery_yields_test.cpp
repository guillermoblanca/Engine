// D0 (docs/SIGUIENTES_PASOS.md, «Que lo que ves sea verdad»): every thing the world draws gives something, or is a declared decoration. On the
// worlds of the biome bench (tools/biome_bench/shots.json: their type and seed), each tree of the world becomes the node of its species (wood:
// Felling.h), each rock the node of its size (stone: Quarrying.h), each piece of the undergrowth its node (a fallen trunk logs, a shrub
// branches) unless its part is in SceneryDecorations (a stump); and every node a world places is of the content. CPU only.
//     GBSimTests scenery_yields            the bench's worlds
//     GBSimTests scenery_yields <type> <seed>
#include "GB/Game/GameContent.h"
#include "GB/Game/Quarrying.h"
#include "GB/Game/Scenery.h"
#include "GB/Gameplay/ShippedContent.h"
#include "GB/Gameplay/WorldResources.h"
#include "GB/World/TreeLibrary.h"
#include "GB/World/WorldGen.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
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

int GBTest_scenery_yields(int argc, char** argv)
{
	using namespace GB;
	ItemLibrary items;
	RecipeBook recipes;
	std::map<std::string, ResourceNodeDef> nodes;
	RegisterEraOneItems(items, recipes, nodes);
	SetTreeLibraryDir(std::string(GB_ASSETS_DIR) + "/data");
	const std::vector<std::string>& decorations = SceneryDecorations();
	Check(!decorations.empty() && std::find(decorations.begin(), decorations.end(), "stump") != decorations.end(), "the stump is a declared decoration");

	// the worlds of the bench (tools/biome_bench/shots.json, the generator's shots: the plan's are other worlds)
	std::vector<std::pair<WorldType, uint32_t>> worlds = { { WorldType::Desert, 5 }, { WorldType::Alpine, 3 }, { WorldType::Continent, 7 },
		{ WorldType::Temperate, 5 }, { WorldType::Island, 6 }, { WorldType::Archipelago, 4 }, { WorldType::Continent, 5 } };
	if (argc >= 3)
	{
		worlds.clear();
		for (int t = 0; t < kWorldTypeCount; ++t)
			if (std::string(argv[1]) == WorldTypeName(static_cast<WorldType>(t))) worlds.push_back({ static_cast<WorldType>(t), static_cast<uint32_t>(std::atoi(argv[2])) });
		Check(!worlds.empty(), std::string("a type of world: ") + argv[1]);
	}

	for (const auto& [type, seed] : worlds)
	{
		WorldDesc d;
		d.Type = type;
		d.Seed = seed;
		const GeneratedWorld world = WorldGenerator::GenerateData(d);
		const std::string tag = std::string(WorldTypeName(type)) + " " + std::to_string(seed);
		std::map<std::string, int> gives, bare;   // what each kind of thing becomes, and what gives nothing (by kind)
		// the trees of the world: the node of their species, felled for wood
		for (const TreePlacement& tree : world.Trees)
		{
			const std::string species = tree.Variant >= 0 && static_cast<size_t>(tree.Variant) < world.TreeSpeciesIds.size() ? world.TreeSpeciesIds[static_cast<size_t>(tree.Variant)] : std::string();
			const auto def = nodes.find(TreeNodeOf(species));
			if (def != nodes.end() && !def->second.Item.empty()) ++gives[def->first];
			else ++bare["tree " + (species.empty() ? std::string("(no species)") : species)];
		}
		// the rocks: the node of their size, for stone (their wall as GBSim gives it: 0.8 x size x scale)
		for (const RockPlacement& r : world.Rocks)
		{
			SceneryProp p;
			p.Kind = PropKind::Rock;
			const float size = r.Variant >= 0 && static_cast<size_t>(r.Variant) < world.RockRecipes.size() ? world.RockRecipes[static_cast<size_t>(r.Variant)].Size : 1.0f;
			p.Radius = 0.8f * size * r.Scale;
			p.Scale = r.Scale;
			p.Stone = r.Variant >= 0 && static_cast<size_t>(r.Variant) < world.RockStoneIds.size() ? world.RockStoneIds[static_cast<size_t>(r.Variant)] : std::string();
			if (p.Stone.empty()) ++bare["rock (no stone)"];   // every rock recipe names its stone (rocks.json "stone")
			const ResourceNodeDef* def = Quarrying::RockDef(nodes, p);
			if (def && !def->Item.empty()) ++gives[def->Id];
			else ++bare["rock"];
			// a rock of a kind of stone with nodes of its own gives that stone when its size has one (a pebble is loose stones whatever it is)
			if (def && !def->Spawn.Stone.empty() && def->Spawn.Stone != p.Stone) ++bare["rock of " + p.Stone + " as " + def->Id];
		}
		// the undergrowth: its node, or a declared decoration
		int decor = 0;
		for (const TreePlacement& piece : world.Undergrowth)
		{
			const std::string node = UndergrowthNodeOf(world, piece), part = UndergrowthPartOf(world, piece);
			const auto def = nodes.find(node);
			if (def != nodes.end() && !def->second.Item.empty()) ++gives[def->first];
			else if (std::find(decorations.begin(), decorations.end(), part) != decorations.end()) ++decor;
			else ++bare["undergrowth " + (part.empty() ? std::string("(no part)") : part)];
		}
		// the nodes the world places (the planned resources): each of the content
		const std::vector<ResourceSpot> spots = PlanWorldResources(ResourceGroundOf(world), nodes, seed, 1.0f);
		int unknown = 0;
		for (const ResourceSpot& s : spots) unknown += nodes.count(s.Node) ? 0 : 1;

		std::string line;
		for (const auto& [id, n] : gives) line += " " + id + " " + std::to_string(n);
		std::printf("%-14s trees %zu, rocks %zu, undergrowth %zu (%d decorations), nodes %zu:%s\n", tag.c_str(), world.Trees.size(), world.Rocks.size(),
			world.Undergrowth.size(), decor, spots.size(), line.c_str());
		for (const auto& [what, n] : bare) Check(false, tag + ": " + std::to_string(n) + " x " + what + " drawn and gives nothing (not a declared decoration)");
		Check(unknown == 0, tag + ": every node the world places is of the content");
		Check(!world.Rocks.empty() || type == WorldType::Archipelago || type == WorldType::Island, tag + ": the world has rocks");
	}

	if (failures) std::fprintf(stderr, "%d check(s) failed\n", failures);
	else std::printf("scenery_yields: ok\n");
	return failures ? 1 : 0;
}
