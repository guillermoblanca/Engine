#pragma once
#include "GB/Scene/Image.h"
#include <cstdint>
#include <vector>

namespace GB
{
	// What a texture's relief does to its other maps (docs/TEXTURAS.md). CPU only, deterministic with any number of threads; the maps wrap.

	// The part of the sky each texel sees, 0..1, over a height map (0..1, size x size): the horizons along 16 directions round it, integrated with
	// the cosine of the light on its own slope (the ground-truth AO integral, Jimenez et al. 2016). 1 on a flat or an evenly sloped surface: only what
	// stands over a texel darkens it. `depth`: the height's range over the tile's side; `radius` (part of the side): how far what stands there counts.
	std::vector<float> HeightOcclusion(const std::vector<float>& height, uint32_t size, float depth, float radius, bool parallel = false);

	// The smaller mip levels of a surface map (R occlusion, G roughness factor, B metalness), from half its size down to 1x1. A level's normals are
	// the mean of those under it, so the relief they lose there is given to its roughness (as Toksvig 2004: the shorter the mean normal, the wider
	// the highlight); a plain mean would leave the far surface smooth and glittering. Empty if the maps are not valid or not of one size.
	std::vector<Image> SurfaceMips(const Image& normal, const Image& surface);
}
