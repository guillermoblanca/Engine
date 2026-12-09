#pragma once
#include "GB/World/Climate.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace GB
{
	// The ecological biomes of a large world's plan (WorldPlan.h), as data (assets/data/world/biomes.json): where each one grows, given the
	// climate and the ground of a cell, and what a square kilometre of it gives in a day, season by season. Not GB::Biome (the cover of the
	// ground of a small map: meadow, forest, rock...) nor GB::ClimateZone (the six zones of a continent map): this is the catalogue a world of
	// tens or hundreds of kilometres is classified by, and the abstract simulation of its tribes eats from.

	// The variables a biome's envelope can ask about (the keys of "envelope" in the data).
	enum class WorldEnvVar : uint8_t { Temperature, Precipitation, Height, Slope, Wetness, Coast };
	inline constexpr int kWorldEnvVarCount = 6;
	const char* WorldEnvVarName(WorldEnvVar v);   // "temperature", "precipitation", "height", "slope", "wetness", "coast"

	// What a cell gives, for the abstract simulation: food from plants and from game, fish from the water by it, firewood.
	enum class WorldResource : uint8_t { Plants, Game, Fish, Wood };
	inline constexpr int kWorldResourceCount = 4;
	const char* WorldResourceName(WorldResource r);   // "plants", "game", "fish", "wood"
	inline constexpr int kWorldSeasonCount = 4;       // spring, summer, autumn, winter
	using SeasonValues = std::array<float, kWorldSeasonCount>;

	// One trapezoid [a, b, c, d]: 0 below a and above d, 1 between b and c, linear between. Off = no limit.
	struct EnvRange
	{
		bool On = false;
		float A = 0.0f, B = 0.0f, C = 0.0f, D = 0.0f;
		float Of(float x) const;
	};

	struct WorldBiomeDef
	{
		std::string Id, Name, Reference;   // Reference: the painting that sets its look (tests/biome_refs/...), "" = none yet
		std::array<uint8_t, 3> Color{ 128, 128, 128 };
		std::array<EnvRange, kWorldEnvVarCount> Envelope{};
		float Priority = 1.0f;
		SeasonValues Plants{}, Game{};     // person-days per km2 per day, by season
		float Fish = 1.0f;                 // multiplies the fishing of the water by it (WorldBiomeCatalog::Fishing)
		float Wood = 0.0f;                 // person-days of firewood per km2 per day
		float Travel = 1.0f;               // cost of crossing a kilometre (1 = open flat land)
		// The climate zone of the local map's look (GB/World/Climate.h): its trees, rocks, grass colour, relief and air ("zone" in the data).
		ClimateZone Zone = ClimateZone::Temperate;
	};

	// What the environment of a cell is, for the classification.
	struct WorldEnv
	{
		std::array<float, kWorldEnvVarCount> Values{};
		float& operator[](WorldEnvVar v) { return Values[static_cast<size_t>(v)]; }
		float operator[](WorldEnvVar v) const { return Values[static_cast<size_t>(v)]; }
	};

	// The two biomes that suit a cell best and how much of the first there is (an ecotone mixes them).
	struct BiomeMix
	{
		uint8_t First = 0, Second = 0;
		float FirstWeight = 1.0f;          // 0.5..1; the second has 1 - FirstWeight
	};

	// A lineage of animals or of a wild crop (H4 of the plan of 2026-12-08): a kind of thing a clan hunts, fishes or sows, which lives in some
	// biomes and grows apart in each isolated population (a valley, a stretch of coast, a basin: WorldPlan::Populations), shaped by its
	// climate: bigger and fatter in the cold (more meat for a kill), smaller and leaner in the dry, a crop richer where its climate suits it.
	enum class LineageKind : uint8_t { Game, Fish, Grain, Count };
	inline constexpr int kLineageKindCount = static_cast<int>(LineageKind::Count);
	const char* LineageKindName(LineageKind kind);   // "game", "fish", "grain"

	struct LineageDef
	{
		std::string Id, Name;              // "deer", "ciervo" (the name in the people's language: the report and the UI show it)
		bool Feminine = false;             // the name's gender, for the words that describe a population ("cebada recia", "ciervo menudo")
		LineageKind Kind = LineageKind::Game;
		std::vector<uint8_t> Biomes;       // where it lives (catalogue indices)
		float Nutrition = 1.0f;            // what a kill, a catch or a harvest gives, against the biome's yield (1 = as the biome says)
		float ColdSize = 0.02f;            // bigger per degree of the yearly mean below 10 C
		float DrySize = 0.04f;             // smaller per 100 mm of rain below 600
		float ColdFat = 0.015f;            // fatter per degree below 5 C
		// Grain: the climate it suits best (the harvest falls away from it).
		float BestTemperature = 15.0f, TemperatureWidth = 8.0f;
		float BestRain = 700.0f, RainWidth = 400.0f;
		float Drift = 0.12f;               // how far apart its populations grow by chance (0.12 = up to 12% either way)
	};

	struct WorldBiomeCatalog
	{
		std::vector<WorldBiomeDef> Biomes;
		std::vector<LineageDef> Lineages;  // ("lineages": optional)
		float PopulationScale = 20000.0f;  // metres between the centres of the isolated populations ("populationScale")
		// The swing of the temperature over the year (degrees C, half of summer minus winter): Base, plus PerDegreeBelow for each degree the mean
		// is below Pivot (cold lands have harder winters), clamped to [Min, Max].
		float SeasonBase = 6.0f, SeasonPerDegree = 0.45f, SeasonPivot = 18.0f, SeasonMin = 2.0f, SeasonMax = 20.0f;
		// Person-days of fish per km2 of shore per day, by kind of water (the biome's Fish multiplies them).
		float FishRiver = 0.6f, FishLake = 0.9f, FishCoast = 1.1f;

		int Find(const std::string& id) const;   // -1 when there is none
		int FindLineage(const std::string& id) const;   // -1 when there is none
		// How well each biome suits `env` (envelope product times priority), and the best two of them.
		BiomeMix Classify(const WorldEnv& env) const;
		float SeasonAmplitude(float meanTemperature) const;
	};

	// Reads the catalogue from the JSON text of assets/data/world/biomes.json. "" when it is good; otherwise what is wrong (and `out` empty).
	std::string LoadWorldBiomes(const std::string& json, WorldBiomeCatalog& out);
	std::string LoadWorldBiomesFile(const std::string& path, WorldBiomeCatalog& out);
}
