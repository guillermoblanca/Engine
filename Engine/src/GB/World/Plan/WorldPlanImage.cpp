#include "GB/World/Plan/WorldPlanImage.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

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
		FILE* f = std::fopen(path.c_str(), "wb");
		if (!f) return false;
		std::fprintf(f, "P6\n%u %u\n255\n", image.Width, image.Height);
		for (size_t k = 0; k < static_cast<size_t>(image.Width) * image.Height; ++k)
			std::fwrite(&image.Pixels[k * 4], 1, 3, f);
		return std::fclose(f) == 0;
	}
}
