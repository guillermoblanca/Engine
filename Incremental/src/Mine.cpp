#include "Game.h"
#include "MineShape.h"
#include <algorithm>
#include <cmath>

// The mine's rules (mine.json; Game.h MineState): the veins one picks, the train on its line (ridden, or alone), the miners that fill the
// stops, the tip that sells and the works bought. The rules of Game that the mine adds, apart from Game.cpp; Start and Tick call them.
namespace GB::Incremental
{
	namespace
	{
		int Pieces(const std::map<std::string, int>& load) { int n = 0; for (const auto& [res, k] : load) n += k; return n; }
	}

	void Game::StartMine()
	{
		Mine = MineState{};
		const MineDef& d = Data->Mine;
		if (d.Empty()) return;
		Mine.Health.reserve(d.Veins.size());
		for (const MineDef::Vein& v : d.Veins) Mine.Health.push_back(d.Ores.at(v.Resource).Health);
		Mine.Shake.assign(d.Veins.size(), 0.0f);
		Mine.Piles.resize(d.Stops.size());
		MineLine line;
		line.Set(d.Track);
		Mine.LineEnd = line.Length() - 0.8f;
		if (MineLine way; !d.Way.empty()) { way.Set(d.Way); Mine.LineWay = way.Length() - 1.4f; }
		Mine.LineClosed = line.Nearest(d.Barriers.front().At) - 1.6f;
		Mine.Train.S = std::min(d.TipS + 4.2f, Mine.LineClosed);
	}

	bool Game::MineOpen() const { return Data && !Data->Mine.Empty() && GateOpen(Data->Mine.After); }

	int Game::MineLevel(const std::string& work) const
	{
		const auto it = Mine.Works.find(work);
		return it == Mine.Works.end() ? 0 : it->second;
	}

	bool Game::MineWorkOpen(const std::string& work) const
	{
		const MineDef::Work* w = Data->Mine.FindWork(work);
		return w && MineOpen() && (w->After.empty() || MineLevel(w->After) > 0);
	}

	int Game::MineWorkMost(const std::string& work) const
	{
		const MineDef::Work* w = Data->Mine.FindWork(work);
		if (!w) return 0;
		if (work != "miner") return w->Levels;
		int open = 0;   // a miner for each vein one can reach, where there is light
		for (size_t i = 0; i < Data->Mine.Veins.size(); ++i) open += VeinOpen(static_cast<int>(i)) && MineLit(Data->Mine.Veins[i].Section);
		return std::min(w->Levels, open);
	}

	double Game::MineWorkCost(const std::string& work) const
	{
		const MineDef::Work* w = Data->Mine.FindWork(work);
		return w && MineLevel(work) < w->Levels ? std::round(w->Cost * std::pow(w->Growth, MineLevel(work)) * (work == "miner" || work == "haul" ? TradeFactor("") : 1.0)) : -1.0;
	}

	bool Game::CanBuyMineWork(const std::string& work) const
	{
		const double cost = MineWorkCost(work);
		return MineWorkOpen(work) && cost >= 0.0 && MineLevel(work) < MineWorkMost(work) && static_cast<double>(Count("coin")) >= cost;
	}

	bool Game::BuyMineWork(const std::string& work)
	{
		const Ordered said(*this, "buyMineWork", { work });
		if (!CanBuyMineWork(work)) return false;
		Stock["coin"] -= static_cast<int>(MineWorkCost(work));
		++Mine.Works[work];
		HireMiners();
		return true;
	}

	void Game::HireMiners()
	{
		// each on the first open vein without one: the dearest ores last, as the veins are listed
		const float battery = Stats().BotBattery;
		while (static_cast<int>(Mine.Miners.size()) < MineLevel("miner"))
		{
			int vein = -1;
			for (size_t i = 0; i < Data->Mine.Veins.size() && vein < 0; ++i)
				if (VeinOpen(static_cast<int>(i)) && MineLit(Data->Mine.Veins[i].Section) && std::none_of(Mine.Miners.begin(), Mine.Miners.end(), [&](const MineState::Miner& m) { return m.Vein == static_cast<int>(i); })) vein = static_cast<int>(i);
			if (vein < 0) return;
			Mine.Miners.push_back({ vein, 0.0f, battery, 0.0f });
		}
	}

	bool Game::VeinOpen(int vein) const
	{
		if (vein < 0 || vein >= static_cast<int>(Data->Mine.Veins.size())) return false;
		const std::string& after = Data->Mine.Veins[static_cast<size_t>(vein)].After;
		return MineOpen() && (after.empty() || MineHas(after));
	}

	bool Game::MineLit(int section) const
	{
		return section < 0 || (section < static_cast<int>(Data->Mine.Sections.size()) && Mine.Restored.count(Data->Mine.Sections[static_cast<size_t>(section)].Id) > 0);
	}

	bool Game::MineHas(const std::string& id) const { return MineLevel(id) > 0 || Mine.Restored.count(id) > 0; }

	bool Game::SectionOpen(int section) const
	{
		if (section < 0 || section >= static_cast<int>(Data->Mine.Sections.size()) || !MineOpen()) return false;
		const std::string& after = Data->Mine.Sections[static_cast<size_t>(section)].After;
		return after.empty() || MineHas(after);
	}

	bool Game::CanRestore(int section) const
	{
		return SectionOpen(section) && !MineLit(section) && static_cast<double>(Count("coin")) >= Data->Mine.Sections[static_cast<size_t>(section)].Cost;
	}

	bool Game::Restore(int section)
	{
		const Ordered said(*this, "restore", { section });
		if (!CanRestore(section)) return false;
		const MineDef::Section& s = Data->Mine.Sections[static_cast<size_t>(section)];
		Stock["coin"] -= static_cast<int>(s.Cost);
		Mine.Restored.insert(s.Id);
		HireMiners();
		return true;
	}

	MineOpenings Game::MineOpenNow() const
	{
		MineOpenings o;
		for (const MineDef::Barrier& b : Data->Mine.Barriers) o.Barriers.push_back(MineHas(b.Until));
		for (size_t i = 0; i < Data->Mine.Sections.size(); ++i) o.Sections.push_back(MineLit(static_cast<int>(i)));
		o.Box = !Data->Mine.Box.Element.empty() && StallOpen(Data->Mine.Box.Element);
		return o;
	}

	bool Game::VeinFull(int vein) const
	{
		const MineDef::Vein& v = Data->Mine.Veins[static_cast<size_t>(vein)];
		return Room(v.Resource) < Data->Mine.Ores.at(v.Resource).Yield;
	}

	StrikeResult Game::StrikeVein(int vein, float critRoll, float multiplier, const LuckRolls& luck)
	{
		const Ordered said(*this, "strikeVein", { vein, critRoll, multiplier, luck.Fortune, luck.Golden, luck.Weak });
		StrikeResult r;
		if (!VeinOpen(vein) || VeinFull(vein)) return r;
		const std::string& res = Data->Mine.Veins[static_cast<size_t>(vein)].Resource;
		const MineDef::Ore& ore = Data->Mine.Ores.at(res);
		const HandStats s = Stats();
		r.Struck = true;
		NoteCrack(true, vein);
		r.Crit = luck.Weak || critRoll < s.Crit;
		r.Fortune = luck.Fortune < s.Fortune;
		r.Damage = s.On("metal") * (r.Crit ? s.CritPower : 1.0f) * multiplier * (r.Fortune ? Data->Hand.FortuneMultiplier : 1.0f);
		++TotalStrikes;
		float& health = Mine.Health[static_cast<size_t>(vein)];
		Mine.Shake[static_cast<size_t>(vein)] = 0.25f;
		health -= r.Damage;
		if (health > 1e-4f) return r;
		// as a rock's: one yield more for each whole health the strike did beyond, while it fits in the arms
		r.Finished = true;
		int got = 0, times = 0;
		do { got += ore.Yield; ++times; health += ore.Health; } while (health <= 1e-4f && Room(res) >= got + ore.Yield);
		health = ore.Health;
		r.Overflow = times - 1;
		Me().Carried[res] += got;
		r.Gained[res] += got;
		Mine.Mined += got;
		if (luck.Golden < s.Golden)
		{
			r.Golden = true;
			const int coins = static_cast<int>(std::lround(static_cast<double>(got * ore.Price) * (Data->Hand.GoldenMultiplier - 1.0f)));
			Earn(coins, true);
			r.Gained["coin"] += coins;
		}
		return r;
	}

	int Game::OreCarried() const
	{
		int n = 0;
		for (const auto& [res, k] : Me().Carried) if (Data->Mine.Ores.count(res)) n += k;
		return n;
	}

	int Game::TrainWagons() const { return 1 + MineLevel("wagon"); }
	int Game::TrainCapacity() const { return Data->Mine.WagonCapacity * TrainWagons(); }
	int Game::TrainLoad() const { return Pieces(Mine.Train.Load); }
	int Game::PileCount(int stop) const { return Pieces(Mine.Piles[static_cast<size_t>(stop)]); }

	float Game::TrainMost() const
	{
		const float end = Mine.Train.Route == 1 ? Mine.LineWay : MineLevel("shoring") > 0 ? Mine.LineEnd : Mine.LineClosed;
		return end - Data->Mine.WagonLength * static_cast<float>(TrainWagons() - 1);
	}

	bool Game::WayOpen() const { return !Data->Mine.Way.empty() && MineLit(Data->Mine.Switch.Section); }

	bool Game::CanSwitch() const
	{
		// (the last wagon may stand a step past the points: there the two ways are still a hand apart)
		return Mine.Train.S + Data->Mine.WagonLength * static_cast<float>(TrainWagons() - 1) <= Data->Mine.Switch.S + 0.8f;
	}

	bool Game::SetRoute(int route)
	{
		const Ordered said(*this, "setRoute", { route });
		if (route == Mine.Train.Route) return true;
		if (route < 0 || route > 1 || (route == 1 && !WayOpen()) || !CanSwitch()) return false;
		Mine.Train.Route = route;
		return true;
	}

	bool Game::BellOpen(int bell) const
	{
		const MineDef::Bell& b = Data->Mine.Bells[static_cast<size_t>(bell)];
		return MineOpen() && MineLit(b.Section) && (b.After.empty() || MineLevel(b.After) > 0);
	}

	bool Game::RingBell(int bell)
	{
		const Ordered said(*this, "ringBell", { bell });
		MineState::TrainState& t = Mine.Train;
		const float s = Data->Mine.Bells[static_cast<size_t>(bell)].S;
		if (t.Aboard || !BellOpen(bell) || (t.Route == 0 && std::abs(t.S - s) < 0.5f)) return false;
		t.Called = s;
		return true;
	}

	int Game::LoadTrain()
	{
		const Ordered said(*this, "loadTrain", {});
		int put = 0;
		for (auto it = Me().Carried.begin(); it != Me().Carried.end();)
		{
			const int n = Data->Mine.Ores.count(it->first) ? std::min(it->second, TrainCapacity() - TrainLoad()) : 0;
			if (n > 0) { Mine.Train.Load[it->first] += n; it->second -= n; put += n; }
			it = it->second <= 0 ? Me().Carried.erase(it) : std::next(it);
		}
		return put;
	}

	int Game::TakeFromPile(int stop)
	{
		const Ordered said(*this, "takeFromPile", { stop });
		int took = 0;
		std::map<std::string, int>& pile = Mine.Piles[static_cast<size_t>(stop)];
		for (auto it = pile.begin(); it != pile.end();)
		{
			const int n = std::min(it->second, Room(it->first));
			if (n > 0) { Me().Carried[it->first] += n; it->second -= n; took += n; }
			it = it->second <= 0 ? pile.erase(it) : std::next(it);
		}
		return took;
	}

	int Game::SellOre(std::map<std::string, int>& load, bool byYou)
	{
		double coins = Mine.Fraction;
		int n = 0;
		std::string most;
		int mostOf = 0;
		for (const auto& [res, k] : load)
		{
			if (!Data->Mine.Ores.count(res)) continue;
			coins += ArrivalValue(res) * k;
			n += k;
			if (k > mostOf) { mostOf = k; most = res; }
		}
		if (n == 0) return 0;
		for (auto it = load.begin(); it != load.end();) it = Data->Mine.Ores.count(it->first) ? load.erase(it) : std::next(it);
		const long long whole = static_cast<long long>(std::floor(coins));
		Mine.Fraction = coins - static_cast<double>(whole);
		Earn(whole, byYou);
		if (!byYou) AddBotShare(static_cast<double>(whole));
		Mine.Sold += n;
		Mine.Coins += whole;
		++Mine.Tips;
		Mine.LastTip = { most, n, static_cast<int>(whole), 0, 0 };
		return static_cast<int>(whole);
	}

	int Game::TipArms()
	{
		const Ordered said(*this, "tipArms", {});
		return SellOre(Me().Carried, true);
	}

	void Game::Board(bool on)
	{
		const Ordered said(*this, "board", { on });
		if (Mine.Train.Aboard && Mine.Train.Rider != Acting) return;   // somebody else drives it
		Mine.Train.Rider = Acting;
		Mine.Train.Aboard = on && MineOpen();
		Mine.Train.Throttle = 0.0f;
		Mine.Train.Idle = 0.0f;
		Mine.Train.Called = -1.0f;
		if (on) Mine.Train.Yours = true;
	}

	void Game::Drive(float throttle)
	{
		if (!Riding() || throttle == Mine.Train.Throttle) return;
		const Ordered said(*this, "drive", { throttle });
		Mine.Train.Throttle = throttle;
	}

	void Game::TickMine(float dt, const HandStats& stats)
	{
		if (!MineOpen()) return;
		const MineDef& d = Data->Mine;
		for (float& s : Mine.Shake) s = std::max(0.0f, s - dt);

		// the miners: each a yield of its vein every so many seconds into its stop's pile, while it has room; on its battery, then charging there
		const float seconds = d.MinerSeconds / (1.0f + d.MinerDrill * static_cast<float>(MineLevel("drill"))) / Whistled(stats).BotGather * stats.BotGather / TradeSpeed();
		for (MineState::Miner& m : Mine.Miners)
		{
			if (m.Charge > 0.0f)
			{
				m.Charge -= dt;
				if (m.Charge <= 0.0f) { m.Charge = 0.0f; m.Battery = stats.BotBattery; }
				continue;
			}
			const MineDef::Vein& v = d.Veins[static_cast<size_t>(m.Vein)];
			const MineDef::Ore& ore = d.Ores.at(v.Resource);
			const MineDef::Stop& stop = d.Stops[static_cast<size_t>(v.Stop)];
			m.Waiting = PileCount(v.Stop) + ore.Yield > stop.Capacity;
			if (m.Waiting) continue;   // (nobody takes the ore away: it stands, and saves its battery)
			m.Battery -= dt;
			m.Work += dt;
			while (m.Work >= seconds)
			{
				m.Work -= seconds;
				if (PileCount(v.Stop) + ore.Yield > stop.Capacity) { m.Work = 0.0f; break; }
				Mine.Piles[static_cast<size_t>(v.Stop)][v.Resource] += ore.Yield;
				Mine.ByMiners += ore.Yield;
			}
			if (m.Battery <= 0.0f) m.Charge = std::max(0.1f, stats.BotRecharge);
		}

		// the train
		MineState::TrainState& t = Mine.Train;
		const float most = TrainMost();
		float want = 0.0f;       // the speed it goes for
		bool hold = false;       // the brake
		if (t.Aboard)
		{
			want = t.Throttle * d.WagonSpeed;
			hold = t.Throttle * t.V < 0.0f;
			t.Idle = 0.0f;
		}
		else
		{
			t.Idle += dt;
			hold = true;
			// goes for a place of the line, slowing down before it; true: there
			const auto go = [&](float goal)
			{
				const float left = goal - t.S;
				if (std::abs(left) < 0.12f) { t.S = goal; t.V = 0.0f; }
				else want = (left > 0.0f ? 1.0f : -1.0f) * std::min(d.HaulSpeed, std::sqrt(1.6f * d.WagonAccel * std::abs(left)) + 0.05f);
				hold = std::abs(want) < std::abs(t.V);
				return std::abs(left) < 0.5f;
			};
			const bool back = t.Route == 1 && (t.Called >= 0.0f || (MineLevel("haul") > 0 && t.Idle > (t.Yours ? 6.0f : 0.0f)));
			if (back)   // alone it comes out of the side gallery, and the points are thrown behind it
			{
				go(d.TipS);
				if (CanSwitch() && TrainLoad() == 0) t.Route = 0;
			}
			else if (t.Called >= 0.0f)
			{
				if (go(std::min(t.Called, most))) { if (std::abs(t.V) < 0.05f) t.Called = -1.0f; }
				t.Idle = -9.0f;   // (come, it waits a while for who called it)
				t.Yours = true;
			}
			else if (MineLevel("haul") > 0 && t.Idle > (t.Yours ? 6.0f : 0.0f))
			{
				// alone: to the stop with most ore waiting, there until it is full or it has waited, then to the tip
				t.Yours = false;
				int stop = -1;
				for (size_t i = 0; i < d.Stops.size(); ++i)
					if (d.Stops[i].S <= most + 0.1f && PileCount(static_cast<int>(i)) > (stop < 0 ? 0 : PileCount(stop))) stop = static_cast<int>(i);
				if (!t.ToTip && TrainLoad() >= TrainCapacity()) t.ToTip = true;
				if (!t.ToTip && TrainLoad() > 0 && t.Waited > d.HaulWait) t.ToTip = true;
				if (t.ToTip && TrainLoad() == 0) { t.ToTip = false; t.Waited = 0.0f; }
				float goal = t.S;
				if (t.ToTip) goal = d.TipS;
				else if (stop >= 0) goal = std::min(d.Stops[static_cast<size_t>(stop)].S, most);
				if (go(goal) && !t.ToTip) t.Waited += dt;
			}
			if (Mine.InWay) { want = 0.0f; hold = true; }
		}
		const float rate = hold ? d.WagonBrake : std::abs(want) > 0.01f ? d.WagonAccel : d.WagonDrag;
		const float was = t.V;
		t.V += std::clamp(want - t.V, -rate * dt, rate * dt);
		t.Braking = hold && std::abs(was) > 2.5f && std::abs(t.V) < std::abs(was);
		t.Push = dt > 0.0f ? (t.V - was) / dt : 0.0f;
		t.S += t.V * dt;
		t.Bump = false;
		if (t.S < d.TipS) { t.Bump = t.V < -1.5f; t.S = d.TipS; t.V = std::max(t.V, 0.0f); }
		if (t.S > most) { t.Bump = t.V > 1.5f; t.S = most; t.V = std::min(t.V, 0.0f); }

		const bool rest = std::abs(t.V) < 0.6f;
		// at rest by a stop: its ore runs down into the wagons
		t.Filling = false;
		if (rest)
			for (size_t i = 0; i < d.Stops.size(); ++i)
			{
				const float s = d.Stops[i].S, back = t.S + d.WagonLength * static_cast<float>(TrainWagons() - 1);
				if (s < t.S - 3.0f || s > back + 3.0f) continue;
				std::map<std::string, int>& pile = Mine.Piles[i];
				if (pile.empty() || TrainLoad() >= TrainCapacity()) { t.Pour = 0.0f; continue; }
				t.Filling = true;
				t.Pour += 40.0f * dt;
				while (t.Pour >= 1.0f && !pile.empty() && TrainLoad() < TrainCapacity())
				{
					t.Pour -= 1.0f;
					auto it = pile.begin();
					for (auto k = pile.begin(); k != pile.end(); ++k) if (d.Ores.at(k->first).Price > d.Ores.at(it->first).Price) it = k;   // the dearest first
					++t.Load[it->first];
					if (--it->second <= 0) pile.erase(it);
				}
			}
		// at rest at the tip: it is turned over and sold
		if (rest && t.S < d.TipS + 0.9f && TrainLoad() > 0 && !t.Filling)
		{
			t.Tipping += dt;
			if (t.Tipping >= 0.9f) { SellOre(t.Load, t.Yours); t.Tipping = 0.0f; t.Waited = 0.0f; }
		}
		else t.Tipping = 0.0f;
	}
}
