#pragma once
// The player of La isla que se hace sola: a body that walks the island in first person (GDD 9). Pure CPU: the steps take the wanted motion and
// the ground as functions, so a test or a headless script drives it the same way the keyboard does.
#include "GB/Scene/Camera.h"
#include <functional>
#include <glm/glm.hpp>

namespace GB::Incremental
{
	// The body's numbers (assets/data/incremental/player.json).
	struct PlayerDef
	{
		float EyeHeight = 1.7f;
		float WalkSpeed = 4.2f;        // m/s
		float RunMultiplier = 1.8f;    // Shift
		float WadeMultiplier = 0.45f;  // in the water past the coast: slow, never drowning
		float JumpSpeed = 4.2f;        // m/s up: a short hop
		float Gravity = 14.0f;
		float FovY = 62.0f;            // degrees (about 95 across at 16:9)
		float MouseSensitivity = 0.0025f;
	};

	class FirstPerson
	{
	public:
		PlayerDef Def;
		glm::vec3 Feet{ 0.0f };   // the body's position on the ground
		float Yaw = 0.0f;         // radians, 0 = looking towards -Z (the engine's convention, FlyController)
		float Pitch = 0.0f;

		// What one step needs to know about the world: the ground's height, and whether a point may be walked on (land or wading water).
		struct World
		{
			std::function<float(float, float)> Ground;
			std::function<bool(float, float)> Walkable;
			std::function<glm::vec2(float, float)> Inland;   // the way back to land from the sea (unit xz); used where a point is not walkable
			float SeaLevel = 0.0f;
		};

		void Look(float deltaYaw, float deltaPitch);
		// forward/right in [-1, 1] relative to where the body faces (on the ground plane); the step moves, falls, lands and keeps out of the sea.
		void Step(float forward, float right, bool run, bool jump, float dt, const World& world);
		void PlaceOnGround(const World& world);
		bool OnGround() const { return m_OnGround; }
		bool Wading(const World& world) const;

		glm::vec3 Eye() const { return Feet + glm::vec3(0.0f, Def.EyeHeight, 0.0f); }
		glm::vec3 Forward() const;
		void Apply(Camera& camera) const;

	private:
		float m_VerticalSpeed = 0.0f;
		bool m_OnGround = true;
	};
}
