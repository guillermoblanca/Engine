#pragma once
#include "GB/AI/Abstract.h"
#include "GB/AI/Memory.h"
#include "GB/AI/Mind.h"
#include "GB/AI/Needs.h"
#include "GB/AI/Perception.h"
#include "GB/AI/Utility.h"
#include "GB/Game/DataNeeds.h"
#include "GB/Game/Economy.h"
#include "GB/Game/Exploration.h"
#include "GB/Game/FoundingRules.h"
#include "GB/Game/GroundFootprint.h"
#include "GB/Game/JobBoard.h"
#include "GB/Game/Knowledge.h"
#include "GB/Game/PlayerMember.h"
#include "GB/Game/Schedule.h"
#include "GB/Game/ShoreWater.h"
#include "GB/Game/Skills.h"
#include "GB/Game/Social.h"
#include "GB/Game/Society.h"
#include "GB/Game/Trails.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/Ecology.h"
#include "GB/Gameplay/Items.h"
#include "GB/Gameplay/SiteChoice.h"
#include "GB/Gameplay/WorldResources.h"
#include "GB/Navigation/NavGrid.h"
#include <functional>
#include <glm/glm.hpp>
#include <map>
#include <memory>
#include <string>
#include <vector>

// T10 K1: the types of GB/Game/Tribe.h, out of the class (TRIBE_REFACTOR.md); the functions are defined in Tribe.cpp.
namespace GB
{
	// What the tribe needs from a character, so the logic runs the same with a real actor in the editor and with a stand-in in a test.
	class ITribeBody
	{
	public:
		virtual ~ITribeBody() = default;
		virtual bool Busy() const = 0;                                     // still doing the last orders
		virtual bool Failed() const = 0;                                   // the last orders failed
		virtual std::string Error() const { return {}; }                   // why, when it can say
		virtual glm::vec2 Position() const = 0;                           // x, z
		virtual bool Do(const std::string& tasks, std::string& error) = 0;   // a task list (see GB/Game/TaskList.h)
		virtual Inventory& Bag() = 0;
		// Optional (a body that cannot say answers as if everything were fine):
		virtual bool CanStandAt(const glm::vec2&) const { return true; }   // can it be sent to this point (not a wall, deep water...)
		virtual bool CanReach(const glm::vec2& to) const { return CanStandAt(to); }   // ... and is there a way from where it is
		virtual float WaterDepthAt(const glm::vec2&) const { return 0.0f; }   // T245: metres of water over the ground there (a site never stands in it)
		virtual void Teleport(const glm::vec2&) {}                          // put it there (the abstract agent hands its place back to the body)
		virtual void SetSuspended(bool) {}                                  // stop animating and drawing it while the tribe simulates it abstractly
		// How it values the terrain from now on (its role's profile and how loaded it is): its next paths, CanReach and Route use it.
		virtual void SetNavigation(const NavProfile&) {}
		// The way the body would walk from `from` to within `reach` of `to` (see AbstractAgent::Route): the abstract agent walks it so it goes
		// round water and walls as the body would. False: there is no way. The default is the straight line.
		virtual bool Route(const glm::vec2& from, const glm::vec2& to, float reach, std::vector<glm::vec2>& points) const { (void)from; (void)reach; points.assign(1, to); return true; }
		// H16: may the abstract agent plan a Route now? A body on a grid asks the grid's plan budget (NavGrid::AllowPlan with its own ticket), so far
		// members and actors share the searches of a frame fairly. False: it waits a frame. The default: always.
		virtual bool MayPlan() { return true; }
		// H9: how grown it is, 0..1 of an adult's height (a child grows every day; see Society::Growth). A body that cannot change its size ignores it.
		virtual void SetGrowth(float) {}
		// T5c: how much faster than its own speed it walks now (1 = its own; a trail or a paved path under its feet, GB/Game/Trails.h).
		virtual void SetPace(float) {}
	};

	struct TribeMember
	{
		std::string Name, Role;
		ITribeBody* Body = nullptr;
		std::string Job, Detail;      // what it is doing now: "gather", "deposit", "craft", "fire", "eat", "sleep", "rest"... and the node or item
		std::string Watched;          // the job and detail the watchdog saw last, and since when (Tribe::Update: a talk that never ends is let go)
		double WatchedSince = 0.0;
		int Deposited = 0;            // units carried to the store
		int Made = 0;                 // tools and objects made
		int Failures = 0;
		// Nodes this member could not get to (name -> until when it does not go there again, how many times it failed): the perception sees them whole every
		// moment, so marking them empty in the memory is not enough to stop it trying the same one again at once. Not saved: it is a matter of minutes.
		std::map<std::string, std::pair<double, int>> Unreachable;
		int FailRun = 0;              // T388: trips that could not get there, in a row (any other end halves it); the "stuck" alert reads it, nothing else
		std::string FailedTo;         // T388: where the last of them went (a building or a node by name, else "the camp")
		int HomeTries = 0;   // times it failed to walk home from an expedition (after a few it gives up the report: telemetry showed 25,000 in a row)
		std::string Why;              // when resting: why there is nothing to do
		int Meals = 0;                // berries eaten
		bool Hungry = false;          // the store had nothing to eat at the last meal
		bool Dead = false;
		std::string Cause;            // what killed it ("Hunger", "Thirst", "Warmth")
		AgentMind Mind;               // memory, decision and the options it weighed
		bool Abstract = false;        // simulated without its body (far from the camera): see AbstractAgent
		AbstractAgent Agent;
		mutable glm::vec2 Spot{ 0.0f };   // its place at the camp (chosen the first time it is needed)
		mutable bool HasSpot = false;
		int SpotTries = 0;
		// H7: its aptitudes (family -> level, see GB/Game/Skills.h), which rise with the work it does and fall slowly without it, and what it was
		// gathering when its last gather began (the node kind and how many of its item the bag held), to know how much it gathered.
		SkillSet Skills;
		std::string WorkKind;
		int WorkStart = 0;
		// H12: the things it saw were gone (felled, taken) since it last told the clan: the clan forgets them too when it is back at the camp.
		std::vector<std::string> Gone;
		// H15: a person controls it (GB/Game/PlayerMember.h): the brain never decides for it nor sends its body anywhere, it is never abstract and the
		// review of the trades leaves it alone; the clan counts it (needs, meals, beds, the board, relations) and hears what it does (TribePlayer.cpp).
		bool Player = false;
	};

	// The parts of the day of the agenda (see TribeAgenda): "night", "dusk" (the hours before the night) and "day" (the rest).

	// A role: how much it likes each option and the tool of its trade. Data, so a new role or a new kind of node needs no code. The weight of gathering
	// from a node is looked up by the node's id ("fiber_grass"), then by its kind from the most specific up ("Resource.Stone.Flint", then "Resource.Stone"),
	// so a new node of a known kind is already worked; other options are looked up by name ("fire"). Anything the role does not list gets Default.
	struct TribeRole
	{
		std::map<std::string, float> Weights;
		float Default = 0.3f;         // what it gives to what it does not list: anyone helps
		std::string Tool;             // the item it makes and carries for its trade ("" = none)
		std::string ToolTag;          // the tag that counts as having it ("Item.Tool.Axe": a flint axe is one too)
		// How the role walks (H5, JSON "nav"): its weights of slope, water and undergrowth, its limits and how much a load makes slopes and water
		// weigh (LoadFactor). Load itself is not data: the tribe sets it from what the bag holds before every order, so a porter with a full bag
		// goes round the hill it would climb with an empty one.
		NavProfile Nav;
		// Its own agenda (H6, JSON "agenda"): factors that replace the tribe's for this role, part of the day by part of the day and option by option
		// (what it does not list is the tribe's), and NightShift: hours later than the clan that its whole day runs (a night watch: 6).
		AgendaFactors Agenda;
		float NightShift = 0.0f;
		// H7: the role is a profession preset. Skill: the aptitude family it stands for ("woodcutting"): it multiplies the gain and the effect of
		// that family (SkillRules::Profession) and is how the clan finds who is good at it. Fixed: members with this role keep it, and the review
		// of the trades (RoleRules) never gives it to anyone (a guard, a leader set by hand or by data).
		std::string Skill;
		bool Fixed = false;
		// Hands the clan always keeps in this trade (JSON "min"), whatever its stores say: the trade without which something essential stops (the
		// woodcutter: no axe, no wood, no fire). PlanRoles gives them first, and the review of the trades never takes the last of them away.
		int Min = 0;
		bool operator==(const TribeRole&) const = default;
	};

	// The daily agenda of the tribe (H6), as data (the "tribe" section of a content file, see LoadTribeRules): the night is for sleeping, the dusk for coming
	// home, being together and keeping warm, and the work is for the day. Dusk and night come earlier in autumn and winter (TribeConfig::DuskShift).
	struct TribeAgenda
	{
		float DuskHours = 3.0f;       // the dusk is this many hours before the night (NeedsConfig::NightFrom)
		AgendaFactors Factors;        // DefaultAgenda(): night sleep 1.6 and work 0.4; dusk socialize 2.5, warm 1.5, deposit 1.3, explore 0.3
		bool operator==(const TribeAgenda&) const = default;
	};

	// How much of an item the tribe wants in its store before gathering it stops being urgent: the larger of Min and PerMember per member.
	struct StockTarget
	{
		float Min = 12.0f;
		float PerMember = 0.0f;
		bool operator==(const StockTarget&) const = default;
	};

	// What the tribe eats and how much of each thing it wants to keep (the "tribe" section of a content file): no item id in the code.
	struct TribeEconomy
	{
		std::string FoodTag = "Item.Food";          // an item tagged this (or below) is food: eaten when hungry, looked for when there is none ...
		std::string DrinkTag = "Item.Food.Water";   // ... unless it is tagged this (or below): that is drunk, not eaten
		StockTarget DefaultStock;                   // the target of anything Stock does not list (12)
		std::map<std::string, StockTarget> Stock;   // item id -> its target (berry: 6, or 3 per member; wood 10; stone 8)
		// N1b: who owns the food ("property"): "communal" (all of it goes to the clan's store, as always), "household" (what a member brings fills
		// its household's pantry first) or "mixed" (half of it). Each clan its own (`clan property`), to set clans of different kinds side by side.
		std::string Property = "communal";
		int PantryPerMember = 4;                    // food a household keeps in its pantry for each of its members ("pantryPerMember")
		int MembersPerWell = 0;                     // a well dug for every this many living ("membersPerWell"; 0: the clan never digs one)
		ShoreRules Shore;                           // T396: drinking at a river or a lake ("shore"; GB/Game/ShoreWater.h); off without the key
		// ---- the camp and its store (not in the content file: set by whoever builds the tribe)
		glm::vec2 Camp{ 0.0f };       // where the store and the campfire are (x, z)
		float CampY = 0.0f;           // ground height there
		int StoreCapacity = 40;       // slots of the main store (the units of one item it takes are the economy rules' StoreCap, see Tribe::StoreCap)
		int DepositAt = 4;            // units in the bag that send a worker to the store
		int Swings = 3;               // gathers per trip to a node
		float FireSeconds = 500.0f;   // the campfire burns FireHeat of fuel this often: one wood every 500 s (its BurnSeconds attribute is FireSeconds / FireHeat; at 30 s the fire ate ~120 wood an hour a clan and the shelters waited for branches)
		float UpkeepSeconds = 60.0f;  // the camp uses one fibre per member this often (thatch, rope)
		int FireWoodRequired = 4;     // wood in the store before the clan builds its campfire ...
		int FireStoneRequired = 3;    // ... and stone
		bool operator==(const TribeEconomy&) const = default;
	};

	// How often the members look around, decide and feel their needs, and how the log is kept.
	struct TribeSimulationConfig
	{
		float DecisionSeconds = 0.5f;     // a member with nothing special to do decides this often
		float PerceptionSeconds = 0.5f;   // the sights of the world are refreshed (and trusted) about this often
		float LodUpdateSeconds = 0.5f;    // the level of detail follows the viewer this often
		float NeedSeconds = 1.0f;         // how often the needs are moved forward
		float BusyThinkSeconds = 2.0f;    // a member walking or working with orders in flight looks around this often (and decides the moment its orders end); 4x that when abstract
		float IdleThinkSeconds = 1.5f;    // a member with nothing to do looks again this often
		int ThinkPerFrame = 4;            // members that look around and decide in one call to Update (the rest wait their turn: the work is spread over frames)
		int LogLines = 800;               // the log is a ring: the oldest lines go
	};

	// How far an unknown-ground trip goes and how long a sighting is trusted.
	struct TribeExplorationConfig
	{
		float ExploreRadius = 22.0f;   // how far from the camp an unknown-ground trip goes ...
		float RadiusPerTrip = 8.0f;    // ... and how much farther each of the next three trips goes
		float FreshSeconds = 6.0f;     // a sighting this recent is trusted as it is; older ones are checked on arrival
		// The clan's home ground: a node farther than HomeRadius from the camp is worth less to gather from (falling off over HomeFalloff), so the
		// work stays round the camp (the store, the sites and the fields are there) and does not follow a member to wherever it wandered
		float HomeRadius = 60.0f;
		float HomeFalloff = 40.0f;
	};

	// Being together: telling what one knows, being near the camp and the fire, hearing.
	struct TribeCommunityConfig
	{
		float ShareSeconds = 20.0f;     // the least time between two times a member tells the clan what it knows
		float CompanyRadius = 6.0f;     // within this of another member it is not alone
		float NearCampRadius = 5.0f;    // within this of the camp a member is "at the camp" (and trades what it knows)
		float NearFireRadius = 4.5f;    // within this of a lit fire it warms
		float Hearing = 1.0f;           // scales how far sounds reach the members
	};

	// The level of detail: who is simulated with a body.
	struct TribePerformanceConfig
	{
		float DetailRadius = 60.0f;   // members farther than this from the viewer are abstract (0 = always full detail)
		float DetailMargin = 10.0f;   // ... and become full again within this much less (no flicker at the border)
	};

	struct TribeConfig
	{
		TribeSimulationConfig Simulation;
		TribeExplorationConfig Exploration;
		TribeCommunityConfig Community;
		TribePerformanceConfig Performance;
		float DuskShift = 2.0f;       // hours earlier that dusk and night come in winter (and half of it in autumn)
		NeedsConfig Needs;
		NeedBook DataNeeds;            // V5: the needs the content packs add (DataNeeds.h; the "needs" section)
		VisionParams Vision;
		MemoryConfig Memory;
		ChooserConfig Chooser;
		SeasonClock Seasons;
		// The roles by name (see TribeRole and DefaultRoles); a content file can change them or add more (LoadRoles).
		std::map<std::string, TribeRole> Roles;
		float FireHeat = 2.0f;        // heat the campfire burns every FireSeconds: one wood (fuel 2) or two branches (fuel 1); see ItemDef::Fuel
		// The campfire is an interactive (H3): the entity FireName built from the def FireDef (the "fire_pit" of the interactives), lit with the
		// kit's FireHeat and fed by a member who takes a piece of wood from the store and Stokes it, when its Fuel is at StokeBelow or less.
		std::string FireName = "Campfire";
		std::string FireDef = "fire_pit";
		float StokeBelow = 2.0f;
		TribeAgenda Agenda;           // the agenda of the day (DefaultAgenda); a role can change its part (TribeRole::Agenda)
		TribeEconomy Economy;         // what is food and how much of each thing the store should hold (DefaultEconomy)
		float FullLoad = 8.0f;        // things in a bag with no weight limit that make a member fully loaded (NavProfile::Load 1); a bag with a limit uses its weight
		WorkRules Work;               // H7: names, aptitudes, the job board and the review of the trades (DefaultWorkRules; the "work" section of a content file)
		ExplorationRules Explore;     // H12: regions, expeditions and migration (DefaultExplorationRules; the "exploration" section of a content file)
		SocietyRules Society;         // H9 + H10: life, births, genes, personality, relations and culture (DefaultSocietyRules; the "society" section)
		EconomyRules Econ;            // H18: production chains, spoilage, fields and stores (DefaultEconomyRules; the "economy" section of a content file)
		SocialRules Social;           // social life: mood, talk, rites, beliefs, diet, traps (DefaultSocialRules; the "social" section, docs/VIDA_SOCIAL.md)
		TrailRules Trails;            // T5c: trails worn by walking and paved paths (DefaultTrailRules; the "trails" section, assets/data/trails.json)
		// The settlement (H8, see Settlement.cpp and docs/ASENTAMIENTOS.md): only with buildings (Tribe::SetBuildings).
		float PlanSeconds = 10.0f;    // how often the clan looks at what it should build
		float SiteRadius = 7.0f;      // the first ring around the camp where buildings go
		int Builders = 2;             // members working one site at the same time
		int HaulAt = 6;               // most units of a material a member carries to a site in one trip
		float SettlementRadius = 70.0f;   // the buildings that count as the clan's: within this of the camp (a clan that migrates leaves the others behind; the
		                                  // houses and workshops spread out to VillageReach, at most this less 4 m)
		PlayerRules Player = DefaultPlayerRules();   // H15: standing, proposals, gifts... (the "player" section of a content file)
		FoundingRules Founding = DefaultFoundingRules();   // T310: the start kit and the player's candidates (the "founding" block of colony.json; GB/Game/Founding.h)
	};

	class Tribe;
	class PriorityLibrary;   // GB/AI/PriorityLibrary.h

	// H13: what the clans around a tribe add to the lives of its members (GB/Game/Clans.h sets it; a tribe alone has none). The options of its own
	// it adds to a member's decision (an envoy going to a meeting), carrying them out and their end (the tribe hands it the options and jobs of the
	// kinds it lists), and word of every gather (whose land the node was on). The hooks in the tribe are one line each.
	// A clan this one has met: where its camp is and how many trades the pair has made (the village's plan weighs both: VillageSiteFacts).
	struct KnownClan
	{
		glm::vec2 Camp{ 0.0f };
		int Trades = 0;
	};

	struct TribeOutside
	{
		std::vector<std::string> Kinds;   // the option kinds (and jobs) it handles ("envoy")
		std::function<void(Tribe&, TribeMember&, std::vector<UtilityOption>&)> Options;
		std::function<bool(Tribe&, TribeMember&, const UtilityOption&)> Execute;   // false: the orders could not be given
		std::function<void(Tribe&, TribeMember&, const std::string& job)> Finish;
		std::function<void(Tribe&, const TribeMember&, const std::string& node, int units)> Gathered;
		std::function<void(const Tribe&, std::vector<GroundRect>&)> Ground;   // T260: adds the ground the other clans' fields take (GroundFootprint.h)
		std::function<void(const Tribe&, std::vector<KnownClan>&)> Known;   // adds the clans it has met (their camps and the trades with each)
		// T333 (GB/Game/Transplant.h): "" when no other clan holds the node at that place for itself (moving it, or on its land), else why; and a
		// node this tribe planted elsewhere (the other clans forget where it was)
		std::function<std::string(const Tribe&, const std::string& node, const glm::vec2& at)> NodeHeld;
		std::function<void(const Tribe&, const std::string& node)> NodeMoved;
	};

	// A member as it leaves one clan for another (H13: a marriage, a move): the member itself (its body, mind, aptitudes), its person in the society
	// (age, sex, genes, personality; its bonds stay behind) and what it knows.
	struct MemberTransfer
	{
		TribeMember Member;
		Person Who;
		bool HasPerson = false;
		AgentKnowledge Knows;
		bool HasKnowledge = false;
	};

	// The roles of the game's data (the "roles" section, assets/data/rules/tribe.json; T347: read from the pack, no copy).
	std::map<std::string, TribeRole> DefaultRoles();
	// Reads the "roles" section of a content file: { "roles": { "<name>": { "weights": { "<key>": w }, "default": w, "tool": "<item>", "toolTag": "<tag>" } } }.
	// A role is added or replaced whole. Other sections are ignored, and a file without "roles" changes nothing. On a mistake it returns why and changes nothing.
	std::string LoadRoles(const std::string& json, std::map<std::string, TribeRole>& roles);
	std::string LoadRolesFile(const std::string& path, std::map<std::string, TribeRole>& roles);
	// The roles as the "roles" section reads them back (one JSON object: name -> role).
	std::string RolesToJson(const std::map<std::string, TribeRole>& roles);

	// The agenda and economy of the game's data (the "tribe" section, assets/data/rules/tribe.json; T347: read from the pack, no copy).
	TribeAgenda DefaultAgenda();
	TribeEconomy DefaultEconomy();
	// Reads the "tribe" section of a content file into an agenda and an economy (the content pack's "tribe" section, see GB/Game/GameContent.h):
	// { "tribe": { "agenda": { "duskHours": 3, "night": { "sleep": 1.6 }, "dusk": { ... }, "day": { ... } },
	//              "food": "Item.Food", "drink": "Item.Food.Water", "stock": { "default": 12, "berry": { "min": 6, "perMember": 3 }, "wood": 10 } } }.
	// An "agenda" replaces the whole agenda, and "food", "drink" or "stock" the whole economy; a file without the section changes nothing; on a mistake it
	// returns why and changes nothing.
	std::string LoadTribeRules(const std::string& json, TribeAgenda& agenda, TribeEconomy& economy);
	std::string LoadTribeRules(const std::string& json, TribeConfig& config);   // into config.Agenda and config.Economy
	std::string LoadTribeRulesFile(const std::string& path, TribeConfig& config);
	// The agenda and the economy as the "tribe" section reads them back (one JSON object).
	std::string TribeRulesToJson(const TribeConfig& config);

	class Tribe;
	// What a clan of these roles wants near its camp (SiteWeights::Want): for every node type, the mean of its roles' weights for it, and food half again
	// as much. The tribe must be bound (its node defs and roles). See SiteChoice.h.
	SiteWeights ClanSiteWeights(const Tribe& tribe, const std::vector<std::string>& roles);
	// H8's camp-site chooser for a migrating clan (Tribe::SetSiteChooser, H12): the places of the ground scored by ScoreSite (water, flat ground, biome,
	// shelter) with the resource nodes the CLAN KNOWS (its shared memory) weighed by its members' roles; only places at least a home radius away, near
	// something the clan knows, that a member can reach and that H12's own measure (Tribe::SiteScore) finds worth the move. The ground must outlive the
	// tribe's use of the chooser (the editor sets it again with every new world).
	// With `resources` (a new clan, H13: it knows nothing yet) the nodes it gives are scored instead of the clan's memory, the place is worth its own
	// score and only H8's measure decides.
	CampSiteChooser SettlementSiteChooser(const Tribe& tribe, ResourceGround ground, std::function<std::vector<SiteResource>()> resources = {});

	// ---- Nested in Tribe before K1 (Tribe::X is a `using`); TribeSettlementSite because GB/World/Settle.h has a SettlementSite.
	struct TribeFrameCost
	{
		int Thinks = 0;       // members that looked and decided in the last Update
		int Budget = 0;       // the turns it had
		int Due = 0;          // members whose turn had come (or whose orders ended) and did not get it: they wait for the next frame
		double Ms = 0.0;      // wall time of the last Update (measured; the simulation never reads it)
		double ThinkMs = 0.0; // ... of it, the turns at looking and deciding (the rest is the clocks of the clan: needs, board, economy, conflict, abstract walking)
		double EconomyMs = 0.0, SocietyMs = 0.0, ExploreMs = 0.0, ConflictMs = 0.0, AbstractMs = 0.0;   // ... and some of the clocks (needs and board in Society)
	};
	struct TribeHousehold
	{
		std::string Id;                       // the name of its first member by name order (the key of its couple)
		std::vector<std::string> Members;     // living, by name
		std::string Home;                     // its house (a building's name), "" = none yet
	};
	struct TribeSettlementSite { std::string Name, Building; glm::vec2 Pos{ 0.0f }; SiteState State; int Beds = 0; std::string Station, Store; float Yaw = 0.0f; };   // (Yaw: degrees, as Transform.Rotation.y)
	struct TribeProductivityCell { glm::vec2 Pos{ 0.0f }; float Value = 0.0f; };
	struct TribePlayerAct
	{
		bool Ok = false;
		std::string Text;   // what happened, or why not
	};
	struct TribeProposalForecast
	{
		int Yes = 0, Voters = 0;
		std::vector<std::string> Against;
		bool Accepted = false;
		float Standing = 0.0f;
		bool Leader = false;
	};
	struct TribeLeapResult { float Years = 0.0f; int Born = 0; int Died = 0; std::vector<std::string> Learnt; };
	struct TribeSight { std::string Name, Kind; glm::vec2 Pos{ 0.0f }; int Amount = -1; };
	struct TribeNearest { std::string Name; float Distance = 1e30f; bool Any = false; };
	struct TribePlaced { std::string Name; const BuildingDef* Def = nullptr; glm::vec2 Pos{ 0.0f }; SiteState State; float Yaw = 0.0f; };   // (Yaw: degrees, as Transform.Rotation.y: its front is SiteFrontTurned)
	struct TribePlacedList
	{
		std::shared_ptr<const std::vector<TribePlaced>> List;
		std::vector<TribePlaced>::const_iterator begin() const { return List->begin(); }
		std::vector<TribePlaced>::const_iterator end() const { return List->end(); }
	};
	struct TribeAnimal { std::string Name, Tag; glm::vec2 Pos{ 0.0f }; bool Predator = false; };
}
