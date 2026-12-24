#pragma once
#include <glm/glm.hpp>

namespace GB
{
	struct DirectionalLight
	{
		glm::vec3 Direction{ -0.5f, -1.0f, -0.35f };
		glm::vec3 Color{ 1.0f, 0.94f, 0.82f };
		float Intensity = 4.0f;
		bool CastShadows = true;
	};

	struct PointLight
	{
		glm::vec3 Position{ 0.0f };
		glm::vec3 Color{ 1.0f };
		float Intensity = 20.0f;
		float Radius = 0.0f;
		float Size = 0.0f;       // metres: the size of what shines (a flame and its glass); near it the light stops growing (0: a point)
		bool Baked = true;       // whether the shares of Material::BakedLight count it; a lamp that moves (one carried) does not: it lights whole
		bool CastsShadow = false;   // what stands round it throws a shadow (LampShadows.h: the nearest few that ask for it; it needs a radius)
	};
}
