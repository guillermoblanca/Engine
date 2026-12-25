#pragma once
#include <glm/glm.hpp>
#include <string>
#include <vector>

// How the story starts (the director 2026-12-23: "la introducción cuando llegas desde el barco al puerto"): a new game begins aboard a small boat under
// sail that comes in from the open sea and stops at the dock, seen from its thwart; the eyes are free, nothing else is. Read from story.json
// ("arrival"). CPU only: the app draws the boat, says the lines and puts the player on the dock when it ends.
namespace GB::Incremental
{
	struct Arrival
	{
		struct Said { float At = 0.0f; std::string Line; };   // seconds from the start; Line in English
		struct Pose { glm::vec2 At{ 0.0f }; float Yaw = 0.0f, Speed = 0.0f; };   // world x, z; radians about +Y, the bow along +z; m/s

		struct View { glm::vec3 Eye{ 0.0f, 2.2f, 24.0f }; float Yaw = 0.0f, Pitch = 4.0f; };   // world metres; degrees, as --cam's
		View Menu;                             // what the start menu looks at
		float Seconds = 0.0f;                  // 0: there is none
		std::vector<glm::vec2> Way;            // the boat's course, plan x, y: from the open sea to its berth
		glm::vec3 Seat{ 0.0f, 1.6f, 0.0f };    // the eyes, in the boat's frame (bow +z), metres over the water
		glm::vec2 Look{ 0.0f, 15.0f };         // plan x, y: what they turn to until the player moves them
		std::vector<Said> Lines;
		std::string Title;                     // over the sea, once the first line is gone
		float TitleAt = 0.0f, TitleFor = 5.0f;
		glm::vec2 Land{ 0.0f };                // plan x, y: where the player stands when it ends
		float LandYaw = 0.0f;                  // degrees, as the spawn's
		std::string Landed;                    // the line said then
		std::vector<Said> AgainLines;          // the rounds after the first (Rounds.h) come in with these
		std::string AgainLanded;
		// How a round ends: the same course outwards, by night, looking back at the dock.
		float LeaveSeconds = 0.0f;
		glm::vec2 LeaveLook{ 0.0f };
		glm::vec3 LeaveSeat{ 0.0f, 1.7f, -2.0f };
		std::vector<Said> LeaveLines;
		std::vector<glm::vec4> Sit;            // plan x, y, yaw in degrees, metres over the floor: the automatons that sit down there
		std::vector<glm::vec4> Seats;          // with others: where they sit, in the boat's frame (their feet; degrees about up, 0 facing the bow)
		std::string Beat = "arrival";          // told in Game::Told

		static constexpr float kFade = 1.4f;   // seconds of the black at the start and at the end

		bool Empty() const { return Seconds <= 0.0f || Way.size() < 2; }
		std::string Read(const std::string& path);   // story.json: "" or what is wrong; a story without one leaves it empty
		Pose At(float seconds) const;                // it comes in at an even pace, slows down and lies still at the berth
		Pose Leaving(float seconds) const;           // from the berth, faster and faster, the bow to the open sea
		float Length() const { return m_Along.empty() ? 0.0f : m_Along.back(); }
		// How dark the screen is (0..1) and the line said at a moment ("" for none) with how strong it is.
		float Black(float seconds) const { return Black(seconds, Seconds); }
		static float Black(float seconds, float whole);
		const std::string* Line(float seconds, float& strength) const { return Line(Lines, seconds, strength); }
		static const std::string* Line(const std::vector<Said>& lines, float seconds, float& strength);

	private:
		glm::vec2 Point(float along) const;
		std::vector<glm::vec2> m_Fine;         // the course as a curve, world x, z
		std::vector<float> m_Along;            // metres from its start
	};
}
