// Any tree of the world is wood: made a node of its species when it is wanted (see Felling.h).
#include "GB/Game/Felling.h"
#include "GB/Game/FarmZones.h"
#include "GB/Game/Scenery.h"
#include "GB/Game/TechVerbs.h"
#include "GB/Game/Transplant.h"
#include "GB/Game/Tribe.h"
#include "GB/Gameplay/Resources.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cstdio>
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
	}

	std::string Felling::NodeFor(const Tribe& tribe, const SceneryProp& prop)
	{
		if (prop.Kind != PropKind::Tree) return {};
		const ResourceNodeDef* def = FarmZones::SceneryDef(tribe, prop);
		return def ? FarmZones::SceneryNode(*def, prop.Index) : std::string();
	}

	std::string Felling::TreeAt(Tribe& tribe, const glm::vec2& at, std::string& why)
	{
		// a node that is a tree already (one the clan chops: felled ones too, they grow back)
		std::string node;
		float best = kPick;
		if (tribe.m_Gameplay && tribe.m_Entities)
			for (const GameplayWorld::Tagged& t : tribe.m_Gameplay->WithTag("Resource.Node"))
			{
				const auto def = tribe.m_Defs.find(ColonyDesignations::KindOf(tribe, *t.Name));
				if (def == tribe.m_Defs.end() || !Chopped(def->second)) continue;
				const EntityId id = tribe.m_Entities->FindByName(*t.Name);
				if (id == NullEntity) continue;
				const glm::vec4 p = tribe.m_Entities->WorldMatrix(id)[3];
				const float d = glm::distance(glm::vec2(p.x, p.z), at);
				if (d <= best && (node.empty() || d < best || *t.Name < node)) { best = d; node = *t.Name; }
			}
		// a tree of the world nearer still: made the node of its species now
		const SceneryProp* prop = nullptr;
		std::vector<SceneryProp> found;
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
			const std::string name = NodeFor(tribe, *prop);
			if (!FarmZones::Convert(tribe, *prop, name, "felling", false)) { why = "cannot make " + prop->Name + " a node"; return {}; }
			Logged(tribe, prop->Name + " of the world is now " + name);
			return name;
		}
		if (node.empty()) why = "there is no tree within " + std::to_string(static_cast<int>(kPick)) + " m of that point";
		return node;
	}

	Felling::Reply Felling::Mark(Tribe& tribe, const glm::vec2& at, int priority)
	{
		if (priority < 1 || priority > 10) return { false, "the priority goes from 1 (first) to 10 (last)" };
		// (asked before a tree of the world is made a node: a clan that cannot fell leaves it as it is)
		const auto tree = tribe.m_Defs.find("tree");
		if (tree != tribe.m_Defs.end())
			if (const std::string why = TechVerbs::WhyNot(tribe, "designate", tree->first); !why.empty()) return { false, "the clan " + why };
		std::string why;
		const std::string node = TreeAt(tribe, at, why);
		if (node.empty()) return { false, why };
		const ColonyDesignations::Reply r = tribe.m_Designations.Designate(tribe, node, priority);
		if (!r.Ok) return { false, r.Text };
		return { true, node + " is marked to fell (priority " + std::to_string(priority) + ")" };
	}

	int Felling::Supply(Tribe& tribe)
	{
		const ForestryRules& rules = tribe.Config.Econ.Forestry;
		if (rules.Reach <= 0.0f || rules.Want <= 0 || !tribe.m_Scenery || !tribe.m_Gameplay || !tribe.m_Entities || !tribe.m_Items) return 0;
		if (tribe.m_Time < tribe.m_FellNext) return 0;
		tribe.m_FellNext = tribe.m_Time + static_cast<double>(rules.Every);
		// a tool for felling, in the store or in a bag (no axe: the trees could not be felled; nothing is made)
		const auto tree = tribe.m_Defs.find("tree");
		const std::string tool = tree != tribe.m_Defs.end() ? tree->second.RequiresTag : std::string("Item.Tool.Axe");
		if (!tool.empty())
		{
			int have = tribe.m_Store.CountTagged(*tribe.m_Items, tool);
			for (const TribeMember& m : tribe.m_Members) if (!m.Dead && m.Body) have += m.Body->Bag().CountTagged(*tribe.m_Items, tool);
			if (have == 0) return 0;
		}
		// the standing trees the clan knows by its camp
		const glm::vec2 camp = tribe.Config.Economy.Camp;
		int known = 0;
		for (const auto& [name, e] : tribe.m_Clan.All())
		{
			const auto def = tribe.m_Defs.find(e.Kind);
			if (def == tribe.m_Defs.end() || !Chopped(def->second) || glm::distance(e.Pos, camp) > rules.Reach) continue;
			const AbilitySystemComponent* a = tribe.m_Gameplay->Find(name);
			if (a && ResourceSystem::Amount(*a) > 0) ++known;
		}
		const int want = std::min(rules.Want - known, rules.Batch);
		if (want <= 0) return 0;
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
		for (const auto& [d, s] : near)
		{
			if (made >= want) break;
			const std::string name = NodeFor(tribe, *s);
			const AbilitySystemComponent* a = FarmZones::Convert(tribe, *s, name, "forestry", false);
			if (!a) continue;
			tribe.m_Clan.Observe({ name, ColonyDesignations::KindOf(tribe, name), { s->Position.x, s->Position.z }, ResourceSystem::Amount(*a), tribe.m_Time, false });
			Logged(tribe, "the clan has too few trees by its camp: " + s->Name + " of the world is now " + name);
			++made;
		}
		return made;
	}
}
