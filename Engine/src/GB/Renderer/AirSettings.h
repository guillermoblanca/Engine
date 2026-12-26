#pragma once
#include <glm/glm.hpp>

namespace GB
{
	// The air of a scene that catches the light (AirVolume.h). Off by default.
	struct AirSettings
	{
		float Density = 0.0f;      // how much of the light a metre of the air near the ground scatters (0: off; 0.01 a clear mist, 0.05 a thick one)
		float High = 0.2f;         // the share of it that is left far over the ground
		float Depth = 8.0f;        // metres over the ground in which it thins
		float Lowest = 0.0f;       // the ground is never under this (the sea)
		float Patches = 0.6f;      // how uneven it is (0..1), in wisps the wind moves
		float Reach = 90.0f;       // metres of it before the eye
		float Forward = 0.65f;     // how much of the light keeps its way (0..0.9): more, and the air shines round the sun
		float Sun = 1.0f, Lamps = 1.0f, Sky = 1.0f;   // what each light is worth in it
		float SunReach = 0.0f;     // metres in which the sun in it loses most of its strength, so the open air far off is not white (0: it keeps it)
		glm::vec3 Color{ 1.0f };   // of what floats in it
		float Particles = 1.0f;    // how much of the light in the air the blended particles take (0: Scene::ParticleLight alone)
		float Dust = 0.0f;         // floating motes round the eye (1: some thousands)
		float DustSize = 1.0f;     // times their size
	};
}
