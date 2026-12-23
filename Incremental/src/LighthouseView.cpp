#include "LighthouseView.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace GB::Incremental
{
	void LighthouseView::Init(const LookLamp& lamp, const std::vector<GB::WaterSurface*>& seas)
	{
		m_Lamp = lamp;
		for (GB::WaterSurface* s : seas) if (s) m_Seas.push_back({ s, s->Params.WindSea, s->Params.Surf });
		if (!lamp.Has()) return;
		GB::ParticleEmitterDesc d;
		d.Shape = GB::ParticleShape::Point;
		d.Rate = 0.0f;
		d.MaxParticles = 1200;
		d.Lifetime = { 1e6f, 1e6f };   // (the haze it lights is always the same: only the beam turns)
		d.Speed = { 0.0f, 0.0f };
		d.LocalSpace = true;
		d.StartColor = glm::vec4(lamp.Color, 1.0f);
		d.EndColor = d.StartColor;
		d.Intensity = lamp.Beam;
		d.FadeInFraction = 0.0f;
		d.Seed = 17u;
		m_Beam = std::make_unique<GB::ParticleSystem>(d);
		for (const float side : { 1.0f, -1.0f })
		{
			// soft puffs that widen, closer together than they are wide and ever farther apart: the beam thins out as it goes
			float thin = 1.0f;
			for (float s = 0.6f; s < lamp.Reach; s += m_Beam->Desc.StartSize.x * 0.16f * thin)
			{
				const float wide = 0.55f + 0.055f * s;
				m_Beam->Desc.StartSize = { wide, wide };
				m_Beam->EmitAt({ side * s, -0.025f * s, 0.0f }, 1);
				thin = 1.0f + 5.0f * s / lamp.Reach;
			}
		}
		m_Beam->Update(1000.0f);
	}

	void LighthouseView::Update(GB::Scene& scene, bool lit, bool peace, float dt)
	{
		if (!m_Lamp.Has()) return;
		// the sea falls quiet by itself, over some seconds (at once in a game that already was)
		const float calm = peace ? 1.0f : 0.0f;
		if (m_Calm != calm)
		{
			m_Calm = m_First ? calm : std::clamp(m_Calm + (calm > m_Calm ? dt : -dt) / 8.0f, 0.0f, 1.0f);
			for (const auto& [sea, wind, surf] : m_Seas) { sea->Params.WindSea = wind * (1.0f - 0.72f * m_Calm); sea->Params.Surf = surf * (1.0f - 0.6f * m_Calm); }
		}
		m_First = false;
		const glm::vec3 at(m_Lamp.At.x, m_Lamp.Height, m_Lamp.At.y);
		if (lit != m_Lit)
		{
			m_Lit = lit;
			const auto drawn = std::find(scene.Particles.begin(), scene.Particles.end(), m_Beam.get());
			const auto light = std::find_if(scene.PointLights.begin(), scene.PointLights.end(), [&](const auto& l) { return l.Position == at; });
			if (lit)
			{
				if (drawn == scene.Particles.end()) scene.Particles.push_back(m_Beam.get());
				if (light == scene.PointLights.end()) scene.PointLights.push_back({ at, m_Lamp.Color, m_Lamp.Intensity, 14.0f });
			}
			else
			{
				if (drawn != scene.Particles.end()) scene.Particles.erase(drawn);
				if (light != scene.PointLights.end()) scene.PointLights.erase(light);
			}
		}
		if (!lit) return;
		m_Turn = std::fmod(m_Turn + dt * glm::two_pi<float>() / m_Lamp.Period, glm::two_pi<float>());
		m_Beam->SetTransform(glm::rotate(glm::translate(glm::mat4(1.0f), at), m_Turn, glm::vec3(0.0f, 1.0f, 0.0f)));
	}
}
