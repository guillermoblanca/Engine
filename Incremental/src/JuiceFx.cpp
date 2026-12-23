#include "JuiceFx.h"
#include "GB/Renderer/Scene.h"
#include <algorithm>
#include <cmath>

namespace GB::Incremental
{
	namespace
	{
		// a palette colour (sRGB hex) in linear RGB, times `light` (the particles are unlit: the midday sun is about this on a lit face)
		glm::vec3 Lin(uint32_t hex, float light = 1.0f)
		{
			const auto c = [](uint32_t v) { return std::pow(static_cast<float>(v & 0xFF) / 255.0f, 2.2f); };
			return glm::vec3(c(hex >> 16), c(hex >> 8), c(hex)) * light;
		}

		constexpr uint32_t kPineTrunk = 0x7A5230, kLightWood = 0xC89B62, kPineGreen = 0x3E6B3A, kOlive = 0x7D8C4F, kLimestone = 0xD8CDB4,
			kSand = 0xEFE3C2, kFlint = 0x5E6E80, kGold = 0xD9A83C, kFire = 0xFF8A3C;

		GB::ParticleEmitterDesc Piece(const glm::vec3& colour, glm::vec2 size, glm::vec2 life, uint32_t seed)
		{
			GB::ParticleEmitterDesc d;
			d.Shape = GB::ParticleShape::Point;
			d.Rate = 0.0f;
			d.MaxParticles = 1500;
			d.Lifetime = life;
			d.Gravity = { 0.0f, -9.81f, 0.0f };
			d.GravityScale = 1.0f;
			d.Drag = 0.6f;
			d.StartSize = size;
			d.EndSizeScale = 0.8f;
			d.AngularVelocityDegrees = { -720.0f, 720.0f };
			d.StartColor = glm::vec4(colour, 1.0f);
			d.EndColor = glm::vec4(colour, 0.0f);
			d.FadeInFraction = 0.0f;
			d.Blend = GB::ParticleBlend::Alpha;
			d.Sprite = GB::ParticleSprite::Chunk;
			d.CollideGround = true;
			d.Bounce = 0.3f;
			d.BounceFriction = 0.5f;
			d.Seed = seed;
			return d;
		}
	}

	float JuiceFx::Random()
	{
		m_Rng ^= m_Rng << 13;
		m_Rng ^= m_Rng >> 17;
		m_Rng ^= m_Rng << 5;
		return static_cast<float>(m_Rng & 0xFFFFFF) / static_cast<float>(0x1000000);
	}

	void JuiceFx::Init(std::function<float(float, float)> ground)
	{
		std::array<GB::ParticleEmitterDesc, Count> d;
		d[Splinter] = Piece(Lin(kLightWood, 0.95f), { 0.018f, 0.035f }, { 0.7f, 1.2f }, 11);
		d[Splinter].Stretch = 0.05f;   // long thin splinters while they fly
		d[Bark] = Piece(Lin(kPineTrunk, 1.1f), { 0.025f, 0.05f }, { 0.7f, 1.2f }, 12);
		d[Leaf] = Piece(Lin(kPineGreen, 1.1f), { 0.03f, 0.06f }, { 1.3f, 2.3f }, 13);
		d[Leaf].GravityScale = 0.16f;
		d[Leaf].Drag = 1.6f;
		d[Leaf].TurbulenceStrength = 1.6f;
		d[Leaf].TurbulenceFrequency = 0.8f;
		d[Leaf].AngularVelocityDegrees = { -300.0f, 300.0f };
		d[Leaf].Bounce = 0.0f;
		d[LeafOlive] = d[Leaf];
		d[LeafOlive].StartColor = glm::vec4(Lin(kOlive, 1.05f), 1.0f);
		d[LeafOlive].EndColor = glm::vec4(Lin(kOlive, 1.05f), 0.0f);
		d[LeafOlive].Seed = 14;
		d[Shard] = Piece(Lin(kLimestone, 0.9f), { 0.025f, 0.06f }, { 0.7f, 1.2f }, 15);
		d[ShardDark] = Piece(Lin(kFlint, 1.1f), { 0.025f, 0.05f }, { 0.7f, 1.2f }, 16);

		// dust: soft puffs that spread and fade (the engine's foot dust, larger and paler)
		d[Dust] = GB::ParticlePresets::FootDust(Lin(kSand, 0.9f));
		d[Dust].MaxParticles = 1200;
		d[Dust].Shape = GB::ParticleShape::Point;
		d[Dust].Lifetime = { 0.8f, 1.6f };
		d[Dust].StartSize = { 0.12f, 0.3f };
		d[Dust].EndSizeScale = 2.8f;
		d[Dust].Drag = 2.6f;
		d[Dust].TurbulenceStrength = 0.5f;
		d[Dust].StartColor.a = 0.42f;
		d[Dust].Seed = 17;

		// sparks of a critical: short bright streaks (additive: they glow)
		GB::ParticleEmitterDesc& sp = d[Spark];
		sp = GB::ParticleEmitterDesc{};
		sp.Shape = GB::ParticleShape::Point;
		sp.Rate = 0.0f;
		sp.MaxParticles = 800;
		sp.Lifetime = { 0.18f, 0.38f };
		sp.Gravity = { 0.0f, -9.81f, 0.0f };
		sp.GravityScale = 0.5f;
		sp.Drag = 2.5f;
		sp.StartSize = { 0.025f, 0.05f };
		sp.EndSizeScale = 0.4f;
		sp.StartColor = glm::vec4(Lin(kFire), 1.0f);
		sp.EndColor = glm::vec4(Lin(kGold), 0.0f);
		sp.Intensity = 2.6f;
		sp.FadeInFraction = 0.0f;
		sp.Stretch = 0.035f;
		sp.Blend = GB::ParticleBlend::Additive;
		sp.Sprite = GB::ParticleSprite::Spark;
		sp.Seed = 18;

		// gold: the coins of a sale and a golden strike (they arc up and fall back, glinting)
		// (solid, alpha blended: additive gold vanished against the white sand of the box)
		d[Gold] = Piece(Lin(kGold, 1.25f), { 0.06f, 0.1f }, { 0.8f, 1.2f }, 19);
		d[Gold].GravityScale = 0.9f;
		d[Gold].Bounce = 0.35f;

		// the motes of a work built: gold specks rising slowly
		d[Mote] = d[Gold];
		d[Mote].CollideGround = false;
		d[Mote].GravityScale = -0.12f;
		d[Mote].Drag = 1.4f;
		d[Mote].Lifetime = { 1.0f, 1.8f };
		d[Mote].StartSize = { 0.08f, 0.16f };
		d[Mote].Blend = GB::ParticleBlend::Additive;   // they glow
		d[Mote].Sprite = GB::ParticleSprite::SoftCircle;
		d[Mote].Intensity = 2.2f;
		d[Mote].TurbulenceStrength = 0.8f;
		d[Mote].Seed = 20;

		for (int i = 0; i < Count; ++i)
		{
			d[static_cast<size_t>(i)].GroundHeightFn = ground;
			m_Systems[static_cast<size_t>(i)] = std::make_unique<GB::ParticleSystem>(d[static_cast<size_t>(i)]);
		}
	}

	void JuiceFx::Dress(const GB::Texture2D* bits)
	{
		if (!bits) return;
		const auto dress = [&](Sys s, uint32_t row, glm::vec2 size, float light)
		{
			GB::ParticleEmitterDesc& d = m_Systems[static_cast<size_t>(s)]->Desc;
			d.Sprite = GB::ParticleSprite::Custom;
			d.CustomTexture = bits;
			d.SheetColumns = d.SheetRows = 4;
			d.SheetPick = { 4 * row, 4 };
			d.StartSize = size;
			d.Stretch = 0.0f;   // (they tumble instead)
			d.StartColor = glm::vec4(glm::vec3(d.StartColor) * light, d.StartColor.a);
			d.EndColor = glm::vec4(glm::vec3(d.EndColor) * light, d.EndColor.a);
		};
		dress(Splinter, 0, { 0.035f, 0.085f }, 1.3f);
		dress(Bark, 1, { 0.025f, 0.06f }, 1.4f);
		dress(Shard, 2, { 0.02f, 0.065f }, 1.25f);
		dress(ShardDark, 2, { 0.02f, 0.05f }, 1.3f);
		dress(Leaf, 3, { 0.03f, 0.055f }, 1.3f);
		dress(LeafOlive, 3, { 0.03f, 0.055f }, 1.3f);
	}

	void JuiceFx::AddToScene(GB::Scene& scene) const
	{
		for (const auto& s : m_Systems)
			if (s) scene.Particles.push_back(s.get());
	}

	void JuiceFx::Update(float dt)
	{
		for (const auto& s : m_Systems)
			if (s) s->Update(dt);
	}

	size_t JuiceFx::Live() const
	{
		size_t n = 0;
		for (const auto& s : m_Systems)
			if (s) n += s->GetAliveCount();
		return n;
	}

	void JuiceFx::Emit(Sys s, const glm::vec3& at, const glm::vec3& direction, float cone, glm::vec2 speed, int count)
	{
		GB::ParticleSystem* p = m_Systems[static_cast<size_t>(s)].get();
		if (!p || count <= 0) return;
		p->Desc.Direction = direction;
		p->Desc.ConeAngleDegrees = cone;
		p->Desc.Speed = speed;
		p->EmitAt(at, static_cast<uint32_t>(count));
	}

	void JuiceFx::Strike(const glm::vec3& at, const glm::vec3& toward, const std::string& material, int level)
	{
		const glm::vec3 up(0.0f, 1.0f, 0.0f);
		const glm::vec3 out = glm::normalize(toward * 0.75f + up * 0.65f);
		const float k = level == 0 ? 1.0f : level == 1 ? 2.2f : 3.0f;   // a critical throws twice as much, a fortune more
		const glm::vec2 speed = level == 0 ? glm::vec2(1.8f, 4.0f) : glm::vec2(2.4f, 5.5f);
		if (material == "wood")
		{
			Emit(Splinter, at, out, 50.0f, speed, static_cast<int>(8 * k));
			Emit(Bark, at, out, 60.0f, speed * 0.85f, static_cast<int>(4 * k));
			Emit(Leaf, at, out, 70.0f, { 0.8f, 2.0f }, static_cast<int>(2 * k));
			Emit(Dust, at, toward, 60.0f, { 0.2f, 0.8f }, static_cast<int>(1 * k));
		}
		else
		{
			Emit(Shard, at, out, 55.0f, speed, static_cast<int>(8 * k));
			Emit(ShardDark, at, out, 60.0f, speed * 0.9f, static_cast<int>(3 * k));
			Emit(Dust, at, out, 70.0f, { 0.3f, 1.1f }, static_cast<int>(3 * k));
		}
		if (level >= 1) Emit(Spark, at, toward, 75.0f, { 3.0f, 7.0f }, level == 1 ? 18 : 26);
		if (level >= 2) Emit(Gold, at, out, 55.0f, { 3.0f, 6.0f }, 14);
	}

	void JuiceFx::Needles(const glm::vec3& crown, float radius, int count)
	{
		for (int i = 0; i < count; ++i)
		{
			const float a = 6.2831853f * Random(), r = radius * std::sqrt(Random());
			const glm::vec3 at = crown + glm::vec3(r * std::cos(a), -radius * Random(), r * std::sin(a));
			Emit(i % 3 == 0 ? LeafOlive : Leaf, at, { 0.0f, -1.0f, 0.0f }, 80.0f, { 0.2f, 0.9f }, 1);
		}
	}

	void JuiceFx::Sparks(const glm::vec3& at, const glm::vec3& way, int count) { Emit(Spark, at, glm::normalize(way + glm::vec3(0.0f, 0.35f, 0.0f)), 24.0f, { 1.5f, 4.5f }, count); }

	void JuiceFx::RockBreak(const glm::vec3& at)
	{
		const glm::vec3 up(0.0f, 1.0f, 0.0f);
		Emit(Shard, at, up, 80.0f, { 2.5f, 6.0f }, 40);
		Emit(ShardDark, at, up, 85.0f, { 2.0f, 5.0f }, 16);
		for (int i = 0; i < 8; ++i)
		{
			const float a = 6.2831853f * static_cast<float>(i) / 8.0f;
			Emit(Dust, at + glm::vec3(0.4f * std::cos(a), -0.2f, 0.4f * std::sin(a)), glm::vec3(std::cos(a), 0.6f, std::sin(a)), 30.0f, { 0.6f, 1.6f }, 2);
		}
	}

	void JuiceFx::TreeLands(const glm::vec3& base, const glm::vec3& fall, float length)
	{
		const glm::vec3 up(0.0f, 1.0f, 0.0f), side = glm::normalize(glm::cross(up, fall));
		// dust along the trunk, thrown out to both sides
		for (int i = 1; i <= 7; ++i)
		{
			const glm::vec3 at = base + fall * (length * static_cast<float>(i) / 7.5f) + up * 0.15f;
			Emit(Dust, at, glm::normalize(side + up * 0.5f), 40.0f, { 0.8f, 2.4f }, 5);
			Emit(Dust, at, glm::normalize(-side + up * 0.5f), 40.0f, { 0.8f, 2.4f }, 5);
		}
		// needles from the crown, bursting up and drifting down
		const glm::vec3 crown = base + fall * (length * 0.72f) + up * 0.6f;
		for (int i = 0; i < 4; ++i)
		{
			const glm::vec3 at = crown + fall * (0.6f * static_cast<float>(i) - 0.9f);
			Emit(Leaf, at, up, 70.0f, { 1.5f, 3.5f }, 9);
			Emit(LeafOlive, at, up, 70.0f, { 1.2f, 3.0f }, 4);
		}
		Emit(Bark, base + fall * (length * 0.4f) + up * 0.2f, up, 60.0f, { 1.5f, 3.0f }, 8);
	}

	void JuiceFx::LogsAppear(const glm::vec3& at)
	{
		Emit(Dust, at + glm::vec3(0.0f, 0.1f, 0.0f), { 0.0f, 1.0f, 0.0f }, 80.0f, { 0.3f, 0.9f }, 4);
	}

	void JuiceFx::Coins(const glm::vec3& at, int amount)
	{
		const int n = std::clamp(8 + static_cast<int>(4.0f * std::log10(1.0f + static_cast<float>(std::max(amount, 0)))), 8, 40);
		Emit(Gold, at, { 0.0f, 1.0f, 0.0f }, 35.0f, { 2.5f, 4.8f }, n);
		Emit(Spark, at, { 0.0f, 1.0f, 0.0f }, 50.0f, { 2.0f, 4.5f }, n / 2);
	}

	void JuiceFx::Built(const glm::vec3& centre, float radius, float height)
	{
		const glm::vec3 up(0.0f, 1.0f, 0.0f);
		for (int i = 0; i < 28; ++i)
		{
			const float a = 6.2831853f * static_cast<float>(i) / 28.0f;
			const glm::vec3 at = centre + glm::vec3(radius * std::cos(a), height * Random(), radius * std::sin(a));
			Emit(Mote, at, up, 30.0f, { 0.5f, 1.6f }, 2);
		}
		for (int i = 0; i < 10; ++i)
		{
			const float a = 6.2831853f * static_cast<float>(i) / 10.0f;
			const glm::vec3 dir(std::cos(a), 0.3f, std::sin(a));
			Emit(Dust, centre + glm::vec3(radius * std::cos(a), 0.1f, radius * std::sin(a)), dir, 25.0f, { 0.6f, 1.5f }, 2);
		}
	}
}
