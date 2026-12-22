#include "CharacterController.h"
#include "GB/Input/InputSource.h"
#include "GB/World/Terrain.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace GB
{
	namespace
	{
		constexpr float kPi = 3.14159265358979f;
		constexpr float kNoWater = -1e8f;
		float Damp(float sharpness, float dt) { return sharpness <= 0.0f ? 1.0f : 1.0f - std::exp(-sharpness * dt); }
		float WrapAngle(float a)
		{
			a = std::fmod(a + kPi, 2.0f * kPi);
			if (a < 0.0f) a += 2.0f * kPi;
			return a - kPi;
		}

		float Ground(const CharacterWorld& w, float x, float z) { return w.GroundHeight ? w.GroundHeight(x, z) : 0.0f; }
		float Depth(const CharacterWorld& w, float x, float z)
		{
			if (!w.WaterLevel)
				return 0.0f;
			const float level = w.WaterLevel(x, z);
			return level <= kNoWater ? 0.0f : std::max(0.0f, level - Ground(w, x, z));
		}

		// The ground's slope (rise over run) across a spot, by central differences half a heightmap cell wide.
		glm::vec2 Gradient(const CharacterWorld& w, glm::vec2 p)
		{
			constexpr float e = 0.25f;
			return { (Ground(w, p.x + e, p.y) - Ground(w, p.x - e, p.y)) / (2.0f * e), (Ground(w, p.x, p.y + e) - Ground(w, p.x, p.y - e)) / (2.0f * e) };
		}

		// Whether a solid stands in the body of a character whose feet are at `feet` (SolidObstacle).
		bool InBody(const SolidObstacle& s, float feet, const CharacterConfig& c)
		{
			return s.Top > feet + (c.SolidStepHeight >= 0.0f ? c.SolidStepHeight : c.StepHeight) && s.Bottom < feet + c.BodyHeight;
		}

		// Pushes the circle of radius r at `p` out of the solid; true when it went in by more than a millimetre.
		bool PushOut(glm::vec2& p, const SolidObstacle& s, float r)
		{
			if (s.Round)
			{
				const glm::vec2 d = p - s.Center;
				const float reach = s.HalfSize.x + r, d2 = glm::dot(d, d);
				if (d2 >= reach * reach) return false;
				const float dist = std::sqrt(d2);
				p = s.Center + (dist > 1e-5f ? d / dist : glm::vec2(1.0f, 0.0f)) * reach;
				return reach - dist > 1e-3f;
			}
			const glm::vec2 ax(std::cos(s.Yaw), -std::sin(s.Yaw)), az(std::sin(s.Yaw), std::cos(s.Yaw));
			const glm::vec2 rel = p - s.Center;
			glm::vec2 local(glm::dot(rel, ax), glm::dot(rel, az));
			const glm::vec2 nearest = glm::clamp(local, -s.HalfSize, s.HalfSize);
			const glm::vec2 d = local - nearest;
			const float d2 = glm::dot(d, d);
			if (d2 >= r * r) return false;
			float depth = 0.0f;
			if (d2 > 1e-10f)
			{
				const float dist = std::sqrt(d2);
				local = nearest + d / dist * r;
				depth = r - dist;
			}
			else
			{
				// the centre inside the box: out through the nearer side
				const float px = s.HalfSize.x - std::fabs(local.x), pz = s.HalfSize.y - std::fabs(local.y);
				if (px < pz) local.x = (local.x < 0.0f ? -1.0f : 1.0f) * (s.HalfSize.x + r);
				else local.y = (local.y < 0.0f ? -1.0f : 1.0f) * (s.HalfSize.y + r);
				depth = std::min(px, pz) + r;
			}
			p = s.Center + ax * local.x + az * local.y;
			return depth > 1e-3f;
		}
	}

	// ------------------------------------------------------------ input
	CharacterInput ReadCharacterInput(const IInputSource& input, float cameraYaw, const InputActions& actions)
	{
		CharacterInput in;
		in.CameraYaw = cameraYaw;
		in.Move += actions.Value(input, InputAction::Move);
		in.Jump = actions.Pressed(input, InputAction::Jump);
		in.Run = actions.Pressed(input, InputAction::Run);
		return in;
	}

	std::vector<CharacterScriptStep> ParseCharacterScript(const std::string& text)
	{
		std::vector<CharacterScriptStep> steps;
		size_t pos = 0;
		while (pos <= text.size())
		{
			size_t end = text.find(',', pos);
			if (end == std::string::npos)
				end = text.size();
			const std::string token = text.substr(pos, end - pos);
			pos = end + 1;
			const size_t colon = token.find(':');
			if (colon == std::string::npos)
				continue;
			CharacterScriptStep step;
			step.Seconds = static_cast<float>(std::atof(token.c_str() + colon + 1));
			for (size_t i = 0; i < colon; ++i)
			{
				switch (token[i])
				{
				case 'W': case 'w': step.Move.y += 1.0f; break;
				case 'S': case 's': step.Move.y -= 1.0f; break;
				case 'D': case 'd': step.Move.x += 1.0f; break;
				case 'A': case 'a': step.Move.x -= 1.0f; break;
				case 'R': case 'r': step.Run = true; break;
				case 'J': case 'j': step.Jump = true; break;
				case 'Q': case 'q': step.CameraTurn -= 1.0f; break;
				case 'E': case 'e': step.CameraTurn += 1.0f; break;
				default: break;
				}
			}
			if (step.Seconds > 0.0f)
				steps.push_back(step);
		}
		return steps;
	}

	const CharacterScriptStep* SampleCharacterScript(const std::vector<CharacterScriptStep>& script, float time)
	{
		for (const CharacterScriptStep& step : script)
		{
			if (time < step.Seconds)
				return &step;
			time -= step.Seconds;
		}
		return nullptr;
	}

	CharacterWorld MakeTerrainCharacterWorld(const Terrain& terrain)
	{
		CharacterWorld world;
		const Terrain* t = &terrain;
		world.GroundHeight = [t](float x, float z) { return t->GetHeight(x, z); };
		world.WaterLevel = [t](float x, float z) { return t->GetWaterLevelAt(x, z); };   // every lake (the main one and a terrain graph's others) and the river
		world.BoundsMin = t->GetHeightmap().GetMin() + 1.0f;
		world.BoundsMax = t->GetHeightmap().GetMax() - 1.0f;
		return world;
	}

	glm::vec2 FindFreeSpot(const CharacterWorld& world, const glm::vec2& near, float clearance, float maxRadius)
	{
		auto isFree = [&](const glm::vec2& p)
		{
			if (Depth(world, p.x, p.y) > 0.0f)
				return false;
			for (const CircleObstacle& o : world.Obstacles)
				if (glm::distance(o.Center, p) < o.Radius + clearance)
					return false;
			return p.x >= world.BoundsMin.x && p.y >= world.BoundsMin.y && p.x <= world.BoundsMax.x && p.y <= world.BoundsMax.y;
		};
		if (isFree(near))
			return near;
		for (float r = 1.5f; r < maxRadius; r += 1.5f)
			for (int k = 0; k < 12; ++k)
			{
				const float a = 0.5235988f * static_cast<float>(k);
				const glm::vec2 p = near + r * glm::vec2(std::cos(a), std::sin(a));
				if (isFree(p))
					return p;
			}
		return near;
	}

	// ------------------------------------------------------------ character
	void CharacterController::SetPosition(const CharacterWorld& world, float x, float z, float yawRadians)
	{
		m_Position = { x, Ground(world, x, z), z };
		m_StableGround = m_Position.y;
		m_Velocity = glm::vec3(0.0f);
		m_Yaw = WrapAngle(yawRadians);
		m_WadeDepth = Depth(world, x, z);
		m_Blocked = false;
		m_Airborne = m_Landed = m_JumpHeld = false;
		m_VerticalSpeed = m_LandingSpeed = 0.0f;
	}

	void CharacterController::Step(const CharacterInput& input, const CharacterWorld& world, float dt)
	{
		if (dt <= 0.0f)
			return;
		dt = std::min(dt, 0.1f);   // a hitch must not teleport the character through a tree
		const CharacterConfig& c = Config;

		glm::vec2 move = input.Move;
		const float inputLength = glm::length(move);
		if (inputLength > 1.0f)
			move /= inputLength;
		const float amount = std::min(inputLength, 1.0f);

		// Camera-relative wish direction (forward of the camera on the ground plane, and its right).
		const glm::vec2 forward(-std::sin(input.CameraYaw), -std::cos(input.CameraYaw));
		const glm::vec2 right(-forward.y, forward.x);
		const glm::vec2 wish = forward * move.y + right * move.x;
		const bool hasInput = amount > 1e-3f && glm::length(wish) > 1e-4f;

		m_WadeDepth = Depth(world, m_Position.x, m_Position.z);
		const float wade = c.MaxWadeDepth > 0.0f ? glm::clamp(m_WadeDepth / c.MaxWadeDepth, 0.0f, 1.0f) : 0.0f;
		const float speedCap = (input.Run ? c.RunSpeed : c.WalkSpeed) * amount * glm::mix(1.0f, c.WadeSpeedFactor, wade);
		const glm::vec2 wishDir = hasInput ? glm::normalize(wish) : glm::vec2(0.0f);

		// Velocity: constant acceleration toward the target (braking is stronger than starting), so the
		// speed ramps linearly, reversals pass through a brief slide, and the result does not depend on dt.
		glm::vec2 v(m_Velocity.x, m_Velocity.z);
		// Opt-in: standing still and asked to go somewhere well behind or beside, turn first (the animation steps through the turn).
		const float wantedYaw = hasInput ? std::atan2(wishDir.x, wishDir.y) : m_Yaw;
		const bool turnFirst = hasInput && c.TurnInPlaceAngle > 0.0f && !m_Airborne && glm::length(v) < 0.4f
			&& std::fabs(WrapAngle(wantedYaw - m_Yaw)) > glm::radians(c.TurnInPlaceAngle);
		const glm::vec2 delta = (turnFirst ? glm::vec2(0.0f) : wishDir * speedCap) - v;
		const float deltaLength = glm::length(delta);
		const float maxChange = (hasInput ? c.Acceleration : c.Deceleration) * dt * (m_Airborne ? c.AirControl : 1.0f);
		v = deltaLength <= maxChange ? (turnFirst ? glm::vec2(0.0f) : wishDir * speedCap) : v + delta * (maxChange / deltaLength);

		// Heading: turn toward the direction of travel by the shortest way, with a rate cap.
		if (turnFirst)
		{
			const float maxStep = c.TurnInPlaceRate * dt;
			m_Yaw = WrapAngle(m_Yaw + glm::clamp(WrapAngle(wantedYaw - m_Yaw), -maxStep, maxStep));
		}
		else if (hasInput)
		{
			const float diff = WrapAngle(std::atan2(wishDir.x, wishDir.y) - m_Yaw);
			const float maxStep = c.MaxTurnRate * dt;
			m_Yaw = WrapAngle(m_Yaw + glm::clamp(diff * Damp(c.TurnSharpness, dt), -maxStep, maxStep));
		}

		if (c.StepHeight > 0.0f)
		{
			StepStable(input, world, dt, v, wishDir, speedCap);
			return;
		}

		// Move, refusing steps onto steep ground or into deep water (sliding along the axes if one still works).
		const glm::vec2 from(m_Position.x, m_Position.z);
		const float fromDepth = Depth(world, from.x, from.y);
		const float fromGround = Ground(world, from.x, from.y);
		auto allowed = [&](const glm::vec2& to)
		{
			const float dist = glm::distance(from, to);
			if (dist < 1e-6f)
				return true;
			if (Depth(world, to.x, to.y) > std::max(c.MaxWadeDepth, fromDepth))
				return false;
			if (m_Airborne)   // in the air only what is higher than the feet is in the way
				return Ground(world, to.x, to.y) <= m_Position.y + 0.3f;
			return (Ground(world, to.x, to.y) - fromGround) / dist <= c.MaxSlope;
		};
		const glm::vec2 step = v * dt;
		glm::vec2 to = from + step;
		m_Blocked = false;
		if (!allowed(to))
		{
			m_Blocked = true;
			if (allowed(from + glm::vec2(step.x, 0.0f)))
				to = from + glm::vec2(step.x, 0.0f);
			else if (allowed(from + glm::vec2(0.0f, step.y)))
				to = from + glm::vec2(0.0f, step.y);
			else
				to = from;
		}

		// Trees and rocks: push out of the circles; the velocity becomes what actually happened.
		for (int pass = 0; pass < 2; ++pass)
		{
			for (const CircleObstacle& o : world.Obstacles)
			{
				const glm::vec2 d = to - o.Center;
				const float reach = o.Radius + c.Radius;
				const float d2 = glm::dot(d, d);
				if (d2 >= reach * reach)
					continue;
				const float dist = std::sqrt(d2);
				const glm::vec2 n = dist > 1e-5f ? d / dist : glm::vec2(1.0f, 0.0f);
				to = o.Center + n * reach;
				m_Blocked = m_Blocked || reach - dist > 1e-3f;
			}
			for (const SolidObstacle& s : world.Solids)
				if (InBody(s, m_Position.y, c) && PushOut(to, s, c.Radius)) m_Blocked = true;
		}
		to = glm::clamp(to, world.BoundsMin, world.BoundsMax);

		v = (to - from) / dt;
		const float cap = glm::length(wishDir * speedCap);
		if (m_Blocked && glm::length(v) > std::max(cap, glm::length(step) / dt) + 1e-3f)
			v = glm::normalize(v) * std::max(cap, glm::length(step) / dt);   // a shove out of an overlap is not speed
		m_Velocity = { v.x, 0.0f, v.y };
		StepVertical(input, world, dt, to);
	}

	void CharacterController::StepStable(const CharacterInput& input, const CharacterWorld& world, float dt, glm::vec2 v, const glm::vec2& wishDir, float speedCap)
	{
		const CharacterConfig& c = Config;
		const glm::vec2 from(m_Position.x, m_Position.z);
		const float feet = m_Position.y;
		const float climbTo = m_StableGround + c.StepHeight;   // the highest ground a step may reach without standable ground
		const float jumpTo = m_StableGround + std::max(c.StepHeight, c.JumpStepHeight);   // ... and a jump
		auto standable = [&](glm::vec2 p) { return glm::length(Gradient(world, p)) <= c.MaxSlope; };
		// a short move a -> b over the terrain and the water
		auto terrainOk = [&](glm::vec2 a, glm::vec2 b)
		{
			const float dist = glm::distance(a, b);
			if (dist < 1e-6f) return true;
			if (Depth(world, b.x, b.y) > std::max(c.MaxWadeDepth, Depth(world, a.x, a.y))) return false;
			if (b.x < world.BoundsMin.x || b.y < world.BoundsMin.y || b.x > world.BoundsMax.x || b.y > world.BoundsMax.y) return false;
			const float ga = Ground(world, a.x, a.y), gb = Ground(world, b.x, b.y);
			if (m_Airborne) return gb <= std::min(feet + 0.3f, std::max(jumpTo, ga));    // in the air: never onto ground higher than a jump's step
			if (gb <= ga + 1e-4f || gb <= climbTo) return true;                          // down, level, or a step
			return (gb - ga) / dist <= c.MaxSlope && standable(b);
		};
		auto solidsOk = [&](glm::vec2 p)
		{
			for (const CircleObstacle& o : world.Obstacles)
				if (glm::distance(p, o.Center) < o.Radius + c.Radius - 1e-3f) return false;
			for (const SolidObstacle& s : world.Solids)
			{
				glm::vec2 q = p;
				if (InBody(s, feet, c) && PushOut(q, s, c.Radius)) return false;
			}
			return true;
		};

		// the move in steps of at most kSub metres; each one first over the terrain (sliding along a wall's contour when blocked), then out of
		// the solids, and the result only if the terrain still allows it (a shove never lifts the character up a cliff)
		constexpr float kSub = 0.15f;
		const glm::vec2 move = v * dt;
		const int subs = std::max(1, static_cast<int>(std::ceil(glm::length(move) / kSub)));
		const glm::vec2 sub = move / static_cast<float>(subs);
		glm::vec2 at = from;
		m_Blocked = false;
		for (int k = 0; k < subs; ++k)
		{
			glm::vec2 to = at + sub;
			if (!terrainOk(at, to))
			{
				m_Blocked = true;
				// along the contour: the step without its part up the slope
				glm::vec2 slide(0.0f);
				const glm::vec2 grad = Gradient(world, to);
				if (glm::length(grad) > 1e-4f)
				{
					const glm::vec2 up = glm::normalize(grad);
					slide = sub - up * std::max(0.0f, glm::dot(sub, up));
				}
				if (glm::length(slide) > 1e-5f && terrainOk(at, at + slide)) to = at + slide;
				else if (terrainOk(at, at + glm::vec2(sub.x, 0.0f))) to = at + glm::vec2(sub.x, 0.0f);
				else if (terrainOk(at, at + glm::vec2(0.0f, sub.y))) to = at + glm::vec2(0.0f, sub.y);
				else to = at;
			}
			// out of the solids (circles and solids in the body), a few passes for the corners where two meet
			glm::vec2 pushed = to;
			for (int pass = 0; pass < 3; ++pass)
			{
				bool moved = false;
				for (const CircleObstacle& o : world.Obstacles)
				{
					const glm::vec2 d = pushed - o.Center;
					const float reach = o.Radius + c.Radius, d2 = glm::dot(d, d);
					if (d2 >= reach * reach) continue;
					const float dist = std::sqrt(d2);
					pushed = o.Center + (dist > 1e-5f ? d / dist : glm::vec2(1.0f, 0.0f)) * reach;
					moved = moved || reach - dist > 1e-3f;
				}
				for (const SolidObstacle& s : world.Solids)
					if (InBody(s, feet, c) && PushOut(pushed, s, c.Radius)) moved = true;
				if (!moved) break;
				m_Blocked = true;
			}
			if (pushed != to)
			{
				// a shove that the terrain refuses, or that leaves it inside another solid (a corner), is no move: stay where it was clear
				if (terrainOk(at, pushed) && solidsOk(pushed)) to = pushed;
				else if (solidsOk(at)) to = at;
				else to = pushed;   // already inside (a solid built on the spot): out, whatever the ground
			}
			if (to == at)
			{
				m_Blocked = true;
				break;
			}
			at = to;
		}

		glm::vec2 vel = (at - from) / dt;
		const float cap = std::max(glm::length(wishDir * speedCap), glm::length(move) / dt);
		if (m_Blocked && glm::length(vel) > cap + 1e-3f) vel = glm::normalize(vel) * cap;   // a shove out of an overlap is not speed
		m_Velocity = { vel.x, 0.0f, vel.y };
		StepVertical(input, world, dt, at);

		// the stable ground: where it stands on ground it could climb, or the lowest it has gone down since
		if (!m_Airborne)
		{
			const float g = Ground(world, at.x, at.y);
			m_StableGround = standable(at) ? g : std::min(m_StableGround, g);
		}
	}

	void CharacterController::StepVertical(const CharacterInput& input, const CharacterWorld& world, float dt, const glm::vec2& to)
	{
		const CharacterConfig& c = Config;
		// Vertical: standing on the ground (climbs snap, descents ease), or a jump / fall under gravity.
		const float g = Ground(world, to.x, to.y);
		m_Landed = false;
		const bool jumpPressed = input.Jump && !m_JumpHeld;
		m_JumpHeld = input.Jump;
		if (!m_Airborne)
		{
			if (jumpPressed && c.JumpSpeed > 0.0f)
			{
				m_Airborne = true;
				m_VerticalSpeed = c.JumpSpeed;
			}
			else if (m_Position.y - g > c.FallDrop)   // walked off an edge
			{
				m_Airborne = true;
				m_VerticalSpeed = 0.0f;
			}
		}
		if (m_Airborne)
		{
			m_VerticalSpeed -= c.Gravity * dt;
			const float y = m_Position.y + m_VerticalSpeed * dt;
			if (m_VerticalSpeed <= 0.0f && y <= g)
			{
				m_Airborne = false;
				m_Landed = true;
				m_LandingSpeed = -m_VerticalSpeed;
				m_VerticalSpeed = 0.0f;
				m_Position = { to.x, g, to.y };
			}
			else
				m_Position = { to.x, std::max(y, g), to.y };
		}
		else
		{
			const float y = m_Position.y + (g - m_Position.y) * Damp(c.GroundSharpness, dt);
			m_Position = { to.x, std::max(y, g), to.y };
		}
		m_WadeDepth = Depth(world, to.x, to.y);
	}

	Locomotion NextLocomotion(Locomotion current, float speed, const LocomotionParams& p)
	{
		switch (current)
		{
		case Locomotion::Idle: return speed > p.WalkToRun ? Locomotion::Run : speed > p.IdleToWalk ? Locomotion::Walk : Locomotion::Idle;
		case Locomotion::Walk: return speed > p.WalkToRun ? Locomotion::Run : speed < p.WalkToIdle ? Locomotion::Idle : Locomotion::Walk;
		case Locomotion::Run:  return speed < p.WalkToIdle ? Locomotion::Idle : speed < p.RunToWalk ? Locomotion::Walk : Locomotion::Run;
		}
		return current;
	}

	CharacterAnimation CharacterAnimation::ForModel(const Model& model)
	{
		CharacterAnimation a;
		a.IdleClip = model.FindClip("Survey");
		a.RunClip = model.FindClip("Run");
		a.WalkClip = std::max(model.FindClip("Walk"), 0);
		if (a.HasLocomotionClips())   // the fox is small: its strides are short
		{
			a.WalkRefSpeed = 1.8f;
			a.RunRefSpeed = 5.0f;
		}
		return a;
	}

	void CharacterAnimation::Start(ModelInstance& instance)
	{
		State = Locomotion::Idle;
		if (HasLocomotionClips())
			instance.Play(IdleClip, true, 0.0f);
		else
			instance.SetSpeed(0.0f);
	}

	void CharacterAnimation::Update(ModelInstance& instance, float groundSpeed)
	{
		const Locomotion next = NextLocomotion(State, groundSpeed);
		if (next != State)
		{
			State = next;
			if (HasLocomotionClips())
				instance.Play(next == Locomotion::Idle ? IdleClip : next == Locomotion::Walk ? WalkClip : RunClip, true, 0.25f);
		}
		if (HasLocomotionClips())
			instance.SetSpeed(State == Locomotion::Idle ? 1.0f : std::clamp(groundSpeed / (State == Locomotion::Walk ? WalkRefSpeed : RunRefSpeed), 0.5f, 1.6f));
		else
			instance.SetSpeed(std::clamp(groundSpeed / WalkRefSpeed, 0.0f, 3.0f));
	}

	// ------------------------------------------------------------ camera
	void ThirdPersonCamera::Rotate(float deltaYaw, float deltaPitch)
	{
		Yaw = WrapAngle(Yaw + deltaYaw);
		Pitch = std::clamp(Pitch + deltaPitch, MinPitch, MaxPitch);
	}

	void ThirdPersonCamera::Zoom(float amount)
	{
		Distance = std::clamp(Distance * std::exp(amount), MinDistance, MaxDistance);
	}

	void ThirdPersonCamera::Snap(const glm::vec3& characterPosition)
	{
		m_Target = characterPosition + glm::vec3(0.0f, TargetHeight, 0.0f);
		m_Effective = ClearDistance();
		m_Initialized = true;
	}

	float ThirdPersonCamera::ClearDistance() const
	{
		if (!GroundHeight)
			return Distance;
		const glm::vec3 dir(std::sin(Yaw) * std::cos(Pitch), std::sin(Pitch), std::cos(Yaw) * std::cos(Pitch));
		auto blocked = [&](float d)
		{
			const glm::vec3 p = m_Target + dir * d;
			return p.y < GroundHeight(p.x, p.z) + GroundMargin;
		};
		constexpr int kSamples = 16;
		float clear = Distance, lastFree = 0.0f;
		for (int i = 1; i <= kSamples; ++i)
		{
			const float d = Distance * static_cast<float>(i) / static_cast<float>(kSamples);
			if (!blocked(d))
			{
				lastFree = d;
				continue;
			}
			float lo = lastFree, hi = d;   // the ground is somewhere between the last free sample and this one
			for (int k = 0; k < 6; ++k)
			{
				const float mid = 0.5f * (lo + hi);
				(blocked(mid) ? hi : lo) = mid;
			}
			clear = lo;
			break;
		}
		return std::max(clear, std::min(0.8f, Distance));
	}

	void ThirdPersonCamera::Update(float dt, const glm::vec3& characterPosition)
	{
		if (!m_Initialized)
			Snap(characterPosition);
		const glm::vec3 wanted = characterPosition + glm::vec3(0.0f, TargetHeight, 0.0f);
		m_Target += (wanted - m_Target) * Damp(FollowSharpness, dt);
		const float clear = ClearDistance();
		m_Effective += (clear - m_Effective) * Damp(clear < m_Effective ? ClearingSharpness : RecoverSharpness, dt);
		m_Effective = std::min(m_Effective, Distance);
	}

	void ThirdPersonCamera::ReadInput(const IInputSource& input, float dt, const InputActions& actions)
	{
		auto pressed = [&](std::string_view action) { return actions.Pressed(input, action); };
		float yaw = 0.0f, pitch = 0.0f;
		if (pressed(InputAction::LookLeft) || (TurnWithQE && pressed(InputAction::TurnLeft))) yaw -= 1.0f;
		if (pressed(InputAction::LookRight) || (TurnWithQE && pressed(InputAction::TurnRight))) yaw += 1.0f;
		if (pressed(InputAction::LookUp)) pitch += 1.0f;
		if (pressed(InputAction::LookDown)) pitch -= 1.0f;
		const glm::vec2 stick = actions.Value(input, InputAction::LookStick);   // x right, y up
		yaw += stick.x;
		pitch += stick.y;
		Rotate(yaw * RotateSpeed * dt, pitch * RotateSpeed * dt);
		if (pressed(InputAction::LookDrag))
		{
			const glm::vec2 drag = actions.Value(input, InputAction::Pointer);
			Rotate(-drag.x * MouseSensitivity, drag.y * MouseSensitivity);
		}
		Zoom(-actions.Axis(input, InputAction::ZoomWheel) * 0.1f);
	}

	glm::vec3 ThirdPersonCamera::GetPosition() const
	{
		const glm::vec3 dir(std::sin(Yaw) * std::cos(Pitch), std::sin(Pitch), std::cos(Yaw) * std::cos(Pitch));
		glm::vec3 p = m_Target + dir * m_Effective;
		if (GroundHeight)
			p.y = std::max(p.y, GroundHeight(p.x, p.z) + GroundMargin);   // smoothing may lag behind a rising slope; never clip
		return p;
	}

	void ThirdPersonCamera::Apply(Camera& camera) const
	{
		camera.Target = m_Target;
		camera.Position = GetPosition();
		camera.Up = { 0.0f, 1.0f, 0.0f };
		camera.NearPlane = 0.08f;
		camera.FarPlane = 1500.0f;
	}
}
