#pragma once

#include "RenderObject.h"
#include <glm/glm.hpp>

namespace GB
{
	struct Frustum
	{
		glm::vec4 Planes[6];
	};

	class OcclusionBuffer;
	// What a pass other than the objects' may leave out (ScenePerformance): null, nothing.
	struct SeenBy
	{
		const Frustum* View = nullptr;
		const OcclusionBuffer* Hidden = nullptr;
	};

	Frustum MakeFrustum(const glm::mat4& viewProjection);

	// Computes the world-space bounding sphere for an object.
	// Returns false when the object does not provide a usable bound.
	bool BoundsOf(const RenderObject& object, glm::vec3& center, float& radius);

	bool InFrustum(const Frustum& frustum, const glm::vec3& center, float radius);
	bool BoxInFrustum(const Frustum& frustum, const glm::vec3& min, const glm::vec3& max);   // a box along the world's axes
}
