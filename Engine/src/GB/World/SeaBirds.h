#pragma once
// Gulls over an island's coast: flocks that circle over the shallows, gliding and flapping, now and then dipping toward the water. CPU only, no
// GL: the editor draws them (WorldInstance), a test checks them headless. Like the fish (FishSchools.h) they are life to look at, not entities.
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace GB
{
	class Terrain;

	struct SeaBirdRules
	{
		int MaxFlocks = 4;
		int MinBirds = 3, MaxBirds = 7;
		float Spacing = 60.0f;            // metres between two flocks
		float CoastDepth = 2.0f;          // a flock's centre is over the sea shallower than this (near the coast)
		float HeightMin = 7.0f, HeightMax = 15.0f;   // metres over the sea
	};

	struct BirdFlock
	{
		glm::vec2 Centre{ 0.0f };
		float Radius = 14.0f;             // the circles of its birds go out to this
		float Height = 10.0f;             // the mean height they fly at (world y)
		float Low = 2.0f;                 // world y they never go under (the ground or the sea under the circle, plus a margin)
		float Speed = 7.0f;               // m/s
		int Count = 5;
		uint32_t Seed = 0;
	};

	struct BirdPose
	{
		glm::vec3 Position{ 0.0f };
		float Yaw = 0.0f;                 // radians round +Y; 0 = the beak along +X
		float Bank = 0.0f;                // radians, the roll into the turn
		float Flap = 0.0f;                // -1 (wings down) .. 1 (wings up); 0 gliding
	};

	std::vector<BirdFlock> PlanGullFlocks(const Terrain& terrain, const SeaBirdRules& rules, uint32_t seed);
	// Every bird of a flock at `time` seconds (appended to `out`): circling the flock's centre at its own radius and height, banking into the
	// turn, gliding most of the time and flapping in bursts, a dip of a few metres now and then. Never under Low, within Radius of the centre.
	void PoseFlock(const BirdFlock& flock, double time, std::vector<BirdPose>& out);
}
