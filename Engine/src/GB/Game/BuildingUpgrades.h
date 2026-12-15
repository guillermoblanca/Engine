#pragma once
#include <map>
#include <string>

// A building rebuilt better in its place: the palisade into a stone wall, the workbench into a craft lodge. A building whose data lists another in
// "supersedes" and does everything it did (UpgradeCovers) is raised on the old one's spot; the old one keeps working until the new one stands,
// then what it held moves in and it comes down. Houses and food stores keep their own ways (Households::UpgradeHouse, ClanStores::PlanUpgrade).
namespace GB
{
	struct BuildingDef;
	struct TribeContext;

	// Whether `better` does all `old` does: its station, its store, its work, and no effect lower.
	bool UpgradeCovers(const BuildingDef& better, const BuildingDef& old);
	// Whether `old` is rebuilt in place here (not a house, not a food store).
	bool UpgradesInPlace(const BuildingDef& old);
	// What changes, for the log and the UI: "defense 1 -> 3, room 20 -> 30".
	std::string UpgradeGains(const BuildingDef& better, const BuildingDef& old);
	// The best building that rebuilds `old` in place among `defs` (nullptr: none).
	const BuildingDef* BetterInPlace(const std::map<std::string, BuildingDef>& defs, const BuildingDef& old);

	namespace BuildingUpgrades
	{
		// One upgrade at a time: the standing building with the biggest gain from a better one the clan knows and can pay. Returns false
		// when none was started. Never for the player's clan (Start is its order).
		bool Plan(TribeContext& ctx);
		// Starts the upgrade of the standing building `site` ("" = started; else why not).
		std::string Start(TribeContext& ctx, const std::string& site);
		// A better building that stands on an old one's spot takes what it held and the old one comes down. Returns how many came down.
		int Finish(TribeContext& ctx);
	}
}
