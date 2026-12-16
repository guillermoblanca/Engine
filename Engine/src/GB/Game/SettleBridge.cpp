#include "GB/Game/SettleBridge.h"
#include "GB/Game/PlanWorld.h"
#include "GB/World/Plan/PlanChunks.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <cstdio>

namespace GB
{
	namespace
	{
		uint64_t SplitMix(uint64_t x)
		{
			x += 0x9E3779B97F4A7C15ull;
			x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
			x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
			return x ^ (x >> 31);
		}

		bool Has(MaterialMask m, WorldMaterial w) { return (m & MaterialBit(w)) != 0; }
	}

	LocalWorldSpec LocalWorldFor(const WorldPlan& plan, const WorldBiomeCatalog& catalog, glm::vec2 site, float size, int tiles)
	{
		LocalWorldSpec s;
		s.Site = site;
		s.Desc.Size = size;
		s.Desc.Tiles = std::clamp(tiles, 1, 4);
		uint32_t ci = 0, cj = 0;
		if (!plan.CellOf(site.x, site.y, ci, cj)) return s;
		s.Desc.Seed = static_cast<uint32_t>(SplitMix((static_cast<uint64_t>(plan.Desc.Seed) << 32) ^ (static_cast<uint64_t>(cj) * plan.N + ci)) & 0x7fffffffu);
		// The plan's cells the map covers (and a margin: what stands just outside is what the clan sees from its edge).
		// The materials are those of the land the village works (the clan's reach, NomadParams::SettledRadius by default, at least the map).
		const float half = 0.5f * s.Desc.Extent() + plan.Desc.Cell;
		const float reach = std::max(half, 3000.0f);
		const int r = std::max(0, static_cast<int>(std::ceil(reach / plan.Desc.Cell)));
		const int N = static_cast<int>(plan.N);
		double fert = 0.0, wood = 0.0;
		int land = 0;
		bool river = false, lake = false;
		const size_t centre = plan.Index(ci, cj);
		for (int dj = -r; dj <= r; ++dj)
			for (int di = -r; di <= r; ++di)
			{
				const int i = static_cast<int>(ci) + di, j = static_cast<int>(cj) + dj;
				if (i < 0 || j < 0 || i >= N || j >= N) continue;
				const float d = std::sqrt(static_cast<float>(di * di + dj * dj)) * plan.Desc.Cell;
				if (d > reach) continue;
				const size_t k = plan.Index(static_cast<uint32_t>(i), static_cast<uint32_t>(j));
				const WorldWater w = static_cast<WorldWater>(plan.Water[k]);
				if (d > half)   // beyond the map: only its materials
				{
					if (!plan.Materials.empty() && w != WorldWater::Ocean && w != WorldWater::Lake) s.Materials |= plan.Materials[k];
					continue;
				}
				river = river || w == WorldWater::River;
				lake = lake || w == WorldWater::Lake;
				s.Coast = s.Coast || w == WorldWater::Ocean;
				if (w == WorldWater::Ocean || w == WorldWater::Lake) continue;
				++land;
				if (!plan.Fertility.empty()) fert += plan.Fertility[k];
				if (!plan.Materials.empty()) s.Materials |= plan.Materials[k];
				wood += plan.Precipitation[k];
			}
		s.Fertility = land ? static_cast<float>(fert / land) : 0.0f;
		s.Temperature = plan.Temperature[centre];
		s.Precipitation = plan.Precipitation[centre];
		const float amplitude = catalog.SeasonAmplitude(s.Temperature);
		s.WinterTemperature = s.Temperature - amplitude;
		s.SummerTemperature = s.Temperature + amplitude;
		const uint8_t b = plan.Biome[centre];
		s.Biome = b < catalog.Biomes.size() ? catalog.Biomes[b].Id : std::string();

		// The type of world the generator knows that comes nearest, and how wooded. The generator has no tundra or savanna of its own yet: a
		// cold or dry open land is a temperate map with little forest (its local look by zone waits for a climate the local map can be given).
		WorldDesc& d = s.Desc;
		d.River = river || plan.FreshWater[centre] < half;
		d.Lake = lake;
		d.Type = WorldType::Temperate;
		float forest = 0.55f;
		if (s.Biome == "desert") { d.Type = WorldType::Desert; d.River = false; d.Lake = false; forest = 0.0f; }
		else if (s.Biome == "alpine" || s.Biome == "glacier") { d.Type = WorldType::Alpine; forest = 0.25f; }
		else if (s.Biome == "mangrove" || (s.Coast && plan.Coast[centre] < half * 0.5f)) { d.Type = WorldType::Island; forest = 0.45f; }
		else if (s.Biome == "taiga") forest = 0.75f;
		else if (s.Biome == "temperate_forest" || s.Biome == "tropical_forest") forest = 0.65f;
		else if (s.Biome == "wetland") forest = 0.4f;
		else if (s.Biome == "savanna") forest = 0.18f;
		else if (s.Biome == "steppe") forest = 0.12f;
		else if (s.Biome == "tundra") forest = 0.05f;
		// Drier than the biome's usual takes from the forest; wetter adds (a little).
		forest *= std::clamp(0.6f + static_cast<float>(land ? wood / land : 0.0) / 2000.0f, 0.5f, 1.2f);
		d.ForestAmount = std::clamp(forest, 0.0f, 0.9f);
		return s;
	}

	void UsePlanGround(LocalWorldSpec& s, const WorldPlan& plan, const WorldBiomeCatalog& catalog, const PlanVillageGround* village)
	{
		WorldDesc& d = s.Desc;
		const int tiles = std::clamp(d.Tiles, 1, 4);
		const uint32_t samples = (std::max(d.Resolution, 2u) - 1u) * static_cast<uint32_t>(tiles) + 1u;
		auto ground = std::make_shared<PlanLocalGround>(BuildPlanLocalGround(plan, catalog, s.Site, d.Extent(), samples));
		if (village) ApplyVillageGround(*ground, *village);   // (its clearing counts as open land: fewer trees)
		// a continent: the zones of the plan's biomes choose the trees, rocks, grass and air (the generator's tuned looks of each zone)
		// (a desert too: the desert world's own look is its graph's ergs and canyon country, not this ground; the continent's desert zone is)
		d.Type = WorldType::Continent;
		if (ground->Desert) d.ForestAmount = 0.0f;
		// as many trees as the map's woods hold (the default budget is a 360 m map's scattered woods): a taiga gets thousands, a savanna few
		const float area = (d.Extent() / 360.0f) * (d.Extent() / 360.0f);
		// (scattered trees on the open land, a third of a generated map's, and the woods' own)
		d.TreeBudget = static_cast<int>(static_cast<float>(d.TreeBudget) * area * 0.35f + 6000.0f * area * ground->ForestShare);
		d.RockBudget = std::max(8, static_cast<int>(static_cast<float>(d.RockBudget) * area * 0.6f));
		d.River = ground->Rivers > 0;
		d.Lake = ground->Lakes > 0;
		d.Ground = std::move(ground);
		// the ground's look continues from map to map of the plan (its chunks, the map played among them)
		d.NoiseOrigin = s.Site;
		d.NoiseSeed = plan.Desc.Seed * 2654435761u + 1u;
		d.PlanSeed = plan.Desc.Seed;   // (a saved game makes the ground again from these: RestorePlanGround)
		d.PlanKm = plan.Desc.Size / 1000.0f;
	}

	std::string RestorePlanGround(WorldDesc& d, const WorldBiomeCatalog& catalog)
	{
		if (d.PlanKm <= 0.0f) return "the world is not a map of a plan";
		WorldPlanDesc pd;
		pd.Seed = d.PlanSeed;
		pd.Size = d.PlanKm * 1000.0f;
		ScalePlanShapes(pd);
		const WorldPlan plan = BuildWorldPlan(pd, catalog);
		const int tiles = std::clamp(d.Tiles, 1, 4);
		const uint32_t samples = (std::max(d.Resolution, 2u) - 1u) * static_cast<uint32_t>(tiles) + 1u;
		d.Ground = std::make_shared<PlanLocalGround>(BuildPlanLocalGround(plan, catalog, d.NoiseOrigin, d.Extent(), samples));
		return {};
	}

	std::map<std::string, ResourceNodeDef> NodesForGround(const std::map<std::string, ResourceNodeDef>& nodes, MaterialMask present)
	{
		std::map<std::string, ResourceNodeDef> out = nodes;
		for (int m = 0; m < kWorldMaterialCount; ++m)
		{
			const WorldMaterial w = static_cast<WorldMaterial>(m);
			if (w == WorldMaterial::Stone) continue;   // stones lie everywhere: the rocks stay as the content has them
			auto it = out.find(WorldMaterialNode(w));
			if (it == out.end()) continue;
			ResourceSpawnDef& sp = it->second.Spawn;
			const bool ore = w == WorldMaterial::Copper || w == WorldMaterial::Tin || w == WorldMaterial::Iron || w == WorldMaterial::Coal || w == WorldMaterial::Salt;
			if (Has(present, w))
			{
				sp.PerHectare *= 1.5f;
				if (sp.Max > 0) sp.Max = static_cast<int>(std::lround(static_cast<float>(sp.Max) * 1.5f));
				if (sp.Zones.PerKm2 > 0.0f)
				{
					sp.Zones.PerKm2 *= 1.5f;
					sp.Zones.Min = std::max(sp.Zones.Min, 2);
					if (sp.Zones.Max > 0) sp.Zones.Max = std::max(sp.Zones.Max, sp.Zones.Min);
				}
			}
			else if (ore)
				sp.PerHectare = 0.0f;   // not placed at all (Placed() is false)
			else
			{
				sp.PerHectare *= 0.5f;
				if (sp.Max > 0) sp.Max = std::max(1, sp.Max / 4);
				if (sp.Zones.PerKm2 > 0.0f)
				{
					sp.Zones.PerKm2 *= 0.3f;
					sp.Zones.Min = std::min(sp.Zones.Min, 1);
					sp.Zones.Max = 1;
				}
			}
		}
		return out;
	}

	SettlerSeed SettlersOf(const Band& band, int maxMembers)
	{
		SettlerSeed s;
		s.Name = band.Name;
		s.People = band.Population;
		s.Members = std::clamp(static_cast<int>(std::lround(band.Population)), 1, std::max(1, maxMembers));
		s.FoodDays = band.Population > 0.0f ? band.Stores / band.Population : 0.0f;
		for (int k = 0; k < kBandSkillCount; ++k)
			if (band.Knows(static_cast<BandSkill>(k))) s.Know.push_back(BandSkillTech(static_cast<BandSkill>(k)));
		return s;
	}

	SettlerSeed SettlersOf(const NomadWorld& world, const Band& band, int maxMembers)
	{
		SettlerSeed s = SettlersOf(band, maxMembers);
		const std::vector<NomadAge>& ages = world.Params().Ages;
		for (size_t i = 0; i < ages.size(); ++i)
			if (band.KnowsAge(static_cast<int>(i)) && std::find(s.Know.begin(), s.Know.end(), ages[i].Tech) == s.Know.end()) s.Know.push_back(ages[i].Tech);
		return s;
	}

	std::string HandoffArgs(const WorldPlanDesc& plan, const Band& band, const SettlerSeed& seed, int days)
	{
		char head[256];
		std::snprintf(head, sizeof head, "--from-plan=%.0f,%.0f --plan-seed=%u --plan-km=%.0f --members=%d --days=%d", static_cast<double>(band.Position.x),
			static_cast<double>(band.Position.y), plan.Seed, static_cast<double>(plan.Size * 0.001f), seed.Members, days);
		std::string s = head;
		if (!seed.Know.empty())
		{
			s += " --know=";
			for (size_t k = 0; k < seed.Know.size(); ++k) s += (k ? "," : "") + seed.Know[k];
		}
		return s;
	}
}
