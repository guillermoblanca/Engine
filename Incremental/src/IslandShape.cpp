#include "IslandShape.h"
#include <algorithm>
#include <cmath>
#include <queue>

namespace GB::Incremental
{
	namespace
	{
		float Smooth(float e0, float e1, float x)
		{
			if (e1 == e0) return x < e0 ? 0.0f : 1.0f;
			const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}

		float Hash01(unsigned n)
		{
			n = (n << 13u) ^ n;
			n = n * (n * n * 15731u + 789221u) + 1376312589u;
			return static_cast<float>(n & 0x7fffffffu) / 2147483647.0f;
		}

		// A small bump field for the ground (value noise on a grid of `cell` metres), in [-1, 1].
		float Bumps(float x, float z, float cell, unsigned seed)
		{
			const float fx = x / cell, fz = z / cell;
			const int ix = static_cast<int>(std::floor(fx)), iz = static_cast<int>(std::floor(fz));
			const float tx = fx - static_cast<float>(ix), tz = fz - static_cast<float>(iz);
			auto v = [&](int a, int b) { return Hash01(static_cast<unsigned>(a * 73856093) ^ static_cast<unsigned>(b * 19349663) ^ (seed * 83492791u)) * 2.0f - 1.0f; };
			const float sx = tx * tx * (3.0f - 2.0f * tx), sz = tz * tz * (3.0f - 2.0f * tz);
			const float a = v(ix, iz) + (v(ix + 1, iz) - v(ix, iz)) * sx;
			const float b = v(ix, iz + 1) + (v(ix + 1, iz + 1) - v(ix, iz + 1)) * sx;
			return a + (b - a) * sz;
		}
	}

	float CoastRadius(const IslandDesc& desc, float radius, float angle)
	{
		float n = 0.0f, weight = 0.0f;
		for (unsigned k = 2; k <= 6; ++k)
		{
			const float a = 1.0f / static_cast<float>(k);
			const float phase = Hash01(desc.Seed * 977u + k * 131u) * 6.2831853f;
			n += a * std::sin(static_cast<float>(k) * angle + phase);
			weight += a;
		}
		n /= weight;   // [-1, 1]
		// the wander scales with the ring (fraction of the radius) but never closes the cove: at most a third of the islet's radius
		return radius * (1.0f + desc.CoastNoise * n);
	}

	float IslandHeight(const IslandDesc& desc, int emerged, float x, float z)
	{
		const float d = std::hypot(x, z);
		const float angle = std::atan2(z, x);
		const int rings = static_cast<int>(desc.Rings.size());
		emerged = std::clamp(emerged, 1, rings);
		const float sea = desc.SeaLevel;

		// land: each emerged ring a terrace at its own height, the step between two rings a slope of ~5 m where the old coast was (no trench:
		// an inner ring's beach is gone once the next ring stands around it); the outermost ring rises from its coast over its beach, and the
		// islet keeps its crown
		const Ring& outer = desc.Rings[static_cast<size_t>(emerged - 1)];
		const float coast = CoastRadius(desc, outer.Radius, angle);
		if (d < coast)
		{
			float terrace = desc.Rings[0].Height;
			for (int r = 1; r < emerged; ++r)
			{
				const float step = CoastRadius(desc, desc.Rings[static_cast<size_t>(r - 1)].Radius, angle);
				terrace += (desc.Rings[static_cast<size_t>(r)].Height - terrace) * Smooth(step - 2.5f, step + 2.5f, d);
			}
			const float rise = Smooth(0.0f, std::max(outer.Beach, 0.5f) * 2.5f, coast - d);
			const float islet = CoastRadius(desc, desc.Rings[0].Radius, angle);
			float h = terrace * rise * (1.0f + 0.25f * Smooth(coast, coast * 0.5f, d));   // a gentle rise inland
			h += 0.6f * desc.Rings[0].Height * Smooth(islet * 0.8f, 0.0f, d) * rise;    // the islet's crown
			h += 0.18f * Bumps(x, z, 6.0f, desc.Seed) + 0.08f * Bumps(x, z, 2.5f, desc.Seed + 7u);
			return sea + std::max(h, 0.05f);
		}

		// sea: a shallow shelf where the rings still to come lie, then the bed falls to SeaFloor
		const float shelfDepth = 1.3f;
		const Ring& last = desc.Rings.back();
		const float lastCoast = CoastRadius(desc, last.Radius, angle);
		const float drop = Smooth(0.0f, 3.0f, d - coast);   // the coast goes under in ~3 m
		float h = sea + 0.05f - (0.05f + shelfDepth) * drop;
		if (emerged < rings)
			h -= 0.4f * Smooth(coast, lastCoast, d);   // the shelf deepens a little toward its outer edge
		h -= (desc.SeaLevel - desc.SeaFloor - shelfDepth) * Smooth(lastCoast, lastCoast + 25.0f, d);
		return h + 0.1f * Bumps(x, z, 8.0f, desc.Seed + 3u);
	}

	Heightmap BuildIslandHeightmap(const IslandDesc& desc, int emerged)
	{
		Heightmap hm(desc.Resolution, desc.Size);
		for (uint32_t j = 0; j < desc.Resolution; ++j)
			for (uint32_t i = 0; i < desc.Resolution; ++i)
			{
				const glm::vec2 p = hm.SamplePosition(i, j);
				hm.At(i, j) = IslandHeight(desc, emerged, p.x, p.y);
			}
		return hm;
	}

	LakeBody BuildSea(const IslandDesc& desc, const Heightmap& ground)
	{
		const int n = static_cast<int>(ground.GetResolution());
		std::vector<uint8_t> sea(static_cast<size_t>(n) * static_cast<size_t>(n), 0);
		std::queue<int> open;
		auto push = [&](int i, int j)
		{
			const size_t c = static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(i);
			if (sea[c] || ground.At(static_cast<uint32_t>(i), static_cast<uint32_t>(j)) >= desc.SeaLevel) return;
			sea[c] = 1;
			open.push(static_cast<int>(c));
		};
		for (int k = 0; k < n; ++k) { push(k, 0); push(k, n - 1); push(0, k); push(n - 1, k); }
		while (!open.empty())
		{
			const int c = open.front();
			open.pop();
			const int i = c % n, j = c / n;
			if (i > 0) push(i - 1, j);
			if (i < n - 1) push(i + 1, j);
			if (j > 0) push(i, j - 1);
			if (j < n - 1) push(i, j + 1);
		}

		LakeBody body;
		body.Present = true;
		body.Sea = true;
		body.Level = desc.SeaLevel;
		body.Mask.Origin = ground.SamplePosition(0, 0);
		body.Mask.Spacing = ground.GetSpacing();
		body.Mask.W = n;
		body.Mask.H = n;
		body.Mask.Cells = sea;
		body.Center = { 0.0f, 0.0f };
		body.Radius = ground.GetSize() * 0.75f;
		size_t cells = 0;
		float maxDepth = 0.0f;
		for (int j = 0; j < n; ++j)
			for (int i = 0; i < n; ++i)
				if (sea[static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(i)])
				{
					++cells;
					maxDepth = std::max(maxDepth, desc.SeaLevel - ground.At(static_cast<uint32_t>(i), static_cast<uint32_t>(j)));
				}
		body.Area = static_cast<float>(cells) * body.Mask.Spacing * body.Mask.Spacing;
		body.MaxDepth = maxDepth;
		return body;
	}

	std::vector<SurfaceLayer> BuildIslandLayers(const IslandDesc& desc, const Heightmap& ground)
	{
		const uint32_t n = ground.GetResolution();
		const size_t count = static_cast<size_t>(n) * n;
		SurfaceLayer dry{ SurfaceLayerKind::Dry, std::vector<float>(count, 0.0f) };
		SurfaceLayer sand{ SurfaceLayerKind::Sand, std::vector<float>(count, 0.0f) };
		SurfaceLayer rock{ SurfaceLayerKind::Rock, std::vector<float>(count, 0.0f) };
		// the vega's red clay: the engine's path layer (smooth earth; a kind after Forest makes the layers a partition), tinted to #A9714B
		SurfaceLayer clay{ SurfaceLayerKind::Path, std::vector<float>(count, 0.0f) };
		int clayRing = -1;
		for (size_t k = 0; k < desc.Rings.size(); ++k) if (desc.Rings[k].Id == desc.ClayRing) clayRing = static_cast<int>(k);
		for (uint32_t j = 0; j < n; ++j)
			for (uint32_t i = 0; i < n; ++i)
			{
				const size_t c = static_cast<size_t>(j) * n + i;
				const glm::vec2 p = ground.SamplePosition(i, j);
				const float above = ground.At(i, j) - desc.SeaLevel;
				// the beach: low ground by the water, its upper edge wandering so the sand comes in tongues; all of the sea bed
				const float edge = desc.SandRise * (1.0f + 0.45f * Bumps(p.x, p.y, 5.0f, desc.Seed + 11u));
				const float s = 1.0f - Smooth(edge * 0.6f, edge, above);
				const float slope = 1.0f - ground.GetNormal(p.x, p.y).y;
				// limestone showing through: two scales of noise, so the patches are rounded, not the squares of one grid
				const float field = 0.5f + 0.5f * (0.65f * Bumps(p.x, p.y, 7.0f, desc.Seed + 23u) + 0.35f * Bumps(p.x + 3.1f, p.y - 1.7f, 2.9f, desc.Seed + 29u));
				const float patch = Smooth(1.0f - 1.6f * desc.RockPatches, 1.0f - desc.RockPatches, field);
				const float r = std::max(Smooth(desc.RockSlope * 0.7f, desc.RockSlope, slope), 0.85f * patch);
				// a partition: the weights sum to 1 (sand first, then rock out of what is left, dry grass the rest)
				// the clay ring's ground: red clay in broad patches, away from its old inner coast and its beach
				float mud = 0.0f;
				if (clayRing > 0)
				{
					const float angle = std::atan2(p.y, p.x), d = std::hypot(p.x, p.y);
					const float inner = CoastRadius(desc, desc.Rings[static_cast<size_t>(clayRing) - 1].Radius, angle);
					const float outer = CoastRadius(desc, desc.Rings[static_cast<size_t>(clayRing)].Radius, angle);
					const float band = Smooth(inner, inner + 3.0f, d) * (1.0f - Smooth(outer - 5.0f, outer - 2.0f, d));
					const float blot = 0.5f + 0.5f * (0.7f * Bumps(p.x, p.y, 9.0f, desc.Seed + 41u) + 0.3f * Bumps(p.x, p.y, 3.0f, desc.Seed + 43u));
					mud = band * Smooth(1.0f - desc.ClayShare - 0.15f, 1.0f - desc.ClayShare + 0.15f, blot);
				}
				sand.Weights[c] = s;
				rock.Weights[c] = (1.0f - s) * r * (1.0f - mud);
				clay.Weights[c] = (1.0f - s) * mud;
				dry.Weights[c] = (1.0f - s) * (1.0f - r) * (1.0f - mud);
			}
		return { std::move(dry), std::move(sand), std::move(rock), std::move(clay) };
	}

	IslandGround BuildIslandGround(const IslandDesc& desc, int emerged)
	{
		IslandGround g;
		const Heightmap ground = BuildIslandHeightmap(desc, emerged);
		g.Water.SetLake(BuildSea(desc, ground));
		HillParams recipe;
		recipe.Seed = desc.Seed;
		recipe.WaterLevel = desc.SeaLevel;
		g.TerrainPtr = Terrain::CreateFromHeightmap(ground, g.Water, recipe, TerrainStyle::Meadow);
		g.TerrainPtr->SetSurfaceLayers(BuildIslandLayers(desc, ground));
		if (!desc.Tint.empty())
		{
			auto tintOf = [&](const char* key) { const auto it = desc.Tint.find(key); return it == desc.Tint.end() ? glm::vec3(1.0f) : glm::vec3(it->second[0], it->second[1], it->second[2]); };
			const glm::vec3 sand = tintOf("sand"), dry = tintOf("dry"), rock = tintOf("rock"), clay = tintOf("clay");
			g.TerrainPtr->SetGroundTint([=](float, float, SurfaceLayerKind kind)
			{
				switch (kind)
				{
				case SurfaceLayerKind::Sand: return sand;
				case SurfaceLayerKind::Dry: return dry;
				case SurfaceLayerKind::Rock: return rock;
				case SurfaceLayerKind::Path: return clay;
				default: return glm::vec3(1.0f);
				}
			});
		}
		g.LandRadius = desc.Rings[static_cast<size_t>(std::clamp(emerged, 1, static_cast<int>(desc.Rings.size())) - 1)].Radius;
		return g;
	}
}
