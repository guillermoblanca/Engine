#pragma once
#include "GB/Scene/Image.h"
#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <vector>

namespace GB
{
	// T115 (render.md, "Terreno por capas de material"): the materials of the 13 kinds of ground layer of a partition terrain
	// (GB::SurfaceLayerKind, GB/World/Terrain.h, ids fixed: Rock 0 ... Path 12) as tiling procedural maps, made on the CPU (no GL) and uploaded
	// by TerrainGpu into two texture arrays the GB_TERRAIN_LAYERS program blends by the splat weights.
	//
	// Why here and not in GB/Visual/ProcTexture: the renderer cannot include GB/Visual (Visual uses the renderer: the include would close a
	// cycle), and whoever builds a TerrainGpu (the editor's WorldInstance, the tests) only hands it the Terrain. So the patterns the terrain
	// needs are made in the render module itself, from the same kind of periodic integer-hashed noise as ProcTexture (deterministic on every
	// machine). Mud and dry mud are this module's own versions, not ProcTexture's "mud" / "mud_dry".
	namespace TerrainLayerTextures
	{
		inline constexpr int kKinds = 13;

		// What each kind is drawn with. The table is code for now (TerrainLayerTextures.cpp, Looks()); when the looks move to data they would go
		// to a terrain section of assets/data/visuals.json, keyed by the layer names of the graph's layer_normalize ("rock", "snow", ...).
		struct Look
		{
			const char* Name;         // the layer's name in the terrain graph (splat_<name>)
			const char* Pattern;      // the pattern its maps are generated from (TerrainLayerTextures.cpp)
			float TileMetres;         // the size of one tile of its maps on the ground
			bool Triplanar;           // projected along the three axes (walls: cliff, rock), else from above
			// T132: its tiles broken by the shader (variants moved and turned by a noise, lib/terrain_layers): for the kinds seen from above
			// whose tile shows a lattice from tens of metres (the scree's blocks, the pebbles); the others pay one lookup. Planar kinds only: the
			// triplanar ones (rock, cliff) ignore it (lib/terrain_layers: the variants of three projections cost too much).
			bool BrokenTiles;
			// T132: no surface map read (the relief of grass or sand is a few centimetres, under the 3D grass): the shader draws it flat, at the
			// map's mean roughness, and its occlusion is baked into the albedo. One lookup fewer where most of the ground is.
			bool Flat;
			float Contrast;           // how hard its edges are in the height blend (0 soft .. 1 hard): hard rock cuts its edge
			float ReliefMetres;       // the relief of its normal map: metres between the lowest and the highest point of its height
			glm::vec3 MeanColor;      // the mean albedo (sRGB 0..1) its map is normalised to
			// The flat colour (sRGB 0..1) the CPU paints for it into the macro map (Terrain::PaintPartition): the shader divides the macro map by
			// the weighted sum of these, so what it keeps of the macro map is only what the CPU added beyond the flat colours (its patches,
			// the rock's banding, a trail tinted in by the editor), not the layer colours a second time. Equal to MeanColor except where the
			// near look is not the far one (the forest floor under the canopy the macro map paints).
			glm::vec3 MacroColor;
			bool Fine = false;        // its relief again, finer, close up (lib/terrain_layers): the photos
		};
		// The sets of looks a terrain can be drawn with (TerrainGpu's constructor). Standard is every world of the game. CrispMeadow (La isla
		// que se hace sola, 22-12: the ground seen from the eyes of a walker, low-poly and warm) draws the grass, the dry grass and the damp
		// grass as a sward of short crisp blade strokes over the soil instead of the soft streaked noise, its tiles broken (no 4 m lattice)
		// and its height edge harder (the blades stand over a path's earth); every other kind as Standard. Its mean and macro colours are
		// Standard's, so the far ground (the macro map) does not change.
		// Photo: CrispMeadow with the kinds given to SetPhotoLayers drawn from pictures (photographed or scanned tiles).
		enum class LookSet { Standard, CrispMeadow, Photo };
		// One kind of ground from pictures, both square and of Size(false, LookSet::Photo) a side: the albedo and the surface as in Maps.
		struct PhotoLayer
		{
			int Kind = 0;
			Image Albedo, Surface;
			float TileMetres = 3.0f;
			bool Triplanar = false, BrokenTiles = false;
			float Contrast = 0.5f;
		};
		// The pictures of LookSet::Photo, for the whole process: call it once, before anything asks for that set. False (and nothing changes)
		// when a layer's kind or size is not right, or when the set has already been asked for.
		bool SetPhotoLayers(std::vector<PhotoLayer> layers);
		const std::array<Look, kKinds>& Looks(LookSet set = LookSet::Standard);

		// The maps of every kind at one size, in kind order:
		// - Albedo: rgb the albedo (sRGB), a the height (0..1, linear: the height blend reads it);
		// - Surface: rg the tangent-space normal's x and y (0.5 = flat; +x along u, +y along v), b the roughness, a the occlusion.
		struct Maps
		{
			uint32_t Size = 0;
			std::vector<Image> Albedo, Surface;
			std::array<glm::vec3, kKinds> MeanLinear{};   // the mean of each albedo map in linear colour
			std::array<float, kKinds> MeanRoughness{};    // T132: the mean of each roughness (what a Flat kind is drawn with)
		};

		// Generates the maps (one thread per kind). `size` is a power of two from 16 to 1024. Deterministic.
		Maps Generate(uint32_t size, LookSet set = LookSet::Standard);
		// The maps at `size`, made once per process, size and set and kept for the process (a new world reuses them). Waits if they are still
		// being made.
		std::shared_ptr<const Maps> Get(uint32_t size, LookSet set = LookSet::Standard);
		// Starts making the maps at `size` on a worker thread, if nobody has asked for them yet, and returns at once: the renderer calls it when
		// it is created, so they are ready before the first partition terrain wants them (and no world load waits for them).
		void Prefetch(uint32_t size, LookSet set = LookSet::Standard);
		// The size the terrain's maps are made at: 512, or 256 with `lowRes` (the editor's `quality minimum`).
		inline uint32_t Size(bool lowRes, LookSet set = LookSet::Standard) { return set == LookSet::Photo ? 1024u : lowRes ? 256u : 512u; }
	}
}
