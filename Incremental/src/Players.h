#pragma once
#include "Fishing.h"
#include <map>
#include <string>

// What each one who plays has of their own: the arms, the tool in the hand, what they ate, their skills and gestures, the lantern and the line.
// Everything else (coins, piles, works, automatons, tools made, the tree, the story) is the island's (Game). Alone, there is one. CPU only.
namespace GB::Incremental
{
	// The last use of the sell box: what went, the coins, and how many units sold lucky (x2) or jackpot (x10).
	struct SaleResult
	{
		std::string Resource;
		int Count = 0, Coins = 0, Lucky = 0, Jackpot = 0;
	};

	// A food's effect on one stat (walk, load, damage): its x(1 + Power) for Left seconds more; From: the crop, or "dish".
	struct BuffState
	{
		float Power = 0.0f, Left = 0.0f;
		std::string From;
	};

	constexpr int kPlayersMost = 4;

	// What those who play together do at once: each one waits there until the rest have come, or for so long (Game::Ready).
	enum class Together { Nothing, Bed, Boat };

	struct PlayerState
	{
		std::string Name;                          // "" the one whose game it is
		bool Here = true;                          // away: their place waits for them
		int CarriedLogs = 0;
		int CarriedPlanks = 0;                     // sawn where the pine fell
		std::map<std::string, int> Carried;        // the rest in the arms: a vein's yield with a weight (the stones)
		std::string ToolId = "hands";              // the active tool (a slot of Game::Slots())
		bool LightOn = true;                       // the hand lantern, once made
		std::map<std::string, BuffState> Buffs;    // the foods working, by stat
		std::map<std::string, float> SkillClock;   // seconds since each skill was used, while its wait lasts
		// (not saved from here on)
		struct CrackState { bool Vein = false; int Index = -1, Count = 0; } Crack;   // the last rock picked
		struct SwayState { bool Pull = false; int Count = 0; float Age = 1e9f; } Swaying;
		int Streak = 0;                            // Golpe a tiempo: strikes on the beat in a row
		FishingCast Rod;                           // the line that is out
		Together Waits = Together::Nothing;        // lying down, or aboard the boat
		SaleResult LastSale;
		std::map<std::string, int> LastGiven;      // by the last delivery
	};
}
