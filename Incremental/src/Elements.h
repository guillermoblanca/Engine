#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

// La isla que se hace sola: the elements of the island (diseno-elementos.md 3) and where they stand (layout.json). An element is one or more
// models of visuals_incremental.json; a part with a motion moves at its pace (rule 7: every machine has a moving part, still = jammed or empty).
// CPU only: the game draws them, the tests check their budgets.
namespace GB::Incremental
{
	// How a moving part moves, about its own origin (the pivot: the model is built around it), in the part's frame.
	//   spin:    turns about Axis, Rate turns per minute
	//   swing:   turns back and forth about Axis, Amplitude degrees, Period seconds (a saw's frame rocks, a crane's arm)
	//   hammer:  lifts slowly about Axis to Amplitude degrees and drops fast (the trip hammer's helve, a press lever)
	//   press:   moves along Axis like the hammer, Amplitude metres (a die that falls, a hopper's gate)
	//   slide:   moves along Axis from 0 to Amplitude metres and starts again (things on a belt, logs in the flume)
	//   shuttle: moves to and fro along Axis, +- Amplitude metres, Period seconds (a frame saw's strokes)
	//   breathe: scales along Axis by 1 +- Amplitude, Period seconds (bellows)
	//   flicker: scales by 1 +- Amplitude unevenly (a flame)
	//   bob: a thing afloat: up and down by Amplitude, leaning up to Rate degrees, Period seconds
	struct Motion
	{
		std::string Type;                 // "" = still
		glm::vec3 Axis{ 0.0f, 1.0f, 0.0f };
		float Rate = 0.0f;                // spin: turns per minute
		float Period = 1.0f;              // the others: seconds per cycle
		float Amplitude = 0.0f;
		float Phase = 0.0f;               // 0..1 of a cycle: copies of one motion out of step (things along a belt)
	};

	struct ElementPart
	{
		std::string Model;                // a model of visuals_incremental.json
		glm::vec3 Position{ 0.0f };       // in the element's frame (origin at the centre of its base, front toward +Z)
		glm::vec3 Rotation{ 0.0f };       // degrees: pitch, yaw, roll
		float Fill = 1.0f;                // the model's state fraction (a pile's height: VisualPart ShowFrom/ShowTo)
		Motion Move;
	};

	struct Element
	{
		std::string Id, Kind;             // kind: "node", "station", "machine", "building", "pile", "tool", "prop"
		glm::vec2 Footprint{ 1.0f };      // metres (x, z): fixed from phase 1 on (rule 5)
		glm::vec4 Floor{ 0.0f };          // the part of it that is built on: middle x, z and size (all of it, unless the data says); the grass comes up to it
		float Height = 1.0f;              // metres, for framing and the look-at
		float Obstacle = 0.0f;            // radius the player cannot walk through (0 = walkable)
		bool Big = false;                 // a big machine or building: 40 primitives instead of 24 (rule 1)
		bool SitsLow = false;             // a rock or a heap: stands on the lowest ground under its footprint, sunk into a slope (StandHeight)
		// a building or work of the map v3 whose goal is not in economy.json yet (the house's phases, the bed, the automatons' station, the
		// chutes T2-T4, the sawmill's stall, the garden beds): while no goal builds it the game draws only its stakes (a site); once a goal
		// unlocks it, the goal's site takes it over
		bool Site = false;
		std::vector<ElementPart> Parts;
		bool Moves() const;
	};

	struct Placement
	{
		std::string Element, Zone;        // the zone of island.json it stands in
		float X = 0.0f, Z = 0.0f;         // world metres (layout.json gives the plan's x, y: X = x, Z = -y)
		float Yaw = 0.0f, Scale = 1.0f;   // yaw in degrees about +Y (world)
		float Fill = -1.0f;               // < 0: the parts' own
		std::string Hito;                 // a pass's rubble, pillar or steps (FeaturePlacements): the hito whose work changes it
	};

	// The height the game stands an element at, on `ground(x, z)` (world metres): the ground at its centre, where the base of its models
	// goes; an element that sits low (rocks, heaps) takes the lowest ground under its centre and the four corners of its footprint instead,
	// so it sinks into a slope rather than float over its low side (plan-isla-referencia phase 2: nothing floats).
	template <class Ground>
	float StandHeight(const Element& e, glm::vec2 worldXZ, float yawDegrees, float scale, Ground&& ground)
	{
		float h = ground(worldXZ.x, worldXZ.y);
		if (!e.SitsLow) return h;
		const float yaw = glm::radians(yawDegrees);
		const glm::vec2 ax{ std::cos(yaw), -std::sin(yaw) }, az{ std::sin(yaw), std::cos(yaw) };   // world (x, z) of the local X and Z axes
		const glm::vec2 half = 0.5f * scale * e.Footprint;
		for (int i = 0; i < 4; ++i)
		{
			const glm::vec2 c = worldXZ + ax * (half.x * (i & 1 ? 1.0f : -1.0f)) + az * (half.y * (i & 2 ? 1.0f : -1.0f));
			h = std::min(h, ground(c.x, c.y));
		}
		return h;
	}

	// The motion's transform at time t (seconds) of a running part; identity when still or not running.
	glm::mat4 MotionMatrix(const Motion& motion, float t, bool running = true);
	bool IsKnownMotion(const std::string& type);
}
