#pragma once
#include "GB/Scene/Image.h"
#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace GB
{
	// Procedural textures generated on the CPU at load (no files, no GL): bark, stone, flint, copper ore, thatch, worked planks, tilled soil, hide,
	// leaves, (T91) sand, brick, cut stone, layered rock, wood grain, ice and frosted glass, and (T102) faceted ice and wet glass: the ones the visual descriptions name
	// (VisualMaterial::Texture). Every one tiles (the noise is periodic over the image) and is
	// deterministic: the same kind, size and seed give the same pixels on every run and machine (integer hashing, no std::rand). The colour is
	// sRGB (an albedo map), meant to be multiplied by the material's colour, so they are mostly light and neutral in hue where a tint is expected.
	// `size` is a power of two from 16 to 4096; `quality minimum` asks for a quarter of the normal size (ProcTextureSize).
	namespace ProcTexture
	{
		// The kinds this build can make, in a fixed order.
		const std::vector<std::string>& Kinds();
		bool Known(const std::string& kind);
		// T103: mud (puddles, ruts, footprints), mud_dry (curled plates, cracks), wood_planks2 (boards with real grain, knots, sunk joints),
		// wood_log2 (debarked log or beam), bark2 (fissured plates that repeat in v too), wood_old (silver weathered boards) are surfaces
		// like T91's. The cards leaf_broad, leaf_small, leaf_needle (twigs with leaves or needles) and grass_short, grass_medium, grass_tall,
		// grass_dry (tufts) are one picture over the whole texture, not a tiling pattern: Generate gives RGBA with the silhouette's coverage
		// in alpha (straight, edge texels partial for alpha to coverage; the texels outside have one bleed colour), v up (the stem or the
		// base of the tuft at v ~ 0). Their colour is the plant's own (not a tint for the material's colour). Use them with "cutout",
		// double-sided, on quads mapped 0..1 (ProcMesh::Card).
		// T109: bark_birch (a white birch bark: lenticels and black patches across the stem, u round it) and wood_end (the end grain of a
		// cut log, one log centred on the tile: map a cut face of radius r onto 0.5 +- 0.49 of the tile) are surfaces too.
		// MAT1: split_wood (half logs split by hand, side by side across u with the grain along v, bark left on their edges) is a surface.
		bool IsCard(const std::string& kind);
		// The texture; an unknown kind gives a flat mid-grey image (so a newer content file still draws).
		Image Generate(const std::string& kind, uint32_t size, uint32_t seed = 0);
		// T91: the relief and the shine of the same pattern, as data maps (upload them Linear). The kinds of T91 (sand, brick, brick_worn,
		// ashlar, rock, wood, ice, ice_frost, glass_frosted) and of T102 (ice_faceted: chiselled facets; glass_wet: drops and rivulets, which
		// run toward -v, down the side of a ProcMesh box or ball) are written as a surface (albedo, height, roughness) and give their own relief;
		// the older kinds take it from the albedo's luminance and have a flat roughness. An unknown kind gives a flat map.
		// A tangent-space normal map: +X along u, +Y along v (the bitangent of ProcMesh's UVs), Z out. The relief is in the texture's own
		// scale (a brick's mortar sinks about a centimetre at UVScale 1), so a smaller size gives the same slopes, only blurrier.
		Image GenerateNormal(const std::string& kind, uint32_t size, uint32_t seed = 0);
		// A glTF metallic-roughness map: G is the roughness factor (multiplies the material's roughness, which is then the maximum); R and B
		// are 255 (no occlusion here, the metalness is the material's).
		Image GenerateRoughness(const std::string& kind, uint32_t size, uint32_t seed = 0);
		// T102: the inside of clear ice, for a parallax interior layer: RGBA, rgb the colour of what is in the ice (whitish fracture planes,
		// bright bubbles, milky veils) and a its density, straight (not premultiplied); 0 is clean ice. Upload it SRGB (the alpha stays linear).
		// Its fracture planes are on other scales than the surface's facets (3 and 8 cells a tile), so they do not line up with them. Made for
		// `ice` and `ice_faceted`; any other kind gives a transparent size x size image (all zero), so a caller binds it without a special case.
		Image GenerateInterior(const std::string& kind, uint32_t size, uint32_t seed = 0);
		// Everything a pattern gives, before it is packed into images, in one pass (what TextureGraph reads): row by row, 0..1. An unknown kind
		// is a flat mid grey. `parallel`: on the threads of GB::Jobs.
		struct Relief
		{
			std::vector<glm::vec3> Albedo;   // sRGB
			std::vector<float> Height, Rough;
			float Depth = 0.004f;            // the height's range over the side of the tile
		};
		Relief GenerateRelief(const std::string& kind, uint32_t size, uint32_t seed = 0, bool parallel = false);
		// Whether the kind is written as a surface, with a height and a roughness of its own (T91 on); the older ones only draw a colour, and a
		// card is a picture.
		bool HasRelief(const std::string& kind);
		// The tangent-space normal map of a height (size x size, 0..1) that tiles; `depth`: its range over the side of the tile.
		Image NormalFromHeight(const std::vector<float>& height, uint32_t size, float depth, bool parallel = false);
		// The size to make a texture at for a quality: 256 normally, 64 with `lowRes` (the editor's `quality minimum`).
		inline uint32_t Size(bool lowRes) { return lowRes ? 64u : 256u; }
		// A 64-bit hash of the pixels (the determinism check).
		uint64_t Hash(const Image& image);
	}
}
