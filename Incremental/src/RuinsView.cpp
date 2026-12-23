#include "RuinsView.h"
#include "LifeView.h"
#include "GB/Log.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace GB::Incremental
{
	namespace
	{
		struct SkyPixels
		{
			uint32_t Width = 0, Height = 0;
			std::vector<float> Rgb;
			glm::vec3 At(float u, float v) const
			{
				const float x = (u - std::floor(u)) * static_cast<float>(Width) - 0.5f, y = std::clamp(v * static_cast<float>(Height) - 0.5f, 0.0f, static_cast<float>(Height - 1));
				const int x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(y), y1 = std::min(y0 + 1, static_cast<int>(Height) - 1);
				const float fx = x - static_cast<float>(x0), fy = y - static_cast<float>(y0);
				const auto texel = [&](int px, int py)
				{
					const size_t i = (static_cast<size_t>(py) * Width + static_cast<size_t>((px + static_cast<int>(Width)) % static_cast<int>(Width))) * 3;
					return glm::vec3(Rgb[i], Rgb[i + 1], Rgb[i + 2]);
				};
				return glm::mix(glm::mix(texel(x0, y0), texel(x0 + 1, y0), fx), glm::mix(texel(x0, y1), texel(x0 + 1, y1), fx), fy);
			}
		};
	}

	void RuinsView::Init(const Look& look, const std::string& assets, GB::EnvironmentMap* sky, GB::Scene& scene, const std::vector<GB::WaterSurface*>& seas, const std::function<float(float, float)>& ground)
	{
		for (const LookCrow& c : look.Crows)
		{
			m_Crows.push_back({ c, -1.0f, glm::vec3(0.0f) });
			if (c.OnGround) m_Crows.back().Perch.At.y = ground(c.At.x, c.At.z);
		}
		if (!look.Air.Has()) return;
		m_Air = look.Air;
		m_Env = scene.Env;
		m_Sun = scene.Sun;
		m_Shafts = scene.Post.SunShafts;
		m_Saturation = scene.Post.Saturation;
		m_EyeMost = scene.Post.MaxExposure;
		for (GB::WaterSurface* s : seas) if (s) m_Seas.push_back({ s, s->Params.ShallowColor, s->Params.DeepColor });

		// the skies in between, turned as the look's is: a renderer draws one map, so the mixes are made here
		SkyPixels day, dusk;
		if (sky && GB::EnvironmentMap::ReadPixels(assets + look.SkyMap, day.Width, day.Height, day.Rgb) && GB::EnvironmentMap::ReadPixels(assets + m_Air.SkyMap, dusk.Width, dusk.Height, dusk.Rgb))
		{
			const uint32_t w = std::min(dusk.Width, 2048u), h = w / 2;
			std::vector<glm::vec3> a(static_cast<size_t>(w) * h), b(a.size());
			double weight = 0.0, dayLight = 0.0, duskLight = 0.0;
			const glm::vec3 seen(0.21f, 0.72f, 0.07f);
			for (uint32_t y = 0; y < h; ++y)
				for (uint32_t x = 0; x < w; ++x)
				{
					const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(w), v = (static_cast<float>(y) + 0.5f) / static_cast<float>(h);
					const size_t i = static_cast<size_t>(y) * w + x;
					a[i] = day.At(u, v) * look.SkyExposure;
					b[i] = dusk.At(u - look.SkyTurn + m_Air.SkyTurn, v) * m_Air.SkyTint * m_Air.SkyExposure;
					const double s = std::sin(v * glm::pi<float>());
					weight += s;
					dayLight += s * static_cast<double>(glm::dot(a[i], seen));
					duskLight += s * static_cast<double>(glm::dot(b[i], seen));
				}
			m_BaseLight = static_cast<float>(dayLight / weight);
			m_AirLight = static_cast<float>(duskLight / weight);
			std::vector<float> rgb(a.size() * 3);
			for (int k = 1; k <= kSkies; ++k)
			{
				const float t = static_cast<float>(k) / static_cast<float>(kSkies);
				for (size_t i = 0; i < a.size(); ++i)
				{
					const glm::vec3 c = glm::mix(a[i], b[i], t);
					rgb[i * 3] = c.x;
					rgb[i * 3 + 1] = c.y;
					rgb[i * 3 + 2] = c.z;
				}
				m_Skies.push_back(GB::EnvironmentMap::FromPixels(w, h, rgb));
				if (m_Skies.back()) m_Skies.back()->Rotation = sky->Rotation;
				m_SkyLight.push_back(glm::mix(m_BaseLight, m_AirLight, t));
			}
		}
		else if (sky) GB_CLIENT_WARN("Incremental: the air's sky {} could not be read", m_Air.SkyMap);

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

	void RuinsView::Update(GB::Scene& scene, const glm::vec3& eye, float dt, bool walker)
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
		const float t = m_Air.At(WorldToPlan(eye.x, eye.z));
		if (m_Mist && t > 0.0f)
		{
			if (m_Inside <= 0.0f) { m_Mist->Reset(); for (int i = 0; i < 80; ++i) m_Mist->Update(0.25f); }   // (it was lying there already)
			m_Mist->Desc.StartColor.a = 0.16f * t;
			m_Mist->Update(dt);
		}
		const auto drawn = std::find(scene.Particles.begin(), scene.Particles.end(), m_Mist.get());
		if (m_Mist && t > 0.0f && drawn == scene.Particles.end()) scene.Particles.push_back(m_Mist.get());
		if (m_Mist && t <= 0.0f && drawn != scene.Particles.end()) scene.Particles.erase(drawn);
		if (t == m_Inside) return;
		m_Inside = t;
		GB::Environment& env = scene.Env;
		scene.Sun.Color = glm::mix(m_Sun.Color, m_Air.SunColor, t);
		scene.Sun.Intensity = glm::mix(m_Sun.Intensity, m_Air.SunIntensity, t);
		env.Intensity = glm::mix(m_Env.Intensity, m_Air.Ambient, t);
		env.FogColor = glm::mix(m_Env.FogColor, m_Air.FogColor, t);
		env.FogDensity = glm::mix(m_Env.FogDensity, m_Air.FogDensity, t);
		env.EnvMap = m_Env.EnvMap;
		if (t > 0.0f && !m_Skies.empty())
		{
			const size_t k = static_cast<size_t>(std::clamp(static_cast<int>(std::lround(t * kSkies)) - 1, 0, kSkies - 1));
			if (GB::EnvironmentMap* map = m_Skies[k].get())
			{
				// (twelve steps of colour, but its light goes on without one)
				map->Exposure = glm::mix(m_BaseLight, m_AirLight, t) / std::max(m_SkyLight[k], 1e-5f);
				env.EnvMap = map;
			}
		}
		scene.Post.SunShafts = glm::mix(m_Shafts, m_Air.Shafts, t);
		scene.Post.Saturation = glm::mix(m_Saturation, m_Air.Saturation, t);
		scene.Post.MaxExposure = glm::mix(m_EyeMost, m_Air.EyeMost, t);
		for (const Sea& s : m_Seas)
		{
			s.Surface->Params.ShallowColor = glm::mix(s.Shallow, m_Air.SeaShallow, t);
			s.Surface->Params.DeepColor = glm::mix(s.Deep, m_Air.SeaDeep, t);
		}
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
