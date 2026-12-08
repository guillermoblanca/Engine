#pragma once
// Building ensembles (conjuntos): buildings that work together give the clan more than each one alone. An ensemble is data (the "ensembles" section,
// assets/data/ensembles.json): a list of slots, each one a list of building ids any of which fills it, and a distance. It stands when one finished
// building of every slot (each a different building) is within `within` metres of the first of them (its anchor): a hearth with a house beside it,
// a workbench by the storage, a drying rack by the granary. Once it stands it gives generic bonuses, like a building's provisions, never code per set:
//   warmth   warmth per second to anyone within its reach (the anchor plus `within`)
//   culture  company per second within its reach (a meeting place)
//   rest     extra rest per second to who sleeps under a roof within its reach
//   healing  wounds heal (1 + this) times as fast more within its reach
//   defense  adds to the clan's defense (Tribe::Defense)
//   storeCap more units of each item the clan's store takes
//   keep     multiplies how fast the store's food goes off (< 1: it lasts longer)
//   mood     multiplies where everyone's mood returns to with the days (> 1: the clan is proud of its village)
//   build    multiplies the work each Build puts into the clan's sites (> 1: a builders' yard)
// Each ensemble counts once for a clan (the best group of its buildings), so the sets are a list of milestones to complete. The planner asks for
// the piece that completes one (SettlementFacts::EnsembleWant), and places it near the others. CPU only, deterministic, headless.
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	struct EnsembleGives
	{
		float Warmth = 0.0f, Culture = 0.0f, Rest = 0.0f, Healing = 0.0f, Defense = 0.0f;
		int StoreCap = 0;
		float Keep = 1.0f, Mood = 1.0f, Build = 1.0f;
		bool operator==(const EnsembleGives&) const = default;
	};

	struct EnsembleDef
	{
		std::string Id;                                  // "hearth_home"
		std::string Name;                                // "Hearth and home"
		std::vector<std::vector<std::string>> Slots;     // each slot: the building ids that fill it (any one)
		float Within = 12.0f;                            // metres from the anchor (the building of the first slot found) to every other
		EnsembleGives Gives;
		bool operator==(const EnsembleDef&) const = default;
	};

	struct EnsembleRules
	{
		std::vector<EnsembleDef> Sets;                   // in the order of the data
		const EnsembleDef* Find(const std::string& id) const;
	};

	// The "ensembles" section over `rules`: "" or why it is wrong (then nothing changed). A set is added or replaced whole, by id.
	//   { "ensembles": { "<id>": { "name": ..., "within": m, "slots": [ [ "<building>", ... ], ... ], "gives": { "warmth": w, ... } } } }
	std::string LoadEnsembleRules(const std::string& json, EnsembleRules& rules);
	// The section as the game's data ships it (read once).
	const EnsembleRules& DefaultEnsembleRules();

	// A building of the clan as the ensembles see it.
	struct EnsemblePiece
	{
		std::string Id;          // its def id
		std::string Name;        // its name in the scene ("Hut 2")
		glm::vec2 Pos{ 0.0f };
		bool Done = false;
	};

	// How far a clan is with one ensemble: the best group of its buildings (the most slots filled; ties: the anchor's name).
	struct EnsembleState
	{
		const EnsembleDef* Def = nullptr;
		std::vector<std::string> Filled;   // per slot: the name of the building that fills it ("" = none)
		int Have = 0;                      // slots filled
		bool Complete = false;
		std::string Anchor;                // the building the group was made round ("" = none)
		glm::vec2 Centre{ 0.0f };          // the anchor's place (where its bonuses reach from, and where a missing piece should go)
		float Reach() const { return Def ? Def->Within : 0.0f; }
	};

	// The best group of `pieces` for `def`. With `openToo`, a site that is not done yet fills a slot too (what the planner counts: a piece being
	// built is not asked for again); without it, only standing buildings (what gives the bonuses).
	EnsembleState EvaluateEnsemble(const EnsembleDef& def, const std::vector<EnsemblePiece>& pieces, bool openToo = false);
	// Every ensemble of `rules`, in their order.
	std::vector<EnsembleState> EvaluateEnsembles(const EnsembleRules& rules, const std::vector<EnsemblePiece>& pieces, bool openToo = false);

	// What the standing ensembles give together: the sums and the products of `Gives` (only those Complete).
	EnsembleGives CombinedGives(const std::vector<EnsembleState>& states);
	// What an ensemble gives, for the log and the reports ("warmth +0.15 around it, food keeps x1.18, building x1.20").
	std::string DescribeGives(const EnsembleGives& g);

	// The planner's wish for the pieces that complete an ensemble not standing yet: each missing slot of the best group that lacks it (sites count
	// as pieces here), by the building ids that fill it, with how much it is wanted, why, and where it should go (by that group's anchor) and how
	// near. A slot of which a site is open, or of which two buildings already stand (a group that keeps falling apart is not chased for ever), is
	// not asked for. id -> the strongest wish.
	struct EnsembleWish { float Urgency = 0.0f; std::string Why; glm::vec2 Near{ 0.0f }; float Within = 0.0f; };
	std::map<std::string, EnsembleWish> EnsembleWishes(const EnsembleRules& rules, const std::vector<EnsemblePiece>& pieces);
}
