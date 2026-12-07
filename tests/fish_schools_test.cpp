// Schools of fish (GB/World/FishSchools.h): an island's sea has reef fish over the reef flat and open-water fish past its drop, a temperate
// world's lake has lake fish; every fish of every school stays in the water (under the surface, over the ground) whenever it is looked at,
// near its school's home, and moves; the same terrain and seed give the same schools, another seed others. The dolphins leap out of the water
// now and then, no higher than their leap. Gulls (SeaBirds.h) circle over an island's coast, never low over the ground or the sea, and a world
// without a sea has none. CPU only.
#include "GB/World/FishSchools.h"
#include "GB/World/SeaBirds.h"
#include "GB/World/Terrain.h"
#include "GB/World/WorldGen.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
	}
}

using namespace GB;

int GBTest_fish_schools(int, char**)
{
	for (const WorldType type : { WorldType::Island, WorldType::Temperate })
	{
		WorldDesc desc;
		desc.Type = type;
		desc.Seed = 5;
		const GeneratedWorld w = WorldGenerator::GenerateData(desc);
		const Terrain& terrain = *w.TerrainRef;
		const std::string name = WorldTypeName(type);
		const FishSchoolRules rules;
		{
			const Heightmap& hm = terrain.GetHeightmap();
			int wet = 0, deep = 0;
			float most = 0.0f;
			for (float z = hm.GetMin().y; z < hm.GetMax().y; z += 2.0f)
				for (float x = hm.GetMin().x; x < hm.GetMax().x; x += 2.0f)
					if (const float l = terrain.GetLakeLevelAt(x, z); l > -1e8f) { ++wet; const float d = l - terrain.GetHeight(x, z); deep += d > rules.MinDepth; most = std::max(most, d); }
			std::fprintf(stderr, "info: %s: still water on %d samples of 4 m2, %d deep enough, %.1f m at the deepest\n", name.c_str(), wet, deep, static_cast<double>(most));
		}
		const std::vector<FishSchool> schools = PlanFishSchools(terrain, rules, 77);
		int kinds[kFishKinds] = {};
		for (const FishSchool& s : schools) ++kinds[static_cast<int>(s.Kind)];
		std::fprintf(stderr, "info: %s: %zu schools (reef %d, open %d, lake %d, dolphin pods %d, turtles %d)\n", name.c_str(), schools.size(), kinds[0], kinds[1], kinds[2],
			kinds[3], kinds[4]);
		if (type == WorldType::Island)
		{
			Check(kinds[0] >= 5, name + ": reef fish over the reef flat");
			Check(kinds[1] >= 5, name + ": open-water fish past the drop");
			Check(kinds[2] == 0, name + ": no lake fish in the sea");
			Check(kinds[3] >= 1, name + ": a pod of dolphins in the deep sea");
			Check(kinds[4] >= 1, name + ": turtles over the reef");
		}
		else
		{
			Check(kinds[2] >= 1, name + ": fish in the lake");
			Check(kinds[0] == 0 && kinds[1] == 0 && kinds[3] == 0 && kinds[4] == 0, name + ": no sea life without a sea");
		}
		Check(static_cast<int>(schools.size()) <= rules.MaxSchools + rules.DolphinPods + rules.Turtles, name + ": the caps hold");

		int dry = 0, buried = 0, strays = 0, still = 0, total = 0, leaps = 0, tooHigh = 0;
		std::vector<FishPose> a, b;
		for (const FishSchool& s : schools)
			for (double t : { 0.0, 7.5, 61.0, 333.3, 1999.0, 0.4, 3.1, 9.9, 13.3, 17.7, 21.2 })
			{
				a.clear(); b.clear();
				PoseSchool(s, t, a);
				PoseSchool(s, t + 0.5, b);
				Check(static_cast<int>(a.size()) == s.Count, name + ": a pose per fish");
				for (size_t i = 0; i < a.size(); ++i)
				{
					const glm::vec3 p = a[i].Position;
					++total;
					const float surface = terrain.GetWaterLevelAt(p.x, p.z);
					if (s.Kind == FishKind::Dolphin)
					{
						if (p.y > surface) ++leaps;
						if (p.y > surface + kDolphinLeap + 0.01f) ++tooHigh;
					}
					else if (!(p.y < surface - 0.05f)) ++dry;
					if (!(p.y > terrain.GetHeight(p.x, p.z) + 0.03f)) ++buried;
					if (glm::distance(glm::vec2(p.x, p.z), s.Home) > s.Radius + 1.2f * s.Spread) ++strays;
					if (glm::distance(p, b[i].Position) < 0.1f * s.Speed) ++still;   // (half a second: a fifth of its speed at least)
				}
			}
		std::fprintf(stderr, "info: %s: %d fish poses, %d out of the water, %d in the ground, %d strays, %d still\n", name.c_str(), total, dry, buried, strays, still);
		Check(total > 0, name + ": fish to look at");
		Check(dry == 0, name + ": every fish (and turtle) under the surface");
		Check(tooHigh == 0, name + ": a dolphin leaps no higher than its leap");
		if (type == WorldType::Island) Check(leaps > 0, name + ": the dolphins leap out of the water now and then");
		std::fprintf(stderr, "info: %s: %d dolphin poses out of the water\n", name.c_str(), leaps);
		Check(buried <= total / 200, name + ": (almost) every fish over the ground (the floor is sampled, not walked)");
		Check(strays == 0, name + ": every fish near its school's home");
		Check(still == 0, name + ": every fish swims");

		// gulls
		const SeaBirdRules birdRules;
		const std::vector<BirdFlock> flocks = PlanGullFlocks(terrain, birdRules, 77);
		int birds = 0, low = 0, far = 0, flapping = 0;
		std::vector<BirdPose> poses;
		for (const BirdFlock& f : flocks)
			for (double t : { 0.0, 3.0, 47.0, 123.4, 2500.0 })
			{
				poses.clear();
				PoseFlock(f, t, poses);
				for (const BirdPose& p : poses)
				{
					++birds;
					const float under = std::max(terrain.GetHeight(p.Position.x, p.Position.z), terrain.GetWaterLevelAt(p.Position.x, p.Position.z));
					if (p.Position.y < under + 1.5f) ++low;
					if (glm::distance(glm::vec2(p.Position.x, p.Position.z), f.Centre) > 1.3f * f.Radius) ++far;
					if (p.Flap != 0.0f) ++flapping;
				}
			}
		std::fprintf(stderr, "info: %s: %zu gull flocks, %d bird poses, %d low, %d far, %d flapping\n", name.c_str(), flocks.size(), birds, low, far, flapping);
		if (type == WorldType::Island) Check(!flocks.empty() && flapping > 0, name + ": gulls over the coast, flapping now and then");
		else Check(flocks.empty(), name + ": no gulls without a sea");
		Check(low == 0, name + ": no gull low over the ground or the water");
		Check(far == 0, name + ": every gull near its flock");

		const std::vector<FishSchool> again = PlanFishSchools(terrain, rules, 77), other = PlanFishSchools(terrain, rules, 78);
		bool same = again.size() == schools.size();
		for (size_t i = 0; same && i < schools.size(); ++i) same = again[i].Home == schools[i].Home && again[i].Count == schools[i].Count;
		Check(same, name + ": the same seed gives the same schools");
		bool differs = other.size() != schools.size();
		for (size_t i = 0; !differs && i < schools.size(); ++i) differs = other[i].Home != schools[i].Home;
		Check(differs || schools.empty(), name + ": another seed gives other schools");
	}
	return failures == 0 ? 0 : 1;
}
