#pragma once
#include "IncrementalData.h"
#include "GB/World/Heightmap.h"
#include "GB/World/Terrain.h"
#include "GB/World/Water/WaterField.h"
#include <memory>

// The island's ground, level design v2 (diseno-nivel-isla.md): a climb from a closed cove to the summit and down to the other coast, made
// of the zones of island.json (shelves and slopes meeting in cliffs), the walked paths carved into it, the stream's channel, and the
// coast (beaches where a zone says so, cliffs elsewhere). The sea round it is a water body of the engine (LakeBody::Sea). CPU only (no GL):
// the tests build it, the game uploads it with a TerrainGpu.
namespace GB::Incremental
{
	struct IslandGround
	{
		std::unique_ptr<Terrain> TerrainPtr;
		WaterField Water;     // the sea body (what the character and the water surface ask)
	};

	// Signed distance to the coast in metres at a plan point: positive on land (the outline, its wander, and the zones marked island).
	float CoastDistance(const IslandDesc& desc, glm::vec2 plan);
	// How much a walked path claims a plan point (1 on the path, 0 past its shoulder) and the path's height there.
	float PathInfluence(const IslandDesc& desc, glm::vec2 plan, float* height = nullptr);
	// Height of the island at the world point (x, z).
	float IslandHeight(const IslandDesc& desc, float x, float z);

	Heightmap BuildIslandHeightmap(const IslandDesc& desc);
	// The sea: every sample under SeaLevel that touches the map's edge through other such samples.
	LakeBody BuildSea(const IslandDesc& desc, const Heightmap& ground);
	// The ground's material layers (flat colours for the whitebox): Sand by the water and under the sea, Rock on the cliffs and in
	// patches, Path along the walked routes, Dry over the rest.
	std::vector<SurfaceLayer> BuildIslandLayers(const IslandDesc& desc, const Heightmap& ground);
	IslandGround BuildIslandGround(const IslandDesc& desc);
}
