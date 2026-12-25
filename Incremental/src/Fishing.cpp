#include "Fishing.h"
#include "Game.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>

namespace GB::Incremental
{
	std::string FishingDef::Load(const std::string& dir)
	{
		std::ifstream f(dir + "/fishing.json");
		if (!f) return "";
		try
		{
			const nlohmann::json j = nlohmann::json::parse(f);
			const auto pair = [](const nlohmann::json& a) { return glm::vec2(a.at(0).get<float>(), a.at(1).get<float>()); };
			Opened = j.value("opened", "");
			Reach = j.at("reach").get<float>();
			Fly = j.value("fly", Fly);
			Wait = pair(j.at("wait"));
			Bite = j.at("bite").get<float>();
			const nlohmann::json& l = j.at("line");
			Reel = l.at("reel").get<float>();
			Strain = l.at("strain").get<float>();
			Ease = l.at("ease").get<float>();
			for (const nlohmann::json& w : j.at("waters"))
				Waters.push_back({ w.at("id").get<std::string>(), w.at("place").get<std::string>(), w.value("after", ""), PlanToWorld(pair(w.at("at"))), w.at("radius").get<float>(), w.at("level").get<float>() });
			for (const nlohmann::json& k : j.at("fish"))
			{
				FishDef d;
				d.Id = k.at("id").get<std::string>();
				d.Model = k.value("model", "");
				d.Place = k.at("place").get<std::string>();
				if (k.contains("hours")) d.Hours = pair(k.at("hours"));
				if (k.contains("also")) d.Also = pair(k.at("also"));
				d.Weight = k.value("weight", d.Weight);
				d.Pull = k.value("pull", d.Pull);
				d.Light = k.value("light", false);
				if (Find(d.Id) || d.Weight <= 0.0f || d.Pull < 0.0f || d.Pull > 1.0f) return "fishing.json: " + d.Id + " needs its own id, a weight and a pull of 0 to 1";
				Fish.push_back(std::move(d));
			}
		}
		catch (const nlohmann::json::exception& e) { return std::string("fishing.json: ") + e.what(); }
		if (Reach <= 0.0f || Wait.x <= 0.0f || Wait.y < Wait.x || Bite <= 0.0f || Reel <= 0.0f || Strain <= 0.0f || Ease <= 0.0f || Waters.empty() || Fish.empty())
			return "fishing.json: the reach, the wait, the bite, the line, the waters and the fish";
		return "";
	}

	const FishDef* FishingDef::Find(const std::string& id) const
	{
		for (const FishDef& d : Fish) if (d.Id == id) return &d;
		return nullptr;
	}

	namespace
	{
		float Roll(FishingCast& s)   // 0..1
		{
			s.Dice ^= s.Dice << 13;
			s.Dice ^= s.Dice >> 17;
			s.Dice ^= s.Dice << 5;
			return static_cast<float>(s.Dice >> 8) / 16777216.0f;
		}
	}

	bool Game::HandLight() const { return HandLight(Acting); }
	bool Game::HandLight(int player) const { return player >= 0 && player < static_cast<int>(Players.size()) && Players[static_cast<size_t>(player)].Here && Players[static_cast<size_t>(player)].LightOn && Data->Hand.FindRole("light") && Owns(Data->Hand.FindRole("light")->Id); }

	bool Game::ToggleLight()
	{
		const Ordered said(*this, "light", {});
		if (!Data->Hand.FindRole("light") || !Owns(Data->Hand.FindRole("light")->Id)) return false;
		Me().LightOn = !Me().LightOn;
		return true;
	}

	bool Game::WaterOpen(int water) const
	{
		return water >= 0 && water < static_cast<int>(Data->Fishing.Waters.size()) && GateOpen(Data->Fishing.Waters[static_cast<size_t>(water)].After);
	}

	std::vector<std::string> Game::FishNow(int water) const
	{
		std::vector<std::string> out;
		if (!WaterOpen(water)) return out;
		const std::string& place = Data->Fishing.Waters[static_cast<size_t>(water)].Place;
		const float hour = Hour();
		for (const FishDef& d : Data->Fishing.Fish)
			if (d.Place == place && (!d.Light || HandLight()) && (InHours(hour, d.Hours) || (d.Also != glm::vec2(0.0f) && InHours(hour, d.Also)))) out.push_back(d.Id);
		return out;
	}

	bool Game::CanCast(int water) const
	{
		if (Me().Rod.Phase != FishingPhase::None || HeldTool().Role != "fish" || !WaterOpen(water)) return false;
		const std::vector<std::string> fish = FishNow(water);
		return !fish.empty() && std::all_of(fish.begin(), fish.end(), [this](const std::string& f) { return Room(f) >= 1; });
	}

	bool Game::Cast(int water, const glm::vec2& at)
	{
		if (!CanCast(water)) return false;
		FishingCast& s = Me().Rod;
		s.Phase = FishingPhase::Flying;
		s.Water = water;
		s.At = at;
		s.Fish.clear();
		s.Clock = 0.0f;
		s.Until = Data->Fishing.Fly;
		return true;
	}

	void Game::StopFishing() { Me().Rod.Phase = FishingPhase::None; Me().Rod.Fish.clear(); }

	bool Game::HookFish()
	{
		FishingCast& s = Me().Rod;
		if (s.Phase != FishingPhase::Biting) return false;
		s.Phase = FishingPhase::Fighting;
		s.Clock = 0.0f;
		s.Line = 1.0f;
		s.Tension = 0.25f;
		s.Pulling = false;
		s.PullUntil = 0.5f;
		return true;
	}

	void Game::LandFish(const std::string& fish)
	{
		const Ordered said(*this, "landFish", { fish });
		(Room(fish) >= 1 ? Me().Carried[fish] : Stock[fish]) += 1;
		++Fishing.Caught[fish];
	}

	FishingEvent Game::TickFishing(float dt, bool reeling)
	{
		const FishingDef& d = Data->Fishing;
		FishingCast& s = Me().Rod;
		if (s.Phase == FishingPhase::None) return FishingEvent::None;
		if (HeldTool().Role != "fish") { StopFishing(); return FishingEvent::None; }
		s.Clock += dt;
		const auto wait = [&]
		{
			s.Phase = FishingPhase::Waiting;
			s.Clock = 0.0f;
			s.Until = d.Wait.x + (d.Wait.y - d.Wait.x) * Roll(s);
			s.Fish.clear();
		};
		switch (s.Phase)
		{
		case FishingPhase::Flying:
			if (s.Clock < s.Until) break;
			wait();
			return FishingEvent::Splash;
		case FishingPhase::Waiting:
		{
			if (s.Clock < s.Until) break;
			// one of those that bite at this hour, by their weights
			const std::vector<std::string> fish = FishNow(s.Water);
			float all = 0.0f;
			for (const std::string& f : fish) all += d.Find(f)->Weight;
			if (all <= 0.0f) { wait(); break; }
			float at = Roll(s) * all;
			for (const std::string& f : fish) { s.Fish = f; if ((at -= d.Find(f)->Weight) < 0.0f) break; }
			s.Phase = FishingPhase::Biting;
			s.Clock = 0.0f;
			s.Until = d.Bite;
			return FishingEvent::Bite;
		}
		case FishingPhase::Biting:
			if (s.Clock < s.Until) break;
			wait();
			return FishingEvent::Missed;
		case FishingPhase::Fighting:
		{
			const FishDef* f = d.Find(s.Fish);
			if (!f) { StopFishing(); break; }
			if (s.Clock >= s.PullUntil)
			{
				// it pulls and it rests, by turns
				s.Pulling = !s.Pulling;
				s.PullUntil = s.Clock + (s.Pulling ? 0.5f + 0.7f * Roll(s) : 0.7f + 0.8f * Roll(s));
			}
			const float pull = s.Pulling ? f->Pull : 0.0f;
			if (reeling)
			{
				s.Line -= dt * d.Reel * (1.0f - 0.6f * pull);
				s.Tension += dt * d.Strain * (0.35f + 3.0f * pull);
			}
			else
			{
				s.Line = std::min(1.0f, s.Line + dt * 0.12f * pull);
				s.Tension = std::max(0.0f, s.Tension - dt * d.Ease);
			}
			if (s.Tension >= 1.0f) { StopFishing(); return FishingEvent::Snapped; }
			if (s.Line > 0.0f) break;
			const std::string got = s.Fish;
			LandFish(got);
			s.Phase = FishingPhase::None;   // (Fish stays: it is what hangs from the line)
			return FishingEvent::Landed;
		}
		default: break;
		}
		return FishingEvent::None;
	}
}
