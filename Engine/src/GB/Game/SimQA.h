#pragma once
#include "GB/Game/CharacterController.h"
#include "GB/Game/Entity.h"
#include "GB/Game/ForestSeeding.h"
#include "GB/Game/ClanHostility.h"
#include "GB/Game/Clans.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/WorldDirector.h"
#include "GB/Gameplay/Combat.h"
#include "GB/Gameplay/Ecology.h"
#include "GB/Gameplay/GameplayWorld.h"
#include "GB/Gameplay/Interactives.h"
#include "GB/Gameplay/Items.h"
#include "GB/Gameplay/Resources.h"
#include "GB/Gameplay/WorldResources.h"
#include "GB/Navigation/NavGrid.h"
#include <deque>
#include <set>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace GB
{
	struct GeneratedWorld;

	// Simulation QA (H20): the invariants a living tribe must keep at every step, the metrics of a run, and a headless harness that runs a whole tribe on
	// a generated world (CPU only: WorldGenerator::GenerateData, the resource nodes the data spreads over it, the real navigation grid) for days of
	// simulated time. The same table of checks is used by the seed sweep of the simulation (tests/sim_sweep_test.cpp), by `qa sim` in the editor (a
	// headless run of the current scene) and by the editor's QA panel (the live scene, checked as it runs). See docs/QA_SIMULACION.md.
	//
	// Extending it (another lane adds a system): write a function that looks at a SimView and reports what is wrong with SimReport::Add, and append it
	// to the invariants of MakeDefaultSimChecks() (a metric: to its metrics), or `Add` it to the SimCheckRegistry a SimMonitor is built with. Nothing
	// else changes: the sweep, `qa sim` and the panel pick it up.

	// What the checks look at. Pointers the host fills; a check skips what is missing.
	struct SimView
	{
		const Tribe* Clan = nullptr;     // (not "Tribe": a member may not share the name of a type it uses)
		const ClanWorld* Clans = nullptr;   // H13: every clan of the world (the "clans" and "territory" checks; null: one tribe alone)
		const GameplayWorld* Gameplay = nullptr;
		const EntityWorld* Entities = nullptr;
		double Clock = 0.0;   // seconds of simulation
		// Whether a point can be stood on: "" when it can, else what is wrong ("in water 1.6 m deep", "inside an obstacle", "off the map").
		std::function<std::string(const glm::vec2&)> Ground;
		// T245: metres of water over the ground at a point (0 dry; null: not checked). The "buildings" check looks under every footprint with it.
		std::function<float(const glm::vec2&)> WaterDepth;
	};

	// Where a member is: its abstract agent's place when the tribe simulates it without its body, else its body's.
	glm::vec2 SimMemberPosition(const TribeMember& m);

	// What the checks of a run remember from one step to the next (stuck members, failures over time). One per run; Reset() forgets.
	struct SimTrack
	{
		struct Member
		{
			int Failures = 0;
			std::deque<double> FailedAt;   // when its recent failed trips happened
			glm::vec2 Pos{ 0.0f };
			std::string Doing;             // job and detail when it last moved
			double StillSince = -1.0;
			bool Seen = false;
			std::string Role;              // its trade when last sampled (the metric of trade changes)
			// H9: what it had done when it died (a dead member never acts again: these never change)
			bool DeadSeen = false;
			glm::vec2 DeadPos{ 0.0f };
			int DeadCount = 0;             // Deposited + Made + Meals at death
		};
		std::map<std::string, Member> Members;
		// The tribe's log, read as it grows (the monitor fills NewLines before each check): what a member made, what an experiment spoilt and
		// what was discovered are said there, and some checks and metrics need exactly that.
		struct Line { double At = 0.0; std::string Who, Text; };
		std::vector<Line> NewLines;
		std::string LastLog;                          // the last line already read
		std::map<std::string, int> MadeBy;            // item -> things made (H2, H11)
		std::map<std::string, int> Spoiled;           // item -> units an experiment spoilt (H11)
		int FailedTries = 0;                          // experiments that found nothing
		std::vector<std::string> Discoveries;         // "Flint knapping 812 s (Ana, by experimenting)", in order
		std::set<std::string> ClanTechs;              // what the clan knew at the last look
		std::vector<std::string> ClanGains;           // "flint_knapping 900 s": when the clan came to know each technology
		// H12: the party members of each finished expedition not yet seen back home (expedition id -> member -> when it ended), and the moves of the
		// camp not yet checked (each needs its members at the new camp).
		std::map<int, std::map<std::string, double>> Away;
		std::set<int> SeenExpeditions;
		size_t SeenMoves = 0;
		double LastMoveAt = -1.0;
		std::map<std::string, double> NotArrived;     // member -> when the last move began, until it stood at the new camp
		std::map<std::string, std::pair<size_t, float>> Wounds;   // H14: member -> its wounds and their total severity at the last check
		double ReturnGrace = 900.0;                  // seconds a party member may take to come home after its expedition ends
		double ArriveGrace = 1800.0;                  // seconds a member may take to reach a new camp
		std::map<std::string, float> SiteProgress;    // H8: how far each construction site was built at the last look (it never goes back)
		double FailWindow = 600.0;   // seconds over which failed trips are counted ...
		int FailLimit = 8;           // ... and how many make a member "stuck failing"
		double StillLimit = 900.0;   // seconds a member may stay on the same spot with the same busy job
	};

	// A broken invariant: which check, about what (a member, a node, "store"), what was wrong, when it was first and last seen and how many times.
	struct SimFinding
	{
		std::string Check, Subject, What;
		double First = 0.0, Last = 0.0;
		int Count = 0;
	};

	// Collects what the checks find during one step.
	class SimReport
	{
	public:
		void Add(const std::string& subject, const std::string& what) { Items.push_back({ m_Check, subject, what, 0.0, 0.0, 1 }); }
		void Begin(const std::string& check) { m_Check = check; }
		std::vector<SimFinding> Items;
	private:
		std::string m_Check;
	};

	// One invariant: a name (short, for the panel and the logs), what it promises, and the function that checks it.
	struct SimInvariant
	{
		std::string Name, Promise;
		std::function<void(const SimView&, SimTrack&, SimReport&)> Check;
	};


	// The metrics of a run.
	struct SimMetrics
	{
		int Members = 0, Alive = 0, Deaths = 0, Failures = 0, Meals = 0, Made = 0, Deposited = 0;
		int RoleChanges = 0;                    // H7: times a member changed its trade during the run (the review of the trades)
		std::map<std::string, int> DeathsBy;    // cause -> deaths
		std::map<std::string, int> Gathered;    // item -> units that came out of nodes into the members' bags
		long Samples = 0, IdleSamples = 0;      // member-steps alive, and those with nothing to do (rest)
		double Seconds = 0.0;
		bool Fire = false, FireLit = false;
		std::map<std::string, int> MadeBy;      // item -> things made (from the log)
		std::map<std::string, int> Spoiled;     // H11: item -> units spoilt by failed experiments
		int Experiments = 0, FailedTries = 0;   // H11: tries made (failed + discoveries by trying)
		std::vector<std::string> Discoveries;   // H11: "Flint knapping 812 s (Ana, by experimenting)": who found or learnt what and when
		std::vector<std::string> ClanGains;     // H11: "flint_knapping 900 s": when the clan came to know each technology it did not start with
		int Expeditions = 0, ExpeditionsFound = 0, Migrations = 0;   // H12: parties sent (and those that found what they looked for), camps moved
		int RegionsKnown = 0;                   // H12: regions the clan's atlas knows something of
		int Births = 0, Population = 0, PeakPopulation = 0;   // H9: children born, the living at the end and the most there were
		std::map<std::string, int> SpoiledFood, Intermediates, Harvests;   // H18: units that went off, made by "make" jobs (production chains), harvested
		int Hauled = 0;                                       // H18: units hauled from the stockpiles to the main store
		std::map<std::string, double> Extra;    // what the registry's metrics add
		double IdlePercent() const { return Samples ? 100.0 * static_cast<double>(IdleSamples) / static_cast<double>(Samples) : 0.0; }
		// One line: "alive 6/6 | gathered berry 41, wood 22 | idle 23% | failures 1 | deaths 0 | meals 54 | made 2 | deposited 80 | fire lit".
		std::string Line() const;
	};

	// A metric another system adds: called at the end of a run (and when the panel refreshes) to fill SimMetrics::Extra.
	struct SimMetricDef
	{
		std::string Name;
		std::function<void(const SimView&, SimMetrics&)> Measure;
	};

	// The checks a monitor runs: the invariants and the metrics of a run. A plain value, not a global table: whoever builds a SimMonitor decides
	// which checks it carries, so a test can run one invariant alone and another system's lane adds its own to a copy of the defaults.
	struct SimCheckRegistry
	{
		std::vector<SimInvariant> Invariants;
		std::vector<SimMetricDef> Metrics;

		void Add(SimInvariant invariant) { Invariants.push_back(std::move(invariant)); }
		void Add(SimMetricDef metric) { Metrics.push_back(std::move(metric)); }
	};

	// The checks GB ships with. Invariants: counts, claims, stuck, deaths, store, fire, positions, ground, for H7 board and skills, for H11 knowledge,
	// for H12 expeditions and migration, for H9 + H10 society and for H8 buildings (see the .cpp and docs/QA_SIMULACION.md). Each call returns a
	// new registry the caller owns and may extend.
	SimCheckRegistry MakeDefaultSimChecks();

	// Runs its checks over a view and keeps what it found and the metrics. The host calls Step after each simulation step (or every few).
	class SimMonitor
	{
	public:
		SimMonitor();   // with MakeDefaultSimChecks()
		explicit SimMonitor(SimCheckRegistry checks) : m_Checks(std::move(checks)) {}
		const SimCheckRegistry& Checks() const { return m_Checks; }

		void Reset();
		// Checks every invariant now. Returns how many findings this step made.
		int Step(const SimView& view);
		// Samples the metrics (idle time) without checking: for steps between two checks.
		void Sample(const SimView& view);
		// Closes the metrics with the final state of the tribe (deaths, meals, failures...) and the metric table.
		void Finish(const SimView& view);
		// A member's bag received `count` of `item` from a node (the ResourceSystem's yield): the "gathered" metric.
		void NoteYield(const std::string& item, int count) { m_Metrics.Gathered[item] += count; }

		const std::vector<SimFinding>& Findings() const { return m_Findings; }
		int Violations() const { return static_cast<int>(m_Findings.size()); }
		// Findings per invariant (every invariant of the table is listed, with 0 when it held).
		std::map<std::string, int> CountByCheck() const;
		const SimMetrics& Metrics() const { return m_Metrics; }
		int Steps() const { return m_Steps; }
		// The findings as lines "[check] subject: what (x count, first at t s)", at most `max`.
		std::string Describe(size_t max = 12) const;
	private:
		void ReadLog(const SimView& view);   // the new lines of the tribe's log into m_Track (and its counters)
		SimCheckRegistry m_Checks;
		SimTrack m_Track;
		std::vector<SimFinding> m_Findings;
		std::map<std::string, size_t> m_Index;   // check + subject + what -> finding
		SimMetrics m_Metrics;
		int m_Steps = 0;
	};

	// ---------------------------------------------------------------- the headless harness

	// A stand-in body for a tribe member that walks the real navigation grid: it carries out the same task text an actor does (goto, wait, ability) with
	// an AbstractAgent that follows the grid's paths with the member's profile, so it goes round water and walls, and a goal it cannot reach fails as it
	// would for an actor. No animation, no physics: what the sweep needs is the decisions, the needs and the economy, at thousands of steps per second.
	class SimBody : public ITribeBody
	{
	public:
		SimBody(std::string name, GameplayWorld& gameplay, const EntityWorld& entities, const NavGrid& nav, const ItemLibrary& items, glm::vec2 start);
		bool Busy() const override { return m_Agent.Busy(); }
		bool Failed() const override { return m_Agent.Failed(); }
		std::string Error() const override { return m_Agent.Error(); }
		glm::vec2 Position() const override { return m_Agent.Position(); }
		bool Do(const std::string& tasks, std::string& error) override { return m_Agent.Do(tasks, error); }
		Inventory& Bag() override { return m_Bag; }
		bool CanStandAt(const glm::vec2& p) const override { return !m_Nav.Ready() || m_Nav.Walkable(p, m_Profile); }
		float WaterDepthAt(const glm::vec2& p) const override;   // T245: the world's water over its ground there (as the "buildings" check reads it)
		bool CanReach(const glm::vec2& to) const override;
		void Teleport(const glm::vec2& p) override { m_Agent.Place(p); }
		void SetSuspended(bool on) override { m_Suspended = on; }
		void SetNavigation(const NavProfile& profile) override { m_Profile = profile; }
		bool Route(const glm::vec2& from, const glm::vec2& to, float reach, std::vector<glm::vec2>& points) const override;
		bool MayPlan() override { return m_Nav.AllowPlan(&m_Ticket); }   // H16: the plan budget, when the run has one (SimSetup::PlanBudget)
		void Update(float dt);
		// The walls this body cannot stand in (the world's trunks and rocks): the abstract agent walks straight lines and routes, and a work point
		// can fall inside a rock's circle, so after each step it is pushed out to the edge, as the character controller of a real actor does.
		void SetObstacles(const CharacterWorld* world) { m_Obstacles = world; }
		void Nudge(const glm::vec2& p) { m_Agent.Push(p); }   // T6: out of a wall that went up where it stood (its tasks go on)
		bool Suspended() const { return m_Suspended; }
		const Inventory& Carried() const { return m_Bag; }
	private:
		std::string m_Name;
		GameplayWorld& m_Gameplay;
		const EntityWorld& m_Entities;
		const NavGrid& m_Nav;
		const ItemLibrary& m_Items;
		AbstractAgent m_Agent;
		Inventory m_Bag{ 12, 0.0f };
		NavProfile m_Profile;
		bool m_Suspended = false;
		const CharacterWorld* m_Obstacles = nullptr;
		PlanTicket m_Ticket;
	};

	// What a headless run is made of.
	struct SimSetup
	{
		const GeneratedWorld* World = nullptr;   // required; must outlive the run
		int Members = 4;                          // when Roster is empty: that many
		// T310: the first clan (the player's) founded with this many people chosen by the founding (GB/Game/Founding.h) with its kit's extra, as GB.exe's
		// `shell new ... party <n>`; the further clans keep their share of Members. 0: as before (the first clan's share of Members, the base kit).
		int Party = 0;
		std::vector<std::pair<std::string, std::string>> Roster;   // name, role (empty: Members members named by the data, trades from Tribe::PlanRoles as `tribe build`)
		float ResourceDensity = 1.0f;             // of the wild nodes PlanWorldResources spreads (when there is no Scene)
		const NatureConfig* Nature = nullptr;     // forests, stony ground and flower beds on top of them (PlanWorldNature, which then takes its density from Nature->Abundance); null = none
		// T118: no wild nodes but a patch of resources by each starting camp (the first and the terrain graph's next sites), as the editor's
		// `village ... patches` founds the clans of a world of kilometres; GBSim sets it with --graph --patches. False: the wild nodes (T399: what
		// `village` plants by default on every world, and GBSim --graph then with Nature, as `resources world`).
		bool CampPatches = false;
		// T402 (ARRANQUE_NOMADA D3.1, Q3): the nomad start, as `village ... nowell`: no starting clan gets a well, they drink at the shore (tribe.shore).
		// The clans a split founds later and the wells a big village digs keep theirs. GBSim --no-well.
		bool NoWell = false;
		// GB.exe's start (`village` on a generated world: `tribe build` and `clan new`): the first camp where the site choice says (BestSite over the
		// scene's nodes, as `tribe build`), the further clans with the editor's site chooser (SettlementSiteChooser) at least ClanApart apart. With
		// GBSim --game (the editor's world and its wild nodes) the clans settle where GB.exe settles them. False: the old run's camps.
		bool GameStart = false;
		bool Abstract = false;                   // the viewer far away: every member is an abstract agent (H6 level of detail)
		float Step = 0.1f;                        // seconds per simulation step
		int CheckEvery = 1;                       // run the invariants every this many steps (the metrics are sampled at every one)
		// Optional: a scene to start from (the editor's current one, with its nodes, well and members' entities) instead of planting the world's
		// resources; the camp, the store (Inventory JSON) and the content (when null, era 1 built in).
		const EntityWorld* Scene = nullptr;
		bool HasCamp = false;
		glm::vec2 Camp{ 0.0f };
		std::string Store;
		std::map<std::string, std::string> Bags;   // member -> what it carries (Inventory JSON): its tools above all
		const ItemLibrary* Items = nullptr;
		const RecipeBook* Recipes = nullptr;
		const std::map<std::string, ResourceNodeDef>* Nodes = nullptr;
		const TribeConfig* Config = nullptr;     // roles, work rules (H7), agenda and economy of the clan (null: the built-in ones)
		const DiplomacyRules* Diplomacy = nullptr;   // the content's "diplomacy" (null: the built-in rules; the long runs read theirs, as the editor does)
		const GB::CombatRules* CombatRules = nullptr;    // the content's "combat" (null: the built-in rules)
		const SocietyMetricRules* Metrics = nullptr; // T204: the content's "metrics" (null: the built-in weights; only the measure of the society reads them)
		const DirectorRules* Director = nullptr;     // T195: the content's "director" (null: the built-in rules; the director only reads until it is given an order)
		// with Combat: the species of the content; the game of social.hunting.wildlife is let loose round each camp (as the editor does), so the
		// clans hunt (meat and hides: cooking, hide working, the way to the later eras). Null: no animals, as before
		const std::map<std::string, SpeciesDef>* Species = nullptr;
		const TechTree* Techs = nullptr;         // H11: the technologies (null: the built-in DefaultTechs(), what the era1 pack says)
		const RegionMap* Regions = nullptr;      // H12: the regions (null: cut from the world with the clan's rules and the planned nodes); must outlive the run
		const std::map<std::string, BuildingDef>* Buildings = nullptr;   // H8: with them the clan builds (null: it builds nothing, as before); must outlive the run
		const EnsembleRules* Ensembles = nullptr;   // with Buildings: the sets of buildings that give more together (GB/Game/Ensembles.h; null: none, as before)
		// H16, scale: several clans on the world (a ClanWorld; the first is the tribe of the run, Brain()). Members are shared out among them and each
		// further clan settles where ClanWorld::ChooseHome says (at least ClanApart from every camp), with a well of its own.
		int Clans = 1;
		std::vector<std::string> Know;           // V5: technologies every clan starts knowing, with all they require (a run at the door of an era)
		float ClanApart = 70.0f;
		int ThinkPerFrame = -1;                  // the clan world's shared budget of thinking turns (-1: its default; see ClanWorld::ThinkPerFrame)
		int PlanBudget = 0;                      // searches of the grid per step, shared fairly by every body (0: no budget, as before H16)
		int PathCache = 0;                       // paths the grid keeps for repeated trips (NavConfig::PathCache; 0: none, as before H16)
		int PlanCells = 0;                       // cells the searches of a step may open in all (NavConfig::MaxExpandedPerFrame; 0: no limit)
		bool ViewerAtCamp = false;               // the viewer at the first camp: its members are full, those of camps beyond DetailRadius abstract
		// H14 in the scale runs: a combat system shared by the clans (threats, fights, raids); `HostileClans`: every pair of clans starts hostile
		bool Combat = false;
		bool HostileClans = false;
		// The telemetry of the run (GB/Telemetry/TelemetrySink.h), already started by the host: every clan writes to it. Null = off.
		class TelemetrySink* Telemetry = nullptr;
		double TelemetryEvery = 60.0;
		// T0: a game, not a test: every system takes its seed from the world's (the master seed, GB/Game/GameSeeds.h) instead of the fixed one of its
		// rules (knowledge, society, social, exploration, diplomacy, combat, ecology). GBSim sets it; the tests keep the rules' seeds (false).
		bool GameSeeds = false;
	};

	// A tribe living on a generated world with no window: the harness of the simulation sweep and of `qa sim`. Deterministic: the same setup gives
	// the same run, step for step (Fingerprint).
	class SimRun
	{
	public:
		explicit SimRun(const SimSetup& setup);
		~SimRun();
		bool Ok() const { return m_Error.empty(); }
		const std::string& Error() const { return m_Error; }
		void Run(double seconds);
		void Finish() { m_Monitor.Finish(View()); }
		SimView View() const;
		std::string Fingerprint() const;

		const Tribe& Brain() const { return m_Tribe; }
		Tribe& Brain() { return m_Tribe; }   // (a test may steer it: move the camp, shout...)
		const SimMonitor& Monitor() const { return m_Monitor; }
		const NavGrid& Navigation() const { return m_Nav; }
		const CharacterWorld& Ground() const { return m_Ground; }
		double Clock() const { return m_Clock; }
		size_t Nodes() const { return m_NodeCount; }
		// D55: the wild nodes the run planted (PlanWorldNature/PlanWorldResources; empty when it started from a scene or with camp patches)
		const std::vector<ResourceSpot>& Spots() const { return m_Spots; }
		glm::vec2 Camp() const { return m_Tribe.Config.Economy.Camp; }
		// H16: the clan world (its clans, when the setup asked for more than one; the first is Brain()) and what the last step cost.
		const ClanWorld& Clans() const { return m_Clans; }
		// T195: the director of the run (GBSim --director=<day>:<order> runs its Command between steps)
		WorldDirector& Director() { return m_Director; }
		const WorldDirector& Director() const { return m_Director; }
		const CombatSystem& Combat() const { return m_Combat; }
		size_t Bodies() const { return m_Bodies.size(); }
		struct StepCost
		{
			double BodiesMs = 0.0, TribesMs = 0.0, ThinkMs = 0.0, DiplomacyMs = 0.0, CombatMs = 0.0, Ms = 0.0;   // wall time (the simulation never reads it)
			int Thinks = 0, Due = 0;
			NavFrameStats Plans;
		};
		const StepCost& LastCost() const { return m_Cost; }
		// T6: the buildings as walls of the grid (BuildingObstacles, as the editor's PlayerMode::MakeHost): the circles standing now, how many times
		// the grid was redone for them, and how many members a new wall caught where they stood (moved to the nearest open cell).
		struct WallStats { size_t Circles = 0; int Syncs = 0; int Evicted = 0; };
		const WallStats& Walls() const { return m_Walls; }

	private:
		void Frame();
		void SyncBuildingWalls();
		void SetUpClan(Tribe& t, const std::string& name, const glm::vec2& home, bool well = true);   // (T402: well false, the nomad start)
		void DigWell(const std::string& name, const glm::vec2& at);
		// T343: the world's trees and rocks for the clans (Tribe::SetScenery): "Tree N" is world.Trees[N - 1] and its wall, as the editor names
		// them. Removing one takes its circle out of the ground's walls and redoes the grid around it.
		SceneryHost MakeScenery();
		bool RemoveScenery(const std::string& name);
		SceneryProp SceneryAt(size_t index) const;
		static constexpr float kSceneryCell = 16.0f;

		SimSetup m_Setup;
		std::string m_Error;
		ItemLibrary m_Items;
		RecipeBook m_Recipes;
		std::map<std::string, ResourceNodeDef> m_Defs;
		TechTree m_Techs;
		RegionMap m_Regions;
		std::vector<ResourceSpot> m_Spots;   // the wild nodes planned (none when the run starts from a scene)
		EntityWorld m_Entities;
		GameplayWorld m_Gameplay;
		ResourceSystem m_Resources;
		ForestSeeding m_Forest;            // T425: the forest sows itself (after m_Resources.Turn, as the editor)
		ForestSeeding::Host m_ForestHost;
		InteractiveSystem m_Rules;
		BuildingSystem m_Builds;   // H8 (only with SimSetup::Buildings)
		CombatSystem m_Combat;            // H14 (only with SimSetup::Combat): the fights of every clan of the run
		EcologySystem m_Ecology;          // the wild animals (only with SimSetup::Combat and Species)
		HostilityTable m_Hostility;
		ClanHostility m_ClanHostility;
		Tribe m_Tribe;
		CharacterWorld m_Ground;
		NavGrid m_Nav;
		size_t m_GroundStatics = 0;                  // T6: the world's own trunks and rocks in m_Ground.Obstacles; the building walls come after them
		size_t m_SceneryFirst = 0;                   // T343: where the world's trees (then its rocks) start in m_Ground.Obstacles
		std::vector<bool> m_SceneryGone;             // T343: per tree, then per rock: cleared away (its wall is no longer in the list)
		std::map<std::pair<int, int>, std::vector<size_t>> m_SceneryCells;   // T343: the trees and rocks by cells of kSceneryCell metres
		std::vector<CircleObstacle> m_BuildingWalls; // T6: as last synced
		WallStats m_Walls;
		std::vector<std::unique_ptr<SimBody>> m_Bodies;
		std::map<std::string, size_t> m_Index;
		SimMonitor m_Monitor;
		double m_Clock = 0.0;
		long m_Frames = 0;
		size_t m_NodeCount = 0;
		ClanWorld m_Clans;   // (declared after the tribe: destroyed first, so it unhooks m_Tribe while it lives)
		WorldDirector m_Director;   // T195: the god of the run (its clans are m_Clans: a run of one clan has none for it)
		StepCost m_Cost;
	};

	// "" when a point of a CharacterWorld can be stood on (dry or wadeable, not inside a static obstacle, on the map), else what is wrong.
	std::string SimGroundAt(const CharacterWorld& world, const glm::vec2& p, float maxWade = 1.0f);
	// T245: metres of water over the ground of a CharacterWorld at a point (0: dry, or a world with no water).
	float SimWaterDepth(const CharacterWorld& world, const glm::vec2& p);
}
