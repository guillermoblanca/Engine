// GB/Renderer/TextureCompression.h without a window: the blocks of a normal map read back near what they were, the mips are all there, what is
// kept on disk comes back the same, and nothing is compressed unless it is asked for.
#include "GB/Core/Jobs.h"
#include "GB/Renderer/SurfaceMaps.h"
#include "GB/Renderer/TextureCompression.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <glm/glm.hpp>

using namespace GB;

namespace
{
	int g_Failures = 0;
	void Expect(bool ok, const char* what)
	{
		if (ok) return;
		std::printf("FAIL: %s\n", what);
		++g_Failures;
	}

	uint32_t Hash(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16); }

	// Rolling ground with a little grain: `normals`, its slopes; else its colours.
	Image Ground(uint32_t w, uint32_t h, bool normals)
	{
		Image image;
		image.Width = w;
		image.Height = h;
		image.Pixels.resize(static_cast<size_t>(w) * h * 4);
		for (uint32_t y = 0; y < h; ++y)
			for (uint32_t x = 0; x < w; ++x)
			{
				const float grain = static_cast<float>(Hash(y * 8191u + x) & 255u) / 255.0f - 0.5f;
				const float u = std::sin(static_cast<float>(x) * 0.11f), v = std::cos(static_cast<float>(y) * 0.07f);
				const glm::vec3 c = normals ? glm::normalize(glm::vec3(0.4f * u + 0.05f * grain, 0.4f * v - 0.05f * grain, 1.0f)) * 0.5f + 0.5f
					: glm::vec3(0.45f + 0.2f * u, 0.4f + 0.15f * v, 0.3f) + 0.06f * grain;
				uint8_t* p = &image.Pixels[(static_cast<size_t>(y) * w + x) * 4];
				for (int k = 0; k < 3; ++k) p[k] = static_cast<uint8_t>(std::clamp(c[k] * 255.0f + 0.5f, 0.0f, 255.0f));
				p[3] = 255;
			}
		return image;
	}

	// The angle in degrees between the normals of an image and those its blocks give (mean and worst).
	glm::vec2 Off(const Image& image, const CompressedImage& c)
	{
		double sum = 0.0;
		float worst = 0.0f;
		for (uint32_t by = 0; by < image.Height / 4; ++by)
			for (uint32_t bx = 0; bx < image.Width / 4; ++bx)
			{
				float xy[2][16];
				const uint8_t* block = &c.Levels[0][(static_cast<size_t>(by) * (image.Width / 4) + bx) * 16];
				DecodeBC4(block, xy[0]);
				DecodeBC4(block + 8, xy[1]);
				for (uint32_t i = 0; i < 16; ++i)
				{
					const uint8_t* p = &image.Pixels[(static_cast<size_t>(by * 4 + i / 4) * image.Width + bx * 4 + i % 4) * 4];
					const glm::vec3 was = glm::normalize(glm::vec3(p[0], p[1], p[2]) / 127.5f - 1.0f);
					const glm::vec2 now = glm::vec2(xy[0][i], xy[1][i]) / 127.5f - 1.0f;
					const glm::vec3 is(now, std::sqrt(std::max(0.0f, 1.0f - glm::dot(now, now))));
					const float off = glm::degrees(std::acos(std::clamp(glm::dot(was, glm::normalize(is)), -1.0f, 1.0f)));
					sum += off;
					worst = std::max(worst, off);
				}
			}
		return { static_cast<float>(sum / (static_cast<double>(image.Width) * image.Height)), worst };
	}
}

int GBTest_texture_compression(int, char**)
{
	// ---- one channel
	uint8_t flat[16], two[16], ramp[16], block[8];
	float back[16];
	for (int i = 0; i < 16; ++i) { flat[i] = 77; two[i] = i % 3 ? 10 : 240; ramp[i] = static_cast<uint8_t>(60 + i * 5); }
	const auto worst = [&](const uint8_t* v) { EncodeBC4(v, block); DecodeBC4(block, back); float w = 0.0f; for (int i = 0; i < 16; ++i) w = std::max(w, std::fabs(back[i] - static_cast<float>(v[i]))); return w; };
	Expect(worst(flat) == 0.0f, "a flat block is exact");
	Expect(worst(two) == 0.0f, "a block of two values is exact");
	Expect(worst(ramp) <= 75.0f / 14.0f + 1.0f, "a ramp is within half a step");

	// ---- normals: BC5, a quarter of the size, all the mips
	const Image normals = Ground(256, 192, true), colours = Ground(256, 192, false);
	const CompressedImage n = CompressImage(normals, TextureUse::Normals, false);
	Expect(n.Fmt == RHI::Format::BC5 && n.Levels.size() == RHI::FullMipLevels(256, 192), "normals go to BC5 with every mip");
	Expect(n.Levels[0].size() * 4 == normals.Pixels.size() && n.Levels.back().size() == 16, "a quarter of the size, down to one block");
	const glm::vec2 off = Off(normals, n);
	std::printf("normals off by %.2f degrees in the mean, %.2f at worst\n", off.x, off.y);
	Expect(off.x < 0.6f && off.y < 3.0f, "the normals keep their direction");

	// ---- pictures: BC7
	const CompressedImage c = CompressImage(colours, TextureUse::Picture, true);
	Expect(c.Fmt == RHI::Format::BC7SRGB && c.Levels.size() == n.Levels.size() && c.Bytes() == n.Bytes(), "colour goes to BC7 sRGB");
	Expect(CompressImage(colours, TextureUse::Picture, false).Fmt == RHI::Format::BC7, "data go to BC7");
	Expect(!CompressImage(colours, TextureUse::Exact, false).IsValid(), "what is exact is not compressed");
	const uint32_t threads = Jobs::Threads();
	Jobs::SetThreads(1);
	Expect(CompressImage(colours, TextureUse::Picture, true).Levels == c.Levels, "the same with one thread");
	Jobs::SetThreads(threads);
	Expect(CompressImage(Ground(130, 131, false), TextureUse::Picture, true).Levels[0].size() == 33u * 33u * 16u, "sides that are no multiple of four");

	// ---- off by default; on, kept on disk
	Expect(!TextureCompression::Applies(colours, TextureUse::Picture), "off by default");
	const std::filesystem::path folder = std::filesystem::temp_directory_path() / "gb_texture_compression_test";
	const auto files = [&] { std::vector<std::filesystem::path> f; for (const auto& e : std::filesystem::directory_iterator(folder)) f.push_back(e.path()); return f; };
	std::filesystem::create_directories(folder);
	for (const auto& f : files()) if (f.extension() == ".gbtex") std::filesystem::remove(f);   // (of a run that was cut)
	TextureCompression::Enable(folder.string());
	Expect(TextureCompression::Applies(colours, TextureUse::Picture) && !TextureCompression::Applies(colours, TextureUse::Exact)
		&& !TextureCompression::Applies(Ground(64, 256, false), TextureUse::Picture), "on: the pictures that are big enough");
	const auto get = [&] { return TextureCompression::Get(colours, TextureUse::Picture, true).Levels == c.Levels; };
	Expect(get() && TextureCompression::GetStats().Made == 1 && files().size() == 1, "made once and kept");
	Expect(get() && TextureCompression::GetStats().Made == 1, "read the second time, the same");
	Image other = colours;
	other.Pixels[5000] ^= 1;
	TextureCompression::Get(other, TextureUse::Picture, true);
	Expect(TextureCompression::GetStats().Made == 2 && files().size() == 2, "one texel changed is another picture");
	for (const auto& f : files()) std::filesystem::resize_file(f, 500);
	Expect(get() && TextureCompression::GetStats().Made == 3, "a file cut short is made again");
	const TextureCompression::Stats stats = TextureCompression::GetStats();
	Expect(stats.Textures == 4 && stats.Plain > 3 * stats.Bytes, "the stats count them");
	std::ofstream(folder / "other.txt") << "not ours";
	TextureCompression::Trim(0);
	Expect(files().size() == 1 && files()[0].filename() == "other.txt", "trimmed: only its own files");
	TextureCompression::Disable();
	std::filesystem::remove(folder / "other.txt");
	std::filesystem::remove(folder);

	// ---- the height of a surface: a grey picture beside its AO, roughness and metal, put in their alpha (SurfaceMaps)
	{
		const std::filesystem::path beside = std::filesystem::temp_directory_path() / "gb_surface_maps_test";
		std::filesystem::create_directories(beside);
		const std::string arm = (beside / "wall_arm.ppm").string(), height = (beside / "wall_height.ppm").string();
		std::filesystem::remove(height);   // (of a run that was cut)
		Image surface;
		surface.Width = surface.Height = 4;
		surface.Pixels.assign(4 * 4 * 4, 200);
		const std::vector<uint8_t> before = surface.Pixels;
		Expect(SurfaceMaps::HeightBeside(arm).empty() && !SurfaceMaps::AddHeight(surface, arm) && surface.Pixels == before, "without a height the map stays as it is");
		{ std::ofstream f(height, std::ios::binary); f << "P6\n2 2\n255\n"; for (const int v : { 0, 100, 0, 100 }) for (int i = 0; i < 3; ++i) f.put(static_cast<char>(v)); }
		Expect(SurfaceMaps::HeightBeside(arm) == height && SurfaceMaps::HeightBeside((beside / "wall_albedo.ppm").string()).empty(), "it is looked for beside the _arm alone");
		Expect(SurfaceMaps::AddHeight(surface, arm), "a height beside it goes in");
		bool rest = true;
		for (size_t i = 0; i < surface.Pixels.size(); ++i) rest &= i % 4 == 3 || surface.Pixels[i] == before[i];
		const auto a = [&](size_t x) { return static_cast<int>(surface.Pixels[x * 4 + 3]); };
		Expect(rest && a(1) == 25 && a(2) == 75, "in the alpha alone, between its points when it is smaller");
		Expect(a(0) == 25 && a(3) == 75, "and round the edge, for the tile repeats");
		std::filesystem::remove(height);
		std::filesystem::remove(beside);
	}

	if (g_Failures) std::printf("FAILED (%d failures)\n", g_Failures);
	else std::printf("OK\n");
	return g_Failures ? 1 : 0;
}
