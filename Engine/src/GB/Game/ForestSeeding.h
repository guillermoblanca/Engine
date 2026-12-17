#pragma once
// T425 (ARRANQUE_NOMADA §D3.6): the forest sows itself. A grown tree whose node data has "selfSeed" drops, now and then, a seed (its SeedNode:
// a seedling) somewhere round it, and the seedling grows as any planted one (nodes.json growsInto: a young tree, then a tree of the parent's
// species). The seed only roots where the ground is free: no resource node, tree or rock of the world within the spacing, no building, site or
// field (GroundFootprint.h: WorldGround), no path of any clan (Trails.h), not by a camp, not in the water, on a biome and a slope the seed's grown
// node may stand on (its spawn: young_tree's "Forest"/"Meadow" and 30 degrees). The chance is per day of growth (DefaultDaySeconds at the season's
// GrowthRate: nothing in winter), so the rhythm is data and the seasons' as the growth's.
//
// Only the trees that are nodes sow (the forests of the nature patches round the camps, the wild trees, what was planted or sown, a tree of the
// world made a node when it was wanted); the world's own trees ("Tree N") are only in the way: they are four times as many and would sow the
// whole map, and the clearings the clans make are among the nodes.
//
// The trees are visited round the clock, a few each call: every tree once a day of the game clock (its slot in the day is its place in the list),
// with a roll that is a hash of its name and the day: no state to save (a loaded game goes on with the same rolls) and no walk over every tree in
// a frame. The ground's questions use a grid of the nodes, made again only when the scene's nodes change, and the world's own lists.
// Same seed, same orders: same forest. Pure CPU (no GPU type): GBSim and the editor run the same code, right after ResourceSystem::Turn.
#include "GB/Game/GroundFootprint.h"
#include "GB/Gameplay/Items.h"
#include <glm/glm.hpp>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace GB
{
	class EntityWorld;
	class GameplayWorld;
	class ClanWorld;
	class Tribe;
	struct GeneratedWorld;

	class ForestSeeding
	{
	public:
		// What the seeding reads of the game: given by the host on every call (the editor and GBSim fill it the same way).
		struct Host
		{
			const std::map<std::string, ResourceNodeDef>* Nodes = nullptr;      // the node data (required)
			const GeneratedWorld* World = nullptr;                              // the ground: height, biome, slope, water (null: nothing is sown)
			const std::map<std::string, BuildingDef>* Buildings = nullptr;      // for the footprints of the buildings and sites (null: none)
			// Whether a tree or rock of the world's scenery ("Tree 12", "Rock 3": GeneratedWorld::Trees[11], Rocks[2]) still stands (unset: all
			// do). The editor asks its scene, GBSim its list of what was cleared; the places come from the world's lists (a grid made here once).
			std::function<bool(const std::string& name)> Stands;
			const ClanWorld* Clans = nullptr;                                   // every clan: fields, buildings, paths, camps
			const Tribe* Alone = nullptr;                                       // the tribe of a run without a clan world (or the player's)
		};

		// The prefix of the nodes sown ("sown seedling 3"; they keep it as they grow: "sown young tree 3", "sown oak tree 3").
		static constexpr const char* kPrefix = "sown ";
		// No seed roots this close to a clan's camp (its fire and shelters).
		static constexpr float kCampClear = 6.0f;

		// The trees whose slot in the day passed since the last call (`clock` the game's seconds, `rate` the season's growth: SeasonClock::GrowthRate)
		// roll their seed. Returns how many seedlings were made.
		int Update(EntityWorld& entities, GameplayWorld& gameplay, const Host& host, double clock, float rate);
		// `growth` seconds of growth at once (the editor's `resources seed`): every tree rolls as many seeds as that many days of growth give (the
		// whole number and a roll for the rest). Returns how many seedlings were made.
		int Sow(EntityWorld& entities, GameplayWorld& gameplay, const Host& host, float growth);

		// "" when a seed of `seed` (the node it drops, with its data) may root at `at`, else why ("a node", "a tree of the world", "a building",
		// "a field", "a path", "a camp", "the water", "the biome", "the slope"). `spacing` from nodes and the world's trees and rocks; `ignore` a node
		// that does not count (the one asked about). The same test the sowing uses.
		// Call before asking Why outside a sowing (a command): the ground taken and the nodes' grid are read again, as the scene is now.
		void Look() { m_TakenRead = false; m_ForceRefresh = true; }
		std::string Why(EntityWorld& entities, GameplayWorld& gameplay, const Host& host, const glm::vec2& at, float spacing, const ResourceNodeDef& seed, const std::string& ignore = {});

		// What the trees round a place may sow: the trees whose seeds can fall inside the circle, and how many of their seeds would fall in it in a
		// year of growth (each tree's chance x the days of growth of a year x the part of its ring inside the circle), before the ground's test.
		struct Outlook { int Trees = 0; float SeedsPerYear = 0.0f; float GrowthDays = 0.0f; };
		Outlook Expect(EntityWorld& entities, GameplayWorld& gameplay, const Host& host, const glm::vec2& centre, float radius);
		// The days of growth in a year: the seasons' GrowthRate x their days (8 x (1.2 + 1 + 0.6 + 0) = 22.4 with the shipped data).
		static float GrowthDaysPerYear();

		// The counters since the start (not saved: for `resources seeding` and the tests).
		struct Counters
		{
			long long Calls = 0, Visits = 0, Rolls = 0, Sown = 0;
			std::map<std::string, long long> Refused;   // why a seed did not root, by reason
			double Microseconds = 0.0, MostMicroseconds = 0.0;   // time spent in Update, all and the longest call
			long long SteadyCalls = 0;                            // the calls that made neither the list nor the grid (the usual tick) ...
			double SteadyMicroseconds = 0.0, MostSteady = 0.0;    // ... their time, all and the longest
			int Trees = 0;                                        // the trees that sow, at the last look
			long long ListsMade = 0, GridsMade = 0;               // how often the list of trees and the grid were made
		};
		const Counters& Stats() const { return m_Stats; }
		// The last seedlings made, oldest first ("sown seedling 3 at -402.1 160.3 by wild tree 17"), at most kKept.
		static constexpr size_t kKept = 32;
		const std::vector<std::string>& Last() const { return m_Last; }

	private:
		// a tree that sows: a node of the scene (its name is kept, not its system: the list is made again at most every kRefresh seconds, and a
		// node felled meanwhile is looked up)
		struct Seeder { std::string Name; const ResourceNodeDef* Def = nullptr; };
		// `force`: made again now if the scene's nodes changed (Sow, Expect); else at most every kRefresh seconds of the clock
		const std::vector<Seeder>& Seeders(GameplayWorld& gameplay, const Host& host, bool force);
		// where a tree stands, the tree of the world that draws it, and its name; false when it is gone or cannot sow now (felled, empty)
		bool Parent(EntityWorld& entities, GameplayWorld& gameplay, const Seeder& tree, glm::vec2& at, int& variant, std::string& name);
		// the nodes' grid, made again when the scene's nodes changed, at most every kRefresh seconds (`force`: now). A node made since is not in
		// it till then, and a node gone still holds its place: the grid keeps places only (of m_Where, which forgets none), never a system.
		void Refresh(EntityWorld& entities, GameplayWorld& gameplay, bool force);
		bool Position(EntityWorld& entities, const std::string& name, glm::vec2& at);
		// one seed of `tree` at the k-th place its roll gives; true when a seedling was made
		bool Drop(EntityWorld& entities, GameplayWorld& gameplay, const Host& host, const Seeder& tree, uint64_t roll);
		uint64_t RollOf(const Seeder& tree, std::string_view what, uint64_t n) const;
		// the ground taken by buildings, sites and fields, read once per call that needs it
		void Taken(EntityWorld& entities, GameplayWorld& gameplay, const Host& host);

		std::vector<Seeder> m_Seeders;   // the nodes that sow
		const void* m_SceneryKey = nullptr;   // (the world's lists m_Props was made of: its trees, and their number)
		size_t m_ScenerySize = 0;
		std::unordered_map<int64_t, std::vector<int>> m_Props;   // the world's trees (i) and rocks (-1 - i) by cells of kCell metres
		void Props(const Host& host);                             // m_Props, for the host's world
		uint64_t m_SeedersRevision = 0;
	public:
		static constexpr double kRefresh = 60.0;   // seconds of the clock between two makings of the grid or the list of trees (when the nodes changed)
	private:
		const GameplayWorld* m_SeedersWorld = nullptr;
		std::unordered_map<const AbilitySystemComponent*, std::pair<std::string, const ResourceNodeDef*>> m_DefOf;   // (by system, with its name: an address may be taken again)
		std::unordered_map<std::string, glm::vec2> m_Where;   // a node's place on the ground (nodes do not move)
		std::unordered_map<int64_t, std::vector<std::pair<glm::vec2, const std::string*>>> m_Grid;   // the nodes by cells of kCell metres (names: keys of m_Where)
		double m_Now = 0.0, m_GridAt = -1e30, m_SeedersAt = -1e30;   // the clock of the last Update, and when the grid and the list were made
		bool m_ForceRefresh = false;
		uint64_t m_GridRevision = 0;
		const GameplayWorld* m_GridWorld = nullptr;
		std::vector<GroundRect> m_Taken;   // (Taken: the call's ground)
		bool m_TakenRead = false;
		long long m_Day = -1;        // the day of the clock at the last Update (-1: none yet; the first call only sets the cursor)
		size_t m_Cursor = 0;         // the next tree to visit in the day
		uint64_t m_Bulk = 0;         // Sow's calls (its rolls are of the call)
		int m_Next = 0;              // the number of the next node sown (0: not looked up yet)
		Counters m_Stats;
		std::vector<std::string> m_Last;
	};
}
