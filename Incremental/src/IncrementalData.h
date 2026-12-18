#pragma once
#include "Elements.h"
#include <array>
#include <map>
#include <string>
#include <vector>

// La isla que se hace sola: the game's content, read from assets/data/incremental/*.json (GDD section 11). CPU only, no window: the tests and the
// headless economy simulation read it as the game does. Adding a machine or changing a cost is editing JSON, never C++.
namespace GB::Incremental
{
	struct Ring
	{
		std::string Id, Age;   // Age: the age whose goal raises it ("" = there from the start)
		float Radius = 0.0f;   // metres of the coast once it has emerged
		float Height = 0.0f;   // metres of its land over the sea
		float Beach = 0.0f;    // metres of sand along its coast
	};

	struct IslandDesc
	{
		unsigned Seed = 1;
		float Size = 260.0f;          // metres per side of the heightmap
		unsigned Resolution = 257;    // samples per side
		float SeaLevel = 0.0f, SeaFloor = -6.0f;
		float CoastNoise = 0.18f;     // how far the coast wanders from the circle (fraction of the ring's width)
		float SandRise = 0.9f;        // ground: metres over the sea that are still beach
		float RockSlope = 0.28f;      // ground: 1 - normal.y from which it is bare limestone
		float RockPatches = 0.22f;    // ground: share of the dry ground where limestone shows
		std::string ClayRing;         // ground: the ring whose ground is red clay in patches ("" = none)
		float ClayShare = 0.6f;       // ground: share of that ring that is clay
		std::map<std::string, std::array<float, 3>> Tint;   // ground: layer ("sand", "dry", "rock", "path") -> colour multiplier
		std::array<float, 3> SeaShallow{ 0.028f, 0.392f, 0.352f }, SeaDeep{ 0.007f, 0.117f, 0.254f };
		float SeaClarity = 1.8f;
		std::vector<Ring> Rings;
		float SpawnX = 0.0f, SpawnZ = 0.0f, SpawnYaw = 0.0f;   // yaw in degrees
	};

	struct Age
	{
		std::string Id, MaterialAge, Resource, Goal, Ring;
		int GoalCost = 0;
	};

	struct Goal
	{
		std::string Id, Resource, Unlocks;
		int Amount = 0;
	};

	struct Economy
	{
		float RepeatCostGrowth = 1.12f;
		std::vector<std::pair<int, float>> Milestones;   // count -> factor
		float SpeedFactor = 1.5f, SpeedCostFactor = 4.0f;
		int SpeedMaxLevel = 5;
		float PrestigeBase = 1.0f, PrestigeK = 0.25f, PrestigeCoinsDivisor = 1000.0f;
		float OfflineMaxHours = 8.0f, OfflineRate = 0.6f;
		float AutosaveSeconds = 30.0f;
		std::map<std::string, int> Carry;
		std::vector<Goal> Goals;

		// Cost of the n-th unit (1-based) of a repeatable machine: base * growth^(n-1), rounded (GDD 6.1).
		int RepeatCost(int base, int n) const;
		// The permanent multiplier of a new island (GDD 6.1): base + k * sqrt(coins / divisor).
		float PrestigeMultiplier(double coinsThisRun) const;
	};

	struct Machine
	{
		std::string Id, Age, Removes;
		int Layer = 1;
		bool Repeatable = false;
		std::map<std::string, int> Cost;
	};

	struct StationStep
	{
		std::string Id;
		float Seconds = 0.0f;
	};

	struct Station
	{
		std::string Id, Age, Output;
		std::vector<StationStep> Steps;
	};

	struct Content
	{
		IslandDesc Island;
		std::vector<Age> Ages;
		Economy Econ;
		std::vector<Machine> Machines;
		std::vector<Station> Stations;
		std::map<std::string, Element> Elements;      // elements.json
		std::map<std::string, std::string> Palette;   // elements.json "palette": hex -> name (diseno-elementos.md 2)
		std::vector<Placement> Layout;                // layout.json
		std::string Dir;   // the folder it was read from

		// Reads every file of `dir` (assets/data/incremental). "" = loaded and consistent; otherwise what is wrong (the first problem found).
		std::string Load(const std::string& dir);
		// The cross-file rules (ages name rings that exist, stations have at most 3 steps but the coin strike 4, machines name known ages...).
		std::string Check() const;
		const Age* FindAge(const std::string& id) const;
		const Ring* FindRing(const std::string& id) const;
		int RingIndex(const std::string& id) const;   // -1 = none
		const Element* FindElement(const std::string& id) const;
	};

	// The default content folder (the repo's assets/data/incremental, set by CMake).
	std::string DefaultContentDir();
}
