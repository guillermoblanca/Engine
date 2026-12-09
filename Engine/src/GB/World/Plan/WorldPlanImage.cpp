#include "GB/World/Plan/WorldPlanImage.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>

namespace GB
{
	Image RenderWorldPlan(const WorldPlan& plan, const WorldBiomeCatalog& catalog, uint32_t step)
	{
		step = std::max(1u, step);
		Image img;
		img.Width = img.Height = plan.N / step;
		img.Pixels.assign(static_cast<size_t>(img.Width) * img.Height * 4, 255);
		const size_t nb = catalog.Biomes.size();
		auto height = [&](int i, int j)
		{
			i = std::clamp(i, 0, static_cast<int>(plan.N) - 1);
			j = std::clamp(j, 0, static_cast<int>(plan.N) - 1);
			return std::max(0.0f, plan.Height[plan.Index(static_cast<uint32_t>(i), static_cast<uint32_t>(j))]);
		};
		for (uint32_t y = 0; y < img.Height; ++y)
			for (uint32_t x = 0; x < img.Width; ++x)
			{
				const uint32_t i = x * step + step / 2, j = y * step + step / 2;
				const size_t k = plan.Index(std::min(i, plan.N - 1), std::min(j, plan.N - 1));
				float r = 0, g = 0, b = 0;
				const auto w = static_cast<WorldWater>(plan.Water[k]);
				if (w == WorldWater::Ocean)
				{
					const float d = std::clamp(-plan.Height[k] / plan.Desc.SeaDepth, 0.0f, 1.0f);
					r = 40 - 25 * d; g = 92 - 50 * d; b = 150 - 60 * d;
				}
				else if (w == WorldWater::Lake) { r = 62; g = 118; b = 178; }
				else
				{
					const float w1 = static_cast<float>(plan.BiomeWeight[k]) / 255.0f;
					const auto& c1 = catalog.Biomes[plan.Biome[k] < nb ? plan.Biome[k] : 0].Color;
					const auto& c2 = catalog.Biomes[plan.Biome2[k] < nb ? plan.Biome2[k] : 0].Color;
					r = w1 * c1[0] + (1 - w1) * c2[0]; g = w1 * c1[1] + (1 - w1) * c2[1]; b = w1 * c1[2] + (1 - w1) * c2[2];
					// hill shade, light from the north-west
					const int ii = static_cast<int>(i), jj = static_cast<int>(j);
					const float dx = (height(ii + 1, jj) - height(ii - 1, jj)) / (2.0f * plan.Desc.Cell);
					const float dz = (height(ii, jj + 1) - height(ii, jj - 1)) / (2.0f * plan.Desc.Cell);
					const float shade = std::clamp(1.0f - 2.2f * (dx + dz), 0.55f, 1.35f);
					r *= shade; g *= shade; b *= shade;
					if (w == WorldWater::River)
					{
						const float a = std::clamp(0.45f + 0.18f * std::log10(plan.Flow[k] / plan.Desc.RiverArea + 1.0f), 0.45f, 0.95f);
						r = r * (1 - a) + 50 * a; g = g * (1 - a) + 110 * a; b = b * (1 - a) + 200 * a;
					}
				}
				uint8_t* p = &img.Pixels[(static_cast<size_t>(y) * img.Width + x) * 4];
				p[0] = static_cast<uint8_t>(std::clamp(r, 0.0f, 255.0f));
				p[1] = static_cast<uint8_t>(std::clamp(g, 0.0f, 255.0f));
				p[2] = static_cast<uint8_t>(std::clamp(b, 0.0f, 255.0f));
			}
		return img;
	}

	void DrawDisc(Image& image, float x, float y, float radius, uint8_t r, uint8_t g, uint8_t b)
	{
		const int x0 = std::max(0, static_cast<int>(std::floor(x - radius))), x1 = std::min(static_cast<int>(image.Width) - 1, static_cast<int>(std::ceil(x + radius)));
		const int y0 = std::max(0, static_cast<int>(std::floor(y - radius))), y1 = std::min(static_cast<int>(image.Height) - 1, static_cast<int>(std::ceil(y + radius)));
		for (int py = y0; py <= y1; ++py)
			for (int px = x0; px <= x1; ++px)
			{
				const float dx = static_cast<float>(px) + 0.5f - x, dy = static_cast<float>(py) + 0.5f - y;
				const float d = std::sqrt(dx * dx + dy * dy);
				if (d > radius) continue;
				uint8_t* p = &image.Pixels[(static_cast<size_t>(py) * image.Width + static_cast<size_t>(px)) * 4];
				const bool rim = d > radius - 1.0f;
				p[0] = rim ? 20 : r; p[1] = rim ? 20 : g; p[2] = rim ? 20 : b;
			}
	}

	bool WritePpm(const Image& image, const std::string& path)
	{
		if (!image.IsValid()) return false;
		std::ofstream f(path, std::ios::binary);
		if (!f) return false;
		f << "P6\n" << image.Width << " " << image.Height << "\n255\n";
		for (size_t k = 0; k < static_cast<size_t>(image.Width) * image.Height; ++k)
			f.write(reinterpret_cast<const char*>(&image.Pixels[k * 4]), 3);
		return static_cast<bool>(f.flush());
	}

	Image RenderChunkGround(const ChunkStreamer& chunks, const WorldBiomeCatalog& catalog, glm::vec2 centre, float size, float metresPerPixel)
	{
		const uint32_t n = std::max(1u, static_cast<uint32_t>(size / std::max(0.5f, metresPerPixel)));
		Image im;
		im.Width = im.Height = n;
		im.Pixels.assign(static_cast<size_t>(n) * n * 4, 255);
		const glm::vec2 min = centre - size * 0.5f;
		const float mpp = size / static_cast<float>(n);
		const glm::vec3 sun = glm::normalize(glm::vec3(-0.6f, 0.7f, -0.4f));
		for (uint32_t y = 0; y < n; ++y)
			for (uint32_t x = 0; x < n; ++x)
			{
				uint8_t* d = &im.Pixels[(static_cast<size_t>(y) * n + x) * 4];
				const glm::vec2 p = min + (glm::vec2(static_cast<float>(x), static_cast<float>(y)) + 0.5f) * mpp;
				const WorldChunk* c = chunks.At(p);
				if (!c) { d[0] = d[1] = d[2] = 70; continue; }
				const float s = c->Spacing();
				const uint32_t i = std::min(c->Samples - 2, static_cast<uint32_t>(std::max(0.0f, (p.x - c->Min.x) / s)));
				const uint32_t j = std::min(c->Samples - 2, static_cast<uint32_t>(std::max(0.0f, (p.y - c->Min.y) / s)));
				const size_t k = c->Index(i, j);
				const float h = c->Height[k];
				const glm::vec3 normal = glm::normalize(glm::vec3(h - c->Height[c->Index(i + 1, j)], s, h - c->Height[c->Index(i, j + 1)]));
				const float light = std::clamp(0.35f + 0.85f * glm::dot(normal, sun), 0.2f, 1.25f);
				float r = 120.0f, g = 120.0f, b = 120.0f;
				const auto w = static_cast<WorldWater>(c->Water[k]);
				if (w != WorldWater::None)
				{
					const float depth = std::clamp((c->Surface[k] - h) / 12.0f, 0.0f, 1.0f);
					r = 70.0f - 40.0f * depth; g = 140.0f - 50.0f * depth; b = 200.0f - 40.0f * depth;
				}
				else
				{
					const uint8_t bi = c->Biome[k];
					if (bi < catalog.Biomes.size()) { r = catalog.Biomes[bi].Color[0]; g = catalog.Biomes[bi].Color[1]; b = catalog.Biomes[bi].Color[2]; }
					r *= light; g *= light; b *= light;
				}
				const bool border = i == 0 || j == 0;
				d[0] = static_cast<uint8_t>(std::clamp(r * (border ? 0.85f : 1.0f), 0.0f, 255.0f));
				d[1] = static_cast<uint8_t>(std::clamp(g * (border ? 0.85f : 1.0f), 0.0f, 255.0f));
				d[2] = static_cast<uint8_t>(std::clamp(b * (border ? 0.85f : 1.0f), 0.0f, 255.0f));
			}
		static const uint8_t mat[][3] = { { 200, 110, 60 }, { 40, 40, 50 }, { 150, 150, 150 }, { 250, 250, 250 }, { 120, 170, 60 }, { 240, 220, 150 },
			{ 60, 200, 170 }, { 170, 170, 210 }, { 150, 60, 40 }, { 20, 20, 20 }, { 250, 200, 40 } };
		for (const auto& [packed, c] : chunks.Chunks())
			for (const ChunkNode& node : c.Nodes)
			{
				const glm::vec2 q = (node.Position - min) / mpp;
				const auto& k = mat[static_cast<size_t>(node.Material) % 11];
				DrawDisc(im, q.x, q.y, 2.5f, 0, 0, 0);
				DrawDisc(im, q.x, q.y, 1.8f, k[0], k[1], k[2]);
			}
		return im;
	}
}
