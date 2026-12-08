#pragma once
#include "GB/World/Graph/ITerrainNode.h"

namespace GB
{
	// "oasis": springs in the desert. In the deepest hollows of the ground where the mask says (a continent's desert zone, a whole desert world),
	// apart from one another and from the water already there, it digs a small pond with a lobed shore and adds it to the water as a lake
	// (WaterField::AddLake). Inputs: height; mask (0..1, optional: everywhere without it); water (optional, kept). Outputs: height (dug), water,
	// oasis (1 at a pond's shore, falling to 0 Reach metres out: where the palms, the grass and the rich soil go).
	class OasisNode final : public ITerrainNode
	{
	public:
		TgNodeSchema Describe() const override;
		bool Run(const TgNode& node, const TgContext& ctx, const std::vector<const TgValue*>& inputs, std::map<std::string, TgValue>& outputs, std::string& error) const override;
	};
}
