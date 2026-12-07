#include "GB/World/Water/WaterField.h"
#include "GB/World/PathGeometry.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	RiverSample ProbeRiverSegment(const RiverData& river, size_t k, float x, float z)
	{
		const auto& P = river.Points;
		const glm::vec2 a(P[k].x, P[k].z), ab = glm::vec2(P[k + 1].x, P[k + 1].z) - a;
		const float tt = SegmentParameter(glm::vec2(x, z), a, ab);
		RiverSample s;
		s.Distance = glm::length(glm::vec2(x, z) - (a + ab * tt));
		s.Level = glm::mix(P[k].y, P[k + 1].y, tt);
		s.Segment = k;
		s.T = tt;
		s.HalfWidth = river.HalfWidthAt(k, tt);
		s.Direction = ab;
		s.Found = true;
		return s;
	}

	RiverSample NearestRiverPoint(const RiverData& river, float x, float z)
	{
		RiverSample best;
		for (size_t k = 0; k + 1 < river.Points.size(); ++k)
		{
			const RiverSample s = ProbeRiverSegment(river, k, x, z);
			if (s.Distance < best.Distance) best = s;
		}
		return best;
	}

	std::vector<const RiverData*> WaterField::Rivers() const
	{
		std::vector<const RiverData*> all;
		if (!m_River.Points.empty()) all.push_back(&m_River);
		for (const RiverData& r : m_MoreRivers) if (r.Points.size() >= 2) all.push_back(&r);
		return all;
	}

	const RiverData* WaterField::RiverOf(const RiverSample& s) const
	{
		if (!s.Found) return nullptr;
		if (s.River == 0) return m_River.Points.empty() ? nullptr : &m_River;
		const size_t k = static_cast<size_t>(s.River - 1);
		return k < m_MoreRivers.size() ? &m_MoreRivers[k] : nullptr;
	}

	RiverSample WaterField::NearestRiver(float x, float z) const
	{
		RiverSample best = NearestRiverPoint(m_River, x, z);
		for (size_t r = 0; r < m_MoreRivers.size(); ++r)
		{
			RiverSample s = NearestRiverPoint(m_MoreRivers[r], x, z);
			s.River = static_cast<int>(r) + 1;
			if (s.Found && s.Distance < best.Distance) best = s;
		}
		return best;
	}

	void WaterField::BuildRiverIndex()
	{
		m_IndexCells.clear();
		m_IndexW = m_IndexH = 0;
		std::vector<const RiverData*> rivers;   // (by their index in RiverSample::River: the main one is 0 even when it is empty)
		rivers.push_back(&m_River);
		for (const RiverData& r : m_MoreRivers) rivers.push_back(&r);
		bool any = false;
		float widest = 0.0f;
		glm::vec2 lo(1e30f), hi(-1e30f);
		for (const RiverData* r : rivers)
		{
			if (r->Points.size() < 2) continue;
			any = true;
			widest = std::max(widest, r->HalfWidth);
			for (const float w : r->HalfWidths) widest = std::max(widest, w);
			for (const glm::vec3& p : r->Points) { lo = glm::min(lo, glm::vec2(p.x, p.z)); hi = glm::max(hi, glm::vec2(p.x, p.z)); }
		}
		if (!any) return;
		m_IndexReach = 1.2f * widest;
		m_IndexMin = lo - glm::vec2(m_IndexReach + 1.0f);
		const glm::vec2 size = hi - lo + glm::vec2(2.0f * (m_IndexReach + 1.0f));
		m_IndexW = static_cast<int>(std::ceil(size.x / m_IndexCell)) + 1;
		m_IndexH = static_cast<int>(std::ceil(size.y / m_IndexCell)) + 1;
		m_IndexCells.assign(static_cast<size_t>(m_IndexW) * static_cast<size_t>(m_IndexH), {});
		for (size_t r = 0; r < rivers.size(); ++r)
		{
			const auto& P = rivers[r]->Points;
			for (size_t k = 0; k + 1 < P.size(); ++k)
			{
				// the cells the segment's box, grown by the reach, touches (a cell is listed whole: every point of it is covered)
				const glm::vec2 a(P[k].x, P[k].z), b(P[k + 1].x, P[k + 1].z);
				const glm::vec2 smin = glm::min(a, b) - glm::vec2(m_IndexReach) - m_IndexMin, smax = glm::max(a, b) + glm::vec2(m_IndexReach) - m_IndexMin;
				const int i0 = std::max(0, static_cast<int>(std::floor(smin.x / m_IndexCell))), i1 = std::min(m_IndexW - 1, static_cast<int>(std::floor(smax.x / m_IndexCell)));
				const int j0 = std::max(0, static_cast<int>(std::floor(smin.y / m_IndexCell))), j1 = std::min(m_IndexH - 1, static_cast<int>(std::floor(smax.y / m_IndexCell)));
				const unsigned code = static_cast<unsigned>(r) << 24 | static_cast<unsigned>(k);
				for (int j = j0; j <= j1; ++j)
					for (int i = i0; i <= i1; ++i) m_IndexCells[static_cast<size_t>(j) * static_cast<size_t>(m_IndexW) + static_cast<size_t>(i)].push_back(code);
			}
		}
	}

	RiverSample WaterField::NearestRiverInBand(float x, float z) const
	{
		// Exact where it matters: a segment within the reach of the point is filed in its cell, so if the nearest of the cell's segments is
		// within the reach it is the nearest of all (and the first of equals, as NearestRiverPoint, since the cell lists them in order).
		if (m_IndexCells.empty()) return {};
		const int i = static_cast<int>(std::floor((x - m_IndexMin.x) / m_IndexCell)), j = static_cast<int>(std::floor((z - m_IndexMin.y) / m_IndexCell));
		if (i < 0 || j < 0 || i >= m_IndexW || j >= m_IndexH) return {};
		RiverSample best;
		for (const unsigned code : m_IndexCells[static_cast<size_t>(j) * static_cast<size_t>(m_IndexW) + static_cast<size_t>(i)])
		{
			const unsigned r = code >> 24, k = code & 0xFFFFFFu;
			RiverSample s = ProbeRiverSegment(r == 0 ? m_River : m_MoreRivers[r - 1], k, x, z);
			s.River = static_cast<int>(r);
			if (s.Distance < best.Distance) best = s;
		}
		return best.Found && best.Distance <= m_IndexReach ? best : RiverSample{};
	}

	glm::vec2 WaterField::RiverFlow(float x, float z) const
	{
		const RiverSample s = NearestRiver(x, z);
		const RiverData* river = RiverOf(s);
		if (!river || s.Distance > s.HalfWidth * 1.1f || glm::length(s.Direction) < 1e-6f || river->Speed.size() != river->Points.size()) return glm::vec2(0.0f);
		const float speed = glm::mix(river->Speed[s.Segment], river->Speed[s.Segment + 1], s.T);
		const float edge = glm::clamp(s.Distance / s.HalfWidth, 0.0f, 1.0f);
		return glm::normalize(s.Direction) * speed * (1.0f - 0.65f * edge * edge);
	}

	float WaterField::LevelNear(float x, float z, float lakeReach, float riverReach) const
	{
		float level = kNoWaterLevel;
		if (m_Lake.Present && glm::distance(glm::vec2(x, z), m_Lake.Center) < m_Lake.Radius * lakeReach) level = m_Lake.Level;
		if (!m_IndexCells.empty())
		{
			const RiverSample s = NearestRiver(x, z);
			if (s.Distance < s.HalfWidth * riverReach) level = std::max(level, s.Level);
		}
		return level;
	}

	std::vector<const LakeBody*> WaterField::Lakes() const
	{
		std::vector<const LakeBody*> all;
		if (m_Lake.Present) all.push_back(&m_Lake);
		for (const LakeBody& lake : m_MoreLakes) if (lake.Present) all.push_back(&lake);
		return all;
	}

	void WaterField::AddLake(LakeBody lake)
	{
		// the box of what Covers can say yes to: the mask's samples and half a spacing around them (Contains rounds to the nearest), or the
		// outline's widest radius for a lake that is its disc (a little wider: the box only has to hold it)
		glm::vec4 box;
		if (!lake.Mask.Empty())
		{
			const LakeMask& m = lake.Mask;
			const float half = 0.5f * m.Spacing + 1e-3f;
			box = { m.Origin.x - half, m.Origin.y - half, m.Origin.x + static_cast<float>(m.W - 1) * m.Spacing + half, m.Origin.y + static_cast<float>(m.H - 1) * m.Spacing + half };
		}
		else
		{
			const float r = lake.Radius * (1.0f + std::abs(lake.Outline.Irregularity)) * 1.01f + 1e-3f;
			box = { lake.Center.x - r, lake.Center.y - r, lake.Center.x + r, lake.Center.y + r };
		}
		m_MoreBoxes.push_back(box);
		m_MoreLakes.push_back(std::move(lake));
	}

	const LakeBody* WaterField::MoreLakeAt(float x, float z) const
	{
		for (size_t k = 0; k < m_MoreLakes.size(); ++k)
		{
			const glm::vec4& b = m_MoreBoxes[k];
			if (x < b.x || z < b.y || x > b.z || z > b.w) continue;
			if (m_MoreLakes[k].Covers({ x, z })) return &m_MoreLakes[k];
		}
		return nullptr;
	}

	float WaterField::LakeLevelAt(float x, float z) const
	{
		// (Lakes() in order -- the main lake, then the others -- without building the list)
		if (m_Lake.Covers({ x, z })) return m_Lake.Level;
		const LakeBody* lake = MoreLakeAt(x, z);
		return lake ? lake->Level : kNoWaterLevel;
	}
}
