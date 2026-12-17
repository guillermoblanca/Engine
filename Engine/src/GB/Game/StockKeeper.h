#pragma once
// T424 (MODO_COLONIA §4.3 and "Trabajo recurrente"; the director's game of 2026-12-16: "no puedo asignar tareas recurrentes"): the stock goals
// of the player's clan (StockGoals.h, T307) that a node gives ("keep 30 wood", "keep 20 branch", "keep 10 Item.Food"), worked as the player's
// own work. While the store holds less than the goal, the board has a "keep <item>" job (jobs.priority "keep": below the supply of the queued
// sites, 2, and below the marks of priority 1 to 3, 2.2 x 1.0 .. 0.8; above the loose gather, 1; its wait never lifts it to the supply's), while
// the clan knows a node of it within the work reach. Its holder gathers at the nearest such node and carries what it got to the store (as the
// supply of a site: ColonyObey). The goal met (the store holds it), the job goes and the log says so once ("the goal of 20 branch is met"); it
// comes back when the store falls kSlack below it (a tenth of the goal, at least 1: the fire burns branches, and a goal that flickered would post
// and drop the job every refresh). What nobody knows where to find, the goal says ("waits: nobody knows where there is flint") in `game stock`
// and in the Stock tab. A goal of a made thing (an axe, a pot) still goes through the production plan (StockGoals::Wants): its make is posted
// once its inputs are in the store, and their gathers are asked for.
//
// Only the player's clan in the colony mode: WorkPriorities::Active, the host's switch (the clans of the AI and GBSim set no goal and never get
// here). Stateless but for whether each goal is met (StockGoals::Met: not saved, it is read again at the first refresh). CPU only, deterministic
// (goals by name, nodes by distance then name).
#include "GB/AI/Utility.h"
#include <string>
#include <vector>

namespace GB
{
	struct TribeContext;
	struct TribeMember;
	struct Job;

	class StockKeeper
	{
	public:
		// The keep jobs of the goals short of their number (one line in ClanWork::PostJobs, after the marks).
		static void Post(TribeContext& ctx);
		// JobScore of a "keep" job for a member (0 = it cannot do it now).
		static float Score(const TribeContext& ctx, const TribeMember& m, const Job& job);
		// Decide: the holder of a keep job is offered the gather at the nearest node (the tool from the store first; the store when it has it).
		static void Options(TribeContext& ctx, TribeMember& m, const Job& held, std::vector<UtilityOption>& options);
		// "waits: nobody knows where there is flint" for a goal of a thing a node gives that the clan has less of than the goal and knows no node of
		// within the work reach ("" = none of that; the colony only).
		static std::string Waits(const TribeContext& ctx, const std::string& what);
		// What the clan has of a goal a node gives: the store and the bags of whoever holds its keep job (-1: no node gives it).
		static int Has(const TribeContext& ctx, const std::string& what);
		// Whether a node gives the thing of this goal (an item, or a tag some node's item carries).
		static bool FromNodes(const TribeContext& ctx, const std::string& what);
	};
}
