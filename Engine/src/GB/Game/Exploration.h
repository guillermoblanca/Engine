#pragma once
#include "GB/World/Regions.h"
#include <functional>
#include <glm/glm.hpp>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace GB
{
	// Exploration, expeditions and migration of a clan (H12). The world is cut into regions (GB/World/Regions.h); a clan learns them as its members
	// walk them and tell the camp what they saw (ClanAtlas); when it needs something no member knows where to find for long enough it sends a small
	// party to the most promising region it does not know (Expedition); and when its home has run dry for long it moves the camp (migration).
	// The rules are data: the "exploration" section of a content file (LoadExplorationRules; registered in the packs as "exploration").
	// The tribe's part is in GB/Game/TribeExplore.cpp; this file is the plain data and its JSON. Deterministic, CPU only.

	// When and how a clan sends an expedition.
	struct ExpeditionRules
	{
		float Every = 10.0f;            // seconds between two looks at what the clan lacks
		float Scarcity = 180.0f;        // a gather job that nobody can take because nobody knows where its item grows, for this long, sends a party
		int MinParty = 2;               // the party sets off with this many (or with whoever it has after Gather seconds) ...
		int MaxParty = 3;               // ... and takes at most this many
		float Gather = 120.0f;          // seconds the party waits for its members before it goes with fewer (at least one)
		int ScoutPoints = 3;            // places in the region it walks to and looks around
		float TravelScale = 150.0f;     // metres at which the distance halves the worth of a region
		float MaxDistance = 400.0f;     // farther than this a region is not worth the trip
		float RiskWeight = 1.0f;        // how much the danger of a region counts against it (x its danger, 0..1)
		float Retry = 900.0f;           // seconds before an item is looked for again in a region that did not have it
		float MaxSeconds = 1500.0f;     // an expedition out for this long comes home, found or not
		float Priority = 1.3f;          // its priority on the job board
		float Score = 1.4f;             // what going on with the expedition scores for a member of the party (the needs still win)
		int Food = 2;                   // food each member takes from the store as it sets off
		float SeeEvery = 2.0f;          // seconds between two marks of what each member has in view (the ground it walks becomes known)
		// 2026-12-15: with its basics covered and nothing it needs now to look for, a clan sends prospectors after this many seconds for a
		// material of its next age that it has not found (MaterialAges::Prospect: copper ore once it works clay). 0: never (as before).
		float Prospect = 0.0f;
		bool operator==(const ExpeditionRules&) const = default;
	};

	// When a clan moves its camp.
	struct MigrationRules
	{
		float Every = 30.0f;            // seconds between two looks at the home
		float HomeRadius = 60.0f;       // the home is the ground this close to the camp
		float Settle = 600.0f;          // a camp younger than this is not judged (the clan is still learning what is near)
		float Poor = 0.25f;             // the home is poor when what it is known to offer falls below this share of the best it offered
		float WaterLost = 60.0f;        // ... or no well is known at home and the water is farther than this
		float After = 3600.0f;          // seconds of a poor home in a row before the clan moves (a good look takes back Recover x the time)
		float AfterNoFood = 0.0f;       // ... when nothing to eat is known near the camp at all (0: After). A camp that never had food (deep dunes,
		                                // desert seeds 5 and 11) starved for After before it moved: never better than the best it offered, never "poor"
		float Recover = 2.0f;
		float MinGain = 0.25f;          // the new place must be worth this much more than home (SiteScore)
		float Cooldown = 7200.0f;       // seconds after a move before the next one
		float Arrive = 8.0f;            // a member this close to the new camp has arrived
		float Score = 1.8f;             // what walking to the new camp scores
		// Nomad to settled (UNI-2: one state, ExplorationState::Settled; ClanExplore::CheckSettled). A clan settles where the player chooses
		// (Tribe::SettleAt), or where it stands when its first building with "settles" stands (BuildingDef::Settles: the hut), or, a clan of the AI,
		// by itself when this many finished buildings of its own stand (at least 1; a big number: never by itself). A settled clan never moves its
		// camp: when its home grows poor it only worries (and keeps sending expeditions), as a village does not walk away from its houses. (Its
		// village growing in place as far as its life is good is the work reach's now: ReachRules::PerQuality, GB/Game/Economy.h.)
		int Rooted = 3;
		// Step 4: a clan that trades with another (its TradeLedger has flows) values a place rich in one good it does not eat: a place with more
		// than 3 known nodes of one item scores up to TradeRich more (at 8), as it can live by trading what it has plenty of. 0: no such term.
		float TradeRich = 0.0f;
		bool operator==(const MigrationRules&) const = default;
	};

	// The "exploration" section of a content file.
	struct ExplorationRules
	{
		RegionRules Regions;
		ExpeditionRules Expeditions;
		MigrationRules Migration;
		// T0: the seed of where each member goes exploring (not in the content: GB/Game/GameSeeds.h gives it from the game's master seed, stream
		// "explore"). 0 = the directions of before.
		uint32_t Seed = 0;
		bool operator==(const ExplorationRules&) const = default;
	};

	ExplorationRules DefaultExplorationRules();   // the "exploration" section of the game's data (assets/data/rules/exploration.json; T347: read from the pack, no copy)
	// { "exploration": { "regions": { "tile", "blockTiles", "minTiles", "waterShare", "scoutCell", "nearWater", "predatorDanger", "danger": { "<biome>": d },
	//   "names": { "<biome>": "<word>" } }, "expeditions": { "every", "scarcity", "minParty", "maxParty", ... }, "migration": { "every", "homeRadius", ... } } }.
	// Each of the three parts replaces that part whole (what it does not say is the default); a file without the section changes nothing; on a mistake
	// it returns why and changes nothing.
	std::string LoadExplorationRules(const std::string& json, ExplorationRules& rules);
	std::string LoadExplorationRulesFile(const std::string& path, ExplorationRules& rules);
	std::string ExplorationRulesToJson(const ExplorationRules& rules);   // one JSON object, as the section reads it back

	// What a clan knows of a region (built from what its members tell at the camp).
	struct RegionLore
	{
		int SeenCells = 0;                       // scout cells of it the clan has had in view
		float Explored = 0.0f;                   // SeenCells / the region's cells
		std::map<std::string, int> Resources;    // node type -> nodes of it the clan last knew there (it keeps them when the memory of each fades)
		double LastVisit = -1.0;                 // when a member last had some of it in view (-1 = never)
		int Expeditions = 0;                     // parties sent there
		bool operator==(const RegionLore&) const = default;
	};

	// The map of a clan: which scout cells it has seen and what it knows of each region. Members mark what they have in view in their own pending
	// list, which joins the clan's when they are at the camp (as their memories do).
	struct ClanAtlas
	{
		std::vector<uint8_t> Seen;                               // per scout cell of the region map (empty until regions are known)
		std::map<int, RegionLore> Lore;                          // region id -> lore (only regions it knows something of)
		std::map<std::string, std::map<int, double>> Pending;    // member -> cell -> when it last had it in view (not told yet)
		bool operator==(const ClanAtlas&) const = default;
	};

	// A party out to find an item.
	struct Expedition
	{
		int Id = 0;
		std::string Item;                        // what it looks for ("clay")
		int Region = -1;                         // where it goes
		std::string RegionName;
		std::string Stage;                       // "forming" (on the board, waiting for its party), "out" (gone), "" = none
		std::vector<std::string> Party;
		std::map<std::string, int> Leg;          // member -> the next point it goes to (Points.size() = home, Points.size() + 1 = back at the camp)
		std::vector<glm::vec2> Points;           // where it scouts
		double Posted = 0.0, Started = 0.0;
		std::string Why;                         // for people: why it was sent and why there
		bool Prospect = false;                   // 2026-12-15: it looks for a material of the clan's next age (anyone may go: nobody need gather it yet)
		bool Active() const { return !Stage.empty(); }
		bool operator==(const Expedition&) const = default;
	};

	// What became of an expedition (the log keeps the sentence; this is for the AI and the tests).
	struct ExpeditionRecord
	{
		int Id = 0;
		std::string Item, RegionName;
		int Region = -1;
		bool Found = false;                      // the clan came to know a node of the item while it was out
		double Started = 0.0, Ended = 0.0;
		std::vector<std::string> Party;
		bool operator==(const ExpeditionRecord&) const = default;
	};

	struct MigrationRecord
	{
		glm::vec2 From{ 0.0f }, To{ 0.0f };
		std::string Region, Why;
		double At = 0.0;
		bool operator==(const MigrationRecord&) const = default;
	};

	// Everything of H12 the tribe saves (in its "ai" section, under "explore"; all optional: an older save loads with none).
	struct ExplorationState
	{
		ClanAtlas Atlas;
		Expedition Current;
		std::vector<ExpeditionRecord> History;   // the last ones (at most 32)
		int NextId = 1;
		std::map<std::string, float> Unmet;      // item -> seconds its gather job has had nobody who knows where it grows
		std::map<std::string, double> Tried;     // "<item>@<region>" -> when an expedition found none of it there
		float ProspectWait = 0.0f;               // 2026-12-15: seconds the clan has had its basics covered and nothing to send for (ExpeditionRules::Prospect)
		float Timer = 0.0f, SeeTimer = 0.0f, HomeTimer = 0.0f;
		// the home and the moves
		double CampSince = 0.0;                  // when the clan set up its camp where it is
		float Peak = 0.0f;                       // the most the home was known to offer (SiteScore)
		float Poor = 0.0f;                       // seconds of a poor home (falls back when it is not)
		std::string PoorWhy;
		std::vector<MigrationRecord> Moves;
		std::set<std::string> Arrived;           // during a move: the members already at the new camp
		bool Moving = false;
		// nomad or settled (Tribe::SettleAt, MigrationRules::Rooted): a settled clan does not move its camp any more
		bool Settled = false;
		double SettledSince = 0.0;
		bool operator==(const ExplorationState&) const = default;

		std::string ToJson() const;
		bool FromJson(const std::string& json);   // false (and nothing changed) on malformed text
	};

	// Nomad to settled: what a place would be as the clan's home (Tribe::SurveySite), for the player who marks where the clan settles. It is what the
	// CLAN KNOWS of the place (its map), measured as the AI measures a camp (Tribe::SiteScore, the checks of a poor home): only information, it
	// changes nothing.
	struct SiteSurvey
	{
		glm::vec2 At{ 0.0f };
		float Radius = 0.0f;                    // the home ground looked at (MigrationRules::HomeRadius)
		bool Ok = true;                         // false: the clan cannot set its camp there (Why)
		std::string Why;
		bool Known = true;                      // false: nobody of the clan has seen that ground (what it says of it is empty, not poor)
		std::string Region;                     // its region's name ("" without regions)
		float Score = 0.0f, HomeScore = 0.0f;   // SiteScore there, and at the camp now
		bool Well = false;                      // a well of the clan there
		float WaterDistance = -1.0f;            // metres to the open water (-1: not known, no regions)
		bool Water = false;                     // a well, or the water within MigrationRules::WaterLost
		float Danger = 0.0f;                    // of its region, 0..1
		std::map<std::string, int> Food;        // food item -> nodes of it known there with something in them (or that grow again)
		std::map<std::string, int> Other;       // the other things (wood, stone, flint, clay...) -> nodes of them known there
		std::map<std::string, int> Spent;       // item -> nodes known there that are empty and do not grow again
		std::vector<std::string> Missing;       // "water", "food", and the things the clan has by its camp now that the place lacks
		int Buildings = 0;                      // the clan's finished buildings within its settlement radius of the place (they stay the clan's)
		int Left = 0;                           // ... and those it would leave behind
		std::string Text() const;               // one line (the console, the tests): "site (12, -40) in Meadows: worth 0.82 (camp 0.61); ..."
	};

	// Where a clan could set its camp, and what the place is worth: the input and output of a camp-site chooser. The default chooser (in
	// TribeExplore.cpp) scores the anchors of the regions the clan knows with what it knows grows near them, the water and the danger; the
	// settlement work (H8) can put its own in its place with Tribe::SetSiteChooser.
	struct CampSiteRequest
	{
		glm::vec2 From{ 0.0f };                  // the camp now
		float HomeRadius = 60.0f;
		float HomeScore = 0.0f;                  // what the camp now is worth
		std::vector<std::string> Wanted;         // the items the clan wants (its stock targets)
	};
	struct CampSite
	{
		glm::vec2 At{ 0.0f };
		float Score = 0.0f;
		int Region = -1;
		std::string Why;
	};
	using CampSiteChooser = std::function<bool(const CampSiteRequest&, CampSite&)>;
}
