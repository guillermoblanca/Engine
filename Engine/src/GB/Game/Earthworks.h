#pragma once
// Earthworks: the ground the player reshapes and the people work. The player marks an area on the ground (a perimeter of points, as a farm zone)
// and what is to be done there; the clan's people go and do it with their hands and tools, a few square metres at a time, so the ground changes
// as they work and not at once.
//
//   level   the ground inside goes to a height the player chooses (a terrace to build on, a bank raised out of the shallows, a cut in a slope).
//           Its edge blends into the ground round it over `edge` metres (0: a step at the perimeter). Whatever stands inside (a tree, a rock, a
//           bush, a resource node or a tree or rock of the scenery) is cleared first as a farm zone clears it (marked for gathering: the wood, the
//           stone and the berries go to the store; spent, it goes for good). Digging needs a digging tool (kToolTag: the digging stick, the hoe)
//           in the bag or the store and the technology that tills (TechVerbs farm:till). The ground stays bare unless `grass` is set.
//   clear   no height changes: whatever stands inside is cleared as above, and the grass is cut (bare ground for a yard, a threshing floor).
//   forest  trees are planted inside, `spacing` metres apart, away from what stands there already (T419, ARRANQUE_NOMADA §D3.6): a sapling
//           of the store (kSaplingItem) is planted as a young tree (kSapling, a node that gives branches), a tree seed (kSeed, what a felled
//           tree gives) as a seedling (kSeedling); both grow (nodes.json growsInto, ResourceSystem::Plant and Turn: a seedling into a young
//           tree, a young tree into the tree of its kind). Needs the technology that plants trees (arboriculture: TechVerbs kForestVerb); with
//           neither seed nor sapling the work waits (Waits says why).
//
// The ground. The tribe reads heights through its ground function (Tribe::SetGround) and changes them through a GroundHost (Tribe::SetGroundHost):
// Shape rewrites the samples of the host's heightmap in a box with a function of their place and height, and the host keeps its mesh, its
// navigation and its grass in step with it. Without a host (a test with no terrain, a scene without a world) nothing can be levelled: the order is
// refused. The heights themselves are the host's to save (the editor's "terrain-edits" section); what is saved here is the works: their area, the
// ground as it was when they were marked, what is done.
//
// The work. Every few seconds (Post) each open work is looked at: what stands in it is marked to clear, and its patches (squares of kPatch metres)
// that still differ from the target by more than kTolerance (or still have grass, or saplings to plant) are the work left. A member with nothing
// more urgent gets an "earthwork" option for the nearest work: it walks to up to kSpotsPerTrip patches of it and works kWorkSeconds at each; when
// it is back (Finish) each patch it reached moves toward the target by at most kRate metres (kHandRate without a tool), in a disc of kReach metres
// round the spot. At most kMostWorkers people are on one work at a time. A work is done when nothing is left; it is kept (its perimeter and
// what it moved) until the player removes it. Removing it leaves the ground as it is.
//
// A slot of the colony (ColonyState::Works, ctx.Colony.Works; Tribe::Works()), on the tribe's context (GB/Game/TribeContext.h; UNI-2: no
// friend of the tribe any more): it keeps no reference to it. The ground host is the colony's too (ctx.Colony.Ground). Its hooks are called in one
// line: ClanLogistics::PostEconomyJobs (Post, after the farm zones' as in B), the tribe's Decide (Options), Execute and Finish. The player's
// calls (Mark, Check, SetHeight, Remove, List, Report, Progress) take the context, or the tribe (they build its context). Marked outside the
// clan's work reach (GB/Game/WorkReach.h): refused, "outside_reach". Saved under "earthworks" when there is a work. CPU only, deterministic
// (works in name order, patches in index order).
#include "GB/AI/Utility.h"
#include <functional>
#include <glm/glm.hpp>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace GB
{
	class Tribe;
	struct TribeContext;
	struct TribeMember;

	// What a tribe needs of the host's terrain to change it (see above).
	struct GroundHost
	{
		// Every sample of the heightmap whose middle is in the box [lo, hi] (x, z) gets shape(x, z, height) as its height; the host redraws that part
		// and tells its navigation and grass. Returns the cubic metres moved (the sum of |change| x the sample's area).
		std::function<float(const glm::vec2& lo, const glm::vec2& hi, const std::function<float(float, float, float)>& shape)> Shape;
		// The level of the water standing at a point (lake, river or sea), or below -1e8 where there is none. Optional: none = no water anywhere.
		std::function<float(float, float)> Water;
		// D114: the biome of the ground at a point ("Meadow", "Forest", "Shore"... as the world names them). Optional: none = "" (what reads it
		// takes its default: SeedForage's "default" table).
		std::function<std::string(float, float)> Biome;
		explicit operator bool() const { return static_cast<bool>(Shape); }
	};

	class Earthworks
	{
	public:
		enum class Kind { Level, Clear, Forest };

		static constexpr const char* kPrefix = "works ";
		static constexpr float kCell = 1.0f;            // m between the samples of a work's ground (target, check)
		static constexpr float kPatch = 3.0f;           // m a side of a patch: the place one visit works
		static constexpr float kMostArea = 2500.0f;     // m2: the largest work (50 x 50 m)
		static constexpr float kTolerance = 0.12f;      // m: a sample this close to its target is done
		static constexpr float kRate = 0.3f;            // m a visit moves the ground at its spot, with a digging tool
		static constexpr float kHandRate = 0.12f;       // ... by hand (a clear work cuts the grass by hand)
		static constexpr float kReach = 3.0f;           // m: the radius of the disc a visit works (full to 75 % of it, past a patch's corners, then fading)
		static constexpr float kWorkSeconds = 5.0f;     // a visit's work
		static constexpr float kPlantSeconds = 6.0f;    // planting a sapling
		static constexpr float kCutSeconds = 3.0f;      // cutting the grass of a patch
		static constexpr int kSpotsPerTrip = 3;
		static constexpr int kMostWorkers = 4;          // people on one work at a time
		static constexpr float kScore = 0.9f;           // the option: the player's work, below the needs and a building's work
		static constexpr float kPostSeconds = 2.0f;     // how often the works are looked at
		static constexpr float kWaterMargin = 0.3f;     // m: a level's height above the water it stands in
		static constexpr float kMostEdge = 12.0f;       // m
		static constexpr float kMinSpacing = 2.5f, kMaxSpacing = 15.0f;
		static constexpr const char* kToolTag = "Item.Tool.Hoe";
		static constexpr const char* kSapling = "young_tree";     // the node a sapling is planted as
		static constexpr const char* kSeedling = "seedling";      // T419: the node a tree seed is planted as
		static constexpr const char* kSaplingItem = "sapling";    // T419: the items planted
		static constexpr const char* kSeed = "tree_seed";
		static constexpr const char* kForestVerb = "transplant_tree";   // T419: the verb of arboriculture (techs/tree.json)

		struct Zone
		{
			Kind What = Kind::Level;
			std::vector<glm::vec2> Outline;   // the perimeter (x, z), 3 points or more
			float Height = 0.0f;              // level: the height of its ground (m)
			float Edge = 2.0f;                // level: metres over which its edge blends into the ground round it
			bool Grass = false;               // the grass grows back when it is done (level; a clear work never)
			float Spacing = 5.0f;             // forest: metres between saplings
			// the samples of its ground, kCell apart from Origin: the height when it was marked and how much of the target counts (0 outside the
			// perimeter, rising over Edge to 1 inside)
			glm::vec2 Origin{ 0.0f };
			int Columns = 0, Rows = 0;
			std::vector<float> Base, Weight;
			std::set<int> Worked;             // patches worked at least once (their grass is gone)
			std::vector<glm::vec2> Spots;     // forest: where the saplings go
			std::set<int> Planted;            // forest: the spots done (a sapling planted, or something else stands there now)
			float Moved = 0.0f;               // m3 of ground moved so far
			bool Done = false;
			double Since = 0.0;               // tribe seconds when it was marked
			bool operator==(const Zone&) const = default;
		};
		struct Reply
		{
			bool Ok = false;
			std::string Text;   // English (the commands' answers and the tests read it)
		};
		// What a perimeter gives (Check): its area, the ground under it, and for a level at `height` the ground to dig and to fill.
		struct Survey
		{
			float Area = 0.0f;
			float Low = 0.0f, High = 0.0f, Mean = 0.0f;   // the ground inside, m
			float Cut = 0.0f, Fill = 0.0f;               // m3 (level)
			int Clear = 0;                               // what stands inside, to clear first
			int Saplings = 0;                            // forest: the saplings it takes
		};

		static const char* KindName(Kind k) { return k == Kind::Level ? "level" : k == Kind::Clear ? "clear" : "forest"; }
		static bool ParseKind(const std::string& name, Kind& out);

		// ---- the player's works
		// Marks a work. Refused: fewer than 3 points, more than kMostArea m2, a point outside the clan's work reach (WorkReach::kOutside), ground a
		// building, a site or a field takes, another open work under it, a level below the water it stands in (+ kWaterMargin) or with no ground
		// host, the technology or the tool missing (the tool: only warned, the work waits for one), a forest where no sapling fits. Ok: "works 3
		// marked: ...".
		Reply Mark(TribeContext& ctx, Kind kind, const std::vector<glm::vec2>& outline, float height, float edge, bool grass, float spacing);
		Reply Mark(Tribe& tribe, Kind kind, const std::vector<glm::vec2>& outline, float height, float edge, bool grass, float spacing);
		// The refusals of Mark without marking, and the survey (the UI's preview while the perimeter is drawn). Changes nothing.
		static Reply Check(const TribeContext& ctx, Kind kind, const std::vector<glm::vec2>& outline, float height, float edge, float spacing, Survey* survey = nullptr);
		static Reply Check(const Tribe& tribe, Kind kind, const std::vector<glm::vec2>& outline, float height, float edge, float spacing, Survey* survey = nullptr);
		// A level's height (a work not done; what was moved stays moved).
		Reply SetHeight(TribeContext& ctx, const std::string& work, float height);
		Reply SetHeight(Tribe& tribe, const std::string& work, float height);
		// The work goes (the ground stays as it is; the marks to clear it asked for are lifted).
		Reply Remove(TribeContext& ctx, const std::string& work);
		Reply Remove(Tribe& tribe, const std::string& work);
		// Every work in a line each; a work's report ("works 2: level to 3.5 m, 420 m2, 60 % done, 35 m3 moved").
		std::string List(const TribeContext& ctx) const;
		std::string List(const Tribe& tribe) const;
		std::string Report(const TribeContext& ctx, const std::string& name) const;
		std::string Report(const Tribe& tribe, const std::string& name) const;
		// The name a work id gives: "3" or "works 3" ("" = none).
		std::string Find(const std::string& work) const;
		const Zone* Of(const std::string& name) const;
		const std::map<std::string, Zone>& All() const { return m_Zones; }
		// 0..1: how much of a work is done (level: of the ground to move; clear: of the patches; forest: of the saplings).
		float Progress(const TribeContext& ctx, const std::string& name) const;
		float Progress(const Tribe& tribe, const std::string& name) const;
		// The height a level wants at a point (its ground as it was where it does not count).
		static float Target(const Zone& z, float x, float z2);
		// The middles of a work's patches (as Post lays them) and which still have work.
		static std::vector<glm::vec2> PatchCentres(const Zone& z);
		const std::set<int>* Open(const std::string& name) const;
		// T419: what a forest work plants next: a sapling or a tree seed, from `m`'s bag (null: nobody's) or the store; "" = neither.
		static std::string Planting(const TribeContext& ctx, const TribeMember* m);
		// T419: why a work that has work left waits (a forest: the clan cannot plant trees yet, or has neither seed nor sapling); "" = it does not.
		// English (`game works` and the tab of the works read it).
		std::string Waits(const TribeContext& ctx, const std::string& name) const;

		// ---- the tribe's hooks
		void Post(TribeContext& ctx);
		void Options(TribeContext& ctx, TribeMember& m, std::vector<UtilityOption>& opts) const;
		bool Execute(TribeContext& ctx, TribeMember& m, const UtilityOption& o);
		bool Finish(TribeContext& ctx, TribeMember& m, const std::string& job);   // false: not "earthwork"

		bool Empty() const { return m_Zones.empty(); }
		void Clear() { m_Zones.clear(); m_Open.clear(); m_Blocked.clear(); m_Next = 1; m_PlantedCount = 0; m_LastPost = -1e9; }
		std::string ToJson() const;
		bool FromJson(const std::string& json);   // false (and nothing changed) on a mistake

	private:
		static void Logged(TribeContext& ctx, const std::string& text);
		static bool Inside(const std::vector<glm::vec2>& poly, glm::vec2 p);
		static float EdgeDistance(const std::vector<glm::vec2>& poly, glm::vec2 p);
		// The nodes (and the trees and rocks of the scenery) standing inside a perimeter: by name, with where they stand.
		static std::vector<std::pair<std::string, glm::vec2>> Standing(const TribeContext& ctx, const std::vector<glm::vec2>& outline, bool scenery);
		// The patches of a work that still have work, and the reason a patch waits (something to clear on it).
		void Refresh(TribeContext& ctx, const std::string& name, Zone& z);
		bool HasTool(const TribeContext& ctx, const TribeMember& m) const;
		int Workers(const TribeContext& ctx, const std::string& name) const;
		std::vector<int> Claimed(const TribeContext& ctx, const std::string& name, const TribeMember* except) const;

		std::map<std::string, Zone> m_Zones;
		int m_Next = 1;                // the number of the next work
		int m_PlantedCount = 0;        // saplings planted by works, ever (their nodes' numbers)
		double m_LastPost = -1e9;      // not saved: Post's clock (tribe seconds)
		// not saved: worked out again at the next Post
		std::map<std::string, std::set<int>> m_Open;      // work -> patches with work left (forest: spot indices)
		std::map<std::string, std::set<int>> m_Blocked;   // work -> patches that wait for something to be cleared
	};
}
