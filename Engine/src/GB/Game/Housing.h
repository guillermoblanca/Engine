#pragma once
// Who has a bed and who does not (H3 of the plan of 2026-12-08): the kinds of housing a building with beds is, and what becomes of the people a
// village cannot house. Apart from the Tribe, like Schedule.h, so the rules grow and are tested alone; the Tribe tells it each update who slept
// in a bed and who at the camp (Tribe::SleepSpot) and keeps the ledger.
//
//   family    (the default) a household's home: the clan gives it to one household (Tribe::UpdateHouseholds), whose members sleep there
//   common    beds for anyone: nobody owns it (a longhouse of the clan, a tavern's rooms)
//   barracks  beds for the unattached adults: no partner and no children of their own (the guards, the young workers)
//
// A village owes its people beds: once the clan has a building with beds (it is no longer a camp of nomads), a member that has none sleeps
// out. Out a short while it is homeless; longer, a beggar; longer still, it lives on the outskirts (a hovel of its own by the edge of the
// village). A bed brings it back.
#include <map>
#include <string>
#include <vector>

namespace GB
{
	enum class HousingKind { Family, Common, Barracks };
	const char* HousingKindName(HousingKind kind);            // "family", "common", "barracks"
	bool ParseHousingKind(const std::string& name, HousingKind& out);   // "" is Family

	enum class HousingStatus { Housed, Homeless, Beggar, Outskirts };
	const char* HousingStatusName(HousingStatus status);     // "housed", "homeless", "beggar", "outskirts"

	struct HousingRules
	{
		float BeggarAfter = 2400.0f;      // seconds out of a bed (two days of 1200 s) before a homeless member begs
		float OutskirtsAfter = 12000.0f;  // seconds before a beggar settles on the outskirts
	};

	// Who may sleep in a building of that kind (a family home is its household's: the Tribe decides that one).
	bool HousingAdmits(HousingKind kind, bool adult, bool partnered, bool parent);

	class HousingLedger
	{
	public:
		// One update: the clan's members alive now and whether each slept in a bed, `village` whether the clan has a building with beds at all
		// (without one nobody is homeless: a camp of nomads sleeps by its fire), at clan time `now` (seconds).
		void Update(const std::map<std::string, bool>& inBed, bool village, double now, const HousingRules& rules = {});
		HousingStatus Of(const std::string& member) const;
		double OutSince(const std::string& member) const;     // -1 = in a bed
		int Count(HousingStatus status) const;
		std::vector<std::string> Members(HousingStatus status) const;
		// "housed 12, homeless 1, beggars 2, outskirts 0" (English: the console, the tests)
		std::string Summary() const;
		// What changed in the last update ("Ana begs", "Bo lives on the outskirts", "Ana has a bed again"): for the clan's log.
		const std::vector<std::string>& Changes() const { return m_Changes; }

	private:
		struct Entry { double Since = -1.0; HousingStatus Status = HousingStatus::Housed; };
		std::map<std::string, Entry> m_Entries;
		std::vector<std::string> m_Changes;
	};
}
