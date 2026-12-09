// H6: the plan of a large world brought down to the ground in chunks (GB/World/Plan/PlanChunks.h). Two neighbours built apart share their
// border (no seam), a chunk is the same built twice or with any number of threads, the ground follows the plan (sea, rivers, lakes, biomes,
// deposits of the materials the plan holds), the streamer keeps what is near its foci and drops the rest, and an earthwork stays through a
// drop and a rebuild, the same on both sides of a border. CPU only. `GBWorldGenTests world_chunks --print` prints the timings.
#include "GB/Core/Jobs.h"
#include "GB/World/Biome.h"
#include "GB/World/Plan/PlanChunks.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
	}
}

int GBTest_world_chunks(int argc, char** argv)
{
	const bool print = argc > 1 && std::strcmp(argv[1], "--print") == 0;
	GB::WorldBiomeCatalog catalog;
	const std::string error = GB::LoadWorldBiomesFile(std::string(GB_ASSETS_DIR) + "/data/world/biomes.json", catalog);
	Check(error.empty(), "the biome catalogue loads");
	if (!error.empty()) return 1;
	GB::WorldPlanDesc desc;
	desc.Seed = 7;
	desc.Size = 40000.0f;
	GB::ScalePlanShapes(desc);
	const GB::WorldPlan plan = GB::BuildWorldPlan(desc, catalog);
	Check(plan.WaterLevel.size() == plan.Height.size(), "the plan keeps the level of its lakes");

	GB::ChunkDesc cd;
	const int side = GB::ChunksPerSide(plan, cd);
	Check(side == static_cast<int>(std::ceil(static_cast<float>(plan.N) * plan.Desc.Cell / cd.Size - 1e-4f)) && side >= 78, "the world is cut in chunks of the size asked");

	// An inland chunk by a river, if the plan has one, and its neighbour to the east and to the north.
	GB::ChunkKey key{ side / 2, side / 2 };
	for (uint32_t j = 0; j < plan.N; ++j)
		for (uint32_t i = 0; i < plan.N; ++i)
			if (plan.Water[plan.Index(i, j)] == static_cast<uint8_t>(GB::WorldWater::River) && plan.Height[plan.Index(i, j)] > 60.0f && plan.Coast[plan.Index(i, j)] > 3000.0f)
			{
				const GB::ChunkKey k = GB::ChunkKeyAt(plan, cd, plan.CellCentre(i, j));
				if (k.X > 0 && k.Z > 0 && k.X < side - 1 && k.Z < side - 1) { key = k; j = plan.N; break; }
			}
	GB::Jobs::SetThreads(1);
	const auto t0 = std::chrono::steady_clock::now();
	const GB::WorldChunk a = GB::BuildChunk(plan, cd, key);
	const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	const GB::WorldChunk east = GB::BuildChunk(plan, cd, { key.X + 1, key.Z });
	const GB::WorldChunk north = GB::BuildChunk(plan, cd, { key.X, key.Z + 1 });
	Check(a.Height.size() == static_cast<size_t>(cd.Samples) * cd.Samples && a.Spacing() == 4.0f, "a chunk has its samples, 4 m apart");
	bool seamless = true;
	const uint32_t last = cd.Samples - 1;
	for (uint32_t k = 0; k < cd.Samples; ++k)
	{
		seamless = seamless && a.Height[a.Index(last, k)] == east.Height[east.Index(0, k)] && a.Water[a.Index(last, k)] == east.Water[east.Index(0, k)];
		seamless = seamless && a.Height[a.Index(k, last)] == north.Height[north.Index(k, 0)] && a.Surface[a.Index(k, last)] == north.Surface[north.Index(k, 0)];
		seamless = seamless && a.Biome[a.Index(last, k)] == east.Biome[east.Index(0, k)];
	}
	Check(seamless, "two neighbours built apart share their border");
	Check(GB::ChunkHash(a) == GB::ChunkHash(GB::BuildChunk(plan, cd, key)), "a chunk is the same built twice");

	// The ground follows the plan: its mean height near the plan's over the same square, rivers where the plan has them, biomes on land.
	{
		double sum = 0.0, plansum = 0.0;
		int cells = 0;
		for (uint32_t j = 0; j < a.Samples; ++j)
			for (uint32_t i = 0; i < a.Samples; ++i) sum += a.Height[a.Index(i, j)];
		sum /= static_cast<double>(a.Height.size());
		for (uint32_t j = 0; j < plan.N; ++j)
			for (uint32_t i = 0; i < plan.N; ++i)
			{
				const glm::vec2 c = plan.CellCentre(i, j);
				if (c.x < a.Min.x || c.y < a.Min.y || c.x >= a.Min.x + a.Size || c.y >= a.Min.y + a.Size) continue;
				plansum += plan.Height[plan.Index(i, j)];
				++cells;
			}
		plansum /= std::max(1, cells);
		if (print) std::printf("chunk %d %d: mean %.1f m (plan %.1f m), %zu deposits, built in %.1f ms\n", key.X, key.Z, sum, plansum, a.Nodes.size(), ms);
		Check(cells > 0 && std::abs(sum - plansum) < 25.0 + 0.1 * std::abs(plansum), "the chunk's ground is near the plan's");
		size_t river = 0, landNoBiome = 0;
		for (size_t k = 0; k < a.Water.size(); ++k)
		{
			river += a.Water[k] == static_cast<uint8_t>(GB::WorldWater::River) ? 1 : 0;
			landNoBiome += (a.Water[k] == 0 && a.Biome[k] == GB::kNoBiome) ? 1 : 0;
			if (a.Water[k] == static_cast<uint8_t>(GB::WorldWater::River) && !(a.Surface[k] > a.Height[k])) river = 0;
		}
		Check(river > 20, "the river of the plan runs through its chunk, with water over its bed");
		Check(landNoBiome == 0, "every dry sample has a biome");
		bool nodesOk = true;
		for (const GB::ChunkNode& n : a.Nodes)
		{
			uint32_t i = 0, j = 0;
			nodesOk = nodesOk && n.Position.x >= a.Min.x && n.Position.y >= a.Min.y && n.Position.x < a.Min.x + a.Size && n.Position.y < a.Min.y + a.Size;
			nodesOk = nodesOk && plan.CellOf(n.Position.x, n.Position.y, i, j) && (plan.Materials[plan.Index(i, j)] & GB::MaterialBit(n.Material));
		}
		Check(nodesOk, "every deposit lies in its chunk, on a cell that holds its material");
	}
	// The sea: a chunk on the ocean is water at level 0.
	{
		bool found = false;
		for (uint32_t j = 0; j < plan.N && !found; j += 4)
			for (uint32_t i = 0; i < plan.N && !found; i += 4)
				if (plan.Height[plan.Index(i, j)] < -200.0f)
				{
					found = true;
					const GB::ChunkKey k = GB::ChunkKeyAt(plan, cd, plan.CellCentre(i, j));
					const GB::WorldChunk sea = GB::BuildChunk(plan, cd, k);
					const size_t mid = sea.Index(cd.Samples / 2, cd.Samples / 2);
					Check(sea.Water[mid] == static_cast<uint8_t>(GB::WorldWater::Ocean) && sea.Surface[mid] == 0.0f && sea.Height[mid] < 0.0f, "the sea is water at level 0");
				}
	}

	// The streamer: what is near a focus, the same with 1 or 4 threads; moving away drops it, coming back builds it the same.
	{
		GB::ChunkStreamConfig config;
		config.LoadRadius = 600.0f;
		config.DropRadius = 900.0f;
		config.MaxBuilds = 64;
		const glm::vec2 here = a.Min + a.Size * 0.5f;
		GB::Jobs::SetThreads(1);
		GB::ChunkStreamer one(plan, cd);
		const auto w1 = one.Update({ here }, config);
		GB::Jobs::SetThreads(4);
		GB::ChunkStreamer four(plan, cd);
		const auto t1 = std::chrono::steady_clock::now();
		const auto w4 = four.Update({ here }, config);
		const double ms4 = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
		if (print) std::printf("streamer: %zu chunks in %.1f ms with 4 threads, %.1f MB\n", w4.Built.size(), ms4, static_cast<double>(four.Bytes()) / 1048576.0);
		Check(!w1.Built.empty() && w1.Built.size() == w4.Built.size(), "the chunks near a focus are built");
		bool same = one.ResidentCount() == four.ResidentCount();
		for (const auto& [packed, chunk] : one.Chunks())
		{
			const GB::WorldChunk* other = four.Find(chunk.Key);
			same = same && other && GB::ChunkHash(*other) == GB::ChunkHash(chunk);
		}
		Check(same, "one thread or four build the same chunks");
		Check(one.Find(key) && GB::ChunkHash(*one.Find(key)) == GB::ChunkHash(a), "a streamed chunk is the chunk built alone");
		float h = 0.0f;
		Check(one.HeightAt(here, h) && std::abs(h - a.HeightAt(here.x, here.y)) < 1e-3f, "the streamer answers the height where it has the ground");
		Check(one.Update({ here }, config).Built.empty(), "a second update with the same focus builds nothing");
		const glm::vec2 near = here + glm::vec2(config.LoadRadius + 0.6f * cd.Size, 0.0f);
		const auto step = one.Update({ near }, config);
		Check(one.Find(key) != nullptr, "a chunk within the drop radius stays (no coming and going at the border)");
		const glm::vec2 far = here + glm::vec2(6000.0f, 0.0f);
		const auto away = one.Update({ far }, config);
		Check(!one.Find(key) && !away.Dropped.empty(), "far from every focus the chunk goes");
		// Two foci keep both places.
		one.Update({ far, here }, config);
		Check(one.Find(key) && one.At(far), "two foci keep the ground of both");
		GB::ChunkStreamConfig small = config;
		small.MaxResident = 4;
		one.Update({ far }, small);
		Check(one.ResidentCount() <= 4, "past the cap, the farthest chunks go");
		(void)step;
	}

	// An earthwork on a border: both chunks have it, the border still matches, and it is still there after the chunks go and come back.
	{
		GB::ChunkStreamConfig config;
		config.LoadRadius = 300.0f;
		config.DropRadius = 400.0f;
		GB::ChunkStreamer s(plan, cd);
		const glm::vec2 border = east.Min + glm::vec2(0.0f, 200.0f);
		s.Update({ border }, config);
		float before = 0.0f;
		Check(s.HeightAt(border, before), "the ground at the border is resident");
		s.Edit({ border, 12.0f, 3.0f });
		const GB::WorldChunk* w = s.Find(key);
		const GB::WorldChunk* e = s.Find({ key.X + 1, key.Z });
		Check(w && e && w->Edits == 1 && e->Edits == 1, "the edit reaches both chunks on its border");
		bool match = w && e;
		for (uint32_t k = 0; match && k < cd.Samples; ++k) match = w->Height[w->Index(last, k)] == e->Height[e->Index(0, k)];
		Check(match, "after the edit the border still matches");
		float after = 0.0f;
		s.HeightAt(border, after);
		Check(std::abs(after - before - 3.0f) < 0.05f, "the edit raises the ground as asked");
		s.Update({ border + glm::vec2(8000.0f, 0.0f) }, config);
		Check(!s.Find(key), "the edited chunk goes when nobody is near");
		s.Update({ border }, config);
		float again = 0.0f;
		Check(s.HeightAt(border, again) && again == after, "built again, it keeps the edit");
		const GB::Heightmap map = s.Stitch(border, 2000.0f, 201);
		Check(std::abs(map.GetHeight(border.x, border.y) - after) < 0.5f, "a stitched heightmap has the same ground (and the edit)");
	}

	// The ground of a local map cut from the plan: the chunks' samples, its lakes as masks, its rivers as polylines with water over the bed.
	{
		const glm::vec2 site = a.Min + 0.5f * a.Size;   // (the river chunk's middle)
		const auto t1 = std::chrono::steady_clock::now();
		const GB::PlanLocalGround g = GB::BuildPlanLocalGround(plan, catalog, site, 400.0f, 201);
		const double localMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
		Check(g.Height.GetResolution() == 201 && g.Height.GetSize() == 400.0f && g.Height.SamplePosition(100, 100) == glm::vec2(0.0f), "the local ground is centred on the site");
		bool same = true;
		for (uint32_t j = 0; j < 201 && same; j += 20)
			for (uint32_t i = 0; i < 201; i += 20)
				same = same && g.Height.At(i, j) == GB::ChunkGroundAt(plan, cd, site + g.Height.SamplePosition(i, j));
		Check(same, "the local ground is the chunks' ground");
		Check(g.Rivers > 0 && !g.Water.Rivers().empty(), "the river of the chunk is a river of the local map");
		int wet = 0, points = 0;
		for (const GB::RiverData* r : g.Water.Rivers())
			for (const glm::vec3& p : r->Points)
			{
				if (std::abs(p.x) > 190.0f || std::abs(p.z) > 190.0f) continue;
				++points;
				wet += g.Height.GetHeight(p.x, p.z) < p.y ? 1 : 0;
			}
		Check(points > 10 && wet * 10 >= points * 9, "the river's axis runs along its bed, under its water");
		bool masks = true;
		for (const GB::LakeBody* l : g.Water.Lakes()) masks = masks && !l->Mask.Empty() && l->Area > 0.0f;
		Check(masks, "every lake has its mask");
		bool biomes = g.LocalBiome.size() == g.Moisture.size() && g.LocalBiome.size() == 201u * 201u;
		for (uint8_t b : g.LocalBiome) biomes = biomes && b <= static_cast<uint8_t>(GB::Biome::Dunes);
		Check(biomes, "every sample has a local biome");
		const GB::PlanLocalGround again = GB::BuildPlanLocalGround(plan, catalog, site, 400.0f, 201);
		Check(std::memcmp(again.Height.Data(), g.Height.Data(), sizeof(float) * 201u * 201u) == 0 && again.Rivers == g.Rivers && again.LocalBiome == g.LocalBiome, "the same site, the same ground");
		if (print) std::printf("local ground 400 m, 201 samples: %.1f ms, %d lakes, %d rivers (%d points), sea %d\n", localMs, g.Lakes, g.Rivers, points, g.Sea ? 1 : 0);
	}

	GB::Jobs::SetThreads(0);
	if (failures == 0) std::printf("world_chunks: ok (chunk %d %d, %zu deposits)\n", key.X, key.Z, a.Nodes.size());
	return failures == 0 ? 0 : 1;
}
