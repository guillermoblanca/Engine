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
		for (const Hito& h : content.Econ.Hitos)
		{
			HitoInstance hi;
			hi.Def = &h;
			for (const Feature& p : content.Island.Passes)
				if (p.Id == h.Id) { hi.At = PlanToWorld(p.At); break; }
			Hitos.push_back(hi);
		}
	}

	bool Game::HitoOffered(int hito) const
	{
		if (hito < 0 || hito >= static_cast<int>(Hitos.size())) return false;
		const HitoInstance& h = Hitos[static_cast<size_t>(hito)];
		if (h.Open || h.Def->After.empty() || !Built(h.Def->After)) return false;
		for (int i = 0; i < hito; ++i)
			if (!Hitos[static_cast<size_t>(i)].Open) return false;
		return true;
	}

	int Game::HitoNeeded(int hito) const
	{
		if (hito < 0 || hito >= static_cast<int>(Hitos.size())) return 0;
		const HitoInstance& h = Hitos[static_cast<size_t>(hito)];
		int need = 0;
		for (const auto& [res, n] : h.Def->Cost)
		{
			const auto it = h.Delivered.find(res);
			need += std::max(0, n - (it == h.Delivered.end() ? 0 : it->second));
		}
		return need;
	}

	bool Game::CanPayHito(int hito) const
	{
		if (!HitoOffered(hito) || Hitos[static_cast<size_t>(hito)].Paid) return false;
		const HitoInstance& h = Hitos[static_cast<size_t>(hito)];
		for (const auto& [res, n] : h.Def->Cost)
		{
			const auto it = h.Delivered.find(res);
			if ((it == h.Delivered.end() ? 0 : it->second) >= n) continue;
			if (res == "coin") { if (Count(res) >= n - (it == h.Delivered.end() ? 0 : it->second)) return true; continue; }
			if (Count(res) + (res == Data->Hand.CutResource ? CarriedLogs : 0) + (res == Data->Hand.CutOutput ? CarriedPlanks : 0) > 0) return true;
		}
		return false;
	}

	int Game::PayHito(int hito)
	{
		if (!CanPayHito(hito)) return 0;
		HitoInstance& h = Hitos[static_cast<size_t>(hito)];
		int given = 0;
		for (const auto& [res, n] : h.Def->Cost)
		{
			int& done = h.Delivered[res];
			int need = n - done;
			// the arms first, then the piles
			if (res == Data->Hand.CutResource) { const int a = std::min(need, CarriedLogs); CarriedLogs -= a; need -= a; done += a; given += a; }
			if (res == Data->Hand.CutOutput) { const int a = std::min(need, CarriedPlanks); CarriedPlanks -= a; need -= a; done += a; given += a; }
			const int b = std::max(0, std::min(need, Count(res)));
			Stock[res] -= b;
			done += b;
			given += b;
		}
		if (HitoNeeded(hito) == 0) { h.Paid = true; h.Work = 0.0f; }
		return given;
	}

	float Game::HitoProgress(int hito) const
	{
		if (hito < 0 || hito >= static_cast<int>(Hitos.size())) return 0.0f;
		const HitoInstance& h = Hitos[static_cast<size_t>(hito)];
		if (h.Open) return 1.0f;
		if (!h.Paid) return 0.0f;
		return std::clamp(h.Work / std::max(h.Def->WorkSeconds, 0.01f), 0.0f, 1.0f);
	}

	int Game::HitoIndex(const std::string& id) const
	{
		for (size_t i = 0; i < Hitos.size(); ++i) if (Hitos[i].Def->Id == id) return static_cast<int>(i);
		return -1;
	}

	bool Game::HitoOpen(const std::string& id) const
	{
		const int i = HitoIndex(id);
		return i >= 0 && Hitos[static_cast<size_t>(i)].Open;
	}

	bool Game::ZoneOpen(const std::string& zone) const
	{
		const Zone* z = zone.empty() ? nullptr : Data->Island.FindZone(zone);
		return !z || GateOpen(z->Opens);   // a hito's work or a goal's building (the house's F2 opens the vega)
	}

	Meta Game::CurrentMeta() const
	{
		Meta m;
		if (const int s = CurrentSiteIndex(); s >= 0) { m.What = Meta::Kind::Site; m.Index = s; return m; }
		for (size_t i = 0; i < Hitos.size(); ++i)
			if (HitoOffered(static_cast<int>(i))) { m.What = Meta::Kind::Hito; m.Index = static_cast<int>(i); return m; }
		return m;
	}

	bool Game::CanFlume(int site) const
	{
		if (site < 0 || site >= static_cast<int>(Sites.size()) || CarriedLogs <= 0 || Data->Hand.Flume.Element.empty()) return false;
		const SiteInstance& st = Sites[static_cast<size_t>(site)];
		return st.Built && st.Def->Id == Data->Hand.Flume.Element;
	}

	int Game::Flume(int site)
	{
		if (!CanFlume(site)) return 0;
		const int n = CarriedLogs;
		for (int i = 0; i < n; ++i) Floating.push_back(Data->Hand.Flume.Seconds + 0.8f * static_cast<float>(i));   // one after another
		CarriedLogs = 0;
		return n;
	}

	HandStats Game::StatsWith(const std::string& perk, int extra, const std::string& toolId) const
	{
		const Hands& h = Data->Hand;
		const Tool* found = toolId.empty() ? nullptr : h.FindTool(toolId);
		const Tool& tool = found ? *found : HeldTool();
		// every node of the tree counts, whatever the tool (economia-progresion-v3.md 4); the stats of multiply multiply between nodes
		std::map<std::string, float> sum, product;
		for (const Perk& p : h.Perks)
		{
			const auto it = PerkLevel.find(p.Id);
			const int level = (it == PerkLevel.end() ? 0 : it->second) + (p.Id == perk ? extra : 0);
			if (level <= 0) continue;
			for (const auto& [stat, v] : p.Effects)
			{
				if (std::find(h.PerkMultiply.begin(), h.PerkMultiply.end(), stat) != h.PerkMultiply.end())
				{
					const auto pr = product.find(stat);
					product[stat] = (pr == product.end() ? 1.0f : pr->second) * (1.0f + v * static_cast<float>(level));
				}
				else sum[stat] += v * static_cast<float>(level);
			}
		}
		const auto x = [&](const char* stat) { const auto it = product.find(stat); return it == product.end() ? 1.0f : std::max(0.1f, it->second); };
		HandStats s;
		s.Damage = tool.Damage * x("damage");
		s.Mult = tool.Mult;
		s.Interval = (tool.Interval > 0.0f ? tool.Interval : h.HitSeconds) / x("speed");
		s.Crit = std::clamp(sum["crit"], 0.0f, h.CritCap);
		s.CritPower = h.CritMultiplier + sum["critPower"];
		s.Fortune = std::clamp(sum["fortune"], 0.0f, 1.0f);
		s.Golden = std::clamp(sum["golden"], 0.0f, 1.0f);
		s.Load = Data->Econ.CarryCapacity + static_cast<int>(std::lround(sum["load"]));
		s.CarryLog = s.Load / std::max(1, Weight(h.CutResource));
		s.CarryPlank = s.Load / std::max(1, Weight(h.CutOutput));
		s.Walk = h.WalkSpeed * x("walk");
		s.Run = h.RunSpeed * x("walk");
		s.Carry = h.CarrySpeed * std::max(0.2f, 1.0f + sum["carry"]);
		if (sum["carryFree"] >= 1.0f) s.Carry = std::max(s.Carry, s.Walk);   // Manos rapidas: a load does not slow
		s.Sale = x("sale");
		s.SaleLucky = std::clamp(sum["saleLucky"], 0.0f, 1.0f);
		s.SaleJackpot = std::clamp(sum["saleJackpot"], 0.0f, 1.0f);
		s.Window = h.TimingWindow;
		s.StreakCap = h.StreakCap;
		s.Chain = h.ChainChance;
		s.SawPlanks = h.SawPlanks;
		// the generators show their automatons on the island (up to botsShown of each)
		for (const Economy::Generator& gen : Data->Econ.Generators)
		{
			const int shown = std::min(GenCount(gen.Id), Data->Econ.BotsShown);
			if (gen.Bot == "feller") s.Fellers += shown;
			else if (gen.Bot == "carrier") s.Carriers += shown;
		}
		s.BotSpeed = h.BotSpeed * x("botSpeed");
		s.BotDamage = h.BotDamage * x("botDamage");
		s.BotCarry = h.BotCarry + static_cast<int>(std::lround(sum["botCarry"]));
		s.BotGather = x("botGather");
		s.CapPorter = h.BotCap + static_cast<int>(std::lround(sum["capPorter"]));
		s.CapMason = h.BotCap + static_cast<int>(std::lround(sum["capMason"]));
		s.CapSawyer = h.BotCap + static_cast<int>(std::lround(sum["capSawyer"]));
		s.CapFeller = h.BotCap + static_cast<int>(std::lround(sum["capFeller"]));
		return s;
	}

	int Game::StrikesFor(float health, const HandStats& s, const std::string& material) const
	{
		if (health <= 0.0f) return 0;
		// a small tolerance: 30 / 10 is 3 strikes, not 4 from rounding
		return std::max(1, static_cast<int>(std::ceil(health / s.On(material) - 1e-4f)));
	}

	int Game::StrikesToFell(const std::string& element, const HandStats& s) const
	{
		const NodeRule* r = Data->Hand.FindNode(element);
		return r ? StrikesFor(r->Health, s, r->Material) : 0;
	}

	std::string Game::BestTool(const std::string& material) const
	{
		std::string best = "hands";
		float most = 0.0f;
		for (const Tool& t : Data->Hand.Tools)
			if (Owns(t.Id) && t.Damage * t.MultOn(material) > most + 1e-4f) { most = t.Damage * t.MultOn(material); best = t.Id; }
		return best;
	}

	bool Game::CanStrike(int node) const
	{
		return node >= 0 && node < static_cast<int>(Nodes.size()) && Nodes[static_cast<size_t>(node)].State == NodeState::Standing &&
			ZoneOpen(Nodes[static_cast<size_t>(node)].Zone) && !Full(node);
	}

	int Game::Weight(const std::string& resource) const
	{
		const auto it = Data->Econ.CarryWeight.find(resource);
		return it == Data->Econ.CarryWeight.end() ? 0 : it->second;
	}

	int Game::LoadNow() const
	{
		int load = CarriedLogs * Weight(Data->Hand.CutResource) + CarriedPlanks * Weight(Data->Hand.CutOutput);
		for (const auto& [res, n] : Carried) load += n * Weight(res);
		return load;
	}

	int Game::Room(const std::string& resource) const
	{
		const int w = Weight(resource);
		return w > 0 ? std::max(0, Stats().Load - LoadNow()) / w : 0;
	}

	bool Game::Full(int node) const
	{
		if (node < 0 || node >= static_cast<int>(Nodes.size())) return false;
		const NodeInstance& n = Nodes[static_cast<size_t>(node)];
		if (n.Rule->Plant) return false;
		for (const auto& [res, count] : n.Rule->Yield)
			if (Weight(res) > 0 && Room(res) < count) return true;
		return false;
	}

	StrikeResult Game::Strike(int node, float critRoll, float multiplier, float chainRoll, const LuckRolls& luck)
	{
		StrikeResult r;
		if (!CanStrike(node)) return r;
		NodeInstance& n = Nodes[static_cast<size_t>(node)];
		const HandStats s = Stats();
		const Hands& h = Data->Hand;
		r.Struck = true;
		r.Crit = critRoll < s.Crit;
		r.Damage = s.On(n.Rule->Material) * (r.Crit ? s.CritPower : 1.0f) * multiplier;
		// luck: Golpe de fortuna
		r.Fortune = luck.Fortune < s.Fortune;
		if (r.Fortune) r.Damage *= h.FortuneMultiplier;
		++TotalStrikes;
		n.Shake = 0.25f;
		n.Health -= r.Damage;
		if (n.Health > 1e-4f) return r;

		r.Finished = true;
		// the box value of what the node gives (a golden tree or load pays GoldenMultiplier x it, the yield included)
		const auto value = [&](const std::map<std::string, int>& what)
		{
			int coins = 0;
			for (const auto& [res, count] : what)
				if (const auto pr = Data->Econ.SalePrices.find(res); pr != Data->Econ.SalePrices.end()) coins += count * pr->second;
			return coins;
		};
		const auto golden = [&](int boxValue)
		{
			if (luck.Golden >= s.Golden || boxValue <= 0) return;
			r.Golden = true;
			const int coins = static_cast<int>(std::lround(static_cast<double>(boxValue) * (h.GoldenMultiplier - 1.0f)));
			Stock["coin"] += coins;
			CoinsEarned += coins;
			r.Gained["coin"] += coins;
		};
		if (!n.Rule->Plant)
		{
			// a vein: a yield, and with continuous overflow one more for each whole health the strike did beyond, while it fits in the arms
			std::map<std::string, int> yields;
			int times = 0;
			do
			{
				for (const auto& [res, count] : n.Rule->Yield) yields[res] += count;
				++times;
				n.Health += n.Rule->Health;
				if (!n.Rule->OverflowContinuous) break;
				bool fits = true;
				for (const auto& [res, count] : n.Rule->Yield)
					if (Weight(res) > 0 && Room(res) < yields[res] + count) fits = false;
				if (!fits) break;
			} while (n.Health <= 1e-4f);
			n.Health = n.Rule->Health;   // a vein: it keeps giving (what is left over of a strike that did not fit is lost)
			r.Overflow = times - 1;
			// what has a weight goes into the arms, like a log (propuesta-piedra-y-tala.md 2b); the rest into the stock
			for (const auto& [res, count] : yields) { (Weight(res) > 0 ? Carried[res] : Stock[res]) += count; r.Gained[res] += count; }
			golden(value(yields));
			return r;
		}
		// a tree: the strike's damage beyond two of its full health gives more logs (economia-progresion-v3.md 3)
		int extra = 0;
		if (n.Rule->OverflowPer > 0)
		{
			const int whole = static_cast<int>(std::floor(r.Damage / n.Rule->Health + 1e-4f));
			extra = std::clamp((whole - 1) * n.Rule->OverflowPer, 0, n.Rule->OverflowMax);
		}
		r.Overflow = extra;
		Fell(node, extra, r);
		golden(value(n.Rule->Yield) + extra * value({ { h.CutResource, 1 } }));
		// Tala en cadena (a base mechanic): it takes down its nearest standing neighbour with it
		if (chainRoll < s.Chain)
		{
			int best = -1;
			float bestD = h.ChainRadius;
			for (size_t i = 0; i < Nodes.size(); ++i)
			{
				const NodeInstance& m = Nodes[i];
				if (static_cast<int>(i) == node || m.State != NodeState::Standing || !m.Rule->Plant || !ZoneOpen(m.Zone)) continue;
				const float d = glm::length(m.At - Nodes[static_cast<size_t>(node)].At);
				if (d < bestD) { bestD = d; best = static_cast<int>(i); }
			}
			if (best >= 0)
			{
				Nodes[static_cast<size_t>(best)].FallYaw = Nodes[static_cast<size_t>(node)].FallYaw;
				Fell(best, 0, r);
				++ChainFelled;
			}
		}
		return r;
	}

	void Game::Fell(int node, int extra, StrikeResult& r)
	{
		NodeInstance& n = Nodes[static_cast<size_t>(node)];
		++Felled;
		std::map<std::string, int> gained;
		for (const auto& [res, count] : n.Rule->Yield)
		{
			if (res == Data->Hand.CutResource) { n.Lying += count; continue; }   // the logs lie where it fell
			gained[res] += count;
		}
		n.Lying += extra;
		n.State = Data->Hand.FallSeconds > 0.0f ? NodeState::Falling : NodeState::Fallen;
		n.Timer = Data->Hand.FallSeconds;
		n.Health = 0.0f;
		for (const auto& [res, count] : gained) { Stock[res] += count; r.Gained[res] += count; }
	}

	float Game::Timed(bool perfect)
	{
		const Hands& h = Data->Hand;
		if (!perfect) { Streak = 0; return 1.0f; }
		Streak = std::min(Streak + 1, h.StreakCap);
		return h.TimingMultiplier * (1.0f + h.StreakBonus * static_cast<float>(Streak - 1));
	}

	const Hands::ChuteDef* Game::ChuteOf(int site) const
	{
		if (site < 0 || site >= static_cast<int>(Sites.size())) return nullptr;
		const SiteInstance& st = Sites[static_cast<size_t>(site)];
		return st.Built ? Data->Hand.FindChute(st.Def->Id) : nullptr;
	}

	int Game::ChuteTakes(int site) const
	{
		const Hands::ChuteDef* c = ChuteOf(site);
		if (!c) return 0;
		if (c->Logs()) return CarriedLogs;
		int n = 0;
		for (const std::string& r : c->Resources) n += Available(r);
		return n;
	}

	bool Game::CanChute(int site) const { return ChuteTakes(site) > 0; }

	int Game::Chute(int site)
	{
		if (!CanChute(site)) return 0;
		const Hands::ChuteDef& c = *ChuteOf(site);
		if (c.Logs())
		{
			const int n = CarriedLogs;
			RollDown(site, n);
			CarriedLogs = 0;
			return n;
		}
		// T2, T3: the arms first, then the stock; one after another down the run (a few abreast when there are many)
		int n = 0;
		for (const std::string& r : c.Resources)
		{
			int take = 0;
			if (r == Data->Hand.CutOutput) { take += CarriedPlanks; CarriedPlanks = 0; }
			if (r == Data->Hand.CutResource) { take += CarriedLogs; CarriedLogs = 0; }
			if (const auto it = Carried.find(r); it != Carried.end()) { take += it->second; Carried.erase(it); }
			const int stocked = Count(r);
			take += stocked;
			Stock[r] -= stocked;
			for (int i = 0; i < take; ++i, ++n) Sliding.push_back({ c.Seconds + 0.3f * static_cast<float>(n % 16), r, site });
		}
		return n;
	}

	double Game::ArrivalValue(const std::string& resource) const
	{
		const auto pr = Data->Econ.SalePrices.find(resource);
		if (pr == Data->Econ.SalePrices.end()) return 0.0;
		const HandStats s = Stats();
		const Hands& h = Data->Hand;
		return static_cast<double>(pr->second) * s.Sale *
			(1.0 + s.SaleLucky * (h.SaleLuckyMultiplier - 1.0f) + s.SaleJackpot * (h.SaleJackpotMultiplier - 1.0f));
	}

	void Game::RollDown(int site, int logs)
	{
		const Hands::ChuteDef& c = *Data->Hand.FindChute(Sites[static_cast<size_t>(site)].Def->Id);
		for (int i = 0; i < logs; ++i) Rolling.push_back(c.Seconds + 0.6f * static_cast<float>(i));   // one after another
	}

	glm::vec2 Game::BotHome() const
	{
		for (const SiteInstance& st : Sites) if (st.Target->Id == Data->Hand.BotHome) return st.At;
		return glm::vec2(0.0f);
	}

	void Game::TickBots(float dt, const HandStats& s)
	{
		const Hands& h = Data->Hand;
		// the crew bought: new ones start at home
		for (const auto& [kind, want] : { std::pair<const char*, int>{ "feller", s.Fellers }, { "carrier", s.Carriers } })
		{
			int have = 0;
			for (const Bot& b : Bots) have += b.Kind == kind;
			for (; have < want; ++have) { Bot b; b.Kind = kind; b.At = BotHome() + glm::vec2(0.8f * static_cast<float>(Bots.size() % 4), 1.5f); Bots.push_back(b); }
		}
		// the wood they tend: the plant nodes of the zones open from the start
		const auto tended = [&](size_t i)
		{
			const NodeInstance& n = Nodes[i];
			if (!n.Rule->Plant) return false;
			const Zone* z = Data->Island.FindZone(n.Zone);
			return !z || z->Opens.empty();
		};
		const auto nearest = [&](const Bot& me, auto wanted)
		{
			int best = -1;
			float bestD = 1e9f;
			for (size_t i = 0; i < Nodes.size(); ++i)
			{
				if (!tended(i) || !wanted(Nodes[i])) continue;
				bool taken = false;
				for (const Bot& b : Bots) taken |= &b != &me && b.Kind == me.Kind && b.Target == static_cast<int>(i);
				if (taken) continue;
				const float d = glm::length(Nodes[i].At - me.At);
				if (d < bestD) { bestD = d; best = static_cast<int>(i); }
			}
			return best;
		};
		// a straight walk; true once within reach
		const auto walk = [&](Bot& b, glm::vec2 to)
		{
			const glm::vec2 d = to - b.At;
			const float len = glm::length(d);
			if (len <= h.BotReach) return true;
			b.Yaw = std::atan2(d.x, d.y);
			b.At += d * std::min(1.0f, s.BotSpeed * dt / len);
			return glm::length(to - b.At) <= h.BotReach;
		};
		for (Bot& b : Bots)
		{
			b.Working = false;
			if (b.Kind == "feller")
			{
				if (b.Target < 0 || Nodes[static_cast<size_t>(b.Target)].State != NodeState::Standing)
					b.Target = nearest(b, [](const NodeInstance& n) { return n.State == NodeState::Standing; });
				if (b.Target < 0 || !walk(b, Nodes[static_cast<size_t>(b.Target)].At)) continue;
				NodeInstance& n = Nodes[static_cast<size_t>(b.Target)];
				b.Working = true;
				for (b.Timer += dt; b.Timer >= h.BotInterval; b.Timer -= h.BotInterval)
				{
					n.Health -= s.BotDamage;
					n.Shake = 0.2f;
					if (n.Health <= 0.0f)
					{
						StrikeResult r;
						Fell(b.Target, 0, r);
						++BotFelled;
						b.Target = -1;
						b.Timer = 0.0f;
						break;
					}
				}
			}
			else if (b.Kind == "carrier")
			{
				if (b.Carry == 0)
				{
					if (b.Target < 0 || Nodes[static_cast<size_t>(b.Target)].State != NodeState::Fallen || Nodes[static_cast<size_t>(b.Target)].Lying <= 0)
						b.Target = nearest(b, [](const NodeInstance& n) { return n.State == NodeState::Fallen && n.Lying > 0; });
					if (b.Target < 0 || !walk(b, Nodes[static_cast<size_t>(b.Target)].At)) continue;
					NodeInstance& n = Nodes[static_cast<size_t>(b.Target)];
					b.Carry = std::min(n.Lying, s.BotCarry);
					n.Lying -= b.Carry;
					if (n.Lying == 0) ToStump(b.Target);
					b.Target = -1;
					// down the nearest built chute, or to the pile when it is nearer
					b.Site = -1;
					float best = glm::length(BotHome() - b.At);
					for (size_t i = 0; i < Sites.size(); ++i)
						if (Sites[i].Built && h.FindChute(Sites[i].Def->Id) && h.FindChute(Sites[i].Def->Id)->Logs() && glm::length(Sites[i].At - b.At) < best) { best = glm::length(Sites[i].At - b.At); b.Site = static_cast<int>(i); }
				}
				else if (walk(b, b.Site >= 0 ? Sites[static_cast<size_t>(b.Site)].At : BotHome()))
				{
					if (b.Site >= 0) RollDown(b.Site, b.Carry);
					else { Stock[h.CutResource] += b.Carry; ChuteArrived += 0; }
					BotCarried += b.Carry;
					b.Carry = 0;
					b.Site = -1;
				}
			}
		}
	}

	bool Game::CanCut(int site) const
	{
		if (site < 0 || site >= static_cast<int>(Sites.size())) return false;
		const SiteInstance& st = Sites[static_cast<size_t>(site)];
		const Hands::Recipe* rc = Data->Hand.FindRecipe(st.Def->Id);
		if (!st.Built || !rc) return false;
		return st.Loaded > 0 || (rc->Input == Data->Hand.CutResource && CarriedLogs > 0) || Count(rc->Input) > 0;
	}

	StrikeResult Game::Cut(int site, float critRoll)
	{
		StrikeResult r;
		if (!CanCut(site)) return r;
		const Hands& h = Data->Hand;
		SiteInstance& st = Sites[static_cast<size_t>(site)];
		const Hands::Recipe& rc = *h.FindRecipe(st.Def->Id);
		if (st.Loaded <= 0)
		{
			// the input onto the station: a log in the arms first
			if (rc.Input == h.CutResource && CarriedLogs > 0) --CarriedLogs;
			else --Stock[rc.Input];
			st.Loaded = rc.PerInput;
		}
		const HandStats s = Stats();
		r.Struck = true;
		r.Crit = critRoll < s.Crit;
		const int per = rc.PerHit * (r.Crit ? static_cast<int>(std::lround(h.CritMultiplier)) : 1);
		const int made = std::min(per, st.Loaded);
		st.Loaded -= made;
		r.Damage = static_cast<float>(made);
		r.Finished = st.Loaded == 0;
		r.Gained[rc.Output] = made;
		Stock[rc.Output] += made;
		++TotalStrikes;
		return r;
	}

	bool Game::CanPickUp(int node) const
	{
		if (node < 0 || node >= static_cast<int>(Nodes.size())) return false;
		const NodeInstance& n = Nodes[static_cast<size_t>(node)];
		return n.State == NodeState::Fallen && n.Lying > 0 && Room(Data->Hand.CutResource) > 0 && ZoneOpen(n.Zone);
	}

	int Game::PickUp(int node)
	{
		if (!CanPickUp(node)) return 0;
		NodeInstance& n = Nodes[static_cast<size_t>(node)];
		const int take = std::min(n.Lying, Room(Data->Hand.CutResource));
		n.Lying -= take;
		CarriedLogs += take;
		if (n.Lying == 0) ToStump(node);
		return take;
	}

	int Game::Drop()
	{
		const int n = CarriedLogs;
		Stock[Data->Hand.CutResource] += n;
		Stock[Data->Hand.CutOutput] += CarriedPlanks;
		for (const auto& [res, c] : Carried) Stock[res] += c;
		Carried.clear();
		CarriedLogs = 0;
		CarriedPlanks = 0;
		return n;
	}

	int Game::Available(const std::string& resource) const
	{
		int n = Count(resource);
		if (resource == Data->Hand.CutResource) n += CarriedLogs;
		if (resource == Data->Hand.CutOutput) n += CarriedPlanks;
		if (const auto it = Carried.find(resource); it != Carried.end()) n += it->second;
		return n;
	}

	int Game::MaterialNeeded(int site, const std::string& resource) const
	{
		if (site < 0 || site >= static_cast<int>(Sites.size())) return 0;
		const SiteInstance& st = Sites[static_cast<size_t>(site)];
		const auto want = st.Target->Materials.find(resource);
		if (st.Built || want == st.Target->Materials.end()) return 0;
		const auto got = st.Given.find(resource);
		return std::max(0, want->second - (got == st.Given.end() ? 0 : got->second));
	}

	bool Game::MaterialsIn(int site) const
	{
		if (site < 0 || site >= static_cast<int>(Sites.size())) return false;
		for (const auto& [res, n] : Sites[static_cast<size_t>(site)].Target->Materials)
			if (MaterialNeeded(site, res) > 0) return false;
		return true;
	}

	bool Game::CanDeliver(int site) const
	{
		if (site != CurrentSiteIndex() || site < 0) return false;
		const SiteInstance& st = Sites[static_cast<size_t>(site)];
		if (st.Target->Placed) return false;
		// the materials first, in parts (the house's stone pile)
		for (const auto& [mat, n] : st.Target->Materials)
			if (MaterialNeeded(site, mat) > 0 && Available(mat) > 0) return true;
		if (!MaterialsIn(site)) return false;
		const std::string& res = st.Target->Resource;
		// a work in coins is bought whole, as in every incremental: part of its price is never sunk in it
		if (res == "coin") return Count(res) >= st.Target->Amount - st.Delivered;
		return Count(res) + (res == Data->Hand.CutResource ? CarriedLogs : 0) + (res == Data->Hand.CutOutput ? CarriedPlanks : 0) > 0;
	}

	int Game::Deliver(int site)
	{
		LastGiven.clear();
		if (!CanDeliver(site)) return 0;
		SiteInstance& st = Sites[static_cast<size_t>(site)];
		int materials = 0;
		for (const auto& [mat, n] : st.Target->Materials)
		{
			int need = MaterialNeeded(site, mat);
			const auto take = [&](int& from) { const int a = std::min(need, from); from -= a; need -= a; st.Given[mat] += a; LastGiven[mat] += a; materials += a; };
			if (mat == Data->Hand.CutResource) take(CarriedLogs);
			if (mat == Data->Hand.CutOutput) take(CarriedPlanks);
			if (const auto it = Carried.find(mat); it != Carried.end()) { take(it->second); if (it->second == 0) Carried.erase(it); }
			int stocked = Count(mat);
			take(stocked);
			Stock[mat] = stocked;
		}
		if (!MaterialsIn(site)) return materials;
		const std::string& res = st.Target->Resource;
		// a work in coins is bought whole: once the materials are in, only if the coins are there too
		if (res == "coin" && Count(res) < st.Target->Amount - st.Delivered) return materials;
		int need = st.Target->Amount - st.Delivered, given = 0;
		if (res == Data->Hand.CutResource)
		{
			const int a = std::min(need, CarriedLogs);
			CarriedLogs -= a;
			need -= a;
			given += a;
		}
		if (res == Data->Hand.CutOutput)
		{
			const int a = std::min(need, CarriedPlanks);
			CarriedPlanks -= a;
			need -= a;
			given += a;
		}
		const int b = std::min(need, Count(res));
		Stock[res] -= b;
		given += b;
		st.Delivered += given;
		if (given > 0) LastGiven[res] += given;
		if (st.Delivered >= st.Target->Amount)
		{
			st.Built = true;
			for (const std::string& t : st.Target->Gives) Owned.insert(t);   // house F4: the pick, free with the phase
		}
		return materials + given;
	}

	bool Game::CanCraft(const std::string& tool, int site) const
	{
		const Tool* t = Data->Hand.FindTool(tool);
		if (!t || t->CraftAt.empty() || site < 0 || site >= static_cast<int>(Sites.size())) return false;
		const SiteInstance& st = Sites[static_cast<size_t>(site)];
		if (!st.Built || st.Def->Id != t->CraftAt || Owns(tool)) return false;
		if (!t->After.empty() && !Built(t->After)) return false;
		for (const auto& [res, n] : t->CraftCost)
			if (Count(res) < n) return false;
		return true;
	}

	bool Game::Craft(const std::string& tool, int site)
	{
		if (!CanCraft(tool, site)) return false;
		const Tool* t = Data->Hand.FindTool(tool);
		for (const auto& [res, n] : t->CraftCost) Stock[res] -= n;
		Owned.insert(tool);
		ToolId = tool;   // a tool just made is the active one (the director 2026-12-22)
		return true;
	}

	std::vector<std::string> Game::Slots() const
	{
		// hands.json's order (Owned is a set: alphabetical)
		std::vector<std::string> slots;
		for (const Tool& t : Data->Hand.Tools)
			if (Owns(t.Id)) slots.push_back(t.Id);
		return slots;
	}

	int Game::ActiveSlot() const
	{
		const std::vector<std::string> slots = Slots();
		for (size_t i = 0; i < slots.size(); ++i) if (slots[i] == ToolId) return static_cast<int>(i);
		return 0;
	}

	bool Game::Select(const std::string& tool)
	{
		if (!Owns(tool) || !Data->Hand.FindTool(tool)) return false;
		ToolId = tool;
		return true;
	}

	bool Game::SelectSlot(int slot)
	{
		const std::vector<std::string> slots = Slots();
		if (slot < 0 || slot >= static_cast<int>(slots.size())) return false;
		ToolId = slots[static_cast<size_t>(slot)];
		return true;
	}

	void Game::CycleTool(int step)
	{
		const int n = static_cast<int>(Slots().size());
		if (n <= 1 || step == 0) return;
		SelectSlot(((ActiveSlot() + step) % n + n) % n);
	}

	const Tool* Game::SawTool() const
	{
		const Tool& t = HeldTool();
		return t.Role == "saw" && Owns(t.Id) ? &t : nullptr;
	}

	bool Game::CanSaw(int node) const
	{
		if (node < 0 || node >= static_cast<int>(Nodes.size()) || !SawTool()) return false;
		const NodeInstance& n = Nodes[static_cast<size_t>(node)];
		if (n.State != NodeState::Fallen || n.Lying <= 0 || !ZoneOpen(n.Zone)) return false;
		const HandStats s = StatsFor(SawTool()->Id);
		return LoadNow() + s.SawPlanks * Weight(Data->Hand.CutOutput) <= s.Load;
	}

	StrikeResult Game::Saw(int node, float critRoll, float multiplier)
	{
		StrikeResult r;
		if (!CanSaw(node)) return r;
		NodeInstance& n = Nodes[static_cast<size_t>(node)];
		const HandStats s = StatsFor(SawTool()->Id);
		if (n.Health <= 0.0f) n.Health = Data->Hand.SawHealth;   // a fresh log on the ground
		r.Struck = true;
		r.Crit = critRoll < s.Crit;
		r.Damage = s.On(n.Rule->Material) * (r.Crit ? s.CritPower : 1.0f) * multiplier;
		n.Health -= r.Damage;
		n.Shake = 0.2f;
		++TotalStrikes;
		if (n.Health > 1e-4f) return r;
		n.Health = 0.0f;
		r.Finished = true;
		--n.Lying;
		CarriedPlanks += s.SawPlanks;
		r.Gained[Data->Hand.CutOutput] = s.SawPlanks;
		if (n.Lying == 0) ToStump(node);
		return r;
	}

	std::string Game::CraftableAt(int site) const
	{
		for (const Tool& t : Data->Hand.Tools)
			if (CanCraft(t.Id, site)) return t.Id;
		return "";
	}

	bool Game::CanSell(bool carriedOnly) const { return SaleCoins(carriedOnly) > 0; }

	bool Game::StallOpen(const std::string& element) const
	{
		const Economy::Stall* st = Data->Econ.FindStall(element);
		return st && Built(st->After);
	}

	int Game::SaleCoins(bool carriedOnly) const
	{
		const Economy& ec = Data->Econ;
		const auto [res, n] = SaleLot(carriedOnly);
		const auto pr = ec.SalePrices.find(res);
		if (n <= 0 || pr == ec.SalePrices.end()) return 0;
		// Regateo, Marca de la isla: everything sold pays more (rounded to the nearest coin)
		return static_cast<int>(std::lround(static_cast<double>(n) * pr->second * Stats().Sale));
	}

	const Hands::Recipe* Game::ActiveRecipe(const std::string& output) const
	{
		const Hands::Recipe* best = nullptr;
		for (const Hands::Recipe& r : Data->Hand.Recipes)
		{
			if (r.Output != output) continue;
			bool built = false;
			for (const SiteInstance& st : Sites) built |= st.Built && st.Def->Id == r.Station;
			if (built && (!best || r.Seconds < best->Seconds || (r.Seconds == best->Seconds && r.PerInput > best->PerInput))) best = &r;
		}
		return best;
	}

	std::string Game::Recipe(const std::string& output) const
	{
		const Hands::Recipe* r = ActiveRecipe(output);
		return r ? r->Input : std::string();
	}

	int Game::Queueable(const std::string& output) const
	{
		const Hands::Recipe* r = ActiveRecipe(output);
		if (!r) return 0;
		return Count(r->Input) + (r->Input == Data->Hand.CutResource ? CarriedLogs : 0) + (r->Input == Data->Hand.CutOutput ? CarriedPlanks : 0);
	}

	int Game::Queue(const std::string& output, int count)
	{
		const Hands::Recipe* r = ActiveRecipe(output);
		if (!r) return 0;
		int n = std::min(count < 0 ? Queueable(output) : count, Queueable(output));
		const int queued = n;
		// the arms first
		if (r->Input == Data->Hand.CutResource) { const int a = std::min(n, CarriedLogs); CarriedLogs -= a; n -= a; }
		if (r->Input == Data->Hand.CutOutput) { const int a = std::min(n, CarriedPlanks); CarriedPlanks -= a; n -= a; }
		Stock[r->Input] -= n;
		if (r->Seconds <= 0.0f)
		{
			// a recipe without seconds is done at once (Guille 2026-12-20: the planks at a click)
			Stock[output] += queued * r->PerInput;
			Crafted += queued;
			return queued;
		}
		Lines[output].Queued += queued;
		return queued;
	}

	bool Game::CanPlace(int site) const
	{
		if (site < 0 || site >= static_cast<int>(Sites.size())) return false;
		const SiteInstance& st = Sites[static_cast<size_t>(site)];
		if (!st.Target->Placed) return false;
		return st.Built || (site == CurrentSiteIndex() && Count(st.Target->Resource) >= st.Target->Amount);
	}

	bool Game::Place(int site, glm::vec2 at, float yaw)
	{
		if (!CanPlace(site)) return false;
		SiteInstance& st = Sites[static_cast<size_t>(site)];
		if (!st.Built)
		{
			Stock[st.Target->Resource] -= st.Target->Amount;
			st.Delivered = st.Target->Amount;
			st.Built = true;
		}
		st.At = at;
		st.Yaw = yaw;
		// the sites that stand beside it go with it
		const float y = glm::radians(yaw);
		const glm::vec2 side(std::cos(y), -std::sin(y));
		for (SiteInstance& f : Sites)
			if (f.Target->Follows == st.Target->Id) { f.At = at + side * (0.5f * (st.Def->Footprint.x + f.Def->Footprint.x) + 0.6f); f.Yaw = yaw; }
		return true;
	}

	std::pair<std::string, int> Game::SaleLot(bool carriedOnly) const
	{
		const Economy& ec = Data->Econ;
		if (CarriedLogs > 0) return { Data->Hand.CutResource, CarriedLogs };
		if (CarriedPlanks > 0) return { Data->Hand.CutOutput, CarriedPlanks };
		for (const auto& [res, n] : Carried)
			if (n > 0 && ec.SalePrices.count(res)) return { res, n };
		if (carriedOnly) return { "", 0 };
		const int site = CurrentSiteIndex();
		for (const Economy::SaleItem& it : ec.SaleItems)
		{
			// the stock the current goal's materials still need stays (the house's stone is not sold from under it)
			const int n = Count(it.Resource) - MaterialNeeded(site, it.Resource);
			const auto pr = ec.SalePrices.find(it.Resource);
			if (n > 0 && pr != ec.SalePrices.end() && pr->second > 0) return { it.Resource, it.PerUse > 0 ? std::min(it.PerUse, n) : n };
		}
		return { "", 0 };
	}

	std::map<std::string, int> Game::Sell(float luckyRoll, float jackpotRoll, bool carriedOnly)
	{
		std::map<std::string, int> sold;
		const int plain = SaleCoins(carriedOnly);
		if (plain <= 0) return sold;
		const auto [res, n] = SaleLot(carriedOnly);
		const HandStats s = Stats();
		const Hands& h = Data->Hand;
		// Buena racha, Comprador generoso: the expected count of lucky units, rounded by the roll (never more than the lot)
		const auto units = [&](float chance, float roll, int most) { return roll >= 1.0f || chance <= 0.0f ? 0 : std::min(most, static_cast<int>(std::floor(static_cast<float>(n) * chance + roll))); };
		const int jackpot = units(s.SaleJackpot, jackpotRoll, n);
		const int lucky = units(s.SaleLucky, luckyRoll, n - jackpot);
		const double each = static_cast<double>(Data->Econ.SalePrices.at(res)) * s.Sale;
		const int coins = static_cast<int>(std::lround(each * (static_cast<double>(n - lucky - jackpot) + lucky * h.SaleLuckyMultiplier + jackpot * h.SaleJackpotMultiplier)));
		sold[res] = n;
		if (CarriedLogs > 0) CarriedLogs = 0;
		else if (CarriedPlanks > 0) CarriedPlanks = 0;
		else if (const auto it = Carried.find(res); it != Carried.end() && it->second > 0) Carried.erase(it);
		else Stock[res] -= n;
		Stock["coin"] += coins;
		CoinsEarned += coins;
		LastSale = { res, n, coins, lucky, jackpot };
		return sold;
	}

	bool Game::Built(const std::string& goal) const
	{
		for (const SiteInstance& s : Sites)
			if (s.Target->Id == goal) return s.Built;
		return false;
	}

	bool Game::GateOpen(const std::string& id) const
	{
		return id.empty() || Built(id) || HitoOpen(id);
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
			o.NeedsParent = (parent == PerkLevel.end() ? 0 : parent->second) < o.Def->RequiresLevel;
		}
		// the goal or hito the next level waits for: the node's own, then the one of its level (afterLevels)
		if (!GateOpen(o.Def->After)) o.Gate = o.Def->After;
		for (const auto& [level, gate] : o.Def->AfterLevels)
			if (o.Gate.empty() && o.Level + 1 >= level && !GateOpen(gate)) o.Gate = gate;
		o.Locked = o.NeedsParent || !o.Gate.empty();
		const float growth = o.Def->Growth > 0.0f ? o.Def->Growth : h.PerkCostGrowth;
		o.Cost = static_cast<int>(std::lround(static_cast<double>(o.Def->Cost) * std::pow(static_cast<double>(growth), o.Level)));
		o.Affordable = !o.Maxed && !o.Locked && Count(o.Def->Resource) >= o.Cost;
		return o;
	}

	bool Game::Buy(const std::string& perk)
	{
		const PerkOffer o = Offer(perk);
		if (!o.Def || !o.Affordable) return false;
		Stock[o.Def->Resource] -= o.Cost;
		++PerkLevel[perk];
		return true;
	}

	int Game::GenCount(const std::string& id) const { const auto it = GenOwned.find(id); return it == GenOwned.end() ? 0 : it->second; }

	bool Game::GenOpen(const std::string& id) const
	{
		const Economy::Generator* g = Data->Econ.FindGenerator(id);
		return g && (Built(g->After) || HitoOpen(g->After));
	}

	double Game::GenCost(const std::string& id) const
	{
		const Economy::Generator* g = Data->Econ.FindGenerator(id);
		return g ? std::ceil(g->Cost * std::pow(Data->Econ.GenGrowth, GenCount(id))) : 0.0;
	}

	double Game::GenMultiplier(const std::string& id) const
	{
		double m = 1.0;
		for (const int at : Data->Econ.GenMilestones) if (GenCount(id) >= at) m *= Data->Econ.GenMilestoneFactor;
		return m;
	}

	int Game::GenNextMilestone(const std::string& id) const
	{
		for (const int at : Data->Econ.GenMilestones) if (GenCount(id) < at) return at;
		return 0;
	}

	double Game::GenRate(const std::string& id) const
	{
		const Economy::Generator* g = Data->Econ.FindGenerator(id);
		return g ? g->PerSecond * GenCount(id) * GenMultiplier(id) : 0.0;
	}

	double Game::CoinsPerSecond() const
	{
		double r = 0.0;
		for (const Economy::Generator& g : Data->Econ.Generators) r += GenRate(g.Id);
		return r;
	}

	bool Game::CanBuyGen(const std::string& id) const { return GenOpen(id) && static_cast<double>(Count("coin")) >= GenCost(id); }

	bool Game::BuyGen(const std::string& id)
	{
		if (!CanBuyGen(id)) return false;
		Stock["coin"] -= static_cast<int>(GenCost(id));
		++GenOwned[id];
		return true;
	}

	void Game::StepCount(const Economy::Step& st, int& have, int& need) const
	{
		have = 0;
		need = st.Amount;
		if (st.Kind == "carry") { const auto it = Carried.find(st.Target); have = it == Carried.end() ? 0 : it->second; }
		else if (st.Kind == "earned") have = CoinsEarned;
		else if (st.Kind == "perks") for (const auto& [id, level] : PerkLevel) have += level;
		else if (st.Kind == "felled") have = Felled;
		else if (st.Kind == "crafted") have = Crafted;
		else need = 0;   // goal, hito, tool: their own line
	}

	bool Game::StepMet(const Economy::Step& st) const
	{
		if (st.Kind == "goal") return Built(st.Target);
		if (st.Kind == "hito") return HitoOpen(st.Target);
		if (st.Kind == "tool") return Owns(st.Target);
		int have = 0, need = 0;
		StepCount(st, have, need);
		return have >= need;
	}

	const Economy::Step* Game::CurrentStep() const
	{
		const auto& steps = Data->Econ.Steps;
		return StepsDone < static_cast<int>(steps.size()) ? &steps[static_cast<size_t>(StepsDone)] : nullptr;
	}

	void Game::AdvanceSteps()
	{
		const auto& steps = Data->Econ.Steps;
		for (size_t i = static_cast<size_t>(StepsDone); i < steps.size(); ++i)
			if (StepMet(steps[i])) StepsDone = static_cast<int>(i) + 1;
	}

	void Game::Tick(float dt)
	{
		Clock += dt;
		AdvanceSteps();
		// the generators' coins (economy.json generators): their fraction is kept to the next tick
		CoinFraction += CoinsPerSecond() * static_cast<double>(dt);
		if (CoinFraction >= 1.0)
		{
			const int whole = static_cast<int>(std::floor(CoinFraction));
			CoinFraction -= whole;
			Stock["coin"] += whole;
			CoinsEarned += whole;
			GenEarned += whole;
		}
		const Hands& h = Data->Hand;
		const HandStats stats = Stats();
		TickBots(dt, stats);
		// the menu's queues: a piece every Seconds of the fastest station built
		for (auto& [output, line] : Lines)
		{
			const Hands::Recipe* r = ActiveRecipe(output);
			if (!r || line.Queued <= 0) { line.Progress = 0.0f; continue; }
			line.Progress += r->Seconds > 0.0f ? dt / r->Seconds : static_cast<float>(line.Queued);
			while (line.Progress >= 1.0f && line.Queued > 0)
			{
				line.Progress -= 1.0f;
				--line.Queued;
				Stock[output] += r->PerInput;
				++Crafted;
			}
			if (line.Queued == 0) line.Progress = 0.0f;
		}
		// the built goals that work alone (the water saw): a piece every Seconds while there is input
		for (const Hands::Recipe& rc : h.AutoRecipes)
		{
			if (!Built(rc.Goal)) continue;
			float& timer = AutoTimer[rc.Goal];
			timer += dt;
			// it works the mill's queue too (the logs down the chutes), then the pile
			CraftLine& line = Lines[rc.Output];
			const auto queued = [&] { return Recipe(rc.Output) == rc.Input ? line.Queued : 0; };
			while (timer >= rc.Seconds && (queued() > 0 || Count(rc.Input) > 0))
			{
				timer -= rc.Seconds;
				if (queued() > 0) --line.Queued;
				else --Stock[rc.Input];
				Stock[rc.Output] += rc.PerInput;
				++AutoWorked;
			}
			if (queued() == 0 && Count(rc.Input) == 0) timer = std::min(timer, rc.Seconds);
		}
		// the hitos' works: once paid, the work goes on until its zones open
		for (HitoInstance& hi : Hitos)
		{
			if (!hi.Paid || hi.Open) continue;
			hi.Work += dt;
			if (hi.Work >= hi.Def->WorkSeconds) { hi.Open = true; ++HitosOpened; }
		}
		// the flume: a log at its end goes onto the pile the water saw saws (it stays there while the saw is not built)
		if (!Floating.empty())
		{
			for (float& t : Floating) t -= dt;
			const auto landed = std::count_if(Floating.begin(), Floating.end(), [](float t) { return t <= 0.0f; });
			if (landed > 0)
			{
				Stock[h.CutResource] += static_cast<int>(landed);
				FlumeArrived += static_cast<int>(landed);
				Floating.erase(std::remove_if(Floating.begin(), Floating.end(), [](float t) { return t <= 0.0f; }), Floating.end());
			}
		}
		// T2, T3: a piece at the end of its run goes to the goal's site that still needs it (a chute that feeds), else it is sold at the box
		if (!Sliding.empty())
		{
			double coins = CoinFraction;
			for (Slide& sl : Sliding)
			{
				sl.Left -= dt;
				if (sl.Left > 0.0f) continue;
				const Hands::ChuteDef* c = ChuteOf(sl.Site);
				const int cur = CurrentSiteIndex();
				if (c && c->Feeds && MaterialNeeded(cur, sl.Resource) > 0) { ++Sites[static_cast<size_t>(cur)].Given[sl.Resource]; ++SlideFed; }
				else if (c && c->To == "box") { coins += ArrivalValue(sl.Resource); ++SlideSold; }
				else ++Stock[sl.Resource];
			}
			Sliding.erase(std::remove_if(Sliding.begin(), Sliding.end(), [](const Slide& sl) { return sl.Left <= 0.0f; }), Sliding.end());
			const int whole = static_cast<int>(std::floor(coins));
			CoinFraction = coins - whole;
			Stock["coin"] += whole;
			CoinsEarned += whole;
			SlideCoins += whole;
		}
		for (float& t : Rolling) t -= dt;
		const auto arrived = std::count_if(Rolling.begin(), Rolling.end(), [](float t) { return t <= 0.0f; });
		if (arrived > 0)
		{
			// the chutes feed the mill: into the planks' queue once a station makes them with its seconds; with a recipe at a click
			// (Guille 2026-12-20) onto the pile, cut at E or sawn alone by the water saw
			if (const Hands::Recipe* r = ActiveRecipe(h.CutOutput); r && r->Input == h.CutResource && r->Seconds > 0.0f) Lines[h.CutOutput].Queued += static_cast<int>(arrived);
			else Stock[h.CutResource] += static_cast<int>(arrived);
			ChuteArrived += static_cast<int>(arrived);
			Rolling.erase(std::remove_if(Rolling.begin(), Rolling.end(), [](float t) { return t <= 0.0f; }), Rolling.end());
		}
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
					n.Timer = 0.0f;
					if (n.State == NodeState::Stump) ToStump(static_cast<int>(i));
				}
				break;
			case NodeState::Stump:
				// the tree grows back alone (the director 2026-12-22 decision 10), from the bare stump
				if (n.Rule->Plant)
				{
					n.Timer += dt;
					if (n.Timer >= n.Rule->StumpSeconds) { n.State = NodeState::Sprout; n.Timer = 0.0f; }
				}
				break;
			case NodeState::Sprout:
				n.Timer += dt;
				if (n.Timer >= n.Rule->SproutSeconds) { n.State = NodeState::Young; n.Timer = 0.0f; }
				break;
			case NodeState::Young:
				n.Timer += dt;
				if (n.Timer >= n.Rule->YoungSeconds)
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
	}

	int Game::CurrentSiteIndex() const
	{
		// the goals in their order: the first not built; one after a hito waits for its work (meanwhile the hito is the goal)
		for (size_t i = 0; i < Sites.size(); ++i)
			if (!Sites[i].Built) return Sites[i].Target->Hito.empty() || HitoOpen(Sites[i].Target->Hito) ? static_cast<int>(i) : -1;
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
		static const Tool bare{ "hands", "", "", "", "fell", 1.0f, 0.0f, {}, {} };
		const Tool* t = Data ? Data->Hand.FindTool(ToolId) : nullptr;
		return t ? *t : bare;
	}

	int Game::Count(const std::string& resource) const
	{
		const auto it = Stock.find(resource);
		return it == Stock.end() ? 0 : it->second;
	}
}
