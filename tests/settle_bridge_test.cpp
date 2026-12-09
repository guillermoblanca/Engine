// The bridge between the two levels of detail (GB/Game/SettleBridge.h): a site of a large world's plan becomes a local map the existing
// generator makes (its type, seed, water and woods from the plan), the content's nodes follow the plan's ground, a band becomes the seed of a
// clan, and the nomad world keeps a detailed band's numbers without simulating it. CPU only.
#include "GB/Game/SettleBridge.h"
#include <cstdio>
#include <string>

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
	}

	GB::ResourceNodeDef Node(const char* id, float perKm2)
	{
		GB::ResourceNodeDef d;
		d.Id = id;
		d.Spawn.Biomes = { "Meadow" };
		d.Spawn.PerHectare = 10.0f;
		d.Spawn.Max = 20;
		d.Spawn.Zones.PerKm2 = perKm2;
		d.Spawn.Zones.Min = 1;
		d.Spawn.Zones.Max = 4;
		return d;
	}
}

int GBTest_settle_bridge(int, char**)
{
	GB::WorldBiomeCatalog catalog;
	const std::string error = GB::LoadWorldBiomesFile(std::string(GB_ASSETS_DIR) + "/data/world/biomes.json", catalog);
	Check(error.empty(), "the biome catalogue loads");
	if (!error.empty()) return 1;

	GB::WorldPlanDesc desc;
	desc.Seed = 3;
	desc.Size = 40000.0f;
	GB::ScalePlanShapes(desc);
	const GB::WorldPlan plan = GB::BuildWorldPlan(desc, catalog);

	// A site on land: the map's type follows the biome, the seed the place; a river cell gives a river.
	int checked = 0, rivers = 0;
	bool typesOk = true, seedsDiffer = false;
	uint32_t lastSeed = 0;
	for (uint32_t j = 4; j < plan.N; j += 11)
		for (uint32_t i = 4; i < plan.N; i += 11)
		{
			const size_t k = plan.Index(i, j);
			const auto w = static_cast<GB::WorldWater>(plan.Water[k]);
			if (w == GB::WorldWater::Ocean || w == GB::WorldWater::Lake) continue;
			const GB::LocalWorldSpec s = GB::LocalWorldFor(plan, catalog, plan.CellCentre(i, j));
			++checked;
			if (s.Biome == "desert") typesOk = typesOk && s.Desc.Type == GB::WorldType::Desert && !s.Desc.River;
			if (s.Biome == "alpine" || s.Biome == "glacier") typesOk = typesOk && s.Desc.Type == GB::WorldType::Alpine;
			if (w == GB::WorldWater::River) { ++rivers; typesOk = typesOk && (s.Desc.River || s.Desc.Type == GB::WorldType::Desert); }
			typesOk = typesOk && s.Desc.ForestAmount >= 0.0f && s.Desc.ForestAmount <= 0.9f && !s.Biome.empty();
			seedsDiffer = seedsDiffer || (lastSeed != 0 && s.Desc.Seed != lastSeed);
			lastSeed = s.Desc.Seed;
		}
	Check(checked > 5, "sites on land");
	Check(typesOk, "the local map's type, river and woods follow the plan");
	Check(seedsDiffer, "each place has its own seed");
	{
		const glm::vec2 p = plan.CellCentre(plan.N / 2, plan.N / 2);
		Check(GB::LocalWorldFor(plan, catalog, p).Desc.Seed == GB::LocalWorldFor(plan, catalog, p).Desc.Seed, "the same place, the same map");
	}

	// The nodes follow the ground.
	{
		std::map<std::string, GB::ResourceNodeDef> nodes;
		for (const char* id : { "clay_bank", "copper_vein", "flint_outcrop", "berry_bush" }) nodes[id] = Node(id, 0.5f);
		const GB::MaterialMask clayOnly = GB::MaterialBit(GB::WorldMaterial::Clay);
		const auto out = GB::NodesForGround(nodes, clayOnly);
		Check(out.at("clay_bank").Spawn.Zones.Min >= 2 && out.at("clay_bank").Spawn.PerHectare > 10.0f, "a material the ground holds grows richer");
		Check(!out.at("copper_vein").Spawn.Placed(), "an ore the ground lacks is not placed");
		Check(out.at("flint_outcrop").Spawn.Placed() && out.at("flint_outcrop").Spawn.Zones.Max == 1, "a common material the ground lacks is a trace");
		Check(out.at("berry_bush").Spawn.PerHectare == 10.0f && out.at("berry_bush").Spawn.Zones.Max == 4, "a node of no material is kept");
	}

	// A band becomes a clan's seed, and the nomad world keeps its numbers while it is detailed.
	{
		const GB::WorldSummary summary = GB::WorldSummary::Build(plan, catalog);
		GB::NomadParams params;
		params.Seed = 3;
		params.Bands = 4;
		params.StartSpacing = 6000.0f;
		GB::NomadWorld world(summary, params);
		world.RunDays(200);
		GB::BandOrder settle;
		GB::ParseBandOrder("settle", settle);
		Check(world.Order(0, settle), "the player's band settles");
		const GB::Band& b = world.Bands()[0];
		const GB::SettlerSeed seed = GB::SettlersOf(b, 12);
		Check(seed.Members >= 1 && seed.Members <= 12 && seed.Name == b.Name, "the clan's members, capped");
		size_t skills = 0;
		for (int k = 0; k < GB::kBandSkillCount; ++k) skills += b.Knows(static_cast<GB::BandSkill>(k)) ? 1 : 0;
		Check(seed.Know.size() == skills, "the clan knows what the band learned");
		const std::string args = GB::HandoffArgs(desc, b, seed, 30);
		Check(args.find("--from-plan=") == 0 && args.find("--plan-seed=3") != std::string::npos && args.find("--members=") != std::string::npos, "the handoff line");

		Check(world.SetDetailed(0, true), "the band goes to the full simulation");
		const glm::vec2 at = world.Bands()[0].Position;
		world.RunDays(30);
		Check(world.Bands()[0].Position == at, "a detailed band is not moved by the abstract world");
		Check(world.SyncDetailed(0, 31.0f, 20.0f, 3.5f) && world.Bands()[0].Population == 31.0f && world.Bands()[0].Fields == 3.5f, "its numbers come back");
		Check(!world.SyncDetailed(1, 10.0f, 1.0f, 0.0f), "an abstract band takes no numbers");
		const float before = world.Bands()[0].Population;
		world.RunDays(30);
		Check(world.Bands()[0].Population == before, "the abstract world does not live it twice");
	}

	// The local map is made by the existing generator, headless.
	{
		const glm::vec2 p = plan.CellCentre(plan.N / 2, plan.N / 2);
		GB::LocalWorldSpec s = GB::LocalWorldFor(plan, catalog, p, 192.0f);
		s.Desc.Resolution = 129;
		s.Desc.TreeBudget = 60;
		s.Desc.RockBudget = 20;
		const GB::GeneratedWorld w = GB::WorldGenerator::GenerateData(s.Desc);
		Check(w.TerrainRef != nullptr && !w.Maps.Empty(), "the local map generates");

		// On the plan's own ground: its heights, as they are, and its water.
		GB::LocalWorldSpec g = GB::LocalWorldFor(plan, catalog, p, 192.0f);
		g.Desc.Resolution = 129;
		g.Desc.TreeBudget = 60;
		g.Desc.RockBudget = 20;
		GB::UsePlanGround(g, plan, catalog);
		Check(g.Desc.Ground && g.Desc.Ground->Height.GetResolution() == 129 && g.Desc.Ground->Height.GetSize() == 192.0f, "the plan's ground is cut for the map");
		const GB::GeneratedWorld pw = GB::WorldGenerator::GenerateData(g.Desc);
		Check(pw.TerrainRef != nullptr && !pw.Maps.Empty(), "the local map generates on the plan's ground");
		if (pw.TerrainRef)
		{
			const GB::Heightmap& hm = pw.TerrainRef->GetHeightmap();
			Check(hm.At(64, 64) == g.Desc.Ground->Height.At(64, 64) && hm.At(3, 100) == g.Desc.Ground->Height.At(3, 100), "its terrain is the plan's ground");
			Check(pw.TerrainRef->Water().Rivers().size() == static_cast<size_t>(g.Desc.Ground->Rivers), "and its rivers");
		}
	}

	if (failures == 0) std::printf("settle_bridge: ok\n");
	return failures == 0 ? 0 : 1;
}
