#pragma once
#include "IncrementalData.h"
#include <map>
#include <set>
#include <string>
#include <vector>

// La isla que se hace sola: the rules of the manual loop (sistema-golpes.md; instrucciones 2026-12-18 sections 4 and 7; propuesta-bucle-monedas.md,
// approved 2026-12-19). Strike a pine until it falls, carry its log down, sell it at the box for coins or cut it at the bench a strike per plank,
// deliver to the goal's site (workbench, improved bench, the house's repair, shed...), plant the seed on the stump, buy hand perks with coins. CPU only and without randomness of its own (the caller passes the rolls): the app plays it, the tests
// script it. Every number comes from hands.json and economy.json.
namespace GB::Incremental
{
	enum class NodeState
	{
		Standing,   // can be struck
		Falling,    // the finishing strike was given; it falls for FallSeconds
		Fallen,     // lying: its logs wait to be picked up
		Stump,      // nothing left but the stump: a seed can be planted
		Sprout,     // planted, growing
		Young       // growing, not yet to be felled
	};

	struct NodeInstance
	{
		const NodeRule* Rule = nullptr;
		std::string Element, Zone;
		glm::vec2 At{ 0.0f };    // world X, Z
		float Yaw = 0.0f, Scale = 1.0f;   // degrees
		float Health = 0.0f;
		NodeState State = NodeState::Standing;
		float Timer = 0.0f;      // falling: seconds left; sprout and young: seconds in the stage
		int Lying = 0;           // logs on the ground after the fall
		float FallYaw = 0.0f;    // world direction (radians, the camera's yaw convention) it falls toward; set by the caller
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
		int Loaded = 0;      // a station's work in hand: what is left of the input on it
		bool Built = false;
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
		enum class Kind { Site, Hito, End } What = Kind::End;
		int Index = -1;
	};

	struct HandStats
	{
		float Damage = 1.0f;       // per strike
		float Interval = 0.45f;    // seconds between strikes
		float Crit = 0.0f;         // chance of a x CritMultiplier strike
		float Seed = 0.0f;         // chance (above 1: certain) of one more seed per pine
		int Load = 6;                 // the load the arms take, in weight (economy.json carry)
		int CarryLog = 2, CarryPlank = 6;   // what fits of each alone (Load / its weight)
		float Walk = 3.4f, Run = 6.2f, Carry = 3.2f;   // m/s: walking, running, with a load
		float Grow = 1.0f;   // the growing speed of what is planted (x)
		float Sale = 1.0f;   // the coins at the sell box (x)
		float Haul = 0.0f;   // seconds the felled logs take to roll down to the pile alone (0 = they wait to be carried)
		bool AutoPlant = false;   // a stump is replanted alone when there are seeds
		float Window = 0.09f;     // Golpe a tiempo: seconds either side of the swing's end
		int StreakCap = 2;        // strikes in a row that add their bonus
		float PlankSale = 1.0f;   // the planks' price at the box (x)
		float Chain = 0.0f;       // chance a falling pine fells its nearest neighbour
		float CritPower = 3.0f;   // a critical strike's x
		bool CritFell = false;    // a critical fells (or saws) at once
		float Double = 0.0f;      // chance a strike counts twice
		float LogChance = 0.0f;   // chance of one more log per pine
		int SawPlanks = 3;        // planks per sawn log
		float BeatPower = 0.0f;   // more x on the beat
		float StreakBonus = 0.0f; // more per strike in a row
		float LuckyCoin = 0.0f;   // chance a strike finds a coin
		float Fortune = 0.0f;     // chance of a fortune strike (x FortuneMultiplier)
		float Golden = 0.0f;      // chance a felled pine is golden (GoldenCoins)
		int Fellers = 0, Carriers = 0, Planters = 0;   // the automatons bought
		float BotSpeed = 1.3f, BotDamage = 2.0f;       // m/s, per strike
		int BotCarry = 1;                              // logs a carrier takes
	};

	// A wooden automaton (plan-serreria 6): it walks straight to its target and works there.
	struct Bot
	{
		std::string Kind;        // feller, carrier, planter
		glm::vec2 At{ 0.0f };    // world X, Z
		float Yaw = 0.0f;        // radians, the way it walks
		int Target = -1;         // a node
		int Site = -1;           // a carrier's chute (-1: the home pile)
		int Carry = 0;
		float Timer = 0.0f;
		bool Working = false;
	};

	struct StrikeResult
	{
		bool Struck = false, Crit = false, Finished = false;
		bool Fortune = false, Golden = false;   // luck: a fortune strike, a golden pine
		float Damage = 0.0f;
		std::map<std::string, int> Gained;   // into the stock (seeds, flint, planks); a felled pine's logs lie on the ground instead
	};

	// The luck rolls of a strike, each in [0, 1) (1: no luck), independent of the others.
	struct LuckRolls
	{
		float Fortune = 1.0f, Coin = 1.0f, Golden = 1.0f;
	};

	struct PerkOffer
	{
		const Perk* Def = nullptr;
		int Level = 0;        // bought so far
		int Cost = 0;         // of the next level
		bool Locked = false;  // the perk it hangs from is not yet at its level, or its tree's tool is not made
		bool NoTool = false;  // its tree's tool is not made yet
		bool Maxed = false, Affordable = false;
	};

	class Game
	{
	public:
		// The island's interactive things from the placements: every element with a node rule is a node, every goal's building a site.
		void Start(const Content& content, const std::vector<Placement>& placements);

		// The stats working with the active tool (the slot chosen): Lenador's tree and that tool's.
		HandStats Stats() const { return StatsWith("", 0); }
		// The stats working with `tool` ("" the active tool), with `extra` more levels of `perk` (the panel's "before -> after").
		HandStats StatsWith(const std::string& perk, int extra, const std::string& tool = "") const;
		HandStats StatsFor(const std::string& tool) const { return StatsWith("", 0, tool); }
		int StrikesFor(float health, const HandStats& s) const;
		int StrikesLeft(const NodeInstance& n) const { return StrikesFor(n.Health, Stats()); }
		// Strikes to fell a full node of `element` with the stats (the panel's "Golpes por pino: 3 -> 2").
		int StrikesToFell(const std::string& element, const HandStats& s) const;

		bool CanStrike(int node) const;
		// critRoll, seedRoll and chainRoll in [0, 1); multiplier: Golpe a tiempo's (Timed)
		// bonusRoll: Golpe doble, one more log, a small pine's cone
		StrikeResult Strike(int node, float critRoll, float seedRoll, float multiplier = 1.0f, float chainRoll = 1.0f, float bonusRoll = 1.0f, const LuckRolls& luck = {});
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
		StrikeResult Saw(int node, float critRoll, float multiplier = 1.0f, float bonusRoll = 1.0f);
		bool Owns(const std::string& tool) const { return Owned.count(tool) > 0; }
		// Golpe a tiempo: a strike on the beat (perfect) or not; returns its multiplier and keeps the streak
		float Timed(bool perfect);
		// The log chute: the carried logs into its mouth; they reach the log pile after its seconds.
		bool CanChute(int site) const;
		int Chute(int site);
		void RollDown(int site, int logs);   // logs into a built chute's mouth (the carriers too)
		// The mill's menu (plan-bucle-base A4): the recipe that makes `output` now (the fastest built station; nullptr none), what could be
		// queued (the input in the stock and in the arms), and the queue: an input queued turns into its output alone, a piece every Seconds.
		const Hands::Recipe* ActiveRecipe(const std::string& output) const;
		int Queueable(const std::string& output) const;
		std::string Recipe(const std::string& output) const;   // the input the active recipe of `output` takes ("" none)
		int Queue(const std::string& output, int count);   // count < 0: all; returns how many went into the queue
		// A placed goal (the workbench): bought with its price and put where the player says; once built, moved for free.
		bool CanPlace(int site) const;
		bool Place(int site, glm::vec2 at, float yaw);
		// The box: what a use of it sells (resource, count; "" nothing).
		std::pair<std::string, int> SaleLot() const;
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
		bool CanDeliver(int site) const;
		int Deliver(int site);         // the goal's resource, from the arms first and then the stock
		bool CanPlant(int node) const;
		bool Plant(int node);
		bool CanCraft(const std::string& tool, int site) const;   // at that site's station, with what it costs
		bool Craft(const std::string& tool, int site);
		// The tool made at `site` that is better than the one in hand ("" none).
		std::string CraftableAt(int site) const;
		// The sell box (economy.json sale): what a use of it sells and for how much. The carried logs first; with empty arms, planks of the pile.
		bool CanSell() const;
		int SaleCoins() const;   // what the next use would give
		std::map<std::string, int> Sell();   // what was sold; the coins go into the stock
		bool Built(const std::string& goal) const;
		void ToStump(int node);   // a node left bare: its stump (replanted alone with Siembra al caer)
		// The finishing of a plant node: it falls, its logs lie, its seeds go to the stock.
		void Fell(int node, float seedRoll, float bonusRoll, StrikeResult& r);

		PerkOffer Offer(const std::string& perk) const;
		bool Buy(const std::string& perk);

		void Tick(float dt);
		void TickBots(float dt, const HandStats& s);
		glm::vec2 BotHome() const;

		const SiteInstance* CurrentSite() const;   // the first goal not yet built (a goal after a hito: once its work is done)
		int CurrentSiteIndex() const;
		bool GoalsDone(size_t count) const;        // the first `count` goals built
		const Tool& HeldTool() const;
		int Count(const std::string& resource) const;

		// state (public: the app draws it and the tests look at it)
		const Content* Data = nullptr;
		std::map<std::string, int> Stock;      // the home piles and the pockets (seeds, flint)
		int CarriedLogs = 0;
		int CarriedPlanks = 0;                     // sawn where the pine fell
		std::map<std::string, int> Carried;        // the rest in the arms: a vein's yield with a weight (the stones)
		std::set<std::string> Owned{ "hands" };    // the tools made (kept)
		struct CraftLine { int Queued = 0; float Progress = 0.0f; };
		std::map<std::string, CraftLine> Lines;   // by output: the menu's queues
		int Crafted = 0;                          // inputs worked from the queues
		int Felled = 0;                           // pines felled, by any hand
		// the steps list (economy.json steps): how many are done; a step later in the list that is met marks the ones before it done too
		int StepsDone = 0;
		// the generators (economy.json generators): how many of each, and the coins' fraction carried between ticks
		std::map<std::string, int> GenOwned;
		double CoinFraction = 0.0;
		int GenCount(const std::string& id) const;
		bool GenOpen(const std::string& id) const;
		double GenCost(const std::string& id) const;
		double GenMultiplier(const std::string& id) const;   // x factor per milestone reached
		int GenNextMilestone(const std::string& id) const;   // 0: none left
		double GenRate(const std::string& id) const;         // coins a second of all of that one
		double CoinsPerSecond() const;
		bool CanBuyGen(const std::string& id) const;
		bool BuyGen(const std::string& id);
		bool StepMet(const Economy::Step& st) const;
		// a counting step's count and its target (need 0: a goal or hito, shown by its own line)
		void StepCount(const Economy::Step& st, int& have, int& need) const;
		const Economy::Step* CurrentStep() const;
		void AdvanceSteps();
		std::map<std::string, float> AutoTimer;  // the built goals that work alone: seconds to the next piece
		int AutoWorked = 0;
		std::string ToolId = "hands";             // the active tool (a slot of Slots())
		std::map<std::string, int> PerkLevel;
		std::vector<NodeInstance> Nodes;
		std::vector<SiteInstance> Sites;
		std::vector<HitoInstance> Hitos;           // economy.json hitos, in order
		int HitosOpened = 0;                       // works finished (the app floats what they opened)
		std::vector<float> Floating;               // the flume: seconds each log still floats
		int FlumeArrived = 0;
		int TotalStrikes = 0;
		int CoinsEarned = 0;
		int AutoHauled = 0, AutoPlanted = 0;   // the automations' count (the app floats what they did)
		int Streak = 0;                         // Golpe a tiempo: strikes on the beat in a row
		std::vector<float> Rolling;             // the chute: seconds each log still rolls
		int ChuteArrived = 0;
		int ChainFelled = 0;
		std::vector<Bot> Bots;
		int BotFelled = 0, BotCarried = 0, BotPlanted = 0;
		float Clock = 0.0f;
	};

	const char* NodeStateName(NodeState s);
}
