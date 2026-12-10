// A large world's plan as chunks of the generator's worlds (see PlanWorld.h).
#include "GB/Game/PlanWorld.h"
#include "GB/Game/SettleBridge.h"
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
		UsePlanGround(spec, plan, catalog);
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
