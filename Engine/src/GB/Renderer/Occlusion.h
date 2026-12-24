#pragma once
// What the ground hides: a small depth picture of a height grid, drawn on the CPU at the start of a frame for the camera of that same frame, and asked
// for each object before it is sent to the GPU. No GPU query is read back, so nothing appears a frame late and it runs without a window.
//
// It never hides what could be seen: the grid lies under the real ground everywhere (each of its points is the lowest height around it), a pixel of the
// picture keeps the farthest depth of its neighbourhood, and an object counts as hidden only when all of its bounds is behind.
#include <cstdint>
#include <functional>
#include <vector>
#include <glm/glm.hpp>

namespace GB
{
	class Camera;

	// A square grid of heights that lies under a ground.
	struct GroundOccluder
	{
		glm::vec2 Min{ 0.0f };         // world x, z of the first point
		float Cell = 1.0f;             // metres between points
		int Points = 0;                // a side
		std::vector<float> Heights;    // rows along x
		float Lowest = 0.0f;           // of the real ground: no shadow falls below it

		bool Empty() const { return Points < 2; }
		// The lowest of its points round a disc; -1e30 when some of it is out of the grid.
		float LowestIn(float x, float z, float radius) const;
		// `height`: the ground's. It is read every `sample` metres (the ground's own spacing or less); a point takes the lowest within a cell of it.
		static GroundOccluder Under(const std::function<float(float x, float z)>& height, glm::vec2 min, glm::vec2 max, float cell, float sample);
	};

	class OcclusionBuffer
	{
	public:
		static constexpr int Width = 240, Height = 136;

		// Draws the grid for the camera. An orthographic camera, or an empty grid, hides nothing.
		void Draw(const GroundOccluder& grid, const Camera& camera, float aspect);
		void Clear() { m_On = false; }
		bool On() const { return m_On; }

		bool Hidden(const glm::vec3& centre, float radius) const;                // a sphere
		bool HiddenBox(const glm::vec3& min, const glm::vec3& max) const;        // a box along the world's axes

	private:
		bool Behind(glm::vec2 low, glm::vec2 high, float nearest) const;   // the rectangle in picture coordinates, -1..1; `nearest`: metres along the view
		bool m_On = false;
		glm::vec3 m_Eye{ 0.0f }, m_Right{ 1.0f, 0.0f, 0.0f }, m_Up{ 0.0f, 1.0f, 0.0f }, m_Forward{ 0.0f, 0.0f, -1.0f };
		glm::vec2 m_Scale{ 1.0f };   // 1 / tan of half the angles
		float m_Near = 0.1f;
		std::vector<glm::vec3> m_Seen;     // the grid's points: picture x, y in pixels and 1 / depth (0: nearer than the near plane)
		std::vector<float> m_Raw, m_Row, m_Far;   // 1 / depth per pixel (0: nothing there), and the lowest of each neighbourhood
		static constexpr int Tile = 8;
		std::vector<float> m_Tiles;   // the lowest of m_Far in each square of Tile pixels: most of a rectangle is told by them
	};
}
