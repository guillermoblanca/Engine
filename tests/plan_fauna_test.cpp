// The herds of the plan's chunks outside the map played (GB/Game/PlanFauna.h): each chunk on land has grazing herds of the ecology's species
// where their habitat is, the same every time it is built; an animal's place is a pure function of the time, stays near its herd and moves.
#include "GB/Game/PlanFauna.h"
#include "GB/Game/PlanWorld.h"
#include <cmath>
#include <cstdio>
#include <string>

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
	}
}

int GBTest_plan_fauna(int, char**)
{
	using namespace GB;
	WorldBiomeCatalog catalog;
	Check(LoadWorldBiomesFile(std::string(GB_ASSETS_DIR) + "/data/world/biomes.json", catalog).empty(), "the biome catalogue loads");
	std::map<std::string, SpeciesDef> species = DefaultSpecies();
	Check(LoadSpeciesFile(std::string(GB_ASSETS_DIR) + "/data/fauna.json", species).empty(), "the fauna loads");
	WorldPlanDesc pd;
	pd.Seed = 7;
	pd.Size = 64000.0f;
	ScalePlanShapes(pd);
	const WorldPlan plan = BuildWorldPlan(pd, catalog);
	const ChunkDesc chunks;

	int herds = 0, chunksWith = 0;
	std::map<std::string, int> kinds;
	// the bench's sites: temperate, taiga, steppe, tundra
	for (const glm::vec2 site : { glm::vec2(-20608.0f, 9344.0f), glm::vec2(-7552.0f, -21888.0f), glm::vec2(11136.0f, -896.0f), glm::vec2(24448.0f, -20352.0f) })
	{
		const ChunkKey key = ChunkKeyAt(plan, chunks, site);
		const GeneratedWorld w = BuildPlanChunkWorld(plan, catalog, chunks, key);
		const std::vector<PlanHerd> a = PlanHerdsFor(w, species, key.Packed());
		const std::vector<PlanHerd> b = PlanHerdsFor(w, species, key.Packed());
		Check(a.size() == b.size(), "a chunk's herds are the same every time");
		for (size_t i = 0; i < a.size() && i < b.size(); ++i) Check(a[i].Species == b[i].Species && a[i].Home == b[i].Home && a[i].Count == b[i].Count, "herd by herd");
		chunksWith += a.empty() ? 0 : 1;
		for (const PlanHerd& h : a)
		{
			++herds;
			++kinds[h.Species];
			const SpeciesDef& s = species.at(h.Species);
			Check(!s.Hunts(), "a herd is of a grazing species (" + h.Species + ")");
			HabitatSample at;
			w.Probe()(h.Home.x, h.Home.y, at);
			const glm::vec3 n = w.TerrainRef->GetHeightmap().GetNormal(h.Home.x, h.Home.y);
			at.Slope = glm::degrees(std::acos(n.y));
			Check(HabitatAccepts(s.Habitat, at), "in its habitat (" + h.Species + ")");
			Check(h.Count >= 1 && h.Count <= std::max(1, s.Life.MaxAnimals), "of a size its species allows");
			const PlanAnimal p0 = PlanHerdAnimal(h, 0, 1000.0), p0b = PlanHerdAnimal(h, 0, 1000.0), p1 = PlanHerdAnimal(h, 0, 1400.0);
			Check(p0.Position == p0b.Position && p0.Yaw == p0b.Yaw, "an animal's place is a function of the time");
			Check(glm::length(p1.Position - p0.Position) > 0.01f, "and it moves");
			Check(glm::length(p0.Position - h.Home) < 2.0f * h.Roam + 30.0f, "near its herd's home");
		}
	}
	std::string list;
	for (const auto& [id, n] : kinds) list += " " + id + " " + std::to_string(n);
	std::fprintf(stderr, "  %d herds in %d of 4 chunks:%s\n", herds, chunksWith, list.c_str());
	Check(chunksWith >= 2, "most chunks on land have herds");
	Check(kinds.size() >= 2, "of more than one species across the climates");
	if (failures == 0) std::printf("plan fauna: ok\n");
	return failures == 0 ? 0 : 1;
}
