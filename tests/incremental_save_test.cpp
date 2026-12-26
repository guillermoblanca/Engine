// La isla que se hace sola (branch `incremental`): the saved game (Save.h). A stretch of the loop played by its rules (works paid and in
// progress, the upgrade tree, tools, pines felled and logs lying, automatons of every trade at work and charging, a post bought, pieces on
// the chutes, a night slept), saved, loaded onto a new game and compared field by field; then both games go on for two minutes and must stay
// the same (a field left out of the save would make them part). The house B: the furniture, the night's pot filled to its cap, saved,
// loaded and slept pays the same night. Then the save's tolerance: an unknown block and key, a missing block, a
// value of the wrong type, ids the content no longer has (cap_sawyer, a tool, a goal, a hito, a trade), a corrupt file (moved to .bad, the
// game new, no crash), the atomic write, the progress while away and the remembered settings.
//
//     GBRenderTests incremental_save [content dir]
#include "Game.h"
#include "IncrementalData.h"
#include "Save.h"
#include "Options.h"
#include "GB/Game/CharacterController.h"
#include "GB/Input/InputActions.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <set>
#include <string>
#include <vector>

using namespace GB::Incremental;
namespace fs = std::filesystem;

namespace
{
	int g_Failures = 0;

	void Expect(bool ok, const std::string& what)
	{
		if (!ok)
		{
			++g_Failures;
			std::printf("FAIL: %s\n", what.c_str());
		}
	}

	bool HasWarning(const LoadResult& r, const std::string& part)
	{
		for (const std::string& w : r.Warnings) if (w.find(part) != std::string::npos) return true;
		return false;
	}

	int SiteOf(const Game& g, const std::string& goal)
	{
		for (size_t i = 0; i < g.Sites.size(); ++i) if (g.Sites[i].Target->Id == goal) return static_cast<int>(i);
		return -1;
	}

	// Every field of the game the save keeps, compared one by one: the names of those that differ.
	std::vector<std::string> Diff(const Game& a, const Game& b)
	{
		std::vector<std::string> d;
#define GB_SAME(field) if (!(a.field == b.field)) d.push_back(#field)
		GB_SAME(Stock); GB_SAME(Me().CarriedLogs); GB_SAME(Me().CarriedPlanks); GB_SAME(Me().Carried); GB_SAME(Owned); GB_SAME(Crafted); GB_SAME(Felled);
		GB_SAME(StepsDone); GB_SAME(CoinFraction); GB_SAME(BotEarned); GB_SAME(BotEarnedFraction); GB_SAME(BotLogShare); GB_SAME(BotStones);
		GB_SAME(BotStonesFed); GB_SAME(SawyerLogs); GB_SAME(LyingIntegral); GB_SAME(AutoLevel); GB_SAME(Day); GB_SAME(ChargeQueue); GB_SAME(SlotBot);
		GB_SAME(AutoTimer); GB_SAME(AutoWorked); GB_SAME(Me().ToolId); GB_SAME(PerkLevel); GB_SAME(HitosOpened); GB_SAME(Floating); GB_SAME(FlumeArrived);
		GB_SAME(TotalStrikes); GB_SAME(CoinsEarned); GB_SAME(Me().Streak); GB_SAME(Rolling); GB_SAME(ChuteArrived); GB_SAME(SlideSold); GB_SAME(SlideFed);
		GB_SAME(SlideCoins); GB_SAME(ChainFelled); GB_SAME(BotFelled); GB_SAME(BotCarried); GB_SAME(Clock);
		GB_SAME(DayTime); GB_SAME(DayStart.Clock); GB_SAME(DayStart.Coins); GB_SAME(DayStart.BotCoins); GB_SAME(DayStart.Felled); GB_SAME(DayStart.BotFelled);
		GB_SAME(DayStart.Stones); GB_SAME(DayStart.Built); GB_SAME(DayStart.SoldByYou); GB_SAME(DayStart.SoldAlone);
		GB_SAME(Furniture); GB_SAME(Told); GB_SAME(NightBase); GB_SAME(SoldByYou); GB_SAME(SoldAlone);
		GB_SAME(Harvested); GB_SAME(Eaten); GB_SAME(Cooked); GB_SAME(Beds.size()); GB_SAME(Me().Buffs.size());
		GB_SAME(Lines.size()); GB_SAME(Nodes.size()); GB_SAME(Sites.size()); GB_SAME(Hitos.size()); GB_SAME(Bots.size()); GB_SAME(Posts.size());
		GB_SAME(Sliding.size());
#undef GB_SAME
		for (const auto& [out, line] : a.Lines)
		{
			const auto it = b.Lines.find(out);
			if (it == b.Lines.end() || it->second.Queued != line.Queued || it->second.Progress != line.Progress) d.push_back("Lines[" + out + "]");
		}
		for (size_t i = 0; i < a.Nodes.size() && i < b.Nodes.size(); ++i)
		{
			const NodeInstance &x = a.Nodes[i], &y = b.Nodes[i];
			if (x.Element != y.Element || x.At != y.At || x.Scale != y.Scale || x.Health != y.Health || x.State != y.State || x.Timer != y.Timer ||
				x.Lying != y.Lying || x.FallYaw != y.FallYaw || x.ByBot != y.ByBot) d.push_back("Nodes[" + std::to_string(i) + "]");
		}
		for (size_t i = 0; i < a.Sites.size() && i < b.Sites.size(); ++i)
		{
			const SiteInstance &x = a.Sites[i], &y = b.Sites[i];
			if (x.Target != y.Target || x.At != y.At || x.Yaw != y.Yaw || x.Delivered != y.Delivered || x.Given != y.Given || x.Loaded != y.Loaded ||
				x.Built != y.Built) d.push_back("Sites[" + x.Target->Id + "]");
		}
		for (size_t i = 0; i < a.Hitos.size() && i < b.Hitos.size(); ++i)
		{
			const HitoInstance &x = a.Hitos[i], &y = b.Hitos[i];
			if (x.Delivered != y.Delivered || x.Paid != y.Paid || x.Work != y.Work || x.Open != y.Open) d.push_back("Hitos[" + x.Def->Id + "]");
		}
		for (size_t i = 0; i < a.Posts.size() && i < b.Posts.size(); ++i)
		{
			const PostInstance &x = a.Posts[i], &y = b.Posts[i];
			if (x.Built != y.Built || x.SlotBot != y.SlotBot || x.Queue != y.Queue) d.push_back("Posts[" + x.Def->Id + "]");
		}
		for (size_t i = 0; i < a.Beds.size() && i < b.Beds.size(); ++i)
		{
			const BedInstance &x = a.Beds[i], &y = b.Beds[i];
			if (x.At != y.At || x.Zone != y.Zone || x.Owned != y.Owned || x.Crop != y.Crop || x.Grown != y.Grown || x.Ready != y.Ready || x.Choice != y.Choice)
				d.push_back("Beds[" + std::to_string(i) + "]");
		}
		for (const auto& [stat, x] : a.Me().Buffs)
		{
			const auto it = b.Me().Buffs.find(stat);
			if (it == b.Me().Buffs.end() || it->second.Power != x.Power || it->second.Left != x.Left || it->second.From != x.From) d.push_back("Buffs[" + stat + "]");
		}
		for (size_t i = 0; i < a.Sliding.size() && i < b.Sliding.size(); ++i)
		{
			const Slide &x = a.Sliding[i], &y = b.Sliding[i];
			if (x.Left != y.Left || x.Resource != y.Resource || x.Site != y.Site || x.Bot != y.Bot) d.push_back("Sliding[" + std::to_string(i) + "]");
		}
		for (size_t i = 0; i < a.Bots.size() && i < b.Bots.size(); ++i)
		{
			const Bot &x = a.Bots[i], &y = b.Bots[i];
			if (x.Kind != y.Kind || x.At != y.At || x.Yaw != y.Yaw || x.Task != y.Task || x.Target != y.Target || x.Planks != y.Planks || x.Solo != y.Solo ||
				x.Cargo != y.Cargo || x.CargoByBot != y.CargoByBot || x.Drop != y.Drop || x.DropSite != y.DropSite || x.Timer != y.Timer || x.Work != y.Work ||
				x.Battery != y.Battery || x.Slot != y.Slot || x.Charger != y.Charger || x.Idle != y.Idle || x.Look != y.Look || x.Stuck != y.Stuck ||
				x.Route != y.Route || x.Last != y.Last || x.Working != y.Working)
				d.push_back("Bots[" + std::to_string(i) + " " + x.Kind + "]");
		}
		return d;
	}

	std::string Join(const std::vector<std::string>& v)
	{
		std::string s;
		for (const std::string& x : v) s += (s.empty() ? "" : ", ") + x;
		return s;
	}

	std::string ReadAll(const fs::path& p)
	{
		std::ifstream in(p, std::ios::binary);
		std::stringstream ss;
		ss << in.rdbuf();
		return ss.str();
	}

	// A stretch of the loop by its rules: the first works paid at their sites, tools, the tree, pines felled, automatons of every trade.
	void Play(Game& g)
	{
		g.Stock["coin"] = 250000;
		g.Stock["stone"] = 200;
		// the works in their order, paid at their sites while there is enough (the house's F2 takes its stone from the stock)
		for (int k = 0; k < 12; ++k)
		{
			const int cur = g.CurrentSiteIndex();
			if (cur < 0 || g.Sites[static_cast<size_t>(cur)].Target->Id == "house3") break;
			if (!g.CanDeliver(cur) || g.Deliver(cur) <= 0) break;
		}
		// the house B: the bedroom's pieces bought (with the free straw bed, the room complete)
		for (const char* piece : { "furn_chest", "furn_shutters", "furn_rug" }) g.BuyFurniture(piece);
		// the house's F3 in progress: part of its stone delivered
		if (const int h3 = SiteOf(g, "house3"); h3 >= 0) g.Sites[static_cast<size_t>(h3)].Given["stone"] = 37;
		// the tree: every node a level or two where its gate lets it
		for (int round = 0; round < 2; ++round)
			for (const Perk& p : g.Data->Hand.Perks) g.Buy(p.Id);
		g.Owned.insert("axe");
		g.Owned.insert("hand_saw");
		g.Select("axe");
		// the automatons: porters, masons, a feller and the sawyer; the pinar's post
		for (const char* kind : { "porter", "porter", "mason", "mason", "feller", "sawyer" }) g.BuyBot(kind);
		if (const int p = g.PostIndex("post_pinar"); p >= 0) g.BuyPost(p);
		g.AutoLevel["water_saw"] = 1;
		// pines felled by the player, their logs lying; one picked up
		int felled = 0;
		for (size_t i = 0; i < g.Nodes.size() && felled < 4; ++i)
		{
			if (g.Nodes[i].Element != "pine" || !g.CanStrike(static_cast<int>(i))) continue;
			for (int s = 0; s < 40 && g.CanStrike(static_cast<int>(i)); ++s) g.Strike(static_cast<int>(i), 0.5f);
			++felled;
		}
		for (int k = 0; k < 20; ++k) g.Tick(0.25f);
		for (size_t i = 0; i < g.Nodes.size(); ++i)
			if (g.CanPickUp(static_cast<int>(i))) { g.PickUp(static_cast<int>(i)); break; }
		// the garden (house F2 built): the free bed sown and harvested, two more bought (one ripe and waiting, one half grown, its crop
		// changed), a crop kept in the stock and a food working
		{
			g.UseBed(0);
			for (int k = 0; k < 400 && g.StateOf(0) != BedState::Ripe; ++k) g.Tick(0.25f);
			g.UseBed(0);
			g.Stock["veg_tomato"] += g.Me().Carried["veg_tomato"];   // the tomatoes kept in the stock (dropped on a pile; the log in the arms stays)
			g.Me().Carried.erase("veg_tomato");
			g.BuyBed(1);
			g.UseBed(1);
			g.BuyBed(2);
			g.CycleChoice(2);
			g.UseBed(2);
			for (int k = 0; k < 300; ++k) g.Tick(0.25f);
			g.Sow(0);
			for (int k = 0; k < 120; ++k) g.Tick(0.25f);
		}
		// pieces on their way: logs down T1, a plank down T2, logs on the flume
		if (const int t1 = SiteOf(g, "log_chute"); t1 >= 0) g.RollDown(t1, 3);
		if (const int t2 = SiteOf(g, "plank_chute"); t2 >= 0) g.Sliding.push_back({ 2.5f, "plank", t2, false });
		g.Floating = { 3.0f, 7.5f };
		// a few minutes of the automatons, a night slept, a minute more
		for (int k = 0; k < 900; ++k) g.Tick(0.25f);
		g.Sleep();
		g.Stock["stone"] += 5;
		if (g.CanSell()) g.Sell();   // a sale by your hand at the box: SoldByYou in the save
		for (int k = 0; k < 540; ++k) g.Tick(0.25f);   // their battery runs out again: some at the chargers when saved
		// (the house B: sleeping no longer recharges them, so their charging times drift; on until two charge, for the chargers' checks)
		const auto charging = [&] { int n = 0; for (const Bot& b : g.Bots) n += b.Task == BotTask::Charge; return n; };
		for (int k = 0; k < 2400 && charging() < 2; ++k) g.Tick(0.25f);
		// the garden when saved: the first bed harvested again and sown anew (growing), the others ripe and waiting, a food working
		g.UseBed(0);
		g.UseBed(0);
		g.Eat("veg_tomato");
		// a site moved (the placed workbench)
		if (const int wb = SiteOf(g, "workbench"); wb >= 0) { g.Sites[static_cast<size_t>(wb)].At += glm::vec2(0.75f, -0.5f); g.Sites[static_cast<size_t>(wb)].Yaw = 33.0f; }
	}
}

int GBTest_incremental_save(int argc, char** argv)
{
	const std::string dir = argc > 1 ? argv[1] : DefaultContentDir();
	Content content;
	if (const std::string error = content.Load(dir); !error.empty())
	{
		std::printf("FAIL: the content does not load: %s\n", error.c_str());
		return 1;
	}
	std::error_code ec;
	const fs::path tmp = fs::temp_directory_path(ec) / "gb_incremental_save_test";
	fs::remove_all(tmp, ec);
	fs::create_directories(tmp, ec);

	// 1. the round trip, field by field
	Game a;
	a.Start(content, content.Layout);
	Play(a);
	{
		int working = 0, charging = 0, lying = 0, built = 0;
		for (const Bot& b : a.Bots) { working += b.Task == BotTask::Work || b.Task == BotTask::ToWork || b.Task == BotTask::Deliver; charging += b.Task == BotTask::Charge || b.Task == BotTask::Queue || b.Task == BotTask::ToCharge; }
		for (const NodeInstance& n : a.Nodes) lying += n.Lying;
		for (const SiteInstance& s : a.Sites) built += s.Built;
		int perks = 0;
		for (const auto& [id, lv] : a.PerkLevel) perks += lv;
		std::printf("played: %d works built, %d tree levels, %zu automatons (%d at work, %d charging), %d logs lying, %d in the arms, day %d, %.0f s\n",
			built, perks, a.Bots.size(), working, charging, lying, a.Me().CarriedLogs, a.Day, a.Clock);
		std::printf("house: %zu pieces bought, comfort %d, the night's pot %.0f coins (pays %lld), sold by you %lld, alone %lld; the automatons' %lld (today %lld)\n",
			a.Furniture.size(), a.Stats().Comfort, a.NightBase, a.NightValue(), a.SoldByYou, a.SoldAlone, a.BotEarned, a.BotEarned - a.DayStart.BotCoins);
		Expect(built >= 5 && perks >= 5 && a.Bots.size() >= 5 && a.Day == 2, "the stretch played: works, tree, automatons and a night");
		Expect(a.Furniture.size() == 3 && a.RoomComplete("bedroom") && a.NightBase > 0.0 && a.SoldAlone > 0 && a.SoldByYou > 0, "the house: the bedroom complete, the pot filling, sold by you and alone");
		int sown = 0, ripe = 0;
		for (int i = 0; i < static_cast<int>(a.Beds.size()); ++i) { sown += a.StateOf(i) == BedState::Growing; ripe += a.StateOf(i) == BedState::Ripe; }
		std::printf("garden: %d beds taken, %d growing, %d ripe, %d harvested, %d tomatoes kept, foods on %zu stats (walk %.0f s left)\n",
			a.BedsOwned(), sown, ripe, a.Harvested, a.Count("veg_tomato"), a.Me().Buffs.size(), a.Me().Buffs.count("walk") ? a.Me().Buffs.at("walk").Left : 0.0f);
		Expect(a.BedsOwned() == 3 && sown >= 1 && ripe >= 1 && a.Harvested >= 3 && a.Count("veg_tomato") >= 1 && a.Me().Buffs.count("walk") == 1,
			"the garden: beds taken, growing and ripe, a crop kept, a food working");
	}
	SaveFile file;
	file.SavedAt = 1.0e9;
	file.Player = { true, { 12.5f, 3.25f, -40.0f }, 1.25f, -0.2f };
	file.Income.Mark(0.0f, 0);
	file.Income.Mark(a.Clock, a.BotEarned);
	const std::string text = SaveToText(a, file);
	const Game saved = a;   // the game as saved (a goes on below)
	Game b;
	b.Start(content, content.Layout);
	const LoadResult lr = LoadFromText(b, text);
	Expect(lr.What == LoadResult::Status::Loaded, "the save loads");
	Expect(lr.Warnings.empty(), "a save of this build loads without warnings (" + Join(lr.Warnings) + ")");
	const std::vector<std::string> d0 = Diff(a, b);
	Expect(d0.empty(), "loaded, every field the same (" + Join(d0) + ")");
	Expect(SaveToText(b, file) == text, "saved again, the same text");
	Expect(lr.File.Player.Valid && lr.File.Player.Position == file.Player.Position && lr.File.Player.Yaw == file.Player.Yaw && lr.File.Player.Pitch == file.Player.Pitch,
		"the player's place and look");
	Expect(lr.File.SavedAt == file.SavedAt && lr.File.Income.Marks == file.Income.Marks, "the save's time and the income marks");
	{
		// a look moves the house (Look.h, Moves): a game saved with it in one place stands it in the layout's of the look it loads in
		std::vector<Placement> elsewhere = content.Layout;
		for (Placement& p : elsewhere) if (p.Element.rfind("house_f", 0) == 0) { p.X += 17.0f; p.Z += 13.0f; }
		Game m;
		m.Start(content, elsewhere);
		const LoadResult ml = LoadFromText(m, text);
		const int f1 = SiteOf(m, "house1"), was = SiteOf(saved, "house1");
		Expect(ml.What == LoadResult::Status::Loaded && f1 >= 0 && was >= 0, "the save loads with the house elsewhere");
		if (f1 >= 0 && was >= 0)
		{
			const SiteInstance &now = m.Sites[static_cast<size_t>(f1)], &then = saved.Sites[static_cast<size_t>(was)];
			Expect(glm::distance(now.At, then.At + glm::vec2(17.0f, 13.0f)) < 0.01f && now.Built == then.Built && now.Delivered == then.Delivered, "the house stands where the layout has it, as built as it was");
		}
	}
	// both go on: a field left out would part them
	for (int k = 0; k < 480; ++k) { a.Tick(0.25f); b.Tick(0.25f); }
	const std::vector<std::string> d1 = Diff(a, b);
	Expect(d1.empty(), "two minutes on, still the same (" + Join(d1) + ")");
	Expect(SaveToText(a, file) == SaveToText(b, file), "two minutes on, the same save");

	// 1b. the night's pot survives the save: filled to its cap, saved, loaded, slept: the same night paid as without the save
	{
		Game full = saved;
		for (int k = 0; k < 20000 && !full.NightFull(); ++k) full.Tick(0.25f);
		for (int k = 0; k < 40; ++k) full.Tick(0.25f);   // a full pot stops filling
		Expect(full.NightFull() && full.NightValue() > 0, "the pot filled to its cap");
		const std::string fullText = SaveToText(full, file);
		Game loaded;
		loaded.Start(content, content.Layout);
		const LoadResult rf = LoadFromText(loaded, fullText);
		const std::vector<std::string> df = Diff(full, loaded);
		Expect(rf.What == LoadResult::Status::Loaded && rf.Warnings.empty() && df.empty(), "the full pot loads the same (" + Join(df) + Join(rf.Warnings) + ")");
		Expect(loaded.NightFull() && loaded.NightValue() == full.NightValue(), "loaded, the pot as full and worth the same");
		const int coins0 = full.Count("coin"), coins1 = loaded.Count("coin");
		const DaySummary n0 = full.Sleep(), n1 = loaded.Sleep();
		std::printf("night: pot %.0f, paid %lld (loaded: %lld); the day %lld = by you %lld + alone %lld\n", saved.NightBase, n0.Night, n1.Night, n0.Coins,
			n0.SoldByYou, n0.SoldAlone);
		Expect(n0.Night > 0 && n0.Night == n1.Night && full.Count("coin") - coins0 == loaded.Count("coin") - coins1 && full.Count("coin") - coins0 == n0.Night,
			"slept after the load: the same night paid");
		Expect(n0.SoldByYou == n1.SoldByYou && n0.SoldAlone == n1.SoldAlone && n0.SoldByYou + n0.SoldAlone == n0.Coins, "the day's summary: the same, and it adds up");
		const std::vector<std::string> ds = Diff(full, loaded);
		Expect(ds.empty() && full.NightBase == 0.0, "after the night, the same game and an empty pot (" + Join(ds) + ")");
	}

	// 2. the file: written atomically, read back; a missing file is a new game
	{
		const fs::path path = tmp / "sub" / "save.json";
		std::string err;
		Expect(SaveToFile(path.string(), a, file, &err), "written to a folder that did not exist (" + err + ")");
		Expect(fs::exists(path) && !fs::exists(path.string() + ".tmp"), "no temporary file left");
		Expect(SaveToFile(path.string(), a, file, &err), "written over the old one");
		Game c;
		c.Start(content, content.Layout);
		const LoadResult r = LoadFromFile(path.string(), c);
		Expect(r.What == LoadResult::Status::Loaded && Diff(a, c).empty(), "read back from the file, the same game");
		Game m;
		m.Start(content, content.Layout);
		Expect(LoadFromFile((tmp / "none.json").string(), m).What == LoadResult::Status::Missing && m.Count("coin") == 0, "no file: a new game");
	}

	// 2b. the copies: a cut save goes on from the one before; the older copies are 20 minutes apart; a new game keeps the old one aside
	{
		const std::string path = (tmp / "copies" / "save.json").string();
		const auto write = [&](int coins, double played)
		{
			Game g = saved;
			g.Stock["coin"] = coins;
			g.Clock = static_cast<float>(played);
			return SaveToFile(path, g, file);
		};
		const auto coins = [](const std::string& p) { return PeekSave(p).Coins; };
		const auto cut = [&](const std::string& p) { const std::string t = ReadAll(p); std::ofstream(p, std::ios::binary) << t.substr(0, t.size() / 2); };
		const auto load = [&](LoadResult& r) { Game g; g.Start(content, content.Layout); r = LoadFromFile(path, g); return g.Count("coin"); };
		LoadResult r;
		Expect(write(100, 1000) && !fs::exists(CopyPath(path, 1)), "the first save has no copy");
		Expect(write(200, 1030) && coins(path) == 200 && coins(CopyPath(path, 1)) == 100, "the save before is the first copy");
		Expect(write(300, 1060) && coins(CopyPath(path, 1)) == 200 && coins(CopyPath(path, 2)) == 100, "and goes down to the second");
		Expect(write(400, 1090) && coins(CopyPath(path, 1)) == 300 && coins(CopyPath(path, 2)) == 100, "which stays 20 minutes");
		fs::last_write_time(CopyPath(path, 2), fs::file_time_type::clock::now() - std::chrono::minutes(21));
		Expect(write(500, 1120) && coins(CopyPath(path, 1)) == 400 && coins(CopyPath(path, 2)) == 300 && coins(CopyPath(path, 3)) == 100, "and then goes down to the third");
		const SaveInfo info = PeekSave(path);
		int built = 0;
		for (const SiteInstance& site : saved.Sites) built += site.Built;
		Expect(info.Exists && info.Reads && info.Coins == 500 && info.Day == saved.Day && info.Works == built && built > 0 && info.Played == 1120.0 && info.SavedAt == file.SavedAt,
			"the list's line: day, works, coins, time");
		cut(path);
		Expect(PeekSave(path).Exists && !PeekSave(path).Reads, "a cut file: there, and does not read");
		Expect(load(r) == 400 && r.What == LoadResult::Status::Loaded && r.Copy == CopyPath(path, 1) && !r.Error.empty(), "a cut save: the copy before it");
		Expect(fs::exists(path + ".bad"), "the cut one kept as .bad");
		Expect(write(450, 1150), "it goes on");
		cut(path);
		cut(CopyPath(path, 1));
		Expect(load(r) == 300 && r.Copy == CopyPath(path, 2), "the first copy cut too: the second");
		// a file of zeros, what a power cut may leave
		Expect(write(450, 1150), "it goes on");
		std::ofstream(path, std::ios::binary) << std::string(5000, '\0');
		Expect(load(r) >= 300 && !r.Copy.empty(), "a file of zeros: a copy");

		Expect(write(600, 1200), "it goes on");
		SetAside(path);
		Expect(!fs::exists(path) && coins(BeforePath(path)) == 600 && !fs::exists(CopyPath(path, 1)) && !fs::exists(CopyPath(path, 2)), "a new game: the old one aside, without copies");
		Expect(load(r) == 0 && r.What == LoadResult::Status::Missing, "and the game is new");
		Expect(write(7, 20), "the new one saved");
		SetAside(path);
		Expect(!fs::exists(path) && coins(BeforePath(path)) == 600, "one hardly played does not push it out");
		Expect(write(8, 900) && SwapBefore(path) && coins(path) == 600 && coins(BeforePath(path)) == 8, "brought back, the other in its place");
		Expect(SwapBefore(path) && coins(path) == 8 && coins(BeforePath(path)) == 600, "and back again");
		SetAside(path);
		Expect(coins(BeforePath(path)) == 8, "one played pushes it out");
		Expect(SwapBefore(path) && coins(path) == 8 && !fs::exists(BeforePath(path)) && !SwapBefore(path), "with nothing there it only comes back; none aside: no");
		Expect(SlotPath(path, 1) == path && fs::path(SlotPath(path, 3)).filename() == "save3.json" && fs::path(SlotPath(path, 3)).parent_path() == fs::path(path).parent_path(), "the slots beside it");
		// a folder where the file should be: it cannot be written, and says so
		fs::create_directories(tmp / "taken" / "save.json" / "x");
		std::string err;
		Expect(!SaveToFile((tmp / "taken" / "save.json").string(), saved, file, &err) && !err.empty() && !fs::exists(tmp / "taken" / "save.json.tmp"), "a save that fails says why (" + err + ")");
	}

	// 2c. another game started or loaded over one that was played (the list of games) keeps nothing of it
	{
		Game fresh, over = saved;
		fresh.Start(content, content.Layout);
		over.Start(content, content.Layout);
		Expect(Diff(over, fresh).empty() && SaveToText(over, {}) == SaveToText(fresh, {}), "started over a played game: a new one (" + Join(Diff(over, fresh)) + ")");
		LoadFromText(over, text);
		Expect(Diff(over, saved).empty(), "and another loaded onto it: that one");
	}

	// 3. an unknown block and key, a missing block, a value of the wrong type
	{
		nlohmann::json j = nlohmann::json::parse(text);
		j["vineyard"] = { { "crops", { "grape", "vine" } } };   // a block of a later build
		j["economy"]["somethingNew"] = 3;
		j.erase("ground");
		j["stats"]["felled"] = "many";
		Game c;
		c.Start(content, content.Layout);
		Game fresh;
		fresh.Start(content, content.Layout);
		const LoadResult r = LoadFromText(c, j.dump());
		Expect(r.What == LoadResult::Status::Loaded, "with an unknown block, a missing one and a bad value it still loads");
		Expect(HasWarning(r, "unknown block 'vineyard'") && HasWarning(r, "ground: missing") && HasWarning(r, "'felled' has the wrong type"),
			"the warnings name them (" + Join(r.Warnings) + ")");
		{
			// a block of a later build comes back as it was in the next save
			const nlohmann::json again = nlohmann::json::parse(SaveToText(c, r.File));
			Expect(again.contains("vineyard") && again["vineyard"] == j["vineyard"], "the unknown block is kept in the next save");
		}
		Expect(c.Rolling.empty() && c.Floating.empty() && c.Sliding.empty(), "the missing block: a new game's (nothing on the chutes)");
		Expect(c.Felled == fresh.Felled, "the bad value: a new game's");
		Expect(c.Stock == saved.Stock && c.Bots.size() == saved.Bots.size() && c.PerkLevel == saved.PerkLevel, "the rest as saved");
		// a block of the wrong type and a save with nothing but its version
		nlohmann::json k = nlohmann::json::parse(text);
		k["bots"] = 7;
		Game e;
		e.Start(content, content.Layout);
		Expect(LoadFromText(e, k.dump()).What == LoadResult::Status::Loaded && e.Bots.empty() && e.Stock == saved.Stock, "a block that is not an object: skipped");
		Game v;
		v.Start(content, content.Layout);
		const LoadResult rv = LoadFromText(v, "{\"version\": 1}");
		Expect(rv.What == LoadResult::Status::Loaded && Diff(v, fresh).empty(), "a save with only its version: a new game");
		for (int t = 0; t < 40; ++t) { c.Tick(0.25f); v.Tick(0.25f); e.Tick(0.25f); }
	}

	// 3b. a save of version 1 (the tree's long nodes had twice the levels, each worth half): nothing bought is lost
	{
		Game was;
		was.Start(content, content.Layout);
		nlohmann::json j = nlohmann::json::parse(SaveToText(was, {}));
		j["version"] = 1;
		j["tree"]["levels"] = { { "dmg_arm", 25 }, { "sale_haggle", 5 }, { "move_step", 1 }, { "inv_strap", 10 } };
		for (nlohmann::json& s : j["sites"]["list"]) if (s["goal"] == "house4") s["given"] = { { "stone", 900 } };
		Game now;
		now.Start(content, content.Layout);
		const int stone = now.Count("stone");
		Expect(LoadFromText(now, j.dump()).What == LoadResult::Status::Loaded, "a save of version 1 loads");
		Expect(now.PerkLevel["dmg_arm"] == 13 && now.PerkLevel["sale_haggle"] == 3 && now.PerkLevel["move_step"] == 1 && now.PerkLevel["inv_strap"] == 10, "its levels, two in one, rounded up; the others as they were");
		for (const Perk& p : content.Hand.Perks) Expect(p.Merged == 1 || (p.Merged == 2 && p.Levels <= 13), p.Id + ": merged by two or not at all");
		int given = -1;
		for (const SiteInstance& s : now.Sites) if (s.Target->Id == "house4") given = s.Given.count("stone") ? s.Given.at("stone") : 0;
		Expect(given == 700 && now.Count("stone") == stone + 200, "the stone over what the house asks now comes back");
		Game again;
		again.Start(content, content.Layout);
		LoadFromText(again, SaveToText(now, {}));
		Expect(again.PerkLevel == now.PerkLevel, "saved and loaded again: not halved twice");
	}

	// 4. ids the content no longer has: skipped and named, nothing else lost
	{
		nlohmann::json j = nlohmann::json::parse(text);
		j["tree"]["levels"]["cap_sawyer"] = 3;
		j["tree"]["levels"]["cap_porter"] = 99;   // more levels than the node has now
		j["tools"]["owned"].push_back("laser_saw");
		j["tools"]["active"] = "laser_saw";
		j["sites"]["list"].push_back({ { "goal", "space_elevator" }, { "built", true } });
		j["hitos"]["list"].push_back({ { "id", "hito9" }, { "open", true } });
		j["autos"]["levels"]["moon_mill"] = 2;
		j["house"]["furniture"].push_back("furn_throne");
		j["bots"]["list"][0]["kind"] = "robot_chef";   // the first automaton's trade is gone: every one after it moves down an index
		Game c;
		c.Start(content, content.Layout);
		const LoadResult r = LoadFromText(c, j.dump());
		Expect(r.What == LoadResult::Status::Loaded, "with orphan ids it loads");
		Expect(!c.PerkLevel.count("cap_sawyer") && HasWarning(r, "cap_sawyer"), "the tree's cap_sawyer skipped and named");
		Expect(c.PerkLevel["cap_porter"] == content.Hand.FindPerk("cap_porter")->Levels && HasWarning(r, "cut to them"), "a level over the node's cut to its levels");
		c.PerkLevel["cap_porter"] = saved.PerkLevel.count("cap_porter") ? saved.PerkLevel.at("cap_porter") : 0;
		if (c.PerkLevel["cap_porter"] == 0) c.PerkLevel.erase("cap_porter");
		Expect(!c.Owned.count("laser_saw") && c.Me().ToolId == "hands" && HasWarning(r, "laser_saw"), "an unknown tool skipped, the hands in hand");
		Expect(HasWarning(r, "space_elevator") && HasWarning(r, "hito9") && HasWarning(r, "moon_mill") && HasWarning(r, "robot_chef") && HasWarning(r, "furn_throne"),
			"a goal, a hito, an auto level, a trade and a piece of furniture that are gone, named (" + Join(r.Warnings) + ")");
		Expect(c.Furniture == saved.Furniture, "the furniture as saved, the gone piece left out");
		Expect(c.PerkLevel == saved.PerkLevel && c.Bots.size() + 1 == saved.Bots.size(), "the rest as saved, the automaton of the gone trade left out");
		// the chargers' places and queues follow the automatons down an index: the same automaton (its trade and place) in each
		bool follow = true;
		int places = 0;
		Game sv = saved;   // (SlotsOf and QueueOf are not const)
		for (int ch = 0; ch < sv.Chargers(); ++ch)
		{
			const std::vector<int>& before = sv.SlotsOf(ch);
			const std::vector<int>& after = c.SlotsOf(ch);
			follow &= before.size() == after.size();
			for (size_t k = 0; k < before.size() && k < after.size(); ++k)
			{
				const int expect = before[k] <= 0 ? -1 : before[k] - 1;   // the gone automaton's place is freed
				follow &= after[k] == expect;
				if (expect >= 0)
				{
					++places;
					follow &= c.Bots[static_cast<size_t>(expect)].Kind == sv.Bots[static_cast<size_t>(before[k])].Kind &&
						c.Bots[static_cast<size_t>(expect)].At == sv.Bots[static_cast<size_t>(before[k])].At;
				}
			}
			std::vector<int> queue;
			for (const int k : sv.QueueOf(ch)) if (k > 0) { queue.push_back(k - 1); ++places; }
			follow &= c.QueueOf(ch) == queue;
		}
		Expect(follow && places > 0, "the chargers' places and queues follow the automatons down an index (" + std::to_string(places) + " checked)");
		for (int t = 0; t < 80; ++t) c.Tick(0.25f);   // and the game goes on
	}

	// 5. a corrupt file: said, kept aside as .bad, a new game, no crash
	{
		const fs::path path = tmp / "corrupt.json";
		{
			std::ofstream out(path, std::ios::binary);
			out << text.substr(0, text.size() / 2);
		}
		Game c;
		c.Start(content, content.Layout);
		const LoadResult r = LoadFromFile(path.string(), c);
		Expect(r.What == LoadResult::Status::Corrupt && !r.Error.empty(), "a cut file: corrupt (" + r.Error + ")");
		Expect(!fs::exists(path) && fs::exists(path.string() + ".bad") && ReadAll(path.string() + ".bad") == text.substr(0, text.size() / 2), "moved aside to .bad");
		Game fresh;
		fresh.Start(content, content.Layout);
		Expect(Diff(c, fresh).empty(), "and the game is new");
		Game n;
		n.Start(content, content.Layout);
		Expect(LoadFromText(n, "[1, 2, 3]").What == LoadResult::Status::Corrupt && LoadFromText(n, "").What == LoadResult::Status::Corrupt, "not an object, empty: corrupt");
	}

	// 6. the progress while away: the automatons' income measured while playing, at economy.json offline's rate, for its maxHours at most
	{
		Game c;
		c.Start(content, content.Layout);
		SaveFile f;
		f.SavedAt = 1000.0;
		f.Income.Mark(100.0f, 500);
		f.Income.Mark(400.0f, 2000);
		f.Income.Mark(700.0f, 6500);   // 6000 coins in 600 s: 10 a second
		Expect(std::fabs(f.Income.Rate() - 10.0) < 1e-9, "the income over the window: 10 a second");
		const float rate = content.Econ.OfflineRate, hours = content.Econ.OfflineMaxHours;
		const AwaySummary one = ApplyAway(c, f, 1000.0 + 3600.0);
		Expect(one.Coins == static_cast<long long>(std::floor(10.0 * rate * 3600.0)) && c.Count("coin") == one.Coins && c.BotEarned == one.Coins,
			"an hour away: " + std::to_string(one.Coins) + " coins, the automatons'");
		Expect(c.SoldAlone == one.Coins && c.SoldByYou == 0 && c.NightBase == 0.0 && c.NightValue() == 0, "sold on their own; the night's pot does not fill while away");
		Game d;
		d.Start(content, content.Layout);
		const AwaySummary day = ApplyAway(d, f, 1000.0 + 24.0 * 3600.0);
		Expect(day.CountedSeconds == static_cast<double>(hours) * 3600.0 && day.Coins == static_cast<long long>(std::floor(10.0 * rate * hours * 3600.0)),
			"a day away counts maxHours at most (" + std::to_string(day.Coins) + ")");
		// what was earned away is not income measured while playing: the rate after it is still 10 a second
		SaveFile g2;   // (f's marks were moved up by the absences above)
		g2.SavedAt = 1000.0;
		g2.Income.Mark(100.0f, 500);
		g2.Income.Mark(700.0f, 6500);
		Game q;
		q.Start(content, content.Layout);
		q.BotEarned = 6500;
		q.Clock = 700.0f;
		const AwaySummary back = ApplyAway(q, g2, 1000.0 + 3600.0);
		g2.Income.Mark(730.0f, q.BotEarned + 300);   // 30 s more of play at 10 a second
		Expect(back.Coins > 0 && std::fabs(g2.Income.Rate() - 10.0) < 1e-6, "the coins of the absence do not raise the measured rate (" + std::to_string(g2.Income.Rate()) + ")");
		Game e;
		e.Start(content, content.Layout);
		Expect(ApplyAway(e, f, 500.0).Coins == 0 && e.Count("coin") == 0, "a clock that went back: nothing");
		SaveFile shortRun;
		shortRun.SavedAt = 1000.0;
		shortRun.Income.Mark(0.0f, 0);
		shortRun.Income.Mark(30.0f, 900);
		Game s;
		s.Start(content, content.Layout);
		Expect(ApplyAway(s, shortRun, 1000.0 + 3600.0).Coins == 0, "under a minute measured: no rate");
		IncomeMeter m;
		for (int k = 0; k <= 40; ++k) m.Mark(30.0f * static_cast<float>(k), 10LL * k);
		Expect(m.Marks.front().first >= 1200.0f - IncomeMeter::WindowSeconds - 30.0f && std::fabs(m.Rate() - 1.0 / 3.0) < 1e-6, "the window keeps the last ten minutes");
		m.Mark(5.0f, 0);
		Expect(m.Marks.size() == 1, "a new game's clock starts the window again");
	}

	// 7. the settings: kept, with the keys this build does not know
	{
		const fs::path path = tmp / "settings.json";
		Settings s;
		s.Shake = 0.5f;
		s.Volume = 0.25f;
		s.Controller["stepHeight"] = 0.55f;
		s.UiScale = 1.15f;
		s.Hud = "flat";
		s.HudLag = false;
		s.Slot = 2;
		s.Effects = 0.4f;
		s.Ambience = 0.3f;
		s.Interface = 0.0f;
		s.Mouse = 1.7f;
		s.InvertY = true;
		s.Keys = { { "use", "G" } };
		SetPicture(s, "low");
		s.Fov = 72.0f;
		s.VSync = false;
		s.Fullscreen = true;
		s.Unknown["futureToggle"] = "true";
		std::string err;
		Expect(SaveSettings(path.string(), s, &err), "the settings written (" + err + ")");
		const Settings r = LoadSettings(path.string());
		Expect(r.Shake == 0.5f && r.Volume == 0.25f && r.GrassQuality == "low" && r.Controller == s.Controller && r.UiScale == 1.15f && r.Hud == "flat" && !r.HudLag && r.Slot == 2 && r.Unknown.size() == 1 && r.Unknown.count("futureToggle"),
			"the settings read back, the unknown key kept");
		Expect(r.Effects == 0.4f && r.Ambience == 0.3f && r.Interface == 0.0f && r.Mouse == 1.7f && r.InvertY && r.Keys == s.Keys && PictureOf(r) == "low" && r.Samples == 2 && r.ShadowSize == 1024 && r.Fov == 72.0f && !r.VSync && r.Fullscreen,
			"the options read back");
		{
			std::ofstream out(path, std::ios::binary);
			out << "{ \"samples\": 99, \"shadowSize\": 3, \"fov\": 400, \"renderScale\": 0, \"mouse\": -4, \"keys\": { \"use\": \"Escape\", \"eat\": \"W\" } }";
		}
		const Settings odd = LoadSettings(path.string());
		Expect(odd.Samples == 8 && odd.ShadowSize == 1024 && odd.Fov == 85.0f && odd.RenderScale == 0.5f && odd.Mouse == 0.2f, "what is out of its range comes inside");
		KeyMap map;
		map.Read(odd.Keys);
		Expect(!map.Moved() && map.Of(GB::Key::E) == GB::Key::E, "a key that cannot be taken, or that another action has, leaves the keys as they were born");
		{
			std::ofstream out(path, std::ios::binary);
			out << "{ \"shake\": \"loud\", \"volume\": 7";
		}
		std::vector<std::string> warnings;
		const Settings bad = LoadSettings(path.string(), &warnings);
		Expect(bad.Shake == 1.0f && bad.Volume == 1.0f && bad.UiScale == 1.0f && bad.Hud == "mixed" && bad.HudLag && !warnings.empty(), "a broken settings file: the defaults");
		const Settings none = LoadSettings((tmp / "none.json").string());
		Expect(none.Shake == 1.0f && none.Volume == 1.0f, "no settings file: the defaults");
	}

	// 8. the options panel: its rows, their steps, the picture as a whole
	{
		Settings s;
		KeyMap keys;
		Expect(PictureOf(s) == "high", "what the game brings is the high picture");
		for (int t = 0; t < kOptionTabs; ++t)
		{
			const OptionTab tab = static_cast<OptionTab>(t);
			const std::vector<OptionRow> rows = OptionRows(tab, s, keys);
			for (const OptionRow& row : rows)
			{
				if (row.What == OptionRow::Kind::Key || row.What == OptionRow::Kind::Press) { Expect(!NudgeOption(s, row.Id, 1), "not a value: " + row.Id); continue; }
				const auto value = [&](const Settings& of) { for (const OptionRow& now : OptionRows(tab, of, keys)) if (now.Id == row.Id) return now.Value; return std::string("?"); };
				Settings there = s, back = s;
				Expect(NudgeOption(there, row.Id, -1) && value(there) != row.Value, "a step changes " + row.Id);
				back = there;
				NudgeOption(back, row.Id, 1);
				Expect(value(back) == row.Value, "and a step back undoes it: " + row.Id);
				Settings reset = there;
				ResetOptions(reset, tab);
				Expect(value(reset) == row.Value, "the tab as the game brings it: " + row.Id);
			}
			// every row can be reached with the arrows, and the panel is closed from its foot
			std::set<int> seen;
			for (int line = 0, at = 0; line <= rows.back().Line; ++line, at = StepRow(rows, at, 1, 0)) { seen.insert(at); seen.insert(StepRow(rows, at, 0, 1)); }
			Expect(seen.size() == rows.size() && rows[static_cast<size_t>(StepRow(rows, 0, -1, 0))].What == OptionRow::Kind::Press, std::string("the arrows reach every row of ") + OptionTabName(tab));
		}
		for (const char* name : { "low", "medium", "high", "ultra" }) { SetPicture(s, name); Expect(PictureOf(s) == name, std::string("the picture ") + name); }
		NudgeOption(s, "shadowSize", 1);
		Expect(PictureOf(s) == "custom", "a part chosen on its own: custom");
		NudgeOption(s, "picture", 1);
		Expect(PictureOf(s) == "low", "from custom, the first");
		Expect(SlideOption(s, "volume", 0.52f) && std::fabs(s.Volume - 0.5f) < 1e-4f && !SlideOption(s, "hud", 0.5f), "a slider stops at its marks");
	}

	// 9. the keys: moved, swapped, refused, told in the texts, and read by the game where they are now
	{
		KeyMap keys;
		const auto name = [](GB::Key k) { return std::string(GB::KeyName(k)); };
		Expect(keys.Retell("[E] sell (Tab)", name) == "[E] sell (Tab)", "the texts as they are");
		Expect(keys.Bind("use", GB::Key::G) == KeyMap::Bound::Yes && keys.Bind("upgrades", GB::Key::E) == KeyMap::Bound::Yes && keys.Bind("look", GB::Key::G) == KeyMap::Bound::Swapped, "two moved and one swapped");
		Expect(keys.Of(GB::Key::E) == GB::Key::F && keys.Of(GB::Key::F) == GB::Key::G && keys.Of(GB::Key::Tab) == GB::Key::E, "each where it was put");
		for (const GB::Key no : { GB::Key::Escape, GB::Key::D3, GB::Key::Enter }) Expect(keys.Bind("use", no) == KeyMap::Bound::No, "that key is not given");
		Expect(keys.Retell("[E] sell - Tab: tree (Tab) (F), Tabla, E", name) == "[F] sell - E: tree (E) (G), Tabla, E", "the texts name the keys of now, each once");
		KeyMap again;
		again.Read(keys.Written());
		Expect(again.Written() == keys.Written() && keys.Written().size() == 3, "written and read");
		GB::ScriptedInput input;
		const BoundInput bound(input, keys);
		input.SetKey(GB::Key::F, true);
		Expect(bound.IsKeyDown(GB::Key::E) && !bound.IsKeyDown(GB::Key::F) && !bound.IsKeyDown(GB::Key::Tab), "the game hears the action, not the key");
		input.SetKey(GB::Key::F, false);
		keys.Bind("forward", GB::Key::Up);
		input.SetKey(GB::Key::Up, true);
		Expect(GB::ReadCharacterInput(bound, 0.0f).Move.y > 0.5f, "and walks with it");

		MenuKeys menu;
		menu.Read(input, 0.016f);
		Expect(menu.Down() == -1 && menu.Down() == 0, "an arrow moves one, once");
		int steps = 0;
		for (int i = 0; i < 60; ++i) { menu.Read(input, 0.016f); steps -= menu.Down(); }
		Expect(steps >= 4 && steps <= 8, "held, it repeats (" + std::to_string(steps) + ")");
		input.SetKey(GB::Key::Enter, true);
		menu.Swallow();
		menu.Read(input, 0.016f);
		GB::Key key;
		Expect(!menu.Accept() && !menu.Any(key), "what was down when a menu opens does not count");
		input.SetKey(GB::Key::K, true);
		menu.Read(input, 0.016f);
		Expect(menu.Any(key) && key == GB::Key::K, "the new key of an action");
	}

	fs::remove_all(tmp, ec);
	if (g_Failures == 0) std::printf("incremental_save: all checks passed\n");
	return g_Failures == 0 ? 0 : 1;
}
