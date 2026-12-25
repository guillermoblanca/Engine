#pragma once
#include "GB/Game/CharacterController.h"
#include "GB/Scene/MeshData.h"
#include "MineData.h"
#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

// The mine's ground and rock, on the CPU: the bore as a distance field (its halls, the great chamber and its skylight, roughened), the floor and
// the walkways one walks, the line of the wagons, and the meshes made of them.
namespace GB::Incremental
{
	// A smooth line through points with its length: At(s), Dir(s) (plan, unit), Nearest(p).
	class MineLine
	{
	public:
		void Set(const std::vector<glm::vec2>& points, float step = 0.2f);
		float Length() const { return m_Step * static_cast<float>(m_At.empty() ? 0 : m_At.size() - 1); }
		glm::vec2 At(float s) const;
		glm::vec2 Dir(float s) const;
		float Nearest(glm::vec2 p, float* distance = nullptr) const;
	private:
		std::vector<glm::vec2> m_At;
		float m_Step = 0.2f;
	};

	// What of the mine is there now (the works bought): it changes where one can go.
	struct MineOpenings
	{
		std::vector<char> Barriers, Sections;   // by MineDef's: gone; restored
		bool Box = false;                      // the sale box is set up
		bool Gone(size_t barrier) const { return barrier < Barriers.size() && Barriers[barrier]; }
		bool Restored(int section) const { return section < 0 || (static_cast<size_t>(section) < Sections.size() && Sections[static_cast<size_t>(section)]); }
	};

	class MineShape
	{
	public:
		void Build(const MineDef& def);
		bool Ready() const { return m_Def != nullptr; }
		const MineDef& Def() const { return *m_Def; }

		// Plan (x to the right, y inwards) and height <-> world.
		glm::vec3 World(glm::vec2 plan, float h = 0.0f) const { return { m_Def->Origin.x + plan.x, h, -(m_Def->Origin.y + plan.y) }; }
		glm::vec2 Plan(glm::vec2 xz) const { return { xz.x - m_Def->Origin.x, -xz.y - m_Def->Origin.y }; }
		bool Contains(glm::vec2 xz) const;   // a world point of the mine's plan (and not of the island)

		float Rock(const glm::vec3& p) const;       // p: plan x, height, plan y. < 0 in the open, > 0 in the rock (about metres)
		float Bore(const glm::vec3& p) const;       // the same without its roughness
		float Floor(glm::vec2 plan) const;          // the floor's height (a little uneven, flat along the rails)
		// The ground for someone whose last firm ground was at `feet`: the floor or the walkways, rising steeply at the walls and the rails, so
		// the character controller slides along them.
		float Ground(glm::vec2 xz, float feet, const MineOpenings& open) const;
		// The deck and the stairs alone: their height with the rail's rise outside them.
		float DeckGround(glm::vec2 plan) const;

		const MineLine& Track() const { return m_Track; }
		const MineLine& BranchLine() const { return m_Branch; }
		const MineLine& Line(int route) const { return route == 1 && m_Way.Length() > 0.0f ? m_Way : m_Track; }   // the train's way: 0 the track, 1 by the branch
		const MineLine& DeckLine() const { return m_Deck; }
		float BarrierS() const { return m_BarrierS; }   // where the line is closed before the shoring

		struct VeinSpot { glm::vec3 At{ 0.0f }; glm::vec3 Out{ 0.0f }; glm::vec2 Stand{ 0.0f }; float StandHeight = 0.0f; };   // world: its middle on the wall, the way out of it, where its miner stands (plan)
		const std::vector<glm::vec3>& Lamps() const { return m_Lamps; }   // plan x, y and the height, as they hang
		// Every light of the mine, in the world: the lanterns first (as many as Lamps), then the still ones (the day, what the walls give back).
		struct Light { glm::vec3 At{ 0.0f }, Color{ 1.0f }; float Intensity = 0.0f, Radius = 1.0f, Size = 0.0f; int Section = -1; float Dim = 0.0f; bool Day = false; };   // Day: it goes with the hour outside; Dim: its share until its stretch is restored (a lantern: 0)
		const std::vector<Light>& Lights() const { return m_Lights; }
		const std::vector<VeinSpot>& Veins() const { return m_Veins; }
		// From an open point along a direction (plan x, h, y) to the rock: the point on it. false: none within `reach`.
		bool Cast(const glm::vec3& from, const glm::vec3& dir, float reach, glm::vec3& hit) const;
		glm::vec3 Inward(const glm::vec3& p) const;   // the way out of the rock at a point (unit)

		// The frames of the galleries: where each set of timbers stands (plan), its way (unit), half its opening, the cap's height and its beams' thickness.
		struct Frame { glm::vec2 At, Dir; float Half, Cap, Thick; };
		const std::vector<Frame>& Frames() const { return m_Frames; }
		// What stands in the way: the frames' posts, the walkway's, the props.
		void Solids(std::vector<SolidObstacle>& out, const MineOpenings& open) const;
		std::vector<glm::vec2> DeckPosts() const;     // (plan) the posts under the walkway's inner side

		struct Part { std::string Material; MeshData Mesh; int Vein = -1; int Barrier = -1; bool Shadow = true; int Until = -1;   // Barrier: which it is of (gone with it); Until: there until this stretch is restored
			std::vector<float> Base; std::vector<uint64_t> Sees; };   // MineLight.cpp: its tangents' w before the lanterns' shadows; by vertex the lights it sees (the wood's; the rest reads the grid)
		// Which lights reach each place, a bit a light: near the walls on the rock's own grid, finer on the floor. From it Relight works out, for the
		// lights that burn now (their share of what they give: 0 out), the share of their light that arrives at each vertex (Material::BakedLight).
		struct LightGrid
		{
			struct Node { glm::vec3 At{ 0.0f }; std::array<uint64_t, 3> Sees{}; };   // (world; three places of each flame on the floor, one on the walls)
			glm::vec3 Lo{ 0.0f }; glm::ivec3 N{ 0 }; float Cell = 0.25f;
			std::vector<int> WallAt, FloorAt;
			std::vector<Node> Wall, Floor;
			int W = 0, L = 0;
		};
		// Sets the shares in the tangents of `parts`; the parts where something changed.
		std::vector<char> Relight(const LightGrid& grid, std::vector<Part>& parts, const std::vector<float>& burning) const;
		// The lights' shares as the mine stands (as many as Lights).
		std::vector<float> Burning(const MineOpenings& open) const;
		// Every mesh of the mine that never moves, in world metres, by material (visuals.json): the rock, the floor, the timbers, the rails, the
		// walkways and the veins (their lumps in the wall). The same data and seed give the same meshes.
		// The floor as it is drawn (MineFloor.cpp): Floor with its lumps, the ballast of the line and the hollows where the water stands.
		float Relief(glm::vec2 plan) const;
		// A pool: where the floor falls under `Level` within its reach there is water, so its shore is the ground's own.
		struct Puddle { glm::vec2 At{ 0.0f }, Along{ 1.0f, 0.0f }; float Long = 0.5f, Wide = 0.3f, Level = 0.0f; };
		const std::vector<Puddle>& Puddles() const { return m_Puddles; }
		// What the floor's colour is multiplied by over the whole plan: damp round the pools, dust where feet and wagons go, the clay under the veins.
		struct FloorTint { int Width = 0, Height = 0; glm::vec4 Rect{ 0.0f }; std::vector<uint8_t> Rgba; };   // Rect: world x, z of its first texel, its size
		FloorTint Tint(float texel = 0.09f) const;
		// (every light burning; `grid`, if asked for, to light it otherwise)
		std::vector<Part> Meshes(float cell = 0.25f, LightGrid* grid = nullptr) const;

	private:
		// The rock's field on a grid (plan x, height, plan y), > 0 in the rock and under the floor.
		struct Field { glm::vec3 Lo{ 0.0f }; glm::ivec3 N{ 0 }; float Cell = 0.25f; std::vector<float> V; float At(const glm::vec3& p) const; };
		Field RockMeshes(float cell, std::deque<Part>& out) const;
		void PlaceLights();                                              // MineLight.cpp
		LightGrid BakeLight(const Field& field, std::vector<Part>& parts) const;
		void WoodMeshes(std::deque<Part>& out) const;
		void FloorMeshes(std::deque<Part>& out) const;   // MineFloor.cpp
		void MakePuddles();
		void RuinMeshes(std::deque<Part>& out) const;
		void IvyMeshes(std::deque<Part>& out) const;
		void VeinMeshes(const Field& field, std::deque<Part>& out) const;
		float WallAt(glm::vec2 plan) const;   // Rock at a person's height, from the grid

		const MineDef* m_Def = nullptr;
		std::vector<MineLine> m_Halls;
		MineLine m_Track, m_Branch, m_Way, m_Deck;
		float m_BarrierS = 0.0f;
		std::vector<Puddle> m_Puddles;
		std::vector<glm::vec3> m_Lamps;
		std::vector<Light> m_Lights;
		std::vector<VeinSpot> m_Veins;
		std::vector<Frame> m_Frames;
		glm::vec2 m_Min{ 0.0f }, m_Max{ 0.0f };
		std::vector<float> m_Wall;
		int m_WallW = 0, m_WallH = 0;
	};

	// A broken stone of radius 1: a ball cut by planes, flat faces and sharp edges (the ore in the walls and in the wagons). UVs in metres at `size`.
	MeshData MineLump(unsigned seed, float size);
	// A piece of a mineral that breaks in glassy planes: a solid cut by planes, its faces whole. UVs in metres, each face its own part of the picture.
	MeshData MineShard(unsigned seed, float size);
	// A crystal of quartz standing on the origin: six sides and a point (its UVs: one of the three crystals of the picture, 1 at the point).
	MeshData MineCrystal(unsigned seed, float radius, float height);
	// Lumps heaped over a rectangle (half x, half z), `share` of 4: a wagon's load is four of these, one material each.
	MeshData MineHeap(unsigned seed, glm::vec2 half, float rise, int count, float size, bool shards = false);
}
