// D114 + D112 (documentation/01_diseno/PLAYTEST_2026-12-18_PROPUESTAS.md, notes 18, 19 and 24), simple checks:
//   1. the nomads' valley (highland_valley_settle.json, seed 5, as GB.exe's "Nomad band" builds it: 3 km at 1025, 40000 trees, 900 rocks, the
//      wild nodes at the pack's abundance): the world's wild grain is there but far from the band's camp; the founding's `near` (colony.json)
//      plants what is missing, so the camp has 3 wild grain 8 to 30 m away (GB/Game/StartNodes.h);
//   2. looking for seed on the ground (GB/Game/SeedForage.h): a search finds a seed of the table of its biome (the meadow's has the cereals, at a
//      low chance), the "default" table for a biome the data does not name, and the same search finds the same thing;
//   3. the pace of hunger and thirst of the data (rules/tribe.json "needs", GB/Game/NeedsRules.h) is the one the code had, and no food of the
//      diet says its own thirst yet, so every meal still gives NeedsConfig::FoodThirst.
// CPU only, no window.
#include "GB/Game/Economy.h"
#include "GB/Game/FoundingRules.h"
#include "GB/Game/MealLog.h"
#include "GB/Game/NeedsRules.h"
#include "GB/Game/SeedForage.h"
#include "GB/Game/Social.h"
#include "GB/Game/StartNodes.h"
#include "GB/Gameplay/ShippedContent.h"
#include "GB/Gameplay/WorldResources.h"
#include "GB/Scene/Entity.h"
#include "GB/World/WorldGen.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
	}
}

using namespace GB;

int GBTest_seed_start(int, char**)
{
	const ShippedCatalog& shipped = Shipped();
	Check(shipped.Error.empty(), "the game's pack loads: " + shipped.Error);

	// ---- 1. the valley of the nomads
	{
		std::ifstream file(std::string(GB_ASSETS_DIR) + "/data/terrain_graphs/highland_valley_settle.json", std::ios::binary);
		std::stringstream text;
		text << file.rdbuf();
		WorldDesc desc;   // (GameShell.cpp, ShellNew: the preset's graph)
		const std::string error = SetWorldGraphJson(desc, text.str());
		Check(error.empty(), "highland_valley_settle.json reads: " + error);
		desc.GeneratorVersion = kWorldGeneratorLatest;
		desc.Type = WorldType::Temperate;
		desc.Seed = 5;
		desc.Size = 3000.0f;
		desc.Resolution = 1025;
		desc.TreeBudget = 40000;
		desc.RockBudget = 900;
		const GeneratedWorld world = WorldGenerator::GenerateData(desc);
		Check(world.TerrainRef != nullptr, "the valley is generated");
		if (world.TerrainRef)
		{
			const ResourceGround ground = ResourceGroundOf(world);
			NatureConfig nature = shipped.Nature;
			if (!(nature.Abundance > 0.0f)) nature.Abundance = 1.0f;
			const std::vector<ResourceSpot> spots = PlanWorldNature(ground, shipped.Nodes, nature, desc.Seed);
			int zones = 0;
			for (const ResourceZone& z : PlanResourceZones(ground, shipped.Nodes, desc.Seed)) zones += z.Node == "wild_grain" ? 1 : 0;
			int grain = 0;
			// the band's camp on that map (`shell new preset nomad`, then `colony reach`: "reach 35.0 m round -401.4 153.1")
			const glm::vec2 camp(-401.4f, 153.1f);
			float nearest = 1e9f;
			for (const ResourceSpot& s : spots)
				if (s.Node == "wild_grain") { ++grain; nearest = std::min(nearest, glm::distance(glm::vec2(s.Position.x, s.Position.z), camp)); }
			std::printf("valley seed 5: %zu wild nodes, wild_grain %d in %d zones, the nearest %.0f m from the band's camp\n", spots.size(), grain, zones, static_cast<double>(nearest));
			Check(zones >= 3 && grain > 0, "the world's wild grain grows in its zones (" + std::to_string(zones) + " zones, " + std::to_string(grain) + " nodes)");
			Check(nearest > 30.0f, "without the founding's near, no wild grain within 30 m of the band's camp (the playtest's map)");

			EntityWorld scene;
			BuildWorldResources(scene, spots, shipped.Nodes);
			const FoundingRules rules = DefaultFoundingRules();
			const auto near = rules.Near.find("wild_grain");
			Check(near != rules.Near.end() && near->second.Count == 3 && near->second.Within == 30.0f && near->second.From == 8.0f, "colony.json: the founding promises 3 wild grain 8 to 30 m from the camp");
			std::vector<std::string> made;
			const std::string line = StartNodes::Plant(scene, rules, shipped.Nodes, ground, camp, desc.Seed, &made);
			std::printf("  planted: %s\n", line.c_str());
			Check(made.size() == 3, "3 wild grain planted by the camp (" + std::to_string(made.size()) + ")");
			Check(StartNodes::CountNear(scene, "wild_grain", camp, 30.0f) >= 3 && StartNodes::CountNear(scene, "wild_grain", camp, 7.9f) == 0, "the camp has 3 wild grain 8 to 30 m away");
			for (const std::string& n : made) Check(n.rfind(StartNodes::kPrefix, 0) == 0, n + " is named as a start node");
			// planting again finds them there: nothing more
			std::vector<std::string> again;
			StartNodes::Plant(scene, rules, shipped.Nodes, ground, camp, desc.Seed, &again);
			Check(again.empty(), "a second time nothing is missing");
			// the same world and seed plant the same spots
			EntityWorld other;
			BuildWorldResources(other, spots, shipped.Nodes);
			const std::vector<StartNodes::Plan> a = StartNodes::PlanFor(rules, shipped.Nodes, ground, other, camp, desc.Seed);
			const std::vector<StartNodes::Plan> b = StartNodes::PlanFor(rules, shipped.Nodes, ground, other, camp, desc.Seed);
			Check(a.size() == 1 && b.size() == 1 && a[0].Spots == b[0].Spots && a[0].Spots.size() == 3, "the plan is deterministic");
		}
	}

	// ---- 2. looking for seed on the ground
	{
		const ForageRules& rules = DefaultEconomyRules().Farming.Forage;
		Check(rules.On() && rules.Searches > 0 && rules.Seconds > 0.0f, "economy.json: farming.forage is on");
		std::map<std::string, int> meadow, nowhere;
		for (int i = 0; i < 4000; ++i)
		{
			const uint32_t h = SeedForage::SearchHash("Ana", 1234.5, i);
			++meadow[SeedForage::Roll(rules, "Meadow", h)];
			++nowhere[SeedForage::Roll(rules, "Nowhere", h)];
			Check(SeedForage::Roll(rules, "Meadow", h) == SeedForage::Roll(rules, "Meadow", SeedForage::SearchHash("Ana", 1234.5, i)), "the same search finds the same");
		}
		const auto& table = rules.Biomes.at("Meadow");
		for (const auto& [seed, n] : meadow) Check(seed.empty() || table.count(seed), "a meadow gives only its table's seeds (" + seed + ")");
		for (const auto& [seed, n] : nowhere) Check(seed.empty() || rules.Biomes.at("default").count(seed), "an unnamed biome gives the default table's seeds (" + seed + ")");
		const int cereal = meadow["grain_seed"] + meadow["barley_seed"];
		std::printf("forage, 4000 searches on a meadow: %d nothing, %d cereal (grain %d, barley %d)\n", meadow[""], cereal, meadow["grain_seed"], meadow["barley_seed"]);
		Check(meadow["grain_seed"] > 0, "a meadow may give cereal seed");
		Check(cereal < 4000 / 5, "cereal seed is rare (under one search in five)");
		for (const auto& [biome, t] : rules.Biomes)
			for (const auto& [seed, c] : t) Check(shipped.Items.Find(seed) != nullptr, "the forage of " + biome + " names an item: " + seed);
	}

	// ---- 3. the needs of the data are the code's, and every meal still gives the same thirst
	{
		const NeedsConfig data = DefaultNeedsConfig(), code;
		Check(data.HungerSeconds == code.HungerSeconds && data.ThirstSeconds == code.ThirstSeconds && data.RestSeconds == code.RestSeconds, "hunger, thirst and rest empty as before");
		Check(data.SleepGain == code.SleepGain && data.WarmGain == code.WarmGain && data.ThirstDamage == code.ThirstDamage && data.ColdDamage == code.ColdDamage
			&& data.HealPerSecond == code.HealPerSecond && data.NightFrom == code.NightFrom && data.NightTo == code.NightTo, "the gains, damages and night as before");
		Check(data.FoodHunger == code.FoodHunger && data.FoodThirst == code.FoodThirst && data.WaterThirst == code.WaterThirst, "a meal and a unit of water give as before");
		Check(data.HungryBelow == 35.0f && data.EatBelow == 60.0f && data.DrinkBelow == 60.0f, "hungry under 35, eating and drinking under 60, as before");
		Check(data.DaySeconds == code.DaySeconds, "the day stays the climate's");
		const SocialRules social = DefaultSocialRules();
		for (const auto& [food, def] : social.Diet.Foods)
			Check(MealLog::Thirst(social.Diet, social.On, data.FoodThirst, food) == static_cast<float>(data.FoodThirst), "a meal of " + food + " gives the needs' foodThirst");
		// a food that says its own thirst gives that one (P-A1), and reads back the same
		SocialRules wet = social;
		wet.Diet.Foods["berry"].Thirst = 12.0f;
		Check(MealLog::Thirst(wet.Diet, true, 6, "berry") == 12.0f && MealLog::Thirst(wet.Diet, false, 6, "berry") == 6.0f, "berries at 12 of thirst (6 with the social life off)");
		NeedsConfig read = code;
		Check(LoadNeedsRules(R"({"tribe": {"needs": {"foodThirst": 9, "eatBelow": 55}}})", read).empty() && read.FoodThirst == 9 && read.EatBelow == 55.0f && read.HungerSeconds == code.HungerSeconds,
			"a needs block changes what it says and nothing else");
		NeedsConfig bad = code;
		Check(!LoadNeedsRules(R"({"tribe": {"needs": {"hungrySeconds": 9}}})", bad).empty() && bad.FoodThirst == code.FoodThirst, "an unknown key of needs is refused");
		Check(!LoadNeedsRules(R"({"tribe": {"needs": {"eatBelow": 20}}})", bad).empty(), "eating below the hungry line is refused");
		FoundingRules f = DefaultFoundingRules(), back;
		Check(LoadFoundingRules(FoundingRulesToJson(f), back).empty() && back == f, "the founding (with its near) reads back the same");
	}

	if (failures) std::fprintf(stderr, "%d check(s) failed\n", failures);
	else std::printf("seed start: all checks passed\n");
	return failures ? 1 : 0;
}
