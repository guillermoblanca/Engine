#pragma once
// Any tree of the world is wood (step 3 of "trees that are resource nodes"; it widens T343). The world's own trees (GeneratedWorld::Trees: the
// scenery, Scenery.h) are not nodes: there are thousands, and each node is an entity with its ability system. A tree becomes one only when it
// is wanted, with FarmZones::Convert: a node of its species (trees.json "node": oak_tree, spruce_tree, palm_tree...; the generic "tree" when the
// content has none) stands where it stood, drawn with the same tree, and works as any other node from then on (felled to a stump, it grows back
// unless it is a dead tree). Two ways:
//
//   Mark    the player's: `game fell <x z>` (the radial "Fell" on a tree) marks the tree nearest the point within kPick to gather first
//           (ColonyDesignations::Designate: the mark goes once it is felled). A tree that is a node already is marked as it is.
//   Post    the clans' own, at the posting of jobs (one line in Tribe::PostJobs): economy.forestry (ForestryRules; reach 0 = off) - a clan that
//           holds a tool for felling and knows fewer than `want` standing trees within `reach` of its camp makes up to `batch` of the world's
//           trees nearest the camp into nodes (not those on the land another clan holds), and the clan knows of them (its map). At most every
//           `every` seconds.
//
// CPU only, deterministic (the trees by distance, then by number). Nothing here is saved: the nodes made are saved as any node of the scene,
// and the trees gone as a change of the world's baseline (the host's Remove).
#include <glm/vec2.hpp>
#include <string>

namespace GB
{
	class Tribe;
	struct SceneryProp;

	class Felling
	{
	public:
		static constexpr float kPick = 3.0f;   // `fell x z`: the tree nearest the point, within this

		struct Reply
		{
			bool Ok = false;
			std::string Text;   // English (the commands' answers and the tests read it)
		};

		// The node `prop` (a tree of the scenery) is made into now: its name ("scenery oak tree 12"), "" when the content has no node for it.
		static std::string NodeFor(const Tribe& tribe, const SceneryProp& prop);
		// The tree nearest `at` within kPick, made a node if it is not one yet; "" when there is none (and `why` says so).
		static std::string TreeAt(Tribe& tribe, const glm::vec2& at, std::string& why);
		// The player's mark: the tree at `at` felled first (priority 1..10, as the marks).
		static Reply Mark(Tribe& tribe, const glm::vec2& at, int priority = 1);
		// The clan's own: how many trees of the world it made nodes now (0: the rule off, not yet time, no tool, enough trees known).
		static int Supply(Tribe& tribe);

		// ---- the tribe's hook (one line in Tribe::PostJobs)
		static void Post(Tribe& tribe) { (void)Supply(tribe); }

	private:
		static void Logged(Tribe& tribe, const std::string& text);
	};
}
