// La isla que se hace sola (branch `incremental`): the manual loop of step 2 (instrucciones 2026-12-18 section 9; propuesta-bucle-monedas.md,
// approved 2026-12-19) played by a script, without a window, on the real content: fell the pines of the shelf a strike at a time, carry the
// logs down, sell them at the box for coins and buy perks, buy the workbench with coins, cut planks, build the small sawmill piece by piece
// (saw bench, log chute, planer, water saw: plan-serreria 2026-12-19; the high chute was removed 2026-12-22), plane and sell planks, make the axe, planting every stump.
// It checks the strike model and the perks, the sale, the tools and their trees, the mill's recipes and the water saw, that the first
// purchase and the first automation come in the GDD's minutes, and that every goal of the mill is reached; it prints the times. Then hito 1
// (instrucciones 2026-12-18 section 9, step 3): paid in parts at its pillar, its work, the forest opening, its big pines felled and carried
// down the climb, the log flume bought and the logs dropped at its mouth; it prints the hito's and the flume's times and the planks a minute
// the forest gives before and after the flume.
//
//     GBRenderTests incremental_loop [content dir]
#include "Game.h"
#include "IncrementalData.h"
#include "IslandShape.h"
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
		if (!ok)
		{
			++g_Failures;
			std::printf("FAIL: %s\n", what.c_str());
		}
	}

	int FindSite(const Game& g, const std::string& element)
	{
		for (size_t i = 0; i < g.Sites.size(); ++i) if (g.Sites[i].Def->Id == element) return static_cast<int>(i);
		return -1;
	}


	// A player by script on the shelf (only it can be reached before hito 1): fills the arms with logs, carries them home, and at home sells,
	// buys perks, cuts and delivers. The walking time follows the perks' speeds.
	struct Player
	{
		Game& G;
		const Content& C;
		float Trip = 35.0f;   // metres from the shelf to the house
		float WalkSeconds = 0.0f, WaitSeconds = 0.0f;
		int Felled = 0, Planted = 0, Trips = 0;
		float FirstSale = -1.0f, FirstPerk = -1.0f;
		int Chute = -1;      // the log chute's site, once built the logs roll down
		int Chuted = 0;
		std::string Zone = "pinar";   // where it fells: the first forest, the west pine ledge (plan-bucle-base B); after hito 1 the forest
		int FlumeSite = -1;  // the log flume's mouth: once built the logs float down to the water saw
		float MouthTrip = 8.0f;   // metres between the forest's pines and the flume's mouth
		int Flumed = 0;

		bool Mine(const NodeInstance& n) const { return n.Zone == Zone && n.Rule->Plant; }

		// logs per strike: the big pines pay once the hand is strong enough
		int Pick() const
		{
			int best = -1;
			float bestRate = 0.0f;
			for (size_t i = 0; i < G.Nodes.size(); ++i)
			{
				const NodeInstance& n = G.Nodes[i];
				if (!Mine(n) || n.State != NodeState::Standing) continue;
				const auto logs = n.Rule->Yield.find(C.Hand.CutResource);
				const float rate = static_cast<float>(logs == n.Rule->Yield.end() ? 0 : logs->second) / static_cast<float>(G.StrikesLeft(n));
				if (rate > bestRate + 1e-4f) { bestRate = rate; best = static_cast<int>(i); }
			}
			return best;
		}

		// Up to the shelf, fill the arms (logs left lying first, then felling), plant the stumps, back down.
		void FetchLogs()
		{
			const float up = Trip / G.Stats().Walk;
			G.Tick(up);
			WalkSeconds += up;
			// with the chute: four armfuls go down it before walking down empty-handed
			const bool chute = Chute >= 0 && G.Sites[static_cast<size_t>(Chute)].Built;
			for (int load = 0; load < (chute ? 4 : 1); ++load)
			{
				FillArms();
				if (chute && G.CanChute(Chute)) Chuted += G.Chute(Chute);
			}
			const float down = Trip / (G.CarriedLogs > 0 ? G.Stats().Carry : G.Stats().Walk);
			G.Tick(down);
			WalkSeconds += down;
			++Trips;
		}

		// In the forest with the flume: from the pines to its mouth and back, the logs float down alone.
		void FetchToFlume()
		{
			FillArms();
			const float there = MouthTrip / (G.CarriedLogs > 0 ? G.Stats().Carry : G.Stats().Walk);
			G.Tick(there);
			WalkSeconds += there;
			if (G.CanFlume(FlumeSite)) Flumed += G.Flume(FlumeSite);
			const float back = MouthTrip / G.Stats().Walk;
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
					G.Tick(5.0f);
					WaitSeconds += 5.0f;
					continue;
				}
				while (G.CanStrike(n)) { G.Strike(n, 0.99f, 0.99f); G.Tick(G.Stats().Interval); }
				G.Tick(C.Hand.FallSeconds + 0.01f);
				++Felled;
			}
		}

		// The opening (propuesta-piedra-y-tala.md, Guille 2026-12-20: start on a rock, sell, progress): to the boulder nearest the box,
		// strike until the load is full, back to the box and sell.
		int Rock = -1;
		float RockTrip = 15.0f;   // metres from the boulder to the box
		std::vector<std::pair<int, float>> Rocks;   // every open boulder and its metres to the box, nearest first (a boulder rests after a load)
		int Stones = 0;
		void StoneRun()
		{
			// the nearest boulder that is not resting; all resting: wait for one
			Rock = -1;
			for (const auto& [i, d] : Rocks) if (G.Nodes[static_cast<size_t>(i)].State == NodeState::Standing) { Rock = i; RockTrip = d; break; }
			if (Rock < 0) { G.Tick(1.0f); return; }
			const float there = RockTrip / G.Stats().Walk;
			G.Tick(there);
			WalkSeconds += there;
			while (G.CanStrike(Rock)) { G.Strike(Rock, 0.99f, 0.99f); G.Tick(G.Stats().Interval); }
			const float back = RockTrip / (G.Carrying() ? G.Stats().Carry : G.Stats().Walk);
			G.Tick(back);
			WalkSeconds += back;
			++Trips;
			Stones += G.Carried.count("stone") ? G.Carried.at("stone") : 0;
			while (G.CanSell()) G.Sell();
			if (FirstSale < 0.0f) FirstSale = G.Clock;
		}

		void SellCarried()
		{
			if (G.CarriedLogs == 0) return;
			G.Sell();
			if (FirstSale < 0.0f) FirstSale = G.Clock;
		}

		// the perks a first player would want, cheapest first, up to a level
		int BuyPerks()
		{
			static const std::vector<std::pair<const char*, int>> wanted{ { "strong_arm", 3 }, { "woodcutter", 2 }, { "firm_back", 2 }, { "light_step", 1 }, { "esparto_gloves", 1 } };
			const int before = G.Count("coin");
			for (bool bought = true; bought;)
			{
				bought = false;
				const char* best = nullptr;
				int cost = 1 << 30;
				for (const auto& [id, level] : wanted)
				{
					const PerkOffer o = G.Offer(id);
					if (o.Level < level && !o.Maxed && !o.Locked && o.Cost < cost) { cost = o.Cost; best = id; }
				}
				if (best && G.Count("coin") >= cost && G.Buy(best))
				{
					bought = true;
					if (FirstPerk < 0.0f) FirstPerk = G.Clock;
				}
			}
			return before - G.Count("coin");
		}

		bool WantsPerks() const
		{
			for (const char* id : { "strong_arm", "woodcutter", "firm_back" })
				if (G.Offer(id).Level < 2) return true;
			return false;
		}

		// the menu: every log into the planks' queue (they are made while the bot walks)
		void CutAll(int)
		{
			G.Queue(C.Hand.CutOutput, -1);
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
	Expect(shelf >= 12 && shelf <= 20 && big >= 3 && big <= 5, "12 to 20 small pines in the pines (map v3 5) and 3 to 5 big ones on their rim");
	// propuesta-bucle-monedas.md 4: nothing to strike in the open zones but wood
	for (const NodeInstance& n : g.Nodes)
	{
		const bool open = n.Zone == "cala" || n.Zone == "casa" || n.Zone == "serreria" || n.Zone == "estacion" || n.Zone == "pinar";
		if (open && !n.Rule->Plant && n.Element != "stone_rock") Expect(false, "only wood to strike before its age: " + n.Element + " in " + n.Zone);
	}
	const int workbench = FindSite(g, "workbench"), better = FindSite(g, "better_saw_bench"), chute = FindSite(g, "log_chute"), planer = FindSite(g, "planer"),
		waterSaw = FindSite(g, "water_saw");
	const int flume = FindSite(g, content.Hand.Flume.Element);
	Expect(workbench == 0 && better == 1 && chute == 2 && planer == 3 && waterSaw == 4 && flume == 5 && g.Sites.size() == 6 && FindSite(g, "log_chute_high") < 0,
		"the sites in the mill's order: workbench, saw bench, log chute, planer, water saw, and the log flume after hito 1 (no high chute)");
	if (workbench < 0 || better < 0 || chute < 0 || planer < 0 || waterSaw < 0 || flume < 0) { std::printf("FAILED (%d failures)\n", g_Failures); return 1; }
	Expect(g.Sites[static_cast<size_t>(workbench)].Target->Resource == "coin", "the workbench is bought with coins, never with logs");

	// the strike model and the perks, on a fresh game (propuesta-bucle-monedas.md 2)
	{
		Game p;
		p.Start(content, content.Layout);
		const HandStats s0 = p.Stats();
		Expect(p.StrikesToFell("pine", s0) == 8 && p.StrikesToFell("pine_big", s0) == 25, "by hand: 8 strikes a pine, 25 a big one");
		Expect(std::fabs(s0.Interval - 0.45f) < 1e-4f && s0.Load == 6 && s0.CarryLog == 2 && std::fabs(s0.Walk - 3.4f) < 1e-4f && std::fabs(s0.Carry - 3.2f) < 1e-4f,
			"a strike every 0.45 s, a load of 6 (two logs), 3.4 m/s walking, 3.2 carrying");
		std::printf("Brazo fuerte: strikes a pine");
		for (int l = 0; l <= 5; ++l) std::printf(" %d", p.StrikesToFell("pine", p.StatsWith("strong_arm", l)));
		std::printf("; a big pine");
		for (int l = 0; l <= 5; ++l) std::printf(" %d", p.StrikesToFell("pine_big", p.StatsWith("strong_arm", l)));
		std::printf("\n");
		Expect(p.StrikesToFell("pine", p.StatsWith("strong_arm", 1)) == 7 && p.StrikesToFell("pine", p.StatsWith("strong_arm", 2)) == 5, "Brazo fuerte (+30 %): 7 strikes at I, 5 at II");
		Expect(p.StatsWith("woodcutter", 1).Load == 9 && p.StatsWith("woodcutter", 1).CarryLog == 3, "Mas carga: +3 of load, one more log in the arms");
		Expect(std::fabs(p.StatsWith("light_step", 1).Walk - 3.672f) < 0.01f && std::fabs(p.StatsWith("firm_back", 1).Carry - 3.52f) < 0.01f,
			"Paso ligero +8 % walking, Espalda firme +10 % carrying");
		Expect(std::fabs(p.StatsWith("esparto_gloves", 1).Interval - 0.45f / 1.15f) < 0.001f, "Guantes de esparto I: +15 % strike speed");
		Expect(p.Offer("strong_arm").Cost == 6 && p.Offer("woodcutter").Cost == 12 && p.Offer("keen_ear").Cost == 20, "level I costs as listed, in coins");
		// the graph: a perk hangs from another at a level
		Expect(!p.Offer("strong_arm").Locked && !p.Offer("woodcutter").Locked && p.Offer("keen_ear").Locked && p.Offer("firm_back").Locked,
			"from the hand only the roots of the graph can be bought (Mas carga is one)");
		Expect(!p.Offer("strong_arm").Affordable, "no coins at the start");
		p.CarriedLogs = 1;
		Expect(p.SaleCoins() == 5, "a carried log sells for 5 coins: more than a stone, the next tier");
		p.Sell();
		Expect(p.Count("coin") == 5 && p.CarriedLogs == 0, "the sale puts the coins in the stock");
		p.Stock["plank"] = 12;
		Expect(p.SaleCoins() == 180 && p.Sell()["plank"] == 12 && p.Count("plank") == 0, "with empty arms the box takes every plank of the pile: 12 for 180 coins (a log cut is worth 9 times a log sold)");
		p.Stock["coin"] = 1000;
		Expect(p.Buy("strong_arm"), "a perk is bought with coins");
		Expect(p.Offer("keen_ear").Locked && p.Offer("firm_back").Locked, "Golpe certero waits for Brazo fuerte II; Espalda firme hangs from Paso ligero");
		Expect(p.Buy("light_step") && !p.Offer("firm_back").Locked, "Paso ligero I opens Espalda firme");
		Expect(p.Offer("strong_arm").Cost == 15 && p.Offer("light_step").Cost == static_cast<int>(std::lround(6 * 1.8)), "each level costs its growth times the last (6 x 2.5 = 15; 6 x 1.8)");
		Expect(p.Buy("strong_arm") && p.Buy("keen_ear") && p.Buy("keen_ear") && p.Buy("keen_ear") && !p.Buy("keen_ear"), "Golpe certero: three levels, after Brazo fuerte II");
		Expect(std::fabs(p.Stats().Crit - 0.3f) < 1e-4f, "crit chance 30 % with Golpe certero III");
		const int pine = [&] { for (size_t i = 0; i < p.Nodes.size(); ++i) if (p.Nodes[i].Element == "pine") return static_cast<int>(i); return -1; }();
		const StrikeResult crit = p.Strike(pine, 0.0f, 0.99f);
		Expect(crit.Crit && std::fabs(crit.Damage - p.Stats().Damage * content.Hand.CritMultiplier) < 1e-3f, "a crit strike does x3 damage");
		// the axe waits for the saw bench
		p.Sites[static_cast<size_t>(workbench)].Built = true;
		p.Stock["plank"] = 100;
		Expect(p.CraftableAt(workbench).empty(), "no axe before the saw bench");
		p.Sites[static_cast<size_t>(better)].Built = true;
		Expect(p.CraftableAt(workbench) == "axe", "the axe is made at the workbench once the saw bench stands");
		// the tool slots (the director 2026-12-22): only the hand before the axe; a tool not owned cannot be picked
		Expect(p.Slots() == std::vector<std::string>{ "hands" } && p.ActiveSlot() == 0 && !p.Select("axe") && !p.SelectSlot(1) && p.ToolId == "hands",
			"slots: the hand alone in slot 1 before any tool; the axe cannot be picked before it is made");
		p.Craft("axe", workbench);
		Expect(p.ToolId == "axe" && std::fabs(p.Stats().Damage - 4.0f) < 1e-3f && p.StrikesToFell("pine", p.Stats()) == 2,
			"the axe, just made, is the active tool: damage 4 (the hand perks stay with the hand), a pine in 2 strikes");
		Expect(p.Slots() == std::vector<std::string>{ "hands", "axe" } && p.ActiveSlot() == 1, "slots: the hand in 1, the axe in 2 and active");
		Expect(p.StatsFor("hands").Damage > 1.0f, "the hand keeps its perks (for bare-handed felling)");
		{
			// back to the hand (key 1): it strikes with what the hand gives, and the axe is still there in slot 2
			const HandStats hand = p.StatsFor("hands");
			Expect(p.SelectSlot(0) && p.ToolId == "hands" && std::fabs(p.Stats().Damage - hand.Damage) < 1e-4f &&
				p.StrikesToFell("pine", p.Stats()) == p.StrikesToFell("pine", hand) && p.StrikesToFell("pine", p.Stats()) > 2,
				"back to the hand: its own damage and strikes per pine, not the axe's");
			int handPine = -1;
			for (size_t i = 0; i < p.Nodes.size() && handPine < 0; ++i) if (p.Nodes[i].Element == "pine" && p.CanStrike(static_cast<int>(i))) handPine = static_cast<int>(i);
			const StrikeResult hs = p.Strike(handPine, 0.99f, 0.99f);
			Expect(hs.Struck && std::fabs(hs.Damage - hand.Damage) < 1e-4f, "a strike with the hand in slot 1 does the hand's damage");
			p.CycleTool(1);
			Expect(p.ToolId == "axe", "the wheel: the next slot is the axe");
			p.CycleTool(1);
			Expect(p.ToolId == "hands", "the wheel wraps round to the hand");
			p.CycleTool(-1);
			Expect(p.ToolId == "axe", "and back");
		}
		// propuesta-grafos-herramientas.md: a tool's tree counts only with that tool, Lenador's always
		Expect(!p.Offer("sharp_edge").NoTool && p.Offer("sharp_teeth").NoTool && p.Offer("sharp_teeth").Locked, "the axe's tree opens with the axe; the saw's waits for the saw");
		const float handBefore = p.StatsFor("hands").Damage;
		Expect(p.Buy("sharp_edge") && std::fabs(p.Stats().Damage - 4.0f * 1.12f) < 1e-3f && std::fabs(p.StatsFor("hands").Damage - handBefore) < 1e-4f,
			"Filo afilado: +12 % to the axe, nothing to the hand");
		// the hand saw: made at the improved bench, kept beside the axe; it saws the lying logs into planks in the arms
		Expect(p.CraftableAt(better).empty(), "no hand saw before the log chute");
		p.Sites[static_cast<size_t>(chute)].Built = true;
		Expect(p.CraftableAt(better) == "hand_saw" && p.Craft("hand_saw", better) && p.Owns("hand_saw") && p.ToolId == "hand_saw" && p.Owns("axe"),
			"the hand saw is made, kept beside the axe, and is the active tool");
		Expect(p.Slots() == std::vector<std::string>{ "hands", "axe", "hand_saw" } && p.ActiveSlot() == 2, "slots in hands.json's order: hand, axe, hand saw");
		Expect(p.CraftableAt(workbench).empty() && p.CraftableAt(better).empty(), "a tool made is not made again");
		const int fresh = [&] { for (size_t i = 0; i < p.Nodes.size(); ++i) if (p.Nodes[i].Element == "pine" && p.Nodes[i].State == NodeState::Standing) return static_cast<int>(i); return -1; }();
		while (p.CanStrike(fresh)) p.Strike(fresh, 0.99f, 0.99f);
		p.Tick(content.Hand.FallSeconds + 0.01f);
		p.Nodes[static_cast<size_t>(fresh)].Lying = 1;   // one log of the two, to see the stump left
		int sawStrikes = 0;
		Expect(p.Select("axe") && !p.CanSaw(fresh) && p.Select("hand_saw") && p.CanSaw(fresh), "the lying log is sawn only with the saw in hand");
		while (p.CanSaw(fresh)) { const StrikeResult sr = p.Saw(fresh, 0.99f); ++sawStrikes; if (sr.Finished) break; }
		std::printf("hand saw: a log in %d strikes, %d planks in the arms\n", sawStrikes, p.CarriedPlanks);
		Expect(sawStrikes == 3 && p.CarriedPlanks == 3 && p.Nodes[static_cast<size_t>(fresh)].State == NodeState::Stump, "the saw: a log in 3 strikes, 3 planks in the arms, the stump left");
		const int planksBefore = p.Count("plank");
		p.Drop();
		Expect(p.Count("plank") == planksBefore + 3 && p.CarriedPlanks == 0, "the planks carried go to the pile");
	}

	// the first automation: Troncos rodando sends the felled logs to the pile alone; the stump grows back alone (plan-bucle-base A2)
	{
		Game a;
		a.Start(content, content.Layout);
		a.Stock["coin"] = 1000;
		Expect(a.Buy("quick_sprout") && a.Buy("green_thumb") && a.Buy("rolling_logs"), "Troncos rodando hangs from Mano verde");
		Expect(a.Buy("thick_logs"), "Lena gruesa hangs from Brote rapido");
		std::printf("Troncos rodando: the logs reach the pile in %.0f s (level I)\n", a.Stats().Haul);
		const int pine = [&] { for (size_t i = 0; i < a.Nodes.size(); ++i) if (a.Nodes[i].Element == "pine") return static_cast<int>(i); return -1; }();
		while (a.CanStrike(pine)) a.Strike(pine, 0.99f, 0.99f);
		const int logs = a.Count("log");
		a.Tick(content.Hand.FallSeconds + 0.01f);
		Expect(a.Nodes[static_cast<size_t>(pine)].State == NodeState::Fallen, "the log lies first");
		for (int k = 0; k < 50; ++k) a.Tick(1.0f);
		Expect(a.Count("log") == logs + 2 && a.AutoHauled >= 1, "the pine's two logs reached the pile alone");
		for (int k = 0; k < 200 && a.Nodes[static_cast<size_t>(pine)].State != NodeState::Standing; ++k) a.Tick(1.0f);
		Expect(a.Nodes[static_cast<size_t>(pine)].State == NodeState::Standing && a.Count("seed") == 0, "the pine grew back alone, without seeds");
		std::printf("regrowth: a felled pine stands again %.0f s after its log left (Brote rapido I, Mano verde I)\n",
			(content.Hand.StumpSeconds + content.Hand.SproutSeconds + content.Hand.YoungSeconds) / a.Stats().Grow);
		// the stone (plan-bucle-base A2): a limestone boulder gives a stone each time it breaks, keeps giving, and sells at the box
		int rock = -1;
		for (size_t i = 0; i < a.Nodes.size(); ++i) if (a.Nodes[i].Element == "stone_rock") { rock = static_cast<int>(i); break; }
		Expect(rock >= 0, "there are stones to strike");
		if (rock >= 0)
		{
			Game b;
			b.Start(content, content.Layout);
			int strikes = 0;
			while (b.Carried["stone"] == 0 && strikes < 50) { b.Strike(rock, 0.99f, 0.99f); ++strikes; }
			Expect(strikes == 6 && b.CanStrike(rock), "a stone in 6 strikes by hand, and the boulder stays");
			Expect(b.SaleLot().first == "stone" && b.SaleCoins() == 3, "a stone sells for 3 coins");
			// the one load (propuesta-piedra-y-tala.md 2b): stones go into the arms until the load is full
			while (b.CanStrike(rock) && strikes < 200) { b.Strike(rock, 0.99f, 0.99f); ++strikes; }
			Expect(b.Carried["stone"] == 6 && b.LoadNow() == 6 && b.Full(rock) && !b.CanStrike(rock), "six stones fill the load of 6, and a full load strikes no more");
			Expect(b.SaleCoins() == 18 && !b.Sell().empty() && b.LoadNow() == 0 && b.CanStrike(rock), "the box takes the six for 18 coins, the arms are free and the boulder keeps giving");
			b.Carried["stone"] = 3;
			Expect(b.Room("log") == 1 && b.Room("stone") == 3, "three stones leave room for one log (weight 3) or three stones");
		}
		{
			// the planks at a click (Guille 2026-12-20): a recipe without seconds turns every log at once
			Game c;
			c.Start(content, content.Layout);
			c.Sites[static_cast<size_t>(FindSite(c, "workbench"))].Built = true;
			c.Stock["log"] = 2;
			c.CarriedLogs = 1;
			Expect(c.Queue(content.Hand.CutOutput, -1) == 3 && c.Count("plank") == 9 && c.Count("log") == 0 && c.CarriedLogs == 0, "the workbench: three logs into nine planks at once");
			c.Sites[static_cast<size_t>(FindSite(c, "better_saw_bench"))].Built = true;
			c.Stock["log"] = 1;
			Expect(c.Queue(content.Hand.CutOutput, -1) == 1 && c.Count("plank") == 13, "with the saw bench: four planks a log");
		}
	}

	// propuesta-mejoras-mano.md 1-3 and 6: the chute, Golpe a tiempo, the keystones
	{
		{
			// luck (plan-serreria 7): the Suerte branch; with a roll under the chance, a coin in the bark, a fortune strike, a golden pine
			Game l;
			l.Start(content, content.Layout);
			l.Stock["coin"] = 1000;
			Expect(l.Buy("clover") && l.Buy("fortune_strike") && l.Buy("golden_pine"), "the Suerte branch: Trebol, Golpe de fortuna, Pino dorado");
			int pine = -1;
			for (size_t i = 0; i < l.Nodes.size(); ++i) if (l.Nodes[i].Element == "pine" && l.CanStrike(static_cast<int>(i))) { pine = static_cast<int>(i); break; }
			const int coins = l.Count("coin");
			LuckRolls none;
			const StrikeResult plain = l.Strike(pine, 0.99f, 0.99f, 1.0f, 1.0f, 1.0f, none);
			l.Nodes[static_cast<size_t>(pine)].Health = plain.Damage * 2.0f;   // a x5 strike fells what two plain ones would
			LuckRolls lucky;
			lucky.Fortune = 0.0f;
			lucky.Coin = 0.0f;
			lucky.Golden = 0.0f;
			const StrikeResult r = l.Strike(pine, 0.99f, 0.99f, 1.0f, 1.0f, 1.0f, lucky);
			Expect(!plain.Fortune && r.Fortune && r.Damage == plain.Damage * content.Hand.FortuneMultiplier, "a fortune strike does x5");
			Expect(r.Finished && r.Golden && l.Count("coin") == coins + content.Hand.LuckyCoins + content.Hand.GoldenCoins, "a coin in the bark and a golden pine's coins");
			std::printf("luck: x%.0f fortune strike felled it; +%d + %d coins\n", content.Hand.FortuneMultiplier, content.Hand.LuckyCoins, content.Hand.GoldenCoins);
		}
		{
			// the generators (propuesta-economia-incremental.md): bought again and again at cost x growth^owned, x2 at each milestone; they make coins alone
			Game r;
			r.Start(content, content.Layout);
			r.Stock["coin"] = 100000;
			const Economy::Generator* auto0 = content.Econ.FindGenerator("automaton");
			Expect(auto0 && !r.GenOpen("automaton") && !r.BuyGen("automaton"), "no automatons before the saw bench");
			for (SiteInstance& st : r.Sites) st.Built = st.Target->Id == "workbench" || st.Target->Id == "better_saw_bench";
			const double c0 = r.GenCost("automaton");
			Expect(r.BuyGen("automaton") && r.GenCost("automaton") == std::ceil(c0 * content.Econ.GenGrowth), "each one costs growth times the last");
			for (int i = 1; i < 10; ++i) r.BuyGen("automaton");
			Expect(r.GenCount("automaton") == 10 && r.GenMultiplier("automaton") == content.Econ.GenMilestoneFactor, "ten of them: their output is doubled");
			const int earned0 = r.CoinsEarned;
			for (int i = 0; i < 600; ++i) r.Tick(0.1f);
			const double want = 60.0 * auto0->PerSecond * 10 * content.Econ.GenMilestoneFactor;
			std::printf("generators: 10 automatons made %d coins in a minute (%.0f expected)\n", r.CoinsEarned - earned0, want);
			Expect(std::fabs((r.CoinsEarned - earned0) - want) < 2.0, "they make their coins a second alone");
			Expect(static_cast<int>(r.Bots.size()) == content.Econ.BotsShown, "and show up to botsShown automatons on the island");
			Expect(!r.GenOpen("barge") && !r.BuyGen("barge"), "the barge waits for the flume");
		}
		Game m;
		m.Start(content, content.Layout);
		const auto find = [&](const char* element) { for (size_t i = 0; i < m.Nodes.size(); ++i) if (m.Nodes[i].Element == element) return static_cast<int>(i); return -1; };
		const int bigPine = find("pine_big");
		while (m.CanStrike(bigPine)) m.Strike(bigPine, 0.99f, 0.99f);
		Expect(m.Count("cone") == 0 && m.Nodes[static_cast<size_t>(bigPine)].Lying == 3, "a big pine gives 3 logs and no cones (the pine cones were removed 2026-12-22)");
		// the mill: the planer planes a plank a strike; planed planks sell for twice a plank; the water saw saws the pile alone
		m.Sites[static_cast<size_t>(planer)].Built = true;
		m.Stock["plank"] = 3;
		Expect(m.Queue("planed", 1) == 1 && m.Count("plank") == 2, "the planer's menu takes a plank into its queue");
		m.Tick(m.ActiveRecipe("planed")->Seconds + 0.01f);
		Expect(m.Count("planed") == 1, "and makes a planed plank alone");
		m.Stock["planed"] = 5;
		Expect(m.SaleLot().first == "planed" && m.SaleCoins() == 150, "the box takes the planed planks first: 5 for 150 coins (5 planks: 75)");
		m.Sell();
		m.Sites[static_cast<size_t>(waterSaw)].Built = true;
		m.Stock["log"] = 2;
		const int planksBefore = m.Count("plank");
		m.Tick(13.0f);
		Expect(m.Count("log") == 0 && m.Count("plank") == planksBefore + 6, "the water saw sawed the pile's 2 logs alone in 12 s");
		m.Sites[static_cast<size_t>(waterSaw)].Built = false;
		// the chute
		m.Sites[static_cast<size_t>(chute)].Built = true;
		m.CarriedLogs = 3;
		const int logs = m.Count("log");
		Expect(m.Chute(chute) == 3 && m.CarriedLogs == 0 && m.Rolling.size() == 3, "three logs into the chute");
		m.Tick(content.Hand.ChuteSeconds * 0.5f);
		Expect(m.Count("log") == logs, "they are still rolling");
		m.Tick(content.Hand.ChuteSeconds + 2.0f);
		Expect(m.Count("log") == logs + 3 && m.Rolling.empty(), "they reached the log pile");
		// Golpe a tiempo
		const float one = m.Timed(true), two = m.Timed(true), three = m.Timed(true);
		Expect(std::fabs(one - 2.0f) < 1e-4f && std::fabs(two - 2.3f) < 1e-4f && std::fabs(three - 2.3f) < 1e-4f, "on the beat: x2, then x2.3 in a row (streak of 2 by hand)");
		Expect(std::fabs(m.Timed(false) - 1.0f) < 1e-4f && m.Streak == 0, "a strike off the beat breaks the streak");
		m.Stock["coin"] = 100000;
		Expect(m.Buy("steady_pulse") && m.Buy("streak"), "Pulso: Pulso firme, Racha");
		Expect(m.Stats().StreakCap == 3 && std::fabs(m.Stats().Window - 0.11f) < 1e-4f, "Racha +1 in a row, Pulso firme +0.02 s");
		Expect(m.Buy("light_step") && m.Buy("firm_back") && m.Buy("firm_back") && m.Buy("firm_back") && m.Buy("quick_hands") && m.Stats().Carry >= m.Stats().Walk,
			"Manos rapidas after Espalda firme III: carrying no slower");
		Expect(m.Buy("haggler") && m.Buy("haggler") && m.Buy("planed_planks") && m.Buy("planed_planks") && m.Buy("merchant_eye"), "Ojo de comerciante after Tablon cepillado II");
		m.Stock["plank"] = 5;
		Expect(m.SaleCoins() == static_cast<int>(std::lround(75 * 1.2f * 2.2f)), "planks at the box: +20 % Buen trato, x2.2 Tablon cepillado and Ojo de comerciante");
		// Derribo en cadena, at the end of the axe's Filo: a certain roll fells the neighbour too
		Expect(!m.Buy("sharp_edge"), "no axe perks without the axe");
		m.Owned.insert("axe");
		m.ToolId = "axe";
		Expect(m.Buy("sharp_edge") && m.Buy("sharp_edge") && m.Buy("deep_cut") && m.Buy("deep_cut") && m.Buy("chain_fell"), "Derribo en cadena at the end of the axe's Filo");
		int target = -1;
		for (size_t i = 0; i < m.Nodes.size() && target < 0; ++i)
		{
			if (m.Nodes[i].State != NodeState::Standing || !m.Nodes[i].Rule->Plant) continue;
			for (size_t j = 0; j < m.Nodes.size(); ++j)
				if (j != i && m.Nodes[j].State == NodeState::Standing && m.Nodes[j].Rule->Plant && glm::length(m.Nodes[j].At - m.Nodes[i].At) < content.Hand.ChainRadius) { target = static_cast<int>(i); break; }
		}
		const int before = m.ChainFelled;
		while (m.CanStrike(target)) m.Strike(target, 0.99f, 0.99f, 1.0f, 0.0f);
		Expect(target >= 0 && m.ChainFelled == before + 1, "a falling pine took its neighbour");
		// Golpe de gracia: an axe's critical fells at once
		Expect(m.Buy("balanced_handle") && m.Buy("balanced_handle") && m.Buy("esparto_grip") && m.Buy("esparto_grip") && m.Buy("mercy_blow"), "Golpe de gracia at the end of the Mango");
		int standingBig = -1;
		for (size_t i = 0; i < m.Nodes.size() && standingBig < 0; ++i) if (m.Nodes[i].Element == "pine_big" && m.Nodes[i].State == NodeState::Standing) standingBig = static_cast<int>(i);
		Expect(m.Buy("sharp_edge") && m.Buy("clean_cut") && m.Stats().Crit > 0.0f, "Corte limpio gives the axe its criticals");
		const StrikeResult gr = m.Strike(standingBig, 0.0f, 0.99f, 1.0f, 1.0f, 1.0f);
		Expect(gr.Crit && gr.Finished, "a critical with Golpe de gracia fells a big pine in one strike");
	}

	// the first hour, played
	const IslandDesc& is = content.Island;
	glm::vec2 home{ 0.0f };
	for (const Placement& p : content.Layout) if (p.Element == "workbench") home = WorldToPlan(p.X, p.Z);
	const Zone* z2 = is.FindZone("pinar");
	Player bot{ g, content };
	bot.Chute = chute;
	bot.Trip = z2 ? glm::length(z2->Center - home) : 40.0f;   // straight line; the path winds a little more
	{
		glm::vec2 box{ 0.0f };
		for (const Placement& p : content.Layout) if (p.Element == content.Econ.SaleElement) box = { p.X, p.Z };
		float best = 1e9f;
		for (size_t i = 0; i < g.Nodes.size(); ++i)
			if (g.Nodes[i].Element == "stone_rock" && g.ZoneOpen(g.Nodes[i].Zone))
			{
				bot.Rocks.push_back({ static_cast<int>(i), glm::length(g.Nodes[i].At - box) });
				if (glm::length(g.Nodes[i].At - box) < best) { best = glm::length(g.Nodes[i].At - box); bot.Rock = static_cast<int>(i); }
			}
		std::sort(bot.Rocks.begin(), bot.Rocks.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
		bot.RockTrip = best;
		std::printf("the opening: the boulder %.1f m from the box\n", best);
	}
	std::printf("trip: %.0f m from the shelf's middle to the workbench, %.1f s down carrying and %.1f s up\n", bot.Trip, bot.Trip / content.Hand.CarrySpeed,
		bot.Trip / content.Hand.WalkSpeed);

	// the goals' times, the first automation and the axe
	std::vector<float> built(g.Sites.size(), -1.0f);
	float tAxe = -1.0f;
	int spent = 0;
	// the mill: every goal before hito 1 (the flume comes after it)
	const auto allBuilt = [&] { for (const SiteInstance& st : g.Sites) if (!st.Built && st.Target->Hito.empty()) return false; return true; };
	// a round of the wood as an incremental is played (propuesta-economia-incremental.md): fell, cut, plane and sell everything; then the next work
	// the moment its whole price is there, else the generator that pays back fastest, if it pays itself back before the work could be paid without it; the axe
	const int h1 = g.HitoIndex("hito1");
	int hitoPayments = 0;
	const auto work = [&]
	{
		bot.FetchLogs();
		g.Drop();
		bot.CutAll(g.Sites[static_cast<size_t>(better)].Built ? better : workbench);
		const int held = g.Owns("axe") ? 0 : std::min(15, g.Count("plank"));   // (the axe asks 15 planks)
		if (g.Sites[static_cast<size_t>(planer)].Built && g.Count("plank") > held) g.Queue("planed", g.Count("plank") - held);
		g.Stock["plank"] -= held;
		while (g.CanSell()) g.Sell();
		g.Stock["plank"] += held;
		if (g.Sites[static_cast<size_t>(better)].Built && !g.Owns("axe") && g.Craft("axe", workbench)) tAxe = g.Clock;
		double owe = 1e18;
		const Meta meta = g.CurrentMeta();
		if (meta.What == Meta::Kind::Site)
		{
			const SiteInstance& st = g.Sites[static_cast<size_t>(meta.Index)];
			owe = st.Target->Amount - st.Delivered;
			if (g.Count("coin") >= owe && g.CanDeliver(meta.Index)) { g.Deliver(meta.Index); return; }
		}
		else if (meta.What == Meta::Kind::Hito && meta.Index == h1 && !g.Hitos[static_cast<size_t>(h1)].Paid)
		{
			owe = g.HitoNeeded(h1);
			if (g.Count("coin") >= owe && g.CanPayHito(h1)) { g.PayHito(h1); ++hitoPayments; return; }
		}
		for (bool bought = true; bought;)
		{
			bought = false;
			const Economy::Generator* best = nullptr;
			for (const Economy::Generator& gen : content.Econ.Generators)
				if (g.GenOpen(gen.Id) && (!best || g.GenCost(gen.Id) / (gen.PerSecond * g.GenMultiplier(gen.Id)) < g.GenCost(best->Id) / (best->PerSecond * g.GenMultiplier(best->Id))))
					best = &gen;
			// worth it only if it pays itself back before the work could be paid without it (the active wood counted as ~5 coins a second)
			if (!best) break;
			const double cost = g.GenCost(best->Id), gain = best->PerSecond * g.GenMultiplier(best->Id), rate = g.CoinsPerSecond() + 5.0;
			if (cost / gain < std::max(0.0, owe - g.Count("coin") + cost) / rate && g.BuyGen(best->Id)) bought = true;
		}
	};
	while ((!allBuilt() || !g.Owns("axe")) && g.Clock < 7200.0f)
	{
		if (!g.Sites[static_cast<size_t>(workbench)].Built && bot.Rock >= 0)
		{
			// the first minutes: stones to the box, the first perks, then the coins to the workbench
			bot.StoneRun();
			spent += bot.BuyPerks();
			if (g.Count("coin") >= g.Sites[static_cast<size_t>(workbench)].Target->Amount && g.CanDeliver(workbench)) g.Deliver(workbench);
			if (g.Sites[static_cast<size_t>(workbench)].Built) built[static_cast<size_t>(workbench)] = g.Clock;
			continue;
		}
		work();
		spent += bot.BuyPerks();
		for (size_t i = 0; i < g.Sites.size(); ++i) if (built[i] < 0.0f && g.Sites[i].Built) built[i] = g.Clock;
	}

	auto mins = [](float s) { return s / 60.0f; };
	std::printf("first sale %.0f s, first perk %.0f s; axe %.1f min; goals:", bot.FirstSale, bot.FirstPerk, mins(tAxe));
	for (size_t i = 0; i < g.Sites.size(); ++i) std::printf(" %s %.1f", g.Sites[i].Target->Id.c_str(), mins(built[i]));
	std::printf(" min\nlogs down the chute %d, logs sawn by the water saw %d\n", bot.Chuted, g.AutoWorked);
	for (size_t i = 0; i < g.Sites.size(); ++i) if (!g.Sites[i].Target->Hito.empty()) built[i] = -1.0f;
	std::printf("perks bought:");
	for (const auto& [id, level] : g.PerkLevel) std::printf(" %s %d", id.c_str(), level);
	std::printf(" (%d coins of %d earned); %d strikes, %d trips, %d pines felled (planted %d); %.1f min walking, %.1f waiting\n", spent, g.CoinsEarned, g.TotalStrikes, bot.Trips,
		bot.Felled, bot.Planted, mins(bot.WalkSeconds), mins(bot.WaitSeconds));
	const auto& targets = content.Econ;
	(void)targets;
	Expect(bot.FirstSale > 0.0f && bot.FirstSale < 45.0f, "the first coins before 45 s");
	Expect(bot.FirstPerk > 0.0f && bot.FirstPerk < 120.0f, "the first perk before 2 minutes");
	Expect(built[static_cast<size_t>(workbench)] > 0.0f && built[static_cast<size_t>(workbench)] < 6.0f * 60.0f, "the workbench, the first purchase, before minute 6 (GDD 4-6)");
	Expect(built[static_cast<size_t>(chute)] > 0.0f && built[static_cast<size_t>(chute)] < 20.0f * 60.0f, "the chute before minute 20");
	Expect(tAxe > built[static_cast<size_t>(better)], "the axe after the saw bench");
	Expect(built[static_cast<size_t>(waterSaw)] > 0.0f, "the water saw is built (it saws alone: checked once hito 1 is paid)");
	Expect(allBuilt() && g.Clock < 60.0f * 60.0f, "every goal of the mill within the hour");
	std::printf("generators bought:");
	for (const auto& [id, n] : g.GenOwned) std::printf(" %s %d", id.c_str(), n);
	std::printf("; %.1f coins a second from them\n", g.CoinsPerSecond());
	Expect(bot.Felled > shelf + big, "it takes more pines than the shelf holds: the regrowth is part of the loop");

	// hito 1, the forest and the log flume (instrucciones 2026-12-18 section 9, step 3)
	{
		Expect(h1 == 0 && g.Hitos.size() == content.Econ.Hitos.size(), "the hitos stand in the game, hito 1 first");
		if (h1 < 0) { std::printf("FAILED (%d failures)\n", g_Failures); return 1; }
		HitoInstance& hito = g.Hitos[static_cast<size_t>(h1)];
		const int need = hito.Def->Cost.count("coin") ? hito.Def->Cost.at("coin") : 0;
		Expect(g.CurrentMeta().What == Meta::Kind::Hito && g.CurrentMeta().Index == h1 && g.CurrentSiteIndex() < 0, "with the mill complete the goal is hito 1; the flume waits for it");
		int forestPine = -1;
		for (size_t i = 0; i < g.Nodes.size() && forestPine < 0; ++i) if (g.Nodes[i].Zone == "bosque" && g.Nodes[i].Element == "pine_big") forestPine = static_cast<int>(i);
		Expect(forestPine >= 0 && !g.CanStrike(forestPine) && !g.ZoneOpen("bosque"), "the forest's big pines cannot be struck before hito 1");
		// a game whose hitos are not offered yet: nothing to pay
		{
			Game fresh;
			fresh.Start(content, content.Layout);
			fresh.Stock["plank"] = 500;
			Expect(!fresh.HitoOffered(h1) && !fresh.CanPayHito(h1) && fresh.PayHito(h1) == 0, "hito 1 is not offered before the mill is complete");
			for (int i = 1; i < static_cast<int>(fresh.Hitos.size()); ++i) Expect(!fresh.HitoOffered(i), "the later hitos are not in this version yet");
		}

		// the planks for hito 1: the ledge's wood through the mill, paid at the pillar as they come (in parts)
		const float tMill = g.Clock;
		while (!hito.Paid && g.Clock < tMill + 3600.0f) work();
		const int payments = hitoPayments;
		const float tPaid = g.Clock;
		Expect(hito.Paid && hito.Delivered["coin"] == need, "hito 1 paid: " + std::to_string(need) + " coins");
		Expect(g.AutoWorked > 0, "the water saw saws the pile alone while hito 1 is paid");
		Expect(!g.ZoneOpen("bosque") && g.HitoProgress(h1) == 0.0f, "paid, its work starts: the forest is still closed");
		while (!g.HitoOpen("hito1") && g.Clock < tPaid + 600.0f)
		{
			g.Tick(0.25f);
			if (g.Clock - tPaid > 0.5f * hito.Def->WorkSeconds && g.Clock - tPaid < 0.5f * hito.Def->WorkSeconds + 0.3f)
				Expect(g.HitoProgress(h1) > 0.4f && g.HitoProgress(h1) < 0.6f && !g.ZoneOpen("bosque"), "half way through its work");
		}
		const float tOpen = g.Clock;
		Expect(g.HitoOpen("hito1") && std::fabs(tOpen - tPaid - hito.Def->WorkSeconds) < 0.5f && g.HitosOpened == 1, "the work takes its seconds and opens the hito");
		Expect(g.ZoneOpen("bosque") && g.CanStrike(forestPine), "the forest opens: its big pines can be felled");
		Expect(g.CurrentMeta().What == Meta::Kind::Site && g.CurrentSiteIndex() == flume, "after hito 1 the goal is the log flume");

		// the forest before the flume: its big pines carried down the climb to the mill (the path's length, not a straight line)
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
		const float inside = 6.0f;   // from the forest's edge to its pines
		bot.Zone = "bosque";
		bot.Chute = -1;
		bot.Trip = atForest - atBench + nearest + inside;
		std::printf("forest trip: %.0f m down the climb from the forest to the workbench, %.1f s carrying\n", bot.Trip, bot.Trip / g.Stats().Carry);
		Expect(bot.Trip > 50.0f, "carrying the forest's logs down to the mill is a long way");
		const auto made = [&] { return 3 * (g.Crafted + g.AutoWorked); };   // planks made (a log is 3 planks at every station)
		const float window = 300.0f;
		// the player's own wood is measured: the generators' automatons are taken off the island while it is (and come back after)
		const std::map<std::string, int> gens = g.GenOwned;
		const auto noBots = [&] { for (const Economy::Generator& gen : content.Econ.Generators) if (!gen.Bot.empty()) g.GenOwned[gen.Id] = 0; g.Bots.clear(); };
		noBots();
		while (g.Lines["planed"].Queued > 0) g.Tick(1.0f);   // (the planer's queue of the mill done: only planks are counted)
		const float t0 = g.Clock;
		const int made0 = made();
		const int felled0 = bot.Felled;
		while (g.Clock < t0 + window)
		{
			bot.FetchLogs();
			g.Drop();
			bot.CutAll(0);
		}
		for (int k = 0; k < 60; ++k) g.Tick(1.0f);   // what was queued is made
		const float before = static_cast<float>(made() - made0) / ((g.Clock - t0) / 60.0f);
		g.GenOwned = gens;
		Expect(bot.Felled > felled0, "big pines felled in the forest");

		// the flume: its 80 planks, then the logs at its mouth float down to the water saw
		while (!g.Sites[static_cast<size_t>(flume)].Built && g.Clock < t0 + 3600.0f)
		{
			work();
		}
		const float tFlume = g.Clock;
		std::printf("at the flume: generators");
		for (const auto& [id, n] : g.GenOwned) std::printf(" %s %d", id.c_str(), n);
		std::printf("; %.0f coins a second, %d earned\n", g.CoinsPerSecond(), g.CoinsEarned);
		Expect(g.Sites[static_cast<size_t>(flume)].Built, "the log flume is built");
		bot.FlumeSite = flume;
		while (g.Lines[content.Hand.CutOutput].Queued > 0 && g.Clock < tFlume + 600.0f) g.Tick(1.0f);   // the mill's queue emptied first
		noBots();
		const float t1 = g.Clock;
		const int made1 = made(), landed1 = g.FlumeArrived;
		while (g.Clock < t1 + window) bot.FetchToFlume();
		for (int k = 0; k < 60; ++k) g.Tick(1.0f);
		const float after = static_cast<float>(made() - made1) / ((g.Clock - t1) / 60.0f);
		g.GenOwned = gens;
		Expect(bot.Flumed > 0 && g.FlumeArrived - landed1 == bot.Flumed && g.Floating.empty(), "every log dropped at the mouth floated down to the water saw");
		Expect(g.CurrentMeta().What == Meta::Kind::End, "with the flume built this version ends");
		Expect(g.StepsDone == static_cast<int>(content.Econ.Steps.size()), "the steps list on the left is done in order by the end of this version (propuesta-progresion 3)");
		std::printf("hito 1: offered at %.1f min, paid at %.1f min (%d deliveries), the forest open at %.1f min; the flume built at %.1f min\n", mins(tMill), mins(tPaid),
			payments, mins(tOpen), mins(tFlume));
		std::printf("the forest's planks a minute: %.1f carrying the logs down the climb, %.1f with the flume (%d logs floated down; the water saw saws one every %.0f s)\n",
			before, after, bot.Flumed, content.Hand.AutoRecipes.empty() ? 0.0f : content.Hand.AutoRecipes.front().Seconds);
		Expect(after > before * 1.5f, "the flume takes the climb's pain away: more planks a minute from the forest");
	}

	if (g_Failures == 0)
	{
		std::printf("OK (0 failures)\n");
		return 0;
	}
	std::printf("FAILED (%d failures)\n", g_Failures);
	return 1;
}
