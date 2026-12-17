#include "GB/Game/WorkReach.h"
#include "GB/Game/ClanExplore.h"
#include "GB/Game/Economy.h"
#include "GB/Game/Households.h"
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

	WorkReach::Area WorkReach::Compute(const ReachRules& r, const glm::vec2& centre, bool settled, int homes, int pathCells, float quality, int people)
	{
		Area a;
		a.On = r.On();
		a.Centre = centre;
		a.Settled = settled;
		a.Base = settled ? r.Settled : r.Camp;
		a.Homes = std::max(0, homes);
		a.HomesMetres = r.PerHome * static_cast<float>(std::min(a.Homes, std::max(0, r.HomesMax)));
		a.PathCells = std::max(0, pathCells);
		a.PathMetres = std::min(r.PerPathCell * static_cast<float>(a.PathCells), r.PathMax);
		a.Quality = settled ? std::clamp(quality, 0.0f, 1.0f) : 0.0f;
		a.QualityMetres = r.PerQuality * a.Quality;
		a.People = std::max(0, people);
		a.PeopleMetres = settled ? std::min(r.PerPerson * static_cast<float>(std::max(0, a.People - r.PeopleFrom)), r.PeopleMax) : 0.0f;
		a.Radius = std::min(a.Base + a.HomesMetres + a.PathMetres + a.QualityMetres, r.Max) + a.PeopleMetres;
		a.HuntBeyond = r.HuntBeyond;
		a.GatherBeyond = settled && r.GatherBeyondSettled >= 0.0f ? r.GatherBeyondSettled : r.GatherBeyond;   // UNI-3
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
		// settled (UNI-2: the clan's one state, its exploration's), and the houses with a household that stand
		// (a home counts only in a building that settles: the hut's line and the family houses, never a shelter: a nomad clan keeps its camp's R)
		const ExplorationState* explore = ctx.Explore ? &ctx.Explore->State() : nullptr;
		const bool settled = explore && explore->Settled;
		std::set<std::string> standing;
		for (const TribePlaced& p : ctx.Do.Placements())
			if (p.Def && p.State.Done && p.Def->Settles) standing.insert(p.Name);
		int homes = 0;
		if (ctx.ColonyDo)
			for (const TribeHousehold& h : ctx.ColonyDo->Households())
				if (!h.Home.empty() && !h.Members.empty() && standing.count(h.Home)) ++homes;
		// every kPathSeconds (and when the clan settles): the trail cells inside base + homes (not inside R itself: the paths would count the ring
		// they widen), and the quality of life once settled, reached over qualityDays (B's village that grows in place as far as its life is good)
		if (m_PathAt < 0.0 || ctx.Time - m_PathAt >= kPathSeconds || ctx.Time < m_PathAt || settled != m_PathSettled)
		{
			m_PathAt = ctx.Time;
			m_PathSettled = settled;
			m_Quality = 0.0f;
			if (settled && r.PerQuality > 0.0f && ctx.Homes)
			{
				const double day = static_cast<double>(std::max(1.0f, ctx.Config.Seasons.Climate.DaySeconds));
				const float days = static_cast<float>(std::max(0.0, ctx.Time - explore->SettledSince) / day);
				m_Quality = ctx.Homes->QualityOfLife(ctx) * std::clamp(days / std::max(0.01f, r.QualityDays), 0.0f, 1.0f);
			}
			const Area core = Compute(r, centre, settled, homes, 0);
			m_Paths = r.PerPathCell > 0.0f && r.PathMax > 0.0f ? TrailCellsWithin(ctx, centre, core.Base + core.HomesMetres) : 0;
		}
		int alive = 0;
		for (const TribeMember& m : ctx.Members) if (!m.Dead) ++alive;
		m_Area = Compute(r, centre, settled, homes, m_Paths, m_Quality, alive);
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
		std::snprintf(b, sizeof b, "reach clan=%d r=%.1f center=%.1f,%.1f settled=%d base=%.0f homes=%d path=%.1f gather=%.0f%s", clan, static_cast<double>(a.Radius),
			static_cast<double>(a.Centre.x), static_cast<double>(a.Centre.y), a.Settled ? 1 : 0, static_cast<double>(a.Base), a.Homes, static_cast<double>(a.PathMetres),
			static_cast<double>(a.GatherBeyond), a.On ? "" : " off");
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
