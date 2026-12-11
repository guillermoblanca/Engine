// T10 K10 (documentation/02_tecnico/arquitectura/TRIBE_REFACTOR.md): what a clan wants made is a pure function of a ProductionInput
// (GB/Game/Production.h), with no Tribe. A member without the tool of its trade, a site's demand, an order of the player and the store's
// intermediates come out in that order; the plan asks for the raw inputs of the tool.
#include "GB/Game/Production.h"
#include "GB/Game/TribeTypes.h"
#include <cstdio>
#include <string>

using namespace GB;

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
	}
}

int GBTest_production_wants(int, char**)
{
	ItemLibrary items;
	ItemDef axe;
	axe.Id = "stone_axe";
	axe.Tags = { "Item.Tool.Axe" };
	items.Add(axe);
	for (const char* id : { "stone", "branch", "flint", "cordage" })
	{
		ItemDef d;
		d.Id = id;
		items.Add(d);
	}
	RecipeBook recipes;
	Recipe r;
	r.Id = "stone_axe";
	r.Inputs = { { "stone", 1 }, { "branch", 1 } };
	r.Output = "stone_axe";
	recipes.Add(r);

	TribeConfig config;
	config.Roles["woodcutter"].Tool = "stone_axe";
	config.Roles["woodcutter"].ToolTag = "Item.Tool.Axe";
	config.Econ.Production.ContainersPerMember = 0.0f;
	config.Econ.Production.PreserveAbove = 0.0f;
	config.Econ.Farming.ToolTag.clear();

	const Inventory store(20);
	const Inventory bag(8);
	const std::map<std::string, ResourceNodeDef> nodes;
	const std::map<std::string, std::map<std::string, int>> demand{ { "hut", { { "branch", 3 } } } };
	const std::map<std::string, Inventory> pantries;

	ProductionInput in;
	in.Config = &config;
	in.Items = &items;
	in.Recipes = &recipes;
	in.Store = &store;
	in.Nodes = &nodes;
	in.Demand = &demand;
	in.Pantries = &pantries;
	in.Members = { { false, &bag, "woodcutter", false }, { true, nullptr, "woodcutter", false } };
	in.Stored = [](const std::string&) { return 0; };
	in.Asked = [](std::vector<ProductionWant>& out) { out.push_back({ "flint", 2, "you keep 2 flint" }); };
	in.Unreserve = [](std::map<std::string, int>&) {};
	in.Cook = [](std::vector<ProductionWant>&) { return std::vector<ProductionStep>(); };

	const std::vector<ProductionWant> wants = ProductionWants(in);
	Check(wants.size() == 4, "four wants: the tool, the demand, the player's order and the store's cordage");
	if (wants.size() == 4)
	{
		Check(wants[0].Item == "stone_axe" && wants[0].Units == 1 && !wants[0].Make, "the living member lacks its axe (the dead one does not count); it makes it itself");
		Check(wants[1].Item == "branch" && wants[1].Units == 3, "then the site's demand");
		Check(wants[2].Item == "flint" && wants[2].Units == 2, "then the player's order, after the demand");
		Check(wants[3].Item == "cordage" && wants[3].Units == 2, "then the intermediates the store keeps");
	}

	const ProductionPlan plan = PlanProductionNow(in);
	Check(plan.Raw.count("stone") == 1 && plan.Raw.at("stone") == 1, "the plan asks for the stone of the axe");

	ProductionInput none;
	Check(ProductionWants(none).empty() && PlanProductionNow(none).Steps.empty(), "without items or recipes nothing is wanted");

	if (failures == 0) std::printf("production_wants: ok\n");
	return failures == 0 ? 0 : 1;
}
