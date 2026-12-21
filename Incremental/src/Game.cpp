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
		return !z || z->Opens.empty() || HitoOpen(z->Opens);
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
		std::map<std::string, float> sum;
		for (const Perk& p : h.Perks)
		{
			// Lenador's tree always; a tool's tree only while that tool works
			const PerkTree* tree = h.FindTree(p.Tree);
			if (!tree || (!tree->Tool.empty() && tree->Tool != tool.Id)) continue;
			const auto it = PerkLevel.find(p.Id);
			const int level = (it == PerkLevel.end() ? 0 : it->second) + (p.Id == perk ? extra : 0);
			for (const auto& [stat, v] : p.Effects) sum[stat] += v * static_cast<float>(level);
		}
		HandStats s;
		s.Damage = (tool.Damage + sum["base"]) * std::max(0.1f, 1.0f + sum["damage"]);
		s.Interval = (tool.Interval > 0.0f ? tool.Interval : h.HitSeconds) / std::max(0.2f, 1.0f + sum["speed"]);
		s.Crit = std::clamp(sum["crit"], 0.0f, h.CritCap);
		s.Seed = std::max(0.0f, sum["seed"]);
		s.Load = Data->Econ.CarryCapacity + static_cast<int>(std::lround(sum["load"]));
		s.CarryLog = s.Load / std::max(1, Weight(h.CutResource));
		s.CarryPlank = s.Load / std::max(1, Weight(h.CutOutput));
		s.Walk = h.WalkSpeed * std::max(0.2f, 1.0f + sum["walk"]);
		s.Run = h.RunSpeed * std::max(0.2f, 1.0f + sum["walk"]);
		s.Carry = h.CarrySpeed * std::max(0.2f, 1.0f + sum["carry"]);
		s.Grow = std::max(0.2f, 1.0f + sum["grow"]);
		s.Sale = std::max(0.2f, 1.0f + sum["sale"]);
		s.Haul = sum["haul"] > 0.0f ? h.AutoHaulSeconds / sum["haul"] : 0.0f;
		s.AutoPlant = sum["autoPlant"] >= 1.0f;
		s.Window = h.TimingWindow + sum["window"];
		s.StreakCap = h.StreakCap + static_cast<int>(std::lround(sum["streak"]));
		s.PlankSale = 1.0f + sum["plankSale"];
		s.Cones = static_cast<int>(std::lround(sum["cones"]));
		s.Crack = 1.0f + sum["crack"];
		s.Chain = std::clamp(sum["chain"], 0.0f, 1.0f);
		if (sum["carryFree"] >= 1.0f) s.Carry = std::max(s.Carry, s.Walk);   // Manos rapidas: a load does not slow
		s.CritPower = h.CritMultiplier + sum["critPower"];
		s.CritFell = sum["critFell"] >= 1.0f;
		s.Double = std::clamp(sum["double"], 0.0f, 0.9f);
		s.LogChance = std::clamp(sum["logChance"], 0.0f, 1.0f);
		s.SmallCones = std::clamp(sum["smallCones"], 0.0f, 1.0f);
		s.SawPlanks = h.SawPlanks + static_cast<int>(std::lround(sum["sawPlanks"]));
		s.NutSale = 1.0f + sum["nutSale"];
		s.BeatPower = sum["beatPower"];
		s.StreakBonus = sum["streakBonus"];
		s.LuckyCoin = std::clamp(sum["luckyCoin"], 0.0f, 1.0f);
		s.Fortune = std::clamp(sum["fortune"], 0.0f, 1.0f);
		s.Golden = std::clamp(sum["golden"], 0.0f, 1.0f);
		s.Fellers = static_cast<int>(std::lround(sum["fellers"]));
		s.Carriers = static_cast<int>(std::lround(sum["carriers"]));
		// the generators show their automatons on the island (up to botsShown of each)
		for (const Economy::Generator& gen : Data->Econ.Generators)
		{
			const int shown = std::min(GenCount(gen.Id), Data->Econ.BotsShown);
			if (gen.Bot == "feller") s.Fellers += shown;
			else if (gen.Bot == "carrier") s.Carriers += shown;
			else if (gen.Bot == "planter") s.Planters += shown;
		}
		s.Planters = static_cast<int>(std::lround(sum["planters"]));
		s.BotSpeed = h.BotSpeed * std::max(0.2f, 1.0f + sum["botSpeed"]);
		s.BotDamage = h.BotDamage * std::max(0.1f, 1.0f + sum["botDamage"]);
		s.BotCarry = h.BotCarry + static_cast<int>(std::lround(sum["botCarry"]));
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

	StrikeResult Game::Strike(int node, float critRoll, float seedRoll, float multiplier, float chainRoll, float bonusRoll, const LuckRolls& luck)
	{
		StrikeResult r;
		if (!CanStrike(node)) return r;
		NodeInstance& n = Nodes[static_cast<size_t>(node)];
		const HandStats s = Stats();
		r.Struck = true;
		r.Crit = critRoll < s.Crit;
		r.Damage = s.Damage * (r.Crit ? s.CritPower : 1.0f) * multiplier * (bonusRoll < s.Double ? 2.0f : 1.0f);
		// luck: Golpe de fortuna, Trebol (a coin in the bark)
		r.Fortune = luck.Fortune < s.Fortune;
		if (r.Fortune) r.Damage *= Data->Hand.FortuneMultiplier;
		if (r.Crit && s.CritFell) r.Damage = std::max(r.Damage, n.Health);   // Golpe de gracia
		if (luck.Coin < s.LuckyCoin)
		{
			Stock["coin"] += Data->Hand.LuckyCoins;
			CoinsEarned += Data->Hand.LuckyCoins;
			r.Gained["coin"] += Data->Hand.LuckyCoins;
		}
		++TotalStrikes;
		n.Shake = 0.25f;
		n.Health -= r.Damage;
		if (n.Health > 1e-4f) return r;

		r.Finished = true;
		if (!n.Rule->Plant)
		{
			for (const auto& [res, count] : n.Rule->Yield) r.Gained[res] += count;
			n.Health = n.Rule->Health;   // a vein: it keeps giving
			// what has a weight goes into the arms, like a log (propuesta-piedra-y-tala.md 2b); the rest into the stock
			for (const auto& [res, count] : r.Gained) (Weight(res) > 0 && res != "coin" ? Carried[res] : Stock[res]) += count;
			return r;
		}
		Fell(node, seedRoll, bonusRoll, r);
		// Pino dorado: the pine was golden
		if (luck.Golden < s.Golden)
		{
			r.Golden = true;
			Stock["coin"] += Data->Hand.GoldenCoins;
			CoinsEarned += Data->Hand.GoldenCoins;
			r.Gained["coin"] += Data->Hand.GoldenCoins;
		}
		// Derribo en cadena: it takes down its nearest standing neighbour with it
		if (chainRoll < s.Chain)
		{
			int best = -1;
			float bestD = Data->Hand.ChainRadius;
			for (size_t i = 0; i < Nodes.size(); ++i)
			{
				const NodeInstance& m = Nodes[i];
				if (static_cast<int>(i) == node || m.State != NodeState::Standing || !m.Rule->Plant) continue;
				const float d = glm::length(m.At - Nodes[static_cast<size_t>(node)].At);
				if (d < bestD) { bestD = d; best = static_cast<int>(i); }
			}
			if (best >= 0)
			{
				Nodes[static_cast<size_t>(best)].FallYaw = Nodes[static_cast<size_t>(node)].FallYaw;
				Fell(best, seedRoll, 1.0f, r);
				++ChainFelled;
			}
		}
		return r;
	}

	void Game::Fell(int node, float seedRoll, float bonusRoll, StrikeResult& r)
	{
		NodeInstance& n = Nodes[static_cast<size_t>(node)];
		++Felled;
		const HandStats s = Stats();
		const HandStats hand = StatsFor("hands");   // the cones are gathered by hand, whatever fells the pine
		std::map<std::string, int> gained;
		for (const auto& [res, count] : n.Rule->Yield)
		{
			if (res == Data->Hand.CutResource) { n.Lying += count; continue; }   // the logs lie where it fell
			gained[res] += count;
		}
		// sistema-golpes.md 3, Semilla agradecida: one more seed with that chance (certain from 1)
		const float extra = s.Seed;
		const int extraSeeds = static_cast<int>(std::floor(extra)) + (seedRoll < extra - std::floor(extra) ? 1 : 0);
		if (extraSeeds > 0 && n.Rule->Yield.count("seed")) gained["seed"] += extraSeeds;
		if (hand.Cones > 0 && n.Rule->Yield.count(Data->Hand.CrackInput)) gained[Data->Hand.CrackInput] += hand.Cones;   // Recolector
		if (!n.Rule->Yield.count(Data->Hand.CrackInput) && bonusRoll < hand.SmallCones) gained[Data->Hand.CrackInput] += 1;   // Ojo de ardilla
		if (bonusRoll < s.LogChance) ++n.Lying;   // Astillas aprovechadas
		n.State = Data->Hand.FallSeconds > 0.0f ? NodeState::Falling : NodeState::Fallen;
		n.Timer = Data->Hand.FallSeconds;
		n.Health = 0.0f;
		for (const auto& [res, count] : gained) { Stock[res] += count; r.Gained[res] += count; }
	}

	float Game::Timed(bool perfect)
	{
		const Hands& h = Data->Hand;
		if (!perfect) { Streak = 0; return 1.0f; }
		const HandStats s = Stats();
		Streak = std::min(Streak + 1, s.StreakCap);
		return (h.TimingMultiplier + s.BeatPower) * (1.0f + (h.StreakBonus + s.StreakBonus) * static_cast<float>(Streak - 1));
	}

	bool Game::CanCrack() const
	{
		return !Data->Hand.CrackElement.empty() && (CrackLeft > 0.0f || Count(Data->Hand.CrackInput) > 0);
	}

	StrikeResult Game::Crack(float critRoll, float multiplier)
	{
		StrikeResult r;
		if (!CanCrack()) return r;
		const Hands& h = Data->Hand;
		if (CrackLeft <= 0.0f)
		{
			--Stock[h.CrackInput];
			CrackLeft = h.CrackHealth;
		}
		const HandStats s = StatsFor("hands");   // cones are cracked by hand
		r.Struck = true;
		r.Crit = critRoll < s.Crit;
		r.Damage = s.Damage * s.Crack * (r.Crit ? s.CritPower : 1.0f) * multiplier;
		CrackLeft -= r.Damage;
		++TotalStrikes;
		if (CrackLeft <= 1e-4f)
		{
			CrackLeft = 0.0f;
			r.Finished = true;
			r.Gained[h.CrackOutput] = h.CrackOutputPer;
			Stock[h.CrackOutput] += h.CrackOutputPer;
		}
		return r;
	}

	bool Game::CanChute(int site) const
	{
		if (site < 0 || site >= static_cast<int>(Sites.size()) || CarriedLogs <= 0) return false;
		const SiteInstance& st = Sites[static_cast<size_t>(site)];
		return st.Built && Data->Hand.FindChute(st.Def->Id);
	}

	int Game::Chute(int site)
	{
		if (!CanChute(site)) return 0;
		const int n = CarriedLogs;
		RollDown(site, n);
		CarriedLogs = 0;
		return n;
	}

	void Game::RollDown(int site, int logs)
	{
		const Hands::ChuteDef& c = *Data->Hand.FindChute(Sites[static_cast<size_t>(site)].Def->Id);
		for (int i = 0; i < logs; ++i)   // one after another
		{
			if (c.To.empty()) Rolling.push_back(c.Seconds + 0.6f * static_cast<float>(i));
			else Upper.push_back({ c.Seconds + 0.6f * static_cast<float>(i), c.Element });
		}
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
		for (const auto& [kind, want] : { std::pair<const char*, int>{ "feller", s.Fellers }, { "carrier", s.Carriers }, { "planter", s.Planters } })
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
						Fell(b.Target, 1.0f, 1.0f, r);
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
						if (Sites[i].Built && h.FindChute(Sites[i].Def->Id) && glm::length(Sites[i].At - b.At) < best) { best = glm::length(Sites[i].At - b.At); b.Site = static_cast<int>(i); }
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
			else if (b.Kind == "planter")
			{
				if (Count("seed") < h.PlantSeed) continue;
				if (b.Target < 0 || Nodes[static_cast<size_t>(b.Target)].State != NodeState::Stump)
					b.Target = nearest(b, [](const NodeInstance& n) { return n.State == NodeState::Stump; });
				if (b.Target < 0 || !walk(b, Nodes[static_cast<size_t>(b.Target)].At)) continue;
				b.Working = true;
				b.Timer += dt;
				if (b.Timer >= h.BotPlantSeconds)
				{
					b.Timer = 0.0f;
					if (Plant(b.Target)) ++BotPlanted;
					b.Target = -1;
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

	bool Game::CanDeliver(int site) const
	{
		if (site != CurrentSiteIndex() || site < 0) return false;
		const SiteInstance& st = Sites[static_cast<size_t>(site)];
		if (st.Target->Placed) return false;
		const std::string& res = st.Target->Resource;
		// a work in coins is bought whole, as in every incremental: part of its price is never sunk in it
		if (res == "coin") return Count(res) >= st.Target->Amount - st.Delivered;
		return Count(res) + (res == Data->Hand.CutResource ? CarriedLogs : 0) + (res == Data->Hand.CutOutput ? CarriedPlanks : 0) > 0;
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
		if (t->Role == "fell" && t->Damage > HeldTool().Damage) ToolId = tool;   // the best felling tool is the one used
		return true;
	}

	const Tool* Game::SawTool() const
	{
		for (const Tool& t : Data->Hand.Tools)
			if (t.Role == "saw" && Owns(t.Id)) return &t;
		return nullptr;
	}

	bool Game::CanSaw(int node) const
	{
		if (node < 0 || node >= static_cast<int>(Nodes.size()) || !SawTool()) return false;
		const NodeInstance& n = Nodes[static_cast<size_t>(node)];
		if (n.State != NodeState::Fallen || n.Lying <= 0 || !ZoneOpen(n.Zone)) return false;
		const HandStats s = StatsFor(SawTool()->Id);
		return LoadNow() + s.SawPlanks * Weight(Data->Hand.CutOutput) <= s.Load;
	}

	StrikeResult Game::Saw(int node, float critRoll, float multiplier, float bonusRoll)
	{
		StrikeResult r;
		if (!CanSaw(node)) return r;
		NodeInstance& n = Nodes[static_cast<size_t>(node)];
		const HandStats s = StatsFor(SawTool()->Id);
		if (n.Health <= 0.0f) n.Health = Data->Hand.SawHealth;   // a fresh log on the ground
		r.Struck = true;
		r.Crit = critRoll < s.Crit;
		r.Damage = s.Damage * (r.Crit ? s.CritPower : 1.0f) * multiplier * (bonusRoll < s.Double ? 2.0f : 1.0f);
		if (r.Crit && s.CritFell) r.Damage = std::max(r.Damage, n.Health);   // De un tiron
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

	bool Game::CanSell() const { return SaleCoins() > 0; }

	int Game::SaleCoins() const
	{
		const Economy& ec = Data->Econ;
		const auto price = [&](const std::string& r) { const auto it = ec.SalePrices.find(r); return it == ec.SalePrices.end() ? 0 : it->second; };
		const auto [res, n] = SaleLot();
		if (n <= 0) return 0;
		// Buen trato: the box pays more; the planks' and the pine nuts' own perks (rounded to the nearest coin)
		const HandStats s = Stats();
		std::string bonus = res == Data->Hand.CutOutput ? "plank" : "";
		for (const Economy::SaleItem& it : ec.SaleItems) if (it.Resource == res) bonus = it.Bonus;
		const float extra = bonus == "plank" ? s.PlankSale : bonus == "nut" ? s.NutSale : 1.0f;
		return static_cast<int>(std::lround(static_cast<float>(n * price(res)) * s.Sale * extra));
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

	std::pair<std::string, int> Game::SaleLot() const
	{
		const Economy& ec = Data->Econ;
		if (CarriedLogs > 0) return { Data->Hand.CutResource, CarriedLogs };
		if (CarriedPlanks > 0) return { Data->Hand.CutOutput, CarriedPlanks };
		for (const auto& [res, n] : Carried)
			if (n > 0 && ec.SalePrices.count(res)) return { res, n };
		for (const Economy::SaleItem& it : ec.SaleItems)
		{
			const int n = Count(it.Resource);
			const auto pr = ec.SalePrices.find(it.Resource);
			if (n > 0 && pr != ec.SalePrices.end() && pr->second > 0) return { it.Resource, it.PerUse > 0 ? std::min(it.PerUse, n) : n };
		}
		return { "", 0 };
	}

	std::map<std::string, int> Game::Sell()
	{
		std::map<std::string, int> sold;
		const int coins = SaleCoins();
		if (coins <= 0) return sold;
		const auto [res, n] = SaleLot();
		sold[res] = n;
		if (CarriedLogs > 0) CarriedLogs = 0;
		else if (CarriedPlanks > 0) CarriedPlanks = 0;
		else if (const auto it = Carried.find(res); it != Carried.end() && it->second > 0) Carried.erase(it);
		else Stock[res] -= n;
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
		if (const PerkTree* tree = h.FindTree(o.Def->Tree); tree && ((!tree->Tool.empty() && !Owns(tree->Tool)) || (!tree->After.empty() && !Built(tree->After)))) o.NoTool = o.Locked = true;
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
		else need = 0;
	}

	bool Game::StepMet(const Economy::Step& st) const
	{
		if (st.Kind == "goal") return Built(st.Target);
		if (st.Kind == "hito") return HitoOpen(st.Target);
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
		}
		const Hands& h = Data->Hand;
		const HandStats stats = Stats();
		TickBots(dt, stats);
		const float grow = dt * stats.Grow;   // Mano verde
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
		// the higher chutes: a log at the bottom goes on down the chute below
		const size_t before = Rolling.size();
		for (size_t i = 0; i < Upper.size(); ++i)
		{
			UpperLog& u = Upper[i];
			u.Left -= dt;
			if (u.Left > 0.0f) continue;
			const Hands::ChuteDef* below = h.FindChute(h.FindChute(u.Chute)->To);
			if (below->To.empty()) Rolling.push_back(below->Seconds + u.Left);
			else { u.Chute = below->Element; u.Left += below->Seconds; }
		}
		Upper.erase(std::remove_if(Upper.begin(), Upper.end(), [](const UpperLog& u) { return u.Left <= 0.0f; }), Upper.end());
		for (size_t i = 0; i < before; ++i) Rolling[i] -= dt;   // the ones just passed down start rolling next tick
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
			case NodeState::Stump:
				// everything grows back (plan-bucle-base A2): the stump sprouts alone
				if (n.Rule->Plant)
				{
					n.Timer += grow;
					if (n.Timer >= h.StumpSeconds) { n.State = NodeState::Sprout; n.Timer = 0.0f; }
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
			if (!Sites[i].Built && (Sites[i].Target->Hito.empty() || HitoOpen(Sites[i].Target->Hito))) return static_cast<int>(i);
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
		static const Tool bare{ "hands", "", "", "", "fell", 3.0f, 0.0f, {} };
		const Tool* t = Data ? Data->Hand.FindTool(ToolId) : nullptr;
		return t ? *t : bare;
	}

	int Game::Count(const std::string& resource) const
	{
		const auto it = Stock.find(resource);
		return it == Stock.end() ? 0 : it->second;
	}
}
