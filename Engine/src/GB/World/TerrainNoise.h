#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>

namespace GB::TerrainNoise
{
	// The noise GB::Terrain builds its hills, dunes and surface textures from, shared with the terrain graph's "hills" and "dunes" nodes so a
	// graph can rebuild those grounds bit for bit (docs/GRAFO_TERRENO.md). Header-only and pure: no renderer, no state.
	inline constexpr float kPi = 3.14159265358979f;

	inline float Hash(int x, int y, uint32_t seed)
	{
		uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + seed * 2246822519u;
		h = (h ^ (h >> 13)) * 1274126177u;
		return static_cast<float>((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
	}

	inline float Smooth(float t) { return t * t * (3.0f - 2.0f * t); }

	// Value noise in [0,1]. `period` > 0 makes it tile every `period` cells (for seamless textures).
	inline float ValueNoise(float x, float y, uint32_t seed, int period = 0)
	{
		const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
		const float fx = Smooth(x - static_cast<float>(ix)), fy = Smooth(y - static_cast<float>(iy));
		auto wrap = [&](int v) { return period > 0 ? ((v % period) + period) % period : v; };
		const float a = Hash(wrap(ix), wrap(iy), seed), b = Hash(wrap(ix + 1), wrap(iy), seed);
		const float c = Hash(wrap(ix), wrap(iy + 1), seed), d = Hash(wrap(ix + 1), wrap(iy + 1), seed);
		return glm::mix(glm::mix(a, b, fx), glm::mix(c, d, fx), fy);
	}

	inline float Fbm(float x, float y, int octaves, uint32_t seed)
	{
		float sum = 0.0f, amp = 0.5f, norm = 0.0f;
		for (int o = 0; o < octaves; ++o, amp *= 0.5f, x *= 2.0f, y *= 2.0f)
		{
			sum += amp * ValueNoise(x, y, seed + static_cast<uint32_t>(o) * 101u);
			norm += amp;
		}
		return sum / norm;
	}

	// Tileable fractal noise for textures: `cells` base cells per tile, octaves double the frequency.
	inline float TileFbm(float u, float v, int cells, int octaves, uint32_t seed)
	{
		float sum = 0.0f, amp = 0.5f, norm = 0.0f;
		int period = cells;
		for (int o = 0; o < octaves; ++o, amp *= 0.5f, period *= 2)
		{
			sum += amp * ValueNoise(u * static_cast<float>(period), v * static_cast<float>(period), seed + static_cast<uint32_t>(o) * 31u, period);
			norm += amp;
		}
		return sum / norm;
	}

	// Dune cross-section: phase 0..1 along the wind; 0 = trough, `crest` = crest, back to 0 on the steep lee side.
	inline float DuneProfile(float phase, float crest, float sharpness)
	{
		float cosine, triangle;
		if (phase < crest)
		{
			const float t = phase / crest;
			cosine = 0.5f - 0.5f * std::cos(kPi * t);
			triangle = t;
		}
		else
		{
			const float t = (phase - crest) / (1.0f - crest);
			cosine = 0.5f + 0.5f * std::cos(kPi * t);
			triangle = 1.0f - t;
		}
		return glm::mix(cosine, triangle, sharpness);
	}

	// The hills' ground before any water is dug into it (Terrain::CreateHills): rounded hilltops and flatter valleys.
	inline float HillHeight(const glm::vec2& pos, float scale, int octaves, uint32_t seed, float flatten, float height)
	{
		float n = Fbm(pos.x / scale, pos.y / scale, octaves, seed);
		n = glm::clamp((n - 0.25f) / 0.6f, 0.0f, 1.0f);
		n = glm::mix(n, n * n * (3.0f - 2.0f * n), flatten + 0.35f);   // rounded hilltops, flatter valleys
		return n * height;
	}

	// The dunes' ground (Terrain::CreateDunes): crests across the wind that meander, of different sizes, over gentle large hills.
	inline float DuneHeight(const glm::vec2& pos, float windAngleRadians, float wavelength, float height, float crestPosition, float crestSharpness,
		float warpAmount, float warpScale, float sizeVariation, float baseHills, uint32_t seed)
	{
		const glm::vec2 wind(std::cos(windAngleRadians), std::sin(windAngleRadians));
		// Crest lines meander: shift the along-wind coordinate by low-frequency noise.
		const float warp = (Fbm(pos.x / warpScale, pos.y / warpScale, 3, seed) - 0.5f) * 2.0f * warpAmount;
		const float s = glm::dot(pos, wind) / wavelength + warp;
		const float phase = s - std::floor(s);
		// Neighbouring dune ridges differ in size.
		const float cell = std::floor(s);
		const float across = glm::dot(pos, glm::vec2(-wind.y, wind.x));
		const float size01 = ValueNoise(cell * 3.7f, across / 160.0f, seed + 7);
		const float amplitude = height * (1.0f + sizeVariation * (size01 - 0.5f) * 2.0f);
		const float hills = (Fbm(pos.x / 170.0f, pos.y / 170.0f, 3, seed + 3) - 0.5f) * 2.0f * baseHills;
		return amplitude * DuneProfile(phase, crestPosition, crestSharpness) + hills;
	}

	// A sand sea (the graph's "dunes" node with its erg parameters): the dunes of DuneHeight crossed by a second, smaller train at an angle (where
	// the two meet they pile into linked and star-like peaks), gathered in ergs of a few hundred metres between flat, stony plains (the reg),
	// bigger toward an erg's heart and over its long swells (the draa), with a few flat-topped buttes of rock standing out of the plains.
	struct DuneFieldParams
	{
		float WindAngle = 0.52f;          // radians: the direction the wind blows toward
		float Wavelength = 45.0f, Height = 6.0f, CrestPosition = 0.78f, CrestSharpness = 0.55f, Warp = 0.5f, WarpScale = 110.0f, SizeVariation = 0.45f;
		float BaseHills = 2.5f;
		float CrossAngle = 1.1f;          // radians between the main train and the second
		float CrossWavelength = 0.55f;    // the second train's wavelength and height, as fractions of the main one's
		float CrossHeight = 0.0f;         // 0: no second train
		float ErgScale = 0.0f;            // metres of the ergs (0: dunes everywhere, as DuneHeight)
		float ErgCover = 0.6f;            // the share of the ground under sand
		float Draa = 0.0f;                // metres of the ergs' long swells
		float Buttes = 0.0f;              // metres of the buttes on the plains (0: none)
		float ButteScale = 70.0f;         // metres between them
		float CanyonFrom = 0.0f;          // metres east (+x) where the canyon country begins: no sand, a plateau of beds cut by canyons (0: none)
	};

	// The canyon country's gorge: a river canyon winding west to east (along +x), 1 inside it, 0 on the plateau; its walls a few metres wide.
	// Shared by the dunes node (the map) and the land past its edge (GB/World/Backdrop.h), so the gorge runs on out of the map.
	inline float CanyonGorge(const glm::vec2& pos, uint32_t seed)
	{
		const float s1 = 6.2832f * Hash(1, 2, seed + 433u), s2 = 6.2832f * Hash(3, 4, seed + 433u);
		const float centre = 34.0f * std::sin(pos.x / 64.0f + s1) + 14.0f * std::sin(pos.x / 27.0f + s2) + 40.0f * (Fbm(pos.x / 260.0f, 0.5f, 3, seed + 439u) - 0.5f);
		const float width = 12.0f + 12.0f * Fbm(pos.x / 90.0f, pos.y / 90.0f, 2, seed + 443u) + 0.012f * std::max(pos.x, 0.0f);   // (wider downstream)
		const float d = std::abs(pos.y - centre) + 3.0f * (Fbm(pos.x / 12.0f, pos.y / 12.0f, 2, seed + 449u) - 0.5f);
		return 1.0f - Smooth(std::clamp((d - width) / 5.0f, 0.0f, 1.0f));
	}

	// The height there, and in `sand` how much of it is under the sand (1 in an erg, 0 on the plain between them).
	inline float DuneField(const glm::vec2& pos, const DuneFieldParams& p, uint32_t seed, float* sand = nullptr)
	{
		float cover = 1.0f, heart = 1.0f;
		float canyon = 0.0f;   // (how far into the canyon country, 0..1, its edge ragged)
		if (p.CanyonFrom > 0.0f && p.Buttes > 0.0f)
			canyon = glm::smoothstep(p.CanyonFrom, p.CanyonFrom + 60.0f, pos.x + 50.0f * (Fbm(pos.x / 120.0f, pos.y / 120.0f, 2, seed + 431u) - 0.5f));
		if (p.ErgScale > 0.0f)
		{
			// (warped, so an erg's edge is a ragged tongue of sand, not a blob)
			const glm::vec2 q = pos + 40.0f * glm::vec2(Fbm(pos.x / 90.0f, pos.y / 90.0f, 2, seed + 223u) - 0.5f, Fbm(pos.x / 90.0f, pos.y / 90.0f, 2, seed + 227u) - 0.5f);
			const float erg = Fbm(q.x / p.ErgScale, q.y / p.ErgScale, 4, seed + 211u);
			const float edge = 1.0f - p.ErgCover;
			cover = glm::smoothstep(edge - 0.12f, edge + 0.12f, erg);
			heart = 0.55f + 0.9f * glm::smoothstep(edge, edge + 0.3f, erg);
		}
		cover *= 1.0f - canyon;
		if (sand) *sand = cover;
		float h = (Fbm(pos.x / 170.0f, pos.y / 170.0f, 3, seed + 3u) - 0.5f) * 2.0f * p.BaseHills;
		if (cover > 0.0f)
		{
			float d = DuneHeight(pos, p.WindAngle, p.Wavelength, p.Height, p.CrestPosition, p.CrestSharpness, p.Warp, p.WarpScale, p.SizeVariation, 0.0f, seed);
			if (p.CrossHeight > 0.0f)
			{
				const float e = DuneHeight(pos, p.WindAngle + p.CrossAngle, p.Wavelength * p.CrossWavelength, p.Height * p.CrossHeight, 0.62f, 0.35f,
					p.Warp * 1.3f, p.WarpScale * 0.8f, p.SizeVariation, 0.0f, seed + 101u);
				d = std::max(d, e) + 0.45f * std::min(d, e);   // (where the crests cross they rise together)
			}
			const float draa = p.Draa > 0.0f ? p.Draa * Fbm(pos.x / 260.0f, pos.y / 260.0f, 3, seed + 307u) : 0.0f;
			h += cover * (d * heart + draa);
		}
		if (p.Buttes > 0.0f && cover < 1.0f)
		{
			// a mesa: a flat top over a sheer wall of sandstone beds, each bed a step (a ledge of harder rock over a softer one), cut by
			// gullies, standing on an apron of debris, only on the plain; the higher tiers stand back from the lower ones (a butte on a mesa)
			const float gully = (Fbm(pos.x / 9.0f, pos.y / 9.0f, 2, seed + 409u) - 0.5f) * 0.018f + (Fbm(pos.x / 30.0f, pos.y / 30.0f, 2, seed + 411u) - 0.5f) * 0.02f;
			// (in the canyon country the plateau is the rule, side canyons between, and the gorge cut through it all)
			const float gorge = canyon > 0.0f ? CanyonGorge(pos, seed) : 0.0f;
			const float b = Fbm(pos.x / p.ButteScale, pos.y / p.ButteScale, 3, seed + 401u) + gully + canyon * (0.2f - 0.55f * gorge);
			const float apron = 0.12f * glm::smoothstep(0.49f, 0.56f, b);
			float mesa = 0.0f;
			constexpr float kBeds[5][3] = { { 0.558f, 0.22f, 0.006f }, { 0.566f, 0.2f, 0.005f }, { 0.573f, 0.18f, 0.005f }, { 0.63f, 0.2f, 0.005f }, { 0.638f, 0.16f, 0.005f } };
			for (const auto& bed : kBeds) mesa += bed[1] * glm::smoothstep(bed[0], bed[0] + bed[2], b);
			h += (1.0f - cover) * p.Buttes * (1.0f + 0.6f * canyon) * (apron + mesa * 1.15f);   // (the canyon country's walls the deepest)
		}
		return h;
	}
}
