#pragma once
#include "GB/World/Plan/RegionSummary.h"
#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	// The nomad phase of a game on a large world (H1 of the plan of 2026-12-08): a few clans (6 to 8 to begin with) walk a world of tens of
	// kilometres (64 km by default) over its regional summary (GB/World/Plan/RegionSummary.h), day by day. Each band forages and hunts around
	// where it stands, makes a quick camp to sleep or to stay a while, lays up food before the winter, and learns the land: what it has seen
	// (its own fog of war), the materials it found (clay, flint, salt, ores, wild grain: WorldMaterial) and, from camping by them, the first
	// techniques (pottery from clay, tillage from wild grain...). It settles where it chooses: the player's band when told to (anywhere, with
	// a warning of what the place lacks: EvaluateSite), the others when they know a site good enough. A settled band clears fields and
	// harvests them, if the site is fertile and holds the materials farming needs and the band knows tillage.
	//
	// The player gives orders to their band on the map (go there, explore an area, camp, forage, settle) instead of walking an avatar;
	// a band with no order (Auto) decides by itself, like the bands of the other clans.
	//
	// Each day runs in two phases, so the bands can think on several threads and the result does not depend on how many (GB/Core/Jobs.h):
	// first every band scores its options from the state of the day before (in parallel), then the bands act one after another, in an order
	// that turns with the days (gathering from the same land, meeting). The regrowth of the land runs in parallel by rows.
	// Deterministic: the same summary and parameters give the same days, bit for bit (Hash), whatever the number of threads.

	enum class BandState : uint8_t { Moving, Camped, Settled };
	// A village's rule for growing (its people decide, or the player for theirs): auto (it widens its land while life there is good, else part
	// of it leaves to found a daughter village), grow (it widens its land whenever it can and holds on to its people longer), split (it never
	// widens: past its size a part leaves, as villages always did), hold (neither: it stays as it is, and so do its people for as long as they
	// can bear it)
	enum class VillageGrowth : uint8_t { Auto, Grow, Split, Hold };
	const char* VillageGrowthName(VillageGrowth g);   // "auto", "grow", "split", "hold"
	bool ParseVillageGrowth(const std::string& name, VillageGrowth& out);
	enum class BandOrderKind : uint8_t { Auto, GoTo, Explore, Camp, Forage, Settle };

	struct BandOrder
	{
		BandOrderKind Kind = BandOrderKind::Auto;
		glm::vec2 Target{ 0.0f };          // world metres (GoTo, Explore, Settle somewhere else; Camp and Forage here when HasTarget is false)
		float Radius = 6000.0f;            // Explore: metres around Target
		bool HasTarget = false;
	};

	// Parses an order as the player types it (the GBSim script, the editor's console), English words:
	//   auto | goto <x> <z> | explore <x> <z> [radius] | camp [<x> <z>] | forage [<x> <z>] | settle [<x> <z>]
	bool ParseBandOrder(const std::string& text, BandOrder& out, std::string* error = nullptr);
	std::string DescribeBandOrder(const BandOrder& order);
	const char* BandStateName(BandState state);   // "moving", "camped", "settled"

	// What a place lacks for a village (the warnings of "settle anywhere, with a warning").
	enum class SiteWarning : uint16_t
	{
		NoWater = 1 << 0, LittleFood = 1 << 1, Infertile = 1 << 2, NoClay = 1 << 3, NoStone = 1 << 4, NoWood = 1 << 5,
		HarshCold = 1 << 6, Crowded = 1 << 7, Steep = 1 << 8, Flooding = 1 << 9
	};
	inline constexpr int kSiteWarningCount = 10;
	const char* SiteWarningId(int index);     // "no_water"...: the key of its text in the UI's language file ("site.no_water")
	const char* SiteWarningText(int index);   // English, for logs and reports

	// How good a place is to settle, 0..1 each, over the land a village works (NomadParams::SettledRadius around it).
	struct SiteScore
	{
		float Total = 0.0f;
		float Metal = 0.0f;                // the metal of the ages within reach, for the band that looks (NomadParams::MetalSite): 0..1
		float Food = 0.0f, Water = 0.0f, Fertility = 0.0f, Materials = 0.0f, Wood = 0.0f, Climate = 0.0f, Defense = 0.0f, Room = 0.0f;
		MaterialMask Found = 0;            // the materials within reach
		uint16_t Warnings = 0;             // SiteWarning bits
		bool CanFarm = false;              // fertile land, wild grain to start from and the stone, flint or clay for the tools and the stores
		bool Has(SiteWarning w) const { return (Warnings & static_cast<uint16_t>(w)) != 0; }
		std::string WarningsText() const;  // "no water, no clay" (English) or "none"
	};

	// The first techniques a band learns from the land it camps on (ids of assets/data/techs/tree.json).
	enum class BandSkill : uint8_t { Tillage, Pottery, FlintKnapping, Basketry, FoodStorage, Fishing, Smelting, Count };
	inline constexpr int kBandSkillCount = static_cast<int>(BandSkill::Count);
	const char* BandSkillTech(BandSkill skill);   // "tillage", "pottery", "flint_knapping", "basketry", "food_storage", "fishing", "smelting"

	// 2026-12-16: the ages of the material on the large map. The same ladder as the clans' (KnowledgeRules::Ages, "ages" of rules/knowledge.json:
	// GB/Game/MaterialAges.h), each age named by the technology both layers share (an id of assets/data/techs/tree.json: "smelting"). An age of
	// the list goes into the nomad phase when its technology has a step of the tree (tier) and every technology it requires is one this phase
	// models (a BandSkill or the technology of another age of the ladder): glassmaking (mudbrick_building, charcoal_burning) and the later ages
	// (forging, steam_power, computing: no step yet) wait. The first ages (flint_knapping, pottery) are learnt from the land as before (BandSkill);
	// the others are worked out in a village (NomadWorld::StudyAges): its ore at hand (dug from its own land, brought by an expedition or traded
	// along its roads), what the technology requires known, craftsmen to spare (Band::Specialists) and days of study that use up ore. Never by date.
	struct NomadAge
	{
		std::string Id;                    // "copper"
		std::string Tech;                  // "smelting"
		std::vector<std::string> Requires; // the tree's (all of them modelled here: see above)
		MaterialMask Materials = 0;        // what it works (WorldMaterial bits of the age's materials: copper_ore -> Copper)
		int Tier = 0;                      // the tree's step of Tech
		float Complexity = 0.5f;           // the tree's (0..1): the days of study are NomadParams::AgeStudyDays times it
		int Skill = -1;                    // the BandSkill that is the same technology (-1: none)
		bool Studied = false;              // worked out in a village with ore at hand (false: learnt from the land, a BandSkill)
	};
	struct TechTree;
	// The ladder of the nomad phase from the tree (its Rules.Ages); `left` gets a line per age left out and why (English).
	std::vector<NomadAge> NomadAgesFrom(const TechTree& tree, std::string* left = nullptr);

	// What moves between peoples, by kind (the ledger of the bands and of each road): food, knowledge (a technique taught) and each material.
	inline constexpr int kGoodFood = 0, kGoodKnowledge = 1, kGoodMaterial = 2;
	inline constexpr int kNomadGoodCount = kGoodMaterial + kWorldMaterialCount;
	const char* NomadGoodName(int good);   // "food", "knowledge", "copper"... (English)
	// How a material came to a village (Band::OreBy) and how an age was reached (NomadAgeStep::Route).
	enum class OreRoute : uint8_t { Land, Expedition, Trade, Count };
	inline constexpr int kOreRouteCount = static_cast<int>(OreRoute::Count);
	const char* OreRouteName(OreRoute r);  // "own land", "expedition", "trade"
	struct NomadAgeStep
	{
		int Age = -1;                      // index into NomadParams::Ages
		int Day = 0;
		std::string Route;                 // "own land", "expedition", "trade", "teaching (trade)", "the land" (a skill of the land)...
	};

	struct NomadParams
	{
		uint64_t Seed = 1;
		int Bands = 8;
		int PlayerBand = 0;                // the band the player orders (-1: none, all decide by themselves)
		float StartPopulation = 25.0f;
		float StartSpacing = 9000.0f;      // metres between the first camps
		float SightRadius = 2500.0f;       // metres a band sees around itself
		float WalkPerDay = 14000.0f;       // metres a day over open flat land (Travel 1)
		float ForageRadius = 4000.0f;      // metres a camped band ranges to gather (a moving one hunts along its way: a third of it)
		float SettledRadius = 3000.0f;     // metres of the land a village works (and EvaluateSite looks at)
		float CarryDays = 8.0f;            // days of food a moving band carries
		float CampStoreDays = 45.0f;       // days of food a band can lay up in a camp (more in the cold)
		float VillageStoreDays = 400.0f;   // in a village (pits and jars)
		float StoreDecay = 0.006f;         // part of the store that spoils a day (half in the frost)
		float GranaryDecay = 0.0015f;      // the same in a village's granary (dry grain in pits and jars)
		float BirthRate = 0.045f, DeathRate = 0.022f;   // a year, with full bellies
		float Starvation = 0.9f;           // extra deaths a year with nothing to eat
		float Cold = 0.4f;                 // extra deaths a year with no fire in the hardest cold (more on the move, less in a village)
		float PreyFloor = 0.45f;           // part of a cell's most game and fish that hunting leaves
		float CampDays = 18.0f;            // days a band stays in a camp while the land around feeds it (it stays the winter)
		float MoveRange = 18000.0f;        // metres it looks for its next camp
		float LearnDays = 45.0f;           // days camped by a material (or by fishing water) to learn its technique (fewer where there is much of it)
		float SettleScore = 0.66f;         // a band settles on a site at least this good it knows...
		float SettleAfterDays = 540.0f;    // ...after wandering this long (or sooner, on a site of SettleScore + 0.1), once it knows tillage
		float FieldYield = 900.0f;         // person-days a hectare of field gives a year at fertility 1 (harvest in late summer)
		float FieldsPerPerson = 0.6f;      // hectares of field a village works per person
		float ClearPerDay = 0.004f;        // hectares a person clears in a day of spring
		// H5: the peoples between them. Bands that meet trade (and grow friendlier, and learn from each other) or fight (when hunger
		// presses and they are not friends); villages at peace within RouteRange of each other open a road and trade along it every
		// TradeEvery days; friends become allies, enemies go to war (and raid each other); a village that goes hungry long loses some of its
		// people to banditry, and the bandits raid whoever they find.
		float TradeChance = 0.05f;         // a day, two fed bands that meet and are not enemies
		float FightChance = 0.03f;         // a day, two bands that meet, one of them hungry, not friends
		float RouteRange = 25000.0f;       // metres between two villages that open a road
		int TradeEvery = 30;               // days between two trades along a road (and between two raids in a war)
		float AllianceAt = 0.6f, WarAt = -0.6f;   // relations (-1..1) that make allies and enemies
		float RoadSpeed = 0.55f;           // a road's cost of crossing a cell, against the ground's (at full wear)
		int BanditAfterDays = 60;          // days hungry (fed below 0.6) before some of a village take to banditry
		float BanditShare = 0.15f;         // of its people
		float RaidChance = 0.1f;           // a day, bandits that are near a band or a village with stores
		int BanditYears = 2;               // bandits disperse after so long
		// A village that outgrows itself sends some of its people to found a daughter village (the way farming spread): after the harvest,
		// past FissionAt people, FissionShare of them go to the best free site within FissionRange.
		float FissionAt = 90.0f;
		float FissionShare = 0.35f;
		float FissionRange = 9000.0f;
		// A village grows in place (VillageGrowth): every year after the harvest it widens the land it works by GrowPerYear x SettledRadius, to
		// GrowMost x SettledRadius, while it needs land (its fields fill what it has, or it goes hungry), its life is good enough (GrowQuality;
		// grow: a tenth less) and no other village's land is in the way. Good life keeps its people: it splits past FissionAt x (1 + StayBonus x
		// quality) people (split: FissionAt). Its specialists are SpecialistsMost of its people at best (quality 1, SpecialistsFull people) and
		// add SpecialistYield of the fields' yield and of the pace of learning at most.
		float GrowPerYear = 0.12f;
		float GrowMost = 2.0f;
		float GrowQuality = 0.55f;
		float StayBonus = 1.5f;
		float SpecialistsMost = 0.5f;
		float SpecialistsFull = 150.0f;
		float SpecialistYield = 0.6f;
		float QuarrelChance = 0.05f;       // each TradeEvery days, of a quarrel between two villages within RouteRange that are not allies
		float Rivalry = 0.12f;             // each TradeEvery days, what two villages lose to each other when their lands overlap fully
		// 2026-12-16: the ages of the material (NomadAge). Empty: the seven skills alone, smelting from copper within a kilometre of the
		// village (as before). The units of ore are loads (what one person carries back, some 25 kg).
		std::vector<NomadAge> Ages;
		// days of study (with ore at hand) to work out an age's technology, times its complexity (smelting 0.6: some ten years of trying of a
		// village's smiths, fewer with more of them: Specialists); a lesson of a people that knows it (Exchange, at most one every LessonEvery
		// days) brings a share of it, but the last day is the village's own
		float AgeStudyDays = 6000.0f;
		float Lesson = 0.15f;
		int LessonEvery = 180;
		float StudyOre = 0.03f;            // loads of each of the age's materials a day of study uses
		// people to spare as craftsmen an age asks, times its place in the ladder (stone 0, clay 1, copper 2, bronze 3: copper asks six, which a
		// village of some fifty-five that lives well has)
		float SpecialistsPerAge = 3.0f;
		float OreWant = 8.0f;              // loads of a material it needs a village wants at hand
		float OreUpkeep = 0.0004f;         // loads a person-day a village of a studied age wears out (its tools)
		float DigPerDay = 0.4f;            // loads a village of 30 digs a day from its own land, spring to autumn, while it (or a road's partner) wants it
		// An expedition: once a year, at the end of spring, a village sends a party to the nearest deposit it has seen of a material it wants
		// and its land lacks, if it lies within ExpeditionDays of walking, one way (a party of the dry season is back well before the harvest:
		// two days out, four digging, two back). The party is a tenth of the village (4 to 10), eats from its stores on the way, may lose someone
		// (ExpeditionRisk a person-day away) and brings back a load each.
		float ExpeditionDays = 1.5f;
		float ExpeditionDig = 4.0f;
		float ExpeditionRisk = 0.004f;
		float TradeOre = 3.0f;             // loads at most in one trade
		float OrePrice = 6.0f;             // person-days of food a load is paid with (when the buyer has them)
		// EvaluateSite: what a deposit of an age's material adds to a site, for a band that knows pottery (it has fired clay and knows what the
		// green stones are): the whole of it within the land the village works, half of it (less the farther) for a deposit the band has seen within an
		// expedition's reach. 0.04 of a total of 1 wins over an equivalent site (sites a band compares differ by a few hundredths), but not over a
		// quarter less fresh water (0.17 x 0.25) or a fifth less food (0.22 x 0.2).
		float MetalSite = 0.04f;
		float AgeYield = 0.08f;            // each studied age known: its fields yield and its people clear this much more, and it fights a tenth harder
		// The player's band with no order (Auto) settles by itself like the others' (false: it waits for the player's settle).
		bool PlayerSettlesAuto = true;
	};

	// A road between two villages (H5): the cells of its way and how worn it is.
	struct NomadRoute
	{
		int A = -1, B = -1;                // band ids
		std::vector<uint32_t> Cells;       // plan/summary cell indices, from A to B
		float Length = 0.0f;               // km
		int Opened = 0, Trades = 0;
		std::array<float, kNomadGoodCount> Goods{};   // what has moved along it, by kind (food in person-days, knowledge in lessons, materials in loads)
	};

	struct Band
	{
		int Id = 0;
		std::string Name;
		bool Player = false;
		BandState State = BandState::Camped;
		BandOrder Order;
		glm::vec2 Position{ 0.0f };        // world metres
		glm::vec2 Destination{ 0.0f };     // where it is walking (Moving): the end of Path
		std::vector<glm::vec2> Path;       // the way there, cell to cell around the water (what is left of it)
		bool Settling = false;             // it settles when it reaches Destination
		bool Wintering = false;            // it stays in this camp until the spring
		bool Detailed = false;             // simulated in full on its local map (SettleBridge.h): this world only keeps its numbers
		bool Bandit = false;               // H5: bandits (from the village Origin): they never settle and raid who they find
		int Origin = -1;
		int HungryDays = 0;                // days in a row fed below 0.6 (a village's: banditry)
		int Trades = 0, Fights = 0, Raids = 0;
		int Since = 0;                     // the day it took to banditry
		int LastTarget = -1, LastRaidDay = -1000;
		float Population = 0.0f, Stores = 0.0f;
		float Satisfaction = 1.0f;         // running mean of eaten over needed (about a week)
		float YearSatisfaction = 1.0f;
		float Cold = 0.0f;                 // running mean of the harm the cold does it (0 warm .. 1.5 a hard winter with no fire, on the move)
		float Walked = 0.0f;               // km
		int Camps = 0, CampDays = 0;       // camps made; days in the present one
		int SettledDay = -1, Died = -1;
		SiteScore Site;                    // of its village (Settled)
		glm::vec2 BestSite{ 0.0f };        // the best place to settle it has seen
		float BestScore = 0.0f;
		MaterialMask Seen = 0;             // materials it has seen
		uint32_t Skills = 0;               // BandSkill bits
		std::array<float, kBandSkillCount> Study{};   // days towards each skill
		float Fields = 0.0f;               // hectares (Settled)
		// A village that grows in place (Grow): the land it works (metres; 0 = NomadParams::SettledRadius), how good life is there (0..1, each
		// year: fed, warm, at peace, what it knows) and the share of its people who are specialists (none but in a big village that lives well:
		// they make its fields and its learning worth more). Its rule for growing.
		float Radius = 0.0f;
		float Quality = 0.5f;
		float Specialists = 0.0f;
		VillageGrowth Growth = VillageGrowth::Auto;
		float Harvests = 0.0f;             // person-days harvested, all together
		float ExploredKm2 = 0.0f;
		std::vector<glm::vec2> Trail;      // where it slept, a point a day it moved (the last few thousand)
		std::vector<int> TrailDay;         // the day of each point of Trail (the map fades the old ones)
		// The ages of the material (NomadParams::Ages)
		uint32_t AgeTechs = 0;             // bit per age: its technology known
		std::vector<float> AgeStudy, AgeTaught;   // days of study towards each age, and of them what teachers gave
		std::vector<int> LastLesson;       // the day of the last lesson of each age
		std::vector<NomadAgeStep> Steps;   // each age reached: when and how
		std::array<float, kWorldMaterialCount> Goods{};   // loads at hand of each material (ores dug, brought, bought)
		std::array<std::array<float, kOreRouteCount>, kWorldMaterialCount> OreBy{};   // loads got of each material, by how
		MaterialMask Land = 0;             // the materials within the land the village works
		std::array<float, kNomadGoodCount> Given{}, Got{};   // the ledger of what it gave and got from others
		int Expeditions = 0, ExpeditionDead = 0;
		glm::vec2 LastExpedition{ 0.0f };  // where its last expedition dug (the map draws the line)
		int LastExpeditionDay = -1;
		std::vector<glm::vec2> CampSites;
		bool Alive() const { return Died < 0; }
		bool Knows(BandSkill s) const { return (Skills & (1u << static_cast<unsigned>(s))) != 0; }
		bool KnowsAge(int age) const { return age >= 0 && age < 32 && (AgeTechs & (1u << static_cast<unsigned>(age))) != 0; }
	};

	struct NomadEvent
	{
		int Day = 0, Band = -1;
		std::string Text;                  // English (logs, tests)
	};

	class NomadWorld
	{
	public:
		NomadWorld(const WorldSummary& world, const NomadParams& params);

		void Step();                       // one day
		void RunDays(int days);
		int Day() const { return m_Day; }
		int Season() const;                // 0 spring .. 3 winter
		float Years() const { return static_cast<float>(m_Day) / 365.0f; }

		const std::vector<Band>& Bands() const { return m_Bands; }
		const Band* Find(int id) const;
		// The player's orders (or any band's, the tests'); false if there is no such band or it is settled already.
		bool Order(int band, const BandOrder& order);
		// The level of detail (SettleBridge.h): a detailed band is simulated in full elsewhere; here it neither gathers nor lives, it only
		// stands where it is (other bands see it, are crowded by it, meet it) with the numbers the full simulation sends back.
		bool SetDetailed(int band, bool detailed);
		bool SyncDetailed(int band, float population, float storeDays, float fields);
		// 2026-12-16: a band comes to know a technology of the tree from outside (the clan played in full brings back what it learnt: `nomads back`;
		// the tests): a skill's or an age's (with the ages below it that are skills of the land). False if the band or the technology is not
		// modelled here, or it knew it already.
		bool Know(int band, const std::string& tech, const std::string& how = "its clan");
		// How good a place is to settle (the same score the bands use), for band `self` (its own camp does not crowd it). The metal of the
		// ages counts for the band `knower` (by default `self`): what it knows and the deposits it has seen (NomadParams::MetalSite).
		SiteScore EvaluateSite(glm::vec2 position, int self = -1, int knower = -2) const;
		// The ages of the material: the index of a band's age in NomadParams::Ages (-1: none, or no ladder), its id ("copper"; "-"), whether it
		// knows a technology of the tree (a skill's or an age's), and how far its village is from the nearest deposit of a material (metres;
		// a large number when the world has none).
		int AgeOf(const Band& b) const;
		std::string AgeName(const Band& b) const;
		bool KnowsTech(const Band& b, const std::string& tech) const;
		float DepositDistance(glm::vec2 p, WorldMaterial m) const;
		const NomadParams& Params() const { return m_Params; }
		bool Explored(int band, uint32_t i, uint32_t j) const;
		// H5: what two bands are to each other (-1 enemies .. 1 friends; 0 strangers), allies and wars, the roads and their wear.
		float Relation(int a, int b) const;
		bool Allied(int a, int b) const { return Relation(a, b) >= m_Params.AllianceAt; }
		// Step 5 of docs/SIGUIENTES_PASOS.md: what the player's band (or any) says to another. "ally": an offer of alliance, taken when the other
		// already likes it (a relation of 0.2 or more and no war): they are allies; refused, it is a gesture that warms them a little. "peace": at
		// war, the other makes peace unless it is much the stronger (half again as many people): refused, the war goes on. "war": declared, it is
		// war at once (the raids of Peoples follow). The answer (English: the console, the tests); "" when there is no such pair.
		std::string Propose(int from, int to, const std::string& what);
		// A village's rule for growing (the player's for its own, the tests'); false if there is no such band alive.
		bool SetGrowth(int band, VillageGrowth growth);
		float VillageRadius(const Band& b) const { return b.Radius > 0.0f ? b.Radius : m_Params.SettledRadius; }
		bool AtWar(int a, int b) const { return Relation(a, b) <= m_Params.WarAt; }
		const std::vector<NomadRoute>& Routes() const { return m_Routes; }
		float RoadAt(uint32_t i, uint32_t j) const { return i < m_N && j < m_N ? m_Road[Index(i, j)] : 0.0f; }
		const std::vector<NomadEvent>& Events() const { return m_Events; }
		const WorldSummary& World() const { return m_World; }

		std::string ReportMarkdown() const;   // Spanish (people read it)
		std::string StatusText() const;       // English, one line per band (the console, the tests)
		uint64_t Hash() const;

	private:
		struct Stock { float Plants = 0, Game = 0, Fish = 0; };
		struct Offset { int Di, Dj; float Distance; };
		struct Candidate { int Band; glm::vec2 Position; float Score = 0.0f; SiteScore Site; };

		void Place();
		Stock Full(const SummaryCell& c, int season) const;
		void Regrow();
		void Think();                         // phase 1: every band's options, in parallel
		void Act(Band& b);                    // phase 2: one band, in order
		void Walk(Band& b);
		// Sets the band walking to `to` around the water (an A* over the cells, at the cost of crossing them); if `to` cannot be reached,
		// to the nearest place it can. False if there is nowhere to go (it is there already).
		bool SetOff(Band& b, glm::vec2 to);
		bool FindPath(glm::vec2 from, glm::vec2 to, std::vector<glm::vec2>& out) const;
		void Gather(Band& b, float radius);
		void Live(Band& b);
		void Learn(Band& b);
		void Farm(Band& b);
		void Reveal(Band& b, glm::vec2 at);
		void MakeCamp(Band& b);
		void SettleHere(Band& b);
		void Meet();
		// H5
		void Relate(int a, int b, float change);
		void Encounter(Band& x, Band& y);
		void Peoples();                       // every TradeEvery days: roads, trade along them, alliances and wars, raids
		void Banditry();
		void Fission();
		void Grow();                          // every year, before Fission: quality, specialists and the land of each village
		bool Fight(Band& attacker, Band& defender, const char* what);
		void Exchange(Band& x, Band& y, float warmth, std::array<float, kNomadGoodCount>* moved = nullptr);
		float TravelAt(const SummaryCell& c, size_t index) const;
		void Log(int band, const std::string& text);
		bool CellAt(glm::vec2 p, uint32_t& i, uint32_t& j) const;
		const SummaryCell* CellPtr(glm::vec2 p) const;
		float Unexplored(const Band& b, glm::vec2 p, float radius) const;   // 0..1
		float FoodNow(glm::vec2 p, float radius) const;                     // person-days standing within radius
		// The ages of the material (NomadParams::Ages)
		void BuildDeposits();                 // the nearest deposit of each material, for every cell (m_Deposit*)
		void UpdateLand(Band& b);             // Band::Land
		MaterialMask Wanted(const Band& b) const;   // the materials it needs at hand: its next age's (once it could study it) and its ages' upkeep
		bool CanStudy(const Band& b, int age) const;
		void StudyAges(Band& b);              // a day of a village: dig, wear its tools, study
		void Expedition(Band& b);             // once a year
		void AgeLearned(Band& b, int age, const std::string& route);
		void SkillAges(Band& b, const std::string& route);   // the ages that are a skill of the land, once the skill is known
		bool StudiedSkill(BandSkill s) const;  // a skill the ladder works out in a village (smelting), not one learnt from the land
		int StudiedAgesKnown(const Band& b) const;
		float StudyDays(const NomadAge& a) const;
		void Teach(const Band& from, Band& to);   // the ages' technologies, in Exchange
		void TradeGoods(Band& x, Band& y, std::array<float, kNomadGoodCount>* moved);
		float CampScore(const Band& b, glm::vec2 p, bool wintering) const;
		size_t Index(uint32_t i, uint32_t j) const { return static_cast<size_t>(j) * m_N + i; }

		const WorldSummary& m_World;
		NomadParams m_Params;
		uint32_t m_N = 0;
		float m_Cell = 256.0f;
		int m_Day = 0;
		std::vector<Stock> m_Stocks;
		std::vector<Offset> m_Offsets;        // by distance, out to the largest radius
		std::vector<Band> m_Bands;
		std::vector<std::vector<uint8_t>> m_Explored;   // by band, N * N
		std::vector<Candidate> m_Candidates;  // this day's (Think)
		std::vector<int> m_Pick;              // by band: the candidate it chose this day (-1 none)
		std::vector<uint8_t> m_Planning;      // by band: whether it looks for a new place this day
		std::map<uint64_t, float> m_Relations;   // by pair of ids (low << 32 | high); a pair that has met is here
		std::vector<NomadRoute> m_Routes;
		std::vector<float> m_Road;            // N * N: 0..1 wear of the roads
		std::vector<NomadEvent> m_Events;
		std::vector<std::vector<uint32_t>> m_Deposit;   // by material: the cell of the nearest deposit of it, for every cell (empty: none in the world)
	};
}
