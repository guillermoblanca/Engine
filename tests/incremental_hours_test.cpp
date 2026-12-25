// What there is to do at each hour (hours.json, Hours.h): the lanterns lit by hand and by the lamplighter and what they add to the night, and
// the boat's order: when it comes, what it asks for, what it pays; all of it saved. CPU only.
#include "Day.h"
#include "Game.h"
#include "Look.h"
#include "Save.h"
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
	void Build(Game& g, const std::string& last)
	{
		for (SiteInstance& s : g.Sites)
		{
			s.Built = true;
			if (s.Target->Id == last) return;
		}
	}
	void At(Game& g, float hour)
	{
		g.DayTime = g.Data->Hand.Day.Seconds(hour);
		g.Tick(0.01f);
	}
}

int GBTest_incremental_hours(int, char**)
{
	const std::string dir = DefaultContentDir();
	Content content;
	std::string error = content.Load(dir);
	Check(error.empty(), error);
	{
		Game plain;   // without the look there is nowhere to light nor to read: neither
		plain.Start(content, content.Layout);
		Build(plain, "house2");
		At(plain, 22.0f);
		Check(plain.LanternsOpen() == 0 && !plain.OrdersOpen() && !plain.BotOpen("lamplighter"), "no lanterns, no slate, no lamplighter without the look");
	}
	Look look;
	error = LoadLook(dir, "real", look);
	Check(error.empty(), error);
	ApplyLookGround(look, content);
	const HoursDef& def = content.Hours;
	Check(def.Lanterns.size() >= 10 && def.HasBoard, "the look has the lanterns and the slate");
	if (failures) return 1;
	std::vector<Placement> placements = content.Layout;
	for (const Placement& p : FeaturePlacements(content)) placements.push_back(p);

	// the lanterns
	Game g;
	g.Start(content, placements);
	const int all = static_cast<int>(def.Lanterns.size()), open = g.LanternsOpen();
	std::fprintf(stderr, "lanterns: %d, %d reached from the start\n", all, open);
	Check(open >= 6 && open <= all, "most lanterns are reached from the start");
	At(g, 12.0f);
	Check(!g.LightLantern(0) && g.LanternsLit() == 0, "none is lit by day");
	const float share = g.Stats().NightShare;
	At(g, 20.0f);
	for (int i = 0; i < all; ++i)
		if (g.Hours.Gate[static_cast<size_t>(i)] != "")
			std::fprintf(stderr, "  the one at plan %.1f %.1f waits for %s\n", def.Lanterns[static_cast<size_t>(i)].x, -def.Lanterns[static_cast<size_t>(i)].y, g.Hours.Gate[static_cast<size_t>(i)].c_str());
	for (int i = 0; i < all; ++i) Check(g.Hours.Gate[static_cast<size_t>(i)] != "-", "every lantern is reached some day");
	for (int i = 0; i < all; ++i) Check(glm::length(g.Hours.Stand[static_cast<size_t>(i)] - def.Lanterns[static_cast<size_t>(i)]) <= 6.0f, "one lights a lantern from beside it");
	for (int i = 0; i < all; ++i) Check(g.LightLantern(i) == g.LanternOpen(i), "by night each one there is a way to is lit");
	Check(!g.LightLantern(0), "once");
	Check(std::fabs(g.Stats().NightShare - share - def.LanternShare * static_cast<float>(open)) < 1e-5f, "each adds to the night's share");
	Check(def.LanternShare * static_cast<float>(all) <= 0.1f, "but little");
	At(g, 2.0f);
	Check(g.LanternsLit() == open, "they burn past midnight");
	{
		Game back;
		back.Start(content, placements);
		SaveFile file;
		const LoadResult r = LoadFromText(back, SaveToText(g, file));
		Check(back.LanternsLit() == open && back.Hours.ByHand == open, "the lanterns that burn are saved");
	}
	g.NightBase = 1000.0;
	const long long paid = g.NightValue();
	Check(g.Sleep().Night == paid && paid > static_cast<long long>(1000.0f * share), "sleeping is paid with them lit");
	Check(g.LanternsLit() == 0, "and in the morning they are out");
	At(g, 20.0f);
	g.LightLantern(0);
	At(g, 7.5f);
	Check(g.LanternsLit() == 0, "at dawn they go out alone");

	// the lamplighter
	Build(g, "house2");
	g.Stock["coin"] = 100000;
	At(g, 15.0f);
	Check(g.BuyBot("lamplighter") && !g.CanBuyBot("lamplighter"), "one lamplighter");
	const int byHand = g.Hours.ByHand;
	for (int i = 0; i < 40; ++i) g.Tick(1.0f);
	Check(g.LanternsLit() == 0 && g.Hours.ByBot == 0, "it waits for the dusk");
	At(g, 19.4f);
	float took = 0.0f;
	while (g.LanternsLit() < g.LanternsOpen() && g.LanternTime()) { g.Tick(0.5f); took += 0.5f; }
	std::fprintf(stderr, "the lamplighter: %d of %d in %.0f s\n", g.LanternsLit(), g.LanternsOpen(), took);
	Check(g.LanternsLit() == g.LanternsOpen() && took < 330.0f, "it lights them all before the night is over");
	Check(g.Hours.ByHand == byHand && g.Hours.ByBot == g.LanternsOpen(), "alone");
	{
		At(g, 8.0f);
		At(g, 19.4f);
		for (int i = 0; i < 20; ++i) g.Tick(0.5f);
		Game back;
		back.Start(content, placements);
		SaveFile file;
		LoadFromText(back, SaveToText(g, file));
		Check(back.Bots.size() == g.Bots.size() && back.Bots.back().Target == g.Bots.back().Target, "saved on its way, it goes on to the same lantern");
		for (int i = 0; i < 800; ++i) back.Tick(0.5f);
		Check(back.LanternsLit() == back.LanternsOpen(), "and lights the rest");
	}

	// the boat's order
	Game b;
	b.Start(content, placements);
	At(b, 9.0f);
	Check(!b.Hours.InPort && !b.OrdersOpen(), "no order for who has just arrived");
	Build(b, def.OrderAfter);
	std::string last;
	std::set<std::string> asked;
	for (int day = 0; day < 8; ++day)
	{
		if (day == 4) { Build(b, "house2"); b.Beds[0].Owned = true; }
		b.Hours.Since = def.OrderRest;
		At(b, 6.5f);
		Check(!b.Hours.InPort, "nobody in port before the morning");
		At(b, 7.5f);
		Check(b.Hours.InPort && b.Hours.Count > 0 && b.Hours.Given == 0, "an order every morning");
		const std::string res = b.Hours.Resource;
		Check(res != last, "of another thing than the day before");
		const HandStats st = b.Stats();
		Check(b.Hours.Count * b.Weight(res) <= static_cast<int>(3.0f * static_cast<float>(st.Load) + 0.5f), "of three loads at most");
		last = res;
		asked.insert(res);
		At(b, 20.5f);
		Check(!b.Hours.InPort && b.GiveOrder().Count == 0, "it sails at dusk, filled or not");
	}
	Check(asked.count("log") && asked.size() >= 3, "it asks for what the island makes");
	b.Hours.Since = def.OrderRest;
	At(b, 7.5f);
	const std::string res = b.Hours.Resource;
	b.Me().CarriedLogs = b.Me().CarriedPlanks = 0;
	b.Me().Carried.clear();
	b.Stock.clear();
	Check(b.OrderTakes() == 0 && b.GiveOrder().Count == 0, "nothing to give, nothing taken");
	b.Stock[res] = b.Hours.Count + 5 + std::max(0, b.MaterialNeeded(b.CurrentSiteIndex(), res));
	const int needed = b.MaterialNeeded(b.CurrentSiteIndex(), res), count = b.Hours.Count;
	const double each = b.UnitPrice(res, b.Stats()), bonus = b.OrderBonus();
	const OrderResult whole = b.GiveOrder();
	Check(whole.Count == count && b.Hours.Done() && b.Stock[res] == 5 + std::max(0, needed), "it takes what it asked for and no more");
	Check(whole.Coins == std::llround(each * count) && whole.Bonus == static_cast<long long>(bonus) && b.Count("coin") == static_cast<int>(whole.Coins + whole.Bonus), "the box's price, and the whole order's on top");
	{
		Game back;
		back.Start(content, placements);
		SaveFile file;
		LoadFromText(back, SaveToText(b, file));
		Check(back.Hours.Resource == res && back.Hours.Done() && back.Hours.InPort && back.Hours.Orders == b.Hours.Orders, "the order is saved");
	}
	b.Sleep();
	b.Tick(0.1f);
	Check(!b.Hours.InPort, "sleeping does not bring another boat at once");
	b.Hours.Since = def.OrderRest;
	b.Tick(0.1f);
	Check(b.Hours.InPort && !b.Hours.Done(), "it comes when it has rested");

	std::fprintf(stderr, failures ? "FAILED\n" : "incremental hours: ok\n");
	return failures ? 1 : 0;
}
