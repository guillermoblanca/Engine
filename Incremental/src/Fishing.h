#pragma once
#include <glm/glm.hpp>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

// Fishing with the rod (fishing.json; Fishing.cpp): the line is cast on a water, the float waits, goes under, and what bit is brought in without
// letting the line snap. What bites goes by the hour and the water; the squid only comes to a light. Every fish is sold at the box: nothing
// waits for them. CPU only.
namespace GB::Incremental
{
	struct FishDef
	{
		std::string Id, Model, Place;         // the resource it is, the look's model of it, the waters it lives in ("sea", "stream")
		glm::vec2 Hours{ 0.0f, 24.0f };       // the first span it bites in, and another (0, 0: none)
		glm::vec2 Also{ 0.0f };
		float Weight = 1.0f, Pull = 0.5f;     // how often among the ones that bite; how hard it pulls (0..1)
		bool Light = false;                   // only where a lantern burns
	};

	struct FishingWater
	{
		std::string Id, Place, After;         // After: the goal or hito that opens it
		glm::vec2 At{ 0.0f };                 // world x, z
		float Radius = 5.0f, Level = 0.0f;
	};

	struct FishingDef
	{
		std::string Opened;                   // the line of the first catch
		float Reach = 11.0f, Fly = 0.7f;      // metres the line is thrown, seconds it is in the air
		glm::vec2 Wait{ 4.0f, 11.0f };        // seconds until a bite
		float Bite = 1.0f;                    // seconds the float stays under
		float Reel = 0.32f, Strain = 0.42f, Ease = 0.8f;   // of the line a second; of what it bears a second, reeling and letting go
		std::vector<FishingWater> Waters;
		std::vector<FishDef> Fish;

		std::string Load(const std::string& dir);   // "" or what is wrong; none without the file
		const FishDef* Find(const std::string& id) const;
	};

	enum class FishingPhase { None, Flying, Waiting, Biting, Fighting };
	enum class FishingEvent { None, Splash, Bite, Missed, Hooked, Landed, Snapped };

	struct FishingState
	{
		std::map<std::string, int> Caught;    // by fish (saved)
		bool Used = false;                    // its line has been told (saved)
	};

	// The line somebody has out (Players.h; not saved).
	struct FishingCast
	{
		FishingPhase Phase = FishingPhase::None;
		int Water = -1;
		glm::vec2 At{ 0.0f };
		std::string Fish;                     // what is on the hook
		float Clock = 0.0f, Until = 0.0f;     // seconds in the phase, and when it ends
		float Line = 1.0f, Tension = 0.0f;    // what is left to bring in; 1: it snaps
		bool Pulling = false;                 // the fish pulls now
		float PullUntil = 0.0f;
		std::uint32_t Dice = 0x2545F491u;
	};
}
