#pragma once
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <vector>

// The mine under the monte (mine.json): its measures, its veins, its line of wagons and what is bought for it. One set of data makes the
// rock, the floor one walks and the timbers (MineShape.h), the rules (Mine.cpp, methods of Game) and the drawing (MineView.h).
namespace GB::Incremental
{
	struct MineDef
	{
		struct Hall { std::string Id; std::vector<glm::vec2> Line; float Half = 2.0f, Tall = 3.4f; };
		struct Vein
		{
			std::string Id, Resource, After;   // After: the work that opens it ("" from the start)
			glm::vec2 At{ 0.0f };              // where one stands (plan)
			float Face = 0.0f, Height = 1.6f;  // the wall it is on: degrees from inwards to the right; the height of its middle
			glm::vec2 Size{ 1.4f };
			int Stop = 0;                      // the wagon stop its miner's ore waits at
			bool Deck = false, Crystals = false;
		};
		struct Ore { float Health = 60.0f; int Yield = 3, Price = 40; std::string Material, Clay, With, Loose; bool Shards = false; };   // With: the lumps of another mineral among its own (only seen)
		struct Work { std::string Id, After; double Cost = 0.0, Growth = 1.0; int Levels = 1; };
		struct Fill { glm::vec3 At{ 0.0f }, Color{ 1.0f }; float Intensity = 0.0f, Radius = 1.0f; };   // a still light (plan x, y, height)
		std::vector<Fill> Fills;
		struct Stop { std::string Id; float S = 0.0f; glm::vec2 At{ 0.0f }; int Capacity = 200; };
		struct Prop { std::string Model, Real; glm::vec2 At{ 0.0f }; float Height = 0.0f, Yaw = 0.0f, Scale = 1.0f; glm::vec3 Solid{ 0.0f }; };
		struct Outcrop { glm::vec2 At{ 0.0f }, Radii{ 2.0f }; float Tall = 4.0f; };   // a mass of rock left standing in a hall
		std::vector<Outcrop> Outcrops;
		struct Stair { glm::vec2 From{ 0.0f }, To{ 0.0f }; float Width = 1.5f; };
		struct Upper { float Height = 7.0f, Width = 1.6f; std::vector<glm::vec2> Line; };
		struct Ladder { glm::vec2 At{ 0.0f }; float From = 0.0f, To = 4.0f, Yaw = 0.0f; };

		std::string After, Cave;               // the goal that opens it; the cave's mouth on the island (island.json caves)
		glm::vec2 Origin{ 1000.0f, 0.0f };     // the plan point of the island its own plan starts at
		glm::vec2 Inside{ 0.0f, 1.4f };
		float GateReach = 3.0f;
		unsigned Seed = 1;
		std::vector<Hall> Halls;
		glm::vec2 ChamberAt{ 0.0f }, ChamberRadii{ 10.0f };
		float ChamberWall = 5.0f, ChamberTall = 12.0f;
		glm::vec2 SkyAt{ 0.0f };
		float SkyRadius = 2.5f, SkyFrom = 9.0f, SkyTo = 22.0f;
		float Rough = 0.6f;
		std::vector<glm::vec2> Track, Branch;
		glm::vec2 TipAt{ 0.0f };
		float TipS = 1.0f;
		float WagonLength = 1.9f, WagonSpeed = 9.0f, WagonAccel = 4.5f, WagonBrake = 9.0f, WagonDrag = 0.5f;
		int WagonCapacity = 60;
		std::vector<Stop> Stops;
		float DeckHeight = 4.0f, DeckWidth = 2.0f;
		std::vector<glm::vec2> Deck;
		std::vector<Stair> Stairs;
		std::vector<Upper> Uppers;
		std::vector<Ladder> Ladders;
		glm::vec2 BarrierAt{ 0.0f };
		float BarrierFace = 0.0f;
		std::vector<Vein> Veins;
		std::map<std::string, Ore> Ores;
		std::vector<Work> Works;
		std::string MinerElement, MinerReal;
		float MinerSeconds = 4.5f, MinerDrill = 0.25f;
		float HaulWait = 12.0f, HaulSpeed = 6.0f;
		std::string LampModel, LampReal;
		glm::vec3 LampColor{ 1.0f, 0.55f, 0.2f };
		float LampIntensity = 30.0f, LampRadius = 12.0f;
		std::vector<glm::vec3> Lamps;          // plan x, y and the height
		std::vector<Prop> Props;
		struct Pile { glm::vec2 At{ 0.0f }; float Yaw = 0.0f; glm::vec2 Size{ 0.5f }; bool Blocks = false; std::vector<std::string> Materials; float Lump = 0.12f; };   // Size: its radius and its height
		std::vector<Pile> Piles;
		std::vector<glm::vec4> Wet;            // pools put by hand: plan x, y, half their length and width (along the line)

		bool Empty() const { return Halls.empty(); }
		const Work* FindWork(const std::string& id) const { for (const Work& w : Works) if (w.Id == id) return &w; return nullptr; }

		// mine.json of `dir`; a missing file leaves the mine empty (the game goes without it). "" = loaded; otherwise what is wrong.
		std::string Load(const std::string& dir);
	};
}
