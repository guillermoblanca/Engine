// 2026-12-15: the ages of the material (GB/Game/MaterialAges.h). The clan is in the last age of which it knows a technology, prospects for the
// materials of the next one it has not found, and once one is found reaches for its technology. No eras: nothing here gates learning. CPU only, a
// tribe without a scene: the members' bodies are stand-ins that only hold a bag.
#include "GB/Game/GameContent.h"
#include "GB/Game/MaterialAges.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/UseLearning.h"
#include "GB/Gameplay/GameplayWorld.h"
#include "GB/Gameplay/ShippedContent.h"
#include "GB/Scene/Entity.h"
#include <algorithm>
#include <cstdio>
#include <string>

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
	}

	class StandIn : public GB::ITribeBody
	{
	public:
		bool Busy() const override { return false; }
		bool Failed() const override { return false; }
		glm::vec2 Position() const override { return { 0.0f, 0.0f }; }
		bool Do(const std::string&, std::string&) override { return true; }
		GB::Inventory& Bag() override { return m_Bag; }
	private:
		GB::Inventory m_Bag{ 12, 0.0f };
	};

	bool InFrontier(const GB::Tribe& t, const std::string& material)
	{
		const auto f = GB::MaterialAges::Frontier(t.Context());
		return std::any_of(f.begin(), f.end(), [&](const GB::AgeFrontier& a) { return a.Material == material; });
	}
}

using namespace GB;

int GBTest_material_ages(int, char**)
{
	ItemLibrary items;
	RecipeBook recipes;
	std::map<std::string, ResourceNodeDef> nodes;
	RegisterEraOneItems(items, recipes, nodes);
	const TechTree techs = DefaultTechs();
	const std::vector<MaterialAge>& ages = techs.Rules.Ages;
	Check(ages.size() >= 5 && ages[0].Id == "stone" && ages[1].Id == "clay" && ages[2].Id == "copper", "the data has the ages of the material in order");
	for (const MaterialAge& a : ages)
	{
		Check(!a.Materials.empty() && !a.Techs.empty(), "each age names its materials and its technologies");
		for (const std::string& t : a.Techs) Check(techs.Find(t) != nullptr, "each age's technology is in the tree");
		for (const std::string& m : a.Materials) Check(items.Find(m) != nullptr, "each age's material is an item");
	}
	{   // the tree's text round trip keeps the ages
		TechTree again;
		Check(LoadTechs(TechsToJson(techs), again).empty() && again.Rules.Ages == ages, "the ages survive the tree's JSON");
	}

	StandIn ana, biel;
	EntityWorld entities;
	GameplayWorld gameplay;
	Tribe t;
	t.Config.Society = DefaultSocietyRules();
	t.Bind(entities, gameplay, items, recipes, nodes);   // (the kinds of node: what can be found and so prospected)
	t.AddMember("Ana", "forager", &ana);
	t.AddMember("Biel", "forager", &biel);
	t.SetTechs(&techs);

	// the start: no age yet; flint (the stone age) is the frontier, nothing found
	Check(MaterialAges::Current(t.Context()) == -1, "a new clan is in no age yet");
	Check(InFrontier(t, "flint"), "flint, not found, is the frontier of a new clan");
	Check(!InFrontier(t, "copper_ore"), "copper is two ages away: not yet looked for");
	Check(MaterialAges::Prospect(t.Context()) == "flint", "the clan prospects for flint");
	Check(MaterialAges::Goal(t.Context()).empty(), "nothing found: no age's technology to reach for");

	// flint found (in a bag): the frontier moves on, the clan reaches for flint knapping
	ana.Bag().Add(items, "flint", 2);
	UseLearning::Forget();
	Check(MaterialAges::Goal(t.Context()).empty(), "step 1 not open (the camp's first plan opens it): flint knapping waits");
	t.Knowledge().RaiseTier(1);
	Check(!InFrontier(t, "flint") && MaterialAges::Goal(t.Context()) == "flint_knapping", "flint found: the clan reaches for flint knapping");
	std::printf("flint found: %s\n", MaterialAges::Text(t).c_str());

	// the stone age known, then clay: the copper age is next, but its step (smelting, tier 4) is not near
	Check(t.Knowledge().GrantClan("flint_knapping").empty(), "flint knapping is granted");
	Check(MaterialAges::Current(t.Context()) == 0, "knowing flint knapping, the clan is in the stone age");
	Check(t.Knowledge().GrantClan("wattle_and_daub").empty() && t.Knowledge().GrantClan("pottery").empty(), "pottery is granted");
	Check(MaterialAges::Current(t.Context()) == 1, "knowing pottery, the clan is in the clay age");
	Check(!InFrontier(t, "copper_ore"), "copper ore waits while smelting's step is two steps away");
	t.Knowledge().RaiseTier(3);
	Check(InFrontier(t, "copper_ore") && MaterialAges::Prospect(t.Context()) == "copper_ore", "the step before smelting's open: the clan prospects for copper ore");
	Check(MaterialAges::Goal(t.Context()).empty(), "copper not found: smelting is not a goal yet");
	std::printf("clay age, tier 3: %s\n", MaterialAges::Text(t).c_str());

	// copper found: no longer prospected; smelting is the goal once its step is open and a kiln or a forge stands (its physical gate)
	biel.Bag().Add(items, "copper_ore", 3);
	UseLearning::Forget();
	Check(!InFrontier(t, "copper_ore"), "copper ore found: no longer prospected");
	Check(MaterialAges::Goal(t.Context()).empty(), "no kiln, no forge, tier 3: smelting waits");
	Check(MaterialAges::Text(t).find("copper_ore found") != std::string::npos, "the report says copper ore was found");

	// a clan that learnt smelting from a neighbour skips the clay age's frontier: it is in the copper age, tin is next
	Check(t.Knowledge().GrantClan("smelting").empty(), "smelting is granted");
	t.Knowledge().RaiseTier(4);
	Check(MaterialAges::Current(t.Context()) == 2 && InFrontier(t, "tin_ore"), "in the copper age the clan prospects for tin");

	if (failures == 0) std::printf("material_ages: all checks passed\n");
	return failures == 0 ? 0 : 1;
}
