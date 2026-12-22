// Procedural textures as data (GB/Visual/TextureGraph.h, docs/TEXTURAS.md), CPU only: every recipe of assets/data/textures.json bakes, is
// deterministic with any number of threads, tiles across its edges, is the same picture at every size and keeps the mean it asks for; mistakes
// in a recipe are refused and change nothing; "extends" merges; the baker gives what a direct bake gives.
// `GBRenderTests texture_graph --out <dir> [size] [ids...]` writes a sheet of each texture (albedo | normal | occlusion, roughness | lit).
#include "GB/Core/Jobs.h"
#include "GB/Renderer/Framebuffer.h"
#include "GB/Visual/ProcTexture.h"
#include "GB/Visual/TextureBaker.h"
#include "GB/Visual/TextureGraph.h"
#include "GB/Visual/TextureRelief.h"
#include "GB/Visual/VisualDefs.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>
#include <map>
#include <vector>

using namespace GB;

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
	}

	float ToLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
	float ToSrgb(float c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f; }

	glm::vec3 Mean(const Image& img, bool srgb)
	{
		glm::dvec3 sum(0.0);
		for (size_t i = 0; i < img.Pixels.size(); i += 4)
			for (int c = 0; c < 3; ++c) { const float v = static_cast<float>(img.Pixels[i + static_cast<size_t>(c)]) / 255.0f; sum[c] += static_cast<double>(srgb ? ToLinear(v) : v); }
		const glm::vec3 m(sum / static_cast<double>(img.Pixels.size() / 4));
		return srgb ? glm::vec3(ToSrgb(m.r), ToSrgb(m.g), ToSrgb(m.b)) : m;
	}

	// How much stronger the step across the wrapped edge is than the mean step inside, along both axes.
	double Seam(const Image& img)
	{
		const uint32_t n = img.Width;
		auto step = [&](uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1)
		{
			double d = 0.0;
			for (size_t c = 0; c < 3; ++c) d += std::abs(static_cast<int>(img.Pixels[(static_cast<size_t>(y0) * n + x0) * 4 + c]) - static_cast<int>(img.Pixels[(static_cast<size_t>(y1) * n + x1) * 4 + c]));
			return d;
		};
		double worst = 0.0;
		for (const bool alongU : { true, false })
		{
			// against the strongest line inside (a joint between boards lies on a line too)
			double edge = 0.0, inside = 0.0;
			for (uint32_t k = 0; k < n; ++k)
			{
				double line = 0.0;
				for (uint32_t t = 0; t < n; ++t) line += alongU ? step(k, t, (k + 1) % n, t) : step(t, k, t, (k + 1) % n);
				if (k + 1 == n) edge = line;
				else inside = std::max(inside, line);
			}
			worst = std::max(worst, edge / std::max(inside, 1.0));
		}
		return worst;
	}

	Image Sheet(const TextureMaps& m)
	{
		const uint32_t n = m.Albedo.Width;
		Image out = Image::Solid(n * 4, n, 0, 0, 0);
		const glm::vec3 light = glm::normalize(glm::vec3(-0.6f, -0.55f, 0.6f));
		for (uint32_t y = 0; y < n; ++y)
			for (uint32_t x = 0; x < n; ++x)
			{
				const size_t i = (static_cast<size_t>(y) * n + x) * 4;
				auto put = [&](uint32_t column, const glm::vec3& c)
				{
					uint8_t* p = &out.Pixels[(static_cast<size_t>(y) * n * 4 + column * n + x) * 4];
					for (int k = 0; k < 3; ++k) p[k] = static_cast<uint8_t>(std::clamp(c[k], 0.0f, 1.0f) * 255.0f + 0.5f);
				};
				auto get = [&](const Image& img, const glm::vec3& missing) { return img.IsValid() ? glm::vec3(img.Pixels[i], img.Pixels[i + 1], img.Pixels[i + 2]) / 255.0f : missing; };
				const glm::vec3 albedo = get(m.Albedo, glm::vec3(0.5f)), normal = get(m.Normal, { 0.5f, 0.5f, 1.0f }), surface = get(m.Surface, { 1.0f, 1.0f, 0.0f });
				put(0, albedo);
				put(1, normal);
				put(2, { surface.r, surface.g, 0.0f });
				const float lit = std::max(0.0f, glm::dot(glm::normalize(normal * 2.0f - 1.0f), light)) * 1.35f + 0.35f * surface.r;
				put(3, { ToSrgb(ToLinear(albedo.r) * lit), ToSrgb(ToLinear(albedo.g) * lit), ToSrgb(ToLinear(albedo.b) * lit) });
			}
		return out;
	}
}

int GBTest_texture_graph(int argc, char** argv)
{
	VisualLibrary library;
	const std::string error = LoadVisualsFile(std::string(GB_ASSET_DIR) + "/data/textures.json", library);
	Check(error.empty(), "textures.json loads: " + error);
	const TextureRecipes& recipes = library.Textures;
	Check(recipes.size() >= 20, "textures.json has its recipes");

	if (argc >= 3 && std::string(argv[1]) == "--out")
	{
		const std::string dir = argv[2];
		std::filesystem::create_directories(dir);
		const uint32_t size = argc >= 4 ? static_cast<uint32_t>(std::atoi(argv[3])) : 512u;
		std::vector<std::string> ids(argv + std::min(argc, 4), argv + argc);
		if (ids.empty()) for (const auto& [id, r] : recipes) ids.push_back(id);
		for (const std::string& id : ids)
		{
			if (!TextureKnown(recipes, id)) { Check(false, "no texture '" + id + "'"); continue; }
			const auto t0 = std::chrono::steady_clock::now();
			const TextureMaps m = BakeTexture(recipes, id, size);
			std::printf("%s: %u px in %.0f ms\n", id.c_str(), m.Albedo.Width, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
			const Image sheet = Sheet(m);
			Check(SavePNG((dir + "/" + id + ".png").c_str(), sheet.Width, sheet.Height, sheet.Pixels.data()), id + ": the sheet is written");
		}
		return failures ? 1 : 0;
	}

	// ---- every recipe
	std::set<uint64_t> hashes;
	for (const auto& [id, r] : recipes)
	{
		const TextureMaps a = r.Graph->Bake(128, 0, false), b = r.Graph->Bake(128, 0, true);
		Check(a.Albedo.IsValid() && a.Normal.IsValid() && a.Surface.IsValid() && a.Height.size() == 128u * 128u, id + ": bakes the whole set");
		Check(a.Albedo.Pixels == b.Albedo.Pixels && a.Normal.Pixels == b.Normal.Pixels && a.Surface.Pixels == b.Surface.Pixels, id + ": the same with one thread and with many");
		Check(ProcTexture::Hash(r.Graph->Bake(128, 1).Normal) != ProcTexture::Hash(a.Normal), id + ": another seed, another pattern");
		hashes.insert(ProcTexture::Hash(a.Albedo));
		const double albedo = Seam(a.Albedo), normal = Seam(a.Normal);
		Check(albedo <= 1.3 && normal <= 1.3, id + ": tiles across its edges (albedo " + std::to_string(albedo) + ", normal " + std::to_string(normal) + ")");
		const auto range = std::minmax_element(a.Height.begin(), a.Height.end());
		Check(*range.second - *range.first > 0.15f, id + ": its height has a relief");
		// (the lit side would be lost where the height leaves 0..1)
		const auto flat = std::count_if(a.Height.begin(), a.Height.end(), [](float h) { return h <= 0.0f || h >= 1.0f; });
		Check(static_cast<double>(flat) < 0.02 * static_cast<double>(a.Height.size()), id + ": its height is not cut (" + std::to_string(flat) + " texels)");
		// the same picture at another size
		const TextureMaps big = r.Graph->Bake(256);
		const glm::vec3 d = glm::abs(Mean(big.Albedo, true) - Mean(a.Albedo, true)), s = glm::abs(Mean(big.Surface, false) - Mean(a.Surface, false));
		Check(std::max({ d.r, d.g, d.b }) < 0.02f && std::max({ s.r, s.g, s.b }) < 0.1f, id + ": as bright and as rough at 256 px as at 128 (" + std::to_string(std::max({ d.r, d.g, d.b })) + ", "
			+ std::to_string(std::max({ s.r, s.g, s.b })) + ")");
		// a recipe that takes the place of a pattern keeps its mean, so the materials' colours stay calibrated
		if (ProcTexture::Known(id) && id != "copper_ore")
		{
			const glm::vec3 old = Mean(ProcTexture::Generate(id, 128), true), now = Mean(big.Albedo, true), off = glm::abs(old - now);
			Check(std::max({ off.r, off.g, off.b }) < 0.025f, id + ": the mean colour of the pattern it replaces (off by " + std::to_string(std::max({ off.r, off.g, off.b })) + ")");
		}
	}
	Check(hashes.size() == recipes.size(), "every recipe looks different");

	// ---- the patterns of ProcTexture with a relief of their own give the maps they gave before, now in one pass
	for (const char* kind : { "rubble", "tiles", "brick" })
	{
		const TextureMaps m = BakeTexture({}, kind, 64);
		Check(m.Albedo.Pixels == ProcTexture::Generate(kind, 64).Pixels, std::string(kind) + ": the pattern's albedo");
		Check(m.Normal.Pixels == ProcTexture::GenerateNormal(kind, 64).Pixels, std::string(kind) + ": the pattern's normal map");
		const Image rough = ProcTexture::GenerateRoughness(kind, 64);
		bool same = true;
		for (size_t i = 1; i < rough.Pixels.size(); i += 4) same = same && rough.Pixels[i] == m.Surface.Pixels[i];
		Check(same, std::string(kind) + ": the pattern's roughness");
	}
	Check(!BakeTexture({}, "leaf_broad", 64).Normal.IsValid(), "a card is only its picture");

	// ---- mistakes are refused, saying what is wrong, and change nothing
	{
		const std::vector<std::pair<const char*, const char*>> bad = {
			{ R"({ "nodes": {} })", "albedo is needed" },
			{ R"({ "albedo": "a" })", "there is no node 'a'" },
			{ R"({ "albedo": "a", "nodes": { "a": { "op": "nois" } } })", "unknown op" },
			{ R"({ "albedo": "a", "nodes": { "a": { "op": "noise", "cels": 4 } } })", "has no 'cels'" },
			{ R"({ "albedo": "a", "nodes": { "a": { "op": "noise", "cells": 4.5 } } })", "whole number" },
			{ R"({ "albedo": "a", "nodes": { "a": { "op": "noise", "octaves": 40 } } })", "octaves is" },
			{ R"({ "albedo": "a", "nodes": { "a": { "op": "blur", "in": "b" }, "b": { "op": "blur", "in": "a" } } })", "a loop" },
			{ R"({ "albedo": "a", "nodes": { "a": { "op": "mix", "a": 0, "b": 1 } } })", "needs 't'" },
			{ R"({ "albedo": [1, 1, 1], "height": [1, 0, 0] })", "a value, not a colour" },
			{ R"({ "albedo": "a", "nodes": { "a": { "op": "ramp", "in": 0.5, "stops": [[0.5, 1], [0.2, 0]] } } })", "the stops go up" },
			{ R"({ "albedo": "a", "nodes": { "a": { "op": "bricks", "cells": [4, 3] } } })", "odd number of rows" },
			{ R"({ "albedo": "a", "nodes": { "a": { "op": "pattern", "pattern": "nope" } } })", "unknown pattern" },
			{ R"({ "albedo": [1, 1, 1], "nodes": { "unused": { "op": "blur", "in": "ghost" } } })", "no node 'ghost'" },
			{ R"({ "albedo": [1, 1, 1], "shine": 1 })", "unknown key 'shine'" },
			{ R"({ "extends": "ghost", "albedo": [1, 1, 1] })", "not a recipe" },
			{ R"({ "extends": "bad", "albedo": [1, 1, 1] })", "extends itself" } };
		for (const auto& [text, says] : bad)
		{
			TextureRecipes copy = recipes;
			const std::string why = LoadTextureRecipes(std::string("{ \"fine\": { \"albedo\": [1, 1, 1] }, \"bad\": ") + text + " }", copy);
			Check(why.find(says) != std::string::npos && copy == recipes, std::string("refused: ") + text + " (said: " + why + ")");
		}
		VisualLibrary copy = library;
		Check(!LoadVisuals(R"({ "visuals": { "textures": { "x": {} } } })", copy).empty() && copy == library, "a wrong recipe leaves the visuals as they were");
	}

	// ---- extends, a recipe over a pattern, constants, and the way to JSON and back
	{
		TextureRecipes r;
		const std::string why = LoadTextureRecipes(R"({
			"base": { "albedo": "c", "height": "n", "relief": 0.02, "nodes": { "n": { "op": "noise", "cells": 4, "octaves": 3 }, "c": { "op": "ramp", "in": "n", "stops": [[0, [0, 0, 0]], [1, [1, 1, 1]]] } } },
			"red": { "extends": "base", "nodes": { "c": { "stops": [[0, [1, 0, 0]], [1, [1, 0, 0]]] } } },
			"flat": { "albedo": [0.5, 0.25, 0.75], "roughness": 0.4 },
			"wet_brick": { "albedo": "a", "height": "h", "nodes": { "p": { "op": "pattern", "pattern": "brick" }, "a": { "op": "multiply", "a": "p", "b": 0.5 }, "h": { "op": "pattern", "pattern": "brick", "out": "height" } } }
		})", r);
		Check(why.empty(), "the recipes load: " + why);
		if (why.empty())
		{
			const TextureMaps base = BakeTexture(r, "base", 64), red = BakeTexture(r, "red", 64), flat = BakeTexture(r, "flat", 64);
			Check(red.Albedo.Pixels[0] == 255 && red.Albedo.Pixels[1] == 0 && red.Normal.Pixels == base.Normal.Pixels, "extends changes the colour and keeps the relief");
			Check(flat.Albedo.Pixels[0] == 128 && flat.Albedo.Pixels[1] == 64 && flat.Albedo.Pixels[2] == 191 && !flat.Normal.IsValid() && flat.Surface.Pixels[1] == 102, "constants: a flat texture without a relief");
			const Image brick = ProcTexture::Generate("brick", 64), wet = BakeTexture(r, "wet_brick", 64).Albedo;
			Check(std::abs(static_cast<int>(wet.Pixels[0]) * 2 - static_cast<int>(brick.Pixels[0])) <= 2, "a recipe reads a pattern of ProcTexture");
		}
		VisualLibrary back;
		Check(LoadVisuals(VisualsToJson(library), back).empty() && back == library, "the recipes go through JSON and back");
	}

	// ---- the light in the hollows, against what a trench hides: its middle sees cos(the walls' angle) of the sky
	{
		const uint32_t n = 256;
		std::vector<float> height(static_cast<size_t>(n) * n, 0.5f);
		const auto lowest = [](const std::vector<float>& v) { return *std::min_element(v.begin(), v.end()); };
		Check(lowest(HeightOcclusion(height, n, 0.1f, 0.1f)) > 0.999f, "a flat surface sees the whole sky");
		for (uint32_t y = 0; y < n; ++y) for (uint32_t x = 0; x < n; ++x) height[static_cast<size_t>(y) * n + x] = x >= 120 && x <= 136 ? 0.0f : 1.0f;
		for (const float slope : { 0.5f, 1.0f, 2.0f })   // (the walls stand 9 texels from the middle; the steps find them up to half as far again, so a little more is seen)
		{
			const float seen = HeightOcclusion(height, n, slope * 9.0f / static_cast<float>(n), 0.5f, true)[128u * n + 128u], due = 1.0f / std::sqrt(1.0f + slope * slope);
			Check(std::fabs(seen - due) < 0.08f, "a trench with walls at " + std::to_string(slope) + " to 1 sees " + std::to_string(due) + " of the sky (got " + std::to_string(seen) + ")");
		}
		for (uint32_t y = 0; y < n; ++y) for (uint32_t x = 0; x < n; ++x) height[static_cast<size_t>(y) * n + x] = 0.5f + 0.5f * std::sin(6.2831853f * static_cast<float>(x) / static_cast<float>(n));
		const std::vector<float> wave = HeightOcclusion(height, n, 1.0f, 0.4f);
		Check(wave[64] > 0.98f && wave[192] < wave[64] - 0.05f, "a crest is open, the bottom of the wave is not");
	}
	// ---- the smaller levels: smooth stays as it was, the relief that is lost is roughness
	{
		const auto surface = Image::Solid(64, 64, 200, 128, 0);
		const std::vector<Image> smooth = SurfaceMips(Image::Solid(64, 64, 128, 128, 255), surface);
		Check(smooth.size() == 6 && smooth.back().Width == 1 && smooth.back().Height == 1, "every level down to 1x1");
		Check(!smooth.empty() && std::abs(smooth.back().Pixels[1] - 128) <= 1 && std::abs(smooth.back().Pixels[0] - 200) <= 1, "a flat relief leaves the roughness and the occlusion as they were");
		Image bumps = Image::Solid(64, 64, 128, 128, 255);
		for (size_t i = 0; i < bumps.Pixels.size(); i += 8) { bumps.Pixels[i] = 172; bumps.Pixels[i + 2] = 247; bumps.Pixels[i + 4] = 84; bumps.Pixels[i + 6] = 247; }   // (20 degrees to each side)
		const std::vector<Image> rough = SurfaceMips(bumps, surface);
		Check(!rough.empty() && rough[0].Pixels[1] > 170 && std::abs(rough[0].Pixels[1] - rough.back().Pixels[1]) <= 1, "bumps smaller than a texel are roughness");
		Check(SurfaceMips(Image{}, surface).empty(), "no relief, no levels of its own");
	}
	// ---- the octaves do not share their zeros: with every octave laid on the first one's lattice the noise is 0.5 at each of its corners
	{
		TextureRecipes r;
		Check(LoadTextureRecipes(R"({ "n": { "albedo": "n", "height": "n", "nodes": { "n": { "op": "noise", "cells": 8, "octaves": 4, "gain": 0.8 } } } })", r).empty(), "a noise loads");
		const std::vector<float> h = BakeTexture(r, "n", 256).Height;
		double corners = 0.0, all = 0.0;
		for (size_t y = 0; y < 256; ++y)
			for (size_t x = 0; x < 256; ++x)
			{
				const double off = std::fabs(static_cast<double>(h[y * 256 + x]) - 0.5);
				all += off / 65536.0;
				if (x % 32 == 0 && y % 32 == 0) corners += off / 64.0;
			}
		Check(corners > 0.4 * all, "the corners of the first octave are not all flat (" + std::to_string(corners) + " against " + std::to_string(all) + ")");
	}

	// ---- noise with a direction: along its lines it changes far less than across them, and turned it is turned
	{
		TextureRecipes r;
		const std::string error = LoadTextureRecipes(R"({
			"up": { "albedo": "f", "height": "f", "nodes": { "f": { "op": "flow", "cells": 5, "waves": 20 } } },
			"across": { "albedo": "f", "height": "f", "nodes": { "f": { "op": "flow", "cells": 5, "waves": 20, "angle": 90 } } },
			"turned": { "albedo": "f", "height": "f", "nodes": { "f": { "op": "flow", "cells": 5, "waves": 20, "turn": 1, "amount": 180 } } },
			"down": { "albedo": "f", "height": "f", "nodes": { "tent": { "op": "gradient", "axis": "v" }, "f": { "op": "flow", "cells": 5, "waves": 20, "slope": "tent" } } } })", r);
		Check(error.empty(), "the flows load: " + error);
		auto ratio = [&](const char* id)   // how much more it changes along u than along v
		{
			const std::vector<float> h = BakeTexture(r, id, 256).Height;
			double du = 0.0, dv = 0.0;
			for (size_t y = 0; y < 256; ++y)
				for (size_t x = 0; x < 256; ++x)
				{
					du += std::fabs(static_cast<double>(h[y * 256 + x]) - h[y * 256 + (x + 1) % 256]);
					dv += std::fabs(static_cast<double>(h[y * 256 + x]) - h[((y + 1) % 256) * 256 + x]);
				}
			return du / std::max(dv, 1e-9);
		};
		if (failures == 0)
		{
			Check(ratio("up") > 2.5, "lines along v (" + std::to_string(ratio("up")) + ")");
			Check(ratio("across") < 0.4 && ratio("turned") < 0.4, "turned a quarter, by its angle or by an input: along u");
			Check(ratio("down") > 2.5, "with a slope along v, furrows down it (" + std::to_string(ratio("down")) + ")");
		}
	}
	// ---- cells of many sizes: the spread of their areas grows, and a texel of each cell still has one id
	{
		TextureRecipes r;
		Check(LoadTextureRecipes(R"({
			"even": { "albedo": "c", "height": "c", "nodes": { "c": { "op": "cells", "cells": 8, "out": "id" } } },
			"mixed": { "albedo": "c", "height": "c", "nodes": { "c": { "op": "cells", "cells": 8, "out": "id", "sizes": 1 } } } })", r).empty(), "the cells load");
		auto spread = [&](const char* id)
		{
			std::map<float, double> area;
			for (const float h : BakeTexture(r, id, 256).Height) area[h] += 1.0;
			double mean = 0.0, var = 0.0;
			for (const auto& [h, n] : area) mean += n / static_cast<double>(area.size());
			for (const auto& [h, n] : area) var += (n - mean) * (n - mean) / static_cast<double>(area.size());
			return std::sqrt(var) / mean;
		};
		if (failures == 0) Check(spread("mixed") > 1.3 * spread("even"), "sizes mixes them (" + std::to_string(spread("mixed")) + " against " + std::to_string(spread("even")) + ")");
	}
	// ---- what a recipe says of its size and of how it is laid
	{
		TextureRecipes r;
		Check(LoadTextureRecipes(R"({ "a": { "albedo": 1, "detail": 2, "scatter": "turn" }, "b": { "albedo": 1 }, "c": { "extends": "a", "scatter": "shift" } })", r).empty(), "detail and scatter load");
		if (r.size() == 3)
		{
			Check(r["a"].Graph->Detail() == 2.0f && r["a"].Graph->Scatter() == TextureScatter::Turn, "as they are written");
			Check(r["b"].Graph->Detail() == 1.0f && r["b"].Graph->Scatter() == TextureScatter::None, "or none");
			Check(r["c"].Graph->Detail() == 2.0f && r["c"].Graph->Scatter() == TextureScatter::Shift, "and through extends");
		}
		Check(!LoadTextureRecipes(R"({ "x": { "albedo": 1, "scatter": "maybe" } })", r).empty() && !LoadTextureRecipes(R"({ "x": { "albedo": 1, "detail": 9 } })", r).empty(), "what they cannot be is refused");
	}

	// ---- the baker
	{
		TextureBaker baker(2);
		const auto graph = recipes.at("stone").Graph;
		const uint64_t first = baker.Request(graph, "stone", 128), second = baker.Request(nullptr, "rock", 64);
		baker.Finish();
		Check(baker.Pending() == 2, "two textures wait to be taken");
		TextureBaker::Result r;
		int taken = 0;
		while (baker.Take(r))
		{
			++taken;
			Check(r.Ticket == first || r.Ticket == second, "a result carries its ticket");
			const TextureMaps direct = BakeTexture(recipes, r.Kind, r.Size);
			Check(direct.Albedo.Pixels == r.Maps.Albedo.Pixels && direct.Normal.Pixels == r.Maps.Normal.Pixels, r.Kind + ": the baker gives what a direct bake gives");
		}
		Check(taken == 2 && baker.Pending() == 0, "each is taken once");
		for (int i = 0; i < 8; ++i) baker.Request(graph, "stone", 256, static_cast<uint32_t>(i));
		baker.Cancel();
		Check(baker.Pending() == 0, "cancelled: nothing is waited for");
		baker.Finish();
		Check(!baker.Take(r), "and nothing arrives");
		baker.Request(graph, "stone", 256);   // (left waiting: the destructor must not hang)
	}

	if (failures == 0) std::printf("texture_graph: OK (%zu recipes)\n", recipes.size());
	return failures ? 1 : 0;
}
