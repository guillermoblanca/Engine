// Schools of fish (GB/World/FishSchools.h): an island's sea has reef fish over the reef flat and open-water fish past its drop, a temperate
// world's lake has lake fish; every fish of every school stays in the water (under the surface, over the ground) whenever it is looked at,
// near its school's home, and moves; the same terrain and seed give the same schools, another seed others. CPU only.
#include "GB/World/FishSchools.h"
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
		std::fprintf(stderr, "info: %s: %zu schools (reef %d, open %d, lake %d)\n", name.c_str(), schools.size(), kinds[0], kinds[1], kinds[2]);
		if (type == WorldType::Island)
		{
			Check(kinds[0] >= 5, name + ": reef fish over the reef flat");
			Check(kinds[1] >= 5, name + ": open-water fish past the drop");
			Check(kinds[2] == 0, name + ": no lake fish in the sea");
		}
		else
		{
			Check(kinds[2] >= 1, name + ": fish in the lake");
			Check(kinds[0] == 0 && kinds[1] == 0, name + ": no sea fish without a sea");
		}
		Check(static_cast<int>(schools.size()) <= rules.MaxSchools, name + ": the cap holds");

		int dry = 0, buried = 0, strays = 0, still = 0, total = 0;
		std::vector<FishPose> a, b;
		for (const FishSchool& s : schools)
			for (double t : { 0.0, 7.5, 61.0, 333.3, 1999.0 })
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
					if (!(p.y < surface - 0.05f)) ++dry;
					if (!(p.y > terrain.GetHeight(p.x, p.z) + 0.03f)) ++buried;
					if (glm::distance(glm::vec2(p.x, p.z), s.Home) > s.Radius + 1.2f * s.Spread) ++strays;
					if (glm::distance(p, b[i].Position) < 0.05f) ++still;
				}
			}
		std::fprintf(stderr, "info: %s: %d fish poses, %d out of the water, %d in the ground, %d strays, %d still\n", name.c_str(), total, dry, buried, strays, still);
		Check(total > 0, name + ": fish to look at");
		Check(dry == 0, name + ": every fish under the surface");
		Check(buried <= total / 200, name + ": (almost) every fish over the ground (the floor is sampled, not walked)");
		Check(strays == 0, name + ": every fish near its school's home");
		Check(still == 0, name + ": every fish swims");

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
