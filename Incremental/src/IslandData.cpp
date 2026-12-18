#include "IslandData.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>

namespace GB::Incremental
{
	namespace
	{
		constexpr float kPi = 3.14159265358979f;
		constexpr float kWaterline = -0.2f;   // the ground at the coast: just under the sea, so the water meets the sand

		float Smooth(float a, float b, float x)
		{
			if (a == b) return x < a ? 0.0f : 1.0f;
			const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}

		uint32_t Hash(uint32_t x)
		{
			x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
			return x;
		}
		float Hash01(uint32_t seed, int32_t i, int32_t j)
		{
			const uint32_t h = Hash(seed ^ Hash(static_cast<uint32_t>(i) * 73856093U ^ static_cast<uint32_t>(j) * 19349663U));
			return static_cast<float>(h >> 8) / 16777216.0f;
		}
		// Value noise in -1..1, features of `cell` metres.
		float Noise(uint32_t seed, float x, float z, float cell)
		{
			const float fx = x / cell, fz = z / cell;
			const float ix = std::floor(fx), iz = std::floor(fz);
			const int32_t i = static_cast<int32_t>(ix), j = static_cast<int32_t>(iz);
			const float tx = Smooth(0.0f, 1.0f, fx - ix), tz = Smooth(0.0f, 1.0f, fz - iz);
			const float a = Hash01(seed, i, j), b = Hash01(seed, i + 1, j), c = Hash01(seed, i, j + 1), d = Hash01(seed, i + 1, j + 1);
			const float v = (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * tz;
			return v * 2.0f - 1.0f;
		}

		template <class T> T Get(const nlohmann::json& j, const char* key, T fallback)
		{
			const auto it = j.find(key);
			if (it == j.end()) return fallback;
			try { return it->get<T>(); } catch (const std::exception&) { return fallback; }
		}

		bool ReadJson(const std::string& path, nlohmann::json& out, std::vector<std::string>& errors)
		{
			std::ifstream in(path, std::ios::binary);
			if (!in.is_open()) { errors.push_back("cannot open " + path); return false; }
			out = nlohmann::json::parse(in, nullptr, false);
			if (out.is_discarded() || !out.is_object()) { errors.push_back("cannot parse " + path); return false; }
			return true;
		}
	}

	int IslandDef::StartRings() const
	{
		int n = 0;
		while (n < static_cast<int>(Rings.size()) && Rings[static_cast<size_t>(n)].Age == "start") ++n;
		return std::max(1, n);
	}

	float IslandDef::CoastRadius(int openRings, float angle) const
	{
		if (Rings.empty()) return 0.0f;
		const int k = std::clamp(openRings, 1, static_cast<int>(Rings.size()));
		// a few harmonics with phases from the seed, 1/i in amplitude: a coast with bays and capes, the same shape for every ring (they nest)
		float wobble = 0.0f, norm = 0.0f;
		for (int i = 1; i <= std::max(1, Profile.CoastLobes); ++i)
		{
			const float phase = 2.0f * kPi * Hash01(Seed, i, 17);
			const float amp = 1.0f / static_cast<float>(i);
			wobble += amp * std::sin(static_cast<float>(i) * angle + phase);
			norm += amp;
		}
		return Rings[static_cast<size_t>(k - 1)].Radius * (1.0f + Profile.CoastWobble * wobble / norm);
	}

	float IslandDef::HeightAt(float x, float z, int openRings, float emerge) const
	{
		const int last = static_cast<int>(Rings.size());
		auto stateHeight = [&](int k)
		{
			const float r = std::sqrt(x * x + z * z);
			const float angle = std::atan2(z, x);
			const float coast = CoastRadius(k, angle);
			const float finalCoast = CoastRadius(last, angle);
			const float d = coast - r;   // metres inland of this state's coast (negative: under the sea)
			if (d >= 0.0f)
			{
				// the land of the whole island, highest in the middle, lowering towards the final coast (the same for every state)...
				const float dFinal = finalCoast - r;
				const float knollD = glm::length(glm::vec2(x, z) - Profile.KnollCentre) / std::max(0.1f, Profile.KnollRadius);
				float land = Profile.BeachHeight + Profile.Plateau * Smooth(Profile.BeachWidth, Profile.BeachWidth + Profile.PlateauRise * Rings.back().Radius, dFinal)
					+ Profile.KnollHeight * std::exp(-knollD * knollD * 2.0f);
				land += Profile.GroundNoise * (0.7f * Noise(Seed, x, z, 9.0f) + 0.3f * Noise(Seed + 1, x, z, 3.5f)) * Smooth(0.0f, 2.0f * Profile.BeachWidth, dFinal);
				// ...cut down to this state's coast: a beach, then a slope up to the land (an opening ring only ever raises the ground)
				const float coastal = kWaterline + (Profile.BeachHeight - kWaterline) * Smooth(0.0f, Profile.BeachWidth, d) + std::max(0.0f, d - Profile.BeachWidth) * Profile.BluffSlope;
				return std::min(land, coastal);
			}
			const float e = -d;
			float under = kWaterline + (Profile.Shelf - kWaterline) * Smooth(0.0f, Profile.ShelfDrop, e) - Profile.ShelfSlope * std::max(0.0f, e - Profile.ShelfDrop);
			under += 0.25f * Noise(Seed + 2, x, z, 6.0f) * Smooth(0.0f, Profile.ShelfDrop, e);
			const float past = r - finalCoast;
			if (past > 0.0f)
				under = under + (Profile.Deep - under) * Smooth(0.0f, Profile.DeepDrop, past);
			return under;
		};
		const int k = std::clamp(openRings, 1, std::max(1, last));
		const float h = stateHeight(k);
		if (emerge <= 0.0f || k >= last) return h;
		return h + (stateHeight(k + 1) - h) * Smooth(0.0f, 1.0f, emerge);
	}

	Heightmap IslandDef::BuildHeightmap(int openRings, float emerge) const
	{
		Heightmap map(Resolution, MapSize);
		for (uint32_t j = 0; j < Resolution; ++j)
			for (uint32_t i = 0; i < Resolution; ++i)
			{
				const glm::vec2 p = map.SamplePosition(i, j);
				map.At(i, j) = HeightAt(p.x, p.y, openRings, emerge);
			}
		return map;
	}

	bool IslandDef::Walkable(float x, float z, int openRings) const
	{
		const float r = std::sqrt(x * x + z * z);
		return r <= CoastRadius(openRings, std::atan2(z, x)) + SeaPushBack;
	}

	int EconomyDef::RepeatCost(int base, int n) const
	{
		return static_cast<int>(std::lround(static_cast<double>(base) * std::pow(static_cast<double>(RepeatCostGrowth), std::max(0, n - 1))));
	}

	float EconomyDef::PrestigeMultiplier(double runCoins) const
	{
		return PrestigeBase + PrestigeFactor * static_cast<float>(std::sqrt(std::max(0.0, runCoins) / static_cast<double>(PrestigeCoinsScale)));
	}

	const AgeDef* Content::FindAge(const std::string& id) const
	{
		for (const AgeDef& a : Ages) if (a.Id == id) return &a;
		return nullptr;
	}

	const RingDef* Content::FindRing(const std::string& id) const
	{
		for (const RingDef& r : Island.Rings) if (r.Id == id) return &r;
		return nullptr;
	}

	Content LoadContent(const std::string& dir)
	{
		Content c;
		nlohmann::json j;
		if (ReadJson(dir + "/island.json", j, c.Errors))
		{
			IslandDef& is = c.Island;
			is.Seed = Get<uint32_t>(j, "seed", is.Seed);
			if (const auto m = j.find("map"); m != j.end() && m->is_object())
			{
				is.MapSize = Get<float>(*m, "size", is.MapSize);
				is.Resolution = std::max(17u, Get<uint32_t>(*m, "resolution", is.Resolution));
			}
			if (const auto rings = j.find("rings"); rings != j.end() && rings->is_array())
				for (const auto& r : *rings)
					is.Rings.push_back({ Get<std::string>(r, "id", ""), Get<float>(r, "radius", 18.0f), Get<std::string>(r, "age", "") });
			if (const auto p = j.find("profile"); p != j.end() && p->is_object())
			{
				IslandProfile& pr = is.Profile;
				pr.BeachWidth = Get<float>(*p, "beachWidth", pr.BeachWidth);
				pr.BeachHeight = Get<float>(*p, "beachHeight", pr.BeachHeight);
				pr.Plateau = Get<float>(*p, "plateau", pr.Plateau);
				pr.PlateauRise = Get<float>(*p, "plateauRise", pr.PlateauRise);
				if (const auto k = p->find("knoll"); k != p->end() && k->is_object())
				{
					pr.KnollCentre = { Get<float>(*k, "x", pr.KnollCentre.x), Get<float>(*k, "z", pr.KnollCentre.y) };
					pr.KnollRadius = Get<float>(*k, "radius", pr.KnollRadius);
					pr.KnollHeight = Get<float>(*k, "height", pr.KnollHeight);
				}
				pr.CoastWobble = Get<float>(*p, "coastWobble", pr.CoastWobble);
				pr.CoastLobes = Get<int>(*p, "coastLobes", pr.CoastLobes);
				pr.GroundNoise = Get<float>(*p, "groundNoise", pr.GroundNoise);
				pr.BluffSlope = Get<float>(*p, "bluffSlope", pr.BluffSlope);
				pr.Shelf = Get<float>(*p, "shelf", pr.Shelf);
				pr.ShelfSlope = Get<float>(*p, "shelfSlope", pr.ShelfSlope);
				pr.ShelfDrop = Get<float>(*p, "shelfDrop", pr.ShelfDrop);
				pr.Deep = Get<float>(*p, "deep", pr.Deep);
				pr.DeepDrop = Get<float>(*p, "deepDrop", pr.DeepDrop);
			}
			if (const auto s = j.find("spawn"); s != j.end() && s->is_object())
			{
				is.Spawn = { Get<float>(*s, "x", is.Spawn.x), Get<float>(*s, "z", is.Spawn.y) };
				is.SpawnYawDegrees = Get<float>(*s, "yawDegrees", is.SpawnYawDegrees);
			}
			if (const auto t = j.find("groundTint"); t != j.end() && t->is_object())
			{
				auto tint = [&](const char* key, glm::vec3& out)
				{
					const std::vector<float> v = Get<std::vector<float>>(*t, key, {});
					if (v.size() == 3) out = { v[0], v[1], v[2] };
				};
				tint("sand", is.SandTint);
				tint("rock", is.RockTint);
				tint("dry", is.DryTint);
			}
			if (const auto s = j.find("sea"); s != j.end() && s->is_object())
			{
				is.SeaLevel = Get<float>(*s, "level", is.SeaLevel);
				is.SeaPushBack = Get<float>(*s, "pushBack", is.SeaPushBack);
			}
			if (is.Rings.empty()) c.Errors.push_back("island.json has no rings");
		}
		if (c.Island.Rings.empty()) c.Island.Rings.push_back({ "islet", 18.0f, "start" });

		if (ReadJson(dir + "/ages.json", j, c.Errors))
			if (const auto ages = j.find("ages"); ages != j.end() && ages->is_array())
				for (const auto& a : *ages)
					c.Ages.push_back({ Get<std::string>(a, "id", ""), Get<std::string>(a, "motorAge", ""), Get<std::string>(a, "resource", ""),
						Get<std::string>(a, "product", ""), Get<std::string>(a, "goal", ""), Get<std::string>(a, "opensRing", "") });

		if (ReadJson(dir + "/economy.json", j, c.Errors))
		{
			EconomyDef& e = c.Economy;
			if (const auto cv = j.find("curve"); cv != j.end() && cv->is_object())
			{
				e.RepeatCostGrowth = Get<float>(*cv, "repeatCostGrowth", e.RepeatCostGrowth);
				e.Milestones = Get<std::vector<int>>(*cv, "milestones", e.Milestones);
				e.MilestoneMultiplier = Get<float>(*cv, "milestoneMultiplier", e.MilestoneMultiplier);
				if (const auto s = cv->find("speedUpgrade"); s != cv->end() && s->is_object())
				{
					e.SpeedMultiplier = Get<float>(*s, "multiplier", e.SpeedMultiplier);
					e.SpeedCostGrowth = Get<float>(*s, "costGrowth", e.SpeedCostGrowth);
					e.SpeedMaxLevel = Get<int>(*s, "maxLevel", e.SpeedMaxLevel);
				}
			}
			if (const auto p = j.find("prestige"); p != j.end() && p->is_object())
			{
				e.PrestigeBase = Get<float>(*p, "base", e.PrestigeBase);
				e.PrestigeFactor = Get<float>(*p, "factor", e.PrestigeFactor);
				e.PrestigeCoinsScale = std::max(1.0f, Get<float>(*p, "coinsScale", e.PrestigeCoinsScale));
			}
			if (const auto o = j.find("offline"); o != j.end() && o->is_object())
			{
				e.OfflineMaxHours = Get<float>(*o, "maxHours", e.OfflineMaxHours);
				e.OfflineRate = Get<float>(*o, "rate", e.OfflineRate);
			}
			if (const auto goals = j.find("goals"); goals != j.end() && goals->is_array())
				for (const auto& g : *goals)
					e.Goals.push_back({ Get<std::string>(g, "id", ""), Get<std::string>(g, "age", ""), Get<std::string>(g, "item", ""), Get<int>(g, "amount", 0) });
		}
		if (ReadJson(dir + "/player.json", j, c.Errors))
		{
			PlayerDef& p = c.Player;
			p.EyeHeight = Get<float>(j, "eyeHeight", p.EyeHeight);
			p.WalkSpeed = Get<float>(j, "walkSpeed", p.WalkSpeed);
			p.RunMultiplier = Get<float>(j, "runMultiplier", p.RunMultiplier);
			p.WadeMultiplier = Get<float>(j, "wadeMultiplier", p.WadeMultiplier);
			p.JumpSpeed = Get<float>(j, "jumpSpeed", p.JumpSpeed);
			p.Gravity = Get<float>(j, "gravity", p.Gravity);
			p.FovY = std::clamp(Get<float>(j, "fovY", p.FovY), 40.0f, 80.0f);
			p.MouseSensitivity = Get<float>(j, "mouseSensitivity", p.MouseSensitivity);
		}
		for (const AgeDef& a : c.Ages)
			if (!a.OpensRing.empty() && !c.FindRing(a.OpensRing))
				c.Errors.push_back("age " + a.Id + " opens an unknown ring " + a.OpensRing);
		return c;
	}
}
