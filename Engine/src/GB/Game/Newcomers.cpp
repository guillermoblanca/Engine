#include "GB/Game/Newcomers.h"
#include <cstdint>
#include <cstdio>

namespace GB
{
	std::string NewcomersWait(const NewcomerRules& rules, const NewcomerFacts& facts)
	{
		char why[96];
		if (rules.Every <= 0.0f) return "nobody comes from outside";
		if (!facts.Settled) return "a camp, not a village";
		if (static_cast<float>(facts.Alive) < rules.From || static_cast<float>(facts.Alive) >= rules.Most) return "too small or too big";
		if (facts.Unhoused > 0) { std::snprintf(why, sizeof why, "%d sleep outside", facts.Unhoused); return why; }
		if (facts.FreeBeds <= 0) return "no free bed";
		if (facts.Quality < rules.Quality) { std::snprintf(why, sizeof why, "life is %.2f", static_cast<double>(facts.Quality)); return why; }
		if (facts.FoodDays < rules.FoodDays) { std::snprintf(why, sizeof why, "%.1f days of food", static_cast<double>(facts.FoodDays)); return why; }
		return {};
	}

	NewcomerArrival NewcomersToday(const NewcomerRules& rules, const NewcomerFacts& facts, double roll, double coupleRoll)
	{
		NewcomerArrival out;
		out.Why = NewcomersWait(rules, facts);
		if (!out.Why.empty()) return out;
		if (roll >= static_cast<double>(rules.Chance)) { out.Why = "nobody this time"; return out; }
		char why[128];
		const bool room = facts.FreeCoupleBeds >= 2 || facts.FreeHomes > 0;   // a couple: two beds it may share, or a house of its own
		if (coupleRoll < static_cast<double>(rules.Couple) && room)
		{
			std::snprintf(why, sizeof why, "life is good here (%.2f, %.0f days of food, %d free beds)", static_cast<double>(facts.Quality), static_cast<double>(facts.FoodDays), facts.FreeBeds);
			out.Why = why;
			out.Count = 2;
			return out;
		}
		const bool lone = coupleRoll < static_cast<double>(rules.Couple);   // a couple wanted to come, but there is room for one
		std::snprintf(why, sizeof why, "life is good here (%.2f, %.0f days of food, %d free %s)%s", static_cast<double>(facts.Quality), static_cast<double>(facts.FoodDays), facts.FreeBeds,
			facts.FreeBeds == 1 ? "bed" : "beds", lone ? ": room for one" : "");
		out.Why = why;
		out.Count = 1;
		out.Female = facts.SingleMen > facts.SingleWomen ? 1 : facts.SingleWomen > facts.SingleMen ? 0 : -1;   // one to pair with the village's young
		return out;
	}

	double NewcomerRoll(const std::string& key)
	{
		uint64_t h = 1469598103934665603ull;
		for (const unsigned char c : key) { h ^= c; h *= 1099511628211ull; }
		h ^= h >> 33; h *= 0xff51afd7ed558ccdull; h ^= h >> 33;
		return static_cast<double>(h >> 11) / 9007199254740992.0;
	}
}
