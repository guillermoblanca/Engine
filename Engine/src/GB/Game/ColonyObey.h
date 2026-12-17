#pragma once
// T420 + T422 (MODO_COLONIA §4.3; the director's game of 2026-12-16: "they do not follow my orders, they do what they like"): what makes the
// player's clan take the work the player gives it with nobody chosen, at once and above its own choice.
//
// The cut (T420). A mark of priority 1 to JobRules::CutMarks (ColonyDesignations) that nobody holds cuts, at each refresh of the board, the work
// of the member best placed to do it (ColonyDesignations::JobScore) when that work ranks worse than the mark or the same. The ranks are those of
// the person's table of priorities (WorkPriorities::EffectiveRank: the table its trade suggests while the player set none), the mark ranking as
// the gather of its node. Work of the same rank is not cut when it is itself something the player asked (another mark, the supply of a site,
// a workshop's make). Never cut: a direct order (ColonyOrders), a fight, a flight, a raid, an expedition or a move, eating, drinking, sleeping,
// warming up, recovering, caring, carrying to the store or fetching a tool, a person critically hungry or thirsty (JobRules::CriticalHunger) or
// unfit for an order (ColonyOrders::Unfit). The one cut claims the mark's job and decides at once ("leaves ... for <node>: you marked it").
// Fetching the tool the node asks for from the store is part of taking it (ColonyDesignations::Options offers the "gear" first).
// Why nobody (T420). The job of a mark nobody holds says why (Waiting): it is outside the work reach, everyone has its work at "-", nobody
// knows how to work it, nobody has the tool and the store has none, everyone is too hungry, thirsty or tired, or everyone is on work that goes
// first (with "nobody has a <tool> at hand: there is one in the store" when that is so).
//
// The supply (T422). What the first site of the player's queue lacks (less what is on its way, in the store and in the bags; its substitutes
// count) is a "supply <item>" job on the board (jobs.priority "supply": above the loose gather, the expeditions and the products), while the
// clan knows a node of it (or of a substitute) within the work reach. Its holder gathers at the nearest such node and carries what it got to the
// store, from where the site's deliver job takes it. While a queued site can go on (QueueFirst) the clan calls no expedition for a material
// (ClanExplore): it would take the hands the site wants. What the clan
// knows no node of, the site says (SiteWaits: "waits: reed, nobody knows where there is") and the queue goes on to the next site
// (ColonyDesignations::kLater); the supply goes to the first queued site that has something it can be brought.
//
// Only the player's clan in the colony mode: the cut asks WorkPriorities::Active, the supply a queue of sites (only the player queues them).
// The clans of the AI and GBSim never get here. Stateless (all is read from the board, the marks and the sites each time): nothing is saved.
// CPU only, deterministic (members in their order, nodes by name).
#include "GB/AI/Utility.h"
#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace GB
{
	struct TribeContext;
	struct TribeMember;
	struct Job;

	class ColonyObey
	{
	public:
		// ---- the cut (one line in ClanWork::PostJobs, after the board's End)
		static void Cut(TribeContext& ctx);
		// ClanWork::ClaimJob, first: the member keeps the job of a mark that cuts (priority 1 to CutMarks) or of a supply while it can do it and
		// is not critically hungry or thirsty (the clan's own shortage of food does not take it away: the player asked for it).
		static bool Keeps(const TribeContext& ctx, const TribeMember& m, float heldScore);
		// Why nobody holds the job of the mark on `node` now ("" = someone does, or there is no such mark).
		static std::string Waiting(const TribeContext& ctx, const std::string& node);

		// ---- the supply of the first site of the queue (ColonyDesignations::Post)
		static void PostSupply(TribeContext& ctx);
		// The player's queue comes first now: a supply is posted, or a queued site is open and lacks nothing the clan knows no node of (its
		// materials are in the store, on their way or near, or its phase only wants work). Meanwhile the clan calls no expedition for a material.
		static bool QueueFirst(const TribeContext& ctx);
		// "waits: reed, nobody knows where there is" for a queued site whose phase lacks what the clan knows no node of ("" = nothing so).
		static std::string SiteWaits(const TribeContext& ctx, const std::string& site);
		// JobScore of a "supply" job for a member (0 = it cannot do it now).
		static float SupplyScore(const TribeContext& ctx, const TribeMember& m, const Job& job);
		// Decide: the holder of a supply job is offered the gather at the nearest node (the tool from the store first; the store when it has it).
		static void SupplyOptions(TribeContext& ctx, TribeMember& m, const Job& held, std::vector<UtilityOption>& options);

		// ---- the nearest node (T424: the stock goals' keep jobs ask it too, StockKeeper.h)
		struct Spot
		{
			std::string Node, Kind;
			glm::vec2 Pos{ 0.0f };
			float Distance = 1e30f;
		};
		// The nearest node the clan (and `m`, when given) knows of one of `items`, with something in it, within the work reach; for a member also
		// one it may work (nobody else on it, it knows how, the tool at hand or in the store). Node "" = none.
		static Spot Nearest(const TribeContext& ctx, const TribeMember* m, const std::vector<std::string>& items, const glm::vec2& from, bool skipFailed = false);   // (skipFailed: not a node it failed to reach a moment ago)

		// ---- the tool a node asks for
		// The id of an item of the store with the tag ("" = none).
		static std::string StoreTool(const TribeContext& ctx, const std::string& tag);
		// The "gear" option that fetches it from the store (false: the member has it already, or the store has none).
		static bool GearOption(const TribeContext& ctx, const TribeMember& m, const std::string& tag, float score, const std::string& why, UtilityOption& out);
	};
}
