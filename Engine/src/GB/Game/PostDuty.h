#pragma once
// T431 (documentation/01_diseno/MODO_COLONIA.md §4.6; the director's decision of 2026-12-17 in PROPUESTA_INVESTIGACION §6): the post of a person
// of the player's clan (WorkPosts.h, T424) rules its working hours. In the day part of its schedule (Schedule.h: PartOfDay, with its trade's
// night shift) whoever holds a post does the work of its post whenever there is some: before its table, idle talk, wandering off to look
// around and the clan's own shortage of food; only a critical need (ColonyOrders::Unfit), a direct order and a mark of priority 1 go before
// (WorkPriorities, as T424 did). At dusk and at night it lives as anyone else: eats, talks, sleeps.
//
// - THE RESEARCHER (the post "researcher", the job "research"): on its hours the clan's "experiment" (the first of the research queue it can
//   try: ClanKnowledge::NextExperiment, the queue first) is worth kResearchWant to it, after every factor (Floor, in WorkPriorities' phase C),
//   at a free seat of a research station (ResearchSeats::Free) or at the camp; it does not wait between two tries (NoWait), as an assigned seat
//   (T412) does not. A person with an assigned seat keeps it: the seat goes first (Workshops::kRank).
// - THE FARMER (a post that covers "tend"): on its hours it tends the sown plots of the clan's fields even when they are moist (Options: the
//   farm action "care", the least cared plots first); each tend of it raises the plot's care (FieldPlot::Care, CareGain), which a harvest
//   turns into more produce (FarmRules::CareMost). Only a farmer's tend raises it (CareGain), so the clans of the AI are as before.
// - THE BAR (Of): what each post is doing, for the person's card, the strip and `game posts progress`: the technology it works out and its
//   share (ResearchSeats::Explain, the Knowledge sheet's number), the care of the fields and the harvest it gives, what it gathered today and
//   the store against the goal (or the store's cap), the building it raises, the batch it makes; and why it waits, when it does.
//
// Plain functions over the tribe's context (TribeContext.h), no state of their own (what a post gathered today is WorkPosts'). Only the player's
// clan in the colony: everything asks WorkPriorities::Posted first. CPU only, deterministic.
#include "GB/AI/Utility.h"
#include <string>
#include <vector>

namespace GB
{
	struct TribeContext;
	struct TribeMember;

	class PostDuty
	{
	public:
		static constexpr float kResearchWant = 1.2f;   // the researcher's try on its hours (as an assigned seat's: ResearchSeats::kPostWant)
		static constexpr float kCareWant = 0.6f;       // the farmer's own tending (below a job of the board it holds: those go first)

		// Its post rules it now: it holds one (WorkPriorities::Posted) and it is the day part of its schedule.
		static bool OnDuty(const TribeContext& ctx, const TribeMember& m);
		// It holds a post that covers that job of the table ("research", "tend"...).
		static bool Holds(const TribeContext& ctx, const TribeMember& m, const std::string& job);
		// WorkPriorities::Options, first: an on-duty researcher's "experiment" is worth kResearchWant x distance at least.
		static void Floor(const TribeContext& ctx, const TribeMember& m, std::vector<UtilityOption>& options);
		// WorkPosts::Options: the on-duty farmer's care of the fields (a "farm" option of the action "care").
		static void Options(TribeContext& ctx, TribeMember& m, std::vector<UtilityOption>& options);
		// After a try (Tribe::Finish): an on-duty researcher tries again with no wait.
		static bool NoWait(const TribeContext& ctx, const TribeMember& m);
		// What a tend of `m` adds to a plot's care: FarmRules::CareGain for a farmer of the player's clan, 0 for anyone else.
		static float CareGain(const TribeContext& ctx, const TribeMember& m);

		// ---- the bar of the post
		struct Bar
		{
			enum class Kind { None, Research, Care, Gather, Build, Make, Other };
			Kind What = Kind::None;
			std::string Post;          // the post's id ("" = none)
			float Fraction = -1.0f;    // 0..1; -1 = nothing to measure
			std::string Subject;       // the technology, the item, the building or what the batch makes
			int Today = 0;             // Gather: what it gathered of Subject today
			int Have = 0, Of = 0;      // Gather: the store and the goal (or the store's cap: Capped)
			bool Capped = false;
			float Bonus = 0.0f;        // Care: how much more the harvest gives now (0.12 = +12 %)
			bool Working = false;      // it is at the work of its post now
			std::string Why;           // why it is not (English, "" = it is, or nothing to say)
		};
		static Bar Of(const TribeContext& ctx, const TribeMember& m);
		// "basketry 30%", "care 40%, harvest +10%", "today 12 wood; wood 26 / 40", "Shelter 1 45%", "cordage 40%" (English, the tests read it)
		static std::string Text(const Bar& b);
		// `game posts progress`: a line a person with a post, "Ana researcher 30%: basketry 30%; at work" ("; waits: <why>"), or "nobody has a post".
		static std::string Report(const TribeContext& ctx);
	};
}
