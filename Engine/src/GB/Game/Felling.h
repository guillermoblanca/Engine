#pragma once
// Any tree of the world is wood and gives what its species gives (it widens T343). The world's own trees (GeneratedWorld::Trees: the scenery,
// Scenery.h) are not nodes: there are thousands, and each node is an entity with its ability system. A tree becomes nodes only when it is
// wanted (Make):
//   - the node of its species (trees.json "node": oak_tree, spruce_tree, palm_tree...; the generic "tree" when the content has none), with
//     FarmZones::Convert: it stands where the tree stood, drawn with the same tree, felled with an axe for wood and branches; it never grows back (T419): felled to the end it leaves a stump (nodes.json onEmpty,
//     ResourceSystem::Turn) and gives tree seed (but a dead tree);
//   - and the node of what it gives besides (trees.json "yield": tree_acorns, tree_nuts, tree_resin, tree_bast, tree_coconuts, palm_fronds,
//     tree_fungus, dead_wood), at its foot ("scenery tree acorns 12" beside "scenery oak tree 12"): gathered by hand without felling the tree,
//     and it grows back. What they give is of use in the game: acorns (acorn meal, a food, and tree seed), beech nuts, coconuts and bracket
//     fungus (food), resin (the dugout, the scroll), bast and palm fibre (fibre: cordage, baskets...) and dry sticks (branches, fuel and
//     shelters without an axe).
//
// Who makes them:
//   Mark    the player: `game fell <x z> [priority] [yield]` (the radial "Fell" or "Harvest" on a tree) marks the tree nearest the point within
//           kPick to fell, or what it gives to gather (ColonyDesignations::Designate: the mark goes once it is empty).
//   Supply  the clans, at the posting of jobs (one line in Tribe::PostJobs), by economy.forestry (ForestryRules; reach 0 = off): a clan that
//           holds an axe and knows fewer than `want` standing trees within `reach` of its camp makes the nearest of the world's trees into
//           nodes; and a clan whose plan lacks an item a tree gives (ProductionPlan::Raw: resin for a dugout, acorns for acorn meal...) or that
//           is short of food (fewer than `foodDays` days of it) and knows no node of that item near makes the nearest tree that gives it.
//           At most `batch` trees, every `every` seconds; never a tree on the land another clan holds.
//
// CPU only, deterministic (the trees by distance, then by number). Nothing here is saved: the nodes made are saved as any node of the scene,
// and the trees gone as a change of the world's baseline (the host's Remove).
#include <glm/vec2.hpp>
#include <string>

namespace GB
{
	class Tribe;
	struct TribeContext;
	struct SceneryProp;

	class Felling
	{
	public:
		static constexpr float kPick = 3.0f;    // `fell x z`: the tree nearest the point, within this
		static constexpr float kBeside = 0.3f;  // a tree's yield stands at its foot: this close to the tree's node

		struct Reply
		{
			bool Ok = false;
			std::string Text;   // English (the commands' answers and the tests read it)
		};

		// The node `prop` (a tree of the scenery) is made into: its name ("scenery oak tree 12"), "" when the content has no node for it.
		static std::string NodeFor(const TribeContext& ctx, const SceneryProp& prop);
		static std::string NodeFor(const Tribe& tribe, const SceneryProp& prop);
		// ... and the node of what it gives besides ("scenery tree acorns 12"; "" = nothing, or the content has no such node).
		static std::string YieldFor(const TribeContext& ctx, const SceneryProp& prop);
		static std::string YieldFor(const Tribe& tribe, const SceneryProp& prop);
		// The item that yield gives ("acorn"; "" = none).
		static std::string YieldItem(const TribeContext& ctx, const SceneryProp& prop);
		// Makes the tree its nodes (the tree's and its yield's), known to the clan from then on; false when it cannot (no node for it, the host
		// has no such tree). `why` goes to the log.
		static bool Make(TribeContext& ctx, const SceneryProp& prop, const std::string& why);
		// The node of the tree nearest `at` within kPick (made now from a tree of the world if it is not one yet), or with `yield` the node of
		// what it gives; "" when there is none (and `why` says so).
		static std::string TreeAt(TribeContext& ctx, const glm::vec2& at, bool yield, std::string& why);
		// The player's mark: the tree at `at` felled first, or (`yield`) what it gives gathered first (priority 1..10, as the marks).
		static Reply Mark(TribeContext& ctx, const glm::vec2& at, int priority = 1, bool yield = false);
		static Reply Mark(Tribe& tribe, const glm::vec2& at, int priority = 1, bool yield = false);
		// The clan's own: how many trees of the world it made nodes now (0: the rule off, not yet time, nothing wanted).
		static int Supply(TribeContext& ctx, double& next);   // `next`: when it looks again (the tribe keeps it: Tribe::SupplyTrees)
		static int Supply(Tribe& tribe);

		// ---- the tribe's hook (one line in Tribe::PostJobs)
		static void Post(Tribe& tribe) { (void)Supply(tribe); }

	private:
		static void Logged(TribeContext& ctx, const std::string& text);
	};
}
