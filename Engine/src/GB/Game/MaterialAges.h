#pragma once
// 2026-12-15: the ages of the material (KnowledgeRules::Ages, "ages" of rules/knowledge.json). Not eras (T181: nothing waits for them and nothing is
// gated by them): a name for how far the clan has got, by the material it works (flint, clay, copper, tin, iron, coal, sand), and a direction.
//
// - The clan is in the LAST age of the list of which it knows one technology (smelting: the copper age); before any, in none (-1).
// - Its FRONTIER: the materials of the ages it has not reached, up to the one after its own, that it has not found (UseLearning::Have: nothing at
//   hand and no node of it in its memory), and whose technology's step is open or the next one (ClanKnowledge::TierOf <= OpenTier + 1): finding
//   copper before the clan can smelt it is how a smith's village starts.
// - PROSPECT: the first of the frontier the world has nodes of (a NodeDef with that item): with its basics covered and nothing else to send for,
//   the clan sends prospectors to look for it (ClanExplore, ExpeditionRules::Prospect).
// - GOAL: the technology of an age not reached whose materials the clan has now found and whose step is open: one of the clan's goals ahead of what
//   its materials pull it to (Tribe::UpdateGoals), so a find turns into the age's technology.
//
// Plain functions over the tribe's context: no state of their own, nothing saved (the waiting time is the exploration's: ProspectWait). CPU only.
#include <set>
#include <string>
#include <vector>

namespace GB
{
	class Tribe;
	struct TribeContext;
	struct MaterialAge;

	struct AgeFrontier
	{
		std::string Material;   // "copper_ore"
		std::string Age;        // "copper"
		std::string Tech;       // the age's first technology the clan does not know ("smelting")
		int Index = 0;          // the age's place in the list
	};

	class MaterialAges
	{
	public:
		// The index of the clan's age in KnowledgeRules::Ages (-1: none yet, or no ages in the data), and the age itself (nullptr: none).
		static int Current(const TribeContext& ctx);
		static const MaterialAge* CurrentAge(const TribeContext& ctx);
		// Whether the clan has reached the age at `index` (it knows one of its technologies).
		static bool Reached(const TribeContext& ctx, int index);
		// What the clan has not found yet and would open its next ages, nearest age first (see above).
		static std::vector<AgeFrontier> Frontier(const TribeContext& ctx);
		// The material to send prospectors for ("" = none).
		static std::string Prospect(const TribeContext& ctx);
		// 2026-12-16: the technologies the material leads to: of the ages not reached up to the one after the clan's, those whose materials the clan
		// has found and whose requirements (the tree's `requires`) it knows, one step beyond the open one at most. ClanKnowledge::TierOpen opens
		// them one step early (the clan's goals and its learning), so a clan of the clay age with copper at home reaches for smelting before its
		// village has the people of the step; the rest of the step still waits for them.
		static std::set<std::string> Led(const TribeContext& ctx);
		// The technology of a found age to reach for ("" = none).
		static std::string Goal(const TribeContext& ctx);
		// "age: clay (pottery); next: copper age, copper_ore not found" (GBSim --report, `game ages`). "no ages" without ages in the data.
		static std::string Text(const TribeContext& ctx);
		static std::string Text(const Tribe& tribe);
	};
}
