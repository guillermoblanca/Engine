#include "GB/Game/PlanFauna.h"
#include "GB/World/Terrain.h"
#include "GB/World/TerrainNoise.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	namespace
	{
		uint64_t Mix(uint64_t h)
		{
			h ^= h >> 33; h *= 0xff51afd7ed558ccdull;
			h ^= h >> 33; h *= 0xc4ceb9fe1a85ec53ull;
			return h ^ (h >> 33);
		}
		float Unit(uint64_t seed, uint64_t a, uint64_t b = 0)   // 0..1
		{
			return static_cast<float>(Mix(seed ^ Mix(a * 0x9E3779B97F4A7C15ull + b)) >> 40) / static_cast<float>(1ull << 24);
		}
		constexpr float kTau = 6.2831853f;
	}

	std::vector<PlanHerd> PlanHerdsFor(const GeneratedWorld& world, const std::map<std::string, SpeciesDef>& species, uint64_t seed, const PlanFaunaDesc& desc)
	{
		std::vector<PlanHerd> herds;
		if (!world.TerrainRef) return herds;
		const Heightmap& hm = world.TerrainRef->GetHeightmap();
		const glm::vec2 lo = hm.GetMin();
		const float size = hm.GetSize();
		const HabitatProbe probe = world.Probe();
		std::vector<const SpeciesDef*> grazers;   // (in the map's order: the same choice every time)
		for (const auto& [id, s] : species)
			if (!s.Hunts() && s.Life.MaxAnimals > 0) grazers.push_back(&s);
		if (grazers.empty()) return herds;
		for (int t = 0; t < desc.MostHerds; ++t)
		{
			// a place well inside the chunk (a herd's wander stays on it)
			const glm::vec2 at = lo + glm::vec2(0.15f + 0.7f * Unit(seed, 2u * t), 0.15f + 0.7f * Unit(seed, 2u * t + 1u)) * size;
			HabitatSample here;
			if (!probe(at.x, at.y, here) || here.Cover == Biome::Water || here.Cover == Biome::Shore || here.Water < 4.0f) continue;
			const glm::vec3 n = hm.GetNormal(at.x, at.y);
			here.Slope = glm::degrees(std::acos(std::clamp(n.y, -1.0f, 1.0f)));
			std::vector<const SpeciesDef*> fit;
			for (const SpeciesDef* s : grazers) if (HabitatAccepts(s->Habitat, here)) fit.push_back(s);
			if (fit.empty()) continue;
			const SpeciesDef& s = *fit[std::min(fit.size() - 1, static_cast<size_t>(Unit(seed, 100u + t) * static_cast<float>(fit.size())))];
			PlanHerd h;
			h.Species = s.Id;
			h.Home = at;
			h.Size = s.Size;
			h.Color = s.Color;
			const int most = std::max(1, std::min(desc.HerdMax, s.Life.MaxAnimals));
			const int least = std::min(desc.HerdMin, most);
			h.Count = least + static_cast<int>(Unit(seed, 200u + t) * static_cast<float>(most - least + 1));
			h.Count = std::clamp(h.Count, least, most);
			h.Roam = std::min(0.12f * size, 15.0f + 20.0f * s.Size);
			h.Seed = static_cast<uint32_t>(Mix(seed + 300u + static_cast<uint64_t>(t)));
			herds.push_back(h);
		}
		return herds;
	}

	PlanAnimal PlanHerdAnimal(const PlanHerd& herd, int index, double time, const PlanFaunaDesc& desc)
	{
		const float day = static_cast<float>(std::fmod(time / std::max(1.0f, desc.DayLength), 1000.0));
		// the herd's home: a slow loop round where it lives (a noise path, the same for every animal of it)
		auto homeAt = [&](float d)
		{
			return herd.Home + herd.Roam * glm::vec2(TerrainNoise::ValueNoise(d * 2.0f, 0.5f, herd.Seed) - 0.5f, TerrainNoise::ValueNoise(0.5f, d * 2.0f, herd.Seed + 1u) - 0.5f) * 2.0f;
		};
		// each animal: a place a few body lengths from the home, that it steps to now and then (every ~40 s), grazing between
		const uint64_t s = herd.Seed;
		const float spread = 2.5f * herd.Size * std::sqrt(static_cast<float>(herd.Count));
		const double legs = time / 40.0 + Unit(s, 7u, static_cast<uint64_t>(index));
		const uint64_t leg = static_cast<uint64_t>(std::floor(legs));
		const float f = std::clamp(static_cast<float>((legs - std::floor(legs)) * 4.0), 0.0f, 1.0f);   // (the first quarter of a leg it walks, then it grazes)
		auto spot = [&](uint64_t l)
		{
			const float a = kTau * Unit(s, 1000u + static_cast<uint64_t>(index), l), r = spread * std::sqrt(Unit(s, 2000u + static_cast<uint64_t>(index), l));
			return glm::vec2(std::cos(a), std::sin(a)) * r;
		};
		const glm::vec2 from = spot(leg), to = spot(leg + 1);
		const float ease = f * f * (3.0f - 2.0f * f);
		PlanAnimal out;
		out.Position = homeAt(day) + glm::mix(from, to, ease);
		const glm::vec2 dir = (to - from) + (homeAt(day + 0.01f) - homeAt(day)) * 0.2f;
		out.Yaw = glm::dot(dir, dir) > 1e-6f ? std::atan2(dir.x, dir.y) : kTau * Unit(s, 3000u + static_cast<uint64_t>(index));
		return out;
	}
}
