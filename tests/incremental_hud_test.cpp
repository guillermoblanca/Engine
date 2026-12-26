// What the HUD says of the game (HudData.h): the goal with what is missing, the coins a minute, what an automaton pays back, the upgrades that
// have become payable, the load, the ground walked by. CPU only; none of it may change the game.
#include "HudData.h"
#include "Look.h"
#include "Save.h"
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
	void BuildTo(Game& g, const std::string& last)
	{
		for (SiteInstance& s : g.Sites) { s.Built = true; if (s.Target->Id == last) return; }
	}
}

int GBTest_incremental_hud(int, char**)
{
	Content content;
	const std::string error = content.Load(DefaultContentDir());
	Check(error.empty(), error);
	if (failures) return 1;

	// the goal: the workbench, 40 coins
	Game g;
	g.Start(content, content.Layout);
	{
		GoalView v = CurrentGoal(g);
		Check(v.What.What == Meta::Kind::Site && v.Rows.size() == 1 && v.Rows[0].Resource == "coin", "a new game's goal is paid in coins");
		const int need = v.Rows[0].Need;
		Check(v.Rows[0].Missing() == need && v.Share == 0.0f && !v.Ready, "nothing of it at the start");
		g.Stock["coin"] = need - 7;
		v = CurrentGoal(g);
		Check(v.Rows[0].Missing() == 7 && !v.Ready, "seven coins to go");
		g.Stock["coin"] = need + 100;
		v = CurrentGoal(g);
		Check(v.Rows[0].Missing() == 0 && v.Rows[0].Have == need && v.Ready && std::fabs(v.Share - 1.0f) < 1e-5f, "more than enough is all of it, no more");
	}
	// a tool that can be made and costs no more than the next goal is the goal, until it is made; then the house again
	{
		Game t;
		t.Start(content, content.Layout);
		const auto build = [&](const std::string& last) { for (SiteInstance& s : t.Sites) { s.Built = true; if (s.Target->Id == last) break; } };
		build("workbench");
		Check(CurrentGoal(t).Tool == "axe", "with the workbench, the axe");
		t.Owned.insert("axe");
		Check(CurrentGoal(t).Tool.empty() && CurrentGoal(t).What.Index == t.CurrentSiteIndex(), "made: the next work");
		build("better_saw_bench");
		t.Stock["coin"] = 5772;   // (the director's own game)
		const GoalView v = CurrentGoal(t);
		Check(v.Tool == "hand_saw" && v.Ready && v.Rows.size() == 1 && t.Sites[static_cast<size_t>(v.What.Index)].Def->Id == "better_saw_bench", "with the saw bench and 5,772 coins, the hand saw, ready at its bench");
		t.Owned.insert("hand_saw");
		Check(CurrentGoal(t).Tool.empty(), "then the house");
	}
	// a goal of several things: a row each, what was delivered and what one carries both counted
	{
		int site = -1;
		for (size_t i = 0; i < g.Sites.size() && site < 0; ++i) if (!g.Sites[i].Target->Materials.empty()) site = static_cast<int>(i);
		Check(site >= 0, "a goal asks for materials");
		if (site >= 0)
		{
			const auto& [res, need] = *g.Sites[static_cast<size_t>(site)].Target->Materials.begin();
			g.Sites[static_cast<size_t>(site)].Given[res] = need / 2;
			g.Stock[res] = 1;
			g.Me().Carried[res] = 1;
			const GoalView v = ViewOf(g, { Meta::Kind::Site, site });
			const GoalView::Row* row = nullptr;
			for (const GoalView::Row& r : v.Rows) if (r.Resource == res) row = &r;
			Check(v.Rows.size() >= 2 && row && row->There == need / 2 && row->Have == need / 2 + 2 && row->Missing() == need - need / 2 - 2, "the material's row: delivered, had and missing");
			g.Stock[res] = g.Me().Carried[res] = 0;
		}
	}
	// a hito, and its work once paid
	{
		const int h = g.HitoIndex("hito1");
		HitoInstance& hito = g.Hitos[static_cast<size_t>(h)];
		GoalView v = ViewOf(g, { Meta::Kind::Hito, h });
		Check(v.Rows.size() == hito.Def->Cost.size() && v.Work < 0.0f, "a hito's cost");
		hito.Paid = true;
		v = ViewOf(g, { Meta::Kind::Hito, h });
		Check(v.Ready && v.Work > 0.0f && v.Work <= hito.Def->WorkSeconds + 0.01f, "paid: the seconds of its work left");
	}

	// the coins a minute: sales only, and only the last minute's
	{
		Game e;
		e.Start(content, content.Layout);
		e.Stock["coin"] = 5000;
		e.CoinsEarned = 5000;
		const auto earn = [&](int coins, bool byYou) { e.Stock["coin"] += coins; e.CoinsEarned += coins; (byYou ? e.SoldByYou : e.SoldAlone) += coins; };   // (as Game::Earn)
		IncomeView in;
		in.Reset(e);
		Check(in.CoinsPerMinute() == 0, "the coins one had are no income");
		for (int k = 0; k < 40; ++k) { e.Clock += 0.5f; if (k % 4 == 0) earn(10, true); in.Update(e); }   // 100 coins in 20 s
		Check(in.CoinsPerMinute() == 100, "a hundred sold: " + std::to_string(in.CoinsPerMinute()));
		e.Stock["coin"] -= 3000;
		earn(20, false);
		in.Update(e);
		Check(in.CoinsPerMinute() == 120, "a purchase is not counted, the chutes' sales are");
		for (int k = 0; k < 130; ++k) { e.Clock += 0.5f; in.Update(e); }
		Check(in.CoinsPerMinute() == 0, "a minute with no sale: nothing a minute");
		e.CoinsEarned += 900;   // (the night's payment)
		e.Clock += 1.0f;
		in.Update(e);
		Check(in.CoinsPerMinute() == 0, "the night's payment is no pace");
		e.Me().Carried["stone"] = 3;
		e.Sell(1.0f, 1.0f, true);   // (the box itself, as one sells there)
		in.Update(e);
		Check(in.CoinsPerMinute() == static_cast<long long>(std::floor(3.0 * e.ArrivalValue("stone") + 1e-6)), "three stones sold at the box");
		e.Clock = 0.0f;
		e.SoldByYou = 70;
		in.Update(e);
		Check(in.CoinsPerMinute() == 0, "another game starts again");
	}

	// what an automaton makes and pays back
	{
		Game e;
		e.Start(content, content.Layout);
		BuildTo(e, "house2");
		IncomeView in;
		in.Reset(e);
		const IncomeView::Trade before = in.Of(e, "mason");
		Check(!before.Measured && before.Pieces > 0.0 && std::fabs(before.Coins - before.Pieces * e.ArrivalValue("stone")) < 1e-6, "reckoned from its strikes before there is one");
		Check(std::fabs(in.PaybackMinutes(e, "mason") - e.BotCost("mason") / before.Coins) < 1e-6, "its price over what it makes");
		e.Stock["coin"] = 1000000;
		Check(e.BuyBot("mason") && e.BuyBot("mason"), "two masons");
		for (int k = 0; k < 100; ++k) { e.Clock += 1.0f; if (k % 5 == 4) ++e.BotStones; in.Update(e); }
		const IncomeView::Trade now = in.Of(e, "mason");
		Check(now.Measured && std::fabs(now.Pieces - 12.0) < 0.7, "measured: a stone every five seconds: " + std::to_string(now.Pieces));
		Check(std::fabs(in.PaybackMinutes(e, "mason") - e.BotCost("mason") / (now.Coins / 2.0)) < 1e-6, "the next at the pace of one of them");
		Check(in.Of(e, "lamplighter").Coins < 0.0 && in.PaybackMinutes(e, "lamplighter") < 0.0, "the lamplighter makes nothing to count");
	}

	// the upgrades that become payable: told once a level
	{
		Game e;
		e.Start(content, content.Layout);
		OfferWatch w;
		w.Reset(e);
		Check(w.Update(e).empty(), "nothing to buy without coins");
		e.Stock["coin"] = 18;
		const std::vector<std::string> first = w.Update(e);
		Check(first.size() == 2 && e.Offer(first[0]).Affordable, "eighteen coins: the two cheapest");
		Check(w.Update(e).empty(), "told once");
		e.Stock["coin"] = 0;
		w.Update(e);
		e.Stock["coin"] = 18;
		Check(w.Update(e).empty(), "and not again when the coins come back");
		e.Stock["coin"] = 1000;
		w.Update(e);
		Check(e.Buy("dmg_arm"), "a level bought");
		const std::vector<std::string> next = w.Update(e);
		Check(next.size() == 1 && next[0] == "dmg_arm", "its next level is news");
		w.Reset(e);
		Check(w.Update(e).empty(), "a game loaded: what it can pay is no news");
	}

	// the load
	{
		Game e;
		e.Start(content, content.Layout);
		LoadView l = LoadOf(e);
		Check(l.Now == 0 && l.Most == e.Stats().Load && l.Pieces.empty() && l.Fits == 0, "empty arms");
		e.Me().CarriedLogs = 1;
		l = LoadOf(e);
		Check(l.Pieces.size() == 1 && l.Fits == e.Stats().CarryLog, "one kind: how many of it fit");
		e.Me().Carried["stone"] = 2;
		l = LoadOf(e);
		Check(l.Pieces.size() == 2 && l.Fits == 0 && l.Now == e.LoadNow(), "two kinds: by weight");
	}

	// the ground walked by, and its place in the save
	{
		Explored m;
		Check(m.Count() == 0 && m.Visit({ 10.0f, -20.0f }) && !m.Visit({ 10.0f, -20.0f }), "seen once");
		const glm::ivec2 here = Explored::CellOf({ 10.0f, -20.0f });
		Check(m.Seen(here.x, here.y) && !m.Seen(here.x + 8, here.y) && glm::length(Explored::Centre(here.x, here.y) - glm::vec2(10.0f, -20.0f)) < Explored::kCell, "what is near, not what is far");
		m.Visit({ -120.0f, 90.0f });
		m.Visit({ 1000.0f, 0.0f });
		Explored r;
		Check(r.Read(m.Text()) && r.Count() == m.Count() && r.Text() == m.Text(), "read back");
		Check(!r.Read("128:12") && !r.Read("") && !r.Read(m.Text() + "z") && r.Count() == m.Count(), "a broken one changes nothing");
		SaveFile f;
		f.Map = m.Text();
		Game back;
		back.Start(content, content.Layout);
		const LoadResult got = LoadFromText(back, SaveToText(g, f));
		Check(got.What == LoadResult::Status::Loaded && got.File.Map == f.Map, "kept with the game");
	}
	if (failures == 0) std::printf("incremental_hud: all checks passed\n");
	return failures == 0 ? 0 : 1;
}
