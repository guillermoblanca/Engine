#pragma once
#include "Game.h"
#include <glm/glm.hpp>
#include <string>
#include <vector>

// The hidden story (the director 2026-12-23): the ruined village, its mural, the tally marks and the beats told as the player goes. It is
// told by the place: a beat is one short line, said once, or something that has changed while nobody looked; never a window to read. Read from
// story.json, which a look names ("story"). CPU only. The story reads the game and writes nothing in it but Game::Told, the beats told.
namespace GB::Incremental
{
	// A thing of the story in its place: the mural, a stone with tally marks, an old automaton.
	struct StoryProp
	{
		std::string Id, Model;               // a model of the visuals
		glm::vec2 At{ 0.0f };                // world x, z (the island's), or the mine's own plan with Mine
		float Lift = 0.0f;                   // metres over the ground
		float Yaw = 0.0f, Scale = 1.0f;      // degrees, as the look's decor
		float Turned = 0.0f;                 // degrees it has turned once the beat From is told
		bool Mine = false;                   // inside the mine
		int Mark = 0;                        // a mark on the wall: there once so many rounds were counted
		std::string From;                    // the beat that brings it (with Turned: that turns it); "" there from the start
		float Seen = 60.0f;                  // metres from which it is drawn
		glm::vec3 Eye{ 0.0f, 1.0f, 0.0f };   // the point of it one looks at, in its frame (metres)
	};

	struct StoryBeat
	{
		std::string Id, Line;                // Line in English (lang/es.json has it in Spanish); "" says nothing
		std::string After;                   // the beat that must have been told before
		// what tells it: exactly one of these
		std::vector<std::string> Look;       // looking at one of these props from Reach metres
		float Reach = 5.0f;
		glm::vec4 Enter{ 0.0f };             // plan min x, min y, max x, max y: the feet inside
		std::string When;                    // "firstBot" (the first automaton, bought now), "chargers" (every charger built), "end" (nothing left to buy), "chosen" (Choice), "later" (as soon as After and Away let it)
		std::string Section;                 // a stretch of the mine restored
		glm::vec3 Away{ 0.0f };              // plan x, y, radius: only with the player farther than that (what changes there is not seen changing)
	};

	// How the story ends (the director 2026-12-23: a choice at the lighthouse, both good, neither with a price; it changes what is seen and no
	// more). Made at a prop, once the beat After is told, by the use key or the other one; it can be made again the other way. The one taken is
	// a beat told, the others are not.
	struct StoryChoice
	{
		struct Option { std::string Beat, Label, Line; };
		std::string At, After, Name, Before;   // Before: what it says until then
		std::vector<Option> Options;           // two: E, R
	};

	struct StoryView   // the player
	{
		glm::vec3 Eye{ 0.0f }, Direction{ 0.0f, 0.0f, -1.0f };
		bool Mine = false;                   // inside the mine (Eye is then in the mine's world)
	};

	class Story
	{
	public:
		static constexpr float kGap = 8.0f;  // seconds between two lines at least

		std::vector<StoryProp> Props;
		std::vector<StoryBeat> Beats;
		StoryChoice Choice;
		std::set<std::string> Forget;        // the beats told anew each round (Game::NewRound)

		// Reads story.json: "" or what is wrong (and the story as it was).
		std::string Load(const std::string& path);
		const StoryProp* FindProp(const std::string& id) const;
		bool Empty() const { return Beats.empty() && Props.empty(); }

		// A game started or loaded: what it already has does not count as new.
		void Begin(const Game& game);
		// The rounds counted on the wall: those done, and this one from the beat new_mark on.
		static int Marks(const Game& game) { return game.Rounds.Done + static_cast<int>(game.Told.count("new_mark")); }
		// Whether the prop is there, and its yaw now.
		static bool Shown(const StoryProp& p, const Game& game) { return p.Mark > 0 ? Marks(game) >= p.Mark : p.From.empty() || p.Turned != 0.0f || game.Told.count(p.From) > 0; }
		static float YawOf(const StoryProp& p, const Game& game) { return p.Yaw + (p.Turned != 0.0f && game.Told.count(p.From) > 0 ? p.Turned : 0.0f); }

		bool CanChoose(const Game& game) const { return !Choice.Options.empty() && game.Told.count(Choice.After) > 0; }
		// Takes an option: the one taken, or null when it cannot be (too early, or it already is).
		const StoryChoice::Option* Choose(Game& game, int option);

		// `place`: the world point of a prop's Eye. Marks the beats that come in game.Told; returns the one whose line is to be said now, or null.
		// At most one line at a time.
		template <class Place> const StoryBeat* Update(Game& game, const StoryView& view, float dt, const Place& place)
		{
			m_Quiet = m_Quiet > dt ? m_Quiet - dt : 0.0f;
			for (const StoryBeat& b : Beats)
			{
				if (game.Told.count(b.Id) || (!b.After.empty() && !game.Told.count(b.After)) || (!b.Line.empty() && m_Quiet > 0.0f)) continue;
				bool seen = false;
				for (const std::string& id : b.Look)
					if (const StoryProp* p = FindProp(id); p && p->Mine == view.Mine && Shown(*p, game)) seen = seen || Sees(view, place(*p), b.Reach);
				if (!(b.Look.empty() ? Comes(b, game, view) : seen)) continue;
				game.Told.insert(b.Id);
				if (b.Line.empty()) continue;
				m_Quiet = kGap;
				return &b;
			}
			return nullptr;
		}

	private:
		static bool Sees(const StoryView& view, const glm::vec3& at, float reach);
		bool Comes(const StoryBeat& b, const Game& game, const StoryView& view) const;

		size_t m_BotsBefore = 0;
		float m_Quiet = 0.0f;
	};
}
