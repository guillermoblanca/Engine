// Each node grows in its own climate (ResourceSpawnDef::Climates and WarmthMin..WarmthMax, nodes.json "climates" and "warmth"): on worlds of
// every type, no node the data spreads stands outside its climate (no coconut palm, coral or wild tomato in the taiga, no oak acorns in the
// desert), and the tropical ones still grow where it is hot. It also prints the warmth of each climate zone of each world (what the data's
// thresholds are measured against). CPU only (WorldGenerator::GenerateData).
#include "GB/Gameplay/Items.h"
#include "GB/Gameplay/WorldResources.h"
#include "GB/World/TreeLibrary.h"
#include "GB/World/WorldGen.h"
#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
	}
}

int GBTest_node_climate(int, char**)
{
	using namespace GB;
	ItemLibrary items;
	RecipeBook recipes;
	std::map<std::string, ResourceNodeDef> defs;
	RegisterEraOneItems(items, recipes, defs);
	Check(!defs.empty(), "the shipped nodes load");

	// the data: the tropical ones keep to the heat, the temperate ones out of the desert
	Check(defs.count("coconut_palm") && defs.at("coconut_palm").Spawn.WarmthMin >= 0.6f, "a coconut palm needs a hot coast");
	Check(defs.count("coral_head") && defs.at("coral_head").Spawn.WarmthMin >= 0.6f, "a reef needs warm sea");
	Check(defs.count("oak_acorns") && !defs.at("oak_acorns").Spawn.Climates.empty()
		&& std::find(defs.at("oak_acorns").Spawn.Climates.begin(), defs.at("oak_acorns").Spawn.Climates.end(), "desert") == defs.at("oak_acorns").Spawn.Climates.end(),
		"an oak's acorns never grow in the desert");

	// the loader refuses a climate it does not know and a warmth out of order
	{
		ItemLibrary i2 = items;
		RecipeBook r2 = recipes;
		std::map<std::string, ResourceNodeDef> n2 = defs;
		Check(!LoadContent(R"({ "nodes": [ { "id": "x", "item": "wood", "spawn": { "climates": [ "tropical" ] } } ] })", i2, r2, n2).empty(), "an unknown climate is refused");
		Check(!LoadContent(R"({ "nodes": [ { "id": "x", "item": "wood", "spawn": { "warmth": [ 0.8, 0.2 ] } } ] })", i2, r2, n2).empty(), "a warmth whose min is above its max is refused");
		Check(LoadContent(R"({ "nodes": [ { "id": "x", "item": "wood", "spawn": { "biomes": [ "Forest" ], "perHectare": 1, "climates": [ "taiga" ], "warmth": [ 0.1, 0.4 ] } } ] })", i2, r2, n2).empty()
			&& n2["x"].Spawn.Climates == std::vector<std::string>{ "taiga" } && n2["x"].Spawn.WarmthMax == 0.4f, "and reads a good one");
		const std::string json = ContentToJson(i2, r2, n2);
		std::map<std::string, ResourceNodeDef> n3;
		ItemLibrary i3;
		RecipeBook r3;
		Check(LoadContent(json, i3, r3, n3).empty() && n3["x"].Spawn.Climates == n2["x"].Spawn.Climates && n3["x"].Spawn.WarmthMin == n2["x"].Spawn.WarmthMin, "and writes it back");
	}

	struct World { WorldType Type; uint32_t Seed; const char* Label; };
	const World worlds[] = { { WorldType::Temperate, 5, "temperate 5" }, { WorldType::Desert, 5, "desert 5" }, { WorldType::Island, 6, "island 6" },
		{ WorldType::Archipelago, 4, "archipelago 4" }, { WorldType::Alpine, 3, "alpine 3" }, { WorldType::Continent, 7, "continent 7" }, { WorldType::Continent, 5, "continent 5" } };
	std::map<std::string, int> tropical;   // where the tropical nodes grew (world -> count)
	for (const World& wd : worlds)
	{
		WorldDesc desc;
		desc.Type = wd.Type;
		desc.Seed = wd.Seed;
		const GeneratedWorld w = WorldGenerator::GenerateData(desc);
		const ResourceGround ground = ResourceGroundOf(w);
		// the warmth of each zone of the world (on a grid of 16 m)
		struct Range { float Min = 1.0f, Max = 0.0f, Sum = 0.0f; int N = 0; };
		std::map<std::string, Range> zones;
		for (float z = ground.Min.y + 8.0f; z < ground.Max.y; z += 16.0f)
			for (float x = ground.Min.x + 8.0f; x < ground.Max.x; x += 16.0f)
			{
				if (ground.Biome(x, z) == "Water") continue;
				Range& r = zones[ground.Climate(x, z)];
				const float t = ground.Warmth(x, z);
				r.Min = std::min(r.Min, t); r.Max = std::max(r.Max, t); r.Sum += t; ++r.N;
			}
		std::string line;
		for (const auto& [zone, r] : zones)
		{
			char b[96];
			std::snprintf(b, sizeof b, " %s %.2f..%.2f (mean %.2f, %d)", zone.c_str(), static_cast<double>(r.Min), static_cast<double>(r.Max), static_cast<double>(r.Sum / static_cast<float>(r.N)), r.N);
			line += b;
		}
		std::fprintf(stderr, "  %s:%s\n", wd.Label, line.c_str());

		// the world's own trees too: on a world of zones each species stands in one of its zones (trees.json "zones"; in an ecotone, any zone
		// with a fair share of the spot)
		if (w.HasClimate())
		{
			const std::shared_ptr<const TreeLibrary> lib = ShippedTreeLibrary();
			std::map<std::string, int> out;
			int checked = 0;
			for (const TreePlacement& t : w.Trees)
			{
				if (t.Variant < 0 || static_cast<size_t>(t.Variant) >= w.TreeSpeciesIds.size()) continue;
				const auto sp = lib->Species.find(w.TreeSpeciesIds[static_cast<size_t>(t.Variant)]);
				if (sp == lib->Species.end() || sp->second.Zones.empty()) continue;
				const ClimateSample c = w.ClimateAt(t.Position.x, t.Position.z);
				bool fits = false;
				for (const std::string& z : sp->second.Zones)
					for (int k = 0; k < kClimateZoneCount; ++k)
						fits = fits || (z == ClimateZoneName(static_cast<ClimateZone>(k)) && c.Weights[static_cast<size_t>(k)] >= 0.2f);
				++checked;
				if (!fits) ++out[sp->first + " in " + ClimateZoneName(c.Dominant())];
			}
			std::string bad;
			for (const auto& [what, n] : out) bad += " " + what + " x" + std::to_string(n);
			std::fprintf(stderr, "  %s: %d trees of the world checked against their species' zones%s\n", wd.Label, checked, bad.c_str());
			Check(out.empty(), std::string(wd.Label) + ": every tree of the world in a zone of its species;" + bad);
		}

		// every node spread over it stands in its own climate
		const std::vector<ResourceSpot> spots = PlanWorldResources(ground, defs, w.Desc.Seed);
		std::map<std::string, int> wrong;
		for (const ResourceSpot& s : spots)
		{
			const auto def = defs.find(s.Node);
			if (def == defs.end()) continue;
			const glm::vec2 p(s.Position.x, s.Position.z);
			if (!ClimateFits(def->second.Spawn, ground, p)) ++wrong[s.Node + " in " + ground.Climate(p.x, p.y)];
			if (s.Node == "coconut_palm" || s.Node == "coral_head") ++tropical[wd.Label];
			if ((s.Node == "coconut_palm" || s.Node == "coral_head" || s.Node == "wild_tomato" || s.Node == "wild_pepper") && (ground.Climate(p.x, p.y) == "taiga" || ground.Climate(p.x, p.y) == "tundra"))
				++wrong[s.Node + " in the cold"];
		}
		std::string bad;
		for (const auto& [what, n] : wrong) bad += " " + what + " x" + std::to_string(n);
		Check(wrong.empty(), std::string(wd.Label) + ": every node in its climate;" + bad);
	}
	Check(tropical["island 6"] > 0 && tropical["archipelago 4"] > 0, "the islands still have their palms and reefs");

	if (failures) std::fprintf(stderr, "%d check(s) failed\n", failures);
	else std::printf("node climate: ok\n");
	return failures ? 1 : 0;
}
