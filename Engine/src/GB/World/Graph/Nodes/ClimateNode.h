#pragma once
#include "GB/World/Graph/ITerrainNode.h"
#include <cstdint>
#include <glm/glm.hpp>

namespace GB
{
	// "climate": the climate zones of the map (GB/World/Climate.h): a temperature from a gradient along the seed's axis, a broad noise and the
	// height; a broad dryness of the country. Inputs: height; moisture (optional, the moisture node's: the local wetness). Outputs:
	//   temperature      0 cold .. 1 hot
	//   temperate, taiga, steppe   the zones' weights (0..1, summing to 1; an ecotone has more than one)
	//   forest_moisture  the moisture biome_classify should read for its forest: wetter in the taiga (dense conifer forest), much drier in the
	//                    steppe (trees only along the water and in wet hollows)
	//   dry              the steppe's sun-cured grass, for the "dry" material layer
	//   frost            the coldest ground (snow and frost on the taiga's heights), for the "snow" layer
	// Every value depends on the world position and the seed only, so regions generated apart meet without a seam.
	class ClimateNode final : public ITerrainNode
	{
	public:
		TgNodeSchema Describe() const override;
		bool Run(const TgNode& node, const TgContext& ctx, const std::vector<const TgValue*>& inputs, std::map<std::string, TgValue>& outputs, std::string& error) const override;
	};

	// The relief a climate zone gives the ground at one point (what zone_relief adds, sample by sample): `height` the ground there, `mean` the mean
	// of the country around it (some tens of metres), the zones' weights. Returns the new height; `outcrop` (may be null) the tundra's bare rock.
	struct ZoneReliefParams
	{
		float Flatten = 0.55f, Swell = 1.6f, Hummock = 1.4f, Ridge = 7.0f, Knob = 1.6f, Dune = 3.5f;
	};
	float ZoneReliefAt(glm::vec2 p, float height, float mean, float taiga, float steppe, float desert, float tundra, const ZoneReliefParams& params,
		uint32_t seed, float* outcrop = nullptr);

	// "zone_relief": the ground each climate zone gives the hills (the zones' weights from a climate node): the steppe's broad, flattened plains
	// with long low swells, the taiga's hummocks and moraine, the tundra's stony ridges and knobs (and its outcrops of bare rock), the desert's
	// dunes. Inputs: height; taiga, steppe, desert, tundra (optional, each 0..1). Outputs: height; outcrop (0..1, bare rock on the tundra's ridges).
	class ZoneReliefNode final : public ITerrainNode
	{
	public:
		TgNodeSchema Describe() const override;
		bool Run(const TgNode& node, const TgContext& ctx, const std::vector<const TgValue*>& inputs, std::map<std::string, TgValue>& outputs, std::string& error) const override;
	};
}
