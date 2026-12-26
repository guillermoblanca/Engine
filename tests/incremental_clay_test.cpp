// The clay of the vega (clay.json; Clay.cpp): the old kiln rebuilt, its load and its fire, opened on time or late, what the tiles build, the potter
// that does it all alone, and that a saved game keeps it and an older one loads without.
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
		// (a hito: open, with what it asks for)
		for (HitoInstance& h : g.Hitos) if (h.Def->Id == last) { h.Paid = h.Open = true; BuildTo(g, h.Def->After); return; }
		for (SiteInstance& s : g.Sites) { s.Built = true; if (s.Target->Id == last) return; }
	}
	void Give(Game& g, const std::map<std::string, int>& cost) { for (const auto& [r, n] : cost) g.Stock[r] += n; }
	void Run(Game& g, float seconds) { for (float t = 0.0f; t < seconds; t += 0.1f) g.Tick(0.1f); }
}

int GBTest_incremental_clay(int, char**)
{
	Content content;
	std::string error = content.Load(DefaultContentDir());
	Check(error.empty(), error);
	if (failures) return 1;
	const ClayDef& d = content.Clay;
	Check(!d.There && d.Works.size() == 3, "the kiln is there only with the look, and its tiles build three things");
	{
		Game g;
		g.Start(content, content.Layout);
		BuildTo(g, "hito1");
		Give(g, d.Cost);
		Check(!g.ClayOpen() && !g.RebuildKiln() && !g.BotOpen(d.Bot), "without the look: neither the kiln nor its automaton");
	}
	{
		// the realistic look has it, with a model for each piece
		Look look;
		Content real;
		Check(real.Load(DefaultContentDir()).empty(), "the data loads again");
		error = LoadLook(DefaultContentDir(), "real", look);
		Check(error.empty(), error);
		ApplyLookGround(look, real);
		Check(real.Clay.There, "the look has the kiln");
		// with its solids in the way one still gets to the kiln, to the pit and to the beds
		std::vector<DecorPiece> pieces;
		const auto add = [&](const std::string& model, glm::vec2 at, float yaw, float scale)
		{
			DecorPiece q;
			q.Model = model;
			q.At = at;
			q.Yaw = yaw;
			q.Scale = scale;
			q.Hand = true;
			pieces.push_back(q);
			Check(look.Solids.count(model) || look.Soft.count(model), model + " is solid or soft");
		};
		add("real_kiln", real.Clay.KilnAt, real.Clay.KilnYaw, 1.0f);
		for (const ClayWork& w : real.Clay.Works) for (const ClayPiece& c : w.Pieces) add(c.Model, c.At, c.Yaw, c.Scale);
		std::vector<GB::SolidObstacle> solids;
		AddDecorSolids(look, pieces, [](const std::string&) { return true; }, solids);
		Game r;
		r.Start(real, real.Layout);
		BuildTo(r, real.Clay.After);
		Check(r.Nav && solids.size() >= 3, "there is ground to walk, and the kiln stands in the way");
		if (r.Nav)
		{
			r.Nav->SetSolids(solids);
			std::vector<glm::vec2> way, spots{ real.Clay.Front };
			for (const NodeInstance& n : r.Nodes) if (n.Element == real.Clay.Node) spots.push_back(n.At);
			for (const BedInstance& b : r.Beds) spots.push_back(b.At);
			Check(spots.size() >= 3, "the kiln, the pit and the beds");
			for (const glm::vec2& at : spots)
				Check(r.Nav->Route(r.StationAt, at, [&](const std::string& gate) { return r.GateOpen(gate); }, way), "one gets to " + std::to_string(at.x) + ", " + std::to_string(at.y));
			Check(!r.Nav->InSolid(real.Clay.Front), "there is room to stand at the kiln");
		}
	}
	content.Clay.There = true;

	Game g;
	g.Start(content, content.Layout);
	BuildTo(g, content.FindHito(d.After)->After);   // (all but the hito itself; without F4, whose carpenter's bench keeps tiles too)
	Give(g, d.Cost);
	Check(!g.ClayOpen() && g.KilnNow() == KilnUse::None && !g.RebuildKiln(), "closed until the " + d.After);
	BuildTo(g, d.After);
	Check(g.ClayOpen() && g.KilnNow() == KilnUse::Rebuild && !g.BotOpen(d.Bot), "then a ruin to rebuild, before any potter");
	g.Stock["coin"] -= 1;
	Check(!g.RebuildKiln(), "at its full price");
	g.Stock["coin"] += 1;
	Check(g.RebuildKiln() && !g.RebuildKiln() && g.Count("coin") == 0 && g.BotOpen(d.Bot), "rebuilt once, and paid; now the potter can come");

	// ---- by hand
	g.Stock.clear();
	g.Stock[d.Input] = 8;
	Check(g.KilnNow() == KilnUse::Load && g.LoadKiln() == 8 && g.Clay.Loaded == 8 && g.Count(d.Input) == 0, "it takes the clay one has");
	Check(!g.LightKiln() && g.KilnFuel(8) == 2, "it wants a log for every six");
	g.Stock[d.Fuel] = 5;
	Check(g.KilnNow() == KilnUse::Light && g.LightKiln() && g.Count(d.Fuel) == 3 && g.Clay.Burning == 8, "lit, and the logs burnt");
	g.Stock[d.Input] = 40;
	Check(g.LoadKiln() == d.Most && !g.LightKiln(), "the next load waits outside the fire");
	Run(g, d.Seconds - 1.0f);
	Check(g.Clay.Ready == 0, "not before its time");
	Run(g, 1.3f);
	Check(g.Clay.Ready == 8 && g.Clay.Cooling > 0.0f && g.KilnNow() == KilnUse::Take, "done: this is the moment");
	Check(g.OpenKiln() == 2 && g.OpenKiln() == 0 && g.Clay.Ready == 10, "opened on time a quarter more comes out whole, once");
	const int room = g.Room(d.Output);
	Check(g.TakeTiles() == std::min(10, room) && g.Me().Carried[d.Output] == std::min(10, room), "as many as the arms take");
	g.Me().Carried.clear();
	while (g.Clay.Ready > 0) { Check(g.TakeTiles() > 0, "the rest wait"); g.Me().Carried.clear(); }
	g.Stock[d.Fuel] = 5;
	Check(g.LightKiln(), "the second load");
	Run(g, d.Seconds + d.DrawSeconds + 2.0f);
	Check(g.Clay.Ready == d.Most && g.OpenKiln() == 0, "opened late nothing is lost and nothing is won");

	// ---- what the tiles build, one after another
	const NodeInstance* pit = nullptr;
	for (const NodeInstance& n : g.Nodes) if (n.Element == d.Node) pit = &n;
	Check(pit != nullptr, "there is a pit");
	const Hands::Crop& crop = content.Hand.Garden.Crops.front();
	for (const ClayWork& w : d.Works)
	{
		Check(g.NextClayWork() && g.NextClayWork()->Id == w.Id && g.TilesKept() == w.Cost.at(d.Output), "next, " + w.Id);
		g.Stock.clear();
		Check(!g.BuildClayWork(), w.Id + " has a price");
		Give(g, w.Cost);
		const float dig = pit ? static_cast<float>(g.YieldOf(*pit, 2)) : 0.0f, grow = g.GrowSeconds(crop), most = static_cast<float>(g.KilnMost());
		Check(g.BuildClayWork() && g.Clay.Works.count(w.Id) && g.Count("coin") == 0, w.Id + " built and paid");
		const float k = w.Gift == "dig" && pit ? g.YieldOf(*pit, 2) / dig : w.Gift == "grow" ? grow / g.GrowSeconds(crop) : g.KilnMost() / most;
		Check(std::fabs(k - w.Power) < 0.01f, w.Id + " gives what it says");
	}
	Check(!g.NextClayWork() && g.TilesKept() == 0 && !g.BuildClayWork(), "and no more");

	// ---- saved and read back; an older save has none
	{
		g.Clay.Burning = 7;
		g.Clay.Left = 12.0f;
		g.Clay.Loaded = 5;
		SaveFile file;
		const std::string text = SaveToText(g, file);
		Game back;
		back.Start(content, content.Layout);
		Check(LoadFromText(back, text).What == LoadResult::Status::Loaded && back.Clay.Built && back.Clay.Works == g.Clay.Works && back.Clay.Burning == 7 && back.Clay.Loaded == 5
			&& back.Clay.Ready == g.Clay.Ready && std::fabs(back.Clay.Left - 12.0f) < 0.2f, "the save keeps it");
		nlohmann::json j = nlohmann::json::parse(text);
		bool had = false;
		if (j.contains("clay")) { had = true; j.erase("clay"); }
		for (auto& [key, v] : j.items()) if (v.is_object() && v.contains("clay") && v["clay"].is_object()) { had = true; v.erase("clay"); }
		Check(had, "the save has its block");
		Game older;
		older.Start(content, content.Layout);
		Check(LoadFromText(older, j.dump()).What == LoadResult::Status::Loaded && !older.Clay.Built && older.Clay.Works.empty(), "a save from before the clay loads, with the kiln in ruins");
	}

	// ---- the potter, alone: it digs, loads, fires, keeps what the next work asks for and sells the rest
	{
		Game p;
		p.Start(content, content.Layout);
		BuildTo(p, d.After);
		Give(p, d.Cost);
		Check(p.RebuildKiln(), "rebuilt for the potter");
		p.Stock.clear();
		p.Stock["coin"] = 100000000;
		Check(p.BuyBot(d.Bot) && !p.BuyBot(d.Bot) && p.BotCount(d.Bot) == 1, "one potter, no more");
		const int logs = p.Count(d.Fuel), coins = p.Count("coin");
		IncomeView income;
		income.Reset(p);
		for (int i = 0; i < 12000 && p.Count("coin") <= coins; ++i) { p.Tick(0.1f); income.Update(p); }
		std::printf("the potter alone: %.0f s to its first sale, %d firings, %d tiles, %d kept, %.0f tiles a minute\n", static_cast<double>(p.Clock), p.Clay.Fired, p.Clay.BotTiles, p.Count(d.Output),
			income.Of(p, d.Bot).Pieces);
		Check(p.Clay.Fired >= 2 && p.Clay.BotTiles == p.Clay.Tiles && p.Count(d.Fuel) == logs, "the potter fires it, and burns no log of anyone's");
		Check(p.Count(d.Output) >= d.Works.front().Cost.at(d.Output) && p.Count("coin") > coins, "it keeps the tiles of the next work and sells the rest");
		Check(income.Of(p, d.Bot).Pieces > 0.0, "and its pace is measured");
		// the batch the player lit is the player's to open while it is the moment
		p.Clay.Burning = 6;
		p.Clay.Ready = 0;
		p.Clay.Left = 0.1f;
		p.Clay.ByBot = false;
		const int taken = p.Clay.BotTiles;
		Run(p, d.DrawSeconds - 2.0f);
		Check(p.Clay.Ready == 6 && p.Clay.BotTiles == taken, "it leaves the player's batch alone while it can be opened on time");
	}
	if (!failures) std::printf("incremental clay ok\n");
	return failures ? 1 : 0;
}
