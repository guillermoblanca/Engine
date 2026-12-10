// A large world's plan as chunks of the generator's worlds (see PlanWorld.h).
#include "GB/Game/PlanWorld.h"
#include "GB/Game/SettleBridge.h"
#include "GB/World/Biome.h"
#include "GB/World/TerrainNoise.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	glm::vec2 ChunkCentre(const WorldPlan& plan, const ChunkDesc& desc, ChunkKey key)
	{
		return plan.Min + (glm::vec2(static_cast<float>(key.X), static_cast<float>(key.Z)) + 0.5f) * desc.Size;
	}

	WorldDesc PlanChunkDesc(const WorldPlan& plan, const WorldBiomeCatalog& catalog, const ChunkDesc& chunks, ChunkKey key, const PlanWorldDesc& desc)
	{
		const glm::vec2 site = ChunkCentre(plan, chunks, key);
		LocalWorldSpec spec = LocalWorldFor(plan, catalog, site, chunks.Size, 1);
		const WorldDesc fresh;   // (a default map's budgets, scaled by UsePlanGround to the chunk's woods)
		spec.Desc.TreeBudget = fresh.TreeBudget;
		spec.Desc.RockBudget = fresh.RockBudget;
		spec.Desc.Resolution = std::max(desc.Resolution, 17u);
		spec.Desc.Tiles = 1;
		const glm::vec2 half(0.5f * chunks.Size);
		UsePlanGround(spec, plan, catalog, desc.Villages && desc.Villages->Touches(site - half, site + half) ? desc.Villages.get() : nullptr);
		WorldDesc d = spec.Desc;
		d.Size = chunks.Size;
		d.TreeBudget = std::max(0, static_cast<int>(std::lround(static_cast<float>(d.TreeBudget) * desc.TreeShare)));
		d.MeshDetail = desc.MeshDetail;
		return d;
	}

	GeneratedWorld BuildPlanChunkWorld(const WorldPlan& plan, const WorldBiomeCatalog& catalog, const ChunkDesc& chunks, ChunkKey key, const PlanWorldDesc& desc)
	{
		GeneratedWorld w = WorldGenerator::GenerateData(PlanChunkDesc(plan, catalog, chunks, key, desc));
		for (size_t i = 0; i < w.RockRecipes.size(); ++i) w.RockRecipes[i].Seed = plan.Desc.Seed * 31u + static_cast<uint32_t>(i) + 1u;
		if (w.TerrainPtr)   // (before its render data is made)
		{
			w.TerrainPtr->SetSurfaceMapLimit(desc.SurfaceMap);
			w.TerrainPtr->SetSkirt(desc.Skirt);
		}
		return w;
	}

	bool PlanVillageGround::Touches(glm::vec2 min, glm::vec2 max) const
	{
		auto near = [&](glm::vec2 c, float r) { return glm::length(c - glm::clamp(c, min, max)) < r; };
		for (const Clearing& c : Clearings) if (near(c.Centre, c.Radius + c.Edge)) return true;
		for (const auto& f : Fields) for (const glm::vec2& q : f) if (near(q, 8.0f)) return true;
		for (const Track& t : Tracks) if (near(t.A, t.Width + 8.0f) || near(t.B, t.Width + 8.0f)) return true;
		for (const Yard& y : Yards) if (near(y.Centre, y.Radius + 4.0f)) return true;
		return false;
	}

	namespace
	{
		bool InQuad(const std::array<glm::vec2, 4>& q, glm::vec2 p, float margin)
		{
			float area = 0.0f;
			for (size_t k = 0; k < 4; ++k) area += q[k].x * q[(k + 1) % 4].y - q[(k + 1) % 4].x * q[k].y;
			const float sign = area < 0.0f ? -1.0f : 1.0f;
			for (size_t k = 0; k < 4; ++k)
			{
				const glm::vec2 a = q[k], e = q[(k + 1) % 4] - a;
				const float len = glm::length(e);
				if (len > 1e-4f && sign * (e.x * (p.y - a.y) - e.y * (p.x - a.x)) / len < -margin) return false;
			}
			return true;
		}
	}

	void ApplyVillageGround(PlanLocalGround& g, const PlanVillageGround& v)
	{
		const uint32_t n = g.Height.GetResolution();
		const size_t count = static_cast<size_t>(n) * n;
		const float sp = g.Height.GetSpacing();
		for (uint32_t j = 0; j < n; ++j)
			for (uint32_t i = 0; i < n; ++i)
			{
				const size_t k = g.Index(i, j);
				const glm::vec2 p = g.Site + g.Height.SamplePosition(i, j);
				bool clear = false;
				for (const auto& c : v.Clearings)
				{
					const float t = (glm::length(p - c.Centre) - c.Radius) / std::max(c.Edge, 1.0f);
					// (ragged: groves reach in and glades out, over some 60 m)
					clear = clear || t < 0.0f || (t < 1.0f && TerrainNoise::Fbm(p.x / 60.0f, p.y / 60.0f, 3, 4111u) > 0.25f + 0.6f * t);
				}
				bool field = false;
				for (size_t f = 0; f < v.Fields.size() && !field; ++f) field = InQuad(v.Fields[f], p, sp);
				if (clear && !field)   // (grazed: patches of dry grass in the pasture round the village)
					g.Dryness[k] = std::max(g.Dryness[k], 0.55f * std::clamp((TerrainNoise::Fbm(p.x / 28.0f, p.y / 28.0f, 3, 5113u) - 0.42f) * 3.0f, 0.0f, 1.0f));
				clear = clear || field;
				bool bare = field;   // (no lone tree either: the clearing's heart, a field, a yard or a track)
				for (const auto& c : v.Clearings) bare = bare || glm::length(p - c.Centre) < c.Radius;
				if (clear)
				{
					if (g.LocalBiome[k] == static_cast<uint8_t>(Biome::Forest)) g.LocalBiome[k] = static_cast<uint8_t>(Biome::Meadow);
					g.Moisture[k] = std::min(g.Moisture[k], g.ForestThreshold - 0.08f);
				}
				float trod = 0.0f;
				for (const auto& y : v.Yards)
				{
					const float d = glm::length(p - y.Centre);
					if (d < y.Radius) trod = std::max(trod, y.Trodden * (1.0f - d / y.Radius) * (0.6f + 0.8f * TerrainNoise::Fbm(p.x / 9.0f, p.y / 9.0f, 2, 977u)));
				}
				for (const auto& t : v.Tracks)
				{
					const glm::vec2 e = t.B - t.A;
					const float s = std::clamp(glm::dot(p - t.A, e) / std::max(glm::dot(e, e), 1e-4f), 0.0f, 1.0f);
					const float d = glm::length(p - (t.A + e * s));
					if (d < t.Width) trod = std::max(trod, 1.0f - std::max(0.0f, d - 0.5f * t.Width) / (0.5f * t.Width));
				}
				if (bare || trod > 0.05f)
				{
					if (g.Cleared.empty()) g.Cleared.assign(count, 0);
					g.Cleared[k] = 1;
				}
				if (trod > 0.0f)
				{
					if (g.Trodden.empty()) g.Trodden.assign(count, 0.0f);
					g.Trodden[k] = std::max(g.Trodden[k], std::min(trod, 1.0f));
				}
			}
		// the share of the land that is forest, again (UsePlanGround counts the trees by it)
		size_t land = 0, forest = 0;
		for (size_t k = 0; k < count; ++k)
		{
			const Biome b = static_cast<Biome>(g.LocalBiome[k]);
			if (b == Biome::Water) continue;
			++land;
			forest += b == Biome::Forest ? 1 : 0;
		}
		g.ForestShare = land > 0 ? static_cast<float>(forest) / static_cast<float>(land) : 0.0f;
	}

	PlaySite PlaySiteAt(const WorldPlan& plan, const ChunkDesc& desc, glm::vec2 at, int chunks)
	{
		PlaySite s;
		s.Chunks = std::clamp(chunks, 1, 4);
		const glm::vec2 c = (at - plan.Min) / desc.Size;
		// odd: centred on the chunk under the point; even: on the chunks' corner nearest it
		const float half = 0.5f * static_cast<float>(s.Chunks);
		const glm::vec2 lo = s.Chunks % 2 ? glm::floor(c) - glm::floor(glm::vec2(half)) : glm::round(c) - glm::vec2(half);
		s.First = { static_cast<int32_t>(lo.x), static_cast<int32_t>(lo.y) };
		s.Size = desc.Size * static_cast<float>(s.Chunks);
		s.Site = plan.Min + (lo + glm::vec2(half)) * desc.Size;
		return s;
	}
}
