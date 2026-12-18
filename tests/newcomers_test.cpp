// Newcomers (GB/Game/Newcomers.h): who comes from outside to a village that lives well, and the rules as the data gives them. D110: from three
// people, and never more newcomers than free beds (a couple: two beds it may share, or a free house).
#include "GB/Game/Newcomers.h"
#include "GB/Game/Society.h"
#include <cstdio>
#include <string>

using namespace GB;

namespace
{
	int g_Fail = 0;
	void Check(bool ok, const std::string& what) { if (!ok) { ++g_Fail; std::fprintf(stderr, "FAIL: %s\n", what.c_str()); } }
}

int GBTest_newcomers(int, char**)
{
	const NewcomerRules rules = DefaultSocietyRules().Newcomers;
	Check(rules.Every > 0.0f, "the data lets people come");
	NewcomerFacts good;
	good.Settled = true;
	good.Alive = 10;
	good.Quality = 0.8f;
	good.FoodDays = 6.0f;
	good.FreeBeds = good.FreeCoupleBeds = 4;
	Check(rules.From <= 3.0f, "D110: the data lets a village of three grow");
	Check(NewcomersWait(rules, good).empty(), "nothing keeps them away");
	Check(NewcomersToday(rules, good, 0.0, 0.0).Count == 2, "a couple comes to a village that lives well");
	Check(NewcomersToday(rules, good, 0.0, 0.99).Count == 1, "or one alone");
	Check(NewcomersToday(rules, good, 0.99, 0.0).Count == 0, "and not every look");
	NewcomerFacts f = good;
	f.SingleMen = 3;
	f.SingleWomen = 1;
	Check(NewcomersToday(rules, f, 0.0, 0.99).Female == 1, "one alone pairs with the village's young: a woman where single men are more");
	f = good; f.Settled = false;
	Check(NewcomersToday(rules, f, 0.0, 0.0).Count == 0, "not to a camp");
	f = good; f.Unhoused = 1;
	Check(NewcomersToday(rules, f, 0.0, 0.0).Count == 0, "not while someone sleeps outside");
	f = good; f.Quality = 0.3f;
	Check(NewcomersToday(rules, f, 0.0, 0.0).Count == 0, "not where life is poor");
	f = good; f.FoodDays = 1.0f;
	Check(NewcomersToday(rules, f, 0.0, 0.0).Count == 0, "not where food is short");
	f = good; f.Alive = 2;
	Check(NewcomersToday(rules, f, 0.0, 0.0).Count == 0, "not to a pair");
	f = good; f.Alive = 3;
	Check(NewcomersToday(rules, f, 0.0, 0.0).Count == 2, "D110: three people with free beds draw a couple");
	f = good; f.FreeBeds = f.FreeCoupleBeds = 0;
	const NewcomerArrival nobed = NewcomersToday(rules, f, 0.0, 0.0);
	Check(nobed.Count == 0 && nobed.Why.find("no free bed") != std::string::npos && NewcomersWait(rules, f) == nobed.Why, "D110: no free bed, nobody comes, and the why says so: " + nobed.Why);
	f = good; f.FreeBeds = f.FreeCoupleBeds = 1;
	const NewcomerArrival one = NewcomersToday(rules, f, 0.0, 0.0);
	Check(one.Count == 1 && one.Why.find("room for one") != std::string::npos, "D110: one free bed: a couple would come, one does: " + one.Why);
	f = good; f.FreeBeds = 2; f.FreeCoupleBeds = 0;
	Check(NewcomersToday(rules, f, 0.0, 0.0).Count == 1 && NewcomersToday(rules, f, 0.0, 0.99).Count == 1, "D110: two barracks beds take one alone, not a couple");
	f = good; f.FreeBeds = f.FreeCoupleBeds = 1; f.FreeHomes = 1;
	Check(NewcomersToday(rules, f, 0.0, 0.0).Count == 2, "D110: a free house takes a couple");
	NewcomerRules none = rules;
	none.Every = 0.0f;
	Check(NewcomersToday(none, good, 0.0, 0.0).Count == 0, "every 0: nobody comes");
	Check(NewcomerRoll("a") == NewcomerRoll("a") && NewcomerRoll("a") != NewcomerRoll("b") && NewcomerRoll("a") >= 0.0 && NewcomerRoll("a") < 1.0, "the roll is fixed by its key");
	std::printf("newcomers: %s\n", g_Fail ? "FAILED" : "ok");
	return g_Fail ? 1 : 0;
}
