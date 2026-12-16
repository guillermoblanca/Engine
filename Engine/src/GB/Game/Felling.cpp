// Any tree of the world is wood and gives what its species gives: made nodes when it is wanted (see Felling.h).
#include "GB/Game/Felling.h"
#include "GB/Game/FarmZones.h"
#include "GB/Game/Scenery.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/ColonyDesignations.h"
#include "GB/Game/ClanJournal.h"
#include "GB/Game/Production.h"
#include "GB/Game/WorkReach.h"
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
	void Felling::Logged(TribeContext& ctx, const std::string& text)
	{
		char t[48];
		std::snprintf(t, sizeof t, "%6.1f ", ctx.Time);
		ctx.Journal.Lines().push_back(std::string(t) + text);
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

		// The world's trees in a box and, when the host has it, its undergrowth (fallen trunks, shrubs) after them.
		void TreesAround(const SceneryHost& host, const glm::vec2& lo, const glm::vec2& hi, std::vector<SceneryProp>& out)
		{
			host.Around(lo, hi, out);
			if (!host.Loose) return;
			std::vector<SceneryProp> loose;
			host.Loose(lo, hi, loose);
			for (SceneryProp& s : loose) out.push_back(std::move(s));
		}

		// The yield's node type of a tree of the world (nullptr = none in the content).
		const ResourceNodeDef* YieldDef(const TribeContext& ctx, const SceneryProp& prop)
		{
			if (prop.Kind != PropKind::Tree || prop.Species.empty()) return nullptr;
			const auto def = ctx.Defs.find(TreeYieldOf(prop.Species));
			return def != ctx.Defs.end() ? &def->second : nullptr;
		}
	}

	std::string Felling::NodeFor(const TribeContext& ctx, const SceneryProp& prop)
	{
		if (prop.Kind != PropKind::Tree) return {};
		const ResourceNodeDef* def = FarmZones::SceneryDef(ctx, prop);
		return def ? FarmZones::SceneryNode(*def, prop.Index) : std::string();
	}

	std::string Felling::YieldFor(const TribeContext& ctx, const SceneryProp& prop)
	{
		const ResourceNodeDef* def = YieldDef(ctx, prop);
		return def ? "scenery " + Spaced(def->Id) + " " + std::to_string(prop.Index) : std::string();   // (BuildNodeAt's name)
	}

	std::string Felling::YieldItem(const TribeContext& ctx, const SceneryProp& prop)
	{
		const ResourceNodeDef* def = YieldDef(ctx, prop);
		return def ? def->Item : std::string();
	}

	bool Felling::Make(TribeContext& ctx, const SceneryProp& prop, const std::string& why)
	{
		const std::string node = NodeFor(ctx, prop);
		if (node.empty()) return false;
		const AbilitySystemComponent* tree = FarmZones::Convert(ctx, prop, node, "felling", false);
		if (!tree) return false;
		const glm::vec2 at(prop.Position.x, prop.Position.z);
		ctx.ClanMemory.Observe({ node, ColonyDesignations::KindOf(ctx, node), at, ResourceSystem::Amount(*tree), ctx.Time, false });
		std::string made = node;
		// what it gives besides its wood: a node of its own at the tree's foot (drawn on the trunk or round it), gathered without felling it
		if (const ResourceNodeDef* def = YieldDef(ctx, prop))
		{
			ResourceSpot spot;
			spot.Node = def->Id;
			spot.Position = prop.Position;
			spot.Yaw = prop.Yaw;
			spot.Scale = 1.0f;
			const Entity* e = ctx.World.Entities->Find(BuildNodeAt(*ctx.World.Entities, spot, *def, prop.Index, "scenery "));
			if (e && e->Gameplay && !ctx.World.Gameplay->Find(e->Name))
			{
				AbilitySystemComponent* a = ctx.World.Gameplay->Create(e->Name);
				a->FromComponent(*e->Gameplay);
				ctx.ClanMemory.Observe({ e->Name, def->Id, at, ResourceSystem::Amount(*a), ctx.Time, false });
				made += " and " + e->Name;
			}
		}
		Logged(ctx, why + ": " + prop.Name + " of the world is now " + made);
		return true;
	}

	std::string Felling::TreeAt(TribeContext& ctx, const glm::vec2& at, bool yield, std::string& why)
	{
		// a node that is a tree already (one the clan chops; T419: a stump too, dug out with the axe)
		std::string node;
		float best = kPick;
		glm::vec2 foot(0.0f);
		if (ctx.World.Gameplay)
			for (const GameplayWorld::Tagged& t : ctx.World.Gameplay->WithTag("Resource.Node"))
			{
				const auto def = ctx.Defs.find(ColonyDesignations::KindOf(ctx, *t.Name));
				glm::vec2 p;
				if (def == ctx.Defs.end() || !Chopped(def->second) || !FootOf(ctx.World.Entities, *t.Name, p)) continue;
				const float d = glm::distance(p, at);
				if (d < best || (d == best && !node.empty() && *t.Name < node)) { best = d; node = *t.Name; foot = p; }
			}
		// a tree of the world nearer still: made its nodes now
		std::vector<SceneryProp> found;
		const SceneryProp* prop = nullptr;
		if (ctx.ColonyDo->Scenery())
		{
			TreesAround(ctx.ColonyDo->Scenery(), at - glm::vec2(kPick), at + glm::vec2(kPick), found);
			for (const SceneryProp& s : found)
			{
				if (s.Kind != PropKind::Tree || NodeFor(ctx, s).empty()) continue;
				const float d = glm::distance(glm::vec2(s.Position.x, s.Position.z), at);
				if (d < best) { best = d; prop = &s; }
			}
		}
		if (prop)
		{
			if (yield && YieldFor(ctx, *prop).empty()) { why = prop->Name + " gives nothing besides its wood"; return {}; }
			if (!Make(ctx, *prop, "the player marks it")) { why = "cannot make " + prop->Name + " a node"; return {}; }
			return yield ? YieldFor(ctx, *prop) : NodeFor(ctx, *prop);
		}
		if (node.empty()) { why = "there is no tree within " + std::to_string(static_cast<int>(kPick)) + " m of that point"; return {}; }
		if (!yield) return node;
		// the yield of a tree that is a node already: the node of a yield at its foot
		std::set<std::string> yields;
		for (const auto& [id, s] : ShippedTreeLibrary()->Species) if (!s.Yield.empty()) yields.insert(s.Yield);
		for (const GameplayWorld::Tagged& t : ctx.World.Gameplay->WithTag("Resource.Node"))
		{
			glm::vec2 p;
			if (yields.count(ColonyDesignations::KindOf(ctx, *t.Name)) && FootOf(ctx.World.Entities, *t.Name, p) && glm::distance(p, foot) <= kBeside) return *t.Name;
		}
		why = node + " gives nothing besides its wood";
		return {};
	}

	Felling::Reply Felling::Mark(TribeContext& ctx, const glm::vec2& at, int priority, bool yield)
	{
		if (priority < 1 || priority > 10) return { false, "the priority goes from 1 (first) to 10 (last)" };
		// UNI-2: within the work reach (GB/Game/WorkReach.h), asked before a tree of the world is made a node
		if (ctx.Reach)
			if (const std::string why = WorkReach::Why(ctx.Reach->Now(ctx), at); !why.empty()) return { false, "cannot fell there: " + why };
		// (asked before a tree of the world is made a node: a clan that cannot fell leaves it as it is)
		if (!yield)
			if (const auto tree = ctx.Defs.find("tree"); tree != ctx.Defs.end())
				if (const std::string why = ctx.ColonyDo->TechWhyNot("designate", tree->first); !why.empty()) return { false, "the clan " + why };
		std::string why;
		const std::string node = TreeAt(ctx, at, yield, why);
		if (node.empty()) return { false, why };
		const ColonyDesignations::Reply r = ctx.Colony.Designations.Designate(ctx, node, priority);
		if (!r.Ok) return { false, r.Text };
		return { true, node + (yield ? " is marked to gather" : " is marked to fell") + " (priority " + std::to_string(priority) + ")" };
	}

	int Felling::Supply(TribeContext& ctx, double& next)
	{
		const ForestryRules& rules = ctx.Config.Econ.Forestry;
		if (rules.Reach <= 0.0f || !ctx.ColonyDo->Scenery() || !ctx.World.Gameplay || !ctx.World.Entities || !ctx.World.Items) return 0;
		if (ctx.Time < next) return 0;
		next = ctx.Time + static_cast<double>(rules.Every);
		const glm::vec2 camp = ctx.Config.Economy.Camp;
		// UNI-2: what it makes nodes of stays within its work reach (GB/Game/WorkReach.h): it fells only there
		float reach = rules.Reach;
		if (ctx.Reach) if (const WorkReach::Area& r = ctx.Reach->Now(ctx); r.On) reach = std::min(reach, r.Radius);

		// what the clan knows standing by its camp: trees it chops (how far each is), and the items its nodes give
		std::vector<float> known;
		std::set<std::string> nearItems;
		for (const auto& [name, e] : ctx.ClanMemory.All())
		{
			const auto def = ctx.Defs.find(e.Kind);
			if (def == ctx.Defs.end() || glm::distance(e.Pos, camp) > reach) continue;
			const AbilitySystemComponent* a = ctx.World.Gameplay->Find(name);
			if (!a || ResourceSystem::Amount(*a) <= 0) continue;
			if (Chopped(def->second) && !def->second.OnEmptyRemove) known.push_back(glm::distance(e.Pos, camp));   // (T419: a stump is no tree standing)
			nearItems.insert(def->second.Item);
		}
		// wood: an axe, and fewer trees known than it wants
		const auto tree = ctx.Defs.find("tree");
		const std::string tool = tree != ctx.Defs.end() ? tree->second.RequiresTag : std::string("Item.Tool.Axe");
		int axes = tool.empty() ? 1 : ctx.Store.CountTagged(*ctx.World.Items, tool);
		for (const TribeMember& m : ctx.Members) if (!tool.empty() && !m.Dead && m.Body) axes += m.Body->Bag().CountTagged(*ctx.World.Items, tool);
		const int trees = static_cast<int>(known.size());
		const int forWood = axes > 0 ? std::max(0, rules.Want - trees) : 0;
		// T410: a tree of the world is wood as a node is: one nearer the camp than the `want`-th tree the clan knows is made a node too, so the
		// clan fells the trees nearest its camp whichever they are (the world's own or the planned nodes), `batch` at a time
		float nearer = 0.0f;
		if (axes > 0 && rules.Want > 0 && trees >= rules.Want)
		{
			std::nth_element(known.begin(), known.begin() + (rules.Want - 1), known.end());
			nearer = known[static_cast<size_t>(rules.Want - 1)];
		}
		// what a tree gives: an item its plan lacks, or food when it is short of it, that no node it knows by the camp gives
		std::set<std::string> wanted;
		for (const auto& [item, units] : ctx.ColonyDo->Plan().Raw) if (units > 0 && !nearItems.count(item)) wanted.insert(item);
		const bool hungry = rules.FoodDays > 0.0f && ctx.Do.FoodDays() < rules.FoodDays;
		if (forWood == 0 && nearer <= 0.0f && wanted.empty() && !hungry) return 0;

		// the world's trees nearest the camp (not on the land another clan holds)
		std::vector<SceneryProp> found;
		TreesAround(ctx.ColonyDo->Scenery(), camp - glm::vec2(reach), camp + glm::vec2(reach), found);
		std::vector<std::pair<float, const SceneryProp*>> near;
		for (const SceneryProp& s : found)
		{
			if (s.Kind != PropKind::Tree) continue;
			const glm::vec2 at(s.Position.x, s.Position.z);
			const float d = glm::distance(at, camp);
			if (d > reach || NodeFor(ctx, s).empty() || !ctx.ColonyDo->TransplantHeld(std::string(), at).empty()) continue;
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
			std::string item = YieldItem(ctx, *s);
			if (item.empty() && !s->Node.empty())   // (the undergrowth: what its own node gives, a shrub's branches)
				if (const ResourceNodeDef* def = FarmZones::SceneryDef(ctx, *s); def && !Chopped(*def)) item = def->Item;
			if (item.empty() || served.count(item) || nearItems.count(item)) continue;
			const bool lacks = wanted.count(item) != 0, food = hungry && ctx.Do.IsFood(item);
			if (!lacks && !food) continue;
			if (!Make(ctx, *s, lacks ? "the clan's plan lacks " + item : "the clan is short of food")) continue;
			served.insert(item);
			used.insert(s);
			++made;
		}
		int wood = 0;
		for (const auto& [d, s] : near)
		{
			const bool few = wood < forWood, closer = d < nearer;
			if (made >= rules.Batch || (!few && !closer)) break;
			const ResourceNodeDef* def = FarmZones::SceneryDef(ctx, *s);
			if (used.count(s) || !def || !Chopped(*def) || !Make(ctx, *s, few ? "the clan has too few trees by its camp" : "it stands nearer the camp than the trees the clan knows")) continue;
			++wood;
			++made;
		}
		return made;
	}

	// ------------------------------------------------------------------ the Tribe& forms, for the hosts that hold a tribe (on tribe.Context())
	std::string Felling::NodeFor(const Tribe& tribe, const SceneryProp& prop) { return NodeFor(tribe.Context(), prop); }
	std::string Felling::YieldFor(const Tribe& tribe, const SceneryProp& prop) { return YieldFor(tribe.Context(), prop); }
	Felling::Reply Felling::Mark(Tribe& tribe, const glm::vec2& at, int priority, bool yield) { TribeContext ctx = tribe.Context(); return Mark(ctx, at, priority, yield); }
	int Felling::Supply(Tribe& tribe) { return tribe.SupplyTrees(); }
}
