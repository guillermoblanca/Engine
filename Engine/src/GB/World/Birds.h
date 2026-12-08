#pragma once
// Birds in the sky of a world: gulls over an island's coast, crows and pigeons over the land, an eagle or two soaring high. Flocks that circle,
// gliding and flapping each in its own way. CPU only, no GL: the editor draws them (WorldInstance), a test checks them headless. Like the fish
// (FishSchools.h) they are life to look at, not entities.
#include "GB/World/Habitat.h"
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace GB
{
	class Terrain;

	enum class BirdKind : uint8_t
	{
		Gull,     // white, over the sea near the coast: glides, flaps in bursts, dips toward the water
		Crow,     // black, over the land: flaps more than it glides
		Pigeon,   // grey, small fast flocks low over the land: flaps nearly all the time
		Eagle,    // brown and big, alone or in a pair, wide circles high up: soars, hardly a wingbeat
		Vulture,  // dark and the biggest, a few over the steppe and the desert, the widest circles: soars
		Heron,    // grey, long-winged, one or two low over the shore and the marsh: slow, heavy wingbeats
	};
	inline constexpr int kBirdKinds = 6;
	const char* BirdKindName(BirdKind kind);

	struct SeaBirdRules
	{
		int MaxFlocks = 4;
		int MinBirds = 3, MaxBirds = 7;
		float Spacing = 60.0f;            // metres between two flocks
		float CoastDepth = 2.0f;          // a flock's centre is over the sea shallower than this (near the coast)
		float HeightMin = 7.0f, HeightMax = 15.0f;   // metres over the sea
	};

	// The birds of the land: a few flocks of each kind over ground that is not water, apart from each other.
	struct LandBirdRules
	{
		int CrowFlocks = 3, PigeonFlocks = 2, Eagles = 2;   // most of each on a map (an eagle "flock" is one bird or a pair)
		int Vultures = 2, Herons = 3;                       // only with a habitat probe: where the steppe or the desert is, by the water
		float Spacing = 50.0f;            // metres between two flocks' centres
		float Margin = 25.0f;             // their centres keep this far from the map's edge
	};

	struct BirdFlock
	{
		glm::vec2 Centre{ 0.0f };
		float Radius = 14.0f;             // the circles of its birds go out to this
		float Height = 10.0f;             // the mean height they fly at (world y)
		float Low = 2.0f;                 // world y they never go under (the ground or the sea under the circle, plus a margin)
		float Speed = 7.0f;               // m/s
		int Count = 5;
		BirdKind Kind = BirdKind::Gull;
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
	// Crows, pigeons and eagles over the land (none over water: a lake, a river, the sea). The same terrain and seed give the same flocks.
	// With a habitat probe each kind keeps to its own (BirdHabitat): the crow to the woods and fields of the temperate, the taiga, the marsh and
	// the steppe, the pigeon to the open and rocky ground of the warm zones, the eagle to the crags, the snow and the forest, the vulture to the
	// steppe and the desert, the heron to the water's edge; without one the vultures and the herons stay away and the rest go anywhere.
	std::vector<BirdFlock> PlanLandBirds(const Terrain& terrain, const LandBirdRules& rules, uint32_t seed, const HabitatProbe& probe = {});
	// Where a kind of the land flies (the centre of its circles); a gull's is the coastal sea (PlanGullFlocks).
	const HabitatDef& BirdHabitat(BirdKind kind);
	// Every bird of a flock at `time` seconds (appended to `out`): circling the flock's centre at its own radius and height, banking into the
	// turn, gliding and flapping as its kind does, a gull's dip of a few metres now and then. Never under Low, within Radius of the centre.
	void PoseFlock(const BirdFlock& flock, double time, std::vector<BirdPose>& out);
}
