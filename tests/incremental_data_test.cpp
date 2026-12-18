// La isla que se hace sola (branch `incremental`): the content of assets/data/incremental loads and keeps its rules (GDD sections 4-6 and 11),
// the economy formulas give the GDD's numbers, the island template raises the rings it should, and the placeholder visuals stay inside the
// budgets of diseno-elementos.md 1 (at most 24 primitives a element, 40 for a big machine, 6 materials, only the palette's inc_ materials).
//     GBRenderTests incremental_data [content dir]
#include "IncrementalData.h"
#include "IslandShape.h"
#include "GB/Visual/VisualDefs.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

namespace
{
	int g_Failures = 0;

	void Expect(bool ok, const std::string& what)
	{
		if (!ok)
		{
			std::printf("FAIL: %s\n", what.c_str());
			++g_Failures;
		}
	}

	int Primitives(const GB::VisualModel& model)
	{
		int n = 0;
		for (const GB::VisualPart& p : model.Parts) n += std::max(p.Count, 1);
		return n;
	}
}

int GBTest_incremental_data(int argc, char** argv)
{
	using namespace GB::Incremental;
	const std::string dir = argc > 1 ? argv[1] : DefaultContentDir();

	Content content;
	const std::string error = content.Load(dir);
	Expect(error.empty(), "content loads: " + error);
	if (!error.empty()) return 1;
	std::printf("content: %zu rings, %zu ages, %zu machines, %zu stations, %zu goals\n", content.Island.Rings.size(), content.Ages.size(),
		content.Machines.size(), content.Stations.size(), content.Econ.Goals.size());

	// GDD 3: six rings from 18 m to 90 m
	Expect(content.Island.Rings.size() == 6, "six rings");
	Expect(std::fabs(content.Island.Rings.front().Radius - 18.0f) < 0.01f && std::fabs(content.Island.Rings.back().Radius - 90.0f) < 0.01f, "rings from 18 m to 90 m");

	// GDD 6.1: cost of the n-th repeatable unit and the prestige multiplier
	const Economy& ec = content.Econ;
	Expect(ec.RepeatCost(10, 1) == 10, "first unit costs the base");
	Expect(ec.RepeatCost(100, 2) == 112, "second unit costs base * 1.12");
	Expect(ec.RepeatCost(100, 11) == 311, "eleventh unit costs base * 1.12^10 (311)");
	Expect(std::fabs(ec.PrestigeMultiplier(0.0) - 1.0f) < 1e-5f, "no coins, no prestige bonus");
	Expect(std::fabs(ec.PrestigeMultiplier(64000.0) - 3.0f) < 1e-4f, "64000 coins: 1 + 0.25 * 8 = 3");
	Expect(std::fabs(ec.OfflineMaxHours - 8.0f) < 1e-5f && std::fabs(ec.OfflineRate - 0.6f) < 1e-5f, "offline: 8 h at 60 %");

	// the island template: only the islet stands out of the sea at the start; with every ring up, the coast is at 90 m
	const IslandDesc& is = content.Island;
	const float sea = is.SeaLevel;
	Expect(IslandHeight(is, 1, 0.0f, 0.0f) > sea + 1.0f, "the islet's centre stands over the sea");
	Expect(IslandHeight(is, 1, is.SpawnX, is.SpawnZ) > sea, "the spawn is on dry land");
	for (const NodePlacement& n : is.Nodes)
		Expect(IslandHeight(is, 1, n.X, n.Z) > sea, "node " + n.Model + " stands on dry land");
	int wetAt25 = 0, dryAt60 = 0;
	for (int k = 0; k < 36; ++k)
	{
		const float a = 6.2831853f * static_cast<float>(k) / 36.0f;
		if (IslandHeight(is, 1, 25.0f * std::cos(a), 25.0f * std::sin(a)) < sea) ++wetAt25;
		if (IslandHeight(is, 6, 60.0f * std::cos(a), 60.0f * std::sin(a)) > sea) ++dryAt60;
	}
	Expect(wetAt25 == 36, "with only the islet, 25 m out is sea everywhere (" + std::to_string(wetAt25) + "/36)");
	Expect(dryAt60 == 36, "with six rings, 60 m out is land everywhere (" + std::to_string(dryAt60) + "/36)");
	Expect(IslandHeight(is, 1, 120.0f, 0.0f) < sea - 3.0f, "past the last ring the sea is deep");

	const GB::Heightmap ground = BuildIslandHeightmap(is, 1);
	const GB::LakeBody body = BuildSea(is, ground);
	Expect(body.Present && body.Sea, "the sea is a sea body");
	Expect(!body.Covers({ 0.0f, 0.0f }), "the sea does not cover the islet");
	Expect(body.Covers({ 100.0f, 0.0f }), "the sea covers the water 100 m out");

	// visuals: budgets and palette (diseno-elementos.md 1 and 2)
	GB::VisualLibrary lib;
	const std::string verr = GB::LoadVisualsFile(dir + "/visuals_incremental.json", lib);
	Expect(verr.empty(), "visuals_incremental.json loads: " + verr);
	for (const auto& [id, model] : lib.Models)
	{
		if (id.rfind("inc_", 0) != 0) continue;
		std::set<std::string> materials;
		for (const GB::VisualPart& p : model.Parts)
		{
			materials.insert(p.Material);
			Expect(p.Material.rfind("inc_", 0) == 0, id + ": part " + p.Name + " uses " + p.Material + ", not a palette material (inc_)");
			Expect(lib.Materials.count(p.Material) == 1, id + ": unknown material " + p.Material);
			Expect(p.Shape != "model", id + ": only primitives in phases 1-2 (part " + p.Name + ")");
		}
		const int prims = Primitives(model);
		Expect(prims <= 40, id + ": " + std::to_string(prims) + " primitives (at most 24, 40 for a big machine)");
		Expect(materials.size() <= 6, id + ": " + std::to_string(materials.size()) + " materials (at most 6)");
		std::printf("visual %s: %d primitives, %zu materials\n", id.c_str(), prims, materials.size());
	}
	for (const NodePlacement& n : is.Nodes)
		Expect(lib.Models.count(n.Model) == 1, "node model " + n.Model + " is in visuals_incremental.json");

	std::printf("%s (%d failures)\n", g_Failures == 0 ? "OK" : "FAILED", g_Failures);
	return g_Failures == 0 ? 0 : 1;
}
