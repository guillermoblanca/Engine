#pragma once
#include <glm/glm.hpp>
#include <map>
#include <set>
#include <string>
#include <vector>

// The rounds (rounds.json; the rules in Rounds.cpp): the lighthouse lit, the island left by night and arrived at again, in ruins. A round gives
// lights by its coins; they buy lamps, which change how every later round starts. CPU only.
namespace GB::Incremental
{
	// One lamp of the tree of lights: what it gives, in every round from then on.
	struct LampDef
	{
		std::string Id, Branch, Requires, Does;   // Does in English (lang/es.json)
		int Cost = 1;                          // lights
		std::vector<std::string> Tools;        // owned from the start
		std::string Tier;                      // every tool that has it comes already made of it
		std::vector<std::string> Bots;         // trades: one of each, over the cap and out of the price
		int Cap = 0;                           // so many more of each trade one may have several of
		std::map<std::string, std::string> Built;   // goal -> the gate after which it is there
		bool Boxes = false, Zip = false, Skills = false;
		int Beds = 0;
		std::vector<std::string> Mine;         // sections of the mine lit
	};

	struct RoundsDef
	{
		std::vector<LampDef> Lamps;
		std::vector<std::string> Branches, Stays, Goes;
		double PerLight = 1.0e6;
		float Remembers = 0.0f;                // what is sold pays so much more for each round done
		glm::vec2 Leave{ 0.0f, 24.0f };        // the hours the boat is there
		float Wait = 30.0f;                    // with others: how long whoever's island it is waits aboard for the rest

		// Reads rounds.json ("" or what is wrong; no rounds without the file).
		std::string Load(const std::string& dir);
		const LampDef* Find(const std::string& id) const;
		int LightsFor(double coins) const;     // what a round of so many coins gives
	};

	struct RoundsState
	{
		int Done = 0;                          // rounds finished
		int Lights = 0;                        // not spent yet
		int Gathered = 0;                      // of this round's, already given
		std::set<std::string> Lamps;           // bought: kept for good
		std::map<std::string, int> Given;      // this round's automatons that came with a lamp, by trade
		std::set<std::string> Came;            // the lamps that brought theirs this round
		long long Coins = 0;                   // earned in the rounds before this one
	};
}
