#pragma once
#include "EnvironmentMap.h"
#include <glm/glm.hpp>

namespace GB
{
	struct Environment
	{
		glm::vec3 SkyTop{ 0.10f, 0.25f, 0.62f };
		glm::vec3 SkyHorizon{ 0.50f, 0.60f, 0.76f };
		glm::vec3 SkyGround{ 0.14f, 0.13f, 0.12f };
		float Intensity = 1.0f;

		glm::vec3 FogColor{ 0.58f, 0.66f, 0.78f };
		float FogDensity = 0.0f;
		float FogHeightFalloff = 0.0f;
		float HazeDensity = 0.0f, HazeReach = 0.0f;   // more fog round the eye, that ends HazeReach metres away (a misty place in a clear land)
		float Wetness = 0.0f;
		float SnowCover = 0.0f;
		const EnvironmentMap* EnvMap = nullptr;
		// A second map that comes in over the first (EnvBlend 0 .. 1), each with its Rotation, its Exposure and a tint: the background, the ambient
		// light and the reflections go from one to the other together, on the GPU. A day needs only the two that are up.
		const EnvironmentMap* EnvNext = nullptr;
		float EnvBlend = 0.0f;
		glm::vec3 EnvTint{ 1.0f }, EnvNextTint{ 1.0f };
		// The sun and the moon as they are seen, apart from the light (Scene::Sun is one of them, or neither while they change over). Off: a glow and,
		// with stars, a moon where the light comes from. The maps must not have a disc of their own.
		struct SkyBodies
		{
			bool On = false;
			glm::vec3 SunWay{ 0.0f, 1.0f, 0.0f }, MoonWay{ 0.0f, 1.0f, 0.0f };   // toward them (unit)
			glm::vec3 SunLight{ 0.0f }, MoonLight{ 0.0f };                       // the glow round the sun; the moon's face
		} Bodies;
		float Stars = 0.0f;
		float CloudCover = 0.0f;
		float Time = 0.0f;
		glm::vec3 Wind{ 2.0f, 0.0f, 0.8f };

		float Exposure = 1.0f;
		float BloomThreshold = 1.0f;
		float BloomIntensity = 0.5f;
		float BloomRadius = 1.0f;
		float Vignette = 0.25f;

		glm::vec3 ShadowCenter{ 0.0f };
		float ShadowRadius = 12.0f;
		// ShadowFar > 0: the shadow in three cascades (ShadowCascades.h) instead of one map: ShadowNear and ShadowFar are the radii of the sharp one
		// inside ShadowRadius and of the one for the far ground. In order: near < radius < far.
		float ShadowNear = 0.0f, ShadowFar = 0.0f;
	};
}
