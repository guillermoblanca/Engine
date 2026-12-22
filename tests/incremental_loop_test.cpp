// La isla que se hace sola (branch `incremental`): the loop played by a script, without a window, on the real content (economia-progresion-v3.md,
// approved 2026-12-22). First the rules on fresh games: the strike model and the tool multipliers by material (any tool strikes anything, the
// better one gives more), the damage left over (more stones and logs), the upgrade tree of 13 branches (its costs, its multiplying stats, its
// level II behind hito 1 until the house phases, the caps' levels behind afterLevels), the luck (fortune, golden, the lucky sale), the
// regrowth of the pine in 60 s, the chain felling and the beat as base mechanics, the chute, the mill's recipes and the water saw, the tool
// slots. Then a bot plays the first hour as v3's model does (curva_v3.py): it does what pays most, pays the next key purchase as soon as it
// can, and spends on the tree and the generators only up to 15 % of that purchase each and 60 % in all between two of them (but buys the
// upgrade the steps list asks for); it prints the minute of every key purchase beside the v3 table and the share of the coins the generators
// made. Then hito 1, the forest and the flume: until the flume it fells where more logs a second reach the mill (the ledge with its chute or
// the forest carried down the climb), as the model's player does what pays most.
//
//     GBRenderTests incremental_loop [content dir]
#include "Game.h"
#include "IncrementalData.h"
#include "IslandShape.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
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

	void OpenHito(Game& g, const std::string& id)
	{
		const int h = g.HitoIndex(id);
		if (h >= 0) g.Hitos[static_cast<size_t>(h)].Paid = g.Hitos[static_cast<size_t>(h)].Open = true;
	}

	// A player by script: fills the arms with logs on the pine ledge, carries them home (or drops them down the chute), and at home cuts,
	// planes, sells and buys. The walking time follows its speeds (running when empty-handed, as v3's model); its rolls (criticals, luck, the
	// chain, the lucky sales) come from a seeded generator, so the run is the same every time.
	struct Player
	{
		Game& G;
		const Content& C;
		std::mt19937 Rng{ 5 };
		float Trip = 35.0f;   // metres from the ledge to the house
		float WalkSeconds = 0.0f, WaitSeconds = 0.0f;
		int Felled = 0, Trips = 0;
		float FirstSale = -1.0f, FirstPerk = -1.0f;
		int Chute = -1;      // the log chute's site, once built the logs roll down
		int Chuted = 0;
		std::string Zone = "pinar";   // where it fells: the pine ledge; after hito 1 the forest
		int FlumeSite = -1;
		float MouthTrip = 8.0f;   // metres between the forest's pines and the flume's mouth
		int Flumed = 0;

		float Roll() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(Rng); }
		bool Mine(const NodeInstance& n) const { return n.Zone == Zone && n.Rule->Plant; }

		// The logs a second felling in `zone` brings to the mill, as the bot plays it (v3's model: the player fells where it pays most): an
		// armful takes the felling of its pines and the walk, up empty and down loaded; with the zone's chute, four armfuls go down it before
		// walking down empty-handed; with the flume, the short walk to its mouth. Capped by the zone's regrowth (its trees x logs / cycle).
		float ZoneRate(const std::string& zone, float trip, bool chute, bool flume, float mouthTrip) const
		{
			const HandStats s = G.Stats();
			int trees = 0;
			float health = 0.0f, logs = 0.0f, cycle = 0.0f;
			for (const NodeInstance& n : G.Nodes)
			{
				if (n.Zone != zone || !n.Rule->Plant || !G.ZoneOpen(n.Zone)) continue;
				const auto y = n.Rule->Yield.find(C.Hand.CutResource);
				const float whole = std::floor(s.On(n.Rule->Material) / n.Rule->Health + 1e-4f);
				const int extra = n.Rule->OverflowPer > 0 ? std::clamp(static_cast<int>(whole - 1.0f) * n.Rule->OverflowPer, 0, n.Rule->OverflowMax) : 0;
				++trees;
				health += n.Rule->Health;
				logs += static_cast<float>((y == n.Rule->Yield.end() ? 0 : y->second) + extra);
				cycle += n.Rule->RegrowSeconds + C.Hand.FallSeconds;
			}
			if (trees == 0) return 0.0f;
			health /= static_cast<float>(trees);
			const float perTree = logs / static_cast<float>(trees);
			const float fell = static_cast<float>(G.StrikesFor(health, s, "wood")) * s.Interval + C.Hand.FallSeconds;
			const float armful = static_cast<float>(s.CarryLog), felling = armful / perTree * fell;
			float seconds = 0.0f;
			if (flume) seconds = felling + mouthTrip / s.Carry + mouthTrip / s.Run;
			else if (chute) seconds = felling + 2.0f * trip / s.Run / 4.0f;
			else seconds = felling + trip / s.Run + trip / s.Carry;
			return std::min(armful / seconds, logs / (cycle / static_cast<float>(trees)));
		}

		// logs per strike, with the best tool for wood in hand
		int Pick() const
		{
			int best = -1;
			float bestRate = 0.0f;
			for (size_t i = 0; i < G.Nodes.size(); ++i)
			{
				const NodeInstance& n = G.Nodes[i];
				if (!Mine(n) || !G.CanStrike(static_cast<int>(i))) continue;
				const auto logs = n.Rule->Yield.find(C.Hand.CutResource);
				const float rate = static_cast<float>(logs == n.Rule->Yield.end() ? 0 : logs->second) / static_cast<float>(G.StrikesLeft(n));
				if (rate > bestRate + 1e-4f) { bestRate = rate; best = static_cast<int>(i); }
			}
			return best;
		}

		void Strike(int n)
		{
			LuckRolls luck;
			luck.Fortune = Roll();
			luck.Golden = Roll();
			G.Strike(n, Roll(), 1.0f, Roll(), luck);
			G.Tick(G.Stats().Interval);
		}

		// Up to the ledge, fill the arms (logs left lying first, then felling), back down.
		void FetchLogs()
		{
			G.Select(G.BestTool("wood"));   // a saw just made is the active tool: back to the axe to fell
			const float up = Trip / G.Stats().Run;
			G.Tick(up);
			WalkSeconds += up;
			// with the chute: four armfuls go down it before walking down empty-handed
			const bool chute = Chute >= 0 && G.Sites[static_cast<size_t>(Chute)].Built;
			for (int load = 0; load < (chute ? 4 : 1); ++load)
			{
				FillArms();
				if (chute && G.CanChute(Chute)) Chuted += G.Chute(Chute);
			}
			const float down = Trip / (G.CarriedLogs > 0 ? G.Stats().Carry : G.Stats().Run);
			G.Tick(down);
			WalkSeconds += down;
			++Trips;
		}

		// In the forest with the flume: from the pines to its mouth and back, the logs float down alone.
		void FetchToFlume()
		{
			G.Select(G.BestTool("wood"));
			FillArms();
			const float there = MouthTrip / (G.CarriedLogs > 0 ? G.Stats().Carry : G.Stats().Run);
			G.Tick(there);
			WalkSeconds += there;
			if (G.CanFlume(FlumeSite)) Flumed += G.Flume(FlumeSite);
			const float back = MouthTrip / G.Stats().Run;
			G.Tick(back);
			WalkSeconds += back;
			++Trips;
		}

		void FillArms()
		{
			while (G.CarriedLogs < G.Stats().CarryLog && G.Clock < 7200.0f)
			{
				bool picked = false;
				for (size_t i = 0; i < G.Nodes.size() && G.CarriedLogs < G.Stats().CarryLog; ++i)
					if (Mine(G.Nodes[i]) && G.CanPickUp(static_cast<int>(i)))
					{
						G.PickUp(static_cast<int>(i));
						picked = true;
					}
				if (G.CarriedLogs >= G.Stats().CarryLog) break;
				const int n = Pick();
				if (n < 0)
				{
					if (picked || G.CarriedLogs > 0) break;   // carry down what there is
					G.Tick(2.0f);
					WaitSeconds += 2.0f;
					continue;
				}
				while (G.CanStrike(n)) Strike(n);
				G.Tick(C.Hand.FallSeconds + 0.01f);
				++Felled;
			}
		}

		// The opening: to the boulder nearest the box, strike until the load is full, back to the box and sell.
		int Rock = -1;
		float RockTrip = 15.0f;
		void StoneRun()
		{
			if (Rock < 0) { G.Tick(1.0f); return; }
			const float there = RockTrip / G.Stats().Run;
			G.Tick(there);
			WalkSeconds += there;
			while (G.CanStrike(Rock)) Strike(Rock);
			const float back = RockTrip / (G.Carrying() ? G.Stats().Carry : G.Stats().Run);
			G.Tick(back);
			WalkSeconds += back;
			++Trips;
			SellAll();
		}

		void SellAll()
		{
			while (G.CanSell())
			{
				G.Sell(Roll(), Roll());
				if (FirstSale < 0.0f) FirstSale = G.Clock;
			}
		}
	};
}

int GBTest_incremental_loop(int argc, char** argv)
{
	const std::string dir = argc > 1 ? argv[1] : DefaultContentDir();
	Content content;
	if (const std::string error = content.Load(dir); !error.empty())
	{
		std::printf("FAIL: the content does not load: %s\n", error.c_str());
		return 1;
	}
	Game g;
	g.Start(content, content.Layout);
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
	Expect(workbench == 0 && chute == 1 && better == 2 && planer == 3 && waterSaw == 4 && flume == 5 && g.Sites.size() == 6,
		"the sites in v3's order: workbench, log chute (T1), improved bench, planer, water saw, and the log flume after hito 1");
	if (workbench < 0 || better < 0 || chute < 0 || planer < 0 || waterSaw < 0 || flume < 0) { std::printf("FAILED (%d failures)\n", g_Failures); return 1; }
	for (const SiteInstance& s : g.Sites) Expect(s.Target->Resource == "coin", s.Target->Id + " is paid in coins (one coin for everything)");

	// the strike model and the tools by material (economia-progresion-v3.md 3)
	{
		Game p;
		p.Start(content, content.Layout);
		const HandStats s0 = p.Stats();
		Expect(p.StrikesToFell("pine", s0) == 8 && p.StrikesToFell("pine_big", s0) == 25 && p.StrikesToFell("stone_rock", s0) == 6, "by hand: 8 strikes a pine, 25 a big one, 6 a stone");
		Expect(Near(s0.Interval, 0.45f) && s0.Load == 6 && s0.CarryLog == 2 && Near(s0.Walk, 3.4f) && Near(s0.Run, 6.2f) && Near(s0.Carry, 3.2f),
			"a strike every 0.45 s, a load of 6 (two logs), 3.4 m/s walking, 6.2 running, 3.2 carrying");
		const HandStats axe = p.StatsFor("axe"), saw = p.StatsFor("hand_saw"), cross = p.StatsFor("crosscut_saw");
		Expect(p.StrikesToFell("pine", axe) == 2 && p.StrikesToFell("stone_rock", axe) == 4, "the axe: x4 on wood (a pine in 2), x1.5 on stone (a stone in 4)");
		Expect(p.StrikesToFell("pine", saw) == 4 && p.StrikesToFell("pine", cross) == 1 && Near(cross.Interval, 0.25f), "the hand saw x2 on wood; the crosscut saw x10, a strike every 0.25 s");
		Expect(p.BestTool("wood") == "hands", "with only the hand, the hand is the best tool");
		// the tree: every node counts whatever the tool; damage, speed and walking multiply between nodes
		Expect(p.Offer("dmg_arm").Cost == 10 && p.Offer("spd_swing").Cost == 15 && p.Offer("crit_eye").Cost == 20 && p.Offer("sale_haggle").Cost == 20, "level I costs as listed");
		Expect(!p.Offer("dmg_arm").Affordable && !p.Offer("dmg_arm").Locked, "no coins at the start; the base nodes are open");
		Expect(Near(p.StatsWith("dmg_arm", 10).Damage, 2.0f) && p.StrikesToFell("pine", p.StatsWith("dmg_arm", 10)) == 4, "Brazo fuerte X: x2 damage, a pine in 4 by hand");
		p.PerkLevel["dmg_arm"] = 25;
		p.PerkLevel["dmg_edge"] = 10;
		Expect(Near(p.Stats().Damage, 12.25f), "Brazo fuerte 25 and Filo de la casa 10 multiply: x3.5 x3.5 = 12.25");
		p.PerkLevel["spd_swing"] = 20;
		p.PerkLevel["spd_rhythm"] = 10;
		Expect(Near(p.Stats().Interval, 0.45f / 3.2f), "the two speed nodes: 0.45 -> 0.14 s a strike");
		p.PerkLevel["move_step"] = 20;
		p.PerkLevel["move_stride"] = 10;
		Expect(Near(p.Stats().Run, 6.2f * 1.6f * 1.4f, 0.01f), "the two walking nodes: running 6.2 -> 13.9 m/s");
		p.PerkLevel["inv_strap"] = 10;
		p.PerkLevel["inv_basket"] = 5;
		p.PerkLevel["carry_back"] = 15;
		Expect(p.Stats().Load == 31 && p.Stats().CarryLog == 10 && Near(p.Stats().Carry, 3.2f * 1.9f, 0.01f), "the load 6 -> 31 (10 logs); with a load 3.2 -> 6.1 m/s");
		p.PerkLevel["carry_free"] = 1;
		Expect(p.Stats().Carry >= p.Stats().Walk, "Manos rapidas: a load does not slow");
		std::printf("the tree bought: damage %.2f, a strike every %.3f s, running %.1f m/s, load %d\n", p.Stats().Damage, p.Stats().Interval, p.Stats().Run, p.Stats().Load);
		// the damage left over: two stones from one strike on the boulder, two more logs from a pine felled with lots to spare
		const int rock = FindNode(p, "stone_rock");
		const StrikeResult rs = p.Strike(rock, 0.99f);
		Expect(rs.Finished && p.Carried["stone"] == 2 && rs.Overflow == 1, "a strike of 12.25 on a stone of 6: two stones (continuous overflow)");
		p.Carried.clear();
		p.Owned.insert("axe");
		p.ToolId = "axe";
		const int pine = FindNode(p, "pine");
		const StrikeResult ps = p.Strike(pine, 0.99f);
		Expect(ps.Finished && ps.Overflow == 2 && p.Nodes[static_cast<size_t>(pine)].Lying == 4, "an axe strike of 49 on a pine of 8: +2 logs (the cap), 4 lying");
	}

	// the tree's gates: level II behind its base node and hito 1 (house F2 later), the caps' levels 3 and 4 behind hito 1 (house F3 later)
	{
		Game p;
		p.Start(content, content.Layout);
		p.Stock["coin"] = 10000000;
		const PerkOffer edge0 = p.Offer("dmg_edge");
		Expect(edge0.Locked && edge0.NeedsParent, "Filo de la casa waits for Brazo fuerte X");
		p.PerkLevel["dmg_arm"] = 10;
		const PerkOffer edge1 = p.Offer("dmg_edge");
		Expect(edge1.Locked && !edge1.NeedsParent && edge1.Gate == "hito1", "then for hito 1 (the house phase F2 is not in the game yet)");
		OpenHito(p, "hito1");
		Expect(p.Buy("dmg_edge"), "with hito 1 open it can be bought");
		Expect(p.Offer("bot_move").Locked && p.Offer("bot_move").Gate == "better_saw_bench" && p.Offer("cap_mason").Locked, "the automatons' nodes wait for the improved bench");
		Game q;
		q.Start(content, content.Layout);
		q.Stock["coin"] = 10000000;
		BuildGoal(q, "better_saw_bench");
		Expect(q.Buy("cap_mason") && q.Buy("cap_mason") && !q.Buy("cap_mason") && q.Offer("cap_mason").Gate == "hito1", "Otro cantero: levels 1 and 2, then 3 waits for hito 1 (afterLevels)");
		Expect(q.Stats().CapMason == 4 && q.Stats().CapPorter == 2, "the caps: 2 and the tree's levels");
		const int c0 = q.Offer("dmg_arm").Cost;
		Expect(q.Buy("dmg_arm") && q.Offer("dmg_arm").Cost == static_cast<int>(std::lround(10 * 1.22)) && c0 == 10, "each level costs its growth times the last (10, 12)");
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
		s.PerkLevel["sale_lucky"] = 20;
		s.PerkLevel["sale_jackpot"] = 10;
		s.Sell(0.5f, 0.6f);
		Expect(s.LastSale.Count == 10 && s.LastSale.Jackpot == 1 && s.LastSale.Lucky == 2 && s.LastSale.Coins == 15 * (7 + 2 * 2 + 10) && s.Count("plank") == 0,
			"a lucky lot: 1 plank at x10, 2 at x2 (the expected count rounded by the roll)");
		s.Stock["plank"] = 10;
		s.Sell();
		Expect(s.LastSale.Lucky == 0 && s.LastSale.Jackpot == 0 && s.LastSale.Coins == 150, "without the rolls, no luck");
		s.PerkLevel["sale_haggle"] = 30;
		s.PerkLevel["sale_brand"] = 10;
		s.Stock["plank"] = 1;
		Expect(s.SaleCoins() == static_cast<int>(std::lround(15 * 2.5 * 2.5)), "Regateo 30 and Marca 10 multiply: a plank 15 -> 94");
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
		Expect(a.Nodes[static_cast<size_t>(pine)].State == NodeState::Standing && Near(a.Nodes[static_cast<size_t>(pine)].Health, 8.0f), "it stands again 60 s after the stump");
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
		m.CarriedLogs = 1;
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
		m.CarriedLogs = 3;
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
		Expect(t.CraftableAt(workbench) == "axe" && t.Craft("axe", workbench) && t.ToolId == "axe" && t.Count("coin") == 0, "the axe: 120 coins at the workbench, the active tool");
		Expect(t.Slots() == std::vector<std::string>{ "hands", "axe" } && t.SelectSlot(0) && t.ToolId == "hands" && !t.SelectSlot(2), "slots: hand 1, axe 2");
		t.CycleTool(1);
		Expect(t.ToolId == "axe", "the wheel: the next slot");
		BuildGoal(t, "better_saw_bench");
		t.Stock["coin"] = 5000;
		Expect(t.CraftableAt(better) == "hand_saw" && t.Craft("hand_saw", better) && t.BestTool("wood") == "axe", "the hand saw at the improved bench (5 K); the axe stays the best for felling");
		t.Stock["coin"] = 1000000;
		Expect(t.CraftableAt(better).empty(), "no crosscut saw before the flume");
		BuildGoal(t, "log_flume");
		Expect(t.CraftableAt(better) == "crosscut_saw" && t.Craft("crosscut_saw", better) && t.BestTool("wood") == "crosscut_saw", "the crosscut saw after the flume (800 K)");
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
		Expect(sawStrikes == 3 && t.CarriedPlanks == 5 && t.Nodes[static_cast<size_t>(fresh)].State == NodeState::Stump, "the hand saw: a log in 3 strikes, 5 planks in the arms");
	}

	// the generators: bought again and again, they make coins alone and show automatons
	{
		Game r;
		r.Start(content, content.Layout);
		r.Stock["coin"] = 100000;
		Expect(!r.GenOpen("automaton") && !r.BuyGen("automaton"), "no automatons before the improved bench");
		BuildGoal(r, "better_saw_bench");
		const double c0 = r.GenCost("automaton");
		Expect(r.BuyGen("automaton") && r.GenCost("automaton") == std::ceil(c0 * content.Econ.GenGrowth), "each one costs growth times the last");
		const int earned0 = r.CoinsEarned;
		for (int i = 0; i < 600; ++i) r.Tick(0.1f);
		Expect(r.CoinsEarned - earned0 >= 47 && r.CoinsEarned - earned0 <= 49 && r.GenEarned == r.CoinsEarned - earned0, "one automaton: 0.8 coins a second");
		Expect(static_cast<int>(r.Bots.size()) == 1, "and its automaton walks on the island");
		const float s0 = r.Stats().BotSpeed;
		r.PerkLevel["bot_move"] = 5;
		Expect(Near(r.Stats().BotSpeed, s0 * 1.4f), "Ruedas engrasadas: +8 % a level to the automatons' speed");
	}

	// ---- the first hour, played as v3's model plays it
	const IslandDesc& is = content.Island;
	glm::vec2 home{ 0.0f };
	for (const Placement& p : content.Layout) if (p.Element == "workbench") home = WorldToPlan(p.X, p.Z);
	const Zone* z2 = is.FindZone("pinar");
	Player bot{ g, content };
	bot.Chute = chute;
	bot.Trip = z2 ? glm::length(z2->Center - home) * 1.2f : 40.0f;   // straight line x1.2: the path winds
	{
		glm::vec2 box{ 0.0f };
		for (const Placement& p : content.Layout) if (p.Element == content.Econ.SaleElement) box = { p.X, p.Z };
		float best = 1e9f;
		for (size_t i = 0; i < g.Nodes.size(); ++i)
			if (g.Nodes[i].Element == "stone_rock" && g.ZoneOpen(g.Nodes[i].Zone) && glm::length(g.Nodes[i].At - box) < best)
			{
				best = glm::length(g.Nodes[i].At - box);
				bot.Rock = static_cast<int>(i);
			}
		bot.RockTrip = best * 1.2f;
	}
	std::printf("trips: %.0f m from the ledge to the workbench, %.0f m from the boulder to the box\n", bot.Trip, bot.RockTrip);

	// the key purchases in order (economy.json keyCurve, the reserved ones left out), their minute and the v3 model's (economia-progresion-v3.md 1)
	struct Key { std::string Id; double Coins = 0.0; float At = -1.0f; float Model = 0.0f; };
	const std::map<std::string, float> model{ { "workbench", 1.6f }, { "axe", 2.9f }, { "log_chute", 6.2f }, { "better_saw_bench", 13.9f }, { "hand_saw", 16.7f },
		{ "planer", 23.6f }, { "water_saw", 27.9f }, { "hito1", 36.7f }, { "log_flume", 42.9f }, { "crosscut_saw", 49.2f } };
	std::vector<Key> keys;
	for (const Economy::CurveEntry& c : content.Econ.KeyCurve)
		if (!c.Reserved) keys.push_back({ c.Id, c.Coin, -1.0f, model.count(c.Id) ? model.at(c.Id) : 0.0f });
	size_t next = 0;
	double spentSince = 0.0, spentTree = 0.0, spentGens = 0.0;
	int hitoPayments = 0;
	const int h1 = g.HitoIndex("hito1");
	// pays the next key purchase when it can; true if it did
	const auto payKey = [&]
	{
		if (next >= keys.size()) return false;
		const std::string& id = keys[next].Id;
		bool done = false;
		if (content.Hand.FindTool(id))
		{
			for (size_t i = 0; i < g.Sites.size() && !done; ++i) if (g.CanCraft(id, static_cast<int>(i))) done = g.Craft(id, static_cast<int>(i));
		}
		else if (id == "hito1")
		{
			if (g.CanPayHito(h1) && g.Count("coin") >= g.HitoNeeded(h1)) { g.PayHito(h1); ++hitoPayments; done = g.Hitos[static_cast<size_t>(h1)].Paid; }
		}
		else
		{
			const int site = g.CurrentSiteIndex();
			if (site >= 0 && g.Sites[static_cast<size_t>(site)].Target->Id == id && g.CanDeliver(site)) { g.Deliver(site); done = g.Sites[static_cast<size_t>(site)].Built; }
		}
		if (!done) return false;
		keys[next].At = g.Clock;
		++next;
		spentSince = 0.0;
		return true;
	};
	// the extras (the tree's nodes that act now, the generators), cheapest first: each up to 15 % of the next key purchase, 60 % in all between two
	const auto buyExtras = [&]
	{
		const double price = next < keys.size() ? keys[next].Coins : 1e12;
		g.AdvanceSteps();   // the list as the player sees it after the sale
		for (bool bought = true; bought;)
		{
			bought = false;
			std::string perk, gen;
			double cost = 1e18;
			for (const Perk& p : content.Hand.Perks)
			{
				bool later = false;   // the automatons' nodes do nothing for the income yet (the trades come in the next block)
				for (const auto& [stat, v] : p.Effects) later |= stat.rfind("bot", 0) == 0 || stat.rfind("cap", 0) == 0;
				const PerkOffer o = g.Offer(p.Id);
				if (!later && !o.Maxed && !o.Locked && o.Cost < cost) { cost = o.Cost; perk = p.Id; }
			}
			for (const Economy::Generator& ge : content.Econ.Generators)
				if (g.GenOpen(ge.Id) && g.GenCost(ge.Id) < cost) { cost = g.GenCost(ge.Id); gen = ge.Id; perk.clear(); }
			// the steps list says "buy an upgrade" right after the first sale (economy.json steps, before the workbench; economia-progresion-v3.md 1:
			// the first 10-20 coin upgrades in minutes 0-1.6): the bot follows it whatever the share of the next purchase
			const Economy::Step* step = g.CurrentStep();
			const bool told = step && step->Kind == "perks" && !perk.empty();
			if (!told && (cost > 0.15 * price || spentSince + cost > 0.6 * price)) break;
			if (g.Count("coin") < cost) break;
			if (!gen.empty() ? g.BuyGen(gen) : g.Buy(perk))
			{
				bought = true;
				spentSince += cost;
				(gen.empty() ? spentTree : spentGens) += cost;
				if (bot.FirstPerk < 0.0f && gen.empty()) bot.FirstPerk = g.Clock;
			}
		}
	};
	// a round: fell, cut, plane and sell everything, then buy
	const auto work = [&]
	{
		bot.FetchLogs();
		g.Drop();
		g.Queue(content.Hand.CutOutput, -1);
		if (g.Sites[static_cast<size_t>(planer)].Built) g.Queue("planed", -1);
		bot.SellAll();
		while (payKey()) {}
		buyExtras();
	};
	std::vector<std::pair<float, long long>> perMinute;   // (minute, coins earned) every 5 minutes
	const auto sample = [&] { if (g.Clock >= 300.0f * static_cast<float>(perMinute.size() + 1)) perMinute.push_back({ g.Clock / 60.0f, g.CoinsEarned }); };
	while (!g.Sites[static_cast<size_t>(workbench)].Built && g.Clock < 1200.0f)
	{
		// the first minutes: stones to the box, the first nodes, then the workbench
		bot.StoneRun();
		while (payKey()) {}
		buyExtras();
		sample();
	}
	while (!g.HitoOpen("hito1") && g.Clock < 7200.0f)
	{
		if (g.Hitos[static_cast<size_t>(h1)].Paid) { g.Tick(1.0f); continue; }   // its work goes on
		work();
		sample();
	}
	const float tOpen = g.Clock;
	const long long genAtHito = g.GenEarned, earnedAtHito = g.CoinsEarned;

	auto mins = [](float s) { return s / 60.0f; };
	std::printf("first sale %.0f s, first node %.0f s\n", bot.FirstSale, bot.FirstPerk);
	std::printf("key purchases (bot on today's map, v3 model on the v3 map):\n");
	for (const Key& k : keys)
		if (k.At >= 0.0f) std::printf("  %-18s %8.0f coins   bot %5.1f min   model %5.1f min\n", k.Id.c_str(), k.Coins, mins(k.At), k.Model);
	std::printf("spent: %.0f on the tree, %.0f on generators; %lld earned by hito 1, %.0f %% of it by the generators\n", spentTree, spentGens, earnedAtHito,
		earnedAtHito > 0 ? 100.0 * static_cast<double>(genAtHito) / static_cast<double>(earnedAtHito) : 0.0);
	std::printf("earned:");
	for (const auto& [m, c] : perMinute) std::printf(" min %.0f %lld;", m, c);
	std::printf("\nnodes bought:");
	for (const auto& [id, level] : g.PerkLevel) std::printf(" %s %d", id.c_str(), level);
	std::printf("\ngenerators:");
	for (const auto& [id, n] : g.GenOwned) std::printf(" %s %d", id.c_str(), n);
	std::printf("; %d strikes, %d trips, %d pines felled, %d logs down the chute, %d sawn by the water saw; %.1f min walking, %.1f waiting\n", g.TotalStrikes, bot.Trips, bot.Felled,
		bot.Chuted, g.AutoWorked, mins(bot.WalkSeconds), mins(bot.WaitSeconds));
	const auto at = [&](const std::string& id) { for (const Key& k : keys) if (k.Id == id) return k.At; return -1.0f; };
	Expect(bot.FirstSale > 0.0f && bot.FirstSale < 45.0f, "the first coins before 45 s");
	Expect(bot.FirstPerk > 0.0f && bot.FirstPerk < 120.0f, "the first node before 2 minutes");
	Expect(at("workbench") > 0.0f && at("workbench") < 4.0f * 60.0f, "the workbench before minute 4");
	Expect(at("axe") > at("workbench") && at("axe") < 6.0f * 60.0f, "the axe right after the workbench");
	Expect(at("log_chute") > 0.0f && at("log_chute") < 12.0f * 60.0f, "the chute (T1), the first automation, before minute 12");
	for (size_t i = 1; i < keys.size(); ++i)
		if (keys[i].At >= 0.0f) Expect(keys[i].At >= keys[i - 1].At, keys[i].Id + " after " + keys[i - 1].Id);
	Expect(g.HitoOpen("hito1") && tOpen < 60.0f * 60.0f, "the bot pays hito 1 within the hour");
	Expect(bot.Felled > shelf, "it takes more pines than the ledge holds: the regrowth is part of the loop");
	Expect(g.AutoWorked > 0, "the water saw saws the pile alone");

	// hito 1 opened the forest; the flume is the next goal
	{
		const HitoInstance& hito = g.Hitos[static_cast<size_t>(h1)];
		Expect(hito.Paid && hito.Delivered.count("coin") && hito.Delivered.at("coin") == 110000 && hitoPayments == 1, "hito 1 paid whole: 110 K coins");
		Expect(g.ZoneOpen("bosque") && g.CurrentMeta().What == Meta::Kind::Site && g.CurrentSiteIndex() == flume, "the forest opens; the goal is the log flume");
		{
			Game fresh;
			fresh.Start(content, content.Layout);
			fresh.Stock["coin"] = 1000000;
			Expect(!fresh.HitoOffered(h1) && !fresh.CanPayHito(h1) && fresh.PayHito(h1) == 0, "hito 1 is not offered before the water saw");
		}
		// the forest before the flume: its big pines carried down the climb (the path's length, not a straight line)
		const Path* climb = nullptr;
		for (const Path& p : is.Paths) if (p.Id == "subida_bosque") climb = &p;
		const Zone* forest = is.FindZone("bosque");
		float down = 0.0f, nearest = 1e9f, atBench = 0.0f, atForest = -1.0f;
		for (size_t i = 1; climb && forest && i < climb->Points.size(); ++i)
		{
			const glm::vec2 a = climb->Points[i - 1].At, b = climb->Points[i].At;
			const int steps = std::max(1, static_cast<int>(glm::length(b - a) / 0.5f));
			for (int k = 0; k < steps; ++k)
			{
				const glm::vec2 q = a + (b - a) * (static_cast<float>(k) / static_cast<float>(steps));
				if (glm::length(q - home) < nearest) { nearest = glm::length(q - home); atBench = down; }
				if (atForest < 0.0f && forest->Outside(q) <= 0.0f) atForest = down;
				down += glm::length(b - a) / static_cast<float>(steps);
			}
		}
		const float pinarTrip = bot.Trip, forestTrip = atForest - atBench + nearest + 6.0f;
		{
			// the walk from the forest's pines to the flume's mouth: the nearest eight of them (the bot fells by the mouth), the path x1.2
			glm::vec2 mouth{ 0.0f };
			for (const Placement& p : content.Layout) if (p.Element == content.Hand.Flume.Element) mouth = { p.X, p.Z };
			std::vector<float> d;
			for (const NodeInstance& n : g.Nodes) if (n.Zone == "bosque" && n.Rule->Plant) d.push_back(glm::length(n.At - mouth));
			std::sort(d.begin(), d.end());
			float sum = 0.0f;
			const size_t k = std::min<size_t>(8, d.size());
			for (size_t i = 0; i < k; ++i) sum += d[i];
			if (k > 0) bot.MouthTrip = sum / static_cast<float>(k) * 1.2f;
		}
		// where the bot fells now: the forest or the pine ledge with its chute, whichever brings more logs a second to the mill
		const auto choose = [&]
		{
			const float pinar = bot.ZoneRate("pinar", pinarTrip, true, false, 0.0f), forest = bot.ZoneRate("bosque", forestTrip, false, false, 0.0f);
			const bool there = forest > pinar;
			bot.Zone = there ? "bosque" : "pinar";
			bot.Trip = there ? forestTrip : pinarTrip;
			bot.Chute = there ? -1 : chute;
			return std::pair<float, float>{ pinar, forest };
		};
		bot.Zone = "bosque";
		bot.Chute = -1;
		bot.Trip = forestTrip;
		std::printf("forest trip: %.0f m down the climb to the workbench; %.0f m from its pines to the flume's mouth\n", bot.Trip, bot.MouthTrip);
		const auto made = [&] { return g.Crafted * 4 + g.AutoWorked * 4; };   // planks made (4 a log at the improved bench and the water saw)
		const float window = 300.0f;
		const std::map<std::string, int> gens = g.GenOwned;
		const auto noBots = [&] { for (const Economy::Generator& ge : content.Econ.Generators) if (!ge.Bot.empty()) g.GenOwned[ge.Id] = 0; g.Bots.clear(); };
		noBots();
		const float t0 = g.Clock;
		const int made0 = made(), felled0 = bot.Felled;
		while (g.Clock < t0 + window)
		{
			bot.FetchLogs();
			g.Drop();
			g.Queue(content.Hand.CutOutput, -1);
		}
		for (int k = 0; k < 60; ++k) g.Tick(1.0f);
		const float before = static_cast<float>(made() - made0) / ((g.Clock - t0) / 60.0f);
		g.GenOwned = gens;
		Expect(bot.Felled > felled0, "big pines felled in the forest");
		// the flume: paid in coins, felling where it pays most; then the logs at its mouth float down to the water saw
		const auto [pinarRate, forestRate] = choose();
		std::printf("before the flume: %.2f logs a second from the pine ledge with its chute, %.2f carried down from the forest: the bot fells in the %s\n",
			pinarRate, forestRate, bot.Zone.c_str());
		while (!g.Sites[static_cast<size_t>(flume)].Built && g.Clock < t0 + 3600.0f) { choose(); work(); }
		const float tFlume = g.Clock;
		Expect(g.Sites[static_cast<size_t>(flume)].Built, "the log flume is built");
		if (!g.Sites[static_cast<size_t>(flume)].Built)
			std::printf("the flume not paid by minute %.1f: %d coins in hand, %d delivered of %d\n", mins(g.Clock), g.Count("coin"),
				g.Sites[static_cast<size_t>(flume)].Delivered, g.Sites[static_cast<size_t>(flume)].Target->Amount);
		bot.Zone = "bosque";
		bot.Chute = -1;
		bot.FlumeSite = flume;
		while (g.Lines[content.Hand.CutOutput].Queued > 0 && g.Clock < tFlume + 600.0f) g.Tick(1.0f);
		noBots();
		const float t1 = g.Clock;
		const int made1 = made(), landed1 = g.FlumeArrived;
		while (g.Clock < t1 + window) bot.FetchToFlume();
		for (int k = 0; k < 60; ++k) g.Tick(1.0f);
		const float after = static_cast<float>(made() - made1) / ((g.Clock - t1) / 60.0f);
		g.GenOwned = gens;
		Expect(bot.Flumed > 0 && g.FlumeArrived - landed1 == bot.Flumed && g.Floating.empty(), "every log dropped at the mouth floated down to the water saw");
		Expect(g.CurrentMeta().What == Meta::Kind::End, "with the flume built this version ends");
		Expect(g.StepsDone == static_cast<int>(content.Econ.Steps.size()), "the steps list on the left is done in order");
		std::printf("hito 1 open at %.1f min; the flume built at %.1f min (%d earned, %.0f %% by the generators)\n", mins(tOpen), mins(tFlume), g.CoinsEarned,
			g.CoinsEarned > 0 ? 100.0 * static_cast<double>(g.GenEarned) / static_cast<double>(g.CoinsEarned) : 0.0);
		std::printf("the forest's planks a minute: %.1f carrying the logs down the climb, %.1f with the flume (%d logs floated down)\n", before, after, bot.Flumed);
		// v3: the improved bench cuts at once and the water saw has no levels yet (80 planks a minute at most), so the flume's gain is capped by
		// the saw until its levels come (economia-progresion-v3.md 2.3); it must still beat carrying down the climb
		Expect(after > before, "the flume takes the climb's pain away: more planks a minute from the forest");
	}

	if (g_Failures == 0)
	{
		std::printf("OK (0 failures)\n");
		return 0;
	}
	std::printf("FAILED (%d failures)\n", g_Failures);
	return 1;
}
