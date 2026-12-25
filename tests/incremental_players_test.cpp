// Several on one island (Players.h, Players.cpp): what each one has of their own and what is everybody's, arriving and leaving, that alone nothing
// changes, and that a saved game remembers those who came.
#include "Game.h"
#include "IncrementalData.h"
#include "Save.h"
#include <nlohmann/json.hpp>
#include <cmath>
#include <cstdio>
#include <string>

using namespace GB::Incremental;

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAILED: %s\n", what.c_str()); ++failures; }
	}
}

int GBTest_incremental_players(int, char**)
{
	const std::string dir = DefaultContentDir();
	Content content;
	const std::string error = content.Load(dir);
	Check(error.empty(), error);
	if (failures) return 1;
	Game g;
	g.Start(content, content.Layout);
	Check(g.Players.size() == 1 && g.PlayersHere() == 1 && g.Acting == 0 && g.Join("") == -1, "alone, there is one");

	// ---- arriving
	const int ana = g.Join("Ana");
	Check(ana == 1 && g.PlayersHere() == 2, "one more");
	Check(g.Join("Biel") == 2 && g.Join("Cati") == 3 && g.Join("Dora") == -1, "four at most");
	g.Leave(2);
	g.Leave(3);
	g.Leave(0);
	Check(g.PlayersHere() == 2 && g.Players[0].Here, "they go; the one whose game it is stays");
	Check(g.Join("Cati") == 3 && g.Players.size() == 4, "back to the place they had");
	g.Leave(3);

	// ---- each their arms and their tool, one island
	g.Owned.insert({ "axe", "pick" });
	g.Me().ToolId = "axe";
	int rock = -1;
	for (size_t i = 0; i < g.Nodes.size() && rock < 0; ++i) if (g.CanStrike(static_cast<int>(i)) && !g.Nodes[i].Rule->Plant && g.Nodes[i].Rule->Yield.count("stone")) rock = static_cast<int>(i);
	Check(rock >= 0, "a rock to strike");
	if (failures) return 1;
	const float whole = g.Nodes[static_cast<size_t>(rock)].Health;
	const float byHost = g.Strike(rock, 1.0f).Damage;
	const float left = g.Nodes[static_cast<size_t>(rock)].Health;
	{
		const As them(g, ana);
		Check(g.Select("pick") && g.HeldTool().Id == "pick", "a tool made is there for everybody");
		Check(left < whole && g.Nodes[static_cast<size_t>(rock)].Health == left, "the rock is one for all");
		Check(g.Strike(rock, 1.0f).Damage > byHost, "each strikes with the one in their hand");
		for (int k = 0; k < 60 && g.CanStrike(rock); ++k) g.Strike(rock, 1.0f);
		Check(g.LoadNow() > 0 && g.Count("stone") == 0, "what they break goes into their arms");
	}
	Check(g.Acting == 0 && g.HeldTool().Id == "axe" && g.LoadNow() == 0 && g.Room("stone") > 0, "and not into the others'");
	{
		const As them(g, ana);
		const int coins = g.Count("coin");
		Check(g.CanSell() && !g.Sell().empty() && g.Me().LastSale.Coins > 0 && g.Count("coin") > coins, "and they sell it");
	}
	Check(g.Count("coin") > 0 && g.Me().LastSale.Coins == 0, "the coins are everybody's");

	// ---- what each one ate, and their skills
	g.Players[1].Buffs["walk"] = { 0.5f, 10.0f, "tomato" };
	Check(g.BuffOn("walk") == 0.0f, "one's food is not another's");
	{ const As them(g, ana); Check(g.BuffOn("walk") == 0.5f && g.Stats().Carry > 0.0f, "but it works for them"); }
	for (int k = 0; k < 110; ++k) g.Tick(0.1f);
	Check(g.Players[1].Buffs.empty(), "and wears off");
	g.Rounds.Lamps.insert("lamp_skills");
	{ const As them(g, ana); Check(g.UseSkill("whistle") && !g.UseSkill("whistle"), "their whistle"); }
	Check(g.SkillWait("whistle") == 0.0f, "has a wait of its own");
	for (int k = 0; k < 20; ++k) g.Tick(0.1f);
	Check(std::fabs(g.Players[1].SkillClock["whistle"] - 2.0f) < 0.05f, "that goes by once a tick");

	// ---- the wagon has one driver
	{
		for (SiteInstance& s : g.Sites) s.Built = true;
		for (HitoInstance& h : g.Hitos) h.Paid = h.Open = true;
		Check(g.MineOpen(), "the mine is open");
		{ const As them(g, ana); g.Board(true); Check(g.Riding(), "Ana drives"); }
		g.Board(true);
		Check(!g.Riding() && g.Mine.Train.Rider == ana, "nobody takes it from her");
		g.Board(false);
		Check(g.Mine.Train.Aboard, "nor stops it");
	}

	// ---- saved, and leaving
	g.Players[1].Carried["stone"] = 3;
	Game loaded;
	loaded.Start(content, content.Layout);
	Check(LoadFromText(loaded, SaveToText(g, SaveFile{})).What == LoadResult::Status::Loaded && loaded.Players.size() == 4 && loaded.PlayersHere() == 1, "loaded, those who came are away");
	Check(loaded.Join("Ana") == ana && loaded.Players[1].Carried["stone"] == 3 && loaded.Players[1].ToolId == "pick", "and come back with what they had");
	const int stones = g.Count("stone");
	g.Leave(ana);
	Check(g.Count("stone") == stones + 3 && g.Players[1].Carried.empty() && !g.Mine.Train.Aboard, "one who goes leaves the load on the pile and the wagon free");
	nlohmann::json j = nlohmann::json::parse(SaveToText(g, SaveFile{}));
	j.erase("players");
	loaded.Start(content, content.Layout);
	Check(LoadFromText(loaded, j.dump()).What == LoadResult::Status::Loaded && loaded.Players.size() == 1, "a game from before loads, with one");
	if (!failures) std::printf("incremental_players: OK\n");
	return failures ? 1 : 0;
}
