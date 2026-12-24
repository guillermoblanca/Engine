#pragma once
#include "IncrementalData.h"
#include "GB/Scene/CharacterTypes.h"
#include "GB/World/Heightmap.h"
#include <memory>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

// The automatons' ways over the island (economia-progresion-v3.md 5; the director's order of 2026-12-22: they never cross the terraces'
// cliffs). A graph of the walked paths of island.json, every ~2 m along each, joined where one path meets another, and of the walkable
// ground: a grid every 3 m over the land whose neighbours are linked where the ground between them is no steeper than the paths (the
// terraces, the quarry, the pines; never a wall, a cliff or the stream's channel). A bot walks straight to the nearest point it reaches,
// along the graph (the way pulled straight where the ground allows), and straight to what it works.
// CPU only: the island's description and its ground (the same heightmap the game walks), every straight stretch checked on it.
namespace GB::Incremental
{
	class IslandNav
	{
	public:
		struct Edge
		{
			int To = -1;
			float Length = 0.0f;
			std::string Gate;   // the hito or goal that opens it ("" always)
		};
		using GateFn = std::function<bool(const std::string&)>;

		void Build(const IslandDesc& desc);
		bool Empty() const { return Points.empty(); }
		// What stands on the ground for good (a look's rocks, trunks and walls): from here on no way goes through it, but for the last steps to what is worked there (a target may stand in a solid or against it).
		// Replaces the ones given before. Solids lower than a step, or over a bot's head, are not in the way.
		void SetSolids(const std::vector<SolidObstacle>& solids);
		// Whether a bot's body at a world point is in one of them.
		bool InSolid(glm::vec2 at) const;

		// Can a bot walk straight from a to b (world X, Z)? On the ground, sampled every half metre, nowhere steeper than the paths' maxGrade
		// (a terrace's wall, a shelf's cliff, the stream's channel are steeper) and never in the sea.
		bool Straight(glm::vec2 a, glm::vec2 b) const;
		// The nearest point of the graph a bot at `at` reaches straight (-1: none); cached by position.
		int Access(glm::vec2 at) const;
		// The way from `from` to `to` (world): the points to walk through, `to` last; false when there is none (a closed gate, a cliff). A
		// straight stretch (under 30 m, or to and from the graph) never crosses a closed gate.
		bool Route(glm::vec2 from, glm::vec2 to, const GateFn& open, std::vector<glm::vec2>& route, float* length = nullptr) const;
		// Lengths of the ways from `from` to every point of the graph (1e9: unreached) and the access of `from` (-1: none).
		std::vector<float> Distances(glm::vec2 from, const GateFn& open, int* access = nullptr) const;
		// The length of the way to `to` with the distances from Distances (1e9: unreached).
		float Via(const std::vector<float>& dist, glm::vec2 to) const;

		std::vector<glm::vec2> Points;          // world X, Z
		std::vector<std::vector<Edge>> Edges;

	private:
		void BuildGraph();
		const IslandDesc* m_Desc = nullptr;
		size_t m_PathPoints = 0;               // the first Points are the paths', the rest the ground's grid
		std::vector<unsigned char> m_Taken;    // the ground in solids, a cell every kMask metres over m_Ground (empty: none)
		int m_TakenX = 0, m_TakenZ = 0;
		std::shared_ptr<Heightmap> m_Ground;   // the island's ground (the game's own heightmap), for the grade
		// the gate of a world point: the zone that opens with a hito or goal it lies in, or the pass whose rubble it stands by ("" open)
		std::string GateAt(glm::vec2 world) const;
		// every gate the straight stretch from a to b crosses is open (sampled every half metre)
		bool GatesOpen(glm::vec2 a, glm::vec2 b, const GateFn& open) const;
		// Access, but only a point reached without crossing a closed gate (not cached: it depends on the gates)
		int AccessOpen(glm::vec2 at, const GateFn& open) const;
		void Link(int a, int b, const std::string& gate);
		std::vector<int> ShortestPath(int from, int to, const GateFn& open) const;
		mutable std::map<std::pair<int, int>, int> m_Access;
	};
}
