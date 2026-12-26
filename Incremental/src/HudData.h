#pragma once
#include "Game.h"
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>

// What the HUD says without opening anything: what one has, what comes next and how much of it is missing (the director 2026-12-24). It only
// reads the game (Game's counters, its goal, its offers); nothing here changes it. CPU only: test incremental_hud.
namespace GB::Incremental
{
	// The goal as the panel tells it: a row for each thing it takes, with what one has of it and what is missing.
	struct GoalView
	{
		struct Row
		{
			std::string Resource;
			int Need = 0;
			int There = 0;       // already delivered at its place
			int Have = 0;        // delivered, and what one has to deliver (the coins; the arms' and the stock's), up to Need
			int Missing() const { return Need - Have; }
		};
		Meta What;               // (a tool's: the site of its bench)
		std::string Tool;        // the goal is to make this tool
		std::vector<Row> Rows;
		float Share = 0.0f;      // of all of it that one has, each row the same
		bool Ready = false;      // one has it all: it is only to be taken there
		float Work = -1.0f;      // a hito paid: seconds of its work left
	};
	GoalView ViewOf(const Game& g, Meta what);
	// What the panel calls the goal: a tool to work with that can already be made and costs no more than the next goal, or else that goal
	// (the director 2026-12-26: the hand saw went unseen under a house twice as dear).
	// The tools to fell and to saw that can be made now (their bench built) and are not owned; `bench`: the site of each.
	struct ToolOffer { const Tool* What = nullptr; int Bench = -1, Coins = 0; };
	std::vector<ToolOffer> ToolsOffered(const Game& g);
	GoalView CurrentGoal(const Game& g);

	// What comes in, as the game goes: marks of its counters once a second. The coins are those of what was sold and collected (Game::Earn: the
	// box, the stalls, the chutes, the automatons, the boat's order), never less what was bought, nor the night's payment, which is one lump.
	class IncomeView
	{
	public:
		static constexpr float kCoins = 60.0f, kTrades = 180.0f;   // seconds the moving averages take
		void Reset(const Game& g);
		void Update(const Game& g);           // every frame
		long long CoinsPerMinute() const;     // of the last 60 s

		// What a trade makes a minute, all of its automatons together: its pieces (a feller's logs, a mason's stones, a porter's logs carried, a
		// sawyer's planks) and what they are worth at the box. Measured once it has worked a while; before, what one would make without
		// walking (Measured false), for the trades that can be reckoned (-1 the others).
		struct Trade { std::string Resource; double Pieces = -1.0, Coins = -1.0; bool Measured = false; };
		Trade Of(const Game& g, const std::string& kind) const;
		// Minutes the next automaton of a trade takes to pay for itself at the pace of one (-1: not known, or nothing is made).
		double PaybackMinutes(const Game& g, const std::string& kind) const;

	private:
		struct Mark { float Clock = 0.0f; long long Coins = 0; int Carried = 0, Felled = 0, Stones = 0, Sawn = 0, Tiles = 0, Crops = 0; std::map<std::string, int> Bots; };
		static Mark Take(const Game& g);
		std::deque<Mark> m_Marks;
	};

	// The upgrades of the tree that have just become payable: each level is told once.
	class OfferWatch
	{
	public:
		void Reset(const Game& g);                          // what can be paid already is not news
		std::vector<std::string> Update(const Game& g);     // the new ones, the cheapest first
	private:
		std::map<std::string, int> m_Told;                  // perk -> the level told
	};

	// What is in the arms against what fits: "1/2 logs" with one kind of thing, else by weight.
	struct LoadView
	{
		int Now = 0, Most = 0;                              // in weight
		std::vector<std::pair<std::string, int>> Pieces;
		int Fits = 0;                                       // with one kind of thing: how many of it in all
	};
	LoadView LoadOf(const Game& g);

	// Strikes a vein still takes with the tool in hand.
	int VeinStrikes(const Game& g, int vein);

	// The ground one has walked by, in cells: the map draws nothing else.
	class Explored
	{
	public:
		static constexpr float kCell = 3.0f, kSight = 17.0f;   // metres
		static constexpr int kSide = 128;                      // cells to a side, round the island's middle
		bool Visit(glm::vec2 at);                              // what is seen from there; true if any of it is new
		bool Seen(int x, int y) const { return x >= 0 && y >= 0 && x < kSide && y < kSide && (m_Rows[static_cast<size_t>(y)][static_cast<size_t>(x / 64)] >> (x % 64) & 1u); }
		static glm::vec2 Centre(int x, int y) { return (glm::vec2(static_cast<float>(x), static_cast<float>(y)) + 0.5f - 0.5f * static_cast<float>(kSide)) * kCell; }
		static glm::ivec2 CellOf(glm::vec2 at) { return glm::ivec2(glm::floor(at / kCell + 0.5f * static_cast<float>(kSide))); }
		int Count() const;
		void Clear() { *this = Explored(); }
		std::string Text() const;                              // for the save
		bool Read(const std::string& text);                    // false (and nothing changed) if it is not one
	private:
		uint64_t m_Rows[kSide][kSide / 64] = {};
	};
}
