// Any tree of the world is wood and gives what its species gives: made nodes when it is wanted (see Felling.h).
#include "GB/Game/Felling.h"
#include "GB/Game/FarmZones.h"
#include "GB/Game/Scenery.h"
#include "GB/Game/TechVerbs.h"
#include "GB/Game/Transplant.h"
#include "GB/Game/Tribe.h"
#include "GB/Gameplay/Resources.h"
#include "GB/Gameplay/WorldResources.h"
#include "GB/World/TreeLibrary.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cstdio>
#include <set>
#include <vector>

namespace GB
{
	void Felling::Logged(Tribe& tribe, const std::string& text)
	{
		char t[48];
		std::snprintf(t, sizeof t, "%6.1f ", tribe.Time());
		tribe.m_Log.push_back(std::string(t) + text);
	}

	namespace
	{
		bool Chopped(const ResourceNodeDef& def) { return def.Ability == "Chop"; }

		std::string Spaced(std::string s)
		{
			std::replace(s.begin(), s.end(), '_', ' ');
			return s;
		}

		// The foot of a node of the scene (false: there is none of that name).
		bool FootOf(const EntityWorld* world, const std::string& node, glm::vec2& at)
		{
			if (!world) return false;
			const EntityId id = world->FindByName(node);
			if (id == NullEntity) return false;
			const glm::vec4 p = world->WorldMatrix(id)[3];
			at = { p.x, p.z };
			return true;
		}

		// The yield's node type of a tree of the world (nullptr = none in the content).
		const ResourceNodeDef* YieldDef(const Tribe& tribe, const SceneryProp& prop)
		{
			if (prop.Kind != PropKind::Tree || prop.Species.empty()) return nullptr;
			const auto def = tribe.NodeDefs().find(TreeYieldOf(prop.Species));
			return def != tribe.NodeDefs().end() ? &def->second : nullptr;
		}
	}

	std::string Felling::NodeFor(const Tribe& tribe, const SceneryProp& prop)
	{
		if (prop.Kind != PropKind::Tree) return {};
		const ResourceNodeDef* def = FarmZones::SceneryDef(tribe, prop);
		return def ? FarmZones::SceneryNode(*def, prop.Index) : std::string();
	}

	std::string Felling::YieldFor(const Tribe& tribe, const SceneryProp& prop)
	{
		const ResourceNodeDef* def = YieldDef(tribe, prop);
		return def ? "scenery " + Spaced(def->Id) + " " + std::to_string(prop.Index) : std::string();   // (BuildNodeAt's name)
	}

	std::string Felling::YieldItem(const Tribe& tribe, const SceneryProp& prop)
	{
		const ResourceNodeDef* def = YieldDef(tribe, prop);
		return def ? def->Item : std::string();
	}

	bool Felling::Make(Tribe& tribe, const SceneryProp& prop, const std::string& why)
	{
		const std::string node = NodeFor(tribe, prop);
		if (node.empty()) return false;
		const AbilitySystemComponent* tree = FarmZones::Convert(tribe, prop, node, "felling", false);
		if (!tree) return false;
		const glm::vec2 at(prop.Position.x, prop.Position.z);
		tribe.m_Clan.Observe({ node, ColonyDesignations::KindOf(tribe, node), at, ResourceSystem::Amount(*tree), tribe.m_Time, false });
		std::string made = node;
		// what it gives besides its wood: a node of its own at the tree's foot (drawn on the trunk or round it), gathered without felling it
		if (const ResourceNodeDef* def = YieldDef(tribe, prop))
		{
			ResourceSpot spot;
			spot.Node = def->Id;
			spot.Position = prop.Position;
			spot.Yaw = prop.Yaw;
			spot.Scale = 1.0f;
			const Entity* e = tribe.m_Entities->Find(BuildNodeAt(*tribe.m_Entities, spot, *def, prop.Index, "scenery "));
			if (e && e->Gameplay && !tribe.m_Gameplay->Find(e->Name))
			{
				AbilitySystemComponent* a = tribe.m_Gameplay->Create(e->Name);
				a->FromComponent(*e->Gameplay);
				tribe.m_Clan.Observe({ e->Name, def->Id, at, ResourceSystem::Amount(*a), tribe.m_Time, false });
				made += " and " + e->Name;
			}
		}
		Logged(tribe, why + ": " + prop.Name + " of the world is now " + made);
		return true;
	}

	std::string Felling::TreeAt(Tribe& tribe, const glm::vec2& at, bool yield, std::string& why)
	{
		// a node that is a tree already (one the clan chops: felled ones too, they grow back)
		std::string node;
		float best = kPick;
		glm::vec2 foot(0.0f);
		if (tribe.m_Gameplay)
			for (const GameplayWorld::Tagged& t : tribe.m_Gameplay->WithTag("Resource.Node"))
			{
				const auto def = tribe.m_Defs.find(ColonyDesignations::KindOf(tribe, *t.Name));
				glm::vec2 p;
				if (def == tribe.m_Defs.end() || !Chopped(def->second) || !FootOf(tribe.m_Entities, *t.Name, p)) continue;
				const float d = glm::distance(p, at);
				if (d < best || (d == best && !node.empty() && *t.Name < node)) { best = d; node = *t.Name; foot = p; }
			}
		// a tree of the world nearer still: made its nodes now
		std::vector<SceneryProp> found;
		const SceneryProp* prop = nullptr;
		if (tribe.m_Scenery)
		{
			tribe.m_Scenery.Around(at - glm::vec2(kPick), at + glm::vec2(kPick), found);
			for (const SceneryProp& s : found)
			{
				if (s.Kind != PropKind::Tree || NodeFor(tribe, s).empty()) continue;
				const float d = glm::distance(glm::vec2(s.Position.x, s.Position.z), at);
				if (d < best) { best = d; prop = &s; }
			}
		}
		if (prop)
		{
			if (yield && YieldFor(tribe, *prop).empty()) { why = prop->Name + " gives nothing besides its wood"; return {}; }
			if (!Make(tribe, *prop, "the player marks it")) { why = "cannot make " + prop->Name + " a node"; return {}; }
			return yield ? YieldFor(tribe, *prop) : NodeFor(tribe, *prop);
		}
		if (node.empty()) { why = "there is no tree within " + std::to_string(static_cast<int>(kPick)) + " m of that point"; return {}; }
		if (!yield) return node;
		// the yield of a tree that is a node already: the node of a yield at its foot
		std::set<std::string> yields;
		for (const auto& [id, s] : ShippedTreeLibrary()->Species) if (!s.Yield.empty()) yields.insert(s.Yield);
		for (const GameplayWorld::Tagged& t : tribe.m_Gameplay->WithTag("Resource.Node"))
		{
			glm::vec2 p;
			if (yields.count(ColonyDesignations::KindOf(tribe, *t.Name)) && FootOf(tribe.m_Entities, *t.Name, p) && glm::distance(p, foot) <= kBeside) return *t.Name;
		}
		why = node + " gives nothing besides its wood";
		return {};
	}

	Felling::Reply Felling::Mark(Tribe& tribe, const glm::vec2& at, int priority, bool yield)
	{
		if (priority < 1 || priority > 10) return { false, "the priority goes from 1 (first) to 10 (last)" };
		// (asked before a tree of the world is made a node: a clan that cannot fell leaves it as it is)
		if (!yield)
			if (const auto tree = tribe.m_Defs.find("tree"); tree != tribe.m_Defs.end())
				if (const std::string why = TechVerbs::WhyNot(tribe, "designate", tree->first); !why.empty()) return { false, "the clan " + why };
		std::string why;
		const std::string node = TreeAt(tribe, at, yield, why);
		if (node.empty()) return { false, why };
		const ColonyDesignations::Reply r = tribe.m_Designations.Designate(tribe, node, priority);
		if (!r.Ok) return { false, r.Text };
		return { true, node + (yield ? " is marked to gather" : " is marked to fell") + " (priority " + std::to_string(priority) + ")" };
	}

	int Felling::Supply(Tribe& tribe)
	{
		const ForestryRules& rules = tribe.Config.Econ.Forestry;
		if (rules.Reach <= 0.0f || !tribe.m_Scenery || !tribe.m_Gameplay || !tribe.m_Entities || !tribe.m_Items) return 0;
		if (tribe.m_Time < tribe.m_FellNext) return 0;
		tribe.m_FellNext = tribe.m_Time + static_cast<double>(rules.Every);
		const glm::vec2 camp = tribe.Config.Economy.Camp;

		// what the clan knows standing by its camp: trees it chops, and the items its nodes give
		int trees = 0;
		std::set<std::string> nearItems;
		for (const auto& [name, e] : tribe.m_Clan.All())
		{
			const auto def = tribe.m_Defs.find(e.Kind);
			if (def == tribe.m_Defs.end() || glm::distance(e.Pos, camp) > rules.Reach) continue;
			const AbilitySystemComponent* a = tribe.m_Gameplay->Find(name);
			if (!a || ResourceSystem::Amount(*a) <= 0) continue;
			if (Chopped(def->second)) ++trees;
			nearItems.insert(def->second.Item);
		}
		// wood: an axe, and fewer trees known than it wants
		const auto tree = tribe.m_Defs.find("tree");
		const std::string tool = tree != tribe.m_Defs.end() ? tree->second.RequiresTag : std::string("Item.Tool.Axe");
		int axes = tool.empty() ? 1 : tribe.m_Store.CountTagged(*tribe.m_Items, tool);
		for (const TribeMember& m : tribe.m_Members) if (!tool.empty() && !m.Dead && m.Body) axes += m.Body->Bag().CountTagged(*tribe.m_Items, tool);
		const int forWood = axes > 0 ? std::max(0, rules.Want - trees) : 0;
		// what a tree gives: an item its plan lacks, or food when it is short of it, that no node it knows by the camp gives
		std::set<std::string> wanted;
		for (const auto& [item, units] : tribe.m_Plan.Raw) if (units > 0 && !nearItems.count(item)) wanted.insert(item);
		const bool hungry = rules.FoodDays > 0.0f && tribe.FoodDays() < rules.FoodDays;
		if (forWood == 0 && wanted.empty() && !hungry) return 0;

		// the world's trees nearest the camp (not on the land another clan holds)
		std::vector<SceneryProp> found;
		tribe.m_Scenery.Around(camp - glm::vec2(rules.Reach), camp + glm::vec2(rules.Reach), found);
		std::vector<std::pair<float, const SceneryProp*>> near;
		for (const SceneryProp& s : found)
		{
			if (s.Kind != PropKind::Tree) continue;
			const glm::vec2 at(s.Position.x, s.Position.z);
			const float d = glm::distance(at, camp);
			if (d > rules.Reach || NodeFor(tribe, s).empty() || !Transplant::Held(tribe, std::string(), at).empty()) continue;
			near.push_back({ d, &s });
		}
		std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first < b.first : a.second->Index < b.second->Index; });
		int made = 0;
		// first what it lacks (one tree for each item), then wood
		std::set<const SceneryProp*> used;
		std::set<std::string> served;
		for (const auto& [d, s] : near)
		{
			if (made >= rules.Batch) break;
			const std::string item = YieldItem(tribe, *s);
			if (item.empty() || served.count(item) || nearItems.count(item)) continue;
			const bool lacks = wanted.count(item) != 0, food = hungry && tribe.IsFood(item);
			if (!lacks && !food) continue;
			if (!Make(tribe, *s, lacks ? "the clan's plan lacks " + item : "the clan is short of food")) continue;
			served.insert(item);
			used.insert(s);
			++made;
		}
		int wood = 0;
		for (const auto& [d, s] : near)
		{
			if (made >= rules.Batch || wood >= forWood) break;
			if (used.count(s) || !Make(tribe, *s, "the clan has too few trees by its camp")) continue;
			++wood;
			++made;
		}
		return made;
	}
}
