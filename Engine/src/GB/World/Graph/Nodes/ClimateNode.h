#pragma once
#include "GB/World/Graph/ITerrainNode.h"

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
}
