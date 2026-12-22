#pragma once
#include <cstdint>

namespace GB
{
	// How a tiling material hides that it repeats: each place blends three pieces of the tile, moved at random (Shift) or moved and turned (Turn);
	// after Mikkelsen, "Practical Real-Time Hex-Tiling" (2022). Three reads of each map instead of one. For what has no courses or edges to keep.
	enum class TextureScatter : uint8_t { None, Shift, Turn };
}
