#include "Sfx.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace GB::Incremental::Sfx
{
	namespace
	{
		constexpr int kRate = 44100;
		constexpr float kTwoPi = 6.28318531f;

		struct Rng
		{
			uint32_t State;
			float Next()   // [-1, 1)
			{
				State ^= State << 13;
				State ^= State >> 17;
				State ^= State << 5;
				return static_cast<float>(State & 0xFFFFFF) / static_cast<float>(0x800000) - 1.0f;
			}
			float Unit() { return 0.5f * (Next() + 1.0f); }   // [0, 1)
		};

		// A band-pass biquad (RBJ, constant 0 dB peak gain).
		struct BandPass
		{
			float B0 = 0, B2 = 0, A1 = 0, A2 = 0, X1 = 0, X2 = 0, Y1 = 0, Y2 = 0;
			BandPass(float frequency, float q)
			{
				const float w = kTwoPi * frequency / static_cast<float>(kRate), alpha = std::sin(w) / (2.0f * q), a0 = 1.0f + alpha;
				B0 = alpha / a0;
				B2 = -alpha / a0;
				A1 = -2.0f * std::cos(w) / a0;
				A2 = (1.0f - alpha) / a0;
			}
			float Step(float x)
			{
				const float y = B0 * x + B2 * X2 - A1 * Y1 - A2 * Y2;
				X2 = X1;
				X1 = x;
				Y2 = Y1;
				Y1 = y;
				return y;
			}
		};

		struct LowPass
		{
			float K, Y = 0.0f;
			explicit LowPass(float cutoff) : K(1.0f - std::exp(-kTwoPi * cutoff / static_cast<float>(kRate))) {}
			float Step(float x) { return Y += K * (x - Y); }
		};

		std::vector<float> Buffer(float seconds) { return std::vector<float>(static_cast<size_t>(seconds * kRate), 0.0f); }
		float TimeOf(size_t i) { return static_cast<float>(i) / static_cast<float>(kRate); }

		// A decaying sine (a mode of a struck body) added from `start` seconds: amplitude, frequency, decay time constant, a pitch glide (the
		// frequency times (1 + glide * e^-t/0.03): a knock starts a little sharp).
		void Mode(std::vector<float>& out, float start, float amplitude, float frequency, float tau, float glide = 0.0f)
		{
			float phase = 0.0f;
			for (size_t i = static_cast<size_t>(start * kRate); i < out.size(); ++i)
			{
				const float t = TimeOf(i) - start;
				const float env = std::exp(-t / tau) * std::min(1.0f, t * 2000.0f);   // a 0.5 ms attack: no click
				if (env < 1e-4f && t > 0.01f) break;
				phase += kTwoPi * frequency * (1.0f + glide * std::exp(-t / 0.03f)) / static_cast<float>(kRate);
				out[i] += amplitude * env * std::sin(phase);
			}
		}

		// Filtered noise added from `start`: amplitude, decay, band centre and Q (q 0: low-passed at `frequency` instead).
		void Noise(std::vector<float>& out, Rng& rng, float start, float amplitude, float tau, float frequency, float q, float attack = 0.0005f)
		{
			BandPass bp(frequency, std::max(q, 0.1f));
			LowPass lp(frequency);
			for (size_t i = static_cast<size_t>(start * kRate); i < out.size(); ++i)
			{
				const float t = TimeOf(i) - start;
				const float env = std::exp(-t / tau) * std::min(1.0f, t / attack);
				if (env < 1e-4f && t > attack) break;
				const float n = rng.Next();
				out[i] += amplitude * env * (q > 0.0f ? bp.Step(n) * 2.0f : lp.Step(n));
			}
		}

		std::shared_ptr<const GB::AudioClip> Finish(std::vector<float> samples, float peak)
		{
			// a short fade at the end (no click when a clip is cut) and the level
			const size_t fade = std::min<size_t>(samples.size(), kRate / 100);
			for (size_t k = 0; k < fade; ++k) samples[samples.size() - 1 - k] *= static_cast<float>(k) / static_cast<float>(fade);
			auto clip = std::make_shared<GB::AudioClip>(std::move(samples), kRate);
			clip->Normalize(peak);
			return clip;
		}

		// The strike on wood: a hollow knock (two body modes that start a touch sharp), the axe's bite (a band of noise) and a low thump.
		std::vector<float> WoodKnock(uint32_t seed)
		{
			Rng rng{ seed };
			std::vector<float> s = Buffer(0.28f);
			Mode(s, 0.0f, 0.8f, 185.0f, 0.055f, 0.25f);
			Mode(s, 0.0f, 0.45f, 410.0f, 0.032f, 0.2f);
			Mode(s, 0.0f, 0.5f, 92.0f, 0.05f);
			Noise(s, rng, 0.0f, 0.9f, 0.012f, 2400.0f, 1.2f);
			Noise(s, rng, 0.0f, 0.25f, 0.06f, 900.0f, 0.8f);
			return s;
		}

		// The strike on stone: a dry clack (a short burst of bright noise) with the stone's inharmonic ring and little body.
		std::vector<float> StoneClack(uint32_t seed)
		{
			Rng rng{ seed };
			std::vector<float> s = Buffer(0.3f);
			Noise(s, rng, 0.0f, 1.0f, 0.018f, 2900.0f, 2.5f);
			Noise(s, rng, 0.0f, 0.4f, 0.006f, 6000.0f, 1.0f);
			Mode(s, 0.0f, 0.28f, 1870.0f, 0.06f);
			Mode(s, 0.0f, 0.2f, 3310.0f, 0.045f);
			Mode(s, 0.0f, 0.14f, 4740.0f, 0.035f);
			Mode(s, 0.0f, 0.35f, 150.0f, 0.03f, 0.3f);
			return s;
		}
	}

	const std::vector<std::string>& Ids()
	{
		static const std::vector<std::string> ids = { "hit_wood", "hit_stone", "crit", "fortune", "tree_creak", "tree_thud", "rock_break", "coins", "buy",
			"built", "pickup", "tick", "ui", "bell", "squeal", "points", "lamp", "whistle", "sweep", "pry", "splash" };
		return ids;
	}

	std::shared_ptr<const GB::AudioClip> Surf()
	{
		constexpr float kWave = 6.5f, kLong = 2.0f * kWave, kJoin = 0.8f;   // (SurfAt's period)
		Rng rng{ 0x6C8E9CF5u };
		std::vector<float> s = Buffer(kLong + kJoin);
		LowPass deep(170.0f), body(900.0f), hiss(5200.0f), cut(1500.0f);
		for (size_t i = 0; i < s.size(); ++i)
		{
			const float t = TimeOf(i), n = rng.Next();
			const bool second = std::fmod(t, kLong) >= kWave;
			const float a = std::fmod(t, kWave), big = second ? 0.78f : 1.0f, at = second ? 2.35f : 2.0f;
			// the swell grows, breaks at `at`, and runs back hissing
			const float swell = a < at ? std::pow(a / at, 3.0f) : std::exp(-(a - at) / 0.9f);
			const float crash = a < at ? std::exp(-(at - a) / 0.16f) : std::exp(-(a - at) / 0.75f);
			const float back = a < at ? 0.0f : std::min((a - at) / 0.8f, 1.0f) * std::exp(-(a - at) / 1.5f);
			const float high = hiss.Step(n), low = cut.Step(n);
			s[i] = big * (3.2f * swell * deep.Step(n) + 1.5f * crash * body.Step(n) + 0.55f * back * (high - low)) + 0.10f * low;
		}
		// the end runs into the start
		const size_t join = static_cast<size_t>(kJoin * static_cast<float>(kRate)), length = s.size() - join;
		for (size_t i = 0; i < join; ++i)
		{
			const float k = static_cast<float>(i) / static_cast<float>(join);
			s[i] = s[i] * k + s[length + i] * (1.0f - k);
		}
		s.resize(length);
		auto clip = std::make_shared<GB::AudioClip>(std::move(s), kRate);   // (no fade at its end: it goes on)
		clip->Normalize(0.8f);
		return clip;
	}

	std::shared_ptr<const GB::AudioClip> Make(const std::string& id)
	{
		if (id == "hit_wood") return Finish(WoodKnock(0x9E3779B9u), 0.9f);
		if (id == "hit_stone") return Finish(StoneClack(0x85EBCA6Bu), 0.85f);
		if (id == "crit")
		{
			// played over the strike: a bright bell-like ring (inharmonic partials) with a short swish before it
			Rng rng{ 0xC2B2AE35u };
			std::vector<float> s = Buffer(0.6f);
			Noise(s, rng, 0.0f, 0.35f, 0.03f, 5200.0f, 1.5f, 0.012f);
			Mode(s, 0.0f, 0.6f, 1568.0f, 0.2f);
			Mode(s, 0.0f, 0.38f, 1568.0f * 2.76f, 0.11f);
			Mode(s, 0.0f, 0.22f, 1568.0f * 5.4f, 0.06f);
			Mode(s, 0.0f, 0.3f, 2093.0f, 0.16f);
			return Finish(std::move(s), 0.7f);
		}
		if (id == "fortune")
		{
			// fortune and golden: a rising sparkle of four bells
			std::vector<float> s = Buffer(0.9f);
			const float notes[] = { 1047.0f, 1319.0f, 1568.0f, 2093.0f };
			for (int k = 0; k < 4; ++k)
			{
				Mode(s, 0.06f * static_cast<float>(k), 0.5f, notes[k], 0.22f);
				Mode(s, 0.06f * static_cast<float>(k), 0.18f, notes[k] * 2.76f, 0.08f);
			}
			return Finish(std::move(s), 0.7f);
		}
		if (id == "tree_creak")
		{
			// the pine giving way: a wooden creak (a train of uneven pulses through the trunk's resonances) that speeds up, then the whoosh of
			// the crown through the air
			Rng rng{ 0x27D4EB2Fu };
			std::vector<float> s = Buffer(1.0f);
			BandPass body1(520.0f, 6.0f), body2(1150.0f, 8.0f);
			float phase = 0.0f;
			for (size_t i = 0; i < s.size(); ++i)
			{
				const float t = TimeOf(i);
				const float rate = 38.0f + 70.0f * t + 12.0f * std::sin(t * 23.0f);   // pulses a second
				phase += rate / static_cast<float>(kRate);
				float pulse = 0.0f;
				if (phase >= 1.0f) { phase -= 1.0f; pulse = 0.6f + 0.4f * rng.Unit(); }
				const float env = std::min(1.0f, t / 0.05f) * (t < 0.55f ? 1.0f : std::exp(-(t - 0.55f) / 0.08f));
				s[i] += env * (body1.Step(pulse) * 2.4f + body2.Step(pulse) * 1.2f);
			}
			// the whoosh: low-passed noise swelling toward the ground
			LowPass lp(700.0f);
			for (size_t i = 0; i < s.size(); ++i)
			{
				const float t = TimeOf(i);
				const float env = t < 0.35f ? 0.0f : std::pow(std::min(1.0f, (t - 0.35f) / 0.6f), 2.0f) * (t > 0.95f ? std::exp(-(t - 0.95f) / 0.02f) : 1.0f);
				s[i] += 0.9f * env * lp.Step(rng.Next());
			}
			return Finish(std::move(s), 0.75f);
		}
		if (id == "tree_thud")
		{
			// the trunk on the ground: a deep thud, the crack of the branches and the rustle of the needles settling
			Rng rng{ 0x165667B1u };
			std::vector<float> s = Buffer(1.1f);
			Mode(s, 0.0f, 1.0f, 52.0f, 0.22f, 0.4f);
			Mode(s, 0.0f, 0.5f, 95.0f, 0.12f, 0.3f);
			Noise(s, rng, 0.0f, 1.2f, 0.09f, 380.0f, 0.0f);
			for (int k = 0; k < 7; ++k)
				Noise(s, rng, 0.01f + 0.035f * static_cast<float>(k) + 0.02f * rng.Unit(), 0.5f * (1.0f - 0.1f * static_cast<float>(k)), 0.012f, 1800.0f + 900.0f * rng.Unit(), 1.5f);
			Noise(s, rng, 0.05f, 0.25f, 0.35f, 4200.0f, 0.7f, 0.06f);
			return Finish(std::move(s), 0.9f);
		}
		if (id == "rock_break")
		{
			// the rock bursting: a heavier clack and a crumble of pieces landing round it
			Rng rng{ 0xD3A2646Cu };
			std::vector<float> s = StoneClack(0xFD7046C5u);
			s.resize(static_cast<size_t>(0.6f * kRate), 0.0f);
			Mode(s, 0.0f, 0.7f, 75.0f, 0.12f, 0.3f);
			Noise(s, rng, 0.0f, 0.9f, 0.08f, 600.0f, 0.0f);
			for (int k = 0; k < 9; ++k)
				Noise(s, rng, 0.06f + 0.045f * static_cast<float>(k) + 0.03f * rng.Unit(), 0.45f * (1.0f - 0.08f * static_cast<float>(k)), 0.01f, 2200.0f + 2600.0f * rng.Unit(), 3.0f);
			return Finish(std::move(s), 0.9f);
		}
		if (id == "coins")
		{
			// a handful of coins: short metallic tings (inharmonic partials), a little apart
			Rng rng{ 0x7F4A7C15u };
			std::vector<float> s = Buffer(0.75f);
			const float at[] = { 0.0f, 0.065f, 0.14f, 0.2f, 0.29f };
			for (int k = 0; k < 5; ++k)
			{
				const float f = 2600.0f + 900.0f * rng.Unit(), a = 0.55f - 0.06f * static_cast<float>(k);
				Mode(s, at[k], a, f, 0.09f);
				Mode(s, at[k], a * 0.6f, f * 1.51f, 0.06f);
				Mode(s, at[k], a * 0.4f, f * 2.37f, 0.035f);
				Noise(s, rng, at[k], a * 0.5f, 0.004f, 7000.0f, 1.0f);
			}
			return Finish(std::move(s), 0.7f);
		}
		if (id == "buy")
		{
			// a purchase: two rising notes (a fifth), soft and round
			std::vector<float> s = Buffer(0.5f);
			Mode(s, 0.0f, 0.6f, 660.0f, 0.12f);
			Mode(s, 0.0f, 0.15f, 1980.0f, 0.05f);
			Mode(s, 0.09f, 0.7f, 990.0f, 0.18f);
			Mode(s, 0.09f, 0.15f, 2970.0f, 0.06f);
			return Finish(std::move(s), 0.65f);
		}
		if (id == "built")
		{
			// a work built: a wooden thud and a marimba arpeggio up (C E G C)
			Rng rng{ 0x94D049BBu };
			std::vector<float> s = WoodKnock(0x2545F491u);
			s.resize(static_cast<size_t>(1.1f * kRate), 0.0f);
			const float notes[] = { 523.0f, 659.0f, 784.0f, 1047.0f };
			for (int k = 0; k < 4; ++k)
			{
				const float at = 0.08f + 0.085f * static_cast<float>(k);
				Mode(s, at, 0.55f, notes[k], k == 3 ? 0.35f : 0.18f);
				Mode(s, at, 0.2f, notes[k] * 4.0f, 0.03f);
			}
			Noise(s, rng, 0.0f, 0.3f, 0.05f, 300.0f, 0.0f);
			return Finish(std::move(s), 0.8f);
		}
		if (id == "pickup")
		{
			// a piece into the load: a short soft pop that rises
			std::vector<float> s = Buffer(0.12f);
			float phase = 0.0f;
			for (size_t i = 0; i < s.size(); ++i)
			{
				const float t = TimeOf(i);
				phase += kTwoPi * (260.0f + 3200.0f * t) / static_cast<float>(kRate);
				s[i] = std::exp(-t / 0.03f) * std::min(1.0f, t * 1500.0f) * std::sin(phase);
			}
			return Finish(std::move(s), 0.6f);
		}
		if (id == "whistle")
		{
			// two fingers in the mouth: a note that leaps up, then a longer one that falls away; a little breath round it
			Rng rng{ 0x3C6EF372u };
			std::vector<float> s = Buffer(1.0f);
			LowPass breath(5200.0f), under(2200.0f);
			float phase = 0.0f;
			for (size_t i = 0; i < s.size(); ++i)
			{
				const float t = TimeOf(i), b = t - 0.27f;
				const float f = t < 0.24f ? 1500.0f + 1300.0f * std::min(t / 0.16f, 1.0f) : 2050.0f + 900.0f * std::exp(-std::pow((b - 0.12f) / 0.13f, 2.0f)) - 500.0f * std::max(b - 0.3f, 0.0f);
				phase += kTwoPi * (f + 14.0f * std::sin(kTwoPi * 6.0f * t)) / static_cast<float>(kRate);
				const float env = t < 0.24f ? std::min(1.0f, t / 0.02f) * std::min(1.0f, (0.24f - t) / 0.03f) : b < 0.0f ? 0.0f : std::min(1.0f, b / 0.025f) * std::exp(-std::max(b - 0.3f, 0.0f) / 0.1f);
				const float n = rng.Next(), high = breath.Step(n), low = under.Step(n);
				s[i] = env * (0.8f * std::sin(phase) + 0.12f * std::sin(2.0f * phase) + 0.25f * (high - low));
			}
			return Finish(std::move(s), 0.6f);
		}
		if (id == "splash")
		{
			// a cork on the water: the drop's blip, falling and closing with a higher one, and the ring of spray
			Rng rng{ 0x51ED270Bu };
			std::vector<float> s = Buffer(0.5f);
			LowPass top(4200.0f), low(900.0f);
			float phase = 0.0f;
			for (size_t i = 0; i < s.size(); ++i)
			{
				const float t = TimeOf(i), b = t - 0.09f;
				const float f = t < 0.09f ? 520.0f - 1900.0f * t : 380.0f + 2600.0f * std::min(b, 0.09f);
				phase += kTwoPi * f / static_cast<float>(kRate);
				const float tone = std::exp(-t / 0.05f) + (b > 0.0f ? 0.8f * std::min(1.0f, b / 0.008f) * std::exp(-b / 0.045f) : 0.0f);
				const float n = rng.Next(), h = top.Step(n), l = low.Step(n);
				s[i] = std::min(1.0f, t / 0.003f) * (0.55f * tone * std::sin(phase) + 1.1f * (h - l) * std::exp(-t / 0.10f));
			}
			return Finish(s, 0.6f);
		}
		if (id == "sweep")
		{
			// a great swing through the air
			Rng rng{ 0xA54FF53Au };
			std::vector<float> s = Buffer(0.5f);
			LowPass deep(420.0f), wide(1700.0f);
			for (size_t i = 0; i < s.size(); ++i)
			{
				const float t = TimeOf(i), env = std::exp(-std::pow((t - 0.19f) / 0.085f, 2.0f)), n = rng.Next();
				s[i] = env * (2.2f * deep.Step(n) + 1.1f * env * wide.Step(n));
			}
			return Finish(std::move(s), 0.75f);
		}
		if (id == "pry")
		{
			// iron levering in the crack: a grinding, then the stone gives
			Rng rng{ 0x510E527Fu };
			std::vector<float> s = Buffer(0.55f);
			for (int k = 0; k < 9; ++k) Noise(s, rng, 0.018f * static_cast<float>(k), 0.2f + 0.05f * static_cast<float>(k), 0.007f, 1500.0f + 260.0f * static_cast<float>(k), 3.0f);
			Mode(s, 0.17f, 0.9f, 118.0f, 0.09f, 0.25f);
			Noise(s, rng, 0.17f, 1.0f, 0.03f, 2600.0f, 0.8f);
			for (int k = 0; k < 5; ++k) Noise(s, rng, 0.24f + 0.05f * static_cast<float>(k), 0.3f, 0.009f, 2400.0f + 1800.0f * rng.Unit(), 3.0f);
			return Finish(std::move(s), 0.85f);
		}
		if (id == "tick")
		{
			// the beat's window opening: a short high click
			std::vector<float> s = Buffer(0.05f);
			Mode(s, 0.0f, 1.0f, 2500.0f, 0.008f);
			return Finish(std::move(s), 0.5f);
		}
		if (id == "ui")
		{
			// a UI click: a short round blip
			std::vector<float> s = Buffer(0.08f);
			Mode(s, 0.0f, 1.0f, 1200.0f, 0.018f);
			Mode(s, 0.0f, 0.3f, 2400.0f, 0.008f);
			return Finish(std::move(s), 0.5f);
		}
		if (id == "bell")
		{
			// the hand bell of a stop, struck twice: a small bronze's partials
			std::vector<float> s = Buffer(1.15f);
			for (int k = 0; k < 2; ++k)
			{
				const float at = 0.28f * static_cast<float>(k);
				Mode(s, at, 0.6f, 880.0f, 0.5f);
				Mode(s, at, 0.42f, 880.0f * 2.01f, 0.32f);
				Mode(s, at, 0.3f, 880.0f * 2.42f, 0.24f);
				Mode(s, at, 0.2f, 880.0f * 5.2f, 0.08f);
				Mode(s, at, 0.2f, 443.0f, 0.6f);
			}
			return Finish(std::move(s), 0.7f);
		}
		if (id == "squeal")
		{
			// iron shoes on iron wheels: a thin uneven squeal in a hiss
			Rng rng{ 0x9E3779B1u };
			std::vector<float> s = Buffer(0.42f);
			BandPass a(2650.0f, 28.0f), b(3980.0f, 34.0f), hiss(5200.0f, 1.2f);
			for (size_t i = 0; i < s.size(); ++i)
			{
				const float t = TimeOf(i), env = std::min(1.0f, t / 0.05f) * std::min(1.0f, (0.42f - t) / 0.16f);
				const float n = rng.Next(), chatter = 0.7f + 0.3f * std::sin(kTwoPi * 31.0f * t);
				s[i] = env * (chatter * (5.0f * a.Step(n) + 3.0f * b.Step(n)) + 0.35f * hiss.Step(n));
			}
			return Finish(std::move(s), 0.4f);
		}
		if (id == "lamp")
		{
			// a match struck, its flame catching, and the lantern's little door
			Rng rng{ 0x2F6E2B1u };
			std::vector<float> s = Buffer(0.75f);
			BandPass scratch(4300.0f, 1.4f);
			LowPass breath(620.0f);
			for (size_t i = 0; i < s.size(); ++i)
			{
				const float t = TimeOf(i), n = rng.Next();
				const float strike = std::min(1.0f, t / 0.02f) * std::exp(-std::max(0.0f, t - 0.07f) / 0.045f), flame = std::min(1.0f, std::max(0.0f, t - 0.08f) / 0.09f) * std::exp(-t / 0.2f);
				s[i] = 1.6f * strike * scratch.Step(n) + 2.2f * flame * breath.Step(n);
			}
			Mode(s, 0.55f, 0.35f, 2100.0f, 0.03f);
			Mode(s, 0.55f, 0.25f, 3350.0f, 0.02f);
			return Finish(std::move(s), 0.55f);
		}
		if (id == "points")
		{
			// the lever over, and the blades against the rail
			Rng rng{ 0x51ED270Bu };
			std::vector<float> s = Buffer(0.5f);
			for (int k = 0; k < 2; ++k)
			{
				const float at = 0.16f * static_cast<float>(k);
				Noise(s, rng, at, 0.8f, 0.012f, 1900.0f, 1.5f);
				Mode(s, at, 0.5f, k == 0 ? 340.0f : 520.0f, 0.09f);
				Mode(s, at, 0.3f, k == 0 ? 1230.0f : 1710.0f, 0.06f);
				Mode(s, at, 0.5f, 110.0f, 0.05f, 0.3f);
			}
			return Finish(std::move(s), 0.8f);
		}
		return nullptr;
	}
}
