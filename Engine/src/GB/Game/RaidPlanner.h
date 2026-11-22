#pragma once
// H14: the clan's raids on the camp of a hostile clan: the raid it starts (a party of fit adults, chosen by ChooseRaidParty), the clock that
// calls it off, turns it back or ends it and that weighs a new one now and then (WeighRaid), and the turn of a raider (march, steal, home with
// what it took).
//
// T10 K9: out of Tribe (it was the raid part of TribeConflict.cpp), a component on the TribeContext (TribeContext.h). Stateless: the raid lives
// in the tribe's ConflictState (Conflict.h: Raid, RaidTimer, Members; saved whole by the tribe under "conflict"), passed in each call. The
// tribe's StartRaid and StepRaid call these in one line, and ConflictTurn calls Turn at the place its raid branch was.
#include "GB/Game/Conflict.h"
#include "GB/Game/TribeContext.h"
#include <string>

namespace GB
{
	class CombatSystem;

	class RaidPlanner
	{
	public:
		// A raid on `clan` now (Tribe::StartRaid: false and why when it cannot be; *why on the way in is the motive).
		static bool Start(TribeContext& ctx, ConflictState& conflict, const std::string& clan, std::string* why);
		// The raid's clock: a raid under way is called off, turned back or ended; else one is weighed now and then (Tribe::StepRaid).
		static void Step(TribeContext& ctx, ConflictState& conflict, float dt);
		// The turn of a member with no threat to answer: the raid it is on, if any (true: it does not decide as usual). mc is its
		// conflict.Members entry and cs the world's fights (ConflictTurn's).
		static bool Turn(TribeContext& ctx, ConflictState& conflict, TribeMember& m, MemberConflict& mc, CombatSystem& cs);
	};
}
