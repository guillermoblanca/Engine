#pragma once
#include "Elements.h"
#include "IncrementalData.h"
#include "GB/World/Grass.h"
#include "GB/World/Terrain.h"
#include <memory>
#include <string>
#include <vector>

// La isla que se hace sola, 22-12: the 3D grass of the island, the engine's GrassField over the meadow (the Dry and Grass layers of
// BuildIslandLayers). One field covers the whole island (some 20,000 m2 of land: a few hundred thousand blades, drawn by chunks within the
// draw distance), so it never regrows while the player walks. No blade on the paths, the sand, the rock, the cliffs (the slope), under the
// sea or in the stream's channel, nor inside the footprint of an element of the layout (the house's plot, the benches, the rocks; a tree
// only round its trunk). The blades are tinted by MeadowGreen as the ground under them. CPU only: the game uploads it with a GrassGpu.
namespace GB::Incremental
{
	// The grass quality (--grass=, the pause menu's G): off, low, medium (the default), high.
	enum class GrassQuality { Off, Low, Medium, High };
	GrassQuality ParseGrassQuality(const std::string& text);   // "off", "low", "medium", "high" (anything else: medium)
	const char* GrassQualityName(GrassQuality quality);         // the same words
	GrassQuality NextGrassQuality(GrassQuality quality);        // medium -> high -> off -> low -> medium

	// How far past a footprint no blade grows (m): a blade's lean at its tallest, so none crosses a floor's edge.
	inline constexpr float kFootprintReach = 0.3f;

	// Where grass may grow, 0..1, at a world point: the meadow's weight (Dry + Grass) away from the footprints, the water and the stream.
	// Built once from the island and the placements (layout and features); the footprints are a mask of 0.25 m cells.
	class IslandGrassGround
	{
	public:
		IslandGrassGround(const Content& content, const Terrain& terrain, const std::vector<Placement>& placements);
		float DensityAt(float x, float z) const;
		bool InFootprint(float x, float z) const;
		void Clear(glm::vec2 at, glm::vec2 size, float yawDegrees);   // a floor of its own: world x, z of its middle, its size along its x and z
		const Terrain& GetTerrain() const { return *m_Terrain; }
		const IslandDesc& GetDesc() const { return *m_Desc; }

	private:
		const IslandDesc* m_Desc = nullptr;
		const Terrain* m_Terrain = nullptr;
		glm::vec2 m_Min{ 0.0f };
		float m_Cell = 0.25f;
		int m_Side = 0;
		std::vector<uint8_t> m_Mask;   // 1: inside a footprint
	};

	// The field's recipe at a quality (Off: Density 0). The functions read `ground`, which must outlive the field.
	GrassParams MakeIslandGrassParams(const std::shared_ptr<const IslandGrassGround>& ground, GrassQuality quality);
}
