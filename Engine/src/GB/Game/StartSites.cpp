#include "GB/Game/StartSites.h"
#include "GB/Game/CharacterController.h"
#include "GB/Gameplay/WorldResources.h"
#include "GB/World/WorldGen.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <nlohmann/json.hpp>
#include <set>
#include <tuple>

namespace GB
{
	std::vector<CampSite> GraphCampSites(const GeneratedWorld& world)
	{
		std::vector<const SettlementSite*> order;
		for (const SettlementSite& s : world.Settlements) order.push_back(&s);
		std::stable_sort(order.begin(), order.end(), [](const SettlementSite* a, const SettlementSite* b) { return a->Rank < b->Rank; });   // (published best first already)
		std::vector<CampSite> out;
		for (const SettlementSite* s : order)
		{
			CampSite c;
			c.At = s->Position;
			c.Score = s->Score;
			char why[160];
			std::snprintf(why, sizeof why, "site %d of the terrain graph (water %.0f m, a levelled platform of %.0f m at %.1f m)", s->Rank, static_cast<double>(s->WaterDistance),
				static_cast<double>(s->Radius), static_cast<double>(s->PlatformLevel));
			c.Why = why;
			out.push_back(std::move(c));
		}
		return out;
	}

	std::vector<glm::vec2> GraphStartCamps(const std::vector<SettlementSite>& sites, int count, const std::vector<glm::vec2>& taken, float minApart)
	{
		std::vector<const SettlementSite*> order;
		for (const SettlementSite& s : sites) order.push_back(&s);
		std::stable_sort(order.begin(), order.end(), [](const SettlementSite* a, const SettlementSite* b) { return a->Rank < b->Rank; });
		std::vector<glm::vec2> out;
		for (const SettlementSite* s : order)
		{
			if (static_cast<int>(out.size()) >= count) break;
			bool free = true;
			for (const glm::vec2& t : taken) free = free && glm::distance(t, s->Position) >= minApart;
			if (free) out.push_back(s->Position);
		}
		return out;
	}

	const SettlementSite* GraphSiteAt(const std::vector<SettlementSite>& sites, const glm::vec2& at)
	{
		const SettlementSite* best = nullptr;
		float nearest = 1e30f;
		for (const SettlementSite& s : sites)
		{
			const float d = glm::distance(s.Position, at);
			if (d <= s.Radius && d < nearest) { nearest = d; best = &s; }
		}
		return best;
	}

	float CampGround(const GeneratedWorld& world, const glm::vec2& at)
	{
		if (const SettlementSite* s = GraphSiteAt(world.Settlements, at)) return s->PlatformLevel;
		return world.TerrainRef ? world.TerrainRef->GetHeight(at.x, at.y) : 0.0f;
	}

	float TrailUndergrowth(const GeneratedWorld& world, float x, float z, float undergrowth)
	{
		if (world.PathField.N > 1 && world.PathField.Sample(x, z) > 0.5f) return 0.0f;
		return undergrowth;
	}

	// (GB.exe's `tribe build`, `clan new` and splits, and GBSim's SimRun, call these: one rule for both, so a run is the game's)
	glm::vec2 StartWellSpot(const CharacterWorld& ground, const glm::vec2& camp) { return FindFreeSpot(ground, camp + glm::vec2(4.0f, -6.0f), 1.5f); }
	glm::vec2 ClanHomeSpot(const CharacterWorld& ground, const glm::vec2& site) { return FindFreeSpot(ground, site, 2.0f); }

	// ---- D55: the viability of a start
	namespace
	{
		using Json = nlohmann::json;

		bool ReadList(const Json& j, const char* key, std::vector<std::string>& out, std::string& error)
		{
			const auto it = j.find(key);
			if (it == j.end()) return true;
			if (!it->is_array()) { error = std::string("viability: ") + key + " must be a list of node ids"; return false; }
			std::vector<std::string> read;
			for (const Json& v : *it)
			{
				if (!v.is_string() || v.get<std::string>().empty()) { error = std::string("viability: ") + key + " must be a list of node ids"; return false; }
				read.push_back(v.get<std::string>());
			}
			out = std::move(read);
			return true;
		}

		bool ReadFloat(const Json& j, const char* key, float& out, float lo, float hi, std::string& error)
		{
			const auto it = j.find(key);
			if (it == j.end()) return true;
			if (!it->is_number() || it->get<double>() < lo || it->get<double>() > hi)
			{
				char b[128];
				std::snprintf(b, sizeof b, "viability: %s must be a number from %g to %g", key, static_cast<double>(lo), static_cast<double>(hi));
				error = b;
				return false;
			}
			out = it->get<float>();
			return true;
		}

		std::string Metres(float d) { return d >= 1e8f ? std::string("none") : std::to_string(static_cast<int>(std::lround(d))) + " m"; }

		// metres from `at` to water deeper than `depth`: 32 rays, a metre at a time (the shore drinking's own test, ShoreWater::Find)
		float DrinkableWater(const ResourceGround& ground, const glm::vec2& at, float depth, float search)
		{
			if (!ground.WaterDepth) return ground.WaterDistance ? ground.WaterDistance(at.x, at.y) : 1e9f;
			float best = 1e9f;
			constexpr int kRays = 32;
			for (int k = 0; k < kRays; ++k)
			{
				const float a = static_cast<float>(k) * 6.2831853f / static_cast<float>(kRays);
				const glm::vec2 dir(std::cos(a), std::sin(a));
				for (float d = 0.0f; d <= search && d < best; d += 1.0f)
				{
					const glm::vec2 p = at + dir * d;
					if (p.x < ground.Min.x || p.y < ground.Min.y || p.x > ground.Max.x || p.y > ground.Max.y) break;
					if (ground.WaterDepth(p.x, p.y) > depth) { best = d; break; }
				}
			}
			return best;
		}
	}

	std::string ParseStartViabilityRules(const std::string& json, StartViabilityRules& out)
	{
		const Json doc = Json::parse(json, nullptr, false);
		if (doc.is_discarded() || !doc.is_object()) return "viability: not a JSON object";
		const Json& j = doc.contains("viability") ? doc["viability"] : doc;
		if (!j.is_object()) return "viability: must be an object";
		StartViabilityRules r = out;
		std::string error;
		if (const auto it = j.find("minSites"); it != j.end())
		{
			if (!it->is_number_integer() || it->get<int>() < 0 || it->get<int>() > 64) return "viability: minSites must be a whole number from 0 to 64";
			r.MinSites = it->get<int>();
		}
		if (const auto it = j.find("foodMin"); it != j.end())
		{
			if (!it->is_number_integer() || it->get<int>() < 0 || it->get<int>() > 1000) return "viability: foodMin must be a whole number from 0 to 1000";
			r.FoodMin = it->get<int>();
		}
		for (const char* key : { "resourcesAllClans", "rocksAreStone" })
			if (const auto it = j.find(key); it != j.end())
			{
				if (!it->is_boolean()) return std::string("viability: ") + key + " must be true or false";
				(std::string(key) == "resourcesAllClans" ? r.ResourcesAllClans : r.RocksAreStone) = it->get<bool>();
			}
		if (!ReadFloat(j, "waterMax", r.WaterMax, 0.0f, 5000.0f, error) || !ReadFloat(j, "othersWaterMax", r.OthersWaterMax, 0.0f, 5000.0f, error) || !ReadFloat(j, "drinkDepth", r.DrinkDepth, 0.0f, 10.0f, error)
			|| !ReadFloat(j, "waterSearch", r.WaterSearch, 1.0f, 5000.0f, error) || !ReadFloat(j, "flintMax", r.FlintMax, 0.0f, 5000.0f, error)
			|| !ReadFloat(j, "stoneMax", r.StoneMax, 0.0f, 5000.0f, error) || !ReadFloat(j, "foodMax", r.FoodMax, 0.0f, 5000.0f, error)
			|| !ReadFloat(j, "foodRadius", r.FoodRadius, 0.0f, 5000.0f, error) || !ReadFloat(j, "woodMax", r.WoodMax, 0.0f, 5000.0f, error)
			|| !ReadList(j, "flint", r.Flint, error) || !ReadList(j, "stone", r.Stone, error) || !ReadList(j, "food", r.Food, error) || !ReadList(j, "wood", r.Wood, error))
			return error;
		for (const auto& [key, v] : j.items())
		{
			static const char* const kKeys[] = { "_doc", "minSites", "waterMax", "othersWaterMax", "drinkDepth", "waterSearch", "flintMax", "stoneMax", "foodMax", "foodRadius", "foodMin", "woodMax",
				"resourcesAllClans", "rocksAreStone", "flint", "stone", "food", "wood" };
			if (std::find_if(std::begin(kKeys), std::end(kKeys), [&](const char* k) { return key == k; }) == std::end(kKeys)) return "viability: unknown key '" + key + "'";
		}
		out = std::move(r);
		return {};
	}

	std::vector<StartReach> MeasureStarts(const std::vector<SettlementSite>& sites, const ResourceGround& ground, const std::vector<glm::vec2>& rocks,
		const std::vector<ResourceSpot>& nodes, int clans, const StartViabilityRules& rules)
	{
		std::vector<StartReach> out;
		const std::set<std::string> flint(rules.Flint.begin(), rules.Flint.end()), stone(rules.Stone.begin(), rules.Stone.end()),
			food(rules.Food.begin(), rules.Food.end()), wood(rules.Wood.begin(), rules.Wood.end());
		for (const glm::vec2& camp : GraphStartCamps(sites, clans))
		{
			StartReach r;
			r.Camp = camp;
			if (const SettlementSite* s = GraphSiteAt(sites, camp)) { r.Site = s->Rank; r.SiteWater = s->WaterDistance; }
			r.Water = DrinkableWater(ground, camp, rules.DrinkDepth, rules.WaterSearch);
			for (const ResourceSpot& n : nodes)
			{
				const float d = glm::distance(camp, glm::vec2(n.Position.x, n.Position.z));
				if (flint.count(n.Node)) r.Flint = std::min(r.Flint, d);
				if (stone.count(n.Node)) r.Stone = std::min(r.Stone, d);
				if (wood.count(n.Node)) r.Wood = std::min(r.Wood, d);
				if (food.count(n.Node))
				{
					r.Food = std::min(r.Food, d);
					if (d <= rules.FoodRadius) ++r.FoodNear;
				}
			}
			if (rules.RocksAreStone)
				for (const glm::vec2& rock : rocks) r.Stone = std::min(r.Stone, glm::distance(camp, rock));
			out.push_back(r);
		}
		return out;
	}

	std::vector<StartReach> MeasureStarts(const GeneratedWorld& world, const std::vector<ResourceSpot>& nodes, int clans, const StartViabilityRules& rules)
	{
		std::vector<glm::vec2> rocks;
		rocks.reserve(world.Rocks.size());
		for (const RockPlacement& r : world.Rocks) rocks.emplace_back(r.Position.x, r.Position.z);
		return MeasureStarts(world.Settlements, ResourceGroundOf(world), rocks, nodes, clans, rules);
	}

	std::string JudgeStarts(const std::vector<StartReach>& starts, int sites, int clans, const StartViabilityRules& rules)
	{
		const int need = rules.MinSites > 0 ? rules.MinSites : std::max(1, clans);
		if (sites < need) return "only " + std::to_string(sites) + " graph sites for " + std::to_string(need) + (rules.MinSites > 0 ? " wanted" : clans == 1 ? " clan" : " clans");
		if (static_cast<int>(starts.size()) < std::max(1, clans)) return "only " + std::to_string(starts.size()) + " camps on the graph's sites for " + std::to_string(clans) + " clans";
		for (size_t i = 0; i < starts.size(); ++i)
		{
			const StartReach& s = starts[i];
			const std::string who = "camp " + std::to_string(i + 1) + " (site " + std::to_string(s.Site) + ")";
			auto over = [&](float d, float most, const char* what) -> std::string
			{
				if (d <= most) return {};
				return who + ": no " + what + " within " + std::to_string(static_cast<int>(most)) + " m (" + Metres(d) + ")";
			};
			if (std::string why = over(s.Water, i == 0 ? rules.WaterMax : rules.OthersWaterMax, "drinkable water"); !why.empty()) return why;
			if (i > 0 && !rules.ResourcesAllClans) continue;
			for (const auto& [d, most, what] : { std::tuple{ s.Flint, rules.FlintMax, "flint" }, std::tuple{ s.Stone, rules.StoneMax, "stone" },
				std::tuple{ s.Food, rules.FoodMax, "wild food" }, std::tuple{ s.Wood, rules.WoodMax, "branches" } })
				if (std::string why = over(d, most, what); !why.empty()) return why;
			if (s.FoodNear < rules.FoodMin)
				return who + ": " + std::to_string(s.FoodNear) + " wild food nodes within " + std::to_string(static_cast<int>(rules.FoodRadius)) + " m, " + std::to_string(rules.FoodMin) + " wanted";
		}
		return {};
	}

	std::string StartViability(const GeneratedWorld& world, const std::vector<ResourceSpot>& nodes, int clans, const StartViabilityRules& rules)
	{
		return JudgeStarts(MeasureStarts(world, nodes, clans, rules), static_cast<int>(world.Settlements.size()), clans, rules);
	}

	std::string StartSitesViability(const std::vector<SettlementSite>& sites, int clans, const StartViabilityRules& rules)
	{
		const int need = rules.MinSites > 0 ? rules.MinSites : std::max(1, clans);
		if (static_cast<int>(sites.size()) < need) return "only " + std::to_string(sites.size()) + " graph sites for " + std::to_string(need) + (rules.MinSites > 0 ? " wanted" : clans == 1 ? " clan" : " clans");
		const std::vector<glm::vec2> camps = GraphStartCamps(sites, clans);
		for (size_t i = 0; i < camps.size(); ++i)
		{
			const float most = i == 0 ? rules.WaterMax : rules.OthersWaterMax;
			if (const SettlementSite* s = GraphSiteAt(sites, camps[i]); s && s->WaterDistance > most)
				return "camp " + std::to_string(i + 1) + " (site " + std::to_string(s->Rank) + "): no water within " + std::to_string(static_cast<int>(most)) + " m by the graph (" + Metres(s->WaterDistance) + ")";
		}
		return {};
	}
}
