#include "FirstPerson.h"
#include <algorithm>
#include <cmath>

namespace GB::Incremental
{
	namespace
	{
		constexpr float kMaxPitch = 1.50f;   // a little under 90 degrees
		constexpr float kWadeDepth = 0.25f;  // ground this far under the sea counts as wading
	}

	void FirstPerson::Look(float deltaYaw, float deltaPitch)
	{
		Yaw += deltaYaw;
		Pitch = std::clamp(Pitch + deltaPitch, -kMaxPitch, kMaxPitch);
	}

	glm::vec3 FirstPerson::Forward() const
	{
		return { -std::sin(Yaw) * std::cos(Pitch), std::sin(Pitch), -std::cos(Yaw) * std::cos(Pitch) };
	}

	bool FirstPerson::Wading(const World& world) const
	{
		return world.Ground && world.Ground(Feet.x, Feet.z) < world.SeaLevel - kWadeDepth;
	}

	void FirstPerson::PlaceOnGround(const World& world)
	{
		if (world.Ground) Feet.y = std::max(world.Ground(Feet.x, Feet.z), world.SeaLevel - 0.6f);
		m_VerticalSpeed = 0.0f;
		m_OnGround = true;
	}

	void FirstPerson::Step(float forward, float right, bool run, bool jump, float dt, const World& world)
	{
		if (dt <= 0.0f) return;
		// the motion on the ground plane, relative to the yaw
		glm::vec2 wish(forward, right);
		if (glm::length(wish) > 1.0f) wish = glm::normalize(wish);
		const glm::vec2 fwd(-std::sin(Yaw), -std::cos(Yaw)), side(std::cos(Yaw), -std::sin(Yaw));
		float speed = Def.WalkSpeed * (run ? Def.RunMultiplier : 1.0f);
		if (Wading(world)) speed *= Def.WadeMultiplier;
		glm::vec2 move = (fwd * wish.x + side * wish.y) * speed * dt;

		glm::vec2 next(Feet.x + move.x, Feet.z + move.y);
		if (world.Walkable && !world.Walkable(next.x, next.y))
		{
			// the sea: keep the part of the step along the coast, and the current brings the body gently back towards land
			const glm::vec2 in = world.Inland ? world.Inland(next.x, next.y) : glm::vec2(0.0f);
			const float outward = glm::dot(move, -in);
			if (outward > 0.0f) move += in * outward;
			next = glm::vec2(Feet.x, Feet.z) + move + in * (1.5f * dt);
		}
		Feet.x = next.x;
		Feet.z = next.y;

		// vertical: a hop, gravity, and the ground (or the sea bed while wading: the body stands in the water, never under it)
		const float ground = world.Ground ? std::max(world.Ground(Feet.x, Feet.z), world.SeaLevel - 0.6f) : 0.0f;
		if (jump && m_OnGround) { m_VerticalSpeed = Def.JumpSpeed; m_OnGround = false; }
		if (!m_OnGround)
		{
			m_VerticalSpeed -= Def.Gravity * dt;
			Feet.y += m_VerticalSpeed * dt;
			if (Feet.y <= ground) { Feet.y = ground; m_VerticalSpeed = 0.0f; m_OnGround = true; }
		}
		else if (Feet.y - ground > 0.35f)   // walked off a step: fall
		{
			m_OnGround = false;
			m_VerticalSpeed = 0.0f;
		}
		else
			Feet.y = ground;   // follow the ground up and down small steps
	}

	void FirstPerson::Apply(Camera& camera) const
	{
		camera.Position = Eye();
		camera.Target = camera.Position + Forward();
		camera.Up = { 0.0f, 1.0f, 0.0f };
		camera.FovYDegrees = Def.FovY;
		camera.NearPlane = 0.05f;
	}
}
