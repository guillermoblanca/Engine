// GBSim --nomads: the nomad phase of a game on a large world (GB/Game/Nomads.h), with no window: a few bands walk, forage, camp, learn the
// land and settle; the player's band follows the orders of a script.
//
//   GBSim --nomads --seed=7 --world-km=64 --bands=8 --years=3 --out=nomads [--player=0] [--orders=file] [--threads=N] [--maps-every=DAYS]
//
// The orders file has a line per order, "<day> <band> <order>" (the order as ParseBandOrder reads it: auto, goto x z, explore x z [r],
// camp [x z], forage [x z], settle [x z]); '#' starts a comment. Writes into --out: report.md (Spanish), status.txt, events.txt,
// handoff.txt (the GBSim line that plays each settled band in full: --from-plan), map_all.ppm (every band, no fog, the materials), map_player.ppm (what the player's band has seen) and, with --maps-every, one map every so
// many days in days/ (tools/world_lab_png.py turns them into PNG).
#include "GB/Core/Jobs.h"
#include "GB/Game/NomadMap.h"
#include "GB/Game/Nomads.h"
#include "GB/Game/SettleBridge.h"
#include "GB/World/Plan/WorldPlanImage.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace
{
	bool NomadArg(const char* a, const char* name, std::string& value)
	{
		const size_t n = std::strlen(name);
		if (std::strncmp(a, name, n) != 0 || a[n] != '=') return false;
		value = a + n + 1;
		return true;
	}

	struct ScriptedOrder { int Day = 0, Band = 0; GB::BandOrder Order; };

	bool LoadOrders(const std::string& path, std::vector<ScriptedOrder>& out)
	{
		std::ifstream in(path);
		if (!in) { std::fprintf(stderr, "cannot read %s\n", path.c_str()); return false; }
		std::string line;
		int number = 0;
		while (std::getline(in, line))
		{
			++number;
			const size_t hash = line.find('#');
			if (hash != std::string::npos) line.resize(hash);
			std::istringstream words(line);
			ScriptedOrder o;
			if (!(words >> o.Day)) continue;
			std::string rest;
			if (!(words >> o.Band) || !std::getline(words, rest))
			{
				std::fprintf(stderr, "%s:%d: expected '<day> <band> <order>'\n", path.c_str(), number);
				return false;
			}
			std::string error;
			if (!GB::ParseBandOrder(rest, o.Order, &error))
			{
				std::fprintf(stderr, "%s:%d: %s\n", path.c_str(), number, error.c_str());
				return false;
			}
			out.push_back(o);
		}
		std::stable_sort(out.begin(), out.end(), [](const ScriptedOrder& a, const ScriptedOrder& b) { return a.Day < b.Day; });
		return true;
	}
}

int RunNomads(int argc, char** argv)
{
	GB::WorldPlanDesc desc;
	desc.Size = 64000.0f;
	GB::NomadParams params;
	float years = 3.0f;
	int mapsEvery = 0;
	std::string out = "nomads", biomes = std::string(GB_ASSETS_DIR) + "/data/world/biomes.json", ordersPath;
	for (int i = 1; i < argc; ++i)
	{
		std::string v;
		if (!std::strcmp(argv[i], "--nomads")) continue;
		else if (NomadArg(argv[i], "--seed", v)) { desc.Seed = static_cast<uint32_t>(std::strtoul(v.c_str(), nullptr, 10)); params.Seed = desc.Seed; }
		else if (NomadArg(argv[i], "--world-km", v)) desc.Size = static_cast<float>(std::atof(v.c_str())) * 1000.0f;
		else if (NomadArg(argv[i], "--bands", v)) params.Bands = std::clamp(std::atoi(v.c_str()), 1, 64);
		else if (NomadArg(argv[i], "--player", v)) params.PlayerBand = std::atoi(v.c_str());
		else if (NomadArg(argv[i], "--years", v)) years = static_cast<float>(std::atof(v.c_str()));
		else if (NomadArg(argv[i], "--out", v)) out = v;
		else if (NomadArg(argv[i], "--orders", v)) ordersPath = v;
		else if (NomadArg(argv[i], "--threads", v)) GB::Jobs::SetThreads(static_cast<uint32_t>(std::max(0, std::atoi(v.c_str()))));
		else if (NomadArg(argv[i], "--maps-every", v)) mapsEvery = std::max(0, std::atoi(v.c_str()));
		else if (NomadArg(argv[i], "--biomes", v)) biomes = v;
		else
		{
			std::fprintf(stderr, "unknown argument '%s'\nusage: GBSim --nomads --seed=N --world-km=64 --bands=8 --years=3 --out=dir [--player=0] [--orders=file] [--threads=N] [--maps-every=DAYS]\n", argv[i]);
			return 2;
		}
	}
	GB::ScalePlanShapes(desc);

	std::vector<ScriptedOrder> orders;
	if (!ordersPath.empty() && !LoadOrders(ordersPath, orders)) return 1;
	GB::WorldBiomeCatalog catalog;
	if (const std::string error = GB::LoadWorldBiomesFile(biomes, catalog); !error.empty()) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }

	const auto t0 = std::chrono::steady_clock::now();
	const GB::WorldPlan plan = GB::BuildWorldPlan(desc, catalog);
	const GB::WorldSummary summary = GB::WorldSummary::Build(plan, catalog);
	GB::NomadWorld world(summary, params);
	const double tWorld = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

	std::filesystem::create_directories(out);
	if (mapsEvery > 0) std::filesystem::create_directories(out + "/days");
	const int days = static_cast<int>(years * 365.0f);
	size_t next = 0;
	const auto t1 = std::chrono::steady_clock::now();
	for (int d = 0; d < days; ++d)
	{
		for (; next < orders.size() && orders[next].Day <= world.Day(); ++next)
			if (!world.Order(orders[next].Band, orders[next].Order))
				std::fprintf(stderr, "day %d: band %d cannot take '%s'\n", world.Day(), orders[next].Band, GB::DescribeBandOrder(orders[next].Order).c_str());
		world.Step();
		if (mapsEvery > 0 && world.Day() % mapsEvery == 0)
		{
			char name[64];
			std::snprintf(name, sizeof name, "/days/day_%05d.ppm", world.Day());
			GB::WritePpm(GB::RenderNomadMap(plan, catalog, world, -1, 1, false, 2), out + name);
		}
	}
	const double tSim = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();

	{
		// H4: the local lineages each band's village lives among (the plan's populations within the land it works)
		std::string life = "\n## Fauna y grano de cada poblado\n\n";
		for (const GB::Band& b : world.Bands())
		{
			if (b.State != GB::BandState::Settled) continue;
			uint32_t ci = 0, cj = 0;
			if (!plan.CellOf(b.Position.x, b.Position.y, ci, cj)) continue;
			std::map<uint16_t, int> seen;
			const int r = static_cast<int>(params.SettledRadius / plan.Desc.Cell);
			for (int dj = -r; dj <= r; ++dj)
				for (int di = -r; di <= r; ++di)
				{
					const int i = static_cast<int>(ci) + di, j = static_cast<int>(cj) + dj;
					if (i < 0 || j < 0 || i >= static_cast<int>(plan.N) || j >= static_cast<int>(plan.N) || di * di + dj * dj > r * r) continue;
					for (const auto& v : plan.Life)
						if (const uint16_t q = v[plan.Index(static_cast<uint32_t>(i), static_cast<uint32_t>(j))]; q != GB::kNoPopulation) ++seen[q];
				}
			life += "- " + b.Name + ":";
			bool first = true;
			for (const auto& [q, n] : seen)
			{
				char buf[160];
				std::snprintf(buf, sizeof buf, "%s %s (x%.2f)", first ? "" : ",", plan.PopulationName(catalog, q).c_str(), static_cast<double>(plan.Populations[q].Nutrition));
				life += buf;
				first = false;
			}
			life += first ? " -\n" : "\n";
		}
		std::ofstream(out + "/report.md") << world.ReportMarkdown() << life;
	}
	std::ofstream(out + "/status.txt") << world.StatusText();
	{
		std::ofstream ev(out + "/events.txt");
		for (const GB::NomadEvent& e : world.Events()) ev << "day " << e.Day << ": " << e.Text << "\n";
	}
	{
		// H2: each settled band's local map and full simulation, as GBSim runs them (GB/Game/SettleBridge.h)
		std::ofstream hand(out + "/handoff.txt");
		for (const GB::Band& b : world.Bands())
		{
			if (!b.Alive() || b.State != GB::BandState::Settled) continue;
			const GB::LocalWorldSpec local = GB::LocalWorldFor(plan, catalog, b.Position);
			hand << "# " << b.Name << ": " << local.Biome << ", " << GB::WorldTypeName(local.Desc.Type) << " map, site " << b.Site.Total << "\n";
			hand << "GBSim " << GB::HandoffArgs(desc, b, GB::SettlersOf(b), 30) << "\n";
		}
	}
	GB::WritePpm(GB::RenderNomadMap(plan, catalog, world, -1, 1, true), out + "/map_all.ppm");
	if (params.PlayerBand >= 0) GB::WritePpm(GB::RenderNomadMap(plan, catalog, world, params.PlayerBand, 1, true), out + "/map_player.ppm");
	std::printf("%s", world.StatusText().c_str());
	std::printf("world %.1f s, %d days %.2f s (%u threads), hash %016llx -> %s\n", tWorld, days, tSim, GB::Jobs::Threads(),
		static_cast<unsigned long long>(world.Hash()), out.c_str());
	return 0;
}
