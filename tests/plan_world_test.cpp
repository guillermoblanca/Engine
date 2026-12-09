// Step 2 of docs/SIGUIENTES_PASOS.md (GB/Game/PlanWorld.h): each chunk of a plan made a world of the generator on the plan's ground. Two
// neighbouring chunks built apart share their border's heights (no seam where the editor draws them side by side), a chunk built twice is the
// same, a map to play on covers whole chunks, and the time of a chunk is measured. CPU only.
#include "GB/Game/PlanWorld.h"
#include "GB/World/Terrain.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
	}
}

int GBTest_plan_world(int, char**)
{
	using namespace GB;
	WorldBiomeCatalog catalog;
	Check(LoadWorldBiomesFile(std::string(GB_ASSETS_DIR) + "/data/world/biomes.json", catalog).empty(), "the biome catalogue loads");
	WorldPlanDesc pd;
	pd.Seed = 7;
	pd.Size = 64000.0f;
	ScalePlanShapes(pd);
	const WorldPlan plan = BuildWorldPlan(pd, catalog);
	const ChunkDesc chunks;

	// two neighbours on land (the bench's temperate site) and one on the coast
	const ChunkKey a = ChunkKeyAt(plan, chunks, { 11648.0f, -1920.0f });
	const ChunkKey b{ a.X + 1, a.Z };
	const auto t0 = std::chrono::steady_clock::now();
	const GeneratedWorld wa = BuildPlanChunkWorld(plan, catalog, chunks, a);
	const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	const GeneratedWorld wb = BuildPlanChunkWorld(plan, catalog, chunks, b);
	std::fprintf(stderr, "  chunk %d %d: %.0f ms, %zu trees, %zu rocks, type %s\n", a.X, a.Z, ms, wa.Trees.size(), wa.Rocks.size(), WorldTypeName(wa.Desc.Type));
	Check(wa.TerrainRef && wb.TerrainRef, "a chunk's world has its terrain");
	if (wa.TerrainRef && wb.TerrainRef)
	{
		const float half = 0.5f * chunks.Size;
		float worst = 0.0f;
		for (int k = 0; k <= 128; ++k)
		{
			const float z = -half + static_cast<float>(k) * chunks.Size / 128.0f;
			worst = std::max(worst, std::abs(wa.TerrainRef->GetHeight(half - 0.01f, z) - wb.TerrainRef->GetHeight(-half + 0.01f, z)));
		}
		std::fprintf(stderr, "  border between %d %d and %d %d: worst step %.3f m\n", a.X, a.Z, b.X, b.Z, static_cast<double>(worst));
		Check(worst < 0.05f, "two neighbours share their border's heights");
		// and both are the plan's own ground (ChunkGroundAt at the same point)
		const glm::vec2 centre = ChunkCentre(plan, chunks, a);
		const float plain = ChunkGroundAt(plan, chunks, centre + glm::vec2(100.0f, -60.0f));
		Check(std::abs(wa.TerrainRef->GetHeight(100.0f, -60.0f) - plain) < 0.5f, "a chunk's ground is the plan's");
	}
	const GeneratedWorld again = BuildPlanChunkWorld(plan, catalog, chunks, a);
	Check(again.Trees.size() == wa.Trees.size() && again.TerrainRef && wa.TerrainRef && again.TerrainRef->GetHeight(31.0f, 17.0f) == wa.TerrainRef->GetHeight(31.0f, 17.0f),
		"a chunk built twice is the same");

	// a map to play on: whole chunks, round the point
	const PlaySite one = PlaySiteAt(plan, chunks, { 11648.0f, -1920.0f }, 1);
	Check(one.Chunks == 1 && one.Size == chunks.Size && one.First == a && one.Covers(a) && !one.Covers(b), "a one-chunk map is the chunk under the point");
	Check(glm::length(one.Site - ChunkCentre(plan, chunks, a)) < 1e-3f, "centred on it");
	const PlaySite two = PlaySiteAt(plan, chunks, { 11648.0f, -1920.0f }, 2);
	Check(two.Size == 2.0f * chunks.Size && two.Covers(two.First) && two.Covers({ two.First.X + 1, two.First.Z + 1 }) && !two.Covers({ two.First.X + 2, two.First.Z }),
		"a two-chunk map covers four chunks");

	if (failures) std::fprintf(stderr, "%d check(s) failed\n", failures);
	else std::printf("plan world: ok\n");
	return failures ? 1 : 0;
}
