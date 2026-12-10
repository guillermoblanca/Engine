#pragma once
#include "GB/Gameplay/Ecology.h"
#include "GB/World/WorldGen.h"
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include <glm/glm.hpp>

// The life of the plan's world outside the map being played (step 2 of docs/SIGUIENTES_PASOS.md: the herds of the chunks round it). The
// ecology (GB/Gameplay/Ecology.h) lives only on the map played; past it, each near chunk of the plan has a few herds of the ecology's grazing
// species, each where its habitat is (HabitatDef: cover, climate zone, water, slope), and every animal's place is a pure function of the
// chunk, its herd and the time: they wander round their herd's home, nothing is saved, and a chunk dropped and built again has the same herds
// in the same places. Visual only: nobody hunts them (the abstract simulation, NomadWorld, stands for the land past the map).
namespace GB
{
	struct PlanHerd
	{
		std::string Species;          // SpeciesDef::Id
		glm::vec2 Home{ 0.0f };       // the chunk's own coordinates
		int Count = 1;
		float Size = 1.0f;            // SpeciesDef::Size
		glm::vec3 Color{ 0.5f };
		float Roam = 40.0f;           // metres its home moves round in a day
		uint32_t Seed = 0;
	};

	struct PlanFaunaDesc
	{
		int MostHerds = 3;            // a chunk's herds at most (as many tries of a place, each a herd if some species lives there)
		int HerdMin = 3, HerdMax = 7; // animals of a herd (and never past the species' MaxAnimals)
		float DayLength = 1200.0f;    // seconds of a day (the herd's home goes round once a day)
	};

	// The herds of one chunk (its world, in its own coordinates; `seed` its key's): grazing species only (not hunters), each herd of one
	// species whose habitat takes the place; none on the water.
	std::vector<PlanHerd> PlanHerdsFor(const GeneratedWorld& world, const std::map<std::string, SpeciesDef>& species, uint64_t seed, const PlanFaunaDesc& desc = {});

	// Where animal `index` of a herd is at `time` (seconds) and which way it faces (radians about +y; 0 = +z): the herd's home drifts round
	// it, each animal grazes a few metres from it and steps on now and then.
	struct PlanAnimal
	{
		glm::vec2 Position{ 0.0f };
		float Yaw = 0.0f;
	};
	PlanAnimal PlanHerdAnimal(const PlanHerd& herd, int index, double time, const PlanFaunaDesc& desc = {});
}
