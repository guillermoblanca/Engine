// GBSim: the simulation with no window (CPU only), for runs left working on their own and for sweeps (docs/DATOS_INDIVIDUO.md, section 5).
//
//   GBSim --seed=7 --years=2 --stop=clan_dead --stop=stagnant:6 --clans=3 ...   (a year of age is 4 simulated days; --days=N instead of --years=N)
//   GBSim --seed=7 --days=30 --clans=3 --members=6 --biome=temperate --telemetry=run.db [--every=60] [--combat] [--hostile] [--years=Y] [--stop=clan_dead|extinct|stagnant:D] [--profile=x] [--note=text] [--pack=id] [--know=tech,tech]
//   GBSim --graph=assets/data/terrain_graphs/highland_valley_settle.json --seed=5 --days=3 --clans=3 --members=6 ...   (T118: a world made by a terrain graph,
//         3000 m and 1025 samples with 40000 trees and 900 rocks unless --size, --resolution, --trees, --rocks say otherwise: the editor's valley;
//         and as the editor's `village` there, the wild nodes over the whole map (PlanWorldNature at the pack's abundance, as `resources world`; T399);
//         --patches: the old start instead, no wild nodes but a patch of resources by each starting camp (`village ... patches`)
//   GBSim --graph=... --party=4 --no-well ...   (T402: GB.exe's nomad start, `village ... nowell`: no starting clan gets a well, they drink at the shore)
//   GBSim --graph=... --seed=9 --clans=3 --start-only   (D55: the `start:` line of each camp and the seed's viability, StartViability with the
//         thresholds of assets/data/presets.json "viability", then quit; without --start-only the lines are printed before the run)
//   GBSim --world-lab --seed=7 --world-km=256 --tribes=300 --years=100 --out=lab   (hundreds of abstract tribes on a large world's plan: world_lab.cpp)
//   GBSim --nomads --seed=7 --world-km=64 --bands=8 --years=3 --out=nomads [--orders=file]   (the nomad phase: nomads.cpp)
//   GBSim ... --director="2:omen eclipse all" --director="3.5:status"   (T195: an order of the god's director at that day, repeatable; its reply is printed)
//
// Writes one SQLite file with the telemetry of the run. Ctrl+C stops it cleanly: the file is closed and passes the integrity check.
#include "GB/Game/GameContent.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Game/SettleBridge.h"
#include "GB/World/Plan/PlanChunks.h"
#include "GB/World/Plan/WorldPlanImage.h"
#include "GB/Core/Jobs.h"
#include "GB/Game/SimQA.h"
#include "GB/Game/StartSites.h"
#include "GB/Game/GroundFootprint.h"
#include "GB/Game/SocietyMetrics.h"
#include "GB/Game/StoreLayout.h"
#include "GB/Game/Trails.h"
#include "GB/Game/VillageLayout.h"
#include "GB/Game/SettlementPlanner.h"
#include "GB/Game/MaterialAges.h"
#include "GB/Game/TechTiers.h"
#include "GB/Game/TechVerbs.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/ClanStores.h"
#include "GB/Game/FarmZones.h"
#include "GB/Game/MealLog.h"
#include "GB/Game/WorldAlerts.h"
#include "GB/Game/WorkReach.h"
#include "GB/Gameplay/ContentPack.h"
#include "GB/Gameplay/Items.h"
#include "GB/Gameplay/Ecology.h"
#include "GB/Gameplay/Interactives.h"
#include "GB/Gameplay/ShippedContent.h"
#include "GB/Gameplay/WorldResources.h"
#include "GB/Gameplay/GameplayWorld.h"
#include "GB/Gameplay/AbilitySystemComponent.h"
#include "GB/Log.h"
#include "GB/Telemetry/TelemetrySink.h"
#include "GB/World/WorldGen.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <memory>
#include <string>

namespace
{
	std::atomic<bool> g_Stop{ false };
	void OnSignal(int) { g_Stop = true; }

	// The flora and resources of the world by kind ("wild berry bush 55" -> "wild berry bush"): how many nodes, how many are empty, what is left.
	void WriteWorld(const GB::SimRun& run, GB::TelemetrySink& sink, double t)
	{
		const GB::SimView view = run.View();
		if (!view.Gameplay) return;
		struct Sum { int Count = 0, Empty = 0; double Amount = 0.0; };
		std::map<std::string, Sum> kinds;
		for (const std::string& name : view.Gameplay->Names())
		{
			const GB::AbilitySystemComponent* a = view.Gameplay->Find(name);
			if (!a || !a->HasTag("Resource.Node")) continue;
			std::string kind = name;
			while (!kind.empty() && (std::isdigit(static_cast<unsigned char>(kind.back())) || kind.back() == ' ')) kind.pop_back();
			const float amount = a->Attributes().Has("Amount") ? a->Attribute("Amount") : 0.0f;
			Sum& s = kinds[kind];
			++s.Count;
			s.Amount += static_cast<double>(amount);
			if (amount <= 0.0f) ++s.Empty;
		}
		for (const auto& [kind, s] : kinds)
		{
			GB::TelemetryWorldNodes row;
			row.Time = t;
			row.Kind = kind;
			row.Count = s.Count;
			row.Empty = s.Empty;
			row.Amount = s.Amount;
			sink.WorldNodes(row);
		}
	}

	// Alive members of every clan (a run of one clan is its Brain()).
	std::vector<int> AliveByClan(const GB::SimRun& run)
	{
		std::vector<int> out;
		auto count = [](const GB::Tribe& t) { int n = 0; for (const GB::TribeMember& m : t.Members()) if (!m.Dead) ++n; return n; };
		if (run.Clans().Count() > 1) for (const auto& c : run.Clans().All()) out.push_back(count(*c->Folk));
		else out.push_back(count(run.Brain()));
		return out;
	}

	// The content the Editor loads (assets/data/era1.pack.json: every file, one tree, no eras), so the clans of a run know the buildings and the technologies:
	// without it they build nothing. The sections go over the same objects the Editor uses (EditorApp.cpp), and the pack must outlive the run.
	struct EraContent
	{
		GB::ItemLibrary Items;
		GB::RecipeBook Recipes;
		std::map<std::string, GB::ResourceNodeDef> Nodes;
		GB::TribeConfig Config;
		GB::TechTree Techs;
		std::map<std::string, GB::BuildingDef> Buildings;
		GB::CombatRules Combat;
		GB::DiplomacyRules Diplomacy = GB::DefaultDiplomacyRules();
		std::map<std::string, GB::SpeciesDef> Species = GB::DefaultSpecies();
		std::map<std::string, GB::InteractiveDef> Interactives;
		GB::ControlRules Controls;
		GB::ContentPacks Packs;
		GB::NatureConfig Nature;
		GB::SocietyMetricRules Metrics;   // T204: the "metrics" section (how the quality of life is weighed)
		GB::DirectorRules Director;       // T195: the "director" section (the god's faith and influence)
		GB::AlertRules Alerts;            // T220: the "alerts" section (the thresholds of the god's alerts; only --report counts them)
		std::string Error;

		explicit EraContent(const std::string& assets, const std::string& pack)
		{
			GB::ContentTargets to;   // the sections the simulation reads (the list of sections is GameContent's, the same as the editor's)
			to.Items = &Items; to.Recipes = &Recipes; to.Nodes = &Nodes; to.Techs = &Techs; to.Buildings = &Buildings;
			to.Roles = &Config.Roles; to.Agenda = &Config.Agenda; to.Economy = &Config.Economy; to.Work = &Config.Work;
			to.Explore = &Config.Explore; to.Econ = &Config.Econ; to.Combat = &Combat; to.Player = &Config.Player; to.Controls = &Controls;
			to.Social = &Config.Social; to.Society = &Config.Society; to.Nature = &Nature; to.Diplomacy = &Diplomacy; to.Species = &Species; to.Interactives = &Interactives;
			to.Needs = &Config.DataNeeds;   // V5
			to.Climate = &Config.Seasons.Climate;   // T14
			to.Metrics = &Metrics;          // T204
			to.Director = &Director;        // T195
			to.Alerts = &Alerts;            // T220
			to.Founding = &Config.Founding; // T310: colony.json's founding (the start kit)
			GB::AddContentSections(Packs, to);
			GB::ContentReport report;
			Error = Packs.Load(pack.empty() ? std::string(GB::GamePack()) : pack, assets + "/data", &report);
			for (const std::string& problem : report.Problems) std::fprintf(stderr, "content check: %s\n", problem.c_str());
			Config.Seasons.FromClimate();                                 // T395: the pack's season (climate.seasonDays x daySeconds)
			Config.Needs.DaySeconds = Config.Seasons.Climate.DaySeconds;  // and its day
		}
	};

	bool Arg(const char* a, const char* name, std::string& out)
	{
		const size_t n = std::strlen(name);
		if (std::strncmp(a, name, n) != 0 || a[n] != '=') return false;
		out = a + n + 1;
		return true;
	}
}

int RunWorldLab(int argc, char** argv);   // world_lab.cpp
int RunNomads(int argc, char** argv);     // nomads.cpp

// --plan-sites [--plan-seed=7] [--plan-km=64]: for each biome of the catalogue, the site of the plan most wholly of it (the 5 x 5 cells round
// it of that biome, dry and gentle, the farthest from other biomes): what the biome bench (tools/biome_bench) frames on the plan's own ground.
static int RunPlanSites(int argc, char** argv)
{
	uint32_t seed = 7;
	float km = 64.0f;
	for (int i = 1; i < argc; ++i)
	{
		if (!std::strncmp(argv[i], "--plan-seed=", 12)) seed = static_cast<uint32_t>(std::strtoul(argv[i] + 12, nullptr, 10));
		if (!std::strncmp(argv[i], "--plan-km=", 10)) km = static_cast<float>(std::atof(argv[i] + 10));
	}
	GB::WorldBiomeCatalog catalog;
	if (const std::string error = GB::LoadWorldBiomesFile(std::string(GB_ASSETS_DIR) + "/data/world/biomes.json", catalog); !error.empty()) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
	GB::WorldPlanDesc pd;
	pd.Seed = seed;
	pd.Size = km * 1000.0f;
	GB::ScalePlanShapes(pd);
	const GB::WorldPlan plan = GB::BuildWorldPlan(pd, catalog);
	const int n = static_cast<int>(plan.N);
	for (size_t b = 0; b < catalog.Biomes.size(); ++b)
	{
		float best = -1.0f;
		uint32_t bi = 0, bj = 0;
		for (int j = 3; j < n - 3; ++j)
			for (int i = 3; i < n - 3; ++i)
			{
				float score = 0.0f;
				bool ok = true;
				for (int y = -2; y <= 2 && ok; ++y)
					for (int x = -2; x <= 2; ++x)
					{
						const size_t k = plan.Index(static_cast<uint32_t>(i + x), static_cast<uint32_t>(j + y));
						if (plan.Water[k] != static_cast<uint8_t>(GB::WorldWater::None) || plan.Biome[k] != b) { ok = false; break; }
						score += static_cast<float>(plan.BiomeWeight[k]) / 255.0f - 0.02f * plan.Slope[k];
					}
				if (ok && score > best) { best = score; bi = static_cast<uint32_t>(i); bj = static_cast<uint32_t>(j); }
			}
		if (best < 0.0f) { std::printf("%-18s none\n", catalog.Biomes[b].Id.c_str()); continue; }
		const glm::vec2 c = plan.CellCentre(bi, bj);
		std::printf("%-18s %.0f %.0f  (%.0f m, %.1f C, %.0f mm)  generate plan %.0f %.0f %u %.0f\n", catalog.Biomes[b].Id.c_str(), static_cast<double>(c.x), static_cast<double>(c.y),
			static_cast<double>(plan.Height[plan.Index(bi, bj)]), static_cast<double>(plan.Temperature[plan.Index(bi, bj)]), static_cast<double>(plan.Precipitation[plan.Index(bi, bj)]),
			static_cast<double>(c.x), static_cast<double>(c.y), seed, static_cast<double>(km));
	}
	// the coasts: for each biome, the land cell of it with the sea on about half of the 5 x 5 round it (the shore runs by its centre),
	// the most of its land of that biome: where the bench frames a coast of the plan
	for (size_t b = 0; b < catalog.Biomes.size(); ++b)
	{
		float best = -1.0f;
		uint32_t bi = 0, bj = 0;
		for (int j = 3; j < n - 3; ++j)
			for (int i = 3; i < n - 3; ++i)
			{
				const size_t k0 = plan.Index(static_cast<uint32_t>(i), static_cast<uint32_t>(j));
				if (plan.Water[k0] != static_cast<uint8_t>(GB::WorldWater::None) || plan.Biome[k0] != b) continue;
				int sea = 0, mine = 0;
				for (int y = -2; y <= 2; ++y)
					for (int x = -2; x <= 2; ++x)
					{
						const size_t k = plan.Index(static_cast<uint32_t>(i + x), static_cast<uint32_t>(j + y));
						if (plan.Water[k] == static_cast<uint8_t>(GB::WorldWater::Ocean)) ++sea;
						else if (plan.Biome[k] == b) ++mine;
					}
				if (sea < 8 || sea > 15) continue;
				const float score = static_cast<float>(mine) - 0.5f * std::abs(static_cast<float>(sea) - 11.0f);
				if (score > best) { best = score; bi = static_cast<uint32_t>(i); bj = static_cast<uint32_t>(j); }
			}
		if (best < 0.0f) continue;
		const glm::vec2 c = plan.CellCentre(bi, bj);
		std::printf("coast %-12s %.0f %.0f  generate plan %.0f %.0f %u %.0f\n", catalog.Biomes[b].Id.c_str(), static_cast<double>(c.x), static_cast<double>(c.y),
			static_cast<double>(c.x), static_cast<double>(c.y), seed, static_cast<double>(km));
	}
	return 0;
}

// --plan-view=x,z [--plan-seed=7] [--plan-km=64] [--view-size=1600] [--view-mpp=2] [--out=view.ppm]: the ground of the plan round a point as
// every chunk computes it (ChunkGroundAt, at any spacing): its relief shaded, the water by depth, bare rock (outcrop) grey and the biomes'
// colours, north up. For working on the shape of the ground (coasts, cliffs) without the editor's light and air.
static int RunPlanView(int argc, char** argv)
{
	uint32_t seed = 7;
	float km = 64.0f, size = 1600.0f, mpp = 2.0f;
	glm::vec2 at(0.0f);
	std::string out = "view.ppm";
	for (int i = 1; i < argc; ++i)
	{
		if (!std::strncmp(argv[i], "--plan-view=", 12)) std::sscanf(argv[i] + 12, "%f,%f", &at.x, &at.y);
		if (!std::strncmp(argv[i], "--plan-seed=", 12)) seed = static_cast<uint32_t>(std::strtoul(argv[i] + 12, nullptr, 10));
		if (!std::strncmp(argv[i], "--plan-km=", 10)) km = static_cast<float>(std::atof(argv[i] + 10));
		if (!std::strncmp(argv[i], "--view-size=", 12)) size = static_cast<float>(std::atof(argv[i] + 12));
		if (!std::strncmp(argv[i], "--view-mpp=", 11)) mpp = std::max(0.25f, static_cast<float>(std::atof(argv[i] + 11)));
		if (!std::strncmp(argv[i], "--out=", 6)) out = argv[i] + 6;
	}
	GB::WorldBiomeCatalog catalog;
	if (const std::string error = GB::LoadWorldBiomesFile(std::string(GB_ASSETS_DIR) + "/data/world/biomes.json", catalog); !error.empty()) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
	GB::WorldPlanDesc pd;
	pd.Seed = seed;
	pd.Size = km * 1000.0f;
	GB::ScalePlanShapes(pd);
	const GB::WorldPlan plan = GB::BuildWorldPlan(pd, catalog);
	GB::ChunkDesc desc;
	for (int i = 1; i < argc; ++i) if (!std::strcmp(argv[i], "--no-coasts")) desc.Coasts = false;   // (the plan's smooth shore, to compare)
	const uint32_t n = static_cast<uint32_t>(size / mpp);
	std::vector<float> h(static_cast<size_t>(n) * n), top(h.size()), rock(h.size());
	std::vector<uint8_t> water(h.size()), biome(h.size());
	const glm::vec2 min = at - 0.5f * size;
	for (uint32_t j = 0; j < n; ++j)
		for (uint32_t i = 0; i < n; ++i)
		{
			const size_t k = static_cast<size_t>(j) * n + i;
			h[k] = GB::ChunkGroundAt(plan, desc, min + (glm::vec2(static_cast<float>(i), static_cast<float>(j)) + 0.5f) * mpp, &water[k], &top[k], &biome[k], &rock[k]);
		}
	GB::Image im;
	im.Width = im.Height = n;
	im.Pixels.assign(static_cast<size_t>(n) * n * 4, 255);
	const glm::vec3 sun = glm::normalize(glm::vec3(-0.6f, 0.7f, -0.4f));
	for (uint32_t j = 0; j < n; ++j)
		for (uint32_t i = 0; i < n; ++i)
		{
			const size_t k = static_cast<size_t>(j) * n + i;
			const size_t kx = static_cast<size_t>(j) * n + std::min(i + 1, n - 1), kz = static_cast<size_t>(std::min(j + 1, n - 1)) * n + i;
			const glm::vec3 normal = glm::normalize(glm::vec3(h[k] - h[kx], mpp, h[k] - h[kz]));
			const float light = std::clamp(0.3f + 0.9f * glm::dot(normal, sun), 0.15f, 1.3f);
			float r = 120.0f, g = 120.0f, b = 120.0f;
			if (water[k] != static_cast<uint8_t>(GB::WorldWater::None) && top[k] > h[k])
			{
				const float depth = std::clamp((top[k] - h[k]) / 12.0f, 0.0f, 1.0f);
				r = 80.0f - 50.0f * depth; g = 170.0f - 70.0f * depth; b = 200.0f - 40.0f * depth;
				r *= 0.8f + 0.2f * light; g *= 0.8f + 0.2f * light; b *= 0.8f + 0.2f * light;
			}
			else
			{
				if (biome[k] < catalog.Biomes.size()) { r = catalog.Biomes[biome[k]].Color[0]; g = catalog.Biomes[biome[k]].Color[1]; b = catalog.Biomes[biome[k]].Color[2]; }
				const float slope = glm::degrees(std::acos(std::clamp(normal.y, -1.0f, 1.0f)));
				const float bare = std::max(rock[k], slope > 33.0f ? 1.0f : 0.0f);
				r = glm::mix(r, 150.0f, bare); g = glm::mix(g, 140.0f, bare); b = glm::mix(b, 125.0f, bare);
				if (h[k] < 1.6f) { r = glm::mix(r, 225.0f, 0.6f); g = glm::mix(g, 205.0f, 0.6f); b = glm::mix(b, 150.0f, 0.6f); }   // (low shore: sand)
				r *= light; g *= light; b *= light;
			}
			uint8_t* d = &im.Pixels[k * 4];
			d[0] = static_cast<uint8_t>(std::clamp(r, 0.0f, 255.0f));
			d[1] = static_cast<uint8_t>(std::clamp(g, 0.0f, 255.0f));
			d[2] = static_cast<uint8_t>(std::clamp(b, 0.0f, 255.0f));
		}
	if (!GB::WritePpm(im, out)) { std::fprintf(stderr, "cannot write %s\n", out.c_str()); return 1; }
	std::printf("%s: %u x %u, %.1f m a pixel round %.0f %.0f\n", out.c_str(), n, n, static_cast<double>(mpp), static_cast<double>(at.x), static_cast<double>(at.y));
	return 0;
}

// --biome-map --out=dir [--plan-seed=7] [--plan-km=64] [--mpp=32]: the plan's ground seen from above, one sample every `mpp` metres
// (ChunkGroundAt: the same height, water and biome the chunks and local maps get). Writes biome.pgm (the catalogue's index, 255 under water),
// water.pgm (WorldWater), height.pfm (metres) and biomes.txt (index id name); tools/biome_map.py turns them into the masked map with a key.
static int RunBiomeMap(int argc, char** argv)
{
	uint32_t seed = 7;
	float km = 64.0f, mpp = 32.0f;
	std::string out = ".";
	for (int i = 1; i < argc; ++i)
	{
		if (!std::strncmp(argv[i], "--plan-seed=", 12)) seed = static_cast<uint32_t>(std::strtoul(argv[i] + 12, nullptr, 10));
		if (!std::strncmp(argv[i], "--plan-km=", 10)) km = static_cast<float>(std::atof(argv[i] + 10));
		if (!std::strncmp(argv[i], "--mpp=", 6)) mpp = std::max(4.0f, static_cast<float>(std::atof(argv[i] + 6)));
		if (!std::strncmp(argv[i], "--out=", 6)) out = argv[i] + 6;
	}
	GB::WorldBiomeCatalog catalog;
	if (const std::string error = GB::LoadWorldBiomesFile(std::string(GB_ASSETS_DIR) + "/data/world/biomes.json", catalog); !error.empty()) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
	GB::WorldPlanDesc pd;
	pd.Seed = seed;
	pd.Size = km * 1000.0f;
	GB::ScalePlanShapes(pd);
	const GB::WorldPlan plan = GB::BuildWorldPlan(pd, catalog);
	const GB::ChunkDesc cd;
	const float extent = static_cast<float>(plan.N) * plan.Desc.Cell;
	const size_t n = static_cast<size_t>(extent / mpp);
	std::vector<uint8_t> biome(n * n), water(n * n);
	std::vector<float> height(n * n);
	GB::Jobs::ParallelFor(n, [&](size_t begin, size_t end)
	{
		for (size_t j = begin; j < end; ++j)
			for (size_t i = 0; i < n; ++i)
			{
				const glm::vec2 p = plan.Min + (glm::vec2(static_cast<float>(i), static_cast<float>(j)) + 0.5f) * mpp;
				const size_t k = j * n + i;
				height[k] = GB::ChunkGroundAt(plan, cd, p, &water[k], nullptr, &biome[k]);
			}
	});
	auto write = [&](const char* name, const char* head, const void* data, size_t bytes)
	{
		FILE* f = std::fopen((out + "/" + name).c_str(), "wb");
		if (!f) return false;
		std::fputs(head, f);
		std::fwrite(data, 1, bytes, f);
		std::fclose(f);
		return true;
	};
	const std::string pgm = "P5\n" + std::to_string(n) + " " + std::to_string(n) + "\n255\n";
	const std::string pfm = "Pf\n" + std::to_string(n) + " " + std::to_string(n) + "\n-1.0\n";   // little endian, rows bottom to top (read as written)
	if (!write("biome.pgm", pgm.c_str(), biome.data(), biome.size()) || !write("water.pgm", pgm.c_str(), water.data(), water.size()) ||
		!write("height.pfm", pfm.c_str(), height.data(), height.size() * sizeof(float)))
	{
		std::fprintf(stderr, "cannot write to %s\n", out.c_str());
		return 1;
	}
	if (FILE* f = std::fopen((out + "/biomes.txt").c_str(), "w"))
	{
		std::fprintf(f, "# seed %u, %.0f km, %.0f m a pixel, min %.0f %.0f\n", seed, static_cast<double>(km), static_cast<double>(mpp), static_cast<double>(plan.Min.x), static_cast<double>(plan.Min.y));
		for (size_t b = 0; b < catalog.Biomes.size(); ++b)
			std::fprintf(f, "%zu %s %s\n", b, catalog.Biomes[b].Id.c_str(), catalog.Biomes[b].Name.c_str());
		std::fclose(f);
	}
	std::printf("biome map: %zu x %zu pixels of %.0f m in %s\n", n, n, static_cast<double>(mpp), out.c_str());
	return 0;
}

// --layout-demo --out=<file.csv>: each grammar of the village layout (assets/data/layouts.json) laid out by the planner on the same made-up
// site (flat ground, a river from 26 m east, the nearest clan to the north-west, four lineages with dense kin), with the same buildings in the
// same order: one row per building (its footprint, yaw and lineage) and the frame (plaza, street, anchors). tools/village_layout_png.py draws it.
// It also prints what the clan would choose there with the shipped rules. Uses PlaceSiteTurned and LayoutScoreIn as Tribe::PlanSettlement does.
static int RunLayoutDemo(int argc, char** argv)
{
	std::string out = "layout_demo.csv";
	bool trades = true;
	bool town = false;   // --town: a town of some 90 buildings (stone houses, a town hall, a school, a temple...) in place of the 36 of a village
	for (int i = 1; i < argc; ++i)
	{
		if (!std::strncmp(argv[i], "--out=", 6)) out = argv[i] + 6;
		if (!std::strcmp(argv[i], "--town")) town = true;
		if (!std::strcmp(argv[i], "--no-trades")) trades = false;   // phase 3 off: no repel, no seek (to compare)
	}
	const auto& defs = GB::Shipped().Buildings;
	const GB::VillageLayoutRules& shipped = GB::DefaultVillageLayoutRules();
	const auto depth = [](const glm::vec2& p) { return p.x > 26.0f + 3.0f * std::sin(p.y * 0.05f) ? 1.0f : 0.0f; };
	const std::vector<std::string> lineages = { "Ada", "Bo", "Cy", "Di" };
	const glm::vec2 neighbour(-160.0f, 220.0f);
	const GB::VillageSiteFacts facts = GB::ProbeVillageSite({ 0.0f, 0.0f }, nullptr, depth, [](float, float) { return 0.7f; }, true, { neighbour }, 0, 4);
	std::map<std::string, float> scores;
	const std::string choice = GB::ChooseGrammar(shipped, facts, "Clan 1", "", &scores);
	std::fprintf(stderr, "site: water %.2f open %.2f neighbour %.2f lineages %d; the clan would choose %s (", static_cast<double>(facts.Water), static_cast<double>(facts.Open),
		static_cast<double>(facts.Neighbour), facts.Lineages, choice.c_str());
	for (const auto& [id, v] : scores) std::fprintf(stderr, " %s %.2f", id.c_str(), static_cast<double>(v));
	std::fprintf(stderr, " )\n");
	// the village, in the order a clan raises it
	std::vector<std::pair<std::string, std::string>> order = { { "hearth", "" }, { "lore_stone", "" }, { "totem", "" }, { "storage", "" } };
	const char* rest[] = { "cache_pit", "drying_rack", "workbench", "dug_well", "healer_hut", "smoking_rack", "kiln", "hide_frame", "common_house",
		"granary", "potter_wheel", "trade_post", "loom_frame", "ancestor_shrine", "craft_lodge", "storage" };
	for (int k = 0; k < 16; ++k)
	{
		order.push_back({ "hut", lineages[static_cast<size_t>(k) % lineages.size()] });
		order.push_back({ rest[k], "" });
	}
	// step 2 and 3: the trades of the water and a defence (the harbour's waterfront, the hill fort's wall on its brow)
	for (const char* id : { "fishing_post", "palisade", "dock", "palisade", "watchtower", "fishing_post", "palisade" }) order.push_back({ id, "" });
	if (town)   // the town grows on: a hall, a school, a temple, a tavern, stone and timber houses, more workshops and stores
	{
		const char* more[] = { "town_hall", "school", "temple", "tavern", "library", "storage", "granary", "smithy", "craft_lodge", "trade_post", "kiln", "workbench" };
		for (int k = 0; k < 48; ++k)
		{
			order.push_back({ k % 3 == 0 ? "stone_house" : k % 3 == 1 ? "townhouse" : "timber_house", lineages[static_cast<size_t>(k) % lineages.size()] });
			if (k % 4 == 0) order.push_back({ more[(k / 4) % 12], "" });
		}
	}
	std::ofstream csv(out, std::ios::binary);
	csv << "grammar,kind,id,zone,x,z,yaw,w,d,lineage\n";
	for (const auto& [gid, grammar] : shipped.Grammars)
	{
		GB::VillageLayoutRules only = shipped;   // the plan's own path, with this grammar the only one to choose
		only.Grammars = { { gid, grammar } };
		only.Default = gid;
		GB::VillagePlan plan;
		GB::VillageSiteFacts allowed = facts;   // (the demo lays every grammar out, whatever it requires)
		allowed.Techs = grammar.RequireTechs;
		allowed.Standing = grammar.RequireBuildings;
		plan.Update(only, true, allowed, { 0.0f, 0.0f }, "Clan 1", 20, lineages, [&](const glm::vec2& p) { return depth(p) <= 0.0f; }, depth);
		const GB::LayoutFrame frame = plan.Frame(only);
		char row[256];
		std::snprintf(row, sizeof row, "%s,plaza,,,0,0,0,%.2f,0,\n", gid.c_str(), static_cast<double>(grammar.PlazaRadius));
		csv << row;
		if (grammar.Shape == "line" && grammar.Follow == "shore" && frame.ShoreDistance)   // the street along the shore, point by point
			for (float t = -0.5f * grammar.AxisLength - 20.0f; t <= 0.5f * grammar.AxisLength + 20.0f; t += 2.0f)
			{
				const glm::vec2 p = frame.Centre + frame.Axis * t;
				const glm::vec2 q = p + frame.WaterDir * (frame.ShoreDistance(p) - grammar.StreetOffset);
				std::snprintf(row, sizeof row, "%s,street,,,%.2f,%.2f,0,0,0,\n", gid.c_str(), static_cast<double>(q.x), static_cast<double>(q.y));
				csv << row;
			}
		else if (grammar.Shape == "line" || grammar.Shape == "grid")
		{
			std::snprintf(row, sizeof row, "%s,%s,,,%.4f,%.4f,0,%.2f,%.2f,\n", gid.c_str(), grammar.Shape == "grid" ? "grid" : "axis", static_cast<double>(frame.Axis.x),
				static_cast<double>(frame.Axis.y), static_cast<double>(grammar.AxisLength), static_cast<double>(grammar.Block));
			csv << row;
		}
		for (const auto& [l, a] : frame.Anchors)
		{
			std::snprintf(row, sizeof row, "%s,anchor,,,%.2f,%.2f,0,0,0,%s\n", gid.c_str(), static_cast<double>(a.x), static_cast<double>(a.y), l.c_str());
			csv << row;
		}
		std::vector<GB::PlannerSite> others;
		std::vector<GB::GroundRect> taken;
		GB::LayoutFrame live = frame;   // phase 3: the buildings placed so far (repel and seek; none with --no-trades)
		if (trades)   // step 2: the shore the trades of the water seek (the river's bank of `depth`)
			live.ResourceGap = [](const std::string& target, const glm::vec2& at) {
				return target == "water" ? std::max(0.0f, 26.0f + 3.0f * std::sin(at.y * 0.05f) - at.x) : -1.0f; };
		int placed = 0;
		for (const auto& [id, lineage] : order)
		{
			const auto it = defs.find(id);
			if (it == defs.end()) continue;
			const GB::BuildingDef& def = it->second;
			const std::string home = grammar.Shape == "clusters" ? lineage : std::string();
			GB::SitePlacement where;
			where.Def = &def;
			where.SiteRadius = 7.0f;
			where.Others = others;
			where.Taken = taken;
			where.WaterDepth = depth;
			where.Rings = town ? 34 : 22;
			GB::LayoutPlacement(where, def, live, home);
			where.Prefer = [&](const glm::vec2& p) { return GB::LayoutPull(live, p, town ? 40.0f : 20.0f) + GB::LayoutScoreIn(live, def, p, home); };
			const std::optional<GB::SiteSpot> spot = GB::PlaceSiteTurned(where);
			if (!spot) { std::fprintf(stderr, "%s: no place for %s\n", gid.c_str(), id.c_str()); continue; }
			others.push_back({ &def, spot->Pos, true });
			if (trades) live.Around.emplace_back(&def, spot->Pos);
			taken.push_back(GB::BuildingGround(def, spot->Pos, spot->Yaw));
			std::snprintf(row, sizeof row, "%s,building,%s,%s,%.2f,%.2f,%.1f,%.2f,%.2f,%s\n", gid.c_str(), id.c_str(), GB::LayoutZoneOf(def).c_str(),
				static_cast<double>(spot->Pos.x), static_cast<double>(spot->Pos.y), static_cast<double>(spot->Yaw), static_cast<double>(def.Footprint.x),
				static_cast<double>(def.Footprint.y), lineage.c_str());
			csv << row;
			++placed;
		}
		std::fprintf(stderr, "%s: %d buildings placed\n", gid.c_str(), placed);
	}
	std::fprintf(stderr, "layout demo: %s written\n", out.c_str());
	return 0;
}

int main(int argc, char** argv)
{
	for (int i = 1; i < argc; ++i)
	{
		if (!std::strcmp(argv[i], "--plan-sites")) return RunPlanSites(argc, argv);   // a site of each biome on a plan (the biome bench's)
		if (!std::strcmp(argv[i], "--biome-map")) return RunBiomeMap(argc, argv);     // the plan's biomes from above (tools/biome_map.py)
		if (!std::strncmp(argv[i], "--plan-view=", 12)) return RunPlanView(argc, argv);   // the plan's ground round a point, shaded (the coasts' shape)
		if (!std::strcmp(argv[i], "--world-lab")) return RunWorldLab(argc, argv);   // the abstract tribes of a large world (world_lab.cpp)
		if (!std::strcmp(argv[i], "--nomads")) return RunNomads(argc, argv);
		if (!std::strcmp(argv[i], "--layout-demo")) return RunLayoutDemo(argc, argv);   // each village grammar laid out on the same site (tools/village_layout_png.py)         // the nomad phase on a 64 km world (nomads.cpp)
	}
	GB::Log::Init();
	uint32_t seed = 1;
	double days = 3.0, every = 60.0, years = 0.0, stagnantDays = 0.0;
	bool stopClanDead = false, stopExtinct = false;
	int clans = 1, members = 4, party = 0;
	bool combat = false, hostile = false, content = true, forests = false, report = false, patches = false, game = false, countNodes = false, timing = false;
	float countAbundance = 0.0f;
	std::string biome = "temperate", path, profile, note, pack, graph, layoutCsv;
	std::vector<int> layoutAt;   // --layout-at=4,12,24: the layout CSV also at these days (<file>.dayN.csv)
	float size = 0.0f;
	int resolution = 0, trees = -1, rocks = -1;
	std::vector<std::string> know;
	std::vector<std::pair<double, std::string>> orders;   // T195: --director=<day>:<order>
	bool noFarming = false;   // T277: --no-farming
	// H2: the local map of a site of a large world's plan (what a band of the nomad phase settles on: GBSim --nomads writes the line)
	bool fromPlan = false;
	glm::vec2 planSite{ 0.0f };
	uint32_t planSeed = 0;
	float planKm = 64.0f;
	bool genericGround = false;   // --generic-ground: the generator's own terrain for the plan's type (before the plan's ground, WorldDesc::Ground)
	bool noWell = false;      // T402: --no-well
	bool startOnly = false;   // D55: --start-only
	int zonePlots[4] = { 0, 0, 0, 0 };   // T280: --zones=<plotsPerMember>,<min>,<max>[,<columns>]
	for (int i = 1; i < argc; ++i)
	{
		std::string v;
		if (Arg(argv[i], "--director", v))
		{
			const size_t colon = v.find(':');
			char* end = nullptr;
			const double at = colon == std::string::npos ? -1.0 : std::strtod(v.c_str(), &end);
			if (colon == std::string::npos || end != v.c_str() + colon || at < 0.0 || colon + 1 >= v.size()) { std::fprintf(stderr, "--director expects <day>:<order>, as --director=\"2:omen eclipse all\"\n"); return 2; }
			orders.emplace_back(at, v.substr(colon + 1));
		}
		else if (Arg(argv[i], "--seed", v)) seed = static_cast<uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
		else if (Arg(argv[i], "--days", v)) days = std::atof(v.c_str());
		else if (Arg(argv[i], "--years", v)) years = std::atof(v.c_str());
		else if (Arg(argv[i], "--stop", v))
		{
			if (v == "clan_dead") stopClanDead = true;
			else if (v == "extinct") stopExtinct = true;
			else if (v.rfind("stagnant:", 0) == 0) stagnantDays = std::atof(v.c_str() + 9);
			else { std::fprintf(stderr, "unknown stop condition '%s' (clan_dead, extinct, stagnant:<days>)\n", v.c_str()); return 2; }
		}
		else if (Arg(argv[i], "--clans", v)) clans = std::max(1, std::atoi(v.c_str()));
		else if (Arg(argv[i], "--members", v)) members = std::max(1, std::atoi(v.c_str()));
		else if (Arg(argv[i], "--party", v)) party = std::clamp(std::atoi(v.c_str()), 1, 6);   // T310: the player's clan (the first) founded with 1-6 people (Founding.h)
		else if (Arg(argv[i], "--biome", v)) biome = v;
		else if (Arg(argv[i], "--telemetry", v)) path = v;
		else if (Arg(argv[i], "--every", v)) every = std::atof(v.c_str());
		else if (Arg(argv[i], "--profile", v)) profile = v;
		else if (Arg(argv[i], "--note", v)) note = v;
		else if (Arg(argv[i], "--know", v)) { for (size_t s = 0, e; s <= v.size(); s = e + 1) { e = v.find(',', s); if (e == std::string::npos) e = v.size(); if (e > s) know.push_back(v.substr(s, e - s)); } }   // V5: --know=smelting,... every clan starts knowing them
		else if (Arg(argv[i], "--from-plan", v)) fromPlan = std::sscanf(v.c_str(), "%f,%f", &planSite.x, &planSite.y) == 2;
		else if (Arg(argv[i], "--plan-seed", v)) planSeed = static_cast<uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
		else if (std::strcmp(argv[i], "--generic-ground") == 0) genericGround = true;
		else if (Arg(argv[i], "--plan-km", v)) planKm = static_cast<float>(std::atof(v.c_str()));
		else if (Arg(argv[i], "--graph", v)) graph = v;   // T118: the world of a terrain graph (a .json of assets/data/terrain_graphs)
		else if (Arg(argv[i], "--size", v)) size = static_cast<float>(std::atof(v.c_str()));
		else if (Arg(argv[i], "--resolution", v)) resolution = std::atoi(v.c_str());
		else if (Arg(argv[i], "--trees", v)) trees = std::atoi(v.c_str());
		else if (Arg(argv[i], "--rocks", v)) rocks = std::atoi(v.c_str());
		else if (Arg(argv[i], "--pack", v)) pack = v;   // V5: the content pack to play (default the game's, GamePack(); "era2" adds the Bronze Age)
		else if (!std::strcmp(argv[i], "--forest")) forests = true;
		// GB.exe's new game (`shell new`: `generate <biome> <seed>` and `village <clans> <members>`): its world, its wild nodes (the content's
		// nature, --forest), its camps and wells, its game animals (--combat); the run is then the menu's start with the same seed
		else if (!std::strcmp(argv[i], "--game")) game = forests = combat = true;
		else if (!std::strcmp(argv[i], "--no-well")) noWell = true;   // T402: the nomad start, no clan starts with a well (`village ... nowell`)
		else if (!std::strcmp(argv[i], "--patches")) patches = true;   // T399: a graph's world with a patch of resources by each camp and no wild nodes (the start before T399)
		else if (!std::strcmp(argv[i], "--no-patches")) patches = false;   // (T118; since T399 the default: kept so old command lines still run)
		else if (!std::strcmp(argv[i], "--timing")) timing = true;   // T399: at the end, the seconds the run took to set up, its nodes and the wall time of a step (p50, p95, max)
		else if (Arg(argv[i], "--layout-at", v)) { for (size_t s0 = 0, e; s0 < v.size(); s0 = e + 1) { e = v.find(',', s0); if (e == std::string::npos) e = v.size(); layoutAt.push_back(std::atoi(v.substr(s0, e - s0).c_str())); } }
		else if (Arg(argv[i], "--layout", v)) layoutCsv = v;   // phase 0 of the village layout: each building's distance and bearing by zone, as CSV (GB/Game/VillageLayout.h)
		else if (!std::strcmp(argv[i], "--report")) report = true;   // at the end, each clan's settlement, fields, economy and goals
		else if (Arg(argv[i], "--zones", v)) std::sscanf(v.c_str(), "%d,%d,%d,%d", &zonePlots[0], &zonePlots[1], &zonePlots[2], &zonePlots[3]);   // T280: the AI's zones by plots per member (FarmZones.h), as farming.plotsPerMember/zonePlots would
		else if (!std::strcmp(argv[i], "--no-farming")) noFarming = true;   // T277: no crops (the content's economy.crops emptied): clans that never sow
		else if (!std::strcmp(argv[i], "--start-only")) startOnly = true;   // D55: print the starts and the seed's viability, and quit
		else if (!std::strcmp(argv[i], "--count-nodes")) countNodes = true;   // T397: generate the world, plan its wild nodes as `resources world` does, print them by type and quit
		else if (Arg(argv[i], "--abundance", v)) countAbundance = static_cast<float>(std::atof(v.c_str()));   // T397: --count-nodes at this density (`resources world <density>`)
		else if (!std::strcmp(argv[i], "--combat")) combat = true;
		else if (!std::strcmp(argv[i], "--no-content")) content = false;   // the bare engine: no buildings, no technologies (the old runs)
		else if (!std::strcmp(argv[i], "--hostile")) hostile = combat = true;
		else { std::fprintf(stderr, "unknown argument '%s'\nusage: GBSim --seed=N --days=D --clans=N --members=N --biome=temperate|alpine|desert|island --telemetry=run.db [--every=S] [--combat] [--hostile] [--years=Y] [--stop=clan_dead|extinct|stagnant:D] [--profile=x] [--note=text] [--director=<day>:<order>]\n", argv[i]); return 2; }
	}
	std::signal(SIGINT, OnSignal);
	std::signal(SIGTERM, OnSignal);
#ifdef SIGBREAK
	std::signal(SIGBREAK, OnSignal);   // Ctrl+Break: how the laboratory asks a run to stop on Windows
#endif

	GB::WorldDesc desc;
	if (!GB::ParseWorldType(biome, desc.Type)) desc.Type = GB::WorldType::Temperate;
	desc.Seed = seed;
	desc.Size = clans > 1 ? 192.0f * static_cast<float>(1 + clans / 2) : 192.0f;
	desc.Resolution = clans > 1 ? 257 : 129;
	desc.TreeBudget = 120 * clans;
	desc.RockBudget = 30 * clans;
	if (!graph.empty())   // T118: as `terrain_graph preset <graph> <type> <seed> - 3000 1025 40000 900` in the editor
	{
		std::ifstream in(graph, std::ios::binary);
		const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		if (text.empty()) { std::fprintf(stderr, "the terrain graph '%s' does not read\n", graph.c_str()); return 2; }
		if (const std::string error = GB::SetWorldGraphJson(desc, text); !error.empty()) { std::fprintf(stderr, "%s\n", error.c_str()); return 2; }
		desc.GeneratorVersion = GB::kWorldGeneratorLatest;
		desc.Size = 3000.0f;
		desc.Resolution = 1025;
		desc.TreeBudget = 40000;
		desc.RockBudget = 900;
	}
	else if (game)   // GB.exe's `generate <biome> <seed>`: the default world (its size, samples and budgets) with the newest generator
	{
		const GB::WorldDesc made;
		desc.Size = made.Size;
		desc.Resolution = made.Resolution;
		desc.TreeBudget = made.TreeBudget;
		desc.RockBudget = made.RockBudget;
		desc.GeneratorVersion = GB::kWorldGeneratorLatest;
	}
	if (size > 0.0f) desc.Size = std::max(32.0f, size);
	if (resolution > 0) desc.Resolution = static_cast<uint32_t>(std::clamp(resolution, 65, 2049));
	GB::LocalWorldSpec local;
	if (fromPlan)   // H2 (GB/Game/SettleBridge.h): the type, seed, water and woods of the map from the plan at the site
	{
		GB::WorldBiomeCatalog catalog;
		if (const std::string error = GB::LoadWorldBiomesFile(std::string(GB_ASSETS_DIR) + "/data/world/biomes.json", catalog); !error.empty()) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
		GB::WorldPlanDesc planDesc;
		planDesc.Seed = planSeed ? planSeed : seed;
		planDesc.Size = planKm * 1000.0f;
		GB::ScalePlanShapes(planDesc);
		const GB::WorldPlan plan = GB::BuildWorldPlan(planDesc, catalog);
		local = GB::LocalWorldFor(plan, catalog, planSite, desc.Size, desc.Tiles);
		desc.Type = local.Desc.Type;
		desc.Seed = local.Desc.Seed;
		desc.River = local.Desc.River;
		desc.Lake = local.Desc.Lake;
		desc.ForestAmount = local.Desc.ForestAmount;
		if (!genericGround)   // the plan's own relief and water (WorldDesc::Ground), not the generator's for the type
		{
			local.Desc.Resolution = desc.Resolution;
			local.Desc.TreeBudget = desc.TreeBudget;
			local.Desc.RockBudget = desc.RockBudget;
			const auto cut = std::chrono::steady_clock::now();
			GB::UsePlanGround(local, plan, catalog);
			if (trees < 0) desc.TreeBudget = local.Desc.TreeBudget;
			if (rocks < 0) desc.RockBudget = local.Desc.RockBudget;
			desc.Type = local.Desc.Type;
			desc.River = local.Desc.River;
			desc.Lake = local.Desc.Lake;
			desc.ForestAmount = local.Desc.ForestAmount;
			desc.Ground = local.Desc.Ground;
			std::fprintf(stderr, "the plan's ground: %.0f m, %u samples, %d lakes, %d rivers, sea %d (%.2f s)\n", static_cast<double>(desc.Extent()), desc.Ground->Height.GetResolution(),
				desc.Ground->Lakes, desc.Ground->Rivers, desc.Ground->Sea ? 1 : 0, std::chrono::duration<double>(std::chrono::steady_clock::now() - cut).count());
		}
		std::string mats;
		for (int m = 0; m < GB::kWorldMaterialCount; ++m)
			if (local.Materials & GB::MaterialBit(static_cast<GB::WorldMaterial>(m))) mats += (mats.empty() ? "" : ",") + std::string(GB::WorldMaterialName(static_cast<GB::WorldMaterial>(m)));
		std::fprintf(stderr, "from the plan (seed %u, %.0f km) at %.0f %.0f: %s, %.1f C (winter %.1f), %.0f mm, fertility %.2f, %s world seed %u, river %d, lake %d, forest %.2f, ground: %s\n",
			planDesc.Seed, static_cast<double>(planKm), static_cast<double>(planSite.x), static_cast<double>(planSite.y), local.Biome.c_str(), static_cast<double>(local.Temperature),
			static_cast<double>(local.WinterTemperature), static_cast<double>(local.Precipitation), static_cast<double>(local.Fertility), GB::WorldTypeName(desc.Type), desc.Seed,
			desc.River ? 1 : 0, desc.Lake ? 1 : 0, static_cast<double>(desc.ForestAmount), mats.empty() ? "nothing" : mats.c_str());
	}
	if (trees >= 0) desc.TreeBudget = trees;
	if (rocks >= 0) desc.RockBudget = rocks;
	const auto made = std::chrono::steady_clock::now();
	const GB::GeneratedWorld world = GB::WorldGenerator::GenerateData(desc);
	if (!graph.empty())
	{
		std::fprintf(stderr, "world of the terrain graph %s: %.0f m, %u samples, %zu trees, %zu rocks, %zu settlement sites, %zu trails (%.1f s)\n", graph.c_str(), static_cast<double>(desc.Extent()),
			desc.Resolution, world.Trees.size(), world.Rocks.size(), world.Settlements.size(), world.Trails.size(), std::chrono::duration<double>(std::chrono::steady_clock::now() - made).count());
		double length = 0.0, tread = 0.0;
		for (const GB::Trail& t : world.Trails) length += static_cast<double>(t.Length);
		const GB::TgField& path = world.PathField;
		for (float v : path.Values) tread += v > 0.5f ? 1.0 : 0.0;
		const double cell = static_cast<double>(path.Spacing());
		std::fprintf(stderr, "trails %.0f m; path field %u x %u, %.0f m2 over 0.5 (%.1f m wide on average): the navigation's trodden ground\n", length, path.N, path.N, tread * cell * cell, length > 0.0 ? tread * cell * cell / length : 0.0);
		for (const GB::SettlementSite& s : world.Settlements)
			std::fprintf(stderr, "site %d at (%.0f, %.0f): water %.0f m (the graph's), %.0f m (the baked map's: BiomeMap::WaterDistance)\n", s.Rank, static_cast<double>(s.Position.x), static_cast<double>(s.Position.y),
				static_cast<double>(s.WaterDistance), static_cast<double>(world.WaterDistanceAt(s.Position.x, s.Position.y)));
	}

	GB::TelemetrySink sink;
	if (!path.empty())
	{
		GB::TelemetryRunInfo info;
		info.Seed = seed;
		info.Profile = profile.empty() ? biome : profile;
		info.Note = note;
		const std::string error = sink.Start(path, info);
		if (!error.empty()) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
	}

	std::unique_ptr<EraContent> era;
	if (content)
	{
		era = std::make_unique<EraContent>(GB_ASSETS_DIR, pack);
		if (!era->Error.empty()) { std::fprintf(stderr, "the content of the era did not load: %s\n", era->Error.c_str()); return 1; }
		if (zonePlots[0] > 0)   // T280
		{
			GB::FarmRules& f = era->Config.Econ.Farming;
			f.PlotsPerMember = zonePlots[0];
			f.ZonePlotsMin = zonePlots[1];
			f.ZonePlotsMax = zonePlots[2];
			if (zonePlots[3] > 0) f.Columns = zonePlots[3];
		}
		if (fromPlan) era->Nodes = GB::NodesForGround(era->Nodes, local.Materials);   // H2: the nodes as the plan's ground holds them
		if (noFarming) era->Config.Econ.Crops.clear();   // T277: no crop, so no seed sows a field (TribeEconomy: "no crops in the loaded content")
	}
	if (countNodes)   // T397: the wild nodes of this world as the editor's `resources world` with no density plants them (PlanWorldNature at the pack's abundance), no simulation
	{
		if (!era) { std::fprintf(stderr, "--count-nodes needs the content (not --no-content)\n"); return 2; }
		GB::NatureConfig nature = era->Nature;
		if (countAbundance > 0.0f) nature.Abundance = countAbundance;
		if (!(nature.Abundance > 0.0f)) nature.Abundance = 1.0f;
		const GB::ResourceGround ground = GB::ResourceGroundOf(world);
		const std::vector<GB::ResourceSpot> spots = GB::PlanWorldNature(ground, era->Nodes, nature, seed);
		uint32_t print = 2166136261u;   // a fingerprint of every spot (type and position, in order): the same number = the same layout
		for (const GB::ResourceSpot& s : spots)
		{
			for (const char c : s.Node) { print ^= static_cast<uint8_t>(c); print *= 16777619u; }
			for (const float v : { s.Position.x, s.Position.z })
			{
				uint32_t bits = 0;
				std::memcpy(&bits, &v, sizeof bits);
				print ^= bits; print *= 16777619u;
			}
		}
		std::map<std::string, int> zones;
		for (const GB::ResourceZone& z : GB::PlanResourceZones(ground, era->Nodes, seed)) ++zones[z.Node];
		std::printf("nodes seed %u, %.0f m, %zu spots, fingerprint %08x\n", seed, static_cast<double>(desc.Extent()), spots.size(), print);
		for (const auto& [id, n] : GB::CountSpots(spots))
			if (const auto z = zones.find(id); z != zones.end()) std::printf("  %-16s %4d  (%d zones)\n", id.c_str(), n, z->second);
			else std::printf("  %-16s %4d\n", id.c_str(), n);
		const std::map<std::string, int> counted = GB::CountSpots(spots);
		for (const auto& [id, n] : zones)
			if (!counted.count(id)) std::printf("  %-16s %4d  (%d zones)\n", id.c_str(), 0, n);
		return 0;
	}
	GB::SimSetup setup;
	setup.World = &world;
	setup.Know = know;
	setup.GameSeeds = true;   // T0: a game: every system takes its seed from --seed (GB/Game/GameSeeds.h)
	if (era)
	{
		setup.Items = &era->Items;
		setup.Recipes = &era->Recipes;
		setup.Nodes = &era->Nodes;
		setup.Config = &era->Config;
		setup.Techs = &era->Techs;
		setup.Buildings = &era->Buildings;
		setup.Ensembles = &GB::DefaultEnsembleRules();   // the sets of buildings that give more together (assets/data/ensembles.json)
		setup.Diplomacy = &era->Diplomacy;
		setup.CombatRules = &era->Combat;
		setup.Species = &era->Species;
		setup.Metrics = &era->Metrics;
		setup.Director = &era->Director;
	}
	if (forests && era) setup.Nature = &era->Nature;   // --forest: the patches of bosques.json (docs/BOSQUES.md); the game's pack already has the forest nodes
	GB::NatureConfig graphNature;   // T399: a graph's world (the valley) without --patches: its wild nodes as the editor's `village` plants them there (`resources world`
	if (!graph.empty() && !patches && era)   // with no density: PlanWorldNature at the pack's abundance, as --count-nodes counts them)
	{
		graphNature = era->Nature;
		if (!(graphNature.Abundance > 0.0f)) graphNature.Abundance = 1.0f;
		setup.Nature = &graphNature;
	}
	setup.Members = members * clans;
	setup.Party = party;   // T310
	setup.NoWell = noWell;   // T402
	setup.CampPatches = !graph.empty() && patches && era;   // T118 (the patches need the content's node definitions)
	setup.Clans = clans;
	setup.Combat = combat;
	setup.HostileClans = hostile;
	if (clans > 1)   // the budgets of the scale runs: without them a goal across water makes searches over the whole map (seed 1, 3 clans, did not pass 300 s in a quarter of an hour)
	{
		setup.PlanBudget = 4;
		setup.PlanCells = 20000;
		setup.PathCache = 128;
		setup.ThinkPerFrame = 6;
	}
	setup.Telemetry = path.empty() ? nullptr : &sink;
	setup.TelemetryEvery = every;
	if (game) { setup.GameStart = true; setup.ClanApart = 90.0f; }   // (`clan new` asks ClanWorld::ChooseHome for 90 m apart)
	const auto setUp = std::chrono::steady_clock::now();
	GB::SimRun run(setup);
	const double setUpSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - setUp).count();
	std::vector<double> stepMs;   // T399 (--timing): each step's wall time
	double tribesMs = 0.0, bodiesMs = 0.0, combatMs = 0.0;   // (and where it went, summed)
	if (!run.Ok()) { std::fprintf(stderr, "the run could not start: %s\n", run.Error().c_str()); sink.Stop(); return 1; }
	if (fromPlan)   // H2: the band chose this place for good in the nomad phase: the clan starts settled (Tribe::SettleAt: it never moves its camp away)
		if (const std::string why = run.Brain().SettleAt(run.Brain().Config.Economy.Camp); !why.empty())
			std::fprintf(stderr, "from the plan: the clan is not settled: %s\n", why.c_str());
	if (game)   // where each clan settled and dug its well: GB.exe's `clan list` and `entity info "Well <clan>"` say the same
	{
		const GB::SimView view = run.View();
		size_t k = 0;
		for (const auto& c : run.Clans().All())
		{
			const glm::vec2 camp = c->Folk->Config.Economy.Camp;
			const GB::EntityId well = view.Entities->FindByName(k++ == 0 ? std::string("Well") : "Well " + c->Name);
			const glm::vec4 at = well != GB::NullEntity ? view.Entities->WorldMatrix(well)[3] : glm::vec4(0.0f);
			std::fprintf(stderr, "game start: %s camp (%.1f, %.1f), well (%.1f, %.1f)\n", c->Name.c_str(), static_cast<double>(camp.x), static_cast<double>(camp.y), static_cast<double>(at.x), static_cast<double>(at.z));
		}
	}
	run.Director().SetStakes(true);   // §6.2 A: a run is the god's game (only the director reads it: --report says the day of the defeat)
	if (!graph.empty())   // T118: where each clan settled, and on which of the graph's sites
	{
		std::vector<std::pair<std::string, const GB::Tribe*>> camps;
		if (run.Clans().Count() > 1) for (const auto& c : run.Clans().All()) camps.emplace_back(c->Name, c->Folk);
		else camps.emplace_back("Clan 1", &run.Brain());
		for (const auto& [name, folk] : camps)
		{
			const glm::vec2 camp = folk->Config.Economy.Camp;
			int site = -1;
			float off = 1e9f;
			for (const GB::SettlementSite& s : world.Settlements) if (glm::distance(s.Position, camp) <= s.Radius && glm::distance(s.Position, camp) < off) { off = glm::distance(s.Position, camp); site = s.Rank; }
			const std::string where = site >= 0 ? "graph site " + std::to_string(site) + ", " + std::to_string(static_cast<int>(off)) + " m from its centre" : std::string("not on a graph site");
			std::fprintf(stderr, "camp of %s at (%.1f, %.1f), ground %.2f (terrain %.2f): %s\n", name.c_str(), static_cast<double>(camp.x), static_cast<double>(camp.y), static_cast<double>(folk->Config.Economy.CampY),
				static_cast<double>(world.TerrainRef->GetHeight(camp.x, camp.y)), where.c_str());
		}
	}
	if (!graph.empty() && !run.Spots().empty())   // D55 (documentation/01_diseno/NIVELES.md): what each starting camp has around it, and whether the menu would keep this seed
	{
		GB::StartViabilityRules rules;
		std::ifstream in(std::string(GB_ASSETS_DIR) + "/data/presets.json", std::ios::binary);
		const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		if (!text.empty() && text.find("\"viability\"") != std::string::npos)
			if (const std::string error = GB::ParseStartViabilityRules(text, rules); !error.empty()) std::fprintf(stderr, "presets.json: %s (the defaults are used)\n", error.c_str());
		const auto judged = std::chrono::steady_clock::now();
		const std::vector<GB::StartReach> starts = GB::MeasureStarts(world, run.Spots(), clans, rules);
		const std::string why = GB::JudgeStarts(starts, static_cast<int>(world.Settlements.size()), clans, rules);
		const std::string coarse = GB::StartSitesViability(world.Settlements, clans, rules);
		auto m = [](float d) { return d >= 1e8f ? -1 : static_cast<int>(std::lround(d)); };
		for (size_t i = 0; i < starts.size(); ++i)
		{
			const GB::StartReach& s = starts[i];
			std::printf("start: seed %u clan %zu site %d camp (%.0f, %.0f) water %d (graph %d) flint %d stone %d food %d (%d within %.0f m) branches %d\n", seed, i + 1, s.Site,
				static_cast<double>(s.Camp.x), static_cast<double>(s.Camp.y), m(s.Water), m(s.SiteWater), m(s.Flint), m(s.Stone), m(s.Food), s.FoodNear, static_cast<double>(rules.FoodRadius), m(s.Wood));
		}
		std::printf("start viability: seed %u, %zu sites, %zu nodes: %s; by the graph alone: %s (%.2f s)\n", seed, world.Settlements.size(), run.Spots().size(), why.empty() ? "ok" : why.c_str(),
			coarse.empty() ? "ok" : coarse.c_str(), std::chrono::duration<double>(std::chrono::steady_clock::now() - judged).count());
		std::fflush(stdout);
	}
	if (startOnly) return 0;

	constexpr double kDay = 1200.0;
	constexpr double kYearDays = 4.0;   // Life.DaysPerYear
	const double total = (years > 0.0 ? years * kYearDays : days) * kDay;
	std::string reason;
	std::vector<int> peakAlive;
	double lastGrowth = 0.0;
	const auto t0 = std::chrono::steady_clock::now();
	double done = 0.0;
	int lastDay = 0;
	if (setup.Telemetry) WriteWorld(run, sink, 0.0);
	// T195: the director's orders, in the order of their day (two on the same day keep the order of the line); each runs between steps, at its
	// exact time, and its reply is printed
	std::stable_sort(orders.begin(), orders.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
	size_t nextOrder = 0;
	GB::AlertBoard alerts;   // T220 (--report: how many of each the god would have seen)
	std::map<const GB::Tribe*, std::pair<double, long>> foodIn;   // D47 (--report): each clan's day start and the food it brought in before it
	std::map<const GB::Tribe*, double> livedFor;   // T277 (--report): each clan's member-seconds alive (the person-days the meals are divided by)
	const GB::AlertRules alertRules = era ? era->Alerts : GB::AlertRules{};
	auto runOrders = [&]()
	{
		for (; nextOrder < orders.size() && orders[nextOrder].first * kDay <= done + 1e-6; ++nextOrder)
		{
			std::vector<std::string> words;
			for (size_t s = 0, e; s < orders[nextOrder].second.size(); s = e + 1)
			{
				e = orders[nextOrder].second.find(' ', s);
				if (e == std::string::npos) e = orders[nextOrder].second.size();
				if (e > s) words.push_back(orders[nextOrder].second.substr(s, e - s));
			}
			const GB::DirectorReply reply = run.Director().Command(words);
			std::fprintf(stderr, "director (day %.2f) %s: %s %s\n", done / kDay, orders[nextOrder].second.c_str(), reply.Ok ? "ok" : "refused", reply.Text.c_str());
		}
	};
	// the buildings of a clan's village, for the layout's measure (GB/Game/VillageLayout.h)
	auto layoutPieces = [](const GB::Tribe& t)
	{
		std::vector<GB::LayoutPiece> pieces;
		for (const GB::Tribe::SettlementSite& s : t.SettlementSites())
			for (const auto& [id, def] : *t.Buildings())
				if (def.Name == s.Building) { pieces.push_back({ &def, s.Pos, s.Yaw, s.State.Done }); break; }
		return pieces;
	};
	std::map<const GB::Tribe*, std::set<std::string>> rebuilt, arrived;   // in-place upgrades and newcomers seen during the run
	auto tribesNow = [&run]
	{
		std::vector<const GB::Tribe*> now;
		if (run.Clans().Count() > 1) for (const auto& c : run.Clans().All()) now.push_back(c->Folk);
		else now.push_back(&run.Brain());
		return now;
	};
	auto writeLayout = [&](const std::string& file)   // --layout=<file.csv>: every building, by clan, in its village's frame
	{
		if (file.empty()) return;
		std::ofstream csv(file, std::ios::binary);
		csv << GB::LayoutCsvHeader();
		std::vector<std::pair<std::string, const GB::Tribe*>> all;
		if (run.Clans().Count() > 1) for (const auto& c : run.Clans().All()) all.emplace_back(c->Name, c->Folk);
		else all.emplace_back("Clan 1", &run.Brain());
		for (const auto& [name, t] : all) if (t->Buildings()) csv << GB::LayoutCsv(name, t->VillageFrame(), layoutPieces(*t));
		std::ofstream log(file + ".journal.txt", std::ios::binary);   // (and each clan's journal beside it: when and why each site was started)
		for (const auto& [name, t] : all) for (const std::string& line : t->Log()) log << name << ": " << line << "\n";
		std::fprintf(stderr, "layout: %s written\n", file.c_str());
	};
	while (done < total && !g_Stop)
	{
		runOrders();
		double chunk = std::min(60.0, total - done);
		if (nextOrder < orders.size() && orders[nextOrder].first * kDay > done) chunk = std::min(chunk, orders[nextOrder].first * kDay - done);
		if (timing)   // one step at a time (SimRun::Run of one step is one Frame, the same run): the cost of each
		{
			const long frames = static_cast<long>(chunk / static_cast<double>(setup.Step) + 0.5);
			for (long f = 0; f < frames; ++f)
			{
				run.Run(static_cast<double>(setup.Step));
				const GB::SimRun::StepCost& cost = run.LastCost();
				stepMs.push_back(cost.Ms);
				tribesMs += cost.TribesMs;
				bodiesMs += cost.BodiesMs;
				combatMs += cost.CombatMs;
			}
		}
		else run.Run(chunk);
		done += chunk;
		if (report)   // D47: the food each clan brought in over the run (the tribe keeps only today's and yesterday's): yesterday's, at each new day of its
		{
			std::vector<const GB::Tribe*> now;
			if (run.Clans().Count() > 1) for (const auto& c : run.Clans().All()) now.push_back(c->Folk);
			else now.push_back(&run.Brain());
			for (const GB::Tribe* t : now)
			{
				auto [it, fresh] = foodIn.try_emplace(t, t->Economy().DayStart, 0L);
				if (!fresh && it->second.first != t->Economy().DayStart) { it->second.second += t->Economy().FoodYesterday; it->second.first = t->Economy().DayStart; }
				for (const GB::TribeMember& m : t->Members()) if (!m.Dead) livedFor[t] += chunk;   // T277
			}
		}
		if (report) for (const GB::Tribe* t : tribesNow())   // the log is a ring: keep each rebuilding as it happens
			for (const std::string& line : t->Log())
				if (const size_t at = line.find(" becomes "); at != std::string::npos && line.find(": ", at) != std::string::npos) rebuilt[t].insert(line);
				else if (line.find(" comes to live in the village") != std::string::npos) arrived[t].insert(line);
		if (report && run.Clans().Count() > 0) alerts.Look(run.Clans(), alertRules);   // T220: the god's alerts, read off the clans (nothing in the run reads them)
		const std::vector<int> alive = AliveByClan(run);
		peakAlive.resize(alive.size(), 0);
		for (size_t i = 0; i < alive.size(); ++i) if (alive[i] > peakAlive[i]) { peakAlive[i] = alive[i]; lastGrowth = done; }
		if (stopClanDead) for (size_t i = 0; i < alive.size(); ++i) if (alive[i] == 0 && peakAlive[i] > 0) reason = "clan " + std::to_string(i) + " died out";
		if (stopExtinct && std::all_of(alive.begin(), alive.end(), [](int n) { return n == 0; })) reason = "every clan died out";
		if (stagnantDays > 0.0 && done - lastGrowth >= stagnantDays * kDay) reason = "no clan has grown its best population for " + std::to_string(static_cast<int>(stagnantDays)) + " days";
		if (!reason.empty()) { std::fprintf(stderr, "stop condition: %s (day %.1f)\n", reason.c_str(), done / kDay); break; }
		if (static_cast<int>(done / kDay) != lastDay)
		{
			lastDay = static_cast<int>(done / kDay);
			if (setup.Telemetry) WriteWorld(run, sink, done);
			if (!layoutCsv.empty() && std::find(layoutAt.begin(), layoutAt.end(), lastDay) != layoutAt.end())
				writeLayout(layoutCsv.substr(0, layoutCsv.rfind('.')) + ".day" + std::to_string(lastDay) + ".csv");
			std::fprintf(stderr, "day %d / %.0f  (%.0f s of wall time)\n", lastDay, days, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
		}
	}
	run.Finish();
	if (timing)
	{
		std::vector<double> sorted = stepMs;
		std::sort(sorted.begin(), sorted.end());
		auto at = [&sorted](double q) { return sorted.empty() ? 0.0 : sorted[std::min(sorted.size() - 1, static_cast<size_t>(q * static_cast<double>(sorted.size())))]; };
		std::fprintf(stderr, "timing: set up %.2f s, %zu resource nodes, %zu steps: p50 %.3f ms, p95 %.3f ms, max %.1f ms\n", setUpSeconds, run.Nodes(), sorted.size(), at(0.5), at(0.95), sorted.empty() ? 0.0 : sorted.back());
		double sum = 0.0;
		for (const double ms : stepMs) sum += ms;
		const double n = std::max<double>(1.0, static_cast<double>(stepMs.size()));
		std::fprintf(stderr, "timing: a step %.3f ms on average: clans %.3f, bodies %.3f, combat %.3f, the rest (gameplay, resources, rules, buildings, walls) %.3f\n", sum / n, tribesMs / n, bodiesMs / n, combatMs / n, (sum - tribesMs - bodiesMs - combatMs) / n);
	}
	if (setup.Telemetry) WriteWorld(run, sink, done);
	// T204: the society of the last day, when the clan world's clock stopped short of closing it (one clan: the clan world does not run, no rows)
	if (setup.Telemetry && run.Clans().Count() > 1 && run.Clans().Days() < static_cast<int>(std::lround(done / kDay)))
		GB::WriteSocietyDays(run.Clans(), sink, run.Clans().Time(), static_cast<int>(std::lround(done / kDay)));
	sink.Stop(done);
	const GB::TelemetryStats st = sink.Stats();
	std::fprintf(stderr, "%s after %.2f days: %llu samples, %llu dropped, %llu events, %d violations\n", g_Stop ? "stopped" : "finished", done / kDay,
		static_cast<unsigned long long>(st.SamplesWritten), static_cast<unsigned long long>(st.SamplesDropped), static_cast<unsigned long long>(st.EventsWritten), run.Monitor().Violations());
	writeLayout(layoutCsv);
	if (report)
	{
		// T14: the weather of the run, day by day (the clans share it: the first clan's clock), and the wet days of each season
		{
			const GB::SeasonClock& sky = run.Brain().Config.Seasons;
			std::map<std::string, std::map<std::string, int>> bySeason;
			std::string days;
			for (int d = 0; static_cast<double>(d) * kDay < done; ++d)
			{
				const double at = (static_cast<double>(d) + 0.5) * kDay;
				const std::string w = sky.WeatherAt(at);
				const std::string season = GB::SeasonClock::Name(sky.At(at));
				++bySeason[season][w];
				++bySeason[season]["days"];
				days += w == "clear" ? '.' : w == "lightrain" ? 'l' : w == "rain" ? 'r' : w == "storm" ? 's' : w == "snow" ? 'n' : w == "blizzard" ? 'b' : '?';
			}
			std::fprintf(stderr, "\nclimate: seed %u, days %s (. clear, l light rain, r rain, s storm, n snow, b blizzard)\n", sky.Climate.Seed, days.c_str());
			std::fprintf(stderr, "climate: 4 seasons of %.0f days (%.0f s; days of %.0f s), a year of %.0f days\n", static_cast<double>(sky.SeasonSeconds / run.Brain().Config.Needs.DaySeconds),
				static_cast<double>(sky.SeasonSeconds), static_cast<double>(run.Brain().Config.Needs.DaySeconds), 4.0 * static_cast<double>(sky.SeasonSeconds / run.Brain().Config.Needs.DaySeconds));   // T395
			for (const char* season : { "spring", "summer", "autumn", "winter" })
			{
				const auto it = bySeason.find(season);
				if (it == bySeason.end()) continue;
				const std::map<std::string, int>& n = it->second;
				auto of = [&](const char* k) { const auto f = n.find(k); return f == n.end() ? 0 : f->second; };
				std::fprintf(stderr, "climate: %s %d days: %d wet (%d rain on the fields: %d light, %d rain, %d storm; %d snow, %d blizzard)\n", season, of("days"),
					of("days") - of("clear"), of("lightrain") + of("rain") + of("storm"), of("lightrain"), of("rain"), of("storm"), of("snow"), of("blizzard"));
			}
		}
		std::vector<const GB::Tribe*> tribes;
		if (run.Clans().Count() > 1) for (const auto& c : run.Clans().All()) tribes.push_back(c->Folk);
		else tribes.push_back(&run.Brain());
		for (const GB::Tribe* t : tribes)
		{
			int alive = 0;
			for (const GB::TribeMember& m : t->Members()) if (!m.Dead) ++alive;
			std::string goals;
			for (const std::string& g : t->Knowledge().Goals()) goals += g + " ";
			std::fprintf(stderr, "\n==== %d alive, knows %zu technologies, %zu households, %zu fields (wants %d), store %d slots used; goals: %s\n%s\n%s\n%s\n", alive, t->Knowledge().Clan().size(),
				t->Households().size(), t->Economy().Fields.size(), t->Zones().FieldsWanted(*t), t->Store().UsedSlots(), goals.c_str(), t->SettlementReport().c_str(),
				t->FieldReport().c_str(), t->EconomyReport().c_str());
			for (const GB::BuildingNeed& n : t->PublicBuildingNeeds()) std::fprintf(stderr, "  needs %s (%.2f): %s\n", n.Building.c_str(), n.Urgency, n.Why.c_str());
			if (const std::string verbs = GB::TechVerbs::Report(*t); !verbs.empty()) std::fprintf(stderr, "  %s\n", verbs.c_str());   // T322 (only with "verbs" in the data)
			std::fprintf(stderr, "  housing: %d beds; %s\n", t->Beds(), t->Housing().Summary().c_str());   // H3 (GB/Game/Housing.h)
			if (const GB::LayoutFrame frame = t->VillageFrame(); frame.Grammar && t->Buildings())   // the layout of the village, measured (GB/Game/VillageLayout.h)
			{
				const std::vector<GB::LayoutPiece> pieces = layoutPieces(*t);
				std::fprintf(stderr, "  %s\n  %s\n  %s\n", t->Village().Line().c_str(), GB::LayoutLine(GB::MeasureLayout(frame, pieces)).c_str(),
					GB::TradesLine(GB::MeasureTrades(pieces), t->HouseholdCommute()).c_str());   // phase 3: the trades' footprint
				{   // the territory: how far the clan works (its reach, with its people's share) and how far its buildings stand past the core
					const GB::WorkReach::Area& reach = t->Reach().Now(t->Context());
					float core = 0.0f, edge = 0.0f;
					for (const char* z : { "civic", "sacred", "market" })
						if (const auto b = frame.Grammar->Bands.find(z); b != frame.Grammar->Bands.end()) core = std::max(core, b->second.y);
					int past = 0;
					for (const GB::LayoutPiece& p : pieces)
						if (p.Done) { const float d = glm::distance(p.Pos, frame.Centre); edge = std::max(edge, d); past += d > core ? 1 : 0; }
					std::fprintf(stderr, "  territory: reach %.0f m (people +%.0f m), %.1f ha; core %.0f m, bands +%.0f m, edge %.0f m, %d of %zu buildings past the core\n",
						static_cast<double>(reach.Radius), static_cast<double>(reach.PeopleMetres), 3.14159 * static_cast<double>(reach.Radius * reach.Radius) / 10000.0,
						static_cast<double>(core), static_cast<double>(frame.Grow), static_cast<double>(edge), past, pieces.size());
					std::string ups;
					int upgrades = 0;
					for (const std::string& line : rebuilt[t])
						{
							++upgrades;
							if (upgrades <= 6) ups += (ups.empty() ? "" : "; ") + line.substr(7);
						}
					std::fprintf(stderr, "  upgrades: %d%s%s\n", upgrades, ups.empty() ? "" : ": ", ups.c_str());
					std::fprintf(stderr, "  newcomers: %zu\n", arrived[t].size());
				}
				{   // the work places by their resource (BuildingDef::Works) and the houses of the households that work them (Tribe::HouseholdWork)
					std::string works;
					const std::vector<GB::Tribe::SettlementSite> sites = t->SettlementSites();
					auto defOf = [&](const std::string& name) -> const GB::BuildingDef* {
						for (const auto& [id, def] : *t->Buildings()) if (def.Name == name) return &def;
						return nullptr; };
					for (const GB::Tribe::SettlementSite& s : sites)
					{
						const GB::BuildingDef* def = defOf(s.Building);
						if (!def || def->Works.empty()) continue;
						float gap = -1.0f;
						for (const std::string& e : def->Layout.Seek)
							if (GB::LayoutSeeksResource(e) && frame.ResourceGap)
								if (const float g = frame.ResourceGap(e, s.Pos); gap < 0.0f || g < gap) gap = g;
						char b[200];
						std::snprintf(b, sizeof b, "%s%s%s at %.0f m from the camp, %.0f m from its resource", works.empty() ? "" : "; ", s.Building.c_str(),
							s.State.Done ? "" : " (building)", static_cast<double>(glm::distance(s.Pos, t->Config.Economy.Camp)), static_cast<double>(gap));
						works += b;
						for (const GB::Tribe::Household& h : t->Households())
						{
							glm::vec2 at{ 0.0f };
							if (h.Home.empty() || !t->HouseholdWork(h.Id, at) || glm::distance(at, s.Pos) > 0.5f) continue;
							for (const GB::Tribe::SettlementSite& home : sites)
								if (home.Name == h.Home)
								{
									std::snprintf(b, sizeof b, ", house of %s %.0f m from it", h.Id.c_str(), static_cast<double>(glm::distance(home.Pos, s.Pos)));
									works += b;
								}
						}
					}
					std::string brought;
					for (const auto& [item, n] : t->Economy().Brought) if (n >= 10) brought += " " + item + " " + std::to_string(n);
					std::fprintf(stderr, "  works: %s; brought in:%s\n", works.empty() ? "none" : works.c_str(), brought.empty() ? " -" : brought.c_str());
				}
				{
					// step 4: what its trade does to it: goods out and in (units/deals), what it gathers for others, relies on, supplies itself again
					const GB::TradeLedger& L = t->Economy().Trade;
					auto flows = [](const std::map<std::string, GB::TradeFlow>& m) {
						std::string s;
						for (const auto& [item, f] : m) if (f.Units > 0) s += " " + item + " " + std::to_string(f.Units) + "/" + std::to_string(f.Deals);
						return s.empty() ? std::string(" -") : s; };
					auto floats = [](const std::map<std::string, float>& m) {
						std::string s;
						char b[64];
						for (const auto& [item, v] : m) { std::snprintf(b, sizeof b, " %s %.1f", item.c_str(), static_cast<double>(v)); s += b; }
						return s.empty() ? std::string(" -") : s; };
					std::string lost;
					for (const auto& [item, n] : L.Lost) lost += " " + item + " " + std::to_string(n);
					std::fprintf(stderr, "  economy: out%s; in%s; export%s; relied%s; self%s; lost%s; contracts %d; food %.1f days\n", flows(L.Out).c_str(),
						flows(L.In).c_str(), floats(L.Export).c_str(), floats(L.Relied).c_str(), floats(L.SelfSupply).c_str(), lost.empty() ? " -" : lost.c_str(),
						L.Contracts, static_cast<double>(t->FoodDays()));
				}
				int fields = 0, south = 0, wet = 0;   // where the fields lie from the camp: the sun's side (+z) and the water's (VillageLayoutRules::FieldSouth, FieldWater)
				for (const GB::Field& fl : t->Economy().Fields)
				{
					const glm::vec2 d = fl.Centre() - t->Config.Economy.Camp;
					++fields;
					if (d.y > 0.0f) ++south;
					if (glm::dot(frame.WaterDir, frame.WaterDir) > 1e-6f && glm::dot(d, frame.WaterDir) > 0.0f) ++wet;
				}
				int streets = 0, worn = 0, trodden = 0;   // the streets and plaza as trails (TrailRules::StreetWear), and the cells worn in all
				const GB::TrailState& tr = t->Trails();
				if (tr.Ready())
				{
					for (const glm::vec2& p : GB::LayoutStreetPoints(frame, tr.Cell()))
						if (GB::TrailTier tier = tr.TierAt(p, t->Config.Trails); ++streets, tier >= GB::TrailTier::Worn) ++worn;
					for (int k = 0; k < tr.Side() * tr.Side(); ++k)
						if (tr.TierAt(k, t->Config.Trails) >= GB::TrailTier::Worn) ++trodden;
				}
				std::fprintf(stderr, "  streets: %d/%d points worn; %d cells worn or paved\n", worn, streets, trodden);
				std::fprintf(stderr, "  fields: %d, %d south of the camp, %d towards the water%s\n", fields, south, wet, glm::dot(frame.WaterDir, frame.WaterDir) > 1e-6f ? "" : " (no water known)");
			}
			std::fprintf(stderr, "  tiers: %s\n", GB::TechTiers::Text(*t).c_str());   // T323: the open step of the tree and what the next one waits for
			std::fprintf(stderr, "  %s\n", GB::MaterialAges::Text(*t).c_str());   // the age of the material and what the clan prospects for
			{   // the stone of its buildings (GB/Game/Masonry.h): how many of each kind and what they give the clan
				const std::string stones = t->MasonryReport();
				std::map<std::string, int> kinds;
				std::string total;
				size_t at = 0;
				while (at < stones.size())
				{
					const size_t end = stones.find('\n', at);
					const std::string line = stones.substr(at, end == std::string::npos ? std::string::npos : end - at);
					at = end == std::string::npos ? stones.size() : end + 1;
					if (line.rfind("the clan: ", 0) == 0) { total = line.substr(10); continue; }
					const size_t colon = line.find("): ");
					if (colon != std::string::npos) ++kinds[line.substr(colon + 3, line.find(' ', colon + 3) - colon - 3)];
				}
				std::string text;
				for (const auto& [kind, n] : kinds) text += (text.empty() ? "" : ", ") + std::to_string(n) + " " + kind;
				std::fprintf(stderr, "  stones: %s%s\n", text.empty() ? "no building of a kind of stone" : text.c_str(), total.empty() ? "" : (" - " + total).c_str());
			}
			{   // O5: the work reach (the line of `game reach`)
				int id = 0;
				for (const auto& c : run.Clans().All()) if (c->Folk == t) id = static_cast<int>(c->Id);
				std::fprintf(stderr, "  %s\n", GB::WorkReach::Line(id, t->Reach().Now(t->Context())).c_str());
			}
			// T248: where the store's things lie (in its store buildings or by the fire)
			const GB::StoreLayout layout = GB::StoreLayout::Of(*t);
			std::string lay;
			for (const GB::StoreLayout::Place& p : layout.Places()) lay += " " + p.Name + " " + std::to_string(p.Units()) + "/" + std::to_string(p.FoodRoom + p.Room) + ";";
			std::fprintf(stderr, "  store layout: %d in buildings, %d by the fire;%s\n", layout.InBuildings(), layout.AtCampUnits(), lay.c_str());
			std::fprintf(stderr, "  store upgrades %d (%zu being built); food lost lately %d\n", t->Stores().Upgraded(), t->Stores().Upgrades().size(),
				t->Stores().SpoiledLately(t->Time(), t->Config.Econ.Logistics.SpoilMemory));   // T256
			// D47: the food stores standing and how full they are; the food brought in over the run, what of it went off and what is kept now
			int foodStores = 0, held = 0, room = 0;
			for (const GB::StoreLayout::Place& p : layout.Places()) if (p.FoodRoom > 0) { ++foodStores; held += p.Units(); room += p.FoodRoom + p.Room; }
			long brought = 0;
			if (const auto f = foodIn.find(t); f != foodIn.end()) brought = f->second.second;
			brought += t->Economy().FoodToday;
			int spoiled = 0, kept = 0;
			for (const auto& [item, n] : t->Economy().Spoiled) if (t->IsFood(item)) spoiled += n;
			for (const GB::ItemSlot& s : t->Store().Stacks()) if (t->IsFood(s.Id)) kept += s.Count;
			std::fprintf(stderr, "  food stores %d, %d%% full; food brought in %ld, went off %d (%.1f%%), kept %d; food days %.1f\n", foodStores, room > 0 ? 100 * held / room : 0, brought, spoiled,
				brought > 0 ? 100.0 * spoiled / static_cast<double>(brought) : 0.0, kept, static_cast<double>(t->FoodDays()));
			// T277: what its people ate (GB/Game/MealLog.h): the meals, where they came from, and the nutrition a person had a day on average
			{
				const GB::MealLog& meals = t->Meals();
				const double personDays = livedFor.count(t) ? livedFor[t] / kDay : 0.0;
				std::string from, foods;
				for (const auto& [source, n] : meals.BySource()) from += " " + source + " " + std::to_string(n.Units) + ";";
				for (const auto& [item, n] : meals.ByItem()) foods += " " + item + " " + std::to_string(n.Units) + " (" + std::to_string(std::lround(n.Nutrition)) + ");";
				std::fprintf(stderr, "  meals %ld, nutrition %.0f over %.1f person-days: %.1f a person a day, %.2f meals; from:%s\n  meals by food (units (nutrition)):%s\n", meals.Total().Units,
					meals.Total().Nutrition, personDays, personDays > 0.0 ? meals.Total().Nutrition / personDays : 0.0, personDays > 0.0 ? static_cast<double>(meals.Total().Units) / personDays : 0.0,
					from.c_str(), foods.c_str());
			}
		}
		// T277: the table of meals, food by clan (units / nutrition), and the nutrition a person had a day
		{
			std::map<std::string, std::vector<GB::MealLog::Tally>> table;
			for (size_t k = 0; k < tribes.size(); ++k)
				for (const auto& [item, n] : tribes[k]->Meals().ByItem()) { auto& row = table[item]; row.resize(tribes.size()); row[k] = n; }
			std::string head = "\nmeals (units / nutrition)    ";
			for (size_t k = 0; k < tribes.size(); ++k) head += "      clan " + std::to_string(k + 1) + "   ";
			std::fprintf(stderr, "%s         all\n", head.c_str());
			std::vector<GB::MealLog::Tally> sum(tribes.size());
			auto line = [&](const std::string& what, const std::vector<GB::MealLog::Tally>& row)
			{
				GB::MealLog::Tally all;
				std::string s;
				char b[64];
				for (size_t k = 0; k < tribes.size(); ++k)
				{
					const GB::MealLog::Tally n = k < row.size() ? row[k] : GB::MealLog::Tally{};
					std::snprintf(b, sizeof b, " %6ld / %6.0f", n.Units, n.Nutrition);
					s += b;
					all.Units += n.Units;
					all.Nutrition += n.Nutrition;
				}
				std::snprintf(b, sizeof b, " %6ld / %6.0f", all.Units, all.Nutrition);
				std::fprintf(stderr, "  %-26s%s%s\n", what.c_str(), s.c_str(), b);
			};
			for (const auto& [item, row] : table)
			{
				line(item, row);
				for (size_t k = 0; k < row.size(); ++k) { sum[k].Units += row[k].Units; sum[k].Nutrition += row[k].Nutrition; }
			}
			line("total", sum);
			std::string per = "  nutrition a person a day    ";
			for (const GB::Tribe* t : tribes)
			{
				char b[32];
				const double personDays = livedFor.count(t) ? livedFor[t] / kDay : 0.0;
				std::snprintf(b, sizeof b, " %15.1f", personDays > 0.0 ? t->Meals().Total().Nutrition / personDays : 0.0);
				per += b;
			}
			std::fprintf(stderr, "%s\n", per.c_str());
		}
		// T260: footprints that overlap at the end (sites, buildings and fields of every clan: GB/Game/GroundFootprint.h)
		{
			const GB::SimView view = run.View();
			const auto* defs = run.Brain().Buildings();
			if (view.Entities && view.Gameplay && defs)
			{
				const std::vector<GB::GroundRect> ground = GB::WorldGround(*view.Entities, *view.Gameplay, *defs, run.Clans().Count() > 0 ? &run.Clans() : nullptr, &run.Brain());
				const auto pairs = GB::OverlappingPairs(ground);
				std::fprintf(stderr, "\nfootprints: %zu, %zu overlapping pairs\n", ground.size(), pairs.size());
				for (const auto& [a, b] : pairs) std::fprintf(stderr, "  overlap: %s / %s\n", ground[a].What.c_str(), ground[b].What.c_str());
			}
		}
		// the building ensembles of each clan (GB/Game/Ensembles.h): which stand and how far the others are
		{
			std::fprintf(stderr, "\nensembles:\n");
			if (run.Clans().Count() > 0)
				for (const auto& c : run.Clans().All()) std::fprintf(stderr, "  %s\n%s", c->Name.c_str(), c->Folk->EnsembleReport().c_str());
			else std::fprintf(stderr, "%s", run.Brain().EnsembleReport().c_str());
		}
		// V1: how big the world's history and its memories grew (bounded: GB/Game/History.h)
		const GB::WorldHistory& past = run.Clans().Past();
		std::map<std::string, int> kinds;
		for (const GB::HistoryEvent& e : past.Events()) ++kinds[e.Kind];
		std::string list;
		for (const auto& [k, n] : kinds) list += " " + k + " " + std::to_string(n);
		std::fprintf(stderr, "\nhistory: %zu events, %zu memories;%s\n", past.Events().size(), past.MemoryCount(), list.c_str());
		// V2: rumours: memories heard from someone, and of them those about another clan's event (news that crossed between clans)
		int heard = 0, crossed = 0;
		for (const auto& c : run.Clans().All())
			for (const GB::TribeMember& m : c->Folk->Members())
				if (const std::vector<GB::Recollection>* mem = past.MemoriesOf(m.Name))
					for (const GB::Recollection& r : *mem)
					{
						if (r.How != "heard") continue;
						++heard;
						if (const GB::HistoryEvent* e = past.Find(r.Event); e && e->Clan >= 0 && e->Clan != c->Id) ++crossed;
					}
		// (measured where a rumour is told across clans: an envoy telling news of its own clan; a member who moved keeps its memories but is not a rumour)
		std::vector<double> told = past.Crossings;
		std::sort(told.begin(), told.end());
		double sum = 0.0;
		for (double d : told) sum += d;
		std::fprintf(stderr, "history: rumours %d heard, %d of another clan's events; %zu told across clans, %.2f days after the event on average (median %.2f, quickest %.2f)\n", heard, crossed,
			told.size(), told.empty() ? 0.0 : sum / static_cast<double>(told.size()) / kDay, told.empty() ? 0.0 : told[told.size() / 2] / kDay, told.empty() ? 0.0 : told.front() / kDay);
		// T204 (S1): how each society stands (GB/Game/SocietyMetrics.h; only reads), and the world
		std::fprintf(stderr, "\n");
		if (run.Clans().Count() > 1)
		{
			const std::vector<GB::SocietyMeasure> societies = GB::MeasureSocieties(run.Clans());
			for (const GB::SocietyMeasure& m : societies) std::fprintf(stderr, "%s\n", GB::SocietyLine(m).c_str());
			std::fprintf(stderr, "%s\n", GB::SocietyWorldLine(GB::MeasureWorld(run.Clans(), societies)).c_str());
		}
		else std::fprintf(stderr, "%s\n", GB::SocietyLine(GB::MeasureSociety(run.Brain(), era ? era->Metrics : GB::SocietyMetricRules{}, 0)).c_str());
		// T220: the god's alerts raised over the run (looked at once a minute of game, as WorldAlerts.h; a dismissal is the player's: none here)
		std::fprintf(stderr, "alerts raised: %s; still up at the end: %zu\n", alerts.RaisedLine().c_str(), alerts.Shown().size());
		std::fprintf(stderr, "building walls: %zu circles, grid redone %d times, %d members moved out of a new wall; paths %ld, failed %ld\n", run.Walls().Circles,
			run.Walls().Syncs, run.Walls().Evicted, run.Navigation().Stats().Paths, run.Navigation().Stats().Failed);   // T6
		std::fprintf(stderr, "\n%s\n", run.Director().ReportLine().c_str());   // D43/T241/§6.2: the faith of each clan, the votes, the skeptics, the defeat (only the director's)
		std::fprintf(stderr, "%s\n", run.Director().StageReport().c_str());   // D48: the stage of the legacy, its goals and the day it was won
		if (!orders.empty()) std::fprintf(stderr, "\n%s\n", run.Director().Status().c_str());   // T195 (only a run with orders: the report of one without stays as it was)
	}
	for (const GB::SimFinding& f : run.Monitor().Findings())   // what broke an invariant, so a run left alone says it
		std::fprintf(stderr, "violation %s: %s: %s (x%d, %.0f..%.0f s)\n", f.Check.c_str(), f.Subject.c_str(), f.What.c_str(), f.Count, f.First, f.Last);
	return 0;
}
