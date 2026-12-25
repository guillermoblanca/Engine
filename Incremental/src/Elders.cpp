#include "Elders.h"
#include "Game.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>

namespace GB::Incremental
{
	std::string EldersDef::Load(const std::string& dir)
	{
		std::ifstream f(dir + "/elders.json");
		if (!f) return "";
		static const std::set<std::string> kGifts{ "forge", "woods", "boat", "echo", "watch" };
		try
		{
			const nlohmann::json j = nlohmann::json::parse(f);
			const nlohmann::json& w = j.at("wrench");
			WrenchAt = w.at("at").get<std::string>();
			WrenchAfter = w.value("after", "");
			WrenchCost = w.at("cost").get<std::map<std::string, int>>();
			Seconds = j.value("seconds", Seconds);
			const auto at = [](const nlohmann::json& v) { return glm::vec2(v.at("x").get<float>(), -v.at("y").get<float>()); };   // (PlanToWorld)
			std::set<std::string> gifts;
			for (const nlohmann::json& e : j.at("elders"))
			{
				ElderDef d;
				d.Id = e.at("id").get<std::string>();
				d.Title = e.at("title").get<std::string>();
				d.After = e.value("after", "");
				d.Prop = e.at("prop").get<std::string>();
				d.Cost = e.at("cost").get<std::map<std::string, int>>();
				const nlohmann::json& p = e.at("part");
				d.Part = p.at("id").get<std::string>();
				d.PartModel = p.at("model").get<std::string>();
				d.PartAt = at(p);
				d.PartLift = p.value("lift", 0.0f);
				d.PartYaw = p.value("yaw", 0.0f);
				d.Hint = e.at("hint").get<std::string>();
				d.PostAt = at(e.at("post"));
				d.PostYaw = e.at("post").value("yaw", 0.0f);
				d.Does = e.value("does", "hold");
				d.Gift = e.at("gift").get<std::string>();
				d.Power = e.at("power").get<float>();
				d.Rate = e.value("rate", 0.0f);
				d.Wake = e.at("wake").get<std::string>();
				d.Tells = e.at("tells").get<std::vector<std::string>>();
				if (Find(d.Id) >= 0) return "elders.json: two elders called " + d.Id;
				if (!kGifts.count(d.Gift) || !gifts.insert(d.Gift).second) return "elders.json: " + d.Id + " needs a gift of its own";
				if (d.Power <= 0.0f || d.Rate < 0.0f || d.Rate > 1.0f || d.Tells.empty()) return "elders.json: " + d.Id + " needs its power and something to tell";
				List.push_back(std::move(d));
			}
		}
		catch (const nlohmann::json::exception& e) { return std::string("elders.json: ") + e.what(); }
		return Seconds > 0.0f ? "" : "elders.json: mending takes its seconds";
	}

	int EldersDef::Find(const std::string& id) const
	{
		for (size_t i = 0; i < List.size(); ++i) if (List[i].Id == id) return static_cast<int>(i);
		return -1;
	}

	bool Game::CanAfford(const std::map<std::string, int>& cost) const
	{
		return std::all_of(cost.begin(), cost.end(), [&](const auto& c) { return Available(c.first) >= c.second; });
	}

	void Game::Pay(const std::map<std::string, int>& cost)
	{
		for (const auto& [res, n] : cost)
		{
			int need = n;
			const auto take = [&](int& from) { const int k = std::min(need, from); from -= k; need -= k; };
			if (res == Data->Hand.CutResource) take(Me().CarriedLogs);
			if (res == Data->Hand.CutOutput) take(Me().CarriedPlanks);
			if (const auto it = Me().Carried.find(res); it != Me().Carried.end()) { take(it->second); if (it->second == 0) Me().Carried.erase(it); }
			take(Stock[res]);
		}
	}

	bool Game::WrenchOpen() const { return Data->Elders.There && !Data->Elders.List.empty() && !Elders.Wrench && GateOpen(Data->Elders.WrenchAfter); }

	bool Game::WrenchAt(int site) const
	{
		return WrenchOpen() && site >= 0 && site < static_cast<int>(Sites.size()) && Sites[static_cast<size_t>(site)].Built && Sites[static_cast<size_t>(site)].Def->Id == Data->Elders.WrenchAt;
	}

	bool Game::MakeWrench(int site)
	{
		const Ordered said(*this, "makeWrench", { site });
		if (!WrenchAt(site) || !CanAfford(Data->Elders.WrenchCost)) return false;
		Pay(Data->Elders.WrenchCost);
		Elders.Wrench = true;
		return true;
	}

	bool Game::ElderAwake(int elder) const { return elder >= 0 && Elders.Awake.count(Data->Elders.List[static_cast<size_t>(elder)].Id) > 0; }

	bool Game::ElderHasPart(int elder) const { return elder >= 0 && Elders.Parts.count(Data->Elders.List[static_cast<size_t>(elder)].Id) > 0; }

	bool Game::PartLies(int elder) const
	{
		return Data->Elders.There && elder >= 0 && elder < static_cast<int>(Data->Elders.List.size()) && !ElderHasPart(elder) && !ElderAwake(elder)
			&& GateOpen(Data->Elders.List[static_cast<size_t>(elder)].After);
	}

	bool Game::TakePart(int elder)
	{
		const Ordered said(*this, "takePart", { elder });
		if (!PartLies(elder)) return false;
		Elders.Parts.insert(Data->Elders.List[static_cast<size_t>(elder)].Id);
		return true;
	}

	bool Game::CanMend(int elder) const
	{
		if (!Data->Elders.There || elder < 0 || elder >= static_cast<int>(Data->Elders.List.size()) || ElderAwake(elder)) return false;
		const ElderDef& e = Data->Elders.List[static_cast<size_t>(elder)];
		return Elders.Wrench && ElderHasPart(elder) && GateOpen(e.After) && CanAfford(e.Cost);
	}

	bool Game::Mend(int elder)
	{
		const Ordered said(*this, "mend", { elder });
		if (!CanMend(elder)) return false;
		const ElderDef& e = Data->Elders.List[static_cast<size_t>(elder)];
		Pay(e.Cost);
		Elders.Awake.insert(e.Id);
		return true;
	}

	const ElderDef* Game::GiftOf(const std::string& gift) const
	{
		for (const ElderDef& e : Data->Elders.List) if (e.Gift == gift && Elders.Awake.count(e.Id)) return &e;
		return nullptr;
	}

	std::map<std::string, int> Game::TierCost(const ToolTier& tier) const
	{
		std::map<std::string, int> cost = tier.Cost;
		if (const ElderDef* smith = GiftOf("forge"))
			if (const auto it = cost.find("coin"); it != cost.end()) it->second = static_cast<int>(static_cast<double>(it->second) * smith->Power + 0.5);
		return cost;
	}

	// The order loaded alone: a piece of the stock at a time (what a goal still needs stays, as at the slate).
	void Game::TickElders(float dt)
	{
		const ElderDef* porter = GiftOf("boat");
		if (!porter || !Hours.InPort || Hours.Done()) return;
		Elders.Clock += dt;
		if (Elders.Clock < porter->Power) return;
		Elders.Clock = 0.0f;
		const OrderResult r = GiveOrder(1);
		if (r.Count <= 0) return;
		Elders.Loaded += r.Count;
		Elders.Coins += r.Coins + r.Bonus;
		Elders.Filled += r.Bonus > 0;
	}
}
