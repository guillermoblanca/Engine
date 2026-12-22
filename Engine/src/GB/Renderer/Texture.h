#pragma once
#include "GB/Renderer/RHI/RHI.h"
#include "GB/Scene/Image.h"
#include <cstdint>
#include <vector>

namespace GB
{
	enum class TextureEncoding
	{
		SRGB,     // color data (albedo): decoded to linear by the sampler
		Linear    // data textures (normal, height, roughness)
	};

	// 2D RGBA8 texture with mipmaps, repeat wrapping and anisotropic filtering.
	class Texture2D
	{
	public:
		// `mips`: the smaller levels, from half the size down to 1x1, when their mean is not what they should hold (a relief's roughness); without
		// every one of them the device makes them all.
		Texture2D(const Image& image, TextureEncoding encoding, const std::vector<Image>& mips = {});
		~Texture2D();
		Texture2D(const Texture2D&) = delete;
		Texture2D& operator=(const Texture2D&) = delete;

		bool IsValid() const { return static_cast<bool>(m_Texture); }
		RHI::TextureHandle GetHandle() const { return m_Texture; }
		uint32_t GetID() const { return m_Texture.Id; }   // the device's id (the GL name with the GL device: ImGui images use it)
		uint32_t GetWidth() const { return m_Width; }
		uint32_t GetHeight() const { return m_Height; }
		void Bind(uint32_t unit) const;
		// Overwrites a w x h block (tightly packed RGBA8) at (x, y) of the base level and refreshes the mipmaps.
		void Update(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint8_t* rgba);
		// Becomes another picture, of any size, keeping this object: the materials that point at it draw the new one (a texture that was a
		// small preview while the whole one was made). An invalid image changes nothing.
		void Replace(const Image& image, TextureEncoding encoding, const std::vector<Image>& mips = {});

	private:
		void Create(const Image& image, TextureEncoding encoding, const std::vector<Image>& mips);
		RHI::TextureHandle m_Texture;
		uint32_t m_Width = 0, m_Height = 0;
	};

	// T115: a 2D array of RGBA8 layers of one size, with mipmaps and anisotropic filtering (GLSL sampler2DArray). Repeat wrapping for
	// tiling maps, clamp to the edge for data laid over a rectangle (a terrain's splat weights). Every image must be valid and of the size of
	// the first; otherwise the array is not made (IsValid() is false).
	class TextureArray
	{
	public:
		TextureArray(const std::vector<const Image*>& layers, TextureEncoding encoding, bool repeat);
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
