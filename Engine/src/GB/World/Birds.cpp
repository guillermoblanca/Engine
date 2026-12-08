#include "GB/World/Birds.h"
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

		// The highest ground (or water surface, `floor`) under a circle: a flock keeps its height over it.
		float HighestUnder(const Terrain& terrain, glm::vec2 at, float radius, float floor)
		{
			float ground = floor;
			ground = std::max(ground, terrain.GetHeight(at.x, at.y));
			for (int k = 0; k < 16; ++k)
				for (float share : { 0.5f, 1.0f })
				{
					const float a = kTau * static_cast<float>(k) / 16.0f;
					const glm::vec2 p = at + share * radius * glm::vec2(std::cos(a), std::sin(a));
					ground = std::max(ground, terrain.GetHeight(p.x, p.y));
				}
			return ground;
		}

		// The cells of a map in an order of the seed: one candidate place in each.
		std::vector<std::pair<uint32_t, glm::vec2>> Candidates(const Terrain& terrain, float cell, float margin, uint32_t salt)
		{
			const Heightmap& hm = terrain.GetHeightmap();
			const glm::vec2 lo = hm.GetMin() + glm::vec2(margin), hi = hm.GetMax() - glm::vec2(margin);
			const int ni = static_cast<int>((hi.x - lo.x) / cell), nj = static_cast<int>((hi.y - lo.y) / cell);
			std::vector<std::pair<uint32_t, glm::vec2>> cells;
			for (int j = 0; j < nj; ++j)
				for (int i = 0; i < ni; ++i)
				{
					const uint32_t h = Mix(salt ^ Mix(static_cast<uint32_t>(i) * 73856093u ^ static_cast<uint32_t>(j) * 19349663u));
					cells.push_back({ h, lo + (glm::vec2(static_cast<float>(i), static_cast<float>(j)) + glm::vec2(Unit(Mix(h ^ 1u)), Unit(Mix(h ^ 2u)))) * cell });
				}
			std::sort(cells.begin(), cells.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
			return cells;
		}
	}

	const char* BirdKindName(BirdKind kind)
	{
		switch (kind)
		{
		case BirdKind::Gull: return "gull";
		case BirdKind::Crow: return "crow";
		case BirdKind::Pigeon: return "pigeon";
		case BirdKind::Eagle: return "eagle";
		case BirdKind::Vulture: return "vulture";
		case BirdKind::Heron: return "heron";
		}
		return "bird";
	}

	std::vector<BirdFlock> PlanGullFlocks(const Terrain& terrain, const SeaBirdRules& rules, uint32_t seed)
	{
		std::vector<BirdFlock> flocks;
		for (const auto& [h, at] : Candidates(terrain, 12.0f, 10.0f, Mix(seed * 0xC2B2AE35u + 0x6A11u)))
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
			f.Kind = BirdKind::Gull;
			f.Seed = Mix(h ^ 3u);
			f.Radius = 10.0f + 8.0f * Unit(Mix(h ^ 4u));
			f.Speed = 6.0f + 3.0f * Unit(Mix(h ^ 5u));
			f.Count = rules.MinBirds + static_cast<int>(Mix(h ^ 6u) % static_cast<uint32_t>(std::max(1, rules.MaxBirds - rules.MinBirds + 1)));
			// the ground under the circle (a headland, the dunes): they keep their height over the highest of it
			const float ground = HighestUnder(terrain, at, f.Radius, surface);
			f.Low = ground + 2.0f;
			f.Height = ground + rules.HeightMin + (rules.HeightMax - rules.HeightMin) * Unit(Mix(h ^ 7u));
			flocks.push_back(f);
		}
		return flocks;
	}

	const HabitatDef& BirdHabitat(BirdKind kind)
	{
		static const HabitatDef none;
		static const HabitatDef crow{ { "Meadow", "Forest" }, { "temperate", "taiga", "wetland", "steppe" } };
		static const HabitatDef pigeon{ { "Meadow", "Rock", "Shore" }, { "temperate", "steppe", "desert" } };
		static const HabitatDef eagle{ { "Rock", "Snow", "Forest" }, {} };
		static const HabitatDef vulture{ { "Meadow", "Dunes", "Rock" }, { "steppe", "desert" } };
		static const HabitatDef heron = [] { HabitatDef h{ { "Shore", "Meadow" }, { "temperate", "wetland", "taiga" } }; h.WaterWithin = 15.0f; return h; }();
		switch (kind)
		{
		case BirdKind::Crow: return crow;
		case BirdKind::Pigeon: return pigeon;
		case BirdKind::Eagle: return eagle;
		case BirdKind::Vulture: return vulture;
		case BirdKind::Heron: return heron;
		case BirdKind::Gull: break;
		}
		return none;
	}

	std::vector<BirdFlock> PlanLandBirds(const Terrain& terrain, const LandBirdRules& rules, uint32_t seed, const HabitatProbe& probe)
	{
		struct Kind { BirdKind Kind; int Most; float Radius[2], Speed[2], Height[2]; int Birds[2]; };
		const Kind kinds[] = {
			{ BirdKind::Eagle, rules.Eagles, { 25.0f, 40.0f }, { 9.0f, 12.0f }, { 35.0f, 55.0f }, { 1, 2 } },
			{ BirdKind::Crow, rules.CrowFlocks, { 8.0f, 16.0f }, { 6.0f, 8.0f }, { 10.0f, 20.0f }, { 4, 8 } },
			{ BirdKind::Pigeon, rules.PigeonFlocks, { 6.0f, 11.0f }, { 8.0f, 11.0f }, { 6.0f, 12.0f }, { 6, 12 } },
			// (after the kinds of before, so their flocks stay where they were on a world without a probe)
			{ BirdKind::Vulture, probe ? rules.Vultures : 0, { 35.0f, 50.0f }, { 10.0f, 13.0f }, { 40.0f, 60.0f }, { 2, 4 } },
			{ BirdKind::Heron, probe ? rules.Herons : 0, { 6.0f, 10.0f }, { 4.0f, 5.5f }, { 4.0f, 8.0f }, { 1, 2 } },
		};
		std::vector<BirdFlock> flocks;
		uint32_t salt = Mix(seed * 0x27D4EB2Fu + 0xB12Du);
		for (const Kind& k : kinds)
		{
			salt = Mix(salt + 0x9E3779B9u);
			int made = 0;
			for (const auto& [h, at] : Candidates(terrain, 20.0f, rules.Margin, salt))
			{
				if (made >= k.Most) break;
				const float floor = terrain.GetHeight(at.x, at.y);
				if (terrain.GetLakeLevelAt(at.x, at.y) > floor) continue;   // (over water: a lake, a river, the sea)
				if (probe)   // its own ground (the slope from the terrain, over two metres each way)
				{
					HabitatSample spot;
					if (probe(at.x, at.y, spot))
					{
						const float dx = terrain.GetHeight(at.x + 1.0f, at.y) - terrain.GetHeight(at.x - 1.0f, at.y), dz = terrain.GetHeight(at.x, at.y + 1.0f) - terrain.GetHeight(at.x, at.y - 1.0f);
						spot.Slope = glm::degrees(std::atan(0.5f * std::sqrt(dx * dx + dz * dz)));
						if (!HabitatAccepts(BirdHabitat(k.Kind), spot)) continue;
					}
				}
				bool apart = true;
				for (const BirdFlock& f : flocks)   // (the vultures circle high over the rest: they keep apart from one another only)
					if ((k.Kind != BirdKind::Vulture || f.Kind == BirdKind::Vulture) && glm::distance(f.Centre, at) < rules.Spacing) { apart = false; break; }
				if (!apart) continue;
				BirdFlock f;
				f.Kind = k.Kind;
				f.Centre = at;
				f.Seed = Mix(h ^ 3u);
				f.Radius = k.Radius[0] + (k.Radius[1] - k.Radius[0]) * Unit(Mix(h ^ 4u));
				f.Speed = k.Speed[0] + (k.Speed[1] - k.Speed[0]) * Unit(Mix(h ^ 5u));
				f.Count = k.Birds[0] + static_cast<int>(Mix(h ^ 6u) % static_cast<uint32_t>(k.Birds[1] - k.Birds[0] + 1));
				const float ground = HighestUnder(terrain, at, f.Radius, floor);
				f.Low = ground + 3.0f;
				f.Height = ground + k.Height[0] + (k.Height[1] - k.Height[0]) * Unit(Mix(h ^ 7u));
				flocks.push_back(f);
				++made;
			}
		}
		return flocks;
	}

	void PoseFlock(const BirdFlock& flock, double time, std::vector<BirdPose>& out)
	{
		const float t = static_cast<float>(std::fmod(time, 3600.0));
		const float dir = (Mix(flock.Seed ^ 1u) & 1u) ? 1.0f : -1.0f;
		// how each kind flies: the shortest circle (a share of Radius), the dive now and then, and the wingbeats (a burst of `beats` seconds
		// every `cycle`, at `rate` radians a second)
		struct Style { float Inner, Dip, Cycle, Beats, Rate; };
		const Style style = flock.Kind == BirdKind::Eagle ? Style{ 0.7f, 0.0f, 40.0f, 1.2f, 6.0f }
			: flock.Kind == BirdKind::Vulture ? Style{ 0.75f, 0.0f, 55.0f, 1.0f, 5.0f }
			: flock.Kind == BirdKind::Heron ? Style{ 0.5f, 1.0f, 6.0f, 5.0f, 5.5f }
			: flock.Kind == BirdKind::Crow ? Style{ 0.45f, 0.0f, 7.0f, 5.0f, 11.0f }
			: flock.Kind == BirdKind::Pigeon ? Style{ 0.5f, 2.0f, 9.0f, 8.0f, 18.0f }
			: Style{ 0.45f, 5.0f, 9.0f, 2.2f, 14.0f };
		for (int i = 0; i < flock.Count; ++i)
		{
			const uint32_t h = Mix(flock.Seed ^ (static_cast<uint32_t>(i) * 0x9E3779B9u));
			const float r = flock.Radius * (style.Inner + (1.0f - style.Inner) * Unit(Mix(h ^ 1u)));
			const float omega = dir * flock.Speed / r;
			const float a = t * omega + kTau * Unit(Mix(h ^ 2u));
			// each bird's circle is off the flock's centre a little, drifting, so they do not all ride one ring
			const glm::vec2 off = 0.25f * (flock.Radius - r) * glm::vec2(std::sin(t * 0.05f + kTau * Unit(Mix(h ^ 3u))), std::cos(t * 0.04f + kTau * Unit(Mix(h ^ 4u))));
			const glm::vec2 radial(std::cos(a), std::sin(a));
			const glm::vec2 xz = flock.Centre + off + r * radial;
			// the height: its own level, a slow swell, and every so often a dip toward the water
			float y = flock.Height + 2.5f * (Unit(Mix(h ^ 5u)) - 0.5f) + 1.2f * std::sin(t * 0.3f + kTau * Unit(Mix(h ^ 6u)));
			const float every = 30.0f + 20.0f * Unit(Mix(h ^ 7u)), phase = std::fmod(t + every * Unit(Mix(h ^ 8u)), every);
			if (phase < 4.0f) y -= style.Dip * std::sin(3.14159265f * phase / 4.0f);
			y = std::max(y, flock.Low);
			BirdPose pose;
			pose.Position = { xz.x, y, xz.y };
			const glm::vec2 tangent = dir * glm::vec2(-radial.y, radial.x);
			pose.Yaw = std::atan2(-tangent.y, tangent.x);
			pose.Bank = -dir * std::min(0.6f, flock.Speed * flock.Speed / (9.81f * r));   // (the angle of a coordinated turn)
			// bursts of beats, then a glide (the kind's style)
			const float burst = std::fmod(t + style.Cycle * Unit(Mix(h ^ 9u)), style.Cycle);
			pose.Flap = burst < style.Beats ? std::sin(burst * style.Rate) : 0.0f;
			out.push_back(pose);
		}
	}
}
