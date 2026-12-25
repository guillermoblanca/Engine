#pragma once
#include <glm/glm.hpp>
#include <map>
#include <set>
#include <string>
#include <vector>

// The clay of the vega (clay.json; Clay.cpp): dug at its pit, fired in the old kiln once rebuilt, sold as tiles, and what the tiles build. A
// branch of its own: no goal waits for it. CPU only.
namespace GB::Incremental
{
	struct ClayPiece
	{
		std::string Model;
		glm::vec2 At{ 0.0f };                 // world x, z
		float Yaw = 0.0f, Scale = 1.0f, Lift = 0.0f, Spin = 0.0f;   // degrees, as the look's decor; metres; degrees a second
	};

	struct ClayWork
	{
		std::string Id, Gift;                 // dig, grow, load
		float Power = 1.0f;
		std::map<std::string, int> Cost;
		std::vector<ClayPiece> Pieces;
	};

	struct ClayDef
	{
		std::string After, Node, Input, Fuel, Output, Bot, Opened;
		glm::vec2 KilnAt{ 0.0f }, Front{ 0.0f };   // world x, z: its middle, and where one works at it
		float KilnYaw = 0.0f;
		std::map<std::string, int> Cost;
		int Most = 12, Least = 3, PerLog = 6;
		float Seconds = 45.0f, DrawSeconds = 20.0f, DrawBonus = 0.0f;
		std::vector<ClayWork> Works;
		bool There = false;                   // the look has it (without it, neither the kiln nor its automaton)

		// Reads clay.json ("" or what is wrong; none without the file).
		std::string Load(const std::string& dir);
		int Find(const std::string& id) const;
	};

	struct ClayState
	{
		bool Built = false, ByBot = false;    // rebuilt; who lit it last
		int Loaded = 0, Burning = 0, Ready = 0;   // clay waiting in it, clay in the fire, tiles done
		float Left = 0.0f, Cooling = 0.0f;    // seconds of fire left; seconds the good moment to open it still lasts
		std::set<std::string> Works;
		int Fired = 0, Tiles = 0, BotTiles = 0;   // firings, and the tiles taken out (by the potter)
	};

	// What E at the kiln does now.
	enum class KilnUse { None, Rebuild, Take, Load, Light };
}
