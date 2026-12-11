#include "GB/Game/WorkReach.h"
#include "GB/Game/Economy.h"
#include "GB/Game/SettlementPlanner.h"
#include "GB/Game/Trails.h"
#include "GB/Gameplay/Buildings.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

namespace GB
{
	namespace
	{
		// The trail cells that count towards the reach: the paved ones (§D3.7: "celdas de camino pavimentado"), which the clan lays on purpose,
		// not the dirt trails any walk wears
		constexpr TrailTier kPathTier = TrailTier::Paved;
	}

	WorkReach::Area WorkReach::Compute(const ReachRules& r, const glm::vec2& centre, bool settled, int homes, int pathCells, float base)
	{
		Area a;
		a.On = r.On();
		a.Centre = centre;
		a.Settled = settled;
		a.Base = base >= 0.0f ? base : settled ? r.Settled : r.Camp;
		a.Homes = std::max(0, homes);
		a.HomesMetres = r.PerHome * static_cast<float>(std::min(a.Homes, std::max(0, r.HomesMax)));
		a.PathCells = std::max(0, pathCells);
		a.PathMetres = std::min(r.PerPathCell * static_cast<float>(a.PathCells), r.PathMax);
		a.Radius = std::min(a.Base + a.HomesMetres + a.PathMetres, r.Max);
		a.HuntBeyond = r.HuntBeyond;
		return a;
	}

	int WorkReach::TrailCellsWithin(const TribeContext& ctx, const glm::vec2& centre, float radius)
	{
		if (!ctx.Trails || !ctx.Trails->Ready() || radius <= 0.0f) return 0;
		const TrailState& t = *ctx.Trails;
		const int n = t.Side();
		const float cell = std::max(0.01f, t.Cell());
		const glm::vec2 lo = (centre - glm::vec2(radius) - t.Origin()) / cell, hi = (centre + glm::vec2(radius) - t.Origin()) / cell;
		const int i0 = std::clamp(static_cast<int>(std::floor(lo.x)), 0, n - 1), i1 = std::clamp(static_cast<int>(std::floor(hi.x)), 0, n - 1);
		const int j0 = std::clamp(static_cast<int>(std::floor(lo.y)), 0, n - 1), j1 = std::clamp(static_cast<int>(std::floor(hi.y)), 0, n - 1);
		int count = 0;
		for (int j = j0; j <= j1; ++j)
			for (int i = i0; i <= i1; ++i)
			{
				const int index = t.Index(i, j);
				if (static_cast<int>(t.TierAt(index, ctx.Config.Trails)) < static_cast<int>(kPathTier)) continue;
				if (glm::distance(t.Centre(index), centre) <= radius) ++count;
			}
		return count;
	}

	const WorkReach::Area& WorkReach::Now(const TribeContext& ctx) const
	{
		const ReachRules& r = ctx.Config.Econ.Reach;
		const glm::vec2 centre = ctx.Config.Economy.Camp;
		if (!r.On()) { m_Area = Area(); m_Area.Centre = centre; return m_Area; }
		// settled, and the houses with a household that stand
		// (a home counts only in a building that settles: the hut's line and the family houses, never a shelter: a nomad clan keeps its camp's R)
		bool settled = false;
		std::set<std::string> standing;
		for (const TribePlaced& p : ctx.Do.Placements())
		{
			if (!p.Def || !p.State.Done || !p.Def->Settles) continue;
			settled = true;
			standing.insert(p.Name);
		}
		int homes = 0;
		if (ctx.ColonyDo)
			for (const TribeHousehold& h : ctx.ColonyDo->Households())
				if (!h.Home.empty() && !h.Members.empty() && standing.count(h.Home)) ++homes;
		const bool ai = r.Ai > 0.0f && !(ctx.HomeDo && ctx.HomeDo->PlayerClan());
		const float base = ai ? r.Ai : -1.0f;
		// the trail cells inside base + homes (not inside R itself: the paths would count the ring they widen), every kPathSeconds
		const Area core = Compute(r, centre, settled, homes, 0, base);
		if (m_PathAt < 0.0 || ctx.Time - m_PathAt >= kPathSeconds || ctx.Time < m_PathAt)
		{
			m_PathAt = ctx.Time;
			m_Paths = r.PerPathCell > 0.0f && r.PathMax > 0.0f ? TrailCellsWithin(ctx, centre, core.Base + core.HomesMetres) : 0;
		}
		m_Area = Compute(r, centre, settled, homes, m_Paths, base);
		// the telemetry hears when it changes (the measure of O5: what was gathered outside the R of its time)
		if (std::abs(m_Area.Radius - m_ToldRadius) > 0.05f || glm::distance(m_Area.Centre, m_ToldCentre) > 0.05f)
		{
			m_ToldRadius = m_Area.Radius;
			m_ToldCentre = m_Area.Centre;
			if (ctx.ColonyDo)
			{
				char b[96];
				std::snprintf(b, sizeof b, "r=%.1f x=%.1f z=%.1f", static_cast<double>(m_Area.Radius), static_cast<double>(m_Area.Centre.x), static_cast<double>(m_Area.Centre.y));
				ctx.ColonyDo->EmitEvent("reach", std::string(), std::string(), b, "the work reach");
			}
		}
		return m_Area;
	}

	void WorkReach::Bound(const TribeContext& ctx, SitePlacement& where) const
	{
		const Area& a = Now(ctx);
		if (!a.On) return;
		where.ReachCentre = a.Centre;
		where.ReachRadius = a.Radius;
	}

	std::string WorkReach::Line(int clan, const Area& a)
	{
		char b[192];
		std::snprintf(b, sizeof b, "reach clan=%d r=%.1f center=%.1f,%.1f settled=%d base=%.0f homes=%d path=%.1f%s", clan, static_cast<double>(a.Radius),
			static_cast<double>(a.Centre.x), static_cast<double>(a.Centre.y), a.Settled ? 1 : 0, static_cast<double>(a.Base), a.Homes, static_cast<double>(a.PathMetres),
			a.On ? "" : " off");
		return b;
	}

	std::string WorkReach::Why(const Area& a, const glm::vec2& at, float beyond)
	{
		if (a.Within(at, beyond)) return {};
		char b[128];
		std::snprintf(b, sizeof b, "%s (%.0f m from the camp, the reach is %.0f m)", kOutside, static_cast<double>(glm::distance(at, a.Centre)), static_cast<double>(a.Radius + beyond));
		return b;
	}
}
