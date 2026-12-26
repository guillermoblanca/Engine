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
			int Section = -1;                  // the stretch it is in: a miner works only where there is light
		};
		struct Ore { float Health = 60.0f; int Yield = 3, Price = 40; std::string Material, Clay, With, Loose; bool Shards = false; std::string Clear; int Weight = 1; };   // Clear: the great prisms of a cluster, that let one see through. With: the lumps of another mineral among its own (only seen)
		struct Work { std::string Id, After; double Cost = 0.0, Growth = 1.0; int Levels = 1; };
		struct Fill { glm::vec3 At{ 0.0f }, Color{ 1.0f }; float Intensity = 0.0f, Radius = 1.0f; int Section = -1; float Dim = 1.0f; bool Day = false; };   // a still light (Day: it is the day's, and goes with the hour) (plan x, y, height); Dim: its share until its stretch is restored
		std::vector<Fill> Fills;
		struct Stop { std::string Id; float S = 0.0f; glm::vec2 At{ 0.0f }; int Capacity = 200; };
		struct Prop { std::string Model, Real; glm::vec2 At{ 0.0f }; float Height = 0.0f, Yaw = 0.0f, Scale = 1.0f; glm::vec3 Solid{ 0.0f }; int Section = -1, Until = -1; float Roll = 0.0f; };   // Section: there once it is restored; Until: there until then
		struct Outcrop { glm::vec2 At{ 0.0f }, Radii{ 2.0f }; float Tall = 4.0f; };   // a mass of rock left standing in a hall
		std::vector<Outcrop> Outcrops;
		struct Stair { glm::vec2 From{ 0.0f }, To{ 0.0f }; float Width = 1.5f; };
		struct Upper { float Height = 7.0f, Width = 1.6f; std::vector<glm::vec2> Line; };
		struct Ladder { glm::vec2 At{ 0.0f }; float From = 0.0f, To = 4.0f, Yaw = 0.0f; };

		// A stretch of the mine, found in ruins and dark: restored (paid) at one of its lanterns, they are lit, it is cleared and its things come back.
		struct Section { std::string Id, After; double Cost = 0.0; float Power = 1.0f; };   // After: the work it waits for; Power: its lanterns' share (a narrow way needs less)
		std::vector<Section> Sections;
		int FindSection(const std::string& id) const { for (size_t i = 0; i < Sections.size(); ++i) if (Sections[i].Id == id) return static_cast<int>(i); return -1; }
		// What closes a way until a work is bought or a stretch restored; the first is the line's.
		struct Barrier { glm::vec2 At{ 0.0f }; float Face = 0.0f, Half = 1.95f; std::string Until; bool Planks = false; };
		std::vector<Barrier> Barriers;
		// A ring of timbers at a hall's mouth: posts to `spring`, the arch over them in pieces.
		struct Arch { glm::vec2 At{ 0.0f }; float Face = 0.0f, Half = 2.5f, Spring = 1.9f, Thick = 0.3f; };
		std::vector<Arch> Arches;
		// What lies about a stretch until it is restored: "rubble" (a fallen heap; Size: its radius), "beams" (timbers come down), "post" (a prop out of true), "planks".
		struct Ruin { std::string Kind; glm::vec2 At{ 0.0f }; float Yaw = 0.0f, Size = 1.0f; int Section = -1; };
		std::vector<Ruin> Ruins;
		std::vector<Vein> Clusters;            // crystals like a vein's, only seen (Resource: whose)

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
		std::vector<glm::vec2> Way;            // the other way of a train: the track up to where the branch leaves it, and the branch
		struct Points { float S = 0.0f; glm::vec2 At{ 0.0f }; int Section = -1; } Switch;   // where the branch leaves (metres of the line), its lever, the stretch whose ruins lie on it
		struct Bell { std::string Id; glm::vec2 At{ 0.0f }; float S = 0.0f; int Section = -1; std::string After; };   // rung, the train comes to S
		std::vector<Bell> Bells;
		struct Light { glm::vec3 Color{ 1.0f, 0.7f, 0.4f }; float Intensity = 0.0f, Radius = 9.0f; } WagonLamp;   // the lantern at each end of the train
		glm::vec2 TipAt{ 0.0f };
		// the small sale box (economy.json stalls): its place in the plan, the stretch that has to be restored, half its width and depth and its height
		struct SaleBox { std::string Element; glm::vec2 At{ 0.0f }; float Yaw = 0.0f; int Section = -1; glm::vec3 Solid{ 0.0f }; };
		SaleBox Box;
		float TipS = 1.0f;
		float WagonLength = 1.9f, WagonSpeed = 9.0f, WagonAccel = 4.5f, WagonBrake = 9.0f, WagonDrag = 0.5f;
		int WagonCapacity = 60;
		std::vector<Stop> Stops;
		float DeckHeight = 4.0f, DeckWidth = 2.0f;
		std::vector<glm::vec2> Deck;
		std::vector<Stair> Stairs;
		std::vector<Upper> Uppers;
		std::vector<Ladder> Ladders;
		std::vector<Vein> Veins;
		std::map<std::string, Ore> Ores;
		std::vector<Work> Works;
		std::string MinerElement, MinerReal;
		float MinerSeconds = 4.5f, MinerDrill = 0.25f;
		float HaulWait = 12.0f, HaulSpeed = 6.0f;
		std::string LampModel, LampReal;
		glm::vec3 LampColor{ 1.0f, 0.55f, 0.2f };
		float LampIntensity = 30.0f, LampRadius = 12.0f;
		float LampSize = 0.0f;                 // the flame and its glass (m): it does not burn what is against it
		std::vector<glm::vec3> Lamps;          // plan x, y and the height
		std::vector<int> LampSection;          // the stretch of each
		struct Hand { glm::vec3 Color{ 1.0f, 0.7f, 0.4f }; float Intensity = 0.0f, Radius = 9.0f, Lit = 0.3f; } Hand;   // the lamp one carries; Lit: its share where the lanterns burn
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
