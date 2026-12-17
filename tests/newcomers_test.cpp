// Newcomers (GB/Game/Newcomers.h): who comes from outside to a village that lives well, and the rules as the data gives them.
#include "GB/Game/Newcomers.h"
#include "GB/Game/Society.h"
#include <cstdio>

using namespace GB;

namespace
{
	int g_Fail = 0;
	void Check(bool ok, const char* what) { if (!ok) { ++g_Fail; std::fprintf(stderr, "FAIL: %s\n", what); } }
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
	f = good; f.Alive = 3;
	Check(NewcomersToday(rules, f, 0.0, 0.0).Count == 0, "not to a handful");
	NewcomerRules none = rules;
	none.Every = 0.0f;
	Check(NewcomersToday(none, good, 0.0, 0.0).Count == 0, "every 0: nobody comes");
	Check(NewcomerRoll("a") == NewcomerRoll("a") && NewcomerRoll("a") != NewcomerRoll("b") && NewcomerRoll("a") >= 0.0 && NewcomerRoll("a") < 1.0, "the roll is fixed by its key");
	std::printf("newcomers: %s\n", g_Fail ? "FAILED" : "ok");
	return g_Fail ? 1 : 0;
}
