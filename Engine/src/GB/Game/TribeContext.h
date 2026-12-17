#pragma once
#include "GB/Game/Logistics.h"
#include "GB/Game/TribeTypes.h"
#include <cstddef>
#include <functional>
#include <glm/glm.hpp>
#include <map>
#include <optional>
#include <string>
#include <vector>

// T10 K4 (documentation/02_tecnico/arquitectura/TRIBE_REFACTOR.md §3.3): the contract between Tribe and its components.
//
// A component of the tribe (NeedPacks is the first) keeps no reference to it. Each of its functions gets a TribeContext: references to the
// shared core of the clan (its rules, its links to the world, the clock, the members, the store, the claims, the clan's memory, the job board,
// the knowledge, the society and the journal) and the tribe's methods a component may call: the shared ones in Do (Do.Where(m), Do.Order(m, ...)),
// the ones only it asks through its own interface (ctx.TrailDo->TrailNote(...); T10 K11b).
//
// The rules:
//   - The context is built by the tribe and passed in each call; nobody keeps it (not in a member, not in a lambda, not in a static).
//   - Members go by name or by index within a call; never a TribeMember* kept from one call to the next (Members is a std::vector: a birth or
//     an admission may move it).
//   - A const TribeContext& is for the functions that only read: its references are not made const by it, so they promise it.
//   - What a component needs and is not here is added when the cut that needs it comes (a reference here, or one service there), not before.
namespace GB
{
	struct LayoutFrame;
	class ClanJournal;      // (GB/Game/ClanJournal.h; the rest of the core comes with TribeTypes.h)
	class GameplayWorld;
	class EntityWorld;
	class CombatSystem;     // (GB/Gameplay/Combat.h, with IHostility)
	class IHostility;
	class ClanLogistics;    // (GB/Game/ClanLogistics.h: the stores, the deposits, spoilage and the fields on the clock; K12b)
	struct SitePlacement;   // (GB/Game/SettlementPlanner.h)
	struct GroundRect;      // (GB/Game/GroundFootprint.h)
	struct SceneryHost;     // (GB/Game/Scenery.h)
	struct ProductionPlan;  // (GB/Game/Production.h)
	class Field;            // (GB/Gameplay/Farming.h)
	// The colony's slots of the tribe (TribeColonyRefs), each in its own header
	class ClanStores;
	class ColonyDesignations;
	class ColonyOrders;
	struct ColonyMandate;   // (ColonyOrders::Mandate, GB/Game/ColonyOrders.h)
	class FarmZones;
	class HouseModules;
	class RecipeChoices;
	class ResearchQueue;
	class Routes;
	class StockGoals;
	class WorkPriorities;
	class Workshops;
	class TrailState;       // (GB/Game/Trails.h: the clan's worn ground, ClanTrails::State)
	class WorkReach;        // (GB/Game/WorkReach.h: the clan's work reach, O5)
	struct EnsembleState;   // (GB/Game/Ensembles.h: a set of buildings and whether it stands)
	class ClanEnsembles;
	class ClanMasonry;    // (GB/Game/ClanEnsembles.h: the clan's building ensembles, a colony slot; UNI-2)
	class Earthworks;       // (GB/Game/Earthworks.h: the works on the ground, a colony slot; UNI-2)
	struct GroundHost;      // (GB/Game/Earthworks.h: how the host's ground is changed)
	class Households;       // (GB/Game/Households.h: who lives with whom, the beds, the housing ledger; UNI-2 on the context)
	class ClanExplore;      // (GB/Game/ClanExplore.h: the clan's map, its moves and whether it settled; UNI-2 on the context)

	// The tribe's methods a component calls, split by who asks them (T10 K11b): a service one component asks goes in that component's interface,
	// one that two or more ask goes in ITribeBase. The tribe implements them all (Tribe::Services, through ITribeServices) with one-line calls on
	// its own methods, which stay non-virtual: the virtual call is only paid going through the context. Each one does what the tribe's method of
	// the same name does (Tribe.h). A new component declares its own interface here, adds it to ITribeServices and a pointer to TribeContext.
	// What two or more components ask (the members, the clock and the agenda, the clan's places and lines). Ctx.Do.
	class ITribeBase
	{
	public:
		virtual glm::vec2 Where(const TribeMember& m) const = 0;            // where it is now (the body, or the abstract agent)
		virtual glm::vec2 CampSpot(const TribeMember& m) const = 0;         // its place at the camp
		virtual bool Order(TribeMember& m, const std::string& orders) = 0;   // hands it a task list (false: refused)
		virtual bool HasFailed(const TribeMember& m) const = 0;             // its last orders failed
		virtual TribePlacedList Placements() const = 0;                     // every site and building of the clan, by name
		virtual void Say(const TribeMember& m, const std::string& text) = 0;   // a line of the member: the log, the chronicle, the telemetry, the history
		virtual bool IsFood(const std::string& item) const = 0;
		virtual const TribeMember* FindMember(const std::string& name) const = 0;
		virtual void TellClan(const std::string& text) = 0;                 // a line of the clan (ClanJournal::TellClan)
		virtual float Hour() const = 0;                                     // the hour of the day, 0..24
		virtual Season CurrentSeason() const = 0;
		virtual double WorldSeconds() const = 0;                            // the world's clock (the tribe's own while none is set)
		virtual float AgendaFactor(const std::string& role, const std::string& kind, float hour, Season season) const = 0;
		virtual float MemberWeight(const TribeMember& m, const std::string& kind) const = 0;
		virtual std::string SkillFamilyOf(const std::string& kind) const = 0;
		virtual bool HasFire() const = 0;
		virtual int FoodIn(const Inventory& inv) const = 0;
		virtual const TribeHousehold* HouseholdOf(const std::string& member) const = 0;
		virtual bool IsBusy(const TribeMember& m) const = 0;
		virtual int StoreCap(const std::string& item) const = 0;            // how much of `item` the store keeps
		virtual size_t IndexOf(const TribeMember& m) const = 0;             // its index in Members (K12a: up from INeedPackServices, ClanLogistics asks it too)
		virtual int Stored(const std::string& item) const = 0;              // units in the main store and every stockpile (K12a: up from IWorkServices)
		virtual int CarryLimit(const TribeMember& m) const = 0;             // things it carries before it goes to a store (K12b: up from ILogisticsServices, ClanStores asks it too)
		virtual float FoodDays() const = 0;                                 // days of food in hand (FoodStock::Days; K12b-2: up from IWorkServices, FarmZones and Workshops ask it too)
		virtual bool CanFarm(const TribeMember& m) const = 0;               // it may farm (K12b-2: up from IWildSeedServices, FarmZones asks it too)
		virtual void Practise(TribeMember& m, const std::string& activity, const std::string& key, float units) = 0;   // the member trains a skill (K12b-2: up from ITrailServices, Workshops asks it too)
		virtual const std::function<float(float, float)>& GroundHeight() const = 0;   // the height of the ground (x, z) the host gave (Tribe::SetGround; empty: none). UNI-2: up from IHouseServices, Earthworks asks it too

	protected:
		~ITribeBase() = default;   // never deleted through the interface: the tribe owns what implements it
	};

	// K4: what only NeedPacks asks. Ctx.NeedDo. (K12a: empty since IndexOf went up to ITribeBase, ClanLogistics asks it too; kept, as the
	// need_packs test builds its context with it, until a cut drops it with NeedDo.)
	class INeedPackServices
	{
	protected:
		~INeedPackServices() = default;   // never deleted through the interface: the tribe owns what implements it
	};

	// K4b-1 and K5b: what the colony asks (ColonyOrders and WorkPriorities, RecipeChoices, StoreLayout, BushKeeper, ColonyDesignations,
	// ResearchQueue, TechTiers, Routes, ResearchSeats; K12b: ClanStores and HomeMeals, slots of the colony too). It holds the calls on a component
	// of the tribe not on the context yet, which still asks for the tribe (each retargets when its component comes onto the context: HouseModules
	// in K13; Transplant in K14 or K20; TechVerbs; K12a-2: ShopMine and ShopWorkplaceOf went, WorkPriorities calls Workshops on the context).
	// UseLearning and WildSeeds, with interfaces of their own, ask some of
	// these too (EmitEvent; DepositPlace, TechKnows, TransplantHeld): shared, they go up to ITribeBase when their other callers' cut comes.
	// HomeDines stays while Routes asks it (it is HomeMeals::Dines on the context). Ctx.ColonyDo.
	class IColonyServices
	{
	public:
		virtual int InFlight(const std::string& site, const std::string& item) const = 0;   // units of `item` on their way to `site`
		virtual void UpdateGoals() = 0;                                      // the clan's next steps for its experiments
		virtual glm::vec2 SleepSpot(const TribeMember& m) const = 0;         // its bed, else a free bed, else its place at the camp
		virtual float SurvivalFactor(const Job& job) const = 0;            // the pyramid of needs on a job
		virtual void NoteClan(const std::string& text) = 0;                 // the same, through the public name (Tribe::NoteClan)
		virtual bool ClanKnows(const Recipe& r) const = 0;                  // some living member knows how to make it
		virtual std::vector<TribeSettlementSite> SettlementSites() const = 0;
		virtual void EmitEvent(const char* kind, const std::string& who, const std::string& other, const std::string& result, const std::string& text) = 0;
		virtual const Inventory* Pantry(const std::string& household) const = 0;
		// HouseModules::UseSpot and WorkOpenFor (K13: HouseModules talks through the context now, so RecipeChoices and ColonyDesignations may call
		// ctx.Colony.Modules themselves and these two go; kept in K13, which does not touch those components)
		virtual bool ModuleUseSpot(const std::string& site, glm::vec2& at) const = 0;
		virtual bool ModuleWorkOpenFor(const std::string& house, const std::string& kind, const TribeMember* asking) const = 0;
		virtual bool HomeDines(const std::string& home) const = 0;                                                    // HomeMeals::Dines
		virtual bool TechKnows(const std::string& verb) const = 0;                                                    // TechVerbs::Knows
		virtual std::string TechWhyNot(const std::string& kind, const std::string& what) const = 0;                   // TechVerbs::WhyNot
		virtual std::string TransplantHeld(const std::string& node, const glm::vec2& at) const = 0;                   // Transplant::Held
		virtual std::string TransplantWhyNot(const TribeMember& m, const std::string& node, const glm::vec2& to) const = 0;   // Transplant::WhyNot
		virtual std::string TransplantPrepare(const TribeMember& m, const std::string& text, ColonyMandate& d) const = 0;      // Transplant::Prepare
		virtual int TransplantStep(TribeMember& m, ColonyMandate& d, std::string& why) = 0;                                 // Transplant::Step (its Transplant::Outcome as an int)
		virtual void TransplantAbandon(TribeMember& m, const ColonyMandate& d) = 0;                                         // Transplant::Abandon
		virtual void Decide(TribeMember& m) = 0;                                          // the member's choice and its orders, now
		virtual bool Execute(TribeMember& m, const UtilityOption& option) = 0;
		virtual void Finish(TribeMember& m) = 0;                                          // the job it is on ends: its accounting
		virtual TribeMember* MemberNamed(const std::string& name) = 0;
		virtual std::string WhyFailed(const TribeMember& m) const = 0;
		virtual int ExecuteSettlement(TribeMember& m, const UtilityOption& o) = 0;          // -1: not a settlement option; 0: failed; 1: given
		virtual bool SiteWorkable(const std::string& site) const = 0;
		virtual void SettlementOptions(TribeMember& m, std::vector<UtilityOption>& opts) const = 0;
		virtual bool ExecuteSocial(TribeMember& m, const UtilityOption& option) = 0;
		virtual std::string DepositPlace(const TribeMember& m, glm::vec2& where) const = 0;
		virtual float Mood(const std::string& member) const = 0;
		// K12b: what ClanStores and HomeMeals ask (the store buildings' ledger and the households' pantries, colony slots on the context now)
		virtual bool StationAvailable(const std::string& station) const = 0;   // a station of that kind is there (or none is needed)
		virtual bool ClanKnowsBuilding(const BuildingDef& def) const = 0;      // no technology locks it, or a living member knows one that unlocks it
		virtual SitePlacement SitePlacementFor(const BuildingDef& def) const = 0;   // what a new site of it must clear now, as the planner sees it
		virtual float VillageReach() const = 0;                              // how far from the fire the clan builds now (UNI-2: the work reach R when the rules have one)
		virtual void VillageLayoutOf(LayoutFrame& out) const = 0;           // the village's layout now (Tribe::VillageFrame, GB/Game/VillageLayout.h)
		// a building site of `building` at `at` ("" = started); K13: turned `yawDegrees` (0: not turned, as Tribe::StartSite), for HouseModules' modules
		virtual std::string StartSite(const std::string& building, const glm::vec2& at, std::string* name, float yawDegrees = 0.0f, const std::string& over = {}) = 0;   // (over: the finished building it rebuilds, GB/Game/BuildingUpgrades.h)
		virtual void ForgetPlacements() = 0;                                 // the list Placements() handed out is stale (a building came down)
		virtual const std::vector<TribeHousehold>& Households() const = 0;   // who lives with whom and which house is whose
		// K12b-2: what FarmZones and Workshops ask (colony slots on the context now, as ClanStores and HomeMeals; ShopFind and FarmKnows went:
		// they call Workshops::Find and FarmZones::Knows on the context)
		virtual const ProductionPlan& Plan() const = 0;                      // the production plan of now (Tribe::Plan)
		virtual bool ClanKnowsTech(const std::string& tech) const = 0;       // a living member knows the technology
		virtual Field& MarkField(const glm::vec2& origin, int plots) = 0;    // a new field of the clan's own (Tribe::MarkField; `plots` 0 = FarmRules::Plots)
		virtual Stockpile* AddStockpile(const std::string& name, const glm::vec2& pos, const std::string& kind) = 0;   // a new stockpile (nullptr: refused)
		virtual std::vector<GroundRect> TakenGround() const = 0;             // the ground the clan's sites, buildings and fields take (TakenGround, GroundFootprint.h)
		virtual std::optional<glm::vec2> FieldOriginFor(const glm::vec2& wanted, int plots) const = 0;   // a field's origin on free ground (FieldPlacement.h)
		virtual void ForgetPosition(const std::string& node) = 0;            // the place of a node that is gone leaves the tribe's cache of positions
		virtual const SceneryHost& Scenery() const = 0;                      // the host's trees and rocks (Tribe::SetScenery)
		virtual bool IsProfession(const TribeMember& m, const std::string& family) const = 0;   // the skill family is its trade
		virtual void Witnessed(const TribeMember& m, const std::string& recipe, const std::string& node) = 0;   // the people round it see it make the recipe (learning by watching)
		virtual bool SetGoal(const std::string& what, int n, std::string& why) = 0;   // StockGoals::Set (false: refused, and why)
		virtual int GoalHave(const std::string& what) const = 0;             // StockGoals::Have: what the clan has of an item or a tag

	protected:
		~IColonyServices() = default;   // never deleted through the interface: the tribe owns what implements it
	};

	// K6: what ClanTrails asks. Ctx.TrailDo.
	class ITrailServices
	{
	public:
		virtual void TrailNote(const std::string& text) = 0;                // a line of the clan about its paths (ClanJournal::TrailNote: TellClan and its "say" event)
		virtual std::map<std::string, int> SiteDemand() const = 0;          // what the building sites still lack, item -> units
		virtual float StockWanted(const std::string& item) const = 0;       // the stock target of `item`
		// (K12b-2: Practise went up to ITribeBase, Workshops asks it too)

	protected:
		~ITrailServices() = default;   // never deleted through the interface: the tribe owns what implements it
	};

	// K7: what ClanPerception asks. Ctx.SenseDo.
	class IPerceptionServices
	{
	public:
		virtual void Tell(const std::vector<KnowledgeEvent>& events) = 0;   // what the knowledge says: the log, the relations, the clan's events (Tribe::Tell)
		virtual void ShareAtlas(TribeMember& m) = 0;                        // the ground it saw joins the clan's map (H12)

	protected:
		~IPerceptionServices() = default;   // never deleted through the interface: the tribe owns what implements it
	};

	// K8: what ClanExplore asks. Ctx.ExploreDo.
	class IExploreServices
	{
	public:
		virtual bool KnowsNodeOf(const std::string& item, bool clanOnly) const = 0;           // a node of `item` the clan (unless clanOnly, a member) knows
		virtual bool CanGatherItem(const TribeMember& m, const std::string& item) const = 0;  // it has what gathering `item` asks (a pickaxe for copper)
		virtual bool NeededNow(const std::string& item, bool hungry) const = 0;               // worth looking for far away now
		virtual float FoodShortage() const = 0;                             // how short of food the clan is, 0..1
		virtual std::string FirstFood(const Inventory& inv) const = 0;      // the first food of `inv` ("" = none)
		virtual void PostJobs() = 0;                                        // the clan posts its jobs on the board now
		virtual void Share(TribeMember& m) = 0;                             // it tells the clan at the camp what it saw (ClanPerception::Share)
		virtual bool MoveCamp(const glm::vec2& to, const std::string& why) = 0;   // the clan moves its camp (Tribe::MoveCamp: it writes the camp of the rules)

	protected:
		~IExploreServices() = default;   // never deleted through the interface: the tribe owns what implements it
	};

	// K9: what RaidPlanner asks. Ctx.RaidDo.
	class IRaidServices
	{
	public:
		virtual const std::string& ClanName() const = 0;                    // the clan's name (its side in the fights and in the hostility)
		virtual float Defense() const = 0;                                  // the defense of its finished buildings and yards
		virtual void ClanEvent(const std::string& event) = 0;               // counted towards the traditions

	protected:
		~IRaidServices() = default;   // never deleted through the interface: the tribe owns what implements it
	};

	// K11: what ClanWork asks (the posters of its chain, in PostJobs' order, and what its bodies read of the tribe). Ctx.WorkDo.
	class IWorkServices
	{
	public:
		virtual void PlanEconomy() = 0;                                     // H18: the production plan of now (Tribe::Plan)
		virtual void PostSettlementJobs() = 0;                              // H8: "deliver" and "build" for the sites
		virtual void PostEconomyJobs() = 0;                                 // H18: make, farm and haul
		virtual void PostExpedition() = 0;                                  // H12: a party forming or out
		virtual void PostConflictJobs() = 0;                                // H14: hunts
		virtual void PostStockGoals() = 0;                                  // T307: the hunts of a stock goal (StockGoals::Post)
		virtual void PostBushes() = 0;                                      // T335: a berry bush moved by the camp (BushKeeper::Post)
		virtual void WithdrawUnknown(JobBoard& board) = 0;                  // T322: no job of a verb the clan does not know (TechVerbs::Withdraw)
		virtual float StockFor(const std::string& item, size_t members) const = 0;   // the stock target of `item` for a clan of `members`
		virtual bool FoodCeilingReached() const = 0;                        // T359: days of food enough (FoodCeiling::Reached)
		virtual float FoodUnitsFor(const std::string& item, float days, float mouths) const = 0;   // T346: units of `item` that feed them so long (FoodStock::UnitsFor)
		virtual float StoreKeep() const = 0;                                // the buildings' factor on how fast the store's food goes off
		virtual bool ToolsReady() const = 0;                                // every worker has the tool of its trade
		virtual float FireFuel() const = 0;
		virtual bool FireBurning() const = 0;
		// (K12b-2: FoodDays went up to ITribeBase, FarmZones and Workshops ask it too)
		virtual std::string CraftStation(const std::string& recipe) const = 0;   // the station the recipe can be made at now ("" = none there)
		virtual float RoleWeight(const std::string& role, const std::string& kind) const = 0;   // how much a role likes an option
		// (UNI-2: QualityOfLife went to Households, ctx.Homes->QualityOfLife(ctx))

	protected:
		~IWorkServices() = default;   // never deleted through the interface: the tribe owns what implements it
	};

	// K12a: what ClanLogistics asks. K12b: its calls on ClanStores and HomeMeals go straight to them on the context (ctx.Colony.Stores, HomeMeals),
	// and CarryLimit went up to ITribeBase. K12a-2: its job pipeline asks StationAt with the place (ILearningServices::StationAt is the same
	// without it: one shared service in ITribeBase when UseLearning's call moves), and calls Share (ExploreDo) and Witnessed (ColonyDo) on their
	// components' interfaces (shared, they go up to ITribeBase with their other callers' cut). Ctx.LogisticsDo.
	class ILogisticsServices
	{
	public:
		virtual float TechModifier(const std::string& key) const = 0;       // TechModifiers::Of
		virtual bool StationAt(const std::string& station, glm::vec2* where = nullptr) const = 0;   // a station of that kind is there, and where (Tribe::StationAt)

	protected:
		~ILogisticsServices() = default;   // never deleted through the interface: the tribe owns what implements it
	};

	// K12b: what UseLearning asks (learning by use; the physical gate of the technologies). Ctx.LearnDo.
	class ILearningServices
	{
	public:
		virtual bool StationAt(const std::string& station) const = 0;       // a station of that kind stands (or a lit fire for one)
		virtual int Beds() const = 0;                                       // the clan's beds
		virtual bool TelemetryOn() const = 0;                               // a telemetry sink is set (Tribe::Telemetry)

	protected:
		~ILearningServices() = default;   // never deleted through the interface: the tribe owns what implements it
	};

	// K12b: what WildSeeds asks (wild seed from afar). Ctx.SeedDo.
	class IWildSeedServices
	{
	public:
		// (K12b-2: CanFarm went up to ITribeBase, FarmZones asks it too; FarmKnows went: FarmZones::Knows on the context)
		virtual const std::map<std::string, std::pair<int, double>>& Searches() const = 0;   // item -> (searches, wait until): the searches that found nothing (ClanPerception::Searches)

	protected:
		~IWildSeedServices() = default;   // never deleted through the interface: the tribe owns what implements it
	};

	// K13: what HouseModules asks (the yards, sizes, closures and works of the houses), past what the colony's services give it. Ctx.HouseDo.
	class IHouseServices
	{
	public:
		virtual bool CanBuild(const std::string& building) const = 0;       // the clan knows how to raise it (Tribe::CanBuild)
		virtual std::string CancelSite(const std::string& site, std::map<std::string, int>* returned) = 0;   // an open site comes down, what was brought back to the store ("" = done)
		// (UNI-2: GroundHeight went up to ITribeBase, Earthworks asks it too)
		virtual void ReadPlacementsAgain() = 0;                              // the scene changed under the sites: look up their places again (not only ForgetPlacements)
		virtual const std::vector<TribeSight>& Sights() const = 0;          // what the members see now, as it is (ClanPerception::Sights; not refreshed)
		virtual void OutsideGround(std::vector<GroundRect>& out) const = 0;  // the ground the other clans take (TribeOutside::Ground, when the host set one)

	protected:
		~IHouseServices() = default;   // never deleted through the interface: the tribe owns what implements it
	};

	// K13: what Households asks (who lives with whom, the houses and the beds). Ctx.HomeDo.
	class IHouseholdServices
	{
	public:
		virtual bool PlayerClan() const = 0;                                 // the player's clan of the colony (Tribe::PlayerClan)
		virtual glm::vec2 FirePos() const = 0;                               // where the campfire is
		virtual const std::vector<TribeSight>& SightsNow() = 0;             // what the members see, looked at first when nothing is seen yet (ClanPerception::Refresh)
		virtual std::string FoodToEat(const Inventory& inv) const = 0;      // what a member eats first from `inv` (Tribe::FoodToEat; UNI-2: a hungry beggar fed from the store)
		// (UNI-2: Ensembles went: ClanEnsembles is a colony slot, ctx.Colony.Ensembles)

	protected:
		~IHouseholdServices() = default;   // never deleted through the interface: the tribe owns what implements it
	};

	// Every service at once: only what implements them (Tribe::Services, a test's fake of all) names it; a component names its own interface.
	// ITribeBase goes first, so that the calls most asked (Where, Order, Say) need no adjustment of `this`.
	class ITribeServices : public ITribeBase, public INeedPackServices, public IColonyServices, public ITrailServices, public IPerceptionServices,
		public IExploreServices, public IRaidServices, public IWorkServices, public ILogisticsServices, public ILearningServices, public IWildSeedServices,
		public IHouseServices, public IHouseholdServices
	{
	protected:
		~ITribeServices() = default;
	};

	// The tribe's links to the world (not owned; any of them may be null, as in the tribe).
	struct TribeWorldRefs
	{
		GameplayWorld* Gameplay = nullptr;
		const ItemLibrary* Items = nullptr;
		const std::map<std::string, BuildingDef>* Buildings = nullptr;
		EntityWorld* Entities = nullptr;
		const RecipeBook* Recipes = nullptr;
		CombatSystem* Combat = nullptr;         // K9: the fights of the world (Tribe::SetCombat)
		IHostility* Hostility = nullptr;        // K9: the attitudes of the clans (Tribe::SetCombat)
	};

	// The colony's slots of the tribe, for a component that reads or asks another's (its own state lives in ColonyState (GB/Game/ColonyState.h), behind the tribe's pimpl since K4b-2). A call on
	// one that asks for the tribe goes through the services above instead.
	struct TribeColonyRefs
	{
		ColonyOrders& Orders;
		FarmZones& Zones;
		HouseModules& Modules;
		ClanStores& Stores;
		Workshops& Shops;
		StockGoals& Goals;
		WorkPriorities& WorkTable;
		ResearchQueue& Research;
		Routes& RouteLog;
		ColonyDesignations& Designations;   // K11: the player's marks (their jobs are posted in ClanWork::PostJobs)
		RecipeChoices& Choices;             // K12b: which recipes each building makes (TL4)
		// UNI-2: B's slots of the tribe, colony slots now
		Earthworks& Works;                  // the player's works on the ground (posted in ClanLogistics::PostEconomyJobs, after the farm zones)
		GroundHost& Ground;                 // how the host's ground is changed (Tribe::SetGroundHost; none: nothing can be levelled)
		ClanEnsembles& Ensembles;           // the building ensembles of the clan and what they give
		ClanMasonry& Masonry;               // the stone of the clan's buildings and what it gives (GB/Game/Masonry.h)
	};

	struct TribeContext
	{
		const TribeConfig& Config;
		TribeWorldRefs World;
		const double& Time;                     // the tribe's clock (Tribe::Time)
		std::vector<TribeMember>& Members;
		Inventory& Store;                       // the clan's store
		NodeClaims& Claims;                     // node -> the worker that goes there
		SpatialMemory& ClanMemory;              // what the clan remembers of the world
		JobBoard& Board;                        // the clan's jobs and who holds them
		ClanKnowledge& Knowledge;
		Society& People;
		ClanJournal& Journal;                   // read the log and the chronicle here; a member's line goes out through Do.Say
		ClanLogistics& Logistics;               // K12b: the stores, the deposits, spoilage and the economy's state (fields, stockpiles, pantries): Logistics.State()
		const std::map<std::string, ResourceNodeDef>& Defs;   // the kinds of resource node (Tribe::NodeDefs)
		TribeColonyRefs Colony;
		ITribeBase& Do;                         // what two or more components ask (Do.Where(m), Do.Order(m, ...))
		// T10 K11b: what one component asks, each through its own interface. Tribe::Context sets them all; they are pointers, last and null by
		// default, only so that a test's context gives just the ones its component asks (need_packs: NeedDo).
		INeedPackServices* NeedDo = nullptr;    // NeedPacks
		IColonyServices* ColonyDo = nullptr;    // ColonyOrders and the colony's components of K4b-1
		ITrailServices* TrailDo = nullptr;      // ClanTrails
		IPerceptionServices* SenseDo = nullptr; // ClanPerception
		IExploreServices* ExploreDo = nullptr;  // ClanExplore
		IRaidServices* RaidDo = nullptr;        // RaidPlanner
		IWorkServices* WorkDo = nullptr;        // ClanWork
		ILogisticsServices* LogisticsDo = nullptr;   // ClanLogistics (K12a)
		ILearningServices* LearnDo = nullptr;   // UseLearning (K12b)
		IWildSeedServices* SeedDo = nullptr;    // WildSeeds (K12b)
		IHouseServices* HouseDo = nullptr;      // HouseModules (K13)
		IHouseholdServices* HomeDo = nullptr;   // Households (K13)
		// O5: the clan's trails (read only) and its work reach (WorkReach::Now(ctx)); null in a test's context that does not set them
		const TrailState* Trails = nullptr;
		WorkReach* Reach = nullptr;
		// UNI-2: the households (the beds, the housing ledger, the quality of life) and the exploration (whether the clan settled: WorkReach
		// reads it); null in a test's context that does not set them (no households; a nomad clan)
		Households* Homes = nullptr;
		const ClanExplore* Explore = nullptr;
	};
}
