// Any rock of the world is stone: made a node when it is wanted (see Quarrying.h).
#include "GB/Game/Quarrying.h"
#include "GB/Game/ClanJournal.h"
#include "GB/Game/ClanLogistics.h"
#include "GB/Game/ColonyDesignations.h"
#include "GB/Game/FarmZones.h"
#include "GB/Game/Production.h"
#include "GB/Game/Scenery.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/WorkReach.h"
#include "GB/Gameplay/Resources.h"
#include "GB/Gameplay/WorldResources.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <vector>

namespace GB
{
	namespace
	{
		void Logged(TribeContext& ctx, const std::string& text)
		{
			char t[48];
			std::snprintf(t, sizeof t, "%6.1f ", ctx.Time);
			ctx.Journal.Lines().push_back(std::string(t) + text);
		}

		bool FootOf(const EntityWorld* world, const std::string& node, glm::vec2& at)
		{
			if (!world) return false;
			const EntityId id = world->FindByName(node);
			if (id == NullEntity) return false;
			const glm::vec4 p = world->WorldMatrix(id)[3];
			at = { p.x, p.z };
			return true;
		}

		// A node drawn as a rock of the world: a candidate for a rock of the scenery (the piles are drawn with smaller rocks on top: not one rock)
		bool RockNode(const ResourceNodeDef& def) { return def.Spawn.Prop == "rock" && def.Spawn.Stack == 0 && !def.Item.empty(); }

		// What working it asks: a tool tag ("" = by hand)
		bool CanWork(const TribeContext& ctx, const ResourceNodeDef& def)
		{
			if (def.RequiresTag.empty()) return true;
			if (!ctx.World.Items) return false;
			if (ctx.Store.CountTagged(*ctx.World.Items, def.RequiresTag) > 0) return true;
			for (const TribeMember& m : ctx.Members)
				if (!m.Dead && m.Body && m.Body->Bag().CountTagged(*ctx.World.Items, def.RequiresTag) > 0) return true;
			return false;
		}
	}

	float Quarrying::SizeOf(const SceneryProp& prop)
	{
		return prop.Radius > 0.0f ? prop.Radius / kWallShare : std::max(prop.Scale, 0.0f);
	}

	const ResourceNodeDef* Quarrying::RockDef(const std::map<std::string, ResourceNodeDef>& defs, const SceneryProp& prop)
	{
		if (prop.Kind != PropKind::Rock) return nullptr;
		const float size = SizeOf(prop);
		auto range = [](const ResourceNodeDef& def, float& lo, float& hi) { lo = std::min(def.Spawn.ScaleMin, def.Spawn.ScaleMax); hi = std::max(def.Spawn.ScaleMin, def.Spawn.ScaleMax); };
		// a rock of a kind of stone: the node of that stone whose sizes hold it (a pebble of granite is still loose stones, picked up by hand)
		if (!prop.Stone.empty())
			for (const auto& [id, def] : defs)
			{
				if (!RockNode(def) || def.Spawn.Stone != prop.Stone) continue;
				float lo, hi;
				range(def, lo, hi);
				if (size >= lo - 1e-4f && size <= hi + 1e-4f) return &def;
			}
		const ResourceNodeDef* best = nullptr;
		float gap = 1e30f;
		for (const auto& [id, def] : defs)   // (id order: the same answer every time)
		{
			if (!RockNode(def) || !def.Spawn.Stone.empty()) continue;
			float lo, hi;
			range(def, lo, hi);
			const float g = size < lo ? lo - size : size > hi ? size - hi : 0.0f;
			if (g < gap - 1e-6f) { gap = g; best = &def; }
		}
		if (best) return best;
		const auto rock = defs.find("rock");
		return rock != defs.end() ? &rock->second : nullptr;
	}

	std::string Quarrying::NodeFor(const TribeContext& ctx, const SceneryProp& prop)
	{
		if (prop.Kind != PropKind::Rock) return {};
		const ResourceNodeDef* def = FarmZones::SceneryDef(ctx, prop);
		return def ? FarmZones::SceneryNode(*def, prop.Index) : std::string();
	}

	bool Quarrying::Make(TribeContext& ctx, const SceneryProp& prop, const std::string& why)
	{
		const std::string node = NodeFor(ctx, prop);
		if (node.empty()) return false;
		const AbilitySystemComponent* rock = FarmZones::Convert(ctx, prop, node, "quarry", false);
		if (!rock) return false;
		ctx.ClanMemory.Observe({ node, ColonyDesignations::KindOf(ctx, node), glm::vec2(prop.Position.x, prop.Position.z), ResourceSystem::Amount(*rock), ctx.Time, false });
		Logged(ctx, why + ": " + prop.Name + " of the world is now " + node);
		return true;
	}

	std::string Quarrying::RockAt(TribeContext& ctx, const glm::vec2& at, std::string& why)
	{
		// a node that is a rock already (one of the scene drawn as a rock: planned or made of the scenery)
		std::string node;
		float best = kPick;
		if (ctx.World.Gameplay)
			for (const GameplayWorld::Tagged& t : ctx.World.Gameplay->WithTag("Resource.Node"))
			{
				const auto def = ctx.Defs.find(ColonyDesignations::KindOf(ctx, *t.Name));
				glm::vec2 p;
				if (def == ctx.Defs.end() || def->second.Spawn.Prop != "rock" || !FootOf(ctx.World.Entities, *t.Name, p)) continue;
				const float d = glm::distance(p, at);
				if (d < best || (d == best && !node.empty() && *t.Name < node)) { best = d; node = *t.Name; }
			}
		// a rock of the world nearer still: made its node now
		if (ctx.ColonyDo->Scenery())
		{
			std::vector<SceneryProp> found;
			ctx.ColonyDo->Scenery().Around(at - glm::vec2(kPick), at + glm::vec2(kPick), found);
			const SceneryProp* prop = nullptr;
			for (const SceneryProp& s : found)
			{
				if (s.Kind != PropKind::Rock || NodeFor(ctx, s).empty()) continue;
				const float d = glm::distance(glm::vec2(s.Position.x, s.Position.z), at);
				if (d < best) { best = d; prop = &s; }
			}
			if (prop)
			{
				if (!Make(ctx, *prop, "the player marks it")) { why = "cannot make " + prop->Name + " a node"; return {}; }
				return NodeFor(ctx, *prop);
			}
		}
		if (node.empty()) why = "there is no rock within " + std::to_string(static_cast<int>(kPick)) + " m of that point";
		return node;
	}

	Quarrying::Reply Quarrying::Mark(TribeContext& ctx, const glm::vec2& at, int priority)
	{
		if (priority < 1 || priority > 10) return { false, "the priority goes from 1 (first) to 10 (last)" };
		if (ctx.Reach)   // (UNI-2: within the work reach, asked before a rock of the world is made a node)
			if (const std::string why = WorkReach::Why(ctx.Reach->Now(ctx), at); !why.empty()) return { false, "cannot quarry there: " + why };
		if (const auto rock = ctx.Defs.find("rock"); rock != ctx.Defs.end())
			if (const std::string why = ctx.ColonyDo->TechWhyNot("designate", rock->first); !why.empty()) return { false, "the clan " + why };
		std::string why;
		const std::string node = RockAt(ctx, at, why);
		if (node.empty()) return { false, why };
		const ColonyDesignations::Reply r = ctx.Colony.Designations.Designate(ctx, node, priority);
		if (!r.Ok) return { false, r.Text };
		return { true, node + " is marked to quarry (priority " + std::to_string(priority) + ")" };
	}

	int Quarrying::Supply(TribeContext& ctx, double& next)
	{
		const QuarryRules& rules = ctx.Config.Econ.Quarry;
		if (rules.Reach <= 0.0f || !ctx.ColonyDo->Scenery() || !ctx.World.Gameplay || !ctx.World.Entities || !ctx.World.Items) return 0;
		if (ctx.Time < next) return 0;
		next = ctx.Time + static_cast<double>(rules.Every);
		const glm::vec2 camp = ctx.Config.Economy.Camp;
		float reach = rules.Reach;
		if (ctx.Reach) if (const WorkReach::Area& r = ctx.Reach->Now(ctx); r.On) reach = std::min(reach, r.Radius);

		// the items the rocks give ("stone"), and how many nodes of them with something left the clan knows by its camp
		std::set<std::string> rockItems;
		for (const auto& [id, def] : ctx.Defs) if (RockNode(def)) rockItems.insert(def.Item);
		if (rockItems.empty()) return 0;
		int known = 0;
		for (const auto& [name, e] : ctx.ClanMemory.All())
		{
			const auto def = ctx.Defs.find(e.Kind);
			if (def == ctx.Defs.end() || !rockItems.count(def->second.Item) || glm::distance(e.Pos, camp) > reach) continue;
			const AbilitySystemComponent* a = ctx.World.Gameplay->Find(name);
			if (a && ResourceSystem::Amount(*a) > 0) ++known;
		}
		bool planned = false;
		for (const auto& [item, units] : ctx.ColonyDo->Plan().Raw) planned = planned || (units > 0 && rockItems.count(item));
		const int want = std::max(0, rules.Want - known) + (planned && known < rules.Want + rules.Batch ? 1 : 0);
		if (want <= 0) return 0;

		// the world's rocks nearest the camp that the clan can work (not on the land another clan holds)
		std::vector<SceneryProp> found;
		ctx.ColonyDo->Scenery().Around(camp - glm::vec2(reach), camp + glm::vec2(reach), found);
		std::vector<std::pair<float, const SceneryProp*>> near;
		for (const SceneryProp& s : found)
		{
			if (s.Kind != PropKind::Rock) continue;
			const glm::vec2 at(s.Position.x, s.Position.z);
			const float d = glm::distance(at, camp);
			const ResourceNodeDef* def = FarmZones::SceneryDef(ctx, s);
			if (d > reach || !def || !CanWork(ctx, *def) || !ctx.ColonyDo->TransplantHeld(std::string(), at).empty()) continue;
			near.push_back({ d, &s });
		}
		std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first < b.first : a.second->Index < b.second->Index; });
		int made = 0;
		for (const auto& [d, s] : near)
		{
			if (made >= std::min(want, rules.Batch)) break;
			if (Make(ctx, *s, planned ? "the clan's plan needs stone" : "the clan knows too few stones by its camp")) ++made;
		}
		return made;
	}

	std::string Quarrying::NodeFor(const Tribe& tribe, const SceneryProp& prop) { return NodeFor(tribe.Context(), prop); }
	Quarrying::Reply Quarrying::Mark(Tribe& tribe, const glm::vec2& at, int priority) { TribeContext ctx = tribe.Context(); return Mark(ctx, at, priority); }
	int Quarrying::Supply(Tribe& tribe) { TribeContext ctx = tribe.Context(); return Supply(ctx, ctx.Logistics.QuarryNext()); }
}
