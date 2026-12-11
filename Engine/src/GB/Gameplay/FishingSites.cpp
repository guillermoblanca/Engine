#include "GB/Gameplay/FishingSites.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	bool Fishable(const FishSchool& school)
	{
		return school.Kind != FishKind::Dolphin && school.Kind != FishKind::Turtle;
	}

	bool FishingBank(const ResourceGround& ground, const FishSchool& school, glm::vec2& out, float maxSlope)
	{
		if (!ground.Height || !ground.Biome) return false;
		auto dry = [&](const glm::vec2& p)
		{
			if (p.x < ground.Min.x || p.y < ground.Min.y || p.x > ground.Max.x || p.y > ground.Max.y) return false;
			if (ground.WaterDepth && ground.WaterDepth(p.x, p.y) > 0.0f) return false;
			if (ground.WaterDistance && ground.WaterDistance(p.x, p.y) < 1.0f) return false;   // (as every wild node: not with its feet in the water)
			if (ground.SlopeDegrees && ground.SlopeDegrees(p.x, p.y) > maxSlope) return false;
			if (ground.Biome(p.x, p.y) == "Water") return false;
			for (const ResourceGround::Blocker& b : ground.Blockers)   // (not inside a trunk or a rock of the world)
				if (std::abs(b.At.x - p.x) < b.Radius + 0.6f && std::abs(b.At.y - p.y) < b.Radius + 0.6f && glm::distance(b.At, p) < b.Radius + 0.6f) return false;
			return true;
		};
		// rings of 2 m round the home: the first dry point of the nearest ring (in the order of its angle, from the school's own seed)
		const float start = 6.2831853f * static_cast<float>(school.Seed % 360u) / 360.0f;
		for (float r = 2.0f; r <= kFishingBankSearch + 1e-3f; r += 2.0f)
		{
			const int steps = std::max(8, static_cast<int>(6.2831853f * r / 2.0f));
			for (int k = 0; k < steps; ++k)
			{
				const float a = start + 6.2831853f * static_cast<float>(k) / static_cast<float>(steps);
				const glm::vec2 p = school.Home + glm::vec2(std::cos(a), std::sin(a)) * r;
				if (dry(p)) { out = p; return true; }
			}
		}
		return false;
	}

	int FishingSiteOf(const glm::vec2& bank, const std::vector<glm::vec2>& sites)
	{
		int best = -1;
		float bestD = kFishingShare;
		for (size_t i = 0; i < sites.size(); ++i)
			if (const float d = glm::distance(bank, sites[i]); d <= bestD) { bestD = d; best = static_cast<int>(i); }
		return best;
	}

	int AddFishingSites(std::vector<ResourceSpot>& spots, const ResourceGround& ground, const std::vector<FishSchool>& schools,
		const std::map<std::string, ResourceNodeDef>& nodes, const std::string& node)
	{
		const auto def = nodes.find(node);
		if (def == nodes.end() || !ground.Height) return 0;
		std::vector<glm::vec2> sites;
		for (const ResourceSpot& s : spots) if (s.Node == node) sites.push_back({ s.Position.x, s.Position.z });
		int added = 0;
		for (const FishSchool& school : schools)
		{
			if (!Fishable(school)) continue;
			glm::vec2 bank;
			if (!FishingBank(ground, school, bank, def->second.Spawn.MaxSlope) || FishingSiteOf(bank, sites) >= 0) continue;
			ResourceSpot spot;
			spot.Node = node;
			spot.Position = { bank.x, ground.Height(bank.x, bank.y), bank.y };
			spot.Yaw = static_cast<float>(school.Seed % 360u);
			spot.Radius = def->second.Spawn.Spacing;
			spots.push_back(spot);
			sites.push_back(bank);
			++added;
		}
		return added;
	}
}
