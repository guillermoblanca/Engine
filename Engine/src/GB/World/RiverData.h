#pragma once
#include <algorithm>
#include <cstddef>
#include <glm/glm.hpp>
#include <vector>

namespace GB
{
	// A waterfall of the river: the water drops Drop metres over the lip, from Points[Point - 1] to Points[Point].
	struct RiverFall
	{
		glm::vec3 Lip{ 0.0f };          // the top of the fall, on the axis
		glm::vec2 Direction{ 1.0f, 0.0f };   // the way the water goes over it (xz, normalised)
		float Drop = 0.0f;              // metres
		float HalfWidth = 0.0f;         // of the water there
		size_t Point = 0;               // the first point below it
	};

	// The carved river: a polyline of (x, water level, z) with the flow speed (m/s) at each point.
	struct RiverData
	{
		std::vector<glm::vec3> Points;
		std::vector<float> Speed;
		float HalfWidth = 2.5f;      // meters; the widest half-width of the river (all of it when HalfWidths is empty)
		float Depth = 1.3f;          // meters below the water level (the deepest point when the river deepens downstream)
		float MouthLength = 0.0f;    // > 0: the river ends in a lake; over this length (m) the current fades to zero and the surface blends into the lake
		bool Sea = false;            // it ends at the coast (the sea is that still water): its surface fades out there without spreading over the sea
		// Half-width at each point when the river widens downstream (the hydraulic geometry of GB/World/Water/RiverHydraulics.h); empty = HalfWidth everywhere.
		std::vector<float> HalfWidths;
		// Where a steep reach was cut into pools and falls (RiverShape::FallSlope): its waterfalls, in order downstream.
		std::vector<RiverFall> Falls;

		// Half-width at fraction `t` (0..1) along segment k (from Points[k] to Points[k + 1]).
		float HalfWidthAt(size_t k, float t) const
		{
			if (HalfWidths.size() != Points.size() || k + 1 >= HalfWidths.size()) return HalfWidth;
			return HalfWidths[k] + (HalfWidths[k + 1] - HalfWidths[k]) * t;
		}
	};
}
