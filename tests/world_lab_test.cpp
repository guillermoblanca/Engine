// The world laboratory (GB/Game/WorldLab.h): hundreds of abstract tribes on a large world's summary. The same seed gives the same history;
// every habitable biome with room gets its tribes; no camp stands in the water; the tribes live, eat and split; another seed is another
// history. CPU only, on a small world so it runs in a moment.
#include "GB/Game/WorldLab.h"
#include <cstdio>
#include <string>

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
	}
}

int GBTest_world_lab(int, char**)
{
	GB::WorldBiomeCatalog catalog;
	const std::string error = GB::LoadWorldBiomesFile(std::string(GB_ASSETS_DIR) + "/data/world/biomes.json", catalog);
	Check(error.empty(), "the biome catalogue loads");
	if (!error.empty()) return 1;

	GB::WorldPlanDesc desc;
	desc.Seed = 5;
	desc.Size = 80000.0f;
	desc.Cell = 512.0f;
	desc.RegionCells = 8;
	desc.ContinentScale = 50000.0f;
	desc.MountainScale = 15000.0f;
	const GB::WorldPlan plan = GB::BuildWorldPlan(desc, catalog);
	const GB::WorldSummary summary = GB::WorldSummary::Build(plan, catalog);

	GB::WorldLabParams params;
	params.Seed = 5;
	params.Tribes = 40;
	params.MinPerBiome = 2;
	params.MinBiomeArea = 40.0f;
	params.MinSpacing = 6000.0f;
	params.FissionAt = 40.0f;          // (so a few split within the run)
	GB::WorldLab a(summary, catalog, params), b(summary, catalog, params);
	Check(a.GridScale() == 2, "the tribes' grid is whole cells of the summary (2 x 512 m)");
	Check(a.AliveCount() == params.Tribes, "every tribe asked for is placed");

	int biomes = 0;
	for (const GB::LabBiomeRow& r : a.ByBiome())
	{
		biomes += r.Founded > 0 ? 1 : 0;
		const GB::WorldBiomeDef& d = catalog.Biomes[static_cast<size_t>(r.Biome)];
		if (d.Id == "glacier") Check(r.Founded == 0, "no tribe is founded on a glacier");
	}
	Check(biomes >= 4, "the tribes are spread over several biomes");

	a.RunYears(25.0f);
	b.RunYears(25.0f);
	Check(a.Hash() == b.Hash(), "the same seed gives the same history");
	Check(a.Steps() == b.Steps() && a.Years() > 24.9f, "the years asked are run");

	bool onLand = true, sane = true;
	int daughters = 0;
	for (const GB::LabTribe& t : a.Tribes())
	{
		daughters += t.Parent >= 0 ? 1 : 0;
		if (!t.Alive()) continue;
		onLand = onLand && a.GridAt(t.I, t.J).Land();
		sane = sane && t.Population >= params.DieBelow && t.Stores >= 0.0f && t.Satisfaction >= 0.0f && t.Satisfaction <= 1.0f;
	}
	Check(onLand, "no camp stands in the water");
	Check(sane, "people, stores and satisfaction stay in range");
	Check(a.People() > 0.5f * 40.0f * params.StartPopulation, "the tribes live on (more than half the people after 25 years)");
	Check(daughters > 0, "tribes that grow split");
	Check(a.YearsCsv().rfind("year,biome,tribes,people,satisfaction\n", 0) == 0, "the yearly record has its header");
	Check(a.ReportMarkdown().find("Por linaje") != std::string::npos, "the report has its table by lineage");

	GB::WorldLabParams other = params;
	other.Seed = 6;
	GB::WorldLab c(summary, catalog, other);
	c.RunYears(5.0f);
	GB::WorldLab d(summary, catalog, params);
	d.RunYears(5.0f);
	Check(c.Hash() != d.Hash(), "another seed gives another history");
	return failures == 0 ? 0 : 1;
}
