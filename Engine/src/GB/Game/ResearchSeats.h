#pragma once
// T380 (documentation/01_diseno/HOGARES_Y_SABER.md B8): where a clan works out what it does not know, and what moves each technology on.
//
// - THE SEAT: the knowledge rules may name a research station (KnowledgeRules::ResearchStation, "researchStation" of rules/knowledge.json:
//   { "station": "research", "without": 0.5, "seats": 2 }). A member who experiments (the option "experiment" of the tribe) goes to the free seat
//   nearest it at a standing building of the clan with that station (BuildingDef::Station; the lore stone of the data), `seats` of them each.
//   With none standing, or every seat taken, it sits at the camp as before and a try there lasts 1 / `without` times as long (half the tries in
//   the same time at 0.5). Without the rule (no station named) nothing changes: the camp, the same time.
//   A seat is held as a claim of the tribe ("<building>#<n>": NodeClaims, saved with the tribe) while its member's job is "experiment"; a claim
//   whose member does something else is free again, so a try cut short never keeps a seat.
// - WHY: what moved a technology on, per origin (ClanKnowledge's ResearchLedger: the tries and what they gave, using its material, watching,
//   lessons) and who is on it now and where, for `game research why <tech>` and the Knowledge tab. Read only.
//   T382: Explain gives it as data (the Knowledge tab and the tree's card draw it); Why only writes it as text.
//
// - T412, THE POSTS: the player assigns people of its clan to the seats of a standing building with the station (`game research seat <building>
//   assign|unassign <person>`), `seats` people a building at most, one seat a person, and a seat or a workshop, never both (assigning one drops
//   the other; the answer says so). The assignment is state of the clan's ResearchQueue (Posts, saved with it). A seat with someone assigned is
//   that person's: nobody else sits in it (Taken), and Free gives the person no other. While the clan's queue has a technology it can try
//   (ClanKnowledge::NextExperiment, the queue's entries first), the person's "experiment" goes to its seat and has the rank of a workshop's work
//   (Workshops::kRank in WorkPriorities: before its table, even with knowledge at "-"), unless a critical need (ColonyOrders::Unfit) cuts it;
//   with nothing to try it goes back to its table. A try at a seat keeps its pace (Seconds) and the wait until the next try (Discovery.Seconds).
//
// Plain functions over the tribe's context (TribeContext.h; T10 K4b-1), no state of their own: the seats are the tribe's claims, the ledger is ClanKnowledge's.
// CPU only, deterministic (the nearest seat, ties by the building's name and the seat's number).
#include "GB/Game/Knowledge.h"
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace GB
{
	class Tribe;
	struct TribeContext;
	struct TribeMember;
	struct TribePlaced;
	struct ResearchStationRule;
	struct UtilityOption;

	class ResearchSeats
	{
	public:
		struct Seat
		{
			std::string Building;   // the building's name ("Lore stone 1"); "" = none: the camp
			int Index = -1;         // which of its seats (0-based)
			glm::vec2 Where{ 0.0f };
			bool Found() const { return Index >= 0; }
		};

		// The rule of the data, or null when it names no station (then nothing here changes anything).
		static const ResearchStationRule* Rule(const TribeContext& ctx);
		// The free seat nearest `m` now (none: Found() false).
		static Seat Free(const TribeContext& ctx, const TribeMember& m);
		// How long a try of `seconds` lasts at that seat: the same at a seat or without the rule, seconds / without at the camp.
		static float Seconds(const TribeContext& ctx, const Seat& seat, float seconds);
		// `m` sits down there (it stands up from any other seat first); a seat not found only stands it up.
		static void Sit(TribeContext& ctx, const TribeMember& m, const Seat& seat);
		// `m` stands up (the try is over).
		static void Stand(TribeContext& ctx, const TribeMember& m);
		// The building whose seat `member` holds now while it experiments ("" = none: the camp).
		static std::string SeatOf(const TribeContext& ctx, const std::string& member);

		// ---- T412: the research posts
		struct Reply
		{
			bool Ok = false;
			std::string Text;   // English (the commands' answers and the tests read it)
		};
		// The seats of a standing building of the clan with the research station (0: none, or not such a building).
		static int Places(const TribeContext& ctx, const std::string& building);
		// Who is assigned to each of its seats ("" free), `Places` of them.
		static std::vector<std::string> Assigned(const TribeContext& ctx, const std::string& building);
		static std::vector<std::string> Assigned(const Tribe& t, const std::string& building);
		// The building whose seat `member` is assigned to, while it stands ("" none): its post.
		static std::string PostOf(const TribeContext& ctx, const std::string& member);
		static std::string PostOf(const Tribe& t, const std::string& member);
		// Its assigned seat, while the building stands (none: Found() false).
		static Seat PostSeat(const TribeContext& ctx, const TribeMember& m);
		// To the free seat of lowest number (it leaves any other seat and its workshop: `left` says which, "" none). Refused: not a standing
		// research building of the clan, nobody living of that name, no free seat.
		static Reply Assign(TribeContext& ctx, const std::string& building, const std::string& member, std::string* left = nullptr);
		static Reply Unassign(TribeContext& ctx, const std::string& building, const std::string& member);
		// An option that is the try of a posted member at its seat and no critical need cuts it: Workshops::kRank in WorkPriorities.
		static bool Mine(const TribeContext& ctx, const TribeMember& m, const std::string& kind);
		// The tribe's hook on the "experiment" option it offers (Tribe.cpp): a posted member's try is worth its post (kPostWant x distance).
		static void Weigh(const TribeContext& ctx, const TribeMember& m, UtilityOption& o);
		static constexpr float kPostWant = 1.2f;
		// What a posted member does about its post now (the sheet reads the state; DutyText says it in English: "works out <tech>", "goes to its
		// seat to work out <tech>", "nothing in the research queue", "a critical need first (<why>)", "waits for its next try at <tech>", "lacks
		// what <tech> needs to be tried", "cannot work out <tech> alone"; "" with no post).
		struct Duty
		{
			enum class State { None, Working, Going, EmptyQueue, Critical, Waiting, Lacks, Cannot };
			State What = State::None;
			std::string Building;   // its post
			std::string Tech;       // the technology it works on, would, or waits for
			std::string Why;        // Critical: ColonyOrders::Unfit's words
		};
		static Duty DutyOf(const TribeContext& ctx, const TribeMember& m);
		static Duty DutyOf(const Tribe& t, const TribeMember& m);
		static std::string DutyText(const Duty& d);
		// `game research seats [<building>]`: "Lore stone 1: seat 1 Ana (works out basketry), seat 2 free" a line per building.
		static std::string Report(const TribeContext& ctx, const std::string& building = {});
		// `game research seat <building> assign|unassign <person>` and `game research seats [<building>]`: the words after "research" ("_" for
		// the spaces of the names).
		static Reply Command(TribeContext& ctx, const std::vector<std::string>& words);
		static Reply Command(Tribe& t, const std::vector<std::string>& words);

		// T382: what moved `tech` on and who is on it now, as data (read only; Why writes it as text).
		struct Explanation
		{
			enum class State { NoTree, NoTech, ClanKnows, MemberKnows, Learning };
			struct Now
			{
				std::string Member;
				std::string Seat;   // the building whose seat it holds ("" = the camp)
			};
			State What = State::NoTree;
			std::string Knower;        // MemberKnows: who knows it
			std::string Lead;          // Learning: the member furthest on with it ("" = nobody alive has a record)
			float Share = 0.0f;        // the lead's understanding of it, 0..1
			ResearchLedger Ledger;     // what moved the lead on, by origin
			std::vector<Now> On;       // who experiments with it now, and where
			// the research station of the rules (Rule): its station, the pace at the camp, its seats per building, how many of the clan's
			// buildings with it stand, and a building of the data that gives it (to raise one: "" when no building does)
			bool Rule = false;
			std::string Station;
			float Without = 1.0f;
			int Seats = 0;
			int Standing = 0;
			std::string StationBuilding;
		};
		static Explanation Explain(const TribeContext& ctx, const std::string& tech);
		static Explanation Explain(const Tribe& t, const std::string& tech);

		// `game research why <tech>`: "basketry 46%: tries 2 (+38%), use (+8%), watching 0, lessons 0; Ana at Lore stone 1". The share is the one
		// of the member furthest on with it, and the origins are that member's; then who experiments with it now and where ("nobody on it now").
		static std::string Why(const TribeContext& ctx, const std::string& tech);
		static std::string Why(const Tribe& t, const std::string& tech);

	private:
		static std::string Key(const std::string& building, int index);
		static bool Taken(const TribeContext& ctx, const std::string& key, const std::string& by);
		static glm::vec2 SeatWhere(const TribePlaced& p, int index, int seats);
		// a standing building of the clan with the station; `out` (when given) gets a copy of it (the clan's list of placements is a temporary)
		static bool Station(const TribeContext& ctx, const std::string& building, TribePlaced* out = nullptr);
	};
}
