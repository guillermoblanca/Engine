// The small sale boxes (economy.json stalls with a cost; mine.json box): what opens each, set up once at its cost, what they pay beside the cove's box
// and the tip of the mine, that they stand clear with room before them, and that a saved game keeps them and an older one loads without.
#include "Colliders.h"
#include "Game.h"
#include "IncrementalData.h"
#include "IslandShape.h"
#include "Look.h"
#include "MineShape.h"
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
	float Away(const GB::SolidObstacle& s, glm::vec2 at)
	{
		const glm::vec2 q = at - s.Center;
		if (s.Round) return glm::length(q) - s.HalfSize.x;
		const float c = std::cos(s.Yaw), n = std::sin(s.Yaw);
		const glm::vec2 l{ std::fabs(c * q.x - n * q.y), std::fabs(n * q.x + c * q.y) };
		return glm::length(glm::max(l - s.HalfSize, glm::vec2(0.0f)));
	}
	// Coins of one sale of `n` of a thing at a stall (nullptr: the cove's box).
	int Sale(Game g, const std::string& what, int n, const Economy::Stall* at)
	{
		g.Me().Carried = { { what, n } };
		const int before = g.Count("coin"), said = g.SaleCoins(true, at);
		g.Sell(1.0f, 1.0f, true, at);
		Check(g.Count("coin") - before == said && !g.Carrying(), "the sale pays what it says and takes the load (" + what + ")");
		return said;
	}
}

int GBTest_incremental_boxes(int, char**)
{
	const std::string dir = DefaultContentDir();
	Content content;
	std::string error = content.Load(dir);
	Check(error.empty(), error);
	if (failures) return 1;
	Look look;
	error = LoadLook(dir, "real", look);
	Check(error.empty(), error);
	ApplyLookGround(look, content);
	const IslandGround island = BuildIslandGround(content.Island);
	const auto height = [&](float x, float z) { return island.TerrainPtr->GetHeight(x, z); };
	std::vector<Placement> placements = content.Layout;
	const std::vector<Placement> features = FeaturePlacements(content, height);
	placements.insert(placements.end(), features.begin(), features.end());

	const Economy::Stall *forest = content.Econ.FindStall("forest_box"), *mine = content.Econ.FindStall("mine_box"), *mill = content.Econ.FindStall("sawmill_stall");
	Check(forest && mine && mill, "the three stalls");
	if (failures) return 1;
	const auto cost = [](const Economy::Stall* s, const char* what) { return s->Cost.at(what); };

	// ---- the forest's: from its pass on, once, at its cost
	Game g;
	g.Start(content, placements);
	g.Stock["coin"] = 1000000;
	g.Stock["plank"] = 500;
	Check(!g.StallOpen(forest->Element) && !g.StallOffered(forest->Element) && !g.BuyStall(forest->Element), "not before the pass");
	BuildTo(g, "house3");
	for (HitoInstance& o : g.Hitos) if (o.Def->Id == forest->After) { o.Paid = o.Open = true; g.HitosOpened = 1; }
	Check(!g.StallOpen(forest->Element) && g.StallOffered(forest->Element), "with the pass open it can be set up");
	g.Stock["plank"] = cost(forest, "plank") - 1;
	Check(!g.BuyStall(forest->Element) && g.Count("coin") == 1000000, "not a plank short, and nothing is taken");
	g.Stock["plank"] = 500;
	Check(g.BuyStall(forest->Element) && g.Count("coin") == 1000000 - cost(forest, "coin") && g.Count("plank") == 500 - cost(forest, "plank"), "set up at its cost");
	Check(g.StallOpen(forest->Element) && !g.StallOffered(forest->Element) && !g.BuyStall(forest->Element), "once");
	Check(!g.StallOffered(mill->Element) && !g.BuyStall(mill->Element), "the sawmill's stall is not bought: it comes with its chute");

	// ---- what it pays: a whole log more than the cove's box and less than its planks; the rest, less than the cove
	{
		const int here = Sale(g, "log", 6, forest), cove = Sale(g, "log", 6, nullptr), planks = Sale(g, "plank", 6 * content.Hand.SawPlanks, nullptr);
		std::printf("six logs: %d in the forest, %d in the cove, %d as planks\n", here, cove, planks);
		Check(here > cove && here < planks, "a log: more than whole in the cove, less than sawn");
		Check(Sale(g, "plank", 10, forest) == static_cast<int>(std::lround(0.8 * Sale(g, "plank", 10, nullptr))), "a plank: its share of the cove's price");
		Check(Sale(g, "plank", 10, mill) == Sale(g, "plank", 10, nullptr), "the sawmill's stall still pays all");
	}

	// ---- the mine's: its chamber has to be restored first
	BuildTo(g, "house4");
	g.Stock["coin"] = 1000000;
	Check(!g.StallOffered(mine->Element), "not while the chamber lies in ruins");
	g.Mine.Works["shoring"] = 1;
	g.Mine.Restored.insert(content.Mine.Sections[static_cast<size_t>(content.Mine.Box.Section)].Id);
	Check(!g.MineOpenNow().Box && g.StallOffered(mine->Element) && g.BuyStall(mine->Element) && g.MineOpenNow().Box, "then it is set up, and it stands");
	for (const auto& [res, ore] : content.Mine.Ores)
	{
		if (!content.Econ.SalePrices.count(res)) continue;
		const int here = Sale(g, res, 5, mine);
		const double tip = 5.0 * g.ArrivalValue(res);
		Check(here > 0 && here < tip, "ore in the chamber pays less than taken to the tip (" + res + ")");
	}

	// ---- where they stand
	{
		ColliderSet colliders;
		error = LoadColliders(dir + "/colliders.json", colliders);
		Check(error.empty(), error);
		ApplyLookSolids(look, colliders);
		const FlumeRun run = BuildFlumeRun(content, height);
		std::vector<GB::SolidObstacle> with, without;
		Game bare = g;
		bare.Boxes.clear();
		WorldSolidsInput in;
		in.Data = &content; in.Loop = &g; in.Colliders = &colliders; in.Placements = &placements; in.Flume = &run;
		in.Ground = height;
		CollectWorldSolids(in, with);
		in.Loop = &bare;
		CollectWorldSolids(in, without);
		Check(with.size() == without.size() + 1, "the forest's box is solid once set up");
		AddDecorSolids(look, PlaceDecor(look, *island.TerrainPtr, content.Island, [](float, float) { return false; }), [](const std::string&) { return true; }, without);
		bool found = false;
		for (const Placement& p : content.Layout)
		{
			if (p.Element != forest->Element) continue;
			found = true;
			const glm::vec2 at(p.X, p.Z), front(std::sin(glm::radians(p.Yaw)), std::cos(glm::radians(p.Yaw)));
			for (const glm::vec2 q : { at, at + front * 0.9f, at + front * 1.6f })
				for (const GB::SolidObstacle& s : without)
					Check(s.Top < height(q.x, q.y) + 0.1f || Away(s, q) > 0.4f, "the forest's box and who stands before it are clear");
		}
		Check(found, "the forest's box has its place");

		MineShape shape;
		shape.Build(content.Mine);
		const MineDef::SaleBox& b = content.Mine.Box;
		const MineOpenings now = g.MineOpenNow(), then = bare.MineOpenNow();
		std::vector<GB::SolidObstacle> in1, in0;
		shape.Solids(in1, now);
		shape.Solids(in0, then);
		Check(in1.size() == in0.size() + 1, "the mine's box is solid once set up");
		const float turn = glm::radians(b.Yaw);
		for (const float d : { 0.0f, 0.9f, 1.6f })
		{
			const glm::vec2 plan = b.At + d * glm::vec2(std::sin(turn), -std::cos(turn));
			const glm::vec3 w = shape.World(plan);
			Check(shape.Rock({ plan.x, 0.8f, plan.y }) < -0.4f, "the mine's box stands in the open");
			Check(std::fabs(shape.Floor(plan) - shape.Floor(b.At)) < 0.12f, "and on even ground");
			for (const GB::SolidObstacle& s : in0) Check(s.Bottom > 1.7f || Away(s, { w.x, w.z }) > 0.4f, "clear of all else");
			for (float s = 0.0f; s < shape.Track().Length(); s += 0.25f) Check(glm::length(shape.Track().At(s) - plan) > (d > 0.0f ? 0.9f : 1.4f), "and off the line");
		}
	}

	// ---- kept
	const std::string text = SaveToText(g, SaveFile{});
	Game back;
	back.Start(content, placements);
	Check(LoadFromText(back, text).What == LoadResult::Status::Loaded && back.Boxes == g.Boxes && back.StallOpen(forest->Element), "the boxes are kept");
	nlohmann::json old = nlohmann::json::parse(text);
	Check(text.find("\"boxes\"") != std::string::npos, "in a block of their own");
	old.erase("boxes");
	for (auto& [key, v] : old.items()) if (v.is_object()) v.erase("boxes");
	Game before;
	before.Start(content, placements);
	Check(LoadFromText(before, old.dump()).What == LoadResult::Status::Loaded && before.Boxes.empty() && before.StallOffered(forest->Element), "an older game loads without them");
	if (!failures) std::puts("incremental_boxes ok");
	return failures ? 1 : 0;
}
