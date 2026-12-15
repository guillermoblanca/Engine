#pragma once
// O5 (documentation/01_diseno/ARRANQUE_NOMADA.md §D3.7): the clan's work reach, a circle round its camp (Config.Economy.Camp) inside which it
// works. The rules are data (rules/economy.json "reach", ReachRules in GB/Game/Economy.h):
//
//   R = (settled ? settled : camp) + perHome x min(houses with a household that stand and settle, homesMax) + min(perPathCell x trail cells inside, pathMax)
//       + (settled ? perQuality x quality of life x min(1, days settled / qualityDays) : 0), at most max.
//   Settled (UNI-2: one state, the clan's exploration's, ExplorationState::Settled; GB/Game/ClanExplore.h): the clan settled where the player said
//   (SettleAt, "a home here"), or where it stood when its first building with "settles" stood (BuildingDef::Settles: the hut and the houses that
//   take its place), or by itself, a clan of the AI, by MigrationRules::Rooted. The quality of life: Households::QualityOfLife (B's village that
//   grows in place as far as its life is good). One rule for the player's clan and the AI's.
//
// What reads it: the nodes a member weighs for gathering (ClanPerception::Scan, WhyNot and Tribe::KnowsNodeOf: UNI-3, up to R + GatherBeyond, a
// gathering trip past the ring; farther it is not there for the work and the member may look for nearer ones; exploring is never bounded),
// the hunt (Tribe::HuntAllowed: up to R + huntBeyond), the player's marks and orders on nodes (ColonyDesignations, ColonyOrders "use"), the
// sites (SitePlacement::ReachRadius, checked in SiteFits: the planner's and the player's; Tribe::VillageReach is R), the player's farm zones
// (FarmZones), the works on the ground (Earthworks), the trees felled (Felling: the player's mark and the clan's own supply) and those planted
// (Forestry: at most R from the camp). Refused:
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
			float Base = 0.0f;          // camp or settled
			int Homes = 0;              // houses with a household that stand and settle (BuildingDef::Settles; the metres count homesMax at most)
			float HomesMetres = 0.0f;
			int PathCells = 0;          // trail cells inside base + homes
			float PathMetres = 0.0f;
			float Quality = 0.0f;       // settled: the quality of life x the share of qualityDays settled, 0..1 (UNI-2)
			float QualityMetres = 0.0f;
			int People = 0;             // the living (their metres count settled, past ReachRules::PeopleFrom)
			float PeopleMetres = 0.0f;
			float HuntBeyond = 0.0f;    // a hunt follows its prey this much past R
			float GatherBeyond = 0.0f;  // UNI-3: a gathering trip goes this much past R (ReachRules::GatherBeyond, settled GatherBeyondSettled)
			bool Within(const glm::vec2& p, float beyond = 0.0f) const { return !On || glm::distance(p, Centre) <= Radius + beyond; }
		};

		// The formula alone (the reach_rules test): `quality` 0..1 is the quality of life times the share of qualityDays the clan has been settled
		// (it counts only when settled).
		static Area Compute(const ReachRules& rules, const glm::vec2& centre, bool settled, int homes, int pathCells, float quality = 0.0f, int people = 0);
		// The reach of now, refreshed (see above). With no reach in the rules: an Area that is not On.
		// (const: a cache of the clan's own; the hosts ask it as tribe.Reach().Now(tribe.Context()))
		const Area& Now(const TribeContext& ctx) const;
		// The line of `game reach` and of GBSim's report (stable: the tests and the UI read it):
		// "reach clan=<id> r=<R> center=<x>,<z> settled=<0|1> base=<base> homes=<n> path=<metres> gather=<metres past R>"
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
		mutable float m_Quality = 0.0f;     // (refreshed with the paths)
		mutable bool m_PathSettled = false;
		mutable float m_ToldRadius = -1.0f;
		mutable glm::vec2 m_ToldCentre{ 0.0f };
	};
}
