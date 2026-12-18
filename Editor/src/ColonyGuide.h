#pragma once
// The colony's guide (ColonyGuide.cpp): what helps a new player read the world of the colony's screen.
//   the map:      bottom left (big in the middle of the screen with M, to plan), the ground round the camera seen from above (what the clan has not explored is dark), the people of the clan
//                 as dots with a line to where each is going, the camps of the clans, and the layers the player turns on: the resources the
//                 clan KNOWS of (its memory: wood, food, stone, fibre, water, the rest) and the places worth settling.
//   the markers:  the same layers of resources drawn over the world near the camera, each node with its item's icon.
//   the sites:    where it is good to settle, measured as the clan measures a camp (Tribe::SiteScore: what it knows grows within its home
//                 radius, the water, the danger), on a grid of the known ground; the best three are checked with Tribe::SurveySite.
//   the tutorial: steps of assets/ui/tutorial.json (English, translated by Lang) shown on a card under the urgent one; each step ends when
//                 the player does what it asks (its "done") or presses Next.
// Only presentation: the clicks queue `colony map ...`, `colony tutorial ...` and `colony settle ...`, which the scripts use as well.
#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace GB::Editor
{
	// The layers of resources of the map and the markers, in the order of the map's buttons.
	enum class GuideLayer : int { Wood = 0, Food, Stone, Fiber, Water, Other, Count };
	inline constexpr int kGuideLayers = static_cast<int>(GuideLayer::Count);
	inline constexpr const char* kGuideLayerIds[kGuideLayers] = { "wood", "food", "stone", "fiber", "water", "other" };

	// T407: how far the player is in a step's mission (EditorApp::GuideStepProgress), read from the game (never decided here). Values fill the
	// step's objective ({0}, {1}...); Parts says which of the objective's parts (its pieces after ": ", split at ", ") are done, in order.
	struct GuideProgress
	{
		bool Known = false;                   // a condition the code knows (else the step waits for the Next button)
		bool Done = false;
		std::vector<int> Values;
		std::vector<bool> Parts;
	};

	struct ColonyGuideState
	{
		// ---- the map
		bool MapOn = true;                    // `colony map on|off`
		bool Folded = false;                  // only its title bar
		float Span = 500.0f;                  // metres across what it shows (0: the whole world)
		// the big map, to plan (key M, the controls' "map"; `colony map big [on|off]`): in the middle of the screen, its own span and centre,
		// moved by dragging and zoomed with the wheel without moving the camera; Esc or M closes it
		bool Big = false;
		float BigSpan = 0.0f;                 // metres across (0: the whole world)
		glm::vec2 BigCentre{ 0.0f };          // the middle of what it shows (the camera's target when it opens)
		bool BigDragged = false;              // the map was dragged since the button went down (its release is no click)
		bool Moves = true;                    // the people of the clan and where each is going
		bool Sites = false;                   // the places worth settling (a tint over the ground and the best three)
		std::array<bool, kGuideLayers> Show{};   // the layers of resources, on the map and over the world
		std::string Item;                     // T417: the sources of one item (`colony map item <id>`, the encyclopedia's "See the sources on the map")
		bool Markers = true;                  // the layers on also drawn over the world near the camera
		float Reach = 150.0f;                 // metres from the camera's target the markers reach
		struct Box { float X0 = 0.0f, Y0 = 0.0f, X1 = 0.0f, Y1 = 0.0f; };
		Box MapBox;                           // where it was drawn last frame (the bar keeps clear of it)
		bool Clicked = false;                 // the player clicked the map (the tutorial's step)
		// the ground's colours, the whole world at Res x Res, made once per world
		int Res = 0;
		uint64_t GroundOf = ~0ull;            // the world's BuildCount it was made for
		glm::vec2 Min{ 0.0f }, Max{ 0.0f };
		std::vector<uint32_t> Ground;         // ImU32, row by row (z)

		// ---- the places worth settling: a grid of the known ground, made again every few seconds
		double SitesTime = -1.0;              // ImGui's time it was last made
		float Step = 40.0f;                   // metres between the grid's points
		int SitesX = 0, SitesZ = 0;
		glm::vec2 SitesMin{ 0.0f };
		std::vector<float> Score;             // per point; < -1 = not known
		float Best = 0.0f, Worst = 0.0f;
		struct Pick
		{
			glm::vec2 At{ 0.0f };
			float Score = 0.0f;
			bool Ok = true;
			std::string Why;                  // why the clan cannot settle there (Ok false)
			float Water = -1.0f;              // metres to the water (-1 not known)
			int Food = 0, Wood = 0, Stone = 0, Others = 0;   // nodes known within the home radius
			std::vector<std::string> Missing;
		};
		std::vector<Pick> Picks;              // the best three, apart from each other

		// ---- the tutorial
		// T465 (AUTONOMIA_Y_PROGRESION 6.1/6.3): Why (one line: why it matters), Opens (what it gives), Go (the commands of the card's button: a
		// Build menu, a tab, the map; "{member}" / "{member_nopost}" become the first person of the clan / the first without a post) and GoLabel
		struct TutorialStep { std::string Id, Title, Objective, Text, Done, Point, Why, Opens, GoLabel; std::vector<std::string> Go; };
		std::vector<TutorialStep> Steps;      // assets/ui/tutorial.json
		bool Loaded = false;
		std::string LoadError;
		bool Tutorial = false;                // `colony tutorial on|off`
		int At = 0;                           // the step shown
		bool Begun = false;                   // the step's starting point is taken (StartEye)
		float FoldedBottom = 0.0f;            // T417: where the folded card ended last frame (the encyclopedia keeps below it; 0 = not folded)
		glm::vec3 StartEye{ 0.0f };           // where the camera was when the step began (the camera step)
		// T465: what the conditions remember (read-only views of the game; latched by the card each frame, reset with a new world)
		mutable bool OrderSeen = false;       // order_given: someone of the clan held a direct order (mandates go when they are done)
		mutable int TechBase = -1;            // learned:N: the technologies the clan knew when this world was first seen
		mutable uint64_t LatchOf = ~0ull;     // the world's BuildCount the two above belong to
		// T465 -> T464: the suggested stock goals of a new game (assets/data/colony.json "founding.goals"), read once; a goal of Stock with
		// the same thing and number is "suggested" (the player has not made it its own yet)
		mutable bool SuggestedRead = false;
		mutable std::map<std::string, int> Suggested;
	};
}
