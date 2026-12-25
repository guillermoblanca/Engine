#pragma once
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <vector>

namespace GB
{
	// A dense lawn: thousands of blades a square metre, seen from a hand's breadth to the end of the field. Unlike GrassField (GB/World/Grass.h),
	// whose blades are a list made on the CPU, these are worked out on the GPU from their number and their tile: nothing is stored for a blade, so
	// how many there are costs only what is drawn. The CPU says which tiles are seen and how many blades each one gets by its distance.
	//
	// Near the eye every blade is there, with its bend, its fold and its veins; farther off fewer and wider ones take their place, one by one and
	// growing or shrinking, so no step is seen. LawnGpu (GB/Renderer/LawnGpu.h) puts it on the GPU and Scene::Lawns draws it.
	struct LawnParams
	{
		uint32_t Seed = 1;
		glm::vec2 Center{ 0.0f };                // of the square it covers (x, z)
		float Size = 120.0f;                     // its side (m)
		float Density = 5000.0f;                 // blades a square metre, near the eye
		float FullReach = 2.5f;                  // all of them this near (m); beyond, a share that falls with the distance
		float Reach = 60.0f;                     // none beyond (m)
		glm::vec2 Height{ 0.045f, 0.10f };       // a blade's length (m)
		float Width = 0.0032f;                   // at its widest (m)
		float Clump = 0.11f;                     // the size of a tuft: its blades share their lean, their length and their green (m)
		glm::vec3 Fresh{ 0.115f, 0.205f, 0.030f }, Deep{ 0.045f, 0.105f, 0.018f }, Dry{ 0.42f, 0.33f, 0.16f };
		float DryShare = 0.05f;                  // of the blades, dead ones; the dry places of GroundFn add to it
		float Translucency = 1.0f, Gloss = 1.0f; // the sun through a blade, and off its waxy face
		float Wind = 1.0f;                       // times what Environment::Wind bends them

		glm::vec3 Lush{ 0.7f, 1.08f, 0.8f };     // times the greens where the ground is lush

		// What the ground is like at a place: its height (m) and, 0..1, how much grass grows there, how long it is (half: as Height says), how many of
		// its blades are dead and how lush it is. Called from several threads at once.
		struct Ground { float Height = 0.0f, Cover = 1.0f, Length = 0.5f, Dry = 0.0f, Lush = 0.0f; };
		std::function<Ground(float x, float z)> GroundFn;   // none: flat at 0
		float GroundCell = 0.25f;                // it is read on a grid of this step (m)
	};

	// The ground of a lawn, read once: on its grid, and by tiles of kTile metres. CPU only.
	struct LawnField
	{
		static constexpr float kTile = 2.0f;
		static constexpr uint32_t kLevels = 14;  // each has 1/sqrt(2) of the blades of the one before
		struct Cell { float Height; uint32_t Rest; };       // Rest: cover, length, dry, lush, a byte each from the lowest
		struct Tile { float Low, High; bool Grows; };

		LawnParams Params;
		int Side = 0, Tiles = 0;                 // cells and tiles along a side; a cell is a corner of the grid
		std::vector<Cell> Cells;
		std::vector<Tile> Boxes;

		explicit LawnField(const LawnParams& params);
		// The share of the blades there are at a distance (the shader has the same).
		float Keep(float distance) const;
		// The blades of a tile of a level, and the segments of each.
		uint32_t BladesOf(uint32_t level) const;
		static uint32_t SegmentsOf(uint32_t level);
		// The tiles to draw, by level: x, z of their corner. `seen` says whether a box (its lowest and highest corner) is in sight; none: all are.
		struct Picked { std::vector<glm::vec2> Tiles[kLevels]; size_t Blades = 0; };
		void Pick(const glm::vec3& eye, float reach, const std::function<bool(const glm::vec3&, const glm::vec3&)>& seen, Picked& out) const;
	};
}
