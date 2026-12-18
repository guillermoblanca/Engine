// The ground's colours of the game's maps seen from above: the colony's map (ColonyGuide.cpp) and the new game's preview (ShellPreview.cpp)
// paint a biome the same way, so the map before the game is the map in it.
#pragma once
#include "GB/World/Biome.h"
#include <glm/glm.hpp>

namespace GB::Editor
{
	// the ground's colour of a biome, seen from above
	inline glm::vec3 BiomeColour(Biome b)
	{
		switch (b)
		{
		case Biome::Water: return { 0.24f, 0.38f, 0.52f };
		case Biome::Shore: return { 0.70f, 0.64f, 0.46f };
		case Biome::Meadow: return { 0.50f, 0.58f, 0.32f };
		case Biome::Forest: return { 0.27f, 0.38f, 0.21f };
		case Biome::Rock: return { 0.52f, 0.49f, 0.45f };
		case Biome::Snow: return { 0.90f, 0.91f, 0.93f };
		case Biome::Dunes: return { 0.80f, 0.68f, 0.45f };
		}
		return { 0.5f, 0.5f, 0.5f };
	}

	// the light of a slope on those maps: the sun from the north-west, a little brighter the higher the ground (`lift` 0..1, low to high)
	inline glm::vec3 ShadedGround(glm::vec3 colour, const glm::vec3& normal, float lift)
	{
		const glm::vec3 sun = glm::normalize(glm::vec3(-0.6f, 1.0f, -0.8f));
		const float shade = 0.72f + 0.42f * glm::clamp(glm::dot(normal, sun), 0.0f, 1.0f);
		return glm::clamp(colour * shade * (0.9f + 0.2f * lift), glm::vec3(0.0f), glm::vec3(1.0f));
	}
}
