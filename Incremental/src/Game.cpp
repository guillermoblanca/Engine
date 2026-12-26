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
		std::shared_ptr<IslandNav> nav = Data == &content ? Nav : nullptr;   // the ways are the island's: kept over a restart
		*this = Game{};
		Data = &content;
		if (!nav)
		{
			// one per island description in the process (the tests start many games on one content; building it takes the ground)
			static std::map<const IslandDesc*, std::shared_ptr<IslandNav>> built;
			std::shared_ptr<IslandNav>& cached = built[&content.Island];
			if (!cached || cached->Points.empty())
			{
				cached = std::make_shared<IslandNav>();
				cached->Build(content.Island);
			}
			nav = cached;
		}
		Nav = nav;
		const Hands& hd = content.Hand;
		for (const Economy::BotPost& bp : content.Econ.BotPosts)
		{
			PostInstance pi;
			pi.Def = &bp;
			pi.SlotBot.assign(static_cast<size_t>(bp.Slots), -1);
			Posts.push_back(std::move(pi));
		}
		std::set<size_t> postPlaced;
		for (const Placement& p : placements)
		{
			if (p.Element == content.Econ.PostElement)
				for (size_t k = 0; k < Posts.size(); ++k)
					if (!postPlaced.count(k) && Posts[k].Def->Zone == p.Zone) { Posts[k].At = { p.X, p.Z }; Posts[k].Yaw = glm::radians(p.Yaw); postPlaced.insert(k); break; }
			if (p.Element == hd.BotHome) { StationAt = { p.X, p.Z }; StationYaw = glm::radians(p.Yaw); }
			if (p.Element == content.Econ.SaleElement) BoxAt = { p.X, p.Z };
			if (p.Element == hd.LogPile) LogPileAt = { p.X, p.Z };
			if (p.Element == hd.PlankPile) PlankPileAt = { p.X, p.Z };
			if (p.Element == hd.BedElement) BedAt = { p.X, p.Z };
			if (!hd.Garden.Element.empty() && p.Element == hd.Garden.Element && !hd.Garden.Crops.empty())
			{
				// a bed of the vega: its first choice in turn (tomato, potato, bean, tomato...)
				BedInstance bed;
				bed.At = { p.X, p.Z };
				bed.Yaw = p.Yaw;
				bed.Zone = p.Zone;
				bed.Choice = hd.Garden.Crops[Beds.size() % hd.Garden.Crops.size()].Id;
				Beds.push_back(std::move(bed));
			}
			for (const Hands::Furniture& f : hd.FurnitureList)
				if (p.Element == (f.At.empty() ? f.Id : f.At) && !FurnitureSpots.count(f.Id)) FurnitureSpots[f.Id] = { { p.X, p.Z }, p.Yaw };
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
		SlotBot.assign(content.Hand.ChargerSpots.size(), -1);
		StartMine();
		DayStart.Built.assign(Sites.size(), false);
		DayTime = content.Hand.Day.Seconds(content.Hand.Day.Start);
		StartHours();
	}

	float Game::Hour() const { return Data->Hand.Day.Hour(DayTime); }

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
			if (res == "coin") { if (Count(res) >= n - (it == h.Delivered.end() ? 0 : it->second) || !HitoWares(hito).empty()) return true; continue; }
			if (Count(res) + (res == Data->Hand.CutResource ? Me().CarriedLogs : 0) + (res == Data->Hand.CutOutput ? Me().CarriedPlanks : 0) > 0) return true;
		}
		return false;
	}

	double Game::HitoWorth(int hito, const std::string& resource) const { return ArrivalValue(resource) * static_cast<double>(Hitos[static_cast<size_t>(hito)].Def->Pays); }

	std::map<std::string, int> Game::HitoWares(int hito) const
	{
		std::map<std::string, int> out;
		for (const std::string& r : Hitos[static_cast<size_t>(hito)].Def->Takes)
			if (const int n = std::max(0, Count(r) - NeededNow(r) - ToolNeeds(r)) + (r == Data->Hand.CutOutput ? Me().CarriedPlanks : 0); n > 0) out[r] = n;
		return out;
	}

	int Game::PayHito(int hito)
	{
		const Ordered said(*this, "payHito", { hito });
		if (!CanPayHito(hito)) return 0;
		HitoInstance& h = Hitos[static_cast<size_t>(hito)];
		Me().LastGiven.clear();
		int given = 0;
		for (const auto& [res, n] : h.Def->Cost)
		{
			int& done = h.Delivered[res];
			int need = n - done;
			// the coins are paid whole; while they do not reach, the wares it takes count for them (only as many as it takes)
			if (res == "coin" && Count(res) < need)
			{
				for (const auto& [ware, have] : HitoWares(hito))
				{
					const double worth = HitoWorth(hito, ware);
					const int k = std::min(have, static_cast<int>(std::ceil((n - done) / worth)));
					if (k <= 0) continue;
					int left = k;
					if (ware == Data->Hand.CutOutput) { const int a = std::min(left, Me().CarriedPlanks); Me().CarriedPlanks -= a; left -= a; }
					Stock[ware] -= left;
					Me().LastGiven[ware] += k;
					const int coins = std::min(n - done, static_cast<int>(std::lround(k * worth)));
					done += coins;
					given += coins;
				}
				continue;
			}
			// the arms first, then the piles
			if (res == Data->Hand.CutResource) { const int a = std::min(need, Me().CarriedLogs); Me().CarriedLogs -= a; need -= a; done += a; given += a; }
			if (res == Data->Hand.CutOutput) { const int a = std::min(need, Me().CarriedPlanks); Me().CarriedPlanks -= a; need -= a; done += a; given += a; }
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
		if (site < 0 || site >= static_cast<int>(Sites.size()) || Me().CarriedLogs <= 0 || Data->Hand.Flume.Element.empty()) return false;
		const SiteInstance& st = Sites[static_cast<size_t>(site)];
		return st.Built && st.Def->Id == Data->Hand.Flume.Element;
	}

	int Game::Flume(int site)
	{
		const Ordered said(*this, "flume", { site });
		if (!CanFlume(site)) return 0;
		const int n = Me().CarriedLogs;
		for (int i = 0; i < n; ++i) Floating.push_back(Data->Hand.Flume.Seconds + 0.8f * static_cast<float>(i));   // one after another
		Me().CarriedLogs = 0;
		return n;
	}

	HandStats Game::StatsWith(const std::string& perk, int extra, const std::string& toolId) const { return StatsCore(perk, extra, toolId, ""); }
	HandStats Game::StatsWithFurniture(const std::string& id) const { return StatsCore("", 0, "", id); }

	HandStats Game::StatsCore(const std::string& perk, int extra, const std::string& toolId, const std::string& furniture) const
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
		// the house's furniture owned (and `furniture` as if bought) and the rooms complete: their stats as one level of a node; botRecharge
		// is the automatons' charge in seconds (the lowest counts), the rest add or multiply as the tree's
		float rechargeBase = h.BotRecharge;
		int comfort = 0;
		const auto addEffects = [&](const std::map<std::string, float>& effects)
		{
			for (const auto& [stat, v] : effects)
			{
				if (stat == "botRecharge") rechargeBase = std::min(rechargeBase, v);
				else if (std::find(h.PerkMultiply.begin(), h.PerkMultiply.end(), stat) != h.PerkMultiply.end())
				{
					const auto pr = product.find(stat);
					product[stat] = (pr == product.end() ? 1.0f : pr->second) * (1.0f + v);
				}
				else sum[stat] += v;
			}
		};
		for (const Hands::Room& room : h.Rooms)
		{
			if (!RoomOpen(room.Id)) continue;
			bool complete = !room.Pieces.empty();
			for (const std::string& id : room.Pieces)
			{
				if (!OwnsPiece(id, furniture)) { complete = false; continue; }
				const Hands::Furniture* f = h.FindFurniture(id);
				comfort += f->Comfort;
				addEffects(f->Effects);
			}
			if (complete) addEffects(room.Complete);
		}
		// the food working (hands.json garden): walk and damage multiply as the tree's, load over the whole load
		for (const auto& [stat, b] : Me().Buffs)
			if (b.Left > 0.0f && (stat == "walk" || stat == "damage"))
			{
				const auto pr = product.find(stat);
				product[stat] = (pr == product.end() ? 1.0f : pr->second) * (1.0f + b.Power);
			}
		const auto x = [&](const char* stat) { const auto it = product.find(stat); return it == product.end() ? 1.0f : std::max(0.1f, it->second); };
		HandStats s;
		s.Damage = DamageOf(tool) * x("damage");
		s.Mult = tool.Mult;
		s.Interval = (tool.Interval > 0.0f ? tool.Interval : h.HitSeconds) / x("speed");
		s.Crit = std::clamp(sum["crit"], 0.0f, h.CritCap);
		s.CritPower = h.CritMultiplier + sum["critPower"];
		s.Fortune = std::clamp(sum["fortune"], 0.0f, 1.0f);
		s.Golden = std::clamp(sum["golden"], 0.0f, 1.0f);
		s.Load = Data->Econ.CarryCapacity + static_cast<int>(std::lround(sum["load"]));
		if (const auto lb = Me().Buffs.find("load"); lb != Me().Buffs.end() && lb->second.Left > 0.0f)
			s.Load = static_cast<int>(std::lround(static_cast<float>(s.Load) * (1.0f + lb->second.Power)));
		s.CarryLog = s.Load / std::max(1, Weight(h.CutResource));
		s.CarryPlank = s.Load / std::max(1, Weight(h.CutOutput));
		s.Walk = h.WalkSpeed * x("walk");
		s.Run = h.RunSpeed * x("walk");
		s.Carry = h.CarrySpeed * std::max(0.2f, 1.0f + sum["carry"]);
		if (sum["carryFree"] >= 1.0f) s.Carry = std::max(s.Carry, s.Walk);   // Manos rapidas: a load does not slow
		if (const auto wb = Me().Buffs.find("walk"); wb != Me().Buffs.end() && wb->second.Left > 0.0f) s.Carry *= 1.0f + wb->second.Power;   // the tomato: carrying too
		s.Sale = x("sale") * (1.0f + Data->Rounds.Remembers * static_cast<float>(Rounds.Done));
		s.SaleLucky = std::clamp(sum["saleLucky"], 0.0f, 1.0f);
		s.SaleJackpot = std::clamp(sum["saleJackpot"], 0.0f, 1.0f);
		s.Window = h.TimingWindow;
		s.StreakCap = h.StreakCap;
		s.Chain = h.ChainChance;
		s.SawPlanks = h.SawPlanks;
		s.BotSpeed = h.BotSpeed * x("botSpeed");
		s.BotDamage = h.BotDamage * x("botDamage");
		s.BotCarry = h.BotCarry + static_cast<int>(std::lround(sum["botCarry"]));
		s.BotGather = x("botGather");
		s.CapPorter = h.BotCap + static_cast<int>(std::lround(sum["capPorter"]));
		s.CapMason = h.BotCap + static_cast<int>(std::lround(sum["capMason"]));
		s.CapFeller = h.BotCap + static_cast<int>(std::lround(sum["capFeller"]));
		// what the goals built provide the automatons (house F3: battery 240 s, 6 places, axes): the largest counts
		s.BotBattery = h.BotBattery;
		s.BotRecharge = rechargeBase / x("botCharge");
		s.BotSaw = x("botSaw");
		s.ChargerSlots = h.ChargerSlots;
		for (const SiteInstance& st : Sites)
		{
			if (!st.Built) continue;
			for (const auto& [k, v] : st.Target->Provides)
			{
				if (k == "battery") s.BotBattery = std::max(s.BotBattery, v);
				else if (k == "chargerSlots") s.ChargerSlots = std::max(s.ChargerSlots, static_cast<int>(std::lround(v)));
				else if (k == "botAxe") s.BotAxe = std::max(s.BotAxe, v);
			}
		}
		s.ChargerSlots = std::min(s.ChargerSlots, static_cast<int>(h.ChargerSpots.size()));
		s.BotBattery += sum["battery"];   // the workshop complete: + seconds over what the phases provide
		s.Comfort = comfort;
		s.NightShare = h.NightShare + h.NightSharePerComfort * static_cast<float>(comfort) + sum["restShare"] + Data->Hours.LanternShare * static_cast<float>(LanternsLit());
		s.NightCap = h.NightCap + sum["restCap"];
		// the kitchen: the jars, the table, the hearth and the room complete
		s.CropSale = sum["cropSale"];
		s.BuffPower = sum["buffPower"];
		s.Dishes = sum["dishes"] > 0.5f;
		s.DishSeconds = h.Garden.DishSeconds + sum["dishSeconds"];
		return s;
	}

	// ---- the house that fills up (propuesta-casa-y-dormir.md 4, option B; decisiones 2026-12-22 22-25)

	bool Game::RoomOpen(const std::string& room) const
	{
		const Hands::Room* r = Data->Hand.FindRoom(room);
		return r && !r->Closed && GateOpen(r->After);
	}

	bool Game::OwnsPiece(const std::string& id, const std::string& extra) const
	{
		// (a piece counts only while its room is open: the closed kitchen's are never there)
		const Hands::Furniture* f = Data->Hand.FindFurniture(id);
		return f && RoomOpen(f->Room) && (id == extra || Furniture.count(id) > 0 || f->Cost <= 0.0);
	}

	bool Game::HasFurniture(const std::string& id) const { return OwnsPiece(id, ""); }

	bool Game::RoomComplete(const std::string& room) const
	{
		const Hands::Room* r = Data->Hand.FindRoom(room);
		if (!r || r->Pieces.empty() || !RoomOpen(room)) return false;
		for (const std::string& id : r->Pieces)
			if (!HasFurniture(id)) return false;
		return true;
	}

	bool Game::FurnitureShown(const std::string& id) const
	{
		if (!HasFurniture(id)) return false;
		for (const Hands::Furniture& f : Data->Hand.FurnitureList)
			if (f.Replaces == id && HasFurniture(f.Id)) return false;
		return true;
	}

	FurnitureOffer Game::OfferFurniture(const std::string& id) const
	{
		FurnitureOffer o;
		o.Def = Data->Hand.FindFurniture(id);
		if (!o.Def) return o;
		o.Room = Data->Hand.FindRoom(o.Def->Room);
		o.Cost = o.Def->Cost;
		o.Open = RoomOpen(o.Def->Room);
		o.Owned = HasFurniture(id);
		if (o.Room && o.Room->Closed) o.Gate = o.Room->Later;
		else if (o.Room && !GateOpen(o.Room->After)) o.Gate = o.Room->After;
		o.Affordable = !o.Owned && o.Open && static_cast<double>(Count("coin")) >= o.Cost;
		return o;
	}

	bool Game::BuyFurniture(const std::string& id)
	{
		const Ordered said(*this, "buyFurniture", { id });
		const FurnitureOffer o = OfferFurniture(id);
		if (!o.Def || !o.Affordable) return false;
		Stock["coin"] -= static_cast<int>(std::llround(o.Cost));
		Furniture.insert(id);
		return true;
	}

	bool Game::FurnitureSpot(const std::string& id, glm::vec2& at, float& yawDegrees) const
	{
		const auto it = FurnitureSpots.find(id);
		if (it == FurnitureSpots.end()) return false;
		at = it->second.At;
		yawDegrees = it->second.Yaw;
		return true;
	}

	void Game::Earn(long long coins, bool byYou)
	{
		if (coins == 0) return;
		Stock["coin"] += static_cast<int>(coins);
		CoinsEarned += static_cast<int>(coins);
		(byYou ? SoldByYou : SoldAlone) += coins;
		// the night's pot fills while its time runs: the first cap seconds after the last sleep (then it stops; it never empties)
		if (Clock - DayStart.Clock < Stats().NightCap) NightBase += static_cast<double>(coins);
	}

	long long Game::NightValue() const
	{
		return static_cast<long long>(std::floor(NightBase * static_cast<double>(Stats().NightShare) + 1e-3));   // (+1e-3: 0.16f x 6000 is 959.99997)
	}

	float Game::NightFill() const
	{
		return std::clamp((Clock - DayStart.Clock) / std::max(Stats().NightCap, 1.0f), 0.0f, 1.0f);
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
			if (Owns(t.Id) && DamageOf(t) * t.MultOn(material) > most + 1e-4f) { most = DamageOf(t) * t.MultOn(material); best = t.Id; }
		return best;
	}

	bool Game::CanStrike(int node) const
	{
		return node >= 0 && node < static_cast<int>(Nodes.size()) && Nodes[static_cast<size_t>(node)].State == NodeState::Standing && HeldTool().Role != "fish" &&
			ZoneOpen(Nodes[static_cast<size_t>(node)].Zone) && GateOpen(Nodes[static_cast<size_t>(node)].Rule->After) && !Full(node);
	}

	int Game::Weight(const std::string& resource) const
	{
		const auto it = Data->Econ.CarryWeight.find(resource);
		return it == Data->Econ.CarryWeight.end() ? 0 : it->second;
	}

	int Game::LoadNow() const
	{
		int load = Me().CarriedLogs * Weight(Data->Hand.CutResource) + Me().CarriedPlanks * Weight(Data->Hand.CutOutput);
		for (const auto& [res, n] : Me().Carried) load += n * Weight(res);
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
			if (Weight(res) > 0 && Room(res) < YieldOf(n, count)) return true;
		return false;
	}

	StrikeResult Game::Strike(int node, float critRoll, float multiplier, float chainRoll, const LuckRolls& luck)
	{
		const Ordered said(*this, "strike", { node, critRoll, multiplier, chainRoll, luck.Fortune, luck.Golden, luck.Weak });
		StrikeResult r;
		if (!CanStrike(node)) return r;
		NodeInstance& n = Nodes[static_cast<size_t>(node)];
		const HandStats s = Stats();
		const Hands& h = Data->Hand;
		r.Struck = true;
		if (!n.Rule->Plant) NoteCrack(false, node);
		r.Crit = luck.Weak || critRoll < s.Crit;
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
			Earn(coins, true);
			r.Gained["coin"] += coins;
		};
		if (!n.Rule->Plant)
		{
			// a vein: a yield, and with continuous overflow one more for each whole health the strike did beyond, while it fits in the arms
			std::map<std::string, int> yields;
			int times = 0;
			do
			{
				for (const auto& [res, count] : n.Rule->Yield) yields[res] += YieldOf(n, count);
				++times;
				n.Health += n.Rule->Health;
				if (!n.Rule->OverflowContinuous) break;
				bool fits = true;
				for (const auto& [res, count] : n.Rule->Yield)
					if (Weight(res) > 0 && Room(res) < yields[res] + YieldOf(n, count)) fits = false;
				if (!fits) break;
			} while (n.Health <= 1e-4f);
			n.Health = n.Rule->Health;   // a vein: it keeps giving (what is left over of a strike that did not fit is lost)
			r.Overflow = times - 1;
			// what has a weight goes into the arms, like a log (propuesta-piedra-y-tala.md 2b); the rest into the stock
			for (const auto& [res, count] : yields) { (Weight(res) > 0 ? Me().Carried[res] : Stock[res]) += count; r.Gained[res] += count; }
			golden(value(yields));
			if (n.Rule->Tuft())
			{
				// grass: down to its stubble; with a sickle, the ones beside it go in the same stroke while they fit in the arms
				ToStump(node);
				const float reach = HeldTool().ReapTufts;
				for (size_t i = 0; i < Nodes.size() && reach > 0.0f; ++i)
				{
					NodeInstance& m = Nodes[i];
					if (m.Rule != n.Rule || glm::length(m.At - n.At) > reach || !CanStrike(static_cast<int>(i))) continue;
					for (const auto& [res, count] : m.Rule->Yield)
					{
						const int got = YieldOf(m, count);
						(Weight(res) > 0 ? Me().Carried[res] : Stock[res]) += got;
						r.Gained[res] += got;
					}
					m.Health = m.Rule->Health;
					ToStump(static_cast<int>(i));
				}
			}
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

	void Game::Fell(int node, int extra, StrikeResult& r, bool byBot)
	{
		NodeInstance& n = Nodes[static_cast<size_t>(node)];
		++Felled;
		n.ByBot = byBot;
		std::map<std::string, int> gained;
		for (const auto& [res, count] : n.Rule->Yield)
		{
			if (res == Data->Hand.CutResource) { n.Lying += count; continue; }   // the logs lie where it fell
			gained[res] += count;
		}
		n.Lying += extra;
		// the share of the last logs felled that the fellers felled (each log weighs 2 %): the automatons' part of every sale of wood
		for (int k = 0; k < n.Lying; ++k) BotLogShare += 0.02f * ((byBot ? 1.0f : 0.0f) - BotLogShare);
		n.State = Data->Hand.FallSeconds > 0.0f ? NodeState::Falling : NodeState::Fallen;
		n.Timer = Data->Hand.FallSeconds;
		n.Health = 0.0f;
		for (const auto& [res, count] : gained) { Stock[res] += count; r.Gained[res] += count; }
	}

	float Game::Timed(bool perfect)
	{
		const Hands& h = Data->Hand;
		if (!perfect) { Me().Streak = 0; return 1.0f; }
		Me().Streak = std::min(Me().Streak + 1, h.StreakCap);
		return h.TimingMultiplier * (1.0f + h.StreakBonus * static_cast<float>(Me().Streak - 1));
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
		if (c->Logs()) return Me().CarriedLogs;
		int n = 0;
		// (with the stone bench beside it, only the stone a house waits for goes down undressed)
		for (const std::string& r : c->Resources) n += Dressed(r) == r || r == Data->Hand.CutOutput ? Available(r) : std::min(Available(r), NeededNow(r));
		return n;
	}

	bool Game::CanChute(int site) const { return ChuteTakes(site) > 0; }

	int Game::Chute(int site)
	{
		const Ordered said(*this, "chute", { site });
		if (!CanChute(site)) return 0;
		const Hands::ChuteDef& c = *ChuteOf(site);
		if (c.Logs())
		{
			const int n = Me().CarriedLogs;
			RollDown(site, n);
			Me().CarriedLogs = 0;
			return n;
		}
		// T2, T3: the arms first, then the stock; one after another down the run (a few abreast when there are many)
		int n = 0;
		for (const std::string& r : c.Resources)
		{
			int take = 0;
			if (Dressed(r) != r && r != Data->Hand.CutOutput)
			{
				take = std::min(Available(r), NeededNow(r));
				int left = take;
				if (const auto it = Me().Carried.find(r); it != Me().Carried.end()) { const int a = std::min(left, it->second); it->second -= a; left -= a; if (it->second <= 0) Me().Carried.erase(it); }
				Stock[r] -= left;
				for (int i = 0; i < take; ++i, ++n) Sliding.push_back({ c.Seconds + 0.3f * static_cast<float>(n % 16), r, site });
				continue;
			}
			if (r == Data->Hand.CutOutput) { take += Me().CarriedPlanks; Me().CarriedPlanks = 0; }
			if (r == Data->Hand.CutResource) { take += Me().CarriedLogs; Me().CarriedLogs = 0; }
			if (const auto it = Me().Carried.find(r); it != Me().Carried.end()) { take += it->second; Me().Carried.erase(it); }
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

	// ---- the automatons by trade (economia-progresion-v3.md 5; decisiones 2026-12-22 5-8)

	bool Game::IsWood(const std::string& resource) const
	{
		const Hands& h = Data->Hand;
		if (resource == h.CutResource || resource == h.CutOutput) return true;
		for (const Hands::Recipe& r : h.Recipes)
			if (r.Output == resource && (r.Input == h.CutResource || r.Input == h.CutOutput)) return true;
		return false;
	}

	void Game::AddBotShare(double coins)
	{
		BotEarnedFraction += coins;
		const long long whole = static_cast<long long>(std::floor(BotEarnedFraction));
		BotEarned += whole;
		BotEarnedFraction -= static_cast<double>(whole);
	}

	int Game::BotCount(const std::string& kind) const
	{
		int n = 0;
		for (const Bot& b : Bots) n += b.Kind == kind;
		return n;
	}

	int Game::BotCap(const std::string& kind) const
	{
		const Economy::BotKind* k = Data->Econ.FindBotKind(kind);
		if (!k) return 0;
		const int given = LampBots(kind);
		if (k->Cap > 0) return k->Cap + given;   // fixed (the sawyer: one bench)
		const int more = given + LampCap();
		const HandStats s = Stats();
		if (k->CapStat == "capPorter") return s.CapPorter + more;
		if (k->CapStat == "capMason") return s.CapMason + more;
		if (k->CapStat == "capFeller") return s.CapFeller + more;
		return Data->Hand.BotCap;
	}

	bool Game::BotOpen(const std::string& kind) const
	{
		const Economy::BotKind* k = Data->Econ.FindBotKind(kind);
		return k && GateOpen(k->After) && (kind != Data->Hours.LanternBot || !Hours.Lit.empty()) && (kind != Data->Clay.Bot || (Data->Clay.There && Clay.Built)) && (kind != Data->Hand.Garden.Gardener || (GardenOpen() && BedsOwned() > 0));
	}

	double Game::BotCost(const std::string& kind) const
	{
		const Economy::BotKind* k = Data->Econ.FindBotKind(kind);
		return k ? std::round(k->Cost * std::pow(Data->Econ.BotGrowth, std::max(BotCount(kind) - LampBots(kind), 0)) * TradeFactor("")) : 0.0;
	}

	bool Game::CanBuyBot(const std::string& kind) const
	{
		return BotOpen(kind) && BotCount(kind) < BotCap(kind) && static_cast<double>(Count("coin")) >= BotCost(kind);
	}

	bool Game::BuyBot(const std::string& kind)
	{
		const Ordered said(*this, "buyBot", { kind });
		if (!CanBuyBot(kind)) return false;
		Stock["coin"] -= static_cast<int>(BotCost(kind));
		WakeBot(kind);
		return true;
	}

	void Game::WakeBot(const std::string& kind)
	{
		Bot b;
		b.Kind = kind;
		b.Battery = Stats().BotBattery;
		// out of the workshop in front of the station, a step apart
		const int n = static_cast<int>(Bots.size());
		const glm::vec2 local(-2.4f + 1.6f * static_cast<float>(n % 4), 1.9f);
		b.At = StationAt + glm::vec2(std::cos(StationYaw) * local.x + std::sin(StationYaw) * local.y, -std::sin(StationYaw) * local.x + std::cos(StationYaw) * local.y);
		b.Last = b.At;
		b.Yaw = StationYaw;
		Bots.push_back(b);
	}

	int Game::LyingLogs(bool byBotOnly) const
	{
		int n = 0;
		for (const NodeInstance& nd : Nodes)
			if ((nd.State == NodeState::Fallen || nd.State == NodeState::Falling) && (!byBotOnly || nd.ByBot)) n += nd.Lying;
		return n;
	}

	bool Game::PortersBehind() const
	{
		return BotCount("feller") > 0 && LyingLogs(true) > Data->Hand.LyingWarn;
	}

	glm::vec2 Game::ChargerSpot(int slot) const
	{
		const auto& spots = Data->Hand.ChargerSpots;
		const glm::vec2 l = slot >= 0 && slot < static_cast<int>(spots.size()) ? spots[static_cast<size_t>(slot)] : glm::vec2(0.0f);
		return StationAt + glm::vec2(std::cos(StationYaw) * l.x + std::sin(StationYaw) * l.y, -std::sin(StationYaw) * l.x + std::cos(StationYaw) * l.y);
	}

	glm::vec2 Game::QueueSpot(int place) const
	{
		const glm::vec2 l = Data->Hand.QueueAt + glm::vec2(-2.7f + 0.9f * static_cast<float>(place % 7), 0.9f * static_cast<float>(place / 7));
		return StationAt + glm::vec2(std::cos(StationYaw) * l.x + std::sin(StationYaw) * l.y, -std::sin(StationYaw) * l.x + std::cos(StationYaw) * l.y);
	}

	int Game::ChargersBusy() const
	{
		int n = 0;
		for (int b : SlotBot) n += b >= 0;
		return n;
	}

	bool Game::ChargerServes(int charger, const std::string& kind) const
	{
		if (charger <= 0) return true;   // the station serves every trade
		if (charger > static_cast<int>(Posts.size())) return false;
		const PostInstance& p = Posts[static_cast<size_t>(charger - 1)];
		return p.Built && std::find(p.Def->Kinds.begin(), p.Def->Kinds.end(), kind) != p.Def->Kinds.end();
	}

	int Game::ChargerPlaces(int charger, const HandStats& s) const
	{
		if (charger <= 0) return std::min(s.ChargerSlots, static_cast<int>(SlotBot.size()));
		return static_cast<int>(Posts[static_cast<size_t>(charger - 1)].SlotBot.size());
	}

	glm::vec2 Game::ChargerSpotOf(int charger, int slot) const
	{
		if (charger <= 0) return ChargerSpot(slot);
		const PostInstance& p = Posts[static_cast<size_t>(charger - 1)];
		const auto& spots = Data->Econ.PostSpots;
		const glm::vec2 l = slot >= 0 && slot < static_cast<int>(spots.size()) ? spots[static_cast<size_t>(slot)] : glm::vec2(0.0f);
		return p.At + glm::vec2(std::cos(p.Yaw) * l.x + std::sin(p.Yaw) * l.y, -std::sin(p.Yaw) * l.x + std::cos(p.Yaw) * l.y);
	}

	glm::vec2 Game::QueueSpotOf(int charger, int place) const
	{
		if (charger <= 0) return QueueSpot(place);
		const PostInstance& p = Posts[static_cast<size_t>(charger - 1)];
		const glm::vec2 l = Data->Econ.PostQueueAt + glm::vec2(-1.6f + 0.8f * static_cast<float>(place % 5), 0.8f * static_cast<float>(place / 5));
		return p.At + glm::vec2(std::cos(p.Yaw) * l.x + std::sin(p.Yaw) * l.y, -std::sin(p.Yaw) * l.x + std::cos(p.Yaw) * l.y);
	}

	int Game::ChargerBusy(int charger) const
	{
		const std::vector<int>& slots = charger <= 0 ? SlotBot : Posts[static_cast<size_t>(charger - 1)].SlotBot;
		int n = 0;
		for (int b : slots) n += b >= 0;
		return n;
	}

	int Game::PostIndex(const std::string& id) const
	{
		for (size_t i = 0; i < Posts.size(); ++i) if (Posts[i].Def->Id == id) return static_cast<int>(i);
		return -1;
	}

	bool Game::PostOpen(int post) const
	{
		return post >= 0 && post < static_cast<int>(Posts.size()) && GateOpen(Posts[static_cast<size_t>(post)].Def->After);
	}

	bool Game::CanBuyPost(int post) const
	{
		return PostOpen(post) && !Posts[static_cast<size_t>(post)].Built && static_cast<double>(Count("coin")) >= Posts[static_cast<size_t>(post)].Def->Cost;
	}

	bool Game::BuyPost(int post)
	{
		const Ordered said(*this, "buyPost", { post });
		if (!CanBuyPost(post)) return false;
		PostInstance& p = Posts[static_cast<size_t>(post)];
		Stock["coin"] -= static_cast<int>(p.Def->Cost);
		p.Built = true;
		return true;
	}

	glm::vec2 Game::WaitSpot(const Bot& b, int self) const
	{
		// the gardener stays among its beds
		if (b.Kind == Data->Hand.Garden.Gardener)
			for (size_t i = 0; i < Beds.size(); ++i) if (BedUsable(static_cast<int>(i)) && Beds[i].Owned) return BesideBed(static_cast<int>(i));
		// by the nearest built post of its trade (as the crow flies), a little behind its queue; else beside the station's queue
		int best = 0;
		float bestD = 1e9f;
		for (int c = 1; c < Chargers(); ++c)
			if (ChargerServes(c, b.Kind))
			{
				const float d = glm::length(Posts[static_cast<size_t>(c - 1)].At - b.At);
				if (d < bestD) { bestD = d; best = c; }
			}
		return best > 0 ? QueueSpotOf(best, 5 + self % 5) : QueueSpot(14 + self % 7);
	}

	bool Game::HasWork(const Bot& b) const
	{
		if (b.Kind == "sawyer") return BenchSite() >= 0;
		if (b.Kind == Data->Hours.LanternBot) return LanternWork(static_cast<int>(&b - Bots.data()));
		if (b.Kind == Data->Clay.Bot) return PotterJobNow() >= 0;
		if (b.Kind == Data->Hand.Garden.Gardener) return GardenerBed(b) >= 0;
		const bool porters = BotCount("porter") > 0;
		for (const NodeInstance& n : Nodes)
		{
			if (!ZoneOpen(n.Zone)) continue;
			const bool lying = (n.State == NodeState::Fallen || n.State == NodeState::Falling) && n.Lying > 0;
			if (b.Kind == "porter" && lying) return true;
			if (b.Kind == "feller" && ((n.State == NodeState::Standing && n.Rule->Plant) || (!porters && lying && n.ByBot))) return true;
			if (b.Kind == "mason" && !n.Rule->Plant && n.Rule->Yield.count("stone")) return true;
		}
		if (b.Kind == "porter")
		{
			// the pile's planks to the box while there is no T2
			for (size_t i = 0; i < Sites.size(); ++i)
				if (const Hands::ChuteDef* c = ChuteOf(static_cast<int>(i)); c && !c->Logs() && std::find(c->Resources.begin(), c->Resources.end(), Data->Hand.CutOutput) != c->Resources.end()) return false;
			int planks = Count(Data->Hand.CutOutput);
			for (const Hands::Recipe& r : Data->Hand.Recipes) if (r.Input == Data->Hand.CutOutput) planks += Count(r.Output);
			return planks > 0;
		}
		return false;
	}

	int Game::AutoLevelOf(const std::string& goal) const
	{
		const auto it = AutoLevel.find(goal);
		return it == AutoLevel.end() ? 0 : it->second;
	}

	double Game::AutoLevelCost(const std::string& goal) const
	{
		for (const Hands::Recipe& r : Data->Hand.AutoRecipes)
			if (r.Goal == goal && r.Levels > 0 && AutoLevelOf(goal) < r.Levels)
				return std::round(r.LevelCost * std::pow(r.LevelGrowth, AutoLevelOf(goal) + 1));
		return 0.0;
	}

	bool Game::CanUpgradeAuto(const std::string& goal) const
	{
		const double cost = AutoLevelCost(goal);
		return Built(goal) && cost > 0.0 && static_cast<double>(Count("coin")) >= cost;
	}

	bool Game::UpgradeAuto(const std::string& goal)
	{
		const Ordered said(*this, "upgradeAuto", { goal });
		if (!CanUpgradeAuto(goal)) return false;
		Stock["coin"] -= static_cast<int>(AutoLevelCost(goal));
		++AutoLevel[goal];
		return true;
	}

	float Game::AutoPerMinute(const std::string& goal, int extraLevels) const
	{
		for (const Hands::Recipe& r : Data->Hand.AutoRecipes)
			if (r.Goal == goal && r.Seconds > 0.0f) return 60.0f / r.Seconds * static_cast<float>(1 + (AutoLevelOf(goal) + extraLevels) * r.PerLevel);
		return 0.0f;
	}

	bool Game::CanSleep() const { return GateOpen(Data->Hand.BedAfter); }

	DaySummary Game::Today() const
	{
		DaySummary d;
		d.Day = Day;
		d.Coins = CoinsEarned - DayStart.Coins;
		d.BotCoins = BotEarned - DayStart.BotCoins;
		d.SoldByYou = SoldByYou - DayStart.SoldByYou;
		d.SoldAlone = SoldAlone - DayStart.SoldAlone;
		d.Night = NightValue();
		d.Felled = Felled - DayStart.Felled;
		d.BotFelled = BotFelled - DayStart.BotFelled;
		d.Stones = BotStones - DayStart.Stones;
		d.Seconds = Clock - DayStart.Clock;
		for (size_t i = 0; i < Sites.size(); ++i)
			if (Sites[i].Built && !(i < DayStart.Built.size() && DayStart.Built[i])) d.Built.push_back(Sites[i].Target->Id);
		return d;
	}

	DaySummary Game::Sleep()
	{
		const Ordered said(*this, "sleep", {});
		DaySummary d = Today();
		if (!CanSleep()) return d;
		// the night (propuesta-casa-y-dormir.md 4.2): its pot paid whole; it is not earned again into the next night's pot
		Stock["coin"] += static_cast<int>(d.Night);
		CoinsEarned += static_cast<int>(d.Night);
		NightBase = 0.0;
		if (Data->Hand.SleepRecharge)
		{
			// (decisiones 2026-12-22 9, replaced by 23: the station and the posts charge them) every automaton recharged
			const HandStats s = Stats();
			for (Bot& b : Bots)
			{
				if (b.Battery < s.BotBattery - 1e-3f || b.Task == BotTask::Queue || b.Task == BotTask::Charge || b.Task == BotTask::ToCharge) ++d.Recharged;
				b.Battery = s.BotBattery;
				if (b.Task == BotTask::Queue || b.Task == BotTask::Charge || b.Task == BotTask::ToCharge)
				{
					b.Task = BotTask::Idle;
					b.Timer = 0.0f;
					b.Route.clear();
				}
				b.Slot = -1;
			}
			ChargeQueue.clear();
			std::fill(SlotBot.begin(), SlotBot.end(), -1);
			for (PostInstance& p : Posts) { p.Queue.clear(); std::fill(p.SlotBot.begin(), p.SlotBot.end(), -1); }
		}
		EndHours();
		++Day;
		DayTime = Data->Hand.Day.Seconds(Data->Hand.Day.Wake);   // (whatever the hour, one wakes in the morning)
		DayStart.Clock = Clock;
		DayStart.Coins = CoinsEarned;
		DayStart.BotCoins = BotEarned;
		DayStart.SoldByYou = SoldByYou;
		DayStart.SoldAlone = SoldAlone;
		DayStart.Felled = Felled;
		DayStart.BotFelled = BotFelled;
		DayStart.Stones = BotStones;
		DayStart.Built.assign(Sites.size(), false);
		for (size_t i = 0; i < Sites.size(); ++i) DayStart.Built[i] = Sites[i].Built;
		for (PlayerState& p : Players) if (p.Waits == Together::Bed) p.Waits = Together::Nothing;
		BedClock = 0.0f;
		TradeChanged = false;
		LastNight = d;
		return d;
	}

	int Game::BenchSite() const
	{
		// the station that cuts the logs now (the improved bench once built)
		const Hands::Recipe* r = ActiveRecipe(Data->Hand.CutOutput);
		if (!r) return -1;
		for (size_t i = 0; i < Sites.size(); ++i)
			if (Sites[i].Built && Sites[i].Def->Id == r->Station) return static_cast<int>(i);
		return -1;
	}

	void Game::SellAtBox(const std::string& resource, int count, bool bot)
	{
		const double v = ArrivalValue(resource) * static_cast<double>(count);
		CoinFraction += v;
		const int whole = static_cast<int>(std::floor(CoinFraction));
		CoinFraction -= whole;
		Earn(whole, false);
		if (bot) AddBotShare(v);
		else if (IsWood(resource)) AddBotShare(v * static_cast<double>(BotLogShare));
	}

	bool Game::SetRoute(Bot& b, glm::vec2 to)
	{
		if (!Nav) return false;
		const auto open = [this](const std::string& g) { return GateOpen(g); };
		std::vector<glm::vec2> route;
		bool ok = Nav->Route(b.At, to, open, route);
		if (!ok && glm::length(b.Last - b.At) > 0.05f)
		{
			// off the graph half-way (its battery ran out on a leg): back to the last point of its way first
			ok = Nav->Route(b.Last, to, open, route);
			if (ok) route.insert(route.begin(), b.Last);
		}
		if (!ok) return false;
		b.Route = route;
		if (LogRoutes)
		{
			std::vector<glm::vec2> r{ b.At };
			r.insert(r.end(), route.begin(), route.end());
			RoutesTaken.push_back(std::move(r));
		}
		return true;
	}

	bool Game::Walk(Bot& b, float dt, float speed)
	{
		float step = speed * dt;
		const float reach = b.Task == BotTask::ToWork || b.Task == BotTask::Deliver ? Data->Hand.BotReach : 0.05f;
		while (!b.Route.empty() && step > 0.0f)
		{
			const glm::vec2 to = b.Route.front();
			const glm::vec2 d = to - b.At;
			const float len = glm::length(d);
			if (len > 1e-4f) b.Yaw = std::atan2(d.x, d.y);
			// the last leg ends within reach of what it works (it stands beside a tree, not in it)
			const float stop = b.Route.size() == 1 ? std::min(reach, len) : 0.0f;
			if (len - stop <= step)
			{
				b.At += len > 1e-4f ? d * ((len - stop) / len) : glm::vec2(0.0f);
				step -= len - stop;
				if (stop <= 0.0f) b.Last = to;
				b.Route.erase(b.Route.begin());
			}
			else
			{
				b.At += d * (step / len);
				step = 0.0f;
			}
		}
		return b.Route.empty();
	}

	void Game::GoCharge(Bot& b)
	{
		b.Task = BotTask::ToCharge;
		b.Target = -1;
		b.Solo = b.Planks = false;
		b.Timer = 0.0f;
		// the nearest charger with a free place that serves its trade, by the length of the way; none free: the nearest that serves it
		int charger = 0;
		if (Chargers() > 1 && Nav)
		{
			const HandStats s = Stats();
			const auto open = [this](const std::string& g) { return GateOpen(g); };
			const std::vector<float> dist = Nav->Distances(b.At, open);
			float bestFree = 1e9f, bestAny = 1e9f;
			int free = -1, any = 0;
			for (int c = 0; c < Chargers(); ++c)
			{
				if (!ChargerServes(c, b.Kind)) continue;
				float d = Nav->Via(dist, QueueSpotOf(c, 0));
				const glm::vec2 at = QueueSpotOf(c, 0);
				if (glm::length(at - b.At) < 30.0f && Nav->Straight(b.At, at)) d = std::min(d, glm::length(at - b.At));
				if (d >= 1e8f) continue;
				if (d < bestAny) { bestAny = d; any = c; }
				int inbound = 0;   // the others already on their way to it
				for (const Bot& o : Bots) inbound += &o != &b && o.Task == BotTask::ToCharge && o.Charger == c;
				const bool hasFree = ChargerBusy(c) + inbound < ChargerPlaces(c, s) && QueueOf(c).empty();
				if (hasFree && d < bestFree) { bestFree = d; free = c; }
			}
			charger = free >= 0 ? free : any;
		}
		b.Charger = charger;
		if (!SetRoute(b, QueueSpotOf(charger, 0))) b.Route.clear();
	}

	void Game::Decide(Bot& b, int self, const HandStats& s)
	{
		(void)s;
		b.Planks = b.Solo = false;
		b.Target = -1;
		b.Timer = 0.0f;
		b.Work = 0.0f;
		if (b.Kind == "sawyer")
		{
			const int bench = BenchSite();
			if (bench < 0) return;
			int k = 0;
			for (int j = 0; j < self; ++j) k += Bots[static_cast<size_t>(j)].Kind == "sawyer";
			const glm::vec2 spot = Sites[static_cast<size_t>(bench)].At + glm::vec2(-0.9f + 0.9f * static_cast<float>(k % 3), 1.3f + 0.9f * static_cast<float>(k / 3));
			if (SetRoute(b, spot)) { b.Target = bench; b.Task = BotTask::ToWork; }
			return;
		}
		if (b.Kind == Data->Clay.Bot) { DecidePotter(b); return; }
		if (b.Kind == Data->Hand.Garden.Gardener) { DecideGardener(b); return; }
		if (b.Kind == Data->Hours.LanternBot)
		{
			const int lantern = LanternFor(self);
			if (lantern >= 0 && SetRoute(b, Hours.Stand[static_cast<size_t>(lantern)])) { b.Target = lantern; b.Task = BotTask::ToWork; }
			return;
		}
		const auto open = [this](const std::string& g) { return GateOpen(g); };
		const std::vector<float> dist = Nav->Distances(b.At, open);
		const auto taken = [&](int node)
		{
			for (size_t j = 0; j < Bots.size(); ++j)
			{
				const Bot& o = Bots[j];
				if (static_cast<int>(j) == self || o.Target != node || (o.Task != BotTask::ToWork && o.Task != BotTask::Work)) continue;
				const bool picking = o.Kind == "porter" || o.Solo;
				if (b.Kind == "porter" ? picking : o.Kind == b.Kind) return true;
			}
			return false;
		};
		const bool porters = BotCount("porter") > 0;
		int best = -1, bestTier = 9;
		float bestD = 1e9f;
		for (size_t i = 0; i < Nodes.size(); ++i)
		{
			const NodeInstance& n = Nodes[i];
			if (!ZoneOpen(n.Zone)) continue;
			int tier = -1;
			const bool lying = (n.State == NodeState::Fallen || n.State == NodeState::Falling) && n.Lying > 0;
			if (b.Kind == "porter") { if (lying) tier = n.ByBot ? 1 : 0; }   // the player's logs first
			else if (b.Kind == "feller")
			{
				if (!porters && lying && n.ByBot) tier = 0;   // its own logs first when nobody takes them
				else if (n.State == NodeState::Standing && n.Rule->Plant)
					tier = Data->Hand.BotWoods.empty() || std::find(Data->Hand.BotWoods.begin(), Data->Hand.BotWoods.end(), n.Zone) != Data->Hand.BotWoods.end() ? 1 : 3;
				else if (!porters && lying) tier = 2;         // nothing stands: the ones somebody left
			}
			else if (b.Kind == "mason") { if (!n.Rule->Plant && n.Rule->Yield.count("stone")) tier = 0; }
			if (tier < 0) continue;
			if (taken(static_cast<int>(i)))
			{
				if (b.Kind != "mason") continue;
				tier = 1;   // a rock another mason strikes: only when every rock has one (two can share it)
			}
			if (tier > bestTier) continue;
			const float d = Nav->Via(dist, n.At);
			if (d >= 1e8f) continue;
			if (tier < bestTier || d < bestD) { best = static_cast<int>(i); bestD = d; bestTier = tier; }
		}
		if (best >= 0)
		{
			if (SetRoute(b, Nodes[static_cast<size_t>(best)].At))
			{
				b.Solo = b.Kind == "feller" && bestTier != 1 && bestTier != 3;
				b.Target = best;
				b.Task = BotTask::ToWork;
			}
			return;
		}
		// a porter with nothing lying: without T2 it takes the pile's planks to the box
		if (b.Kind == "porter")
		{
			bool t2 = false;
			for (size_t i = 0; i < Sites.size(); ++i)
				if (const Hands::ChuteDef* c = ChuteOf(static_cast<int>(i)); c && !c->Logs() && std::find(c->Resources.begin(), c->Resources.end(), Data->Hand.CutOutput) != c->Resources.end()) t2 = true;
			int planks = Count(Data->Hand.CutOutput);
			for (const Hands::Recipe& r : Data->Hand.Recipes) if (r.Input == Data->Hand.CutOutput) planks += Count(r.Output);
			if (!t2 && planks > 0 && SetRoute(b, PlankPileAt)) { b.Planks = true; b.Task = BotTask::ToWork; }
		}
	}

	void Game::ChooseDrop(Bot& b)
	{
		const Hands& h = Data->Hand;
		const auto open = [this](const std::string& g) { return GateOpen(g); };
		const std::vector<float> dist = Nav->Distances(b.At, open);
		b.Drop = BotDrop::None;
		b.DropSite = -1;
		glm::vec2 to{ 0.0f };
		float best = 1e9f;
		const auto consider = [&](BotDrop d, int site, glm::vec2 at)
		{
			float v = Nav->Via(dist, at);
			if (glm::length(at - b.At) < 30.0f && Nav->Straight(b.At, at)) v = std::min(v, glm::length(at - b.At));
			if (v < best) { best = v; b.Drop = d; b.DropSite = site; to = at; }
		};
		const auto chutesOf = [&](const std::string& res, BotDrop d)
		{
			for (size_t i = 0; i < Sites.size(); ++i)
				if (const Hands::ChuteDef* c = ChuteOf(static_cast<int>(i)); c && std::find(c->Resources.begin(), c->Resources.end(), res) != c->Resources.end())
					consider(d, static_cast<int>(i), Sites[i].At);
		};
		if (b.Cargo.count(h.CutResource))
		{
			chutesOf(h.CutResource, BotDrop::Chute);
			for (size_t i = 0; i < Sites.size(); ++i)
				if (Sites[i].Built && !h.Flume.Element.empty() && Sites[i].Def->Id == h.Flume.Element) consider(BotDrop::Flume, static_cast<int>(i), Sites[i].At);
			consider(BotDrop::Pile, -1, LogPileAt);
		}
		else if (b.Cargo.count("stone"))
		{
			// the house's pile while its phase needs stone (or T3, which feeds it); otherwise sold (T3 or the box)
			const int cur = SiteNeeding("stone");
			const bool needed = cur >= 0;
			if (needed) consider(BotDrop::House, cur, Sites[static_cast<size_t>(cur)].At);
			chutesOf("stone", BotDrop::StoneChute);
			if (!needed) consider(BotDrop::Box, -1, BoxAt);
		}
		else if (b.Cargo.count(Data->Clay.Input)) consider(BotDrop::Kiln, -1, Data->Clay.Front);
		else consider(BotDrop::Box, -1, BoxAt);
		if (b.Drop == BotDrop::None || !SetRoute(b, to))
		{
			b.Drop = BotDrop::None;
			b.Task = BotTask::Idle;
			b.Timer = 2.0f;
			return;
		}
		b.Task = BotTask::Deliver;
	}

	void Game::LeaveLoad(Bot& b)
	{
		const Hands& h = Data->Hand;
		for (const auto& [res, n] : b.Cargo)
		{
			if (n <= 0) continue;
			switch (b.Drop)
			{
			case BotDrop::Chute: RollDown(b.DropSite, n); break;
			case BotDrop::Flume:
				for (int k = 0; k < n; ++k) Floating.push_back(h.Flume.Seconds + 0.8f * static_cast<float>(k));
				break;
			case BotDrop::Pile: Stock[res] += n; break;
			case BotDrop::House:
			{
				const int give = std::min(n, MaterialNeeded(b.DropSite, res));
				Sites[static_cast<size_t>(b.DropSite)].Given[res] += give;
				BotStonesFed += give;
				if (n > give) SellAtBox(Dressed(res), n - give, true);
				break;
			}
			case BotDrop::StoneChute:
			{
				const Hands::ChuteDef* c = ChuteOf(b.DropSite);
				for (int k = 0; k < n; ++k) Sliding.push_back({ (c ? c->Seconds : 6.0f) + 0.3f * static_cast<float>(k), res, b.DropSite, true });
				break;
			}
			case BotDrop::Box: SellAtBox(res == "stone" ? Dressed(res) : res, n, res == "stone" || res == Data->Clay.Output || IsCrop(res)); break;
			case BotDrop::Kiln:
			{
				// (what no longer fits goes to the clay kept at home)
				const int in = std::clamp(KilnMost() - Clay.Loaded, 0, n);
				Clay.Loaded += in;
				if (n > in) Stock[res] += n - in;
				break;
			}
			default: Stock[res] += n; break;
			}
			if (res == h.CutResource) BotCarried += n;
			if (res == "stone") BotStones += n;
		}
		b.Cargo.clear();
		b.CargoByBot = 0;
		b.Drop = BotDrop::None;
		b.DropSite = -1;
		b.Solo = false;
	}

	void Game::TickBots(float dt, const HandStats& s)
	{
		if (Bots.empty() || !Nav) return;
		// sub-steps of at most a tenth of a second: the tests tick in strides of many seconds, the app at the frame rate
		const int n = std::max(1, static_cast<int>(std::ceil(dt / 0.1f - 1e-4f)));
		for (int k = 0; k < n; ++k) StepBots(dt / static_cast<float>(n), s);
	}

	void Game::StepBots(float dt, const HandStats& s)
	{
		const Hands& h = Data->Hand;
		// a free place at a charger (a charge done, or the house's F3 with more places): the first in its queue takes it
		const auto seat = [&](int c, int bi)
		{
			std::vector<int>& slots = SlotsOf(c);
			const int places = std::min(ChargerPlaces(c, s), static_cast<int>(slots.size()));
			for (int k = 0; k < places; ++k)
				if (slots[static_cast<size_t>(k)] < 0)
				{
					slots[static_cast<size_t>(k)] = bi;
					Bot& b = Bots[static_cast<size_t>(bi)];
					b.Slot = k;
					b.Charger = c;
					b.Task = BotTask::Charge;
					b.Timer = 0.0f;
					b.Route = { ChargerSpotOf(c, k) };
					return true;
				}
			return false;
		};
		for (int c = 0; c < Chargers(); ++c)
		{
			std::vector<int>& queue = QueueOf(c);
			while (!queue.empty() && seat(c, queue.front())) queue.erase(queue.begin());
			for (size_t q = 0; q < queue.size(); ++q) Bots[static_cast<size_t>(queue[q])].Route = { QueueSpotOf(c, static_cast<int>(q)) };
		}
		for (size_t i = 0; i < Bots.size(); ++i)
		{
			Bot& b = Bots[i];
			b.Working = false;
			// the battery runs down while it walks and works, not while it charges, queues or stands waiting for work
			if (b.Task != BotTask::Queue && b.Task != BotTask::Charge && !(b.Task == BotTask::Wait && b.Route.empty())) b.Battery -= dt;
			if (b.Task != BotTask::Idle && b.Task != BotTask::Wait) b.Idle = 0.0f;
			switch (b.Task)
			{
			case BotTask::Idle:
				if (b.Battery <= 0.0f && b.Load() == 0) { GoCharge(b); break; }
				b.Idle += dt;
				b.Timer -= dt;
				if (b.Timer > 0.0f) break;
				if (b.Load() > 0)
				{
					ChooseDrop(b);
					// no way from where it stands with a load: after three tries it steps back onto the last point of its way
					if (b.Task == BotTask::Idle && ++b.Stuck >= 3) { b.At = b.Last; b.Route.clear(); b.Stuck = 0; }
					else if (b.Task != BotTask::Idle) b.Stuck = 0;
					break;
				}
				if (HasWork(b)) Decide(b, static_cast<int>(i), s);
				if (b.Task != BotTask::Idle) break;
				b.Timer = 1.0f;   // nothing to do: it looks again in a second
				if (b.Idle >= h.BotWaitAfter)
				{
					// it goes to wait by its post or the station, looking for work on the way (never frozen where its last job ended)
					const glm::vec2 spot = WaitSpot(b, static_cast<int>(i));
					if (glm::length(spot - b.At) < 1.0f || SetRoute(b, spot)) { b.Task = BotTask::Wait; b.Look = h.BotWaitLook; }
					if (glm::length(spot - b.At) < 1.0f) b.Route.clear();
				}
				break;
			case BotTask::Wait:
				if (b.Battery <= 0.0f) { GoCharge(b); break; }
				Walk(b, dt, s.BotSpeed);
				b.Look -= dt;
				if (b.Look > 0.0f) break;
				b.Look = h.BotWaitLook;
				if (HasWork(b))
				{
					const std::vector<glm::vec2> way = b.Route;
					Decide(b, static_cast<int>(i), s);
					if (b.Task == BotTask::Wait) b.Route = way;   // nothing it can reach yet: it goes on waiting
				}
				break;
			case BotTask::ToWork:
				if (b.Battery <= 0.0f && b.Load() == 0) { GoCharge(b); break; }
				if (Walk(b, dt, s.BotSpeed)) { b.Task = BotTask::Work; b.Timer = 0.0f; }
				break;
			case BotTask::Work:
			{
				// the battery out: what it carries goes first, then to the charger
				if (b.Battery <= 0.0f)
				{
					b.Target = -1;
					if (b.Load() > 0) ChooseDrop(b);
					else GoCharge(b);
					break;
				}
				b.Working = true;
				const int t = b.Target;
				if (b.Kind == "sawyer")
				{
					const Hands::Recipe* rc = ActiveRecipe(h.CutOutput);
					if (BenchSite() < 0 || !rc) { b.Task = BotTask::Idle; break; }
					if (Count(h.CutResource) <= 0) { b.Working = false; b.Battery += dt; b.Timer = std::min(b.Timer, h.SawSeconds); break; }   // waits for logs, still
					b.Timer += dt * s.BotGather * s.BotSaw;
					if (b.Timer < h.SawSeconds) break;
					b.Timer -= h.SawSeconds;
					--Stock[h.CutResource];
					++SawyerLogs;
					int made = rc->PerInput;
					std::string out = h.CutOutput;
					// planed at once with the planer (economia-progresion-v3.md 5: "y cepillado si hay cepilladora")
					for (const Hands::Recipe& r2 : h.Recipes)
						if (r2.Input == h.CutOutput && r2.Seconds <= 0.0f && std::any_of(Sites.begin(), Sites.end(), [&](const SiteInstance& st) { return st.Built && st.Def->Id == r2.Station; })) { out = r2.Output; made *= r2.PerInput; break; }
					Stock[out] += made;
					// down T2 from the pile, sold at the box on arrival
					for (size_t k = 0; k < Sites.size(); ++k)
					{
						const Hands::ChuteDef* c = ChuteOf(static_cast<int>(k));
						if (!c || c->Logs() || std::find(c->Resources.begin(), c->Resources.end(), out) == c->Resources.end()) continue;
						int sent = 0;
						for (const std::string& r : c->Resources)
						{
							const int have = Count(r);
							Stock[r] -= have;
							for (int u = 0; u < have; ++u, ++sent) Sliding.push_back({ c->Seconds + 0.3f * static_cast<float>(sent % 16), r, static_cast<int>(k), false });
						}
						break;
					}
					break;
				}
				if (b.Kind == Data->Clay.Bot) { WorkPotter(b, dt, s); break; }
				if (b.Kind == Data->Hand.Garden.Gardener) { WorkGardener(b, dt, s); break; }
				if (b.Kind == Data->Hours.LanternBot)
				{
					b.Timer += dt;
					if (CanLight(t) && b.Timer < Data->Hours.LanternSeconds) break;
					LightLantern(t, true);   // (or it was lit by hand meanwhile, or it is day)
					b.Task = BotTask::Idle;
					b.Target = -1;
					b.Timer = 0.0f;
					break;
				}
				if (t < 0 || t >= static_cast<int>(Nodes.size())) { b.Task = BotTask::Idle; break; }
				NodeInstance& n = Nodes[static_cast<size_t>(t)];
				if (b.Kind == "feller" && !b.Solo)
				{
					if (n.State != NodeState::Standing || !ZoneOpen(n.Zone)) { b.Task = BotTask::Idle; b.Target = -1; break; }
					b.Timer += dt;
					while (b.Timer >= h.BotInterval)
					{
						b.Timer -= h.BotInterval;
						n.Health -= s.BotDamage * (n.Rule->Material == "wood" ? s.BotAxe * Data->Hand.BotWood : 1.0f);
						n.Shake = 0.2f;
						if (n.Health > 1e-4f) continue;
						const glm::vec2 away = n.At - b.At;
						if (glm::length(away) > 0.01f) n.FallYaw = std::atan2(-away.x, -away.y);
						StrikeResult r;
						Fell(t, 0, r, true);
						++BotFelled;
						if (BotCount("porter") == 0) { b.Solo = true; b.Timer = 0.0f; }   // nobody takes its logs: it carries them itself
						else { b.Task = BotTask::Idle; b.Target = -1; b.Timer = 0.0f; }
						break;
					}
					break;
				}
				if (b.Kind == "porter" && b.Planks)
				{
					// the pile's planks (planed first) for the box
					const int most = h.PlanksPerLoad * s.BotCarry;
					std::vector<std::string> order;
					for (const Hands::Recipe& r : h.Recipes) if (r.Input == h.CutOutput) order.push_back(r.Output);
					order.push_back(h.CutOutput);
					for (const std::string& r : order)
					{
						const int take = std::min(most - b.Load(), Count(r));
						if (take > 0) { Stock[r] -= take; b.Cargo[r] += take; }
					}
					b.Planks = false;
					if (b.Load() == 0) { b.Task = BotTask::Idle; break; }
					ChooseDrop(b);
					break;
				}
				if (b.Kind == "porter" || b.Solo)
				{
					// the logs taken one by one (pickSeconds; Manos de madera; a feller alone at soloCarryFactor of the pace)
					if (n.State == NodeState::Falling) break;   // it waits for it to come down
					const bool can = n.State == NodeState::Fallen && n.Lying > 0 && ZoneOpen(n.Zone);
					const int most = s.BotCarry;
					if (can && b.Load() < most)
					{
						b.Timer += dt * s.BotGather * (b.Kind == "porter" ? 1.0f : h.SoloCarry);
						if (b.Timer >= h.PickSeconds)
						{
							b.Timer -= h.PickSeconds;
							--n.Lying;
							++b.Cargo[h.CutResource];
							if (n.ByBot) ++b.CargoByBot;
							if (n.Lying == 0) ToStump(t);
						}
						if (b.Load() < most && n.Lying > 0) break;
					}
					b.Target = -1;
					if (b.Load() == 0) { b.Task = BotTask::Idle; b.Solo = false; b.Timer = 0.0f; break; }
					ChooseDrop(b);
					break;
				}
				if (b.Kind == "mason")
				{
					if (!ZoneOpen(n.Zone)) { b.Task = BotTask::Idle; break; }
					// a stone for each of the rock's health its strikes do (Manos de madera multiply them); its load: one, +stonesPerLoad a level of Cesta de mimbre
					const int most = h.BotCarry + h.StonesPerLoad * (s.BotCarry - h.BotCarry);
					b.Timer += dt;
					while (b.Timer >= h.BotInterval && b.Load() < most)
					{
						b.Timer -= h.BotInterval;
						b.Work += h.BotDamage * s.BotGather;
						n.Shake = 0.2f;
						while (b.Work >= n.Rule->Health && b.Load() < most)
						{
							b.Work -= n.Rule->Health;
							for (const auto& [res, count] : n.Rule->Yield) b.Cargo[res] += count;
						}
					}
					if (b.Load() >= most) { b.Target = -1; b.Work = 0.0f; ChooseDrop(b); }
					break;
				}
				b.Task = BotTask::Idle;
				break;
			}
			case BotTask::Deliver:
				if (Walk(b, dt, s.BotSpeed))
				{
					LeaveLoad(b);
					b.Task = BotTask::Idle;
					b.Timer = 0.0f;
					if (b.Battery <= 0.0f) GoCharge(b);
				}
				break;
			case BotTask::ToCharge:
				if (Walk(b, dt, s.BotSpeed) && !seat(b.Charger, static_cast<int>(i)))
				{
					b.Task = BotTask::Queue;
					std::vector<int>& queue = QueueOf(b.Charger);
					queue.push_back(static_cast<int>(i));
					b.Route = { QueueSpotOf(b.Charger, static_cast<int>(queue.size()) - 1) };
				}
				break;
			case BotTask::Queue:
				Walk(b, dt, s.BotSpeed);
				break;
			case BotTask::Charge:
				Walk(b, dt, s.BotSpeed);
				b.Working = true;
				b.Timer += dt;
				if (b.Timer >= s.BotRecharge)
				{
					b.Battery = s.BotBattery;
					if (std::vector<int>& slots = SlotsOf(b.Charger); b.Slot >= 0 && b.Slot < static_cast<int>(slots.size())) slots[static_cast<size_t>(b.Slot)] = -1;
					b.Slot = -1;
					b.Task = BotTask::Idle;
					b.Timer = 0.0f;
				}
				break;
			}
		}
	}

	bool Game::CanCut(int site) const
	{
		if (site < 0 || site >= static_cast<int>(Sites.size())) return false;
		const SiteInstance& st = Sites[static_cast<size_t>(site)];
		const Hands::Recipe* rc = Data->Hand.FindRecipe(st.Def->Id);
		if (!st.Built || !rc) return false;
		return st.Loaded > 0 || (rc->Input == Data->Hand.CutResource && Me().CarriedLogs > 0) || Count(rc->Input) > 0;
	}

	StrikeResult Game::Cut(int site, float critRoll)
	{
		const Ordered said(*this, "cut", { site, critRoll });
		StrikeResult r;
		if (!CanCut(site)) return r;
		const Hands& h = Data->Hand;
		SiteInstance& st = Sites[static_cast<size_t>(site)];
		const Hands::Recipe& rc = *h.FindRecipe(st.Def->Id);
		if (st.Loaded <= 0)
		{
			// the input onto the station: a log in the arms first
			if (rc.Input == h.CutResource && Me().CarriedLogs > 0) --Me().CarriedLogs;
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
		const Ordered said(*this, "pickUp", { node });
		if (!CanPickUp(node)) return 0;
		NodeInstance& n = Nodes[static_cast<size_t>(node)];
		const int take = std::min(n.Lying, Room(Data->Hand.CutResource));
		n.Lying -= take;
		Me().CarriedLogs += take;
		if (n.Lying == 0) ToStump(node);
		return take;
	}

	int Game::Drop()
	{
		const Ordered said(*this, "drop", {});
		const int n = Me().CarriedLogs;
		Stock[Data->Hand.CutResource] += n;
		Stock[Data->Hand.CutOutput] += Me().CarriedPlanks;
		for (const auto& [res, c] : Me().Carried) Stock[res] += c;
		Me().Carried.clear();
		Me().CarriedLogs = 0;
		Me().CarriedPlanks = 0;
		return n;
	}

	int Game::Available(const std::string& resource) const
	{
		int n = Count(resource);
		if (resource == Data->Hand.CutResource) n += Me().CarriedLogs;
		if (resource == Data->Hand.CutOutput) n += Me().CarriedPlanks;
		if (const auto it = Me().Carried.find(resource); it != Me().Carried.end()) n += it->second;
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
		if (!SiteOpen(site)) return false;
		const SiteInstance& st = Sites[static_cast<size_t>(site)];
		if (st.Target->Placed) return false;
		// the materials first, in parts (the house's stone pile)
		for (const auto& [mat, n] : st.Target->Materials)
			if (MaterialNeeded(site, mat) > 0 && Available(mat) > 0) return true;
		if (!MaterialsIn(site)) return false;
		const std::string& res = st.Target->Resource;
		// a work in coins is bought whole, as in every incremental: part of its price is never sunk in it
		if (res == "coin") return Count(res) >= st.Target->Amount - st.Delivered;
		return Count(res) + (res == Data->Hand.CutResource ? Me().CarriedLogs : 0) + (res == Data->Hand.CutOutput ? Me().CarriedPlanks : 0) > 0;
	}

	int Game::Deliver(int site)
	{
		const Ordered said(*this, "deliver", { site });
		Me().LastGiven.clear();
		if (!CanDeliver(site)) return 0;
		SiteInstance& st = Sites[static_cast<size_t>(site)];
		int materials = 0;
		for (const auto& [mat, n] : st.Target->Materials)
		{
			int need = MaterialNeeded(site, mat);
			const auto take = [&](int& from) { const int a = std::min(need, from); from -= a; need -= a; st.Given[mat] += a; Me().LastGiven[mat] += a; materials += a; };
			if (mat == Data->Hand.CutResource) take(Me().CarriedLogs);
			if (mat == Data->Hand.CutOutput) take(Me().CarriedPlanks);
			if (const auto it = Me().Carried.find(mat); it != Me().Carried.end()) { take(it->second); if (it->second == 0) Me().Carried.erase(it); }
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
			const int a = std::min(need, Me().CarriedLogs);
			Me().CarriedLogs -= a;
			need -= a;
			given += a;
		}
		if (res == Data->Hand.CutOutput)
		{
			const int a = std::min(need, Me().CarriedPlanks);
			Me().CarriedPlanks -= a;
			need -= a;
			given += a;
		}
		const int b = std::min(need, Count(res));
		Stock[res] -= b;
		given += b;
		st.Delivered += given;
		if (given > 0) Me().LastGiven[res] += given;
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
		return CanAfford(t->CraftCost);
	}

	bool Game::Craft(const std::string& tool, int site)
	{
		const Ordered said(*this, "craft", { site, tool });
		if (!CanCraft(tool, site)) return false;
		const Tool* t = Data->Hand.FindTool(tool);
		Pay(t->CraftCost);
		Owned.insert(tool);
		if (t->Role == "light") Me().LightOn = true;
		else Me().ToolId = tool;   // a tool just made is the active one (the director 2026-12-22)
		return true;
	}

	std::vector<std::string> Game::Slots() const
	{
		// hands.json's order (Owned is a set: alphabetical)
		std::vector<std::string> slots;
		for (const Tool& t : Data->Hand.Tools)
			if (Owns(t.Id) && t.Role != "light") slots.push_back(t.Id);
		return slots;
	}

	int Game::ActiveSlot() const
	{
		const std::vector<std::string> slots = Slots();
		for (size_t i = 0; i < slots.size(); ++i) if (slots[i] == Me().ToolId) return static_cast<int>(i);
		return 0;
	}

	bool Game::Select(const std::string& tool)
	{
		const Ordered said(*this, "select", { tool });
		if (!Owns(tool) || !Data->Hand.FindTool(tool) || Data->Hand.FindTool(tool)->Role == "light") return false;
		Me().ToolId = tool;
		return true;
	}

	bool Game::SelectSlot(int slot)
	{
		const std::vector<std::string> slots = Slots();
		if (slot < 0 || slot >= static_cast<int>(slots.size())) return false;
		Me().ToolId = slots[static_cast<size_t>(slot)];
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
		const Ordered said(*this, "saw", { node, critRoll, multiplier });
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
		Me().CarriedPlanks += s.SawPlanks;
		r.Gained[Data->Hand.CutOutput] = s.SawPlanks;
		if (n.Lying == 0) ToStump(node);
		return r;
	}

	int Game::ToolNeeds(const std::string& resource) const
	{
		int n = 0;
		if (resource == "coin") return n;
		for (const Tool& t : Data->Hand.Tools)
			if (const auto it = t.CraftCost.find(resource); it != t.CraftCost.end() && !Owns(t.Id) && !t.CraftAt.empty() && GateOpen(t.After)) n += it->second;
		return n;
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
		return st && GateOpen(st->After) && (st->Cost.empty() || Boxes.count(element) > 0);
	}

	bool Game::StallOffered(const std::string& element) const
	{
		const Economy::Stall* st = Data->Econ.FindStall(element);
		if (!st || st->Cost.empty() || Boxes.count(element) || !GateOpen(st->After)) return false;
		return element != Data->Mine.Box.Element || MineLit(Data->Mine.Box.Section);
	}

	bool Game::BuyStall(const std::string& element)
	{
		const Ordered said(*this, "buyStall", { element });
		if (!StallOffered(element) || !CanAfford(Data->Econ.FindStall(element)->Cost)) return false;
		Pay(Data->Econ.FindStall(element)->Cost);
		Boxes.insert(element);
		return true;
	}

	double Game::StallPrice(const std::string& resource, const Economy::Stall* at) const
	{
		const double box = UnitPrice(resource, Stats());
		if (!at) return box;
		const auto own = at->Prices.find(resource);
		// (its own price goes up with what makes everything sold pay more, as the box's)
		return own == at->Prices.end() ? box * static_cast<double>(at->Pays) : box * static_cast<double>(own->second) / static_cast<double>(Data->Econ.SalePrices.at(resource));
	}

	int Game::SaleCoins(bool carriedOnly, const Economy::Stall* at) const
	{
		const Economy& ec = Data->Econ;
		const auto [res, n] = SaleLot(carriedOnly);
		if (n <= 0 || !ec.SalePrices.count(res)) return 0;
		// Regateo, Marca de la isla: everything sold pays more (rounded to the nearest coin); the jars, more for a crop
		return static_cast<int>(std::lround(static_cast<double>(n) * StallPrice(res, at)));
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
		const auto arms = Me().Carried.find(r->Input);
		return std::max(0, Count(r->Input) - NeededNow(r->Input)) + (r->Input == Data->Hand.CutResource ? Me().CarriedLogs : 0) + (r->Input == Data->Hand.CutOutput ? Me().CarriedPlanks : 0) +
			(arms == Me().Carried.end() ? 0 : arms->second);
	}

	int Game::Queue(const std::string& output, int count)
	{
		const Ordered said(*this, "queue", { output, count });
		const Hands::Recipe* r = ActiveRecipe(output);
		if (!r) return 0;
		int n = std::min(count < 0 ? Queueable(output) : count, Queueable(output));
		const int queued = n;
		// the arms first
		if (r->Input == Data->Hand.CutResource) { const int a = std::min(n, Me().CarriedLogs); Me().CarriedLogs -= a; n -= a; }
		if (r->Input == Data->Hand.CutOutput) { const int a = std::min(n, Me().CarriedPlanks); Me().CarriedPlanks -= a; n -= a; }
		if (const auto it = Me().Carried.find(r->Input); it != Me().Carried.end()) { const int a = std::min(n, it->second); it->second -= a; n -= a; if (it->second <= 0) Me().Carried.erase(it); }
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
		return st.Built || (SiteOpen(site) && Count(st.Target->Resource) >= st.Target->Amount);
	}

	bool Game::Place(int site, glm::vec2 at, float yaw)
	{
		const Ordered said(*this, "place", { site, at.x, at.y, yaw });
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
		if (Me().CarriedLogs > 0) return { Data->Hand.CutResource, Me().CarriedLogs };
		if (Me().CarriedPlanks > 0) return { Data->Hand.CutOutput, Me().CarriedPlanks };
		for (const auto& [res, n] : Me().Carried)
			if (n > 0 && ec.SalePrices.count(res) && ToolNeeds(res) == 0) return { res, n };
		if (carriedOnly) return { "", 0 };
		for (const Economy::SaleItem& it : ec.SaleItems)
		{
			// the stock the current goal's materials still need stays (the house's stone is not sold from under it)
			const int n = Count(it.Resource) - NeededNow(it.Resource) - (it.Resource == Data->Clay.Output ? TilesKept() : 0) - ToolNeeds(it.Resource);
			const auto pr = ec.SalePrices.find(it.Resource);
			if (n > 0 && pr != ec.SalePrices.end() && pr->second > 0) return { it.Resource, it.PerUse > 0 ? std::min(it.PerUse, n) : n };
		}
		return { "", 0 };
	}

	std::map<std::string, int> Game::Sell(float luckyRoll, float jackpotRoll, bool carriedOnly, const Economy::Stall* at)
	{
		const Ordered said(*this, "sell", { luckyRoll, jackpotRoll, carriedOnly, at ? at->Element : std::string() });
		std::map<std::string, int> sold;
		const int plain = SaleCoins(carriedOnly, at);
		if (plain <= 0) return sold;
		const auto [res, n] = SaleLot(carriedOnly);
		const HandStats s = Stats();
		const Hands& h = Data->Hand;
		// Buena racha, Comprador generoso: the expected count of lucky units, rounded by the roll (never more than the lot)
		const auto units = [&](float chance, float roll, int most) { return roll >= 1.0f || chance <= 0.0f ? 0 : std::min(most, static_cast<int>(std::floor(static_cast<float>(n) * chance + roll))); };
		const int jackpot = units(s.SaleJackpot, jackpotRoll, n);
		const int lucky = units(s.SaleLucky, luckyRoll, n - jackpot);
		const double each = StallPrice(res, at);
		const int coins = static_cast<int>(std::lround(each * (static_cast<double>(n - lucky - jackpot) + lucky * h.SaleLuckyMultiplier + jackpot * h.SaleJackpotMultiplier)));
		sold[res] = n;
		if (Me().CarriedLogs > 0) Me().CarriedLogs = 0;
		else if (Me().CarriedPlanks > 0) Me().CarriedPlanks = 0;
		else if (const auto it = Me().Carried.find(res); it != Me().Carried.end() && it->second > 0) Me().Carried.erase(it);
		else Stock[res] -= n;
		Earn(coins, true);
		if (IsWood(res)) AddBotShare(coins * static_cast<double>(BotLogShare));
		Me().LastSale = { res, n, coins, lucky, jackpot };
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
		o.Cost = static_cast<int>(std::lround(static_cast<double>(o.Def->Cost) * std::pow(static_cast<double>(growth), o.Level) * TradeFactor(o.Def->Branch)));
		o.Affordable = !o.Maxed && !o.Locked && Count(o.Def->Resource) >= o.Cost;
		return o;
	}

	bool Game::Buy(const std::string& perk)
	{
		const Ordered said(*this, "buy", { perk });
		const PerkOffer o = Offer(perk);
		if (!o.Def || !o.Affordable) return false;
		Stock[o.Def->Resource] -= o.Cost;
		++PerkLevel[perk];
		return true;
	}

	void Game::StepCount(const Economy::Step& st, int& have, int& need) const
	{
		have = 0;
		need = st.Amount;
		if (st.Kind == "carry") { const auto it = Me().Carried.find(st.Target); have = it == Me().Carried.end() ? 0 : it->second; }
		else if (st.Kind == "earned") have = CoinsEarned;
		else if (st.Kind == "perks") for (const auto& [id, level] : PerkLevel) have += level;
		else if (st.Kind == "felled") have = Felled;
		else if (st.Kind == "crafted") have = Crafted;
		else if (st.Kind == "bots") have = BotCount(st.Target);
		else if (st.Kind == "harvested") have = Harvested;
		else if (st.Kind == "mined") have = Mine.Mined;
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

	bool Game::Choosing() const
	{
		if (StepsDone < kGuideSteps || HitoOpen("hito1")) return false;
		for (size_t i = 0; i < Sites.size(); ++i) if (Sites[i].Target->Work && SiteOpen(static_cast<int>(i))) return true;
		return false;
	}

	const Economy::Step* Game::CurrentStep() const
	{
		const auto& steps = Data->Econ.Steps;
		for (size_t i = static_cast<size_t>(StepsDone); i < steps.size(); ++i)
			if (StepsDone < kGuideSteps || (!StepMet(steps[i]) && StepOpen(steps[i]))) return &steps[i];
		return nullptr;
	}

	void Game::AdvanceSteps()
	{
		const auto& steps = Data->Econ.Steps;
		// the first minutes one after another (a later one met does the ones before); from then on the works are the player's to order: each its own
		const size_t guide = std::min(steps.size(), static_cast<size_t>(kGuideSteps));
		for (size_t i = static_cast<size_t>(StepsDone); i < guide; ++i)
			if (StepMet(steps[i])) StepsDone = static_cast<int>(i) + 1;
		if (StepsDone < kGuideSteps && WorksBuilt() > 0) StepsDone = kGuideSteps;
		while (StepsDone >= kGuideSteps && StepsDone < static_cast<int>(steps.size()) && StepMet(steps[static_cast<size_t>(StepsDone)])) ++StepsDone;
	}

	bool Game::StepOpen(const Economy::Step& st) const
	{
		if (st.Kind == "goal")
		{
			for (size_t i = 0; i < Sites.size(); ++i) if (Sites[i].Target->Id == st.Target) return SiteOpen(static_cast<int>(i));
			return false;
		}
		if (st.Kind == "hito") return HitoOffered(HitoIndex(st.Target));
		if (st.Kind == "tool") { const Tool* t = Data->Hand.FindTool(st.Target); return t && GateOpen(t->CraftAt) && GateOpen(t->After); }
		if (st.Kind == "bots") return BotOpen(st.Target);
		if (st.Kind == "harvested") return GardenOpen();
		if (st.Kind == "mined") return MineOpen();
		return true;
	}

	void Game::Tick(float dt)
	{
		const Ordered quiet(*this);   // (what goes on by itself is nobody's order)
		const As host(*this, 0);
		Clock += dt;
		DayTime = std::fmod(DayTime + dt, Data->Hand.Day.Length());
		LightLamps();
		TickHours(dt);
		TickElders(dt);
		TickClay(dt);
		TickCarpentry(dt);
		TickVillage(dt);
		AdvanceSteps();
		LyingIntegral += static_cast<double>(LyingLogs()) * static_cast<double>(dt);
		const Hands& h = Data->Hand;
		const HandStats stats = Stats();
		TickSkills(dt);
		TickBots(dt, Whistled(stats));
		TickMine(dt, stats);
		// the garden: the beds grow while the player does something else (their pieces ripe at once), the food wears off
		const float grow = ClayGift("grow");
		for (BedInstance& b : Beds)
		{
			const Hands::Crop* c = h.Garden.Find(b.Crop);
			if (!c || b.Ready > 0) continue;
			b.Grown = std::min(c->GrowSeconds, b.Grown + dt * grow);
			if (b.Grown >= c->GrowSeconds) b.Ready = c->Yield;
		}
		TickPlayers(dt);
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
			// its levels (the water saw's big wheel): PerLevel more input every Seconds each
			const float every = rc.Seconds / static_cast<float>(1 + AutoLevelOf(rc.Goal) * rc.PerLevel);
			while (timer >= every && (queued() > 0 || Count(rc.Input) > 0))
			{
				timer -= every;
				if (queued() > 0) --line.Queued;
				else --Stock[rc.Input];
				Stock[rc.Output] += rc.PerInput;
				++AutoWorked;
			}
			if (queued() == 0 && Count(rc.Input) == 0) timer = std::min(timer, every);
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
				const int cur = SiteNeeding(sl.Resource);
				if (c && c->Feeds && cur >= 0) { ++Sites[static_cast<size_t>(cur)].Given[sl.Resource]; ++SlideFed; }
				else if (c && c->To == "box")
				{
					const double v = ArrivalValue(sl.Bot ? Dressed(sl.Resource) : sl.Resource);
					coins += v;
					++SlideSold;
					if (sl.Bot) AddBotShare(v);
					else if (IsWood(sl.Resource)) AddBotShare(v * static_cast<double>(BotLogShare));
				}
				else ++Stock[sl.Resource];
			}
			Sliding.erase(std::remove_if(Sliding.begin(), Sliding.end(), [](const Slide& sl) { return sl.Left <= 0.0f; }), Sliding.end());
			const int whole = static_cast<int>(std::floor(coins));
			CoinFraction = coins - whole;
			Earn(whole, false);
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
		const ElderDef* woodsman = GiftOf("woods");
		const float regrow = woodsman ? woodsman->Power : 1.0f;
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
				if (n.Rule->Plant || n.Rule->Tuft())
				{
					n.Timer += dt * regrow;
					if (n.Timer >= n.Rule->StumpSeconds) { n.State = NodeState::Sprout; n.Timer = 0.0f; }
				}
				break;
			case NodeState::Sprout:
				n.Timer += dt * regrow;
				if (n.Timer >= n.Rule->SproutSeconds) { n.State = NodeState::Young; n.Timer = 0.0f; }
				break;
			case NodeState::Young:
				n.Timer += dt * regrow;
				if (n.Timer >= n.Rule->YoungSeconds)
				{
					n.State = NodeState::Standing;
					n.Timer = 0.0f;
					n.Health = n.Rule->Health;
					if (n.Rule->Plant) n.Scale = h.PlantScale;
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
		// the player's choice; else what the game suggests: the cheapest thing open, be it a work, the house or the hito (-1). A work of another
		// trade than the player's counts double: theirs first
		for (size_t i = 0; i < Sites.size(); ++i)
			if (Sites[i].Target->Id == Pinned && SiteOpen(static_cast<int>(i))) return static_cast<int>(i);
		for (size_t i = 0; i < Hitos.size(); ++i)
			if (Hitos[i].Def->Id == Pinned && HitoOffered(static_cast<int>(i))) return -1;
		int best = -1;
		double least = 0.0;
		for (size_t i = 0; i < Sites.size(); ++i)
		{
			if (!SiteOpen(static_cast<int>(i))) continue;
			const Goal& t = *Sites[i].Target;
			const double price = t.Amount * (t.Work && !TradeId.empty() && t.Trade != TradeId ? 2.0 : 1.0);
			if (best < 0 || price < least) { best = static_cast<int>(i); least = price; }
		}
		for (size_t i = 0; i < Hitos.size(); ++i)
			if (const auto coins = Hitos[i].Def->Cost.find("coin"); HitoOffered(static_cast<int>(i)) && (best < 0 || (coins != Hitos[i].Def->Cost.end() && coins->second <= least))) return -1;
		return best;
	}

	int Game::WorksBuilt() const
	{
		int n = 0;
		for (const SiteInstance& s : Sites) n += s.Target->Work && s.Built;
		return n;
	}

	bool Game::SiteOpen(int site) const
	{
		if (site < 0 || site >= static_cast<int>(Sites.size())) return false;
		const SiteInstance& st = Sites[static_cast<size_t>(site)];
		const Goal& t = *st.Target;
		return !st.Built && (t.Hito.empty() || HitoOpen(t.Hito)) && (t.After.empty() || Built(t.After)) && WorksBuilt() >= t.Works;
	}

	int Game::SiteNeeding(const std::string& resource) const
	{
		if (const int cur = CurrentSiteIndex(); MaterialNeeded(cur, resource) > 0) return cur;
		for (size_t i = 0; i < Sites.size(); ++i)
			if (MaterialNeeded(static_cast<int>(i), resource) > 0 && SiteOpen(static_cast<int>(i))) return static_cast<int>(i);
		return -1;
	}

	int Game::NeededNow(const std::string& resource) const
	{
		int n = 0;
		for (size_t i = 0; i < Sites.size(); ++i)
			if (const int k = MaterialNeeded(static_cast<int>(i), resource); k > 0 && SiteOpen(static_cast<int>(i))) n += k;
		return n;
	}

	bool Game::CanPin(const std::string& id) const
	{
		for (size_t i = 0; i < Sites.size(); ++i) if (Sites[i].Target->Id == id) return SiteOpen(static_cast<int>(i));
		return HitoOffered(HitoIndex(id));
	}

	bool Game::Pin(const std::string& id)
	{
		const Ordered said(*this, "pin", { id });
		if (id.empty() || id == Pinned) { Pinned.clear(); return true; }
		if (!CanPin(id)) return false;
		Pinned = id;
		return true;
	}

	bool Game::TradeOpen() const { return !Data->Econ.Trades.empty() && GateOpen(Data->Econ.TradeAfter); }

	bool Game::CanChooseTrade(const std::string& id) const { return TradeOpen() && id != TradeId && Data->Econ.FindTrade(id) && !TradeChanged; }

	bool Game::ChooseTrade(const std::string& id)
	{
		const Ordered said(*this, "trade", { id });
		if (!CanChooseTrade(id)) return false;
		TradeChanged = !TradeId.empty();   // (the first one is a choice, not a change)
		TradeId = id;
		return true;
	}

	double Game::TradeFactor(const std::string& branch) const
	{
		const Economy::Trade* t = Data->Econ.FindTrade(TradeId);
		const bool its = t && (branch.empty() ? t->Bots : std::find(t->Branches.begin(), t->Branches.end(), branch) != t->Branches.end());
		return its ? 1.0 - static_cast<double>(Data->Econ.TradeDiscount) : 1.0;
	}

	std::string Game::Dressed(const std::string& resource) const
	{
		for (const Hands::Recipe& r : Data->Hand.Recipes)
			if (r.Input == resource && r.Input != Data->Hand.CutResource && r.Input != Data->Hand.CutOutput && ActiveRecipe(r.Output)) return r.Output;
		return resource;
	}

	int Game::SiteShownAt(int site) const
	{
		if (site < 0 || site >= static_cast<int>(Sites.size())) return -1;
		const glm::vec2 at = Sites[static_cast<size_t>(site)].At;
		int firstOpen = -1, lastBuilt = -1;
		for (size_t i = 0; i < Sites.size(); ++i)
		{
			if (glm::length(Sites[i].At - at) > 0.25f) continue;   // another spot
			if (!Sites[i].Built) { if (firstOpen < 0) firstOpen = static_cast<int>(i); }
			else lastBuilt = static_cast<int>(i);
		}
		return firstOpen >= 0 ? firstOpen : lastBuilt;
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
		const Tool* t = Data ? Data->Hand.FindTool(Me().ToolId) : nullptr;
		return t ? *t : bare;
	}

	int Game::Count(const std::string& resource) const
	{
		const auto it = Stock.find(resource);
		return it == Stock.end() ? 0 : it->second;
	}
}
