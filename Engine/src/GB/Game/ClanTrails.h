#pragma once
// T5c: the clan's part of the trails (the grid and its rules are Trails.h): reading the members' walks, the fading, marking a stretch to pave,
// the "pave" option (carried out and finished here) and telling the navigation what changed.
//
// T10 K6: out of Tribe (it was the tribe's part of Trails.cpp), a component on the TribeContext (TribeContext.h). It owns the grid (saved by
// the tribe under "trails", only once it is Ready) and the host's hook for the navigation; it keeps no reference to the tribe. The tribe's
// StepTrails, TrailOptions, ExecuteTrails, FinishTrails, ReplaceTrails, TrailPace and TrailsReport call these in one line, at the same places.
#include "GB/Game/Trails.h"
#include "GB/Game/TribeContext.h"
#include <functional>
#include <glm/glm.hpp>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GB
{
	struct UtilityOption;

	class ClanTrails
	{
	public:
		const TrailState& State() const { return m_Trails; }
		TrailState& State() { return m_Trails; }
		// Who reads the ground again when a trail's tier changes (Tribe::SetTrailNavigation). It never holds the tribe.
		void SetNavigation(std::function<void(const glm::vec2& min, const glm::vec2& max)> refresh) { m_TrailNav = std::move(refresh); }

		float Pace(const TribeContext& ctx, const glm::vec2& at) const;   // how fast a member walks at `at` (1: off a trail, or trails off)
		std::string Report(const TribeContext& ctx) const;
		// The members' walks wear the grid, it fades, the clan marks a stretch to pave, and the navigation hears what changed (Update).
		void Step(TribeContext& ctx, float dt);
		void Options(TribeContext& ctx, TribeMember& m, std::vector<UtilityOption>& opts);   // "pave" (Decide, phase A)
		bool Execute(TribeContext& ctx, TribeMember& m, const UtilityOption& o);
		bool Finish(TribeContext& ctx, TribeMember& m, const std::string& job);   // false: not "pave"
		// A load or a clear: the navigation reads again the ground of the old grid and of the new one.
		void Replace(TrailState&& next);

	private:
		void PlanPaving(TribeContext& ctx, float dt);
		int PaveSurplus(const TribeContext& ctx, const std::string& item) const;
		std::set<std::pair<int, int>> TrailNavBlocks(bool all);   // the navigation blocks under the cells whose tier changed (all: under every trail)
		void TellTrailNav(const std::set<std::pair<int, int>>& blocks);
		void FlushTrailNav(bool all);

		TrailState m_Trails;          // the worn ground and the stretch to pave (saved by the tribe under "trails")
		std::function<void(const glm::vec2&, const glm::vec2&)> m_TrailNav;   // SetNavigation
	};
}
