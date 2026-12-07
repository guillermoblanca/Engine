#include "GB/World/SeaBirds.h"
#include "GB/World/Terrain.h"
#include "GB/World/Water/WaterField.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	namespace
	{
		uint32_t Mix(uint32_t h)
		{
			h ^= h >> 16; h *= 0x7FEB352Du;
			h ^= h >> 15; h *= 0x846CA68Bu;
			return h ^ (h >> 16);
		}
		float Unit(uint32_t h) { return static_cast<float>(h & 0xFFFFFFu) / 16777215.0f; }
		constexpr float kTau = 6.28318530718f;

		bool InSea(const Terrain& terrain, float x, float z)
		{
			const LakeBody* body = terrain.Water().MoreLakeAt(x, z);
			return body && body->Sea && terrain.GetLakeLevelAt(x, z) > kNoWaterLevel * 0.5f;
		}
	}

	std::vector<BirdFlock> PlanGullFlocks(const Terrain& terrain, const SeaBirdRules& rules, uint32_t seed)
	{
		std::vector<BirdFlock> flocks;
		const Heightmap& hm = terrain.GetHeightmap();
		const glm::vec2 lo = hm.GetMin() + glm::vec2(10.0f), hi = hm.GetMax() - glm::vec2(10.0f);
		const float cell = 12.0f;
		const int ni = static_cast<int>((hi.x - lo.x) / cell), nj = static_cast<int>((hi.y - lo.y) / cell);
		const uint32_t salt = Mix(seed * 0xC2B2AE35u + 0x6A11u);
		std::vector<std::pair<uint32_t, glm::vec2>> cells;
		for (int j = 0; j < nj; ++j)
			for (int i = 0; i < ni; ++i)
			{
				const uint32_t h = Mix(salt ^ Mix(static_cast<uint32_t>(i) * 73856093u ^ static_cast<uint32_t>(j) * 19349663u));
				cells.push_back({ h, lo + (glm::vec2(static_cast<float>(i), static_cast<float>(j)) + glm::vec2(Unit(Mix(h ^ 1u)), Unit(Mix(h ^ 2u)))) * cell });
			}
		std::sort(cells.begin(), cells.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
		for (const auto& [h, at] : cells)
		{
			if (static_cast<int>(flocks.size()) >= rules.MaxFlocks) break;
			if (!InSea(terrain, at.x, at.y)) continue;
			const float surface = terrain.GetLakeLevelAt(at.x, at.y);
			if (surface - terrain.GetHeight(at.x, at.y) > rules.CoastDepth) continue;
			bool apart = true;
			for (const BirdFlock& f : flocks)
				if (glm::distance(f.Centre, at) < rules.Spacing) { apart = false; break; }
			if (!apart) continue;
			BirdFlock f;
			f.Centre = at;
			f.Seed = Mix(h ^ 3u);
			f.Radius = 10.0f + 8.0f * Unit(Mix(h ^ 4u));
			f.Speed = 6.0f + 3.0f * Unit(Mix(h ^ 5u));
			f.Count = rules.MinBirds + static_cast<int>(Mix(h ^ 6u) % static_cast<uint32_t>(std::max(1, rules.MaxBirds - rules.MinBirds + 1)));
			// the ground under the circle (a headland, the dunes): they keep their height over the highest of it
			float ground = surface;
			for (int k = 0; k < 16; ++k)
				for (float share : { 0.5f, 1.0f })
				{
					const float a = kTau * static_cast<float>(k) / 16.0f;
					const glm::vec2 p = at + share * f.Radius * glm::vec2(std::cos(a), std::sin(a));
					ground = std::max(ground, terrain.GetHeight(p.x, p.y));
				}
			f.Low = ground + 2.0f;
			f.Height = ground + rules.HeightMin + (rules.HeightMax - rules.HeightMin) * Unit(Mix(h ^ 7u));
			flocks.push_back(f);
		}
		return flocks;
	}

	void PoseFlock(const BirdFlock& flock, double time, std::vector<BirdPose>& out)
	{
		const float t = static_cast<float>(std::fmod(time, 3600.0));
		const float dir = (Mix(flock.Seed ^ 1u) & 1u) ? 1.0f : -1.0f;
		for (int i = 0; i < flock.Count; ++i)
		{
			const uint32_t h = Mix(flock.Seed ^ (static_cast<uint32_t>(i) * 0x9E3779B9u));
			const float r = flock.Radius * (0.45f + 0.55f * Unit(Mix(h ^ 1u)));
			const float omega = dir * flock.Speed / r;
			const float a = t * omega + kTau * Unit(Mix(h ^ 2u));
			// each bird's circle is off the flock's centre a little, drifting, so they do not all ride one ring
			const glm::vec2 off = 0.25f * (flock.Radius - r) * glm::vec2(std::sin(t * 0.05f + kTau * Unit(Mix(h ^ 3u))), std::cos(t * 0.04f + kTau * Unit(Mix(h ^ 4u))));
			const glm::vec2 radial(std::cos(a), std::sin(a));
			const glm::vec2 xz = flock.Centre + off + r * radial;
			// the height: its own level, a slow swell, and every so often a dip toward the water
			float y = flock.Height + 2.5f * (Unit(Mix(h ^ 5u)) - 0.5f) + 1.2f * std::sin(t * 0.3f + kTau * Unit(Mix(h ^ 6u)));
			const float every = 30.0f + 20.0f * Unit(Mix(h ^ 7u)), phase = std::fmod(t + every * Unit(Mix(h ^ 8u)), every);
			if (phase < 4.0f) y -= 5.0f * std::sin(3.14159265f * phase / 4.0f);
			y = std::max(y, flock.Low);
			BirdPose pose;
			pose.Position = { xz.x, y, xz.y };
			const glm::vec2 tangent = dir * glm::vec2(-radial.y, radial.x);
			pose.Yaw = std::atan2(-tangent.y, tangent.x);
			pose.Bank = -dir * std::min(0.6f, flock.Speed * flock.Speed / (9.81f * r));   // (the angle of a coordinated turn)
			// bursts of a few beats, then a glide
			const float burst = std::fmod(t + 9.0f * Unit(Mix(h ^ 9u)), 9.0f);
			pose.Flap = burst < 2.2f ? std::sin(burst * 14.0f) : 0.0f;
			out.push_back(pose);
		}
	}
}
