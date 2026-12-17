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

	// T417: one use of a thing, in the player's words: a verb ("To build {0}") on the entry it serves (Target, "" = none). Group says which
	// family of uses it belongs to (build, craft, tools, fire, food, drink, trade, research, hunt, farm, gather, carry, work), the icon it shows
	// (icon_concepts.json "use.<group>"). A use whose target the clan does not know is never shown nor counted (the unknown is not named).
	struct CodexUse
	{
		std::string Group, Template, Target, Other;   // Other: a second entry the template names ({1})
		int Count = 0;                                 // units it takes ("" when 0)
	};

	// T417: how a thing is made: its inputs, at what (a building's key, or a station's word), its tool, the technology that opens it.
	struct CodexChain
	{
		std::string Recipe, Station, StationWord, Tool, Tech;
		std::vector<std::pair<std::string, int>> Inputs;   // item key, units
		int Count = 1;
		float Seconds = 0.0f;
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
		// ---- T417: what the page of its type needs (the templates of MODO_COLONIA.md "Enciclopedia (T417)")
		std::string Template;             // natural, crafted, tool, building, tech, animal, node, work, role, need
		std::vector<CodexUse> UseList;    // what it is for, by groups
		std::map<std::string, float> Biomes;   // where it comes out: biome -> nodes a hectare (derived from the data that spreads the nodes)
		std::vector<std::string> SourceNodes;  // the nodes that give it (node keys)
		std::vector<CodexChain> Chains;   // how it is made
		std::vector<std::pair<std::string, std::string>> Substitutes;   // (item, building): what can be brought instead of it there
		std::vector<std::pair<std::string, std::string>> StandsFor;     // (item, building): what it can stand in for there
		std::string Maker;                // the job that makes it (a work key)
		// a tool: its family ("Item.Tool.Axe"), what it adds a stroke, its pace, the nodes the family opens, the trades that use it
		std::string Family, Ability;
		int Power = 0;
		float Speed = 1.0f;
		std::vector<std::string> Unlocks, Users;
		std::vector<CodexFact> Place;     // a building: where it is worth standing and where not
		bool Danger = false;              // an animal that fights back or hunts people
	};

	// T417: the icons of the concepts (assets/ui/icon_concepts.json): one table for the map, the tutorial, the bar, the clan's sheets and the
	// encyclopedia. Family: origin (biome, source), production, benefit, danger (and requirement): a colour and a frame each.
	struct IconConcept
	{
		std::string Icon, Family, Word;
		bool Provisional = false;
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
		std::map<std::string, float> NodeGather;                      // node -> units a stroke by hand (perGather)
		std::map<std::string, std::string> NodeRequires;              // node -> the tool tag it asks
		std::map<std::string, std::vector<std::string>> Families;     // tool family -> its items, from the plainest
		std::map<std::string, int> CampfireNeeds;                     // item -> units the campfire recipe takes (the tutorial's fire step)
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
			// Key: a link (never to an entry that is not there nor to one the clan does not know); Icon: an atlas icon drawn before the text;
			// Level: 0..3 pips after it (the abundance of a biome; -1 none)
			struct Piece { std::string Text, Key, Icon; int Level = -1; };
			std::vector<Piece> Pieces;
			std::string Concept;      // the icon of the line (icon_concepts.json), drawn with its family's frame and always with words
			std::string Kind = "text";   // text | chips (each piece a chip) | chain (pieces joined by arrows) | bar (Value of Max, a comparison)
			float Value = 0.0f, Max = 0.0f;
			std::string Command;      // a button: what it queues
		};
		struct Block { std::string Title, Concept; std::vector<Line> Lines, More; };   // More: folded under "+N more"
		std::string Key, Title, Section, Icon, Desc, Template;
		bool Known = false;
		std::vector<Line> Context;    // the head: how much the clan has, the nearest source it knows, what the current aim lacks
		std::vector<Line> Buttons;    // see the sources on the map, ask them to gather it
		std::vector<Block> Blocks;
	};

	// T421: a name of an entry inside a text: the bytes [Begin, End) and the entry
	struct CodexSpan { size_t Begin = 0, End = 0; std::string Key; };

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
		// T417: the list's filters (`colony codex filter ...`): only what the clan knows; "now" what it can get now, "lack" what it lacks to build
		bool OnlyKnown = false;
		std::string Filter;
		std::set<std::string> Unfolded;          // the pages whose "+N more" is open (`colony codex more`)
		// what matters now for the clan (CodexRelevance), made again with Known
		std::map<std::string, float> Weight;
		struct Aim { std::string Why, Target; std::map<std::string, int> Lacks; };   // a goal of the clan (work, build, fire, winter, goal), its entry and the items it lacks, most pressing first
		std::vector<Aim> Aims;
		// the table of the icons of the concepts (assets/ui/icon_concepts.json), read once
		std::map<std::string, IconConcept> Concepts;
		bool ConceptsLoaded = false;
		// what the clan knows, made again every so often (ColonyCodex.cpp, CodexKnown)
		std::set<std::string> Known;
		int KnownFrame = -1000;
		const void* KnownOf = nullptr;
		std::set<std::string> Ever;              // what it has known this session (what is known stays known: an animal out of sight)
		uint64_t EverOf = ~0ull;                 // the world's BuildCount it is for
		// the links drawn last frame in any sheet (`colony codex links`, `colony codex follow <n>` runs what a click on one does)
		// (T421: Word, the words of running text that are the link; Unlinked, the names of entries the clan does not know, found and not linked)
		struct Link { std::string Key, Where, Word; };
		std::vector<Link> Links, LinksNow, Unlinked, UnlinkedNow;
		int LinksFrame = -1;
		// T421: the names of the entries in the player's language, lower case, the longest first (CodexNames), and where they fall in the texts
		// already seen (CodexSpans: every entry, known or not; the drawing keeps the known ones)
		struct Name { std::string Lower, Key; };
		std::vector<Name> Names;
		std::string NamesOf;                     // the language and the index they were made for
		std::map<std::string, std::vector<CodexSpan>> Spans;
	};
}
