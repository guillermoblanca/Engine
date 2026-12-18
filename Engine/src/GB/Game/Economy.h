#pragma once
#include "GB/Gameplay/Farming.h"
#include "GB/Gameplay/Items.h"
#include <algorithm>
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	// The economy of a clan (H18: E6 spoilage and preservation, E7 agriculture, E11 logistics, and the production chains): the rules, as data
	// (the "economy" section of a content file, see LoadEconomyRules), and the state the tribe keeps (fields, stockpiles, counters), saved inside
	// the tribe's own section. What the tribe does with them is in GB/Game/TribeEconomy.cpp; the pure parts are GB/Game/Production.h (planning
	// chains), GB/Gameplay/Spoilage.h (ageing) and GB/Gameplay/Farming.h (fields).

	// Production chains (GB/Game/Production.h): what the clan wants made and how deep it plans.
	struct ProductionRules
	{
		int Depth = 3;                           // levels of inputs planned under a want
		int MaxBatches = 3;                      // most batches one "make" job asks for
		float Seconds = 4.0f;                    // seconds of work a batch takes at its station
		float Priority = 1.1f;                   // base priority of a "make" job on the board
		std::map<std::string, int> Stock{ { "cordage", 2 } };   // intermediates the store keeps: no node gives them, so only this makes the clan make them
		std::vector<std::string> CampStations{ "workbench" };   // stations the camp has without any building ("workbench"); the others come from the buildings (H8)
		bool Upgrade = true;                     // a better tool of a member's trade (more power) is wanted once the clan knows how to make it
		bool Experiment = true;                  // the inputs of a recipe the clan does not know are wanted too, to try it (E5)
		float ContainersPerMember = 1.0f;        // containers (Item.Container: baskets) wanted per member that carries none (E11); 0 = none
		float PreserveAbove = 1.0f;              // perishable food above this many times its stock target is preserved when a recipe and a station allow (E6)
		// T358 (N1): with this > 0, what is preserved stops at this many days of what the clan eats of the food's group (FoodStock::UnitsFor of
		// the living, over the diet's Varied groups), plus the winter stock in the season before the lean one (WinterStockDays); 0 = the old
		// rule (up to the store's cap)
		float PreserveDays = 0.0f;
		// T300 (N3, P-A8): the cooked meals the clan of the AI keeps (GB/Game/ClanCooking.h). PerMember: cooked meals in hand a living member
		// (0 = none: no meal is cooked for its own sake); RawSoon: raw food with less than this left (s) is cooked when a recipe keeps it (0 = none)
		struct MealRules
		{
			float PerMember = 0.0f;
			float RawSoon = 0.0f;
			bool operator==(const MealRules&) const = default;
		} Meals;
		bool operator==(const ProductionRules&) const = default;
	};

	// Spoilage (GB/Gameplay/Spoilage.h): how often things age and how fast each place ages them.
	struct SpoilageRules
	{
		float Step = 10.0f;                      // seconds between two ageing passes (the stacks age by the whole step at once: cheap)
		float Bag = 1.0f;                        // rate in a member's bag
		std::map<std::string, float> Seasons{ { "winter", 0.5f } };   // season -> factor on every rate (the cold keeps food); unlisted = 1
		bool operator==(const SpoilageRules&) const = default;
	};

	// D114 (note 24 of documentation/01_diseno/PLAYTEST_2026-12-18_PROPUESTAS.md): looking for wild seed on the ground (GB/Game/SeedForage.h, the
	// order `forage <x> <z>`). A search is Seconds of work at a spot within Radius of the place; Searches of them, and what was found goes to the
	// store. Each search finds at most one seed of the table of the ground's biome there (Biomes: biome -> seed -> chance, chances summing to 1
	// at most; the rest is nothing), or of "default" for a biome the table does not name. Off (no order) without a "forage" block.
	struct ForageRules
	{
		float Seconds = 6.0f;
		int Searches = 5;
		float Radius = 6.0f;
		std::map<std::string, std::map<std::string, float>> Biomes;
		bool On() const { return !Biomes.empty(); }
		bool operator==(const ForageRules&) const = default;
	};

	// Agriculture (GB/Gameplay/Farming.h): when a clan marks out a field and how it works it.
	struct FarmRules
	{
		std::string Tech = "tillage";            // the technology a member must know to till and sow ("" = anyone)
		std::string ToolTag = "Item.Tool.Hoe";   // the tool that tills ("" = bare hands)
		int Plots = 6;
		int Columns = 3;
		float Spacing = 2.0f;
		glm::vec2 Offset{ 9.0f, 4.0f };          // where the field goes from the camp (H8's choice of a site can move it)
		float MoistureSeconds = 120.0f;          // a watered plot stays moist this long
		float WorkSeconds = 2.0f;                // seconds of work per plot
		int PlotsPerTrip = 3;                    // plots one member works in one trip
		float Priority = 1.2f;                   // base priority of a "farm" job
		int Fields = 1;                          // fields the clan marks out (one is enough for era 1): with MembersPerField, the most it marks out
		int MembersPerField = 0;                 // a field for every this many living members (0: always Fields), so a growing village feeds itself
		int FieldsFor(int alive) const { return MembersPerField > 0 ? std::clamp((alive + MembersPerField - 1) / MembersPerField, 1, std::max(1, Fields)) : Fields; }
		// T280 (A1 of documentation/01_diseno/AGRICULTURA.md §2.4, §7.1): the zones the clans of the AI mark out themselves. With PlotsPerMember > 0
		// a clan wants that many plots per living member, in zones of ZonePlotsMin..ZonePlotsMax plots (Columns a row), in place of Fields and
		// MembersPerField; 0 (the default, data without "plotsPerMember") keeps the old rule of FieldsFor fields of Plots plots. A zone bound of 0
		// is Plots.
		int PlotsPerMember = 0;
		int ZonePlotsMin = 0, ZonePlotsMax = 0;
		int ZoneMin() const { return ZonePlotsMin > 0 ? ZonePlotsMin : Plots; }
		int ZoneMax() const { return std::max(ZoneMin(), ZonePlotsMax > 0 ? ZonePlotsMax : Plots); }
		// T337: the priority (1 first .. 10 last, as a mark of the player: ColonyDesignations) of clearing what stands in a painted zone (trees,
		// rocks, bushes): the zone's first work, before its plots are tilled (FarmZones)
		int ClearPriority = 2;
		// ... and how far from a plot nobody can stand on a node may be and still be taken as what walls it (a big rock's wall reaches over;
		// a trunk's hardly): metres
		float ClearReach = 3.0f;
		// T344 (P-F15 of documentation/01_diseno/ALIMENTACION.md §16.3): with this > 0, the crop a field in "auto" gets (FarmZones::AutoCrop) is
		// weighed in food, not in units: of the food crops the one whose produce the clan has least nutrition of (stored and growing), and a crop
		// that is no food (flax) only while the clan has at least these days of food (Tribe::FoodDays) and lacks its produce. 0 = the old rule
		// (the produce the store has least units of).
		float FoodDays = 0.0f;
		// T328: a clan of the AI that may till and holds no seed of a crop it may sow goes for wild seed it knows within this of its camp, past
		// its home ground (WildSeeds.h): metres, 0 = off (the old rule: only the home ground's gathers and searches)
		float WildSeedReach = 0.0f;
		// T335: a clan of the AI with the verb of a berry bush's transplant and none within this of its camp moves one it knows there
		// (BushKeeper.h): metres, 0 = off
		float TransplantNear = 0.0f;
		// The soil of the fields (GB/Gameplay/Farming.h, SoilRules): plots that grow and yield by their fertility, which the harvests take, the
		// fallow gives back and amendments (the farm action "amend") raise. Off without a "soil" block (as before).
		SoilRules Soil;
		ForageRules Forage;   // D114: looking for wild seed on the ground ("forage": { seconds, searches, radius, biomes })
		// How many members may work one farm action (till, sow, tend, harvest, amend) at once: the job's slots, one per PlotsPerTrip plots up to
		// this. Each takes plots nobody else holds (FarmZones::Pick), so more hands go faster. The old rule: 2.
		int Workers = 2;
		// The frost. A crop is only sown when it would ripen before the winter at the pace of the seasons left (CropDef::Rate, the field's soil),
		// needing FrostMargin times the growth it takes (1.1: a tenth to spare for dry days and late hands); below 1 (0, unset) it counts as 1:
		// T398's rule, the frost check is never off (FarmZones::RipensInTime, one check since UNI-2). And with HarvestRush > 0 the harvest's priority grows through the
		// autumn, up to 1 + HarvestRush times at its end, so what is ripe is in before the frost takes it; 0 = off.
		float FrostMargin = 0.0f;
		float HarvestRush = 0.0f;
		// T431 (MODO_COLONIA §4.6): the care of the plots (FieldPlot::Care). The player's farmer (a post, on its hours: PostDuty) tends the sown
		// plots of the clan's fields; each time a plot's care rises by CareGain (to 1), it fades over CareFade seconds while nobody tends it, and a
		// harvest gives up to CareMost more of its produce (1 + CareMost x care). 0 (the default) = off. Nobody else raises it, so the clans of the
		// AI and GBSim are the same as before.
		float CareGain = 0.0f;
		float CareMost = 0.0f;
		float CareFade = 0.0f;
		bool operator==(const FarmRules&) const = default;
	};

	// A kind of store (E11): the main store at the camp and the stockpiles (by a work site, at the field).
	struct StoreKind
	{
		int Cap = 40;                            // units of one item after which the clan gathers no more of it into this store
		int Slots = 40;
		float SpoilRate = 1.0f;                  // how fast it ages what it holds (a cool, covered store less)
		std::vector<std::string> Accepts;        // item tags it takes ("Item.Food", "Item.Seed"); empty = anything
		bool Haul = false;                       // what it holds is hauled to the main store
		bool operator==(const StoreKind&) const = default;
	};

	struct LogisticsRules
	{
		std::map<std::string, StoreKind> Stores{ { "main", StoreKind() }, { "stockpile", StoreKind{ 20, 12, 1.0f, {}, true } } };   // "main" (the camp's store) and the kinds of stockpile
		float PerBagSlot = 1.0f;                 // units more a member carries before it goes to the store for each slot its container adds (a basket: 6)
		float Priority = 0.9f;                   // base priority of a "haul" job
		int HaulAt = 1;                          // a stockpile with this many units of things to haul posts a haul job
		std::string FieldStore = "stockpile";    // the kind of stockpile put beside a new field ("" = none: the harvest goes to the main store)
		// T255: what the fire keeps at hand once the clan has store buildings (item -> units; "food" = any food together): deposits fill it
		// first, the rest goes to the buildings (GB/Game/ClanStores.h)
		std::map<std::string, int> CampReserve;
		// T255: food that keeps less than this (its shelf life, s) goes to the store building that keeps best; food that keeps longer to the one
		// that keeps worst with room (it leaves the good keepers to what goes off soon)
		float KeepBestBelow = 4800.0f;
		// T256: the clan answers food that goes off and food that finds no room: when the food it lost lately (fading over SpoilMemory s) and the
		// food by the fire that no building takes reach FoodStoreAt units, it raises its best food store (the lowest keep it knows), up to one
		// for every FoodStoresPer living; and it rebuilds a food store into a better one it knows (BuildingDef::Supersedes). 0: none of this
		int FoodStoreAt = 0;
		int FoodStoresPer = 5;
		float SpoilMemory = 1200.0f;
		bool operator==(const LogisticsRules&) const = default;
	};

	// Construction (H8): how many building sites the clan keeps open at once. One for every MembersPerSite living members (at least one), at most
	// MaxSites: a clan of four raises one building at a time, a clan of eight two.
	struct ConstructionRules
	{
		int MaxSites = 3;
		int MembersPerSite = 4;                  // 0: always MaxSites
		// A phase that waits for materials is worth more with time (F4 in documentation/04_produccion/qa/QA_SIMULACION.md: shelters waited days for reeds or one stone): the
		// options that carry to it, work it and gather for it are multiplied by 1 + min(AgeMax, waiting / AgeSeconds)
		float AgeSeconds = 300.0f;
		float AgeMax = 2.0f;
		bool operator==(const ConstructionRules&) const = default;
		int SitesFor(int alive) const { return MembersPerSite > 0 ? std::clamp(alive / MembersPerSite, 1, std::max(1, MaxSites)) : std::max(1, MaxSites); }
	};

	// The trees of the world as wood (GB/Game/Felling.h): a clan that can fell and knows fewer than Want standing trees (nodes it chops) within
	// Reach of its camp makes up to Batch of the world's own trees nearest the camp into nodes of their species, at most every Every seconds.
	// Reach 0 = off (as before: only the trees that were nodes, and those a farm zone or a work clears, give wood).
	struct ForestryRules
	{
		float Reach = 0.0f;
		int Want = 4;
		int Batch = 2;
		float Every = 60.0f;
		// ... and a tree that gives food (acorns, nuts, coconuts, fungus: trees.json "yield") when the clan has fewer than this many days of food
		// (Tribe::FoodDays) and knows no node of that food near. 0 = off. (An item its plan lacks, resin for a dugout, is always looked for.)
		float FoodDays = 0.0f;
		bool operator==(const ForestryRules&) const = default;
	};

	// D0: the rocks of the world made nodes when a clan wants stone (GB/Game/Quarrying.h). "quarry": { "reach", "want", "batch", "every" }.
	// Reach 0 = off (nothing made).
	struct QuarryRules
	{
		float Reach = 0.0f;   // metres from the camp (and within the work reach)
		int Want = 2;         // nodes of stone with stone left it likes to know by its camp
		int Batch = 1;        // rocks made nodes at one look
		float Every = 90.0f;  // seconds between two looks
		bool operator==(const QuarryRules&) const = default;
	};

	// W1: the food laid by for a season in which nothing grows (winter: SeasonClock::GrowthRate 0; the wild nodes do not regrow, the fields freeze,
	// the animals do not breed). One rule for every source of food (gathering now; the hunt of CAZA.md §3.3 is to read the same WinterStockDays).
	struct WinterStockRules
	{
		float Days = 0.0f;                       // days of food per member the clan wants in hand, of each food that keeps until growth returns (0 = none)
		float From = 0.0f;                       // how far (0..1) through the season before the lean one it starts to lay it by
		bool operator==(const WinterStockRules&) const = default;
	};

	// O5 (ARRANQUE_NOMADA §D3.7): the clan's work reach, a circle round its camp (GB/Game/WorkReach.h). R = (Settled once a building with "settles"
	// stands, else Camp) + PerHome x min(houses with a household, HomesMax) + min(PerPathCell x paved trail cells inside, PathMax), at most Max.
	// The board's gathering takes nodes up to R + GatherBeyond (UNI-3: trips past the ring; settled, GatherBeyondSettled when it is given), a hunt
	// chases up to R + HuntBeyond, and the player's sites, zones, fellings, works and marks outside R are refused
	// ("outside_reach"). UNI-2: once settled, PerQuality x the clan's quality of life (Households::QualityOfLife, 0..1) more, reached over
	// QualityDays days settled (B's village that grows in place as far as its life is good; it was MigrationRules::GrowRadius). One rule for the
	// player's clan and the AI's (B's reach.ai is gone: the AI settles by itself, MigrationRules::Rooted, and takes the settled R).
	// Max 0 = no reach at all (the default in C++: what does not load the section keeps the old, unbounded behaviour).
	struct ReachRules
	{
		float Camp = 35.0f;
		float Settled = 50.0f;
		float PerHome = 4.0f;
		int HomesMax = 6;
		float PerPathCell = 0.1f;
		float PathMax = 16.0f;
		float Max = 0.0f;
		float HuntBeyond = 30.0f;
		float GatherBeyond = 0.0f;           // UNI-3: a gathering trip goes this far past R (0: the ring bounds the gathering too)
		float GatherBeyondSettled = -1.0f;   // UNI-3: the same for a settled clan (< 0: GatherBeyond)
		float PerQuality = 0.0f;
		float QualityDays = 32.0f;
		// the territory grows with its people: PerPerson metres for every living member past PeopleFrom, at most PeopleMax, on top of Max (settled only)
		float PerPerson = 0.0f;
		int PeopleFrom = 0;
		float PeopleMax = 0.0f;
		bool On() const { return Max > 0.0f; }
		bool operator==(const ReachRules&) const = default;
	};

	struct EconomyRules
	{
		ProductionRules Production;
		SpoilageRules Spoilage;
		WinterStockRules WinterStock;
		FarmRules Farming;
		std::map<std::string, CropDef> Crops;    // by id: the crops a field can grow (a later file adds to them)
		LogisticsRules Logistics;
		ConstructionRules Construction;
		ForestryRules Forestry;
		QuarryRules Quarry;   // D0
		ReachRules Reach;                        // O5: "reach"
		bool operator==(const EconomyRules&) const = default;
		const StoreKind& Main() const;
	};

	EconomyRules DefaultEconomyRules();   // the "economy" section of the game's data (assets/data/rules/economy.json and crops.json)
	// { "economy": { "production": { "depth", "maxBatches", "seconds", "priority", "stock": { "cordage": 2 }, "campStations": [ "workbench" ], "upgrade",
	//   "experiment", "containersPerMember", "preserveAbove", "preserveDays", "meals": { "perMember", "rawSoon" } }, "spoilage": { "step", "bag", "seasons": { "winter": 0.5 } }, "farming": { "tech", "tool",
	//   "plots", "columns", "spacing", "offset": [ x, z ], "moistureSeconds", "workSeconds", "plotsPerTrip", "priority", "fields", "foodDays" },
	//   "crops": [ { "id", "seed", "yield": { "grain": 3 }, "stageSeconds", "sow": [ "spring" ], "seasons": { "spring": 1.2 }, "tech" } ],
	//   "logistics": { "stores": { "main": { "cap", "slots", "spoilRate", "accepts": [], "haul" } }, "perBagSlot", "priority", "haulAt", "fieldStore" },
	//   "construction": { "maxSites", "membersPerSite" },
	//   "reach": { "camp", "settled", "perHome", "homesMax", "perPathCell", "pathMax", "max", "huntBeyond", "gatherBeyond", "gatherBeyondSettled", "perQuality", "qualityDays", "perPerson", "peopleFrom", "peopleMax" } } } (O5; "reach" replaces that part whole).
	// Each of "production", "spoilage", "farming" and "logistics" replaces that part whole (what it does not say is the default, and a map or a list it
	// gives, such as "stock", "seasons" or "stores", replaces the default one); "crops" adds or
	// replaces crops by id (an era pack adds its own). A file without the section changes nothing; on a mistake it returns why and changes nothing.
	// Items are not checked here (a crop's seed is an item of the items section): CheckEconomy does that against a library.
	std::string LoadEconomyRules(const std::string& json, EconomyRules& rules);
	std::string LoadEconomyRulesFile(const std::string& path, EconomyRules& rules);
	std::string EconomyRulesToJson(const EconomyRules& rules);   // one JSON object, as the section reads it back
	// Problems of the rules against the items they name (a crop's seed and yield, the stock of an intermediate): "" = none.
	std::string CheckEconomy(const EconomyRules& rules, const ItemLibrary& items);

	// W1: the days of `food` (per member) the clan wants to lay by at `now`: WinterStock.Days from WinterStock.From of the way through the season before a
	// lean one, 0 otherwise (in the lean season itself there is nothing to gather); and 0 for a food that, fresh, would go off before growth returns in a store
	// that ages things at `storeRate` (its spoilRate times the best keep of its buildings) and at the season's factor (spoilage.seasons). Pure: a
	// function of the clock, so there is nothing to save.
	float WinterStockDays(const EconomyRules& rules, const SeasonClock& clock, double now, const ItemDef& food, float storeRate);
	// The days of food per member laid by for the lean season at `now`, whatever the food (WinterStockDays without its test of what keeps): the
	// part of the store that is not to spare (a couple has a child on what is left over, not on the winter's food).
	float WinterReserveDays(const EconomyRules& rules, const SeasonClock& clock, double now);

	// A stockpile: a store away from the camp (by a work site, at the field) with its own kind (capacity, what it takes, how fast it ages things).
	struct Stockpile
	{
		std::string Name;                        // "field 1 store"
		std::string Kind = "stockpile";
		glm::vec2 Pos{ 0.0f };
		Inventory Store{ 12, 0.0f };
	};

	// One good that goes in or out of the clan by trade (TradeLedger): units and deals since its last lapse, when the last deal was, and with whom.
	struct TradeFlow
	{
		int Units = 0, Deals = 0;
		double Last = -1.0;
		int Partner = -1;                        // the clan of the last deal (ClanId)
		bool operator==(const TradeFlow&) const = default;
	};

	// What the clan's trade with other clans does to its economy (step 4 of the village plan, emergent specialisation). The clans' world
	// (ClanWorld::UpdateLedgers, GB/Game/Clans.h) writes Export, Relied, SelfSupply and Contracts from the rules of the "trade" section; the clan
	// only reads them (TradeTarget): what its partners keep lacking and it can gather it gathers on top of its own stock (a deliberate surplus); a
	// good it keeps getting by trade (not food) it gathers less of itself (a dependence); and one whose trade lapsed it gathers for itself again.
	struct TradeLedger
	{
		std::map<std::string, float> Export;     // item -> units its partners want of it on top of its own stock target
		std::map<std::string, float> Relied;     // item -> share (0..1) of its own stock target it leaves to its imports
		std::map<std::string, float> SelfSupply; // item -> units it gathers for itself because the import of it lapsed
		std::map<std::string, TradeFlow> In, Out;
		std::map<std::string, int> Lost;         // item -> times an import of it lapsed
		int Contracts = 0;                       // goods traded often enough with one partner to count as a contract (in or out)
		bool Empty() const { return Export.empty() && Relied.empty() && SelfSupply.empty() && In.empty() && Out.empty() && Lost.empty() && Contracts == 0; }
		bool operator==(const TradeLedger&) const = default;
	};
	// What the clan wants of `item` with its trade: its own target `own` less the share it relies on imports for, plus what its partners want of
	// it and what it now supplies itself. `own` back when the ledger says nothing of the item.
	float TradeTarget(const TradeLedger& ledger, const std::string& item, float own);

	// What the clan's economy keeps between frames, saved with the tribe ("economy" in its section; a save from before has none: no fields, no
	// stockpiles, and every stack fresh).
	struct EconomyState
	{
		std::vector<Field> Fields;
		std::vector<Stockpile> Stockpiles;
		float SpoilTimer = 0.0f;                 // seconds since the last ageing pass
		std::map<std::string, int> Spoiled;      // item -> units that went off
		std::map<std::string, int> Made;         // item -> units made by "make" jobs
		std::map<std::string, int> Harvested;    // item -> units harvested
		int Hauled = 0;                          // units hauled to the main store
		int Ruined = 0;                          // plots the seasons ruined
		double DayStart = 0.0;                   // start of the day the food counter is for
		int FoodToday = 0, FoodYesterday = 0;    // food units brought to the stores this day and the day before (the clan's carrying capacity)
		std::map<std::string, Inventory> Pantries;   // N1b: household id -> what it keeps at home (Tribe::ToPantry)
		// item -> units brought to the stores in all, and by household (household id -> item -> units): what the clan works, and what each of its
		// households lives by (BuildingDef::Works: a work place is wanted for it, a household's house stands near its own). Hauls are not counted.
		std::map<std::string, int> Brought;
		std::map<std::string, std::map<std::string, int>> BroughtBy;
		TradeLedger Trade;                       // step 4: what its trade with other clans does to it ("trade", optional)
		std::string ToJson() const;
		bool FromJson(const std::string& json);   // false (and nothing changed) on a mistake
	};
}
