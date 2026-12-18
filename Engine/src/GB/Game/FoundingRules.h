#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace GB
{
	class Inventory;
	class ItemLibrary;

	// T310 (C2, documentation/01_diseno/ARRANQUE_Y_LLEGADAS.md §2, §5.1): how the player's clan is founded, the "founding" block of
	// assets/data/colony.json. Plain data; the candidates and the choice are GB/Game/Founding.h.
	//
	//   "founding": { "candidates": 8, "party": { "min", "max", "group" }, "startSkill": { "min", "max", "neighbours" },
	//                 "trades": { "<gene>": "<role>" }, "kit": { "base": { "<item>": { "fixed", "perMember" } }, "fixed": { "<item>": n }, "extra": { "<people>": { "<item>": n } } },
	//                 "near": { "<node>": { "count": n, "within": metres, "from": metres } }, "goals": { "<item or tag>": n } }
	//
	// The kit is what a clan finds lying around on the first day: the base (so many per member, plus a fixed number) and the fixed items (T402:
	// the band's tools, the same for any size) for every clan, and the extra of its number of people only for the clan founded with a party (the
	// player's: `shell new ... party <n>`, GBSim --party). With 6 people the extra is nothing.
	struct FoundingRules
	{
		int Candidates = 8;              // the people the screen offers
		int PartyMin = 1, PartyMax = 6;  // how many may be chosen
		int Group = 4;                   // the "group" start (two couples)
		float SkillMin = 20.0f, SkillMax = 35.0f;   // the level of the aptitude of the suggested trade each chosen one starts with
		bool SkillNeighbours = false;    // ... also the clans of the AI (false: only the player's party; the neighbours stay as before)
		std::map<std::string, std::string> Trades;   // gene -> role: the suggested trade is the role of the candidate's strongest of these genes
		struct BaseItem { std::string Item; int Fixed = 0; int PerMember = 0; bool operator==(const BaseItem&) const = default; };
		std::vector<BaseItem> Base;      // in the order of the file (the store is filled in that order)
		std::vector<std::pair<std::string, int>> Fixed;   // T402: kit.fixed, item -> count for every clan whatever its size (after the base)
		std::map<int, std::vector<std::pair<std::string, int>>> Extra;   // people -> the extra items (in the order of the file)
		// D114: the nodes the clan founded with a party (the player's) finds near its camp whatever the map: at least Count of each within
		// Within metres (GB/Game/StartNodes.h plants what is missing as a small patch, no nearer than From, so the camp's own ground
		// stays clear: "near": { "<node>": { "count", "within", "from" } })
		struct NearNode { int Count = 0; float Within = 0.0f; float From = 8.0f; bool operator==(const NearNode&) const = default; };
		std::map<std::string, NearNode> Near;
		// T464 (AUTONOMIA_Y_PROGRESION §10.1): the stock goals the player's clan of the colony starts with, suggested (ColonyAutonomy::Seed; the
		// player changes or takes them off): "goals": { "<item or tag>": n }, in the order of the file.
		std::vector<std::pair<std::string, int>> Goals;
		bool operator==(const FoundingRules&) const = default;
	};

	// The built-in rules: what assets/data/colony.json says (the founding test checks they are the same).
	FoundingRules DefaultFoundingRules();
	// Reads the "founding" block of a content file (a file without it changes nothing); on a mistake, why, and nothing changes.
	std::string LoadFoundingRules(const std::string& json, FoundingRules& rules);
	std::string FoundingRulesToJson(const FoundingRules& rules);

	// The kit of a clan of `people`: the base and the fixed items, plus the extra of that number when `party` (the player's founded clan). Items in the order of the
	// data, the base first, then the fixed ones; an item named in both comes once with the sum.
	std::vector<std::pair<std::string, int>> FoundingKit(const FoundingRules& rules, int people, bool party);
	// Puts the kit into a store. Returns "" or the items that did not go in whole ("hide 1 of 2 ...").
	std::string AddFoundingKit(Inventory& store, const ItemLibrary& items, const FoundingRules& rules, int people, bool party);
}
