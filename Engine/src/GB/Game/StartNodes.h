#pragma once
// D114 (documentation/01_diseno/PLAYTEST_2026-12-18_PROPUESTAS.md, note 24): the player's clan finds what its start needs near its camp, whatever
// the map. On the nomads' valley (seed 5) the wild grain of the world grows in three to six meadows of 3 km² (nodes.json: wild_grain zones), and
// the nearest was 707 m from the band's camp, twenty times its work reach (35 m): the player never saw a cereal seed. The founding's "near"
// block (colony.json, FoundingRules::Near) says how many of a node the clan founded with a party finds within so many metres of its camp; what
// the world already has there counts, and what is missing is planted as a small cluster on the nearest fitting ground (the node's own biomes
// first, then any dry, gentle ground clear of the world's trees and rocks).
//
// Both hosts call it once, as the player's clan is founded, after the world's nodes exist: the editor's `village ... party <n>` (GB.exe's new
// game; EditorClans.cpp) and GBSim --party (SimRun, SimQA.cpp). The nodes are top-level entities named "start <type> <n>" (BuildNodeAt), outside
// the world's baseline, so a save keeps them as it keeps a village's patch. CPU only, deterministic (the world's seed and the data; no dice).
#include "GB/Game/FoundingRules.h"
#include "GB/Gameplay/WorldResources.h"
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	class EntityWorld;

	class StartNodes
	{
	public:
		static constexpr const char* kPrefix = "start ";   // the names of the nodes planted (BuildNodeAt: "start wild grain 1")
		static constexpr float kClear = 4.0f;               // never closer than this to the camp, whatever the data's `from` (the band stands there)

		struct Plan
		{
			std::string Node;               // the node type
			int Had = 0;                    // how many the world already had within the rule's reach
			std::vector<glm::vec2> Spots;   // where the missing ones go (empty: none missing, or no ground for them)
		};

		// How many nodes of `node` (tag Resource.Node.<node>) stand within `within` metres of `at` in the scene.
		static int CountNear(const EntityWorld& world, const std::string& node, const glm::vec2& at, float within);
		// What is missing near `camp` for each node of the founding's `near` (in id order), and where it would go.
		static std::vector<Plan> PlanFor(const FoundingRules& rules, const std::map<std::string, ResourceNodeDef>& defs, const ResourceGround& ground,
			const EntityWorld& world, const glm::vec2& camp, uint32_t seed);
		// Plants the plans' spots (on the ground of `height`). Returns the names of the nodes made; their ability systems are the host's to make
		// (as for any entity made after the scene was loaded).
		static std::vector<std::string> Build(EntityWorld& world, const std::vector<Plan>& plans, const std::map<std::string, ResourceNodeDef>& defs,
			const std::function<float(float, float)>& height, uint32_t seed);
		// PlanFor then Build; one line for the hosts' report ("" when nothing was missing): "wild_grain 3 planted (0 within 30 m)".
		static std::string Plant(EntityWorld& world, const FoundingRules& rules, const std::map<std::string, ResourceNodeDef>& defs, const ResourceGround& ground,
			const glm::vec2& camp, uint32_t seed, std::vector<std::string>* made = nullptr);
	};
}
