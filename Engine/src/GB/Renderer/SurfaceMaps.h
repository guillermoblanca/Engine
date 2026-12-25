#pragma once
#include "GB/Scene/Image.h"
#include <string>

namespace GB
{
	// One picture for all a surface is besides its colour and its normal: r occlusion, g roughness, b metal (the order of glTF) and a height, so
	// the four are one lookup and one texture in video memory. On disk the height is a grey picture of its own beside the other three:
	// "<name>_arm.jpg" and "<name>_height.jpg". CPU only.
	namespace SurfaceMaps
	{
		// The height's 0..1 as a share of the tile's side: 1 is the surface of the mesh and 0 lies this far under it, whatever the picture holds.
		// The pictures are written to that scale (Incremental/tools/realistic/relief.py), so a fine plaster and a wall of rock use one number.
		constexpr float kDepth = 0.06f;

		std::string HeightBeside(const std::string& file);             // "" when `file` is not an "_arm" picture or has no height beside it
		bool AddHeight(Image& surface, const std::string& file);       // puts it into the alpha of what was loaded from `file`; false: none there
	}
}
