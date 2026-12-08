#pragma once
#include "GB/World/Biome.h"
#include "GB/World/Climate.h"
#include <functional>
#include <string>
#include <vector>

// Where a living thing lives (the animals of the ecology, the birds and the fish): one vocabulary for all of them, below the gameplay so the
// world's own life (GB/World/Birds.h, FishSchools.h) and the ecology's animals (GB/Gameplay/Ecology.h) speak the same.
namespace GB
{
	// Where a species lives. Two things make a place: its cover (GB::Biome: meadow, forest, rock...) and its climate zone (GB::ClimateZone: temperate,
	// taiga, steppe, desert, tundra, wetland), so a meadow of the steppe has gazelles and one of the tundra reindeer; then the water and the slope.
	// For an animal of the ecology it is the home range, not the larder: a hungry animal still goes after the food it sees outside it (the ibex comes
	// down from the crags to graze) and its next leg takes it home. A condition left at its default asks nothing; a species with none lives anywhere.
	struct HabitatDef
	{
		std::vector<std::string> Biomes;   // the covers it ranges over (GB::BiomeName: "Meadow", "Forest"...); empty = any
		std::vector<std::string> Zones;    // the climate zones (GB::ClimateZoneName: "temperate", "taiga"...); empty = any
		float ZoneShare = 0.35f;           // how much of one of its zones a place needs (in an ecotone two zones share it)
		float WaterWithin = 0.0f;          // > 0: never farther than this from the lake, the river or the sea (metres)
		float WaterBeyond = 0.0f;          // > 0: never nearer than this to the water
		float MinSlope = 0.0f;             // degrees: the steep ground it keeps to (0 = any)
		float MaxSlope = 0.0f;             // degrees: the steepest it climbs (0 = any)
		float Search = 80.0f;              // metres EcologySystem::Spawn looks round the point it is given for the nearest ground of the habitat
		bool Any() const { return !Biomes.empty() || !Zones.empty() || WaterWithin > 0.0f || WaterBeyond > 0.0f || MinSlope > 0.0f || MaxSlope > 0.0f; }
		bool operator==(const HabitatDef&) const = default;
	};
	// One spot of the world as a habitat sees it.
	struct HabitatSample
	{
		Biome Cover = Biome::Meadow;
		ClimateSample Climate;   // temperate everywhere on a world without zones
		float Water = 1e9f;      // metres to the water
		float Slope = 0.0f;      // degrees
	};
	bool HabitatAccepts(const HabitatDef& habitat, const HabitatSample& at);

	// What the world says of a spot (its cover, its climate and the metres to the water; the slope is the asker's, who knows its ground): false
	// when it knows nothing there (no world yet). Made from a GeneratedWorld by whoever has one (the editor, GBSim, SimQA).
	using HabitatProbe = std::function<bool(float x, float z, HabitatSample& out)>;
}
