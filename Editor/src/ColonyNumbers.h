#pragma once
// T427 (documentation/01_diseno/MODO_COLONIA.md, "Numeros de herramientas y genes"): how much better each tool is and what each gene does, with
// the numbers the simulation plays, for every place of the colony's screen that names them (the person's card and its bag, the encyclopedia, the
// stock goals, the workshops' orders), so they never disagree. Nothing is written by hand: the numbers come from the data in use (items, nodes,
// society and knowledge rules, combat rules) and the formulas are those of the simulation, read and copied here (each one cites its line):
//   - a tool's speed multiplies the playback of the gather's swing (AbilityTasks.cpp:30-34 and :59); the pause between swings is the member's
//     (Tribe.cpp:2014-2015), so it is said "strokes N % faster", never "work N % faster";
//   - a tool's power first wears a node's hardness down (strikes a gather = 1 + max(0, hardness - power)) and what is left of it adds units to each
//     gather (Resources.cpp:494-512); a hoe's power adds to each plot's crop (ClanLogistics.cpp:742-744); in a fight it adds WeaponDef::Power of
//     damage a point (Combat.cpp:476);
//   - a gene g in 0..1 gives 1 + b (2 g - 1) to what its "pace", "learn" and "effects" name (Society.cpp:32): pace is the speed of the gathers of
//     that family (Society.cpp:252, read only on the gather path, Tribe.cpp:2014), learn the rate of practice (Society.cpp:233), effects the wish
//     to choose that option (a weight of the brain, not more output); longevity moves the oldest age (Society.cpp:331) and intellect is the bar of
//     the ideas one works out alone (Knowledge.cpp:125) and how fast the harder ones are understood (Techs.cpp:123).
// The texts are English templates translated by Lang (assets/ui/lang/es.json); the commands answer with a default Lang, in English.
// No ImGui in these functions; the editor's side (EditorApp::NumbersOf, the commands `colony genes` and `colony toolinfo`) is at the end of
// ColonyNumbers.cpp.
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GB
{
	struct ItemDef;
	class ItemLibrary;
	class Inventory;
	struct ResourceNodeDef;
	struct SocietyRules;
	struct Person;
	struct TechTree;
	struct CombatRules;
	struct SkillRules;
}

namespace GB::Editor
{
	class Lang;

	// What the colony's numbers read: the data of the game in use. Farming is the farming tool tag (EconomyRules::Farming::ToolTag); Combat may be null.
	struct NumbersData
	{
		const ItemLibrary* Items = nullptr;
		const std::map<std::string, ResourceNodeDef>* Nodes = nullptr;
		std::string Farming;
		const CombatRules* Combat = nullptr;
	};

	// The tool family of an item ("Item.Tool.Axe"), "" when it is no tool.
	std::string ToolFamilyOf(const ItemDef& d);
	// The tools of a family from the plainest: by power, then speed, then id (as Inventory::BestTool weighs them).
	std::vector<const ItemDef*> ToolLadder(const ItemLibrary& items, const std::string& family);

	// One gather of a node with a tool of `power` (Resources.cpp:494-512): the strikes it takes and the units it gives.
	struct GatherStroke { int Strikes = 1; int Units = 1; };
	GatherStroke StrokeOf(const ResourceNodeDef& node, int power);

	// One line: how much better `tool` is than `than` ("Flint axe against stone axe: strokes +15 % faster, +1 wood a stroke"). `than` null: what
	// cannot be done without a tool of its kind.
	std::string ToolGainLine(const Lang& L, const NumbersData& data, const ItemDef& tool, const ItemDef* than);
	// The same for one who carries `bag`: against the best tool of its kind it carries, else the plainest of the kind; the plainest one says so.
	std::string ToolGainFor(const Lang& L, const NumbersData& data, const ItemDef& tool, const Inventory* bag);
	// For the clan (a stock goal, a workshop's order): against the weakest tool of its kind in `bags` (the caller's: EditorApp::TradeBags); one
	// without any takes the store's best at the camp, so that one counts; none anywhere: what cannot be done without one.
	std::string ToolGainForClan(const Lang& L, const NumbersData& data, const ItemDef& tool, const std::vector<const Inventory*>& bags, const Inventory* store);
	// The numbers of a tool's page in the encyclopedia: against the plainest and the one before it, the pace, the power node by node, in a fight.
	std::vector<std::string> ToolFacts(const Lang& L, const NumbersData& data, const ItemDef& tool);
	// The pace of the work with a tool, against the plainest of its family: its speed times the mean units per strike over the nodes it works.
	// (The encyclopedia's bars and "the next one".)
	float ToolRate(const NumbersData& data, const ItemDef& tool);

	// What one gene of a person does, as parts ("woodcutting, mining: pace +9 %", "keener to woodcutting, mining +11 %"). Gather families: the
	// families whose pace the simulation reads (those of the nodes, Tribe.cpp:2008-2014). Tree may be null (no intellect line).
	struct GeneNumbers
	{
		std::string Gene;
		float Value = 0.5f;
		std::vector<std::string> Parts;   // never empty: "no effect yet" when nothing reads it
	};
	std::vector<GeneNumbers> GeneLines(const Lang& L, const SocietyRules& rules, const TechTree* tree, const std::set<std::string>& gatherFamilies,
		bool fights, const Person& p);
	// The families whose pace is read: the skill family of every node (SkillFamily, as Tribe::SkillFamilyOf).
	std::set<std::string> GatherFamilies(const SkillRules& skills, const std::map<std::string, ResourceNodeDef>& nodes);
}
