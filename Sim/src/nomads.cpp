// GBSim --nomads: the nomad phase of a game on a large world (GB/Game/Nomads.h), with no window: a few bands walk, forage, camp, learn the
// land and settle; the player's band follows the orders of a script.
//
//   GBSim --nomads --seed=7 --world-km=64 --bands=8 --years=3 --out=nomads [--player=0] [--orders=file] [--threads=N] [--maps-every=DAYS]
//
// The orders file has a line per order, "<day> <band> <order>" (the order as ParseBandOrder reads it: auto, goto x z, explore x z [r],
// camp [x z], forage [x z], settle [x z]); '#' starts a comment. Writes into --out: report.md (Spanish), status.txt, events.txt,
// handoff.txt (the GBSim line that plays each settled band in full: --from-plan), map_all.ppm (every band, no fog, the materials), map_player.ppm (what the player's band has seen) and, with --maps-every, one map every so
// many days in days/ (tools/world_lab_png.py turns them into PNG).
// H6: with --chunks[=radius in m, 1000 by default] the ground is built in chunks of 512 m (4 m a sample) around the player's band and every
// village, day by day as they move, and dropped behind them (GB/World/Plan/PlanChunks.h): the report gives what it cost, and ground.ppm shows
// the ground around the player's band (4 km, 4 m a pixel).
// --photos=5,100 takes a photo of every village (2 km, 2 m a pixel: GB/Game/NomadMap.h, RenderVillage) at the end of each year listed, into
// photos/ with photos/index.tsv; tools/village_photos.py puts them side by side (each village then and now).
// 2026-12-16: the ages of the material (NomadParams::Ages, from the tree's rules/knowledge.json; --no-ages: the seven skills alone, as before):
// ages.tsv has a line per band every --ages-every years (5 by default): its age, people, fields and how far it is from copper and tin.
// --player-waits: the player's band with no order never settles by itself (as before); --metal-site=X: NomadParams::MetalSite.
#include "GB/Core/Jobs.h"
#include "GB/Game/NomadMap.h"
#include "GB/Game/Nomads.h"
#include "GB/Game/SettleBridge.h"
#include "GB/Gameplay/Techs.h"
#include "GB/World/Plan/PlanChunks.h"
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
	float chunkRadius = 0.0f;   // H6: 0 = no chunks
	std::vector<int> photoYears;
	int mapsEvery = 0;
	int agesEvery = 5;
	bool ages = true;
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
		else if (NomadArg(argv[i], "--ages-every", v)) agesEvery = std::max(0, std::atoi(v.c_str()));
		else if (!std::strcmp(argv[i], "--no-ages")) ages = false;
		else if (!std::strcmp(argv[i], "--player-waits")) params.PlayerSettlesAuto = false;   // the player's band never settles by itself (as before 2026-12-16)
		else if (NomadArg(argv[i], "--metal-site", v)) params.MetalSite = static_cast<float>(std::atof(v.c_str()));
		else if (NomadArg(argv[i], "--photos", v))
		{
			std::stringstream list(v);
			std::string item;
			while (std::getline(list, item, ','))
				if (const int y = std::atoi(item.c_str()); y > 0) photoYears.push_back(y);
		}
		else if (!std::strcmp(argv[i], "--chunks")) chunkRadius = 1000.0f;
		else if (NomadArg(argv[i], "--chunks", v)) chunkRadius = std::max(100.0f, static_cast<float>(std::atof(v.c_str())));
		else
		{
			std::fprintf(stderr, "unknown argument '%s'\nusage: GBSim --nomads --seed=N --world-km=64 --bands=8 --years=3 --out=dir [--player=0] [--orders=file] [--threads=N] [--maps-every=DAYS] [--chunks[=METRES]]\n", argv[i]);
			return 2;
		}
	}
	GB::ScalePlanShapes(desc);

	std::string agesLeft;
	if (ages) params.Ages = GB::NomadAgesFrom(GB::DefaultTechs(), &agesLeft);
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
	// H6: the chunks around the player and the villages.
	GB::ChunkStreamer chunks(plan);
	GB::ChunkStreamConfig chunkConfig;
	chunkConfig.LoadRadius = chunkRadius;
	chunkConfig.DropRadius = chunkRadius * 1.4f;
	chunkConfig.MaxBuilds = 256;
	chunkConfig.MaxResident = 4096;
	size_t chunkPeak = 0, chunkPeakBytes = 0, chunkDropped = 0;
	double chunkSeconds = 0.0, chunkWorstDay = 0.0;
	auto streamChunks = [&]()
	{
		if (chunkRadius <= 0.0f) return;
		std::vector<glm::vec2> foci;
		for (const GB::Band& b : world.Bands())
			if (b.Alive() && !b.Bandit && (b.Player || b.State == GB::BandState::Settled)) foci.push_back(b.Position);
		const auto c0 = std::chrono::steady_clock::now();
		const GB::ChunkStreamer::Work work = chunks.Update(foci, chunkConfig);
		const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - c0).count();
		chunkSeconds += sec;
		chunkWorstDay = std::max(chunkWorstDay, sec);
		chunkDropped += work.Dropped.size();
		chunkPeak = std::max(chunkPeak, chunks.ResidentCount());
		chunkPeakBytes = std::max(chunkPeakBytes, chunks.Bytes());
	};
	streamChunks();
	// The photos of the villages (each year asked, at its end).
	if (!photoYears.empty())
	{
		std::filesystem::create_directories(out + "/photos");
		std::ofstream(out + "/photos/index.tsv") << "year\tid\tname\torigin\tpeople\tfields\tskills\ttrades\tfights\tallies\twars\tsettled\tbiome\tfile\tage\n";
	}
	auto takePhotos = [&]()
	{
		const int year = world.Day() / 365;
		std::ofstream index(out + "/photos/index.tsv", std::ios::app);
		for (const GB::Band& b : world.Bands())
		{
			if (!b.Alive() || b.Bandit || b.State != GB::BandState::Settled) continue;
			char name[96];
			std::snprintf(name, sizeof name, "y%03d_b%03d.ppm", year, b.Id);
			GB::WritePpm(GB::RenderVillage(plan, catalog, world, b.Id), out + "/photos/" + name);
			std::string skills;
			for (int k = 0; k < GB::kBandSkillCount; ++k)
				if (b.Skills & (1u << k)) skills += (skills.empty() ? "" : ",") + std::string(GB::BandSkillTech(static_cast<GB::BandSkill>(k)));
			int allies = 0, wars = 0;
			for (const GB::Band& o : world.Bands())
			{
				if (o.Id == b.Id || !o.Alive()) continue;
				allies += world.Allied(b.Id, o.Id) ? 1 : 0;
				wars += world.AtWar(b.Id, o.Id) ? 1 : 0;
			}
			uint32_t ci = 0, cj = 0;
			std::string biome = "-";
			if (plan.CellOf(b.Position.x, b.Position.y, ci, cj) && plan.Biome[plan.Index(ci, cj)] < catalog.Biomes.size()) biome = catalog.Biomes[plan.Biome[plan.Index(ci, cj)]].Name;
			index << year << "\t" << b.Id << "\t" << b.Name << "\t" << (b.Origin >= 0 ? world.Bands()[static_cast<size_t>(b.Origin)].Name : "-") << "\t" << b.Population << "\t"
				<< b.Fields << "\t" << (skills.empty() ? "-" : skills) << "\t" << b.Trades << "\t" << b.Fights << "\t" << allies << "\t" << wars << "\t" << b.SettledDay / 365
				<< "\t" << biome << "\t" << name << "\t" << world.AgeName(b) << "\n";
		}
	};
	if (agesEvery > 0) std::ofstream(out + "/ages.tsv") << "year\tid\tname\tstate\tage\tpeople\tfields\tcopper_km\ttin_km\texpeditions\tore_bought\n";
	auto writeAges = [&]()
	{
		std::ofstream tsv(out + "/ages.tsv", std::ios::app);
		for (const GB::Band& b : world.Bands())
		{
			if (b.Bandit) continue;
			float bought = 0.0f;
			for (int m = 0; m < GB::kWorldMaterialCount; ++m) bought += b.Got[static_cast<size_t>(GB::kGoodMaterial + m)];
			tsv << world.Day() / 365 << "\t" << b.Id << "\t" << b.Name << "\t" << (b.Alive() ? GB::BandStateName(b.State) : "gone") << "\t" << world.AgeName(b) << "\t"
				<< b.Population << "\t" << b.Fields << "\t" << world.DepositDistance(b.Position, GB::WorldMaterial::Copper) * 0.001f << "\t"
				<< world.DepositDistance(b.Position, GB::WorldMaterial::Tin) * 0.001f << "\t" << b.Expeditions << "\t" << bought << "\n";
		}
	};
	const auto t1 = std::chrono::steady_clock::now();
	for (int d = 0; d < days; ++d)
	{
		for (; next < orders.size() && orders[next].Day <= world.Day(); ++next)
			if (!world.Order(orders[next].Band, orders[next].Order))
				std::fprintf(stderr, "day %d: band %d cannot take '%s'\n", world.Day(), orders[next].Band, GB::DescribeBandOrder(orders[next].Order).c_str());
		world.Step();
		streamChunks();
		if (std::find(photoYears.begin(), photoYears.end(), world.Day() / 365) != photoYears.end() && world.Day() % 365 == 0) takePhotos();
		if (agesEvery > 0 && world.Day() % (365 * agesEvery) == 0) writeAges();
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
		if (chunkRadius > 0.0f)
		{
			char buf[512];
			std::snprintf(buf, sizeof buf, "\n## Trozos del suelo (H6)\n\nTrozos de %.0f m (una muestra cada %.0f m) a menos de %.0f m de la banda del jugador y de cada poblado: "
				"%llu construidos, %zu soltados, %zu en memoria al final (máximo %zu, %.1f MB), %.2f s en total (el peor día %.0f ms, %u hilos).\n",
				static_cast<double>(chunks.Desc().Size), static_cast<double>(chunks.Desc().Size / static_cast<float>(chunks.Desc().Samples - 1)),
				static_cast<double>(chunkRadius), static_cast<unsigned long long>(chunks.BuiltCount()), chunkDropped, chunks.ResidentCount(), chunkPeak,
				static_cast<double>(chunkPeakBytes) / 1048576.0, chunkSeconds, chunkWorstDay * 1000.0, GB::Jobs::Threads());
			life += buf;
		}
		if (!agesLeft.empty()) life += "\n## Edades que aún no entran en el mapa grande\n\n```\n" + agesLeft + "```\n";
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
			hand << "GBSim " << GB::HandoffArgs(desc, b, GB::SettlersOf(world, b), 30) << "\n";
		}
	}
	GB::WritePpm(GB::RenderNomadMap(plan, catalog, world, -1, 1, true), out + "/map_all.ppm");
	if (params.PlayerBand >= 0) GB::WritePpm(GB::RenderNomadMap(plan, catalog, world, params.PlayerBand, 1, true), out + "/map_player.ppm");
	if (chunkRadius > 0.0f)
		if (const GB::Band* player = world.Find(params.PlayerBand))
			GB::WritePpm(GB::RenderChunkGround(chunks, catalog, player->Position, 4000.0f, 4.0f), out + "/ground.ppm");
	if (chunkRadius > 0.0f)
		for (const GB::Band& b : world.Bands())
			if (b.Alive() && !b.Bandit && b.State == GB::BandState::Settled)
			{
				GB::WritePpm(GB::RenderChunkGround(chunks, catalog, b.Position, 2000.0f, 2.0f), out + "/ground_village.ppm");
				break;
			}
	if (chunkRadius > 0.0f)
		std::printf("chunks: %llu built, %zu dropped, %zu resident (peak %zu, %.1f MB), %.2f s (worst day %.0f ms)\n",
			static_cast<unsigned long long>(chunks.BuiltCount()), chunkDropped, chunks.ResidentCount(), chunkPeak, static_cast<double>(chunkPeakBytes) / 1048576.0,
			chunkSeconds, chunkWorstDay * 1000.0);
	std::printf("%s", world.StatusText().c_str());
	std::printf("world %.1f s, %d days %.2f s (%u threads), hash %016llx -> %s\n", tWorld, days, tSim, GB::Jobs::Threads(),
		static_cast<unsigned long long>(world.Hash()), out.c_str());
	return 0;
}
