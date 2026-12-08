// Who has a bed and who does not (GB/Game/Housing.h): the kinds of housing, who a barracks admits, and the ledger that turns a member left
// without a bed in a village into a beggar and then a dweller of the outskirts (and back, with a bed). A camp of nomads has no homeless.
#include "GB/Game/Housing.h"
#include "GB/Gameplay/Buildings.h"
#include <cstdio>
#include <string>

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
	}
}

int GBTest_housing(int, char**)
{
	GB::HousingKind k = GB::HousingKind::Common;
	Check(GB::ParseHousingKind("", k) && k == GB::HousingKind::Family, "no kind is a family home");
	Check(GB::ParseHousingKind("barracks", k) && k == GB::HousingKind::Barracks && std::string(GB::HousingKindName(k)) == "barracks", "barracks");
	Check(!GB::ParseHousingKind("palace", k), "an unknown kind is refused");
	Check(GB::HousingAdmits(GB::HousingKind::Barracks, true, false, false), "a barracks takes a single adult");
	Check(!GB::HousingAdmits(GB::HousingKind::Barracks, true, true, false) && !GB::HousingAdmits(GB::HousingKind::Barracks, true, false, true) &&
		!GB::HousingAdmits(GB::HousingKind::Barracks, false, false, false), "not a couple, a parent or a child");
	Check(GB::HousingAdmits(GB::HousingKind::Common, false, true, true), "a common house takes anyone");

	GB::HousingRules rules;
	rules.BeggarAfter = 100.0f;
	rules.OutskirtsAfter = 300.0f;
	GB::HousingLedger ledger;
	// A camp of nomads: nobody has a bed and nobody is homeless.
	ledger.Update({ { "Ana", false }, { "Bo", false } }, false, 0.0, rules);
	Check(ledger.Count(GB::HousingStatus::Housed) == 2, "a camp has no homeless");
	// A village with one bed for two.
	ledger.Update({ { "Ana", true }, { "Bo", false } }, true, 10.0, rules);
	Check(ledger.Of("Bo") == GB::HousingStatus::Homeless && ledger.Of("Ana") == GB::HousingStatus::Housed, "who sleeps out in a village is homeless");
	ledger.Update({ { "Ana", true }, { "Bo", false } }, true, 120.0, rules);
	Check(ledger.Of("Bo") == GB::HousingStatus::Beggar && ledger.Changes().size() == 1 && ledger.Changes()[0] == "Bo has no bed and begs", "then a beggar");
	ledger.Update({ { "Ana", true }, { "Bo", false } }, true, 320.0, rules);
	Check(ledger.Of("Bo") == GB::HousingStatus::Outskirts && ledger.Members(GB::HousingStatus::Outskirts).size() == 1, "then on the outskirts");
	Check(ledger.Summary() == "housed 1, homeless 0, beggars 0, outskirts 1", "the summary");
	ledger.Update({ { "Ana", true }, { "Bo", true } }, true, 330.0, rules);
	Check(ledger.Of("Bo") == GB::HousingStatus::Housed && ledger.OutSince("Bo") < 0.0 && ledger.Changes().size() == 1, "a bed brings it back");
	ledger.Update({ { "Ana", true } }, true, 340.0, rules);
	Check(ledger.Count(GB::HousingStatus::Housed) == 1, "the dead leave the ledger");

	// The content: a building's housing kind reads and is checked.
	{
		std::map<std::string, GB::BuildingDef> defs;
		const std::string ok = GB::LoadBuildings(R"({ "buildings": { "barracks": { "name": "Barracks", "shelter": 10, "housing": "barracks",
			"phases": [ { "name": "frame", "work": 10, "needs": { "log": 4 } } ] } } })", defs);
		Check(ok.empty() && defs.count("barracks") && defs["barracks"].Housing == "barracks", "a barracks reads");
		std::map<std::string, GB::BuildingDef> bad;
		Check(!GB::LoadBuildings(R"({ "buildings": { "x": { "name": "X", "shelter": 2, "housing": "palace",
			"phases": [ { "name": "frame", "work": 10, "needs": { "log": 4 } } ] } } })", bad).empty(), "an unknown housing is refused");
	}

	if (failures == 0) std::printf("housing: ok\n");
	return failures == 0 ? 0 : 1;
}
