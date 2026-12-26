#pragma once
#include "Game.h"
#include "IncrementalData.h"
#include "GB/Game/CharacterController.h"
#include "GB/Scene/CharacterTypes.h"
#include <functional>
#include <map>
#include <string>
#include <vector>

// La isla que se hace sola: what the player bumps into (bugs of the playtest of 2026-12-22: the house, the station, the chutes and the stall
// were walked through). Each element has its rough shape in colliders.json (boxes and circles with a height, in the element's frame) or, when
// it has none there, a circle of its obstacle radius (nodes) or a box of its footprint (the rest with an obstacle). What stands in the world
// follows the loop as the game draws it: the house's phase that is built and not replaced, the ruin until F1, a stall once open, the chutes'
// lines with their trestles once built, the automatons' posts once bought, a pass's rubble until its hito. CPU only: the game and the test incremental_walk share it.
namespace GB::Incremental
{
	// The player's body for the engine's controller: 0.3 m of radius, wading knee-deep (the sea is the edge), quick turns, and (stable = true, the
	// game; false for --element) the stable-ground rules of hands.json controller (Hands::ControllerDef): steps of at most stepHeight walked up,
	// ledges of at most jumpStepHeight jumped up, no slope over maxSlope climbed, walls slid along, solids met where they overlap the body
	// (playtest 2026-12-22: the terraces' cliffs were climbed hop by hop; then too stiff, the director wanted small slopes and jumps climbed).
	// The walking speeds follow the loop's stats (the app sets them every frame).
	constexpr float kSolidStepHeight = 0.4f;   // the solids lower than this are walked through (a kerb); a garden bed's frame (0.45 m) is walked round
	void PlayerBody(GB::CharacterConfig& config, const Hands::ControllerDef& climb, bool stable = true);

	// The sea is the edge where the coast is a cliff: the island's ground meets the sea at the coastline at sea level, so a strip about a metre
	// wide (dry at the cliff's foot, then knee-deep) runs round every cliff coast, and with steps of 0.5 m and jumps of a metre the player
	// walked it round to the closed coasts (2026-12-22, the controller's tuning: from the vega's west shore to the far coast). OnCliffCoast:
	// within kCoastRail metres of the coastline (either side), away from the beaches (a zone with beach: true, out to 1.5 x beachWidth from
	// it). CloseCliffCoasts makes those spots water too deep to wade in the walker's world (the game's and the tests'); the drawn ground and
	// sea are not touched.
	constexpr float kCoastRail = 1.5f;
	bool OnCliffCoast(const IslandDesc& island, glm::vec2 plan);
	void CloseCliffCoasts(GB::CharacterWorld& world, const IslandDesc& island);

	// Whether one can walk or jump from `at` to one of the island's paths open now (gateOpen: of a Path's Opens), by the ground and the water
	// alone. False: a ledge at the foot of a cliff, with no way back up nor into the sea.
	bool WayOut(const GB::CharacterWorld& world, const GB::CharacterConfig& body, const IslandDesc& island, glm::vec2 at, const std::function<bool(const std::string&)>& gateOpen);

	// One shape in an element's frame (origin at the centre of its base, metres, before the placement's scale).
	struct ColliderShape
	{
		bool Round = false;
		glm::vec2 At{ 0.0f };      // local x, z
		glm::vec2 Size{ 1.0f };    // a box's full size along local x, z; a circle's radius is Size.x
		float Yaw = 0.0f;          // degrees about +Y, in the element's frame
		float Bottom = 0.0f, Top = 1.0f;   // metres over the element's base
	};

	struct ColliderSet
	{
		std::map<std::string, std::vector<ColliderShape>> Elements;   // the ones colliders.json names (an empty list: walkable)
		// the shapes of an element: its own, or the default (a node: a circle of its obstacle; with an obstacle: a box of its footprint; else none)
		std::vector<ColliderShape> Of(const Element& e) const;
		bool Listed(const std::string& id) const { return Elements.count(id) > 0; }
	};

	// colliders.json: { "elements": { id: [ {"box": [x, z, sx, sz], "y": [bottom, top], "yaw": deg} | {"circle": [x, z, r], "y": [...]} ],
	// or { "like": id, "add": [...] } } }. Returns what is wrong ("" = fine).
	std::string LoadColliders(const std::string& path, ColliderSet& out);

	// The shapes of an element placed at base (world), turned yawDegrees about +Y and scaled, into the character's solids. topScale scales the
	// heights (a pile drawn at a fill).
	void AddElementSolids(const std::vector<ColliderShape>& shapes, glm::vec3 base, float yawDegrees, float scale, std::vector<GB::SolidObstacle>& out, float topScale = 1.0f);

	// A chute's line once built (moved from the app so the test walks the same trestles): from over its mouth down its island.json line (T2,
	// T3) or straight to `pileAt` (T1), a point every 2 m, never under the ground, over a path high enough to walk under.
	std::vector<glm::vec3> ChuteLinePoints(const Content& content, const Hands::ChuteDef& chute, glm::vec2 siteAt, float siteYawDegrees, const glm::vec2* pileAt,
		const std::function<float(float, float)>& ground);
	constexpr float kTrestleUnder = 0.02f;   // the gap between a trestle's cap and the trough it bears
	// The trestles under a chute's line and its trough, as solids: legs about every 1.6 m (as the game draws them), the trough between them.
	void AddChuteSolids(const std::vector<glm::vec3>& line, const std::function<float(float, float)>& ground, std::vector<GB::SolidObstacle>& out);
	void AddFlumeSolids(const FlumeRun& run, std::vector<GB::SolidObstacle>& out);

	// The layout's scenery that stands there from the start for good (rocks, stacks of planks, ruins, the station): what the automatons walk
	// round (IslandNav::SetSolids). Not the loop's own: nodes, goals' sites, piles, stalls, a pass's rubble.
	void AddScenerySolids(const Content& content, const std::vector<Placement>& placements, const ColliderSet& colliders, const std::function<float(float, float)>& ground,
		std::vector<GB::SolidObstacle>& out);

	// Everything solid in the island now: the placements (layout and features) as the loop has them, its nodes, sites, piles, chutes and flume.
	// pileFill(element) gives a home pile's drawn fill (0..1; null: full).
	struct WorldSolidsInput
	{
		const Content* Data = nullptr;
		const Game* Loop = nullptr;
		const ColliderSet* Colliders = nullptr;
		const std::vector<Placement>* Placements = nullptr;
		const FlumeRun* Flume = nullptr;
		std::function<float(float, float)> Ground;
		std::function<float(const std::string&)> PileFill;
	};
	void CollectWorldSolids(const WorldSolidsInput& in, std::vector<GB::SolidObstacle>& out);
}
