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
//
// Plain functions over a tribe (a friend of Tribe), no state of their own: the seats are the tribe's claims, the ledger is ClanKnowledge's.
// CPU only, deterministic (the nearest seat, ties by the building's name and the seat's number).
#include <glm/glm.hpp>
#include <string>

namespace GB
{
	class Tribe;
	struct TribeMember;
	struct ResearchStationRule;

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
		static const ResearchStationRule* Rule(const Tribe& t);
		// The free seat nearest `m` now (none: Found() false).
		static Seat Free(const Tribe& t, const TribeMember& m);
		// How long a try of `seconds` lasts at that seat: the same at a seat or without the rule, seconds / without at the camp.
		static float Seconds(const Tribe& t, const Seat& seat, float seconds);
		// `m` sits down there (it stands up from any other seat first); a seat not found only stands it up.
		static void Sit(Tribe& t, const TribeMember& m, const Seat& seat);
		// `m` stands up (the try is over).
		static void Stand(Tribe& t, const TribeMember& m);
		// The building whose seat `member` holds now while it experiments ("" = none: the camp).
		static std::string SeatOf(const Tribe& t, const std::string& member);

		// `game research why <tech>`: "basketry 46%: tries 2 (+38%), use (+8%), watching 0, lessons 0; Ana at Lore stone 1". The share is the one
		// of the member furthest on with it, and the origins are that member's; then who experiments with it now and where ("nobody on it now").
		static std::string Why(const Tribe& t, const std::string& tech);

	private:
		static std::string Key(const std::string& building, int index);
		static bool Taken(const Tribe& t, const std::string& key, const std::string& by);
	};
}
