// The kinds of stone (GB/Game/Masonry.h, rocks.json "geology", stones.json): the world's rocks are of several stones in patches, each rock
// quarried gives its stone (the nodes with spawn.stone, each with its hardness: more strikes per gather, less with a better pick), every phase
// that needs stone takes any of them, a site remembers what it was built with (Built.<item>) and a building of a kind of stone gives what the
// kind gives (defense, warmth, company...). CPU only.
#include "GB/Game/GameContent.h"
#include "GB/Game/Masonry.h"
#include "GB/Game/Quarrying.h"
#include "GB/Game/Scenery.h"
#include "GB/Game/SimQA.h"
#include "GB/Game/Tribe.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/ContentPack.h"
#include "GB/Gameplay/GameplayWorld.h"
#include "GB/Gameplay/Resources.h"
#include "GB/Gameplay/ShippedContent.h"
#include "GB/World/Rocks.h"
#include "GB/World/WorldGen.h"
#include <algorithm>
#include <nlohmann/json.hpp>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
	}
	bool Near(float a, float b) { return std::abs(a - b) < 1e-3f; }
}

int GBTest_stone_kinds(int argc, char** argv)
{
	using namespace GB;
	ContentTargets to;
	ItemLibrary items;
	RecipeBook recipes;
	std::map<std::string, ResourceNodeDef> nodes;
	TribeConfig config;
	TechTree techs;
	std::map<std::string, BuildingDef> buildings;
	to.Items = &items; to.Recipes = &recipes; to.Nodes = &nodes; to.Techs = &techs; to.Buildings = &buildings;
	to.Roles = &config.Roles; to.Agenda = &config.Agenda; to.Economy = &config.Economy; to.Work = &config.Work;
	to.Explore = &config.Explore; to.Econ = &config.Econ; to.Player = &config.Player; to.Social = &config.Social; to.Society = &config.Society;
	to.Needs = &config.DataNeeds; to.Climate = &config.Seasons.Climate; to.Founding = &config.Founding;
	ContentPacks packs;
	AddContentSections(packs, to);
	Check(packs.Load(GamePack(), std::string(GB_ASSETS_DIR) + "/data").empty(), "the game's pack loads");

	// ---- the data agree: every stone of the rocks is a kind, every kind's item exists, has its nodes for every size and its look
	const MasonryRules& stones = DefaultMasonryRules();
	const std::shared_ptr<const RockLibrary> rocks = ShippedRockLibrary();
	Check(stones.Kinds.size() >= 7, "the kinds of stone load (stones.json)");
	nlohmann::json visuals;
	{
		std::ifstream f(std::string(GB_ASSETS_DIR) + "/data/visuals.json");
		std::stringstream ss;
		ss << f.rdbuf();
		visuals = nlohmann::json::parse(ss.str(), nullptr, false);
	}
	const nlohmann::json& materials = visuals["visuals"]["materials"];
	for (const auto& [kit, list] : rocks->Geology.Kits)
		for (const auto& [recipe, weight] : list)
		{
			const std::string stone = rocks->StoneOf(recipe);
			Check(!stone.empty() && stones.Kinds.count(stone), "geology " + kit + ": the recipe " + recipe + " names a kind of stone (" + stone + ")");
		}
	for (const auto& [id, k] : stones.Kinds)
	{
		Check(items.Find(k.Item) != nullptr, "the item of " + id + " exists (" + k.Item + ")");
		if (k.Item == "stone") continue;
		Check(stones.ByItem(k.Item) == &k, id + " gives something to a building of it");
		Check(materials.contains(k.Item) && materials[k.Item].value("masonry", "") == "kind", "a building of " + id + " has its look (visuals material " + k.Item + ", masonry kind)");
		int hardness = -1;
		bool sameHardness = true;
		for (const float size : { 0.4f, 0.9f, 1.3f, 2.2f, 3.0f })
		{
			SceneryProp p;
			p.Kind = PropKind::Rock;
			p.Stone = id;
			p.Radius = size * Quarrying::kWallShare;
			const ResourceNodeDef* def = Quarrying::RockDef(nodes, p);
			Check(def && def->Item == k.Item && def->ExtraItem == "stone", "a rock of " + id + " of size " + std::to_string(size) + " gives " + k.Item + " (and rubble)");
			if (!def) continue;
			if (hardness < 0) hardness = def->Hardness;
			sameHardness = sameHardness && def->Hardness == hardness;
		}
		Check(hardness > 0 && sameHardness, id + " is hard to break, the same in every size");
		SceneryProp pebble;
		pebble.Kind = PropKind::Rock;
		pebble.Stone = id;
		pebble.Radius = 0.25f * Quarrying::kWallShare;
		const ResourceNodeDef* loose = Quarrying::RockDef(nodes, pebble);
		Check(loose && loose->Item == "stone" && loose->RequiresTag.empty(), "a pebble of " + id + " is loose stones, picked up by hand");
	}
	for (const char* base : { "stone", "stone_dark", "limestone" })
		Check(materials.contains(base) && materials[base].value("masonry", "") == "base", std::string("the plain stone of the buildings is swapped: ") + base);
	{
		SceneryProp plain;
		plain.Kind = PropKind::Rock;
		plain.Stone = "limestone";
		plain.Radius = 1.0f * Quarrying::kWallShare;
		const ResourceNodeDef* def = Quarrying::RockDef(nodes, plain);
		Check(def && def->Item == "stone" && def->Hardness == 0, "limestone is plain stone, soft");
	}
	{
		int phases = 0, open = 0;
		for (const auto& [id, b] : buildings)
			for (const BuildingPhase& ph : b.Phases)
			{
				if (!ph.Needs.count("stone")) continue;
				++phases;
				const auto sub = ph.Substitutes.find("stone");
				bool all = true;
				for (const auto& [kid, k] : stones.Kinds)
					if (k.Item != "stone" && !ph.Needs.count(k.Item))
						all = all && sub != ph.Substitutes.end() && std::find(sub->second.begin(), sub->second.end(), k.Item) != sub->second.end();
				open += all ? 1 : 0;
			}
		std::fprintf(stderr, "  %d of %d phases that need stone take every kind\n", open, phases);
		Check(phases > 0 && open == phases, "every phase that needs stone takes every kind of stone");
	}

	// ---- the provinces: patches of several stones, the kit's sizes kept, the same answer every time
	{
		const auto* temperate = rocks->Geology.Of("temperate");
		Check(temperate && temperate->size() >= 3 && temperate->front().first == rocks->Kit("temperate")->front().Recipe, "the temperate kit has its provinces, its own stone first");
		std::map<int, int> share;
		const int n = 120;
		for (int i = 0; i < n; ++i)
			for (int j = 0; j < n; ++j) ++share[rocks->Geology.Pick("temperate", static_cast<float>(i) * 37.0f, static_cast<float>(j) * 37.0f, 7u)];
		std::string text;
		bool fair = true;
		float total = 0.0f;
		for (const auto& [r, w] : *temperate) total += w;
		for (size_t k = 0; k < temperate->size(); ++k)
		{
			const float got = static_cast<float>(share[static_cast<int>(k)]) / static_cast<float>(n * n), want = (*temperate)[k].second / total;
			char b[96];
			std::snprintf(b, sizeof b, "%s %.2f (%.2f) ", (*temperate)[k].first.c_str(), static_cast<double>(got), static_cast<double>(want));
			text += b;
			fair = fair && std::abs(got - want) < 0.1f;
		}
		std::fprintf(stderr, "  temperate provinces: %s\n", text.c_str());
		Check(fair, "each stone covers about its weight of the land");
		Check(rocks->Geology.Pick("temperate", 120.0f, -40.0f, 7u) == rocks->Geology.Pick("temperate", 120.0f, -40.0f, 7u), "a point is always of the same stone");
		int same = 0;
		for (int i = 0; i < 100; ++i) same += rocks->Geology.Pick("temperate", static_cast<float>(i), 0.0f, 7u) == rocks->Geology.Pick("temperate", static_cast<float>(i) + 4.0f, 0.0f, 7u) ? 1 : 0;
		Check(same > 85, "neighbouring rocks share their stone (patches, not salt and pepper)");
	}
	WorldDesc d;
	d.Type = WorldType::Temperate;
	d.Seed = 5;
	const GeneratedWorld world = WorldGenerator::GenerateData(d);
	{
		Check(world.RockStoneIds.size() == world.RockRecipes.size(), "every rock recipe of the world names its stone");
		const size_t kit = rocks->Kit("temperate")->size();
		bool sizes = world.RockRecipes.size() % kit == 0;
		for (size_t i = kit; sizes && i < world.RockRecipes.size(); ++i) sizes = Near(world.RockRecipes[i].Size, world.RockRecipes[i % kit].Size);
		Check(sizes, "a province's rocks keep the kit's sizes (the navigation blocks the same)");
		std::map<std::string, int> count;
		for (const RockPlacement& r : world.Rocks) ++count[world.RockStoneIds[static_cast<size_t>(r.Variant)]];
		std::string text;
		for (const auto& [s, c] : count) text += s + " " + std::to_string(c) + " ";
		std::fprintf(stderr, "  temperate 5 rocks: %s\n", text.c_str());
		Check(count.size() >= 3 && count["limestone"] > 0, "the world has rocks of several stones, limestone among them");
		if (argc > 1 && std::string(argv[1]) == "rocks")   // (`GBSimTests stone_kinds rocks`: each rock of temperate 5 and its stone, to frame a picture)
			for (size_t i = 0; i < world.Rocks.size(); ++i)
				std::fprintf(stderr, "  Rock %zu at %.1f %.1f scale %.2f: %s\n", i + 1, static_cast<double>(world.Rocks[i].Position.x), static_cast<double>(world.Rocks[i].Position.z),
					static_cast<double>(world.Rocks[i].Scale), world.RockStoneIds[static_cast<size_t>(world.Rocks[i].Variant)].c_str());
		const GeneratedWorld again = WorldGenerator::GenerateData(d);
		bool same = again.Rocks.size() == world.Rocks.size();
		for (size_t i = 0; same && i < world.Rocks.size(); ++i) same = again.Rocks[i].Variant == world.Rocks[i].Variant;
		Check(same, "the same world has the same stones");
	}

	// ---- hardness: quartz (3) takes four strikes a gather by hand, one with a bronze pick (power 3)
	{
		std::map<std::string, ResourceNodeDef> one = { { "rock_quartz", nodes.at("rock_quartz") } };
		EntityWorld entities;
		GameplayWorld gameplay;
		RegisterResourceContent(gameplay.Library, one);
		{
			Entity& e = *entities.Find(entities.Create("rock quartz 1"));
			e.Gameplay.emplace();
			e.Gameplay->Tags = { "Resource.Node", "Resource.Node.rock_quartz", ResourceKindTag(one.at("rock_quartz")) };
			e.Gameplay->Attributes = { { "Amount", 8.0f, 0.0f, 8.0f } };
		}
		entities.Find(entities.Create("Worker"))->Gameplay.emplace();
		gameplay.Load(entities);
		std::map<std::string, int> got;
		ResourceSystem system;
		system.Bind(gameplay, one, [&](const std::string&, const std::string& item, int count) { got[item] += count; });
		AbilitySystemComponent* node = nullptr;
		for (const std::string& name : gameplay.Names())
			if (AbilitySystemComponent* a = gameplay.Find(name); a && a->HasTag("Resource.Node.rock_quartz")) node = a;
		AbilitySystemComponent* worker = gameplay.Find("Worker");
		Check(node && worker, "a quartz rock and a worker");
		if (node && worker)
		{
			auto strikes = [&](int n) { for (int i = 0; i < n; ++i) node->SendEvent({ "Event.Resource.Gather", worker, node }); };
			strikes(3);
			Check(got["quartz"] == 0, "three strikes only chip quartz");
			strikes(1);
			Check(got["quartz"] == 1, "the fourth gives a piece");
			const std::string power = ResourceSystem::PowerAttribute("Item.Tool.Pickaxe");
			if (!worker->Attributes().Has(power)) worker->Attributes().Define(power, 0.0f, 0.0f, 10.0f);
			worker->Attributes().SetBase(power, 3.0f);
			strikes(1);
			Check(got["quartz"] == 2, "a bronze pick breaks it at every strike");
			worker->Attributes().SetBase(power, 5.0f);
			strikes(1);
			Check(got["quartz"] == 5, "and a better one takes more each time (what is left of its power after the hardness)");
		}
	}

	// ---- a site remembers what it was built with; a stone stands in for plain stone
	{
		EntityWorld entities;
		const BuildingDef& hut = buildings.at("hut");
		BuildSite(entities, hut, "Hut 9", glm::vec3(0.0f), 0.0f);
		GameplayWorld gameplay;
		RegisterBuildingContent(gameplay.Library);
		gameplay.Load(entities);
		AbilitySystemComponent* site = gameplay.Find("Hut 9");
		Check(site != nullptr, "a hut site");
		if (site)
		{
			const SiteState before = ReadSite(*site, hut);
			const int wanted = before.Missing.count("stone") ? before.Missing.at("stone") : 0;
			Check(wanted > 0, "its first phase needs stone");
			const int taken = DeliverToSite(*site, hut, "marble", 99);
			Check(taken == wanted && !ReadSite(*site, hut).Missing.count("stone"), "marble stands in for it");
			Check(site->Attributes().Has("Built.marble") && Near(site->Attributes().Base("Built.marble"), static_cast<float>(taken)), "and the site remembers it (Built.marble)");
			const BuildingStone s = StoneOfBuilding(stones, *site);
			Check(s.Kind && s.Kind->Id == "marble" && Near(s.Share, 1.0f), "a hut of marble");
		}
		const BuildingStone half = StoneOfBuilding(stones, [](const std::string& item) { return item == "granite" ? 4.0f : item == "stone" ? 4.0f : 0.0f; });
		Check(half.Kind && half.Kind->Id == "granite" && Near(half.Share, 0.5f) && half.Units == 8, "half granite, half plain stone");
		const EnsembleGives g = GivesAt(half.Kind->Gives, half.Share);
		Check(Near(g.Defense, 0.5f * half.Kind->Gives.Defense) && Near(g.Keep, 1.0f + 0.5f * (half.Kind->Gives.Keep - 1.0f)), "gives half of what granite gives");
		Check(!StoneOfBuilding(stones, [](const std::string& item) { return item == "stone" ? 6.0f : 0.0f; }).Kind, "plain stone is no kind");
		MasonryRules bad;
		Check(!LoadMasonryRules(R"({ "stones": { "x": { "item": "stone", "gives": { "speed": 1 } } } })", bad).empty(), "an unknown gift is refused");
		Check(!LoadMasonryRules(R"({ "stones": { "x": { "gives": { "defense": 1 } } } })", bad).empty(), "a kind needs its item");
		Check(!LoadMasonryRules(R"({ "fittings": { "x": { "item": "glass", "gives": { "speed": 1 } } } })", bad).empty(), "a fitting's unknown gift is refused");
	}

	// ---- refined materials (2026-12-16): glass from the kiln and iron sheet from the forge, each with its technology, set into a
	// building's walls and roof ("fittings" of stones.json), and the glass house that asks both
	{
		for (const char* f : { "glass", "iron_sheet" })
		{
			const auto it = stones.Fittings.find(f);
			Check(it != stones.Fittings.end() && items.Find(it->second.Item) && !(it->second.Gives == EnsembleGives{}), std::string("the fitting ") + f + " is an item and gives something");
			Check(recipes.Find(f) != nullptr && recipes.Makes(f), std::string("a recipe makes ") + f);
		}
		const TechDef* glassmaking = techs.Find("glassmaking");
		const TechDef* sheet = techs.Find("sheet_metal");
		Check(glassmaking && std::count(glassmaking->Recipes.begin(), glassmaking->Recipes.end(), "glass"), "glassmaking makes glass");
		Check(sheet && std::count(sheet->Recipes.begin(), sheet->Recipes.end(), "iron_sheet") && std::count(sheet->Buildings.begin(), sheet->Buildings.end(), "glass_house"),
			"sheet metal makes iron sheet and opens the glass house");
		const auto house = buildings.find("glass_house");
		Check(house != buildings.end(), "the glass house is a building");
		if (house != buildings.end())
		{
			bool glass = false, sheetRoof = false;
			for (const BuildingPhase& p : house->second.Phases)
			{
				if (BuiltPart(p) == "walls" && p.Needs.count("glass")) glass = true;
				if (BuiltPart(p) == "roof" && p.Needs.count("iron_sheet")) sheetRoof = true;
			}
			Check(glass && sheetRoof, "its walls ask glass and its roof iron sheet");
		}
		const auto fitted = FittingsOfBuilding(stones, [](const std::string& item) { return item == "glass" ? 2.0f : item == "iron_sheet" ? 20.0f : 0.0f; });
		Check(fitted.size() == 2, "a building with glass and iron sheet has both fittings");
		for (const auto& [f, share] : fitted)
			Check(f->Id == "glass" ? Near(share, std::min(1.0f, 2.0f / f->Full)) : Near(share, 1.0f), "each by its share of what gives it all (" + f->Id + ")");
		const EnsembleGives both = Combined(GivesAt(stones.Fittings.at("glass").Gives, 1.0f), GivesAt(stones.Fittings.at("iron_sheet").Gives, 1.0f));
		Check(Near(both.Rest, stones.Fittings.at("glass").Gives.Rest + stones.Fittings.at("iron_sheet").Gives.Rest)
			&& Near(both.Keep, stones.Fittings.at("glass").Gives.Keep * stones.Fittings.at("iron_sheet").Gives.Keep), "together: the sums added, the factors multiplied");
	}

	// ---- in a clan: a granite storage defends and keeps, a basalt hut warms, a marble hall gives company
	{
		SimSetup setup;
		setup.World = &world;
		setup.Items = &items; setup.Recipes = &recipes; setup.Nodes = &nodes; setup.Config = &config; setup.Techs = &techs; setup.Buildings = &buildings;
		setup.Members = 4;
		SimRun run(setup);
		Check(run.Ok(), "a run on the generated world");
		if (run.Ok())
		{
			Tribe& t = run.Brain();
			const glm::vec2 camp = run.Camp();
			std::string storage;
			Check(t.RaiseBuilding("storage", camp + glm::vec2(9.0f, 6.0f), 0.0f, &storage).empty(), "a storage stands");
			run.Run(2.0);
			const float defense0 = t.Defense(), keep0 = t.StoreKeep();
			Check(t.MasonryReport().find("no building of a kind of stone") != std::string::npos, "built of plain stone, it is no kind");
			AbilitySystemComponent* a = const_cast<AbilitySystemComponent*>(run.View().Gameplay->Find(storage));   // (the run's own world: the test writes what deliveries would)
			Check(a != nullptr, "its ability system");
			if (a)
			{
				a->Attributes().Define("Built.granite", 0.0f, 0.0f, 1e6f);
				a->Attributes().SetBase("Built.granite", 6.0f);
				run.Run(2.0);
				const BuildingStone stone = StoneOfBuilding(stones, *a);   // (raised whole, it was built of plain stone too: granite is its share)
				std::fprintf(stderr, "  %s", t.MasonryReport().c_str());
				Check(stone.Kind && stone.Kind->Id == "granite" && stone.Share > 0.0f && stone.Share < 1.0f, "a storage mostly of granite");
				const EnsembleGives g = GivesAt(stone.Kind ? stone.Kind->Gives : EnsembleGives{}, stone.Share);
				Check(g.Defense > 0.0f && Near(t.Defense(), defense0 + g.Defense), "a granite storage adds its defense to the clan's");
				Check(g.Keep < 1.0f && Near(t.StoreKeep(), keep0 * g.Keep), "and keeps the food longer");
				Check(t.MasonryReport().find(storage + " (storage): granite") != std::string::npos, "the report names it");
				// an iron sheet roof on it: a store under it keeps drier and holds more (fittings, stones.json)
				const float keep1 = t.StoreKeep();
				const int cap1 = t.StoreCap();
				a->Attributes().Define("Built.iron_sheet", 0.0f, 0.0f, 1e6f);
				a->Attributes().SetBase("Built.iron_sheet", 8.0f);
				run.Run(2.0);
				const Fitting& sheet = stones.Fittings.at("iron_sheet");
				Check(Near(t.StoreKeep(), keep1 * GivesAt(sheet.Gives, std::min(1.0f, 8.0f / sheet.Full)).Keep), "an iron sheet roof keeps the store's food longer");
				Check(t.StoreCap() > cap1, "and holds more");
				Check(t.MasonryReport().find("iron_sheet") != std::string::npos, "the report names the fitting");
			}
		}
	}

	if (failures) { std::fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
	std::fprintf(stderr, "stone_kinds: ok\n");
	return 0;
}
