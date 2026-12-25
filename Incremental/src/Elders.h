#pragma once
#include <glm/glm.hpp>
#include <map>
#include <set>
#include <string>
#include <vector>

// The old automatons of the island that can be mended (elders.json; Elders.cpp): a wrench made at the bench, the part each one lacks, found by
// the marks of the days, and what it costs. Mended, each one gives for good one thing of its own. CPU only.
namespace GB::Incremental
{
	struct ElderDef
	{
		std::string Id, Title, After, Prop;   // Prop: the story's prop that is this one switched off
		std::map<std::string, int> Cost;
		std::string Part, PartModel, Hint;
		glm::vec2 PartAt{ 0.0f }, PostAt{ 0.0f };   // world x, z
		float PartLift = 0.0f, PartYaw = 0.0f, PostYaw = 0.0f;   // metres; degrees, as the look's decor
		std::string Does;                     // what its arm does at its post: hammer, hold
		std::string Gift;                     // forge, woods, boat, echo, watch
		float Power = 1.0f, Rate = 0.0f;
		std::string Wake;
		std::vector<std::string> Tells;
	};

	struct EldersDef
	{
		std::vector<ElderDef> List;
		std::string WrenchAt, WrenchAfter;
		std::map<std::string, int> WrenchCost;
		float Seconds = 5.0f;                 // how long mending one takes
		bool There = false;                   // the look has them (without it there is none, nor the wrench)

		// Reads elders.json ("" or what is wrong; none without the file).
		std::string Load(const std::string& dir);
		int Find(const std::string& id) const;
	};

	struct EldersState
	{
		bool Wrench = false;
		std::set<std::string> Parts, Awake;   // the elders whose part was found; those mended
		float Clock = 0.0f;                   // the boat's order: seconds to the next piece
		int Loaded = 0, Filled = 0;           // pieces and whole orders loaded that way
		long long Coins = 0;                  // what they paid
	};
}
