#pragma once
// D112 (documentation/01_diseno/PLAYTEST_2026-12-18_PROPUESTAS.md, notes 18 and 19): the pace of hunger and thirst is data. The "needs" block of
// the "tribe" section (assets/data/rules/tribe.json) gives NeedsConfig (GB/AI/Needs.h): how fast hunger, thirst and rest empty, what a meal
// and a unit of water give back, when a member is hungry and when eating and drinking become options. The day's length stays the climate's
// (climate.daySeconds, world.json), and how fast hunger kills stays society.life.starveDamage. The shipped values are the ones the code had,
// so nothing changes until design balances them. What a meal gives to thirst may also be said per food (social.diet.foods.<id>.thirst, P-A1).
#include "GB/AI/Needs.h"
#include <string>

namespace GB
{
	// Reads the "needs" block of the "tribe" section of a content file into `needs`. A file without it changes nothing; on a mistake it returns
	// why and changes nothing. Every key is optional (what it does not say keeps its value); an unknown key is a mistake.
	// { "tribe": { "needs": { "hungerSeconds": 900, "thirstSeconds": 1500, "restSeconds": 1000, "sleepGain": 0.4, "warmGain": 0.5,
	//   "thirstDamage": 0.45, "coldDamage": 0.04, "healPerSecond": 0.08, "nightFrom": 21, "nightTo": 6, "foodHunger": 25, "foodThirst": 6,
	//   "waterThirst": 35, "hungryBelow": 35, "eatBelow": 60, "drinkBelow": 60 } } }
	std::string LoadNeedsRules(const std::string& json, NeedsConfig& needs);
	// The needs of the game's pack (read once; the code's values where the pack says nothing).
	NeedsConfig DefaultNeedsConfig();
}
