#pragma once
// T411: every school of fish of the world's water (GB/World/FishSchools.h: the fish are life to look at, not entities) has a place to be fished
// from: a fishing_spot resource node (nodes.json: fish, with a fishing tool, it runs out and grows back) on the nearest dry bank to the school.
// The planner of the wild nodes (PlanWorldResources, PlanWorldNature) appends the spots the schools lack after every other node, so the world's
// nodes keep their names and a saved game rebuilds the same spots from the seed (an emptied one is saved as any changed node). The schools are
// asked through ResourceGround::Fish (ResourceGroundOf: the same PlanFishSchools, seed and probe the editor draws them with). CPU only, no GL.
#include "GB/Gameplay/WorldResources.h"
#include "GB/World/FishSchools.h"
#include <map>
#include <string>
#include <vector>
#include <glm/vec2.hpp>

namespace GB
{
	inline constexpr const char* kFishingNode = "fishing_spot";
	inline constexpr float kFishingBankSearch = 160.0f;   // metres from a school's home the bank is looked for (rings of 2 m)
	inline constexpr float kFishingShare = 10.0f;          // a fishing spot this close to a school's bank fishes it (another one is not made)

	// The schools people fish: the fish of the lakes, the rivers' trout and the sea's (not the dolphins nor the turtles).
	bool Fishable(const FishSchool& school);
	// The nearest dry ground to the school's home a person stands on to fish it (no water over it, not too steep); false when there is none
	// within kFishingBankSearch. The same ground and school always give the same bank.
	bool FishingBank(const ResourceGround& ground, const FishSchool& school, glm::vec2& out, float maxSlope = 25.0f);
	// Appends a fishing spot (`node` of `nodes`) on the bank of each fishable school with none within kFishingShare of its bank (an earlier
	// spot, wild or appended for another school, is shared). Returns how many it appended; 0 when the content has no such node.
	int AddFishingSites(std::vector<ResourceSpot>& spots, const ResourceGround& ground, const std::vector<FishSchool>& schools,
		const std::map<std::string, ResourceNodeDef>& nodes, const std::string& node = kFishingNode);
	// The site that fishes a school: the index of the nearest of `sites` within kFishingShare of its bank (-1: none).
	int FishingSiteOf(const glm::vec2& bank, const std::vector<glm::vec2>& sites);
}
