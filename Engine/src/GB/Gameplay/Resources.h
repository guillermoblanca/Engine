#pragma once
#include "GB/Scene/Entity.h"
#include "GB/Gameplay/GameplayWorld.h"
#include "GB/Gameplay/Items.h"
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace GB
{
	// Resource nodes in the world (H2): trees, rocks, berry bushes and grass tufts as entities with an ability system, like the garden's plots.
	// A node holds the attribute "Amount" and the tags "Resource.Node", "Resource.Node.<id>", "Resource.<Kind>" (the kind comes from the node's data: Wood,
	// Stone, Stone.Flint, Plant, Loose.Clay...) and, while empty, "State.Depleted". The abilities Chop (Resource.Wood), Mine (Resource.Stone and below),
	// Gather (Resource.Plant), PullFiber (fibre tufts) and Collect (Resource.Loose: clay, reeds) raise "Event.Resource.Gather" on the node, the first two
	// needing a tool the actor holds; the ResourceSystem takes the units out of the node and hands them to whoever carries them away (the actor's bag).

	// The tag that says what kind of node it is (E1): "Resource." + its kind ("Resource.Stone.Flint"); a definition without a kind (an older content
	// file) is worked out from its item: wood -> Resource.Wood, stone -> Resource.Stone, anything else -> Resource.Plant.
	std::string ResourceKindTag(const ResourceNodeDef& def);

	// Effects and abilities (Chop, Mine, Gather, PullFiber, Collect) and one regrowth effect per node kind of `nodes` that regrows.
	void RegisterResourceContent(GameplayLibrary& library, const std::map<std::string, ResourceNodeDef>& nodes);

	struct ResourceLayout
	{
		std::string Root;
		std::vector<std::string> Nodes;
	};

	// Puts a small patch of nodes in the scene under "Resources" (an older one is replaced): rows of trees, rocks, berry bushes and fibre
	// tufts around `origin`. Everything is made of the engine's primitives.
	ResourceLayout BuildResources(EntityWorld& world, const glm::vec3& origin, const std::map<std::string, ResourceNodeDef>& nodes,
		int trees = 3, int rocks = 2, int bushes = 2, int grass = 2);

	// The patch by data (E1): every node type whose definition has a patch (ResourceNodeDef::Patch) is put in, Count + PerWorker * workers of each, laid out as
	// its shape says (row, ring or cluster; types with "near" stand beside another type). The result is the same for the same data and workers.
	ResourceLayout BuildResourcePatch(EntityWorld& world, const glm::vec3& origin, const std::map<std::string, ResourceNodeDef>& nodes, int workers);
	// What BuildResourcePatch puts in for `workers`: node id and count, in id order.
	std::vector<std::pair<std::string, int>> PatchCounts(const std::map<std::string, ResourceNodeDef>& nodes, int workers);

	// How many nodes of each kind a patch needs for `workers` members of a tribe (the default patch of 3, 2, 2 and 2 feeds one or two). Rocks never
	// grow back, so they get a few more. The four legacy types only (their patch fields say the same: BuildResourcePatch).
	struct ResourceCounts { int Trees = 3, Rocks = 2, Bushes = 2, Grass = 2; };
	ResourceCounts ScaledResources(int workers);

	class ResourceSystem
	{
	public:
		// Called with the gatherer's name, the item and how many units came out of the node.
		using Yield = std::function<void(const std::string& actor, const std::string& item, int count)>;

		void Bind(GameplayWorld& gameplay, const std::map<std::string, ResourceNodeDef>& nodes, Yield onYield);
		// Regrows the nodes: each holds a timer (the attribute "Regrow", saved with it) that runs at `rate` times real time (0 in deep winter).
		void Update(GameplayWorld& gameplay, float dt, float rate = 1.0f) const;
		// Marks nodes as depleted or not and shows each as its state says (what is gathered from it disappears). Only writes changes.
		void SyncVisuals(GameplayWorld& gameplay, EntityWorld& entities) const;
		// Gives an ability system the item tags ("Item.Tool.Axe", "Item.Resource.Wood") of what an inventory holds, and takes away those that left it.
		static void SyncTools(AbilitySystemComponent& who, const Inventory& bag, const ItemLibrary& items);
		// SyncTools also keeps, per tool family, the attributes "Power:Item.Tool.Axe" and "Speed:Item.Tool.Axe" of the best tool carried (E2): a
		// node gives its PerGather plus the power of the tool its RequiresTag asks for, and the ability swings that much faster.
		static std::string PowerAttribute(const std::string& toolTag);
		static std::string SpeedAttribute(const std::string& toolTag);
		static int Amount(const AbilitySystemComponent& node);
		// P-F12: whether the roll number `roll` of the node named `node` gives its extra, with that chance (1 = always, 0 = never). Deterministic:
		// the same node and roll give the same answer in every run (a hash, no generator, no clock).
		static bool ExtraFalls(std::string_view node, uint64_t roll, float chance);
		// A gather's roll for the extra of `node`: with a chance under 1 it counts the node's rolls in its attribute "ExtraRolls" (made on its first
		// roll; saved with the node's attributes), so a loaded game goes on with the same rolls. A chance of 1 rolls nothing and keeps no count.
		static bool ExtraRoll(AbilitySystemComponent& node, const ResourceNodeDef& def);
		// T343: Update binds the nodes made since Bind (or since it last looked: the scene's systems changed), as Bind did the others.
		void BindNew(GameplayWorld& gameplay) const;

		// ---- T419 (ARRANQUE_NOMADA §D3.6): what a node turns into
		// The growth timer of a planted node (seconds of growth, at the season's rate) and the tree of the world that will draw it when it is a
		// tree (its variant; a seedling has no tree to read it from). Saved with the node's attributes.
		static constexpr const char* kGrowAttribute = "Grow";
		static constexpr const char* kVariantAttribute = "TreeVariant";
		// Makes a node made now grow (its definition's growsInto): gives its entity, before its ability system is made from it, the timer at 0
		// and the variant (-1: none known). A node without the timer grows only when its data says it grows wild (T425: WildGrowth).
		static void Plant(Entity& node, int variant);
		// The species a variant of the world's trees draws ("oak"; "" = unknown): a grown tree becomes the node of that species (TreeNodeOf)
		// instead of the plain node its data names. Unset: the node the data names.
		void SetTreeSpecies(std::function<std::string(int variant)> species) { m_Species = std::move(species); }
		// The nodes' changes, after Update: a planted node whose timer reached its growsInto seconds becomes that node (a seedling a young tree,
		// a young tree a tree), its timer running at `rate` (the season's: nothing grows in winter); an empty node with onEmpty becomes its node
		// (a felled tree its stump, drawn where it stood) or goes ("remove": a stump dug out). The new node keeps the old one's place, turn and
		// tree, and its name's prefix and number ("scenery oak tree 12" -> "scenery stump 12"). Returns how many nodes changed. Deterministic
		// (the scene's order of the nodes); nothing changes while no node has a growsInto or an onEmpty.
		int Turn(GameplayWorld& gameplay, EntityWorld& entities, float dt, float rate = 1.0f) const;
		// The name a node of type `to` takes in place of the node `name` of type `from` (its prefix and number kept); "" when the name is not
		// one of `from`.
		static std::string TurnedName(const std::string& name, const std::string& from, const std::string& to);
		// T425: where the growth of a wild node of type `def` (growsInto with "wild") starts: GrowSeconds x a point of [WildFrom, WildTo] that a
		// hash of its name picks (the same in every run and after a load).
		static float WildStart(std::string_view name, const ResourceNodeDef& def);
		// The prefix of the wild nodes of the map (BuildWorldResources: "wild young tree 12"); only they grow wild (a node made later of the
		// scenery, as a shrub a clan wants, does not: it has no start in the world's clock).
		static constexpr const char* kWildPrefix = "wild ";
		// T425: the wild nodes carry no timer (a valley has thousands: written on each, all of them would go into every save). A wild node has
		// grown WildStart + WildGrowth(), and Turn makes it its growsInto when that reaches its seconds. WildGrowth is the growth of the world's
		// clock (the host sets it every tick: SeasonClock::GrowthUntil of the game's seconds, so a loaded game has it again) plus what
		// `resources grow` gave at once (AddWildGrowth: not saved, a tool of the editor).
		void SetWildGrowth(double clockGrowth) { m_WildClock = clockGrowth; }
		void AddWildGrowth(double growth) { m_WildExtra += growth; }
		double WildGrowth() const { return m_WildClock + m_WildExtra; }
		// T425: Turn hands the growth out in steps of at least this many seconds of growth (a frame's is kept till then: not saved, at most this).
		static constexpr float kGrowStep = 2.0f;
		// The last changes Turn made, oldest first ("scenery birch tree 408 -> scenery stump 408"; "scenery stump 408 goes"), at most kTurnedKept
		// (not saved: for the editor's `resources turned` and the tests; T425: it shows the last kTurnedShown, and finds a word in all of them).
		// Within one Turn the nodes of the world's baseline (the wild nodes: their root is tagged "world") are noted first, the rest after: a
		// season of growth turns thousands of wild young trees at once, and the few planted ones stay among the last lines.
		static constexpr size_t kTurnedKept = 8192;
		static constexpr size_t kTurnedShown = 32;
		const std::vector<std::string>& Turned() const { return m_Turned; }
	private:
		void Attach(AbilitySystemComponent* node) const;   // its listener of Event.Resource.Gather (the yield)
		// T400: the definition of a node, by its kind tag "Resource.Node.<id>" (the first of m_Defs, in id order, that it holds); null for none.
		const ResourceNodeDef* DefOf(const AbilitySystemComponent& node) const;
		// T400: what is kept of each node of m_Nodes.Of(gameplay), entry by entry, made again only when that list is: its definition (a valley of
		// ~27 000 nodes asked each node ~35 kind tags every tick for it; a node's kind tag is given when it is made and never changes) and whether
		// it holds State.Depleted (read off its tags then; only SyncVisuals gives or takes that tag, and it keeps this up to date as it does).
		struct NodeInfo { const ResourceNodeDef* Def = nullptr; bool Depleted = false; bool Wild = false; double WildStart = 0.0; };   // (T425: Wild, WildStart)
		std::vector<NodeInfo>& NodeInfos(const GameplayWorld& gameplay) const;

		struct BoundNode { std::string Name; const ResourceNodeDef* Def = nullptr; };
		std::map<std::string, ResourceNodeDef> m_Defs;
		mutable TaggedSystems m_Nodes{ { "Resource.Node" } };   // (walked every tick: kept until the scene's systems change)
		Yield m_Yield;
		std::function<std::string(int)> m_Species;   // T419: SetTreeSpecies
		mutable std::vector<std::string> m_Turned;   // T419: Turned
		mutable float m_GrowCarry = 0.0f;            // T425: the growth Turn has not handed out yet (below kGrowStep)
		double m_WildClock = 0.0, m_WildExtra = 0.0;   // T425: WildGrowth
		mutable std::map<const AbilitySystemComponent*, BoundNode> m_Bound;   // T343: the nodes with the listener (their name: a new one may take a freed address; T400: and definition)
		mutable uint64_t m_BoundRevision = 0;
		mutable std::vector<NodeInfo> m_NodeInfos;   // T400: NodeInfos, for the list of m_NodeInfosWorld at m_NodeInfosRevision
		mutable const GameplayWorld* m_NodeInfosWorld = nullptr;
		mutable uint64_t m_NodeInfosRevision = 0;
	};
}
