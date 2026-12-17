#pragma once
#include <string>

// Newcomers: a settled village that lives well draws people from outside (a couple, or one who pairs with its young). They come one look at a time,
// only when everyone has a bed: a new couple asks for its own house, and the village grows outwards. Rules: "newcomers" in rules/society.json.
namespace GB
{
	struct NewcomerRules
	{
		float Every = 0.0f;       // days between two looks (0: nobody comes)
		float Chance = 0.5f;      // chance a look brings someone
		float Couple = 0.4f;      // share that come as a couple (else one alone)
		float Quality = 0.55f;    // the village's quality of life at least (Tribe::QualityOfLife)
		float FoodDays = 4.0f;    // and this many days of food
		float From = 6.0f;        // only villages of this many people ...
		float Most = 60.0f;       // ... up to this many
		float MinAge = 16.0f, MaxAge = 30.0f;
		bool operator==(const NewcomerRules&) const = default;
	};

	struct NewcomerFacts
	{
		bool Settled = false;
		int Alive = 0, Unhoused = 0;
		float Quality = 0.0f, FoodDays = 0.0f;
		int SingleMen = 0, SingleWomen = 0;   // adults old enough to pair, without a partner
	};

	struct NewcomerArrival
	{
		int Count = 0;            // 0, 1 or 2
		int Female = -1;          // one alone: 1 a woman, 0 a man, -1 either
		std::string Why;          // why nobody came, or why they came
	};

	// What today's look brings; `roll` and `coupleRoll` are 0..1.
	NewcomerArrival NewcomersToday(const NewcomerRules& rules, const NewcomerFacts& facts, double roll, double coupleRoll);
	// A deterministic 0..1 from a key (the same key, the same number).
	double NewcomerRoll(const std::string& key);
}
