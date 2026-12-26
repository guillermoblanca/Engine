#pragma once
#include "Day.h"
#include "Elements.h"
#include "Hours.h"
#include "Carpentry.h"
#include "Fishing.h"
#include "Rides.h"
#include "Rounds.h"
#include "Clay.h"
#include "Village.h"
#include "Elders.h"
#include "MineData.h"
#include <array>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

// La isla que se hace sola: the game's content, read from assets/data/incremental/*.json (GDD section 11). CPU only, no window: the tests and the
// headless economy simulation read it as the game does. Adding a machine or changing a cost is editing JSON, never C++.
namespace GB::Incremental
{
	// Level design v2 (diseno-nivel-isla.md): the island is a climb. Every position is in the plan's metres [x, y] (isla-v2-cenital.png);
	// the engine's world is X = x, Z = -y (PlanToWorld).
	struct Zone
	{
		std::string Id, Opens;            // Opens: the hito whose work or the goal whose building opens it ("" = open from the start)
		glm::vec2 Center{ 0.0f }, Radii{ 1.0f };
		float Rotation = 0.0f;             // degrees
		float Height = 0.0f, Height2 = 0.0f;   // a shelf at Height; a slope from Height to Height2 along Axis when Sloped
		bool Sloped = false;
		float Axis = 90.0f;                // degrees from +x toward +y
		float Edge = 2.0f;                 // metres over which it meets the ground round it (<= 2: a cliff the player cannot climb)
		bool Beach = false, Island = false;
		// shape "rect": a terrace (plan-isla-referencia phase 1): a rounded rectangle of half sizes Radii and corner radius Corner, laid over
		// the shelves of the ellipses as a flat platform whose rim is a wall Edge metres wide (or a ramp when Sloped)
		bool Rect = false;
		float Corner = 0.0f;
		float Rough = 1.0f;                // how much of the ground's small unevenness it keeps (a paved terrace little)
		float Shoal = 1.0f;                // a beach: how much of the wide sandy shelf it lays off its shore (less: a deeper, bluer bay)
		// metres inside its outline (negative outside): exact for a rect, about for an ellipse
		float Inside(glm::vec2 p) const;
		// 0 inside, otherwise the metres (about) outside its outline
		float Outside(glm::vec2 p) const;
		// its height at p (the slope extends past the ellipse at the edge's value)
		float HeightAt(glm::vec2 p) const;
	};

	struct PathPoint
	{
		glm::vec2 At{ 0.0f };
		float Height = 0.0f;
	};

	struct Path
	{
		std::string Id;
		std::vector<PathPoint> Points;
		float Width = 0.0f;   // metres (map v3: the main paths 3.5-4, the branches 2.5-3); 0 = the island's pathWidth
		std::string Opens;    // the hito or goal whose pass closes it until then ("" open): the automatons do not walk it before
		float Shoulder = 0.0f;   // a look's: metres over which the ground meets it (a bank or a wall by its side); 0 = the island's pathShoulder
		float Length() const;
	};

	// A cave mouth (closed until its hito) or a hito's pass (closed by rubble until bought).
	struct Feature
	{
		std::string Id, Opens, Resource;
		glm::vec2 At{ 0.0f };
		float Height = 0.0f;              // caves: the mouth's floor
		float Facing = 0.0f;              // degrees from +x toward +y
		int Steps = 0;                    // passes: the log steps its hito's work lays along the path through it
		float StepSpacing = 0.9f;         // metres between them
	};

	struct IslandDesc
	{
		unsigned Seed = 1;
		float Size = 236.0f;          // metres per side of the heightmap
		glm::vec2 Center{ 0.0f };     // plan point at the heightmap's centre
		unsigned Resolution = 473;    // samples per side
		float SeaLevel = 0.0f, SeaFloor = -7.0f;
		std::vector<glm::vec2> Coast;  // the outline (plan)
		float CoastWander = 1.5f;     // metres the outline wanders
		float Cliff = 2.5f;           // metres over which a cliff coast falls into the sea
		// a look's too: crags over the ground nothing uses (Look.h, LookKeeps): up to CragHeight metres at the back of the island, less by the
		// cove, away from the paths, the terraces, the stream, the beaches and every circle of CragKeeps (plan x, y, radius). 0 = none
		float CragHeight = 0.0f;
		std::vector<glm::vec3> CragKeeps;
		struct CragBlock { glm::vec2 At{ 0.0f }, Half{ 1.0f }; float Height = 8.0f; };   // plan metres; one wall about Height tall
		std::vector<CragBlock> CragBlocks;   // cliffs set by hand, on a terrace too (never on a path nor in a circle of CragKeeps)
		std::set<std::string> CragFree;   // zones walked all over (the forests): no crag in them
		std::set<std::string> Litter;     // zones under pines: a carpet of fallen needles (the dry mud layer: the forest one is painted as canopy) in the place of most of the meadow
		std::vector<Zone> LitterPatches;  // (a look's: the same, on ellipses of its own)
		std::vector<Zone> Trodden;        // (a look's: ellipses of bare earth, as the paths', that the work of a yard has worn, ragged at the rim)
		std::vector<glm::vec3> TroddenTint;   // (the colour of each one's earth, times the paths': a quarry's pale dust)
		// a look's: the hillside comes up to the paths instead of leaving them on a bank of their own: how steep it falls away from their edge
		// (rise over run, 0 = the bank of PathShoulder alone). Not in the circles of PathBedKeeps (plan x, y, radius), the stream nor the sea's edge
		float PathBed = 0.0f;
		std::vector<glm::vec3> PathBedKeeps;
		float Seabed = 0.0f;   // 0..1: how much of the sea's bed is stones (the gravel layer), in patches; 0 = all sand
		bool RaggedCoast = false;     // a look's (Look.h), not island.json's: the cliff coasts notched and stepped, only ever outward
		float BeachWidth = 9.0f;      // the same for the beaches of the zones with Beach
		float SandRise = 1.1f;        // ground: metres over the sea that are still beach
		float RockSlope = 0.3f;       // ground: 1 - normal.y from which it is bare limestone
		float RockPatches = 0.12f;    // ground: share of the dry ground where limestone shows
		std::map<std::string, std::array<float, 3>> Tint;   // ground: layer ("sand", "dry", "rock", "path") -> colour multiplier
		std::array<float, 3> SeaShallow{ 0.028f, 0.392f, 0.352f }, SeaDeep{ 0.007f, 0.117f, 0.254f };
		float SeaClarity = 1.8f;
		std::vector<Zone> Zones;
		std::vector<Path> Paths;
		float PathWidth = 3.0f, PathShoulder = 2.5f, MaxGrade = 0.2f;
		std::vector<glm::vec2> Stream;
		float StreamWidth = 1.6f, StreamDepth = 0.7f;
		// a look's (Look.h): the stream with its water: the axis (plan), the water's level and its half-width. Its bed and banks are carved to it in
		// the place of Stream's channel; where a point lies kWaterfall or more under the one before, the water falls. Empty = the dry channel
		struct WaterPoint { glm::vec2 At{ 0.0f }; float Level = 0.0f, Half = 0.8f; };
		static constexpr float kWaterfall = 0.5f;
		std::vector<WaterPoint> StreamWater;
		// the log flume's line (plan points from its mouth's spout along the stream to the water saw): geography, so the island owns it; when
		// set it replaces hands.json flume.line
		std::vector<glm::vec2> FlumeLine;
		// the lines of the chutes that run down to another zone (T2 serreria -> dock, T3 quarry -> dock; mapa-isla-v3.md 5): by the chute's
		// element, plan points from its mouth to its end. A chute without a line runs straight from its mouth to the log pile (T1)
		std::map<std::string, std::vector<glm::vec2>> ChuteLines;
		std::vector<Feature> Caves, Passes;
		float SpawnX = 0.0f, SpawnY = 0.0f, SpawnYaw = 0.0f;   // plan; yaw in degrees, 0 = looking up the island (+y)
		glm::vec2 Showroom{ 0.0f };   // a flat plan point where --element lines its elements up

		const Zone* FindZone(const std::string& id) const;
		float WidthOf(const Path& path) const { return path.Width > 0.0f ? path.Width : PathWidth; }
		float WidestPath() const;
	};

	inline glm::vec2 PlanToWorld(glm::vec2 p) { return { p.x, -p.y }; }
	inline glm::vec2 WorldToPlan(float x, float z) { return { x, -z }; }

	struct Age
	{
		std::string Id, MaterialAge, Resource, Goal, Hito;   // Hito: the age's big purchase (economy.json hitos)
		int GoalCost = 0;
	};

	struct Goal
	{
		std::string Id, Resource, Unlocks;
		int Amount = 0;
		std::string Replaces;   // an element standing on the goal's spot that the built one replaces (the house of branches -> of planks)
		bool Placed = false;    // bought with its price and placed by the player (the workbench), not delivered at stakes
		std::string Follows;    // a goal whose site stands beside that placed one, wherever it goes
		std::string Hito;       // a hito whose work must be done first: the goal is played after it, its site may stand in a zone it opens
		// the materials it takes besides its coins (the house's phases: stone; economia-progresion-v3.md 7.1): delivered in parts at its site,
		// the coins paid whole once they are all in ("cost": { "coin": 9000, "stone": 60 })
		std::map<std::string, int> Materials;
		std::vector<std::string> Gives;   // the tools it gives when built (house F4: the pick, free with the phase)
		// what it raises for the automatons once built (house F3: battery 240 s, chargerSlots 6, botAxe 4); the largest of the goals built counts
		std::map<std::string, float> Provides;
		// the first stretch's open order (the director 2026-12-26): After: the goal built before this one is offered; Work: one of the works the
		// player chooses among; Works: how many of those must stand first (a house: any of them); Trade: the trade whose path it is
		std::string After, Trade;
		bool Work = false;
		int Works = 0;
		std::string Held;       // a save from before this house asked for works has it open if that goal stood in it
		std::string Since;      // a save from before this goal existed has it built once that goal is (it already had what this one opens now)
		std::vector<std::string> Later;   // what it opens that is not in the game yet (English keys of lang/es.json): "comes later"
	};

	// A milestone (instrucciones 2026-12-18 section 4): bought with the age's product, its work opens a pass of the climb.
	struct Hito
	{
		std::string Id, Age;
		std::map<std::string, int> Cost;
		std::string After;          // the goal that must be built before it is offered ("" = not in this version yet)
		std::vector<std::string> Takes;   // the wares it takes at their price x Pays instead of its coins (hito 1: planks, dressed stone)
		float Pays = 1.0f;
		float WorkSeconds = 0.0f;   // its work, once paid, before its zones open
	};

	struct Economy
	{
		float RepeatCostGrowth = 1.12f;
		std::vector<std::pair<int, float>> Milestones;   // count -> factor
		float SpeedFactor = 1.5f, SpeedCostFactor = 4.0f;
		int SpeedMaxLevel = 5;
		float OfflineMaxHours = 8.0f, OfflineRate = 0.6f;
		float AutosaveSeconds = 30.0f;
		// the one load (propuesta-piedra-y-tala.md 2b): the arms take CarryCapacity of weight; a resource without a weight is never carried
		int CarryCapacity = 6;
		std::map<std::string, int> CarryWeight;
		// the sell box (propuesta-bucle-monedas.md 1): coins for wood from the first minute
		std::string SaleElement;
		std::map<std::string, int> SalePrices;   // resource -> coins each
		int SalePlanks = 5;                      // planks sold from the pile by one use of the box
		struct SaleItem { std::string Resource; int PerUse = 0; };   // PerUse 0 = all
		std::vector<SaleItem> SaleItems;         // what the box takes with empty arms, in order
		// other sale points (the sawmill's stall, mapa-isla-v3.md 5): open once their After goal is built, they sell what is carried there
		// A stall with a Cost is a small box: set up once by the player where it stands; it pays Pays of the box's price, or Prices for what it names.
		struct Stall
		{
			std::string Element, After;
			std::map<std::string, int> Cost, Prices;
			float Pays = 1.0f;
			std::string Opened;
		};
		std::vector<Stall> Stalls;
		const Stall* FindStall(const std::string& element) const
		{
			for (const Stall& st : Stalls) if (st.Element == element) return &st;
			return nullptr;
		}
		std::vector<Goal> Goals;
		// the works that are no goal of their own (the director 2026-12-26): things bought where each belongs that count, once After is there, among
		// those a house asks for. Kind: tool, bots, post, stall, kiln, claywork, zip, mine, wheel; Target: its id there; Opens: what it gives
		struct Linked
		{
			std::string Id, Kind, Target, After, Trade, Opens;
			bool OfLook() const { return Kind == "kiln" || Kind == "claywork" || Kind == "zip"; }   // (only there with a look that has it)
		};
		std::vector<Linked> Works;
		// the player's trade (the director 2026-12-26): its branches of the tree and, with Bots, the automatons cost Discount less. One at a
		// time, changed once a day; it closes nothing and makes nothing dearer
		struct Trade { std::string Id; std::vector<std::string> Branches; bool Bots = false; float BotSpeed = 1.0f; };   // BotSpeed: the automatons walk and work so much faster
		std::vector<Trade> Trades;
		float TradeDiscount = 0.0f;
		std::string TradeAfter;   // the goal that opens the choice
		const Trade* FindTrade(const std::string& id) const { for (const Trade& t : Trades) if (t.Id == id) return &t; return nullptr; }
		const Goal* FindGoal(const std::string& id) const;
		std::vector<Hito> Hitos;
		// the key purchases in the order they are played and their price (economia-progresion-v3.md 2.2): the goals, tools and hitos cost what
		// their entry says; Reserved: an id of a later block (the house phases, the chutes T2 and T3), not in the game yet
		struct CurveEntry { std::string Id; double Coin = 0.0; bool Reserved = false; };
		std::vector<CurveEntry> KeyCurve;
		// the steps list on the left (propuesta-progresion 3): what to do next, in order. Kind: carry, earned, perks, felled, crafted (a count of
		// Target or of the kind, up to Amount), goal (Target built), hito (Target open), tool (Target made). At: the element marked in the world.
		struct Step { std::string Id, Kind, Target, At, Text, Opens; int Amount = 0; };
		std::vector<Step> Steps;
		// the automatons by trade (economia-progresion-v3.md 5): the n-th unit (0-based) of a trade costs Cost x BotGrowth^n; After: the goal that
		// opens the trade; CapStat: the tree's stat that raises its cap (Hands::BotCap at the start); Element: what is drawn
		// opens the trade; Cap: a fixed cap (the sawyer: one bench, one sawyer; the director 2026-12-22), else Hands::BotCap and CapStat
		struct BotKind { std::string Id, After, CapStat, Element; double Cost = 0.0; int Cap = 0; };
		std::vector<BotKind> BotKinds;
		double BotGrowth = 1.9;
		const BotKind* FindBotKind(const std::string& id) const;
		// the small chargers bought by the works (the director 2026-12-22): a PostElement placed in Zone, bought for Cost once After is there,
		// with Slots places (PostSpots, local metres; the queue at PostQueueAt) for the trades in Kinds. A bot goes to the nearest free charger.
		struct BotPost { std::string Id, Zone, After; double Cost = 0.0; int Slots = 2; std::vector<std::string> Kinds; };
		std::vector<BotPost> BotPosts;
		std::string PostElement = "bot_post";
		std::vector<glm::vec2> PostSpots;
		glm::vec2 PostQueueAt{ 0.0f, 2.0f };

		// Cost of the n-th unit (1-based) of a repeatable machine: base * growth^(n-1), rounded (GDD 6.1).
		int RepeatCost(int base, int n) const;
	};

	struct Machine
	{
		std::string Id, Age, Removes;
		int Layer = 1;
		bool Repeatable = false;
		std::map<std::string, int> Cost;
	};

	struct StationStep
	{
		std::string Id;
		float Seconds = 0.0f;
	};

	struct Station
	{
		std::string Id, Age, Output;
		std::vector<StationStep> Steps;
	};

	// hands.json (sistema-golpes.md): the strike model, the tools, what can be struck, planting, cutting and the hand perks.
	// What a tool is remade of at its bench (hands.json tools tiers): its damage x Damage, its gesture x Gesture, another model in the hand.
	struct ToolTier
	{
		std::string Id, After, Element;      // After: the goal or hito it waits for
		std::map<std::string, int> Cost;     // coins, and materials from the arms or the stock
		float Damage = 1.0f, Gesture = 1.0f;
	};

	// What the right button does with a tool (hands.json tools gesture; Skills.cpp): Charge: held up to Seconds, let go it strikes up to x Power; Pry:
	// after Count strikes on the same rock or vein its crack is open, and prying it strikes x Power; Sway: the saw pushed with one button and pulled
	// with the other, each stroke in turn adding up to x Power after Count of them.
	struct ToolGesture
	{
		enum class Kind { None, Charge, Pry, Sway } What = Kind::None;
		float Seconds = 1.0f, Power = 1.0f;
		int Count = 1;
	};

	// A power of the player's own, with a key and a wait (hands.json skills; Skills.cpp).
	struct SkillDef
	{
		std::string Id, After;
		float Cooldown = 60.0f, Seconds = 0.0f, Power = 1.0f, Radius = 0.0f;
	};

	struct Tool
	{
		std::string Id, Element, CraftAt;   // Element: what is held in the hand ("" = the bare hands); CraftAt: the station it is made at
		std::string After;                   // the goal that must be built before it can be made ("" none)
		// fell or saw: any tool strikes anything; a saw, while active, also cuts lying logs into planks; reap: a sickle; fish: the rod, that strikes
		// nothing; light: the hand lantern, that takes no slot (Game::HandLight)
		std::string Role = "fell";
		float ReapBeds = 0.0f, ReapTufts = 0.0f;   // a sickle: metres round what it cuts within which the ripe beds and the grass go with it
		int ReapExtra = 0;                   // and what each bed gives more
		float Damage = 1.0f;
		float Interval = 0.0f;               // seconds per strike (0 = hitSeconds)
		std::map<std::string, int> CraftCost;
		std::string TierAt;                  // the station that remakes it ("" CraftAt)
		std::vector<ToolTier> Tiers;
		ToolGesture Gesture;
		std::map<std::string, float> Mult;   // material -> x its damage (economia-progresion-v3.md 3: the axe x4 on wood, the pick x5 on stone)
		float MultOn(const std::string& material) const
		{
			const auto it = Mult.find(material);
			return it == Mult.end() ? 1.0f : it->second;
		}
	};

	struct NodeRule
	{
		std::string After;                  // the goal or hito that opens it ("" from the start)
		std::string Element, Material;      // Material: the sound and the chips ("wood", "stone", "clay", "metal")
		float Health = 1.0f;
		std::map<std::string, int> Yield;
		bool Plant = false, Respawn = false;   // Plant: a tree (falls, its logs lie, grows back alone); Respawn: a vein that keeps giving
		bool Tuft() const { return !Plant && !Respawn; }   // grass: cut to its stubble, it grows back alone
		// a tree grows back alone in RegrowSeconds from the bare stump: its stages' seconds (hands.json regrow shares x RegrowSeconds)
		float RegrowSeconds = 60.0f, StumpSeconds = 9.0f, SproutSeconds = 21.0f, YoungSeconds = 30.0f;
		// the damage left over pays (economia-progresion-v3.md 3): a tree felled by a strike of at least two of its full health gives OverflowPer
		// more logs for each whole health more, up to OverflowMax; OverflowContinuous: a vein gives a yield for each whole health a strike does
		int OverflowPer = 0, OverflowMax = 0;
		bool OverflowContinuous = false;
	};

	// A node of the upgrade tree (hands.json perks; economia-progresion-v3.md 4): one of the 13 branches, its levels and their price in coins.
	struct Perk
	{
		std::string Id, Branch, Resource = "coin";
		int Cost = 1;                        // level I
		float Growth = 0.0f;                 // each level costs this times the last (0 = costGrowth)
		int Levels = 5;
		std::string Requires;                // the node it waits for ("" none)
		int RequiresLevel = 1;
		int Merged = 1;             // the levels of a save of version 1 that make one of these
		std::string After;                   // the goal built or hito open it waits for ("" none)
		std::map<int, std::string> AfterLevels;   // from that level on (1-based) it also waits for that goal or hito
		std::map<std::string, float> Effects;     // per level (hands.json _perks: the stats)
	};

	// A branch of the tree and the group of the panel it is shown in (you, trade, bots).
	struct PerkBranch
	{
		std::string Id, Group;
	};

	struct Hands
	{
		float HitSeconds = 0.45f, CritMultiplier = 3.0f, Reach = 2.6f, FallSeconds = 1.3f;
		// Golpe a tiempo: a click within Window s of the swing's end strikes TimingMultiplier x, + StreakBonus for each in a row up to StreakCap
		float TimingWindow = 0.09f, TimingMultiplier = 2.0f, StreakBonus = 0.15f;
		int StreakCap = 2;
		// the log chute: logs dropped at its mouth reach the log pile after ChuteSeconds
		std::string ChuteElement;
		float ChuteSeconds = 7.0f;
		// luck (economia-progresion-v3.md 4): a fortune strike's x; a golden tree or load pays GoldenMultiplier x its box value in coins; a lucky
		// unit sold pays SaleLuckyMultiplier x, a jackpot unit SaleJackpotMultiplier x
		float FortuneMultiplier = 5.0f, GoldenMultiplier = 10.0f, SaleLuckyMultiplier = 2.0f, SaleJackpotMultiplier = 10.0f;
		// the automatons by trade (economia-progresion-v3.md 5; hands.json helpers): BotHome, the element of the station where they start and
		// recharge; they walk the island's paths at BotSpeed; a feller strikes BotDamage (x BotWood on wood) every BotInterval
		std::string BotHome = "bot_station";
		float BotSpeed = 2.0f, BotDamage = 0.7f, BotWood = 1.0f, BotInterval = 1.2f, BotReach = 1.2f;
		int BotCarry = 1;
		int BotCap = 2;   // automatons of each trade at the start (economia-progresion-v3.md 5; the tree raises it to 6)
		float BotBattery = 120.0f, BotRecharge = 15.0f;   // seconds of work, seconds at the charger
		int ChargerSlots = 3;                             // places at the charger (the house's F3 provides more)
		float SoloCarry = 0.25f;     // a feller without porters takes its logs up at this share of the porter's pace
		std::vector<std::string> BotWoods;   // the zones whose trees the fellers take first (the ones by the yard are left to the player); empty: any
		float PickSeconds = 2.0f;    // a porter takes a log
		float SawSeconds = 4.0f;     // a sawyer works a log
		int PlanksPerLoad = 3, StonesPerLoad = 3;   // a load of Cesta de mimbre in planks and stones (a log is one)
		int LyingWarn = 6;           // logs lying from the fellers over which the panel warns
		float BotWaitAfter = 2.0f;   // seconds with nothing to do before a bot walks to wait at its post or the station
		float BotWaitLook = 1.5f;    // waiting, it looks for work again every so many seconds
		std::vector<glm::vec2> ChargerSpots;        // local metres on the station (its +Z the front), in order
		glm::vec2 QueueAt{ 0.0f, 3.0f };            // where the queue waits (local)
		// the station's floor and its charging stands (the model inc_bot_station): the first StandSpots places stand on a StandSize stand
		// whose top is StandTop over the station's base, the rest on its floor (StationFloor); the app stands the bots on them
		float StationFloor = 0.2f, StandTop = 0.4f, StandSize = 0.8f;
		size_t StandSpots = 3;
		std::string LogPile = "log_pile", PlankPile = "plank_pile";   // the sawmill's piles (elements) the porters walk to
		// sleeping (propuesta-casa-y-dormir.md 4.2; decisiones 2026-12-22 22-23): the bed (BedAfter "" = from the start) collects the night's
		// pot: NightShare (+ NightSharePerComfort a point of comfort, + the furniture's restShare) of what is earned in the first NightCap
		// seconds (+ the furniture's restCap) after the last sleep. SleepRecharge: sleeping also recharges every automaton (off since 23)
		std::string BedElement = "bed", BedAfter;
		float SleepFade = 2.0f;
		float SleepWait = 20.0f;               // with others: how long the first one lying down waits for the rest
		float NightShare = 0.10f, NightSharePerComfort = 0.005f, NightCap = 600.0f;
		bool SleepRecharge = false;
		DayClock Day;   // the hours of the day in seconds of play; sleeping goes on to its Wake
		// the house that fills up (propuesta-casa-y-dormir.md 4.1, option B): rooms opened by the house's phases, with fixed spots for furniture
		// bought with coins (Cost 0: free with its room); each piece's Effects are permanent stats, its Comfort adds to the night's share, and a
		// room with every piece gives its Complete effects. At: the placement whose spot it takes ("" its own element's: layout.json);
		// Replaces: the piece it stands instead of (the straw bed over the pallet). A Closed room is defined but not open yet (Later: what it waits for)
		struct Furniture
		{
			std::string Id, Room, At, Replaces;
			double Cost = 0.0;
			int Comfort = 0;
			std::map<std::string, float> Effects;
		};
		struct Room
		{
			std::string Id, After, Later;
			bool Closed = false;
			std::map<std::string, float> Complete;
			std::vector<std::string> Pieces;   // its furniture, in order
		};
		std::vector<Furniture> FurnitureList;
		std::vector<Room> Rooms;
		const Furniture* FindFurniture(const std::string& id) const
		{
			for (const Furniture& f : FurnitureList) if (f.Id == id) return &f;
			return nullptr;
		}
		const Room* FindRoom(const std::string& id) const
		{
			for (const Room& r : Rooms) if (r.Id == id) return &r;
			return nullptr;
		}
		// the garden of the vega (economia-progresion-v3.md 7.2; hands.json garden): every placement of Element is a bed, opened with After
		// (the house's F2); the k-th bed taken costs BedCosts[k] coins. A crop grows GrowSeconds into Yield pieces of its Id (a resource:
		// sold, carried by weight, kept in the stock), its look by the share of its time (Stages, Models: sprout, bush, ripe); eaten, its
		// Stat (walk, load, damage) x(1 + Power) for Seconds. The kitchen's hearth cooks a dish of one of each crop at hand (two at least):
		// every stat of it at DishPower for DishSeconds. Automation: room for the hydroponics (not played yet).
		struct Crop
		{
			std::string Id, Stat, Item;
			float GrowSeconds = 90.0f, Power = 0.3f, Seconds = 120.0f;
			int Yield = 3;
			std::vector<float> Stages;
			std::vector<std::string> Models;
		};
		struct GardenDef
		{
			std::string Element, After;
			std::vector<double> BedCosts;
			std::vector<Crop> Crops;
			std::string KitchenElement;
			float DishPower = 0.5f, DishSeconds = 300.0f;
			struct Later { std::string Id, Kind, After; };
			std::vector<Later> Automation;
			std::string Gardener;                // the trade that keeps the beds ("" = none)
			float GardenerSeconds = 3.0f;
			int GardenerLoad = 9;                // crops a trip, before BotCarry
			int GardenerKeep = 0;                // of each crop, for the kitchen
			const Crop* Find(const std::string& id) const
			{
				for (const Crop& c : Crops) if (c.Id == id) return &c;
				return nullptr;
			}
		} Garden;
		// the chutes (plan-serreria 5): each rolls the logs dropped at its mouth down to the log pile in Seconds (the higher chutes were
		// removed 2026-12-22: they gave nothing)
		// the family of chutes (economia-progresion-v3.md 6): T1 rolls logs to the log pile; T2 and T3 slide planks and stones down to the box,
		// sold on arrival (To "box"). Resources: what its mouth takes, in order (the arms first, then the stock); Feeds: what arrives goes to the
		// current goal's site while its materials still need it (T3: the house's stone) before it is sold
		struct ChuteDef
		{
			std::string Element;
			float Seconds = 7.0f;
			std::vector<std::string> Resources{ "log" };
			std::string To = "pile";
			bool Feeds = false;
			bool Logs() const { return To == "pile"; }
		};
		std::vector<ChuteDef> Chutes;
		const ChuteDef* FindChute(const std::string& element) const
		{
			for (const ChuteDef& c : Chutes) if (c.Element == element) return &c;
			return nullptr;
		}
		// the log flume of the forest (goal log_flume, after hito 1): logs dropped at its mouth float down Line (plan points, from the mouth's
		// spout along the stream) in Seconds onto the pile the auto recipe of the goal To saws
		struct FlumeDef { std::string Element, To; float Seconds = 10.0f; std::vector<glm::vec2> Line; };
		FlumeDef Flume;
		float ChainRadius = 4.5f, ChainChance = 0.0f;   // Tala en cadena (a base mechanic): how far the neighbour may stand, and the chance
		float WalkSpeed = 3.4f, RunSpeed = 6.2f, CarrySpeed = 3.2f;   // m/s; carrying a log, running is no faster
		// the first-person controller's climbing (hands.json controller; the director 2026-12-22: small slopes and jumps climbed, the
		// terraces' cliffs not): StepHeight walked up, JumpStepHeight jumped up (over the last ground stood on), MaxSlope (rise over run)
		// walked up, JumpSpeed at take-off (m/s; with gravity 12 the feet rise JumpSpeed^2 / 24 m, and a ledge is reached 0.3 m over them)
		struct ControllerDef { float StepHeight = 0.5f, JumpStepHeight = 1.0f, MaxSlope = 1.1f, JumpSpeed = 4.2f; };
		// the fastest take-off hands.json and the pause menu's slider allow (measured with the controller, 2026-12-22): at 5.5 m/s a jump
		// round the end of hito 4's rubble gets into the closed village, at 6.5 one over a rubble; up to 5.0 nothing more than at 4.2
		static constexpr float kMaxJumpSpeed = 5.0f;
		ControllerDef Controller;
		std::vector<Tool> Tools;
		std::vector<SkillDef> Skills;
		const SkillDef* FindSkill(const std::string& id) const
		{
			for (const SkillDef& s : Skills) if (s.Id == id) return &s;
			return nullptr;
		}
		std::vector<NodeRule> Nodes;
		float PlantScale = 0.7f;   // a tree grown back: its size
		std::string CutResource = "log", CutOutput = "plank";
		// what the mill's stations work by hand (Station: the site's element) and what built goals work alone (Goal, every Seconds)
		// Levels (an auto recipe's upgrade, the water saw's big wheel): level n (1-based) costs LevelCost x LevelGrowth^n coins and works
		// PerLevel more input every Seconds
		struct Recipe
		{
			std::string Station, Goal, Input, Output;
			int PerInput = 1, PerHit = 1;
			float Seconds = 0.0f;
			int Levels = 0, PerLevel = 1;
			double LevelCost = 0.0, LevelGrowth = 1.0;
		};
		std::vector<Recipe> Recipes, AutoRecipes;
		const Recipe* FindRecipe(const std::string& station) const
		{
			for (const Recipe& r : Recipes) if (r.Station == station) return &r;
			return nullptr;
		}
		int PerkLevels = 5;
		float PerkCostGrowth = 3.0f, CritCap = 0.3f;
		std::vector<std::string> PerkGroups;      // the panel's groups, in order
		std::vector<PerkBranch> Branches;         // the 13 branches, in the director's order
		std::vector<std::string> PerkMultiply;    // the stats that multiply between nodes
		std::vector<Perk> Perks;
		float SawHealth = 18.0f;   // the hand saw: a lying log's health
		int SawPlanks = 3;         // and its planks

		const Tool* FindTool(const std::string& id) const;
		const Tool* FindRole(const std::string& role) const;   // the first tool of it
		const PerkBranch* FindBranch(const std::string& id) const;
		const NodeRule* FindNode(const std::string& element) const;
		const Perk* FindPerk(const std::string& id) const;
	};

	struct Content
	{
		IslandDesc Island;
		std::vector<Age> Ages;
		Economy Econ;
		std::vector<Machine> Machines;
		std::vector<Station> Stations;
		Hands Hand;                                   // hands.json
		std::map<std::string, Element> Elements;      // elements.json
		std::map<std::string, std::string> Palette;   // elements.json "palette": hex -> name (diseno-elementos.md 2)
		CarpentryDef Carpentry;                       // carpentry.json
		FishingDef Fishing;                           // fishing.json
		RidesDef Rides;                               // rides.json
		RoundsDef Rounds;                             // rounds.json
		VillageDef Village;                           // village.json; whether it is there is the look's
		ClayDef Clay;                                 // clay.json; whether it is there is the look's
		EldersDef Elders;                             // elders.json; whether they are there is the look's
		HoursDef Hours;                               // hours.json; where its lanterns and its slate stand comes from the look
		MineDef Mine;                                 // mine.json (the mine's own place; empty without the file)
		std::vector<Placement> Layout;                // layout.json
		std::string Dir;   // the folder it was read from

		// Reads every file of `dir` (assets/data/incremental). "" = loaded and consistent; otherwise what is wrong (the first problem found).
		std::string Load(const std::string& dir);
		// The cross-file rules (ages name hitos that exist, zones open with known hitos, stations have at most 3 steps but the coin strike 4...).
		std::string Check() const;
		const Age* FindAge(const std::string& id) const;
		const Hito* FindHito(const std::string& id) const;
		const Element* FindElement(const std::string& id) const;
	};

	// The placements the island's features add to layout.json's (the game and the tests stand them alike): a cave mouth at every cave, the
	// rubble at every pass and the hito's pillar beside the first pass of each hito. With `ground` (world x, z -> height) the pillar takes
	// the first of a few spots beside its pass where the ground under it is level (plan-isla-referencia phase 2: nothing floats).
	// Every placement of a pass carries its hito (Placement::Hito): the game draws the rubble going down and the steps going in from the hito's work.
	std::vector<Placement> FeaturePlacements(const Content& content, const std::function<float(float, float)>& ground = {});

	// The log flume's trough (hands.json flume) on `ground` (world x, z -> height): the bottom of the trough every ~1.5 m from the mouth's spout
	// down to the water saw's chute (world metres; never under the ground and never climbing), and the trestles that carry it where it runs
	// over the ground (each from the ground up to the trough). The game draws it and the test checks it stands (nothing floats).
	struct FlumeRun
	{
		struct Leg { glm::vec3 Base{ 0.0f }; float Height = 0.0f, Yaw = 0.0f; };   // Yaw: radians, across the run
		std::vector<glm::vec3> Line;
		std::vector<Leg> Legs;
		float Length() const;
	};
	FlumeRun BuildFlumeRun(const Content& content, const std::function<float(float, float)>& ground);

	// The default content folder (the repo's assets/data/incremental, set by CMake).
	std::string DefaultContentDir();

	// hands.json's controller line as it is written there: "controller": { "stepHeight": 0.5, ... } (two decimals)
	std::string ControllerLine(const Hands::ControllerDef& climb);
	// Rewrites only that line's object in the hands.json at `path` (the rest of the file as it is, its order and its notes kept), for the pause
	// menu's tuning. Returns what is wrong ("" = saved).
	std::string SaveControllerLine(const std::string& path, const Hands::ControllerDef& climb);
}
