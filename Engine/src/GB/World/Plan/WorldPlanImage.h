#pragma once
#include "GB/Scene/Image.h"
#include "GB/World/Plan/WorldPlan.h"
#include <string>

namespace GB
{
	// A map of a world's plan for people to look at: the biomes in their colours (mixed in the ecotones), shaded by the relief, the sea darker
	// with the depth, lakes and rivers in blue (wider where more water runs). One pixel every `step` cells, north (-z) at the top.
	Image RenderWorldPlan(const WorldPlan& plan, const WorldBiomeCatalog& catalog, uint32_t step = 1);
	// A disc of colour (the tribes on the map). x, y in pixels.
	void DrawDisc(Image& image, float x, float y, float radius, uint8_t r, uint8_t g, uint8_t b);
	// Binary PPM (P6): no encoder needed; tools/world_lab_png.py or any viewer turns it into a PNG.
	bool WritePpm(const Image& image, const std::string& path);
}
