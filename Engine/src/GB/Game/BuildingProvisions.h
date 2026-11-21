#pragma once
// D90 B1 (T370, documentation/01_diseno/HOGARES_Y_SABER.md): what a building gives once it stands, as a list of id/value pairs a sheet can draw
// ("Gives": beds, warmth, food stored, keeping, stations...). Read from the generic provisions of its BuildingDef (buildings.json) and the sizes of
// a line of houses (yards.json "sizes"), never written per building: a new building of the data shows what it gives with no code. A house with
// modules gives the sum of its own and its standing modules'; a module or a bigger size shows what it adds. Read only: nothing here changes the
// simulation, which reads the same fields where it always did. CPU only, deterministic, headless.
#include "GB/Gameplay/Buildings.h"
#include "GB/Game/Yard.h"
#include <map>
#include <string>
#include <vector>

namespace GB
{
	struct Provision
	{
		// "beds", "rest", "warmth" (for who sleeps inside), "warmthNear" (no beds: to whoever is within Reach), "foodCap", "storeCap", "keep", "store",
		// "station", "dining" (T372: its household eats at home; `game gives` says "eats at home"), "defense", "healing", "culture", "trade", "well", "provides", "supersedes"
		std::string Id;
		float Value = 0.0f;   // the number: beds, units, a factor (keep: the factor the food goes off by, < 1), 1 for a station, a store, a well...
		std::string What;     // the station, the store's kind, the need of "provides", the building superseded ("" for the rest)
		float Reach = 0.0f;   // warmthNear, healing, culture: metres from its centre its effect reaches
		int Workers = 0;      // T389, a station: the places of its workshop (BuildingDef::Workshop); 0 = a station anyone uses (the hearth). Not in the text
		bool operator==(const Provision&) const = default;
	};
	using Provisions = std::vector<Provision>;

	// What `def` gives once it stands, in a fixed order (beds first, supersedes last); empty when it gives nothing lasting.
	Provisions ProvisionsOf(const BuildingDef& def);
	// Several together (a house and its standing modules): the numbers add, keep is the lowest, a station or a store counts once.
	Provisions SumProvisions(const std::vector<Provisions>& parts);
	// What `to` gives on top of `from`: the numbers that grow (by the difference), a lower keep, the stations, stores and the rest `from` lacks
	// (never "supersedes": a module or a size added to a house replaces nothing of it).
	Provisions AddedProvisions(const Provisions& from, const Provisions& to);
	// The building a size of a line of houses stands for (as HouseModules grows it): another building of `defs` (the hut's L, the longhouse) or the
	// host with the size's values in place of its own. False when the line, the size or its building is not in the data.
	bool SizedBuilding(const std::map<std::string, BuildingDef>& defs, const YardRules& rules, const std::string& host, const std::string& size, BuildingDef& out);
	// One line per provision, in English (`game gives`): "beds 4", "station drying_rack", "keep x0.80".
	std::string ProvisionsText(const Provisions& list, bool added = false);
}
