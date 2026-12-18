#pragma once
#include "IncrementalData.h"
#include "GB/World/Heightmap.h"
#include "GB/World/Terrain.h"
#include "GB/World/Water/WaterField.h"
#include <memory>

// The island's ground: the rings of island.json as a heightmap, the sea round it as a water body of the engine (LakeBody::Sea), and the
// engine's Terrain made from both. CPU only (no GL): the tests build it, the game uploads it with a TerrainGpu.
namespace GB::Incremental
{
	struct IslandGround
	{
		std::unique_ptr<Terrain> TerrainPtr;
		WaterField Water;     // the sea body (what the character and the water surface ask)
		float LandRadius = 0.0f;   // the coast of the outermost emerged ring (mean)
	};

	// Height of the island at (x, z) with the first `emerged` rings above the sea (1 = only the islet). The rings not yet emerged lie as a
	// shallow shelf under the water (the turquoise promise of the land to come); past the last ring the bed falls to SeaFloor.
	float IslandHeight(const IslandDesc& desc, int emerged, float x, float z);
	// The coast's distance from the centre in the direction `angle` (radians) for a ring of radius `radius`: the circle bent by the seed.
	float CoastRadius(const IslandDesc& desc, float radius, float angle);

	Heightmap BuildIslandHeightmap(const IslandDesc& desc, int emerged);
	// The sea: every sample under SeaLevel that touches the map's edge through other such samples.
	LakeBody BuildSea(const IslandDesc& desc, const Heightmap& ground);
	// The ground's material layers (libro-de-arte.md: white sand, sun-dried grass, limestone; never meadow green): Sand on the coast and
	// under the sea, Dry over the rest of the land, Rock on slopes and in patches, painted in that order by the engine.
	std::vector<SurfaceLayer> BuildIslandLayers(const IslandDesc& desc, const Heightmap& ground);
	IslandGround BuildIslandGround(const IslandDesc& desc, int emerged);
}
