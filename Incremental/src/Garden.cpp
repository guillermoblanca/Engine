#include "Game.h"
#include <algorithm>
#include <cmath>

// The garden of the vega and the kitchen's food (economia-progresion-v3.md 7.2; propuesta-casa-y-dormir.md 4.1 F2; decisiones 2026-12-22
// 2, 3 and 12): the beds are bought, sown, grow while the player does something else and are harvested into the arms; the crops are sold,
// kept under their ids and eaten for a stat that lasts. The rules of Game that the garden adds (Game.h), apart from Game.cpp; Start, Tick
// and StatsCore call them.
namespace GB::Incremental
{
	bool Game::GardenOpen() const
	{
		return Data && !Data->Hand.Garden.Element.empty() && !Beds.empty() && GateOpen(Data->Hand.Garden.After);
	}

	int Game::BedsOwned() const
	{
		int n = 0;
		for (const BedInstance& b : Beds) n += b.Owned;
		return n;
	}

	double Game::BedCost() const
	{
		const std::vector<double>& costs = Data->Hand.Garden.BedCosts;
		const size_t k = static_cast<size_t>(BedsOwned());
		return k < costs.size() && k < Beds.size() ? costs[k] : -1.0;
	}

	bool Game::BedUsable(int bed) const
	{
		return bed >= 0 && bed < static_cast<int>(Beds.size()) && GardenOpen() && ZoneOpen(Beds[static_cast<size_t>(bed)].Zone);
	}

	BedState Game::StateOf(int bed) const
	{
		const BedInstance& b = Beds[static_cast<size_t>(bed)];
		if (b.Crop.empty()) return BedState::Empty;
		return b.Ready > 0 ? BedState::Ripe : BedState::Growing;
	}

	int Game::StageOf(int bed) const
	{
		const BedInstance& b = Beds[static_cast<size_t>(bed)];
		const Hands::Crop* c = Data->Hand.Garden.Find(b.Crop);
		if (!c) return -1;
		if (b.Ready > 0) return 2;
		const float share = b.Grown / c->GrowSeconds;
		return share >= c->Stages[1] ? 1 : 0;   // (ripe only once its pieces are there)
	}

	float Game::BedLeft(int bed) const
	{
		const BedInstance& b = Beds[static_cast<size_t>(bed)];
		const Hands::Crop* c = Data->Hand.Garden.Find(b.Crop);
		return c && b.Ready == 0 ? std::max(0.0f, c->GrowSeconds - b.Grown) / ClayGift("grow") : 0.0f;
	}

	bool Game::CanBuyBed(int bed) const
	{
		if (!BedUsable(bed) || Beds[static_cast<size_t>(bed)].Owned) return false;
		const double cost = BedCost();
		return cost >= 0.0 && static_cast<double>(Count("coin")) >= cost;
	}

	bool Game::BuyBed(int bed)
	{
		const Ordered said(*this, "buyBed", { bed });
		if (!CanBuyBed(bed)) return false;
		Stock["coin"] -= static_cast<int>(std::llround(BedCost()));
		Beds[static_cast<size_t>(bed)].Owned = true;
		return true;
	}

	bool Game::CanSow(int bed) const
	{
		return BedUsable(bed) && Beds[static_cast<size_t>(bed)].Owned && Beds[static_cast<size_t>(bed)].Crop.empty();
	}

	bool Game::Sow(int bed, const std::string& crop)
	{
		const Ordered said(*this, "sow", { bed, crop });
		if (!CanSow(bed)) return false;
		BedInstance& b = Beds[static_cast<size_t>(bed)];
		const std::string id = crop.empty() ? b.Choice : crop;
		if (!Data->Hand.Garden.Find(id)) return false;
		b.Crop = id;
		b.Choice = id;
		b.Grown = 0.0f;
		b.Ready = 0;
		return true;
	}

	void Game::CycleChoice(int bed, int step)
	{
		const Ordered said(*this, "cycleChoice", { bed, step });
		if (bed < 0 || bed >= static_cast<int>(Beds.size())) return;
		const std::vector<Hands::Crop>& crops = Data->Hand.Garden.Crops;
		if (crops.empty()) return;
		BedInstance& b = Beds[static_cast<size_t>(bed)];
		int at = 0;
		for (size_t i = 0; i < crops.size(); ++i) if (crops[i].Id == b.Choice) at = static_cast<int>(i);
		const int n = static_cast<int>(crops.size());
		b.Choice = crops[static_cast<size_t>(((at + step) % n + n) % n)].Id;
	}

	bool Game::CanHarvest(int bed) const
	{
		return BedUsable(bed) && Beds[static_cast<size_t>(bed)].Ready > 0 && Room(Beds[static_cast<size_t>(bed)].Crop) > 0;
	}

	int Game::Harvest(int bed)
	{
		const Ordered said(*this, "harvest", { bed });
		if (!CanHarvest(bed)) return 0;
		BedInstance& b = Beds[static_cast<size_t>(bed)];
		const int take = std::min(b.Ready, Room(b.Crop));
		Me().Carried[b.Crop] += take;
		b.Ready -= take;
		Harvested += take;
		if (b.Ready == 0) { b.Crop.clear(); b.Grown = 0.0f; }   // bare again: E sows it
		return take;
	}

	bool Game::UseBed(int bed)
	{
		const Ordered said(*this, "useBed", { bed });
		if (!BedUsable(bed)) return false;
		BedInstance& b = Beds[static_cast<size_t>(bed)];
		if (!b.Owned)
		{
			const bool free = BedCost() == 0.0;
			if (!BuyBed(bed)) return false;
			if (free) Sow(bed);   // the free bed of F2: taken and sown at one press
			return true;
		}
		if (CanSow(bed)) return Sow(bed);
		return ReapBeds(bed) > 0;
	}

	int Game::ReapBeds(int bed)
	{
		const Ordered said(*this, "reapBeds", { bed });
		const Tool& t = HeldTool();
		if (t.ReapBeds <= 0.0f) return Harvest(bed);
		int n = 0;
		const auto reap = [&](int b)
		{
			const std::string crop = Beds[static_cast<size_t>(b)].Crop;
			const int took = Harvest(b);
			n += took;
			if (took > 0 && Beds[static_cast<size_t>(b)].Crop.empty())   // cut to the last: nothing is left behind on the plant
			{
				const int more = std::min(t.ReapExtra, Room(crop));
				Me().Carried[crop] += more;
				Harvested += more;
				n += more;
			}
		};
		reap(bed);
		for (int b = 0; b < static_cast<int>(Beds.size()); ++b)
			if (b != bed && glm::length(Beds[static_cast<size_t>(b)].At - Beds[static_cast<size_t>(bed)].At) <= t.ReapBeds && CanHarvest(b)) reap(b);
		return n;
	}

	double Game::UnitPrice(const std::string& resource, const HandStats& s) const
	{
		const auto it = Data->Econ.SalePrices.find(resource);
		if (it == Data->Econ.SalePrices.end()) return 0.0;
		return (static_cast<double>(it->second) + (IsCrop(resource) ? s.CropSale : 0.0)) * static_cast<double>(s.Sale);
	}

	BuffState Game::FoodBuff(const std::string& crop) const
	{
		BuffState f;
		const Hands::Crop* c = Data->Hand.Garden.Find(crop);
		if (!c) return f;
		f.Power = c->Power + Stats().BuffPower;
		f.Left = c->Seconds;
		f.From = crop;
		return f;
	}

	namespace
	{
		// a food on a stat: stronger, it takes its place; as strong, it renews its seconds (never fewer than are left); weaker, nothing
		bool Improves(const std::map<std::string, BuffState>& buffs, const std::string& stat, const BuffState& food)
		{
			const auto it = buffs.find(stat);
			if (it == buffs.end()) return true;
			if (food.Power > it->second.Power + 1e-4f) return true;
			return food.Power > it->second.Power - 1e-4f && food.Left > it->second.Left + 1e-4f;
		}
		void Apply(std::map<std::string, BuffState>& buffs, const std::string& stat, const BuffState& food)
		{
			BuffState& b = buffs[stat];
			if (food.Power > b.Power + 1e-4f) b = food;
			else { b.Left = std::max(b.Left, food.Left); b.From = food.From; }
		}
	}

	bool Game::BuffHelps(const std::string& stat, const BuffState& food) const { return Improves(Me().Buffs, stat, food); }
	void Game::TakeBuff(const std::string& stat, const BuffState& food) { Apply(Me().Buffs, stat, food); }

	bool Game::CanEat(const std::string& crop) const
	{
		const Hands::Crop* c = Data->Hand.Garden.Find(crop);
		return c && Available(crop) > 0 && Improves(Me().Buffs, c->Stat, FoodBuff(crop));
	}

	bool Game::Eat(const std::string& crop)
	{
		const Ordered said(*this, "eat", { crop });
		if (!CanEat(crop)) return false;
		// from the arms first, then from the stock
		if (auto it = Me().Carried.find(crop); it != Me().Carried.end() && it->second > 0) { if (--it->second == 0) Me().Carried.erase(it); }
		else --Stock[crop];
		Apply(Me().Buffs, Data->Hand.Garden.Find(crop)->Stat, FoodBuff(crop));
		++Eaten;
		return true;
	}

	std::string Game::EatChoice() const
	{
		std::string best;
		float fewest = 1e9f;
		for (const Hands::Crop& c : Data->Hand.Garden.Crops)
		{
			if (!CanEat(c.Id)) continue;
			const auto it = Me().Buffs.find(c.Stat);
			const float left = it == Me().Buffs.end() ? 0.0f : it->second.Left;
			if (left < fewest - 1e-4f) { fewest = left; best = c.Id; }
		}
		return best;
	}

	float Game::BuffOn(const std::string& stat) const
	{
		const auto it = Me().Buffs.find(stat);
		return it == Me().Buffs.end() ? 0.0f : it->second.Power;
	}

	std::vector<std::string> Game::DishCrops() const
	{
		std::vector<std::string> out;
		for (const Hands::Crop& c : Data->Hand.Garden.Crops)
			if (Available(c.Id) > 0) out.push_back(c.Id);
		return out;
	}

	bool Game::CanCook() const
	{
		const Hands::GardenDef& gd = Data->Hand.Garden;
		if (gd.KitchenElement.empty() || !HasFurniture(gd.KitchenElement) || !Stats().Dishes) return false;
		const std::vector<std::string> crops = DishCrops();
		if (crops.size() < 2) return false;
		const HandStats s = Stats();
		BuffState dish{ gd.DishPower + s.BuffPower, s.DishSeconds, "dish" };
		for (const std::string& c : crops)
			if (Improves(Me().Buffs, gd.Find(c)->Stat, dish)) return true;
		return false;
	}

	bool Game::Cook()
	{
		const Ordered said(*this, "cook", {});
		if (!CanCook()) return false;
		const Hands::GardenDef& gd = Data->Hand.Garden;
		const HandStats s = Stats();
		const BuffState dish{ gd.DishPower + s.BuffPower, s.DishSeconds, "dish" };
		for (const std::string& c : DishCrops())
		{
			if (auto it = Me().Carried.find(c); it != Me().Carried.end() && it->second > 0) { if (--it->second == 0) Me().Carried.erase(it); }
			else --Stock[c];
			Apply(Me().Buffs, gd.Find(c)->Stat, dish);
		}
		++Cooked;
		return true;
	}

	// ---- the gardener (hands.json garden; economy.json bots): from bed to bed, ripe ones first, then to the box with what the kitchen does not keep
	int Game::GardenerLoad(const HandStats& s) const { return std::max(1, Data->Hand.Garden.GardenerLoad * s.BotCarry); }

	glm::vec2 Game::BesideBed(int bed) const
	{
		const BedInstance& b = Beds[static_cast<size_t>(bed)];
		const float r = glm::radians(b.Yaw);
		return b.At + 1.15f * glm::vec2(std::cos(r), -std::sin(r));
	}

	int Game::GardenerBed(const Bot& b) const
	{
		int best = -1;
		float least = 1e9f;
		for (size_t i = 0; i < Beds.size(); ++i)
		{
			const int bed = static_cast<int>(i);
			if (!BedUsable(bed) || !Beds[i].Owned || StateOf(bed) == BedState::Growing) continue;
			bool taken = false;
			for (const Bot& o : Bots) taken = taken || (&o != &b && o.Kind == b.Kind && o.Target == bed);
			const float far = glm::length(Beds[i].At - b.At) + (StateOf(bed) == BedState::Ripe ? 0.0f : 100.0f);
			if (!taken && far < least) { least = far; best = bed; }
		}
		return best;
	}

	void Game::DecideGardener(Bot& b)
	{
		const int bed = GardenerBed(b);
		if (bed >= 0 && SetRoute(b, BesideBed(bed))) { b.Target = bed; b.Timer = 0.0f; b.Task = BotTask::ToWork; }
	}

	void Game::WorkGardener(Bot& b, float dt, const HandStats& s)
	{
		const Hands::GardenDef& gd = Data->Hand.Garden;
		constexpr float kPatience = 40.0f;   // seconds it waits by a bed about to ripen rather than go to the box with half a load
		const int bed = b.Target;
		if (bed >= 0 && bed < static_cast<int>(Beds.size()) && StateOf(bed) == BedState::Growing && b.Load() > 0 && BedLeft(bed) <= kPatience)
		{
			b.Working = false;
			return;
		}
		if (bed >= 0 && bed < static_cast<int>(Beds.size()) && BedUsable(bed) && StateOf(bed) != BedState::Growing)
		{
			b.Timer += dt * s.BotGather;
			if (b.Timer < gd.GardenerSeconds) return;
			BedInstance& p = Beds[static_cast<size_t>(bed)];
			if (p.Ready > 0)
			{
				const int keep = std::clamp(gd.GardenerKeep - Count(p.Crop), 0, p.Ready);
				Stock[p.Crop] += keep;
				if (p.Ready > keep) b.Cargo[p.Crop] += p.Ready - keep;
				Harvested += p.Ready;
				BotHarvested += p.Ready;
				p.Ready = 0;
				p.Crop.clear();
				p.Grown = 0.0f;
			}
			Sow(bed);
		}
		b.Timer = 0.0f;
		b.Target = -1;
		// on to the next one while there is room on its back
		if (b.Load() < GardenerLoad(s))
		{
			int next = GardenerBed(b);
			float left = kPatience;
			if (next < 0 && b.Load() > 0)
				for (size_t i = 0; i < Beds.size(); ++i)
					if (const int k = static_cast<int>(i); BedUsable(k) && Beds[i].Owned && StateOf(k) == BedState::Growing && BedLeft(k) < left) { left = BedLeft(k); next = k; }
			if (next >= 0 && SetRoute(b, BesideBed(next))) { b.Target = next; b.Task = BotTask::ToWork; return; }
		}
		if (b.Load() > 0) { ChooseDrop(b); return; }
		b.Task = BotTask::Idle;
	}
}
