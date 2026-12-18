#pragma once
#include "GB/AI/Abstract.h"
#include "GB/AI/Memory.h"
#include "GB/AI/Mind.h"
#include "GB/AI/Needs.h"
#include "GB/AI/Perception.h"
#include "GB/AI/Utility.h"
#include "GB/Game/Chronicle.h"
#include "GB/Game/ClanExplore.h"
#include "GB/Game/ClanJournal.h"
#include "GB/Game/ClanLogistics.h"
#include "GB/Game/ClanTelemetry.h"
#include "GB/Game/ColonyAutonomy.h"
#include "GB/Game/Conflict.h"
#include "GB/Game/DataNeeds.h"
#include "GB/Game/Earthworks.h"
#include "GB/Game/Economy.h"
#include "GB/Game/Ensembles.h"
#include "GB/Game/Entity.h"
#include "GB/Game/Exploration.h"
#include "GB/Game/History.h"
#include "GB/Game/JobBoard.h"
#include "GB/Game/Skills.h"
#include "GB/Game/Knowledge.h"
#include "GB/Game/Logistics.h"
#include "GB/Game/PlayerMember.h"
#include "GB/Game/Society.h"
#include "GB/Game/VillageLayout.h"
#include "GB/Game/FoundingRules.h"
#include "GB/Game/Social.h"
#include "GB/Game/ClanPerception.h"
#include "GB/Game/ClanTrails.h"
#include "GB/Game/ClanWork.h"
#include "GB/Game/TribeBias.h"
#include "GB/Game/TribeContext.h"
#include "GB/Game/TribeTypes.h"
#include "GB/Game/Production.h"
#include "GB/Game/Scenery.h"
#include "GB/Game/Schedule.h"
#include "GB/Game/SettlementPlanner.h"
#include "GB/Game/Housing.h"
#include "GB/Game/ShoreWater.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/Ecology.h"
#include "GB/Gameplay/GameplayWorld.h"
#include "GB/Gameplay/Interactives.h"
#include "GB/Gameplay/SiteChoice.h"
#include "GB/Gameplay/Items.h"
#include "GB/Navigation/NavGrid.h"
#include <algorithm>
#include <functional>
#include <glm/glm.hpp>
#include <map>
#include <memory>
#include <set>
#include <unordered_map>
#include <string>
#include <vector>

namespace GB
{
	class TelemetrySink;
	// T10 K4b-2: the colony's state (GB/Game/ColonyState.h) and its parts, each in its own header (Tribe.h only names them)
	struct ColonyState;
	class ClanStores;
	class ColonyDesignations;
	class ColonyOrders;
	class FarmZones;
	class HouseModules;
	class Households;   // T10 K13: the households and their houses (GB/Game/Households.h)
	class WorkReach;    // O5: the work reach (GB/Game/WorkReach.h)
	class MealLog;
	class RecipeChoices;
	class ResearchQueue;
	class Routes;
	class StockGoals;
	class WorkPriorities;
	class Workshops;
	class ITribeExtension;   // T10 K5: a feature hooked into the tribe (GB/Game/TribeExtension.h)
	// The first tribe (H2 + H3 put together, now driven by the brain of H5 + H6): a handful of workers with a role each who, with no one steering them,
	// gather, carry to a shared store, make their tools there and light a campfire. It is the simplest "society": the same abilities, items and resource
	// nodes the player uses, so what a worker does is what the player could do. Deterministic: ties go to the first option and nothing is random.
	//
	// Each worker is an agent (see GB/AI): it SEES (a cone with obstacles) and HEARS (axe blows, steps, shouts) and remembers what it learned in its
	// own spatial memory, which it shares with the clan's at the camp; its NEEDS (hunger, thirst, rest, warmth, safety, company) are attributes of its
	// ability system; and every few seconds it lists what it could do, scores each option from its needs, its role and what it remembers (utility AI),
	// picks one with hysteresis and carries it out with task lists. The role is only a set of weights on the options ("forager" likes berries, the
	// "woodcutter" trees and the fire, the "miner" rocks); anyone helps with what the tribe lacks and eats, drinks and sleeps when it must.

	class Tribe
	{
		friend class StockGoals;      // T307: the stock goals of the clan (GB/Game/StockGoals.h), out of this class
		friend class Transplant;      // T325: moving a resource node (GB/Game/Transplant.h), out of this class
	public:
		TribeConfig Config;

		Tribe();
		~Tribe();   // T10 K4b-2: in Tribe.cpp (m_Colony's type is only declared here)
		Tribe(const Tribe&) = delete;   // T10 K1: never copied nor moved
		Tribe& operator=(const Tribe&) = delete;
		Tribe(Tribe&&) = delete;
		Tribe& operator=(Tribe&&) = delete;
		// T10 K4: the context of a component's call (GB/Game/TribeContext.h), for the components and their hosts; build it per call, keep
		// nothing. The const one is for the read-only calls (the const methods that hand on a const TribeContext&): the references it holds
		// are not const, so only a function that only reads may get it.
		TribeContext Context();
		TribeContext Context() const;
		void Bind(EntityWorld& entities, GameplayWorld& gameplay, const ItemLibrary& items, const RecipeBook& recipes, const std::map<std::string, ResourceNodeDef>& nodes);
		void AddMember(const std::string& name, const std::string& role, ITribeBody* body);
		// T10 K5: a feature hooked into the tribe (GB/Game/TribeExtension.h): the tribe owns it and calls its slots after its own work, in the
		// order they were added. Clear keeps them (like the configuration).
		void AddExtension(std::unique_ptr<ITribeExtension> extension);
		void Clear();
		void Update(float dt);
		// The clock of the world in seconds (seasons and the hour of the day follow it); without it the tribe uses its own time.
		void SetWorldClock(double seconds) { m_Clock = seconds; m_ClockSet = true; }
		// Where the camera is (x, z): members far from it are simulated as abstract agents. Without a viewer everyone is full.
		void SetViewer(const glm::vec2& pos) { m_Viewer = pos; m_HasViewer = true; }
		void ClearViewer() { m_HasViewer = false; }
		// ---- H16: what the brain costs, and a budget given from outside
		// The members that may look around and decide in the next calls to Update, set by whoever shares one budget among several tribes (ClanWorld's
		// ThinkPerFrame); -1: the tribe's own rule (ThinkPerFrame, or the turns needed so nobody falls behind, whichever is more).
		void SetThinkBudget(int thinks) { m_ThinkBudget = thinks; }
		// The turns needed in a step of `dt` so that no living member falls behind its DecisionSeconds (what the own rule never goes below).
		int ThinksNeeded(float dt) const;
		using FrameCost = GB::TribeFrameCost;
		const FrameCost& LastCost() const { return m_Cost; }
		// The wall time of every Update since the tribe was made (or cleared): its mean and its slowest, and how many there were (`village report`).
		double MeanUpdateMs() const { return m_CostTicks > 0 ? m_CostTotalMs / static_cast<double>(m_CostTicks) : 0.0; }
		double PeakUpdateMs() const { return m_CostPeakMs; }
		long long UpdateCount() const { return m_CostTicks; }
		int AbstractCount() const { int n = 0; for (const TribeMember& m : m_Members) if (m.Abstract) ++n; return n; }
		// Takes a member out of the tribe (its claims go too). False when there is none with that name.
		bool RemoveMember(const std::string& name);
		// The hours of the day: 1 for a normal hour; what the daily agenda makes of an option now (see IA.md). With a role, that role's agenda.
		float AgendaFactor(const std::string& kind, float hour, Season season) const { return AgendaFactor(std::string(), kind, hour, season); }
		float AgendaFactor(const std::string& role, const std::string& kind, float hour, Season season) const;
		// How a member walks now: its role's profile with the load of its bag (see TribeRole::Nav).
		NavProfile Navigation(const TribeMember& m) const;
		// Whether an item is food for the tribe, and the stock it wants of an item (see TribeEconomy).
		bool IsFood(const std::string& item) const;
		float StockWanted(const std::string& item) const;
		// How much a role likes an option: a node id ("flint_outcrop", weighed by its kind when the role does not name it) or "fire" (see TribeRole).
		float RoleWeight(const std::string& role, const std::string& kind) const;
		// ---- H7: aptitudes, derived roles and the job board (TribeWork.cpp)
		// How much a member likes an option: its role's weight plus what its aptitude for the option's family adds (SkillRules::Weight).
		float MemberWeight(const TribeMember& m, const std::string& kind) const;
		// The aptitude family of a node id or an option name ("" = none) and a member's level in it.
		std::string SkillFamilyOf(const std::string& kind) const { return SkillFamily(Config.Work.Skills, kind, &m_Defs); }
		float SkillOf(const TribeMember& m, const std::string& family) const { return SkillLevel(m.Skills, family); }
		// The roles a clan of `count` members should have, from its needs (the stock it wants of what each role gathers best, and the campfire):
		// the i-th entry is the role of the i-th member. Deterministic. With `current`, the needs of now (what the store lacks) weigh in too.
		std::vector<std::string> PlanRoles(int count, bool current = false) const;
		const JobBoard& Board() const { return m_Board; }
		// The job board for people: one line per job, then who holds what.
		std::string JobsReport() const;
		// Refreshes the job board and reviews the trades at once (they also run on their own clocks inside Update).
		void PostJobs();
		bool ReviewRoles();
		const std::map<std::string, ResourceNodeDef>& NodeDefs() const { return m_Defs; }

		// ---- the settlement (H8): buildings by phases, planned from the clan's needs (Settlement.cpp). Without buildings the tribe builds nothing.
		// The defs must outlive the tribe (the editor's BuildingSystem::Defs); the sites are entities with the tags of GB/Gameplay/Buildings.h.
		// With buildings the tribe also tells the economy (H18) where the stations of its buildings are (SetStations) and what its sites still need (SetDemand).
		void SetBuildings(const std::map<std::string, BuildingDef>* defs);
		// ---- T5c: trails and built paths (Trails.cpp): the clan's grid of worn ground, how fast a member walks at a place, and for people.
		const TrailState& Trails() const { return m_TrailsPart.State(); }
		TrailState& Trails() { return m_TrailsPart.State(); }
		float TrailPace(const glm::vec2& at) const;
		std::string TrailsReport() const;
		// Who reads the ground again when a trail's tier changes (the editor: its navigation grid's UpdateRegion over the rectangle min..max, x z).
		// Called within Update, so a run is the same whatever its frames. Unset: nobody (a test, a headless run).
		void SetTrailNavigation(std::function<void(const glm::vec2& min, const glm::vec2& max)> refresh) { m_TrailsPart.SetNavigation(std::move(refresh)); }
		// O5: the clan's work reach (GB/Game/WorkReach.h): reach.Now(Context()) gives R, its centre and its parts. Never null.
		const WorkReach& Reach() const { return *m_ReachPart; }
		const std::map<std::string, BuildingDef>* Buildings() const { return m_Buildings; }
		// The finished buildings of the camp (what makes a clan's claims stronger, H13).
		int BuildingCount() const;
		// The height of the ground (x, z), for the sites; without it the camp's height.
		void SetGround(std::function<float(float, float)> height) { m_Ground = std::move(height); }
		// The land's fertility (0..1) at x, z (the world's mask: GeneratedWorld::FertilityAt): the soil a new field's plots start with, when the
		// farming rules have soil (SoilRules). Unset: fields of no known soil (as before).
		void SetSoil(std::function<float(float, float)> fertility);   // (UNI-2: FarmZones keeps it, GB/Game/FarmZones.h)
		const std::function<float(float, float)>& Soil() const;
		// Who puts a well where a dug well (BuildingDef::Well) stands: the host builds the interactive called `name` and its ability system.
		void SetWellDigger(std::function<void(const std::string& name, const glm::vec2& at)> dig) { m_DigWell = std::move(dig); }
		// T343: the trees and rocks of the scenery (GB/Game/Scenery.h): a farm zone painted over one clears it (FarmZones). None: they wall plots.
		void SetScenery(SceneryHost scenery) { m_Scenery = std::move(scenery); }
		const SceneryHost& Scenery() const { return m_Scenery; }
		// Whether a tech is known, for a tribe without technologies (SetTechs); with them, what the members know decides (ClanKnowledge, H11).
		void SetTechCheck(std::function<bool(const std::string&)> knows) { m_KnowsTech = std::move(knows); }
		// Beds in the finished shelters of the camp (the society, H9, counts a roof as shelter for births).
		int Beds() const;
		// D110 (TribeSociety.cpp): the beds nobody sleeps in once everyone has one (a barracks' too: Households::FreeRoom), for the interface; and who
		// could come from outside now: Count the most the beds allow (2, 1) and Why "someone may come ...", or 0 and why nobody can (NewcomersWait)
		int FreeBeds() const;
		NewcomerArrival NewcomerOutlook() const;
		// N1 (docs/PLAN_SIMULACION_NATURAL.md): the households: a couple and their children; a grown child without a partner lives with its mother
		// (else its father), and anyone else alone. Each has a house of its own, kept once given (a finished shelter: the biggest households
		// choose first). Its members sleep in it; a new house is built where the household's work and kin are near (PlanSettlement).
		using Household = GB::TribeHousehold;
		const std::vector<Household>& Households() const;   // (T10 K13: out of line, GB/Game/Households.h)
		// H3: who has a bed, who sleeps out, begs or lives on the outskirts (GB/Game/Housing.h)
		const HousingLedger& Housing() const;   // (UNI-2: Households keeps it, GB/Game/Households.h)
		const Household* HouseholdOf(const std::string& member) const;
		const Household* HouseholdAt(const std::string& building) const;   // whose house it is (nullptr: nobody's)
		// T388 (RECORRIDO_JUGADOR P-1 "nothing"): the player's clan of the colony. The host (WorldDirector::Update, as ResearchQueue::SetPlayer)
		// sets it; it is saved, so a loaded game's first tick already knows it (T376). Its planner places nothing (no site, no module, no work on
		// a house: the player places all of it) but still gives the houses to the households, says what stands and digs the wells; and its
		// homeless sleep in the spare beds of the houses (F5: one alone in a hut of five left four empty). Off: the clans of the AI, as before.
		void SetPlayerClan(bool on);
		bool PlayerClan() const;
		// T388: the living members whose household has no house and who find no free bed either (they sleep at the camp: the "homeless" alert)
		int Unbedded() const;
		std::map<std::string, int> NextStepNeeds() const { return GoalInputs(); }   // N5: what the clan's next experiment lacks (it trades for it)
		bool KnowsWhereToGather(const std::string& item) const { return KnowsNodeOf(item, false); }   // step 4: a node of it is known (by anyone of the clan)
		std::map<std::string, int> ForeignNeeds() const;   // V5: what its production chains want and it knows nowhere to gather (the tin of bronze: it trades for it)
		float HouseholdWorkAt(const Household& h, const glm::vec2& at) const;
		float HouseholdCommute() const;   // phase 3 of the village layout: metres from the houses to their work (Households::Commute; -1: no house)   // N7: where a household would go (T10 K13: out of line)
		// N1b: what a household keeps in its house (its food, by the clan's Property); nullptr = nothing yet
		const Inventory* Pantry(const std::string& household) const { const auto it = m_Econ.Pantries.find(household); return it != m_Econ.Pantries.end() ? &it->second : nullptr; }
		// A station is there: the camp's (Config.Econ.Production.CampStations) or a finished building's.
		bool StationAvailable(const std::string& station) const;
		// What the clan wants built now, most urgent first (empty without buildings, before the campfire and the tools, or with as many sites open as
		// EconomyRules::Construction allows for its members).
		// `anyTech`: as if every technology were known (what an unknown one would let the clan build: the goals of UpdateGoals)
		std::vector<BuildingNeed> BuildingNeeds(bool anyTech = false) const;
		// What the open sites still lack: item -> units not yet delivered nor on their way (what the job board would ask to gather or haul).
		std::map<std::string, int> SiteDemand() const;
		// One line per site and building: phase, work and what it lacks.
		std::string SettlementReport() const;
		std::vector<BuildingNeed> PublicBuildingNeeds() const { return BuildingNeeds(); }   // (for reports: what the planner wants now)
		bool CanBuild(const std::string& building) const;   // the clan knows how: no technology locks it, or a living member knows one that unlocks it (H11)
		SitePlacement SitePlacementFor(const BuildingDef& def) const;   // T237: what a new site of it must clear now (SiteFits), as the planner sees it
		// The same as data, for an interface that draws them: where each is, how far it is built and what it gives once done.
		using SettlementSite = GB::TribeSettlementSite;
		std::vector<SettlementSite> SettlementSites() const;
		// The village's layout (GB/Game/VillageLayout.h, docs/DISTRIBUCION_PUEBLO.md): the camp's grammar until the clan settles, then the one it
		// chooses from its site, weighed again as it grows; and the frame its new buildings are laid in (grammar, centre, street, lineage anchors).
		const VillagePlan& Village() const { return m_Village; }
		LayoutFrame VillageFrame() const;   // (with the village's buildings and sites round it: phase 3's repel and seek)
		// The work place of the item a household brings the greatest share of the clan's of (EconomyState::BroughtBy, BuildingDef::Works; at
		// least 35 % and 10 units): false when it is no one trade's.
		bool HouseholdWork(const std::string& household, glm::vec2& at) const;
		// The pyramid of needs as the clan lives it (JobRules::Survival*): days of food in hand (store and bags), how short of it the clan is (0 = it has
		// the days it wants, 1 = none) and the lowest tier not covered: "survival" (food), "warmth" (no fire and no roof), "safety" (a member afraid) or
		// "growth" (everything below is covered: tools, buildings, knowledge, company).
		float FoodDays() const;
		// How good life is in the clan, 0..1: its members' mood, its food laid by and a roof for all. A clan that lives well keeps its people
		// and draws others' (DiplomacyRules::Moving), widens its work reach once settled (ReachRules::PerQuality, GB/Game/WorkReach.h) and
		// specialises more (RoleRules::Specialise). (UNI-2: Households::QualityOfLife)
		float QualityOfLife() const;
		float FoodShortage() const;
		std::string MaslowTier() const;
		float SurvivalFactor(const Job& job) const;   // the pyramid on a job: food jobs worth more while the clan is short of food, the rest worth less
		// What the clan has lived through, row by row (Chronicle.h): `tribe chronicle`. It records by itself while the tribe is updated.
		Chronicle& Record() { return m_Journal.Record(); }
		const Chronicle& Record() const { return m_Journal.Record(); }
		// The telemetry of a run (GB/Telemetry/TelemetrySink.h): a row per member and per clan every `every` simulation seconds, the sheet of each individual when it
		// is first seen and every event. The sink belongs to the host and nothing reads it back, so the run is the same with it or without it. Null = off.
		void SetTelemetry(TelemetrySink* sink, int clanId = 0, double every = 60.0);
		TelemetrySink* Telemetry() const { return m_Telemetry.Sink(); }
		// V1: the history of the world (GB/Game/History.h) this clan writes its events to, as clan `clanId`, and its members' memories of them.
		// The clan world gives it (one history for every clan); null = none. Written only: nothing in the simulation reads it back.
		void SetHistory(WorldHistory* history, int clanId) { m_Journal.SetHistory(history, clanId); }
		WorldHistory* History() const { return m_Journal.History(); }
		int HistoryClan() const { return m_Journal.HistoryClan(); }
		// V4: the culture of the clan (GB/Game/Values.h: value -> -50..50), given by the clan world; a building that asks for a culture
		// (BuildingDef::Values) is only planned where the culture holds it. Empty: no culture (such buildings are never planned).
		void SetCulture(std::map<std::string, int> values) { m_Culture = std::move(values); }
		const std::map<std::string, int>& Culture() const { return m_Culture; }
		// V7: the ranks its settlement has reached (ClanWorld gives them); a building that asks for a rank is only planned once it has it
		void SetRanks(std::set<std::string> ranks) { m_RanksReached = std::move(ranks); }
		const std::set<std::string>& Ranks() const { return m_RanksReached; }
		// V4: the sum of a generic provision over the clan's standing buildings ("trade").
		float Provision(const std::string& what) const;
		// Writes an event of this clan to the history: `who` did it, `whom` suffered it; the members near `where` saw it (TribeHistory.cpp).
		int Happen(const std::string& kind, const std::string& who, const std::string& whom, const std::string& text, const glm::vec2* where = nullptr);   // (its id; 0: no history)
		// Starts a site of a building at a place (the planner does this by itself); "" or why not. The name is "<Name> <n>".
		std::string StartSite(const std::string& building, const glm::vec2& at, std::string* name = nullptr, float yawDegrees = 0.0f, const std::string& over = {});   // (T269: turned, the player's; over: the building it rebuilds, whose ground it may take)
		// T276: the player calls off an open site of the clan: it comes down and what was brought for it goes back to the store (`returned`: what came back; `left`: what the store could not take); "" or why not
		std::string CancelSite(const std::string& site, std::map<std::string, int>* returned = nullptr, std::map<std::string, int>* left = nullptr);
		// A building that already stands: its site started at a place, turned `yawDegrees`, with every phase's materials delivered and its work done
		// (a clan founded with its village, not one that has yet to build it). No technology is asked for: the caller decides what the village has.
		std::string RaiseBuilding(const std::string& building, const glm::vec2& at, float yawDegrees = 0.0f, std::string* name = nullptr);
		// The generic provisions of the finished buildings of the camp (BuildingDef, docs/PROGRESION.md): its defense against raids (H14), how many
		// times as fast wounds heal at a place (1 = no healer near) and where a wounded member rests (before the healer's hut, or at the camp), and
		// what they add to the main store (its cap per item, and the factor on how fast its food goes off: the lowest of them, 1 = none).
		float Defense() const;
		float HealingAt(const glm::vec2& at) const;
		glm::vec2 RecoverSpot(const TribeMember& m) const;
		int StoreBonus(bool food = false) const;   // (W5: with food, the buildings' foodCap too)
		int WorksCap(const std::string& item) const;   // the room of the work places of this item (BuildingDef::Works: their StoreCap, for their own items only)
		float StoreKeep() const;
		// Building ensembles (GB/Game/Ensembles.h): the sets the clan's buildings make (a hearth by a house, a workbench by the storage...) and what
		// the standing ones give on top of the buildings' own provisions (read by ShelterNeeds, Defense, HealingAt, StoreBonus, StoreKeep, the mood
		// of SocialDay and the work of the clan's sites). Without rules (the default) no set counts and a run is as before; the game and GBSim give
		// DefaultEnsembleRules(). The rules must outlive the tribe.
		// (UNI-2: a colony slot, GB/Game/ClanEnsembles.h; these call it in one line)
		void SetEnsembles(const EnsembleRules* rules);   // (the same rules again: look again now)
		const EnsembleRules* EnsembleSet() const;
		std::vector<EnsemblePiece> EnsemblePieces() const;      // the clan's sites and buildings as the sets see them
		const std::vector<EnsembleState>& Ensembles() const;    // every set of the rules with the standing buildings (looked at again every second)
		EnsembleGives EnsembleBonus() const;                    // what the complete ones give together
		std::string EnsembleReport() const;                     // one line per set: complete or how far, and what it gives
		std::string MasonryReport() const;                       // the stone of each of its buildings and what it gives (GB/Game/Masonry.h)

		// ---- H12: regions, expeditions and migration (TribeExplore.cpp). Without regions none of it runs (the members still explore around the camp).
		// The regions of the world the tribe lives in (they must outlive it, or be set again) and the height of the ground (for a camp that moves).
		void SetRegions(const RegionMap* regions, std::function<float(float, float)> height = {});
		const RegionMap* Regions() const { return m_ExplorePart.Regions(); }
		const ExplorationState& Exploration() const { return m_ExplorePart.State(); }
		// Who chooses where the camp moves to (the settlement work, H8, can give its own); without one, ChooseCampSite.
		void SetSiteChooser(CampSiteChooser chooser) { m_ExplorePart.SetSiteChooser(std::move(chooser)); }
		// What a place is worth as a home, 0..~1.3, from what the clan knows grows near it, the water and the danger (see EXPLORACION.md).
		float SiteScore(const glm::vec2& at) const;
		// The built-in chooser: the best dry place of the regions the clan has seen, at least a home radius away.
		bool ChooseCampSite(const CampSiteRequest& request, CampSite& site) const;
		// Moves the camp (the store, the campfire and the members' places go with it); the members walk there. False without members alive.
		bool MoveCamp(const glm::vec2& to, const std::string& why);
		// Nomad to settled (MigrationRules::Rooted). What a place would be as the clan's home: what the clan knows of it, measured as the AI measures a
		// camp (SiteSurvey). Only information.
		SiteSurvey SurveySite(const glm::vec2& at) const;
		// The clan settles at `at` for good: the camp moves there (the members walk to it) and from then on it never moves by itself. "" or why not
		// (settled already, nobody of the clan has seen the place, it cannot live there). The player chooses the place; the AI settles by Rooted.
		std::string SettleAt(const glm::vec2& at);
		bool Settled() const { return m_ExplorePart.State().Settled; }
		// T464 (option A, GB/Game/ColonyAutonomy.h): in the player's clan of the colony, what the clan would have done by itself offered to the
		// player (an expedition for what nobody knows where to find), and who has nothing to do. Read only; empty off the colony.
		std::vector<ColonyProposal> Proposals() const;
		std::vector<std::string> IdlePeople() const;
		// The player calls the expedition for `item` (`game expedition <item>`): "" or why not (one out already, the clan on the move, no region
		// worth looking in). Where an expedition for it would go ("" none; `why` the reason), for the proposals.
		std::string CallExpedition(const std::string& item);
		std::string ExpeditionRegionFor(const std::string& item, std::string& why) const;
		// A person leads the clan: a member is the player's (H15) or the colony's player paints its fields (T280). Such a clan settles when the player
		// says, never by MigrationRules::Rooted.
		bool LedByPlayer() const;
		// For people: the expedition, the home and the moves; and what the clan knows of a region.
		std::string ExploreReport() const;
		std::string RegionLoreReport(int region) const;

		Inventory& Store() { return m_Store; }
		const Inventory& Store() const { return m_Store; }
		const ClanStores& Stores() const;   // T255: where the store's things lie (its buildings, the fire)
		const std::vector<TribeMember>& Members() const { return m_Members; }
		std::vector<TribeMember>& Members() { return m_Members; }
		// The defs the campfire is built from (the editor's InteractiveSystem::Defs); without them the built-in ones.
		void SetInteractives(const std::map<std::string, InteractiveDef>* defs) { m_InteractiveDefs = defs; }
		// The campfire has been built and its interactive is in the scene / it is lit (State.Lit: its Fuel is not spent).
		bool HasFire() const;
		bool FireBurning() const;
		float FireFuel() const;
		double Time() const { return m_Time; }
		double WorldSeconds() const { return m_ClockSet ? m_Clock : m_Time; }
		Season CurrentSeason() const { return Config.Seasons.At(WorldSeconds()); }
		float Hour() const { return HourOfDay(Config.Needs, WorldSeconds()); }
		// What happened, one line each, with the time: "12.5 Ana (forager) gathers fiber_grass 1".
		const std::vector<std::string>& Log() const { return m_Journal.Lines(); }
		// A summary for people: the store, who does what and what has been made.
		std::string Report() const;

		// ---- the senses and the clan's knowledge
		SoundBus& Sounds() { return m_Perception.Sounds(); }
		const SpatialMemory& ClanMemory() const { return m_Clan; }
		// N0 (docs/PLAN_SIMULACION_NATURAL.md): how much of an item the clan can get round each cell of `cell` metres within `radius` of its camp,
		// from the nodes on the clan's map that give it (what each holds, worth twice when it grows back; less the farther the node, Falloff over
		// `reach` metres). Cells with nothing are left out. The base of where a household lives and works, and of what the clan lacks near home.
		using ProductivityCell = GB::TribeProductivityCell;
		std::vector<ProductivityCell> ProductivityMap(const std::string& item, float cell = 20.0f, float radius = 200.0f, float reach = 30.0f) const;
		const std::vector<Occluder>& Occluders() const { return m_Perception.Occluders(); }
		// A shout at a place: whoever is within `radius` hears it, learns where it came from and feels less safe.
		void Shout(const std::string& who, const glm::vec2& pos, float radius = 30.0f);
		// The needs of a member as numbers (the attributes of its ability system), for panels and tests; empty when it has none.
		std::map<std::string, float> NeedLevels(const TribeMember& m) const;
		// Why it is doing what it does: the decision and its best factors, in a sentence.
		std::string Because(const TribeMember& m) const;

		// ---- H18: the economy (TribeEconomy.cpp): production chains, spoilage and preservation, fields, stockpiles and hauling.
		// Who says where a station is: the buildings (H8) give the drying rack, the kiln...; without one only the camp's stations (EconomyRules::
		// Production.CampStations, the workbench) exist. True and `where` set when the clan has one.
		using StationFinder = std::function<bool(const std::string& station, glm::vec2& where)>;
		void SetStations(StationFinder finder) { m_Stations = std::move(finder); }
		bool StationAt(const std::string& station, glm::vec2* where = nullptr) const;
		// Only a finished building's station (not the camp's own): the visuals draw the camp's workbench just while no building gives one.
		bool BuiltStationAt(const std::string& station, glm::vec2* where = nullptr) const;
		// A want from outside the tribe (a building site's materials, H8; a player's order): `units` of `item` for `source` (0 takes it away).
		// The production plan makes what it can of it and the gather jobs ask for the rest.
		void SetDemand(const std::string& source, const std::string& item, int units);
		// What the clan wants made now and how (refreshed with the job board).
		const ProductionPlan& Plan() const { return m_Plan; }
		ProductionPlan PlanNow() const;
		const EconomyState& Economy() const { return m_Econ; }
		EconomyState& Economy() { return m_Econ; }
		// Puts a stockpile of a kind of the rules (EconomyRules::Logistics) at a place: members carry there what it takes when it is nearer than
		// the camp, and haulers bring what it holds to the main store. Null when the kind is unknown or the name is taken.
		Stockpile* AddStockpile(const std::string& name, const glm::vec2& pos, const std::string& kind = "stockpile");
		Stockpile* FindStockpile(const std::string& name);
		// Marks out a field (the farm rules' plots, columns and spacing) with its first plot at `origin`; with a field store kind, a stockpile beside it.
		Field& MarkField(const glm::vec2& origin, int plots = 0);   // T280: `plots` 0 = FarmRules::Plots
		// Units of one item after which nobody gathers more of it into the main store (EconomyRules::Main().Cap, 40 by default). Given an item that
		// is food, the buildings' foodCap is added (W5); without one, the cap of any item.
		int StoreCap(const std::string& item = {}) const;
		// Units of an item in the main store and every stockpile.
		int Stored(const std::string& item) const;
		// Things a member carries before it goes to a store: DepositAt plus what its best container adds (PerBagSlot per extra slot).
		int CarryLimit(const TribeMember& m) const;
		// For people: what is made, spoilt, stored and grown, and the clan's carrying capacity; the fields one by one.
		std::string EconomyReport() const;
		std::string FieldReport() const;

		// ---- knowledge and technology (H11, GB/Game/Knowledge.h): what each member knows, what the clan knows, and how it is found. Without
		// technologies (the default) nothing is gated. The technologies must outlive the tribe (the editor's content).
		// (T181: and the physical gate of the technologies: what the clan has found and the stations it has, UseLearning::Physical)
		void SetTechs(const TechTree* techs);
		ClanKnowledge& Knowledge() { return m_Knowledge; }
		const ClanKnowledge& Knowledge() const { return m_Knowledge; }

		// ---- society (H9 + H10, GB/Game/Society.h; the hooks are in TribeSociety.cpp): ages, families, genes, personality, relations and culture.
		Society& People() { return m_Society; }
		const Society& People() const { return m_Society; }
		// Gives a newborn a body: the editor spawns an actor, a test a stand-in (its ability system must exist when it returns). `at` is where its
		// mother is; `growth` its height (0..1 of an adult's). nullptr: no body, no child. Without a spawner the clan has no children.
		using Spawner = std::function<ITribeBody*(const std::string& name, const glm::vec2& at, float growth)>;
		void SetSpawner(Spawner spawner) { m_Spawner = std::move(spawner); }
		// Something happened between two members (the editor and tests: "rescue", "theft"...; the tribe itself: "work", "food", "camp", "conflict",
		// "teach"): their affinity moves by the event's weight (SocietyRules Relations.Events).
		void Relate(const std::string& a, const std::string& b, const std::string& event, float scale = 1.0f) { m_Society.Relate(Config.Society, a, b, event, scale); }
		// One simulated day of the society now (it also runs on its own clock inside Update): ages, deaths, pairs, births, culture.
		void SocietyDay();
		// For people: the family and character of a member, its relations, and the culture of the clan.
		std::string FamilyReport(const std::string& name) const;
		std::string RelationsReport(const std::string& name) const;
		std::string CultureReport() const { return m_Society.Culture(Config.Society); }

		// ---- H13: the clans around (GB/Game/Clans.h; TribeClans.cpp). What they add to the members' lives, and what they need of the tribe to do it.
		// PRIORITY-GRAPH HOOK (1/2): graphs that rescore the options of Decide, per role or member (GB/AI/PriorityLibrary.h, docs/GRAFO_PRIORIDADES.md). Empty = none.
		std::shared_ptr<PriorityLibrary> Priorities;
		TribeBias Bias;   // T238/T239: the god's focus and callings (GB/Game/TribeBias.h; WorldDirector writes it, the tribe does not save it)
		void SetOutside(TribeOutside outside) { m_Outside = std::move(outside); }
		const TribeOutside& Outside() const { return m_Outside; }
		// Names other clans already use: a child is not given one (members' names are the actors' and must be unique in the world).
		void SetNameTaken(std::function<bool(const std::string&)> taken) { m_NameTaken = std::move(taken); }
		glm::vec2 Position(const TribeMember& m) const { return Where(m); }
		const ItemLibrary* Items() const { return m_Items; }
		bool MemberBusy(const TribeMember& m) const { return IsBusy(m); }
		// T268: the player's direct orders to its members (GB/Game/ColonyOrders.h): Colony().Give(*this, name, verb, args)
		ColonyOrders& Colony();
		const ColonyOrders& Colony() const;
		// T270: the nodes the player marked for the clan and the order of its sites (GB/Game/ColonyDesignations.h)
		ColonyDesignations& Designations();
		const ColonyDesignations& Designations() const;
		// T306: the table of work priorities of each person (GB/Game/WorkPriorities.h); T307: the stock goals (GB/Game/StockGoals.h)
		WorkPriorities& WorkTable();
		const WorkPriorities& WorkTable() const;
		StockGoals& Goals();
		FarmZones& Zones();   // T280: the farm zones the player paints (GB/Game/FarmZones.h)
		const FarmZones& Zones() const;
		const StockGoals& Goals() const;
		HouseModules& Modules();   // TALLERES 10 (prototype): the modules of the houses' yards
		const HouseModules& Modules() const;
		RecipeChoices& Choices();   // TL4 (prototype): which recipes each building makes
		const RecipeChoices& Choices() const;
		Workshops& Shops(); const Workshops& Shops() const;   // TL2: the workshops (GB/Game/Workshops.h)
		ResearchQueue& Research();   // T324: the player's research queue (GB/Game/ResearchQueue.h)
		const ResearchQueue& Research() const;
		int SupplyTrees();   // the world's trees by the camp made nodes when the clan knows too few (Felling::Supply on its timer; GB/Game/Felling.h)
		Earthworks& Works();   // the works on the ground the player marks (GB/Game/Earthworks.h; UNI-2: a colony slot)
		const Earthworks& Works() const;
		// How the clan changes the ground (levelling a work): the host's heightmap (GB/Game/Earthworks.h). None: nothing can be levelled.
		void SetGroundHost(GroundHost host);
		const GroundHost& GroundChanges() const;
		// T277: what its people ate since the run began, by food and by source (GB/Game/MealLog.h; GBSim --report)
		const MealLog& Meals() const;
		// T372: the last legs of each person's walks (GB/Game/Routes.h; `game route`; not saved)
		const Routes& RouteLog() const;
		glm::vec2 CampSpotOf(const TribeMember& m) const { return CampSpot(m); }
		// Gives a member orders (with its navigation profile) and the job and detail they stand for. False: they could not be given (it says why).
		bool Send(TribeMember& m, const std::string& orders, const std::string& job, const std::string& detail);
		// A line in the log, by a member or by the clan.
		void Note(const TribeMember& m, const std::string& text) { Say(m, text); }
		void NoteClan(const std::string& text);
		// A member leaves the tribe with everything that is its own (body, mind, aptitudes, person, knowledge); false when there is none of that name.
		// Its claims and job go, its bonds stay behind, and its partner (if any) is free.
		bool Detach(const std::string& name, MemberTransfer& out);
		// A member from another tribe joins this one as it was (no founder's draw): it walks to this camp when it next decides.
		void Admit(MemberTransfer&& in);

		// ---- H14: conflict, combat and violence (TribeConflict.cpp; the core is GB/Gameplay/Combat.h, the clan's state GB/Game/Conflict.h).
		// The fights of the world (shared by every clan and the animals: it must outlive the tribe) and who is hostile to whom (H13 gives its own;
		// without one, nobody but the predators of the rules is). Without a combat system there is no conflict at all.
		void SetCombat(CombatSystem* combat, IHostility* hostility = nullptr) { m_Combat = combat; m_Hostility = hostility; }
		CombatSystem* Combat() const { return m_Combat; }
		IHostility* Hostility() const { return m_Hostility; }
		// The clan's name: its side in the fights and in the hostility table ("Clan" by default).
		void SetClanName(const std::string& name) { m_ClanName = name.empty() ? std::string("Clan") : name; }
		const std::string& ClanName() const { return m_ClanName; }
		const ConflictState& Conflict() const { return m_Conflict; }
		// Sends a raid on a clan's camp now (the clan weighs raids by itself too). False and why when it cannot (no such target, too few fit).
		bool StartRaid(const std::string& clan, std::string* why = nullptr);
		// For people: threats, fights, the wounded, hunts and the raid.
		std::string ConflictReport() const;
		// ---- H15: the player inside the society (TribePlayer.cpp, GB/Game/PlayerMember.h). The member a person controls joins like any other (its
		// needs, its knowledge, its person in the society) but the brain never drives it: these calls are what the person does, through keys in the
		// game mode or orders in a test, and what the clan makes of it (standing, bonds, the board, proposals).
		using PlayerAct = GB::TribePlayerAct;
		// Joins `name` as a player member with `role` ("" = PlayerRules::Role); false when the name is taken. SetPlayer marks an existing member.
		bool AddPlayer(const std::string& name, ITribeBody* body, const std::string& role = std::string());
		bool SetPlayer(const std::string& name, bool on);
		// The first living player member (nullptr: none), and any member by name.
		const TribeMember* PlayerMember() const;
		const TribeMember* FindMember(const std::string& name) const;
		const PlayerSociety& Players() const { return m_Players; }
		float Standing(const std::string& player) const;
		bool Leads(const std::string& player) const;
		// The store, from the camp (within PlayerRules::CampReach): everything the bag holds that is not a tool, or `count` of `item`; and back.
		PlayerAct PlayerDeposit(const std::string& player, const std::string& item = std::string(), int count = 0);
		PlayerAct PlayerTake(const std::string& player, const std::string& item, int count = 1);
		// Eats what it carries or the store's oldest food (from the camp), drinks the water it carries, lies down in its bed (or gets up).
		PlayerAct PlayerEat(const std::string& player);
		PlayerAct PlayerDrink(const std::string& player);
		PlayerAct PlayerSleep(const std::string& player, bool on);
		// What the player's body is doing now ("gather" a node, "stoke" the campfire, "build" a site, "" when it is done), as an NPC's job and detail:
		// the visual layer (TribeVisuals: props in the hands, the activity's set and montage, the hands on the work) reads it the same for both.
		bool SetPlayerActivity(const std::string& player, const std::string& job, const std::string& detail = std::string());
		// Gives `count` of `item` from its bag to a member within Reach (their bond grows by the worth of the gift).
		PlayerAct PlayerGive(const std::string& player, const std::string& to, const std::string& item, int count = 1);
		// The job board: claims a job by id ("gather wood"; "" = the most pressing it can do) or lets it go.
		PlayerAct PlayerClaim(const std::string& player, const std::string& job = std::string());
		PlayerAct PlayerRelease(const std::string& player);
		// The host tells the clan what the player did with its abilities: "gather" (`key` a node id or the item, `units` gathered), "craft" (a recipe),
		// "stoke", "fire", "build" (a site): its aptitude practises, its claim moves on, its standing grows, whoever watches may learn (H11).
		PlayerAct PlayerWorked(const std::string& player, const std::string& activity, const std::string& key, float units = 1.0f);
		// Makes a recipe from its bag (at a station of the camp when the recipe asks for one), as `actor bag craft` would, and counts it.
		PlayerAct PlayerCraft(const std::string& player, const std::string& recipe);
		// The technology the player sets the clan to seek ("" or "none": the clan chooses again): it goes first among the clan's goals, after what it
		// requires (Tribe::UpdateGoals), with no vote and no cost; it is kept with the game and dropped once the clan knows it.
		PlayerAct PlayerResearch(const std::string& player, const std::string& tech);
		const std::string& ResearchAim() const { return m_Players.Aim; }
		const std::string& ResearchAimBy() const { return m_Players.AimBy; }
		// T240: sets the clan's aim with no player ("" = the clan chooses again): PlayerResearch and the god's vision (WorldDirector) both use it.
		void SetAim(const std::string& tech, const std::string& by) { m_Players.Aim = tech; m_Players.AimBy = tech.empty() ? std::string() : by; UpdateGoals(); }
		// How the clan would vote a proposal now, without making it (the same count Propose makes: it is deterministic): the adults that would
		// vote, those for, the names against (in the members' order) and whether it would pass.
		using ProposalForecast = GB::TribeProposalForecast;
		ProposalForecast ForeseeProposal(const std::string& player, const std::string& kind, const std::string& target, int units = 0) const;
		// A proposal to the clan (see ProposalRules): "gather" or "make" an item (`units`), or "build" a building (at `at`, or by the camp when it is 0).
		// `force` (a building only): the site opens even when the clan says no ("forced"; the vote is told, nothing is lost or gained by it).
		PlayerAct Propose(const std::string& player, const std::string& kind, const std::string& target, int units = 0, glm::vec2 at = glm::vec2(0.0f), bool force = false);
		// What a member is doing and why (from its mind), its trade, its job and how it feels about the player; a talk now and then brings them closer.
		PlayerAct PlayerTalk(const std::string& player, const std::string& other);
		// A lesson: the player shows a member a technology it knows, or a member shows the player one ("" = the first it can).
		// V3: a member dies now of `cause` (a test, the host); false when there is none alive of that name. A player dies too.
		bool Kill(const std::string& name, const std::string& cause);
		// V6: the years between two lives, lived in aggregate (TribeLeap.cpp): the society's days (at most a generation of them) and a next step
		// learnt every so many years (only what the world lets it learn); written to the history as one event the clan knows. LeapYears: the years
		// a leap lasts, fewer the more the clan knows (the knowledge rules' "leap"; 0: none).
		using LeapResult = GB::TribeLeapResult;
		LeapResult Leap(float years);
		float LeapYears() const;
		PlayerAct PlayerTeach(const std::string& player, const std::string& other, const std::string& tech = std::string());
		PlayerAct PlayerLearn(const std::string& player, const std::string& other, const std::string& tech = std::string());
		// Marriage with a member that likes the player enough (Society::Marry).
		PlayerAct PlayerMarry(const std::string& player, const std::string& other);
		// H14 for the player: attacks `target` ("" = the nearest foe within reach: a predator, a hunted animal, a stranger of a hostile clan, whoever
		// attacks it), raises its guard (the ability Block) or runs from whoever fights it (Flee). The swings themselves are the combat system's: the
		// person walks its character into reach. A hunted animal killed gives its meat (H14's hunts); a raider driven off or killed counts as defence.
		PlayerAct PlayerAttack(const std::string& player, const std::string& target = std::string());
		PlayerAct PlayerBlock(const std::string& player);
		PlayerAct PlayerFlee(const std::string& player);
		PlayerAct PlayerStop(const std::string& player);   // breaks off the fight the player is in (and the chase of its foe): nothing is lost, the foe may come after it
		bool PlayerFighting(const std::string& player, float* gap = nullptr) const;   // in a fight with a foe still alive; gap = metres beyond its weapon's reach
		// Health, stamina and wounds of a player for the interface ("" without a combat system).
		std::string PlayerCondition(const std::string& player) const;
		// For people: standing, what it has done, its job and bed; the proposals and their votes.
		std::string PlayerReport(const std::string& player) const;
		std::string ProposalsReport() const;
		// Credits a contribution (kind of PlayerRules::Credit, x units) to a player's standing; the clan world calls it for a trade.
		void Credit(const std::string& player, const std::string& kind, float units);

		// ---- social life (docs/VIDA_SOCIAL.md; TribeSocial.cpp, the state in GB/Game/Social.h): mood and grief, conversations, rites and rites of
		// passage, beliefs (taboos, omens, the sacred place, the shaman), the variety of the diet and the clan's traps.
		const SocialState& Social() const { return m_Social; }
		SocialState& Social() { return m_Social; }
		float Mood(const std::string& member) const;
		float Grief(const std::string& member) const;
		// Calls a rite of the rules now (it goes to the front of the agenda; `subject`: whom it is for). False and why when it cannot be called.
		bool StartRite(const std::string& rite, const std::string& subject = std::string(), std::string* why = nullptr);
		// An event of the world the clan reads as an omen ("storm", "eclipse", "harvest", "big_kill", "two_deaths": SocialRules Beliefs.Omens).
		void Omen(const std::string& event);
		// Whether the clan's taboos let it hunt an animal at a place (the sacred place's, when its belief holds it).
		bool HuntAllowed(const glm::vec2& at) const;
		// A hunter killed an animal of a hunt rule (H14): its first kill (a rite), the shared kill (a taboo), a great kill (an omen).
		void Hunted(TribeMember& hunter, const HuntRule& rule, const std::string& animal);
		// For people: moods and talks (or one member's), the agenda and the rite in course, the beliefs, and the hunting (hunts, traps, game near).
		std::string SocialReport(const std::string& member = std::string()) const;
		std::string RiteReport() const;
		std::string BeliefReport() const;
		std::string HuntReport() const;

		// ---- saving: the store, the fire, the clan and each member's memory and decision (their needs are in their ability systems).
		std::string ToJson() const;
		// Members must already be added (AddMember). `reissue`: give the orders again to those who were in the middle of a job (their bodies lost them).
		bool FromJson(const std::string& json, bool reissue);
		// Names and roles in a saved tribe, to recreate the members before FromJson.
		static std::vector<std::pair<std::string, std::string>> SavedMembers(const std::string& json);

	private:
		using Sight = GB::TribeSight;

		bool IsBusy(const TribeMember& m) const;
		bool HasFailed(const TribeMember& m) const;
		glm::vec2 Where(const TribeMember& m) const;
		bool Run(TribeMember& m, const std::string& orders, std::string& error);
		std::string WhyFailed(const TribeMember& m) const;
		void SetDetail(TribeMember& m, bool full);
		void Upkeep(float dt);
		void StepAbstract(float dt);
		void Share(TribeMember& m);   // T10 K7: ClanPerception::Share with a context (its callers have none at hand)
		void StepNeeds(TribeMember& m, float dt);
		void Die(TribeMember& m, const std::string& cause = std::string());   // cause: what killed it (default: the need that ran out)
		void Decide(TribeMember& m);
		// T10 K5: the phases of Decide, in its order (Tribe.cpp). DecideFrame carries what phase A works out and the later phases read, each
		// value computed where it was in the one-piece Decide (they are the const locals of phase A, copied at its end).
		struct DecideFrame
		{
			double Now = 0.0;             // m_Time when it began to decide
			glm::vec2 Pos{ 0.0f };        // where it stood then (before Steer)
			float Hunger = 100.0f, Thirst = 100.0f;
			int Berries = 0;              // food in its bag
			int FoodHeld = 0;             // food in its bag, the store and its household's pantry
		};
		void DecideCore(TribeMember& m, DecideFrame& f, std::vector<UtilityOption>& opts);         // 1. phase A: the core's options, settlement, trails, data needs, wild seeds, rest
		void DecideAgenda(TribeMember& m, std::vector<UtilityOption>& opts);                       // 2. the agenda of the day on what phase A offers
		void DecideJobs(TribeMember& m, std::vector<UtilityOption>& opts);                         // 3. phase B: economy, conflict, exploration, outside, social, designations; extensions' Options
		void DecideFactors(TribeMember& m, const DecideFrame& f, std::vector<UtilityOption>& opts);   // 4. job, society (extensions' Factors), Maslow
		void DecideFilterFailed(TribeMember& m, const DecideFrame& f, std::vector<UtilityOption>& opts);   // 5. what failed a moment ago
		void DecideBias(TribeMember& m, std::vector<UtilityOption>& opts);                         // 6. the god's focus
		void DecideGraphs(TribeMember& m, std::vector<UtilityOption>& opts);                       // 7. the priority graphs
		void DecideColony(TribeMember& m, std::vector<UtilityOption>& opts);                       // 8. phase C, the colony's (extensions' Filter)
		void DecideChoose(TribeMember& m, const DecideFrame& f, std::vector<UtilityOption>& opts);    // 9. the choice and its orders
		bool Execute(TribeMember& m, const UtilityOption& option);
		void Finish(TribeMember& m);
		void Eat(TribeMember& m);
		void Drink(TribeMember& m);
		void DrinkAtShore(TribeMember& m);   // T396: at the end of a walk to the water (GB/Game/ShoreWater.h)
		bool ToolsReady() const;
		bool CanCraftTool(const TribeMember& m) const;
		float RoleWeight(const TribeMember& m, const std::string& kind) const { return MemberWeight(m, kind); }
		bool IsProfession(const TribeMember& m, const std::string& family) const;
		float StockFor(const std::string& item, size_t members) const;
		using Nearest = GB::TribeNearest;
		// H7 (TribeWork.cpp): claims the job worth most to the member; the bonus of its job on the options that do it; what the work taught it.
		void ClaimJob(TribeMember& m, const std::map<std::string, Nearest>& known);
		void JobBonus(const TribeMember& m, std::vector<UtilityOption>& options) const;
		void RecordRow();   // one row of the chronicle: the clan and each member now
		// The pyramid on a member's options (the last word before it chooses): while the clan or the member itself is short of food, the options
		// that feed it (eat, drink, gather or look for food, carry food) score more and what is not about staying alive scores less.
		void MaslowOptions(const TribeMember& m, float hunger, float thirst, int foodInBag, bool foodHeld, std::vector<UtilityOption>& options) const;
		void Practise(TribeMember& m, const std::string& activity, const std::string& key, float units);
		float JobScore(const TribeMember& m, const Job& job, const std::map<std::string, Nearest>& known) const;
		void Say(const TribeMember& m, const std::string& text);
		void Chronicled(const TribeMember& m, const std::string& text);   // V1: a line of the log that is an event of the history (TribeHistory.cpp)
		void Gossip(const TribeMember& a, const TribeMember& b, const std::string& kind, const std::string& about);   // V2: rumours in a talk (TribeHistory.cpp)
		void BuildFire(float fuel);
		void WatchCampfire();   // D116: a campfire that stands takes the clan's fire and the camp gathers round it (GB/Game/ClanCampfire.h)
		void WatchFire();
		glm::vec2 CampSpot(const TribeMember& m) const;
		glm::vec2 FireSpot(const TribeMember& m) const;
		glm::vec2 StandingSpot(const TribeMember& m, const glm::vec2& centre, float angle, float radius, bool path = true) const;
		DayShape Day() const { return { Config.Needs.NightFrom, Config.Needs.NightTo, Config.Agenda.DuskHours, Config.DuskShift }; }   // the shape of the day (Schedule.h)
		glm::vec2 FirePos() const { return Config.Economy.Camp + glm::vec2(1.5f, 0.0f); }
		size_t IndexOf(const TribeMember& m) const;
		int FoodIn(const Inventory& inv) const;
		std::string FirstFood(const Inventory& inv) const;
		void Steer(TribeMember& m) const;   // hands the body its navigation profile (role and load) before it is sent anywhere
		bool Order(TribeMember& m, const std::string& orders);
		// knowledge (H11): the members as the knowledge sees them, what it says in the log, and someone seeing `m` use a recipe or a node
		std::vector<KnowledgeAgent> KnowledgeView(bool lesson = false) const;   // lesson: with who teaches and learns how well (H9, H10)
		// society (H9 + H10, TribeSociety.cpp): the clock of the days, the life events, the factors on the options, the events between members
		void StepSociety(float dt);
		void Newcomers();   // who comes from outside today (GB/Game/Newcomers.h)
		NewcomerFacts NewcomerFactsNow() const;   // D110: what the look sees now (Newcomers, NewcomerOutlook)
		void SocietyEvents(const std::vector<SocietyEvent>& events);
		void Born(const std::string& mother, const std::string& father);
		void SocietyFactors(const TribeMember& m, std::vector<UtilityOption>& options) const;
		float WorkPace(const TribeMember& m, const std::string& family) const { return m_Society.WorkPace(Config.Society, m.Name, family); }
		bool IsChild(const TribeMember& m) const { return m_Society.IsChild(Config.Society, m.Name); }
		void Worked(const TribeMember& m);                     // gathered beside others: closer to them
		void SharedFood(const TribeMember& m);                 // ate what another brought to the store
		void Quarrel(const TribeMember& m, const std::string& node);   // found a node emptied by another
		void ClanEvent(const std::string& event);              // counted towards the traditions
		void Tell(const std::vector<KnowledgeEvent>& events);
		void Witnessed(const TribeMember& m, const std::string& recipe, const std::string& node);
		// H12 (TribeExplore.cpp): the clock, the options of a party member or of a moving clan, carrying them out and their ends, and the map the
		// members tell at the camp (T10 K8: one-line calls on ClanExplore, GB/Game/ClanExplore.h).
		void StepExploration(float dt);
		void ExploreOptions(TribeContext& ctx, TribeMember& m, std::vector<UtilityOption>& options);
		bool ExecuteExplore(TribeMember& m, const UtilityOption& option);
		void FinishExplore(TribeMember& m, const std::string& job);
		void MarkArrived(const TribeMember& m);   // during a move: `m` is at the new camp (the move ends when every member of the AI is)
		void ShareAtlas(TribeMember& m);
		void PostExpedition();
		float ExpeditionJobScore(const TribeMember& m, const Job& job) const;
		bool KnowsNodeOf(const std::string& item, bool clanOnly) const;
		bool CanGatherItem(const TribeMember& m, const std::string& item) const;
		void TellClan(const std::string& text);
		// H18 (TribeEconomy.cpp): the clock of spoilage and the fields, the plan and the jobs it posts, the options of a member that holds one
		// of them, carrying them out and their ends, the tools and baskets handed out at the camp, and where a member leaves what it carries.
		void StepEconomy(float dt);
		void PlanEconomy();
		void PostEconomyJobs();
		float EconomyJobScore(const TribeMember& m, const Job& job) const;
		void EconomyOptions(TribeMember& m, std::vector<UtilityOption>& options);
		bool ExecuteEconomy(TribeMember& m, const UtilityOption& option);
		bool FinishEconomy(TribeMember& m, const std::string& job);
		void HandOut(TribeMember& m, const std::string& at = std::string());   // T255: from what lies where it stands ("" the fire, a store building)
		ProductionInput ProductionInputs() const;   // T10 K10: what ProductionWants / PlanProductionNow read (GB/Game/Production.h), for one call
		bool ClanKnows(const Recipe& r) const;
		bool CanFarm(const TribeMember& m) const;
		std::string DepositPlace(const TribeMember& m, glm::vec2& where) const;
		int DepositAt(TribeMember& m, const std::string& place);
		std::string FoodToEat(const Inventory& inv) const;
		// social life (TribeSocial.cpp): the clock (omens, seasonal and recurring rites, the rite in course, traps), the talk, rite and snare
		// options and the mood on every option, carrying them out and their ends, a meal (nutrition and diet), a death, a life event of the society
		void StepSocial(float dt);
		void SocialDay();
		void SocialOptions(TribeMember& m, std::vector<UtilityOption>& options);
		bool ExecuteSocial(TribeMember& m, const UtilityOption& option);
		bool FinishSocial(TribeMember& m, const std::string& job);
		void Ate(TribeMember& m, const std::string& item);
		void ChooseMeal(const TribeMember& m, std::string& carried, std::string& stored) const;
		void SocialDied(const TribeMember& m);
		void SocialLeft(const std::string& name);   // a member leaves the clan: out of the rite's circle at once (TribeSocial.cpp)
		void SocialHears(const SocietyEvent& e);
		void CallRites(const std::string& event, const std::string& subject);
		bool CallRite(const std::string& rite, const std::string& subject, float delay, std::string* why = nullptr);
		void StepRites();
		bool BeginRite(PendingRite& p);
		void EndRite(const std::string& why);
		void StepTraps();
		bool ClanKnowsTech(const std::string& tech) const;
		glm::vec2 RitePlace(const RiteDef& def) const;
		glm::vec2 CircleSpot(const std::string& member) const;
		std::string ChooseTalk(const TribeMember& m, const TribeMember& other, std::string& about) const;
		SocialMember& SocialOf(const std::string& name);
		void MoveMood(const std::string& name, float delta);
		// H15 (TribePlayer.cpp): a player member's turn in Update (it tells the clan what it knows at the camp; the days of its standing; the wants
		// of its proposals), the floor of its health, the members it can reach and the wants a proposal leaves.
		void StepPlayer(TribeMember& m);
		void StepPlayers(float dt);
		void GuardPlayer(TribeMember& m, AbilitySystemComponent& asc);
		void KnockOut(TribeMember& m, const std::string& cause);   // an immortal player who would die: it wakes at the camp, wounds tended
		TribeMember* MemberNamed(const std::string& name);
		bool NearCampForPlayer(const TribeMember& m) const;
		PlayerRecord& RecordOf(const std::string& player);
		// the settlement (Settlement.cpp)
		using Placed = GB::TribePlaced;
		// every site and building of the clan, by name. Within an Update it is read once and kept until a site changes by the clan's hand
		// (StartSite, a delivery): a decision asks it a score of times. The list it hands out lives as long as the loop over it does.
		using PlacedList = GB::TribePlacedList;
		PlacedList Placements() const;
		void ForgetPlacements() const { m_PlacedOut.reset(); }
		void PlanSettlement(float dt);
		void SettlementOptions(TribeMember& m, std::vector<UtilityOption>& opts) const;
		int ExecuteSettlement(TribeMember& m, const UtilityOption& o);   // -1: not a settlement option; 0: failed; 1: given
		bool FinishSettlement(TribeMember& m, const std::string& job);   // false: not a settlement job
		// T5c (Trails.cpp): the members' walks wear the grid, the stretch to pave, the "pave" option, carrying it out and its end (T10 K6: one-line
		// calls on ClanTrails, GB/Game/ClanTrails.h)
		void StepTrails(float dt);
		void TrailOptions(TribeMember& m, std::vector<UtilityOption>& opts);
		bool ExecuteTrails(TribeMember& m, const UtilityOption& o);
		bool FinishTrails(TribeMember& m, const std::string& job);   // false: not "pave"
		void TrailNote(const std::string& text);   // a line of the clan in the log, and its "say" event in the telemetry
		void ReplaceTrails(TrailState&& next);   // a load or a clear: the navigation reads again the ground of the old grid and of the new one
		void ShelterNeeds(TribeMember& m, float dt);
		glm::vec2 SleepSpot(const TribeMember& m) const;                   // its bed in its household's house, else a free bed, else its place at the camp
		void UpdateHouseholds();                                            // N1: who lives with whom and which house is whose
		bool Unattached(const TribeMember& m) const;                        // H3: an adult with no living partner and no child: a barracks takes it (Households::Unattached)
		float HouseholdWork(const Household& h, const glm::vec2& at) const; // N1: what the household's members like to work, known round `at`
		glm::vec2 StationSpot(const TribeMember& m, const std::string& station) const;   // where to craft at a station: its building, else the camp
		std::string CraftStation(const std::string& recipe) const;        // the station the recipe can be made at now ("" = none there)
		int InFlight(const std::string& site, const std::string& item) const;
		void PostSettlementJobs();                                         // "haul <site>" and "build <site>" on the job board (H7)
		float SettlementJobScore(const TribeMember& m, const Job& job) const;
		bool SiteWorkable(const std::string& site) const;                 // a site whose current phase can still be worked (Build after it moved on is no fault)
		// V5: the needs of the content packs (NeedPacks.h; these call it in one line, TribeNeeds.cpp)
		bool DataNeedActive(const NeedDef& n) const;   // T181: the clan knows its tech and has its members (no eras)
		float DataNeedLevel(const TribeMember& m, const NeedDef& n) const;
		void StepDataNeeds(TribeMember& m, AbilitySystemComponent& asc, float dt);
		void DataNeedOptions(TribeMember& m, std::vector<UtilityOption>& opts);
		bool ExecuteDataNeed(TribeMember& m, const UtilityOption& o);   // false: not a need's verb
		bool FinishDataNeed(TribeMember& m, const std::string& job);    // false: not a need's verb
		bool CultureAllows(const BuildingDef& def) const;                  // V4: the clan's culture holds what the building asks (its Values)
		bool ClanKnowsBuilding(const BuildingDef& def) const;              // no technology locks it, or a living member knows one that unlocks it (H11)
		// H14 (TribeConflict.cpp): the clock of conflict (the members' places and stats in the fights, what happened in them, the animals near,
		// the raid), a member's turn when a threat, a fight, a flight or a raid steers it (true: it does not decide as usual), the options of the
		// hunt, rest and care, carrying them out and their ends, and the hunt jobs.
		void StepConflict(float dt);
		bool ConflictTurn(TribeMember& m);
		void ConflictOptions(TribeMember& m, std::vector<UtilityOption>& options);
		bool ExecuteConflict(TribeMember& m, const UtilityOption& option);
		bool FinishConflict(TribeMember& m, const std::string& job);
		float ConflictJobScore(const TribeMember& m, const Job& job) const;
		void PostConflictJobs();
		void StepRaid(float dt);
		void ConflictEvents();
		void JoinFight(TribeMember& m);
		bool SteerFight(TribeMember& m);
		std::string SeeThreat(TribeMember& m);
		void LeaveFight(TribeMember& m, const std::string& why);
		float Odds(const std::string& member, const std::string& threat) const;

		EntityWorld* m_Entities = nullptr;
		GameplayWorld* m_Gameplay = nullptr;
		const ItemLibrary* m_Items = nullptr;
		const RecipeBook* m_Recipes = nullptr;
		std::map<std::string, ResourceNodeDef> m_Defs;
		std::vector<TribeMember> m_Members;
		NodeClaims m_Claims;   // node -> worker that goes there (Logistics.h)
		Inventory m_Store{ Config.Economy.StoreCapacity, 0.0f };
		// T10 K4b-2: the colony's state (GB/Game/ColonyState.h: the store buildings' ledger, the direct orders, the marks, the work priorities,
		// the stock goals, the farm zones, the research queue, the houses' modules, the recipe choices, the workshops, the meals, the routes and
		// whether this is the player's clan). Made in the constructor, where m_Stores was; never null.
		std::unique_ptr<ColonyState> m_Colony;
		std::vector<std::unique_ptr<ITribeExtension>> m_Extensions;   // T10 K5: the features hooked in (AddExtension); empty: the tribe as before
		ShoreWater m_Shore;      // T396: where the water is near each cell (a memo of the terrain: not saved; cleared with a new world, SetRegions)
		ClanJournal m_Journal;       // T10 K3: the log, the chronicle and the history (not owned) of the clan (GB/Game/ClanJournal.h)
		// T10 K4: the services the components ask of the tribe (GB/Game/TribeContext.h), each a one-line call on the method of the same name
		// above, which stays non-virtual (an adapter, not a base of Tribe: a method with the name and signature of a virtual of a base would
		// become virtual itself). It is the tribe's own part, so it may hold the tribe: Tribe is never copied nor moved.
		// T10 K11b: ITribeServices is every interface of the components at once (ITribeBase, IColonyServices, IWorkServices...); the list below is the same.
		class Services final : public ITribeServices
		{
		public:
			explicit Services(Tribe& tribe) : m_Tribe(tribe) {}
			Services(const Services&) = delete;
			Services& operator=(const Services&) = delete;
			glm::vec2 Where(const TribeMember& m) const override;
			size_t IndexOf(const TribeMember& m) const override;
			glm::vec2 CampSpot(const TribeMember& m) const override;
			bool Order(TribeMember& m, const std::string& orders) override;
			bool HasFailed(const TribeMember& m) const override;
			TribePlacedList Placements() const override;
			void Say(const TribeMember& m, const std::string& text) override;
			int InFlight(const std::string& site, const std::string& item) const override;
			void UpdateGoals() override;
			glm::vec2 SleepSpot(const TribeMember& m) const override;
			bool IsFood(const std::string& item) const override;
			const TribeMember* FindMember(const std::string& name) const override;
			float SurvivalFactor(const Job& job) const override;
			void TellClan(const std::string& text) override;
			void NoteClan(const std::string& text) override;
			bool ClanKnows(const Recipe& r) const override;
			float Hour() const override;
			Season CurrentSeason() const override;
			double WorldSeconds() const override;
			float AgendaFactor(const std::string& role, const std::string& kind, float hour, Season season) const override;
			float MemberWeight(const TribeMember& m, const std::string& kind) const override;
			std::string SkillFamilyOf(const std::string& kind) const override;
			bool HasFire() const override;
			std::vector<TribeSettlementSite> SettlementSites() const override;
			void EmitEvent(const char* kind, const std::string& who, const std::string& other, const std::string& result, const std::string& text) override;
			int FoodIn(const Inventory& inv) const override;
			const TribeHousehold* HouseholdOf(const std::string& member) const override;
			const Inventory* Pantry(const std::string& household) const override;
			bool ModuleUseSpot(const std::string& site, glm::vec2& at) const override;
			bool ModuleWorkOpenFor(const std::string& house, const std::string& kind, const TribeMember* asking) const override;
			bool HomeDines(const std::string& home) const override;
			bool TechKnows(const std::string& verb) const override;
			std::string TechWhyNot(const std::string& kind, const std::string& what) const override;
			std::string TransplantHeld(const std::string& node, const glm::vec2& at) const override;
			std::string TransplantWhyNot(const TribeMember& m, const std::string& node, const glm::vec2& to) const override;
			std::string TransplantPrepare(const TribeMember& m, const std::string& text, ColonyMandate& d) const override;
			int TransplantStep(TribeMember& m, ColonyMandate& d, std::string& why) override;
			void TransplantAbandon(TribeMember& m, const ColonyMandate& d) override;
			void Decide(TribeMember& m) override;
			bool Execute(TribeMember& m, const UtilityOption& option) override;
			void Finish(TribeMember& m) override;
			TribeMember* MemberNamed(const std::string& name) override;
			bool IsBusy(const TribeMember& m) const override;
			std::string WhyFailed(const TribeMember& m) const override;
			int ExecuteSettlement(TribeMember& m, const UtilityOption& o) override;
			bool SiteWorkable(const std::string& site) const override;
			void SettlementOptions(TribeMember& m, std::vector<UtilityOption>& opts) const override;
			bool ExecuteSocial(TribeMember& m, const UtilityOption& option) override;
			std::string DepositPlace(const TribeMember& m, glm::vec2& where) const override;
			float Mood(const std::string& member) const override;
			void TrailNote(const std::string& text) override;
			std::map<std::string, int> SiteDemand() const override;
			float StockWanted(const std::string& item) const override;
			void Practise(TribeMember& m, const std::string& activity, const std::string& key, float units) override;
			void Tell(const std::vector<KnowledgeEvent>& events) override;
			void ShareAtlas(TribeMember& m) override;
			int StoreCap(const std::string& item) const override;
			bool KnowsNodeOf(const std::string& item, bool clanOnly) const override;
			bool CanGatherItem(const TribeMember& m, const std::string& item) const override;
			bool NeededNow(const std::string& item, bool hungry) const override;
			float FoodShortage() const override;
			std::string FirstFood(const Inventory& inv) const override;
			void PostJobs() override;
			void Share(TribeMember& m) override;
			bool MoveCamp(const glm::vec2& to, const std::string& why) override;
			const std::string& ClanName() const override;
			float Defense() const override;
			void ClanEvent(const std::string& event) override;
			void PlanEconomy() override;
			void PostSettlementJobs() override;
			void PostEconomyJobs() override;
			void PostExpedition() override;
			void PostConflictJobs() override;
			void PostStockGoals() override;
			void PostBushes() override;
			void WithdrawUnknown(JobBoard& board) override;
			float StockFor(const std::string& item, size_t members) const override;
			bool FoodCeilingReached() const override;
			float FoodUnitsFor(const std::string& item, float days, float mouths) const override;
			float StoreKeep() const override;
			int Stored(const std::string& item) const override;
			bool ToolsReady() const override;
			float FireFuel() const override;
			bool FireBurning() const override;
			float FoodDays() const override;
			std::string CraftStation(const std::string& recipe) const override;
			float RoleWeight(const std::string& role, const std::string& kind) const override;
			int CarryLimit(const TribeMember& m) const override;
			float TechModifier(const std::string& key) const override;
			bool StationAt(const std::string& station, glm::vec2* where) const override;
			bool StationAvailable(const std::string& station) const override;
			bool ClanKnowsBuilding(const BuildingDef& def) const override;
			SitePlacement SitePlacementFor(const BuildingDef& def) const override;
			float VillageReach() const override;
			void VillageLayoutOf(LayoutFrame& out) const override;
			std::string StartSite(const std::string& building, const glm::vec2& at, std::string* name, float yawDegrees, const std::string& over) override;
			void ForgetPlacements() override;
			const std::vector<TribeHousehold>& Households() const override;
			const ProductionPlan& Plan() const override;
			bool ClanKnowsTech(const std::string& tech) const override;
			Field& MarkField(const glm::vec2& origin, int plots) override;
			Stockpile* AddStockpile(const std::string& name, const glm::vec2& pos, const std::string& kind) override;
			std::vector<GroundRect> TakenGround() const override;
			std::optional<glm::vec2> FieldOriginFor(const glm::vec2& wanted, int plots) const override;
			void ForgetPosition(const std::string& node) override;
			const SceneryHost& Scenery() const override;
			bool IsProfession(const TribeMember& m, const std::string& family) const override;
			void Witnessed(const TribeMember& m, const std::string& recipe, const std::string& node) override;
			bool SetGoal(const std::string& what, int n, std::string& why) override;
			int GoalHave(const std::string& what) const override;
			bool StationAt(const std::string& station) const override;
			int Beds() const override;
			bool TelemetryOn() const override;
			bool CanFarm(const TribeMember& m) const override;
			const std::map<std::string, std::pair<int, double>>& Searches() const override;
			bool CanBuild(const std::string& building) const override;
			std::string CancelSite(const std::string& site, std::map<std::string, int>* returned) override;
			const std::function<float(float, float)>& GroundHeight() const override;
			void ReadPlacementsAgain() override;
			const std::vector<TribeSight>& Sights() const override;
			void OutsideGround(std::vector<GroundRect>& out) const override;
			bool PlayerClan() const override;
			glm::vec2 FirePos() const override;
			const std::vector<TribeSight>& SightsNow() override;
			std::string FoodToEat(const Inventory& inv) const override;
		private:
			Tribe& m_Tribe;
		};
		Services m_Do{ *this };
		ClanTelemetry m_Telemetry;   // T10 K2: the sink (not owned), the clan, the clocks and what was written (GB/Game/ClanTelemetry.h)
		std::map<std::string, int> m_Culture;    // V4
		bool m_Leaping = false;                  // V6: inside Leap (the society lives its days fed and sheltered)
		int m_LeapCap = 0;                       // ... while it has fewer living than this
		std::set<std::string> m_RanksReached;    // V7
		void EmitTelemetry();
		void EmitDecision(const TribeMember& m, const std::vector<UtilityOption>& options, const UtilityOption& chosen);
		void EmitEvent(const char* kind, const std::string& who, const std::string& other, const std::string& result, const std::string& text);
		double m_Time = 0.0, m_Clock = 0.0;
		bool m_ClockSet = false;
		float m_Think = 0.0f, m_NeedTimer = 0.0f, m_UpkeepTimer = 0.0f, m_SpoilTimer = 0.0f;
		size_t m_Cursor = 0;                           // the member that gets the next turn at deciding
		glm::vec2 m_Viewer{ 0.0f };
		bool m_HasViewer = false;
		std::map<std::string, AbilityRuntime*> m_Runtimes;   // the runtime of each abstract member's ability system, lent back when it is full again
		bool m_Fire = false;          // the tribe built its campfire (the interactive Config.FireName)
		bool m_WasBurning = false;    // what the log last said of it (it says when it goes out and when it burns again)
		const std::map<std::string, InteractiveDef>* m_InteractiveDefs = nullptr;
		const std::map<std::string, BuildingDef>* m_Buildings = nullptr;
		std::function<float(float, float)> m_Ground;
		std::function<void(const std::string&, const glm::vec2&)> m_DigWell;
		SceneryHost m_Scenery;   // T343
		std::function<bool(const std::string&)> m_KnowsTech;
		float m_PlanTimer = 0.0f;
		struct PlacedSpot { std::string Name; glm::vec2 Pos{ 0.0f }; float Yaw = 0.0f; };
		mutable std::vector<PlacedSpot> m_Placed;   // the sites and buildings of the scene (name, x z, yaw), looked up once per tick
		mutable double m_PlacedAt = -1.0;
		mutable size_t m_PlacedSystems = 0;
		mutable std::shared_ptr<const std::vector<Placed>> m_PlacedOut;   // what Placements() said in this Update (see Placements)
		bool m_Updating = false;
		std::set<std::string> m_Announced;   // the buildings whose end the log has told
		std::map<std::string, double> m_SiteWaiting;   // F4: since when each open site's phase waits for materials (PlanSettlement)
		std::set<std::string> m_NoPlace;               // F6: the buildings the log said have no place (once each)
		// T10 K13: the households, their homes and the upgrades in course (GB/Game/Households.h; not saved: the people and the homes give them
		// back), behind a pointer so that Tribe.h only names its type. Made in the constructor; never null.
		std::unique_ptr<GB::Households> m_HomesPart;
		std::unique_ptr<GB::WorkReach> m_ReachPart;    // O5: the work reach (GB/Game/WorkReach.h; nothing saved), made in the constructor; never null
		bool UpgradeHouse();                           // N1c: starts the better house of one household (false: none to do now)
		void UpdateVillagePlan();                      // measures the site and weighs the grammar (VillagePlan::Update), at each plan
		float VillageReach() const;                    // how far from the fire the clan builds now: the work reach R (UNI-2), else it grows with its people and buildings
		int FieldsWanted() const;                      // G2: the fields the clan marks out now (FarmRules::FieldsFor its living members)
		bool KnowsNearHome(const TribeMember& m, const std::string& item) const;   // a node of `item`, not empty, on the home ground (its memory or the clan's)
		// F4: how much more a site (or what a site lacks) is worth for the time its phase has waited: 1 .. 1 + Construction.AgeMax
		float SiteAge(const std::string& site) const;
		float ItemAge(const std::string& item) const;
		float HomeFactor(const glm::vec2& at) const;
		bool NeededNow(const std::string& item, bool hungry) const;
		int StoreSlots() const;
		// P2: what the experiments of the clan's goals still lack in the store (the inputs of their recipes: meat for cooking, hides, clay)
		std::map<std::string, int> GoalInputs() const;   // the slots of the main store (the economy rules' main store, at least Economy.StoreCapacity)
		// The fuel of `inv` that goes in the campfire: the hottest that no building site nor production chain needs; what they need only at night
		// (before 7, from 19), when the fire is the clan's warmth. "" = none to burn now.
		std::string Burnable(const Inventory& inv) const;   // worth looking for far away (explore, expeditions): see Tribe.cpp   // 1 within Exploration.HomeRadius of the camp, falling off beyond (gather options)
		// F5: the clan's next steps (the technologies of the buildings it needs and of its fields, what they require first) for its experiments
		void UpdateGoals();
		std::map<std::string, std::map<std::string, int>> m_SiteDemandSet;   // what the sites asked the economy for (SetDemand), to take back what they no longer need

		ClanPerception m_Perception;   // T10 K7: the senses: the sights, the occluders, the sounds, the searches that found nothing (GB/Game/ClanPerception.h)
		SpatialMemory m_Clan;
		float m_LodTimer = 0.0f;
		int m_ThinkBudget = -1;   // H16: set from outside (SetThinkBudget)
		FrameCost m_Cost;
		double m_CostTotalMs = 0.0, m_CostPeakMs = 0.0;
		long long m_CostTicks = 0;
		ClanWork m_WorkPart;          // H7: the job board, its clocks and the apprentices (T10 K11: GB/Game/ClanWork.h)
		// T10 K11: the board by its old name, for the parts that still post and progress on it from here and from the friends (Settlement,
		// TribeConflict, TribePlayer, TribeExplore, StockGoals; K12b: ClanStores, K12b-2: FarmZones and Workshops, K12a-2: the economy's jobs, K13: HouseWorks post on ctx.Board); it goes as they do
		// (K12-K17). Tribe is never copied nor moved, so the reference stays good; it is declared after m_WorkPart, which it refers to.
		JobBoard& m_Board = m_WorkPart.Board();
		std::map<std::string, glm::vec2> m_PosCache;
		size_t m_CacheEntities = 0;
		ClanKnowledge m_Knowledge;
		ClanExplore m_ExplorePart;    // H12: the clan's map, its expedition and its moves (saved under "explore"), the regions, the height and the site chooser (T10 K8: GB/Game/ClanExplore.h)
		Society m_Society;            // H9 + H10
		Spawner m_Spawner;
		float m_CampTimer = 0.0f;     // members sitting together at the camp grow closer this often (Relations.CampSeconds)
		std::string m_FoodBy;         // who last brought food to the store
		std::map<std::string, std::string> m_LastWorker;   // node -> who last gathered from it
		ClanLogistics m_Logistics;    // H18: the stores, the deposits, spoilage and the fields on the clock (T10 K12a: GB/Game/ClanLogistics.h)
		// T10 K12a: the economy's state (fields, stockpiles and counters, saved under "economy") is ClanLogistics'; this is it by its old name, for
		// the parts that still read and write it from here (TribeEconomy's stores and plan input, Settlement, TribePlayer, TribeSocial); it goes as
		// they do (K12a-2: the job pipeline went to ClanLogistics, on its own state). (K12b: ClanStores, HomeMeals and WildSeeds, K12b-2: FarmZones and Workshops read it on the context, ctx.Logistics.) Tribe is never copied nor moved, so the
		// reference stays good; it is declared after m_Logistics, which it refers to.
		EconomyState& m_Econ = m_Logistics.State();
		ProductionPlan m_Plan;
		StationFinder m_Stations;
		std::map<std::string, std::map<std::string, int>> m_Demand;   // source -> item -> units
		VillagePlan m_Village;        // the village's grammar, its axis and the lineages' anchors (saved: "village")
		TribeOutside m_Outside;       // H13: the clans around (none for a tribe alone)
		std::function<bool(const std::string&)> m_NameTaken;
		PlayerSociety m_Players;      // H15: standing and proposals of the players of the clan (saved under "player")
		bool IsOutside(const std::string& kind) const { return std::find(m_Outside.Kinds.begin(), m_Outside.Kinds.end(), kind) != m_Outside.Kinds.end(); }

		CombatSystem* m_Combat = nullptr;   // H14: the fights of the world (not owned)
		IHostility* m_Hostility = nullptr;
		std::string m_ClanName = "Clan";
		ConflictState m_Conflict;     // H14 (saved under "conflict")
		SocialState m_Social;         // social life (saved under "social")
		ClanTrails m_TrailsPart;      // T5c: the worn ground, the stretch to pave (saved under "trails") and SetTrailNavigation (T10 K6: GB/Game/ClanTrails.h)
		using Animal = GB::TribeAnimal;
		std::vector<Animal> m_Animals;   // the animals of the rules near the camp, refreshed with the conflict clock (not saved: the world has them)

	};
}
