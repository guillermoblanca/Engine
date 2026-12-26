// La isla que se hace sola (branch `incremental`): the loop played by a script, without a window, on the real content (economia-progresion-v3.md,
// approved 2026-12-22). First the rules on fresh games: the strike model and the tool multipliers by material (any tool strikes anything, the
// better one gives more), the damage left over (more stones and logs), the upgrade tree of 13 branches (its costs, its multiplying stats, its
// level II behind hito 1 until the house phases, the caps' levels behind afterLevels), the luck (fortune, golden, the lucky sale), the
// regrowth of the pine in 60 s, the chain felling and the beat as base mechanics, the chute, the mill's recipes and the water saw, the tool
// slots; the house's phases (their stone delivered in parts, what each opens: the vega, the tree's level II, the caps, the pick and the mine),
// the chutes T2 and T3 (sold on arrival, T3 feeding the house) and the sawmill's stall; the automatons by trade (their costs, caps and
// gates, the battery and the charger's queue, the porters taking the player's logs first, a feller alone carrying its own, the masons
// filling the house's stone, the sawyers), their ways over the island (never steeper than the steepest path: no cliff crossed), the water
// saw's levels and sleeping. Rules only: the bot that played the first hour against the model was removed (the director, 2026-12-22).
//
//     GBRenderTests incremental_loop [content dir]
#include "Look.h"
#include "Game.h"
#include "IncrementalData.h"
#include "IslandShape.h"
#include "Sfx.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

using namespace GB::Incremental;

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

	bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) < eps; }

	int FindSite(const Game& g, const std::string& element)
	{
		for (size_t i = 0; i < g.Sites.size(); ++i) if (g.Sites[i].Def->Id == element) return static_cast<int>(i);
		return -1;
	}

	int FindNode(const Game& g, const std::string& element)
	{
		for (size_t i = 0; i < g.Nodes.size(); ++i)
			if (g.Nodes[i].Element == element && g.CanStrike(static_cast<int>(i))) return static_cast<int>(i);
		return -1;
	}

	void BuildGoal(Game& g, const std::string& id)
	{
		for (SiteInstance& st : g.Sites) if (st.Target->Id == id) { st.Built = true; st.Delivered = st.Target->Amount; }
	}

	int h1Index(const Game& g) { return g.HitoIndex("hito1"); }

	void OpenHito(Game& g, const std::string& id)
	{
		const int h = g.HitoIndex(id);
		if (h >= 0) g.Hitos[static_cast<size_t>(h)].Paid = g.Hitos[static_cast<size_t>(h)].Open = true;
	}
}

int GBTest_incremental_loop(int argc, char** argv)
{
	std::setvbuf(stdout, nullptr, _IONBF, 0);   // (what failed is seen even if it stops halfway)
	const bool look = argc > 1 && std::string(argv[1]) == "real";   // (on the ground of the game's look)
	const std::string dir = !look && argc > 1 ? argv[1] : DefaultContentDir();
	Content content;
	if (const std::string error = content.Load(dir); !error.empty())
	{
		std::printf("FAIL: the content does not load: %s\n", error.c_str());
		return 1;
	}
	Look real;
	if (look)
	{
		if (const std::string bad = LoadLook(dir, "real", real); !bad.empty()) { std::printf("FAIL: %s\n", bad.c_str()); return 1; }
		ApplyLookGround(real, content);
	}
	Game g;
	g.Start(content, content.Layout);
	std::vector<GB::SolidObstacle> solids;
	if (look)   // (as the app: the look's rocks, trunks and walls and the scenery of the layout stand in the automatons' way in every game below)
	{
		const IslandGround ground = BuildIslandGround(content.Island);
		AddDecorSolids(real, PlaceDecor(real, *ground.TerrainPtr, content.Island, [](float, float) { return false; }), [](const std::string&) { return true; }, solids);
		ColliderSet colliders;
		Expect(LoadColliders(dir + "/colliders.json", colliders).empty(), "colliders.json loads");
		ApplyLookSolids(real, colliders);
		AddScenerySolids(content, content.Layout, colliders, [&](float x, float z) { return ground.TerrainPtr->GetHeight(x, z); }, solids);
	}
	// the ways from the station to every node with every gate open: how many go through a solid of the look, and how many there are
	const auto through = [&](const std::vector<glm::vec2>& way)
	{
		std::vector<bool> in;
		for (size_t i = 1; i < way.size(); ++i)
		{
			const int n = std::max(1, static_cast<int>(glm::length(way[i] - way[i - 1]) / 0.1f));
			for (int k = 0; k < n; ++k) in.push_back(g.Nav->InSolid(way[i - 1] + (way[i] - way[i - 1]) * (static_cast<float>(k) / static_cast<float>(n))));
		}
		size_t a = 0, b = in.size();
		while (a < b && in[a]) ++a;
		while (b > a && in[b - 1]) --b;   // (what is worked may stand in one)
		return std::count(in.begin() + static_cast<std::ptrdiff_t>(a), in.begin() + static_cast<std::ptrdiff_t>(b), true) > 0;
	};
	if (look)
	{
		std::vector<std::vector<glm::vec2>> before;
		float lengths[2] = {};
		int found[2] = {}, crossed[2] = {};
		const auto all = [&](std::vector<std::vector<glm::vec2>>& out, int which)
		{
			for (const NodeInstance& n : g.Nodes)
			{
				std::vector<glm::vec2> r;
				float len = 0.0f;
				if (!g.Nav->Route(g.StationAt, n.At, [](const std::string&) { return true; }, r, &len)) continue;
				r.insert(r.begin(), g.StationAt);
				out.push_back(r);
				lengths[which] += len;
				++found[which];
			}
		};
		all(before, 0);
		const auto t0 = std::chrono::steady_clock::now();
		g.Nav->SetSolids(solids);
		const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		std::vector<std::vector<glm::vec2>> after;
		all(after, 1);
		for (const auto& r : before) crossed[0] += through(r);
		for (const auto& r : after) if (through(r)) { ++crossed[1]; std::printf("  a way through a solid, to plan %.1f, %.1f\n", r.back().x, -r.back().y); }
		std::printf("solids: %zu; ways through one %d of %d before, %d of %d round them; their length %.0f m to %.0f m; %.0f ms\n", solids.size(), crossed[0], found[0], crossed[1], found[1], lengths[0], lengths[1], ms);
		Expect(found[1] == found[0], "with the look's solids in the way every node is still reached");
		Expect(crossed[1] == 0, "no way of the automatons goes through a rock, a trunk or a wall of the look");
	}
	int shelf = 0, big = 0;
	for (const NodeInstance& n : g.Nodes)
	{
		shelf += n.Zone == "pinar" && n.Element == "pine";
		big += n.Zone == "pinar" && n.Element == "pine_big";
	}
	std::printf("loop: %zu nodes (%d small pines in the pines, %d big ones on their rim), %zu sites:", g.Nodes.size(), shelf, big, g.Sites.size());
	for (const SiteInstance& s : g.Sites) std::printf(" %s(%d %s)", s.Def->Id.c_str(), s.Target->Amount, s.Target->Resource.c_str());
	std::printf("\n");
	Expect(shelf >= 12 && big >= 3, "pines on the pine ledge and big ones on the shelf");
	const int workbench = FindSite(g, "workbench"), chute = FindSite(g, "log_chute"), better = FindSite(g, "better_saw_bench"), planer = FindSite(g, "planer"),
		waterSaw = FindSite(g, "water_saw");
	const int flume = FindSite(g, content.Hand.Flume.Element);
	const int plankChute = FindSite(g, "plank_chute"), stoneChute = FindSite(g, "stone_chute"), stall = -1;
	(void)stall;
	std::vector<int> house;
	for (int k = 1; k <= 5; ++k) house.push_back(FindSite(g, "house_f" + std::to_string(k)));
	Expect(workbench == 0 && chute == 1 && FindSite(g, "stone_bench") == 2 && FindSite(g, "bot_workshop") == 3 && plankChute == 4 && house[0] == 5 && better == 6 && stoneChute == 7 && house[1] == 8 &&
		planer == 9 && waterSaw == 10 && house[2] == 11 && flume == 12 && house[3] == 13 && house[4] == 14 && g.Sites.size() == 15,
		"the sites by chapter: workbench; T1, stone bench, workshop, T2, house F1; improved bench, T3, F2; planer, water saw, F3; the flume after hito 1, F4, F5");
	if (workbench < 0 || better < 0 || chute < 0 || planer < 0 || waterSaw < 0 || flume < 0 || plankChute < 0 || stoneChute < 0) { std::printf("FAILED (%d failures)\n", g_Failures); return 1; }
	for (int h : house) if (h < 0) { std::printf("FAILED: a house phase has no site\n"); return 1; }
	for (const SiteInstance& s : g.Sites) Expect(s.Target->Resource == "coin", s.Target->Id + " is paid in coins (one coin for everything)");

	// the strike model and the tools by material (economia-progresion-v3.md 3)
	{
		Game p;
		p.Start(content, content.Layout);
		const HandStats s0 = p.Stats();
		Expect(p.StrikesToFell("pine", s0) == 30 && p.StrikesToFell("pine_big", s0) == 45 && p.StrikesToFell("stone_rock", s0) == 6, "by hand: 30 strikes a pine, 45 a big one, 6 a stone");
		Expect(Near(s0.Interval, 0.45f) && s0.Load == 6 && s0.CarryLog == 2 && Near(s0.Walk, 4.6f) && Near(s0.Run, 7.6f) && Near(s0.Carry, 4.2f),
			"a strike every 0.45 s, a load of 6 (two logs), 3.4 m/s walking, 6.2 running, 3.2 carrying");
		const HandStats axe = p.StatsFor("axe"), saw = p.StatsFor("hand_saw"), cross = p.StatsFor("crosscut_saw");
		Expect(p.StrikesToFell("pine", axe) == 8 && p.StrikesToFell("stone_rock", axe) == 4, "the axe: x4 on wood (a pine in 8), x1.5 on stone (a stone in 4)");
		Expect(p.StrikesToFell("pine", saw) == 15 && p.StrikesToFell("pine", cross) == 3 && Near(cross.Interval, 0.25f), "the hand saw x2 on wood; the crosscut saw x10, a strike every 0.25 s");
		Expect(p.BestTool("wood") == "hands", "with only the hand, the hand is the best tool");
		// the tree: every node counts whatever the tool; damage, speed and walking multiply between nodes
		Expect(p.Offer("dmg_arm").Cost == 18 && p.Offer("spd_swing").Cost == 27 && p.Offer("crit_eye").Cost == 36 && p.Offer("sale_haggle").Cost == 38, "level I costs as listed");
		Expect(!p.Offer("dmg_arm").Affordable && !p.Offer("dmg_arm").Locked, "no coins at the start; the base nodes are open");
		Expect(Near(p.StatsWith("dmg_arm", 5).Damage, 2.0f) && p.StrikesToFell("pine", p.StatsWith("dmg_arm", 5)) == 15, "Brazo fuerte V: x2 damage, a pine in 15 by hand");
		p.PerkLevel["dmg_arm"] = 13;
		p.PerkLevel["dmg_edge"] = 10;
		Expect(Near(p.Stats().Damage, 12.6f), "Brazo fuerte 13 and Filo de la casa 10 multiply: x3.6 x3.5 = 12.6");
		p.PerkLevel["spd_swing"] = 10;
		p.PerkLevel["spd_rhythm"] = 10;
		Expect(Near(p.Stats().Interval, 0.45f / 3.2f), "the two speed nodes: 0.45 -> 0.14 s a strike");
		p.PerkLevel["move_step"] = 10;
		p.PerkLevel["move_stride"] = 10;
		Expect(Near(p.Stats().Run, 7.6f * 1.6f * 1.4f, 0.01f), "the two walking nodes: running 7.6 -> 17.0 m/s");
		p.PerkLevel["inv_strap"] = 10;
		p.PerkLevel["inv_basket"] = 5;
		p.PerkLevel["carry_back"] = 8;
		Expect(p.Stats().Load == 51 && p.Stats().CarryLog == 17 && Near(p.Stats().Carry, 4.2f * 1.96f, 0.01f), "the load 6 -> 51 (17 logs); with a load 4.2 -> 8.2 m/s");
		p.PerkLevel["carry_free"] = 1;
		Expect(p.Stats().Carry >= p.Stats().Walk, "Manos rapidas: a load does not slow");
		std::printf("the tree bought: damage %.2f, a strike every %.3f s, running %.1f m/s, load %d\n", p.Stats().Damage, p.Stats().Interval, p.Stats().Run, p.Stats().Load);
		// the damage left over: two stones from one strike on the boulder, two more logs from a pine felled with lots to spare
		const int rock = FindNode(p, "stone_rock");
		const StrikeResult rs = p.Strike(rock, 0.99f);
		Expect(rs.Finished && p.Me().Carried["stone"] == 2 && rs.Overflow == 1, "a strike of 12.6 on a stone of 6: two stones (continuous overflow)");
		p.Me().Carried.clear();
		p.Owned.insert("axe");
		p.Me().ToolId = "axe";
		const int pine = FindNode(p, "pine");
		const StrikeResult ps = p.Strike(pine, 0.99f, 1.5f);
		Expect(ps.Finished && ps.Overflow == 1 && p.Nodes[static_cast<size_t>(pine)].Lying == 3, "an axe strike of 75 on a pine of 30: +1 log, 3 lying");
	}

	// the tree's gates (economia-progresion-v3.md 4): level II behind its base node and the house's F2, the automatons' nodes behind F1 (the
	// sawyer's cap behind the improved bench, the feller's behind F2), the caps' levels 3 and 4 behind F3
	{
		Game p;
		p.Start(content, content.Layout);
		p.Stock["coin"] = 10000000;
		const PerkOffer edge0 = p.Offer("dmg_edge");
		Expect(edge0.Locked && edge0.NeedsParent, "Filo de la casa waits for Brazo fuerte V");
		p.PerkLevel["dmg_arm"] = 5;
		const PerkOffer edge1 = p.Offer("dmg_edge");
		Expect(edge1.Locked && !edge1.NeedsParent && edge1.Gate == "house2", "then for the house's F2");
		OpenHito(p, "hito1");
		Expect(!p.Buy("dmg_edge"), "hito 1 does not open it");
		BuildGoal(p, "house2");
		Expect(p.Buy("dmg_edge"), "with the house's F2 built it can be bought");
		Expect(p.Offer("bot_fell").Gate == "house1" && p.Offer("saw_blade").Gate == "better_saw_bench", "the feller's nodes wait for F1, the sawyer's blade for the improved bench");
		Expect(p.Offer("bot_move").Locked && p.Offer("bot_move").Gate == "bot_workshop" && p.Offer("cap_mason").Locked, "the automatons' nodes wait for their workshop");
		Game q;
		q.Start(content, content.Layout);
		q.Stock["coin"] = 10000000;
		BuildGoal(q, "house1");
		BuildGoal(q, "bot_workshop");
		Expect(q.Buy("cap_mason") && q.Buy("cap_mason") && !q.Buy("cap_mason") && q.Offer("cap_mason").Gate == "house3", "Otro cantero: levels 1 and 2, then 3 waits for the house's F3 (afterLevels)");
		BuildGoal(q, "house3");
		Expect(q.Buy("cap_mason"), "with F3 built, level 3");
		Expect(q.Stats().CapMason == 5 && q.Stats().CapPorter == 2, "the caps: 2 and the tree's levels");
		const int c0 = q.Offer("dmg_arm").Cost;
		Expect(q.Buy("dmg_arm") && q.Offer("dmg_arm").Cost == static_cast<int>(std::lround(18 * 1.49)) && c0 == 18, "each level costs its growth times the last (18, 27)");
	}

	// luck: fortune, the golden pine, the lucky sale; the sale branch
	{
		Game l;
		l.Start(content, content.Layout);
		l.PerkLevel["luck_clover"] = 5;
		l.PerkLevel["luck_golden"] = 10;
		const int pine = FindNode(l, "pine");
		LuckRolls none;
		const StrikeResult plain = l.Strike(pine, 0.99f, 1.0f, 1.0f, none);
		l.Nodes[static_cast<size_t>(pine)].Health = plain.Damage * 3.0f;
		LuckRolls lucky;
		lucky.Fortune = 0.0f;
		lucky.Golden = 0.0f;
		const int coins = l.Count("coin");
		const StrikeResult r = l.Strike(pine, 0.99f, 1.0f, 1.0f, lucky);
		Expect(!plain.Fortune && r.Fortune && Near(r.Damage, plain.Damage * content.Hand.FortuneMultiplier), "a fortune strike does x5");
		const int golden = static_cast<int>(std::lround(2 * 5 * (content.Hand.GoldenMultiplier - 1.0f)));
		Expect(r.Finished && r.Golden && l.Count("coin") == coins + golden, "a golden pine pays x10 its two logs (" + std::to_string(golden) + " coins on top)");
		Game s;
		s.Start(content, content.Layout);
		s.Stock["plank"] = 10;
		Expect(s.SaleCoins() == 150, "ten planks: 150 coins");
		s.PerkLevel["sale_lucky"] = 10;
		s.PerkLevel["sale_jackpot"] = 10;
		s.Sell(0.5f, 0.6f);
		Expect(s.Me().LastSale.Count == 10 && s.Me().LastSale.Jackpot == 1 && s.Me().LastSale.Lucky == 2 && s.Me().LastSale.Coins == 15 * (7 + 2 * 3 + 10) && s.Count("plank") == 0,
			"a lucky lot: 1 plank at x10, 2 at x3 (the expected count rounded by the roll)");
		s.Stock["plank"] = 10;
		s.Sell();
		Expect(s.Me().LastSale.Lucky == 0 && s.Me().LastSale.Jackpot == 0 && s.Me().LastSale.Coins == 150, "without the rolls, no luck");
		s.PerkLevel["sale_haggle"] = 10;
		s.PerkLevel["sale_brand"] = 10;
		s.Stock["plank"] = 1;
		Expect(s.SaleCoins() == static_cast<int>(std::lround(15 * 2.6 * 2.5)), "Regateo 10 and Marca 10 multiply: a plank 15 -> 98");
	}

	// the pine grows back alone in 60 s (decision 10); the chain felling and the beat stay as base mechanics
	{
		Game a;
		a.Start(content, content.Layout);
		const int pine = FindNode(a, "pine");
		while (a.CanStrike(pine)) a.Strike(pine, 0.99f);
		a.Tick(content.Hand.FallSeconds + 0.01f);
		Expect(a.Nodes[static_cast<size_t>(pine)].State == NodeState::Fallen && a.Nodes[static_cast<size_t>(pine)].Lying == 2, "the pine's two logs lie");
		a.PickUp(pine);
		Expect(a.Nodes[static_cast<size_t>(pine)].State == NodeState::Stump, "its logs taken, the stump is left");
		for (int k = 0; k < 59; ++k) a.Tick(1.0f);
		Expect(a.Nodes[static_cast<size_t>(pine)].State != NodeState::Standing, "not yet at 59 s");
		a.Tick(1.5f);
		Expect(a.Nodes[static_cast<size_t>(pine)].State == NodeState::Standing && Near(a.Nodes[static_cast<size_t>(pine)].Health, 30.0f), "it stands again 60 s after the stump");
		// the chain: a certain roll fells the nearest standing neighbour
		int target = -1;
		for (size_t i = 0; i < a.Nodes.size() && target < 0; ++i)
		{
			if (!a.CanStrike(static_cast<int>(i)) || !a.Nodes[i].Rule->Plant) continue;
			for (size_t j = 0; j < a.Nodes.size(); ++j)
				if (j != i && a.CanStrike(static_cast<int>(j)) && a.Nodes[j].Rule->Plant && glm::length(a.Nodes[j].At - a.Nodes[i].At) < content.Hand.ChainRadius) { target = static_cast<int>(i); break; }
		}
		const int before = a.ChainFelled;
		while (a.CanStrike(target)) a.Strike(target, 0.99f, 1.0f, 0.0f);
		Expect(target >= 0 && a.ChainFelled == before + 1 && content.Hand.ChainChance > 0.0f, "a falling pine took its neighbour (the chain, a base mechanic)");
		const float one = a.Timed(true), two = a.Timed(true);
		Expect(Near(one, 2.0f) && Near(two, 2.3f) && Near(a.Timed(false), 1.0f), "on the beat: x2, x2.3 in a row; off the beat breaks it");
	}

	// the mill: the chute, the benches, the planer, the water saw, the tools made at their stations
	{
		Game m;
		m.Start(content, content.Layout);
		BuildGoal(m, "workbench");
		m.Stock["log"] = 2;
		m.Me().CarriedLogs = 1;
		Expect(m.Queue(content.Hand.CutOutput, -1) == 3 && m.Count("plank") == 9, "the workbench: three logs into nine planks at once");
		BuildGoal(m, "better_saw_bench");
		m.Stock["log"] = 1;
		Expect(m.Queue(content.Hand.CutOutput, -1) == 1 && m.Count("plank") == 13, "with the improved bench: four planks a log");
		BuildGoal(m, "planer");
		Expect(m.Queue("planed", 3) == 3 && m.Count("planed") == 3, "the planer: planks into planed planks");
		m.Stock["plank"] = 0;
		Expect(m.SaleLot().first == "planed" && m.SaleCoins() == 90, "planed planks sell at 30 each");
		m.Sell();
		BuildGoal(m, "water_saw");
		m.Stock["log"] = 2;
		m.Tick(6.5f);
		Expect(m.Count("log") == 0 && m.Count("plank") == 8, "the water saw: a log every 3 s, 4 planks");
		BuildGoal(m, "log_chute");
		m.Sites[static_cast<size_t>(waterSaw)].Built = false;
		m.Me().CarriedLogs = 3;
		const int logs = m.Count("log");
		Expect(m.Chute(chute) == 3 && m.Rolling.size() == 3, "three logs into the chute");
		m.Tick(content.Hand.ChuteSeconds + 2.0f);
		Expect(m.Count("log") == logs + 3 && m.Rolling.empty(), "they reached the log pile");
		// the tools: the axe at the workbench for 120 coins right away; the hand saw at the improved bench; the crosscut saw after the flume
		Game t;
		t.Start(content, content.Layout);
		BuildGoal(t, "workbench");
		t.Stock["coin"] = 119;
		Expect(t.Slots() == std::vector<std::string>{ "hands" } && t.CraftableAt(workbench).empty(), "slots: the hand alone; 119 coins do not make the axe");
		t.Stock["coin"] = 120;
		Expect(t.CraftableAt(workbench) == "axe" && t.Craft("axe", workbench) && t.Me().ToolId == "axe" && t.Count("coin") == 0, "the axe: 120 coins at the workbench, the active tool");
		Expect(t.Slots() == std::vector<std::string>{ "hands", "axe" } && t.SelectSlot(0) && t.Me().ToolId == "hands" && !t.SelectSlot(2), "slots: hand 1, axe 2");
		t.CycleTool(1);
		Expect(t.Me().ToolId == "axe", "the wheel: the next slot");
		BuildGoal(t, "better_saw_bench");
		t.Stock["coin"] = 5000;
		Expect(t.CraftableAt(better) == "hand_saw" && t.Craft("hand_saw", better) && t.BestTool("wood") == "axe", "the hand saw at the improved bench (5 K); the axe stays the best for felling");
		t.Stock["coin"] = 1000000;
		Expect(t.CraftableAt(better).empty(), "no crosscut saw before hito 1");
		OpenHito(t, "hito1");
		Expect(t.CraftableAt(better) == "crosscut_saw" && t.Craft("crosscut_saw", better) && t.BestTool("wood") == "crosscut_saw", "the crosscut saw after hito 1, with or without the flume (450 K)");
		Expect(!t.Owns("pick"), "the pick is not made in this version (house F4)");
		// the hand saw on a lying log: 3 strikes, 5 planks in the arms
		const int fresh = FindNode(t, "pine");
		t.Select("axe");
		while (t.CanStrike(fresh)) t.Strike(fresh, 0.99f);
		t.Tick(content.Hand.FallSeconds + 0.01f);
		t.Nodes[static_cast<size_t>(fresh)].Lying = 1;
		Expect(!t.CanSaw(fresh) && t.Select("hand_saw") && t.CanSaw(fresh), "the lying log is sawn only with a saw in hand");
		int sawStrikes = 0;
		while (t.CanSaw(fresh)) { ++sawStrikes; if (t.Saw(fresh, 0.99f).Finished) break; }
		Expect(sawStrikes == 3 && t.Me().CarriedPlanks == 5 && t.Nodes[static_cast<size_t>(fresh)].State == NodeState::Stump, "the hand saw: a log in 3 strikes, 5 planks in the arms");
	}

	// the house's phases (economia-progresion-v3.md 7, decisiones 2026-12-22): coins and stone, the stone in parts at its site, the coins whole;
	// each replaces the one before; F2 opens the vega, F4 gives the pick and opens the mine; the box keeps the stone the phase needs
	{
		Game hs;
		hs.Start(content, content.Layout);
		for (const std::string& id : { "workbench", "log_chute", "plank_chute" }) BuildGoal(hs, id);
		Expect(hs.SiteOpen(house[0]) && hs.Sites[static_cast<size_t>(house[0])].Target->Replaces == "house_f0", "the house's F1 is open with two works; it replaces the ruin");
		hs.Stock["coin"] = 1499;
		Expect(!hs.CanDeliver(house[0]), "F1: 1,499 coins are not enough (1.5 K, paid whole)");
		hs.Stock["coin"] = 1500;
		Expect(hs.Deliver(house[0]) == 1500 && hs.Built("house1") && hs.Count("coin") == 0, "F1 paid whole");
		for (const std::string& id : { "bot_workshop", "better_saw_bench" }) BuildGoal(hs, id);
		const int f2 = house[1];
		Expect(hs.SiteOpen(f2) && hs.MaterialNeeded(f2, "stone") == 60, "F2 asks 9 K coins and 60 stones");
		Expect(!hs.ZoneOpen("vega"), "the vega is closed before F2");
		hs.Stock["stone"] = 25;
		Expect(hs.SaleLot().first != "stone", "the box keeps the stone F2 still needs");
		hs.Me().Carried["stone"] = 10;
		Expect(hs.Deliver(f2) == 35 && hs.MaterialNeeded(f2, "stone") == 25 && !hs.Built("house2"), "35 stones delivered in parts, no coins yet");
		hs.Stock["stone"] = 40;
		Expect(hs.SaleLot() == std::pair<std::string, int>{ "stone", 15 }, "the box sells only the stone over what F2 needs");
		hs.Stock["coin"] = 9000;
		Expect(hs.Deliver(f2) == 9025 && hs.Built("house2") && hs.Count("stone") == 15, "the last 25 stones and the 9 K coins: F2 built");
		Expect(hs.ZoneOpen("vega"), "F2 opens the vega (decisiones 2026-12-22 2)");
		Expect(!hs.ZoneOpen("mina") && !hs.Owns("pick"), "the mine and the pick wait for F4");
		for (const std::string& id : { "planer", "stone_chute", "water_saw", "house3" }) BuildGoal(hs, id);
		Expect(hs.HitoOffered(h1Index(hs)), "hito 1 is offered after the house's F3");
		OpenHito(hs, "hito1");
		BuildGoal(hs, "log_flume");
		const int asked = hs.Sites[static_cast<size_t>(house[3])].Target->Works;
		Expect(hs.WorksBuilt() < asked && !hs.SiteOpen(house[3]), "the flume alone does not open the house's F4: it asks for works");
		for (const char* id : { "stone_bench", "bot_workshop", "better_saw_bench" }) if (!hs.Built(id)) BuildGoal(hs, id);
		hs.Boxes.insert("forest_box");
		Expect(hs.WorksBuilt() >= asked && hs.SiteOpen(house[3]), "with enough works, whichever, open: the house's F4 (" + std::to_string(hs.WorksBuilt()) + " of " + std::to_string(asked) + ")");
		hs.Stock["coin"] = 1200000;
		hs.Stock["stone"] = 700;
		Expect(hs.Deliver(house[3]) == 1200700 && hs.Owns("pick") && hs.ZoneOpen("mina"), "F4 gives the pick (free) and opens the mine");
		Expect(hs.Slots() == std::vector<std::string>{ "hands", "pick" }, "the pick in the slots, in hands.json's order");
	}

	// T2 and T3 (economia-progresion-v3.md 6): what is dropped at their mouth slides down to the box and is sold on arrival; T3 gives the house
	// the stone it still needs first. The sawmill's stall sells what is carried, once T2 is built
	{
		Game c;
		c.Start(content, content.Layout);
		c.Stock["plank"] = 10;
		c.Stock["planed"] = 2;
		c.Me().CarriedPlanks = 3;
		Expect(!c.CanChute(plankChute) && !c.StallOpen("sawmill_stall"), "no T2 and no stall before T2 is built");
		BuildGoal(c, "plank_chute");
		Expect(c.StallOpen("sawmill_stall") && c.ChuteTakes(plankChute) == 15, "T2 built: its mouth takes the 3 planks carried, the 10 of the pile and the 2 planed");
		const int coins = c.Count("coin");
		Expect(c.Chute(plankChute) == 15 && c.Sliding.size() == 15 && c.Count("plank") == 0 && c.Me().CarriedPlanks == 0, "15 pieces sliding down T2");
		const float run = content.Hand.FindChute("plank_chute")->Seconds;
		c.Tick(run - 0.5f);
		Expect(c.Count("coin") == coins, "not yet at the box");
		c.Tick(6.0f);
		Expect(c.Sliding.empty() && c.Count("coin") == coins + 13 * 15 + 2 * 30 && c.SlideSold == 15, "sold on arrival: 13 planks at 15 and 2 planed at 30 (255 coins)");
		c.Stock["plank"] = 4;
		c.Me().CarriedLogs = 2;
		Expect(c.SaleLot(true) == std::pair<std::string, int>{ "log", 2 } && c.Sell(1.0f, 1.0f, true).count("log") && c.Count("plank") == 4, "the stall sells the carried logs, never the pile");
		Expect(!c.CanSell(true), "with empty arms the stall has nothing to sell");
		// T3 feeds the house's F2, then sells
		for (const std::string& id : { "workbench", "log_chute", "house1", "better_saw_bench", "stone_chute" }) BuildGoal(c, id);
		c.Me().Carried["stone"] = 70;
		Expect(c.SiteOpen(house[1]) && c.CurrentSiteIndex() != house[1] && c.Chute(stoneChute) == 70, "70 stones down T3 while F2 is open, though it is not the goal");
		const int before = c.Count("coin");
		c.Tick(content.Hand.FindChute("stone_chute")->Seconds + 6.0f);
		Expect(c.MaterialNeeded(house[1], "stone") == 0 && c.SlideFed == 60 && c.Count("coin") == before + 10 * 3, "60 to the house's pile, the 10 over sold (30 coins)");
	}

	// every key purchase of the curve in its order (the director 2026-12-22: past the house's F2 there was no spot to build F3, the game stuck):
	// given the coins and the stone each needs, each is offered where the player can stand and aim, can be paid and is built, up to house F5.
	// The house's phases share one plot: the site aimed at there is always the phase to build (or the last one built).
	{
		Game k;
		k.Start(content, content.Layout);
		const auto zoneOf = [&](const SiteInstance& st)
		{
			for (const Placement& p : content.Layout) if (p.Element == st.Def->Id) return p.Zone;
			return std::string();
		};
		const int houseSpot = FindSite(k, "house_f1");
		int done = 0;
		for (const Economy::CurveEntry& e : content.Econ.KeyCurve)
		{
			if (e.Reserved) continue;
			k.Stock["coin"] = static_cast<int>(std::min(e.Coin * 2.0 + 1000.0, 2.0e9));
			if (const Goal* goal = content.Econ.FindGoal(e.Id))
			{
				// (the curve is of the dearest things: the works a house still asks for, bought on the way)
				if (goal->Works > k.WorksBuilt())
				{
					Expect(e.Id == "house5" && !k.CanPin(e.Id) && k.WorksWanted(), "key curve: only house F5 asks for more works than the curve has");
					k.Boxes.insert("forest_box");
					k.AutoLevel["water_saw"] = 1;
					for (PostInstance& p : k.Posts) if (p.Def->Id == "post_bosque") p.Built = true;
					for (const char* w : { "shoring", "miner", "drill" }) k.Mine.Works[w] = 1;
				}
				Expect(k.CanPin(e.Id), "key curve: " + e.Id + " is offered when its turn comes");
				if (k.CurrentSiteIndex() < 0 || k.Sites[static_cast<size_t>(k.CurrentSiteIndex())].Target != goal) k.Pin(e.Id);
				const int cur = k.CurrentSiteIndex();
				const bool here = cur >= 0 && k.Sites[static_cast<size_t>(cur)].Target == goal;
				Expect(here, "key curve: " + e.Id + " is the current goal when its turn comes (current: " + (cur >= 0 ? k.Sites[static_cast<size_t>(cur)].Target->Id : std::string("none")) + ")");
				if (!here) break;
				const SiteInstance& st = k.Sites[static_cast<size_t>(cur)];
				Expect(k.SiteShown(cur), "key curve: " + e.Id + "'s site is the one aimed at on its spot");
				Expect(k.ZoneOpen(zoneOf(st)), "key curve: " + e.Id + "'s site stands in an open zone (" + zoneOf(st) + ")");
				for (const auto& [res, n] : goal->Materials) k.Stock[res] += n;
				if (goal->Placed) Expect(k.CanPlace(cur) && k.Place(cur, st.At, st.Yaw), "key curve: " + e.Id + " bought and placed");
				else
				{
					Expect(k.CanDeliver(cur), "key curve: " + e.Id + " can be delivered");
					for (int t = 0; t < 4 && !k.Sites[static_cast<size_t>(cur)].Built; ++t) k.Deliver(cur);
				}
				Expect(k.Built(e.Id), "key curve: " + e.Id + " built");
			}
			else if (const Tool* tool = content.Hand.FindTool(e.Id))
			{
				const int at = FindSite(k, tool->CraftAt);
				for (const auto& [res, n] : tool->CraftCost) k.Stock[res] += n;
				Expect(at >= 0 && k.Sites[static_cast<size_t>(at)].Built && k.CanCraft(e.Id, at) && k.Craft(e.Id, at), "key curve: the " + e.Id + " made at " + tool->CraftAt);
			}
			else if (const int h = k.HitoIndex(e.Id); h >= 0)
			{
				for (const auto& [res, n] : k.Hitos[static_cast<size_t>(h)].Def->Cost) k.Stock[res] += n;
				Expect(k.HitoOffered(h) && k.CanPayHito(h) && k.PayHito(h) > 0, "key curve: " + e.Id + " offered and paid");
				k.Tick(k.Hitos[static_cast<size_t>(h)].Def->WorkSeconds + 0.5f);
				Expect(k.HitoOpen(e.Id), "key curve: " + e.Id + "'s work done");
			}
			else Expect(false, "key curve: " + e.Id + " is no goal, tool or hito");
			// on the house's plot the site aimed at is the next phase to build, or the last phase once all are
			const int shown = k.SiteShownAt(houseSpot);
			const int nextHouse = [&] { for (size_t i = 0; i < k.Sites.size(); ++i) if (k.Sites[i].At == k.Sites[static_cast<size_t>(houseSpot)].At && !k.Sites[i].Built) return static_cast<int>(i); return -1; }();
			Expect(nextHouse >= 0 ? shown == nextHouse : (shown >= 0 && k.Sites[static_cast<size_t>(shown)].Target->Id == "house5"),
				"key curve: after " + e.Id + " the house's plot shows " + (shown >= 0 ? k.Sites[static_cast<size_t>(shown)].Target->Id : std::string("none")));
			++done;
		}
		Expect(k.Built("house5") && k.CurrentSiteIndex() < 0, "key curve: every purchase up to house F5 (" + std::to_string(done) + " done)");
		std::printf("key curve: %d purchases in order, every one offered, paid and built\n", done);
	}

	// the automatons by trade (economia-progresion-v3.md 5, decisiones 2026-12-22 7): each opens with its goal, costs x1.9 a unit, up to its cap
	// of 2 (the tree raises it to 6, levels 3 and 4 with the house's F3)
	{
		Game r;
		r.Start(content, content.Layout);
		r.Stock["coin"] = 10000000;
		Expect(!r.BotOpen("porter") && !r.BuyBot("porter") && r.Bots.empty(), "no automatons before the house's F1");
		BuildGoal(r, "house1");
		BuildGoal(r, "bot_workshop");
		Expect(r.BotCost("porter") == 120 && r.BuyBot("porter") && r.BotCost("porter") == 228 && r.BuyBot("porter") && !r.CanBuyBot("porter") && r.BotCap("porter") == 2,
			"porters: 120, 228, then the cap of 2");
		r.PerkLevel["cap_porter"] = 1;
		Expect(r.BotCap("porter") == 3 && r.BotCost("porter") == 433 && r.BuyBot("porter"), "Otro porteador: the cap 3, the third for 433");
		Expect(r.BotOpen("mason") && r.BotCost("mason") == 150 && !r.BotOpen("sawyer") && r.BotOpen("feller"), "the workshop opens the porters and the masons (150); F1 the fellers");
		BuildGoal(r, "better_saw_bench");
		Expect(r.BotOpen("sawyer") && r.BotCost("sawyer") == 800, "the improved bench opens the sawyers (800)");
		BuildGoal(r, "house2");
		Expect(r.BotOpen("feller") && r.BotCost("feller") == 1500, "the fellers (1,500)");
		r.PerkLevel["cap_feller"] = 4;
		Expect(r.BotCap("feller") == 6, "the cap at most 6");
		const HandStats s0 = r.Stats();
		Expect(Near(s0.BotBattery, 120.0f) && s0.ChargerSlots == 3 && Near(s0.BotAxe, 1.0f), "the battery: 120 s and 3 places at the charger");
		BuildGoal(r, "house3");
		const HandStats s3 = r.Stats();
		Expect(Near(s3.BotBattery, 240.0f) && s3.ChargerSlots == 6 && Near(s3.BotAxe, 4.0f), "the house's F3: 240 s, 6 places, axes x4 for the fellers");
		const float sp = r.Stats().BotSpeed;
		r.PerkLevel["bot_move"] = 5;
		Expect(Near(r.Stats().BotSpeed, sp * 1.8f), "Ruedas engrasadas: +16 % a level to their speed");
	}

	// the battery: 120 s of work, then the station's charger (15 s, 3 places; a fourth waits in the queue)
	{
		Game c;
		c.Start(content, content.Layout);
		c.LogRoutes = true;
		for (const std::string& id : { "workbench", "log_chute", "plank_chute", "bot_workshop", "house1", "better_saw_bench" }) BuildGoal(c, id);
		c.Stock["coin"] = 100000;
		c.Stock["log"] = 400;
		c.PerkLevel["cap_mason"] = 2;   // four masons at the quarry: they run out together (one bench, one sawyer)
		for (int k = 0; k < 4; ++k) c.BuyBot("mason");
		c.BuyBot("sawyer");
		int maxBusy = 0, maxQueue = 0;
		float firstCharge = -1.0f;
		bool workedAgain = false;
		for (int k = 0; k < 900; ++k)
		{
			c.Tick(0.5f);
			maxBusy = std::max(maxBusy, c.ChargersBusy());
			maxQueue = std::max(maxQueue, static_cast<int>(c.ChargeQueue.size()));
			for (const Bot& b : c.Bots) if (b.Task == BotTask::Charge && firstCharge < 0.0f) firstCharge = c.Clock;
			if (firstCharge > 0.0f && c.Clock > firstCharge + 130.0f)
				for (const Bot& b : c.Bots) workedAgain |= b.Task == BotTask::Work && b.Battery > 40.0f;   // a second round of work
		}
		Expect(firstCharge >= 120.0f && firstCharge < 200.0f, "the first charge after its 120 s of work (" + std::to_string(firstCharge) + " s)");
		Expect(maxBusy == 3 && maxQueue >= 1, "three places at the charger, a fourth in the queue (" + std::to_string(maxBusy) + " busy, queue " + std::to_string(maxQueue) + ")");
		Expect(workedAgain, "recharged, they go back to work");
		Expect(c.SawyerLogs > 0 && c.BotStones > 0, "the sawyers saw the pile's logs and the masons bring stone");
		std::printf("battery: the first charge at %.0f s; at most %d places busy and %d in the queue; %d logs sawn by the sawyers, %d stones by the masons (%d to the house)\n",
			firstCharge, maxBusy, maxQueue, c.SawyerLogs, c.BotStones, c.BotStonesFed);

		// sleeping (propuesta-casa-y-dormir.md 4.2; decisiones 2026-12-22 22-23): the bed from the start (the pallet of F0) collects the night,
		// a pot that fills with a share of every coin earned in its first cap seconds and stops there; it no longer recharges the automatons
		const Hands& hh = content.Hand;
		Game z;
		z.Start(content, content.Layout);
		Expect(z.CanSleep() && z.HasFurniture("furn_pallet") && z.FurnitureShown("furn_pallet"), "the pallet of F0: sleeping from the start");
		Expect(z.NightValue() == 0 && z.Sleep().Night == 0 && z.Day == 2 && z.Count("coin") == 0, "sleeping without earning pays nothing");
		z.Stock["plank"] = 20;
		for (int k = 0; k < 5; ++k) z.Sell();
		const long long sold = z.SoldByYou;
		Expect(sold > 0 && z.NightBase == static_cast<double>(sold), "every coin sold goes into the night's pot");
		Expect(Near(z.Stats().NightShare, hh.NightShare) && z.NightValue() == static_cast<long long>(std::floor(static_cast<double>(sold) * hh.NightShare + 1e-3)),
			"the night pays its share (" + std::to_string(z.NightValue()) + " of " + std::to_string(sold) + ")");
		for (int k = 0; k < static_cast<int>(hh.NightCap) + 5; ++k) z.Tick(1.0f);
		Expect(z.NightFull() && Near(z.NightFill(), 1.0f), "the night's time full after its cap seconds");
		const double baseAtCap = z.NightBase;
		z.Stock["plank"] = 20;
		z.Sell();
		Expect(z.NightBase == baseAtCap && z.SoldByYou > sold, "past its cap the pot stops filling (it never empties)");
		// sleeping pays it and does not recharge: a porter at work keeps its battery
		BuildGoal(z, "house1");
		BuildGoal(z, "bot_workshop");
		z.Stock["coin"] += 1000;
		z.BuyBot("porter");
		for (int k = 0; k < 30; ++k) z.Tick(1.0f);
		const float battery = z.Bots[0].Battery;
		const BotTask task = z.Bots[0].Task;
		const int coinsBefore = z.Count("coin");
		const long long night = z.NightValue();
		const DaySummary d = z.Sleep();
		Expect(night > 0 && d.Night == night && z.Count("coin") == coinsBefore + static_cast<int>(night), "sleeping pays the night (+" + std::to_string(night) + ")");
		Expect(d.Recharged == 0 && Near(z.Bots[0].Battery, battery) && z.Bots[0].Task == task, "sleeping recharges no automaton (decisiones 2026-12-22 23)");
		Expect(d.Coins == d.SoldByYou + d.SoldAlone && d.SoldByYou > 0 && d.Built.size() == 2 && d.Built[0] == "bot_workshop" && d.Built[1] == "house1", "the day's summary: who sold what, house F1 built");
		Expect(z.NightValue() == 0 && z.NightBase == 0.0 && z.Today().Coins == 0 && z.Sleep().Night == 0, "the pot is empty after the night: twice in a row pays nothing");

		// the house's furniture (propuesta-casa-y-dormir.md 4.1): bought with coins at its room's phase, its bonus, the room complete
		Game fu;
		fu.Start(content, content.Layout);
		fu.Stock["coin"] = 100000;
		Expect(!fu.RoomOpen("bedroom") && !fu.OfferFurniture("furn_chest").Affordable && !fu.BuyFurniture("furn_chest") && fu.Furniture.empty() && fu.Count("coin") == 100000,
			"no piece of a phase not built (the chest waits for F1)");
		Expect(fu.OfferFurniture("furn_chest").Gate == "house1", "the chest says it comes with F1");
		BuildGoal(fu, "house1");
		BuildGoal(fu, "bot_workshop");
		Expect(fu.HasFurniture("furn_bed_straw") && fu.FurnitureShown("furn_bed_straw") && !fu.FurnitureShown("furn_pallet"), "the straw bed comes free with F1, over the pallet");
		const HandStats f0 = fu.Stats();
		Expect(Near(f0.NightCap, hh.NightCap + 300.0f) && f0.Comfort == 2, "the straw bed: the night's cap 10 -> 15 min, comfort 2");
		Expect(fu.BuyFurniture("furn_chest") && fu.Count("coin") == 99400 && fu.Stats().Load == f0.Load + 2 && !fu.BuyFurniture("furn_chest"), "the chest: 600 coins, +2 load, bought once");
		const HandStats withShutters = fu.StatsWithFurniture("furn_shutters");
		Expect(fu.BuyFurniture("furn_shutters") && Near(fu.Stats().NightShare, withShutters.NightShare) && Near(fu.Stats().NightShare, hh.NightShare + 0.03f + 4.0f * hh.NightSharePerComfort),
			"the shutters: +3 pp of the night's share (and their comfort), as their preview said");
		Expect(!fu.RoomComplete("bedroom"), "the bedroom not complete without the rug");
		const float walk = fu.Stats().Walk;
		Expect(fu.BuyFurniture("furn_rug") && Near(fu.Stats().Walk, walk * 1.05f) && fu.RoomComplete("bedroom"), "the rug: +5 % walking; the bedroom complete");
		Expect(Near(fu.Stats().NightCap, hh.NightCap + 600.0f) && fu.Stats().Comfort == 5, "the bedroom complete: the night's cap 20 min");
		// the kitchen opens with the garden (the house's F2; its rules below); the workshop with F3: the springs and the oil can, complete +60 s
		Expect(!fu.RoomOpen("kitchen") && !fu.GardenOpen() && fu.OfferFurniture("furn_table").Gate == "house2", "the kitchen waits for F2, with the garden");
		BuildGoal(fu, "house2");
		Expect(fu.RoomOpen("kitchen") && fu.GardenOpen() && fu.HasFurniture("furn_hearth"), "the kitchen opens with the garden: the hearth free");
		BuildGoal(fu, "house3");
		const float battery3 = fu.Stats().BotBattery, speed3 = fu.Stats().BotSpeed;
		Expect(fu.HasFurniture("furn_board") && fu.BuyFurniture("furn_springs") && Near(fu.Stats().BotRecharge, 8.0f), "the springs: the automatons charge in 8 s (15 before)");
		Expect(fu.BuyFurniture("furn_oilcan") && Near(fu.Stats().BotSpeed, speed3 * 1.1f) && fu.RoomComplete("workshop") && Near(fu.Stats().BotBattery, battery3 + 60.0f),
			"the oil can: +10 % the automatons' speed; the workshop complete: +60 s of battery (" + std::to_string(fu.Stats().BotBattery) + " s)");
		// the pieces stand at their spots: inside the house's plot (12 x 10 m round its site), and the bedroom's inside its walls (8 x 6.5 m)
		{
			const int houseSite = FindSite(fu, "house_f1");
			const glm::vec2 h = houseSite >= 0 ? fu.Sites[static_cast<size_t>(houseSite)].At : glm::vec2(0.0f);
			int spots = 0;
			for (const Hands::Furniture& piece : hh.FurnitureList)
			{
				glm::vec2 at;
				float yaw = 0.0f;
				const bool has = fu.FurnitureSpot(piece.Id, at, yaw);
				const glm::vec2 local = at - h;   // (the house's frame: world yaw 0)
				spots += has;
				Expect(has && std::abs(local.x) <= 6.5f && std::abs(local.y) <= 5.0f, piece.Id + " stands at its spot inside the house's plot");
				if (piece.Room == "bedroom" || piece.Room == "corner")
					Expect(local.x > -5.5f && local.x < 2.5f && local.y > -3.0f && local.y < 3.0f, piece.Id + " stands inside the house's walls");
				if (piece.Room == "workshop") Expect(local.x > 2.5f, piece.Id + " stands in the shed of F3");
			}
			Expect(spots == static_cast<int>(hh.FurnitureList.size()) && spots == 11, "every piece has its spot (" + std::to_string(spots) + ")");
			glm::vec2 bed, pallet;
			float y0 = 0.0f, y1 = 0.0f;
			Expect(fu.FurnitureSpot("furn_bed_straw", bed, y0) && fu.FurnitureSpot("furn_pallet", pallet, y1) && glm::length(bed - fu.BedAt) < 1e-3f && glm::length(pallet - fu.BedAt) < 1e-3f,
				"the pallet and the straw bed stand at the bed");
		}

		// the trades at work: the porters take the player's logs first; a feller alone carries its own; the masons fill the house's pile
		Game w;
		w.Start(content, content.Layout);
		w.LogRoutes = true;
		for (const std::string& id : { "workbench", "log_chute", "plank_chute", "bot_workshop", "house1", "better_saw_bench" }) BuildGoal(w, id);
		int mine = -1, bots = -1;
		for (size_t i = 0; i < w.Nodes.size() && (mine < 0 || bots < 0); ++i)
		{
			std::vector<glm::vec2> way;
			if (w.Nodes[i].Element != "pine" || w.Nodes[i].Zone != "pinar" || !w.Nav->Route(w.StationAt, w.Nodes[i].At, [&](const std::string& gt) { return w.GateOpen(gt); }, way)) continue;
			StrikeResult r;
			if (mine < 0) { mine = static_cast<int>(i); w.Fell(mine, 0, r, false); }
			else { bots = static_cast<int>(i); w.Fell(bots, 0, r, true); }
		}
		w.Tick(content.Hand.FallSeconds + 0.1f);
		w.Stock["coin"] = 1000;
		w.BuyBot("porter");
		const int ml = w.Nodes[static_cast<size_t>(mine)].Lying, bl = w.Nodes[static_cast<size_t>(bots)].Lying;
		bool firstMine = false;
		for (int k = 0; k < 400 && !firstMine; ++k)
		{
			w.Tick(0.5f);
			if (w.Nodes[static_cast<size_t>(bots)].Lying < bl) break;
			firstMine = w.Nodes[static_cast<size_t>(mine)].Lying < ml;
		}
		Expect(firstMine, "the porter takes the player's logs before the feller's");
		for (int k = 0; k < 600; ++k) w.Tick(0.5f);
		Expect(w.BotCarried >= 3 && w.LyingLogs() <= 1, "the porter takes the logs down (" + std::to_string(w.BotCarried) + " carried, " + std::to_string(w.LyingLogs()) + " left lying)");

		Game f;
		f.Start(content, content.Layout);
		f.LogRoutes = true;
		for (const std::string& id : { "workbench", "log_chute", "plank_chute", "bot_workshop", "house1", "better_saw_bench", "house2" }) BuildGoal(f, id);
		f.Stock["coin"] = 10000;
		f.BuyBot("feller");
		for (int k = 0; k < 600; ++k) f.Tick(0.5f);
		Expect(f.BotFelled > 0 && f.BotCarried > 0, "a feller without porters fells and carries its own logs (" + std::to_string(f.BotFelled) + " felled, " + std::to_string(f.BotCarried) + " carried)");
		Expect(f.BotLogShare > 0.05f, "the logs felled by the feller count as the automatons' share of the wood sold");

		Game m;
		m.Start(content, content.Layout);
		m.LogRoutes = true;
		for (const std::string& id : { "workbench", "log_chute", "plank_chute", "bot_workshop", "house1", "better_saw_bench" }) BuildGoal(m, id);
		m.Stock["coin"] = 1000;
		m.BuyBot("mason");
		m.BuyBot("mason");
		const int f2 = house[1];
		for (int k = 0; k < 600; ++k) m.Tick(0.5f);
		Expect(f2 >= 0 && m.Sites[static_cast<size_t>(f2)].Target->Id == "house2" && m.MaterialNeeded(f2, "stone") < 60 && m.BotStonesFed > 0,
			"two masons bring the house's F2 its stone (" + std::to_string(f2 >= 0 ? 60 - m.MaterialNeeded(f2, "stone") : 0) + " of 60 in 5 minutes)");

		// the ways (the director 2026-12-22: they never cross the terraces' cliffs): no stretch of a way steeper than the steepest path, on the
		// real ground, sampled every half metre (the grade over a metre)
		const auto grade = [&](const std::vector<glm::vec2>& line)
		{
			float most = 0.0f;
			std::vector<float> hs;
			for (size_t i = 1; i < line.size(); ++i)
			{
				const glm::vec2 a = line[i - 1], b = line[i];
				const int n = std::max(1, static_cast<int>(std::ceil(glm::length(b - a) / 0.5f)));
				for (int k = (i == 1 ? 0 : 1); k <= n; ++k)
				{
					const glm::vec2 q = a + (b - a) * (static_cast<float>(k) / static_cast<float>(n));
					hs.push_back(IslandHeight(content.Island, q.x, q.y));
				}
			}
			for (size_t k = 2; k < hs.size(); ++k) most = std::max(most, std::fabs(hs[k] - hs[k - 2]) / 1.0f);
			return most;
		};
		float pathMost = 0.0f;
		for (const Path& p : content.Island.Paths)
		{
			std::vector<glm::vec2> line;
			for (const PathPoint& pt : p.Points) line.push_back(PlanToWorld(pt.At));
			pathMost = std::max(pathMost, grade(line));
		}
		// every target a bot may take from the station, with every gate open (the forest, the vega, the mine)
		Game all;
		all.Start(content, content.Layout);
		for (SiteInstance& st : all.Sites) { st.Built = true; st.Delivered = st.Target->Amount; }
		for (HitoInstance& hi : all.Hitos) hi.Paid = hi.Open = true;
		const auto open = [&](const std::string& gate) { return all.GateOpen(gate); };
		std::vector<std::vector<glm::vec2>> ways;
		int pines = 0, rocks = 0, unreached = 0;
		std::vector<glm::vec2> drops{ all.LogPileAt, all.BoxAt, all.PlankPileAt };
		for (const SiteInstance& st : all.Sites)
			if (st.Def->Id != "water_saw") drops.push_back(st.At);   // the water saw stands in the stream's fall: nobody walks to it
		for (const NodeInstance& n : all.Nodes)
		{
			std::vector<glm::vec2> r;
			if (!all.Nav->Route(all.StationAt, n.At, open, r)) { ++unreached; continue; }
			r.insert(r.begin(), all.StationAt);
			ways.push_back(r);
			pines += n.Zone == "pinar" && n.Rule->Plant;
			rocks += n.Zone == "cantera" && !n.Rule->Plant;
		}
		for (const glm::vec2& dp : drops)
		{
			std::vector<glm::vec2> r;
			if (all.Nav->Route(all.StationAt, dp, open, r)) { r.insert(r.begin(), all.StationAt); ways.push_back(r); }
			else { ++unreached; std::printf("  no way to (%.1f %.1f)\n", dp.x, -dp.y); }
		}
		float wayMost = 0.0f;
		size_t worst = 0;
		for (size_t i = 0; i < ways.size(); ++i) { const float g0 = grade(ways[i]); if (g0 > wayMost) { wayMost = g0; worst = i; } }
		float runMost = 0.0f;
		size_t runs = 0;
		const std::vector<glm::vec2>* runWorst = nullptr;
		for (const Game* gp : { &c, &w, &f, &m })
			for (const std::vector<glm::vec2>& r : gp->RoutesTaken) { const float g0 = grade(r); if (g0 > runMost) { runMost = g0; runWorst = &r; } ++runs; }
		if (runWorst && runMost > pathMost + 0.02f)
		{
			std::printf("  the steepest way walked:");
			for (const glm::vec2& p : *runWorst) std::printf(" (%.1f %.1f)", p.x, -p.y);
			std::printf("\n");
		}
		std::printf("ways: the steepest path %.3f; %zu ways from the station (%d pines of the pinar, %d rocks of the quarry, %d unreached) at most %.3f; %zu ways walked at most %.3f\n",
			pathMost, ways.size(), pines, rocks, unreached, wayMost, runs, runMost);
		if (wayMost > pathMost + 0.02f && !ways.empty())
		{
			std::printf("  the steepest way:");
			for (const glm::vec2& p : ways[worst]) std::printf(" (%.1f %.1f)", p.x, -p.y);
			std::printf("\n");
		}
		Expect(wayMost <= pathMost + 0.02f && runMost <= pathMost + 0.02f, "no way of the automatons is steeper than the steepest path (they never cross a cliff)");
		Expect(pines >= 16 && rocks >= 4, "the automatons reach the pinar's pines and the quarry's rocks");

		// the closed passes (Nav Route, 2026-12-22): a stretch under 30 m that the ground lets a bot walk straight across a closed pass is
		// not taken straight; every leg of the way stays off the rubble (sampled every half metre), or there is no way; open, there is
		const IslandNav& nav = *all.Nav;
		const auto closed = [](const std::string& gate) { return gate.empty(); };
		int across = 0, crossed = 0, openWays = 0;
		for (const Feature& pass : content.Island.Passes)
		{
			const glm::vec2 c = PlanToWorld(pass.At);
			for (int k = 0; k < 24; ++k)
				for (const float d : { 6.0f, 9.0f, 12.0f })
				{
					const float a0 = glm::radians(15.0f * static_cast<float>(k));
					const glm::vec2 dir(std::cos(a0), std::sin(a0)), a = c - dir * d, b = c + dir * d;
					if (glm::length(b - a) >= 30.0f || !nav.Straight(a, b)) continue;
					++across;
					std::vector<glm::vec2> r;
					if (nav.Route(a, b, open, r)) ++openWays;
					if (!nav.Route(a, b, closed, r)) continue;
					glm::vec2 at = a;
					bool near = false;
					for (const glm::vec2& p : r)
					{
						for (int s = 0; s <= 2 * static_cast<int>(glm::length(p - at)) + 1 && !near; ++s)
						{
							const glm::vec2 q = at + (p - at) * (static_cast<float>(s) / static_cast<float>(2 * static_cast<int>(glm::length(p - at)) + 1));
							near = glm::length(q - c) < 3.0f;
						}
						at = p;
					}
					if (near)
					{
						if (crossed == 0) std::printf("  across the closed pass %s: (%.1f %.1f) -> (%.1f %.1f) in %zu legs\n", pass.Id.c_str(), a.x, -a.y, b.x, -b.y, r.size());
						++crossed;
					}
				}
		}
		std::printf("closed passes: %d straight stretches across them under 30 m, %d ways over the rubble with the gates closed, %d ways with them open\n", across, crossed, openWays);
		Expect(across >= 4, "there are straight stretches across the passes to try");
		Expect(crossed == 0, "with the gates closed no way of the automatons crosses a pass's rubble (not even a straight stretch under 30 m)");
		Expect(openWays >= across / 2, "with the gates open the ways across the passes are there");
	}

	// a measure, not a check: two porters and two fellers alone for ten minutes after the house's F2 (the logs lying on the ground, on
	// average, and what reached the pile)
	{
		Game a;
		a.Start(content, content.Layout);
		for (const std::string& id : { "workbench", "log_chute", "plank_chute", "bot_workshop", "house1", "better_saw_bench", "house2" }) BuildGoal(a, id);
		a.Stock["coin"] = 100000;
		for (const char* k : { "porter", "porter", "feller", "feller" }) a.BuyBot(k);
		a.Stock["coin"] = 0;
		const long long earned0 = a.CoinsEarned;
		const double lying0 = a.LyingIntegral;
		const float clock0 = a.Clock;
		for (int k = 0; k < 1200; ++k)
		{
			a.Tick(0.5f);
			if (a.Count("log") > 0) a.Sell(0.99f, 0.99f, false);   // the player sells the pile's logs at once, as the box would
		}
		std::printf("measure: 2 porters + 2 fellers, 10 min: %d pines felled, %d logs carried, %.1f logs lying on average (%d now), %d logs at the pile\n",
			a.BotFelled, a.BotCarried, (a.LyingIntegral - lying0) / static_cast<double>(a.Clock - clock0), a.LyingLogs(), a.Count("log"));
	}

	// with nothing to do (the director 2026-12-22: the porters froze without logs to take): an automaton walks to wait by its post or the
	// station, looks again every waitLook seconds and goes back to work as soon as there is some; never frozen half-way, never in a loop
	{
		const auto reachablePine = [](Game& g)
		{
			for (size_t i = 0; i < g.Nodes.size(); ++i)
			{
				std::vector<glm::vec2> way;
				if (g.Nodes[i].Element == "pine" && g.Nodes[i].Zone == "pinar" && g.Nodes[i].State == NodeState::Standing &&
					g.Nav->Route(g.StationAt, g.Nodes[i].At, [&](const std::string& gt) { return g.GateOpen(gt); }, way)) return static_cast<int>(i);
			}
			return -1;
		};
		Game z;
		z.Start(content, content.Layout);
		for (const std::string& id : { "workbench", "log_chute", "plank_chute", "bot_workshop", "house1", "better_saw_bench" }) BuildGoal(z, id);
		z.Stock["coin"] = 1000;
		z.BuyBot("porter");
		z.Stock["coin"] = 0;
		glm::vec2 at50{ 0.0f };
		for (int k = 0; k < 120; ++k) { z.Tick(0.5f); if (k == 99) at50 = z.Bots[0].At; }
		const Bot idle = z.Bots[0];   // (a copy: as it stands after the 60 s)
		const glm::vec2 spot = z.WaitSpot(idle, 0);
		Expect(idle.Task == BotTask::Wait && glm::length(idle.At - spot) < 1.5f && glm::length(idle.At - at50) < 1e-3f,
			"a porter without logs for 60 s waits by the station, still (" + std::to_string(glm::length(idle.At - spot)) + " m from its spot, task " + std::to_string(static_cast<int>(idle.Task)) + ")");
		Expect(idle.Battery > 60.0f, "waiting still does not run the battery down (" + std::to_string(idle.Battery) + " s left)");
		const int pine = reachablePine(z);
		StrikeResult r;
		z.Fell(pine, 0, r, false);
		const int lying = z.Nodes[static_cast<size_t>(pine)].Lying;
		float took = -1.0f;
		for (int k = 0; k < 400 && took < 0.0f; ++k) { z.Tick(0.5f); if (z.Nodes[static_cast<size_t>(pine)].Lying < lying) took = 0.5f * static_cast<float>(k + 1); }
		for (int k = 0; k < 400 && z.BotCarried == 0; ++k) z.Tick(0.5f);
		Expect(took > 0.0f && z.BotCarried > 0, "then a pine felled: the porter takes its logs (the first after " + std::to_string(took) + " s) and carries them down");
		std::printf("waiting: a porter idle 60 s by the station, %.1f s of battery left; a pine felled, its first log taken %.1f s later\n", idle.Battery, took);

		// a feller with every pine down, a sawyer with no logs: they wait too, and work again when there is something
		Game f;
		f.Start(content, content.Layout);
		for (const std::string& id : { "workbench", "log_chute", "plank_chute", "bot_workshop", "house1", "better_saw_bench", "house2" }) BuildGoal(f, id);
		for (NodeInstance& n : f.Nodes) if (n.Rule->Plant) { n.State = NodeState::Stump; n.Timer = -1e6f; }
		f.Stock["coin"] = 10000;
		f.BuyBot("feller");
		f.BuyBot("sawyer");
		for (int k = 0; k < 120; ++k) f.Tick(0.5f);
		const Bot& fl = f.Bots[0];
		const Bot& sw = f.Bots[1];
		Expect(fl.Task == BotTask::Wait && glm::length(fl.At - f.WaitSpot(fl, 0)) < 1.5f, "a feller with no pine standing waits by the station");
		Expect(sw.Task == BotTask::Work && !sw.Working && sw.Battery > 60.0f, "a sawyer with no logs waits at its bench, its battery kept");
		const int back = reachablePine(f) >= 0 ? reachablePine(f) : [&] { for (size_t i = 0; i < f.Nodes.size(); ++i) if (f.Nodes[i].Zone == "pinar" && f.Nodes[i].Element == "pine") return static_cast<int>(i); return -1; }();
		f.Nodes[static_cast<size_t>(back)].State = NodeState::Standing;
		f.Nodes[static_cast<size_t>(back)].Health = f.Nodes[static_cast<size_t>(back)].Rule->Health;
		f.Stock["log"] = 3;
		for (int k = 0; k < 600 && (f.BotFelled == 0 || f.SawyerLogs < 3); ++k) f.Tick(0.5f);
		Expect(f.BotFelled == 1 && f.SawyerLogs == 3, "a pine up again: the feller fells it; logs on the pile: the sawyer saws them (" + std::to_string(f.BotFelled) + " felled, " + std::to_string(f.SawyerLogs) + " sawn)");
	}

	// one bench, one sawyer (the director 2026-12-22): its cap is fixed at 1, and Hoja afilada (once Otro aserrador) makes it saw faster; Carga
	// rapida shortens the 15 s at the chargers
	{
		Game q;
		q.Start(content, content.Layout);
		for (const std::string& id : { "workbench", "log_chute", "plank_chute", "bot_workshop", "house1", "better_saw_bench", "house3" }) BuildGoal(q, id);
		q.Stock["coin"] = 1000000;
		q.PerkLevel["saw_blade"] = 4;
		Expect(q.BotCap("sawyer") == 1 && q.BuyBot("sawyer") && !q.CanBuyBot("sawyer") && !q.BuyBot("sawyer"), "the sawyer: a cap of 1, whatever the tree");
		Expect(Near(q.Stats().BotSaw, 2.0f), "Hoja afilada: +25 % a level to the sawyer's pace (x2 at level 4)");
		Expect(Near(q.Stats().BotRecharge, 15.0f), "a charge: 15 s");
		q.PerkLevel["bot_charge"] = 2;
		Expect(Near(q.Stats().BotRecharge, 10.0f), "Carga rapida 2: 15 -> 10 s");
		q.PerkLevel.erase("bot_charge");
		Expect(q.Offer("bot_charge").Cost == 400 && q.Offer("bot_charge").Def->Levels == 8 && !q.Offer("bot_charge").Locked, "Carga rapida: 400 coins, 8 levels, with the house's F1");
		// the charge timed: an automaton out of battery at the station
		const auto chargeSeconds = [&](int level)
		{
			Game c;
			c.Start(content, content.Layout);
			BuildGoal(c, "house1");
			BuildGoal(c, "bot_workshop");
			c.Stock["coin"] = 1000;
			if (level > 0) c.PerkLevel["bot_charge"] = level;
			c.BuyBot("porter");
			c.Bots[0].Battery = 0.0f;
			float start = -1.0f;
			for (int k = 0; k < 1200; ++k)
			{
				c.Tick(0.05f);
				if (start < 0.0f && c.Bots[0].Task == BotTask::Charge) start = c.Clock;
				if (start >= 0.0f && c.Bots[0].Task != BotTask::Charge) return c.Clock - start;
			}
			return -1.0f;
		};
		const float base = chargeSeconds(0), fast = chargeSeconds(8);
		Expect(Near(base, 15.0f, 0.1f) && Near(fast, 5.0f, 0.1f), "a charge at the station takes 15 s, 5 s with Carga rapida 8 (" + std::to_string(base) + ", " + std::to_string(fast) + ")");
	}

	// the small chargers by the works (the director 2026-12-22): bought once their goal is there; a bot goes to the nearest free charger of its
	// trade; with nothing to do it waits by its post
	{
		Game p;
		p.Start(content, content.Layout);
		const int pinar = p.PostIndex("post_pinar"), quarry = p.PostIndex("post_cantera"), forest = p.PostIndex("post_bosque");
		Expect(pinar >= 0 && quarry >= 0 && forest >= 0, "three posts: the quarry, the pinar, the forest");
		p.Stock["coin"] = 1000000;
		Expect(!p.PostOpen(pinar) && !p.BuyPost(pinar), "no post before the house's F1");
		for (const std::string& id : { "workbench", "log_chute", "plank_chute", "bot_workshop", "house1", "better_saw_bench", "house2" }) BuildGoal(p, id);
		Expect(p.PostOpen(pinar) && p.PostOpen(quarry) && !p.PostOpen(forest), "F1 opens the pinar's and the quarry's; the forest's waits for hito 1");
		const int coins = p.Count("coin");
		Expect(p.BuyPost(pinar) && p.Count("coin") == coins - 4000 && !p.BuyPost(pinar), "the pinar's post: 4,000 coins, bought once");
		const auto open = [&](const std::string& gt) { return p.GateOpen(gt); };
		std::vector<glm::vec2> way;
		for (int c = 1; c < p.Chargers(); ++c)
			Expect(p.Nav->Route(p.StationAt, p.QueueSpotOf(c, 0), [&](const std::string&) { return true; }, way), "post " + p.Posts[static_cast<size_t>(c - 1)].Def->Id + " reached from the station");
		// four fellers out of battery in the pinar: three charge at its post, the fourth goes to the station
		p.PerkLevel["cap_feller"] = 2;
		int pine = -1;
		for (size_t i = 0; i < p.Nodes.size() && pine < 0; ++i)
			if (p.Nodes[i].Zone == "pinar" && p.Nav->Route(p.StationAt, p.Nodes[i].At, open, way)) pine = static_cast<int>(i);
		for (int k = 0; k < 4; ++k)
		{
			p.BuyBot("feller");
			Bot& b = p.Bots.back();
			b.At = b.Last = way.empty() ? p.Nodes[static_cast<size_t>(pine)].At : way[way.size() > 2 ? way.size() - 2 : 0];
			b.Battery = 0.05f;
		}
		std::map<size_t, int> chargedAt;   // bot -> the charger it charged at
		for (int k = 0; k < 1200 && chargedAt.size() < 4; ++k)
		{
			p.Tick(0.1f);
			for (size_t bi = 0; bi < p.Bots.size(); ++bi) if (p.Bots[bi].Task == BotTask::Charge) chargedAt.emplace(bi, p.Bots[bi].Charger);
		}
		int atPost = 0, atStation = 0;
		for (const auto& [bi, c] : chargedAt) { atPost += c == pinar + 1; atStation += c == 0; }
		Expect(atPost == 3 && atStation == 1, "four fellers out of battery in the pinar: 3 charge at its post, the 4th at the station (" + std::to_string(atPost) + ", " + std::to_string(atStation) + ")");
		Game m;
		m.Start(content, content.Layout);
		for (const std::string& id : { "workbench", "log_chute", "plank_chute", "bot_workshop", "house1" }) BuildGoal(m, id);
		m.Stock["coin"] = 100000;
		m.BuyPost(m.PostIndex("post_pinar"));
		m.BuyBot("mason");
		m.Bots[0].Battery = 30.0f;
		for (int k = 0; k < 400 && m.Bots[0].Task != BotTask::Charge; ++k) m.Tick(0.25f);
		Expect(m.Bots[0].Task == BotTask::Charge && m.Bots[0].Charger == 0, "a mason never charges at the pinar's post (its own is the quarry's)");
		m.BuyPost(m.PostIndex("post_cantera"));
		for (int k = 0; k < 400 && m.Bots[0].Task != BotTask::Work; ++k) m.Tick(0.25f);   // charged, back at the quarry's rock
		m.Bots[0].Battery = 0.01f;
		for (int k = 0; k < 400 && m.Bots[0].Task != BotTask::Charge; ++k) m.Tick(0.25f);
		Expect(m.Bots[0].Task == BotTask::Charge && m.Bots[0].Charger == m.PostIndex("post_cantera") + 1, "with the quarry's post the mason charges there");

		// a measure: two porters and two fellers for ten minutes, with and without the pinar's post
		const auto shift = [&](bool post)
		{
			Game a;
			a.Start(content, content.Layout);
			for (const std::string& id : { "workbench", "log_chute", "plank_chute", "bot_workshop", "house1", "better_saw_bench", "house2" }) BuildGoal(a, id);
			a.Stock["coin"] = 100000;
			if (post) a.BuyPost(a.PostIndex("post_pinar"));
			for (const char* k : { "porter", "porter", "feller", "feller" }) a.BuyBot(k);
			a.Stock["coin"] = 0;
			int charges = 0;
			for (int k = 0; k < 1200; ++k)
			{
				const int before = static_cast<int>(std::count_if(a.Bots.begin(), a.Bots.end(), [](const Bot& b) { return b.Task == BotTask::Charge; }));
				a.Tick(0.5f);
				const int after = static_cast<int>(std::count_if(a.Bots.begin(), a.Bots.end(), [](const Bot& b) { return b.Task == BotTask::Charge; }));
				charges += std::max(0, after - before);
				if (a.Count("log") > 0) a.Sell(0.99f, 0.99f, false);
			}
			std::printf("measure: 2 porters + 2 fellers, 10 min, %s: %d pines felled, %d logs carried, %d charges\n", post ? "with the pinar's post" : "station only", a.BotFelled, a.BotCarried, charges);
			return a.BotCarried;
		};
		const int without = shift(false), with = shift(true);
		Expect(with > without, "the pinar's post: more logs carried in ten minutes (" + std::to_string(without) + " -> " + std::to_string(with) + ")");
	}

	// the water saw's big wheel (economia-progresion-v3.md 6): 75 K for level 1, a log more every 3 s each level
	{
		Game ws;
		ws.Start(content, content.Layout);
		Expect(ws.AutoLevelCost("water_saw") == 75000.0 && !ws.CanUpgradeAuto("water_saw"), "level 1: 75 K, once the saw is built");
		BuildGoal(ws, "water_saw");
		ws.Stock["coin"] = 75000;
		Expect(ws.UpgradeAuto("water_saw") && ws.AutoLevelOf("water_saw") == 1 && ws.AutoLevelCost("water_saw") == std::round(30000.0 * 2.5 * 2.5) && Near(ws.AutoPerMinute("water_saw"), 40.0f),
			"level 1 bought: 40 logs a minute; level 2 for 188 K");
		ws.Stock["log"] = 10;
		ws.Tick(3.05f);
		Expect(ws.Count("log") == 8 && ws.Count("plank") == 8, "two logs in 3 s at level 1");
	}

	{
		// the garden of the vega and the kitchen (economia-progresion-v3.md 7.2; decisiones 2026-12-22 2, 3, 12; hands.json garden)
		const Hands::GardenDef& gd = content.Hand.Garden;
		Game g;
		g.Start(content, content.Layout);
		g.Stock["coin"] = 100000;
		Expect(g.Beds.size() == 4 && !g.GardenOpen() && !g.UseBed(0) && !g.RoomOpen("kitchen") && g.BedsOwned() == 0, "four beds in the vega, closed before F2 (and the kitchen too)");
		BuildGoal(g, "house1");
		BuildGoal(g, "bot_workshop");
		BuildGoal(g, "house2");
		Expect(g.GardenOpen() && g.BedUsable(0) && g.RoomOpen("kitchen") && g.HasFurniture("furn_hearth"), "the house's F2 opens the garden and the kitchen with its hearth");
		// the first bed free: taken and sown at one press, with its crop (tomato, potato, bean in turn)
		Expect(g.BedCost() == 0.0 && g.UseBed(0) && g.Beds[0].Owned && g.Beds[0].Crop == "veg_tomato" && g.Count("coin") == 100000 && g.StateOf(0) == BedState::Growing && g.StageOf(0) == 0,
			"the first bed is free: taken and sown with a tomato, a sprout");
		const Hands::Crop* tomato = gd.Find("veg_tomato");
		Expect(tomato && Near(tomato->GrowSeconds, 90.0f) && tomato->Yield == 3 && content.Econ.SalePrices.at("veg_tomato") == 120, "a crop: 3 pieces of 120 coins every 90 s");
		g.Tick(31.0f);
		Expect(g.StageOf(0) == 1 && g.StateOf(0) == BedState::Growing && Near(g.BedLeft(0), 59.0f, 0.01f) && !g.UseBed(0), "a third of its time: the bush, 59 s left, nothing to harvest");
		for (int k = 0; k < 60; ++k) g.Tick(1.0f);
		Expect(g.StateOf(0) == BedState::Ripe && g.StageOf(0) == 2 && g.Beds[0].Ready == 3, "90 s: ripe, its 3 tomatoes waiting");
		// harvested into the arms by weight; what does not fit waits on the bed
		g.Me().CarriedLogs = 2;   // the load full (2 logs of weight 3)
		Expect(!g.CanHarvest(0) && !g.UseBed(0), "a full load harvests nothing");
		g.Me().CarriedLogs = 1;
		Expect(g.Harvest(0) == 3 && g.Me().Carried["veg_tomato"] == 3 && g.StateOf(0) == BedState::Empty && g.Harvested == 3, "three tomatoes into the arms beside a log; the bed bare");
		g.Me().CarriedLogs = 0;
		// sold at its price, at the box and at a stall (what is carried)
		{
			Game box = g;
			const auto [res, n] = box.SaleLot();
			Expect(res == "veg_tomato" && n == 3 && box.SaleCoins() == 360 && box.SaleCoins(true) == 360, "the box and the stalls sell the 3 tomatoes for 360");
			const int before = box.Count("coin");
			box.Sell();
			Expect(box.Count("coin") == before + 360 && box.Me().Carried.count("veg_tomato") == 0 && box.SoldByYou == 360, "sold: +360 coins, by you");
			// kept: dropped on a pile it goes to the stock under its id, and the box does not sell it from there
			box.Me().Carried["veg_bean"] = 2;
			box.Drop();
			box.Stock["plank"] = 0;
			box.Stock["stone"] = 0;
			Expect(box.Count("veg_bean") == 2 && box.Available("veg_bean") == 2 && !box.CanSell(), "a crop kept in the stock (for the orders) is not sold by the box");
		}
		// the other beds on the key curve, sown with their own crop; R changes it
		Expect(g.BedCost() == 1500.0 && g.BuyBed(1) && g.Count("coin") == 98500 && g.StateOf(1) == BedState::Empty && g.BedCost() == 2500.0, "the second bed: 1.5 K coins (the third 2.5 K)");
		g.CycleChoice(1);
		Expect(g.Beds[1].Choice == "veg_bean" && g.UseBed(1) && g.Beds[1].Crop == "veg_bean", "R changes the crop: a bean sown in the potato's bed");
		g.Stock["coin"] = 2000;
		Expect(!g.CanBuyBed(2) && !g.UseBed(2), "the third bed waits for its 2.5 K coins");
		g.Stock["coin"] = 100000;
		Expect(g.BuyBed(2) && g.BuyBed(3) && g.BedCost() < 0.0 && g.Count("coin") == 100000 - 7500, "the third and fourth beds: 2.5 K and 5 K; none left");
		// eating: +30 % for 120 s, from the arms first; the same again renews the seconds, never adds; it wears off
		const HandStats before = g.Stats();
		Expect(g.EatChoice() == "veg_tomato" && g.Eat("veg_tomato") && g.Me().Carried["veg_tomato"] == 2, "Q eats a tomato from the arms");
		const HandStats fed = g.Stats();
		Expect(Near(fed.Walk, before.Walk * 1.3f) && Near(fed.Run, before.Run * 1.3f) && Near(fed.Carry, before.Carry * 1.3f) && Near(fed.Damage, before.Damage),
			"the tomato: +30 % walking, running and carrying");
		Expect(g.Me().Buffs.count("walk") && Near(g.Me().Buffs["walk"].Left, 120.0f) && Near(g.Me().Buffs["walk"].Power, 0.3f), "for 120 s");
		for (int k = 0; k < 60; ++k) g.Tick(1.0f);
		Expect(Near(g.Me().Buffs["walk"].Left, 60.0f) && g.CanEat("veg_tomato") && g.Eat("veg_tomato"), "a minute on: another tomato");
		Expect(Near(g.Me().Buffs["walk"].Left, 120.0f) && Near(g.Me().Buffs["walk"].Power, 0.3f) && Near(g.Stats().Walk, before.Walk * 1.3f), "the same food renews its 120 s and does not add up");
		for (int k = 0; k < 121; ++k) g.Tick(1.0f);
		Expect(g.Me().Buffs.empty() && Near(g.Stats().Walk, before.Walk), "past its 120 s it wears off");
		// the potato on the load (over the whole load) and the bean on the damage; the three add up; from the stock when the arms have none
		g.Stock["veg_potato"] = 1;
		g.Stock["veg_bean"] = 1;
		Expect(g.Eat("veg_potato") && g.Count("veg_potato") == 0 && g.Stats().Load == static_cast<int>(std::lround(before.Load * 1.3f)), "the potato from the stock: the load 6 -> 8");
		Expect(g.Eat("veg_bean") && Near(g.Stats().Damage, before.Damage * 1.3f) && g.Stats().Load > before.Load, "the bean: +30 % damage, with the potato's load");
		Expect(g.EatChoice() == "veg_tomato", "Q picks the food whose stat has the fewest seconds left (the tomato's: none)");
		// the kitchen: the hearth cooks one of each crop at hand (two different at least) into a dish, +50 % for 300 s on each of its stats
		Game k;
		k.Start(content, content.Layout);
		BuildGoal(k, "house1");
		BuildGoal(k, "bot_workshop");
		BuildGoal(k, "house2");
		k.Me().Carried["veg_tomato"] = 2;
		Expect(!k.CanCook() && !k.Cook(), "one kind of crop: no dish");
		k.Stock["veg_bean"] = 1;
		Expect(k.CanCook() && k.Cook() && k.Me().Carried["veg_tomato"] == 1 && k.Count("veg_bean") == 0 && k.Cooked == 1, "a tomato and a bean: a dish");
		Expect(Near(k.BuffOn("walk"), gd.DishPower) && Near(k.BuffOn("damage"), gd.DishPower) && Near(k.Me().Buffs["walk"].Left, 300.0f) && k.BuffOn("load") == 0.0f,
			"the dish: +50 % walking and damage for 300 s");
		Expect(!k.CanEat("veg_tomato") && !k.Eat("veg_tomato") && k.Me().Carried["veg_tomato"] == 1, "a raw tomato never shortens the dish: not eaten");
		// the table +10 points to every food, the jars +60 coins a crop, the kitchen complete +300 s a dish
		k.Stock["coin"] = 20000;
		Expect(Near(k.FoodBuff("veg_potato").Power, 0.3f) && k.BuyFurniture("furn_table") && Near(k.FoodBuff("veg_potato").Power, 0.4f), "the table: a food +30 % -> +40 %");
		const double plain = k.UnitPrice("veg_tomato", k.Stats());
		Expect(Near(static_cast<float>(plain), 120.0f) && k.BuyFurniture("furn_jars") && Near(static_cast<float>(k.UnitPrice("veg_tomato", k.Stats())), 180.0f) &&
			Near(static_cast<float>(k.UnitPrice("plank", k.Stats())), 15.0f), "the jars: a crop sold 120 -> 180 coins (a plank as it was)");
		Expect(k.RoomComplete("kitchen") && Near(k.Stats().DishSeconds, 600.0f), "the kitchen complete: a dish lasts 600 s");
		k.Me().Carried["veg_tomato"] = 1;
		k.Me().Carried["veg_potato"] = 1;
		Expect(k.Cook() && Near(k.Me().Buffs["load"].Left, 600.0f) && Near(k.BuffOn("load"), 0.6f) && Near(k.Me().Buffs["walk"].Left, 600.0f), "a dish now: +60 % for 600 s");
		const int sale = k.SaleCoins();
		k.Me().Carried["veg_bean"] = 3;
		Expect(sale == 0 && k.SaleCoins() == 540, "3 beans sold with the jars: 540");
		// the room left for later: a gardener trade and the hydroponics, data only
		Expect(gd.Automation.size() == 1 && gd.Automation[0].After == "house5" && gd.Gardener == "gardener", "the automation of the garden: a gardener, and room for the hydroponics (F5)");
		std::printf("garden: %zu beds (%.0f, %.0f, %.0f, %.0f coins), crops of %d coins every %.0f s; food +%.0f %% for %.0f s, a dish +%.0f %% for %.0f s\n", g.Beds.size(),
			gd.BedCosts[0], gd.BedCosts[1], gd.BedCosts[2], gd.BedCosts[3], content.Econ.SalePrices.at("veg_tomato"), tomato ? tomato->GrowSeconds : 0.0f,
			100.0f * (tomato ? tomato->Power : 0.0f), tomato ? tomato->Seconds : 0.0f, 100.0f * gd.DishPower, gd.DishSeconds);
	}

	{
		// the sound effects (un día de jugo, Sfx.h): every id synthesizes a short clip, never clipping, and the same samples every time
		for (const std::string& id : Sfx::Ids())
		{
			const auto a = Sfx::Make(id), b = Sfx::Make(id);
			Expect(a && b && a->Frames() > 0 && a->Duration() <= 1.5f && a->Peak() <= 0.951f && a->Rms() > 0.01f, "sfx " + id + ": a short clip, peak <= 0.95, audible");
			Expect(a && b && a->Samples() == b->Samples(), "sfx " + id + ": deterministic");
		}
		Expect(Sfx::Make("nope") == nullptr, "sfx: an unknown id gives nothing");
	}

	if (g_Failures == 0)
	{
		std::printf("OK (0 failures)\n");
		return 0;
	}
	std::printf("FAILED (%d failures)\n", g_Failures);
	return 1;
}
