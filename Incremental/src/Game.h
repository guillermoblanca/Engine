#pragma once
#include "IncrementalData.h"
#include "Nav.h"
#include "Orders.h"
#include "Players.h"
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

// La isla que se hace sola: the rules of the manual loop (sistema-golpes.md; instrucciones 2026-12-18 sections 4 and 7; propuesta-bucle-monedas.md,
// approved 2026-12-19; economia-progresion-v3.md, approved 2026-12-22). Strike a pine until it falls (it grows back alone), carry its logs
// down, sell them at the box for coins or cut them into planks, pay the goals' works in coins, make the tools (any tool strikes anything, the
// better one only gives more), buy the nodes of the upgrade tree with coins. CPU only and without randomness of its own (the caller passes
// the rolls): the app plays it, the tests script it. Every number comes from hands.json and economy.json.
namespace GB::Incremental
{
	struct MineOpenings;
	enum class NodeState
	{
		Standing,   // can be struck
		Falling,    // the finishing strike was given; it falls for FallSeconds
		Fallen,     // lying: its logs wait to be picked up
		Stump,      // nothing left but the stump: it grows back alone (its rule's regrowSeconds)
		Sprout,     // growing back
		Young       // growing back, not yet to be felled
	};

	struct NodeInstance
	{
		const NodeRule* Rule = nullptr;
		std::string Element, Zone;
		glm::vec2 At{ 0.0f };    // world X, Z
		float Yaw = 0.0f, Scale = 1.0f;   // degrees
		float Health = 0.0f;
		NodeState State = NodeState::Standing;
		float Timer = 0.0f;      // falling: seconds left; stump, sprout and young: seconds in the stage
		int Lying = 0;           // logs on the ground after the fall
		float FallYaw = 0.0f;    // world direction (radians, the camera's yaw convention) it falls toward; set by the caller
		bool ByBot = false;      // felled by a feller automaton (the porters take the player's logs first)
		float Shake = 0.0f;      // seconds of the last strike's shake left (the app's feedback)
	};

	// A goal's site (economy.json goals): stakes until the goal's resource is delivered, then the building (and a station when it cuts).
	struct SiteInstance
	{
		const Goal* Target = nullptr;
		const Element* Def = nullptr;
		glm::vec2 At{ 0.0f };
		float Yaw = 0.0f;
		int Delivered = 0;
		std::map<std::string, int> Given;   // its materials delivered so far (the house's stone pile)
		int Loaded = 0;      // a station's work in hand: what is left of the input on it
		bool Built = false;
		bool Held = false;   // a house a save had open before it asked for works: it goes on being open
	};

	// A hito of the climb (economy.json hitos, instrucciones 2026-12-18 section 4): offered once its after goal is built, paid in parts at its
	// pillar, then its work (rubble down, steps in) takes WorkSeconds; when it ends the zones whose opens names it can be walked and worked.
	struct HitoInstance
	{
		const Hito* Def = nullptr;
		glm::vec2 At{ 0.0f };                  // world X, Z of its (first) pass
		std::map<std::string, int> Delivered;  // by resource of its cost
		bool Paid = false;
		float Work = 0.0f;                     // seconds of its work done
		bool Open = false;
	};

	// What the HUD's goal line shows now (Game decides, the app draws): a goal's site, a hito, or the end of this version.
	struct Meta
	{
		enum class Kind { Site, Hito, Work, End } What = Kind::End;   // Work: one that is no goal of its own (Economy::Works)
		int Index = -1;
	};

	struct HandStats
	{
		float Damage = 1.0f;       // per strike, before the tool's multiplier on the node's material
		std::map<std::string, float> Mult;   // the tool's multipliers (hands.json tools mult)
		float Interval = 0.45f;    // seconds between strikes
		float Crit = 0.0f;         // chance of a x CritPower strike
		float CritPower = 3.0f;    // a critical strike's x
		float Fortune = 0.0f;      // chance of a fortune strike (x FortuneMultiplier)
		float Golden = 0.0f;       // chance a felled tree or a load of stone is golden (GoldenMultiplier x its box value)
		int Load = 6;                 // the load the arms take, in weight (economy.json carry)
		int CarryLog = 2, CarryPlank = 6;   // what fits of each alone (Load / its weight)
		float Walk = 3.4f, Run = 6.2f, Carry = 3.2f;   // m/s: walking, running, with a load
		float Sale = 1.0f;         // the coins at the sell box (x)
		float SaleLucky = 0.0f;    // chance a unit sold pays SaleLuckyMultiplier x
		float SaleJackpot = 0.0f;  // chance a unit sold pays SaleJackpotMultiplier x
		float Window = 0.09f;      // Golpe a tiempo: seconds either side of the swing's end
		int StreakCap = 2;         // strikes in a row that add their bonus
		float Chain = 0.0f;        // Tala en cadena: chance a falling pine fells its nearest neighbour
		int SawPlanks = 5;         // planks per sawn log
		float BotSpeed = 2.0f, BotDamage = 0.7f;       // m/s, a feller's damage a strike (Brazo de engranaje)
		int BotCarry = 1;                              // logs a porter takes a trip (Cesta de mimbre: +1)
		float BotGather = 1.0f;                        // the porters', masons' and sawyers' pace (x, Manos de madera)
		int CapPorter = 2, CapMason = 2, CapFeller = 2;   // the caps of the trades (the sawyer's is fixed: economy.json bots cap)
		float BotBattery = 120.0f;                     // seconds of work between charges (the house's F3: 240)
		float BotRecharge = 15.0f;                     // seconds at a charger (Carga rápida divides them)
		float BotSaw = 1.0f;                           // the sawyer's pace at the bench (x, Hoja afilada; Manos de madera on top)
		int ChargerSlots = 3;                          // places at the station's charger (F3: 6)
		float BotAxe = 1.0f;                           // the fellers' x on wood (F3: their axes, x4)
		// the night (propuesta-casa-y-dormir.md 4.2): the share of what is earned that sleeping pays, the seconds after the last sleep it
		// counts, and the house's comfort (the furniture's points, each + hands.json sleep sharePerComfort to the share)
		float NightShare = 0.10f, NightCap = 600.0f;
		int Comfort = 0;
		// the kitchen (hands.json house, garden kitchen): coins more for every crop sold (the jars), power more for every food (the table),
		// whether the hearth cooks dishes and the seconds a dish lasts (the hearth's, + the kitchen complete's)
		double CropSale = 0.0;
		float BuffPower = 0.0f;
		bool Dishes = false;
		float DishSeconds = 0.0f;
		// the damage of a strike on a node of `material` (the tool's multiplier on it; a material not listed: x1)
		float On(const std::string& material) const
		{
			const auto it = Mult.find(material);
			return Damage * (it == Mult.end() ? 1.0f : it->second);
		}
	};

	// What an automaton is doing (economia-progresion-v3.md 5): going to its work, at it, taking what it carries somewhere, going to the charger,
	// waiting in its queue, charging; with nothing to do, waiting at its post or at the station (it looks again every WaitLook seconds).
	enum class BotTask { Idle, ToWork, Work, Deliver, ToCharge, Queue, Charge, Wait };

	// Where an automaton takes its load.
	enum class BotDrop { None, Chute, Flume, Pile, Box, House, StoneChute, Kiln };

	// A small charger bought near a trade's work (economy.json bots posts; the director 2026-12-22): its places and its queue, like the station's.
	struct PostInstance
	{
		const Economy::BotPost* Def = nullptr;
		glm::vec2 At{ 0.0f };
		float Yaw = 0.0f;          // radians
		bool Built = false;
		std::vector<int> SlotBot;  // the bot in each place (-1 free)
		std::vector<int> Queue;    // the bots waiting for a place, in order
	};

	// A wooden automaton of a trade (porter, mason, sawyer, feller): it walks the island's paths (IslandNav) to its work and back, and goes to the
	// station's charger when its battery runs out.
	struct Bot
	{
		std::string Kind;
		glm::vec2 At{ 0.0f };    // world X, Z
		float Yaw = 0.0f;        // radians, the way it walks
		BotTask Task = BotTask::Idle;
		int Target = -1;         // the node it works (porter, feller, mason) or the site of its bench (sawyer)
		bool Planks = false;     // a porter's errand: the pile's planks to the box (no T2 yet)
		bool Solo = false;       // a feller taking its own logs (no porters)
		std::map<std::string, int> Cargo;   // what it carries
		int CargoByBot = 0;      // of the logs carried, felled by the fellers
		BotDrop Drop = BotDrop::None;
		int DropSite = -1;       // the chute, flume or house site it takes its load to
		float Timer = 0.0f, Work = 0.0f;   // seconds at the task; a mason's damage on its stone
		float Battery = 0.0f;    // seconds of work left
		int Slot = -1;           // its place at the charger
		int Charger = 0;         // the charger it goes to or stands at: 0 the station, 1 + k the post k (Game::Posts)
		float Idle = 0.0f;       // seconds without work (it goes to wait at WaitSpot after BotWaitAfter)
		float Look = 0.0f;       // waiting: seconds to the next look for work
		int Stuck = 0;           // ways not found in a row with a load (after 3 it steps back onto its last point)
		std::vector<glm::vec2> Route;      // the points still to walk, the last its destination
		glm::vec2 Last{ 0.0f };  // the last point of the way it reached (a new way starts there if it stands off the graph)
		bool Working = false;
		int Load() const { int n = 0; for (const auto& [r, c] : Cargo) n += c; return n; }
	};

	// The day's summary (decisiones 2026-12-22 9: sleeping closes the day): since the last sleep. SoldByYou: the coins of what you sold at the
	// box and the stalls and of your golden strikes; SoldAlone: what the chutes T2 and T3 and the automatons sold on their own (the two add up
	// to Coins); Night: what the night paid (or would pay now), not in Coins.
	struct DaySummary
	{
		int Day = 1;
		long long Coins = 0, BotCoins = 0, SoldByYou = 0, SoldAlone = 0, Night = 0;
		int Felled = 0, BotFelled = 0, Stones = 0, Recharged = 0;
		float Seconds = 0.0f;
		std::vector<std::string> Built;   // the goals built (their ids)
	};

	// A piece sliding down a chute to the box (T2 planks, T3 stones): seconds left, what it is, the chute's site.
	struct Slide
	{
		float Left = 0.0f;
		std::string Resource;
		int Site = -1;
		bool Bot = false;   // sent by an automaton (a mason's stone): its coins are the automatons'
	};

	struct StrikeResult
	{
		bool Struck = false, Crit = false, Finished = false;
		bool Fortune = false, Golden = false;   // luck: a fortune strike, a golden pine
		float Damage = 0.0f;
		std::map<std::string, int> Gained;   // into the arms or the stock (stones, planks, golden coins); a felled pine's logs lie on the ground instead
		int Overflow = 0;                    // more logs or stones from the damage left over
	};

	// The luck rolls of a strike, each in [0, 1) (1: no luck), independent of the others.
	struct LuckRolls
	{
		float Fortune = 1.0f, Golden = 1.0f;
		bool Weak = false;   // on the weak spot the stonecutter's eye shows: a sure critical
	};

	struct PerkOffer
	{
		const Perk* Def = nullptr;
		int Level = 0;        // bought so far
		int Cost = 0;         // of the next level
		bool Locked = false;  // the node it hangs from is not yet at its level, or the goal or hito it waits for is not there
		bool NeedsParent = false;   // the node it hangs from is not yet at its level
		std::string Gate;     // the goal or hito the next level waits for ("" none, or there)
		bool Maxed = false, Affordable = false;
	};

	// The mine as it stands (mine.json, Mine.cpp).
	struct MineState
	{
		std::map<std::string, int> Works;                   // what was bought: work -> level
		std::set<std::string> Restored;                     // the stretches cleared and lit (mine.json sections)
		std::vector<float> Health, Shake;                   // by vein
		std::vector<std::map<std::string, int>> Piles;      // by stop: the ore that waits
		struct Miner { int Vein = 0; float Work = 0.0f, Battery = 0.0f, Charge = 0.0f; bool Waiting = false; };   // Charge > 0: seconds of it left
		std::vector<Miner> Miners;
		struct TrainState
		{
			float S = 0.0f, V = 0.0f;                       // its first wagon along the line (metres from the tip's end; the others behind it, inwards), its speed
			std::map<std::string, int> Load;
			bool Aboard = false, Yours = true;              // ridden; the last to move it was the player (the coins of its load are theirs)
			int Rider = 0;                                  // who drives it (Players)
			float Throttle = 0.0f;                          // -1 out, 1 in
			int Route = 0;                                  // 0 along the track, 1 by the side gallery (mine.json points)
			float Called = -1.0f;                           // a bell rung: it comes to this place of the line (< 0: none)
			float Push = 0.0f;                              // its last change of speed (m/s2): how its boxes lean
			bool Braking = false;                           // hard, with speed: sparks
			bool ToTip = false, Filling = false, Bump = false;
			float Idle = 0.0f, Waited = 0.0f, Pour = 0.0f, Tipping = 0.0f;
		} Train;
		bool InWay = false;                                 // somebody on the line before the train (the app says): alone, it waits
		float LineEnd = 0.0f, LineClosed = 0.0f, LineWay = 0.0f;            // where the line ends, and where before the shoring
		int Mined = 0, ByMiners = 0, Sold = 0, Tips = 0;    // ore: picked by hand, by the miners, sold; loads tipped
		long long Coins = 0;
		double Fraction = 0.0;
		SaleResult LastTip;
	};

	// A garden bed of the vega (hands.json garden; economia-progresion-v3.md 7.2): taken (the first free with F2, the others bought), sown with
	// a crop, growing, ripe with its pieces waiting (what did not fit in the arms). Choice: the crop E sows next (R changes it).
	enum class BedState { Empty, Growing, Ripe };
	struct BedInstance
	{
		glm::vec2 At{ 0.0f };   // world X, Z
		float Yaw = 0.0f;       // degrees
		std::string Zone;
		bool Owned = false;
		std::string Crop;       // sown ("" empty)
		float Grown = 0.0f;     // seconds grown
		int Ready = 0;          // ripe pieces waiting on the bed
		std::string Choice;     // the crop E sows next
	};

	// A piece of the house's furniture as the panel and its spot show it (hands.json house; propuesta-casa-y-dormir.md 4.1).
	struct FurnitureOffer
	{
		const Hands::Furniture* Def = nullptr;
		const Hands::Room* Room = nullptr;
		bool Owned = false;       // bought, or free with its room once open
		bool Open = false;        // its room is open: the phase built and the room not closed
		bool Affordable = false;  // not owned, open, and the coins are there
		std::string Gate;         // the phase it waits for ("" none; a closed room: its Later)
		double Cost = 0.0;
	};

	class Game
	{
	public:
		// The island's interactive things from the placements: every element with a node rule is a node, every goal's building a site.
		void Start(const Content& content, const std::vector<Placement>& placements);

		// The stats working with the active tool (the slot chosen) and every node of the tree bought.
		HandStats Stats() const { return StatsWith("", 0); }
		// The stats working with `tool` ("" the active tool), with `extra` more levels of `perk` (the panel's "before -> after").
		HandStats StatsWith(const std::string& perk, int extra, const std::string& tool = "") const;
		HandStats StatsFor(const std::string& tool) const { return StatsWith("", 0, tool); }
		int StrikesFor(float health, const HandStats& s, const std::string& material) const;
		int StrikesLeft(const NodeInstance& n) const { return StrikesFor(n.Health, Stats(), n.Rule->Material); }
		// Strikes to fell a full node of `element` with the stats (the panel's "pine: 3 -> 2 strikes").
		int StrikesToFell(const std::string& element, const HandStats& s) const;
		// The owned tool that strikes `material` hardest ("hands" at least): the hint over the node looked at.
		std::string BestTool(const std::string& material) const;

		// ---- the tools' tiers, their gestures and the player's skills (Skills.cpp; hands.json tools tiers, gesture, and skills)
		int TierOf(const std::string& tool) const;                    // 0: as first made
		const ToolTier* TierNow(const std::string& tool) const;       // nullptr: as first made
		const ToolTier* NextTier(const std::string& tool) const;      // nullptr: none left, or not owned
		std::string ElementOf(const Tool& tool) const;                // what is held in the hand
		float DamageOf(const Tool& tool) const { const ToolTier* t = TierNow(tool.Id); return tool.Damage * (t ? t->Damage : 1.0f); }
		// The tool that bench would remake: the one in the hand if it can be there, else the first whose next tier is open ("" none). `closed`:
		// also one that still waits for its goal.
		std::string RemakeAt(int site, bool closed = false) const;
		bool CanRemake(const std::string& tool, int site) const;
		bool Remake(const std::string& tool, int site);               // paid from the arms first, then the stock

		const ToolGesture* Gesture() const;                           // the active tool's (nullptr none)
		float GesturePower() const;
		float ChargeSeconds() const;                                  // to a full charge: less with the swing's speed
		float ChargeMult(float charge) const;                         // charge 0..1
		int CracksOn(bool vein, int index) const;                     // strikes toward its crack
		bool CanPry(bool vein, int index) const;
		StrikeResult Pry(bool vein, int index, float critRoll, const LuckRolls& luck = {});
		float Sway(bool pull);                                        // a stroke of the saw with that button: its multiplier

		bool SkillOpen(const std::string& id) const;
		float SkillWait(const std::string& id) const;                 // seconds until it can be used again
		float SkillSeconds(const std::string& id) const;              // how long it works
		float SkillLeft(const std::string& id) const;                 // seconds it goes on working
		bool UseSkill(const std::string& id);                         // the whistle, the eye
		// The sweeping blow: every tree and rock (or vein) in front of `at` within its radius struck at once; its wait begins only if it hit something.
		std::vector<std::pair<int, StrikeResult>> Sweep(bool mine, glm::vec2 at, glm::vec2 toward);

		bool CanStrike(int node) const;
		// critRoll and chainRoll in [0, 1); multiplier: Golpe a tiempo's (Timed)
		StrikeResult Strike(int node, float critRoll, float multiplier = 1.0f, float chainRoll = 1.0f, const LuckRolls& luck = {});
		// The tool slots (the director 2026-12-22): the tools owned, in hands.json's order, fill the slots 1, 2, 3...; the player picks the
		// active one (keys 1-9, the wheel) and any tool strikes anything, the better one only gives more. A tool just made becomes the active one.
		std::vector<std::string> Slots() const;
		int ActiveSlot() const;                       // index of the active tool in Slots()
		bool Select(const std::string& tool);         // false: not owned
		bool SelectSlot(int slot);                    // 0-based; false: an empty slot
		void CycleTool(int step);                     // the wheel: +1 the next slot, -1 the one before (wrapping)
		// The hand saw on a lying log, while it is the active tool: its planks into the arms once sawn (nullptr: the active tool is no saw).
		const Tool* SawTool() const;
		bool CanSaw(int node) const;
		StrikeResult Saw(int node, float critRoll, float multiplier = 1.0f);
		bool Owns(const std::string& tool) const { return Owned.count(tool) > 0; }
		// Golpe a tiempo: a strike on the beat (perfect) or not; returns its multiplier and keeps the streak
		float Timed(bool perfect);
		// The chutes (hands.json chute and chutes): T1 takes the carried logs, which reach the log pile after its seconds; T2 and T3 take what
		// is carried and stocked of their resources (planks, stones), which slide down to the box and are sold on arrival (a chute that feeds
		// gives the current goal's site what its materials still need first: T3's stone goes to the house's pile).
		const Hands::ChuteDef* ChuteOf(int site) const;   // the built chute at that site (nullptr none)
		int ChuteTakes(int site) const;                   // how many pieces its mouth would take now
		bool CanChute(int site) const;
		int Chute(int site);
		void RollDown(int site, int logs);   // logs into a built chute's mouth (the carriers too)
		// the coins a piece of `resource` sells for on arrival at the box: the sale branches and the luck at its expected value (no rolls)
		double ArrivalValue(const std::string& resource) const;
		// The mill's menu (plan-bucle-base A4): the recipe that makes `output` now (the fastest built station; nullptr none), what could be
		// queued (the input in the stock and in the arms), and the queue: an input queued turns into its output alone, a piece every Seconds.
		const Hands::Recipe* ActiveRecipe(const std::string& output) const;
		int Queueable(const std::string& output) const;
		std::string Recipe(const std::string& output) const;   // the input the active recipe of `output` takes ("" none)
		int Queue(const std::string& output, int count);   // count < 0: all; returns how many went into the queue
		// A placed goal (the workbench): bought with its price and put where the player says; once built, moved for free.
		bool CanPlace(int site) const;
		bool Place(int site, glm::vec2 at, float yaw);
		// The box: what a use of it sells (resource, count; "" nothing). carriedOnly: a stall, which sells only what is carried there. The box
		// keeps of the stock what the current goal's materials still need (the house's stone).
		std::pair<std::string, int> SaleLot(bool carriedOnly = false) const;
		// A station of the mill (hands.json recipes): a strike takes perHit of the output from the input on it, placing a carried or a
		// stocked log when the bench is empty.
		bool CanCut(int site) const;
		StrikeResult Cut(int site, float critRoll);

		// The hitos: offered (its after goal built, the hitos before it open), paid in parts with what is carried and stocked, its work.
		bool HitoOffered(int hito) const;
		bool CanPayHito(int hito) const;
		int PayHito(int hito);             // returns how much was given (all resources)
		float HitoProgress(int hito) const;   // its work, 0..1 (0 until paid)
		bool HitoOpen(const std::string& id) const;
		int HitoIndex(const std::string& id) const;
		int HitoNeeded(int hito) const;    // what is still owed (all resources)
		// A zone can be walked and worked: open from the start, or its hito's work done.
		bool ZoneOpen(const std::string& zone) const;
		Meta CurrentMeta() const;
		// The log flume (hands.json flume): the carried logs into its mouth; they float down to the water saw's pile.
		bool CanFlume(int site) const;
		int Flume(int site);

		// The one load (propuesta-piedra-y-tala.md 2b): everything in the arms counts its weight (economy.json carry) against Stats().Load.
		int Weight(const std::string& resource) const;   // 0: not carried (goes to the stock)
		int LoadNow() const;
		int Room(const std::string& resource) const;     // how many more of it fit
		bool Carrying() const { return LoadNow() > 0; }
		bool Full(int node) const;   // a vein whose yield does not fit in the arms

		bool CanPickUp(int node) const;
		int PickUp(int node);          // logs taken from the fallen node into the arms
		int Drop();                    // everything carried onto the home pile
		// A goal's site: its materials delivered in parts (the arms first, then the stock), its coins paid whole once they are all in
		bool CanDeliver(int site) const;
		int Deliver(int site);         // what was given (materials and coins); LastGiven says what
		int MaterialNeeded(int site, const std::string& resource) const;   // still owed of that material (0 none)
		bool MaterialsIn(int site) const;
		int Available(const std::string& resource) const;   // in the arms and in the stock
		bool CanCraft(const std::string& tool, int site) const;   // at that site's station, with what it costs
		bool Craft(const std::string& tool, int site);
		int ToolNeeds(const std::string& resource) const;   // what the tools that can be made still ask of it: the box does not take it
		bool HandLight(int player) const;        // somebody's
		bool HandLight() const;                  // the hand lantern burns (Fishing.cpp)
		bool ToggleLight();                      // false: there is none yet
		// The tool made at `site` that is better than the one in hand ("" none).
		std::string CraftableAt(int site) const;
		// The sell box (economy.json sale): what a use of it sells and for how much. The carried logs first; with empty arms, planks of the pile.
		// at: the stall one sells at (nullptr: the box, or a stall that pays as it does)
		bool CanSell(bool carriedOnly = false) const;
		int SaleCoins(bool carriedOnly = false, const Economy::Stall* at = nullptr) const;   // what the next use would give without luck
		// a stall (economy.json sale stalls): open once its goal is built
		bool StallOpen(const std::string& element) const;
		// a small sale box: its goal is done (and its stretch of the mine restored) and it waits to be set up; set up, once, at its cost
		bool StallOffered(const std::string& element) const;
		bool BuyStall(const std::string& element);
		// what was sold; the coins go into the stock. luckyRoll, jackpotRoll in [0, 1) (1: no luck): the units that sell x2 and x10 are the
		// expected count rounded by the roll (one roll per lot, never more than the lot)
		std::map<std::string, int> Sell(float luckyRoll = 1.0f, float jackpotRoll = 1.0f, bool carriedOnly = false, const Economy::Stall* at = nullptr);
		double StallPrice(const std::string& resource, const Economy::Stall* at) const;   // coins each there
		bool Built(const std::string& goal) const;
		void ToStump(int node);   // a node left bare: its stump, which grows back alone
		// The finishing of a tree: it falls, its logs (and `extra` more) lie where it falls.
		void Fell(int node, int extra, StrikeResult& r, bool byBot = false);
		// The goal built or the hito open a node of the tree waits for ("" always there).
		bool GateOpen(const std::string& id) const;

		PerkOffer Offer(const std::string& perk) const;
		bool Buy(const std::string& perk);

		void Tick(float dt);
		void TickBots(float dt, const HandStats& s);
		glm::vec2 BotHome() const { return StationAt; }

		// The automatons by trade (economy.json bots; economia-progresion-v3.md 5): bought at the station, Cost x growth^owned, up to the trade's
		// cap (2, the tree raises it to 6); open once the trade's goal is built.
		int BotCount(const std::string& kind) const;
		int BotCap(const std::string& kind) const;
		bool BotOpen(const std::string& kind) const;
		double BotCost(const std::string& kind) const;   // of the next one
		bool CanBuyBot(const std::string& kind) const;
		bool BuyBot(const std::string& kind);
		int LyingLogs(bool byBotOnly = false) const;      // logs lying on the ground (felled, not yet taken)
		bool PortersBehind() const;                       // the fellers' logs pile up: more than lyingWarn lying
		glm::vec2 ChargerSpot(int slot) const;            // world X, Z of a place at the station's charger
		glm::vec2 QueueSpot(int place) const;
		int ChargersBusy() const;                         // the station's places busy
		// The chargers: 0 the station, 1 + k the post k. A bot that needs a charge goes to the nearest with a free place that serves its trade
		// (by the length of its way), else to the nearest that serves it, and waits in that one's queue.
		int Chargers() const { return 1 + static_cast<int>(Posts.size()); }
		bool ChargerServes(int charger, const std::string& kind) const;
		int ChargerPlaces(int charger, const HandStats& s) const;
		glm::vec2 ChargerSpotOf(int charger, int slot) const;
		glm::vec2 QueueSpotOf(int charger, int place) const;
		int ChargerBusy(int charger) const;
		std::vector<int>& SlotsOf(int charger) { return charger <= 0 ? SlotBot : Posts[static_cast<size_t>(charger - 1)].SlotBot; }
		std::vector<int>& QueueOf(int charger) { return charger <= 0 ? ChargeQueue : Posts[static_cast<size_t>(charger - 1)].Queue; }
		// the posts: open once their goal or hito is there, bought once
		int PostIndex(const std::string& id) const;
		bool PostOpen(int post) const;
		double PostCost(int post) const;           // (a mechanic pays less for what the automatons use: the chargers, the big wheel, the miners, their train)
		bool CanBuyPost(int post) const;
		bool BuyPost(int post);
		// where a bot with nothing to do waits: by the nearest built post of its trade, else beside the station's queue
		glm::vec2 WaitSpot(const Bot& b, int self) const;
		bool HasWork(const Bot& b) const;   // something its trade could do now (cheap: no ways measured)
		// The auto recipes' levels (the water saw's big wheel, economia-progresion-v3.md 6)
		int AutoLevelOf(const std::string& goal) const;
		double AutoLevelCost(const std::string& goal) const;   // of the next level (0: none left, or no levels)
		bool CanUpgradeAuto(const std::string& goal) const;
		bool UpgradeAuto(const std::string& goal);
		float AutoPerMinute(const std::string& goal, int extraLevels = 0) const;   // inputs a minute it works
		// Sleeping (decisiones 2026-12-22 9): E on the bed once house F1 is built closes the day: the summary since the last sleep, every
		// automaton recharged. Not a pause.
		bool CanSleep() const;
		DaySummary Today() const;
		// Together (Players.h): one lies down or goes aboard (Nothing: gets up again), and it is time when all who are here have, or when the
		// first (the host, for the boat: it is their island) has waited long enough. What comes then, Sleep or SetSail, is the host's to say.
		bool Wait(Together where);
		bool Ready(Together where) const;
		float WaitLeft(Together where) const;    // seconds; < 0: nobody waits there
		bool SetSail();                          // the round's lights gathered and everybody aboard: the way out begins
		DaySummary LastNight;                    // of the last Sleep (not saved)
		float BedClock = 0.0f, BoatClock = 0.0f; // how long they have waited
		DaySummary Sleep();   // pays the night (and recharges the automatons only with hands.json sleep recharge)
		// The night's pot (propuesta-casa-y-dormir.md 4.2): the coins it pays now (share x what was earned in the first cap seconds since the
		// last sleep), how full its time is (0..1) and whether it stopped filling
		long long NightValue() const;
		float NightFill() const;
		bool NightFull() const { return NightFill() >= 1.0f; }
		// The house's furniture (hands.json house): a room opens with its phase (a closed one waits for its later); a piece is bought with coins
		// once its room is open, free pieces come with it; every piece of a room bought gives its complete effects.
		bool RoomOpen(const std::string& room) const;
		bool RoomComplete(const std::string& room) const;
		bool HasFurniture(const std::string& id) const;
		bool FurnitureShown(const std::string& id) const;   // owned and not stood over by another owned piece (the pallet under the bed)
		FurnitureOffer OfferFurniture(const std::string& id) const;
		bool BuyFurniture(const std::string& id);
		// the stats with that piece owned too (the panel's and the spot's "before -> after")
		HandStats StatsWithFurniture(const std::string& id) const;
		// where a piece stands: world X, Z and yaw (degrees) of its spot (false: none)
		bool FurnitureSpot(const std::string& id, glm::vec2& at, float& yawDegrees) const;
		bool IsWood(const std::string& resource) const;   // a log, or what the mill makes of it (planks, planed planks)
		// The garden of the vega (hands.json garden; Garden.cpp): its beds open with the house's F2. E on a bed: take it (BedCost of the
		// next; the first is free), sow its Choice, or harvest its pieces into the arms (what does not fit waits on it). The crops are sold
		// at the box and the stalls, kept under their id in the stock (dropped on a pile: the neighbours' orders, later), and eaten (Q) for
		// their stat; the kitchen's hearth cooks a dish of one of each at hand (two different at least) for every stat of it.
		bool GardenOpen() const;
		bool IsCrop(const std::string& resource) const { return Data && Data->Hand.Garden.Find(resource) != nullptr; }
		int BedsOwned() const;

		// The mine under the monte (mine.json; Mine.cpp), once its goal is built. The veins are picked with the tool in hand (the "metal"
		// damage) and their ore goes into the arms; the train takes it to the tip at the mouth, ridden (Board, Mine.Train.Throttle) or alone
		// (the work "haul"); the miners (the work "miner") fill the stops' piles, which run into a train at rest beside them.
		bool MineOpen() const;
		int MineLevel(const std::string& work) const;
		bool MineWorkOpen(const std::string& work) const;
		int MineWorkMost(const std::string& work) const;      // the levels one can have now (a miner for each vein open)
		double MineWorkCost(const std::string& work) const;   // of the next level (< 0: none left)
		bool CanBuyMineWork(const std::string& work) const;
		bool BuyMineWork(const std::string& work);
		// The mine is found in ruins and dark: each stretch is restored (paid) at one of its lanterns. Its veins can be picked before that; a miner
		// needs its light. MineHas: a work bought or a stretch restored.
		bool MineLit(int section) const;
		bool MineHas(const std::string& id) const;
		bool SectionOpen(int section) const;                  // the work it waits for is bought
		bool CanRestore(int section) const;
		bool Restore(int section);
		MineOpenings MineOpenNow() const;              // what is open of its ways (MineShape.h)
		void HireMiners();                                    // the miners bought onto their veins (after a purchase or a load)
		bool VeinOpen(int vein) const;
		bool VeinFull(int vein) const;                        // what it gives does not fit in the arms
		StrikeResult StrikeVein(int vein, float critRoll, float multiplier = 1.0f, const LuckRolls& luck = {});
		int OreCarried() const;
		int TrainWagons() const;
		int TrainCapacity() const;
		int TrainLoad() const;
		float TrainMost() const;                              // how far in its first wagon goes
		bool WayOpen() const;                                 // the side gallery's rails are clear
		bool CanSwitch() const;                               // the whole train stands before the points
		bool SetRoute(int route);                             // the points thrown; false: the train stands on them, or the way is not clear
		bool BellOpen(int bell) const;
		bool RingBell(int bell);                              // the train comes to it; false: ridden, or already there
		int PileCount(int stop) const;
		int LoadTrain();                                      // the arms' ore into the wagons: how many
		int TakeFromPile(int stop);                           // a stop's ore into the arms: how many
		int TipArms();                                        // the arms' ore sold at the tip: the coins
		void Board(bool on);                                  // (nothing while another drives it)
		void Drive(float throttle);                           // -1 out, 1 in: whoever rides it
		bool Riding() const { return Mine.Train.Aboard && Mine.Train.Rider == Acting; }
		double BedCost() const;                    // of the next bed taken (0: free; < 0: none left)
		bool BedUsable(int bed) const;             // its zone open and the garden's gate there
		BedState StateOf(int bed) const;
		int StageOf(int bed) const;                // 0 sprout, 1 bush, 2 ripe (-1: empty)
		bool CanBuyBed(int bed) const;
		bool BuyBed(int bed);
		bool CanSow(int bed) const;
		bool Sow(int bed, const std::string& crop = "");   // "" its Choice
		void CycleChoice(int bed, int step = 1);
		bool CanHarvest(int bed) const;
		int Harvest(int bed);                      // pieces into the arms
		// what E on a bed does now: take it (and sow when it is free), sow, harvest; false nothing
		bool UseBed(int bed);
		// the coins a unit of `resource` sells for at the box with the stats (its price, the jars' cropSale for a crop, the sale branches)
		double UnitPrice(const std::string& resource, const HandStats& s) const;
		// eating: what it would give, whether it gives anything (a weaker food never shortens a stronger one), and the crop Q eats (the one
		// at hand whose stat has the fewest seconds left; "" none)
		BuffState FoodBuff(const std::string& crop) const;
		bool CanEat(const std::string& crop) const;
		bool Eat(const std::string& crop);
		std::string EatChoice() const;
		// the kitchen: the hearth cooks once owned (its dishes), with two different crops at hand at least; one of each goes in
		std::vector<std::string> DishCrops() const;
		bool CanCook() const;
		bool Cook();
		float BuffOn(const std::string& stat) const;   // the power of the food working on that stat (0 none)
		void AddBotShare(double coins);                     // coins counted as the automatons'

		// The hours (hours.json; Hours.cpp). The lanterns of the paths: lit by hand, or by the lamplighter, from dusk to dawn; each one
		// burning adds to the night's share (Stats). The boat's order: from the morning to dusk, at the slate by the dock.
		bool LanternTime() const;
		bool LanternOpen(int lantern) const;       // there is a way to it now
		bool CanLight(int lantern) const;
		bool LightLantern(int lantern, bool byBot = false);
		int LanternsLit() const;
		int LanternsOpen() const;
		bool OrdersOpen() const;
		int OrderTakes(bool stock = false) const;  // pieces it would take now, of the arms and the stock (or of the stock alone)
		double OrderBonus() const;                 // the coins the whole order pays over the box's
		OrderResult GiveOrder(int alone = 0);      // alone > 0: at most so many, out of the stock, by the old porter of the dock (Elders)

		// The old automatons (elders.json; Elders.cpp): by their place in the list. The wrench is made once at its bench; a part is taken where
		// it lies; mending one costs its price and gives its gift for good.
		bool WrenchOpen() const;                   // it can be made, at its bench, and is not yet
		bool WrenchAt(int site) const;             // that bench makes it
		bool MakeWrench(int site);
		bool ElderAwake(int elder) const;
		bool ElderHasPart(int elder) const;
		bool PartLies(int elder) const;
		bool TakePart(int elder);
		bool CanMend(int elder) const;
		bool Mend(int elder);
		const ElderDef* GiftOf(const std::string& gift) const;   // the one awake that gives it (nullptr none)
		std::map<std::string, int> TierCost(const ToolTier& tier) const;   // with the smith's hand in it
		bool CanAfford(const std::map<std::string, int>& cost) const;      // in the arms and the stock
		void Pay(const std::map<std::string, int>& cost);                  // the arms first

		// The clay (clay.json; Clay.cpp): the old kiln of the vega rebuilt, loaded with clay, lit with logs, opened, and what its tiles build.
		bool ClayOpen() const;                     // there, and what it waits for is built
		KilnUse KilnNow() const;                   // what E at it does
		int KilnMost() const;                      // the clay a firing takes
		int KilnFuel(int clay) const;              // the logs that much clay needs
		bool KilnTakes() const;
		bool KilnLights(bool byBot = false) const;
		bool RebuildKiln();
		int LoadKiln();                            // clay of the arms, then the stock: how much
		bool LightKiln(bool byBot = false);
		int OpenKiln();                            // at the right moment: the tiles more it gives (0: too late, or already open)
		int TakeTiles();                           // into the arms: how many
		const ClayWork* NextClayWork() const;      // nullptr: none left, or no kiln yet
		bool BuildClayWork();
		float ClayGift(const std::string& gift) const;   // 1: none built
		int YieldOf(const NodeInstance& n, int count) const;   // what a node gives of a thing, with the works of the clay
		float GrowSeconds(const Hands::Crop& crop) const;      // of a bed, with its pipes
		int PotterLoad(const HandStats& s) const;
		int TilesKept() const;                     // the tiles the next work asks for: the potter leaves them at home, and the box does not sell them

		// The carpenter's bench (carpentry.json; Carpentry.cpp): a piece of furniture begun with its wood, then joined stroke by stroke.
		float BedLeft(int bed) const;              // seconds to ripe (0: ripe or empty)
		bool CarpentryOpen() const;
		// The ways down (rides.json; Rides.cpp): the zip line's cable, bought once, and the logs a rider pushes before them in the flume (`share` of
		// the way done, `gap` between two, as shares too).
		// the rounds (Rounds.h). Nothing left to buy: the island can be left
		bool CanLeave() const;
		int GatherLights();                        // the lights this round's coins give and were not given yet: how many
		double NextLight() const;                  // coins to the next one
		bool HasLamp(const std::string& id) const { return Rounds.Lamps.count(id) > 0; }
		bool LampOpen(const std::string& id) const;      // not bought, and what it waits for is
		bool CanBuyLamp(const std::string& id) const;
		bool BuyLamp(const std::string& id);
		bool LampSkills() const;
		int LampCap() const;                       // more automatons of each trade
		int LampBots(const std::string& kind) const;     // of that trade, those that came with a lamp
		// The round ends and another starts: what the story told (but for `forget`), the fish, the furniture, the old automatons and the lights
		// stay; the rest is as at the start, with what the lamps give.
		bool NewRound(const std::vector<Placement>& placements, const std::set<std::string>& forget);
		bool ZipOpen() const;
		bool BuyZip();
		bool CanRideFlume() const;
		void PushFloating(float share, float gap);
		bool CarpenterBench(glm::vec2& at, float& yaw) const;   // where it stands (world), its yaw in degrees; false without its house
		const FurnitureDesign* DesignNow() const;  // the piece on the bench, or the one E would begin
		void CycleDesign();                        // the next one (not with a piece on the bench)
		float CarveMark() const;                   // 0..1: where the mark is; 0.5 is the moment
		CarveResult Carve(float mark = -1.0f);      // (mark: where it was for who struck; < 0: where it is)
		// begins the piece, or a stroke of it
		// The rod (fishing.json; Fishing.cpp): cast on a water, hooked when the float goes under, reeled in while the line bears it.
		bool WaterOpen(int water) const;
		std::vector<std::string> FishNow(int water) const;   // what bites there at this hour (the squid, with a light)
		bool CanCast(int water) const;             // the rod in the hand and room for whatever bites
		bool Cast(int water, const glm::vec2& at);
		bool HookFish();                           // while it bites
		FishingEvent TickFishing(float dt, bool reeling);   // (the player's hands: the app and the tests call it, not Tick)
		void StopFishing();
		void LandFish(const std::string& fish);    // out of the water: into the arms, or home
		int ReapBeds(int bed);                     // Harvest with a sickle: the ripe beds round it too; how much

		int GardenerLoad(const HandStats& s) const;

		// The village (village.json; Village.cpp): what of it has come back, and what is done there.
		bool VillageBack(const std::string& part) const;   // repaired, in this round or one before
		bool VillageHere(const std::string& part) const;   // and the way to it open
		bool VillageOpen(const std::string& part) const;   // it can be repaired now
		const VillagePart* NextVillagePart() const;        // the first not repaired (nullptr: none left)
		bool RestoreVillage(const std::string& part);      // a light for it
		bool CanDrink() const;
		bool Drink();
		const ForgeDesign* ForgeNow() const;       // what is in the fire, or what E would put in
		int ForgeBatch() const;                    // how many of it there is ore for
		void CycleForge();
		float ForgeMark() const;                   // 0..1; 0.5 is the moment
		CarveResult Forge(float mark = -1.0f);     // into the fire, or a blow (mark: as Carve)
		int AskTakes(const AskState& a) const;
		double AskPrice(const AskState& a, const AskDef& d) const;
		AskResult SellMarket();
		AskResult GiveErrand();
		bool FeastTime() const;                    // the square is back and it is a night of lights
	private:
		void TickVillage(float dt);
		void BringAsk(const AskDef& d, AskState& a, int turn);
		AskResult GiveAsk(const AskDef& d, AskState& a);
		int Spare(const std::string& resource) const;   // in the arms, and of the stock what the current goal does not need
		bool BuffHelps(const std::string& stat, const BuffState& food) const;
		void TakeBuff(const std::string& stat, const BuffState& food);
		void TickCarpentry(float dt);
		glm::vec2 BesideBed(int bed) const;        // where one stands to work it
		int GardenerBed(const Bot& b) const;       // the bed that wants it, or -1
		void DecideGardener(Bot& b);
		void WorkGardener(Bot& b, float dt, const HandStats& s);
		void TickClay(float dt);
		int ClayNode() const;
		int PotterJobNow() const;                  // -1: nothing
		void DecidePotter(Bot& b);
		void WorkPotter(Bot& b, float dt, const HandStats& s);
		void StartHours();
		void TickSkills(float dt);
		void TickPlayers(float dt);
		HandStats Whistled(HandStats stats) const;   // the automatons' while the whistle works
		void NoteCrack(bool vein, int index);
		void TickHours(float dt);
		void TickElders(float dt);
		void EndHours();                           // the night slept away
		void BringOrder();
		bool CanMake(const std::string& resource) const;
		int LanternFor(int self) const;            // the lantern that bot would light next (-1: none)
		bool LanternWork(int self) const;
		// the automatons' rules (Game.cpp): a sub-step, a decision, a way, a walk, where a load goes and leaving it there
		void StepBots(float dt, const HandStats& s);
		void Decide(Bot& b, int self, const HandStats& s);
		bool SetRoute(Bot& b, glm::vec2 to);
		bool Walk(Bot& b, float dt, float speed);
		void ChooseDrop(Bot& b);
		void LeaveLoad(Bot& b);
		void GoCharge(Bot& b);
		int BenchSite() const;
		void SellAtBox(const std::string& resource, int count, bool bot);
		// every coin earned goes in here: the stock, the count, the night's pot while its time runs, and who sold it
		void Earn(long long coins, bool byYou);
		void StartMine();
		void LightLamps();
		void WakeBot(const std::string& kind);   // out of the workshop, charged
		void TickMine(float dt, const HandStats& stats);
		int SellOre(std::map<std::string, int>& load, bool byYou);
		HandStats StatsCore(const std::string& perk, int extra, const std::string& tool, const std::string& furniture) const;
		bool OwnsPiece(const std::string& furniture, const std::string& extra) const;
		struct Spot { glm::vec2 At{ 0.0f }; float Yaw = 0.0f; };
		std::map<std::string, Spot> FurnitureSpots;   // from the placements at Start (not state)
	public:

		const SiteInstance* CurrentSite() const;   // the first goal not yet built (a goal after a hito: once its work is done)
		int CurrentSiteIndex() const;
		// The open order of the first stretch: what can be paid now, in any order (Goal::After, Works, Hito).
		bool SiteOpen(int site) const;
		int WorksBuilt() const;                    // the works done: the goals that are one, and those bought where each belongs
		// The works that are no goal of their own (Economy::Works; Works.cpp), by their place in the list. Each is bought as ever, where it belongs.
		int WorkIndex(const std::string& id) const;
		bool WorkDone(int work) const;             // bought, whatever the gate
		bool WorkOpen(int work) const;             // it can be bought now, with its price
		std::map<std::string, int> WorkCost(int work) const;
		int WorkNeeds(const std::string& resource) const;   // the goal is one that takes that material: how much of it is kept for it
		bool WorksWanted() const;                  // a house waits only for more works
		bool AllBuilt() const;                     // no goal nor hito left: what is no goal never holds the end back
		int SiteNeeding(const std::string& resource) const;   // the open site that still takes that material, the goal's first; -1 none
		int NeededNow(const std::string& resource) const;     // of all the open sites: what is not sold from under them
		// The goal the player chose: a site's goal id or a hito's; "" the game suggests one. Pinned again, it is let go.
		std::string Pinned;
		bool CanPin(const std::string& id) const;
		bool Pin(const std::string& id);
		// The player's trade (Economy::Trades): changed once a day.
		std::string TradeId;
		bool TradeChanged = false;   // since the last sleep
		bool TradeOpen() const;
		bool CanChooseTrade(const std::string& id) const;
		bool ChooseTrade(const std::string& id);
		float TradeSpeed() const;                              // of the automatons, by the trade
		double TradeFactor(const std::string& branch) const;   // of a node of that branch ("" an automaton)
		// The hito's coins paid in wares: those it takes that one has, what they are worth there, and how many would pay what is left.
		std::map<std::string, int> HitoWares(int hito) const;
		double HitoWorth(int hito, const std::string& resource) const;
		std::string Dressed(const std::string& resource) const;   // what a mason's stone is sold as: dressed, once the stone bench stands
		// The site the player looks at and uses where several goals share one spot (the house's five phases on one plot): the first of them
		// not built (the current phase, or the next one with what it waits for); once they are all built, the last. Only that one is
		// aimed at: the others on the spot are not (the director 2026-12-22: E on the house hit the built F1 for ever).
		int SiteShownAt(int site) const;
		bool SiteShown(int site) const { return SiteShownAt(site) == site; }
		bool GoalsDone(size_t count) const;        // the first `count` goals built
		const Tool& HeldTool() const;
		int Count(const std::string& resource) const;

		// state (public: the app draws it and the tests look at it)
		const Content* Data = nullptr;
		std::map<std::string, int> Stock;      // the home piles and the pockets (seeds, flint)
		// Who is on the island (Players.h). The first is the one whose game it is; the actions are those of the one acting (Me), whom the
		// application changes for a moment (class As) to do what another asked for. The rest of the state is the island's: everybody's.
		std::vector<PlayerState> Players = std::vector<PlayerState>(1);
		int Acting = 0;
		std::function<void(const Order&)> OnOrder;   // what a player does, as it begins (Orders.h); not state
		int OrderDepth = 0;                        // (inside an action: what it calls is not another order)
		void Tell(const std::string& beat, bool told = true);   // a beat of the story (Told)
		void FirstUse(const std::string& what);    // "fishing", "carpentry": its line has been said
		PlayerState& Me() { return Players[static_cast<size_t>(Acting)]; }
		const PlayerState& Me() const { return Players[static_cast<size_t>(Acting)]; }
		PlayerState& Host() { return Players.front(); }
		const PlayerState& Host() const { return Players.front(); }
		// Somebody arrives: their place (the one they had, if they were here before); -1, the island is full. They have the tools it has.
		int Join(const std::string& name);
		void Leave(int player);                    // what they carry stays on the pile
		int PlayersHere() const;
		std::set<std::string> Owned{ "hands" };    // the tools made (kept): one is made, and everybody has theirs
		std::map<std::string, int> Tiers;          // the tiers bought of each tool (state to save)
		struct CraftLine { int Queued = 0; float Progress = 0.0f; };
		std::map<std::string, CraftLine> Lines;   // by output: the menu's queues
		int Crafted = 0;                          // inputs worked from the queues
		int Felled = 0;                           // pines felled, by any hand
		// the steps list (economy.json steps): how many are done; a step later in the list that is met marks the ones before it done too
		int StepsDone = 0;
		double CoinFraction = 0.0;   // the coins' fraction carried between ticks (T2, T3 and the automatons' sales)
		// the automatons' share of the income (economia-progresion-v3.md 1, curva_v3.py bot_coins): the coins of the logs the fellers felled
		// (BotLogShare: the share of the last logs felled that the fellers felled, by every sale of wood) and of the stone the masons sold
		long long BotEarned = 0;
		double BotEarnedFraction = 0.0;
		float BotLogShare = 0.0f;
		int BotStones = 0, BotStonesFed = 0, SawyerLogs = 0;
		double LyingIntegral = 0.0;   // logs lying x seconds (the average on the ground)
		std::map<std::string, int> AutoLevel;     // the auto recipes' levels bought
		int Day = 1;
		float DayTime = 0.0f;         // seconds of play into the day (hands.json day): the light's hour; it holds nothing back
		float Hour() const;           // 0 .. 24
		struct DayMark { float Clock = 0.0f; long long Coins = 0, BotCoins = 0, SoldByYou = 0, SoldAlone = 0; int Felled = 0, BotFelled = 0, Stones = 0; std::vector<bool> Built; } DayStart;
		// the house (state to save, propuesta-casa-y-dormir.md 4): the furniture bought (the free pieces come with their rooms, not listed);
		// the night's pot: the coins earned since the last sleep within its cap seconds (paid x the share when sleeping)
		std::set<std::string> Furniture;
		double NightBase = 0.0;
		// the garden (state to save): the beds in their placements' order, the foods working by stat, the crops harvested, eaten and the
		// dishes cooked (the crops kept are in the stock under their ids)
		EldersState Elders;                     // the old automatons mended (Elders.cpp; state to save)
		ClayState Clay;                         // the kiln of the vega (Clay.cpp; state to save)
		FishingState Fishing;                   // the fish caught (Fishing.cpp; saved)
		CarpentryState Carpentry;               // the furniture on the bench (Carpentry.cpp; state to save)
		int BotHarvested = 0;                   // crops the gardener has picked
		std::set<std::string> Boxes;            // the small sale boxes set up (economy.json stalls with a cost; state to save)
		VillageState Village;                     // what came back of the village (Village.cpp; state to save)
		RoundsState Rounds;                       // the rounds done, the lights and the lamps bought (Rounds.cpp; state to save)
		bool ZipBuilt = false;                  // the zip line has its cable (Rides.cpp; state to save)
		HoursState Hours;                       // the lanterns and the boat's order (Hours.cpp; state to save)
		MineState Mine;                         // the mine (Mine.cpp; state to save: works, piles, the train's place and load, the counts)
		std::vector<BedInstance> Beds;
		int Harvested = 0, Eaten = 0, Cooked = 0;
		long long SoldByYou = 0, SoldAlone = 0;   // coins sold by you (box, stalls, golden strikes) and on their own (chutes, automatons)
		std::shared_ptr<IslandNav> Nav;           // the automatons' ways (built at Start from the island)
		glm::vec2 StationAt{ 0.0f }, BoxAt{ 0.0f }, LogPileAt{ 0.0f }, PlankPileAt{ 0.0f }, BedAt{ 0.0f };
		float StationYaw = 0.0f;                  // radians
		std::vector<int> ChargeQueue;             // the bots waiting for a place, in order
		std::vector<int> SlotBot;                 // the charger's places: the bot in each (-1 free)
		bool LogRoutes = false;                   // the tests: keep every way the bots take
		std::vector<std::vector<glm::vec2>> RoutesTaken;   // (its start first)
		bool StepMet(const Economy::Step& st) const;
		// a counting step's count and its target (need 0: a goal or hito, shown by its own line)
		void StepCount(const Economy::Step& st, int& have, int& need) const;
		static constexpr int kGuideSteps = 7;   // of economy.json steps: rock, box, upgrade, workbench, axe, pine, planks
		bool StepOpen(const Economy::Step& st) const;   // it can be done now
		const Economy::Step* CurrentStep() const;
		bool Choosing() const;   // the first minutes done and works to choose among (until hito 1 is open): the player's goal leads, not the steps
		void AdvanceSteps();
		std::map<std::string, float> AutoTimer;  // the built goals that work alone: seconds to the next piece
		int AutoWorked = 0;
		std::map<std::string, int> PerkLevel;
		std::vector<NodeInstance> Nodes;
		std::vector<SiteInstance> Sites;
		std::vector<HitoInstance> Hitos;           // economy.json hitos, in order
		int HitosOpened = 0;                       // works finished (the app floats what they opened)
		std::vector<float> Floating;               // the flume: seconds each log still floats
		int FlumeArrived = 0;
		int TotalStrikes = 0;
		int CoinsEarned = 0;
		std::vector<float> Rolling;             // the chute: seconds each log still rolls
		int ChuteArrived = 0;
		std::vector<Slide> Sliding;             // T2, T3: the pieces on their way to the box
		int SlideSold = 0, SlideFed = 0;        // arrived and sold; arrived and given to the goal's site
		long long SlideCoins = 0;               // the coins they made
		int ChainFelled = 0;
		std::vector<Bot> Bots;
		std::vector<PostInstance> Posts;           // economy.json bots posts, in order (placed where their zone's bot_post stands)
		int BotFelled = 0, BotCarried = 0;
		std::set<std::string> Told;                // the hidden story: its beats told (Story.h; state to save, nothing in the rules reads it)
		float Clock = 0.0f;
	};

	// Whoever acts, for as long as this lives.
	class As
	{
	public:
		As(Game& game, int player) : m_Game(game), m_Before(game.Acting) { if (player >= 0 && player < static_cast<int>(game.Players.size())) game.Acting = player; }
		~As() { m_Game.Acting = m_Before; }
		As(const As&) = delete;
		As& operator=(const As&) = delete;
	private:
		Game& m_Game;
		int m_Before;
	};

	const char* NodeStateName(NodeState s);
}
