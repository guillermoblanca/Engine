#include "Texture.h"
#include "GB/Log.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	namespace
	{
		glm::vec4 MeanOf(const Image& image, TextureEncoding encoding)
		{
			glm::vec3 sum(0.0f);
			float kept = 0.0f, all = 0.0f;
			const uint32_t sx = std::max(1u, image.Width / 48), sy = std::max(1u, image.Height / 48);
			for (uint32_t y = sy / 2; y < image.Height; y += sy)
				for (uint32_t x = sx / 2; x < image.Width; x += sx, all += 1.0f)
				{
					const uint8_t* p = &image.Pixels[(static_cast<size_t>(y) * image.Width + x) * 4];
					if (p[3] < 100) continue;
					for (int c = 0; c < 3; ++c)
					{
						const float v = static_cast<float>(p[c]) / 255.0f;
						sum[c] += encoding == TextureEncoding::SRGB ? std::pow(v, 2.2f) : v;
					}
					kept += 1.0f;
				}
			return kept > 0.0f ? glm::vec4(sum / kept, kept / all) : glm::vec4(0.0f);
		}

		void UploadLevels(RHI::TextureHandle texture, uint32_t layer, const CompressedImage& c)
		{
			for (uint32_t l = 0; l < c.Levels.size(); ++l)
				RHI::GetDevice().UploadCompressed(texture, l, layer, 0, 0, std::max(1u, c.Width >> l), std::max(1u, c.Height >> l), c.Levels[l].size(), c.Levels[l].data());
		}
	}

	Texture2D::Texture2D(const Image& image, TextureEncoding encoding, TextureUse use)
	{
		if (!image.IsValid())
		{
			GB_CORE_ERROR("Texture2D created from an invalid image");
			return;
		}
		m_Width = image.Width;
		m_Height = image.Height;
		m_Mean = MeanOf(image, encoding);

		RHI::Device& device = RHI::GetDevice();
		RHI::TextureDesc desc;
		desc.Width = m_Width;
		desc.Height = m_Height;
		desc.Levels = 1 + static_cast<uint32_t>(std::floor(std::log2(static_cast<float>(std::max(m_Width, m_Height)))));
		desc.Fmt = encoding == TextureEncoding::SRGB ? RHI::Format::SRGB8A8 : RHI::Format::RGBA8;
		m_Compressed = TextureCompression::Applies(image, use);
		if (m_Compressed)
		{
			const CompressedImage blocks = TextureCompression::Get(image, use, encoding == TextureEncoding::SRGB);
			desc.Fmt = blocks.Fmt;
			m_Texture = device.CreateTexture(desc);
			UploadLevels(m_Texture, 0, blocks);
		}
		else
		{
			m_Texture = device.CreateTexture(desc);
			device.UploadTexture(m_Texture, 0, 0, m_Width, m_Height, RHI::PixelData::RGBA8, image.Pixels.data());
			device.GenerateMips(m_Texture);
		}

		RHI::SamplerDesc sampler;
		sampler.Min = RHI::Filter::LinearMipLinear;
		sampler.Mag = RHI::Filter::Linear;
		sampler.WrapS = sampler.WrapT = RHI::Wrap::Repeat;
		sampler.MaxAnisotropy = 16.0f;
		device.SetSampler(m_Texture, sampler);
	}

	Texture2D::~Texture2D()
	{
		RHI::GetDevice().DestroyTexture(m_Texture);
	}

	void Texture2D::Update(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint8_t* rgba)
	{
		if (m_Compressed) { GB_CORE_ERROR("Texture2D: a compressed texture is not updated"); return; }
		if (!m_Texture || x + w > m_Width || y + h > m_Height) return;
		RHI::Device& device = RHI::GetDevice();
		device.UploadTexture(m_Texture, x, y, w, h, RHI::PixelData::RGBA8, rgba);
		device.GenerateMips(m_Texture);
	}

	void Texture2D::Bind(uint32_t unit) const
	{
		RHI::GetDevice().Commands().BindTexture(unit, m_Texture);
	}

	TextureArray::TextureArray(const std::vector<const Image*>& layers, TextureEncoding encoding, bool repeat, TextureUse use)
	{
		if (layers.empty() || !layers[0] || !layers[0]->IsValid())
		{
			GB_CORE_ERROR("TextureArray created without layers");
			return;
		}
		const uint32_t width = layers[0]->Width, height = layers[0]->Height;
		for (const Image* image : layers)
			if (!image || !image->IsValid() || image->Width != width || image->Height != height)
			{
				GB_CORE_ERROR("TextureArray: the layers are not valid images of one size");
				return;
			}
		m_Width = width;
		m_Height = height;
		m_Layers = static_cast<uint32_t>(layers.size());

		RHI::Device& device = RHI::GetDevice();
		RHI::TextureDesc desc;
		desc.Width = width;
		desc.Height = height;
		desc.Levels = RHI::FullMipLevels(width, height);
		desc.Fmt = encoding == TextureEncoding::SRGB ? RHI::Format::SRGB8A8 : RHI::Format::RGBA8;
		desc.Layers = m_Layers;
		desc.Array = true;
		if (TextureCompression::Applies(*layers[0], use))
		{
			for (uint32_t layer = 0; layer < m_Layers; ++layer)
			{
				const CompressedImage blocks = TextureCompression::Get(*layers[layer], use, encoding == TextureEncoding::SRGB);
				if (layer == 0)
				{
					desc.Fmt = blocks.Fmt;
					m_Texture = device.CreateTexture(desc);
				}
				UploadLevels(m_Texture, layer, blocks);
			}
		}
		else
		{
			m_Texture = device.CreateTexture(desc);
			for (uint32_t layer = 0; layer < m_Layers; ++layer)
				device.UploadTextureLayer(m_Texture, 0, layer, 0, 0, width, height, RHI::PixelData::RGBA8, layers[layer]->Pixels.data());
			device.GenerateMips(m_Texture);
		}

		RHI::SamplerDesc sampler;
		sampler.Min = RHI::Filter::LinearMipLinear;
		sampler.Mag = RHI::Filter::Linear;
		sampler.WrapS = sampler.WrapT = repeat ? RHI::Wrap::Repeat : RHI::Wrap::ClampToEdge;
		sampler.MaxAnisotropy = 16.0f;
		device.SetSampler(m_Texture, sampler);
	}

	TextureArray::~TextureArray()
	{
		if (m_Texture) RHI::GetDevice().DestroyTexture(m_Texture);
	}

	void TextureArray::Bind(uint32_t unit) const
	{
		RHI::GetDevice().Commands().BindTexture(unit, m_Texture);
	}
}
