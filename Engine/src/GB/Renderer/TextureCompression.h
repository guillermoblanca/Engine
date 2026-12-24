#pragma once
#include "GB/Renderer/RHI/RHI.h"
#include "GB/Scene/Image.h"
#include <cstdint>
#include <string>
#include <vector>

namespace GB
{
	// What a texture holds, which says how it may be stored on the GPU.
	enum class TextureUse
	{
		Exact,      // as given, four bytes a texel: weights, tints, sprites, whatever is updated or read texel by texel (the default)
		Picture,    // a picture (albedo, occlusion-roughness-metal): BC7 when TextureCompression is on
		Normals     // a tangent-space normal map: BC5 when it is on (x and y; the shader works z out)
	};

	// A picture as blocks of 4x4 texels, a quarter of its size, with its whole mip chain. CPU only.
	struct CompressedImage
	{
		RHI::Format Fmt = RHI::Format::BC7;
		uint32_t Width = 0, Height = 0;
		std::vector<std::vector<uint8_t>> Levels;   // CompressedBytes(Fmt, w, h) each

		bool IsValid() const { return !Levels.empty(); }
		size_t Bytes() const { size_t n = 0; for (const auto& l : Levels) n += l.size(); return n; }
	};

	// Compresses an image: `srgb` for colour (its mips are averaged in linear light, as the GPU does), `use` Picture or Normals (the normals of the
	// mips are made unit again before they lose their z). Runs on every worker of Jobs; the result does not depend on how many.
	CompressedImage CompressImage(const Image& image, TextureUse use, bool srgb);
	// Sixteen bytes to four (x, y or one channel) of one BC4 block, the half of a BC5 one: `values` in rows, 16 of them.
	void EncodeBC4(const uint8_t values[16], uint8_t block[8]);
	void DecodeBC4(const uint8_t block[8], float values[16]);

	// Off by default: then every texture is stored as given. On, the ones made as Picture or Normals (Texture2D, TextureArray) of kLeast texels a
	// side or more take a quarter of the video memory. Compressing is slow (a few million texels a second and core), so each result is kept in
	// `folder`, named after its texels: the second start only reads them. For the whole process; turn it on before the textures are made.
	namespace TextureCompression
	{
		constexpr uint32_t kLeast = 128;
		void Enable(const std::string& folder);   // "": nothing is kept on disk
		void Disable();
		bool Applies(const Image& image, TextureUse use);
		CompressedImage Get(const Image& image, TextureUse use, bool srgb);   // from the folder, or made and kept there
		// Deletes the files of the folder used longest ago until the rest fit in `bytes`. Only its own files (*.gbtex).
		void Trim(uint64_t bytes);

		struct Stats
		{
			int Textures = 0, Made = 0;   // compressed ones handed out; how many of them were not on disk
			uint64_t Bytes = 0, Plain = 0;   // their size, and what they would take as given
			double Seconds = 0.0;
		};
		Stats GetStats();
	}
}
