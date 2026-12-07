#include "GB/Game/FieldPlacement.h"
#include "GB/Game/GroundFootprint.h"
#include "GB/Game/SettlementPlanner.h"
#include "GB/Game/Tribe.h"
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
		if (!f.Soil.On || !tribe.Soil()) return PlaceField(wanted, plots, f.Columns, f.Spacing, free, 8, room);
		// the soil (SoilRules): the same distance from the camp, the way round it whose land is richest (the wanted one unless another is
		// clearly better: the plots' mean fertility at least 0.05 more)
		const glm::vec2 camp = tribe.Config.Economy.Camp, off = wanted - camp;
		std::optional<glm::vec2> best;
		float bestScore = -1.0f;
		for (int k = 0; k < 8; ++k)
		{
			const float a = static_cast<float>(k) * 0.7853982f, c = std::cos(a), s = std::sin(a);
			const auto at = PlaceField(camp + glm::vec2(c * off.x - s * off.y, s * off.x + c * off.y), plots, f.Columns, f.Spacing, free, 8, room);
			if (!at) continue;
			Field probe("", *at, plots, f.Columns, f.Spacing);
			probe.SetLand(tribe.Soil());
			const float score = probe.MeanSoil() - (k == 0 ? 0.0f : 0.05f);
			if (score > bestScore) { bestScore = score; best = at; }
		}
		return best;
	}
}
