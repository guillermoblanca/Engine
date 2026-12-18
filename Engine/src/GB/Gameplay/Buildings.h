#pragma once
#include "GB/Scene/Entity.h"
#include "GB/Scene/CharacterTypes.h"
#include "GB/Gameplay/GameplayWorld.h"
#include <glm/glm.hpp>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	// Buildings by data and by phases (H8, E9): a shelter, a store, a workbench, a drying rack. A building is a construction site first: an entity with an
	// ability system, like a resource node or an interactive, whose state is tags and attributes (so it is saved and loaded with the rest of the gameplay):
	//   tags        "Building", "Building.Kind.<id>", "Building.Site" while it is being built and "Building.Done" once it stands, and "Building.Ready"
	//               while the materials of the current phase are all there (only then can it be worked)
	//   attributes  "Phase" (0 .. phases; = phases when done), "Work" (seconds of work put into the current phase) and "Delivered.<item>" (units of
	//               the current phase's materials already brought to the site); optionally "WorkRate" (each Build's work is multiplied by it: the
	//               clan's builders' yard, GB/Game/Ensembles.h; none = 1) and "Built.<item>" (every unit brought to it, all phases: what it
	//               is built of, for its look and its stone's provisions, GB/Game/Masonry.h)
	// Building goes phase by phase (foundation, frame, roof...): the materials of the phase are carried to the site (DeliverToSite), then someone works
	// it with the ability Build (the event "Event.Building.Work" on the site; the BuildingSystem adds the work), and when the phase has had its work
	// the next one starts. Each phase is a visible part that grows while it is built (made of the engine's primitives, like the nodes).
	//
	// What a building provides once done is data too: beds (shelter: rest and warmth for who sleeps inside), storage (more of each item in the clan's
	// store) and a station (recipes with that station can be made there). An optional tech names what has to be known first (H11): this code only
	// carries it.

	struct BuildingPhase
	{
		std::string Name;                       // "foundation", "frame", "roof"
		float Work = 10.0f;                     // seconds of Build work it takes once its materials are there
		std::map<std::string, int> Needs;       // item -> units carried to the site before it can be worked
		// item -> what can be brought instead, one for one ("substitutes": { "reed": [ "branch" ] }: a roof of branches when there are no reeds).
		// A substitute is not one of the phase's own needs (it would count twice)
		std::map<std::string, std::vector<std::string>> Substitutes;
		std::string Part = "posts";             // how it looks: "slab", "posts", "walls", "roof", "table", "rack"
		bool operator==(const BuildingPhase&) const = default;
	};

	// Prototype of TALLERES.md section 10 (modules and yards): a module is a small building that stands in a slot of the yard of another (its host).
	// `Slots` are the kinds of slot it fits ("corner", "gate", "front", "wall", "lean_to"); none = not a module. `Standalone`: the planner may still
	// raise it on its own, as before (false: only in a slot, by `game module`). `Category` is only for the look ("kitchen", "craft", "store", "mill").
	struct BuildingModule
	{
		std::vector<std::string> Slots;
		bool Standalone = true;
		std::string Category;
		std::vector<std::string> Hosts;         // the host ids it may stand at (empty = any building with a yard)
		bool Any() const { return !Slots.empty(); }
		bool operator==(const BuildingModule&) const = default;
	};

	// The yard a house may have round it (TALLERES.md section 10.3): margins from its eave to the fence on the sides, at the back and at the front (its
	// door, +z of the building), the radius of the fence's corners, the width of the gate, the step between the wall slots and how many modules it
	// takes. MaxModules 0 = no yard.
	struct BuildingYard
	{
		float Margin = 2.5f, MarginBack = 1.5f, MarginFront = 3.1f, Eave = 0.45f, CornerR = 1.5f, GateW = 1.4f, SlotStep = 2.4f;
		int MaxModules = 0;
		bool Any() const { return MaxModules > 0; }
		bool operator==(const BuildingYard&) const = default;
	};

	// TL2 (documentation/01_diseno/TALLERES.md §2.1, §2.3, §2.6): the building is a workshop with workers of its own, an input and an output by
	// it, a work area and bonuses. Generic: no code names a building ("workshop" in the data). Workers 0 = not a workshop.
	struct WorkshopBonus
	{
		// when it holds (all that are given must hold): a finished building of the clan within `Within` metres, a node of a kind within
		// `Within`, a technology the clan knows, a tool the worker carries; `Recipes` limits it to the batches of those recipes (TL5 applies it)
		std::string Near, NearNode, Tech, Tool;
		float Within = 0.0f;
		std::vector<std::string> Recipes;
		// what it adds: to the pace (0.2 = +20 %) and to the output of a batch (0.25 = one more unit every four batches)
		float Speed = 0.0f, Output = 0.0f;
		bool operator==(const WorkshopBonus&) const = default;
	};
	struct BuildingWorkshop
	{
		int Workers = 0;                        // places for assigned workers
		int Input = 0, Output = 0;              // units (all items together) its input and its output hold
		float Area = 0.0f;                      // metres round it its worker gathers what the order lacks (TL6; 0 = it does not gather)
		float Speed = 1.0f;                     // multiplies the pace of its batches
		std::vector<std::string> Recipes;       // recipes with no station that can be made here too (besides those of its station)
		std::vector<WorkshopBonus> Bonus;       // TL5
		bool Any() const { return Workers > 0; }
		bool operator==(const BuildingWorkshop&) const = default;
	};

	// Where a building wants to stand in its village (GB/Game/VillageLayout.h: the grammars of the village, assets/data/layouts.json). All
	// optional: with none, the band of its zone in the clan's grammar and the grammar's way of facing. A preference, never a veto ("layout").
	struct BuildingLayout
	{
		glm::vec2 Band{ 0.0f };   // metres from the village's centre it likes to stand at (x min, y max); 0 0: its zone's in the grammar
		std::string Face;         // "plaza": its door towards the centre, "none": never turned; "": the grammar's default
		bool Plaza = false;       // it may stand in the plaza kept free round the centre (the hearth, the lore stone, the totem)
		// Phase 3 (a trade's footprint): what smells, burns or is loud keeps Repel metres from the houses and the houses from it (soft: within
		// the village); Seek names the buildings ("storage") or zones ("zone:store") it likes to stand by: its supply or its customer.
		float Repel = 0.0f;
		std::vector<std::string> Seek;
		bool Lot = false;         // it takes one of the lots the grammar keeps by the plaza for the large civic buildings (VillageGrammar::CivicLots)
		bool Any() const { return Band.y > 0.0f || !Face.empty() || Plaza || Repel > 0.0f || !Seek.empty() || Lot; }
		bool operator==(const BuildingLayout&) const = default;
	};

	struct BuildingDef
	{
		std::string Id;                         // "shelter"
		std::string Name;                       // "Shelter": the sites are called "<Name> <n>"
		glm::vec2 Footprint{ 3.0f, 3.0f };      // metres on the ground (x, z)
		std::vector<BuildingPhase> Phases;
		// What it provides once done.
		int Shelter = 0;                        // beds: members that sleep inside
		// H3: whose beds they are (GB/Game/Housing.h): "" or "family" (a household's home), "common" (anyone's), "barracks" (the unattached adults')
		std::string Housing;
		float Rest = 0.0f;                      // extra rest per second for who sleeps inside (on top of NeedsConfig::SleepGain)
		float Warmth = 0.0f;                    // warmth per second for who sleeps inside (a roof against the night's cold)
		std::string Store;                      // a kind of store of the economy rules (H18, EconomyRules::Logistics: "stockpile"): once done it is a secondary store
		std::string Station;                    // recipes with this station can be made at it ("workbench", "drying_rack", "kiln")
		std::string Tech;                       // optional: what must be known first (H11); "" = nothing
		// N2 (docs/PLAN_SIMULACION_NATURAL.md): where it wants to stand. `Near`: beside a node of this kind ("clay_bank") or "field"; `Zone`: with
		// the other buildings of its zone ("craft", "food", "farm"), the first of a zone standing where its anchor or the rings put it.
		std::string Near;
		std::string Rank;                       // V7: the rank its clan must have reached (DiplomacyRules::Ranks: a town hall for a town); "" = any
		std::string Zone;
		// Generic provisions (docs/PROGRESION.md): numbers any building may carry, read by the systems that care, never per-building code.
		int StoreCap = 0;                       // more units of each item the clan's main store takes (H18: Tribe::StoreCap)
		int FoodCap = 0;                        // W5: more units of each food (Tribe::IsFood) on top of StoreCap; water, fibre and the rest do not get it
		// The work place of these items (a trade by its resource: the fishing post of the fish, the woodcutter's hut of the wood): its StoreCap is
		// room for them only (not for every item, as a storage's), so what is gathered nearby is left there and the walk to the camp is saved
		// (ClanStores::Destination, the nearest with room). The planner wants one once the clan has brought WorksAt units of them to its stores
		// in all (EconomyState::Brought); where it stands is its layout.seek (node:<kind>, item:<item>, forest, water). A household that brings
		// in mostly one of them builds its house near it.
		std::vector<std::string> Works;
		int WorksAt = 0;
		float Keep = 1.0f;                      // multiplies how fast the main store's food goes off (the lowest of the standing buildings counts)
		float Defense = 0.0f;                   // a raider weighs it against its motive; defenders at the camp fight harder (H14)
		float Healing = 0.0f;                   // wounds heal (1 + this) times as fast within its reach (H14)
		float Culture = 0.0f;                   // company per second to anyone within its reach: a meeting place (H10)
		float Aura = 0.0f;                      // metres beyond its footprint its warmth (when it has no beds), company and healing reach
		// V4 (docs/VISION_MUNDO_VIVO.md): a clan that trades: its envoys meet other clans (1 + the sum of this) times as often, and bring that much more
		float Trade = 0.0f;
		// V4: what the clan's culture must hold for it to build it (GB/Game/Values.h): value -> threshold; a positive one asks at least that much,
		// a negative one at most that much ({ "peace": -10 }: a warlike clan). So clans of different cultures raise different buildings.
		std::map<std::string, int> Values;
		// V5: what doing a need's verb there gives (GB/Game/DataNeeds.h): provision -> how much ({ "faith": 1.5 }: praying there counts 1.5 times)
		std::map<std::string, float> Provides;
		std::vector<std::string> Supersedes;    // buildings the clan stops planning for beds once it can plan this one (the hut over the shelter)
		bool Settles = false;                   // O5 (ARRANQUE_NOMADA §D3.8): a clan with one standing is settled (its work reach, GB/Game/WorkReach.h; "settles")
		bool Well = false;                      // once done the host puts a well there (Tribe::SetWellDigger): a big village digs more ("well")
		// D116: the clan's campfire. Once done the clan's fire burns on it and the camp gathers round it (GB/Game/ClanCampfire.h); a clan with no
		// fire wants one first, and one only; a camp that moves leaves it behind ("fire")
		bool Fire = false;
		bool Dining = false;                    // T372 (HOGARES_Y_SABER B2): a household whose house (or a standing module of its yard) has it keeps its own pantry and eats at home (GB/Game/HomeMeals.h; "dining")
		bool AllowWater = false;                // T245: it may stand with water under its footprint (a jetty, a fish weir); every other one never does ("allowWater")
		glm::vec3 Color{ 0.45f, 0.32f, 0.18f }; // the colour of its parts
		BuildingModule Module;                  // TALLERES section 10: it may stand in a slot of a house's yard ("module")
		BuildingYard Yard;                      // TALLERES section 10: a house with a yard for modules ("yard")
		BuildingLayout Layout;                  // where it stands in its village ("layout"; GB/Game/VillageLayout.h)
		BuildingWorkshop Workshop;              // TL2: a workshop with its workers, input and output ("workshop"; GB/Game/Workshops.h)
		bool operator==(const BuildingDef&) const = default;

		// All the materials of every phase, item -> units.
		std::map<std::string, int> TotalNeeds() const;
		float TotalWork() const;
		float Radius() const { return 0.5f * glm::length(Footprint); }
		float Reach() const { return Radius() + Aura; }   // how far from its centre its effects on people go
	};

	// The built-in era-1 buildings (the "buildings" section of the game's data, assets/data/buildings.json): shelter, storage, workbench and drying rack, known
	// to all; hut, longhouse, cache pit, granary, hearth, smoking rack, hide frame, healer's hut, totem, palisade and watchtower behind the technologies
	// of era 1; kiln, forge and jar store of era 2 (docs/PROGRESION.md).
	std::map<std::string, BuildingDef> DefaultBuildings();
	// Reads the "buildings" section of a content file:
	//   { "buildings": { "<id>": { "name": ..., "footprint": [x, z], "phases": [ { "name": ..., "work": s, "needs": { "<item>": n }, "part": ... } ],
	//                              "shelter": n, "rest": r, "warmth": w, "store": ..., "station": ..., "tech": ..., "color": [r, g, b],
	//                              "storeCap": n, "keep": k, "defense": d, "healing": h, "culture": c, "aura": m, "supersedes": [ "<id>" ], "well": true, "fire": true, "dining": true, "settles": true,
	//                              "workshop": { "workers": n, "input": n, "output": n, "area": m, "speed": x, "recipes": [ "<id>" ],
	//                                            "bonus": [ { "near" | "nearNode" | "tech" | "tool", "within": m, "recipes": [], "speed": x, "output": x } ] } } } }
	// A building is added or replaced whole. A file without the section changes nothing; on a mistake it returns why and changes nothing.
	std::string LoadBuildings(const std::string& json, std::map<std::string, BuildingDef>& defs);
	std::string LoadBuildingsFile(const std::string& path, std::map<std::string, BuildingDef>& defs);
	// The buildings as the section reads them back (one JSON object: id -> building).
	std::string BuildingsToJson(const std::map<std::string, BuildingDef>& defs);
	// TL2: what the "workshop" of the buildings names that is not loaded (checked at the end of a pack, when every section is in): a recipe of
	// `recipes` or of a bonus, a building `near`, a node `nearNode`, a technology `tech`. One line per problem; none = fine.
	std::vector<std::string> CheckWorkshops(const std::map<std::string, BuildingDef>& defs, const std::function<bool(const std::string&)>& isRecipe,
		const std::function<bool(const std::string&)>& isNode, const std::function<bool(const std::string&)>& isTech);

	// The ability Build: works a site whose phase has its materials ("Building.Site" and "Building.Ready"), sending "Event.Building.Work".
	void RegisterBuildingContent(GameplayLibrary& library);

	// What a site is now, read from its tags and attributes.
	struct SiteState
	{
		std::string Building;                   // the def id ("" = not a building)
		int Phase = 0, Phases = 0;
		std::string PhaseName;
		float Work = 0.0f, WorkNeeded = 0.0f;   // of the current phase
		std::map<std::string, int> Missing;     // materials of the current phase still to be brought (what a substitute brought counts)
		std::map<std::string, std::vector<std::string>> Substitutes;   // of the missing ones: what can be brought instead
		bool Ready = false;                     // the current phase has all its materials
		bool Done = false;
		float Progress = 0.0f;                  // 0..1 over the whole building (by work)
	};

	// The building an ability system is a site or a building of (by its "Building.Kind.<id>" tag); null when none.
	const BuildingDef* BuildingOf(const AbilitySystemComponent& a, const std::map<std::string, BuildingDef>& defs);
	SiteState ReadSite(const AbilitySystemComponent& a, const BuildingDef& def);
	// Hands `count` units of an item to a site; it takes what its current phase still lacks. Returns how many it took.
	int DeliverToSite(AbilitySystemComponent& a, const BuildingDef& def, const std::string& item, int count);
	// The part of a building a phase raises, by its Part: "walls", "roof" or "" (any other). DeliverToSite keeps what each took
	// ("Built.walls.<item>", "Built.roof.<item>"): the walls and roof are drawn of it (visuals.json "styles").
	std::string BuiltPart(const BuildingPhase& phase);
	// Puts `seconds` of work into the current phase (only while it is Ready). Returns true when that finished the phase (or the building).
	bool WorkOnSite(AbilitySystemComponent& a, const BuildingDef& def, float seconds);

	// A construction site in the scene: the root entity `name` at `pos` (on the ground, x and z the centre of the footprint) turned `yaw` degrees, with
	// its interaction point "work" in front, its gameplay component (phase 0, nothing delivered) and one part per phase, hidden until its phase starts.
	// The caller makes its ability system (GameplayWorld::Create + FromComponent, or a scene load). Returns the entity.
	EntityId BuildSite(EntityWorld& world, const BuildingDef& def, const std::string& name, const glm::vec3& pos, float yaw = 0.0f);
	// T235: the height to set a footprint of `radius` metres (half its diagonal: any yaw) at `at` on a slope: the lowest ground under it (the centre and
	// sixteen points on two rings), so no corner hangs in the air; the uphill side sinks into the ground instead. The one rule for buildings and wells.
	float GroundUnder(const std::function<float(float, float)>& ground, const glm::vec2& at, float radius);
	// Shows a site as its state says: the parts of the phases done at full size, the current one growing with its progress, the later ones hidden.
	// Only writes what changed.
	void SyncSiteVisuals(EntityWorld& world, const std::string& name, const BuildingDef& def, const SiteState& state);
	// T367g (TALLERES 10.4): a standing building turned into another in its place (a hut grown into a longhouse): its kind tag, its phases' parts
	// and its phase (done) become the new one's; its name, place, turn and everything keyed by its name stay. The entity's copy of the system too.
	void ConvertBuilding(EntityWorld& world, AbilitySystemComponent& system, const std::string& name, const BuildingDef& from, const BuildingDef& to);
	// T6: the buildings as walls for the navigation and the bodies (as DoorObstacles is for the doors), appended to `out`, in name order. A house (beds,
	// or a "walls" phase) is three walls with its front open (FootprintShape::Open: who sleeps inside walks in by the front, where its "work" point is),
	// standing from the day its walls phase starts, or once done when it has none; anything else is solid once done (FootprintShape::Solid). A well
	// (Well: the well interactive stands in the middle) and a building over water (AllowWater) are never walls. The entity's transform places them.
	// What a host calls whenever it gathers its static obstacles: the editor's PlayerMode::MakeHost, GBSim's SimRun.
	void BuildingObstacles(const EntityWorld& world, const GameplayWorld& gameplay, const std::map<std::string, BuildingDef>& defs, std::vector<CircleObstacle>& out);

	// The buildings of a scene at run time: listens to Build on every site (also those a load or the tribe made after Bind), moves the work forward and
	// keeps the parts in step with the progress.
	class BuildingSystem
	{
	public:
		std::map<std::string, BuildingDef> Defs = DefaultBuildings();
		float WorkPerUse = 2.0f;   // seconds of work one Build gives (the length of the ability)

		void Bind(GameplayWorld& gameplay);
		// Picks up new sites and updates the visuals. `entities` may be null (headless logic).
		void Update(float dt, EntityWorld* entities);
		// The sites and buildings of the scene, by name (sorted).
		std::vector<std::string> Sites() const;
		// A summary for people: each site with its phase and what it lacks, and each finished building.
		std::string Report() const;

	private:
		void Listen(const std::string& name, AbilitySystemComponent* a);
		GameplayWorld* m_Gameplay = nullptr;
		TaggedSystems m_Sites{ { "Building" } };
		std::map<std::string, std::pair<AbilitySystemComponent*, int>> m_Bound;   // the system each site's listener is on, and the listener
		std::map<std::string, float> m_Shown;   // the progress last shown of each site (visuals are only written when it changes)
	};
}
