// The gardener (hands.json garden; Garden.cpp) that keeps the beds alone, and the carpenter's bench of the house (carpentry.json; Carpentry.cpp):
// its strokes, what they make, the box and the boat that take it, and that a saved game keeps both and an older one loads without.
#include "Game.h"
#include "HudData.h"
#include "Look.h"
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
	void BuildTo(Game& g, const std::string& last)
	{
		for (SiteInstance& s : g.Sites) { s.Built = true; if (s.Target->Id == last) return; }
	}
	void Run(Game& g, float seconds) { for (float t = 0.0f; t < seconds; t += 0.05f) g.Tick(0.05f); }
	// Waits until the mark is (or is not) at its moment, rested.
	void Wait(Game& g, bool good)
	{
		for (int k = 0; k < 400; ++k)
		{
			g.Tick(0.02f);
			if (g.Carpentry.Wait <= 0.0f && good == (std::fabs(g.CarveMark() - 0.5f) * (good ? 1.25f : 0.8f) < g.Data->Carpentry.Window)) return;
		}
	}
}

int GBTest_incremental_carpentry(int, char**)
{
	Content content;
	std::string error = content.Load(DefaultContentDir());
	Check(error.empty(), error);
	if (failures) return 1;
	const CarpentryDef& d = content.Carpentry;
	const Hands::GardenDef& garden = content.Hand.Garden;

	// ---- the bench
	Game g;
	g.Start(content, content.Layout);
	for (SiteInstance& t : g.Sites) { if (t.Target->Id == d.After) break; t.Built = true; }
	g.Stock["planed"] = 100;
	Check(d.Designs.size() == 3 && !g.CarpentryOpen() && g.Carve() == CarveResult::None, "closed until the " + d.After);
	BuildTo(g, d.After);
	glm::vec2 at;
	float yaw = 0.0f;
	Check(g.CarpentryOpen() && g.CarpenterBench(at, yaw), "then it stands by the house");
	Check(g.DesignNow() == &d.Designs.front(), "the first design at first");
	for (const FurnitureDesign& f : d.Designs)
	{
		g.Stock.clear();
		g.Me().Carried.clear();
		g.Carpentry.Choice = f.Id;
		Check(g.Carve() == CarveResult::None && g.Carpentry.Piece.empty(), f.Id + " wants its wood");
		for (const auto& [r, n] : f.Cost) g.Stock[r] = n;
		Check(g.Carve() == CarveResult::Started && g.Carpentry.Piece == f.Id, f.Id + " begun");
		for (const auto& [r, n] : f.Cost) Check(g.Available(r) == 0, f.Id + " takes its " + r);
		Check(g.Carve() == CarveResult::None, "a stroke needs its rest");
		g.CycleDesign();
		Check(g.DesignNow() == &f, "what is begun is finished first");
		Wait(g, false);
		Check(g.Carve() == CarveResult::Joint && g.Carpentry.Joined == 1, "any stroke joins a little");
		Wait(g, true);
		Check(g.Carve() == CarveResult::Good && g.Carpentry.Joined == 1 + d.Good, "at its moment, more");
		CarveResult last = CarveResult::None;
		for (int k = 0; k < 30 && !g.Carpentry.Piece.empty(); ++k) { Wait(g, true); last = g.Carve(); }
		Check(last == CarveResult::Done && g.Available(f.Id) == 1, f.Id + " made, one");
		// worth more than what is in it, sold at the box and asked for by the boat
		double wood = 0.0;
		for (const auto& [r, n] : f.Cost) if (const auto p = content.Econ.SalePrices.find(r); p != content.Econ.SalePrices.end()) wood += n * p->second;
		Check(content.Econ.SalePrices.at(f.Id) > 1.5 * wood, f.Id + " is worth its work");
		Check(g.CanSell(), f.Id + " can be sold");
		const long long was = g.CoinsEarned;
		for (int k = 0; k < 5 && g.Available(f.Id) > 0; ++k) g.Sell(1.0f, 1.0f);
		Check(g.Available(f.Id) == 0 && g.CoinsEarned > was, f.Id + " sold");
	}
	Check(g.Carpentry.Made == 3, "three pieces");
	{
		// with the arms full it stays at home
		g.Stock = { { "planed", 10 } };
		g.Me().Carried = { { "stone", 1000 } };
		g.Carpentry.Choice = "chair";
		g.Carve();
		for (int k = 0; k < 30 && !g.Carpentry.Piece.empty(); ++k) { Wait(g, true); g.Carve(); }
		Check(g.Stock["chair"] == 1 && g.Me().Carried.count("chair") == 0, "with the arms full it is kept at home");
		g.Me().Carried.clear();
	}

	// ---- the gardener
	Game v;
	v.Start(content, content.Layout);
	BuildTo(v, content.Econ.FindBotKind(garden.Gardener)->After);
	Check(!v.BotOpen(garden.Gardener), "no gardener without a bed");
	for (BedInstance& b : v.Beds) b.Owned = true;
	Check(v.BotOpen(garden.Gardener), "with one it can come");
	v.Stock["coin"] = 10000000;
	Check(v.BuyBot(garden.Gardener) && !v.BuyBot(garden.Gardener), "one is enough");
	v.Beds[0].Choice = garden.Crops[1].Id;
	const long long before = v.CoinsEarned;
	Run(v, 600.0f);
	std::printf("the gardener alone: %d crops in 600 s, %lld coins\n", v.BotHarvested, v.CoinsEarned - before);
	Check(v.BotHarvested >= 24 && v.CoinsEarned > before, "it harvests and sells alone");
	Check(v.Beds[0].Crop.empty() || v.Beds[0].Crop == garden.Crops[1].Id, "it sows what one chose");
	Check(v.Count(garden.Crops[1].Id) == garden.GardenerKeep, "and keeps some for the kitchen");
	{
		IncomeView in;
		in.Reset(v);
		for (int k = 0; k < 100; ++k) { Run(v, 1.0f); in.Update(v); }
		const IncomeView::Trade t = in.Of(v, garden.Gardener);
		Check(t.Measured && t.Coins > 0.0, "the panel knows what it brings: " + std::to_string(t.Coins) + " a minute");
	}

	// ---- saved and read back; an older save has neither
	{
		g.Stock["planed"] = 10;
		g.Carpentry.Choice = "chair";
		g.Carve();
		g.Carpentry.Joined = 4;
		SaveFile file;
		const std::string text = SaveToText(g, file);
		Game back;
		back.Start(content, content.Layout);
		Check(LoadFromText(back, text).What == LoadResult::Status::Loaded && back.Carpentry.Piece == "chair" && back.Carpentry.Joined == 4 && back.Carpentry.Made == g.Carpentry.Made, "the piece on the bench is kept");
		nlohmann::json old = nlohmann::json::parse(text);
		const bool had = old.contains("carpentry") || (old.contains("blocks") && old["blocks"].contains("carpentry"));
		old.erase("carpentry");
		if (old.contains("blocks")) old["blocks"].erase("carpentry");
		Game older;
		older.Start(content, content.Layout);
		Check(had && LoadFromText(older, old.dump()).What == LoadResult::Status::Loaded && older.Carpentry.Piece.empty() && older.CarpentryOpen(), "a save from before has an empty bench");
		for (int k = 0; k < 400 && v.Bots.front().Target < 0; ++k) Run(v, 1.0f);
		SaveFile vf;
		Game vb;
		vb.Start(content, content.Layout);
		Check(LoadFromText(vb, SaveToText(v, vf)).What == LoadResult::Status::Loaded && vb.Bots.size() == 1 && vb.BotHarvested == v.BotHarvested, "and the gardener comes back");
		if (!vb.Bots.empty()) { const int n = vb.BotHarvested; Run(vb, 300.0f); Check(vb.BotHarvested > n, "to its work"); }
	}

	// ---- in the realistic look: a model for each piece, room at the bench and a way to it and to the beds
	{
		Look look;
		Content real;
		Check(real.Load(DefaultContentDir()).empty(), "the data loads again");
		error = LoadLook(DefaultContentDir(), "real", look);
		Check(error.empty(), error);
		ApplyLookGround(look, real);
		for (const FurnitureDesign& f : d.Designs) for (const char* end : { "", "_0", "_1" }) Check(look.Soft.count(f.Model + end) > 0, f.Model + end + " is soft");
		Check(look.Seated.count(garden.Gardener) > 0, "the gardener has its seat at the station");
		Game r;
		r.Start(real, real.Layout);
		BuildTo(r, d.After);
		std::vector<glm::vec2> way;
		for (const BedInstance& b : r.Beds)
			Check(r.Nav && r.Nav->Route(r.StationAt, b.At, [&](const std::string& gate) { return r.GateOpen(gate); }, way), "a way to each bed");
	}
	std::printf(failures ? "incremental carpentry: %d failures\n" : "incremental carpentry ok\n", failures);
	return failures ? 1 : 0;
}
