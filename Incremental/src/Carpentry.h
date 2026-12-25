#pragma once
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <vector>

// The carpenter's bench of the house (carpentry.json; Carpentry.cpp): planed planks, tiles and copper made into furniture stroke by stroke, sold at
// the box. A branch of its own: no goal waits for it. CPU only.
namespace GB::Incremental
{
	struct FurnitureDesign
	{
		std::string Id, Model;                // the resource it is, and the look's model of it ("" = none)
		int Joints = 1;                       // the strokes it takes
		std::map<std::string, int> Cost;
	};

	struct CarpentryDef
	{
		std::string After, House, Opened;     // the goal that opens it, the element of the house it stands by, its line of the story
		glm::vec2 Bench{ 0.0f };              // metres from the house, its x and z
		float Top = 0.9f, Width = 2.0f;
		float Period = 1.5f, Window = 0.13f, Rest = 0.45f;
		int Good = 3, Order = 4, KeepTiles = 0;
		std::vector<FurnitureDesign> Designs;

		// Reads carpentry.json ("" or what is wrong; none without the file).
		std::string Load(const std::string& dir);
		const FurnitureDesign* Find(const std::string& id) const;
	};

	struct CarpentryState
	{
		std::string Choice, Piece;            // the design R chose ("" = the first), the piece on the bench ("" = none)
		int Joined = 0, Made = 0;             // strokes in it; pieces finished
		bool Used = false;                    // its line has been told
		float Mark = 0.0f, Wait = 0.0f;       // seconds: where the mark is in its swing, what is left of the rest (not saved)
	};

	enum class CarveResult { None, Started, Joint, Good, Done };
}
