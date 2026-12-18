#pragma once
#include <glm/glm.hpp>
#include <map>
#include <string>

// A building rebuilt better in its place: the palisade into a stone wall, the workbench into a craft lodge. A building whose data lists another in
// "supersedes" and does everything it did (UpgradeCovers) is raised on the old one's spot; the old one keeps working until the new one stands,
// then what it held moves in and it comes down. Houses and food stores keep their own ways (Households::UpgradeHouse, ClanStores::PlanUpgrade).
// D111: the player's other actions on a standing building live here too: pull it down (half its material back) and move it (a new site that
// pulls the old one down when it stands).
namespace GB
{
	struct BuildingDef;
	struct TribeContext;

	// Whether `better` does all `old` does: its station, its store, its work, and no effect lower.
	bool UpgradeCovers(const BuildingDef& better, const BuildingDef& old);
	// Whether `better` at `at` stands on `old` at `oldAt` (their footprints overlap): it is the old one rebuilt.
	bool RebuildsOn(const BuildingDef& better, const glm::vec2& at, const BuildingDef& old, const glm::vec2& oldAt);
	// Whether `old` is rebuilt in place here (not a house, not a food store).
	bool UpgradesInPlace(const BuildingDef& old);
	// What changes, for the log and the UI: "defense 1 -> 3, room 20 -> 30".
	std::string UpgradeGains(const BuildingDef& better, const BuildingDef& old);
	// How much better, to choose the first of several (defense counts double).
	float UpgradeGain(const BuildingDef& better, const BuildingDef& old);
	// The best building that rebuilds `old` in place among `defs` (nullptr: none).
	const BuildingDef* BetterInPlace(const std::map<std::string, BuildingDef>& defs, const BuildingDef& old);

	namespace BuildingUpgrades
	{
		// Starts the upgrade of the standing building `site` on its spot ("" = started; else why not). The planner asks for it as a need
		// (BuildingNeed::Upgrade); the player with `game upgrade`.
		std::string Start(TribeContext& ctx, const std::string& site);
		// A better building that stands on an old one's spot takes what it held and the old one comes down; a building moved (MarkMove) comes
		// down, with Demolish's refund, once its new site stands. Returns how many came down.
		int Finish(TribeContext& ctx);

		// D111 (PLAYTEST_2026-12-18 note 11): what pulling down the standing building `site` gives back: half of every unit brought to it
		// ("Built.<item>", rounded down), or half of what its phases ask for when it keeps no such record (a preset village, an old save).
		std::map<std::string, int> Refund(const TribeContext& ctx, const std::string& site);
		// Pulls down the standing building `site`: Refund goes to the clan's store, the building is gone ("" = done; else why not). Not a site
		// (a site is called off: Tribe::CancelSite), not the clan's fire (a campfire raised elsewhere leaves it cold), nor one being rebuilt.
		std::string Demolish(TribeContext& ctx, const std::string& site, std::map<std::string, int>* returned = nullptr);
		// D111: the open site `fresh` replaces the standing building `old` (a move): when it stands, Finish pulls the old one down. The link is
		// an attribute of the new site ("Replaces.<old>"), saved with it. "" = marked; else why not.
		std::string MarkMove(TribeContext& ctx, const std::string& fresh, const std::string& old);
		// The site that will replace `old` once it stands ("" = none): a move under way.
		std::string MovingTo(const TribeContext& ctx, const std::string& old);
	}
}
