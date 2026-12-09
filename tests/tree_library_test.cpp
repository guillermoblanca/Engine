// The trees of the world as data (GB/World/TreeLibrary.h, assets/data/trees.json): the shipped file gives exactly the recipes the generator made in
// code (so no world changes), it refuses its mistakes, a generated world names the species of each recipe, and a resource node drawn as a tree
// takes the species of the world's own trees round it (GB/Gameplay/WorldResources.h, ResourceGround::TreeVariantAt). Headless.
#include "GB/Gameplay/WorldResources.h"
#include "GB/World/TreeLibrary.h"
#include "GB/World/WorldGen.h"
#include <cstdio>
#include <string>

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
	}

	bool SameRecipe(const GB::TreeParams& a, const GB::TreeParams& b)
	{
		return a.Species == b.Species && a.Style == b.Style && a.Height == b.Height && a.Seed == b.Seed && a.LeafTint == b.LeafTint && a.LeafDensity == b.LeafDensity
			&& a.Fruit == b.Fruit && a.Detail == b.Detail && a.Stage == b.Stage && a.Part == b.Part;
	}
}

int GBTest_tree_library(int, char**)
{
	using namespace GB;
	const TreeLibrary& builtin = BuiltinTreeLibrary();

	// ---- the shipped trees.json is the built-in library, recipe by recipe (bit for bit: the worlds already made do not change)
	{
		TreeLibrary shipped;
		const std::string e = LoadTreeLibraryFile(std::string(GB_ASSETS_DIR) + "/data/trees.json", shipped);
		Check(e.empty(), "assets/data/trees.json loads: " + e);
		Check(shipped.Species == builtin.Species, "its species are the built-in ones");
		for (const char* kit : { "desert", "common", "temperate", "sea", "continent" })
		{
			const std::vector<TreeVariantDef>* a = shipped.Kit(kit);
			const std::vector<TreeVariantDef>* b = builtin.Kit(kit);
			bool same = a && b && a->size() == b->size() && a->size() == TreeKitSize(kit);
			for (size_t i = 0; same && i < a->size(); ++i) same = (*a)[i].Species == (*b)[i].Species && SameRecipe((*a)[i].Params, (*b)[i].Params);
			Check(same, std::string("kit '") + kit + "' is the built-in one, recipe by recipe");
		}
	}

	// ---- its mistakes are refused, and the library is left as it was
	{
		TreeLibrary lib;
		lib.Source = "kept";
		const std::string species = R"("species": { "oak": { "archetype": "broadleaf" } })";
		Check(LoadTreeLibrary("{ " + species + R"(, "kits": { "x": [ { "species": "oak", "height": 8, "seed": 1 } ] } })", lib).empty() && lib.Kit("x"), "a kit the generator does not read may have any size");
		Check(!LoadTreeLibrary("{ " + species + R"(, "kits": { "common": [ { "species": "oak", "height": 8, "seed": 1 } ] } })", lib).empty(), "a kit of the generator of another size is an error");
		Check(!LoadTreeLibrary("{ " + species + R"(, "kits": { "x": [ { "species": "elm", "height": 8, "seed": 1 } ] } })", lib).empty(), "a kit naming a species that does not exist is an error");
		Check(!LoadTreeLibrary("{ " + species + R"(, "kits": { "x": [ { "species": "oak", "seed": 1 } ] } })", lib).empty(), "a variant without a height is an error");
		Check(!LoadTreeLibrary(R"({ "species": { "oak": { "archetype": "cactus" } } })", lib).empty(), "an unknown archetype is an error");
		Check(!LoadTreeLibrary(R"({ "species": { "oak": { "archetype": "broadleaf", "zones": [ "jungle" ] } } })", lib).empty(), "an unknown climate zone is an error");
		Check(!LoadTreeLibrary(R"({ "species": { "oak": { "archetype": "broadleaf", "biomes": [ "Swamp" ] } } })", lib).empty(), "an unknown biome is an error");
		Check(!LoadTreeLibrary(R"({ "species": { "oak": { "archetype": "broadleaf", "colour": [ 1, 1, 1 ] } } })", lib).empty(), "an unknown key is an error");
		TreeLibrary untouched;
		untouched.Source = "kept";
		Check(!LoadTreeLibrary(R"({ "trees": {} })", untouched).empty() && untouched.Source == "kept" && untouched.Species.empty(), "and nothing is half loaded");
	}

	// ---- a world names the species of each recipe, and a tree node takes the species of the world's trees round it
	{
		WorldDesc d;
		d.Type = WorldType::Temperate;
		d.Seed = 5;
		d.Size = 256.0f;
		d.Resolution = 257;
		d.TreeBudget = 80;
		d.RockBudget = 10;
		const GeneratedWorld w = WorldGenerator::GenerateData(d);
		Check(w.TreeSpeciesIds.size() == w.TreeRecipes.size() && w.TreeRecipes.size() == TreeKitSize("common") + TreeKitSize("temperate"), "a temperate world: the common recipes and the temperate ones, each with its species");
		Check(!w.TreeSpeciesIds.empty() && w.TreeSpeciesIds.front() == "oak" && w.TreeSpeciesIds.back() == "lime", "named in the order of the kits");
		const ResourceGround ground = ResourceGroundOf(w);
		bool matches = static_cast<bool>(ground.TreeVariantAt) && !w.Trees.empty();
		for (size_t i = 0; matches && i < w.Trees.size(); i += 7)
		{
			const TreePlacement& t = w.Trees[i];
			const int v = ground.TreeVariantAt(t.Position.x, t.Position.z);
			matches = v >= 0 && w.TreeRecipes[static_cast<size_t>(v)].Species == w.TreeRecipes[static_cast<size_t>(t.Variant)].Species;   // (two at one spot: either)
		}
		Check(matches, "at a tree of the world, a tree node is of its kind");
		WorldDesc des;
		des.Type = WorldType::Desert;
		des.Seed = 3;
		des.Size = 256.0f;
		des.Resolution = 257;
		des.TreeBudget = 30;
		const GeneratedWorld dw = WorldGenerator::GenerateData(des);
		Check(dw.TreeSpeciesIds.size() == TreeKitSize("desert") && dw.TreeSpeciesIds[0] == "palm", "a desert world: its palms");
	}
	return failures;
}
