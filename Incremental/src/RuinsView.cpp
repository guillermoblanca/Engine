#include "RuinsView.h"
#include "LifeView.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace GB::Incremental
{
	void RuinsView::Init(const Look& look, const std::function<float(float, float)>& ground)
	{
		for (const LookCrow& c : look.Crows)
		{
			m_Crows.push_back({ c, -1.0f, glm::vec3(0.0f) });
			if (c.OnGround) m_Crows.back().Perch.At.y = ground(c.At.x, c.At.z);
		}
		if (!look.Air.Has()) return;
		m_Air = look.Air;
		if (m_Air.Mist > 0.0f)
		{
			const glm::vec2 lo = PlanToWorld({ m_Air.Box.x, m_Air.Box.w }), hi = PlanToWorld({ m_Air.Box.z, m_Air.Box.y });
			GB::ParticleEmitterDesc d;
			d.Shape = GB::ParticleShape::Box;
			d.BoxSize = { hi.x - lo.x, 0.3f, hi.y - lo.y };
			d.ConeAngleDegrees = 180.0f;
			d.Speed = { 0.0f, 0.05f };
			d.Gravity = glm::vec3(0.0f);
			d.Wind = { 0.12f, 0.0f, 0.05f };
			d.Lifetime = { 14.0f, 22.0f };
			d.Rate = m_Air.Mist / 18.0f;
			d.MaxParticles = static_cast<uint32_t>(m_Air.Mist * 1.5f);
			d.StartSize = { 3.0f, 5.5f };
			d.EndSizeScale = 1.4f;
			d.AngularVelocityDegrees = { -2.0f, 2.0f };
			d.StartColor = glm::vec4(m_Air.MistColor, 0.0f);
			d.EndColor = glm::vec4(m_Air.MistColor, 0.0f);
			d.FadeInFraction = 0.35f;
			d.Blend = GB::ParticleBlend::Alpha;
			d.Sprite = GB::ParticleSprite::Smoke;
			d.SoftDistance = 1.2f;
			d.Seed = 91u;
			m_Mist = std::make_unique<GB::ParticleSystem>(d);
			const glm::vec2 middle = 0.5f * (lo + hi);
			m_Mist->SetPosition({ middle.x, ground(middle.x, middle.y) + 0.35f, middle.y });
		}
	}

	void RuinsView::Update(GB::Scene& scene, const glm::vec3& eye, float dt, bool walker, float gloom)
	{
		for (Crow& c : m_Crows)
		{
			const float far = glm::length(eye - c.Perch.At);
			if (c.Away >= 0.0f)
			{
				c.Away += dt;
				if (c.Away > 90.0f && far > 30.0f) c.Away = -1.0f;   // (it comes back when nobody looks)
			}
			else if (walker && far < 6.5f)
			{
				c.Away = 0.0f;
				const glm::vec2 off = glm::normalize(glm::vec2(c.Perch.At.x - eye.x, c.Perch.At.z - eye.z) + glm::vec2(1e-3f));
				c.Way = glm::vec3(off.x * 5.0f, 2.6f, off.y * 5.0f);
				m_Startled = true;
			}
		}
		if (!m_Air.Has()) return;
		const float t = gloom * m_Air.At(WorldToPlan(eye.x, eye.z));
		if (m_Mist && t > 0.0f)
		{
			if (m_Inside <= 0.0f) { m_Mist->Reset(); for (int i = 0; i < 80; ++i) m_Mist->Update(0.25f); }   // (it was lying there already)
			m_Mist->Desc.StartColor = glm::vec4(m_Air.MistColor, 0.16f * t);
			m_Mist->Update(dt);
		}
		const auto drawn = std::find(scene.Particles.begin(), scene.Particles.end(), m_Mist.get());
		if (m_Mist && t > 0.0f && drawn == scene.Particles.end()) scene.Particles.push_back(m_Mist.get());
		if (m_Mist && t <= 0.0f && drawn != scene.Particles.end()) scene.Particles.erase(drawn);
		m_Inside = t;
		scene.Env.HazeDensity = 0.0f;
		if (t <= 0.0f) return;
		// (over the light of the hour, which is set again every frame)
		GB::Environment& env = scene.Env;
		const auto part = [t](float by) { return glm::mix(1.0f, by, t); };
		const glm::vec3 sky = glm::mix(glm::vec3(1.0f), m_Air.Tint * m_Air.Sky, t);
		scene.Sun.Intensity *= part(m_Air.Sun);
		env.EnvTint *= sky;
		env.EnvNextTint *= sky;
		env.FogColor *= glm::mix(glm::vec3(1.0f), m_Air.FogTint, t);
		env.HazeDensity = m_Air.FogDensity * t;   // (it lies in the village: the mountains beyond it are clear)
		env.HazeReach = 70.0f;
		scene.Post.SunShafts *= part(m_Air.Shafts);
		scene.Post.Saturation *= part(m_Air.Saturation);
	}

	void RuinsView::Draw(GB::VisualCache& visuals, GB::Scene& scene, float time) const
	{
		for (const Crow& c : m_Crows)
		{
			if (c.Away > 12.0f) continue;
			glm::mat4 at = glm::translate(glm::mat4(1.0f), c.Perch.At);
			if (c.Away < 0.0f)
			{
				// (now and then it turns its body a little)
				const float turn = 14.0f * std::sin(time * 0.31f + c.Perch.At.x) * std::sin(time * 0.17f + c.Perch.At.z);
				visuals.AddModel(c.Perch.Gull ? "real_gull" : "real_crow", 1.0f, 0, glm::rotate(at, glm::radians(c.Perch.Yaw + turn), glm::vec3(0, 1, 0)), scene, 70.0f);
				continue;
			}
			const float s = c.Away;
			at[3] = glm::vec4(c.Perch.At + c.Way * s + glm::vec3(0.0f, 0.35f * std::sin(s * 5.0f) * std::exp(-s), 0.0f), 1.0f);
			at = glm::rotate(at, std::atan2(c.Way.x, c.Way.z), glm::vec3(0, 1, 0));
			if (c.Perch.Gull) { DrawGull(visuals, scene, at, std::sin(s * 17.0f) * std::exp(-0.12f * s)); continue; }
			visuals.AddModel("real_crow_body", 1.0f, 0, at, scene, 120.0f);
			const float beat = 0.25f + 0.85f * std::sin(s * 26.0f);
			for (const float side : { 1.0f, -1.0f })
				visuals.AddModel(side > 0.0f ? "real_crow_wing" : "real_crow_wing_left", 1.0f, 0, glm::rotate(at, side * beat, glm::vec3(0, 0, 1)), scene, 120.0f);
		}
	}
}
