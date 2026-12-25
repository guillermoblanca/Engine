// The sickle, the hand lantern and the rod (hands.json tools; fishing.json; Fishing.cpp): each made once at the workbench with the esparto it asks,
// the tufts cut and grown back, the beds reaped together, what bites where and when, the line that lands a fish or snaps, and that a saved game
// keeps it all and an older one loads without. `spots` prints free places for a tuft.
#include "Colliders.h"
#include "Elements.h"
#include "Game.h"
#include "IncrementalData.h"
#include "IslandShape.h"
#include "Look.h"
#include "Save.h"
#include <nlohmann/json.hpp>
#include <algorithm>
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
	void BuildTo(Game& g, const std::string& last)
	{
		for (SiteInstance& s : g.Sites) { s.Built = true; if (s.Target->Id == last) return; }
	}
	int SiteOf(const Game& g, const std::string& element)
	{
		for (size_t i = 0; i < g.Sites.size(); ++i) if (g.Sites[i].Def->Id == element) return static_cast<int>(i);
		return -1;
	}
	void At(Game& g, float hour) { g.DayTime = g.Data->Hand.Day.Seconds(hour); }
	// Metres from a point to a solid's edge.
	float Away(const GB::SolidObstacle& s, glm::vec2 at)
	{
		const glm::vec2 q = at - s.Center;
		if (s.Round) return glm::length(q) - s.HalfSize.x;
		const float c = std::cos(s.Yaw), n = std::sin(s.Yaw);
		const glm::vec2 l{ std::fabs(c * q.x - n * q.y), std::fabs(n * q.x + c * q.y) };
		return glm::length(glm::max(l - s.HalfSize, glm::vec2(0.0f)));
	}
	// A whole cast: the float waits, `hook` when it bites, and the reel held while the line bears it (or always: `greedy`).
	FishingEvent Fish(Game& g, int water, bool hook = true, bool greedy = false)
	{
		if (!g.Cast(water, g.Data->Fishing.Waters[static_cast<size_t>(water)].At)) return FishingEvent::None;
		bool reel = false;
		for (float t = 0.0f; t < 120.0f; t += 1.0f / 30.0f)
		{
			const FishingEvent e = g.TickFishing(1.0f / 30.0f, reel);
			if (e == FishingEvent::Bite && hook) g.HookFish();
			if (e == FishingEvent::Missed || e == FishingEvent::Landed || e == FishingEvent::Snapped) return e;
			reel = greedy || (g.Me().Rod.Phase == FishingPhase::Fighting && !g.Me().Rod.Pulling && g.Me().Rod.Tension < 0.85f);
		}
		return FishingEvent::None;
	}
}

int GBTest_incremental_fishing(int argc, char** argv)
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
	const Hands& h = content.Hand;
	const FishingDef& d = content.Fishing;
	const IslandGround island = BuildIslandGround(content.Island);
	const auto height = [&](float x, float z) { return island.TerrainPtr->GetHeight(x, z); };
	const auto ground = [&](glm::vec2 p) { return height(p.x, p.y); };
	std::vector<Placement> placements = content.Layout;
	{
		const std::vector<Placement> features = FeaturePlacements(content, height);
		placements.insert(placements.end(), features.begin(), features.end());
	}

	Game g;
	g.Start(content, placements);
	const Tool *sickle = h.FindRole("reap"), *lantern = h.FindRole("light"), *rod = h.FindRole("fish");
	Check(sickle && lantern && rod, "the three tools");
	if (failures) return 1;

	// ---- where the esparto grows: off the ways, on ground one stands on, clear of all that is solid and of the other things to strike
	{
		std::vector<GB::SolidObstacle> solids;
		Game all;
		all.Start(content, placements);
		for (SiteInstance& s : all.Sites) s.Built = true;
		ColliderSet colliders;
		error = LoadColliders(dir + "/colliders.json", colliders);
		Check(error.empty(), error);
		ApplyLookSolids(look, colliders);
		const FlumeRun run = BuildFlumeRun(content, height);
		WorldSolidsInput in;
		in.Data = &content; in.Loop = &all; in.Colliders = &colliders; in.Placements = &placements; in.Flume = &run;
		in.Ground = height;
		CollectWorldSolids(in, solids);
		AddDecorSolids(look, PlaceDecor(look, *island.TerrainPtr, content.Island, [](float, float) { return false; }), [](const std::string&) { return true; }, solids);
		const auto flaw = [&](glm::vec2 plan, bool self) -> std::string
		{
			const glm::vec2 at = PlanToWorld(plan);
			float steep = 0.0f;
			for (int k = 0; k < 8; ++k) steep = std::max(steep, std::fabs(ground(at + 0.6f * glm::vec2(std::cos(0.785f * k), std::sin(0.785f * k))) - ground(at)));
			if (steep > 0.35f) return "steep";
			if (ground(at) < 0.8f) return "wet";
			for (int k = 0; k < 8; ++k)
				if (PathInfluence(content.Island, plan + 0.45f * glm::vec2(std::cos(0.785f * k), std::sin(0.785f * k))) > 0.3f) return "on a way";
			for (const GB::SolidObstacle& s : solids) if (s.Top > ground(at) + 0.1f && Away(s, at) < 0.6f) return "against a solid";
			for (const NodeInstance& n : all.Nodes)
				if (const float away = glm::length(n.At - at); n.Element != "esparto" ? away < 2.0f : !self && away < 1.1f) return "by a " + n.Element;
			for (const BedInstance& b : all.Beds) if (glm::length(b.At - at) < 2.5f) return "by a bed";
			return "";
		};
		if (argc > 1 && std::string(argv[1]) == "spots")
		{
			// clumps of three within a stroke, round the points given (plan x y)
			for (int a = 2; a + 1 < argc; a += 2)
			{
				const glm::vec2 near(std::stof(argv[a]), std::stof(argv[a + 1]));
				float best = 1e9f;
				glm::vec2 c{ 0.0f };
				for (float x = -14.0f; x <= 14.0f; x += 0.5f)
					for (float y = -14.0f; y <= 14.0f; y += 0.5f)
					{
						const glm::vec2 p = near + glm::vec2(x, y);
						if (glm::length(p - near) >= best) continue;
						if (flaw(p, false).empty() && flaw(p + glm::vec2(1.3f, 0.4f), false).empty() && flaw(p + glm::vec2(0.4f, 1.4f), false).empty()) { best = glm::length(p - near); c = p; }
					}
				std::printf("%.0f %.0f: %s %.1f, %.1f (%.1f m away)\n", near.x, near.y, best < 1e8f ? "at" : "none", c.x, c.y, best);
			}
			return 0;
		}
		int tufts = 0;
		for (const NodeInstance& n : all.Nodes)
			if (n.Element == "esparto")
			{
				const glm::vec2 plan = WorldToPlan(n.At.x, n.At.y);
				const std::string bad = flaw(plan, true);
				Check(bad.empty(), "the esparto at " + std::to_string(plan.x) + ", " + std::to_string(plan.y) + " is " + bad);
				++tufts;
			}
		Check(tufts >= 12, "there is esparto to cut");
	}

	// ---- made once, at the workbench, after the house's third phase
	const int bench = SiteOf(g, sickle->CraftAt);
	g.Stock["coin"] = 1000000;
	g.Stock["esparto"] = 40;
	for (SiteInstance& s : g.Sites) { if (s.Target->Id == sickle->After) break; s.Built = true; }
	Check(!g.CanCraft(sickle->Id, bench) && !g.CanCraft(lantern->Id, bench) && !g.CanCraft(rod->Id, bench), "closed until " + sickle->After);
	BuildTo(g, sickle->After);
	int tuft = -1;
	for (size_t i = 0; i < g.Nodes.size(); ++i) if (g.Nodes[i].Element == "esparto") { tuft = static_cast<int>(i); break; }
	Check(tuft >= 0 && g.CanStrike(tuft), "the esparto can be cut then");
	Check(g.Craft(sickle->Id, bench) && g.Me().ToolId == sickle->Id && !g.CanCraft(sickle->Id, bench), "the sickle, once and into the hand");

	// ---- the esparto: one stroke of the sickle takes the clump; the hand pulls one at a time; it grows back
	g.Stock["esparto"] = 0;
	const int need = lantern->CraftCost.at("esparto") + rod->CraftCost.at("esparto");
	Check(g.ToolNeeds("esparto") == need, "the lantern and the rod ask for it");
	const float scale = g.Nodes[static_cast<size_t>(tuft)].Scale;
	const StrikeResult r = g.Strike(tuft, 1.0f, 1.0f, 1.0f, {});
	Check(r.Finished && r.Gained.at("esparto") >= 4 && g.Nodes[static_cast<size_t>(tuft)].State == NodeState::Stump, "one stroke, and the ones beside it");
	Check(!g.CanStrike(tuft), "the stubble gives nothing");
	Check(g.SaleLot(true).second == 0, "what the tools ask is not sold");
	for (float t = 0.0f; t < h.FindNode("esparto")->RegrowSeconds + 2.0f; t += 0.1f) g.Tick(0.1f);
	g.Drop();
	Check(g.CanStrike(tuft) && g.Nodes[static_cast<size_t>(tuft)].Scale == scale, "it grows back alone");
	g.Me().ToolId = "hands";
	Check(g.StrikesLeft(g.Nodes[static_cast<size_t>(tuft)]) > 1 && g.BestTool("grass") == sickle->Id, "by hand it takes longer");

	// ---- the lantern takes no slot; the rod strikes nothing
	g.Me().Carried["esparto"] = 3;
	g.Stock["esparto"] = need - 3;
	Check(!g.HandLight() && !g.ToggleLight(), "no lantern yet");
	Check(g.Craft(lantern->Id, bench) && g.Me().ToolId == "hands" && g.HandLight(), "the lantern lit, with the esparto of the arms too");
	Check(g.Slots() == std::vector<std::string>({ "hands", sickle->Id }) && !g.Select(lantern->Id), "it takes no slot");
	Check(g.ToggleLight() && !g.HandLight() && g.ToggleLight() && g.HandLight(), "lit and put out");
	Check(g.Craft(rod->Id, bench) && g.Me().ToolId == rod->Id && !g.CanStrike(tuft), "the rod strikes nothing");
	Check(g.Available("esparto") == 0 && g.ToolNeeds("esparto") == 0, "and then the box takes it");
	g.Me().Carried["esparto"] = 2;
	Check(g.SaleLot(true).first == "esparto" && !g.Sell(1.0f, 1.0f, true).empty(), "sold");

	// ---- the beds: with the sickle, all that are ripe round one, and one more of each
	{
		const Hands::Crop& c = h.Garden.Crops.front();
		const auto ripe = [&](Game& k) { for (BedInstance& b : k.Beds) { b.Owned = true; b.Crop = c.Id; b.Ready = c.Yield; b.Grown = c.GrowSeconds; } };
		Game k;
		k.Start(content, placements);
		BuildTo(k, "house3");
		k.Owned.insert(sickle->Id);
		ripe(k);
		k.Me().ToolId = "hands";
		Check(k.ReapBeds(0) == c.Yield, "by hand, a bed");
		ripe(k);
		k.Me().Carried.clear();
		k.Me().ToolId = sickle->Id;
		const int room = k.Room(c.Id), got = k.ReapBeds(0);
		Check(got == std::min(room, static_cast<int>(k.Beds.size()) * (c.Yield + sickle->ReapExtra)) && got > c.Yield && k.LoadNow() <= k.Stats().Load, "with the sickle, as many as fit");
	}

	// ---- the waters: under water where the line falls, within reach of ground one stands on, and with something that bites at every hour
	for (size_t w = 0; w < d.Waters.size(); ++w)
	{
		const FishingWater& at = d.Waters[w];
		Check(ground(at.At) < at.Level - 0.15f, "the " + at.Id + " has water in its middle (" + std::to_string(ground(at.At)) + ")");
		BuildTo(g, "log_flume");
		for (HitoInstance& o : g.Hitos) if (o.Def->Id == "hito1") o.Paid = o.Open = true;
		g.Me().LightOn = false;
		for (float hour = 0.0f; hour < 24.0f; hour += 0.5f)
		{
			At(g, hour);
			Check(!g.FishNow(static_cast<int>(w)).empty(), at.Id + " has fish at " + std::to_string(hour));
		}
		g.Me().LightOn = true;
	}
	At(g, 23.0f);
	const auto has = [&](const std::string& f) { const auto n = g.FishNow(0); return std::find(n.begin(), n.end(), f) != n.end(); };
	Check(has("fish_squid"), "the squid comes to the light");
	g.Me().LightOn = false;
	Check(!has("fish_squid"), "and not without it");
	g.Me().LightOn = true;
	At(g, 12.0f);
	Check(!has("fish_squid"), "nor by day");

	// ---- a cast: missed, snapped, landed
	g.Me().Carried.clear();
	Check(Fish(g, 0, false) == FishingEvent::Missed && g.Me().Rod.Phase == FishingPhase::Waiting, "not hooked, it goes and the float waits on");
	g.StopFishing();
	Check(!g.HookFish(), "nothing to hook");
	int landed = 0, snapped = 0;
	std::set<std::string> kinds;
	float seconds = 0.0f;
	for (int k = 0; k < 240; ++k)
	{
		At(g, static_cast<float>(k % 24));
		g.Me().Carried.clear();
		const FishingEvent e = Fish(g, k % static_cast<int>(d.Waters.size()));
		if (e == FishingEvent::Landed) { ++landed; kinds.insert(g.Me().Rod.Fish); Check(g.Me().Carried[g.Me().Rod.Fish] == 1, "into the arms"); seconds += g.Me().Rod.Clock; }
		snapped += e == FishingEvent::Snapped;
	}
	Check(landed == 240 && kinds.size() == d.Fish.size(), "with care every fish comes in, and every kind");
	int lost = 0;
	for (int k = 0; k < 60; ++k) { At(g, 7.0f); g.Me().Carried.clear(); lost += Fish(g, 0, true, true) == FishingEvent::Snapped; }
	std::printf("landed %d of 240, %.1f s of fight on average; pulling without a rest %d of 60 lines snap\n", landed, seconds / static_cast<float>(landed), lost);
	Check(lost > 20, "the line has to be eased");
	g.Me().Carried = { { "stone", 1000 } };
	Check(!g.CanCast(0), "not with the arms full");
	g.Me().Carried.clear();
	g.Me().ToolId = "axe";
	Check(!g.CanCast(0), "nor without the rod");
	g.Me().ToolId = rod->Id;
	g.Cast(0, d.Waters[0].At);
	g.Me().ToolId = "hands";
	g.TickFishing(0.1f, false);
	Check(g.Me().Rod.Phase == FishingPhase::None, "the rod put away, the line is in");

	// ---- kept
	g.Me().LightOn = false;
	g.Fishing.Used = true;
	const std::string text = SaveToText(g, SaveFile{});
	Game back;
	back.Start(content, placements);
	Check(LoadFromText(back, text).What == LoadResult::Status::Loaded && back.Fishing.Caught == g.Fishing.Caught && back.Fishing.Used && !back.Me().LightOn && back.Owns(rod->Id), "the catches and the lantern are kept");
	nlohmann::json old = nlohmann::json::parse(text);
	const auto strip = [](nlohmann::json& j) { j.erase("fishing"); if (j.contains("tools")) j["tools"].erase("light"); };
	Check(text.find("\"fishing\"") != std::string::npos, "in a block of its own");
	strip(old);
	for (auto& [key, v] : old.items()) if (v.is_object()) strip(v);
	Game before;
	before.Start(content, placements);
	Check(LoadFromText(before, old.dump()).What == LoadResult::Status::Loaded && before.Fishing.Caught.empty() && before.Me().LightOn, "an older game loads without");
	if (failures == 0) std::printf("the sickle, the lantern and the rod: ok\n");
	return failures == 0 ? 0 : 1;
}
