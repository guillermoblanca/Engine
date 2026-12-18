// La isla que se hace sola: the content loads whole, the island's rings nest and only ever raise the ground, the body stays out of the sea.
// `GBSimTests incremental_island`.
#include "FirstPerson.h"
#include "IslandData.h"
#include <cmath>
#include <cstdio>
#include <string>

#ifndef GB_ASSET_DIR
#define GB_ASSET_DIR "assets"
#endif

namespace
{
	int g_Failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { std::printf("FAIL: %s\n", what); ++g_Failures; }
	}
}

int GBTest_incremental_island(int, char**)
{
	using namespace GB::Incremental;
	const Content c = LoadContent(std::string(GB_ASSET_DIR) + "/data/incremental");
	for (const std::string& e : c.Errors) std::printf("data error: %s\n", e.c_str());
	Check(c.Errors.empty(), "the content loads without errors");

	// six rings from 18 m to 90 m, growing; six ages, each opening a ring that exists (the last one the lighthouse's, which opens none)
	const IslandDef& is = c.Island;
	Check(is.Rings.size() == 6, "six rings");
	Check(c.Ages.size() == 6, "six ages");
	Check(!is.Rings.empty() && std::fabs(is.Rings.front().Radius - 18.0f) < 1e-3f && std::fabs(is.Rings.back().Radius - 90.0f) < 1e-3f, "18 m to 90 m");
	for (size_t i = 1; i < is.Rings.size(); ++i) Check(is.Rings[i].Radius > is.Rings[i - 1].Radius, "each ring wider than the one before");
	Check(is.StartRings() == 1, "one ring open at the start");
	for (const AgeDef& a : c.Ages)
		Check(a.OpensRing.empty() || c.FindRing(a.OpensRing) != nullptr, "an age opens a ring that exists");
	Check(c.Economy.Goals.size() >= 1 && c.Economy.Goals.front().Id == "workbench", "the first goal is the workbench");

	// the islet: land at the spawn and in the middle, sea a little past its coast, the deep blue past the last ring
	const float sea = is.SeaLevel;
	Check(is.HeightAt(is.Spawn.x, is.Spawn.y, 1) > sea, "the spawn is on land");
	Check(is.HeightAt(0.0f, 0.0f, 1) > sea + 1.5f, "the middle of the islet stands above the beach");
	Check(is.HeightAt(26.0f, 0.0f, 1) < sea, "past the islet's coast is sea");
	Check(is.HeightAt(26.0f, 0.0f, 2) > sea, "the second ring makes that land");
	Check(is.HeightAt(120.0f, 0.0f, 6) < sea - 8.0f, "past the last ring is deep water");
	Check(is.HeightAt(26.0f, 0.0f, 1) > sea - 3.0f, "a ring not open yet is shallows, not the deep");

	// opening a ring only raises the ground (nothing built sinks), and the emerging ring goes between the two states
	int lowered = 0, outside = 0;
	for (int k = 1; k < static_cast<int>(is.Rings.size()); ++k)
		for (float x = -100.0f; x <= 100.0f; x += 2.5f)
			for (float z = -100.0f; z <= 100.0f; z += 2.5f)
			{
				const float a = is.HeightAt(x, z, k), b = is.HeightAt(x, z, k + 1), m = is.HeightAt(x, z, k, 0.5f);
				if (b < a - 1e-4f) ++lowered;
				if (m < std::min(a, b) - 1e-4f || m > std::max(a, b) + 1e-4f) ++outside;
			}
	std::printf("rings: %d points lowered, %d emerging outside their range\n", lowered, outside);
	Check(lowered == 0, "no point is lowered by a new ring");
	Check(outside == 0, "an emerging ring stays between its two states");

	// the coast of each ring stays close to its radius (the wobble is a fraction of it)
	for (int k = 1; k <= static_cast<int>(is.Rings.size()); ++k)
		for (float a = 0.0f; a < 6.28f; a += 0.1f)
		{
			const float r = is.CoastRadius(k, a), ref = is.Rings[static_cast<size_t>(k - 1)].Radius;
			Check(r > ref * (1.0f - is.Profile.CoastWobble) - 1e-3f && r < ref * (1.0f + is.Profile.CoastWobble) + 1e-3f, "coast within its wobble");
		}

	// the heightmap is the same function
	const GB::Heightmap map = is.BuildHeightmap(1);
	Check(map.GetResolution() == is.Resolution, "the map has the data's resolution");
	Check(std::fabs(map.GetHeight(0.0f, 0.0f) - is.HeightAt(0.0f, 0.0f, 1)) < 0.05f, "the map samples the island");
	Check(map.GetMaxHeight() < 8.0f && map.GetMinHeight() < sea - 8.0f, "a low island in a deep sea");

	// the economy's curve (GDD 6.1)
	Check(c.Economy.RepeatCost(40, 1) == 40 && c.Economy.RepeatCost(40, 2) == 45 && c.Economy.RepeatCost(10, 5) == 16, "the repeat cost x1.12");
	Check(std::fabs(c.Economy.PrestigeMultiplier(1000.0) - 1.25f) < 1e-4f, "the prestige multiplier");

	// the body: walking straight out to sea for 20 s ends wading near the coast, never far out nor under the water
	FirstPerson body;
	body.Def = c.Player;
	body.Feet = { is.Spawn.x, 0.0f, is.Spawn.y };
	FirstPerson::World world;
	world.Ground = [&](float x, float z) { return is.HeightAt(x, z, 1); };
	world.Walkable = [&](float x, float z) { return is.Walkable(x, z, 1); };
	world.Inland = [](float x, float z) { const float l = std::sqrt(x * x + z * z); return l > 1e-4f ? glm::vec2(-x / l, -z / l) : glm::vec2(0.0f); };
	world.SeaLevel = sea;
	body.PlaceOnGround(world);
	const float start = body.Feet.y;
	Check(start > sea, "the body starts on land");
	body.Yaw = 3.14159265f;   // facing +z: out to sea from the spawn
	float lowest = 1e9f;
	for (int i = 0; i < 1200; ++i)
	{
		body.Step(1.0f, 0.0f, true, false, 1.0f / 60.0f, world);
		lowest = std::min(lowest, body.Feet.y);
	}
	const float r = std::sqrt(body.Feet.x * body.Feet.x + body.Feet.z * body.Feet.z);
	const float coast = is.CoastRadius(1, std::atan2(body.Feet.z, body.Feet.x));
	std::printf("body: out at r=%.2f (coast %.2f), lowest %.2f m\n", static_cast<double>(r), static_cast<double>(coast), static_cast<double>(lowest));
	Check(r <= coast + is.SeaPushBack + 0.6f, "the current keeps the body near the coast");
	Check(lowest >= sea - 0.61f, "the body never goes under the water");
	// a hop lands again
	body.Feet = { 0.0f, 0.0f, 0.0f };
	body.PlaceOnGround(world);
	const float ground = body.Feet.y;
	body.Step(0.0f, 0.0f, false, true, 1.0f / 60.0f, world);
	Check(body.Feet.y > ground, "the hop leaves the ground");
	for (int i = 0; i < 120; ++i) body.Step(0.0f, 0.0f, false, false, 1.0f / 60.0f, world);
	Check(body.OnGround() && std::fabs(body.Feet.y - ground) < 1e-3f, "and lands where it was");

	std::printf(g_Failures == 0 ? "incremental_island: OK\n" : "incremental_island: %d failures\n", g_Failures);
	return g_Failures == 0 ? 0 : 1;
}
