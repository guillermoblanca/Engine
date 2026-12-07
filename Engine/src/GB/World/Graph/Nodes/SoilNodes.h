#pragma once
#include "GB/World/Graph/ITerrainNode.h"

namespace GB
{
	// "fertility": 0..1, how rich the soil is: what makes a meadow lush or thin (the grass, GeneratedWorld::FertilityAt) and a field's harvest
	// big or poor (the plots' soil starts at it: GB/Gameplay/Farming.h). Rich where the water lays silt (near lakes and rivers, the bottoms of the
	// valleys where the rain gathers) and where the ground is moist; poor on steep slopes (the soil slides off), high up, on sand and beaches
	// (input `poor`), with patches of a few tens of metres between. Inputs: height (the footprint and the slope), moisture, flow (a flow
	// accumulation), water_mask (a mask_water: 0 at the water, 1 far: the silt is 1 - it), poor (0..1 taken off). Output: fertility.
	// Carries an integer parameter Revision (1), as the other nodes of TERRENO_V5.
	class FertilityNode final : public ITerrainNode
	{
	public:
		TgNodeSchema Describe() const override;
		bool Run(const TgNode& node, const TgContext& ctx, const std::vector<const TgValue*>& inputs, std::map<std::string, TgValue>& outputs, std::string& error) const override;
	};
}
