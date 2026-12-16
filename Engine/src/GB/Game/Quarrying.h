#pragma once
// D0 (docs/SIGUIENTES_PASOS.md, «Que lo que ves sea verdad»): any rock of the world is stone, as any tree is wood (Felling.h). The world's own
// rocks (GeneratedWorld::Rocks, the scenery: "Rock N") are not nodes; a rock becomes one only when it is wanted, with FarmZones::Convert: it
// stands where the rock stood, drawn with the same rock, and gives what its node gives.
//
// WHICH NODE: by its size, from the data. Every node of nodes.json drawn as a rock of the world (spawn.prop "rock", no stack) says the sizes it
// is drawn at (spawn.scaleMin..scaleMax): a pebble is loose stones (picked by hand), a small rock rock_small, a rock "rock", a big one a boulder
// (more stone). The size of a rock of the scenery is its wall (SceneryProp::Radius, which both hosts give at about 0.75 of the rock's radius:
// GBSim 0.8 x size x scale, the editor 0.65 of its bounds) over 0.75, or its scale when the host gives no wall. The node whose sizes hold it,
// else the nearest; "rock" when the content has none of them.
//
// Who makes them (as Felling):
//   Mark    the player: `game quarry <x z> [priority]` marks the rock nearest the point within kPick to quarry (ColonyDesignations).
//   Supply  the clans, at the posting of jobs (one line in ClanWork::PostJobs), by economy.quarry (QuarryRules; reach 0 = off): a clan that holds
//           what the rock's node asks (a pickaxe; loose stones nothing) and whose plan needs stone (ProductionPlan::Raw) or that knows fewer than
//           `want` nodes of it with stone left within `reach` of its camp makes the nearest rocks of the world into nodes, `batch` at a time,
//           every `every` seconds; never a rock on the land another clan holds, always within its work reach.
//
// CPU only, deterministic (the rocks by distance, then by number). Nothing here is saved: the nodes made are saved as any node of the scene,
// and the rocks gone as a change of the world's baseline (the host's Remove).
#include <glm/vec2.hpp>
#include <map>
#include <string>

namespace GB
{
	class Tribe;
	struct TribeContext;
	struct SceneryProp;
	struct ResourceNodeDef;

	class Quarrying
	{
	public:
		static constexpr float kPick = 3.0f;        // `quarry x z`: the rock nearest the point, within this
		static constexpr float kWallShare = 0.75f;  // a rock's wall over its radius (see above)

		struct Reply
		{
			bool Ok = false;
			std::string Text;   // English (the commands' answers and the tests read it)
		};

		// The size of a rock of the scenery as the nodes' sizes read it (see above).
		static float SizeOf(const SceneryProp& prop);
		// The node type a rock of the scenery becomes (nullptr: the content has none drawn as a rock).
		static const ResourceNodeDef* RockDef(const std::map<std::string, ResourceNodeDef>& defs, const SceneryProp& prop);
		// Its node's name ("scenery boulder 12"; "" = not a rock, or no node for it).
		static std::string NodeFor(const TribeContext& ctx, const SceneryProp& prop);
		static std::string NodeFor(const Tribe& tribe, const SceneryProp& prop);
		// Makes the rock its node, known to the clan from then on; false when it cannot. `why` goes to the log.
		static bool Make(TribeContext& ctx, const SceneryProp& prop, const std::string& why);
		// The node of the rock nearest `at` within kPick (made now from a rock of the world if it is not one yet); "" when there is none.
		static std::string RockAt(TribeContext& ctx, const glm::vec2& at, std::string& why);
		// The player's mark: the rock at `at` quarried first (priority 1..10, as the marks).
		static Reply Mark(TribeContext& ctx, const glm::vec2& at, int priority = 1);
		static Reply Mark(Tribe& tribe, const glm::vec2& at, int priority = 1);
		// The clan's own: how many rocks of the world it made nodes now (0: the rule off, not yet time, nothing wanted).
		static int Supply(TribeContext& ctx, double& next);   // `next`: when it looks again (ClanLogistics::QuarryNext)
		static int Supply(Tribe& tribe);
	};
}
