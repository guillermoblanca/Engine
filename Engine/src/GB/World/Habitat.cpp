#include "GB/World/Habitat.h"
#include <algorithm>

namespace GB
{
	bool HabitatAccepts(const HabitatDef& h, const HabitatSample& at)
	{
		if (!h.Biomes.empty() && std::find(h.Biomes.begin(), h.Biomes.end(), BiomeName(at.Cover)) == h.Biomes.end()) return false;
		if (!h.Zones.empty())
		{
			bool zone = false;
			for (int z = 0; z < kClimateZoneCount && !zone; ++z)
				zone = at.Climate.Weights[static_cast<size_t>(z)] >= h.ZoneShare
					&& std::find(h.Zones.begin(), h.Zones.end(), ClimateZoneName(static_cast<ClimateZone>(z))) != h.Zones.end();
			if (!zone) return false;
		}
		if (h.WaterWithin > 0.0f && at.Water > h.WaterWithin) return false;
		if (h.WaterBeyond > 0.0f && at.Water < h.WaterBeyond) return false;
		if (h.MinSlope > 0.0f && at.Slope < h.MinSlope) return false;
		if (h.MaxSlope > 0.0f && at.Slope > h.MaxSlope) return false;
		return true;
	}
}
