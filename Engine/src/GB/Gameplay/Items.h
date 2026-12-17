#pragma once
#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace GB
{
	// Items, inventories, resource nodes and recipes: the data and rules of "things to pick up, carry, store, use and make". Pure logic with
	// no scene or renderer, deterministic (ordered containers, no randomness), so a test can run a whole gather-and-craft loop twice.

	// What an item is. Items are data: a library maps an id ("wood", "stone_axe") to its definition.
	struct ItemDef
	{
		std::string Id;
		std::string Name;
		std::string Category;               // "resource", "tool", "food", ...
		float Weight = 1.0f;                // per unit
		int MaxStack = 1;                   // units per slot (1 = does not stack)
		std::vector<std::string> Tags;      // "Item.Tool.Axe": what a requirement can ask for
		std::string Ability;                // ability the item enables or triggers ("" = none)
		std::string Socket;                 // hand/hip socket it is shown in when carried ("" = not shown)
		// Tools (E2): a variant ("Item.Tool.Axe.Flint") is still an axe through the tag hierarchy; these say how much better it is.
		int Power = 0;                      // extra units a node gives per swing, on top of its own PerGather
		float Speed = 1.0f;                 // multiplier of the swing's playback rate (1.25 = a quarter faster)
		// Containers (E2): carried in the bag, they make it bigger. Only the best one counts (Inventory::SyncCapacity).
		int BagSlots = 0;                   // extra slots while carried
		float BagWeight = 0.0f;             // extra weight limit while carried (only for a bag that has a limit)
		// Fuel (E1): units of heat a campfire gets when this item is put in (Stoke). 0 = the campfire's own default (InteractiveSystem::Config::FuelPerWood).
		// Only items tagged "Item.Resource.Wood" (or below) can be put in: wood gives 2, a branch 1, so it takes more branches for the same heat.
		int Fuel = 0;
		// Spoilage (E6, H18): seconds of simulation the item keeps before it goes off (0 = it keeps for ever) and what it turns into then ("" = nothing:
		// it is gone). A stack ages as a whole (ItemSlot::Age, see GB/Gameplay/Spoilage.h); preserved food (dried berries) is a different item with a
		// longer life, made by a recipe at a station (the drying rack).
		float ShelfLife = 0.0f;
		std::string SpoilsTo;
		bool Perishable() const { return ShelfLife > 0.0f; }
	};

	// The tool family of a tool tag: the first three segments, "Item.Tool.Axe.Flint" -> "Item.Tool.Axe" (anything else is returned as is).
	// Power and speed of the best tool of a family are the attributes "Power:<family>" and "Speed:<family>" of whoever carries it.
	std::string ToolFamily(const std::string& tag);

	class ItemLibrary
	{
	public:
		void Add(const ItemDef& def) { m_Items[def.Id] = def; m_ToolTags.reset(); }
		const ItemDef* Find(const std::string& id) const;
		std::vector<std::string> Ids() const;
		// H16: every tag under "Item.Tool." the items carry, once each, in item id order then tag order (ResourceSystem::SyncTools runs every frame for
		// every member and used to walk every item for them).
		const std::vector<std::string>& ToolTags() const;
	private:
		std::map<std::string, ItemDef> m_Items;
		mutable std::shared_ptr<const std::vector<std::string>> m_ToolTags;   // ToolTags, made on first use after a change
	};

	struct ItemSlot
	{
		std::string Id;
		int Count = 0;
		// E6: seconds the stack has been ageing (its units' mean age: a fresh unit put on an older stack brings it down, an older one up, as a
		// weighted average). Only perishable items age (AgeInventory); for the rest it stays 0, so nothing changes for them.
		float Age = 0.0f;
	};

	// A container (backpack, crate, store): a fixed number of slots and an optional weight limit (<= 0 = unlimited).
	class Inventory
	{
	public:
		Inventory() = default;
		Inventory(int slots, float maxWeight = 0.0f) : m_Slots(slots), m_MaxWeight(maxWeight) {}

		// Capacity = the bag's own plus the bonus of the best container it holds (SyncCapacity). Contents over the capacity (a container
		// that was dropped) stay where they are; nothing more goes in until there is room.
		int Slots() const { return m_Slots + m_BonusSlots; }
		float MaxWeight() const { return m_MaxWeight > 0.0f ? m_MaxWeight + m_BonusWeight : 0.0f; }
		int BaseSlots() const { return m_Slots; }
		float BaseMaxWeight() const { return m_MaxWeight; }
		int BonusSlots() const { return m_BonusSlots; }
		float BonusWeight() const { return m_BonusWeight; }
		void SetBonus(int slots, float weight) { m_BonusSlots = std::max(0, slots); m_BonusWeight = std::max(0.0f, weight); }
		// The best container held: the one tagged "Item.Container" (or below) with the most slots, then the most weight, then the lowest id. Null if none.
		const ItemDef* BestContainer(const ItemLibrary& lib) const;
		// Applies the bonus of BestContainer. Only one counts, so carrying two baskets does not stack. Call it whenever the contents change
		// and after a load: the bonus is derived from the contents, so a save does not store it.
		void SyncCapacity(const ItemLibrary& lib);
		// The strongest tool of a family held (most power, then speed, then lowest id): "Item.Tool.Axe" finds every kind of axe. Null if none.
		const ItemDef* BestTool(const ItemLibrary& lib, const std::string& tag) const;

		// Puts up to `count` units in, filling stacks first and then empty slots, within the weight limit. Returns how many fit.
		int Add(const ItemLibrary& lib, const std::string& id, int count);
		// The same with units of a known age (E6: what comes out of another bag keeps its age; the stack it joins takes the weighted mean).
		int Add(const ItemLibrary& lib, const std::string& id, int count, float age);
		// Takes up to `count` units out (from the last stacks first). Returns how many were taken.
		int Remove(const std::string& id, int count);
		// Takes up to `count` units out from the oldest stacks first (E6: food is eaten before it goes off). Returns how many were taken.
		int RemoveOldest(const std::string& id, int count);
		// The age of the oldest stack of `id` (0 when there is none or it does not age).
		float OldestAge(const std::string& id) const;
		int Count(const std::string& id) const;
		// Units of items carrying `tag` (or a descendant of it), e.g. "Item.Tool.Axe".
		int CountTagged(const ItemLibrary& lib, const std::string& tag) const;
		float Weight(const ItemLibrary& lib) const;
		// Moves up to `count` units into another container (each with the age of its stack); returns how many moved.
		int Transfer(const ItemLibrary& lib, Inventory& to, const std::string& id, int count);

		int UsedSlots() const { return static_cast<int>(m_Stacks.size()); }
		const std::vector<ItemSlot>& Stacks() const { return m_Stacks; }
		// Replaces the contents as they were saved (no checks against a library: a save is trusted to hold what it held).
		void SetStacks(std::vector<ItemSlot> stacks) { m_Stacks = std::move(stacks); }

		// Compact JSON, e.g. {"slots":8,"maxWeight":20,"items":[["wood",3],["berry",5,120.5]]} ("slots" and "maxWeight" are the bag's own; "bonusSlots" and
		// "bonusWeight" are written only when a container gives some, and an older text without them loads as before; a stack's third number is its age
		// (E6), written only when not 0, so a text without it is a fresh stack). Load returns false (and changes nothing) on malformed text.
		std::string ToJson() const;
		bool FromJson(const std::string& json);

	private:
		int m_Slots = 0;
		float m_MaxWeight = 0.0f;
		int m_BonusSlots = 0;
		float m_BonusWeight = 0.0f;
		std::vector<ItemSlot> m_Stacks;
	};

	// For the editor: "8 / 18 slots (12 + 6 from Wicker basket), 3.2 / 28 kg" and one line per tool family held, the best of each:
	// "Item.Tool.Axe: Flint axe (power +1, speed x1.15)".
	std::string CapacityText(const ItemLibrary& lib, const Inventory& bag);
	std::vector<std::string> ActiveTools(const ItemLibrary& lib, const Inventory& bag);

	// A gatherable thing in the world: a tree, a rock, a berry bush, a deposit. It holds a quantity, gives it out in pieces, and either
	// grows back (Regen units every RegenSeconds) or stays depleted.
	// Where and how many nodes of a type are put in a patch (E1). Count + PerWorker * workers nodes, so a tribe of any size gets a patch that feeds it.
	// Count 0 and PerWorker 0 = the type is not part of a patch (it can still be placed by hand).
	struct ResourcePatchDef
	{
		int Count = 0;                      // nodes for nobody (the base of the patch)
		int PerWorker = 0;                  // more nodes for each worker of the tribe
		float Spacing = 4.0f;               // metres between neighbours
		std::string Shape = "row";          // "row" (lines of eight), "ring" or "cluster" (a scatter around a centre)
		std::string Near;                   // another node type: each node of this one stands beside a node of that one (sibling nodes: a big tree's branches)
		int CountFor(int workers) const { return std::max(0, Count + PerWorker * std::max(1, workers)); }
	};

	// Where a type of node grows over a generated world (PlanWorldResources): on which biomes, how thick, how far apart, and whether it keeps to the
	// water or comes in groves and veins. PerHectare 0 or no biomes = the type is not spread over the world (it can still be in a patch).
	struct ResourceSpawnDef
	{
		std::vector<std::string> Biomes;    // "Meadow", "Forest", "Shore", "Rock", "Snow", "Dunes", "Water" (GB::Biome names)
		float PerHectare = 0.0f;            // nodes per 10 000 m² of matching ground, before the spacing and the clumping thin them out
		float Spacing = 6.0f;               // metres to any other node
		float MaxSlope = 35.0f;             // degrees
		float WaterWithin = 0.0f;           // > 0: only this close (metres) to the lake or the river
		float Clump = 0.0f;                 // 0..0.99: share of the ground a noise field leaves out, so the nodes gather in groves and veins
		int Max = 0;                        // most nodes over the whole map (0 = no limit)
		// "depth": [min, max] metres of water over the ground: > 0 makes it a node of the water bed (seaweed, coral), which grows only there, in
		// the biome "Water" or any other listed; without it a node never stands with its feet in the water.
		float DepthMin = 0.0f, DepthMax = 0.0f;
		bool Sea = false;                   // "sea": true = a node of the water bed only in the sea, never in a lake or the river; a node of dry
		                                    // ground only by the sea, within WaterWithin of it (a coconut palm, a wild tomato of the coast)
		bool Underwater() const { return DepthMax > 0.0f; }
		// How a placed node looks (docs/BOSQUES.md): "tree" or "rock" = drawn with a procedural model of the generated world (a Prop, chosen by the seed)
		// instead of primitives; ScaleMin..ScaleMax = the size of that model; Stack = most extra smaller rocks piled on top of a rock.
		std::string Prop;
		float ScaleMin = 1.0f, ScaleMax = 1.0f;
		int Stack = 0;
		// A rock's kind of stone ("granite", "marble"...: rocks.json "stone"): a rock of the world of that stone becomes this node (Quarrying.h);
		// "" = the rocks of any stone without a node of their own
		std::string Stone;
		// R1: resource zones ("zones": { "perKm2", "min", "max", "radiusMin", "radiusMax", "fallback": [biomes], "ground": [biomes] }): the type grows only inside a few round areas of the map
		// (a copper vein, a flint field, a clay bank), chosen from the seed where the centre's ground fits; PerHectare is the density inside them.
		// PerKm2 0 = no zones: it grows wherever the ground fits.
		struct ZoneRule
		{
			float PerKm2 = 0.0f;
			int Min = 1, Max = 0;               // Max 0 = no limit
			float RadiusMin = 30.0f, RadiusMax = 60.0f;
			// biomes a zone may stand on when the map has too few places of Biomes for Min zones ("fallback": a small meadow map still gets
			// its copper vein, so the copper age can be reached on it); the nodes of such a zone grow on these biomes too
			std::vector<std::string> Fallback;
			// T397 ("ground": [biomes]): more biomes a node may stand on inside one of its zones, besides Biomes (and Fallback in a fallback zone).
			// Biomes still choose where a zone's centre goes; inside it the zone decides (a flint field whose centre is on a thin shore keeps its
			// outcrops on the meadow beside it). Empty = the nodes keep to Biomes, as before.
			std::vector<std::string> Ground;
			bool operator==(const ZoneRule&) const = default;
		};
		ZoneRule Zones;
		// The climate it grows in, besides the cover (Biomes): "climates" the climate zones of the world where it may stand (GB::ClimateZoneName:
		// "temperate", "taiga", "steppe", "desert", "tundra", "wetland"; the dominant one of the spot; a world of one climate is the zone of its
		// type: ResourceGroundOf), empty = any; "warmth": [min, max] of the spot's warmth (0 cold .. 1 hot: the world's temperature, or its
		// type's), so a coconut palm or a reef keeps to the hot coasts and never stands in the taiga. Checked wherever a node is placed: by
		// biome, in its resource zones and in the patches of the nature config (ClimateFits).
		std::vector<std::string> Climates;
		float WarmthMin = 0.0f, WarmthMax = 1.0f;
		bool Placed() const { return PerHectare > 0.0f && !Biomes.empty(); }
	};

	// T325 (documentation/01_diseno/ARBOL_TECNICO.md §11.5, §11.7.2): the node can be moved (GB/Game/Transplant.h): dug up as a portable thing
	// (Item: a cutting, a clump, a sapling), carried and planted somewhere else, where it starts empty and grows back as it always does.
	// "transplant": { "item": "bush_cutting", "verb": "transplant", "work": 6 }. Item "" = it cannot be moved.
	struct ResourceTransplantDef
	{
		std::string Item;                   // what is carried (an item of the catalogue; ContentPack's check counts it as had from the node)
		std::string Verb = "transplant";    // the verb the clan must know (TechVerbs: "transplant", "transplant_tree")
		float Work = 6.0f;                  // seconds of work at each end: digging it up, planting it
		bool operator==(const ResourceTransplantDef&) const = default;
	};

	struct ResourceNodeDef
	{
		std::string Id;                     // "tree", "rock", "berry_bush"
		std::string Item;                   // item it yields
		// a second thing each gather gives besides (a felled tree's branches: "extra": { "item": "branch", "perGather": 1 }); "" = none. It does not
		// take from the node's Amount: the node is worked for its Item
		std::string ExtraItem;
		int ExtraPerGather = 0;
		// P-F12: the chance (0..1) that a gather gives the extra at all ("extra": { ..., "chance": 0.2 }); 1 = every gather, with no roll
		// (ResourceSystem::ExtraRoll: deterministic, a hash of the node's name and its count of rolls)
		float ExtraChance = 1.0f;
		int Capacity = 5;
		int PerGather = 1;
		float RegenSeconds = 0.0f;          // 0 = never regrows
		int Regen = 1;
		std::string RequiresTag;            // tool tag needed to gather ("" = bare hands)
		// How hard it is to break: the strikes beyond the first that one gather takes ("hardness": granite 2, quartz 3); the power of the
		// gatherer's tool takes from it (ResourceSystem: a bronze pick breaks granite at once). 0 = every strike gives
		int Hardness = 0;
		std::string Ability;                // ability that gathers it (animation montage comes from the ability)
		// E1: the kind of the node, "Wood", "Stone", "Stone.Flint", "Plant", "Loose.Clay"...: the node carries the tag "Resource.<Kind>" and the abilities
		// match on it (Chop on Resource.Wood, Mine on Resource.Stone and below, Gather on Resource.Plant, Collect on Resource.Loose). Empty = worked out
		// from the item as before (wood -> Wood, stone -> Stone, anything else -> Plant), so an older content file still works.
		std::string Kind;
		bool Decor = false;                 // scenery only: no gameplay (no gathering, no tags), just something to look at (flowers)
		std::string Model;                  // the primitives it is drawn with ("" = the node's id; an unknown model is a plain grey blob)
		ResourcePatchDef Patch;
		ResourceSpawnDef Spawn;
		ResourceTransplantDef Transplant;   // T325
		// T419 (ARRANQUE_NOMADA §D3.6): what becomes of it once it is empty (ResourceSystem::Turn). "onEmpty": { "becomes": "stump", "gives":
		// { "item": "tree_seed", "count": 2 } } puts the node `OnEmptyBecomes` in its place (a felled tree leaves a stump); "onEmpty": "remove"
		// takes it away (a stump dug out). `OnEmptyItem` x `OnEmptyCount` goes to whoever empties it, as a gather's yield (a felled tree's seed).
		std::string OnEmptyBecomes;
		bool OnEmptyRemove = false;
		std::string OnEmptyItem;
		int OnEmptyCount = 0;
		// T419: it grows into the node `GrowsInto` after `GrowSeconds` of growth at the season's rate ("growsInto": { "node", "seconds" }; a
		// seedling into a young tree, a young tree into a tree). Only a node that carries the timer grows (the attribute kGrowAttribute: given to
		// what is planted, ResourceSystem::Plant; T425: or a wild node of a type that grows wild, below). A node with it may have a capacity of 0
		// (a seedling gives nothing).
		std::string GrowsInto;
		float GrowSeconds = 0.0f;
		// T425: a wild node of the map (one that carries no timer: not planted) grows too when its growsInto says "wild": [from, to], in
		// GrowSeconds: its timer starts at a point between the two, the same for the same node in every run and after a load (a hash of its
		// name), so the wild young trees do not all grow the same second ([-3, 1]: some a season of growth from a tree, the last four).
		// No "wild": the wild nodes of this type never grow (as before T425).
		bool GrowsWild = false;
		float WildFrom = 0.0f, WildTo = 1.0f;
		// T425: a grown tree sows itself ("selfSeed": { "node", "perDay", "radius", "spacing" }; GB/Game/ForestSeeding.h): `SeedPerDay` is the
		// chance that it drops a `SeedNode` (a seedling) in a day of growth (1200 s at the season's rate: none in winter), somewhere between
		// `SeedSpacing` and `SeedRadius` metres from it, where the ground is free (no node, tree of the world, building, field or path within
		// SeedSpacing; a biome and a slope the seed's grown node may stand on). Empty SeedNode: it does not sow.
		std::string SeedNode;
		float SeedPerDay = 0.0f, SeedRadius = 0.0f, SeedSpacing = 0.0f;
	};

	class ResourceNode
	{
	public:
		ResourceNode() = default;
		explicit ResourceNode(const ResourceNodeDef& def) : m_Def(def), m_Amount(def.Capacity) {}

		const ResourceNodeDef& Def() const { return m_Def; }
		int Amount() const { return m_Amount; }
		bool Depleted() const { return m_Amount <= 0; }
		// Takes one gather's worth out; returns the units obtained (0 when depleted).
		int Gather();
		void Update(float dt);
		void SetAmount(int amount);
	private:
		ResourceNodeDef m_Def;
		int m_Amount = 0;
		float m_Timer = 0.0f;
	};

	// Raw materials -> a product, optionally at a station and with a tool that is needed but not used up.
	struct Recipe
	{
		std::string Id;
		std::string Station;                // "" = anywhere ("workbench", "campfire")
		std::string ToolTag;                // tool tag required in the inventory, not consumed ("" = none)
		std::map<std::string, int> Inputs;
		std::string Output;
		int OutputCount = 1;
		std::string Ability;                // ability (and so montage) that performs it
		// TL1 (documentation/01_diseno/TALLERES.md §2.5): seconds of work of one batch at pace 1 ("seconds"). 0 = none given: a batch takes
		// economy.production.seconds as always, whatever the maker's aptitude; given, the maker's aptitude (and a workshop's speed) shortens it.
		float Seconds = 0.0f;
	};

	class RecipeBook
	{
	public:
		void Add(const Recipe& r) { m_Recipes[r.Id] = r; m_Outputs.insert(r.Output); }
		// Whether some recipe makes `item` (false: it is only gathered).
		bool Makes(const std::string& item) const { return m_Outputs.count(item) > 0; }
		const Recipe* Find(const std::string& id) const;
		std::vector<std::string> Ids() const;
		// Why `id` cannot be made now from `inv` at `station` ("" = it can): missing input, tool, station or room.
		std::string WhyNot(const ItemLibrary& lib, const Inventory& inv, const std::string& id, const std::string& station) const;
		// Makes it: takes the inputs, adds the output. False (nothing changes) when WhyNot is not empty.
		bool Craft(const ItemLibrary& lib, Inventory& inv, const std::string& id, const std::string& station) const;
		// The same for a crafter that only knows some recipes (H11): `known` is the set of recipe ids it knows how to make (see ClanKnowledge::KnownRecipes);
		// a recipe outside it gives "does not know how to make '<id>'" before anything else. nullptr = it knows them all, as the overloads above.
		std::string WhyNot(const ItemLibrary& lib, const Inventory& inv, const std::string& id, const std::string& station, const std::set<std::string>* known) const;
		bool Craft(const ItemLibrary& lib, Inventory& inv, const std::string& id, const std::string& station, const std::set<std::string>* known) const;
		// The recipe ids a crafter knows: all of them with nullptr, else those of `known` that are recipes here.
		std::vector<std::string> Known(const std::set<std::string>* known) const;
	private:
		std::map<std::string, Recipe> m_Recipes;
		std::set<std::string> m_Outputs;
	};

	// Content as data: items, recipes and resource nodes in one JSON document, so the game's things can be added and changed without a build.
	//   { "items":   [ { "id", "name", "category", "weight", "stack", "tags": [], "ability", "socket", "power", "speed", "bagSlots", "bagWeight", "fuel",
	//                   "shelfLife", "spoilsTo" } ],
	//     "recipes": [ { "id", "station", "tool", "inputs": { "wood": 2 }, "output", "count", "ability", "seconds" } ],
	//     "nodes":   [ { "id", "item", "capacity", "perGather", "regenSeconds", "regen", "requires", "ability", "kind", "model",
	//                    "patch": { "count", "perWorker", "spacing", "shape", "near" } } ] }
	// Entries replace those of the same id; anything else already loaded stays. Returns "" or what is wrong (and changes nothing).
	std::string LoadContent(const std::string& json, ItemLibrary& items, RecipeBook& recipes, std::map<std::string, ResourceNodeDef>& nodes);
	std::string LoadContentFile(const std::string& path, ItemLibrary& items, RecipeBook& recipes, std::map<std::string, ResourceNodeDef>& nodes);
	// The same document for what is loaded now (pretty-printed): the starting point of a content file.
	std::string ContentToJson(const ItemLibrary& items, const RecipeBook& recipes, const std::map<std::string, ResourceNodeDef>& nodes);

	// (The last seven item fields are optional: power 0, speed 1, bagSlots 0, bagWeight 0, fuel 0, shelfLife 0 and spoilsTo "" when missing; "kind", "model" and "patch" of a node
	// too: an older file without them keeps working.)

	// The era-1 content: wood, stone, fiber, berries, stone and flint tools, a wicker basket, a campfire and the resource nodes and recipes that go with them.
	void RegisterEraOneItems(ItemLibrary& items, RecipeBook& recipes, std::map<std::string, ResourceNodeDef>& nodes);
}
