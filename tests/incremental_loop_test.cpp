// La isla que se hace sola (branch `incremental`): the manual loop of step 2 (instrucciones 2026-12-18 section 9) played by a script, without a
// window, on the real content: fell the small pines a strike at a time, carry each log down, build the workbench, make the flint axe, cut
// at the bench, build the improved bench and the shed, planting every stump. It checks the strike model of sistema-golpes.md (10 strikes
// a pine by hand, 3 with flint, 2 at Filo de la casa II), the first hour's curve to the shed (30 / 3 / 22 / 100 strikes), that the pines
// of the shelf and their replanting reach the shed, and the trade pricing of the perks; and it prints the time it would take.
//
//     GBRenderTests incremental_loop [content dir]
#include "Game.h"
#include "IncrementalData.h"
#include "IslandShape.h"
#include <cmath>
#include <cstdio>
#include <string>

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

	// A player by script on the shelf of the small pines (only those can be reached before hito 1).
	struct Player
	{
		Game& G;
		const Content& C;
		float WalkSeconds = 0.0f, WaitSeconds = 0.0f;
		int Felled = 0, Planted = 0;
		float TripSeconds = 0.0f;   // one log down and back up

		// Fells the next standing pine of the shelf, carries its log home and plants its stump. False when none stands (wait for one).
		bool FellOne()
		{
			for (size_t i = 0; i < G.Nodes.size(); ++i)
			{
				NodeInstance& n = G.Nodes[i];
				if (n.Zone != "arbolitos" || n.Element != "pine" || n.State != NodeState::Standing) continue;
				while (G.CanStrike(static_cast<int>(i)))
				{
					G.Strike(static_cast<int>(i), 0.99f, 0.99f);
					G.Tick(G.Stats().Interval);
				}
				G.Tick(C.Hand.FallSeconds + 0.01f);
				G.PickUp(static_cast<int>(i));
				if (G.Plant(static_cast<int>(i))) ++Planted;
				++Felled;
				G.Tick(TripSeconds);
				WalkSeconds += TripSeconds;
				return true;
			}
			return false;
		}

		// Fells until a log is in the arms (waiting for the replanted pines when the shelf is bare).
		void GetLog()
		{
			while (!FellOne())
			{
				G.Tick(5.0f);
				WaitSeconds += 5.0f;
				if (G.Clock > 7200.0f) return;
			}
		}

		void CutAll(int site)
		{
			while (G.CanCut(site))
			{
				G.Cut(site, 0.99f);
				G.Tick(G.Stats().Interval);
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
	int shelf = 0;
	for (const NodeInstance& n : g.Nodes) shelf += n.Zone == "arbolitos" && n.Element == "pine";
	std::printf("loop: %zu nodes (%d small pines on the shelf), %zu sites:", g.Nodes.size(), shelf, g.Sites.size());
	for (const SiteInstance& s : g.Sites) std::printf(" %s(%d %s)", s.Def->Id.c_str(), s.Target->Amount, s.Target->Resource.c_str());
	std::printf("\n");
	Expect(shelf >= 12 && shelf <= 20, "12 to 20 small pines on the shelf (diseno-nivel-isla Z2)");
	const int workbench = FindSite(g, "workbench"), better = FindSite(g, "better_saw_bench"), shed = FindSite(g, "shed");
	Expect(workbench == 0 && better == 1 && shed == 2, "the sites in the goals' order: workbench, improved bench, shed");
	if (workbench < 0 || better < 0 || shed < 0) { std::printf("FAILED (%d failures)\n", g_Failures); return 1; }

	// sistema-golpes.md 2: strikes per pine by tool
	Expect(g.StrikesToFell("pine", g.Stats()) == 10, "a pine takes 10 strikes by hand");
	const HandStats hands = g.Stats();
	Expect(std::fabs(hands.Interval - 0.45f) < 1e-4f && hands.CarryLog == 1, "a strike every 0.45 s, one log in the arms");

	// the trip that teaches the game: down from the shelf to the workbench and back up empty (diseno-nivel-isla: 35 m, 11 s carrying)
	const IslandDesc& is = content.Island;
	glm::vec2 bench{ 0.0f };
	for (const Placement& p : content.Layout) if (p.Element == "workbench") bench = WorldToPlan(p.X, p.Z);
	const Zone* z2 = is.FindZone("arbolitos");
	const float trip = z2 ? glm::length(z2->Center - bench) : 40.0f;   // straight line; the path winds a little more
	Player bot{ g, content };
	bot.TripSeconds = trip / content.Hand.CarrySpeed + trip / 3.4f;
	std::printf("trip: %.0f m from the shelf's middle to the workbench, %.1f s down carrying and %.1f s up\n", trip, trip / content.Hand.CarrySpeed, trip / 3.4f);

	// 1. the workbench: three logs by hand
	int mark = g.TotalStrikes;
	while (!g.Sites[static_cast<size_t>(workbench)].Built && g.Clock < 7200.0f)
	{
		bot.GetLog();
		g.Deliver(workbench);
	}
	const int s1 = g.TotalStrikes - mark;
	Expect(g.Sites[static_cast<size_t>(workbench)].Built, "the workbench is built from three logs");

	// 2. the flint axe: the loose flint rock of the slope, three strikes by hand, made at the workbench
	mark = g.TotalStrikes;
	int flint = -1;
	for (size_t i = 0; i < g.Nodes.size(); ++i) if (g.Nodes[i].Element == "flint_vein" && g.Nodes[i].Zone == "cuesta") flint = static_cast<int>(i);
	Expect(flint >= 0, "the flint rock is on the slope (the antechamber of its age)");
	while (flint >= 0 && g.Count("flint") == 0 && g.TotalStrikes - mark < 50) g.Strike(flint, 0.99f, 0.99f);
	const int s2 = g.TotalStrikes - mark;
	Expect(g.CraftableAt(workbench) == "flint" && g.Craft("flint", workbench), "the flint axe is made at the workbench");
	Expect(g.StrikesToFell("pine", g.Stats()) == 3, "a pine takes 3 strikes with flint");

	// 3. the improved bench: 10 planks, a strike per plank at the workbench
	mark = g.TotalStrikes;
	while (!g.Sites[static_cast<size_t>(better)].Built && g.Clock < 7200.0f)
	{
		if (g.Count("plank") >= 10) { g.Deliver(better); break; }
		bot.GetLog();
		g.Drop();
		while (g.Count("plank") < 10 && g.CanCut(workbench)) { g.Cut(workbench, 0.99f); g.Tick(g.Stats().Interval); }
	}
	const int s3 = g.TotalStrikes - mark;
	Expect(g.Sites[static_cast<size_t>(better)].Built, "the improved bench is built from 10 planks");

	// 4. the shed: 60 planks, two strikes a log at the improved bench, delivered as they come
	mark = g.TotalStrikes;
	while (!g.Sites[static_cast<size_t>(shed)].Built && g.Clock < 7200.0f)
	{
		bot.CutAll(better);
		g.Deliver(shed);
		if (g.Sites[static_cast<size_t>(shed)].Built) break;
		bot.GetLog();
		g.Drop();
	}
	const int s4 = g.TotalStrikes - mark;
	Expect(g.Sites[static_cast<size_t>(shed)].Built, "the shed is built: the pines of the shelf and their replanting are enough");

	std::printf("curve (strikes): workbench %d, flint %d, improved bench %d, shed %d, total %d (sistema-golpes.md 4: 30 / 3 / 22 / 100, 155)\n", s1, s2, s3, s4,
		s1 + s2 + s3 + s4);
	std::printf("pines felled %d (planted %d), %.1f min in all: %.1f striking, %.1f walking, %.1f waiting for the replanted pines\n", bot.Felled, bot.Planted,
		g.Clock / 60.0f, (g.Clock - bot.WalkSeconds - bot.WaitSeconds) / 60.0f, bot.WalkSeconds / 60.0f, bot.WaitSeconds / 60.0f);
	Expect(s1 == 30 && s2 == 3, "the workbench takes 30 strikes and the flint 3");
	Expect(s3 >= 21 && s3 <= 23, "the improved bench takes about 22 strikes");
	Expect(s4 >= 97 && s4 <= 104, "the shed takes about 100 strikes");
	Expect(bot.Felled >= 27 && bot.Felled > shelf, "it takes more pines than the shelf holds: planting is part of the loop");

	// the perks (sistema-golpes.md 3): the panel shows the effect in strikes, the first branch bought is the trade
	Game p;
	p.Start(content, content.Layout);
	p.ToolId = "flint";
	p.Stock["plank"] = 1000;
	const HandStats now = p.Stats(), edge2 = p.StatsWith("house_edge", 2), edge1 = p.StatsWith("house_edge", 1);
	std::printf("perks: strikes per pine with flint %d, Filo I %d, Filo II %d; gloves I: %.2f -> %.2f s a strike\n", p.StrikesToFell("pine", now), p.StrikesToFell("pine", edge1),
		p.StrikesToFell("pine", edge2), now.Interval, p.StatsWith("esparto_gloves", 1).Interval);
	Expect(p.StrikesToFell("pine", edge1) == 3 && p.StrikesToFell("pine", edge2) == 2, "Filo de la casa: 3 strikes a pine at level I, 2 at level II");
	Expect(std::fabs(p.StatsWith("esparto_gloves", 1).Interval - 0.375f) < 0.01f, "Guantes de esparto I: 0.45 -> 0.38 s a strike");
	Expect(p.Offer("esparto_gloves").Cost == 20 && p.Offer("house_edge").Cost == 25, "level I costs as listed before any trade");
	Expect(p.Buy("esparto_gloves") && p.Trade == "rhythm", "the first perk bought sets the trade");
	Expect(p.Offer("esparto_gloves").Cost == 45, "the trade's branch costs 0.75 x and each level 3 x (20 x 3 x 0.75 = 45)");
	Expect(p.Offer("house_edge").Cost == 38, "the other branches cost 1.5 x (25 x 1.5 = 37.5 -> 38)");
	Expect(p.StatsWith("woodcutter", 1).CarryLog == 2, "Hombro de leñador: one more log in the arms");
	for (int i = 0; i < 6; ++i) p.Buy("keen_ear");
	Expect(p.PerkLevel["keen_ear"] == 3 && std::fabs(p.Stats().Crit - 0.3f) < 1e-4f, "crit chance caps at 30 %");
	// a crit is worth three strikes
	const int pine = [&] { for (size_t i = 0; i < p.Nodes.size(); ++i) if (p.Nodes[i].Element == "pine") return static_cast<int>(i); return -1; }();
	const StrikeResult crit = p.Strike(pine, 0.0f, 0.99f);
	Expect(crit.Crit && std::fabs(crit.Damage - p.Stats().Damage * content.Hand.CritMultiplier) < 1e-3f, "a crit strike does x3 damage");

	if (g_Failures == 0)
	{
		std::printf("OK (0 failures)\n");
		return 0;
	}
	std::printf("FAILED (%d failures)\n", g_Failures);
	return 1;
}
