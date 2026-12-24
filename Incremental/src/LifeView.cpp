#include "LifeView.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace GB::Incremental
{
	namespace
	{
		constexpr float kWrist = 0.30f;                              // fauna.py: a gull's shoulder to wrist
		constexpr float kDolphinTail = -0.42f, kBassTail = -0.07f;   // fauna.py: where their tails turn
		constexpr float kZone = 24.0f;                               // metres round the eye that a zone's particles fill

		glm::mat4 Turned(const glm::vec3& at, float yaw, float pitch = 0.0f, float roll = 0.0f)   // yaw from +z toward +x, pitch nose up
		{
			glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), at), yaw, glm::vec3(0, 1, 0));
			if (pitch != 0.0f) m = glm::rotate(m, -pitch, glm::vec3(1, 0, 0));
			if (roll != 0.0f) m = glm::rotate(m, roll, glm::vec3(0, 0, 1));
			return m;
		}

		GB::ParticleEmitterDesc SprayDesc(const GB::Texture2D* sheet, float size, uint32_t seed)
		{
			GB::ParticleEmitterDesc d;
			d.Shape = GB::ParticleShape::Point;
			d.Rate = 0.0f;
			d.MaxParticles = 500;
			d.ConeAngleDegrees = 32.0f;
			d.Speed = glm::vec2(1.6f, 4.8f) * std::sqrt(size);
			d.Lifetime = { 0.8f, 1.6f };
			d.GravityScale = 0.62f;
			d.Drag = 0.7f;
			d.StartSize = glm::vec2(0.22f, 0.6f) * size;
			d.EndSizeScale = 2.3f;
			d.AngularVelocityDegrees = { -25.0f, 25.0f };
			d.StartColor = { 0.92f, 0.96f, 1.0f, 0.85f };
			d.EndColor = { 0.92f, 0.96f, 1.0f, 0.0f };
			d.FadeInFraction = 0.12f;
			d.Blend = GB::ParticleBlend::Alpha;
			if (sheet) { d.Sprite = GB::ParticleSprite::Custom; d.CustomTexture = sheet; d.SheetColumns = d.SheetRows = 2; d.SheetPick = { 0, 4 }; }
			else d.Sprite = GB::ParticleSprite::Smoke;
			d.SoftDistance = 0.3f;
			d.Seed = seed;
			return d;
		}

		GB::ParticleEmitterDesc DescOf(const LookLife::Effect& e, const GB::Texture2D* bits, const GB::Texture2D* spray, const glm::vec3& wind, uint32_t seed)
		{
			if (e.Kind == "spray") return SprayDesc(spray, e.Size, seed);
			GB::ParticleEmitterDesc d;
			d.Shape = GB::ParticleShape::Box;
			d.ConeAngleDegrees = 180.0f;
			d.Seed = seed;
			const auto alive = [&](float seconds) { d.Rate = e.Count / seconds; d.MaxParticles = static_cast<uint32_t>(e.Count * 1.6f) + 8u; };
			if (e.Kind == "leaves")
			{
				d.BoxSize = { kZone, 3.0f, kZone };
				d.Speed = { 0.0f, 0.3f };
				d.Lifetime = { 7.0f, 12.0f };
				alive(9.5f);
				d.GravityScale = 0.06f;
				d.Drag = 0.9f;
				d.Wind = wind * 0.25f;
				d.TurbulenceStrength = 0.9f;
				d.TurbulenceFrequency = 0.35f;
				d.StartSize = glm::vec2(0.022f, 0.042f) * e.Size;
				d.AngularVelocityDegrees = { -110.0f, 110.0f };
				d.StartColor = { 0.42f, 0.27f, 0.09f, 1.0f };
				d.EndColor = { 0.34f, 0.23f, 0.08f, 0.7f };
				d.FadeInFraction = 0.06f;
				d.Blend = GB::ParticleBlend::Alpha;
				if (bits) { d.Sprite = GB::ParticleSprite::Custom; d.CustomTexture = bits; d.SheetColumns = d.SheetRows = 4; d.SheetPick = { 12, 4 }; }
				else d.Sprite = GB::ParticleSprite::Chunk;
			}
			else if (e.Kind == "pollen")
			{
				d.BoxSize = { 0.7f * kZone, 5.0f, 0.7f * kZone };
				d.Speed = { 0.0f, 0.06f };
				d.Lifetime = { 6.0f, 11.0f };
				alive(8.5f);
				d.Wind = wind * 0.05f;
				d.Drag = 0.5f;
				d.TurbulenceStrength = 0.10f;
				d.TurbulenceFrequency = 0.4f;
				d.StartSize = glm::vec2(0.005f, 0.011f) * e.Size;
				d.StartColor = { 1.0f, 0.86f, 0.58f, 0.75f };
				d.EndColor = { 1.0f, 0.86f, 0.58f, 0.0f };
				d.FadeInFraction = 0.35f;
				d.Intensity = 0.8f;
			}
			else if (e.Kind == "fireflies")
			{
				d.BoxSize = { 0.8f * kZone, 1.8f, 0.8f * kZone };
				d.Speed = { 0.05f, 0.25f };
				d.Lifetime = { 2.5f, 5.0f };
				alive(3.7f);
				d.Drag = 0.3f;
				d.TurbulenceStrength = 0.5f;
				d.StartSize = glm::vec2(0.014f, 0.024f) * e.Size;
				d.StartColor = { 0.75f, 1.0f, 0.28f, 1.0f };
				d.EndColor = { 0.75f, 1.0f, 0.28f, 0.0f };
				d.FadeInFraction = 0.45f;
				d.Intensity = 2.4f;
			}
			else if (e.Kind == "bees")
			{
				d.Shape = GB::ParticleShape::Sphere;
				d.Radius = 1.1f;
				d.Speed = { 0.4f, 1.3f };
				d.Lifetime = { 1.6f, 3.4f };
				alive(2.5f);
				d.Drag = 0.4f;
				d.TurbulenceStrength = 7.0f;
				d.TurbulenceFrequency = 1.4f;
				d.TurbulenceSpeed = 1.6f;
				d.StartSize = { 0.006f, 0.009f };
				d.StartColor = { 0.10f, 0.06f, 0.015f, 1.0f };
				d.EndColor = d.StartColor;
				d.Blend = GB::ParticleBlend::Alpha;
			}
			else   // smoke
			{
				d.Shape = GB::ParticleShape::Cone;
				d.Radius = 0.07f * e.Size;
				d.ConeAngleDegrees = 9.0f;
				d.Speed = { 0.45f, 0.8f };
				d.Lifetime = { 5.0f, 8.0f };
				alive(6.5f);
				d.GravityScale = -0.012f;
				d.Drag = 0.25f;
				d.Wind = wind * 0.16f;
				d.TurbulenceStrength = 0.22f;
				d.StartSize = glm::vec2(0.13f, 0.2f) * e.Size;
				d.EndSizeScale = 6.0f;
				d.AngularVelocityDegrees = { -14.0f, 14.0f };
				d.StartColor = { 0.56f, 0.57f, 0.60f, 0.34f };
				d.EndColor = { 0.66f, 0.68f, 0.72f, 0.0f };
				d.FadeInFraction = 0.08f;
				d.Blend = GB::ParticleBlend::Alpha;
				d.Sprite = GB::ParticleSprite::Smoke;
				d.SoftDistance = 0.25f;
			}
			return d;
		}

		void InScene(GB::Scene& scene, GB::ParticleSystem* system, bool there)
		{
			const auto it = std::find(scene.Particles.begin(), scene.Particles.end(), system);
			if (there && it == scene.Particles.end()) scene.Particles.push_back(system);
			if (!there && it != scene.Particles.end()) scene.Particles.erase(it);
		}

		std::unique_ptr<GB::Texture2D> Picture(const std::string& path)
		{
			const auto image = std::filesystem::exists(path) ? GB::Image::Load(path, false) : GB::Image{};
			return image.IsValid() ? std::make_unique<GB::Texture2D>(image, GB::TextureEncoding::SRGB, GB::TextureUse::Picture) : nullptr;
		}
	}

	void DrawGull(GB::VisualCache& visuals, GB::Scene& scene, const glm::mat4& at, float flap)
	{
		constexpr float reach = 260.0f;
		visuals.AddModel("real_gull_body", 1.0f, 0, at, scene, reach);
		// gliding it holds a flat M: the arm up, the hand a little down; the hand bends more as the wing comes up
		const float arm = 0.20f + 0.62f * flap, hand = -0.30f - 0.34f * std::max(flap, 0.0f) + 0.16f * std::min(flap, 0.0f);
		for (const float side : { 1.0f, -1.0f })
		{
			const glm::mat4 in = glm::rotate(glm::translate(at, glm::vec3(0.045f * side, 0.03f, 0.055f)), side * arm, glm::vec3(0, 0, 1));
			visuals.AddModel(side > 0.0f ? "real_gull_arm" : "real_gull_arm_left", 1.0f, 0, in, scene, reach);
			visuals.AddModel(side > 0.0f ? "real_gull_hand" : "real_gull_hand_left", 1.0f, 0, glm::rotate(glm::translate(in, glm::vec3(kWrist * side, 0.0f, 0.0f)), side * hand, glm::vec3(0, 0, 1)), scene, reach);
		}
	}

	float LifeView::Random()
	{
		m_Rng ^= m_Rng << 13;
		m_Rng ^= m_Rng >> 17;
		m_Rng ^= m_Rng << 5;
		return static_cast<float>(m_Rng & 0xFFFFFF) / static_cast<float>(0x1000000);
	}

	void LifeView::Init(const LookLife& life, const std::string& textures, const glm::vec3& wind, const std::function<float(float, float)>& ground)
	{
		m_Life = life;
		m_Ground = ground;
		m_Bits = Picture(textures + "bits.png");
		m_Spray = Picture(textures + "spray.png");
		for (const LookLife::Lizard& l : life.Lizards) m_Lizards.push_back({ l });
		m_Out.resize(life.Schools.size());
		m_Splash = std::make_unique<GB::ParticleSystem>(SprayDesc(m_Spray.get(), 1.0f, 401u));
		uint32_t seed = 410;
		for (const LookLife::Effect& e : life.Effects)
		{
			const bool zone = e.At.empty();
			if (e.Kind == "spray" || e.Kind == "smoke")
			{
				// one system a place: spray for all its rocks, smoke one a chimney
				for (size_t i = 0; i < (e.Kind == "smoke" ? e.At.size() : size_t{ 1 }); ++i)
				{
					Place p;
					p.Def = e;
					if (e.Kind == "smoke") p.Def.At = { e.At[i] };
					p.System = std::make_unique<GB::ParticleSystem>(DescOf(e, m_Bits.get(), m_Spray.get(), wind, seed++));
					p.System->SetPosition(p.Def.At[0]);
					for (size_t k = 0; k < p.Def.At.size(); ++k) p.Next.push_back(6.0f * Random());
					m_Places.push_back(std::move(p));
				}
				continue;
			}
			Place p;
			p.Def = e;
			p.Zone = zone;
			p.System = std::make_unique<GB::ParticleSystem>(DescOf(e, m_Bits.get(), m_Spray.get(), wind, seed++));
			if (!zone) p.System->SetPosition(e.At[0]);
			m_Places.push_back(std::move(p));
		}
	}

	void LifeView::Update(GB::Scene& scene, const glm::vec3& eye, float time, float dt, bool walker, const std::function<bool(const std::string&)>& built, float hour)
	{
		m_Gulls = HoursShare(hour, m_Life.GullHours);
		m_Small = HoursShare(hour, m_Life.SmallHours);
		m_Eye = eye;
		m_Time = time;
		const glm::vec2 plan = WorldToPlan(eye.x, eye.z);
		for (Place& p : m_Places)
		{
			const LookLife::Effect& e = p.Def;
			float far = 1e9f;
			if (p.Zone) far = glm::length(glm::max(glm::max(glm::vec2(e.Box) - plan, plan - glm::vec2(e.Box.z, e.Box.w)), glm::vec2(0.0f)));
			else for (const glm::vec3& at : e.At) far = std::min(far, glm::length(at - eye));
			const float about = HoursShare(hour, e.Hours);
			if (p.Rate <= 0.0f) p.Rate = p.System->Desc.Rate;
			p.System->Desc.Rate = p.Rate * about;   // (the last of them live out their time)
			const bool on = far < e.Reach && (about > 0.0f || (p.On && p.System->GetAliveCount() > 0)) && (e.Needs.empty() || built(e.Needs)) && (e.Until.empty() || !built(e.Until));
			if (p.Zone && on)
			{
				const glm::vec2 near = PlanToWorld(glm::clamp(plan, glm::vec2(e.Box), glm::vec2(e.Box.z, e.Box.w)));
				const float up = e.Kind == "leaves" ? 6.0f : e.Kind == "fireflies" ? 1.1f : 2.2f;
				p.System->SetPosition({ near.x, m_Ground(near.x, near.y) + up, near.y });
			}
			if (on && !p.On && e.Kind != "spray")   // (it was going on already)
			{
				p.System->Reset();
				for (int i = 0; i < 50; ++i) p.System->Update(0.2f);
			}
			if (on != p.On) { p.On = on; InScene(scene, p.System.get(), on); }
			if (!on) continue;
			if (e.Kind == "spray")
				for (size_t i = 0; i < p.Next.size(); ++i)
					if ((p.Next[i] -= dt) < 0.0f)   // a wave breaks on this rock
					{
						const float big = 0.5f + Random();
						p.Next[i] = 3.5f + 5.0f * Random();
						p.System->EmitAt(e.At[i] + glm::vec3(0.9f * (Random() - 0.5f), 0.0f, 0.9f * (Random() - 0.5f)), static_cast<uint32_t>(e.Count * big));
					}
			p.System->Update(dt);
		}

		// the dolphins through the surface
		bool splash = m_Splash->GetAliveCount() > 0;
		std::vector<GB::FishPose> poses;
		for (size_t s = 0; s < m_Life.Schools.size(); ++s)
		{
			const GB::FishSchool& school = m_Life.Schools[s];
			if (school.Kind != GB::FishKind::Dolphin) continue;
			poses.clear();
			GB::PoseSchool(school, time, poses);
			std::vector<bool>& out = m_Out[s];
			const bool first = out.size() != poses.size();
			if (first) out.assign(poses.size(), false);
			for (size_t i = 0; i < poses.size(); ++i)
			{
				const bool up = poses[i].Position.y > school.Surface;
				if (up != out[i] && !first) { m_Splash->EmitAt({ poses[i].Position.x, school.Surface, poses[i].Position.z }, up ? 9u : 16u); splash = true; }
				out[i] = up;
			}
		}
		if (splash) m_Splash->Update(dt);
		InScene(scene, m_Splash.get(), splash);

		for (Lizard& l : m_Lizards)
		{
			const float whole = glm::length(l.Def.Hide - l.Def.At), far = glm::length(glm::vec2(eye.x, eye.z) - l.Def.At);
			if (l.Fled)
			{
				l.Gone += dt;
				// in darts: off, a stop, off again
				if (std::fmod(l.Gone, 0.62f) < 0.42f) l.Run = std::min(l.Run + 2.1f * dt, whole);
				if (l.Gone > 40.0f && far > 12.0f && m_Small > 0.5f) { l.Fled = false; l.Run = 0.0f; }
			}
			else if ((walker && far < 2.6f) || m_Small < 0.5f) { l.Fled = true; l.Gone = 0.0f; }
		}
	}

	void LifeView::Draw(GB::VisualCache& visuals, GB::Scene& scene) const
	{
		constexpr float right = glm::half_pi<float>();   // (the engine's poses look along +x, these models along +z)
		std::vector<GB::BirdPose> birds;
		for (const GB::BirdFlock& f : m_Life.Flocks)
		{
			if (glm::length(f.Centre - glm::vec2(m_Eye.x, m_Eye.z)) > 270.0f + f.Radius) continue;
			if (m_Gulls <= 0.0f) continue;   // (they sleep on the sea)
			birds.clear();
			GB::PoseFlock(f, m_Time, birds);
			const float off = 1.0f - m_Gulls;
			const glm::vec2 out = 320.0f * off * off * glm::normalize(f.Centre + glm::vec2(0.0f, 75.0f) + glm::vec2(1e-3f));   // (from the island's middle)
			for (GB::BirdPose& b : birds) b.Position += glm::vec3(out.x, 6.0f * off, out.y);
			for (const GB::BirdPose& b : birds) DrawGull(visuals, scene, Turned(b.Position, b.Yaw + right, 0.05f, b.Bank), b.Flap);
		}

		std::vector<GB::FishPose> fish;
		for (const GB::FishSchool& s : m_Life.Schools)
		{
			const bool dolphin = s.Kind == GB::FishKind::Dolphin;
			const float reach = dolphin ? 300.0f : 40.0f;
			if (glm::length(s.Home - glm::vec2(m_Eye.x, m_Eye.z)) > reach + s.Radius) continue;
			fish.clear();
			GB::PoseSchool(s, m_Time, fish);
			const float scale = s.Length / (dolphin ? 2.1f : 0.36f), hinge = dolphin ? kDolphinTail : kBassTail;
			for (const GB::FishPose& p : fish)
			{
				const glm::mat4 at = glm::scale(Turned(p.Position, p.Yaw + right, p.Pitch), glm::vec3(scale));
				visuals.AddModel(dolphin ? "real_dolphin" : "real_bass", 1.0f, 0, at, scene, reach);
				// a fish beats its tail from side to side, a dolphin up and down
				const glm::mat4 tail = glm::rotate(glm::translate(at, glm::vec3(0.0f, 0.0f, hinge)), (dolphin ? 0.24f : 0.42f) * p.Beat, dolphin ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0));
				visuals.AddModel(dolphin ? "real_dolphin_tail" : "real_bass_tail", 1.0f, 0, tail, scene, reach);
			}
		}

		int seed = 0;
		for (const LookLife::Flutter& f : m_Life.Butterflies)
		{
			seed += 17;
			if (m_Small <= 0.02f) continue;
			if (glm::length(f.At - glm::vec2(m_Eye.x, m_Eye.z)) > 26.0f + f.Radius) continue;
			for (int i = 0; i < f.Count; ++i)
			{
				const float h = 2.399f * static_cast<float>(seed + i * 5);
				const auto way = [&](float t)
				{
					const glm::vec2 xz = f.At + f.Radius * 0.6f * glm::vec2(std::sin(0.43f * t + h) + 0.5f * std::sin(1.31f * t + 2.0f * h), std::cos(0.37f * t + 1.7f * h) + 0.5f * std::sin(1.13f * t + h));
					return glm::vec3(xz.x, 0.75f + 0.3f * std::sin(0.61f * t + h) + 0.09f * std::sin(5.3f * t + 3.0f * h), xz.y);
				};
				glm::vec3 at = way(m_Time);
				const glm::vec3 next = way(m_Time + 0.08f);
				at.y = m_Ground(at.x, at.z) + at.y * (0.15f + 0.85f * m_Small);
				const float beat = std::sin(m_Time * (f.Kind == 0 ? 38.0f : 52.0f) + h), glide = std::clamp(1.6f * std::sin(0.9f * m_Time + 2.0f * h) + 0.9f, 0.0f, 1.0f);
				const float open = 0.45f + 0.80f * beat * glide;
				const float size = (f.Kind == 0 ? 0.046f : 0.031f) * std::min(4.0f * m_Small, 1.0f);
				const glm::mat4 body = glm::scale(Turned(at, std::atan2(next.x - at.x, next.z - at.z), 0.25f), glm::vec3(size));
				const std::string model = "real_butterfly_" + std::to_string(f.Kind);
				visuals.AddModel(model, 1.0f, 0, glm::rotate(body, open, glm::vec3(0, 0, 1)), scene, 26.0f);
				visuals.AddModel(model + "_left", 1.0f, 0, glm::rotate(body, -open, glm::vec3(0, 0, 1)), scene, 26.0f);
			}
		}

		for (const Lizard& l : m_Lizards)
		{
			const glm::vec2 way = l.Def.Hide - l.Def.At;
			const float whole = glm::length(way);
			if (l.Run >= whole) continue;   // in its hole
			const glm::vec2 xz = l.Def.At + way * (l.Run / whole);
			const float wriggle = l.Fled ? 0.22f * std::sin(l.Run * 60.0f) : 0.0f;
			// it lies along the ground, a finger over it: the ground drawn is a little coarser than the one asked
			const glm::vec2 on = way / whole, side(on.y, -on.x);
			const auto slope = [&](glm::vec2 d) { return std::atan((m_Ground(xz.x + 0.1f * d.x, xz.y + 0.1f * d.y) - m_Ground(xz.x - 0.1f * d.x, xz.y - 0.1f * d.y)) / 0.2f); };
			const bool flat = l.Def.Lift > 0.0f;   // (on a floor laid over it)
			visuals.AddModel("real_lizard", 1.0f, 0, Turned({ xz.x, m_Ground(xz.x, xz.y) + (flat ? l.Def.Lift : 0.028f), xz.y }, std::atan2(way.x, way.y) + wriggle, flat ? 0.0f : slope(on), flat ? 0.0f : slope(side)), scene, 18.0f);
		}

		for (const LookLife::Sail& s : m_Life.Sails)
		{
			float yaw = 0.0f;
			const glm::vec2 at = SailAt(s, m_Time, yaw);
			const float t = m_Time + 40.0f * s.Start;
			visuals.AddModel("real_llaut_sail", 1.0f, 0, Turned({ at.x, 0.05f * std::sin(1.3f * t), at.y }, yaw, 0.025f * std::sin(1.1f * t), 0.09f + 0.03f * std::sin(0.8f * t)), scene);
		}
	}
}
