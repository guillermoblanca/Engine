#include "SurfaceMaps.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <system_error>

namespace GB::SurfaceMaps
{
	std::string HeightBeside(const std::string& file)
	{
		const size_t dot = file.rfind('.');
		if (dot == std::string::npos || dot < 4 || file.compare(dot - 4, 4, "_arm") != 0) return {};
		const std::string height = file.substr(0, dot - 4) + "_height" + file.substr(dot);
		std::error_code error;
		return std::filesystem::exists(height, error) ? height : std::string();
	}

	bool AddHeight(Image& surface, const std::string& file)
	{
		const std::string beside = HeightBeside(file);
		if (beside.empty() || !surface.IsValid()) return false;
		const Image height = Image::Load(beside, false);
		if (!height.IsValid()) return false;
		const uint32_t w = surface.Width, h = surface.Height;
		for (uint32_t y = 0; y < h; ++y)
			for (uint32_t x = 0; x < w; ++x)
			{
				uint8_t& a = surface.Pixels[(static_cast<size_t>(y) * w + x) * 4 + 3];
				if (height.Width == w && height.Height == h) { a = height.Pixels[(static_cast<size_t>(y) * w + x) * 4]; continue; }
				// (another size: between its four nearest, and round the edges, for the tile repeats)
				const float u = (static_cast<float>(x) + 0.5f) * static_cast<float>(height.Width) / static_cast<float>(w) - 0.5f;
				const float v = (static_cast<float>(y) + 0.5f) * static_cast<float>(height.Height) / static_cast<float>(h) - 0.5f;
				const float fu = std::floor(u), fv = std::floor(v), tu = u - fu, tv = v - fv;
				const auto at = [&](int i, int j)
				{
					const int hw = static_cast<int>(height.Width), hh = static_cast<int>(height.Height);
					return static_cast<float>(height.Pixels[(static_cast<size_t>((j + hh) % hh) * height.Width + static_cast<size_t>((i + hw) % hw)) * 4]);
				};
				const int i = static_cast<int>(fu), j = static_cast<int>(fv);
				const float value = (at(i, j) * (1.0f - tu) + at(i + 1, j) * tu) * (1.0f - tv) + (at(i, j + 1) * (1.0f - tu) + at(i + 1, j + 1) * tu) * tv;
				a = static_cast<uint8_t>(std::clamp(value + 0.5f, 0.0f, 255.0f));
			}
		return true;
	}
}
