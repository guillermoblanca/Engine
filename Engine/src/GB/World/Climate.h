#pragma once
#include <array>
#include <cstdint>
#include <glm/glm.hpp>

namespace GB
{
	// The climate zones a world can hold on one map (the "continent" world, and later every region of a growing one): what grows, lives and lies
	// in the ground follows them. They are not Biome (the ground's cover: meadow, forest, rock...): a meadow is green in the temperate zone, straw
	// in the steppe; a forest is oak and beech in one, spruce and pine in the taiga.
	//   Temperate  woods of oak, beech and birch, green meadows
	//   Taiga      cold: spruce and pine, birches, dark short grass
	//   Steppe     warm and dry: tall straw grass, thorn trees alone or in a savanna
	//   Desert     hot and very dry: sand, a dead tree, palms only round an oasis
	//   Tundra     the coldest (and the heights of the cold): bare, stony ground, moss, dwarf conifers, frost
	//   Wetland    low, flat, wet ground of the temperate and the taiga: marsh, pools, alders and willows
	enum class ClimateZone : uint8_t { Temperate, Taiga, Steppe, Desert, Tundra, Wetland };
	inline constexpr int kClimateZoneCount = 6;
	inline const char* ClimateZoneName(ClimateZone z)
	{
		switch (z)
		{
		case ClimateZone::Temperate: return "temperate";
		case ClimateZone::Taiga: return "taiga";
		case ClimateZone::Steppe: return "steppe";
		case ClimateZone::Desert: return "desert";
		case ClimateZone::Tundra: return "tundra";
		case ClimateZone::Wetland: return "wetland";
		}
		return "temperate";
	}

	// How the climate is laid out. A function of the world position and the seed only (never of the map's size or centre), so two regions of a
	// world generated apart agree on their common border.
	struct ClimateParams
	{
		float Span = 1500.0f;          // metres over which the temperature goes from cold to hot along the seed's axis (a "latitude")
		float Variation = 0.22f;       // how much a broad noise (Patch metres) moves the temperature off that gradient
		float Patch = 650.0f;
		float Lapse = 0.006f;          // colder per metre of height (a mountain's top is taiga in a temperate land)
		float DryPatch = 800.0f;       // metres of the broad patches of dry and wet country
		float Band = 0.07f;            // half-width, in temperature, of the band where two zones mix (an ecotone ~2 * Band * Span metres wide)
		float TundraBelow = 0.17f;     // colder than this is tundra
		float TaigaBelow = 0.36f;      // colder than this is taiga
		float SteppeAbove = 0.62f;     // warmer than this (less where the country is dry) is steppe
		float DesertAbove = 0.8f;      // warmer than this in dry country is desert (wet country never turns to desert)
		float VariantPatch = 170.0f;   // metres of the patches of a zone's variants (an oak wood and a birch grove, a savanna and open grassland)
		float Offset = 0.0f;           // added to the temperature (a warmer or colder world)
	};

	struct ClimateSample
	{
		float Temperature = 0.5f;      // 0 cold .. 1 hot
		float Dryness = 0.5f;          // 0 wet country .. 1 dry country (broad; the local moisture is the moisture node's)
		float Variant = 0.5f;          // 0..1: which variant of its zone a place is (patches of VariantPatch metres; see ClimateZone)
		// How much of each zone (indexed by ClimateZone): 0..1, they sum to 1 (more than one in an ecotone). Temperate everywhere by default.
		std::array<float, kClimateZoneCount> Weights{ 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
		float Of(ClimateZone z) const { return Weights[static_cast<size_t>(z)]; }
		float& Of(ClimateZone z) { return Weights[static_cast<size_t>(z)]; }
		ClimateZone Dominant() const;
	};

	// The climate at a world position `p` (x, z) at ground height `height` (metres above the sea or the lowland): the zones of temperature and
	// dryness (no wetland: that is the ground's, AddWetland).
	ClimateSample SampleClimate(const glm::vec2& p, float height, uint32_t seed, const ClimateParams& params = {});
	// Turns `amount` (0..1) of a place's temperate, taiga and tundra into wetland (a marsh is low, flat and wet: the caller measures that), the
	// weights still summing to 1.
	void AddWetland(ClimateSample& s, float amount);
}
