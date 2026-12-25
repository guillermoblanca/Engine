// The village that comes back (village.json; Village.cpp): which part can be repaired and when, that it stays from round to round, the water, the
// forge, the stall, the errands and the feast; that the look has a piece for each and one can still walk to them, and that a saved game keeps it all
// and an older one loads without. `ground x y ...` prints how high the ground is there, and `ground` alone where the paths go.
#include "Game.h"
#include "Look.h"
#include "IslandShape.h"
#include "Save.h"
#include <nlohmann/json.hpp>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace GB::Incremental;

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAILED: %s\n", what.c_str()); ++failures; }
	}
	void Give(Game& g, const std::map<std::string, int>& cost) { for (const auto& [r, n] : cost) g.Stock[r] += n; }
	void Run(Game& g, float seconds) { for (float t = 0.0f; t < seconds; t += 0.1f) g.Tick(0.1f); }
	void Finish(Game& g, int coins)
	{
		for (HitoInstance& h : g.Hitos) h.Open = true;
		for (SiteInstance& s : g.Sites) s.Built = true;
		g.CoinsEarned = coins;
	}
	void Open(Game& g)
	{
		for (SiteInstance& s : g.Sites) s.Built = true;
		for (HitoInstance& h : g.Hitos) h.Open = true;
		g.HitosOpened = static_cast<int>(g.Hitos.size());
		for (BedInstance& b : g.Beds) b.Owned = true;
	}
}

int GBTest_incremental_village(int argc, char** argv)
{
	Content plain, real;
	Check(plain.Load(DefaultContentDir()).empty() && !plain.Village.There, "without the look the village stays as it was");
	Look look;
	std::string error = real.Load(DefaultContentDir());
	Check(error.empty(), error);
	error = LoadLook(DefaultContentDir(), "real", look);
	Check(error.empty(), error);
	if (failures) return 1;
	ApplyLookGround(look, real);
	if (argc > 1 && std::string(argv[1]) == "ground")
	{
		const IslandGround ground = BuildIslandGround(real.Island);
		for (float y = 176.0f; argc == 2 && y >= 158.0f; y -= 0.5f)   // (no places: where the ways of the village go)
		{
			std::printf("%5.1f ", y);
			for (float x = -14.0f; x < 10.0f; x += 0.5f) std::printf("%c", PathInfluence(real.Island, { x, y }) > 0.9f ? '#' : '.');
			std::printf("\n");
		}
		for (int i = 2; i + 1 < argc; i += 2) { const glm::vec2 at = PlanToWorld({ std::strtof(argv[i], nullptr), std::strtof(argv[i + 1], nullptr) }); std::printf("%s %s: %.2f\n", argv[i], argv[i + 1], ground.TerrainPtr->GetHeight(at.x, at.y)); }
		return 0;
	}
	const VillageDef& d = real.Village;
	Check(d.There && d.Parts.size() == 5, "the look has its five parts");
	{
		Game g;
		g.Start(plain, plain.Layout);
		Open(g);
		g.Rounds.Done = 9;
		Check(!g.VillageOpen("fountain") && !g.NextVillagePart(), "without the look nothing of it can be repaired");
	}
	{
		// every state of it: a piece before and a piece after, and nobody stands inside a wall
		for (const VillagePart& p : d.Parts)
		{
			const auto has = [&](bool after) { for (const DecorPiece& q : look.Pieces) if ((after ? q.Needs : q.Until) == "village:" + p.Id && glm::length(q.At - p.At) < 8.0f) return true; return false; };
			Check(has(true) && has(false), p.Id + ": what is seen before and after");
			Check(p.Opened.size() <= 90, p.Id + ": its line is short");
		}
		// nothing of the look waits for a part there is not
		const auto known = [&](const std::string& what) { return what.rfind("village:", 0) != 0 || what == "village:fire" || what == "village:night" || d.Find(what.substr(8)); };
		for (const DecorPiece& p : look.Pieces) Check(known(p.Needs) && known(p.Until), p.Model + " waits for a part there is");
		for (const LookLight& l : look.Lights) Check(known(l.Needs) && known(l.Until), "a light waits for a part there is: " + l.Needs + l.Until);
		for (const LookLife::Effect& e : look.Life.Effects) Check(known(e.Needs) && known(e.Until), "an effect waits for a part there is: " + e.Needs + e.Until);
		for (const LookPerson& p : look.Villagers) Check(known(p.Needs), "somebody waits for a part there is: " + p.Needs);
		for (const LookPerson& p : look.Villagers) Check(!p.Needs.empty() && p.Body >= static_cast<size_t>(kPlayersMost), "whoever comes back needs something and is none of the players");
		for (const std::string& line : d.Lines) Check(line.size() <= 90, "a short line: " + line);
	}

	Game g;
	g.Start(real, real.Layout);
	Check(!g.VillageOpen("fountain"), "at the start there is nothing to repair");
	Open(g);
	g.Rounds.Done = 0;
	Check(!g.VillageOpen("fountain"), "nor in the first round");
	g.Rounds.Done = 1;
	Check(g.VillageOpen("fountain") && !g.VillageOpen("forge") && g.NextVillagePart()->Id == "fountain", "the fountain in the second, the forge in the third");
	Check(!g.RestoreVillage("fountain") && !g.CanDrink(), "it costs, and it is dry");
	const int lights = g.Rounds.Lights;
	Give(g, d.Find("fountain")->Cost);
	Check(g.RestoreVillage("fountain") && g.VillageHere("fountain") && g.Rounds.Lights == lights + 1 && !g.RestoreVillage("fountain"), "repaired once, for a light");
	const float walk = g.Stats().Walk;
	const int load = g.Stats().Load;
	Check(g.Drink() && g.Stats().Walk > walk * 1.15f && g.Stats().Load > load && !g.CanDrink(), "a drink: a lighter step and more load, and one is enough");
	Run(g, d.DrinkSeconds + 1.0f);
	Check(std::fabs(g.Stats().Walk - walk) < 1e-3f && g.CanDrink(), "it goes, and one can drink again");

	// ---- the forge
	g.Rounds.Done = 5;
	Check(!g.VillageOpen("feast"), "the feast waits for the rest");
	for (const char* part : { "forge", "market", "neighbour" }) { Give(g, d.Find(part)->Cost); Check(g.RestoreVillage(part), std::string(part) + " repaired"); }
	Check(g.VillageOpen("feast"), "with the rest back, the feast");
	for (const char* r : { "native_copper", "iron_ore", "log", "copperware", "ironware" }) g.Stock[r] = 0;
	g.Me().Carried.clear();
	Check(g.Forge() == CarveResult::None, "nothing to forge");
	g.Stock["native_copper"] = 7;
	g.Stock["log"] = 1;
	Check(g.ForgeNow()->Id == "copperware" && g.ForgeBatch() == 2, "ore for two");
	Check(g.Forge() == CarveResult::Started && g.Stock["native_copper"] == 1 && g.Stock["log"] == 0, "into the fire, with a log");
	g.CycleForge();
	Check(g.ForgeNow()->Id == "copperware" && g.Forge() == CarveResult::None, "no change and no blow while it heats");
	Run(g, d.Heat + 0.2f);
	int blows = 0;
	CarveResult r = CarveResult::None;
	while (blows < 20 && r != CarveResult::Done)
	{
		for (int k = 0; k < 40 && (g.Village.Wait > 0.0f || std::fabs(g.ForgeMark() - 0.5f) > 0.05f); ++k) g.Tick(0.03f);
		r = g.Forge();
		++blows;
	}
	Check(blows == 3 && g.Available("copperware") == 2 && g.Village.Forged == 2, "three clean blows make the two of them");
	Check(g.UnitPrice("copperware", g.Stats()) > 3.0 * g.UnitPrice("native_copper", g.Stats()) && g.UnitPrice("ironware", g.Stats()) > 3.0 * g.UnitPrice("iron_ore", g.Stats()), "a piece is worth more than its ore");
	g.CycleForge();
	Check(g.ForgeNow()->Id == "ironware", "another design");

	// ---- the stall and the errands: by day, one each

	const auto hour = [&](float h) { g.DayTime = g.Data->Hand.Day.Seconds(h); };
	hour(10.0f);
	Run(g, 1.0f);
	const VillageState& v = g.Village;
	Check(v.Market.Count > 0 && v.Errand.Count > 0 && v.Market.Resource != v.Errand.Resource, "each asks for its own thing");
	Check(g.GiveErrand().Count == 0 || g.Available(v.Errand.Resource) >= 0, "nothing in hand, nothing given");
	const std::string asked = v.Market.Resource;
	g.Stock[asked] += v.Market.Count + 50;
	const double before = g.CoinsEarned, each = g.UnitPrice(asked, g.Stats());
	const AskResult sold = g.SellMarket();
	Check(sold.Done && sold.Count > 0 && g.CoinsEarned - before >= sold.Coins && std::fabs(static_cast<double>(sold.Coins) - 1.75 * each * sold.Count) <= 1.0, "paid at what it says");
	Check(g.SellMarket().Count == 0, "and no more that day");
	std::string line;
	g.Stock[v.Errand.Resource] += v.Errand.Count + 50;
	line = g.GiveErrand().Line;
	Check(line == d.Lines[0] && v.Errands == 1, "the first errand, the first line");
	hour(23.0f);
	Run(g, 0.5f);
	Check(v.Market.Count == 0 && v.Errand.Count == 0, "closed at night");
	hour(10.0f);
	Run(g, 1.0f);
	Check(v.Market.Count == 0, "not again at once by sleeping over and over");
	Run(g, d.Market.Rest);
	hour(10.0f);
	Run(g, 1.0f);
	Check(v.Market.Count > 0 && v.Market.Resource != asked, "another day, another thing");

	// ---- the feast
	hour(22.0f);
	Check(!g.FeastTime(), "no feast without it");
	Give(g, d.Find("feast")->Cost);
	Check(g.RestoreVillage("feast") && g.FeastTime() && !g.NextVillagePart(), "the whole village, and it is night");
	g.FirstUse("feast");
	Check(g.Village.Feast, "its line is said once");

	// ---- saved and read again; an older game; a new round
	const std::string text = SaveToText(g, SaveFile{});
	Game back;
	back.Start(real, real.Layout);
	Check(LoadFromText(back, text).What == LoadResult::Status::Loaded, "it loads");
	Check(back.Village.Back == v.Back && back.Village.Errands == v.Errands && back.Village.Feast && back.Village.Forged == v.Forged && back.Village.Choice == v.Choice && back.Village.Market.Number == v.Market.Number, "a saved game keeps it");
	nlohmann::json old = nlohmann::json::parse(text);
	old.erase("village");
	Game older;
	older.Start(real, real.Layout);
	Check(LoadFromText(older, old.dump()).What == LoadResult::Status::Loaded && older.Village.Back.empty(), "an older one has nothing repaired");
	Game round = back;
	Finish(round, 13400000);
	Check(round.NewRound(real.Layout, {}), "a round ends");
	Check(round.Village.Back.size() == 5 && round.Village.Errands == back.Village.Errands && round.Village.Feast && round.Village.Piece.empty() && round.Village.Market.Count == 0, "what is repaired stays in a new round");
	Check(!round.VillageHere("fountain"), "though the way there is closed again until the mill's gate");

	// ---- one gets to each part on foot, with it in ruins and with it repaired, and nobody stands in the way
	for (const bool after : { false, true })
	{
		std::vector<GB::SolidObstacle> solids;
		const auto there = [&](const std::string& goal) { return goal.rfind("village:", 0) != 0 || after; };
		AddDecorSolids(look, look.Pieces, there, solids);
		if (after)
			for (const LookPerson& p : look.Villagers) { DecorPiece q; q.Model = "villager"; q.At = p.At; q.Hand = true; AddDecorSolids(look, { q }, there, solids); }
		g.Nav->SetSolids(solids);
		// (the square is off the automatons' ways: a walk over a grid of a quarter of a metre, from where the path comes in)
		constexpr int kWide = 160, kDeep = 64;
		const auto at = [](int x, int y) { return PlanToWorld({ -26.0f + 0.25f * static_cast<float>(x), 160.5f + 0.25f * static_cast<float>(y) }); };
		std::vector<char> seen(kWide * kDeep, 0);
		std::vector<std::pair<int, int>> open{ { 88, 12 } };
		Check(!g.Nav->InSolid(at(88, 12)), "the square is open to the south");
		while (!open.empty())
		{
			const auto [x, y] = open.back();
			open.pop_back();
			if (x < 0 || y < 0 || x >= kWide || y >= kDeep || seen[static_cast<size_t>(y * kWide + x)] || g.Nav->InSolid(at(x, y))) continue;
			seen[static_cast<size_t>(y * kWide + x)] = 1;
			for (const auto& [i, k] : { std::pair{ 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }) open.push_back({ x + i, y + k });
		}
		for (const VillagePart& p : d.Parts)
		{
			float nearest = 1e9f;
			for (int k = 0; k < kWide * kDeep; ++k) if (seen[static_cast<size_t>(k)]) nearest = std::min(nearest, glm::length(at(k % kWide, k / kWide) - p.At));
			Check(nearest < p.Size + 1.2f, p.Id + (after ? ": one gets to it once repaired" : ": one gets to its ruin"));
		}
	}
	if (failures == 0) std::printf("ok\n");
	return failures == 0 ? 0 : 1;
}
