#include "GB/Game/Newcomers.h"
#include <cstdint>
#include <cstdio>

namespace GB
{
	NewcomerArrival NewcomersToday(const NewcomerRules& rules, const NewcomerFacts& facts, double roll, double coupleRoll)
	{
		NewcomerArrival out;
		char why[96];
		if (rules.Every <= 0.0f) { out.Why = "nobody comes from outside"; return out; }
		if (!facts.Settled) { out.Why = "a camp, not a village"; return out; }
		if (static_cast<float>(facts.Alive) < rules.From || static_cast<float>(facts.Alive) >= rules.Most) { out.Why = "too small or too big"; return out; }
		if (facts.Unhoused > 0) { std::snprintf(why, sizeof why, "%d sleep outside", facts.Unhoused); out.Why = why; return out; }
		if (facts.Quality < rules.Quality) { std::snprintf(why, sizeof why, "life is %.2f", static_cast<double>(facts.Quality)); out.Why = why; return out; }
		if (facts.FoodDays < rules.FoodDays) { std::snprintf(why, sizeof why, "%.1f days of food", static_cast<double>(facts.FoodDays)); out.Why = why; return out; }
		if (roll >= static_cast<double>(rules.Chance)) { out.Why = "nobody this time"; return out; }
		std::snprintf(why, sizeof why, "life is good here (%.2f, %.0f days of food)", static_cast<double>(facts.Quality), static_cast<double>(facts.FoodDays));
		out.Why = why;
		if (coupleRoll < static_cast<double>(rules.Couple)) { out.Count = 2; return out; }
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
