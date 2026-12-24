#pragma once
// Which point lights reach each part of the view, so that a pixel only works out those (lib/lamps): the view is cut in X x Y tiles and Z slices of
// depth, each slice deeper than the one before. CPU only: no GPU type. Renderer uploads it.
#include "Light.h"
#include <cstdint>
#include <vector>
#include <glm/glm.hpp>

namespace GB
{
	class LampCells
	{
	public:
		static constexpr uint32_t X = 16, Y = 9, Z = 24;
		static constexpr float Near = 0.5f, Far = 120.0f;   // metres: the end of the first slice, the start of the last, that has no end

		// The first `count` lights. `projection`: GL's perspective, of which the scales are read. A light with no radius reaches every cell.
		void Build(const std::vector<PointLight>& lights, size_t count, const glm::mat4& view, const glm::mat4& projection);
		// One cell with them all (an orthographic camera).
		void BuildWhole(size_t count);

		// By cell (x + X (y + Y z)) where its lights start in Data and how many, then the lights, each cell's in the scene's order.
		const std::vector<uint32_t>& Data() const { return m_Data; }
		bool Whole() const { return m_Whole; }
		static uint32_t SliceOf(float depth);
		// As the shader looks it up: the lights of the cell a place of the world is in.
		std::vector<uint32_t> At(const glm::vec3& place, const glm::mat4& viewProjection) const;

	private:
		struct Entry { uint32_t Cell, Light; };
		std::vector<Entry> m_Entries;
		std::vector<uint32_t> m_Data;
		bool m_Whole = false;
	};
}
