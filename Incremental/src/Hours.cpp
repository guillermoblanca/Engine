#include "Hours.h"
#include "Game.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>

namespace GB::Incremental
{
	bool InHours(float hour, const glm::vec2& hours)
	{
		return hours.x <= hours.y ? hour >= hours.x && hour < hours.y : hour >= hours.x || hour < hours.y;
	}

	std::string HoursDef::Load(const std::string& dir)
	{
		std::ifstream f(dir + "/hours.json");
		if (!f) return "";
		try
		{
			const nlohmann::json j = nlohmann::json::parse(f);
			const nlohmann::json& l = j.at("lanterns");
			const nlohmann::json& o = j.at("order");
			LanternHours = { l.at("hours").at(0).get<float>(), l.at("hours").at(1).get<float>() };
			LanternShare = l.value("share", LanternShare);
			LanternSeconds = l.value("seconds", LanternSeconds);
			LanternBot = l.value("bot", "");
			OrderHours = { o.at("hours").at(0).get<float>(), o.at("hours").at(1).get<float>() };
			OrderAfter = o.value("after", "");
			OrderLoads = o.value("loads", OrderLoads);
			OrderBonus = o.value("bonus", OrderBonus);
			OrderRest = o.value("rest", OrderRest);
			OrderHarvests = o.value("harvests", OrderHarvests);
			Goods = o.at("goods").get<std::vector<std::string>>();
		}
		catch (const nlohmann::json::exception& e) { return std::string("hours.json: ") + e.what(); }
		if (LanternShare < 0.0f || LanternSeconds <= 0.0f) return "hours.json: the lanterns need a share and their seconds";
		if (OrderLoads <= 0.0f || OrderBonus < 0.0 || OrderRest < 0.0f || OrderHarvests < 1 || Goods.empty()) return "hours.json: the order needs its loads, bonus, rest, harvests and goods";
		return "";
	}

	void Game::StartHours()
	{
		Hours = {};
		Hours.Lit.assign(Data->Hours.Lanterns.size(), 0);
		Hours.Stand = Data->Hours.Lanterns;
		Hours.Gate.assign(Data->Hours.Lanterns.size(), "");
		if (!Nav) return;
		// where one stands to light it: at its foot, or, for a post on a slope, at the nearest point of the ways that is reached; and the first
		// hito with which there is a way there from the station
		constexpr float kNear = 6.0f;
		std::vector<glm::vec2> way;
		for (size_t i = 0; i < Hours.Gate.size(); ++i)
		{
			const glm::vec2 at = Data->Hours.Lanterns[i];
			Hours.Gate[i] = "-";   // (no way at all: never)
			for (size_t open = 0; open <= Hitos.size() && Hours.Gate[i] == "-"; ++open)
			{
				const auto there = [&](const std::string& gate)
				{
					if (gate.empty()) return true;
					for (size_t k = 0; k < open; ++k) if (Hitos[k].Def->Id == gate) return true;
					return false;
				};
				const std::vector<float> dist = Nav->Distances(StationAt, there);
				const bool found = Nav->Via(dist, at) < 1e8f;
				float best = kNear;
				for (size_t p = 0; p < Nav->Points.size() && !found; ++p)
					if (const float d = glm::length(Nav->Points[p] - at); d < best && dist[p] < 1e8f) { best = d; Hours.Stand[i] = Nav->Points[p]; }
				if (found || best < kNear) Hours.Gate[i] = open == 0 ? "" : Hitos[open - 1].Def->Id;
			}
		}
	}

	bool Game::LanternTime() const { return InHours(Hour(), Data->Hours.LanternHours); }

	bool Game::LanternOpen(int lantern) const
	{
		return lantern >= 0 && lantern < static_cast<int>(Hours.Lit.size()) && GateOpen(Hours.Gate[static_cast<size_t>(lantern)]);
	}

	bool Game::CanLight(int lantern) const { return LanternTime() && LanternOpen(lantern) && !Hours.Lit[static_cast<size_t>(lantern)]; }

	bool Game::LightLantern(int lantern, bool byBot)
	{
		const Ordered said(*this, "lightLantern", { lantern });
		if (!CanLight(lantern)) return false;
		Hours.Lit[static_cast<size_t>(lantern)] = 1;
		++(byBot ? Hours.ByBot : Hours.ByHand);
		return true;
	}

	int Game::LanternsLit() const { return static_cast<int>(std::count(Hours.Lit.begin(), Hours.Lit.end(), 1)); }

	int Game::LanternsOpen() const
	{
		int n = 0;
		for (size_t i = 0; i < Hours.Lit.size(); ++i) n += LanternOpen(static_cast<int>(i));
		return n;
	}

	bool Game::LanternWork(int self) const { return LanternFor(self) >= 0; }

	int Game::LanternFor(int self) const
	{
		if (!LanternTime() || !Nav || self < 0 || self >= static_cast<int>(Bots.size())) return -1;
		const auto open = [this](const std::string& g) { return GateOpen(g); };
		std::vector<float> dist;
		int best = -1;
		float bestD = 1e8f;
		for (int i = 0; i < static_cast<int>(Hours.Lit.size()); ++i)
		{
			if (!CanLight(i)) continue;
			bool taken = false;
			for (size_t k = 0; k < Bots.size(); ++k)
				taken = taken || (static_cast<int>(k) != self && Bots[k].Kind == Data->Hours.LanternBot && Bots[k].Target == i);
			if (taken) continue;
			if (dist.empty()) dist = Nav->Distances(Bots[static_cast<size_t>(self)].At, open);
			if (const float d = Nav->Via(dist, Hours.Stand[static_cast<size_t>(i)]); d < bestD) { bestD = d; best = i; }
		}
		return best;
	}

	bool Game::CanMake(const std::string& resource) const
	{
		const Hands& h = Data->Hand;
		if (Weight(resource) <= 0 || Data->Econ.SalePrices.count(resource) == 0) return false;
		if (resource == Data->Clay.Output) return Clay.Built;
		if (const FurnitureDesign* d = Data->Carpentry.Find(resource))
			return CarpentryOpen() && std::all_of(d->Cost.begin(), d->Cost.end(), [&](const auto& c) { return CanMake(c.first); });
		if (const ForgeDesign* d = Data->Village.Design(resource))
			return VillageHere("forge") && std::all_of(d->Cost.begin(), d->Cost.end(), [&](const auto& c) { return Data->Mine.Ores.count(c.first) ? MineOpen() : GateOpen(Data->Village.After); });
		if (IsCrop(resource)) return GardenOpen() && BedsOwned() > 0;
		for (const Hands::Recipe& r : h.Recipes) if (r.Output == resource) return ActiveRecipe(resource) != nullptr;
		return true;
	}

	bool Game::OrdersOpen() const { return Data->Hours.HasBoard && GateOpen(Data->Hours.OrderAfter); }

	void Game::BringOrder()
	{
		const HoursDef& d = Data->Hours;
		std::vector<std::string> can;
		for (const std::string& r : d.Goods) if (CanMake(r) && r != Hours.Resource) can.push_back(r);
		if (can.empty()) for (const std::string& r : d.Goods) if (CanMake(r)) can.push_back(r);
		if (can.empty()) return;
		const std::string& r = can[static_cast<size_t>(Hours.Orders * 7 + 3) % can.size()];
		const int load = std::max(1, Stats().Load / std::max(1, Weight(r)));
		int count = std::max(1, static_cast<int>(std::lround(d.OrderLoads * static_cast<float>(load))));
		if (const Hands::Crop* c = Data->Hand.Garden.Find(r)) count = std::min(count, c->Yield * BedsOwned() * d.OrderHarvests);
		if (Data->Carpentry.Find(r)) count = std::min(count, Data->Carpentry.Order);
		Hours.Resource = r;
		Hours.Count = count;
		Hours.Given = 0;
		Hours.InPort = true;
		Hours.Since = 0.0f;
		++Hours.Orders;
	}

	int Game::OrderTakes(bool stock) const
	{
		if (!Hours.InPort || Hours.Done()) return 0;
		// (what the current goal still needs of the stock stays, as at the box)
		const int arms = stock ? Available(Hours.Resource) - Count(Hours.Resource) : 0;
		return std::min(Hours.Count - Hours.Given, Spare(Hours.Resource) - arms);
	}

	int Game::Spare(const std::string& resource) const
	{
		const int arms = Available(resource) - Count(resource);
		return arms + std::max(0, Count(resource) - std::max(0, MaterialNeeded(CurrentSiteIndex(), resource)));
	}

	double Game::OrderBonus() const { return std::round(UnitPrice(Hours.Resource, Stats()) * Hours.Count * Data->Hours.OrderBonus); }

	OrderResult Game::GiveOrder(int alone)
	{
		const Ordered said(*this, "giveOrder", {});
		OrderResult r;
		r.Count = alone > 0 ? std::min(alone, OrderTakes(true)) : OrderTakes();
		if (r.Count <= 0) return r;
		const std::string& res = Hours.Resource;
		int left = r.Count;
		const auto from = [&](int& have) { const int n = std::min(left, have); have -= n; left -= n; };
		if (alone <= 0 && res == Data->Hand.CutResource) from(Me().CarriedLogs);
		if (alone <= 0 && res == Data->Hand.CutOutput) from(Me().CarriedPlanks);
		if (const auto it = Me().Carried.find(res); alone <= 0 && it != Me().Carried.end()) { from(it->second); if (it->second <= 0) Me().Carried.erase(it); }
		if (left > 0) from(Stock[res]);
		Hours.Given += r.Count;
		r.Coins = std::llround(UnitPrice(res, Stats()) * r.Count);
		if (Hours.Done()) { r.Bonus = static_cast<long long>(OrderBonus()); ++Hours.Filled; }
		Earn(r.Coins + r.Bonus, alone <= 0);
		if (IsWood(res)) AddBotShare(static_cast<double>(r.Coins + r.Bonus) * static_cast<double>(BotLogShare));
		return r;
	}

	void Game::EndHours()
	{
		std::fill(Hours.Lit.begin(), Hours.Lit.end(), static_cast<char>(0));
		Hours.InPort = false;
		for (AskState* a : { &Village.Market, &Village.Errand }) a->Count = a->Given = 0;
	}

	void Game::TickHours(float dt)
	{
		Hours.Since = std::min(Hours.Since + dt, 1e9f);
		if (!LanternTime()) std::fill(Hours.Lit.begin(), Hours.Lit.end(), static_cast<char>(0));
		const bool open = InHours(Hour(), Data->Hours.OrderHours);
		if (!open) Hours.InPort = false;
		else if (!Hours.InPort && OrdersOpen() && Hours.Since >= Data->Hours.OrderRest) BringOrder();
	}
}
