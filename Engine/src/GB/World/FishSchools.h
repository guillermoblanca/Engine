#pragma once
// Schools of fish in the water of a world (the sea round an island, its reef, the lakes): where they live and where each fish is at a time.
// CPU only, no GL: the editor draws them (WorldInstance), a test checks them headless. The fish are life to look at, not entities: the catch is
// the resource nodes' (fish_shoal on the reef, fishing_spot by any water, in nodes.json), which grow in the same water.
#include "GB/World/Habitat.h"
#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace GB
{
	class Terrain;

	// The kinds of fish, by the water they live in.
	enum class FishKind : uint8_t
	{
		Reef,     // small and bright, over the reef flat and the corals (sea, shallow)
		Open,     // silver, bigger schools past the reef's drop (sea, deep)
		Lake,     // olive, fresh water
		Dolphin,  // a pod of a few, wide rounds in deep sea, each now and then leaping out of the water
		Turtle,   // a sea turtle or two, slow over the reef
		Trout,    // speckled, fresh water of the cold zones (the taiga and the tundra): the lake fish there
	};
	inline constexpr int kFishKinds = 6;
	const char* FishKindName(FishKind kind);

	struct FishSchoolRules
	{
		float PerHectare = 5.0f;          // schools per 10 000 m² of sea that suits a kind, before the spacing thins them
		float LakePerHectare = 15.0f;     // the same in a lake (small water: a few schools still live in it)
		float Spacing = 18.0f;            // metres between two schools' homes
		int MaxSchools = 90;
		int MinFish = 5, MaxFish = 14;
		float ReefDepth = 1.4f;           // a sea under this depth is the reef fish's, deeper the open water's
		float MinDepth = 0.4f;            // no school in water shallower than this (where it lives and all round it)
		float MinRoom = 0.18f;            // metres of water left between the floor and the surface for the fish to swim in
		int DolphinPods = 2;              // most pods of dolphins on a map (each needs deep sea, DolphinDepth, all round a wide ring)
		float DolphinDepth = 3.0f;
		int Turtles = 5;                  // most turtles (alone or in twos) over the reef
	};

	struct FishSchool
	{
		glm::vec2 Home{ 0.0f };           // the centre it wanders round
		float Radius = 3.0f;              // how far its centre wanders from Home (the water all round it was checked out to Radius + spread)
		float Spread = 1.2f;              // the fish's distance from the school's centre
		float Top = 0.0f, Bottom = -1.0f; // the band of heights the fish swim in: under the surface, over the highest floor of its area
		float Surface = 0.0f;             // the water's level (a dolphin leaps out of it)
		float Length = 0.25f;             // metres, one fish
		float Speed = 0.8f;               // m/s along its circle
		int Count = 8;
		FishKind Kind = FishKind::Reef;
		uint32_t Seed = 0;
	};

	struct FishPose
	{
		glm::vec3 Position{ 0.0f };
		float Yaw = 0.0f;                 // radians round +Y; 0 = the fish's nose along +X
		float Pitch = 0.0f;               // radians, nose up
		float Beat = 0.0f;                // -1..1, the tail's side swing (the swimming)
	};

	// Where the schools of a world live: one candidate per cell of Spacing, kept by PerHectare, on water that suits a kind all round its area.
	// The same terrain and seed give the same schools.
	// With a habitat probe the fresh water of the cold zones has trout (FishHabitat(Trout)) in place of the lake fish.
	std::vector<FishSchool> PlanFishSchools(const Terrain& terrain, const FishSchoolRules& rules, uint32_t seed, const HabitatProbe& probe = {});
	// The climate a kind of fresh water asks (only the trout asks one).
	const HabitatDef& FishHabitat(FishKind kind);
	// Every fish of a school at `time` seconds (appended to `out`): they circle the wandering centre together, one way, at a little different
	// radii, depths and phases, and turn up or down with the band they swim in. Always within [Bottom, Top] and within Radius + Spread of Home;
	// but a dolphin leaps: for a second or so every half a minute it is out of the water, up to Leap metres over the surface.
	inline constexpr float kDolphinLeap = 1.6f;
	void PoseSchool(const FishSchool& school, double time, std::vector<FishPose>& out);
}
