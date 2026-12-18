#pragma once
#include "GB/Gameplay/Items.h"
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	// Production chains (H18): from what a clan wants to the recipes it has to run, intermediates included. Pure CPU, deterministic (wants in the
	// order given, recipes by id), no scene: the tribe feeds it and posts the result on its job board (TribeEconomy.cpp).
	//
	// A want is an item and a number of units (the tool of a trade a member lacks, a better tool once the clan knows it, a building material, a
	// stock target of an intermediate such as cordage). For each one, what the stock already holds is set aside first (a unit counts for one want
	// only); what is missing is made by the first recipe (by id) that makes the item, that the clan knows and whose station it has, in as many
	// batches as it takes; and each input of that recipe becomes a want of its own, one level deeper, up to `Depth`. An input no recipe makes is a
	// raw shortage (it must be gathered). A want whose only recipes the clan does not know yet is not made, but with `Experiment` its inputs are
	// still wanted (raw or made), so the clan has at hand what it needs to try it and work the technology out (E5): this is how a clan that knows
	// cordage makes it so that flint knapping, which needs cordage, can be found by experimenting.

	struct ProductionWant
	{
		std::string Item;
		int Units = 1;
		std::string Why;                         // for people: "Biel lacks a flint_axe", "keeps 2 cordage"
		bool Make = true;                        // false: someone else makes the item itself (a member its own tool): only its inputs are planned
	};

	struct ProductionStep
	{
		std::string Recipe;
		std::string Output;
		int Batches = 1;                         // times the recipe runs (Batches x OutputCount units)
		int Depth = 0;                           // 0 = it makes a want, 1 = an input of one, ...
		bool Ready = false;                      // the stock holds every input of one batch now (it can start)
		std::string Why;                         // "cordage for flint_axe (Biel lacks a flint_axe)"
	};

	struct ProductionPlan
	{
		std::vector<ProductionStep> Steps;       // in the order found (a want, then what it needs)
		std::map<std::string, int> Raw;          // raw shortages: item -> units to gather
		std::vector<std::string> Blocked;        // wants nothing can make now ("flint_axe: does not know how", "dried_berry: no drying_rack")
	};

	struct ProductionQuery
	{
		int Depth = 3;                           // the deepest level of inputs planned (0 = only the wants themselves)
		bool Experiment = true;                  // also want the inputs of a recipe the clan does not know yet (to try it)
		int MaxBatches = 3;                      // most batches one step asks for at once (the rest waits for the next plan)
		std::function<bool(const Recipe&)> Known;        // the clan knows how to make it (nullptr = it knows all)
		std::function<bool(const Recipe&)> Learnable;    // someone could find it now by trying (its technology's requirements are known; nullptr = yes):
		                                                 // only then are its inputs wanted to try it (smelting's ore waits for pottery)
		std::function<bool(const std::string&)> Station; // the clan has that station ("" is always had; nullptr = it has them all)
		std::function<bool(const Recipe&)> Allowed;      // TL4 (prototype): the player allows it somewhere (RecipeChoices; nullptr = all): if not, another recipe
	};

	// Plans the wants against `stock` (item -> units at hand). Deterministic for the same input.
	ProductionPlan PlanProduction(const std::vector<ProductionWant>& wants, const std::map<std::string, int>& stock, const RecipeBook& recipes, const ProductionQuery& query);

	// The recipes that make `item`, by id.
	std::vector<const Recipe*> RecipesFor(const RecipeBook& recipes, const std::string& item);

	// The recipe of a tool to ask for (the tool of a trade, a better one, the farm tool): of the recipes whose output carries `tag` with a power
	// above `above`, at a station the clan has, a known one first, else one to try (E5). Among the known ones, P-F10: those whose every input is
	// at hand (`Have`: the store and the bags) come first, so that the clan asks for the tool it can make now and not for a better one it has
	// nothing to make with (a copper hoe without copper); when none has its inputs, the best as always (the power of its output, then its speed,
	// then the id). `known` says whether the one returned is known.
	struct ToolRecipeQuery
	{
		std::function<bool(const Recipe&)> Known;        // nullptr = it knows all
		std::function<bool(const std::string&)> Station; // nullptr = it has them all
		std::function<int(const std::string&)> Have;     // units of an item at hand; nullptr = the inputs are not looked at (the old choice)
	};
	const Recipe* BestToolRecipe(const RecipeBook& recipes, const ItemLibrary& items, const std::string& tag, int above, const ToolRecipeQuery& query, bool& known);

	// For people: one line per step, then the raw shortages and what is blocked.
	std::string PlanReport(const ProductionPlan& plan);

	// T10 K10: what the clan wants made (Tribe::Wants) and its plan now (Tribe::PlanNow), as pure functions of what they read, the way
	// PlanBuildingNeeds reads a SettlementFacts. The tribe fills the input for one call (Tribe::ProductionInputs, TribeEconomy.cpp); the
	// callbacks answer what needs its store, knowledge or components, they must not change anything and are not kept past the call.
	struct TribeConfig;

	// A member as the wants see it: every member, dead or alive, in the clan's order.
	struct ProductionMember
	{
		bool Dead = false;
		const Inventory* Bag = nullptr;          // its body's bag (nullptr: no body; it counts only as alive)
		std::string Role;                        // TribeConfig::Roles key
		bool CanFarm = false;                    // (living members with a body) it may farm (Tribe::CanFarm)
	};

	struct ProductionInput
	{
		const TribeConfig* Config = nullptr;     // the rules (production, roles, farming, crops, diet, seasons, needs)
		const ItemLibrary* Items = nullptr;      // nullptr (or no recipes): nothing is wanted, nothing planned
		const RecipeBook* Recipes = nullptr;
		const Inventory* Store = nullptr;        // the main store
		const std::map<std::string, ResourceNodeDef>* Nodes = nullptr;              // the node kinds of the land (what can be gathered)
		const std::map<std::string, std::map<std::string, int>>* Demand = nullptr;  // source -> item -> units (a site's materials, H8)
		const std::map<std::string, Inventory>* Pantries = nullptr;                 // household -> what it keeps at home (N1b)
		std::vector<ProductionMember> Members;
		int Fields = 0;                          // fields marked out
		int FieldsWanted = 0;                    // fields the clan marks out now (Tribe::FieldsWanted)
		double Now = 0.0;                        // the world clock (Tribe::WorldSeconds)
		std::function<bool(const Recipe&)> Known;                       // the clan knows how to make it (Tribe::ClanKnows)
		std::function<bool(const std::string&)> Station;                // the clan has that station (Tribe::StationAt)
		std::function<int(const std::string&)> Stored;                  // units in the store and the stockpiles (Tribe::Stored)
		std::function<bool(const std::string&)> IsFood;                 // Tribe::IsFood
		std::function<float(const std::string&)> StockWanted;           // Tribe::StockWanted
		std::function<int(const std::string&)> StoreCap;                // Tribe::StoreCap
		std::function<float()> StoreKeep;                                // Tribe::StoreKeep (a call: it reads the placements, whose cache refreshes on its own clock)
		std::function<float(const std::string&)> Nutrition;             // what a unit sates (FoodStock::Nutrition)
		std::function<float(const std::string&)> Meals;                 // ... in plain meals (FoodStock::Meals)
		std::function<void(std::vector<ProductionWant>&)> Asked;        // the player's orders, after the demand (stock goals T307, workshops TL4)
		bool AskedOnly = false;   // T464 (ColonyAutonomy.h): the player's clan of the colony wants only the sites' demand and what the player asked (no tool, basket, hoe nor kept intermediate of its own)
		// only for the plan (PlanProductionNow):
		std::function<void(std::map<std::string, int>&)> Unreserve;     // takes out of the stock what the workshops' inputs reserve (TL2)
		std::function<bool(const Recipe&)> Learnable;                   // ProductionQuery::Learnable
		std::function<bool(const Recipe&)> Allowed;                     // ProductionQuery::Allowed (nullptr: all)
		std::function<std::vector<ProductionStep>(std::vector<ProductionWant>&)> Cook;   // T300: the clan's cooking steps (it may add wants)
	};

	// What the clan wants made now, in this order: the tools its members lack, better tools, containers, the farm tool, the demand, the
	// player's orders, the intermediates the store keeps and the food to preserve. Empty without items or recipes.
	std::vector<ProductionWant> ProductionWants(const ProductionInput& in);
	// The wants planned against the stock (PlanProduction with the production rules), with the cooking steps merged in.
	ProductionPlan PlanProductionNow(const ProductionInput& in);
}
