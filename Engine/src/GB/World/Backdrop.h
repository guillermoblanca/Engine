#pragma once
#include "GB/Scene/Image.h"
#include "GB/Scene/MeshData.h"
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>

namespace GB
{
	// The land past the map's edge (the distant ridges, hills or mesas a painting puts behind its subject): a grid round the map's square,
	// from the map's edge height out to `Reach` metres, rising as it goes, in the shape of the land at the nearest edge. Only scenery: no
	// collision, no navigation, nothing grows on it. CPU only (a test can hash the mesh); the render draws it with Colour as its macro map
	// (Material::MacroMap over ColourRect) and Strata as its albedo map, which the UVs (v = height / StrataHeight) lay in horizontal beds.
	struct BackdropShape
	{
		float Peaks = 0.0f;   // jagged snowy ranges (alpine, taiga, tundra)
		float Hills = 0.0f;   // rolling wooded hills with blue ranges behind (temperate, wetland)
		float Mesas = 0.0f;   // flat-topped buttes in red beds (desert, steppe)
		float Canyon = 0.0f;  // a plateau of beds at PlateauTop cut by the Gorge down to GorgeFloor (the desert's canyon country)
		float Islets = 0.0f;  // the sea's: islands and rocks scattered out to the horizon (sea worlds; with SeaLevel)
		float Bare = 0.0f;    // 0..1, not a landform but a cover: the hills and ranges treeless, tawny with snow patches (tundra)
	};

	struct BackdropDesc
	{
		glm::vec2 Min{ -180.0f }, Max{ 180.0f };   // the map's square
		float Reach = 1100.0f;                     // how far past the edge the land goes (inside the camera's far plane)
		int Cells = 220;                           // grid cells per side, over the map plus its reach both ways
		uint32_t Seed = 1;
		float WaterLevel = -1e9f;
		float SeaLevel = 0.0f;                     // where the islets stand out of the water
		std::function<float(float x, float z)> Gorge;            // Canyon: 1 inside the gorge, 0 on the plateau (TerrainNoise::CanyonGorge)
		float PlateauTop = 40.0f, GorgeFloor = 0.0f;              // Canyon: the plateau's and the gorge floor's heights                  // the land never dips under it (no hole to the sky below a lake's level)
		std::function<float(float x, float z)> EdgeHeight;       // the map's height at a point of the square (called at the edge)
		std::function<BackdropShape(float x, float z)> ShapeAt;   // the land's shape near an edge point
		glm::vec3 Forest{ 0.11f, 0.15f, 0.08f }, Grass{ 0.36f, 0.36f, 0.2f }, Rock{ 0.3f, 0.29f, 0.28f }, Snow{ 0.9f, 0.92f, 0.95f };
		glm::vec3 Sand{ 0.78f, 0.6f, 0.4f }, Bed{ 0.58f, 0.3f, 0.16f };
		int ColourSize = 512;
		float StrataContrast = 1.0f;               // how marked the beds are (0: none)
	};

	struct Backdrop
	{
		MeshData Mesh;
		Image Colour;                  // sRGB, over ColourRect
		glm::vec4 ColourRect{ 0.0f };  // x, y the corner; z, w the size (Material::MacroRect)
		Image Strata;                  // sRGB, the beds (a column of greys around 1: light and dark bands)
		float StrataHeight = 60.0f;    // metres per repeat of Strata
	};

	// The height of the backdrop at (x, z) (outside the square; inside it, the edge height a little under the ground).
	float BackdropHeight(const BackdropDesc& desc, float x, float z);
	Backdrop BuildBackdrop(const BackdropDesc& desc);
}
