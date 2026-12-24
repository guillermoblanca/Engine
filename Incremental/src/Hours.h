#pragma once
#include <glm/glm.hpp>
#include <string>
#include <vector>

// What there is to do at each hour (hours.json; the rules are Game's, in Hours.cpp): the lanterns of the paths, lit by hand at dusk or by the
// lamplighter, and the boat's order on the slate by the dock. Small gifts: nothing waits for them.
namespace GB::Incremental
{
	struct HoursDef
	{
		std::vector<glm::vec2> Lanterns;      // world x, z: the look's posts (ApplyLookGround); none without its pack
		glm::vec2 LanternHours{ 19.3f, 6.7f };
		float LanternShare = 0.005f, LanternSeconds = 1.5f;
		std::string LanternBot;               // the trade that lights them
		bool HasBoard = false;                // the look has the slate, at Board (world x, z)
		glm::vec2 Board{ 0.0f }, OrderHours{ 7.0f, 20.0f };
		std::string OrderAfter;
		float OrderLoads = 3.0f, OrderRest = 900.0f;
		double OrderBonus = 1.0;
		int OrderHarvests = 2;
		std::vector<std::string> Goods;

		std::string Load(const std::string& dir);   // hours.json ("" or what is wrong; without the file, none of it)
	};

	// Whether `hour` is between the two (past midnight too).
	bool InHours(float hour, const glm::vec2& hours);

	struct HoursState
	{
		std::vector<char> Lit;                // by lantern: it burns
		std::vector<std::string> Gate;        // by lantern: the hito or goal that opens the way to it ("" none; from the island, not saved)
		std::vector<glm::vec2> Stand;         // by lantern: where the lamplighter goes to light it (not saved)
		int ByHand = 0, ByBot = 0;            // lit so far
		// the boat's order
		bool InPort = false;                  // it is here and its order can be filled
		std::string Resource;
		int Count = 0, Given = 0;
		int Orders = 0, Filled = 0;           // brought, filled whole
		float Since = 1e9f;                   // seconds of play since the last one came
		bool Done() const { return Count > 0 && Given >= Count; }
	};

	struct OrderResult { int Count = 0; long long Coins = 0, Bonus = 0; };   // pieces taken, what they paid, and the whole order's
}
