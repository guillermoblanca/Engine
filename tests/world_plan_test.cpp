// The plan of a large world and its regional summary (GB/World/Plan/): the same seed gives the same plan, the land share asked, rivers that
// reach the sea, colder heights and a colder north, every land cell with a biome, and regions that are the same built alone or together.
// CPU only. `GBWorldGenTests world_plan --print [km] [seed]` prints the shares of the biomes.
#include "GB/World/Plan/RegionSummary.h"
#include "GB/World/Plan/WorldPlanImage.h"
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

int GBTest_world_plan(int argc, char** argv)
{
	GB::WorldBiomeCatalog catalog;
	const std::string error = GB::LoadWorldBiomesFile(std::string(GB_ASSETS_DIR) + "/data/world/biomes.json", catalog);
	Check(error.empty(), "the biome catalogue loads");
	if (!error.empty()) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
	Check(catalog.Find("taiga") >= 0 && catalog.Find("wetland") >= 0, "the catalogue has taiga and wetland");

	GB::WorldBiomeCatalog bad;
	Check(!GB::LoadWorldBiomes(R"({"biomes":[{"id":"a","envelope":{"heat":[0,1,2,3]},"yields":{"plants":[0,0,0,0],"game":[0,0,0,0]}}]})", bad).empty(),
		"an unknown envelope variable is refused");
	Check(!GB::LoadWorldBiomes(R"({"biomes":[{"id":"a","envelope":{"slope":[3,1,2,0]},"yields":{"plants":[0,0,0,0],"game":[0,0,0,0]}}]})", bad).empty(),
		"an envelope that does not rise is refused");

	GB::WorldPlanDesc desc;
	desc.Seed = 7;
	desc.Size = 96000.0f;
	desc.Cell = 512.0f;
	desc.RegionCells = 8;
	desc.ContinentScale = 60000.0f;
	bool print = false;
	std::string ppm;
	for (int a = 1; a < argc; ++a)
		if (!std::strncmp(argv[a], "--ppm=", 6)) ppm = argv[a] + 6;
		else if (!std::strcmp(argv[a], "--print"))
		{
			print = true;
			if (a + 1 < argc && argv[a + 1][0] != '-') { desc.Size = static_cast<float>(std::atof(argv[a + 1])) * 1000.0f; desc.Cell = 256.0f; desc.RegionCells = 16; desc.ContinentScale = 80000.0f; }
			if (a + 2 < argc && argv[a + 2][0] != '-') desc.Seed = static_cast<uint32_t>(std::atoi(argv[a + 2]));
		}

	const GB::WorldPlan plan = GB::BuildWorldPlan(desc, catalog);
	const GB::WorldPlan again = GB::BuildWorldPlan(desc, catalog);
	Check(GB::WorldPlanHash(plan) == GB::WorldPlanHash(again), "the same seed gives the same plan");
	GB::WorldPlanDesc other = desc;
	other.Seed = 8;
	Check(GB::WorldPlanHash(GB::BuildWorldPlan(other, catalog)) != GB::WorldPlanHash(plan), "another seed gives another plan");

	const size_t count = static_cast<size_t>(plan.N) * plan.N;
	size_t landCells = 0, rivers = 0, lakes = 0, mouths = 0, unclassified = 0;
	for (uint32_t j = 0; j < plan.N; ++j)
		for (uint32_t i = 0; i < plan.N; ++i)
		{
			const size_t k = plan.Index(i, j);
			const auto w = static_cast<GB::WorldWater>(plan.Water[k]);
			if (w == GB::WorldWater::Ocean) continue;
			++landCells;
			lakes += w == GB::WorldWater::Lake ? 1 : 0;
			if (w != GB::WorldWater::River) { unclassified += (w == GB::WorldWater::None && plan.Biome[k] == GB::kNoBiome) ? 1 : 0; continue; }
			++rivers;
			bool sea = false;
			for (int d = 0; d < 4; ++d)
			{
				const int ii = static_cast<int>(i) + (d == 0) - (d == 1), jj = static_cast<int>(j) + (d == 2) - (d == 3);
				if (ii >= 0 && jj >= 0 && ii < static_cast<int>(plan.N) && jj < static_cast<int>(plan.N))
					sea = sea || plan.Water[plan.Index(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj))] == static_cast<uint8_t>(GB::WorldWater::Ocean);
			}
			mouths += sea ? 1 : 0;
		}
	const float share = static_cast<float>(landCells) / static_cast<float>(count);
	Check(std::abs(share - desc.LandShare) < 0.05f, "the land share asked");
	Check(rivers > 0 && mouths > 0, "there are rivers and they reach the sea");
	Check(unclassified == 0, "every land cell has a biome");

	// colder up high and toward the north (-z)
	double hiT = 0, loT = 0; int hi = 0, lo = 0;
	double northT = 0, southT = 0;
	for (uint32_t j = 0; j < plan.N; ++j)
		for (uint32_t i = 0; i < plan.N; ++i)
		{
			const size_t k = plan.Index(i, j);
			if (j < plan.N / 4) northT += plan.Temperature[k];
			if (j >= plan.N - plan.N / 4) southT += plan.Temperature[k];
			if (plan.Height[k] <= 0.0f || j < plan.N / 3 || j > 2 * plan.N / 3) continue;
			if (plan.Height[k] > 1200.0f) { hiT += plan.Temperature[k]; ++hi; }
			else if (plan.Height[k] < 300.0f) { loT += plan.Temperature[k]; ++lo; }
		}
	Check(northT < southT, "the north is colder");
	Check(hi == 0 || lo == 0 || hiT / hi < loT / lo - 3.0, "the heights are colder");

	// the regional summary: a region alone is the region in the whole
	const GB::WorldSummary summary = GB::WorldSummary::Build(plan, catalog);
	const GB::WorldSummary summary2 = GB::WorldSummary::Build(plan, catalog);
	Check(summary.Hash() == summary2.Hash(), "the same summary every time");
	bool same = true;
	for (const GB::RegionKey key : { GB::RegionKey{ 0, 0 }, GB::RegionKey{ 3, 5 }, GB::RegionKey{ static_cast<int32_t>(summary.Regions()) - 1, 2 } })
	{
		const GB::PlanRegionSummary alone = GB::BuildRegionSummary(plan, catalog, key);
		const GB::PlanRegionSummary& inWorld = summary.Region(key);
		same = same && alone.Cells.size() == inWorld.Cells.size() &&
			std::memcmp(alone.Cells.data(), inWorld.Cells.data(), alone.Cells.size() * sizeof(GB::SummaryCell)) == 0;
	}
	Check(same, "a region built alone is the region built with the rest");
	bool waterNotLand = true, nonNegative = true, someFood = false;
	for (uint32_t j = 0; j < summary.N(); ++j)
		for (uint32_t i = 0; i < summary.N(); ++i)
		{
			const GB::SummaryCell& c = summary.At(i, j);
			if (c.Water == GB::WorldWater::Ocean || c.Water == GB::WorldWater::Lake) waterNotLand = waterNotLand && !c.Land();
			for (const auto& r : c.Yield)
				for (const float v : r) nonNegative = nonNegative && v >= 0.0f;
			someFood = someFood || c.MeanFood() > 0.0f;
		}
	Check(waterNotLand, "sea and lakes cannot be crossed on foot");
	Check(nonNegative && someFood, "the yields are >= 0 and some land gives food");

	if (print)
	{
		std::printf("world %.0f km, %u cells a side, land %.1f%%, river cells %zu, lake cells %zu, summary %.1f MB\n", desc.Size / 1000.0f, plan.N,
			100.0f * share, rivers, lakes, static_cast<double>(summary.Bytes()) / 1048576.0);
		const std::vector<float> areas = plan.BiomeAreas(catalog.Biomes.size());
		float land = 0.0f;
		for (const float a : areas) land += a;
		for (size_t b = 0; b < areas.size(); ++b)
			std::printf("  %-18s %8.0f km2  %5.1f%%\n", catalog.Biomes[b].Id.c_str(), areas[b], land > 0 ? 100.0f * areas[b] / land : 0.0f);
	}
	if (!ppm.empty()) Check(GB::WritePpm(GB::RenderWorldPlan(plan, catalog), ppm), "the map is written");
	return failures == 0 ? 0 : 1;
}
