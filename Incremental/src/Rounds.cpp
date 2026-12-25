#include "Rounds.h"
#include "Game.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>

namespace GB::Incremental
{
	std::string RoundsDef::Load(const std::string& dir)
	{
		std::ifstream f(dir + "/rounds.json");
		if (!f) return "";
		RoundsDef next;
		try
		{
			const nlohmann::json j = nlohmann::json::parse(f);
			next.PerLight = j.at("perLight").get<double>();
			next.Remembers = j.value("remembers", 0.0f);
			next.Leave = { j.at("leave").at(0).get<float>(), j.at("leave").at(1).get<float>() };
			next.Wait = j.value("wait", next.Wait);
			next.Stays = j.at("stays").get<std::vector<std::string>>();
			next.Goes = j.at("goes").get<std::vector<std::string>>();
			next.Branches = j.at("branches").get<std::vector<std::string>>();
			for (const nlohmann::json& v : j.at("lamps"))
			{
				LampDef d;
				d.Id = v.at("id").get<std::string>();
				d.Branch = v.at("branch").get<std::string>();
				d.Requires = v.value("requires", "");
				d.Does = v.at("does").get<std::string>();
				d.Cost = v.at("cost").get<int>();
				d.Tools = v.value("tools", std::vector<std::string>{});
				d.Tier = v.value("tier", "");
				d.Bots = v.value("bots", std::vector<std::string>{});
				d.Cap = v.value("cap", 0);
				d.Built = v.value("built", std::map<std::string, std::string>{});
				d.Boxes = v.value("boxes", false);
				d.Zip = v.value("zip", false);
				d.Skills = v.value("skills", false);
				d.Beds = v.value("beds", 0);
				d.Mine = v.value("mine", std::vector<std::string>{});
				if (d.Id.empty() || next.Find(d.Id)) return "rounds.json: empty or repeated lamp '" + d.Id + "'";
				if (d.Cost < 1) return "rounds.json: " + d.Id + " costs no light";
				if (std::find(next.Branches.begin(), next.Branches.end(), d.Branch) == next.Branches.end()) return "rounds.json: " + d.Id + " is in no branch";
				if (!d.Requires.empty() && !next.Find(d.Requires)) return "rounds.json: " + d.Id + " waits for a lamp that does not come before it";
				next.Lamps.push_back(std::move(d));
			}
		}
		catch (const nlohmann::json::exception& e) { return std::string("rounds.json: ") + e.what(); }
		if (!(next.PerLight > 0.0) || next.Remembers < 0.0f) return "rounds.json: perLight is over 0 and remembers not under it";
		*this = std::move(next);
		return "";
	}

	const LampDef* RoundsDef::Find(const std::string& id) const
	{
		const auto it = std::find_if(Lamps.begin(), Lamps.end(), [&](const LampDef& d) { return d.Id == id; });
		return it == Lamps.end() ? nullptr : &*it;
	}

	int RoundsDef::LightsFor(double coins) const { return coins <= 0.0 ? 0 : static_cast<int>(std::floor(std::sqrt(coins / PerLight))); }

	bool Game::CanLeave() const { return Data && !Data->Rounds.Lamps.empty() && CurrentMeta().What == Meta::Kind::End; }

	int Game::GatherLights()
	{
		const Ordered said(*this, "gatherLights", {});
		if (!CanLeave()) return 0;
		const int more = Data->Rounds.LightsFor(static_cast<double>(CoinsEarned)) - Rounds.Gathered;
		if (more <= 0) return 0;
		Rounds.Gathered += more;
		Rounds.Lights += more;
		return more;
	}

	double Game::NextLight() const
	{
		const double n = static_cast<double>(Data->Rounds.LightsFor(static_cast<double>(CoinsEarned)) + 1);
		return n * n * Data->Rounds.PerLight - static_cast<double>(CoinsEarned);
	}

	bool Game::LampOpen(const std::string& id) const
	{
		const LampDef* d = Data->Rounds.Find(id);
		return d && !HasLamp(id) && (d->Requires.empty() || HasLamp(d->Requires));
	}

	bool Game::CanBuyLamp(const std::string& id) const { return LampOpen(id) && Rounds.Lights >= Data->Rounds.Find(id)->Cost; }

	bool Game::BuyLamp(const std::string& id)
	{
		const Ordered said(*this, "buyLamp", { id });
		if (!CanBuyLamp(id)) return false;
		Rounds.Lights -= Data->Rounds.Find(id)->Cost;
		Rounds.Lamps.insert(id);
		LightLamps();
		return true;
	}

	bool Game::LampSkills() const
	{
		return std::any_of(Rounds.Lamps.begin(), Rounds.Lamps.end(), [&](const std::string& id) { return Data->Rounds.Find(id)->Skills; });
	}

	int Game::LampCap() const
	{
		int more = 0;
		for (const std::string& id : Rounds.Lamps) more += Data->Rounds.Find(id)->Cap;
		return more;
	}

	int Game::LampBots(const std::string& kind) const
	{
		const auto it = Rounds.Given.find(kind);
		return it == Rounds.Given.end() ? 0 : it->second;
	}

	// What the lamps bought give and is not there yet; asked every tick, for what waits for a gate.
	void Game::LightLamps()
	{
		for (const std::string& id : Rounds.Lamps)
		{
			const LampDef& d = *Data->Rounds.Find(id);
			for (const std::string& t : d.Tools)
				if (Owned.insert(t).second) Me().ToolId = t;
			if (!d.Bots.empty() && Rounds.Came.insert(id).second)
				for (const std::string& kind : d.Bots) { ++Rounds.Given[kind]; WakeBot(kind); }
			for (const auto& [goal, after] : d.Built)
				if (GateOpen(after))
					for (SiteInstance& s : Sites)
						if (s.Target->Id == goal && !s.Built)
						{
							s.Built = true;
							s.Delivered = s.Target->Amount;
							for (const std::string& t : s.Target->Gives) Owned.insert(t);
						}
			if (d.Boxes)
				for (const Economy::Stall& s : Data->Econ.Stalls) if (StallOffered(s.Element)) Boxes.insert(s.Element);
			if (d.Zip && ZipOpen()) ZipBuilt = true;
			if (d.Beds > 0 && GardenOpen())
				for (size_t i = 0; i < Beds.size() && static_cast<int>(i) < d.Beds; ++i) Beds[i].Owned = true;
			if (MineOpen()) for (const std::string& s : d.Mine) Mine.Restored.insert(s);
		}
		// (last: a tool that came or was made just now is of it too)
		for (const std::string& id : Rounds.Lamps)
			if (const std::string& tier = Data->Rounds.Find(id)->Tier; !tier.empty())
				for (const Tool& t : Data->Hand.Tools)
					if (Owns(t.Id))
						for (size_t k = 0; k < t.Tiers.size(); ++k)
							if (t.Tiers[k].Id == tier && TierOf(t.Id) < static_cast<int>(k) + 1) Tiers[t.Id] = static_cast<int>(k) + 1;
	}

	bool Game::NewRound(const std::vector<Placement>& placements, const std::set<std::string>& forget)
	{
		if (!CanLeave()) return false;
		GatherLights();
		RoundsState rounds = std::move(Rounds);
		++rounds.Done;
		rounds.Coins += CoinsEarned;
		rounds.Gathered = 0;
		rounds.Given.clear();
		rounds.Came.clear();
		std::set<std::string> told = std::move(Told), furniture = std::move(Furniture);
		for (const std::string& beat : forget) told.erase(beat);
		EldersState elders = std::move(Elders);
		std::map<std::string, int> caught = std::move(Fishing.Caught);
		VillageState village;   // (what was repaired stays; what was in the fire does not)
		village.Back = std::move(Village.Back);
		village.Errands = Village.Errands;
		village.Feast = Village.Feast;
		const bool fished = Fishing.Used, carved = Carpentry.Used;
		// (those who came along come back too, their arms empty)
		std::vector<PlayerState> players(Players.size());
		for (size_t i = 0; i < players.size(); ++i) { players[i].Name = Players[i].Name; players[i].Here = Players[i].Here; }
		const auto listener = std::move(OnOrder);
		Start(*Data, placements);
		OnOrder = listener;   // (a shared game goes on being one)
		Players = std::move(players);
		Rounds = std::move(rounds);
		Told = std::move(told);
		Furniture = std::move(furniture);
		Elders = std::move(elders);
		Village = std::move(village);
		Fishing.Caught = std::move(caught);
		Fishing.Used = fished;
		Carpentry.Used = carved;
		LightLamps();
		return true;
	}
}
