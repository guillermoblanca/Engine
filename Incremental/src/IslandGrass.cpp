#include "IslandGrass.h"
#include "IslandShape.h"
#include <algorithm>
#include <cmath>

namespace GB::Incremental
{
	namespace
	{
		float Smooth(float e0, float e1, float x)
		{
			const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}

		float Hash01(int a, int b, unsigned seed)
		{
			unsigned n = static_cast<unsigned>(a) * 73856093u ^ static_cast<unsigned>(b) * 19349663u ^ seed * 83492791u;
			n = (n << 13u) ^ n;
			n = n * (n * n * 15731u + 789221u) + 1376312589u;
			return static_cast<float>(n & 0x7fffffffu) / 2147483647.0f;
		}

		// value noise on a grid of `cell` metres, 0..1
		float Noise(float x, float z, float cell, unsigned seed)
		{
			const float fx = x / cell, fz = z / cell;
			const int ix = static_cast<int>(std::floor(fx)), iz = static_cast<int>(std::floor(fz));
			float tx = fx - static_cast<float>(ix), tz = fz - static_cast<float>(iz);
			tx = tx * tx * (3.0f - 2.0f * tx);
			tz = tz * tz * (3.0f - 2.0f * tz);
			const float a = Hash01(ix, iz, seed), b = Hash01(ix + 1, iz, seed), c = Hash01(ix, iz + 1, seed), d = Hash01(ix + 1, iz + 1, seed);
			return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * tz;
		}

		float SegmentDistance(glm::vec2 p, glm::vec2 a, glm::vec2 b)
		{
			const glm::vec2 ab = b - a;
			const float len2 = glm::dot(ab, ab);
			const float t = len2 > 0.0f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
			return glm::length(p - (a + ab * t));
		}

		// a tree, a shrub: grass grows under it, round its trunk only
		bool IsPlant(const std::string& id) { return id.rfind("pine", 0) == 0 || id == "cypress" || id == "olive" || id == "shrub"; }
	}

	GrassQuality ParseGrassQuality(const std::string& text)
	{
		if (text == "off" || text == "0") return GrassQuality::Off;
		if (text == "low") return GrassQuality::Low;
		if (text == "high") return GrassQuality::High;
		if (text == "ultra") return GrassQuality::Ultra;
		return GrassQuality::Medium;
	}

	const char* GrassQualityName(GrassQuality quality)
	{
		switch (quality)
		{
		case GrassQuality::Off: return "off";
		case GrassQuality::Low: return "low";
		case GrassQuality::High: return "high";
		case GrassQuality::Ultra: return "ultra";
		default: return "medium";
		}
	}

	GrassQuality NextGrassQuality(GrassQuality quality)
	{
		switch (quality)
		{
		case GrassQuality::Medium: return GrassQuality::High;
		case GrassQuality::High: return GrassQuality::Ultra;
		case GrassQuality::Ultra: return GrassQuality::Off;
		case GrassQuality::Off: return GrassQuality::Low;
		default: return GrassQuality::Medium;
		}
	}

	IslandGrassGround::IslandGrassGround(const Content& content, const Terrain& terrain, const std::vector<Placement>& placements)
		: m_Desc(&content.Island), m_Terrain(&terrain)
	{
		const Heightmap& hm = terrain.GetHeightmap();
		m_Min = hm.GetMin();
		m_Side = static_cast<int>(std::ceil(hm.GetSize() / m_Cell)) + 1;
		m_Mask.assign(static_cast<size_t>(m_Side) * static_cast<size_t>(m_Side), 0);
		auto mark = [&](float x, float z) {
			const int i = static_cast<int>(std::floor((x - m_Min.x) / m_Cell)), j = static_cast<int>(std::floor((z - m_Min.y) / m_Cell));
			if (i >= 0 && j >= 0 && i < m_Side && j < m_Side) m_Mask[static_cast<size_t>(j) * static_cast<size_t>(m_Side) + static_cast<size_t>(i)] = 1;
		};
		for (const Placement& p : placements)
		{
			const auto it = content.Elements.find(p.Element);
			if (it == content.Elements.end()) continue;
			const Element& e = it->second;
			if (e.Kind == "tool" || p.Element == "helper_bot" || p.Element == "bot_porter") continue;   // (things that move)
			if (IsPlant(p.Element) || e.Height <= 0.12f)
			{
				// (a tree round its trunk; a flat cover, the dirt patch or the cobbles, is a round blot as wide as its footprint's longer side)
				const float r = e.Height <= 0.12f ? 0.5f * std::max(e.Footprint.x, e.Footprint.y) * p.Scale + 0.15f : (std::max(e.Obstacle, 0.25f) + 0.1f) * p.Scale;
				for (float dz = -r; dz <= r; dz += m_Cell * 0.5f)
					for (float dx = -r; dx <= r; dx += m_Cell * 0.5f)
						if (dx * dx + dz * dz <= r * r) mark(p.X + dx, p.Z + dz);
				continue;
			}
			// the footprint, turned by the yaw like StandHeight, wider by a blade's reach: the whole plot of the house in every phase (its own
			// floors, the shed's boards, the furniture are all inside it), and no blade at the edge of a floor leans over its boards
			const float yaw = glm::radians(p.Yaw);
			const glm::vec2 ax{ std::cos(yaw), -std::sin(yaw) }, az{ std::sin(yaw), std::cos(yaw) };
			const glm::vec2 half = 0.5f * p.Scale * glm::vec2(e.Floor.z, e.Floor.w) + glm::vec2(kFootprintReach), mid = p.Scale * glm::vec2(e.Floor);
			for (float v = -half.y; v <= half.y; v += m_Cell * 0.5f)
				for (float u = -half.x; u <= half.x; u += m_Cell * 0.5f)
				{
					const glm::vec2 w = glm::vec2(p.X, p.Z) + ax * (mid.x + u) + az * (mid.y + v);
					mark(w.x, w.y);
				}
		}
	}

	void IslandGrassGround::Clear(glm::vec2 at, glm::vec2 size, float yawDegrees)
	{
		const float yaw = glm::radians(yawDegrees);
		const glm::vec2 ax{ std::cos(yaw), -std::sin(yaw) }, az{ std::sin(yaw), std::cos(yaw) }, half = 0.5f * size;
		for (float v = -half.y; v <= half.y; v += m_Cell * 0.5f)
			for (float u = -half.x; u <= half.x; u += m_Cell * 0.5f)
			{
				const glm::vec2 cell = glm::floor((at + ax * u + az * v - m_Min) / m_Cell);
				const int i = static_cast<int>(cell.x), j = static_cast<int>(cell.y);
				if (i >= 0 && j >= 0 && i < m_Side && j < m_Side) m_Mask[static_cast<size_t>(j) * static_cast<size_t>(m_Side) + static_cast<size_t>(i)] = 1;
			}
	}

	bool IslandGrassGround::InFootprint(float x, float z) const
	{
		const int i = static_cast<int>(std::floor((x - m_Min.x) / m_Cell)), j = static_cast<int>(std::floor((z - m_Min.y) / m_Cell));
		if (i < 0 || j < 0 || i >= m_Side || j >= m_Side) return false;
		return m_Mask[static_cast<size_t>(j) * static_cast<size_t>(m_Side) + static_cast<size_t>(i)] != 0;
	}

	float IslandGrassGround::MeadowAt(float x, float z) const
	{
		if (InFootprint(x, z)) return 0.0f;
		const IslandDesc& desc = *m_Desc;
		if (m_Terrain->GetHeight(x, z) < desc.SeaLevel + 0.3f) return 0.0f;
		const float meadow = m_Terrain->SurfaceLayerWeight(SurfaceLayerKind::Dry, x, z) + m_Terrain->SurfaceLayerWeight(SurfaceLayerKind::Grass, x, z);
		// (well inside the meadow only: the path's earth, the sand and the rock keep a clean edge, which the ground's blades fray)
		float d = Smooth(0.5f, 0.85f, meadow);
		if (d <= 0.0f) return 0.0f;
		const glm::vec2 plan{ x, -z };   // (the plan: X = x, Z = -y)
		if (desc.Stream.size() >= 2)   // not in the stream's channel
		{
			float s = 1e9f;
			for (size_t i = 1; i < desc.Stream.size(); ++i) s = std::min(s, SegmentDistance(plan, desc.Stream[i - 1], desc.Stream[i]));
			d *= Smooth(desc.StreamWidth * 0.5f, desc.StreamWidth * 0.5f + 0.6f, s);
		}
		return d;
	}

	float IslandGrassGround::DensityAt(float x, float z) const
	{
		const float d = MeadowAt(x, z);
		if (d <= 0.0f) return 0.0f;
		const IslandDesc& desc = *m_Desc;
		// tufts and thin places (~2.5 m), thicker where it is green
		const float tufts = Noise(x, z, 2.5f, desc.Seed + 601u) * 0.6f + Noise(x, z, 0.9f, desc.Seed + 607u) * 0.4f;
		const float green = MeadowGreen(desc, { x, -z });
		return d * std::clamp(0.25f + 0.95f * tufts + 0.25f * green, 0.0f, 1.0f);
	}

	LawnParams MakeIslandLawnParams(const std::shared_ptr<const IslandGrassGround>& ground)
	{
		const Heightmap& hm = ground->GetTerrain().GetHeightmap();
		LawnParams lp;
		lp.Seed = 22;
		lp.Center = hm.GetMin() + glm::vec2(hm.GetSize() * 0.5f);
		lp.Size = hm.GetSize();
		lp.Height = { 0.07f, 0.20f };
		lp.Width = 0.0036f;
		// the green of the south at the end of summer: olive, with blades of straw among it (linear)
		lp.Fresh = { 0.235f, 0.25f, 0.066f };
		lp.Deep = { 0.112f, 0.132f, 0.036f };
		lp.Dry = { 0.54f, 0.42f, 0.21f };
		lp.DryShare = 0.08f;
		lp.Lush = { 0.72f, 0.90f, 0.70f };
		const IslandDesc* desc = &ground->GetDesc();
		lp.GroundFn = [ground, desc](float x, float z)
		{
			LawnParams::Ground g;
			const Terrain& terrain = ground->GetTerrain();
			g.Height = terrain.GetHeight(x, z);
			g.Cover = ground->MeadowAt(x, z);
			if (g.Cover <= 0.0f) return g;
			g.Cover *= Smooth(0.82f, 0.9f, terrain.GetHeightmap().GetNormal(x, z).y);   // (none on a slope of more than some 33 degrees)
			const float green = MeadowGreen(*desc, { x, -z });
			const float patch = Noise(x, z, 3.5f, desc->Seed + 613u), small = Noise(x, z, 0.8f, desc->Seed + 607u);
			g.Cover *= std::clamp(0.7f + 0.6f * small + 0.3f * green, 0.0f, 1.0f);
			g.Length = std::clamp(0.34f + 0.36f * Smooth(0.25f, 0.8f, patch) + 0.16f * green, 0.0f, 1.0f) * std::clamp(0.5f + 0.5f * g.Cover, 0.0f, 1.0f);   // (shorter toward its edges)
			g.Dry = std::clamp(0.62f * (1.0f - green) * (0.45f + 0.9f * patch), 0.0f, 0.8f);
			g.Lush = green;
			return g;
		};
		return lp;
	}

	GrassParams MakeIslandGrassParams(const std::shared_ptr<const IslandGrassGround>& ground, GrassQuality quality)
	{
		const Terrain& terrain = ground->GetTerrain();
		const Heightmap& hm = terrain.GetHeightmap();
		GrassParams gp;
		gp.Seed = 22;
		gp.Center = hm.GetMin() + glm::vec2(hm.GetSize() * 0.5f);
		gp.Size = hm.GetSize();
		gp.ChunkSize = 10.0f;
		switch (quality)
		{
		case GrassQuality::Off:
		case GrassQuality::Ultra: gp.Density = 0.0f; gp.DrawDistance = 0.0f; break;
		case GrassQuality::Low: gp.Density = 16.0f; gp.DrawDistance = 22.0f; break;
		case GrassQuality::High: gp.Density = 50.0f; gp.DrawDistance = 42.0f; break;
		default: gp.Density = 34.0f; gp.DrawDistance = 32.0f; break;
		}
		// a dry mediterranean sward: short, fine, straw and olive (linear colours; the ground's Dry and Grass under it)
		gp.Height = { 0.08f, 0.28f };
		gp.Width = 0.03f;
		gp.Lean = 0.3f;
		gp.BaseColor = { 0.10f, 0.09f, 0.035f };
		gp.TipColor = { 0.40f, 0.36f, 0.15f };
		gp.DryColor = { 0.56f, 0.45f, 0.21f };
		gp.DryAmount = 0.3f;
		gp.MaxSlopeDegrees = 30.0f;
		gp.TrailBend = 0.0f;
		const Terrain* t = &terrain;
		gp.HeightFn = [t](float x, float z) { return t->GetHeight(x, z); };
		gp.NormalFn = [t](float x, float z) { return t->GetHeightmap().GetNormal(x, z); };
		gp.DensityFn = [ground](float x, float z) { return ground->DensityAt(x, z); };
		const IslandDesc* desc = &ground->GetDesc();
		gp.TintFn = [desc](float x, float z)
		{
			const float green = MeadowGreen(*desc, { x, -z });
			// the green patches an olive green; the rest sun-cured, half its blades straw
			const glm::vec3 tint = glm::mix(glm::vec3(1.06f, 1.0f, 0.86f), glm::vec3(0.78f, 1.06f, 0.72f), green);
			return glm::vec4(tint, 0.55f * (1.0f - green));
		};
		gp.HeightScaleFn = [desc](float x, float z)
		{
			const float clump = Smooth(0.3f, 0.8f, Noise(x, z, 3.5f, desc->Seed + 613u));
			return 0.6f + 0.9f * clump + 0.4f * MeadowGreen(*desc, { x, -z });
		};
		return gp;
	}
}
