#include "Game.h"
#include <algorithm>
#include <cmath>

namespace GB::Incremental
{
	const char* NodeStateName(NodeState s)
	{
		switch (s)
		{
		case NodeState::Standing: return "standing";
		case NodeState::Falling: return "falling";
		case NodeState::Fallen: return "fallen";
		case NodeState::Stump: return "stump";
		case NodeState::Sprout: return "sprout";
		case NodeState::Young: return "young";
		}
		return "?";
	}

	void Game::Start(const Content& content, const std::vector<Placement>& placements)
	{
		*this = Game{};
		Data = &content;
		for (const Placement& p : placements)
		{
			if (const NodeRule* rule = content.Hand.FindNode(p.Element))
			{
				NodeInstance n;
				n.Rule = rule;
				n.Element = p.Element;
				n.Zone = p.Zone;
				n.At = { p.X, p.Z };
				n.Yaw = p.Yaw;
				n.Scale = p.Scale;
				n.Health = rule->Health;
				Nodes.push_back(std::move(n));
				continue;
			}
			for (const Goal& g : content.Econ.Goals)
				if (g.Unlocks == p.Element)
				{
					SiteInstance s;
					s.Target = &g;
					s.Def = content.FindElement(p.Element);
					s.At = { p.X, p.Z };
					s.Yaw = p.Yaw;
					Sites.push_back(s);
				}
		}
		// the sites in the goals' order: the current goal is the first one not built
		std::stable_sort(Sites.begin(), Sites.end(), [&](const SiteInstance& a, const SiteInstance& b) { return a.Target < b.Target; });
	}

	HandStats Game::StatsWith(const std::string& perk, int extra) const
	{
		const Hands& h = Data->Hand;
		std::map<std::string, float> sum;
		for (const Perk& p : h.Perks)
		{
			const auto it = PerkLevel.find(p.Id);
			const int level = (it == PerkLevel.end() ? 0 : it->second) + (p.Id == perk ? extra : 0);
			for (const auto& [stat, v] : p.Effects) sum[stat] += v * static_cast<float>(level);
		}
		HandStats s;
		s.Damage = HeldTool().Damage * std::max(0.1f, 1.0f + sum["damage"]);
		s.Interval = h.HitSeconds / std::max(0.2f, 1.0f + sum["speed"]);
		s.Crit = std::clamp(sum["crit"], 0.0f, h.CritCap);
		s.Seed = std::max(0.0f, sum["seed"]);
		const auto carry = [&](const char* r, int fallback) { const auto it = Data->Econ.Carry.find(r); return it == Data->Econ.Carry.end() ? fallback : it->second; };
		s.CarryLog = carry("log", 1) + static_cast<int>(std::lround(sum["carryLog"]));
		s.CarryPlank = carry("plank", 5) + static_cast<int>(std::lround(sum["carryPlank"]));
		s.Walk = h.WalkSpeed * std::max(0.2f, 1.0f + sum["walk"]);
		s.Run = h.RunSpeed * std::max(0.2f, 1.0f + sum["walk"]);
		s.Carry = h.CarrySpeed * std::max(0.2f, 1.0f + sum["carry"]);
		s.Grow = std::max(0.2f, 1.0f + sum["grow"]);
		s.Sale = std::max(0.2f, 1.0f + sum["sale"]);
		s.Haul = sum["haul"] > 0.0f ? h.AutoHaulSeconds / sum["haul"] : 0.0f;
		s.AutoPlant = sum["autoPlant"] >= 1.0f;
		return s;
	}

	int Game::StrikesFor(float health, const HandStats& s) const
	{
		if (health <= 0.0f) return 0;
		// a small tolerance: 30 / 10 is 3 strikes, not 4 from rounding
		return std::max(1, static_cast<int>(std::ceil(health / s.Damage - 1e-4f)));
	}

	int Game::StrikesToFell(const std::string& element, const HandStats& s) const
	{
		const NodeRule* r = Data->Hand.FindNode(element);
		return r ? StrikesFor(r->Health, s) : 0;
	}

	bool Game::CanStrike(int node) const
	{
		return node >= 0 && node < static_cast<int>(Nodes.size()) && Nodes[static_cast<size_t>(node)].State == NodeState::Standing;
	}

	StrikeResult Game::Strike(int node, float critRoll, float seedRoll)
	{
		StrikeResult r;
		if (!CanStrike(node)) return r;
		NodeInstance& n = Nodes[static_cast<size_t>(node)];
		const HandStats s = Stats();
		r.Struck = true;
		r.Crit = critRoll < s.Crit;
		r.Damage = s.Damage * (r.Crit ? Data->Hand.CritMultiplier : 1.0f);
		++TotalStrikes;
		n.Shake = 0.25f;
		n.Health -= r.Damage;
		if (n.Health > 1e-4f) return r;

		r.Finished = true;
		for (const auto& [res, count] : n.Rule->Yield)
		{
			if (n.Rule->Plant && res == Data->Hand.CutResource) { n.Lying += count; continue; }   // the logs lie where it fell
			r.Gained[res] += count;
		}
		if (n.Rule->Plant)
		{
			// sistema-golpes.md 3, Semilla agradecida: one more seed with that chance (certain from 1)
			const float extra = s.Seed;
			const int extraSeeds = static_cast<int>(std::floor(extra)) + (seedRoll < extra - std::floor(extra) ? 1 : 0);
			if (extraSeeds > 0 && n.Rule->Yield.count("seed")) r.Gained["seed"] += extraSeeds;
			n.State = Data->Hand.FallSeconds > 0.0f ? NodeState::Falling : NodeState::Fallen;
			n.Timer = Data->Hand.FallSeconds;
			n.Health = 0.0f;
		}
		else
			n.Health = n.Rule->Health;   // a vein: it keeps giving
		for (const auto& [res, count] : r.Gained) Stock[res] += count;
		return r;
	}

	bool Game::CanCut(int site) const
	{
		if (site < 0 || site >= static_cast<int>(Sites.size())) return false;
		const SiteInstance& st = Sites[static_cast<size_t>(site)];
		if (!st.Built || !Data->Hand.PlanksPerHit.count(st.Def->Id)) return false;
		return OnBench > 0 || CarriedLogs > 0 || Count(Data->Hand.CutResource) > 0;
	}

	StrikeResult Game::Cut(int site, float critRoll)
	{
		StrikeResult r;
		if (!CanCut(site)) return r;
		const Hands& h = Data->Hand;
		if (OnBench <= 0)
		{
			// a log onto the bench: the one in the arms first
			if (CarriedLogs > 0) --CarriedLogs;
			else --Stock[h.CutResource];
			OnBench = h.PlanksPerLog;
		}
		const HandStats s = Stats();
		r.Struck = true;
		r.Crit = critRoll < s.Crit;
		const int per = h.PlanksPerHit.at(Sites[static_cast<size_t>(site)].Def->Id) * (r.Crit ? static_cast<int>(std::lround(h.CritMultiplier)) : 1);
		const int planks = std::min(per, OnBench);
		OnBench -= planks;
		r.Damage = static_cast<float>(planks);
		r.Finished = OnBench == 0;
		r.Gained[h.CutOutput] = planks;
		Stock[h.CutOutput] += planks;
		++TotalStrikes;
		return r;
	}

	bool Game::CanPickUp(int node) const
	{
		if (node < 0 || node >= static_cast<int>(Nodes.size())) return false;
		const NodeInstance& n = Nodes[static_cast<size_t>(node)];
		return n.State == NodeState::Fallen && n.Lying > 0 && CarriedLogs < Stats().CarryLog;
	}

	int Game::PickUp(int node)
	{
		if (!CanPickUp(node)) return 0;
		NodeInstance& n = Nodes[static_cast<size_t>(node)];
		const int take = std::min(n.Lying, Stats().CarryLog - CarriedLogs);
		n.Lying -= take;
		CarriedLogs += take;
		if (n.Lying == 0) ToStump(node);
		return take;
	}

	int Game::Drop()
	{
		const int n = CarriedLogs;
		Stock[Data->Hand.CutResource] += n;
		CarriedLogs = 0;
		return n;
	}

	bool Game::CanDeliver(int site) const
	{
		if (site != CurrentSiteIndex() || site < 0) return false;
		const SiteInstance& st = Sites[static_cast<size_t>(site)];
		const std::string& res = st.Target->Resource;
		return Count(res) + (res == Data->Hand.CutResource ? CarriedLogs : 0) > 0;
	}

	int Game::Deliver(int site)
	{
		if (!CanDeliver(site)) return 0;
		SiteInstance& st = Sites[static_cast<size_t>(site)];
		const std::string& res = st.Target->Resource;
		int need = st.Target->Amount - st.Delivered, given = 0;
		if (res == Data->Hand.CutResource)
		{
			const int a = std::min(need, CarriedLogs);
			CarriedLogs -= a;
			need -= a;
			given += a;
		}
		const int b = std::min(need, Count(res));
		Stock[res] -= b;
		given += b;
		st.Delivered += given;
		if (st.Delivered >= st.Target->Amount) st.Built = true;
		return given;
	}

	bool Game::CanPlant(int node) const
	{
		if (node < 0 || node >= static_cast<int>(Nodes.size())) return false;
		const NodeInstance& n = Nodes[static_cast<size_t>(node)];
		return n.State == NodeState::Stump && n.Rule->Plant && Count("seed") >= Data->Hand.PlantSeed;
	}

	bool Game::Plant(int node)
	{
		if (!CanPlant(node)) return false;
		NodeInstance& n = Nodes[static_cast<size_t>(node)];
		Stock["seed"] -= Data->Hand.PlantSeed;
		n.State = NodeState::Sprout;
		n.Timer = 0.0f;
		return true;
	}

	bool Game::CanCraft(const std::string& tool, int site) const
	{
		const Tool* t = Data->Hand.FindTool(tool);
		if (!t || t->CraftAt.empty() || site < 0 || site >= static_cast<int>(Sites.size())) return false;
		const SiteInstance& st = Sites[static_cast<size_t>(site)];
		if (!st.Built || st.Def->Id != t->CraftAt || t->Damage <= HeldTool().Damage) return false;
		if (!t->After.empty() && !Built(t->After)) return false;
		for (const auto& [res, n] : t->CraftCost)
			if (Count(res) < n) return false;
		return true;
	}

	bool Game::Craft(const std::string& tool, int site)
	{
		if (!CanCraft(tool, site)) return false;
		for (const auto& [res, n] : Data->Hand.FindTool(tool)->CraftCost) Stock[res] -= n;
		ToolId = tool;
		return true;
	}

	std::string Game::CraftableAt(int site) const
	{
		for (const Tool& t : Data->Hand.Tools)
			if (CanCraft(t.Id, site)) return t.Id;
		return "";
	}

	bool Game::CanSell() const { return SaleCoins() > 0; }

	int Game::SaleCoins() const
	{
		const Economy& ec = Data->Econ;
		const auto price = [&](const std::string& r) { const auto it = ec.SalePrices.find(r); return it == ec.SalePrices.end() ? 0 : it->second; };
		// Buen trato: the box pays more (rounded to the nearest coin)
		const float sale = Stats().Sale;
		if (CarriedLogs > 0) return static_cast<int>(std::lround(static_cast<float>(CarriedLogs * price(Data->Hand.CutResource)) * sale));
		return static_cast<int>(std::lround(static_cast<float>(std::min(ec.SalePlanks, Count(Data->Hand.CutOutput)) * price(Data->Hand.CutOutput)) * sale));
	}

	std::map<std::string, int> Game::Sell()
	{
		std::map<std::string, int> sold;
		const int coins = SaleCoins();
		if (coins <= 0) return sold;
		if (CarriedLogs > 0)
		{
			sold[Data->Hand.CutResource] = CarriedLogs;
			CarriedLogs = 0;
		}
		else
		{
			const int n = std::min(Data->Econ.SalePlanks, Count(Data->Hand.CutOutput));
			sold[Data->Hand.CutOutput] = n;
			Stock[Data->Hand.CutOutput] -= n;
		}
		Stock["coin"] += coins;
		CoinsEarned += coins;
		return sold;
	}

	bool Game::Built(const std::string& goal) const
	{
		for (const SiteInstance& s : Sites)
			if (s.Target->Id == goal) return s.Built;
		return false;
	}

	PerkOffer Game::Offer(const std::string& perk) const
	{
		PerkOffer o;
		const Hands& h = Data->Hand;
		o.Def = h.FindPerk(perk);
		if (!o.Def) return o;
		const auto it = PerkLevel.find(perk);
		o.Level = it == PerkLevel.end() ? 0 : it->second;
		o.Maxed = o.Level >= o.Def->Levels;
		if (!o.Def->Requires.empty())
		{
			const auto parent = PerkLevel.find(o.Def->Requires);
			o.Locked = (parent == PerkLevel.end() ? 0 : parent->second) < o.Def->RequiresLevel;
		}
		const float trade = Trade.empty() ? 1.0f : Trade == o.Def->Branch ? h.TradeOwn : h.TradeOther;
		o.Cost = static_cast<int>(std::lround(static_cast<double>(o.Def->Cost) * std::pow(static_cast<double>(h.PerkCostGrowth), o.Level) * trade));
		o.Affordable = !o.Maxed && !o.Locked && Count(o.Def->Resource) >= o.Cost;
		return o;
	}

	bool Game::Buy(const std::string& perk)
	{
		const PerkOffer o = Offer(perk);
		if (!o.Def || !o.Affordable) return false;
		Stock[o.Def->Resource] -= o.Cost;
		++PerkLevel[perk];
		if (Trade.empty()) Trade = o.Def->Branch;
		return true;
	}

	void Game::Tick(float dt)
	{
		Clock += dt;
		const Hands& h = Data->Hand;
		const HandStats stats = Stats();
		const float grow = dt * stats.Grow;   // Mano verde
		for (size_t i = 0; i < Nodes.size(); ++i)
		{
			NodeInstance& n = Nodes[i];
			n.Shake = std::max(0.0f, n.Shake - dt);
			switch (n.State)
			{
			case NodeState::Falling:
				n.Timer -= dt;
				if (n.Timer <= 0.0f)
				{
					n.State = n.Lying > 0 ? NodeState::Fallen : NodeState::Stump;
					n.Timer = stats.Haul;   // Troncos rodando: the time the logs take to reach the pile alone
					if (n.State == NodeState::Stump) ToStump(static_cast<int>(i));
				}
				break;
			case NodeState::Fallen:
				if (stats.Haul > 0.0f && n.Lying > 0)
				{
					n.Timer -= dt;
					if (n.Timer <= 0.0f)
					{
						Stock[h.CutResource] += n.Lying;
						AutoHauled += n.Lying;
						n.Lying = 0;
						ToStump(static_cast<int>(i));
					}
				}
				break;
			case NodeState::Sprout:
				n.Timer += grow;
				if (n.Timer >= h.SproutSeconds) { n.State = NodeState::Young; n.Timer = 0.0f; }
				break;
			case NodeState::Young:
				n.Timer += grow;
				if (n.Timer >= h.YoungSeconds)
				{
					n.State = NodeState::Standing;
					n.Timer = 0.0f;
					n.Health = n.Rule->Health;
					n.Scale = h.PlantScale;
				}
				break;
			default:
				break;
			}
		}
	}

	void Game::ToStump(int node)
	{
		NodeInstance& n = Nodes[static_cast<size_t>(node)];
		n.State = NodeState::Stump;
		n.Timer = 0.0f;
		if (Stats().AutoPlant && Plant(node)) ++AutoPlanted;   // Siembra al caer
	}

	int Game::CurrentSiteIndex() const
	{
		for (size_t i = 0; i < Sites.size(); ++i)
			if (!Sites[i].Built) return static_cast<int>(i);
		return -1;
	}

	const SiteInstance* Game::CurrentSite() const
	{
		const int i = CurrentSiteIndex();
		return i < 0 ? nullptr : &Sites[static_cast<size_t>(i)];
	}

	bool Game::GoalsDone(size_t count) const
	{
		for (size_t i = 0; i < Sites.size() && i < count; ++i)
			if (!Sites[i].Built) return false;
		return Sites.size() >= count;
	}

	const Tool& Game::HeldTool() const
	{
		static const Tool bare{ "hands", "", "", "", 3.0f, {} };
		const Tool* t = Data ? Data->Hand.FindTool(ToolId) : nullptr;
		return t ? *t : bare;
	}

	int Game::Count(const std::string& resource) const
	{
		const auto it = Stock.find(resource);
		return it == Stock.end() ? 0 : it->second;
	}
}
