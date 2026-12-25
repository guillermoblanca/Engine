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
			Me().Waits = Together::Nothing;
		}
		Players[static_cast<size_t>(player)].Here = false;
	}

	bool Game::Wait(Together where)
	{
		const Ordered said(*this, "wait", { static_cast<int>(where) });
		if ((where == Together::Bed && !CanSleep()) || (where == Together::Boat && !CanLeave())) return false;
		Me().Waits = where;
		return true;
	}

	float Game::WaitLeft(Together where) const
	{
		const auto there = [&](const PlayerState& p) { return p.Here && p.Waits == where; };
		if (where == Together::Nothing || !(where == Together::Boat ? there(Host()) : std::any_of(Players.begin(), Players.end(), there))) return -1.0f;
		return std::max(where == Together::Bed ? Data->Hand.SleepWait - BedClock : Data->Rounds.Wait - BoatClock, 0.0f);
	}

	bool Game::Ready(Together where) const
	{
		const float left = WaitLeft(where);
		return left == 0.0f || (left > 0.0f && std::all_of(Players.begin(), Players.end(), [&](const PlayerState& p) { return !p.Here || p.Waits == where; }));
	}

	bool Game::SetSail()
	{
		const Ordered said(*this, "setSail", {});
		if (!CanLeave()) return false;
		GatherLights();
		for (PlayerState& p : Players) p.Waits = Together::Nothing;
		BoatClock = 0.0f;
		return true;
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
		if (what == "feast") Village.Feast = true;
	}

	void Game::TickPlayers(float dt)
	{
		BedClock = WaitLeft(Together::Bed) < 0.0f ? 0.0f : BedClock + dt;
		BoatClock = WaitLeft(Together::Boat) < 0.0f ? 0.0f : BoatClock + dt;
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
