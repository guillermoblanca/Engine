// H18 · the economy of the clan (E6 spoilage and preservation, E7 agriculture, E11 logistics, and the production chains): the part of the tribe
// that decides WHAT is made from what, what goes off, what is grown and where things are stored. It is kept apart from Tribe.cpp (the senses, the
// needs and the decision of each member) and TribeWork.cpp (who does which job) so they grow without stepping on each other. The hooks are few:
// Update calls StepEconomy, PostJobs calls PlanEconomy and PostEconomyJobs, JobScore asks EconomyJobScore, Decide calls EconomyOptions, Execute
// and Finish hand "make", "farm" and "haul" here, and the deposit goes through DepositPlace / DepositAt. Deterministic like the rest: maps in id
// order, ties to the first, no randomness (the rain on the fields comes from the season, not from dice).
// T10 K12a: the stores, the deposits, spoilage, the fields on the clock and the reports are ClanLogistics' (GB/Game/ClanLogistics.h), and the
// economy's state with them; K12a-2: the job pipeline too (PostEconomyJobs, EconomyJobScore, EconomyOptions, ExecuteEconomy, FinishEconomy),
// the tribe keeps a one-line hook for each at the end of this file. What stays here: stations, demands, the store's caps, the plan's input.
#include "GB/Game/Tribe.h"
#include "GB/Game/Childhood.h"
#include "GB/Game/ColonyState.h"
#include "GB/Game/ClanCooking.h"
#include "GB/Game/FoodStock.h"
#include "GB/Game/FieldPlacement.h"
#include "GB/Gameplay/GameplayTag.h"
#include "GB/Gameplay/Resources.h"
#include "GB/Gameplay/Spoilage.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace GB
{
	namespace
	{
		bool IsTool(const ItemLibrary& items, const std::string& id)
		{
			const ItemDef* d = items.Find(id);
			return d && d->Category == "tool";
		}

		// T358, T300: what ClanCooking reads of a clan: its items and recipes, what is food, the diet (nutrition and group) and its stations
		ClanCooking::Query CookingQuery(const Tribe& tribe, const ItemLibrary& items, const RecipeBook& recipes, std::function<bool(const Recipe&)> known)
		{
			ClanCooking::Query q;
			q.Items = &items;
			q.Recipes = &recipes;
			q.IsFood = [&tribe](const std::string& item) { return tribe.IsFood(item); };
			q.Nutrition = [&tribe](const std::string& item) { return FoodStock::Nutrition(tribe, item); };
			q.Group = [&tribe](const std::string& item)
			{
				if (!tribe.Config.Social.On) return std::string();
				const auto f = tribe.Config.Social.Diet.Foods.find(item);
				return f != tribe.Config.Social.Diet.Foods.end() ? f->second.Group : std::string();
			};
			q.Known = std::move(known);
			q.Station = [&tribe](const std::string& s) { return tribe.StationAt(s); };
			q.MaxBatches = tribe.Config.Econ.Production.MaxBatches;
			return q;
		}

		// T300 (N3, P-A8): the cooking of the clan of the AI (GB/Game/ClanCooking.h). Raw food about to go off (meals.rawSoon) is cooked when a
		// recipe keeps it; then the clan keeps meals.perMember cooked meals a living member, of the best recipes it knows with their station
		// standing and their inputs stored. A recipe whose inputs are all in the store comes back as a step that can start now (the planner would
		// make an item by its first recipe, porridge of grain for a clan with barley only, and ask for the grain it lacks); one with an input to
		// be made first (bread: flour from the quern) goes into `wants`, so the planner makes the chain.
		std::vector<ProductionStep> MealSteps(const Tribe& tribe, const ItemLibrary& items, const RecipeBook& recipes, std::function<bool(const Recipe&)> known, std::vector<ProductionWant>& wants)
		{
			std::vector<ProductionStep> out;
			const ProductionRules& p = tribe.Config.Econ.Production;
			// (the player's clan in the colony cooks what the player asks for: its stock goals, T307; its menus are T302)
			if ((p.Meals.PerMember <= 0.0f && p.Meals.RawSoon <= 0.0f) || tribe.Zones().Player()) return out;
			const ClanCooking::Query q = CookingQuery(tribe, items, recipes, std::move(known));
			const Inventory& store = tribe.Store();
			std::map<std::string, int> stock;
			for (const ItemSlot& s : store.Stacks()) stock[s.Id] += s.Count;
			tribe.Shops().Unreserve(tribe.Context(), stock);   // TL2: not what the workshops' inputs reserve
			// the cooked meals in hand: the store, the bags of the living and the pantries
			std::map<std::string, int> held;
			int alive = 0;
			for (const TribeMember& m : tribe.Members()) if (!m.Dead) ++alive;
			for (const std::string& meal : ClanCooking::MealFoods(q))
			{
				int n = store.Count(meal);
				for (const TribeMember& m : tribe.Members()) if (!m.Dead && m.Body) n += m.Body->Bag().Count(meal);
				for (const auto& [house, pantry] : tribe.Economy().Pantries) n += pantry.Count(meal);
				if (n > 0) held[meal] = n;
			}
			std::vector<ClanCooking::Cook> cooks;
			if (p.Meals.RawSoon > 0.0f)
			{
				std::map<std::string, ClanCooking::Soon> soon;
				for (const ItemSlot& s : store.Stacks())
				{
					const ItemDef* d = items.Find(s.Id);
					if (!d || !d->Perishable() || s.Count <= 0 || !tribe.IsFood(s.Id)) continue;
					const float left = LifeLeft(items, s);
					if (left >= p.Meals.RawSoon) continue;
					const auto it = soon.try_emplace(s.Id, ClanCooking::Soon{ 0, left }).first;
					it->second.Units += s.Count;
					it->second.Left = std::min(it->second.Left, left);
				}
				if (!soon.empty()) cooks = ClanCooking::RawSoon(q, stock, held, soon);
			}
			if (p.Meals.PerMember > 0.0f && alive > 0)
			{
				const int wanted = static_cast<int>(std::ceil(p.Meals.PerMember * static_cast<float>(alive) - 1e-4f));
				for (const ClanCooking::Cook& c : ClanCooking::Meals(q, stock, held, wanted))
				{
					const auto same = std::find_if(cooks.begin(), cooks.end(), [&](const ClanCooking::Cook& x) { return x.Use == c.Use; });
					if (same == cooks.end()) cooks.push_back(c);
					else { same->Batches += c.Batches; same->Chain = same->Chain || c.Chain; }
				}
			}
			const int most = std::max(1, p.MaxBatches);
			for (const ClanCooking::Cook& c : cooks)
			{
				const int batches = std::min(c.Batches, most);
				if (!c.Use || batches <= 0) continue;
				if (!c.Chain) { out.push_back({ c.Use->Id, c.Use->Output, batches, 0, true, c.Why }); continue; }
				const int units = store.Count(c.Use->Output) + batches * std::max(1, c.Use->OutputCount);
				const auto w = std::find_if(wants.begin(), wants.end(), [&](const ProductionWant& x) { return x.Item == c.Use->Output && x.Make; });
				if (w == wants.end()) wants.push_back({ c.Use->Output, units, c.Why });
				else w->Units = std::max(w->Units, units);   // (one want of an item: two would each set the stock aside and add up)
			}
			return out;
		}
	}

	// ------------------------------------------------------------------ stations, demands, stores
	bool Tribe::StationAt(const std::string& station, glm::vec2* where) const
	{
		const std::vector<std::string>& camp = Config.Econ.Production.CampStations;
		if (station.empty() || std::find(camp.begin(), camp.end(), station) != camp.end()) { if (where) *where = Config.Economy.Camp; return true; }
		glm::vec2 at = Config.Economy.Camp;
		if (m_Stations && m_Stations(station, at)) { if (where) *where = at; return true; }   // the buildings (H8)
		return false;
	}

	bool Tribe::BuiltStationAt(const std::string& station, glm::vec2* where) const
	{
		glm::vec2 at = Config.Economy.Camp;
		if (station.empty() || !m_Stations || !m_Stations(station, at)) return false;
		if (where) *where = at;
		return true;
	}

	void Tribe::SetDemand(const std::string& source, const std::string& item, int units)
	{
		if (units > 0) m_Demand[source][item] = units;
		else if (const auto it = m_Demand.find(source); it != m_Demand.end())
		{
			it->second.erase(item);
			if (it->second.empty()) m_Demand.erase(it);
		}
	}

	int Tribe::StoreCap(const std::string& item) const { return Config.Econ.Main().Cap + StoreBonus(!item.empty() && IsFood(item)) + WorksCap(item); }   // (a cache pit or a granary adds to it, H8; to food more, W5)

	int Tribe::Stored(const std::string& item) const
	{
		int n = m_Store.Count(item);
		for (const Stockpile& p : m_Econ.Stockpiles) n += p.Store.Count(item);
		return n;
	}

	int Tribe::CarryLimit(const TribeMember& m) const
	{
		int slots = 0;
		if (m.Body && m_Items)
			if (const ItemDef* c = m.Body->Bag().BestContainer(*m_Items)) slots = c->BagSlots;
		return Childhood::Carry(Context(), m, Config.Economy.DepositAt + static_cast<int>(std::floor(Config.Econ.Logistics.PerBagSlot * static_cast<float>(slots) + 1e-4f)));   // (D18: a child carries little)
	}

	Stockpile* Tribe::FindStockpile(const std::string& name) { return m_Logistics.FindStockpile(name); }   // (T10 K12a: GB/Game/ClanLogistics.h)

	Stockpile* Tribe::AddStockpile(const std::string& name, const glm::vec2& pos, const std::string& kind)
	{
		const auto k = Config.Econ.Logistics.Stores.find(kind);
		if (k == Config.Econ.Logistics.Stores.end() || kind == "main" || name.empty() || FindStockpile(name)) return nullptr;
		Stockpile p;
		p.Name = name;
		p.Kind = kind;
		p.Pos = pos;
		p.Store = Inventory(k->second.Slots, 0.0f);
		m_Econ.Stockpiles.push_back(std::move(p));
		return &m_Econ.Stockpiles.back();
	}

	Field& Tribe::MarkField(const glm::vec2& origin, int plots)
	{
		const FarmRules& f = Config.Econ.Farming;
		if (plots <= 0) plots = f.Plots;
		size_t n = m_Econ.Fields.size() + 1;   // T280: the first number no field has (one the player removed may have left a gap)
		while (std::any_of(m_Econ.Fields.begin(), m_Econ.Fields.end(), [&](const Field& x) { return x.Name == "field " + std::to_string(n); })) ++n;
		const std::string name = "field " + std::to_string(n);
		m_Econ.Fields.emplace_back(name, origin, plots, f.Columns, f.Spacing);
		Field& field = m_Econ.Fields.back();
		if (f.Soil.On && m_Logistics.Soil()) field.SetLand(m_Logistics.Soil());   // the soil: its plots start at the land's own (the world's fertility)
		if (!Config.Econ.Logistics.FieldStore.empty())   // the harvest is left beside the field and hauled to the camp (E11)
			AddStockpile(name + " store", field.Origin + glm::vec2(-f.Spacing, 0.0f), Config.Econ.Logistics.FieldStore);
		char at[64];
		std::snprintf(at, sizeof at, " at %.0f, %.0f", static_cast<double>(origin.x), static_cast<double>(origin.y));
		TellClan("marks out " + name + at + " (" + std::to_string(plots) + " plots)");
		return field;
	}

	// ------------------------------------------------------------------ what the clan knows how to make, and who can farm
	bool Tribe::ClanKnows(const Recipe& r) const
	{
		if (!m_Knowledge.Gated()) return true;
		for (const TribeMember& m : m_Members)
			if (!m.Dead && m.Body && m_Knowledge.CanMake(m.Name, r.Id)) return true;
		return false;
	}

	bool Tribe::CanFarm(const TribeMember& m) const
	{
		const std::string& tech = Config.Econ.Farming.Tech;
		return tech.empty() || !m_Knowledge.Gated() || m_Knowledge.Knows(m.Name, tech);
	}

	// The food eaten first from a bag or a store: what goes off soonest (the least life left; what never spoils last), then the lowest id.
	// T300: a clan that keeps cooked meals eats them first, unless something is about to go off (ClanCooking::EatFirst)
	std::string Tribe::FoodToEat(const Inventory& inv) const
	{
		if (const ProductionRules::MealRules& meals = Config.Econ.Production.Meals; meals.PerMember > 0.0f && m_Items && m_Recipes)
			if (std::string meal = ClanCooking::EatFirst(CookingQuery(*this, *m_Items, *m_Recipes, nullptr), inv, meals.RawSoon); !meal.empty()) return meal;
		std::string best;
		float left = 0.0f;
		for (const ItemSlot& s : inv.Stacks())
		{
			if (s.Count <= 0 || !IsFood(s.Id)) continue;
			if (&inv == &m_Store && !m_Colony->Shops.Empty() && inv.Count(s.Id) <= m_Colony->Shops.Reserved(Context(), s.Id)) continue;   // TL2: a workshop's input is not eaten (unless the clan starves)
			const float l = LifeLeft(*m_Items, s);
			if (best.empty() || l < left || (l == left && s.Id < best)) { best = s.Id; left = l; }
		}
		return best;
	}

	// ------------------------------------------------------------------ the plan
	// T10 K10: what the clan wants made and its plan now are pure functions of what they read (GB/Game/Production.h ProductionWants,
	// PlanProductionNow); the tribe fills their input for one call
	ProductionInput Tribe::ProductionInputs() const
	{
		ProductionInput in;
		if (!m_Items || !m_Recipes) return in;
		in.Config = &Config;
		in.Items = m_Items;
		in.Recipes = m_Recipes;
		in.Store = &m_Store;
		in.Nodes = &m_Defs;
		in.Demand = &m_Demand;
		in.Pantries = &m_Econ.Pantries;
		in.Members.reserve(m_Members.size());
		for (const TribeMember& m : m_Members)
			in.Members.push_back({ m.Dead, m.Body ? &m.Body->Bag() : nullptr, m.Role, !m.Dead && m.Body && CanFarm(m) });
		in.Fields = static_cast<int>(m_Econ.Fields.size());
		in.FieldsWanted = FieldsWanted();
		in.Now = WorldSeconds();
		in.Known = [this](const Recipe& r) { return ClanKnows(r); };
		in.Station = [this](const std::string& s) { return StationAt(s); };
		in.Stored = [this](const std::string& item) { return Stored(item); };
		in.IsFood = [this](const std::string& item) { return IsFood(item); };
		in.StockWanted = [this](const std::string& item) { return StockWanted(item); };
		in.StoreCap = [this](const std::string& item) { return StoreCap(item); };
		in.StoreKeep = [this] { return StoreKeep(); };
		in.Nutrition = [this](const std::string& item) { return FoodStock::Nutrition(*this, item); };
		in.Meals = [this](const std::string& item) { return FoodStock::Meals(*this, item); };
		in.AskedOnly = m_Colony->WorkTable.Active() && m_Colony->PlayerClan;   // T464: option A, only what the player asked (GB/Game/ColonyAutonomy.h)
		in.Asked = [this](std::vector<ProductionWant>& out)
		{
			m_Colony->Goals.Wants(*this, out);   // T307: the stock goals of the player (StockGoals.h)
			m_Colony->Shops.Wants(Context(), out);   // TL4: the count and forever orders of the workshops (Workshops.h)
		};
		in.Unreserve = [this](std::map<std::string, int>& stock) { m_Colony->Shops.Unreserve(Context(), stock); };   // TL2
		in.Learnable = [this](const Recipe& r)
		{
			const TechTree* tree = m_Knowledge.Techs();
			if (!tree) return true;
			for (const std::string& tech : tree->ForRecipe(r.Id))
				if (tree->Find(tech)->Discovery.Experiment > 0.0f)
					for (const TribeMember& m : m_Members)
						if (!m.Dead && m.Body && m_Knowledge.CanLearn(m.Name, tech)) return true;
			return false;
		};
		if (!m_Colony->Choices.Empty()) in.Allowed = [this](const Recipe& r) { return m_Colony->Choices.Allows(Context(), r); };   // TL4 (prototype: RecipeChoices.h)
		in.Cook = [this](std::vector<ProductionWant>& wants) { return MealSteps(*this, *m_Items, *m_Recipes, [this](const Recipe& r) { return ClanKnows(r) && m_Colony->Choices.Allows(Context(), r); }, wants); };   // T300 (TL4: not a forbidden one)
		return in;
	}

	ProductionPlan Tribe::PlanNow() const { return PlanProductionNow(ProductionInputs()); }

	void Tribe::PlanEconomy() { m_Plan = PlanNow(); }

	// ------------------------------------------------------------------ T10 K12a-2: the jobs (make, farm, haul) are ClanLogistics' (GB/Game/ClanLogistics.h)
	void Tribe::PostEconomyJobs() { TribeContext ctx = Context(); m_Logistics.PostEconomyJobs(ctx, m_Plan); }   // (UNI-2: the works on the ground are posted there, after the farm zones, Earthworks.h)
	float Tribe::EconomyJobScore(const TribeMember& m, const Job& job) const { return m_Logistics.EconomyJobScore(Context(), m, job); }
	void Tribe::EconomyOptions(TribeMember& m, std::vector<UtilityOption>& options) { TribeContext ctx = Context(); m_Logistics.EconomyOptions(ctx, m, options); }
	bool Tribe::ExecuteEconomy(TribeMember& m, const UtilityOption& option) { TribeContext ctx = Context(); return m_Logistics.ExecuteEconomy(ctx, m, option); }
	bool Tribe::FinishEconomy(TribeMember& m, const std::string& job) { TribeContext ctx = Context(); return m_Logistics.FinishEconomy(ctx, m, job); }

	// ------------------------------------------------------------------ T10 K12a: the stores, the deposits, the clock and the reports are ClanLogistics' (GB/Game/ClanLogistics.h)
	void Tribe::HandOut(TribeMember& m, const std::string& at) { TribeContext ctx = Context(); m_Logistics.HandOut(ctx, m, at); }
	std::string Tribe::DepositPlace(const TribeMember& m, glm::vec2& where) const { return m_Logistics.DepositPlace(Context(), m, where); }
	int Tribe::DepositAt(TribeMember& m, const std::string& place) { TribeContext ctx = Context(); return m_Logistics.DepositAt(ctx, m, place, m_FoodBy); }
	void Tribe::StepEconomy(float dt) { TribeContext ctx = Context(); m_Logistics.StepEconomy(ctx, dt); }
	std::string Tribe::EconomyReport() const { return m_Logistics.EconomyReport(Context(), m_Plan); }
	std::string Tribe::FieldReport() const { return m_Logistics.FieldReport(Context()); }
}
