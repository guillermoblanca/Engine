#pragma once
#include "GB/World/Water/LakeOutline.h"
#include "GB/World/Water/RiverHydraulics.h"
#include "GB/World/Water/WaterField.h"
#include "GB/World/Heightmap.h"
#include <glm/glm.hpp>
#include <vector>

namespace GB
{
	// Digging water into a heightmap. Terrain used to do this itself inside CreateHills; now the terrain only
	// holds the heights and the carver (SRP) shapes them: the lake basin is applied to each height as it is
	// generated, the river is carved afterwards along its path. The numbers that were literals inside that code
	// live in these structs, so a generator can choose them and a test can vary them.

	// The lake of a terrain recipe. Radius 0 = no lake.
	struct LakeShape
	{
		glm::vec2 Center{ 0.0f, 0.0f };
		float Radius = 0.0f;        // meters of the water edge
		float Depth = 2.5f;         // meters below Level at the centre
		float Level = 1.0f;         // height of the water surface
		// Steepest rise of the ground away from the shore (meters per meter, 0 = unlimited): hills next to the basin are cut down to this
		// cone, so the lake gets a gentle bank instead of a cliff with a jagged edge.
		float BankSlope = 0.3f;
		float BankLift = 0.45f;     // how far above Level the raised bank stands
		LakeOutline Outline;        // the shape of the shore (a circle by default)
	};

	// The river of a terrain recipe. An empty path = no river.
	struct RiverShape
	{
		std::vector<glm::vec2> Path;   // control points (xz), smoothed with a Catmull-Rom spline
		float Width = 5.0f;            // meters of water (at the mouth, when there is a Discharge)
		float Depth = 1.3f;            // meters below the water level (at the mouth, when there is a Discharge)
		// Relative discharge q (0..1) at each control point of Path: the drainage area that reaches it over the area that reaches the mouth. Empty = a
		// uniform river (one width, one depth, the old rule of thumb for the speed). With one the river widens and deepens downstream and its current
		// follows Manning's equation: see GB/World/Water/RiverHydraulics.h.
		std::vector<float> Discharge;
		HydraulicRules Hydraulics;
		float MouthLength = 16.0f;     // meters over which a river blends into the lake it flows into
		// The level of the still water the river ends in when that is not the lake (the sea round an island): the river comes down to it at its
		// last point, opening out as at a lake's mouth. Below -1e8 = none (the river ends where its path does, or at the lake).
		float EndLevel = -1e9f;
		// A river with a Discharge starts as a spring: over this many metres from its source it narrows to SourceWidth of its width and shallows
		// to SourceDepth of its depth, so it rises out of the ground instead of starting as a cut channel. 0 = no spring (the old start).
		float SpringLength = 26.0f;
		float SourceWidth = 0.45f, SourceDepth = 0.2f;
		// A river that flows out of a lake (an island's, whose river runs on to the sea): it leaves at the lake's level and its channel cuts the
		// lake's bank. Radius 0 = none. (The outline is the lake's own, LakeOutline.h.)
		struct Outflow { glm::vec2 Center{ 0.0f }; float Radius = 0.0f; float Level = 0.0f; LakeOutline Outline; } FromLake;
		// A river with a Discharge does not run down a steep reach as one sloping sheet: where its water falls more than FallSlope metres per
		// metre, the reach becomes a staircase of flat pools cut into the hill, each ending at a waterfall about FallStep metres high (a little
		// more where it is steeper, varied along the river). 0 = no falls.
		float FallSlope = 0.14f;
		float FallStep = 2.2f;
		// Reaches that are not all alike: along the course the width swings by up to this fraction (wide, shallow pools and narrow, deeper
		// runs, from noise of VariationSeed over a few tens of metres). 0 = the width of the hydraulic geometry alone.
		float WidthVariation = 0.0f;
		uint32_t VariationSeed = 0;
	};

	// The height of one terrain sample once the lake is dug: `h` is what the hills alone give at `pos`.
	float ApplyLakeBasin(float h, const glm::vec2& pos, const LakeShape& lake);

	// Carves the valley of the river into `heights` and returns the river as data (its points, the current and the
	// width). The water level only ever descends along the path; near a lake it comes down to the lake's level.
	RiverData CarveRiver(Heightmap& heights, const RiverShape& river, const LakeShape& lake);
}
