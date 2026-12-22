#pragma once
#include <cstddef>
#include <functional>
#include <glm/glm.hpp>
#include <vector>

namespace GB
{
	// The plain data a character is stepped with: its input, and what it can stand on and bump into. They live here, below Game, so
	// navigation (which builds its grid from a CharacterWorld) and the animation do not depend on the controller (GB/Game/CharacterController.h).

	class CharacterController;   // GB/Game/CharacterController.h
	class NavGrid;               // GB/Navigation/NavGrid.h

	struct CharacterInput
	{
		glm::vec2 Move{ 0.0f };   // x = right, y = forward, relative to the camera; any length (clamped to 1)
		bool Run = false;
		bool Jump = false;        // held; the jump starts on the press (edge) while standing on the ground
		float CameraYaw = 0.0f;   // yaw of the OrbitController convention: the camera sits at (sin yaw, cos yaw) from the target
	};

	struct CircleObstacle
	{
		glm::vec2 Center{ 0.0f };   // xz
		float Radius = 0.5f;
	};

	// A solid with a height: a circle or a box turned about +Y in xz, standing from Bottom to Top (world metres). The character meets it only
	// where it overlaps the body, from the feet plus the step height to the head (CharacterConfig::StepHeight, BodyHeight): it walks under a
	// trough on high trestles and over a kerb, and bumps into a wall, a bed or a trestle's leg.
	struct SolidObstacle
	{
		glm::vec2 Center{ 0.0f };     // xz
		glm::vec2 HalfSize{ 0.5f };   // a box's half extents along its own x and z; a circle's radius is HalfSize.x
		float Yaw = 0.0f;             // radians about +Y (glm's sense): the box's own x axis is (cos Yaw, -sin Yaw) in world xz
		float Bottom = -1e9f, Top = 1e9f;
		bool Round = false;
	};

	// What the character can stand on and bump into. Every callback is optional.
	struct CharacterWorld
	{
		std::function<float(float, float)> GroundHeight;   // terrain height at x,z (default 0)
		std::function<float(float, float)> WaterLevel;     // surface height, or <= -1e8 where there is no water
		std::vector<CircleObstacle> Obstacles;
		std::vector<SolidObstacle> Solids;                  // solids with a height (walls, furniture, trestles): see SolidObstacle
		glm::vec2 BoundsMin{ -1e9f }, BoundsMax{ 1e9f };    // the character stays inside (xz)
		const NavGrid* Nav = nullptr;                       // where an AIDriver finds paths (null: it walks in a straight line); must outlive the world
		size_t DynamicFrom = static_cast<size_t>(-1);       // Obstacles from this index on are other characters (moving): the AIDriver steers around them
	};
}
