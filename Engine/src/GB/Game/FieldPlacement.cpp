#include "GB/Game/FieldPlacement.h"
#include "GB/Game/GroundFootprint.h"
#include "GB/Game/SettlementPlanner.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/VillageLayout.h"
#include <cmath>
#include <vector>

namespace GB
{
	std::optional<glm::vec2> FieldOriginFor(const Tribe& tribe, const glm::vec2& wanted, int plots)
	{
		const FarmRules& f = tribe.Config.Econ.Farming;
		if (plots <= 0) plots = f.Plots;
		const ITribeBody* body = nullptr;
		for (const TribeMember& m : tribe.Members()) if (!m.Dead && m.Body) { body = m.Body; break; }
		// T260: what is taken already, as footprints: every site and building round the camp (any clan's), this clan's fields and the other clans'
		const std::vector<GroundRect> taken = TakenGround(tribe);
		auto free = [&](const glm::vec2& p) { return !body || (body->CanStandAt(p) && body->WaterDepthAt(p) <= kWetDepth); };   // a rock, a trunk, the river
		auto room = [&](const glm::vec2& origin) { return GroundFree(FieldGround(origin, plots, f.Columns, f.Spacing), taken, kFieldGap).empty(); };
		// The 8 ways round the camp at the wanted distance: the wanted one unless another is clearly better, by the soil (SoilRules: the plots'
		// mean fertility) and by the way itself (VillageLayoutRules::FieldSouth, FieldWater: the sun's side and the water's)
		const glm::vec2 camp = tribe.Config.Economy.Camp, off = wanted - camp;
		const bool soil = f.Soil.On && tribe.Soil();
		const VillageLayoutRules& rules = DefaultVillageLayoutRules();
		const glm::vec2 water = tribe.VillageFrame().WaterDir;
		if (glm::dot(off, off) < 1e-4f || (!soil && rules.FieldSouth <= 0.0f && (rules.FieldWater <= 0.0f || glm::dot(water, water) < 1e-6f)))
			return PlaceField(wanted, plots, f.Columns, f.Spacing, free, 8, room);
		std::optional<glm::vec2> best;
		float bestScore = -1e9f;
		for (int k = 0; k < 8; ++k)
		{
			const float a = static_cast<float>(k) * 0.7853982f, c = std::cos(a), s = std::sin(a);
			const glm::vec2 way(c * off.x - s * off.y, s * off.x + c * off.y);
			const auto at = PlaceField(camp + way, plots, f.Columns, f.Spacing, free, 8, room);
			if (!at) continue;
			float score = FieldWayScore(rules, glm::normalize(way), water) - (k == 0 ? 0.0f : 0.05f);
			if (soil)
			{
				Field probe("", *at, plots, f.Columns, f.Spacing);
				probe.SetLand(tribe.Soil());
				score += probe.MeanSoil();
			}
			if (score > bestScore) { bestScore = score; best = at; }
		}
		return best;
	}
}
