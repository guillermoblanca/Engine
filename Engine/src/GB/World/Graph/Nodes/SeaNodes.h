#pragma once
#include "GB/World/Graph/ITerrainNode.h"

namespace GB
{
	// The sea and the islands in it. Both carry an integer parameter Revision (1 when a graph does not write it), as the other nodes of
	// TERRENO_V5: a later change of behaviour comes as Revision 2.

	// "island_shape": makes the land of the input height an island. A ragged coast (a circle of Radius times half the map, pushed in and out
	// by noise as Coast says) holds the land, lifted to stand Rise metres above Level at its lowest; past it the ground goes down over a shelf
	// (Shelf, a share of half the map) to SeaDepth metres under the level at the map's edge. The beach is where the two cross: a gentle slope a
	// few tens of metres wide. Output: height.
	class IslandShapeNode final : public ITerrainNode
	{
	public:
		TgNodeSchema Describe() const override;
		bool Run(const TgNode& node, const TgContext& ctx, const std::vector<const TgValue*>& inputs, std::map<std::string, TgValue>& outputs, std::string& error) const override;
	};

	// "sea": floods from the map's edge every sample under Level that the edge reaches (8-connected): a hollow inland under the level stays dry,
	// it is not the sea's. The sea is added to the incoming water as one more lake (WaterField::AddLake, LakeBody::Sea), so whatever asks the
	// water where it is (walkers, navigation, biomes, grass, the lake mesh) sees it, and it is drawn with WaterLook::Sea. Outputs: water,
	// sea (1 in the sea), depth (metres of water) and beach (0..1: the sea bed and a ragged band of sand above the waterline, for
	// layer_normalize's sand).
	class SeaNode final : public ITerrainNode
	{
	public:
		TgNodeSchema Describe() const override;
		bool Run(const TgNode& node, const TgContext& ctx, const std::vector<const TgValue*>& inputs, std::map<std::string, TgValue>& outputs, std::string& error) const override;
	};
}
