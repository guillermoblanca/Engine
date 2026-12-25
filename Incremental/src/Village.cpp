#include "Village.h"
#include "Game.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>

namespace GB::Incremental
{
	std::string VillageDef::Load(const std::string& dir)
	{
		std::ifstream f(dir + "/village.json");
		if (!f) return "";
		try
		{
			const nlohmann::json j = nlohmann::json::parse(f);
			const auto hours = [](const nlohmann::json& v) { return glm::vec2(v.at(0).get<float>(), v.at(1).get<float>()); };
			const auto ask = [&](const nlohmann::json& v)
			{
				AskDef a;
				a.Hours = hours(v.at("hours"));
				a.Loads = v.at("loads").get<float>();
				a.Rest = v.at("rest").get<float>();
				a.Bonus = v.at("bonus").get<double>();
				a.Goods = v.at("goods").get<std::vector<std::string>>();
				return a;
			};
			After = j.at("after").get<std::string>();
			for (const nlohmann::json& v : j.at("parts"))
			{
				VillagePart p;
				p.Id = v.at("id").get<std::string>();
				p.Opened = v.at("opened").get<std::string>();
				p.Round = v.at("round").get<int>();
				p.All = v.value("all", false);
				p.At = { v.at("x").get<float>(), -v.at("y").get<float>() };   // (PlanToWorld)
				p.Height = v.value("height", p.Height);
				p.Size = v.value("size", p.Size);
				p.Cost = v.at("cost").get<std::map<std::string, int>>();
				if (Find(p.Id)) return "village.json: two parts called " + p.Id;
				if (p.Round < 2 || p.Cost.empty()) return "village.json: " + p.Id + " comes back from the second round on, and costs something";
				Parts.push_back(std::move(p));
			}
			const nlohmann::json& w = j.at("fountain");
			DrinkStats = w.at("stats").get<std::vector<std::string>>();
			DrinkPower = w.at("power").get<float>();
			DrinkSeconds = w.at("seconds").get<float>();
			const nlohmann::json& g = j.at("forge");
			Fuel = g.at("fuel").get<std::string>();
			ForgeMost = g.at("most").get<int>();
			Heat = g.at("heat").get<float>();
			Period = g.at("period").get<float>();
			Window = g.at("window").get<float>();
			Good = g.at("good").get<int>();
			Rest = g.at("rest").get<float>();
			for (const nlohmann::json& v : g.at("designs")) Designs.push_back({ v.at("id").get<std::string>(), v.at("blows").get<int>(), v.at("cost").get<std::map<std::string, int>>() });
			Market = ask(j.at("market"));
			Errand = ask(j.at("neighbour"));
			Lines = j.at("neighbour").at("lines").get<std::vector<std::string>>();
			FeastHours = hours(j.at("feast").at("hours"));
			FeastLine = j.at("feast").at("line").get<std::string>();
		}
		catch (const nlohmann::json::exception& e) { return std::string("village.json: ") + e.what(); }
		for (const char* id : { "fountain", "forge", "market", "neighbour", "feast" }) if (!Find(id)) return std::string("village.json: no part ") + id;
		if (DrinkPower <= 0.0f || DrinkSeconds <= 0.0f || DrinkStats.empty()) return "village.json: the fountain needs its stats, power and seconds";
		if (Designs.empty() || ForgeMost < 1 || Good < 1 || Heat < 0.0f || Period <= 0.0f || Window <= 0.0f || Rest < 0.0f) return "village.json: the forge's designs and times";
		for (const ForgeDesign& d : Designs) if (d.Blows < 1 || d.Cost.empty()) return "village.json: " + d.Id + " needs its blows and what it is made of";
		for (const AskDef* a : { &Market, &Errand }) if (a->Goods.empty() || a->Loads <= 0.0f || a->Rest < 0.0f || a->Bonus < 0.0) return "village.json: who asks needs goods, loads, a rest and a bonus";
		return "";
	}

	const VillagePart* VillageDef::Find(const std::string& id) const
	{
		for (const VillagePart& p : Parts) if (p.Id == id) return &p;
		return nullptr;
	}

	const ForgeDesign* VillageDef::Design(const std::string& id) const
	{
		for (const ForgeDesign& d : Designs) if (d.Id == id) return &d;
		return nullptr;
	}

	bool Game::VillageBack(const std::string& part) const { return Village.Back.count(part) > 0; }

	bool Game::VillageHere(const std::string& part) const { return Data->Village.There && VillageBack(part) && GateOpen(Data->Village.After); }

	bool Game::VillageOpen(const std::string& part) const
	{
		const VillagePart* p = Data->Village.Find(part);
		if (!p || !Data->Village.There || VillageBack(part) || !GateOpen(Data->Village.After) || Rounds.Done + 1 < p->Round) return false;
		return !p->All || std::all_of(Data->Village.Parts.begin(), Data->Village.Parts.end(), [&](const VillagePart& o) { return o.Id == part || VillageBack(o.Id); });
	}

	const VillagePart* Game::NextVillagePart() const
	{
		if (Data->Village.There) for (const VillagePart& p : Data->Village.Parts) if (!VillageBack(p.Id)) return &p;
		return nullptr;
	}

	bool Game::RestoreVillage(const std::string& part)
	{
		const Ordered said(*this, "restoreVillage", { part });
		if (!VillageOpen(part) || !CanAfford(Data->Village.Find(part)->Cost)) return false;
		Pay(Data->Village.Find(part)->Cost);
		Village.Back.insert(part);
		++Rounds.Lights;
		return true;
	}

	// ---- the fountain
	bool Game::CanDrink() const
	{
		const VillageDef& d = Data->Village;
		return VillageHere("fountain") && std::any_of(d.DrinkStats.begin(), d.DrinkStats.end(), [&](const std::string& stat) { return BuffHelps(stat, { d.DrinkPower, d.DrinkSeconds, "water" }); });
	}

	bool Game::Drink()
	{
		const Ordered said(*this, "drink", {});
		if (!CanDrink()) return false;
		const VillageDef& d = Data->Village;
		for (const std::string& stat : d.DrinkStats)
			if (const BuffState water{ d.DrinkPower, d.DrinkSeconds, "water" }; BuffHelps(stat, water)) TakeBuff(stat, water);
		return true;
	}

	// ---- the forge
	const ForgeDesign* Game::ForgeNow() const
	{
		const VillageDef& d = Data->Village;
		if (const ForgeDesign* p = d.Design(Village.Piece)) return p;
		if (const ForgeDesign* p = d.Design(Village.Choice)) return p;
		return d.Designs.empty() ? nullptr : &d.Designs.front();
	}

	int Game::ForgeBatch() const
	{
		const ForgeDesign* f = ForgeNow();
		if (!f || Available(Data->Village.Fuel) < 1) return 0;
		int n = Data->Village.ForgeMost;
		for (const auto& [res, k] : f->Cost) n = std::min(n, Available(res) / k);
		return n;
	}

	void Game::CycleForge()
	{
		const Ordered said(*this, "cycleForge", {});
		const std::vector<ForgeDesign>& all = Data->Village.Designs;
		if (!Village.Piece.empty() || all.empty()) return;
		const ForgeDesign* now = ForgeNow();
		Village.Choice = all[(static_cast<size_t>(now - all.data()) + 1) % all.size()].Id;
	}

	float Game::ForgeMark() const
	{
		const float t = Village.Mark / Data->Village.Period;
		return t < 0.5f ? 2.0f * t : 2.0f - 2.0f * t;
	}

	CarveResult Game::Forge(float mark)
	{
		const float early = mark < 0.0f ? 0.0f : 0.4f;   // (it comes from another's game: a moment earlier or later than here)
		if (mark < 0.0f) mark = ForgeMark();
		const Ordered said(*this, "forge", { mark });
		const VillageDef& d = Data->Village;
		VillageState& v = Village;
		const ForgeDesign* f = ForgeNow();
		if (!VillageHere("forge") || !f) return CarveResult::None;
		if (v.Piece.empty())
		{
			const int n = ForgeBatch();
			if (n <= 0) return CarveResult::None;
			std::map<std::string, int> cost;
			for (const auto& [res, k] : f->Cost) cost[res] += k * n;
			cost[d.Fuel] += 1;
			Pay(cost);
			v.Piece = f->Id;
			v.Batch = n;
			v.Blows = 0;
			v.Heat = d.Heat;
			v.Mark = v.Wait = 0.0f;
			return CarveResult::Started;
		}
		if (v.Heat > early || v.Wait > early) return CarveResult::None;
		const bool good = std::fabs(mark - 0.5f) <= d.Window;
		v.Blows += good ? d.Good : 1;
		v.Wait = d.Rest;
		if (v.Blows < f->Blows) return good ? CarveResult::Good : CarveResult::Joint;
		// done: in the arms what fits, the rest kept at home
		const int arms = std::min(v.Batch, Room(f->Id));
		if (arms > 0) Me().Carried[f->Id] += arms;
		Stock[f->Id] += v.Batch - arms;
		v.Forged += v.Batch;
		v.Piece.clear();
		v.Batch = v.Blows = 0;
		return CarveResult::Done;
	}

	// ---- who asks for something each day
	void Game::BringAsk(const AskDef& d, AskState& a, int turn)
	{
		std::vector<std::string> can;
		for (const std::string& r : d.Goods) if (CanMake(r) && r != a.Resource && r != (&a == &Village.Market ? Hours.Resource : Village.Market.Resource)) can.push_back(r);
		if (can.empty()) for (const std::string& r : d.Goods) if (CanMake(r)) can.push_back(r);
		if (can.empty()) return;
		const std::string& r = can[static_cast<size_t>(turn) % can.size()];
		int count = std::max(1, static_cast<int>(std::lround(d.Loads * static_cast<float>(std::max(1, Stats().Load / std::max(1, Weight(r)))))));
		if (const Hands::Crop* c = Data->Hand.Garden.Find(r)) count = std::min(count, c->Yield * BedsOwned());
		if (Data->Carpentry.Find(r)) count = std::min(count, Data->Carpentry.Order);
		if (Data->Village.Design(r)) count = std::min(count, 2 * Data->Village.ForgeMost);
		a.Resource = r;
		a.Count = std::max(count, 1);
		a.Given = 0;
		a.Since = 0.0f;
		++a.Number;
	}

	int Game::AskTakes(const AskState& a) const
	{
		if (a.Resource.empty() || a.Done()) return 0;
		return std::min(a.Count - a.Given, Spare(a.Resource));
	}

	double Game::AskPrice(const AskState& a, const AskDef& d) const { return UnitPrice(a.Resource, Stats()) * (1.0 + d.Bonus); }

	AskResult Game::GiveAsk(const AskDef& d, AskState& a)
	{
		AskResult r;
		r.Count = AskTakes(a);
		if (r.Count <= 0) return r;
		r.Coins = std::llround(AskPrice(a, d) * r.Count);
		Pay({ { a.Resource, r.Count } });
		a.Given += r.Count;
		r.Done = a.Done();
		Earn(r.Coins, true);
		if (IsWood(a.Resource)) AddBotShare(static_cast<double>(r.Coins) * static_cast<double>(BotLogShare));
		return r;
	}

	AskResult Game::SellMarket()
	{
		const Ordered said(*this, "sellMarket", {});
		return VillageHere("market") ? GiveAsk(Data->Village.Market, Village.Market) : AskResult{};
	}

	AskResult Game::GiveErrand()
	{
		const Ordered said(*this, "giveErrand", {});
		if (!VillageHere("neighbour")) return {};
		AskResult r = GiveAsk(Data->Village.Errand, Village.Errand);
		if (!r.Done) return r;
		if (Village.Errands < static_cast<int>(Data->Village.Lines.size())) r.Line = Data->Village.Lines[static_cast<size_t>(Village.Errands)];
		++Village.Errands;
		return r;
	}

	bool Game::FeastTime() const { return VillageHere("feast") && InHours(Hour(), Data->Village.FeastHours); }

	void Game::TickVillage(float dt)
	{
		VillageState& v = Village;
		if (!v.Piece.empty())
		{
			v.Heat = std::max(0.0f, v.Heat - dt);
			v.Wait = std::max(0.0f, v.Wait - dt);
			v.Mark = std::fmod(v.Mark + dt, Data->Village.Period);
		}
		const auto day = [&](const char* part, const AskDef& d, AskState& a, int salt)
		{
			a.Since = std::min(a.Since + dt, 1e9f);
			if (!InHours(Hour(), d.Hours)) a.Count = a.Given = 0;
			else if (a.Count == 0 && a.Since >= d.Rest && VillageHere(part)) BringAsk(d, a, 5 * a.Number + 3 * Rounds.Done + salt);
		};
		day("market", Data->Village.Market, v.Market, 1);
		day("neighbour", Data->Village.Errand, v.Errand, 2);
	}
}
