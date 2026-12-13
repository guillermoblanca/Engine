#pragma once
// T413 (documentation/01_diseno/MODO_COLONIA.md, T413): the encyclopedia of the colony's screen. Every thing of the game (resources and objects,
// food, buildings, technologies, animals, plants and nodes, work and trades, needs) has an entry made from the data the game plays
// (<pack>.pack.json and every file it lists), never written one by one: what it is, what it is for and how it is got, with links to the entries
// it names. Only the one-line descriptions (and the nodes' names, which the data does not have) are written, in assets/ui/codex.json, by id.
// This header keeps the index and the state of the panel; ColonyCodex.cpp builds the index, the pages, the panel and `colony codex ...`.
// No ImGui and no simulation here: the index is plain data, the pages are built with a Lang (the player's language, or a default one for the
// English of the commands).
#include "GB/Game/BuildingProvisions.h"
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace GB::Editor
{
	// A piece of an argument of a line: a link to another entry (Key: drawn with the entry's name) or a word (Text: an English text when Kind is
	// "ui", a name of Lang's tables when Kind is one of them, "station", "phase", "biome"..., a number when Number); Count > 0 puts "N " before it.
	struct CodexRef
	{
		std::string Key, Text, Kind;
		int Count = 0;
		bool Number = false;
	};
	using CodexArg = std::vector<CodexRef>;   // the pieces of one {n}, joined with ", "

	// A line of a page: an English template with {0}, {1}... (translated with Lang::Text) and its arguments.
	struct CodexFact
	{
		std::string Template;
		std::vector<CodexArg> Args;
	};

	// One entry of the index: what the data says of a thing, kept as ids so the page can be built in any language.
	struct CodexEntry
	{
		std::string Key;          // "item:berry", "building:hut", "tech:pottery", "animal:deer", "node:fishing_spot", "work:fish", "role:forager", "need:Hunger"
		std::string Kind, Id;     // "item" / "berry"
		std::string Section;      // one of CodexSections()
		std::string Name;         // the data's English name (the page translates it by kind)
		std::string Icon;         // the atlas icon, tried first; then Fallback (a node: its item's), then the kind's own
		std::string Fallback;
		std::vector<std::string> Techs;   // the technologies that open it (a building, a node, a need of a grown society)
		std::string Desc;         // the English sentence of codex.json ("" = none: the audit lists it)
		std::vector<CodexFact> Uses;      // what it is for
		std::vector<CodexFact> Sources;   // how it is got
		std::vector<CodexFact> Notes;     // what else the data says of it (keeps N days, stage of the tree...)
		std::vector<Provision> Gives;     // a building: what it gives once it stands (BuildingProvisions, as the sheets' "Gives")
		std::vector<std::string> Modifiers;   // a technology: the keys of its `modifiers` (TechImproves draws them)
		std::map<std::string, float> ModifierValues;
		std::vector<CodexFact> Hint;      // what an entry not known yet shows besides its name: how to get it, never the rest
	};

	// The index: every entry, by key, and the order of each section.
	struct CodexIndex
	{
		bool Built = false;
		std::string Error;                                    // why it could not be built ("" = fine)
		std::map<std::string, CodexEntry> Entries;
		std::map<std::string, std::vector<std::string>> BySection;   // section -> keys, sorted by English name
		std::map<std::string, std::string> RecipeOutputs;             // recipe -> the item it makes
		std::map<std::string, std::vector<std::string>> NodeItems;    // node -> the items it gives
		std::map<std::string, std::vector<std::string>> HuntItems;    // animal -> the items its hunt gives
		const CodexEntry* Find(const std::string& key) const { const auto it = Entries.find(key); return it == Entries.end() ? nullptr : &it->second; }
	};

	// The sections, in the order the panel shows them, and their English titles.
	inline const std::vector<std::pair<std::string, std::string>>& CodexSections()
	{
		static const std::vector<std::pair<std::string, std::string>> kSections = {
			{ "resources", "Resources and objects" }, { "food", "Food" }, { "buildings", "Buildings and modules" }, { "techs", "Technologies" },
			{ "animals", "Animals" }, { "nodes", "Plants and nodes" }, { "work", "Work and trades" }, { "needs", "Needs and state of the people" } };
		return kSections;
	}

	// A built page: the entry in a language, for the panel, `colony codex status` and the audit (the same struct: they never disagree).
	struct CodexPage
	{
		struct Line
		{
			struct Piece { std::string Text, Key; };   // Key: a link (never to an entry that is not there)
			std::vector<Piece> Pieces;
		};
		struct Block { std::string Title; std::vector<Line> Lines; };
		std::string Key, Title, Section, Icon, Desc;
		bool Known = false;
		std::vector<Block> Blocks;
	};

	// The encyclopedia's state on the colony's screen.
	struct CodexState
	{
		CodexIndex Index;
		std::string Current;                     // the entry open ("" = the panel opens on the list)
		std::vector<std::string> Back, Forward;  // the history
		std::string Search;                      // what the search box holds ("" = none)
		char SearchBuf[64] = {};                 // (the box's own buffer, written back by `colony codex search`)
		std::string Section = "resources";       // the section listed on the left when there is no search
		bool ScrollTo = false;                   // the list scrolls to the entry just opened
		// what the clan knows, made again every so often (ColonyCodex.cpp, CodexKnown)
		std::set<std::string> Known;
		int KnownFrame = -1000;
		const void* KnownOf = nullptr;
		std::set<std::string> Ever;              // what it has known this session (what is known stays known: an animal out of sight)
		uint64_t EverOf = ~0ull;                 // the world's BuildCount it is for
		// the links drawn last frame in any sheet (`colony codex links`, `colony codex follow <n>` runs what a click on one does)
		struct Link { std::string Key, Where; };
		std::vector<Link> Links, LinksNow;
		int LinksFrame = -1;
	};
}
