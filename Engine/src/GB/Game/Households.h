#pragma once
// T10 K13 (documentation/02_tecnico/arquitectura/TRIBE_REFACTOR.md section 3.1): the households of the clan and their houses, a component of
// the tribe (N1, N1b, N1c, T388; the bodies were Tribe's, in Settlement.cpp):
//   - who lives with whom: a couple and their children; a grown child without a partner lives with its mother (else its father), and anyone
//     else alone (UpdateHouseholds, from PlanSettlement);
//   - which house is whose: a finished shelter, kept once given, the biggest households choosing first; a better house being built and the
//     one it replaces (pulled down when it stands);
//   - where each member sleeps (SleepSpot), the beds (Beds, SpareBeds, Unbedded), what a roof and the buildings round it give the needs
//     (ShelterNeeds), and the better house of one household (UpgradeHouse).
// UNI-2: B's housing ledger (GB/Game/Housing.h: who sleeps out, begs or lives on the outskirts; the beds by kind of house: a barracks for the
// unattached adults, a common house for anyone, nobody's home) and the clan's quality of life are here too.
// Nothing here is saved: the people and the homes give it back. It talks to the tribe through the context (GB/Game/TribeContext.h: the
// clan's core, ctx.Do, ctx.ColonyDo and its own ctx.HomeDo) and keeps no reference to it. The tribe owns one and calls it from one line each.
// CPU only, deterministic.
#include "GB/Game/Housing.h"
#include "GB/Game/TribeTypes.h"
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace GB
{
	struct TribeContext;

	class Households
	{
	public:
		const std::vector<TribeHousehold>& List() const { return m_Households; }   // (Tribe::Households)
		const TribeHousehold* HouseholdOf(const std::string& member) const;
		const TribeHousehold* HouseholdAt(const std::string& building) const;   // whose house it is (nullptr: nobody's)
		void UpdateHouseholds(TribeContext& ctx);                                  // N1: who lives with whom and which house is whose
		float HouseholdWork(const TribeContext& ctx, const TribeHousehold& h, const glm::vec2& at) const;   // N1: what the household's members like to work, known round `at`
		// Phase 3 (measure): the mean, over the households with a standing house, of the metres from the house to their work weighed as
		// HouseholdWork weighs it (within 90 m); -1 when none has one.
		float Commute(const TribeContext& ctx) const;
		glm::vec2 SleepSpot(const TribeContext& ctx, const TribeMember& m) const;   // its bed in its household's house, else a free bed, else its place at the camp
		bool HasOwnBed(const TribeContext& ctx, const TribeMember& m) const;        // T388: a bed in its household's standing house
		// T388: the player's clan's free beds (house in `placed`, its first free bed); H3: a barracks' apart in `barracks` when given
		int SpareBeds(const TribeContext& ctx, const TribePlacedList& placed, std::vector<std::pair<const TribePlaced*, int>>* beds = nullptr,
			std::vector<std::pair<const TribePlaced*, int>>* barracks = nullptr) const;
		// T388 + H3: the player's clan's spare beds given out, by member index (house in `placed` or nullptr, bed): see Households.cpp
		std::vector<std::pair<const TribePlaced*, int>> SpareAssignment(const TribeContext& ctx, const TribePlacedList& placed) const;
		int Unbedded(const TribeContext& ctx) const;                               // T388: the living with no bed of their own nor a spare one
		// D110: the room the clan has for more people: the spare beds nobody sleeps in once everyone has one (SpareAssignment), those a couple
		// may share (not a barracks': only the unattached take one) and the family houses no household lives in
		struct Room { int Beds = 0, CoupleBeds = 0, Homes = 0; };
		Room FreeRoom(const TribeContext& ctx) const;
		void ShelterNeeds(TribeContext& ctx, TribeMember& m, float dt) const;     // what a roof and the buildings round it give its needs
		static bool Unattached(const TribeContext& ctx, const TribeMember& m);    // H3: an adult with no living partner and no child: a barracks takes it
		int Beds(const TribeContext& ctx) const;                                   // beds in the finished shelters of the camp
		bool UpgradeHouse(TribeContext& ctx);                                      // N1c: starts the better house of one household (false: none to do now)
		void GiveHome(const std::string& building, const std::string& household) { m_Homes[building] = household; }   // N1: PlanSettlement's new house is that household's
		// H3 (UNI-2): the housing ledger (UpdateHousing, from PlanSettlement: who slept in a bed, a hungry beggar fed from the store) and the
		// quality of life (the members' mood, the food laid by, a roof for all; 0..1: the work reach once settled, the roles, the moves)
		void UpdateHousing(TribeContext& ctx);
		const HousingLedger& Housing() const { return m_Housing; }
		float QualityOfLife(const TribeContext& ctx) const;
		void Clear() { m_Households.clear(); m_Homes.clear(); m_Upgrades.clear(); m_Housing = HousingLedger(); }

	private:
		std::vector<TribeHousehold> m_Households;       // N1 (UpdateHouseholds)
		std::map<std::string, std::string> m_Homes;    // N1: building -> household id (kept once given)
		std::map<std::string, std::string> m_Upgrades; // N1c: a better house being built -> the house it replaces (pulled down when it stands)
		HousingLedger m_Housing;                       // H3 (UpdateHousing; not saved: the beds and the time out come back within a day)
	};
}
