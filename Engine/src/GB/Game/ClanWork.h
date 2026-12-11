#pragma once
// H7 · the work of the clan (E3 aptitudes by practice, E8 job board): the part of the tribe that decides WHO does WHAT. The clan posts what it
// needs on its job board on a clock, its members claim the job worth most to each, the job they hold weighs on their options, the pyramid of
// needs (Maslow) puts staying alive first, and now and then the clan reviews who does which trade (and gives the young their household's).
//
// T10 K11 (documentation/02_tecnico/arquitectura/TRIBE_REFACTOR.md): out of Tribe (it was the tribe's H7 of TribeWork.cpp), a component on the
// TribeContext (TribeContext.h). It owns the job board, its two clocks and the apprentices (the board and the clocks saved by the tribe under
// "board", "boardTimer" and "reviewTimer"; the apprentices not saved, as before). It keeps no reference to the tribe. PostJobs is the ordered
// chain of the clan's posters: the plan of the economy, then its own gather, craft, fire and stoke jobs, then the settlement's, the economy's,
// the expedition's, the conflict's, the player's marks, the stock goals', the bush keeper's, and last what no known verb may do goes back.
// What stays in the tribe: the score of a job for a member (Tribe::JobScore, it dispatches to every part that posts; it comes in as `score`),
// the aptitudes (MemberWeight, IsProfession, Practise), FoodDays, MaslowTier and the node claims (Tribe::m_Claims, the shared core).
#include "GB/Game/JobBoard.h"
#include "GB/Game/TribeContext.h"
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace GB
{
	struct ProductionPlan;   // (GB/Game/Production.h)
	struct TribeBias;        // (GB/Game/TribeBias.h)
	struct UtilityOption;

	class ClanWork
	{
	public:
		JobBoard& Board() { return m_Board; }
		const JobBoard& Board() const { return m_Board; }
		// The two clocks, for the tribe's save and load (keys "boardTimer" and "reviewTimer")
		float BoardTimer() const { return m_BoardTimer; }
		float ReviewTimer() const { return m_ReviewTimer; }
		void SetTimers(float board, float review) { m_BoardTimer = board; m_ReviewTimer = review; }
		void ForgetApprentices() { m_Apprentices.clear(); }   // (Tribe::Clear)
		void ClearBoard() { m_Board.Clear(); m_BoardTimer = m_ReviewTimer = 0.0f; }   // (Tribe::Clear)

		// Update's step 13 and 14: the board on its clock (Config.Work.Jobs.Every), the trades on theirs (Config.Work.Roles.Review). `plan` is the
		// tribe's production plan (PlanEconomy refreshes it first thing in PostJobs), `bias` the god's callings.
		void Step(TribeContext& ctx, float dt, const ProductionPlan& plan, const TribeBias& bias);
		void PostJobs(TribeContext& ctx, const ProductionPlan& plan);
		bool ReviewRoles(TribeContext& ctx, const TribeBias& bias);
		std::vector<std::string> PlanRoles(const TribeContext& ctx, int count, bool current) const;
		// Decide: the job worth most to the member (`score`: the tribe's JobScore for it, before the pyramid), the bonus of the job it holds, the
		// pyramid on its options (`outside`: the clans around, whose meetings weigh like food).
		void ClaimJob(TribeContext& ctx, TribeMember& m, const std::function<float(const Job&)>& score);
		void JobBonus(const TribeContext& ctx, const TribeMember& m, std::vector<UtilityOption>& options) const;
		void MaslowOptions(const TribeContext& ctx, const TribeMember& m, float hunger, float thirst, int foodInBag, bool foodHeld, const TribeOutside& outside, std::vector<UtilityOption>& options) const;
		float FoodShortage(const TribeContext& ctx) const;
		float SurvivalFactor(const TribeContext& ctx, const Job& job) const;
		std::string Report(const TribeContext& ctx) const;   // the board, then who holds what (Tribe::JobsReport adds the proposals)

	private:
		JobBoard m_Board;             // H7: the clan's jobs and who holds them (saved by the tribe under "board")
		float m_BoardTimer = 0.0f, m_ReviewTimer = 0.0f;
		std::set<std::string> m_Apprentices;           // N3: the members ReviewRoles already gave their household's trade (or found none for)
	};
}
