#pragma once
// O5 (documentation/01_diseno/ARRANQUE_NOMADA.md §D3.7): the clan's work reach, a circle round its camp (Config.Economy.Camp) inside which it
// works. The rules are data (rules/economy.json "reach", ReachRules in GB/Game/Economy.h):
//
//   R = (settled ? settled : camp) + perHome x min(houses with a household that stand and settle, homesMax) + min(perPathCell x trail cells inside, pathMax),
//   at most max. Settled: a building with "settles" (BuildingDef::Settles: the hut and the houses that take its place) stands.
//   reach.ai > 0: a clan of the AI (not the player's) uses that as its base instead (a wider ring if the AI cannot live with the player's).
//
// What reads it: the nodes a member weighs for gathering (ClanPerception::Scan: a node of a resource kind outside R is not there for the work),
// the hunt (Tribe::HuntAllowed: up to R + huntBeyond), the player's marks and orders on nodes (ColonyDesignations, ColonyOrders "use"), the
// sites (SitePlacement::ReachRadius, checked in SiteFits: the planner's and the player's) and the player's farm zones (FarmZones). Refused:
// the reason starts with kOutside ("outside_reach"). Exploring is never bounded; the travel food (§D3.12, O11) and the outposts (§D3.13, O14)
// will widen it here (Area grows a part each; Within stays the one test).
//
// A component on the TribeContext (ctx.Reach; T10: no code of it in the tribe). It keeps no reference to the tribe and saves nothing: the
// buildings, the homes and the trails give it back. Read each call (the placements are cached by the tribe), but the trail cells only every
// kPathSeconds of the clan's clock. When R or its centre changes it tells the telemetry (event "reach", result "r=<R> x=<x> z=<z>").
#include "GB/Game/TribeContext.h"
#include <glm/glm.hpp>
#include <string>

namespace GB
{
	struct ReachRules;
	struct SitePlacement;   // (GB/Game/SettlementPlanner.h)

	class WorkReach
	{
	public:
		static constexpr const char* kOutside = "outside_reach";   // the id of the reason a place outside the reach is refused (the UI words it)
		static constexpr double kPathSeconds = 10.0;                // how often the trail cells inside are counted again

		struct Area
		{
			bool On = false;            // the rules have a reach (else every place is within)
			glm::vec2 Centre{ 0.0f };   // the camp
			float Radius = 0.0f;        // R
			bool Settled = false;
			float Base = 0.0f;          // camp, settled (or the AI's)
			int Homes = 0;              // houses with a household that stand and settle (BuildingDef::Settles; the metres count homesMax at most)
			float HomesMetres = 0.0f;
			int PathCells = 0;          // trail cells inside base + homes
			float PathMetres = 0.0f;
			float HuntBeyond = 0.0f;    // a hunt follows its prey this much past R
			bool Within(const glm::vec2& p, float beyond = 0.0f) const { return !On || glm::distance(p, Centre) <= Radius + beyond; }
		};

		// The formula alone (the reach_rules test): `base` < 0 takes camp or settled from the rules.
		static Area Compute(const ReachRules& rules, const glm::vec2& centre, bool settled, int homes, int pathCells, float base = -1.0f);
		// The reach of now, refreshed (see above). With no reach in the rules: an Area that is not On.
		// (const: a cache of the clan's own; the hosts ask it as tribe.Reach().Now(tribe.Context()))
		const Area& Now(const TribeContext& ctx) const;
		// The line of `game reach` and of GBSim's report (stable: the tests and the UI read it):
		// "reach clan=<id> r=<R> center=<x>,<z> settled=<0|1> base=<base> homes=<n> path=<metres>"
		static std::string Line(int clan, const Area& a);
		// A site's placement bounded by the reach of now (SitePlacement::ReachRadius; nothing when the rules have none).
		void Bound(const TribeContext& ctx, SitePlacement& where) const;
		// "" when `at` is within (plus `beyond`), else "outside_reach (<d> m from the camp, the reach is <R> m)".
		static std::string Why(const Area& a, const glm::vec2& at, float beyond = 0.0f);

	private:
		static int TrailCellsWithin(const TribeContext& ctx, const glm::vec2& centre, float radius);
		mutable Area m_Area;
		mutable double m_PathAt = -1.0;
		mutable int m_Paths = 0;
		mutable float m_ToldRadius = -1.0f;
		mutable glm::vec2 m_ToldCentre{ 0.0f };
	};
}
