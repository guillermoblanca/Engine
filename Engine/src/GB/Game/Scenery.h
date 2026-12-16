#pragma once
// T343: the trees and rocks of the scenery as the clans see them. They are the world's own placements (GeneratedWorld::Trees and Rocks), not
// resource nodes: the editor has them as entities "Tree N" and "Rock N" (SceneEditor::PopulateEnvironment, in the order of the placements) and
// GBSim only as the walls of its ground (SimRun: one circle per placement, in the same order). Nobody gathers from them; a farm zone painted over
// one turns it into a node of the data where it stood (FarmZones: the zone's first work, then cleared away as any node in it).
//
// The host gives the tribe (Tribe::SetScenery) two functions over its own copy:
//   Around  the props whose foot is inside a box (x, z), with the name both hosts give them ("Tree 12" is the 12th tree placement)
//   Remove  takes one away for good: from the scene and from the walls of the navigation (the editor's grid follows the scene within a second,
//           the save keeps it as a change of the world's baseline; GBSim redoes the cells around it at once). False: there is none of that name.
// With no host (a test, a scene without a world) there is no scenery: nothing changes. CPU only, deterministic (Around's order is the names').
#include "GB/Scene/Entity.h"
#include <glm/glm.hpp>
#include <functional>
#include <string>
#include <vector>

namespace GB
{
	struct SceneryProp
	{
		std::string Name;             // "Tree 12", "Rock 3"
		PropKind Kind = PropKind::Tree;
		int Index = 0;                // its number in the name (1 = the first placement of its kind)
		int Variant = 0;              // which procedural tree or rock of the world draws it
		std::string Species;          // a tree's species (GeneratedWorld::TreeSpeciesIds of its variant: "oak", "spruce"...; "" = unknown, a rock)
		std::string Stone;            // a rock's kind of stone (GeneratedWorld::RockStoneIds of its variant: "limestone", "granite"...; "" = unknown, a tree)
		glm::vec3 Position{ 0.0f };   // its foot
		float Yaw = 0.0f;             // degrees
		float Scale = 1.0f;
		float Radius = 0.0f;          // the wall it makes for the walkers (0: the host does not know)
		// The node type it becomes, when the host names it (the undergrowth: a fallen trunk is "fallen_trunk", a shrub "young_tree"); "" = by
		// its kind and species. Such a node is drawn with its own model (visuals.json), not with the prop.
		std::string Node;
	};

	struct SceneryHost
	{
		std::function<void(const glm::vec2& lo, const glm::vec2& hi, std::vector<SceneryProp>& out)> Around;
		std::function<bool(const std::string& name)> Remove;
		// Optional: the undergrowth whose foot is inside a box (fallen trunks, shrubs: SceneryProp::Node says what each becomes), for the
		// felling only (Felling.h): it is never in the way of a field or a work, as it never was. Remove takes one of its names away as well.
		std::function<void(const glm::vec2& lo, const glm::vec2& hi, std::vector<SceneryProp>& out)> Loose;
		explicit operator bool() const { return Around && Remove; }
	};

	struct GeneratedWorld;
	struct TreePlacement;
	// D0: what a piece of the undergrowth (GeneratedWorld::Undergrowth) becomes when a clan wants it (Felling.h): a fallen trunk "fallen_trunk"
	// (logs, with an axe), a shrub or a sapling "young_tree" (branches, by hand); "" = a declared decoration (SceneryDecorations) or a variant the
	// world does not have. Shared by the editor's scenery host and the test of what is drawn (scenery_yields).
	std::string UndergrowthNodeOf(const GeneratedWorld& world, const TreePlacement& piece);
	// Its part as a word: "standing", "stump", "fallen_trunk", "bucked" ("" = a variant the world does not have).
	std::string UndergrowthPartOf(const GeneratedWorld& world, const TreePlacement& piece);
	// D0: the pieces of the world drawn on purpose with nothing to give (the parts of UndergrowthPartOf): every other thing drawn gives something
	// (a tree its wood, a rock its stone: Felling.h, Quarrying.h). The test scenery_yields holds every world of the bench to it.
	const std::vector<std::string>& SceneryDecorations();

	// "Tree 12" -> PropKind::Tree and 12; false for any other name.
	bool ParseSceneryName(const std::string& name, PropKind& kind, int& index);
	// The scenery of an entity world as the editor fills it: the entities "Tree N" and "Rock N" with a prop and no ability system nor parts (a
	// resource node drawn with a prop has both). `radius` gives the wall of a prop (PlayerMode::MakeHost's), or none. The world must outlive it.
	// `species` names the species of a tree variant (the world's TreeSpeciesIds), or none.
	// `stone` names the kind of stone of a rock variant (the world's RockStoneIds), or none.
	SceneryHost EntityScenery(EntityWorld& world, std::function<float(const Entity&, float scale)> radius = {}, std::function<std::string(int variant)> species = {},
		std::function<std::string(int variant)> stone = {});
}
