#pragma once
#include "GB/Core/Core.h"
#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace GB::Incremental
{
	// The clock of the day: seconds of play since dawn (0 .. Length) and the hour they are. The hours do not all last the same (hands.json `day`).
	struct DayClock
	{
		std::vector<glm::vec2> Points{ { 0.0f, 6.0f }, { 1440.0f, 30.0f } };   // seconds, hour (24 and over: past midnight), both rising
		float Start = 0.0f, Wake = 0.0f;      // hours: a new game's, the one a sleeper wakes at
		float Length() const { return Points.back().x; }
		float Hour(float seconds) const;      // 0 .. 24
		float Seconds(float hour) const;
		bool Valid() const;
	};

	// The light over the day, by data (look_real.json `day`): the way of the sun and of the moon, the skies that follow one another and the light
	// at each hour. CPU only: the app gives it to the scene.
	struct DayLook
	{
		// A body goes over in half a turn from its rise to its set (hours), in a plane that is `Peak` degrees high at `Azimuth` (from +z toward +x).
		struct Arc { float Peak = 50.0f, Azimuth = 0.0f, Rise = 6.0f, Set = 20.0f; };
		// A photographed sky: it comes in over the last one from In to Full (hours) and stays. `Glow`: where along it (0..1) its light is, which is
		// kept under the sun, or the moon: so no sky has a sun of its own.
		struct Sky { std::string Map; float In = 0.0f, Full = 0.0f, Glow = 0.5f; bool Moon = false; };
		struct Key
		{
			float Hour = 0.0f;
			float Level = 0.4f;                   // the mean light of the sky, whichever map it is
			glm::vec3 Tint{ 1.0f };
			glm::vec3 Sun{ 1.0f };                // its colour, times SunLight
			float SunLight = 0.0f, Moon = 0.0f, Stars = 0.0f, Fog = 0.001f, Shafts = 0.0f, Saturation = 1.0f, SplitTone = 1.0f, EyeMost = 1.0f, EyeLeast = 1.0f, EyeKey = 0.175f, Contrast = 1.0f;
			float Mist = 1.0f;                    // times the lit air's density (LookMist)
			glm::vec3 FogColor{ 0.5f }, SeaShallow{ 0.1f }, SeaDeep{ 0.02f };
		};
		Arc Sun, Moon;
		glm::vec3 MoonColor{ 0.6f, 0.75f, 1.0f };
		std::vector<Sky> Skies;               // in the order of the day
		std::vector<Key> Keys;                // by hour, rising
		glm::vec2 LampsOn{ 0.0f }, LampsOff{ 0.0f };   // hours: from the first lantern that is lit at dusk to the last, and as they go out at dawn (0: always lit)
		std::vector<float> Bounce;            // the hours the light that bounces is worked out for (GB::LightFieldDay): in between it is mixed
		bool Has() const { return !Keys.empty() && !Skies.empty(); }

		struct State
		{
			Key Light;
			int From = 0, To = 0;                 // of Skies
			float Blend = 0.0f;                   // of To over From
			glm::vec3 SunWay{ 0, 1, 0 }, MoonWay{ 0, 1, 0 };   // toward them; under the horizon too
			glm::vec3 Way{ 0, 1, 0 };             // toward the one that lights now, never under 4 degrees
			glm::vec3 Colour{ 0.0f };             // of that light, times its strength: 0 while they change over
			bool Night = false;                   // it is the moon
		};
		State At(const DayClock& clock, float seconds) const;
		// Whether a lantern burns: `turn` (0..1) its place among those that are lit, `early` hours before the others.
		bool Lit(float hour, float turn, float early = 0.0f) const;
		// The turn (0..1) a sky's map needs for its light to be under the body it is of.
		static float Turn(const Sky& sky, const State& state);
	};

	// The share (0..1) of what is there from one hour to another (past midnight too), coming and going in `over` hours.
	float HoursShare(float hour, const glm::vec2& hours, float over = 0.6f);

	// "" or what is wrong with it.
	std::string ReadDay(const nlohmann::json& j, DayLook& day);
	std::string ReadDayClock(const nlohmann::json& j, DayClock& clock);
}
