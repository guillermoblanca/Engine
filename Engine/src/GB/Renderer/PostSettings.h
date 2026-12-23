#pragma once
#include <glm/glm.hpp>

namespace GB
{
	enum class Tonemap { ACES, Neutral, Filmic };

	struct PostSettings
	{
		Tonemap Mapper = Tonemap::Neutral;   // Khronos PBR Neutral keeps the art bible's albedos and hues; ACES stays as an option
		float SSAO = 0.0f;
		float SunShafts = 0.0f;     // light scattered in the air round the sun, cut into shafts by what stands before the sky (0: none)
		float SSAORadius = 0.7f;
		float SSAOBias = 0.04f;
		float DepthOfField = 0.0f;
		float FocusDistance = 12.0f;
		float FocusRange = 8.0f;
		bool AutoExposure = false;
		float AdaptSpeed = 1.2f;
		float ExposureKey = 0.18f;
		float MinExposure = 0.25f, MaxExposure = 6.0f;
		float DeltaTime = 1.0f / 60.0f;
		float Saturation = 1.0f;
		float Contrast = 1.06f;     // a gentle S-curve: the flat noon light keeps some depth
		float SplitTone = 1.0f;     // cool shadows and warm lights (0: none): the colour of the light, not one grey
		glm::vec3 Tint{ 1.0f };
		float ChromaticAberration = 0.0f;
		float Grain = 0.0f;
	};
}
