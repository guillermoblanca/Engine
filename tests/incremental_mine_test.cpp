// La isla que se hace sola (branch `incremental`): the mine under the monte (mine.json, Mine.cpp, MineShape.h), without a window:
//   - the bore: the line of wagons, the frames, the lamps and every vein's place are in the open; a vein can be aimed at from where one stands;
//   - the player's feet: in from the mouth to the closed gallery and no further; with the shoring, to the chamber and to the line's end, up the
//     stairs and round the whole walkway, never off its rail nor through the rock; the frames' posts and the props are solid;
//   - the rules: nothing before its goal; the veins struck with the pick, the load, the wagons loaded, ridden (the throttle, the ends of the
//     line) and tipped for coins; the works with their prices; the miners filling the stops until they are full, the battery; the train alone
//     from the stop to the tip, waiting for who is on the line; saved, loaded and the same;
//   - what it pays: measures by hand and alone against the water saw's.
//   - the rock's mesh: closed over the floor, its triangles facing the open.
//
//     GBRenderTests incremental_mine [content dir]
#include "Colliders.h"
#include "Game.h"
#include "IncrementalData.h"
#include "MineShape.h"
#include "Save.h"
#include "GB/Game/CharacterController.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace GB::Incremental;

namespace
{
	int g_Failures = 0;
	void Expect(bool ok, const std::string& what)
	{
		if (!ok) { ++g_Failures; std::printf("FAIL: %s\n", what.c_str()); }
	}

	struct Walker
	{
		const MineShape& Shape;
		MineOpenings Open;
		GB::CharacterWorld World;
		GB::CharacterController Body;
		Walker(const MineShape& shape, const Hands& hands, MineOpenings open, glm::vec2 at) : Shape(shape), Open(open)
		{
			PlayerBody(Body.Config, hands.Controller, true);
			Body.Config.MaxSlope = 1.2f;
			Body.Config.RunSpeed = 6.2f;
			World.GroundHeight = [this](float x, float z) { return Shape.Ground({ x, z }, Body.GetStableGround(), Open); };
			Shape.Solids(World.Solids);
			const glm::vec3 w = Shape.World(at);
			Body.SetPosition(World, w.x, w.z, 0.0f);
		}
		glm::vec2 Plan() const { return Shape.Plan({ Body.GetPosition().x, Body.GetPosition().z }); }
		// straight toward `to` (plan) for at most `seconds`: whether it got within half a metre
		bool Go(glm::vec2 to, float seconds, bool run = true)
		{
			for (int k = 0; k < static_cast<int>(seconds * 60.0f); ++k)
			{
				const glm::vec2 d = to - Plan();
				if (glm::length(d) < 0.5f) return true;
				GB::CharacterInput in;
				in.Move = glm::normalize(d);   // (yaw 0 looks to -z: inwards; x to the right)
				in.Run = run;
				Body.Step(in, World, 1.0f / 60.0f);
			}
			return glm::length(to - Plan()) < 0.5f;
		}
	};

	void BuildAll(Game& g)
	{
		for (SiteInstance& s : g.Sites) if (s.Target->Id != "house5") { s.Built = true; s.Delivered = s.Target->Amount; }
		g.Owned.insert("pick");
		g.ToolId = "pick";
	}
}

int GBTest_incremental_mine(int argc, char** argv)
{
	const std::string dir = argc > 1 ? argv[1] : DefaultContentDir();
	Content content;
	if (const std::string e = content.Load(dir); !e.empty()) { std::printf("FAIL: %s\n", e.c_str()); return 1; }
	const MineDef& d = content.Mine;
	Expect(!d.Empty(), "mine.json is there");
	auto t0 = std::chrono::steady_clock::now();
	const auto ms = [&] { const auto t1 = std::chrono::steady_clock::now(); const double v = std::chrono::duration<double, std::milli>(t1 - t0).count(); t0 = t1; return v; };
	MineShape shape;
	shape.Build(d);
	std::printf("shape: %.0f ms; line %.1f m, closed at %.1f, walkway %.1f m, %zu frames\n", ms(), shape.Track().Length(), shape.BarrierS(), shape.DeckLine().Length(), shape.Frames().size());

	// ---- the places
	const auto open = [&](glm::vec2 p, float h, float room) { return shape.Rock({ p.x, h, p.y }) < -room; };
	for (float s = 0.0f; s < shape.Track().Length(); s += 0.5f)
	{
		const glm::vec2 a = shape.Track().At(s), r(shape.Track().Dir(s).y, -shape.Track().Dir(s).x);
		for (const float k : { -0.75f, 0.0f, 0.75f }) for (const float h : { 0.4f, 1.3f, 2.3f })
			Expect(open(a + r * k, h, 0.0f), "the line at s " + std::to_string(s) + " side " + std::to_string(k) + " height " + std::to_string(h) + " is in the open");
	}
	for (const glm::vec3& l : shape.Lamps()) Expect(open({ l.x, l.y }, l.z, 0.0f), "the lamp at " + std::to_string(l.x) + ", " + std::to_string(l.y) + " hangs in the open");
	for (size_t i = 0; i < d.Veins.size(); ++i)
	{
		const MineShape::VeinSpot& v = shape.Veins()[i];
		const glm::vec2 wall = shape.Plan({ v.At.x, v.At.z });
		Expect(open(v.Stand, v.StandHeight + 1.2f, 0.0f), d.Veins[i].Id + ": its miner stands in the open");
		Expect(glm::length(wall - d.Veins[i].At) < 4.0f, d.Veins[i].Id + ": its wall is near (" + std::to_string(glm::length(wall - d.Veins[i].At)) + " m)");
	}
	{
		std::vector<GB::SolidObstacle> solids;
		shape.Solids(solids);
		for (float s = 0.0f; s < shape.Track().Length(); s += 0.25f)
		{
			const glm::vec3 w = shape.World(shape.Track().At(s));
			for (const GB::SolidObstacle& o : solids)
				Expect(glm::length(glm::vec2(w.x, w.z) - o.Center) > 0.62f + std::max(o.HalfSize.x, o.Round ? 0.0f : o.HalfSize.y), "nothing solid on the line at s " + std::to_string(s));
		}
	}

	// ---- the feet
	{
		Walker w(shape, content.Hand, { false }, d.Inside);
		Expect(w.Go({ 0.9f, 8.0f }, 6.0f), "in from the mouth");
		Expect(w.Go({ 9.6f, 18.2f }, 8.0f) || w.Go({ 6.0f, 15.6f }, 4.0f), "into the side gallery");
		w.Go({ 0.6f, 9.5f }, 6.0f);
		for (float s = 10.0f; s < 60.0f; s += 2.0f) w.Go(shape.Track().At(s) + glm::vec2(0.9f, 0.0f), 1.5f);
		Expect(w.Plan().y < d.BarrierAt.y + 0.5f, "the gallery is closed before the shoring (got to " + std::to_string(w.Plan().y) + ")");
	}
	{
		Walker w(shape, content.Hand, { true }, d.Inside);
		bool all = true;
		for (float s = 2.0f; s < shape.Track().Length() - 1.0f; s += 2.0f) all = w.Go(shape.Track().At(s), 3.0f) && all;
		Expect(all, "along the whole line on foot, to its end");
		const MineDef::Stair& st = d.Stairs.front();
		const glm::vec2 f = glm::normalize(st.To - st.From);
		for (float s = shape.Track().Length() - 2.0f; s > 50.0f; s -= 2.0f) w.Go(shape.Track().At(s), 3.0f);
		w.Go(st.From - f * 1.5f, 4.0f);
		Expect(w.Go(st.From + f * 0.5f, 4.0f) && w.Go(st.To, 6.0f), "up the stairs (at " + std::to_string(w.Plan().x) + ", " + std::to_string(w.Plan().y) + ", " + std::to_string(w.Body.GetPosition().y) + ")");
		Expect(std::abs(w.Body.GetPosition().y - d.DeckHeight) < 0.3f, "on the walkway (" + std::to_string(w.Body.GetPosition().y) + ")");
		const MineLine& deck = shape.DeckLine();
		const float from = deck.Nearest(w.Plan());
		bool round = true;
		for (float s = from; s > 1.0f; s -= 1.0f) round = w.Go(deck.At(s), 2.0f) && round;
		for (float s = 1.0f; s < deck.Length() - 0.5f; s += 1.0f) round = w.Go(deck.At(s), 2.0f) && round;
		Expect(round && std::abs(w.Body.GetPosition().y - d.DeckHeight) < 0.1f, "round the whole walkway");
		// against the rail, on foot and jumping: never over it
		for (float s = 1.0f; s < deck.Length() - 1.0f; s += 3.0f)
		{
			w.Go(deck.At(s), 8.0f);
			for (int k = 0; k < 90; ++k)
			{
				const glm::vec2 to = glm::normalize(d.ChamberAt - w.Plan());
				bool stair = false;
				for (const MineDef::Stair& q : d.Stairs) stair = stair || glm::length(w.Plan() - q.To) < 2.2f;
				if (stair) break;
				GB::CharacterInput in;
				in.Move = to;
				in.Run = true;
				in.Jump = k % 30 < 15;
				w.Body.Step(in, w.World, 1.0f / 60.0f);
			}
			Expect(w.Body.GetPosition().y > d.DeckHeight - 0.2f, "the rail holds at s " + std::to_string(s));
		}
		// never into the rock: pushed outwards all round the chamber's floor
		for (int k = 0; k < 24 && g_Failures < 30; ++k)
		{
			Walker c(shape, content.Hand, { true }, { -3.0f, 50.0f });
			const float a = 6.2831853f * static_cast<float>(k) / 24.0f;
			for (int n = 0; n < 200; ++n) { GB::CharacterInput in; in.Move = { std::sin(a), std::cos(a) }; in.Run = true; in.Jump = n % 40 < 20; c.Body.Step(in, c.World, 1.0f / 60.0f); }
			const glm::vec2 p = c.Plan();
			Expect(shape.Rock({ p.x, 1.1f, p.y }) < 0.02f, "not into the rock (" + std::to_string(p.x) + ", " + std::to_string(p.y) + ")");
		}
	}

	// ---- the rules
	const std::vector<Placement> placed = content.Layout;
	{
		Game g;
		g.Start(content, placed);
		Expect(!g.MineOpen() && !g.VeinOpen(0) && !g.BuyMineWork("miner"), "closed before its goal");
		BuildAll(g);
		Expect(g.MineOpen() && g.VeinOpen(0) && !g.VeinOpen(3), "open with it; the chamber's veins wait for the shoring");
		int strikes = 0;
		while (!g.VeinFull(0) && strikes < 500) { Expect(g.StrikeVein(0, 1.0f).Struck, "a strike"); ++strikes; }
		Expect(g.OreCarried() > 0 && !g.StrikeVein(0, 1.0f).Struck, "the arms fill with copper (" + std::to_string(g.OreCarried()) + " in " + std::to_string(strikes) + " strikes) and take no more");
		const int had = g.OreCarried();
		Expect(g.LoadTrain() == had && g.TrainLoad() == had && g.OreCarried() == 0, "into the wagon");
		g.Board(true);
		g.Mine.Train.Throttle = 1.0f;
		for (int k = 0; k < 900; ++k) g.Tick(1.0f / 60.0f);
		Expect(std::abs(g.Mine.Train.S - g.TrainMost()) < 0.01f && g.TrainMost() < shape.BarrierS(), "in to the closed gallery and no further");
		const int before = g.Count("coin");
		g.Mine.Train.Throttle = -1.0f;
		for (int k = 0; k < 1200; ++k) g.Tick(1.0f / 60.0f);
		Expect(g.TrainLoad() == 0 && g.Count("coin") > before && g.Mine.Tips == 1 && g.SoldByYou > 0, "out to the tip: sold (" + std::to_string(g.Count("coin") - before) + " coins)");
		g.Board(false);
		g.Stock["coin"] = 2000000000;
		Expect(!g.BuyMineWork("haul"), "the train alone waits for a miner");
		Expect(g.BuyMineWork("shoring") && !g.CanBuyMineWork("shoring") && g.VeinOpen(3), "the shoring opens the chamber, once");
		g.Board(true);
		g.Mine.Train.Throttle = 1.0f;
		for (int k = 0; k < 1200; ++k) g.Tick(1.0f / 60.0f);
		Expect(g.Mine.Train.S > 60.0f, "ridden to the end of the line");
		g.Board(false);
	}
	const auto income = [&](int miners, int drills, int wagons, bool haul, double& waiting)
	{
		Game g;
		g.Start(content, placed);
		BuildAll(g);
		g.Mine.Works = { { "shoring", 1 }, { "miner", miners }, { "drill", drills }, { "wagon", wagons }, { "haul", haul ? 1 : 0 } };
		g.HireMiners();
		Expect(static_cast<int>(g.Mine.Miners.size()) == miners, "the miners are hired");
		for (int k = 0; k < 60 * 20; ++k) g.Tick(0.05f);
		const long long c0 = g.Mine.Coins;
		for (int k = 0; k < 600 * 20; ++k) g.Tick(0.05f);
		waiting = g.PileCount(0) + g.PileCount(1);
		if (haul) Expect(g.SoldByYou == 0 && g.BotEarned > 0, "what the train sells alone is the automatons'");
		return static_cast<double>(g.Mine.Coins - c0) / 600.0;
	};
	double w1 = 0.0, w2 = 0.0, w3 = 0.0;
	const double none = income(3, 0, 0, false, w1), first = income(3, 0, 0, true, w2), full = income(8, 5, 3, true, w3);
	std::printf("alone: 3 miners without the train %.0f coins/s (%.0f waiting); with it %.0f (%.0f); 8 miners, drill 5, 4 wagons %.0f (%.0f)\n", none, w1, first, w2, full, w3);
	Expect(none == 0.0 && w1 >= 200.0 && first > 0.0 && full > 5.0 * first, "the train alone sells what the miners pick");
	{
		// the water saw's wheel at its most, for the measure
		Game g;
		g.Start(content, placed);
		BuildAll(g);
		g.AutoLevel["water_saw"] = 5;
		std::printf("the water saw at its most: %.0f coins/s in planks\n", g.AutoPerMinute("water_saw") / 60.0 * 4.0 * g.ArrivalValue("plank"));
	}
	{
		// somebody on the line: alone, the train waits
		Game g;
		g.Start(content, placed);
		BuildAll(g);
		g.Mine.Works = { { "miner", 2 }, { "haul", 1 } };
		g.HireMiners();
		for (int k = 0; k < 40 * 20; ++k) g.Tick(0.05f);
		g.Mine.InWay = true;
		for (int k = 0; k < 40; ++k) g.Tick(0.05f);
		const float s = g.Mine.Train.S;
		for (int k = 0; k < 200; ++k) g.Tick(0.05f);
		Expect(g.Mine.Train.S == s, "the train waits for who is on the line");
		g.Mine.InWay = false;
		// saved and loaded
		g.Mine.Train.Load["ore"] = 7;
		SaveFile f;
		const std::string text = SaveToText(g, f);
		Game h;
		h.Start(content, placed);
		const LoadResult r = LoadFromText(h, text);
		Expect(r.Warnings.empty(), "read without a warning" + (r.Warnings.empty() ? "" : ": " + r.Warnings.front()));
		Expect(h.Mine.Works == g.Mine.Works && h.Mine.Piles == g.Mine.Piles && h.Mine.Train.Load == g.Mine.Train.Load && std::abs(h.Mine.Train.S - g.Mine.Train.S) < 1e-3f &&
			h.Mine.Coins == g.Mine.Coins && h.Mine.Miners.size() == g.Mine.Miners.size(), "the mine saved and loaded is the same");
	}

	// ---- the meshes
	ms();
	const std::vector<MineShape::Part> parts = shape.Meshes(0.4f);
	size_t triangles = 0;
	for (const MineShape::Part& p : parts) { triangles += p.Mesh.Triangles(); if (argc > 2) std::printf("  %s%s: %zu triangles\n", p.Material.c_str(), p.Vein >= 0 ? (" (" + d.Veins[static_cast<size_t>(p.Vein)].Id + ")").c_str() : "", p.Mesh.Triangles()); }
	std::printf("meshes: %.0f ms, %zu parts, %zu triangles\n", ms(), parts.size(), triangles);
	for (const MineShape::Part& p : parts)
	{
		if (p.Material != "mine_floor") continue;
		size_t up = 0;
		for (const GB::Vertex& v : p.Mesh.Vertices) up += v.Normal.y > 0.0f;
		Expect(up > p.Mesh.Vertices.size() * 95 / 100, "the floor looks up");
		size_t wound = 0;
		for (size_t i = 0; i + 2 < p.Mesh.Indices.size(); i += 3)
		{
			const glm::vec3 a = p.Mesh.Vertices[p.Mesh.Indices[i]].Position, b = p.Mesh.Vertices[p.Mesh.Indices[i + 1]].Position, c = p.Mesh.Vertices[p.Mesh.Indices[i + 2]].Position;
			wound += glm::cross(b - a, c - a).y > 0.0f;
		}
		Expect(wound > p.Mesh.Triangles() * 95 / 100, "the floor's triangles face up");
	}
	for (size_t i = 0; i < d.Veins.size(); ++i)
		Expect(std::any_of(parts.begin(), parts.end(), [&](const MineShape::Part& p) { return p.Vein == static_cast<int>(i) && p.Mesh.Triangles() > 500; }), d.Veins[i].Id + " shows in its wall");

	std::printf(g_Failures ? "%d failures\n" : "OK (%d failures)\n", g_Failures);
	return g_Failures ? 1 : 0;
}
