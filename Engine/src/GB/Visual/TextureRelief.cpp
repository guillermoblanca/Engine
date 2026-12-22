#include "GB/Visual/TextureRelief.h"
#include "GB/Core/Jobs.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/glm.hpp>

namespace GB
{
	std::vector<float> HeightOcclusion(const std::vector<float>& height, uint32_t size, float depth, float radius, bool parallel)
	{
		const size_t texels = static_cast<size_t>(size) * size;
		std::vector<float> out(texels, 1.0f);
		if (size == 0 || height.size() != texels || depth <= 0.0f || radius <= 0.0f) return out;

		constexpr int kSlices = 8, kSteps = 14;
		struct Step { int X, Y; float Scale; };   // the texel it reads (each side of the slice), and height -> slope with the falloff to the radius
		struct Slice { float Cos, Sin; std::array<Step, kSteps> Steps; int Count = 0; };
		std::array<Slice, kSlices> slices;
		const float n = static_cast<float>(size), reach = std::min(radius, 0.5f) * n;
		for (int k = 0; k < kSlices; ++k)
		{
			Slice& s = slices[static_cast<size_t>(k)];
			const float angle = 3.14159265f * (static_cast<float>(k) + 0.5f) / static_cast<float>(kSlices);
			s.Cos = std::cos(angle);
			s.Sin = std::sin(angle);
			for (int i = 0; i < kSteps; ++i)
			{
				// (closer together near the texel, where a step covers more of the sky)
				const float t = (static_cast<float>(i) + 1.0f) / static_cast<float>(kSteps + 1), far = std::max(1.0f, reach * t * t);
				const int x = static_cast<int>(std::lround(s.Cos * far)), y = static_cast<int>(std::lround(s.Sin * far));
				if ((x == 0 && y == 0) || (s.Count > 0 && s.Steps[static_cast<size_t>(s.Count - 1)].X == x && s.Steps[static_cast<size_t>(s.Count - 1)].Y == y)) continue;
				const float d = std::sqrt(static_cast<float>(x * x + y * y)), fade = 1.0f - (d / std::max(reach, 1.5f)) * (d / std::max(reach, 1.5f));
				if (fade <= 0.0f) continue;
				s.Steps[static_cast<size_t>(s.Count++)] = { x, y, depth * n / d * fade };
			}
		}

		const int side = static_cast<int>(size);
		auto wrap = [side](int a) { a %= side; return static_cast<size_t>(a < 0 ? a + side : a); };
		// the arc of one side of a slice, its horizon at slope t: 1/4 (-cos(2h - g) + cos g + 2h sin g), h from the zenith, g the normal's angle toward it
		auto arc = [](float t, float cosG, float sinG)
		{
			const float d = 1.0f / (1.0f + t * t), cos2 = (t * t - 1.0f) * d, sin2 = 2.0f * t * d, h = 1.57079633f - std::atan(t);
			return -(cos2 * cosG + sin2 * sinG) + cosG + 2.0f * h * sinG;
		};
		const auto row = [&](size_t line)
		{
			const int y = static_cast<int>(line);
			for (int x = 0; x < side; ++x)
			{
				const size_t i = line * size + static_cast<size_t>(x);
				const float here = height[i];
				const float gx = (height[line * size + wrap(x + 1)] - height[line * size + wrap(x - 1)]) * depth * n * 0.5f;
				const float gy = (height[wrap(y + 1) * size + static_cast<size_t>(x)] - height[wrap(y - 1) * size + static_cast<size_t>(x)]) * depth * n * 0.5f;
				float seen = 0.0f, open = 0.0f;
				for (const Slice& s : slices)
				{
					const float slope = gx * s.Cos + gy * s.Sin;   // (the surface's own, toward +)
					float ahead = std::max(slope, 0.0f), behind = std::max(-slope, 0.0f);
					// the normal in the slice: (-slope, 1) before its length, so its part of the sum is `norm`
					const float norm = std::sqrt(1.0f + slope * slope), cosG = 1.0f / norm, sinG = -slope / norm;
					open += norm * (arc(ahead, cosG, sinG) + arc(behind, cosG, -sinG));
					for (int k = 0; k < s.Count; ++k)
					{
						const Step& at = s.Steps[static_cast<size_t>(k)];
						ahead = std::max(ahead, (height[wrap(y + at.Y) * size + wrap(x + at.X)] - here) * at.Scale);
						behind = std::max(behind, (height[wrap(y - at.Y) * size + wrap(x - at.X)] - here) * at.Scale);
					}
					seen += norm * (arc(ahead, cosG, sinG) + arc(behind, cosG, -sinG));
				}
				out[i] = open > 1e-6f ? std::clamp(seen / open, 0.0f, 1.0f) : 1.0f;
			}
		};
		if (parallel) Jobs::ForEach(size, row, 8);
		else for (uint32_t y = 0; y < size; ++y) row(y);
		return out;
	}

	std::vector<Image> SurfaceMips(const Image& normal, const Image& surface)
	{
		std::vector<Image> levels;
		if (!normal.IsValid() || !surface.IsValid() || normal.Width != surface.Width || normal.Height != surface.Height) return levels;
		// The factor multiplies the material's own roughness, which the map does not know: the relief is added as on a material of this one (the
		// textured materials are 0.7-0.95)
		constexpr float kMaterial = 0.85f;
		struct Texel { glm::vec3 Normal; float Occlusion, Alpha2, Metal; };   // Alpha2: the lobe's width squared (roughness^4)
		uint32_t w = surface.Width, h = surface.Height;
		std::vector<Texel> now(static_cast<size_t>(w) * h);
		for (size_t i = 0; i < now.size(); ++i)
		{
			const uint8_t* m = &normal.Pixels[i * 4];
			const uint8_t* s = &surface.Pixels[i * 4];
			const glm::vec3 d = glm::vec3(m[0], m[1], m[2]) / 127.5f - 1.0f;
			const float r = static_cast<float>(s[1]) / 255.0f * kMaterial;
			now[i] = { d / std::max(glm::length(d), 1e-4f), static_cast<float>(s[0]) / 255.0f, r * r * r * r, static_cast<float>(s[2]) / 255.0f };
		}
		const auto byte = [](float v) { return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
		while (w > 1 || h > 1)
		{
			const uint32_t nw = std::max(1u, w / 2), nh = std::max(1u, h / 2);
			std::vector<Texel> next(static_cast<size_t>(nw) * nh);
			Image level;
			level.Width = nw;
			level.Height = nh;
			level.Pixels.assign(next.size() * 4, 255);
			for (uint32_t y = 0; y < nh; ++y)
				for (uint32_t x = 0; x < nw; ++x)
				{
					Texel sum{ glm::vec3(0.0f), 0.0f, 0.0f, 0.0f };
					for (const uint32_t sy : { std::min(y * 2, h - 1), std::min(y * 2 + 1, h - 1) })
						for (const uint32_t sx : { std::min(x * 2, w - 1), std::min(x * 2 + 1, w - 1) })
						{
							const Texel& t = now[static_cast<size_t>(sy) * w + sx];
							sum.Normal += t.Normal; sum.Occlusion += t.Occlusion; sum.Alpha2 += t.Alpha2; sum.Metal += t.Metal;
						}
					const size_t i = static_cast<size_t>(y) * nw + x;
					Texel& t = next[i];
					t = { sum.Normal * 0.25f, sum.Occlusion * 0.25f, sum.Alpha2 * 0.25f, sum.Metal * 0.25f };   // (the normal keeps its shorter length)
					const float length = std::clamp(glm::length(t.Normal), 0.2f, 1.0f), spread = 2.0f * (1.0f - length) / length;
					uint8_t* p = &level.Pixels[i * 4];
					p[0] = byte(t.Occlusion);
					p[1] = byte(std::sqrt(std::sqrt(t.Alpha2 + spread)) / kMaterial);
					p[2] = byte(t.Metal);
				}
			levels.push_back(std::move(level));
			now = std::move(next);
			w = nw;
			h = nh;
		}
		return levels;
	}
}
