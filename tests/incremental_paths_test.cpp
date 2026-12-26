// The open order of the first stretch (the director 2026-12-26): from the workbench to hito 1 the player chooses what to build, whatever the
// order; the houses and the hito ask for works, not for these or those. No choice may leave the game stuck. CPU only.
#include "HudData.h"
#include "Look.h"
#include "Save.h"
#include <nlohmann/json.hpp>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

using namespace GB::Incremental;

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAILED: %s\n", what.c_str()); ++failures; }
	}
	int At(const Game& g, const std::string& goal)
	{
		for (size_t i = 0; i < g.Sites.size(); ++i) if (g.Sites[i].Target->Id == goal) return static_cast<int>(i);
		return -1;
	}
	void Build(Game& g, std::initializer_list<const char*> goals)
	{
		for (const char* id : goals) { SiteInstance& s = g.Sites[static_cast<size_t>(At(g, id))]; s.Built = true; s.Delivered = s.Target->Amount; }
	}
	std::string Built(const Game& g)
	{
		std::string out;
		for (const SiteInstance& s : g.Sites) if (s.Built) out += s.Target->Id + " ";
		return out;
	}
	// pays an open site as the player does: the materials, then the coins
	bool Pay(Game& g, int site)
	{
		g.Stock["coin"] = g.Sites[static_cast<size_t>(site)].Target->Amount;
		for (const auto& [res, n] : g.Sites[static_cast<size_t>(site)].Target->Materials) g.Stock[res] = n;
		for (int k = 0; k < 3 && g.CanDeliver(site); ++k) g.Deliver(site);
		return g.Sites[static_cast<size_t>(site)].Built;
	}
}

int GBTest_incremental_paths(int, char**)
{
	Content content;
	const std::string error = content.Load(DefaultContentDir());
	Check(error.empty(), error);
	if (failures) return 1;
	Game blank;
	blank.Start(content, content.Layout);

	// ---- every way there is through the works: each set of works reached is played on once, up to the hito
	{
		std::set<std::string> seen;
		std::vector<Game> open{ blank };
		size_t ends = 0, choices = 0;
		while (!open.empty())
		{
			Game g = std::move(open.back());
			open.pop_back();
			const std::string mark = Built(g);
			if (!seen.insert(mark).second) continue;
			if (g.HitoOffered(0)) { ++ends; Check(g.CurrentMeta().What != Meta::Kind::End, "the hito is there: " + mark); continue; }
			int offered = 0;
			for (size_t i = 0; i < g.Sites.size(); ++i)
			{
				if (!g.SiteOpen(static_cast<int>(i))) continue;
				++offered;
				const std::string zone = [&] { for (const Placement& p : content.Layout) if (p.Element == g.Sites[i].Def->Id) return p.Zone; return std::string(); }();
				Check(g.ZoneOpen(zone), g.Sites[i].Target->Id + " is offered in a zone still shut, after " + mark);
				Game next = g;
				Check(Pay(next, static_cast<int>(i)), g.Sites[i].Target->Id + " is offered and cannot be paid, after " + mark);
				if (next.Built(g.Sites[i].Target->Id)) open.push_back(std::move(next));
			}
			Check(offered > 0, "stuck after " + mark);
			Check(g.SiteOpen(g.CurrentSiteIndex()), "something open is suggested after " + mark);
			choices += offered > 1;
		}
		std::printf("ways: %zu states, %zu with a choice, %zu ends at the hito\n", seen.size(), choices, ends);
		Check(ends > 20 && choices > 60, "there are many ways to the hito");
	}
	// ---- the works left behind can still be built, and only without any the island is finished
	{
		Game g = blank;
		Build(g, { "workbench", "stone_bench", "bot_workshop", "house1", "stone_chute", "log_chute", "house2", "plank_chute", "better_saw_bench", "house3" });
		Check(g.HitoOffered(0) && g.CurrentSiteIndex() == At(g, "planer"), "a work that costs less than the hito is suggested first");
		g.Pin("hito1");
		Check(g.CurrentSiteIndex() < 0 && g.CurrentMeta().What == Meta::Kind::Hito, "the hito, if the player wants it");
		g.Hitos[0].Paid = g.Hitos[0].Open = true;
		Check(g.SiteOpen(At(g, "log_flume")) && !g.SiteOpen(At(g, "house4")), "then the flume, and the house after it, as ever");
		Build(g, { "log_flume", "house4", "house5" });
		Check(g.CurrentMeta().What == Meta::Kind::Site && g.CanPin("planer"), "with the house done, the works left");
		Build(g, { "planer", "water_saw" });
		Check(g.CurrentMeta().What == Meta::Kind::End, "and then the end");
	}
	// ---- the pinned goal
	{
		Game g = blank;
		Check(!g.CanPin("house1") && !g.CanPin("log_chute") && !g.Pin("log_chute") && !g.CanPin("nothing"), "nothing to choose before the workbench");
		Build(g, { "workbench" });
		Check(g.CurrentSiteIndex() == At(g, "log_chute"), "the game suggests one");
		Check(g.Pin("stone_bench") && g.CurrentSiteIndex() == At(g, "stone_bench") && CurrentGoal(g).What.Index == At(g, "stone_bench"), "the player's goal comes first, in the panel too");
		g.Stock["coin"] = 350;
		Check(g.Deliver(At(g, "log_chute")) == 350 && g.Built("log_chute"), "another can still be paid");
		Check(g.CurrentSiteIndex() == At(g, "stone_bench"), "and the goal stays");
		g.Pin("stone_bench");
		Check(g.Pinned.empty(), "pinned twice, let go");
		g.Pin("bot_workshop");
		Build(g, { "bot_workshop" });
		Check(g.CurrentSiteIndex() == At(g, "stone_bench"), "built, the suggestion again: the cheapest open");
		Check(g.CanPin("house1") && g.ChooseTrade("wood"), "the house is open, now that two works stand");
		Build(g, { "stone_bench" });
		Check(g.CurrentSiteIndex() == At(g, "plank_chute"), "the works of one's trade first");
		g.TradeId = "stone";
		Check(g.CurrentSiteIndex() == At(g, "house1"), "those of another count double");
		g.Pin("plank_chute");
		Check(g.CurrentSiteIndex() == At(g, "plank_chute"), "a work before the house, if one wants");
		// the marks and the panel say the same: while there is something to choose the steps do not lead, and a tool that can be paid waits its turn
		Check(!g.Choosing(), "in the first minutes the steps lead");
		g.StepsDone = Game::kGuideSteps;
		Check(g.Choosing(), "then the goal does");
		g.Owned.insert("axe");
		Build(g, { "house1", "better_saw_bench" });
		g.Stock["coin"] = 5891;   // (the director's own game)
		Check(CurrentGoal(g).Tool.empty() && CurrentGoal(g).What.Index == At(g, "plank_chute") && ToolsOffered(g).size() == 1, "pinned, the hand saw does not take its place, but is offered");
		g.Pin("");
		Check(CurrentGoal(g).Tool == "hand_saw" && CurrentGoal(g).Ready, "unpinned and with its price in the purse, the hand saw");
		g.Hitos[0].Open = true;
		Check(!g.Choosing(), "after hito 1, the steps again");
	}
	// ---- the stone path: dressed at the bench, never the stone a house waits for; the masons dress theirs
	{
		Game g = blank;
		Build(g, { "workbench", "stone_bench", "log_chute", "house1" });
		g.Me().Carried["stone"] = 9;
		Check(g.Queueable("cut_stone") == 9 && g.Queue("cut_stone", -1) == 9 && g.Count("cut_stone") == 9 && !g.Carrying(), "the arms' stone dressed at once");
		Check(g.ArrivalValue("cut_stone") > 1.5 * g.ArrivalValue("stone"), "worth more");
		Build(g, { "bot_workshop", "stone_chute" });
		g.Stock["stone"] = 70;
		Check(g.SiteOpen(At(g, "house2")) && g.NeededNow("stone") == 60 && g.Queueable("cut_stone") == 10, "the 60 the house waits for are not dressed");
		Check(g.Dressed("stone") == "cut_stone" && g.Dressed("log") == "log", "what a mason brings is sold dressed");
		const int chute = At(g, "stone_chute");
		Check(g.Chute(chute) == 69 && g.Count("stone") == 10, "down the chute: the 9 dressed and the house's 60, not the rough that can be dressed");
		g.Tick(20.0f);
		Check(g.MaterialNeeded(At(g, "house2"), "stone") == 0, "at the house");
	}
	// ---- the trade
	{
		Game g = blank;
		Check(!g.TradeOpen() && !g.ChooseTrade("wood"), "no trade before the workbench");
		Build(g, { "workbench", "bot_workshop" });
		const int arm = g.Offer("dmg_arm").Cost, load = g.Offer("inv_strap").Cost;
		const double porter = g.BotCost("porter");
		Check(g.ChooseTrade("wood") && g.Offer("dmg_arm").Cost == static_cast<int>(std::lround(arm * 0.75)) && g.Offer("inv_strap").Cost == load && g.BotCost("porter") == porter, "a quarter off its own, the rest as it was");
		Check(!g.CanChooseTrade("wood") && g.ChooseTrade("bots") && g.BotCost("porter") == std::round(porter * 0.75) && g.Offer("dmg_arm").Cost == arm, "changed, the other's go off");
		Check(!g.ChooseTrade("stone"), "once a day");
		g.Sleep();
		Check(g.ChooseTrade("stone") && g.Offer("inv_strap").Cost < load, "after sleeping, again");
		std::set<std::string> branches;
		for (const Economy::Trade& t : content.Econ.Trades) for (const std::string& b : t.Branches) branches.insert(b);
		Check(content.Econ.Trades.size() == 3 && branches.size() == 12, "three trades");
	}
	// ---- the hito: coins, or wares worth a tenth more than at the box
	{
		Game g = blank;
		Build(g, { "workbench", "log_chute", "stone_bench", "house1", "bot_workshop", "stone_chute", "house2", "plank_chute", "better_saw_bench", "house3" });
		Check(g.HitoOffered(0) && !g.CanPayHito(0), "nothing to pay with");
		g.Stock["cut_stone"] = 1000;
		g.Stock["plank"] = 100;
		const int need = g.HitoNeeded(0);
		Check(g.CanPayHito(0) && std::fabs(g.HitoWorth(0, "plank") - 1.1 * g.ArrivalValue("plank")) < 1e-4, "wares pay a tenth more than they sell for");
		const int paid = g.PayHito(0);
		Check(paid == static_cast<int>(std::lround(1000 * 6 * 1.1) + std::lround(100 * 15 * 1.1)) && g.HitoNeeded(0) == need - paid && g.Count("cut_stone") == 0 && g.Count("plank") == 0, "they count for its coins");
		Game half = blank;
		std::string text;
		g.Stock["coin"] = g.HitoNeeded(0) + 5;
		g.Stock["plank"] = 50;
		Check(g.PayHito(0) > 0 && g.Hitos[0].Paid && g.Count("coin") == 5 && g.Count("plank") == 50, "the rest in coins, whole, and the planks are kept");
		Game rich = blank;
		Build(rich, { "workbench", "log_chute", "stone_bench", "house1", "bot_workshop", "stone_chute", "house2", "plank_chute", "better_saw_bench", "house3" });
		rich.Stock["cut_stone"] = 1000000;
		rich.PayHito(0);
		Check(rich.Hitos[0].Paid && rich.Count("cut_stone") > 900000, "with stone alone, and no more of it than it takes");
	}
	// ---- saved, and shared
	{
		Game g = blank;
		Build(g, { "workbench", "stone_bench" });
		g.Pin("bot_workshop");
		g.ChooseTrade("stone");
		g.ChooseTrade("bots");
		Game back = blank;
		std::vector<std::string> warnings;
		Check(LoadShared(back, ShareBlocks(g), &warnings) && warnings.empty(), "read");
		Check(back.Pinned == "bot_workshop" && back.TradeId == "bots" && back.TradeChanged && back.Built("stone_bench"), "the goal, the trade and the works");
	}
	// ---- a save from before the workshop: whoever had the automatons has them
	for (const bool house : { true, false })
	{
		Game g = blank;
		if (house) Build(g, { "workbench", "log_chute", "plank_chute", "house1", "better_saw_bench" });
		else Build(g, { "workbench", "log_chute" });
		std::map<std::string, std::string> blocks = ShareBlocks(g);
		nlohmann::json sites = nlohmann::json::parse(blocks["sites"]);
		nlohmann::json kept = nlohmann::json::array();
		for (const nlohmann::json& s : sites["list"]) if (s["goal"] != "bot_workshop" && s["goal"] != "stone_bench") kept.push_back(s);
		sites["list"] = kept;
		blocks["sites"] = sites.dump();
		Game back = blank;
		Check(LoadShared(back, blocks, nullptr), "an older save is read");
		Check(back.Built("bot_workshop") == house && !back.Built("stone_bench") && back.BotOpen("porter") == house, house ? "with the house it has the workshop" : "without it, to be built");
		if (house) Check(back.SiteOpen(At(back, "house2")) && back.CanPin("stone_bench"), "and goes on: the next house open, and the new works too");
	}

	if (failures == 0) std::printf("incremental_paths: all checks passed\n");
	return failures ? 1 : 0;
}
