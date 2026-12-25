#pragma once
#include "Carpentry.h"
#include <glm/glm.hpp>
#include <map>
#include <set>
#include <string>
#include <vector>

// The village comes back (village.json; Village.cpp): each round the lighthouse was lit in lets one more part of the ruins be repaired: the
// fountain, the forge, the market, a neighbour's house and the square in lights. What is repaired stays for good and gives a light. A branch of
// its own: nothing waits for it. CPU only.
namespace GB::Incremental
{
	struct VillagePart
	{
		std::string Id, Opened;               // Opened: its line of the story
		int Round = 2;                        // the round from which it can be repaired
		bool All = false;                     // only with every other part back
		glm::vec2 At{ 0.0f };                 // world x, z
		float Height = 1.0f, Size = 0.8f;     // of what is looked at to use it, over the ground; metres round it
		std::map<std::string, int> Cost;
	};

	struct ForgeDesign
	{
		std::string Id;                       // the resource it is
		int Blows = 5;
		std::map<std::string, int> Cost;      // for one
	};

	// What somebody asks for each day: the market's stall, the neighbour.
	struct AskDef
	{
		glm::vec2 Hours{ 7.0f, 20.0f };
		float Loads = 2.0f, Rest = 900.0f;
		double Bonus = 1.0;                   // each thing pays the box's price and so many times that more
		std::vector<std::string> Goods;
	};

	struct VillageDef
	{
		std::string After;                    // the goal or hito that opens the way to it
		std::vector<VillagePart> Parts;
		std::vector<std::string> DrinkStats;
		float DrinkPower = 0.2f, DrinkSeconds = 240.0f;
		std::string Fuel;
		int ForgeMost = 3, Good = 2;
		float Heat = 8.0f, Period = 1.4f, Window = 0.14f, Rest = 0.4f;
		std::vector<ForgeDesign> Designs;
		AskDef Market, Errand;
		std::vector<std::string> Lines;       // the neighbour's, one an errand
		std::string FeastLine;                // said once, in the square on a night of lights
		glm::vec2 FeastHours{ 19.5f, 5.0f };
		bool There = false;                   // the look has it

		// Reads village.json ("" or what is wrong; none without the file).
		std::string Load(const std::string& dir);
		const VillagePart* Find(const std::string& id) const;
		const ForgeDesign* Design(const std::string& id) const;
	};

	struct AskState
	{
		std::string Resource;                 // "": nothing now
		int Count = 0, Given = 0, Number = 0;   // Number: how many have been asked this round
		float Since = 1e9f;                   // seconds of play since the last one came
		bool Done() const { return Count > 0 && Given >= Count; }
	};

	struct VillageState
	{
		// for good, from one round to the next
		std::set<std::string> Back;           // the parts repaired
		int Errands = 0;                      // the neighbour's, done: so many of the lines are told
		bool Feast = false;                   // the last line has been said
		// this round's
		std::string Choice, Piece;            // the design R chose ("" = the first), what is in the fire ("" nothing)
		int Batch = 0, Blows = 0, Forged = 0;
		float Heat = 0.0f;                    // seconds until it can be struck
		AskState Market, Errand;
		float Mark = 0.0f, Wait = 0.0f;       // (as the carpenter's bench; not saved)
	};

	struct AskResult { int Count = 0; long long Coins = 0; bool Done = false; std::string Line; };
}
