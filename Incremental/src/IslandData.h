#pragma once
// La isla que se hace sola: the game's content as data (assets/data/incremental/*.json) and the island's ground as a pure function of it.
// CPU only, no window: the tests and the headless runs read the same data the game draws.
#include "FirstPerson.h"
#include "GB/World/Heightmap.h"
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace GB::Incremental
{
	// One ring of land the sea gives back (island.json "rings"): open from the start ("start") or when its age's goal is done.
	struct RingDef
	{
		std::string Id;
		float Radius = 18.0f;   // metres from the centre to its mean coast
		std::string Age;        // the age whose goal opens it ("start": open from the beginning)
	};

	// The shape of the land and the sea floor (island.json "profile").
	struct IslandProfile
	{
		float BeachWidth = 4.0f, BeachHeight = 0.6f;
		float Plateau = 2.6f, PlateauRise = 0.45f;   // limestone table inland; PlateauRise = fraction of the radius over which it climbs
		glm::vec2 KnollCentre{ -3.0f, -4.0f };
		float KnollRadius = 7.0f, KnollHeight = 2.2f;
		float CoastWobble = 0.14f;                  // the coast's radius varies +-this fraction with the angle
		int CoastLobes = 5;
		float GroundNoise = 0.35f;                  // metres of small bumps on the land
		float BluffSlope = 0.6f;                    // metres up per metre from the top of the beach to the land: a low limestone bluff
		float Shelf = -1.1f, ShelfDrop = 3.0f;      // the shallows of the rings not yet open, and how far past a coast the ground reaches them
		float ShelfSlope = 0.04f;                   // and how they deepen further out (metres per metre), down to the last ring's coast
		float Deep = -16.0f, DeepDrop = 18.0f;      // past the last ring
	};

	struct IslandDef
	{
		uint32_t Seed = 7;
		float MapSize = 256.0f;
		uint32_t Resolution = 257;
		std::vector<RingDef> Rings;
		IslandProfile Profile;
		glm::vec2 Spawn{ 0.0f, 15.0f };
		float SpawnYawDegrees = 0.0f;
		// The ground's colours as tints of the engine's layer colours (island.json "groundTint"): white sand, pale limestone, sun-dried grass.
		glm::vec3 SandTint{ 1.0f }, RockTint{ 1.0f }, DryTint{ 1.0f };
		float SeaLevel = 0.0f;
		float SeaPushBack = 2.5f;   // metres past the coast the player can wade before the current brings them back

		// How many rings are open from the start (those with age "start", at the front of the list).
		int StartRings() const;
		// The coast's radius at an angle (radians) for `openRings` open rings; the mean is the last open ring's radius.
		float CoastRadius(int openRings, float angle) const;
		// Ground height at (x, z) with `openRings` rings open and the next one `emerge` (0..1) of the way up: an emerging ring rises from the
		// shallows smoothly, so the animation of a new ring is this function over time.
		float HeightAt(float x, float z, int openRings, float emerge = 0.0f) const;
		// The whole map for that state.
		Heightmap BuildHeightmap(int openRings, float emerge = 0.0f) const;
		// Whether the point is land the player may stand on (above the sea, or wading near the coast).
		bool Walkable(float x, float z, int openRings) const;
	};

	struct AgeDef
	{
		std::string Id, MotorAge, Resource, Product, Goal, OpensRing;
	};

	// A near goal (economy.json "goals"): bring `Amount` of `Item` for the named purchase or work.
	struct GoalDef
	{
		std::string Id, Age, Item;
		int Amount = 0;
	};

	struct EconomyDef
	{
		float RepeatCostGrowth = 1.12f;
		std::vector<int> Milestones;
		float MilestoneMultiplier = 2.0f;
		float SpeedMultiplier = 1.5f, SpeedCostGrowth = 4.0f;
		int SpeedMaxLevel = 5;
		float PrestigeBase = 1.0f, PrestigeFactor = 0.25f, PrestigeCoinsScale = 1000.0f;
		float OfflineMaxHours = 8.0f, OfflineRate = 0.6f;
		std::vector<GoalDef> Goals;

		// The cost of the n-th unit (1-based) of a repeatable machine: base x growth^(n-1), rounded (GDD 6.1).
		int RepeatCost(int base, int n) const;
		// The permanent prestige multiplier for the coins of a finished run (GDD 6.1).
		float PrestigeMultiplier(double runCoins) const;
	};

	// Everything the game reads, from one folder (assets/data/incremental).
	struct Content
	{
		IslandDef Island;
		std::vector<AgeDef> Ages;
		EconomyDef Economy;
		PlayerDef Player;
		std::vector<std::string> Errors;   // what could not be read; empty when all is well

		const AgeDef* FindAge(const std::string& id) const;
		const RingDef* FindRing(const std::string& id) const;
	};

	// Reads island.json, ages.json, economy.json and player.json from `dir`. Missing or broken files leave the defaults and say so in Errors.
	Content LoadContent(const std::string& dir);
}
