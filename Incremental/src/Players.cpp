// Who is on the island (Players.h): arriving, leaving, and what goes on by itself for each one.
#include "Game.h"
#include <algorithm>

namespace GB::Incremental
{
	int Game::PlayersHere() const
	{
		return static_cast<int>(std::count_if(Players.begin(), Players.end(), [](const PlayerState& p) { return p.Here; }));
	}

	int Game::Join(const std::string& name)
	{
		if (name.empty() || PlayersHere() >= kPlayersMost) return -1;
		// their old place, if it is free (two of the same name: each one theirs)
		for (size_t i = 1; i < Players.size(); ++i)
			if (Players[i].Name == name && !Players[i].Here) { Players[i].Here = true; return static_cast<int>(i); }
		PlayerState p;
		p.Name = name;
		Players.push_back(std::move(p));
		return static_cast<int>(Players.size()) - 1;
	}

	void Game::Leave(int player)
	{
		if (player <= 0 || player >= static_cast<int>(Players.size()) || !Players[static_cast<size_t>(player)].Here) return;
		{
			const As them(*this, player);
			Drop();
			StopFishing();
			if (Riding()) Board(false);
			Me().Swaying = {};
			Me().Crack = {};
			Me().Streak = 0;
		}
		Players[static_cast<size_t>(player)].Here = false;
	}

	void Game::Tell(const std::string& beat, bool told)
	{
		if ((Told.count(beat) > 0) == told) return;
		const Ordered said(*this, "tell", { beat, told });
		if (told) Told.insert(beat);
		else Told.erase(beat);
	}

	void Game::FirstUse(const std::string& what)
	{
		const Ordered said(*this, "used", { what });
		if (what == "fishing") Fishing.Used = true;
		if (what == "carpentry") Carpentry.Used = true;
	}

	void Game::TickPlayers(float dt)
	{
		for (PlayerState& p : Players)
		{
			if (!p.Here) continue;   // (their food and their skills wait for them)
			for (auto it = p.Buffs.begin(); it != p.Buffs.end();)
			{
				it->second.Left -= dt;
				it = it->second.Left <= 0.0f ? p.Buffs.erase(it) : std::next(it);
			}
		}
	}
}
