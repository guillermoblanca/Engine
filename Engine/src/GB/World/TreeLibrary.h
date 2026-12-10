#pragma once
#include "GB/World/Trees.h"
#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace GB
{
	// ---- the trees of the world as data: assets/data/trees.json (as the rocks, GB/World/Rocks.h)
	// A SPECIES is a kind of tree with a name ("oak", "spruce", "acacia"): its archetype (the procedural tree of GB/World/Trees.h that draws it),
	// its habit within the archetype (Style), the tint and the thickness of its crown, and where it grows (the climate zones of a continent and the
	// biomes of a map). A KIT is the tree recipes the generator gives a type of world, in order: each a species at a height with a seed (and its
	// own tint or crown when it differs from the species'). A placement's Variant indexes the recipes, and WorldGen.cpp still chooses the variant
	// of each placement by index (the woods of each zone), so every kit has the size the generator expects (TreeKitSize): a different count
	// would change every world already made. What the species add is the name of each recipe (GeneratedWorld::TreeSpeciesIds), the step toward
	// trees that are resource nodes of their own species (wood, seeds, resin...).
	//
	// The kits the generator reads (WorldGen.cpp, "trees"):
	//   desert     a desert world: its palms
	//   common     every other world: the first seven recipes
	//   temperate  a temperate world, after the common ones: two birches and a lime
	//   sea        an island or an archipelago, after the common ones: the coast's coconut palms
	//   continent  a continent, after the common ones: the trees of each climate zone
	struct TreeSpeciesDef
	{
		std::string Id;
		TreeSpecies Archetype = TreeSpecies::Broadleaf;
		int Style = -1;                      // TreeParams::Style (-1: from the seed)
		glm::vec3 LeafTint{ 1.0f };
		float LeafDensity = 1.0f;
		std::vector<std::string> Zones;      // the climate zones it grows in (ClimateZoneName: "temperate", "taiga"...)
		std::vector<std::string> Biomes;     // the biomes of a map it grows on (BiomeName: "Forest", "Meadow"...)
		// The warmth it grows in ("warmth": [min, max], 0 cold .. 1 hot: GeneratedWorld's temperature field, (yearly mean + 8) / 36): on a
		// world of zones a tree past it is left out (no spruce in the tropical forest, which shares the temperate zone)
		float WarmthMin = 0.0f, WarmthMax = 1.0f;
		// The resource node a tree of the species is when the clans work it (assets/data/nodes.json: "oak_tree"...; "" = the generic "tree"). The
		// world layer does not check it: the game falls back to "tree" when the content has no node of that id (Felling.h, FarmZones::SceneryDef).
		std::string Node;
		// What a tree of it gives besides its wood (nodes.json: "tree_acorns", "tree_resin"...; "" = nothing): a node of its own made at the tree's
		// foot with it (Felling.h), gathered without felling the tree.
		std::string Yield;
		bool operator==(const TreeSpeciesDef&) const = default;
	};

	struct TreeVariantDef
	{
		std::string Species;
		TreeParams Params;                   // the species' look with the variant's height, seed and (when it says so) tint and crown
	};

	struct TreeLibrary
	{
		std::map<std::string, TreeSpeciesDef> Species;
		std::map<std::string, std::vector<TreeVariantDef>> Kits;
		std::string Source;                  // the file it was read from ("" = built in)
		const std::vector<TreeVariantDef>* Kit(const std::string& name) const;   // null when the library has none of that name
	};

	// How many recipes the generator reads from each of its kits (0: a kit it does not read; a library may carry others, for tools).
	size_t TreeKitSize(const std::string& kit);
	// "broadleaf", "conifer", "palm", "bare" (the archetypes' names in the data); false for any other.
	const char* TreeArchetypeName(TreeSpecies archetype);
	bool ParseTreeArchetype(const std::string& name, TreeSpecies& out);

	// Reads a trees document (the format of assets/data/trees.json) into `out`; the error, or "" when it loaded. A mistake (an unknown key, a
	// kit naming a species that does not exist, an unknown zone or biome, a kit of the generator of another size) is an error, and `out` is
	// left as it was.
	std::string LoadTreeLibrary(const std::string& json, TreeLibrary& out);
	std::string LoadTreeLibraryFile(const std::string& path, TreeLibrary& out);
	// The recipes every world used before they were data (WorldGen.cpp up to 2026-12-09). What a world gets when trees.json is missing or wrong.
	const TreeLibrary& BuiltinTreeLibrary();
	// The shipped library (assets/data/trees.json), read again whenever the file changes; the built-in one, with an error in the log, when the
	// file is missing or wrong. Thread-safe.
	std::shared_ptr<const TreeLibrary> ShippedTreeLibrary();
	// Points ShippedTreeLibrary at another folder (a test, a tool); "" goes back to the engine's assets/data.
	void SetTreeLibraryDir(const std::string& dir);
	// The node of a species in the shipped library ("" = none: an unknown species, a graph's palette entry, a species with no node).
	std::string TreeNodeOf(const std::string& species);
	// ... and the node of what it gives besides its wood ("" = none).
	std::string TreeYieldOf(const std::string& species);
}
