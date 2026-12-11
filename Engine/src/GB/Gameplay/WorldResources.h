#pragma once
#include "GB/Scene/Entity.h"
#include "GB/Gameplay/Items.h"
#include "GB/Gameplay/Resources.h"
#include "GB/World/FishSchools.h"
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	struct GeneratedWorld;

	// Resource nodes spread over a generated world (the patch of BuildResourcePatch is a few rows around a camp; this is the whole map): every node type
	// whose data has a spawn (ResourceNodeDef::Spawn) grows on its biomes, on ground that is not too steep, away from the water (or by it), from the
	// world's own trees and rocks and from the other nodes. Pure CPU: the planner sees the world through ResourceGround, so tests can feed it any ground.
	// On top of that come the "patches" (forests, stony ground, flower beds) of a NatureConfig: groups of nodes with clearings and ragged edges (docs/BOSQUES.md).

	// What the planner needs to know of the ground. Every function takes world x and z.
	struct ResourceGround
	{
		struct Blocker { glm::vec2 At{ 0.0f }; float Radius = 1.0f; };   // a tree or a rock of the world: no node closer than its radius
		glm::vec2 Min{ 0.0f }, Max{ 0.0f };
		std::function<float(float, float)> Height;
		std::function<std::string(float, float)> Biome;          // "Water", "Shore", "Meadow", "Forest", "Rock", "Snow", "Dunes"
		std::function<float(float, float)> SlopeDegrees;
		std::function<float(float, float)> WaterDistance;        // metres to the lake or the river (0 in the water, large when there is none)
		std::function<float(float, float)> WaterDepth;           // metres of water over the ground (0 on dry ground; unset = no water bed)
		std::function<bool(float, float)> InSea;                 // the point is in the sea, not a lake or the river (unset = no sea)
		std::function<std::string(float, float)> Climate;       // the dominant climate zone ("temperate", "taiga"...; unset = no climate rule asks)
		std::function<float(float, float)> Warmth;               // 0 cold .. 1 hot (unset = no warmth rule asks)
		std::vector<Blocker> Blockers;
		int TreeVariants = 0, RockVariants = 0;                  // how many procedural trees and rocks the world has (0 = none: the nodes are drawn with primitives)
		// The variant of the world's own tree nearest a point (within a few tens of metres; -1: none, or unset). A node drawn as a tree takes it, so it
		// is of the species the world grows there (spruce in the taiga, acacia in the steppe), not any of the world's recipes (a palm in the taiga).
		std::function<int(float, float)> TreeVariantAt;
		// T411: the schools of fish of the world's water (unset = none): each gets a fishing spot on its bank (FishingSites.h, appended by the planners)
		std::function<std::vector<FishSchool>()> Fish;
	};

	struct ResourceSpot
	{
		std::string Node;           // node type id
		glm::vec3 Position{ 0.0f }; // on the ground
		float Yaw = 0.0f;           // degrees
		float Scale = 1.0f;         // size of its model (ResourceSpawnDef::ScaleMin..ScaleMax)
		int Variant = -1;           // which procedural tree or rock of the world draws it (-1 = primitives)
		int Stack = 0;              // rocks piled on top of this one
		float Radius = 0.0f;        // the room it asked for: no other node is closer than the larger of the two radii
	};

	// R1: a resource zone: a round area of the map where a type of node grows (ResourceSpawnDef::Zones), with a ragged edge.
	struct ResourceZone
	{
		std::string Node;           // node type id
		glm::vec2 Centre{ 0.0f };   // x, z
		float Radius = 0.0f;
		bool Fallback = false;      // on a biome of the rule's Fallback (the map had too few places of its own biomes)
	};
	// The zones of every type that has them, by type id and then in the order they were chosen. The same ground, data and seed give the same zones
	// (PlanWorldResources and PlanWorldNature place those types only inside them).
	std::vector<ResourceZone> PlanResourceZones(const ResourceGround& ground, const std::map<std::string, ResourceNodeDef>& nodes, uint32_t seed);
	// Whether a point is inside a zone, with the zone's ragged edge (as the nodes are placed).
	bool InResourceZone(const ResourceZone& zone, const glm::vec2& p, uint32_t seed);

	// Where every node goes. The same ground, data and seed always give the same spots, in the same order. `density` scales every PerHectare
	// (and Max), for a richer or poorer world. Rare types are placed first, so the common ones cannot crowd them out.
	// Whether a node type's climate (ResourceSpawnDef::Climates, WarmthMin..WarmthMax) lets it stand at p: true when the ground cannot say.
	bool ClimateFits(const ResourceSpawnDef& spawn, const ResourceGround& ground, const glm::vec2& p);
	// The node types for a camp's patch at `at` (BuildResourcePatch): those whose climate does not fit there keep no place in it (their patch is
	// emptied: no berry bush in a desert camp).
	std::map<std::string, ResourceNodeDef> PatchNodesFor(const std::map<std::string, ResourceNodeDef>& nodes, const ResourceGround& ground, const glm::vec2& at);

	std::vector<ResourceSpot> PlanWorldResources(const ResourceGround& ground, const std::map<std::string, ResourceNodeDef>& nodes, uint32_t seed, float density = 1.0f);

	// How many spots of each type, in id order (for the editor and the tests).
	std::map<std::string, int> CountSpots(const std::vector<ResourceSpot>& spots);

	// ---- patches: forests, stony ground and flower beds (assets/data/bosques.json)
	struct NaturePatchMix { std::string Node; float Weight = 1.0f; };

	// A kind of patch. The map is cut in cells of `Cell` metres; a cell whose centre is on one of `Biomes` gets a patch with that chance (times the abundance).
	// A patch has a radius between RadiusMin and RadiusMax and a ragged edge; inside, nodes go on a jittered grid of `Spacing` metres, thinned toward the edge
	// (`Fill` at the centre), with clearings where a noise field is below `Clearings`. Each node is one of `Mix` (by weight), sized by its own spawn data.
	struct NaturePatchDef
	{
		std::string Id;
		std::map<std::string, float> Biomes;    // biome -> chance of a patch in a cell centred there (0..1)
		float Cell = 64.0f;
		float RadiusMin = 12.0f, RadiusMax = 30.0f;
		float Spacing = 3.6f;
		float Fill = 0.9f;
		float Clearings = 0.25f;                // 0..0.6: nodes are left out where the noise is below this (glades)
		float MaxSlope = 30.0f;
		int Max = 0;                            // most nodes of this kind over the map (0 = no limit)
		std::vector<NaturePatchMix> Mix;
	};

	struct NatureConfig
	{
		float Abundance = 1.0f;                 // multiplies the density of every wild node and the chance and size of every patch: 1 = as the node data says
		int MaxNodes = 3000;                    // most nodes the patches add over the whole map (the entity budget)
		std::vector<NaturePatchDef> Patches;
		bool operator==(const NatureConfig& o) const;
	};

	// "" or what is wrong; the config is left as it was on a mistake. Unknown biomes, empty mixes and values out of range are refused.
	// A document of the content packs carries it under "nature" (assets/data/bosques.json); a bare config object is read as it is.
	std::string ParseNatureConfig(const std::string& json, NatureConfig& out);
	// The "nature" section of a pack document: "" and nothing changes when the document has none.
	std::string LoadNatureSection(const std::string& json, NatureConfig& out);
	// Every resource node of the catalogue has a way into the world: spread by biome (its spawn), in the patch a clan's camp gets, or in a patch of the
	// nature config, or as the node of a species of tree (trees.json: the world's own trees are made it when they are felled); a problem for each
	// one that has none (designed and never seen in a game: what happened to the grain).
	std::vector<std::string> UnplacedNodes(const std::map<std::string, ResourceNodeDef>& nodes, const NatureConfig& nature);
	std::string LoadNatureConfigFile(const std::string& path, NatureConfig& out);
	std::string NatureConfigToJson(const NatureConfig& cfg);

	// PlanWorldResources(density = Abundance) and then the patches, in the room the wild nodes left. Same ground, data, config and seed = same spots.
	std::vector<ResourceSpot> PlanWorldNature(const ResourceGround& ground, const std::map<std::string, ResourceNodeDef>& nodes, const NatureConfig& config, uint32_t seed);

	// The ground of a generated world, with its trees and rocks as blockers. The world must outlive the result (it is read through it).
	ResourceGround ResourceGroundOf(const GeneratedWorld& world);

	// Puts the planned nodes in the scene under "World resources" (an older set is replaced), named "wild <type> <n>" so they never clash with the
	// patch's "tree 1". The nodes behave like any other: the ResourceSystem, the tribe and the abilities find them by their tags. The root is tagged
	// "world": the nodes come from the seed, so a saved game rebuilds them with the world (its baseline) and keeps only the ones that changed.
	ResourceLayout BuildWorldResources(EntityWorld& world, const std::vector<ResourceSpot>& spots, const std::map<std::string, ResourceNodeDef>& nodes);
	// T343: one node of type `def` on a spot, at the top of the scene, named as BuildWorldResources names them (`prefix` + its type with spaces + " " +
	// `index`: "scenery tree 12") and drawn the same way (the spot's tree or rock of the world, or primitives). NullEntity when that name is taken.
	// Its ability system is the caller's to make (GameplayWorld::Create + FromComponent), as for any entity made after the scene was loaded.
	EntityId BuildNodeAt(EntityWorld& world, const ResourceSpot& spot, const ResourceNodeDef& def, int index, const std::string& prefix);

	// Sets every node of a layout on the ground (the patch is laid out flat around its origin; on a hillside its nodes would float or sink).
	void SnapToGround(EntityWorld& world, const ResourceLayout& layout, const std::function<float(float, float)>& height);
}
