#include "GB/Effects/WaterfallMist.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	WaterfallMist::WaterfallMist(std::vector<RiverFall> falls, uint32_t seed) : m_Falls(std::move(falls))
	{
		m_Rng = 0x9E3779B97F4A7C15ull ^ (static_cast<uint64_t>(seed) * 0xBF58476D1CE4E5B9ull);
		Random(); Random();
		m_Carry.assign(m_Falls.size() * 2, 0.0f);

		ParticleEmitterDesc spray;
		spray.Shape = ParticleShape::Point;
		spray.ConeAngleDegrees = 40.0f;
		spray.Rate = 0.0f;
		spray.MaxParticles = 2500;
		spray.Lifetime = { 0.5f, 1.1f };
		spray.Speed = { 1.5f, 3.5f };
		spray.GravityScale = 1.0f;
		spray.Drag = 0.6f;
		spray.StartSize = { 0.05f, 0.11f };
		spray.EndSizeScale = 1.6f;
		spray.StartColor = { 0.92f, 0.95f, 0.97f, 0.55f };
		spray.EndColor = { 0.92f, 0.95f, 0.97f, 0.0f };
		spray.FadeInFraction = 0.05f;
		spray.Stretch = 0.05f;
		spray.Blend = ParticleBlend::Alpha;
		spray.Sprite = ParticleSprite::SoftCircle;
		spray.Seed = seed * 7 + 3;
		m_Spray = std::make_unique<ParticleSystem>(spray);

		ParticleEmitterDesc mist;
		mist.Shape = ParticleShape::Point;
		mist.ConeAngleDegrees = 60.0f;
		mist.Rate = 0.0f;
		mist.MaxParticles = 500;
		mist.Lifetime = { 2.5f, 4.5f };
		mist.Speed = { 0.3f, 0.9f };
		mist.GravityScale = -0.03f;
		mist.Drag = 0.4f;
		mist.StartSize = { 0.6f, 1.2f };
		mist.EndSizeScale = 2.2f;
		mist.AngularVelocityDegrees = { -12.0f, 12.0f };
		mist.StartColor = { 0.9f, 0.93f, 0.96f, 0.16f };
		mist.EndColor = { 0.9f, 0.93f, 0.96f, 0.0f };
		mist.FadeInFraction = 0.25f;
		mist.Blend = ParticleBlend::Alpha;
		mist.Sprite = ParticleSprite::Smoke;
		mist.SoftDistance = 0.8f;
		mist.TurbulenceStrength = 0.4f;
		mist.TurbulenceFrequency = 0.6f;
		mist.Seed = seed * 11 + 5;
		m_Mist = std::make_unique<ParticleSystem>(mist);
	}

	float WaterfallMist::Random()
	{
		m_Rng ^= m_Rng >> 12;
		m_Rng ^= m_Rng << 25;
		m_Rng ^= m_Rng >> 27;
		return static_cast<float>(((m_Rng * 0x2545F4914F6CDD1Dull) >> 40) & 0xFFFFFF) / 16777216.0f;
	}

	void WaterfallMist::Update(float dt, const glm::vec3& viewer)
	{
		if (dt <= 0.0f || m_Falls.empty())
			return;
		m_Mist->Desc.Wind = m_Wind * 0.4f;
		const float r2 = Radius * Radius;
		for (size_t f = 0; f < m_Falls.size(); ++f)
		{
			const RiverFall& fall = m_Falls[f];
			const glm::vec2 d(fall.Lip.x - viewer.x, fall.Lip.z - viewer.z);
			if (glm::dot(d, d) > r2) { m_Carry[2 * f] = m_Carry[2 * f + 1] = 0.0f; continue; }
			// the foot of the fall, a little out from the lip; as much as the water that falls (its width) and how far it falls
			const glm::vec3 dir(fall.Direction.x, 0.0f, fall.Direction.y), side(-fall.Direction.y, 0.0f, fall.Direction.x);
			const glm::vec3 foot = fall.Lip + dir * (0.5f + 0.1f * fall.Drop) - glm::vec3(0.0f, fall.Drop, 0.0f);
			const float width = std::max(fall.HalfWidth, 0.3f);
			const float strength = Intensity * width * std::min(fall.Drop, 6.0f);
			m_Carry[2 * f] += 45.0f * strength * dt;
			m_Carry[2 * f + 1] += 2.2f * strength * glm::smoothstep(1.5f, 4.0f, fall.Drop) * dt;   // (a low step throws spray, not a cloud)
			// out of the pool, away from the cliff and up
			m_Spray->Desc.Direction = glm::normalize(dir * 0.8f + glm::vec3(0.0f, 1.0f, 0.0f));
			m_Spray->Desc.Speed = { 1.0f + 0.25f * fall.Drop, 2.0f + 0.5f * fall.Drop };
			for (; m_Carry[2 * f] >= 1.0f; m_Carry[2 * f] -= 1.0f)
				m_Spray->EmitAt(foot + side * ((Random() * 2.0f - 1.0f) * width) + glm::vec3(0.0f, 0.05f, 0.0f), 1);
			m_Mist->Desc.Direction = glm::normalize(dir * 0.5f + glm::vec3(0.0f, 1.0f, 0.0f));
			for (; m_Carry[2 * f + 1] >= 1.0f; m_Carry[2 * f + 1] -= 1.0f)
				m_Mist->EmitAt(foot + side * ((Random() * 2.0f - 1.0f) * width) + dir * (Random() * 1.5f) + glm::vec3(0.0f, 0.3f, 0.0f), 1);
		}
		m_Spray->Update(dt);
		m_Mist->Update(dt);
	}

	void WaterfallMist::AddToScene(Scene& scene) const
	{
		for (const ParticleSystem* s : { m_Mist.get(), m_Spray.get() })
			if (std::find(scene.Particles.begin(), scene.Particles.end(), s) == scene.Particles.end()) scene.Particles.push_back(s);
	}
}
