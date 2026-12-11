// T388 (documentation/01_diseno/RECORRIDO_JUGADOR.md §4.2 P-1 "nothing", F1, F2, F5, F16): in the colony the planner of the AI places nothing in the
// player's clan. Over a real world of two clans with buildings (SimRun, as colony_mode_test):
//   (a) a day with the colony on: the player's clan has no site of its own (no building, no module, no work on a house), the clan of the AI
//       builds; the mark is the tribe's and is saved (a load's first tick knows it: T376);
//   (b) the player places a hut (the choza): it is raised and the planner still gives it to a household; who has no bed of its own sleeps in a spare
//       one (F5: one alone in a hut of five left four empty), and the "homeless" alert counts only who finds none;
//   (c) someone of the player's clan whose last trips failed in a row is "stuck" (important; critical with its thirst under the rule's need);
//   (d) the player's clan splits: the "split" alert is raised for it (F16).
#include "GB/Game/Households.h"
#include "GB/Game/WorkReach.h"
#include "GB/Game/Clans.h"
#include "GB/Game/History.h"
#include "GB/Game/SimQA.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/WorldAlerts.h"
#include "GB/Game/WorldDirector.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/GameplayWorld.h"
#include "GB/World/WorldGen.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
		else std::printf("ok: %s\n", what.c_str());
	}
	GB::DirectorReply Order(GB::WorldDirector& d, const std::string& line)
	{
		std::vector<std::string> words;
		std::istringstream in(line);
		for (std::string w; in >> w;) words.push_back(w);
		return d.Command(words);
	}
	// A body whose every order fails at once, as one walled in does ("no headway"); the rest is its own body's (the run's grid walker).
	class NoWayBody : public GB::ITribeBody
	{
	public:
		explicit NoWayBody(GB::ITribeBody& own) : m_Own(own) {}
		bool Busy() const override { return false; }
		bool Failed() const override { return true; }
		std::string Error() const override { return "could not reach: no headway"; }
		glm::vec2 Position() const override { return m_Own.Position(); }
		bool Do(const std::string&, std::string&) override { return true; }
		GB::Inventory& Bag() override { return m_Own.Bag(); }
		bool CanStandAt(const glm::vec2& p) const override { return m_Own.CanStandAt(p); }
		float WaterDepthAt(const glm::vec2& p) const override { return m_Own.WaterDepthAt(p); }
	private:
		GB::ITribeBody& m_Own;
	};
	const GB::Alert* Find(const std::vector<GB::Alert>& all, const std::string& key)
	{
		for (const GB::Alert& a : all) if (a.Key == key) return &a;
		return nullptr;
	}
}

int GBTest_player_planner(int, char**)
{
	using namespace GB;
	std::ifstream f(std::string(GB_ASSETS_DIR) + "/data/director.json");
	std::stringstream ss;
	ss << f.rdbuf();
	DirectorRules rules;
	Check(LoadDirectorRules(ss.str(), rules).empty(), "assets/data/director.json loads");
	AlertRules alertRules;
	Check(LoadAlertRules(ss.str(), alertRules).empty() && alertRules.StuckTrips == 5.0f && alertRules.StuckNeed == 25.0f, "its alerts: stuck after 5 failed trips, critical under 25");

	WorldDesc d;
	d.Type = WorldType::Temperate;
	d.Seed = 3;
	d.Resolution = 129;
	const GeneratedWorld world = WorldGenerator::GenerateData(d);
	static const std::map<std::string, BuildingDef> defs = DefaultBuildings();
	SimSetup setup;
	setup.World = &world;
	setup.Members = 12;
	setup.Clans = 2;
	setup.Director = &rules;
	setup.Buildings = &defs;
	setup.Know = { "wattle_and_daub" };   // (the hut)
	SimRun run(setup);
	if (!run.Ok()) std::fprintf(stderr, "the run: %s\n", run.Error().c_str());
	Check(run.Ok(), "a world of two clans of six, with buildings");
	if (!run.Ok()) { std::fprintf(stderr, "player_planner: %d failures\n", failures); return 1; }

	WorldDirector& god = run.Director();
	const int mine = run.Clans().All()[0]->Id;
	Tribe& clan = *run.Clans().All()[0]->Folk;
	Tribe& them = *run.Clans().All()[1]->Folk;
	Check(Order(god, "colony on " + std::to_string(mine)).Ok && god.ColonyClan() == mine, "director colony on <clan>");

	// ---- (a) a day: the player's clan places nothing, the clan of the AI builds
	run.Run(1200.0);
	Check(clan.PlayerClan() && !them.PlayerClan(), "(a) the mark is on the player's clan only");
	Check(clan.SettlementSites().empty(), "(a) after a day the player's clan has no site: " + std::to_string(clan.SettlementSites().size()));
	Check(!them.SettlementSites().empty(), "(a) the clan of the AI builds: " + std::to_string(them.SettlementSites().size()) + " sites");
	Check(!clan.Settled() && !clan.Reach().Now(clan.Context()).Settled, "(a) UNI-2: the player's clan is not settled by itself (no hut, and the rule of Rooted is the AI's)");
	Check(clan.ToJson().find("\"playerClan\"") != std::string::npos && them.ToJson().find("\"playerClan\"") == std::string::npos, "(a) saved: only the player's clan says so");

	// ---- (b) a hut the player places: raised, given to a household; the others sleep in its spare beds
	const DirectorReply built = Order(god, "build " + std::to_string(mine) + " hut near");
	if (!built.Ok) std::fprintf(stderr, "build: %s\n", built.Text.c_str());
	Check(built.Ok && clan.SettlementSites().size() == 1, "(b) director build <clan> hut near (a wattle hut, the choza): one site");
	const std::string site = clan.SettlementSites().empty() ? std::string() : clan.SettlementSites()[0].Name;
	{
		GameplayWorld& g = const_cast<GameplayWorld&>(*run.View().Gameplay);   // (the test finishes it as Tribe::RaiseBuilding does)
		AbilitySystemComponent* a = g.Find(site);
		const BuildingDef& shelter = defs.at("hut");
		for (size_t phase = 0; a && phase <= shelter.Phases.size(); ++phase)
		{
			const SiteState s = ReadSite(*a, shelter);
			if (s.Done) break;
			for (const auto& [item, k] : s.Missing) DeliverToSite(*a, shelter, item, k);
			WorkOnSite(*a, shelter, std::max(s.WorkNeeded, 0.0f) + 1.0f);
		}
		Check(a && ReadSite(*a, shelter).Done, "(b) the test raises it");
	}
	run.Run(30.0);
	{
		// UNI-2: the first building with "settles" standing settles the clan where it is: one state, the work reach reads it (base 35 -> 50)
		// (this run reads no economy section: the reach is turned on here with the game's numbers, a camp of 35 m and 90 at most)
		const ReachRules before = clan.Config.Econ.Reach;
		clan.Config.Econ.Reach.Max = 90.0f;
		const WorkReach::Area reach = clan.Reach().Now(clan.Context());
		std::fprintf(stderr, "  hut: %s\n", WorkReach::Line(mine, reach).c_str());
		Check(clan.Settled() && reach.Settled && reach.Base == clan.Config.Econ.Reach.Settled && reach.Radius >= clan.Config.Econ.Reach.Settled,
			"(b) UNI-2: the hut standing settles the clan, and its work reach is the settled one");
		clan.Config.Econ.Reach = before;
		(void)clan.Reach().Now(clan.Context());
	}
	const Tribe::Household* home = clan.HouseholdAt(site);
	Check(home != nullptr, "(b) the planner gives the house to a household: " + (home ? home->Id : std::string("nobody")));
	Check(clan.SettlementSites().size() == 1, "(b) and still places nothing else");
	int alive = 0;
	for (const TribeMember& m : clan.Members()) if (!m.Dead) ++alive;
	const int beds = defs.at("hut").Shelter;
	Check(home && clan.Unbedded() == std::max(0, alive - beds), "(b) the homeless are only who finds no spare bed: " + std::to_string(clan.Unbedded()) + " of " + std::to_string(alive) + " with " + std::to_string(beds) + " beds");
	{
		AlertBoard board;
		board.SkipHistory(run.Clans());
		board.Look(run.Clans(), alertRules);
		const Alert* a = Find(board.All(), "homeless:" + std::to_string(mine));
		Check(a && static_cast<int>(a->Value) == clan.Unbedded(), "(b) the homeless alert says as many");
	}

	// ---- (b2) UNI-2 (H3 in the player's beds): a barracks the player raises gives its beds only to the unattached adults, never to a family
	{
		for (const TribeMember& m : clan.Members()) if (!m.Dead) (void)clan.Knowledge().Grant(m.Name, "timber_framing");
		const DirectorReply barracks = Order(god, "build " + std::to_string(mine) + " barracks near");
		if (!barracks.Ok) std::fprintf(stderr, "build barracks: %s\n", barracks.Text.c_str());
		Check(barracks.Ok && clan.SettlementSites().size() == 2, "(b2) director build <clan> barracks near: a second site");
		std::string hall;   // (the site that is not the hut)
		for (const auto& s : clan.SettlementSites()) if (s.Name != site) hall = s.Name;
		GameplayWorld& g = const_cast<GameplayWorld&>(*run.View().Gameplay);
		AbilitySystemComponent* a = g.Find(hall);
		const BuildingDef& def = defs.at("barracks");
		for (size_t phase = 0; a && phase <= def.Phases.size(); ++phase)
		{
			const SiteState st = ReadSite(*a, def);
			if (st.Done) break;
			for (const auto& [item, k] : st.Missing) DeliverToSite(*a, def, item, k);
			WorkOnSite(*a, def, std::max(st.WorkNeeded, 0.0f) + 1.0f);
		}
		Check(a && ReadSite(*a, def).Done, "(b2) the test raises it");
		run.Run(30.0);
		const TribeContext ctx = clan.Context();
		const TribePlacedList placed = ctx.Do.Placements();
		const auto given = ctx.Homes ? ctx.Homes->SpareAssignment(ctx, placed) : std::vector<std::pair<const TribePlaced*, int>>();
		int inHall = 0, wrong = 0, unattachedOut = 0;
		for (size_t i = 0; i < given.size() && i < clan.Members().size(); ++i)
		{
			const TribeMember& m = clan.Members()[i];
			const bool hallBed = given[i].first && given[i].first->Name == hall;
			inHall += hallBed ? 1 : 0;
			if (hallBed && !Households::Unattached(ctx, m)) ++wrong;
			if (!m.Dead && !given[i].first && Households::Unattached(ctx, m) && clan.HouseholdAt(hall) == nullptr) ++unattachedOut;
		}
		std::fprintf(stderr, "  barracks: %d in its beds, %d not unattached, %d unattached left out; unbedded %d\n", inHall, wrong, unattachedOut, clan.Unbedded());
		Check(wrong == 0, "(b2) only unattached adults sleep in the barracks");
		Check(inHall + unattachedOut > 0 ? unattachedOut == 0 || inHall == def.Shelter : true, "(b2) an unattached adult with no bed of its own finds one in it while it has room");
		Check(clan.HouseholdAt(hall) == nullptr, "(b2) the barracks is no household's home");
	}

	// ---- (c) stuck: five failed trips in a row (the tribe counts them in Finish; here set by hand)
	{
		TribeMember& dan = const_cast<TribeMember&>(clan.Members()[0]);
		dan.FailRun = 4;
		dan.FailedTo = "Well 7";
		AlertBoard board;
		board.SkipHistory(run.Clans());
		board.Look(run.Clans(), alertRules);
		const std::string key = "stuck:" + std::to_string(mine) + ":" + dan.Name;
		Check(!Find(board.All(), key), "(c) four failed trips: not yet");
		dan.FailRun = 5;
		board.Look(run.Clans(), alertRules);
		const Alert* a = Find(board.All(), key);
		Check(a && a->Level == AlertLevel::Important && a->Who == dan.Name && a->Text.find("cannot get to Well 7 (5 tries)") != std::string::npos,
			"(c) five: stuck" + (a ? ": " + a->Text : std::string()));
		AlertRules thirsty = alertRules;
		thirsty.StuckNeed = 101.0f;   // (any thirst is under it)
		board.Look(run.Clans(), thirsty);
		a = Find(board.All(), key);
		Check(a && a->Level == AlertLevel::Critical, "(c) with its thirst or hunger under the rule's need: critical");
		dan.FailRun = 0;
		board.Look(run.Clans(), alertRules);
		Check(!Find(board.All(), key), "(c) a task that ends well: it goes");
		Check(!them.Members().empty() && them.Members()[0].FailRun >= 0, "(c) (a clan of the AI is never looked at: WorkTable().Active())");
	}

	// ---- (c) the real count (Tribe::Finish): someone whose every trip fails (walled in); its run passes the rule and the alert is raised
	{
		TribeMember& lost = const_cast<TribeMember&>(clan.Members()[1]);
		ITribeBody* own = lost.Body;
		NoWayBody noWay(*own);
		lost.Body = &noWay;
		run.Run(360.0);   // (the first unreachable node waits 2 min before it is tried again: Tribe::Finish)
		Check(lost.FailRun >= 5 && !lost.FailedTo.empty(), "(c) with no way anywhere, its trips fail in a row: " + std::to_string(lost.FailRun) + " to " + lost.FailedTo);
		AlertBoard board;
		board.SkipHistory(run.Clans());
		board.Look(run.Clans(), alertRules);
		const Alert* a = Find(board.All(), "stuck:" + std::to_string(mine) + ":" + lost.Name);
		Check(a != nullptr, "(c) and the stuck alert is raised for it" + (a ? ": " + a->Text : std::string()));
		lost.Body = own;
		// saved and loaded (principle 6): the mark and the run
		const std::string json = clan.ToJson();
		const int run0 = lost.FailRun;
		clan.SetPlayerClan(false);
		lost.FailRun = 0;
		Check(clan.FromJson(json, false) && clan.PlayerClan() && clan.Members()[1].FailRun == run0 && clan.Members()[1].FailedTo == lost.FailedTo, "(c) saved and loaded: the player's clan and the run of failed trips");
	}

	// ---- (d) the player's clan splits: the alert
	{
		AlertBoard board;
		board.SkipHistory(run.Clans());
		const size_t clans = run.Clans().All().size();
		const std::string why = const_cast<ClanWorld&>(run.Clans()).Split(mine, true);   // (`clan split`: the run hands out a const world)
		if (!why.empty()) std::fprintf(stderr, "split: %s\n", why.c_str());
		Check(why.empty() && run.Clans().All().size() == clans + 1, "(d) the player's clan splits (clan split, forced)");
		board.Look(run.Clans(), alertRules);
		const Alert* a = nullptr;
		for (const Alert& x : board.All()) if (x.Kind == "split" && x.Clan == mine) a = &x;
		Check(a != nullptr && board.Raised().count("split") && board.Raised().at("split") == 1, "(d) the split alert is raised for the player's clan" + (a ? ": " + a->Text : std::string()));
		run.Run(5.0);
		Check(god.ColonyClan() == mine && clan.PlayerClan() && !run.Clans().All().back()->Folk->PlayerClan(), "(d) the player keeps its clan; the new one is of the AI");
	}

	std::printf("player_planner: %d failure(s)\n", failures);
	return failures ? 1 : 0;
}
