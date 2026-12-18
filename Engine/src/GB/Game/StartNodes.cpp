// D114: the nodes the player's clan finds near its camp (see StartNodes.h).
#include "GB/Game/StartNodes.h"
#include "GB/Scene/Entity.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace GB
{
	namespace
	{
		uint32_t Mix(uint32_t h)
		{
			h ^= h >> 16; h *= 0x7FEB352Du;
			h ^= h >> 15; h *= 0x846CA68Bu;
			h ^= h >> 16;
			return h;
		}
		uint32_t HashOf(const std::string& s, uint32_t seed)
		{
			uint32_t h = 2166136261u ^ seed;
			for (const char c : s) { h ^= static_cast<uint8_t>(c); h *= 16777619u; }
			return Mix(h);
		}
		float Unit(uint32_t h) { return static_cast<float>(h >> 8) / 16777216.0f; }

		// metres between the nodes of a cluster: the node's patch spacing when it has a patch, else 3 m (its world spacing keeps whole meadows apart)
		float SpacingOf(const ResourceNodeDef& def) { return def.Patch.Count > 0 || def.Patch.PerWorker > 0 ? std::max(1.5f, def.Patch.Spacing) : 3.0f; }

		// The spots of a cluster of `n` round `centre` (a golden-angle scatter, as BuildResourcePatch's "cluster").
		std::vector<glm::vec2> Cluster(const glm::vec2& centre, int n, float spacing, float turn)
		{
			std::vector<glm::vec2> out;
			for (int i = 0; i < n; ++i)
			{
				const float a = turn + 2.3999632f * static_cast<float>(i), r = spacing * 0.8f * std::sqrt(static_cast<float>(i) + 0.5f);
				out.push_back(centre + r * glm::vec2(std::cos(a), std::sin(a)));
			}
			return out;
		}
	}

	int StartNodes::CountNear(const EntityWorld& world, const std::string& node, const glm::vec2& at, float within)
	{
		const std::string tag = "Resource.Node." + node;
		int n = 0;
		for (const auto& [id, e] : world.All())
		{
			if (!e.Gameplay || std::find(e.Gameplay->Tags.begin(), e.Gameplay->Tags.end(), tag) == e.Gameplay->Tags.end()) continue;
			const glm::vec4 p = world.WorldMatrix(id)[3];
			if (glm::distance(glm::vec2(p.x, p.z), at) <= within) ++n;
		}
		return n;
	}

	std::vector<StartNodes::Plan> StartNodes::PlanFor(const FoundingRules& rules, const std::map<std::string, ResourceNodeDef>& defs, const ResourceGround& ground,
		const EntityWorld& world, const glm::vec2& camp, uint32_t seed)
	{
		std::vector<Plan> out;
		// the world's trees and rocks near the camp (the ground's blockers are the whole map's: tens of thousands)
		float farthest = 0.0f;
		for (const auto& [node, near] : rules.Near) farthest = std::max(farthest, near.Within);
		std::vector<ResourceGround::Blocker> blockers;
		for (const ResourceGround::Blocker& b : ground.Blockers)
			if (glm::distance(b.At, camp) <= farthest + b.Radius + 8.0f) blockers.push_back(b);
		std::vector<glm::vec2> taken;   // the spots of the plans before (two kinds never on top of each other)
		for (const auto& [node, near] : rules.Near)
		{
			const auto def = defs.find(node);
			if (def == defs.end()) continue;
			Plan plan;
			plan.Node = node;
			plan.Had = CountNear(world, node, camp, near.Within);
			const int need = near.Count - plan.Had;
			if (need <= 0) { out.push_back(plan); continue; }
			const ResourceSpawnDef& sp = def->second.Spawn;
			const float spacing = SpacingOf(def->second);
			const float maxSlope = sp.MaxSlope > 0.0f ? sp.MaxSlope : 20.0f;
			const float reach = spacing * 0.8f * std::sqrt(static_cast<float>(need));   // the cluster's own radius
			const float inner = std::max(kClear, near.From);   // (the cluster's nodes no nearer the camp than this)
			auto fits = [&](const glm::vec2& q, bool ownBiome)
			{
				if (q.x < ground.Min.x + 2.0f || q.y < ground.Min.y + 2.0f || q.x > ground.Max.x - 2.0f || q.y > ground.Max.y - 2.0f) return false;
				if (glm::distance(q, camp) < inner || glm::distance(q, camp) > near.Within) return false;
				const std::string biome = ground.Biome ? ground.Biome(q.x, q.y) : std::string();
				if (biome == "Water") return false;
				if (ownBiome && !sp.Biomes.empty() && std::find(sp.Biomes.begin(), sp.Biomes.end(), biome) == sp.Biomes.end()) return false;
				if (!ownBiome && (biome == "Rock" || biome == "Snow")) return false;
				if (ground.SlopeDegrees && ground.SlopeDegrees(q.x, q.y) > maxSlope) return false;
				if (ground.WaterDistance && ground.WaterDistance(q.x, q.y) < 1.5f) return false;
				for (const ResourceGround::Blocker& b : blockers) if (glm::distance(b.At, q) < b.Radius + 0.6f) return false;
				for (const glm::vec2& t : taken) if (glm::distance(t, q) < spacing) return false;
				return true;
			};
			// rings out from the camp, each walked from a turn of its own (the seed and the node), the nearest fitting place first; the node's own
			// biomes on a first pass, any dry gentle ground on a second (a camp with no meadow within reach still gets its seed)
			const uint32_t h = HashOf("start:" + node, seed);
			const float turn = 6.2831853f * Unit(h);
			for (int pass = 0; pass < 2 && plan.Spots.empty(); ++pass)
				for (float r = inner + reach; r + reach <= near.Within && plan.Spots.empty(); r += 2.0f)
				{
					const int steps = std::max(8, static_cast<int>(std::ceil(6.2831853f * r / 2.0f)));
					for (int k = 0; k < steps && plan.Spots.empty(); ++k)
					{
						const float a = turn + 6.2831853f * static_cast<float>(k) / static_cast<float>(steps);
						const glm::vec2 centre = camp + r * glm::vec2(std::cos(a), std::sin(a));
						const std::vector<glm::vec2> spots = Cluster(centre, need, spacing, turn);
						if (std::all_of(spots.begin(), spots.end(), [&](const glm::vec2& q) { return fits(q, pass == 0); })) plan.Spots = spots;
					}
				}
			taken.insert(taken.end(), plan.Spots.begin(), plan.Spots.end());
			out.push_back(plan);
		}
		return out;
	}

	std::vector<std::string> StartNodes::Build(EntityWorld& world, const std::vector<Plan>& plans, const std::map<std::string, ResourceNodeDef>& defs,
		const std::function<float(float, float)>& height, uint32_t seed)
	{
		std::vector<std::string> made;
		for (const Plan& plan : plans)
		{
			const auto def = defs.find(plan.Node);
			if (def == defs.end()) continue;
			int index = 1;
			for (size_t i = 0; i < plan.Spots.size(); ++i)
			{
				const glm::vec2 q = plan.Spots[i];
				ResourceSpot spot;
				spot.Node = plan.Node;
				spot.Position = { q.x, height ? height(q.x, q.y) : 0.0f, q.y };
				spot.Yaw = 360.0f * Unit(HashOf(plan.Node + ":" + std::to_string(i), seed));
				spot.Radius = SpacingOf(def->second);
				EntityId id = NullEntity;
				for (; index < 1000 && id == NullEntity; ++index) id = BuildNodeAt(world, spot, def->second, index, kPrefix);   // (the next free name)
				if (id != NullEntity) made.push_back(world.Find(id)->Name);
			}
		}
		return made;
	}

	std::string StartNodes::Plant(EntityWorld& world, const FoundingRules& rules, const std::map<std::string, ResourceNodeDef>& defs, const ResourceGround& ground,
		const glm::vec2& camp, uint32_t seed, std::vector<std::string>* made)
	{
		if (rules.Near.empty()) return {};
		const std::vector<Plan> plans = PlanFor(rules, defs, ground, world, camp, seed);
		const std::vector<std::string> names = Build(world, plans, defs, ground.Height, seed);
		if (made) *made = names;
		std::string line;
		for (const Plan& p : plans)
		{
			const auto near = rules.Near.find(p.Node);
			if (near == rules.Near.end() || p.Had >= near->second.Count) continue;
			char b[160];
			std::snprintf(b, sizeof b, "%s%s %zu planted (%d within %.0f m)", line.empty() ? "" : ", ", p.Node.c_str(), p.Spots.size(), p.Had, static_cast<double>(near->second.Within));
			line += b;
		}
		return line;
	}
}
