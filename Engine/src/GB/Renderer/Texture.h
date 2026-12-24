#pragma once
#include "GB/Renderer/RHI/RHI.h"
#include "GB/Renderer/TextureCompression.h"
#include "GB/Scene/Image.h"
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace GB
{
	enum class TextureEncoding
	{
		SRGB,     // color data (albedo): decoded to linear by the sampler
		Linear    // data textures (normal, height, roughness)
	};

	// 2D RGBA8 texture with mipmaps, repeat wrapping and anisotropic filtering. A picture or a normal map (`use`) may be stored compressed
	// (TextureCompression, off by default); it is then never updated.
	class Texture2D
	{
	public:
		Texture2D(const Image& image, TextureEncoding encoding, TextureUse use = TextureUse::Exact);
		~Texture2D();
		Texture2D(const Texture2D&) = delete;
		Texture2D& operator=(const Texture2D&) = delete;

		bool IsValid() const { return static_cast<bool>(m_Texture); }
		RHI::TextureHandle GetHandle() const { return m_Texture; }
		uint32_t GetID() const { return m_Texture.Id; }   // the device's id (the GL name with the GL device: ImGui images use it)
		uint32_t GetWidth() const { return m_Width; }
		uint32_t GetHeight() const { return m_Height; }
		// The mean colour (linear, of the texels that are not cut out) and the share of them that is not. Of the picture it was made from.
		const glm::vec4& GetMean() const { return m_Mean; }
		void Bind(uint32_t unit) const;
		// Overwrites a w x h block (tightly packed RGBA8) at (x, y) of the base level and refreshes the mipmaps.
		void Update(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint8_t* rgba);

	private:
		RHI::TextureHandle m_Texture;
		uint32_t m_Width = 0, m_Height = 0;
		bool m_Compressed = false;
		glm::vec4 m_Mean{ 1.0f };
	};

	// T115: a 2D array of RGBA8 layers of one size, with mipmaps and anisotropic filtering (GLSL sampler2DArray). Repeat wrapping for
	// tiling maps, clamp to the edge for data laid over a rectangle (a terrain's splat weights). Every image must be valid and of the size of
	// the first; otherwise the array is not made (IsValid() is false).
	class TextureArray
	{
	public:
		TextureArray(const std::vector<const Image*>& layers, TextureEncoding encoding, bool repeat, TextureUse use = TextureUse::Exact);
		~TextureArray();
		TextureArray(const TextureArray&) = delete;
		TextureArray& operator=(const TextureArray&) = delete;

		bool IsValid() const { return static_cast<bool>(m_Texture); }
		RHI::TextureHandle GetHandle() const { return m_Texture; }
		uint32_t GetWidth() const { return m_Width; }
		uint32_t GetHeight() const { return m_Height; }
		uint32_t GetLayers() const { return m_Layers; }
		void Bind(uint32_t unit) const;

	private:
		RHI::TextureHandle m_Texture;
		uint32_t m_Width = 0, m_Height = 0, m_Layers = 0;
	};
}
