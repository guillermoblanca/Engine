#include "GB/World/FishSchools.h"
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

		// The water at a point: its kind (sea or not) and its surface; false on dry ground and in a river (the schools keep to still water).
		bool StillWater(const Terrain& terrain, float x, float z, bool& sea, float& surface)
		{
			const float lake = terrain.GetLakeLevelAt(x, z);
			if (lake <= kNoWaterLevel * 0.5f) return false;
			const LakeBody* body = terrain.Water().MoreLakeAt(x, z);
			sea = body && body->Sea;
			surface = lake;
			return true;
		}
	}

	const char* FishKindName(FishKind kind)
	{
		switch (kind)
		{
		case FishKind::Reef: return "reef";
		case FishKind::Open: return "open";
		case FishKind::Lake: return "lake";
		case FishKind::Dolphin: return "dolphin";
		case FishKind::Turtle: return "turtle";
		case FishKind::Trout: return "trout";
		}
		return "?";
	}

	namespace
	{
		// Whether the water all round `home` out to `reach` (the centre and two rings) is the same still water, at least `minDepth` deep; `floor`
		// is raised to the highest ground met.
		bool Fits(const Terrain& terrain, glm::vec2 home, float reach, bool sea, float surface, float minDepth, float& floor)
		{
			floor = terrain.GetHeight(home.x, home.y);
			const int around = reach > 10.0f ? 24 : 12;
			for (int ring = 1; ring <= 2; ++ring)
				for (int k = 0; k < around; ++k)
				{
					const float a = kTau * (static_cast<float>(k) + 0.5f * static_cast<float>(ring)) / static_cast<float>(around);
					const glm::vec2 p = home + reach * 0.5f * static_cast<float>(ring) * glm::vec2(std::cos(a), std::sin(a));
					bool seaHere = false;
					float surfaceHere = 0.0f;
					if (!StillWater(terrain, p.x, p.y, seaHere, surfaceHere) || seaHere != sea || std::abs(surfaceHere - surface) > 0.05f) return false;
					const float ground = terrain.GetHeight(p.x, p.y);
					if (surface - ground < minDepth) return false;
					floor = std::max(floor, ground);
				}
			return true;
		}

		// The big swimmers of the sea, few on a map: `most` of `kind`, tried on a grid of `cell` metres in the order of the hash.
		void PlanSwimmers(const Terrain& terrain, FishKind kind, int most, float cell, float minDepth, float maxDepth, uint32_t seed, std::vector<FishSchool>& schools)
		{
			if (most <= 0) return;
			const Heightmap& hm = terrain.GetHeightmap();
			const glm::vec2 lo = hm.GetMin() + glm::vec2(4.0f), hi = hm.GetMax() - glm::vec2(4.0f);
			const int ni = static_cast<int>((hi.x - lo.x) / cell), nj = static_cast<int>((hi.y - lo.y) / cell);
			const uint32_t salt = Mix(seed * 0x85EBCA6Bu + 0x77u + static_cast<uint32_t>(kind));
			std::vector<std::pair<uint32_t, glm::vec2>> cells;
			for (int j = 0; j < nj; ++j)
				for (int i = 0; i < ni; ++i)
				{
					const uint32_t h = Mix(salt ^ Mix(static_cast<uint32_t>(i) * 73856093u ^ static_cast<uint32_t>(j) * 19349663u));
					cells.push_back({ h, lo + (glm::vec2(static_cast<float>(i), static_cast<float>(j)) + glm::vec2(0.2f + 0.6f * Unit(Mix(h ^ 1u)), 0.2f + 0.6f * Unit(Mix(h ^ 2u)))) * cell });
				}
			std::sort(cells.begin(), cells.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
			int placed = 0;
			for (const auto& [h, home] : cells)
			{
				if (placed >= most) break;
				bool sea = false;
				float surface = 0.0f;
				if (!StillWater(terrain, home.x, home.y, sea, surface) || !sea) continue;
				const float depth = surface - terrain.GetHeight(home.x, home.y);
				if (depth < minDepth || depth > maxDepth) continue;
				FishSchool s;
				s.Kind = kind;
				s.Seed = Mix(h ^ 3u);
				s.Home = home;
				s.Surface = surface;
				const float r = Unit(Mix(h ^ 4u));
				if (kind == FishKind::Dolphin) { s.Length = 2.0f + 0.5f * r; s.Speed = 3.0f + 1.0f * r; s.Radius = 14.0f; s.Spread = 2.5f; s.Count = 3 + static_cast<int>(Mix(h ^ 5u) % 4u); }
				else { s.Length = 0.8f + 0.3f * r; s.Speed = 0.35f + 0.15f * r; s.Radius = 2.0f; s.Spread = 3.5f; s.Count = 1 + static_cast<int>(Mix(h ^ 5u) % 2u); }
				float floor = 0.0f;
				if (!Fits(terrain, home, s.Radius + s.Spread + 1.0f, true, surface, kind == FishKind::Dolphin ? minDepth : 0.45f, floor)) continue;
				s.Top = surface - 0.15f - 0.3f * s.Length * (kind == FishKind::Turtle ? 0.3f : 0.4f);
				s.Bottom = floor + 0.1f + (kind == FishKind::Turtle ? 0.12f : 0.5f);
				if (kind == FishKind::Dolphin) s.Bottom = std::max(s.Bottom, s.Top - 2.5f);
				if (s.Top - s.Bottom < 0.1f) continue;
				bool apart = true;
				for (const FishSchool& o : schools)
					if (o.Kind == kind && glm::distance(o.Home, home) < 2.5f * (s.Radius + s.Spread)) { apart = false; break; }
				if (!apart) continue;
				schools.push_back(s);
				++placed;
			}
		}
	}

	const HabitatDef& FishHabitat(FishKind kind)
	{
		static const HabitatDef none;
		static const HabitatDef trout{ {}, { "taiga", "tundra" } };
		return kind == FishKind::Trout ? trout : none;
	}

	std::vector<FishSchool> PlanFishSchools(const Terrain& terrain, const FishSchoolRules& rules, uint32_t seed, const HabitatProbe& probe)
	{
		std::vector<FishSchool> schools;
		const Heightmap& hm = terrain.GetHeightmap();
		const glm::vec2 lo = hm.GetMin() + glm::vec2(4.0f), hi = hm.GetMax() - glm::vec2(4.0f);
		const float cell = std::max(rules.Spacing, 2.0f);
		const float keepSea = std::min(1.0f, rules.PerHectare * cell * cell / 10000.0f), keepLake = std::min(1.0f, rules.LakePerHectare * cell * cell / 10000.0f);
		const float keep = std::max(keepSea, keepLake);
		const int ni = static_cast<int>((hi.x - lo.x) / cell), nj = static_cast<int>((hi.y - lo.y) / cell);
		const uint32_t salt = Mix(seed * 0x9E3779B9u + 0x5C3u);
		struct Cell { uint32_t H; int I, J; };
		std::vector<Cell> cells;
		for (int j = 0; j < nj; ++j)
			for (int i = 0; i < ni; ++i)
			{
				const uint32_t h = Mix(salt ^ Mix(static_cast<uint32_t>(i) * 73856093u ^ static_cast<uint32_t>(j) * 19349663u));
				if (Unit(h) < keep) cells.push_back({ h, i, j });
			}
		// in the order of their hash, so a cap spreads the schools over the whole map
		std::sort(cells.begin(), cells.end(), [](const Cell& a, const Cell& b) { return a.H != b.H ? a.H < b.H : a.J != b.J ? a.J < b.J : a.I < b.I; });
		// a candidate cell: true when it gave a school (`lakeOnly`: a lake's, whatever the share kept)
		auto tryCell = [&](const Cell& c, bool lakeOnly)
		{
			const uint32_t h = c.H;
			const glm::vec2 home = lo + (glm::vec2(static_cast<float>(c.I), static_cast<float>(c.J)) + glm::vec2(0.2f + 0.6f * Unit(Mix(h ^ 1u)), 0.2f + 0.6f * Unit(Mix(h ^ 2u)))) * cell;
			bool sea = false;
			float surface = 0.0f;
			if (!StillWater(terrain, home.x, home.y, sea, surface)) return false;
			if (lakeOnly ? sea : Unit(h) >= (sea ? keepSea : keepLake)) return false;
			const float depth = surface - terrain.GetHeight(home.x, home.y);
			if (depth < rules.MinDepth) return false;
			FishSchool s;
			s.Kind = !sea ? FishKind::Lake : depth < rules.ReefDepth ? FishKind::Reef : FishKind::Open;
			if (s.Kind == FishKind::Lake && probe)   // the cold zones' fresh water has trout
			{
				HabitatSample spot;
				if (probe(home.x, home.y, spot) && HabitatAccepts(FishHabitat(FishKind::Trout), spot)) s.Kind = FishKind::Trout;
			}
			s.Seed = Mix(h ^ 3u);
			s.Home = home;
			const float r = Unit(Mix(h ^ 4u));
			switch (s.Kind)
			{
			case FishKind::Reef: s.Length = 0.2f + 0.1f * r; s.Speed = 0.5f + 0.3f * r; s.Radius = 2.5f; s.Spread = 0.9f; break;
			case FishKind::Open: s.Length = 0.3f + 0.15f * r; s.Speed = 1.0f + 0.5f * r; s.Radius = 6.0f; s.Spread = 1.8f; break;
			case FishKind::Lake: s.Length = 0.2f + 0.1f * r; s.Speed = 0.6f + 0.3f * r; s.Radius = 3.5f; s.Spread = 1.2f; break;
			case FishKind::Trout: s.Length = 0.25f + 0.15f * r; s.Speed = 0.8f + 0.4f * r; s.Radius = 4.0f; s.Spread = 1.0f; break;
			case FishKind::Dolphin: case FishKind::Turtle: break;   // (PlanSwimmers)
			}
			s.Count = rules.MinFish + static_cast<int>(Mix(h ^ 5u) % static_cast<uint32_t>(std::max(1, rules.MaxFish - rules.MinFish + 1)));
			if (s.Kind == FishKind::Open) s.Count += s.Count / 2;
			// the whole area it swims over must be the same water, deep enough
			float floor = 0.0f;
			if (!Fits(terrain, home, s.Radius + s.Spread + 0.5f, sea, surface, rules.MinDepth, floor)) return false;
			s.Surface = surface;
			s.Top = surface - 0.1f - 0.25f * s.Length;
			s.Bottom = floor + 0.08f + 0.25f * s.Length;
			if (s.Kind == FishKind::Open) s.Bottom = std::max(s.Bottom, s.Top - 3.0f);   // the open water's fish stay where they can be seen
			if (s.Top - s.Bottom < rules.MinRoom) return false;
			for (const FishSchool& o : schools)
				if (glm::distance(o.Home, home) < 0.8f * rules.Spacing) return false;
			schools.push_back(s);
			return true;
		};
		for (const Cell& c : cells)
		{
			if (static_cast<int>(schools.size()) >= rules.MaxSchools) break;
			tryCell(c, false);
		}
		// A small lake may draw no cell by chance: it still has its school, in the first cell of the hashed order that holds one.
		const bool lakeFish = std::any_of(schools.begin(), schools.end(), [](const FishSchool& f) { return f.Kind == FishKind::Lake || f.Kind == FishKind::Trout; });
		if (!lakeFish && rules.LakePerHectare > 0.0f && static_cast<int>(schools.size()) < rules.MaxSchools)
		{
			std::vector<Cell> all;
			for (int j = 0; j < nj; ++j)
				for (int i = 0; i < ni; ++i)
				{
					const float x = lo.x + (static_cast<float>(i) + 0.5f) * cell, z = lo.y + (static_cast<float>(j) + 0.5f) * cell;
					const float level = terrain.GetLakeLevelAt(x, z);
					if (level <= kNoWaterLevel * 0.5f) continue;
					const LakeBody* body = terrain.Water().MoreLakeAt(x, z);
					if (body && body->Sea) continue;
					all.push_back({ Mix(salt ^ Mix(static_cast<uint32_t>(i) * 73856093u ^ static_cast<uint32_t>(j) * 19349663u)), i, j });
				}
			std::sort(all.begin(), all.end(), [](const Cell& a, const Cell& b) { return a.H != b.H ? a.H < b.H : a.J != b.J ? a.J < b.J : a.I < b.I; });
			for (const Cell& c : all)
				if (tryCell(c, true)) break;
		}
		PlanSwimmers(terrain, FishKind::Dolphin, rules.DolphinPods, 40.0f, rules.DolphinDepth, 1e9f, seed, schools);
		PlanSwimmers(terrain, FishKind::Turtle, rules.Turtles, 16.0f, 0.55f, rules.ReefDepth, seed, schools);
		return schools;
	}

	void PoseSchool(const FishSchool& school, double time, std::vector<FishPose>& out)
	{
		const uint32_t seed = school.Seed;
		const float t = static_cast<float>(std::fmod(time, 3600.0));   // (an hour's loop keeps the float precise; nothing repeats visibly)
		// the centre wanders over Home on a slow figure of two sines
		const float w1 = 0.05f + 0.04f * Unit(Mix(seed ^ 11u)), w2 = 0.04f + 0.04f * Unit(Mix(seed ^ 12u));
		const float p1 = kTau * Unit(Mix(seed ^ 13u)), p2 = kTau * Unit(Mix(seed ^ 14u));
		const glm::vec2 centre = school.Home + 0.7071f * school.Radius * glm::vec2(std::sin(t * w1 + p1), std::sin(t * w2 + p2));
		const float band = std::max(school.Top - school.Bottom, 0.0f), mid = 0.5f * (school.Top + school.Bottom);
		const float dir = (Mix(seed ^ 15u) & 1u) ? 1.0f : -1.0f;   // the school circles one way
		if (school.Kind == FishKind::Dolphin)
		{
			// a pod: together round a wide circle over Home, side by side, each leaping out now and then (a leap of LeapSeconds every LeapEvery)
			constexpr float LeapEvery = 24.0f, LeapSeconds = 1.3f;
			const float ringR = 0.8f * school.Radius;
			const float angle = dir * t * school.Speed / ringR + p1;
			const glm::vec2 radial(std::cos(angle), std::sin(angle)), heading = dir * glm::vec2(-radial.y, radial.x);
			const glm::vec2 side(-heading.y, heading.x);
			const glm::vec2 podCentre = school.Home + ringR * radial;
			for (int i = 0; i < school.Count; ++i)
			{
				const uint32_t h = Mix(seed ^ (static_cast<uint32_t>(i) * 0x9E3779B9u));
				const float across = school.Spread * (Unit(Mix(h ^ 1u)) - 0.5f), along = school.Spread * (Unit(Mix(h ^ 2u)) - 0.5f);
				const glm::vec2 xz = podCentre + across * side + along * heading + 0.2f * std::sin(t * 0.5f + kTau * Unit(Mix(h ^ 3u))) * side;
				FishPose pose;
				const float swim = school.Top - 0.25f * std::max(school.Top - school.Bottom, 0.0f) * (0.5f + 0.5f * std::sin(t * 0.4f + kTau * Unit(Mix(h ^ 4u))));
				float y = swim, pitch = 0.08f * std::sin(t * 0.4f + kTau * Unit(Mix(h ^ 4u)));
				const float phase = std::fmod(t + LeapEvery * Unit(Mix(h ^ 5u)), LeapEvery);
				if (phase < LeapSeconds)   // up from where it swims, out of the water and back in, nose up then down
				{
					const float u = phase / LeapSeconds;
					const float top = school.Surface + kDolphinLeap * (0.6f + 0.4f * Unit(Mix(h ^ 6u)));
					y = swim + (top - swim) * std::sin(3.14159265f * u);
					pitch = 0.9f * std::cos(3.14159265f * u);
				}
				pose.Position = { xz.x, y, xz.y };
				pose.Yaw = std::atan2(-heading.y, heading.x);
				pose.Pitch = pitch;
				pose.Beat = std::sin(t * 3.0f + kTau * Unit(Mix(h ^ 8u)));
				out.push_back(pose);
			}
			return;
		}
		for (int i = 0; i < school.Count; ++i)
		{
			const uint32_t h = Mix(seed ^ (static_cast<uint32_t>(i) * 0x9E3779B9u));
			const float r = school.Spread * (0.35f + 0.65f * Unit(Mix(h ^ 1u)));
			const float omega = dir * school.Speed / std::max(r, 0.2f) * (0.9f + 0.2f * Unit(Mix(h ^ 2u)));
			const float a = t * omega + kTau * Unit(Mix(h ^ 3u));
			const float sway = 0.15f * r * std::sin(t * 0.7f + kTau * Unit(Mix(h ^ 4u)));   // they drift in and out a little
			FishPose pose;
			const glm::vec2 radial(std::cos(a), std::sin(a));
			const glm::vec2 xz = centre + (r + sway) * radial;
			const float bob = std::sin(t * (0.3f + 0.2f * Unit(Mix(h ^ 5u))) + kTau * Unit(Mix(h ^ 6u)));
			const float depthShare = Unit(Mix(h ^ 7u)) - 0.5f;
			const float y = mid + band * glm::clamp(0.7f * depthShare + 0.25f * bob, -0.5f, 0.5f);
			pose.Position = { xz.x, y, xz.y };
			// along the circle (the tangent), nose first
			const glm::vec2 tangent = dir * glm::vec2(-radial.y, radial.x);
			pose.Yaw = std::atan2(-tangent.y, tangent.x);
			pose.Pitch = 0.25f * std::cos(t * (0.3f + 0.2f * Unit(Mix(h ^ 5u))) + kTau * Unit(Mix(h ^ 6u))) * (band > 0.3f ? 1.0f : 0.3f);
			pose.Beat = std::sin(t * (6.0f + 4.0f * school.Speed) + kTau * Unit(Mix(h ^ 8u)));
			out.push_back(pose);
		}
	}
}
