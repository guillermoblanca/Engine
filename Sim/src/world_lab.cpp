// GBSim --world-lab: hundreds of abstract tribes on the plan of a large world (GB/Game/WorldLab.h), with no window and no chunks.
//
//   GBSim --world-lab --seed=7 --world-km=256 --tribes=300 --years=100 --out=lab [--min-per-biome=8] [--cell=256] [--biomes=assets/data/world/biomes.json]
//
// Writes into --out: report.md (the plan's biomes and how the tribes fared in each one), years.csv (year, biome, tribes, people, satisfaction),
// map_start.ppm and map_end.ppm (the biomes, the water and the tribes' camps; tools/world_lab_png.py turns them into PNG).
#include "GB/Game/WorldLab.h"
#include "GB/World/Plan/WorldPlanImage.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

namespace
{
	bool Arg(const char* a, const char* name, std::string& value)
	{
		const size_t n = std::strlen(name);
		if (std::strncmp(a, name, n) != 0 || a[n] != '=') return false;
		value = a + n + 1;
		return true;
	}

	double Seconds(std::chrono::steady_clock::time_point since)
	{
		return std::chrono::duration<double>(std::chrono::steady_clock::now() - since).count();
	}

	void Map(const GB::WorldPlan& plan, const GB::WorldBiomeCatalog& catalog, const GB::WorldLab& lab, const std::string& path)
	{
		const uint32_t step = plan.N > 1200 ? 2u : 1u;
		GB::Image img = GB::RenderWorldPlan(plan, catalog, step);
		for (const GB::LabTribe& t : lab.Tribes())
		{
			if (!t.Alive()) continue;
			const float r = 1.5f + 0.35f * std::sqrt(t.Population) / static_cast<float>(step);
			const bool hungry = t.Satisfaction < 0.8f;
			const float scale = static_cast<float>(lab.GridScale()) / static_cast<float>(step);
			GB::DrawDisc(img, (static_cast<float>(t.I) + 0.5f) * scale, (static_cast<float>(t.J) + 0.5f) * scale, r,
				255, hungry ? 90 : 255, hungry ? 60 : 255);
		}
		if (!GB::WritePpm(img, path)) std::fprintf(stderr, "cannot write %s\n", path.c_str());
	}
}

int RunWorldLab(int argc, char** argv)
{
	GB::WorldPlanDesc desc;
	GB::WorldLabParams params;
	float years = 100.0f;
	bool trace = false;
	std::string out = "world_lab", biomes = std::string(GB_ASSETS_DIR) + "/data/world/biomes.json";
	for (int i = 1; i < argc; ++i)
	{
		std::string v;
		if (!std::strcmp(argv[i], "--world-lab")) continue;
		else if (Arg(argv[i], "--seed", v)) { desc.Seed = static_cast<uint32_t>(std::strtoul(v.c_str(), nullptr, 10)); params.Seed = desc.Seed; }
		else if (Arg(argv[i], "--world-km", v)) desc.Size = static_cast<float>(std::atof(v.c_str())) * 1000.0f;
		else if (Arg(argv[i], "--cell", v)) desc.Cell = static_cast<float>(std::atof(v.c_str()));
		else if (Arg(argv[i], "--tribes", v)) params.Tribes = std::max(1, std::atoi(v.c_str()));
		else if (Arg(argv[i], "--min-per-biome", v)) params.MinPerBiome = std::max(0, std::atoi(v.c_str()));
		else if (Arg(argv[i], "--years", v)) years = static_cast<float>(std::atof(v.c_str()));
		else if (Arg(argv[i], "--out", v)) out = v;
		else if (!std::strcmp(argv[i], "--trace")) trace = true;   // a line every step: season, tribes, people, satisfaction
		else if (Arg(argv[i], "--biomes", v)) biomes = v;
		else
		{
			std::fprintf(stderr, "unknown argument '%s'\nusage: GBSim --world-lab --seed=N --world-km=256 --tribes=300 --years=100 --out=dir [--min-per-biome=8] [--cell=256] [--biomes=file]\n", argv[i]);
			return 2;
		}
	}
	// a smaller world keeps the shapes of the large one: the continents and ranges scale with it
	const float scale = desc.Size / 256000.0f;
	desc.ContinentScale *= std::clamp(scale, 0.35f, 1.0f);
	desc.MountainScale *= std::clamp(scale, 0.5f, 1.0f);

	GB::WorldBiomeCatalog catalog;
	if (const std::string error = GB::LoadWorldBiomesFile(biomes, catalog); !error.empty()) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
	std::error_code ec;
	std::filesystem::create_directories(out, ec);

	auto t0 = std::chrono::steady_clock::now();
	const GB::WorldPlan plan = GB::BuildWorldPlan(desc, catalog);
	const double tPlan = Seconds(t0);
	t0 = std::chrono::steady_clock::now();
	const GB::WorldSummary summary = GB::WorldSummary::Build(plan, catalog);
	const double tSummary = Seconds(t0);
	std::printf("plan %.1f s, summary %.1f s (%.0f MB, %u regions a side)\n", tPlan, tSummary, static_cast<double>(summary.Bytes()) / 1048576.0, summary.Regions());

	GB::WorldLab lab(summary, catalog, params);
	Map(plan, catalog, lab, out + "/map_start.ppm");
	std::printf("%d tribes placed, %.0f people\n", lab.AliveCount(), lab.People());
	t0 = std::chrono::steady_clock::now();
	const int total = static_cast<int>(std::ceil(years));
	for (int y = 0; y < total; ++y)
	{
		if (trace)
		{
			const int steps = static_cast<int>(std::ceil(365.0f / static_cast<float>(params.StepDays)));
			for (int s = 0; s < steps; ++s)
			{
				lab.Step();
				std::printf("  %6.2f season %d: %5d tribes, %8.0f people, satisfaction %.3f\n", lab.Years(), lab.Season(), lab.AliveCount(), lab.People(), lab.MeanSatisfaction());
			}
		}
		else lab.RunYears(1.0f);
		if ((y + 1) % 10 == 0 || y + 1 == total)
			std::printf("year %3d: %5d tribes, %8.0f people (%.1f s: regrow %.1f, gather %.1f, meet %.1f, move %.1f)\n", y + 1, lab.AliveCount(), lab.People(),
				Seconds(t0), lab.Times().Regrow, lab.Times().Gather, lab.Times().Meet, lab.Times().Move);
	}
	Map(plan, catalog, lab, out + "/map_end.ppm");

	std::string report = lab.ReportMarkdown();
	report += "\n## Biomas del plan\n\n| Bioma | Área km² | % de la tierra | Referencia |\n|---|---:|---:|---|\n";
	const std::vector<float> areas = plan.BiomeAreas(catalog.Biomes.size());
	float land = 0.0f;
	for (const float a : areas) land += a;
	char line[256];
	for (size_t b = 0; b < areas.size(); ++b)
	{
		std::snprintf(line, sizeof line, "| %s | %.0f | %.1f | %s |\n", catalog.Biomes[b].Name.c_str(), areas[b], land > 0 ? 100.0f * areas[b] / land : 0.0f,
			catalog.Biomes[b].Reference.empty() ? "(ninguna aún)" : catalog.Biomes[b].Reference.c_str());
		report += line;
	}
	std::snprintf(line, sizeof line, "\nSemilla %u. Plan %.1f s, resumen %.1f s, simulación %.1f s. Huella %016llx.\n", desc.Seed, tPlan, tSummary, Seconds(t0),
		static_cast<unsigned long long>(lab.Hash()));
	report += line;
	std::ofstream(out + "/report.md", std::ios::binary) << report;
	std::ofstream(out + "/years.csv", std::ios::binary) << lab.YearsCsv();
	std::printf("%s\n", report.c_str());
	return 0;
}
