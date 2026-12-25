#include "Clay.h"
#include "Game.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>

namespace GB::Incremental
{
	namespace
	{
		// what the potter goes to (Bot::Target)
		enum PotterJob { kDig = 0, kLight = 1, kTake = 2 };
	}

	std::string ClayDef::Load(const std::string& dir)
	{
		std::ifstream f(dir + "/clay.json");
		if (!f) return "";
		static const std::set<std::string> kGifts{ "dig", "grow", "load" };
		try
		{
			const nlohmann::json j = nlohmann::json::parse(f);
			const auto at = [](const nlohmann::json& v) { return glm::vec2(v.at("x").get<float>(), -v.at("y").get<float>()); };   // (PlanToWorld)
			After = j.at("after").get<std::string>();
			Node = j.at("node").get<std::string>();
			const nlohmann::json& k = j.at("kiln");
			KilnAt = at(k);
			KilnYaw = k.value("yaw", 0.0f);
			const float yaw = glm::radians(KilnYaw);
			Front = KilnAt + k.at("front").get<float>() * glm::vec2(std::sin(yaw), std::cos(yaw));
			Cost = k.at("cost").get<std::map<std::string, int>>();
			const nlohmann::json& l = j.at("load");
			Input = l.at("input").get<std::string>();
			Fuel = l.at("fuel").get<std::string>();
			Output = l.at("output").get<std::string>();
			Most = l.at("most").get<int>();
			Least = l.at("least").get<int>();
			PerLog = l.at("perLog").get<int>();
			Seconds = l.at("seconds").get<float>();
			DrawSeconds = j.at("draw").at("seconds").get<float>();
			DrawBonus = j.at("draw").at("bonus").get<float>();
			Bot = j.value("bot", "");
			Opened = j.value("opened", "");
			for (const nlohmann::json& w : j.at("works"))
			{
				ClayWork d;
				d.Id = w.at("id").get<std::string>();
				d.Gift = w.at("gift").get<std::string>();
				d.Power = w.at("power").get<float>();
				d.Cost = w.at("cost").get<std::map<std::string, int>>();
				for (const nlohmann::json& p : w.at("pieces"))
				{
					ClayPiece c;
					c.Model = p.at("model").get<std::string>();
					c.At = at(p);
					c.Yaw = p.value("yaw", 0.0f);
					c.Scale = p.value("scale", 1.0f);
					c.Lift = p.value("lift", 0.0f);
					c.Spin = p.value("spin", 0.0f);
					d.Pieces.push_back(c);
				}
				if (Find(d.Id) >= 0) return "clay.json: two works called " + d.Id;
				if (!kGifts.count(d.Gift) || d.Power <= 1.0f || d.Cost.empty()) return "clay.json: " + d.Id + " needs a known gift, a power over 1 and its cost";
				Works.push_back(std::move(d));
			}
		}
		catch (const nlohmann::json::exception& e) { return std::string("clay.json: ") + e.what(); }
		if (Least < 1 || Most < Least || PerLog < 1 || Seconds <= 0.0f || DrawSeconds < 0.0f || DrawBonus < 0.0f || Cost.empty()) return "clay.json: the kiln's load, seconds and cost";
		return "";
	}

	int ClayDef::Find(const std::string& id) const
	{
		for (size_t i = 0; i < Works.size(); ++i) if (Works[i].Id == id) return static_cast<int>(i);
		return -1;
	}

	bool Game::ClayOpen() const { return Data->Clay.There && GateOpen(Data->Clay.After); }

	float Game::ClayGift(const std::string& gift) const
	{
		float power = 1.0f;
		for (const ClayWork& w : Data->Clay.Works) if (w.Gift == gift && Clay.Works.count(w.Id)) power *= w.Power;
		return power;
	}

	int Game::KilnMost() const { return static_cast<int>(std::lround(static_cast<float>(Data->Clay.Most) * ClayGift("load"))); }

	int Game::KilnFuel(int clay) const { return (clay + Data->Clay.PerLog - 1) / Data->Clay.PerLog; }

	int Game::YieldOf(const NodeInstance& n, int count) const
	{
		return n.Element == Data->Clay.Node ? static_cast<int>(std::lround(static_cast<float>(count) * ClayGift("dig"))) : count;
	}

	float Game::GrowSeconds(const Hands::Crop& crop) const { return crop.GrowSeconds / ClayGift("grow"); }

	bool Game::KilnTakes() const { return Clay.Built && Clay.Loaded < KilnMost() && Available(Data->Clay.Input) > 0; }

	bool Game::KilnLights(bool byBot) const
	{
		return Clay.Built && Clay.Burning == 0 && Clay.Ready == 0 && Clay.Loaded >= Data->Clay.Least && (byBot || Available(Data->Clay.Fuel) >= KilnFuel(Clay.Loaded));
	}

	KilnUse Game::KilnNow() const
	{
		if (!ClayOpen()) return KilnUse::None;
		if (!Clay.Built) return KilnUse::Rebuild;
		if (Clay.Ready > 0) return KilnUse::Take;
		if (KilnTakes()) return KilnUse::Load;
		return KilnLights() ? KilnUse::Light : KilnUse::None;
	}

	bool Game::RebuildKiln()
	{
		const Ordered said(*this, "rebuildKiln", {});
		if (!ClayOpen() || Clay.Built || !CanAfford(Data->Clay.Cost)) return false;
		Pay(Data->Clay.Cost);
		Clay.Built = true;
		return true;
	}

	int Game::LoadKiln()
	{
		const Ordered said(*this, "loadKiln", {});
		if (!KilnTakes()) return 0;
		const int n = std::min(KilnMost() - Clay.Loaded, Available(Data->Clay.Input));
		Pay({ { Data->Clay.Input, n } });
		Clay.Loaded += n;
		return n;
	}

	bool Game::LightKiln(bool byBot)
	{
		const Ordered said(*this, "lightKiln", {});
		if (!KilnLights(byBot)) return false;
		if (!byBot) Pay({ { Data->Clay.Fuel, KilnFuel(Clay.Loaded) } });
		Clay.Burning = Clay.Loaded;
		Clay.Loaded = 0;
		Clay.Left = Data->Clay.Seconds;
		Clay.ByBot = byBot;
		++Clay.Fired;
		return true;
	}

	int Game::OpenKiln()
	{
		const Ordered said(*this, "openKiln", {});
		// (once a firing, whatever fits in the arms then)
		if (Clay.Ready <= 0 || Clay.Cooling <= 0.0f) return 0;
		const int more = std::max(1, static_cast<int>(std::lround(static_cast<float>(Clay.Ready) * Data->Clay.DrawBonus)));
		Clay.Cooling = 0.0f;
		Clay.Ready += more;
		return more;
	}

	int Game::TakeTiles()
	{
		const Ordered said(*this, "takeTiles", {});
		const std::string& out = Data->Clay.Output;
		const int n = std::min(Clay.Ready, Room(out));
		if (n <= 0) return 0;
		Clay.Ready -= n;
		Clay.Cooling = 0.0f;
		Clay.Tiles += n;
		Me().Carried[out] += n;
		return n;
	}

	const ClayWork* Game::NextClayWork() const
	{
		if (!Clay.Built) return nullptr;
		for (const ClayWork& w : Data->Clay.Works) if (!Clay.Works.count(w.Id)) return &w;
		return nullptr;
	}

	int Game::TilesKept() const
	{
		const int tables = CarpentryOpen() ? Data->Carpentry.KeepTiles : 0;
		const ClayWork* w = NextClayWork();
		if (!w) return tables;
		const auto it = w->Cost.find(Data->Clay.Output);
		return std::max(tables, it == w->Cost.end() ? 0 : it->second);
	}

	bool Game::BuildClayWork()
	{
		const Ordered said(*this, "buildClayWork", {});
		const ClayWork* w = NextClayWork();
		if (!w || !CanAfford(w->Cost)) return false;
		Pay(w->Cost);
		Clay.Works.insert(w->Id);
		return true;
	}

	void Game::TickClay(float dt)
	{
		if (!Clay.Built) return;
		if (Clay.Cooling > 0.0f) Clay.Cooling = std::max(0.0f, Clay.Cooling - dt);
		if (Clay.Burning <= 0) return;
		Clay.Left -= dt;
		if (Clay.Left > 0.0f) return;
		Clay.Ready = Clay.Burning;
		Clay.Burning = 0;
		Clay.Left = 0.0f;
		Clay.Cooling = Clay.ByBot ? 0.0f : Data->Clay.DrawSeconds;
	}

	int Game::PotterJobNow() const
	{
		if (!Clay.Built) return -1;
		// (the batch the player lit waits for him while it is the moment to open it)
		if (Clay.Ready > 0 && Clay.Cooling <= 0.0f) return kTake;
		if (Clay.Loaded >= KilnMost() && KilnLights(true)) return kLight;
		return Clay.Loaded < KilnMost() ? kDig : -1;
	}

	int Game::ClayNode() const
	{
		for (size_t i = 0; i < Nodes.size(); ++i) if (Nodes[i].Element == Data->Clay.Node && ZoneOpen(Nodes[i].Zone) && GateOpen(Nodes[i].Rule->After)) return static_cast<int>(i);
		return -1;
	}

	int Game::PotterLoad(const HandStats& s) const { return std::max(1, Data->Hand.StonesPerLoad * s.BotCarry); }

	void Game::DecidePotter(Bot& b)
	{
		const int job = PotterJobNow(), pit = ClayNode();
		if (job < 0 || (job == kDig && pit < 0)) return;
		if (SetRoute(b, job == kDig ? Nodes[static_cast<size_t>(pit)].At : Data->Clay.Front)) { b.Target = job; b.Task = BotTask::ToWork; }
	}

	void Game::WorkPotter(Bot& b, float dt, const HandStats& s)
	{
		const Hands& h = Data->Hand;
		const int job = b.Target, pit = ClayNode();
		const auto done = [&] { b.Target = -1; b.Timer = b.Work = 0.0f; b.Task = BotTask::Idle; };
		if (job == kDig && pit >= 0)
		{
			NodeInstance& n = Nodes[static_cast<size_t>(pit)];
			const int most = PotterLoad(s);
			b.Timer += dt;
			while (b.Timer >= h.BotInterval && b.Load() < most)
			{
				b.Timer -= h.BotInterval;
				b.Work += h.BotDamage * s.BotGather;
				n.Shake = 0.2f;
				while (b.Work >= n.Rule->Health && b.Load() < most)
				{
					b.Work -= n.Rule->Health;
					for (const auto& [res, count] : n.Rule->Yield) b.Cargo[res] += YieldOf(n, count);
				}
			}
			if (b.Load() >= most) { b.Target = -1; b.Work = 0.0f; ChooseDrop(b); }
			return;
		}
		if (job == kLight) LightKiln(true);
		if (job == kTake && Clay.Ready > 0 && Clay.Cooling <= 0.0f)
		{
			const int n = Clay.Ready;   // (all of it, on its back)
			Clay.Ready = 0;
			Clay.Tiles += n;
			Clay.BotTiles += n;
			const int keep = std::clamp(TilesKept() - Count(Data->Clay.Output), 0, n);
			Stock[Data->Clay.Output] += keep;
			if (keep == n) { done(); return; }
			b.Cargo[Data->Clay.Output] += n - keep;
			b.Target = -1;
			b.Timer = 0.0f;
			ChooseDrop(b);
			return;
		}
		done();
	}
}
