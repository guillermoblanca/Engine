// Schools of fish (GB/World/FishSchools.h): an island's sea has reef fish over the reef flat and open-water fish past its drop, a temperate
// world's lake has lake fish; every fish of every school stays in the water (under the surface, over the ground) whenever it is looked at,
// near its school's home, and moves; the same terrain and seed give the same schools, another seed others. The dolphins leap out of the water
// now and then, no higher than their leap. Gulls (Birds.h) circle over an island's coast, never low over the ground or the sea, and a world
// without a sea has none; crows, pigeons and eagles circle over the land of every world, the eagles highest and nearly without a wingbeat, the
// pigeons flapping most. With a habitat probe each kind of bird flies over its own ground (vultures over the steppe, herons by the water) and the
// cold zones' fresh water has trout. CPU only.
#include "GB/World/FishSchools.h"
#include "GB/World/Birds.h"
#include "GB/World/Terrain.h"
#include "GB/World/WorldGen.h"
#include <algorithm>
#include <array>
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
			int lakeInSea = 0;   // (an island may hold a lake of its own: its fish are lake fish, but never one out in the sea)
			for (const FishSchool& s : schools)
				if (s.Kind == FishKind::Lake)
					for (const LakeBody& body : terrain.Water().MoreLakes())
						lakeInSea += body.Sea && std::fabs(terrain.GetLakeLevelAt(s.Home.x, s.Home.y) - body.Level) < 0.05f ? 1 : 0;
			Check(lakeInSea == 0, name + ": no lake fish in the sea");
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

		// the birds of the land
		const std::vector<BirdFlock> land = PlanLandBirds(terrain, LandBirdRules{}, 77);
		int of[kBirdKinds] = {}, landLow = 0, landFar = 0, wet = 0, beats[kBirdKinds] = {}, posed[kBirdKinds] = {};
		float over[kBirdKinds] = {};
		for (const BirdFlock& f : land)
		{
			const int k = static_cast<int>(f.Kind);
			++of[k];
			if (terrain.GetLakeLevelAt(f.Centre.x, f.Centre.y) > terrain.GetHeight(f.Centre.x, f.Centre.y)) ++wet;
			over[k] += f.Height - terrain.GetHeight(f.Centre.x, f.Centre.y);
			for (double t = 0.0; t < 120.0; t += 0.7)
			{
				poses.clear();
				PoseFlock(f, t, poses);
				for (const BirdPose& p : poses)
				{
					++posed[k];
					const float under = std::max(terrain.GetHeight(p.Position.x, p.Position.z), terrain.GetWaterLevelAt(p.Position.x, p.Position.z));
					if (p.Position.y < under + 1.5f) ++landLow;
					if (glm::distance(glm::vec2(p.Position.x, p.Position.z), f.Centre) > 1.3f * f.Radius) ++landFar;
					if (p.Flap != 0.0f) ++beats[k];
				}
			}
		}
		auto share = [&](BirdKind kind) { const int k = static_cast<int>(kind); return posed[k] ? static_cast<float>(beats[k]) / static_cast<float>(posed[k]) : 0.0f; };
		auto height = [&](BirdKind kind) { const int k = static_cast<int>(kind); return of[k] ? over[k] / static_cast<float>(of[k]) : 0.0f; };
		std::fprintf(stderr, "info: %s: land birds: %d crow, %d pigeon, %d eagle flocks; flapping %.2f / %.2f / %.2f of the time; %.0f / %.0f / %.0f m up\n", name.c_str(),
			of[1], of[2], of[3], static_cast<double>(share(BirdKind::Crow)), static_cast<double>(share(BirdKind::Pigeon)), static_cast<double>(share(BirdKind::Eagle)),
			static_cast<double>(height(BirdKind::Crow)), static_cast<double>(height(BirdKind::Pigeon)), static_cast<double>(height(BirdKind::Eagle)));
		Check(of[1] > 0 && of[2] > 0 && of[3] > 0 && of[0] == 0, name + ": crows, pigeons and eagles over the land (no gulls among them)");
		Check(wet == 0, name + ": every land flock circles round a place on land");
		Check(landLow == 0, name + ": no land bird low over the ground or the water");
		Check(landFar == 0, name + ": every land bird near its flock");
		Check(height(BirdKind::Eagle) > height(BirdKind::Crow) && height(BirdKind::Eagle) > height(BirdKind::Pigeon), name + ": the eagles fly highest");
		Check(share(BirdKind::Eagle) < 0.1f && share(BirdKind::Pigeon) > share(BirdKind::Crow) && share(BirdKind::Crow) > share(BirdKind::Eagle),
			name + ": the eagle soars, the crow flaps more, the pigeon most");
		const std::vector<BirdFlock> landAgain = PlanLandBirds(terrain, LandBirdRules{}, 77);
		bool sameBirds = landAgain.size() == land.size();
		for (size_t i = 0; sameBirds && i < land.size(); ++i) sameBirds = landAgain[i].Centre == land[i].Centre && landAgain[i].Kind == land[i].Kind;
		Check(sameBirds, name + ": the same seed gives the same land birds");

		// Habitats (GB/World/Habitat.h): with a probe each kind keeps to its own ground. The world's covers and water, and made-up zones: the
		// taiga west of x = 0, the steppe east of it.
		{
			const HabitatProbe zones = [&w](float x, float z, HabitatSample& out)
			{
				out.Cover = w.BiomeAt(x, z);
				out.Water = w.WaterDistanceAt(x, z);
				out.Climate.Weights = x < 0.0f ? std::array<float, kClimateZoneCount>{ 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f } : std::array<float, kClimateZoneCount>{ 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f };
				return true;
			};
			const std::vector<BirdFlock> placed = PlanLandBirds(terrain, LandBirdRules{}, 77, zones);
			int byKind[kBirdKinds] = {}, astray = 0;
			for (const BirdFlock& f : placed)
			{
				++byKind[static_cast<int>(f.Kind)];
				HabitatSample spot;
				zones(f.Centre.x, f.Centre.y, spot);
				const float dx = terrain.GetHeight(f.Centre.x + 1.0f, f.Centre.y) - terrain.GetHeight(f.Centre.x - 1.0f, f.Centre.y), dz = terrain.GetHeight(f.Centre.x, f.Centre.y + 1.0f) - terrain.GetHeight(f.Centre.x, f.Centre.y - 1.0f);
				spot.Slope = glm::degrees(std::atan(0.5f * std::sqrt(dx * dx + dz * dz)));
				if (!HabitatAccepts(BirdHabitat(f.Kind), spot)) ++astray;
				if (f.Kind == BirdKind::Vulture && f.Centre.x < 0.0f) ++astray;   // (the vulture's is the steppe, east)
			}
			std::fprintf(stderr, "info: %s with zones: %d crow, %d pigeon, %d eagle, %d vulture, %d heron flocks\n", name.c_str(), byKind[1], byKind[2], byKind[3], byKind[4], byKind[5]);
			Check(astray == 0, name + ": with a probe every land flock circles over its own habitat");
			Check(byKind[4] > 0, name + ": vultures over the steppe");
			Check(PlanLandBirds(terrain, LandBirdRules{}, 77).size() == land.size(), name + ": without a probe, no vultures nor herons (the birds of before)");

			const std::vector<FishSchool> fresh = PlanFishSchools(terrain, rules, 77, zones);
			int trout = 0, lake = 0, wrong = 0;
			for (const FishSchool& f : fresh)
			{
				if (f.Kind == FishKind::Trout) { ++trout; wrong += f.Home.x >= 0.0f; }
				if (f.Kind == FishKind::Lake) { ++lake; wrong += f.Home.x < 0.0f; }
			}
			std::fprintf(stderr, "info: %s with zones: %d trout, %d lake schools\n", name.c_str(), trout, lake);
			Check(wrong == 0, name + ": trout in the taiga's fresh water, the lake fish in the steppe's");
			Check(trout + lake == kinds[static_cast<int>(FishKind::Lake)], name + ": the probe changes the kind of the fresh water's schools, not how many");
			int realTrout = 0;
			for (const FishSchool& f : PlanFishSchools(terrain, rules, 77, w.Probe())) realTrout += f.Kind == FishKind::Trout;
			Check(realTrout == 0, name + ": a world without zones (temperate everywhere) has no trout");
		}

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
