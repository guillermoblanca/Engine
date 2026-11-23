// TL1 + TL2: the time of a batch and the building as a workshop with its input and its output (see Workshops.h).
#include "GB/Game/Workshops.h"
#include "GB/Game/ClanStores.h"
#include "GB/Game/ColonyOrders.h"
#include "GB/Game/FoodStock.h"
#include "GB/Game/Production.h"
#include "GB/Game/StockGoals.h"
#include "GB/Game/Skills.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/ColonyState.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/Items.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <nlohmann/json.hpp>

namespace GB
{
	using Json = nlohmann::json;

	namespace
	{
		constexpr const char* kSupply = "supply@";
		constexpr const char* kOutOf = "out@";

		std::string Go(const glm::vec2& at, const std::string& tail)
		{
			char b[64];
			std::snprintf(b, sizeof b, "goto %.2f %.2f | ", static_cast<double>(at.x), static_cast<double>(at.y));
			return b + tail;
		}

		std::string Wait(float s)
		{
			char b[32];
			std::snprintf(b, sizeof b, "wait %.2f", static_cast<double>(std::max(0.1f, s)));
			return b;
		}

		// each member its own place round the workshop (the golden angle, as the economy's), on ground it can stand on
		glm::vec2 Beside(const glm::vec2& at, size_t index, float radius, const ITribeBody* body)
		{
			for (size_t k = 0; k < 8; ++k)
			{
				const float a = static_cast<float>(index + k) * 2.3999632f;
				const glm::vec2 p = at + glm::vec2(std::cos(a), std::sin(a)) * radius;
				if (!body || body->CanStandAt(p)) return p;
			}
			return at;
		}

		int Units(const ClanStores::Items& items)
		{
			int n = 0;
			for (const auto& [id, k] : items) n += k;
			return n;
		}

		const ClanStores::Items& Held(const ClanStores& stores, const std::string& key)
		{
			static const ClanStores::Items none;
			const auto it = stores.Ledger().find(key);
			return it == stores.Ledger().end() ? none : it->second;
		}

		int Per(const Recipe& r)
		{
			int n = 0;
			for (const auto& [id, k] : r.Inputs) n += k;
			return n;
		}

		// what a member carries that is not kept (its tools and its container stay in the bag)
		bool EmptyHanded(const TribeContext& ctx, const TribeMember& m)
		{
			if (!m.Body || !ctx.World.Items) return false;
			for (const ItemSlot& s : m.Body->Bag().Stacks())
			{
				const ItemDef* d = ctx.World.Items->Find(s.Id);
				const bool kept = d && (d->Category == "tool" || std::any_of(d->Tags.begin(), d->Tags.end(), [](const std::string& t) { return t.rfind("Item.Container", 0) == 0; }));
				if (!kept && s.Count > 0) return false;
			}
			return true;
		}

		// "<recipe>@<building>", "supply@<building>", "out@<building>"
		bool Split(const std::string& target, std::string& head, std::string& building)
		{
			const size_t at = target.find('@');
			if (at == std::string::npos || at == 0 || at + 1 >= target.size()) return false;
			head = target.substr(0, at);
			building = target.substr(at + 1);
			return true;
		}

		std::string Spaced(std::string s)
		{
			for (char& c : s) if (c == '_') c = ' ';
			return s;
		}

		std::string Joined(const std::vector<std::string>& words, size_t from, size_t to)
		{
			std::string s;
			for (size_t i = from; i < to && i < words.size(); ++i) s += (s.empty() ? "" : " ") + words[i];
			return Spaced(s);
		}

		bool Number(const std::string& word, int& n)
		{
			if (word.empty() || word.size() > 4 || word.find_first_not_of("0123456789") != std::string::npos) return false;
			n = std::stoi(word);
			return true;
		}

		bool ParseMode(const std::string& word, Workshops::Mode& mode)
		{
			using M = Workshops::Mode;
			static const std::pair<const char*, M> names[] = { { "auto", M::Auto }, { "keep", M::Keep }, { "count", M::Count }, { "forever", M::Forever }, { "pause", M::Pause } };
			for (const auto& [name, m] : names) if (word == name) { mode = m; return true; }
			return false;
		}
	}

	// ------------------------------------------------------------------ TL1
	float Workshops::BatchTime(float recipeSeconds, float plainSeconds, float speed, float skillSpeed, float skillEffect)
	{
		if (recipeSeconds <= 0.0f && speed <= 0.0f) return plainSeconds;
		const float base = recipeSeconds > 0.0f ? recipeSeconds : plainSeconds;
		const float pace = std::max(1e-3f, (speed > 0.0f ? speed : 1.0f) * (1.0f + skillSpeed * std::max(0.0f, skillEffect)));
		return base / pace;
	}

	float Workshops::BatchSeconds(const TribeContext& ctx, const TribeMember& m, const Recipe& r, const BuildingDef* shop)
	{
		const float plain = ctx.Config.Econ.Production.Seconds;
		if (r.Seconds <= 0.0f && !shop) return plain;   // (M0: a recipe with no seconds outside a workshop, as always)
		const SkillRules& rules = ctx.Config.Work.Skills;
		const std::string family = ctx.Do.SkillFamilyOf("craft");
		const float effect = family.empty() ? 0.0f : SkillEffect(m.Skills, rules, family, ctx.ColonyDo->IsProfession(m, family));
		return BatchTime(r.Seconds, plain, shop ? shop->Workshop.Speed : 0.0f, rules.Speed, effect);
	}

	std::string Workshops::CraftWait(const TribeContext& ctx, const TribeMember& m, const std::string& recipe)
	{
		const Recipe* r = ctx.World.Recipes ? ctx.World.Recipes->Find(recipe) : nullptr;
		if (!r || r->Seconds <= 0.0f) return "wait 1";
		return Wait(BatchSeconds(ctx, m, *r));
	}

	// ------------------------------------------------------------------ identity
	bool Workshops::IsPlace(const std::string& key, std::string* building, bool* output)
	{
		for (const char* tail : { "#in", "#out" })
		{
			const size_t n = std::char_traits<char>::length(tail);
			if (key.size() > n && key.compare(key.size() - n, n, tail) == 0)
			{
				if (building) *building = key.substr(0, key.size() - n);
				if (output) *output = tail[1] == 'o';
				return true;
			}
		}
		return false;
	}

	bool Workshops::Find(const TribeContext& ctx, const std::string& building, Site& out)
	{
		for (const TribePlaced& p : ctx.Do.Placements())
			if (p.Name == building && p.State.Done && p.Def && p.Def->Workshop.Any())
			{
				out = { p.Name, p.Def, p.Pos };
				return true;
			}
		return false;
	}

	std::vector<const Recipe*> Workshops::RecipesOf(const TribeContext& ctx, const BuildingDef& def)
	{
		std::vector<const Recipe*> out;
		if (!ctx.World.Recipes) return out;
		for (const std::string& id : ctx.World.Recipes->Ids())
		{
			const Recipe* r = ctx.World.Recipes->Find(id);
			const bool here = (!def.Station.empty() && r->Station == def.Station) || std::find(def.Workshop.Recipes.begin(), def.Workshop.Recipes.end(), id) != def.Workshop.Recipes.end();
			if (here && ctx.ColonyDo->ClanKnows(*r)) out.push_back(r);
		}
		return out;
	}

	bool Workshops::Active(const TribeContext& ctx, const std::string& building) const
	{
		const auto it = m_Shops.find(building);
		if (it == m_Shops.end() || (it->second.Workers.empty() && it->second.Orders.empty())) return false;
		Site s;
		if (!Find(ctx, building, s)) return false;
		for (const Order& o : it->second.Orders) if (o.Kind != Mode::Auto) return true;   // (TL4: an order that is not auto)
		for (const std::string& w : it->second.Workers)
			for (const TribeMember& m : ctx.Members)
				if (m.Name == w && !m.Dead && m.Body) return true;
		return false;
	}

	bool Workshops::AnyActive(const TribeContext& ctx) const
	{
		for (const auto& [name, shop] : m_Shops) if (Active(ctx, name)) return true;
		return false;
	}

	const Workshops::Shop* Workshops::Of(const std::string& building) const
	{
		const auto it = m_Shops.find(building);
		return it == m_Shops.end() ? nullptr : &it->second;
	}

	bool Workshops::Assign(TribeContext& ctx, const std::string& building, const std::string& member, std::string* why)
	{
		Site s;
		if (!Find(ctx, building, s)) { if (why) *why = building + " is not a finished workshop of the clan"; return false; }
		const auto m = std::find_if(ctx.Members.begin(), ctx.Members.end(), [&](const TribeMember& x) { return x.Name == member && !x.Dead; });
		if (m == ctx.Members.end()) { if (why) *why = "no living member is called " + member; return false; }
		Shop& shop = m_Shops[building];
		if (std::find(shop.Workers.begin(), shop.Workers.end(), member) != shop.Workers.end()) return true;
		if (static_cast<int>(shop.Workers.size()) >= s.Def->Workshop.Workers) { if (why) *why = building + " has no free place"; return false; }
		for (auto& [other, o] : m_Shops) if (other != building) o.Workers.erase(std::remove(o.Workers.begin(), o.Workers.end(), member), o.Workers.end());   // (one workshop a person)
		shop.Workers.push_back(member);
		return true;
	}

	bool Workshops::Unassign(TribeContext& ctx, const std::string& building, const std::string& member)
	{
		const auto it = m_Shops.find(building);
		if (it == m_Shops.end()) return false;
		std::vector<std::string>& w = it->second.Workers;
		const size_t before = w.size();
		w.erase(std::remove(w.begin(), w.end(), member), w.end());
		(void)ctx;
		return w.size() != before;
	}

	std::string Workshops::WorkplaceOf(const TribeContext& ctx, const std::string& member) const
	{
		Site s;
		for (const auto& [name, shop] : m_Shops)
			if (std::find(shop.Workers.begin(), shop.Workers.end(), member) != shop.Workers.end() && Find(ctx, name, s)) return name;
		return {};
	}

	bool Workshops::Mine(const TribeContext& ctx, const TribeMember& m, const std::string& kind, const std::string& target) const
	{
		std::string head, building;
		if (m_Shops.empty() || kind != "make" || !Split(target, head, building)) return false;
		const auto it = m_Shops.find(building);
		if (it == m_Shops.end() || std::find(it->second.Workers.begin(), it->second.Workers.end(), m.Name) == it->second.Workers.end()) return false;
		return Active(ctx, building);
	}

	std::string Workshops::Line(const TribeContext& ctx) const
	{
		if (m_Shops.empty()) return {};
		int all = 0, staffed = 0;
		for (const TribePlaced& p : ctx.Do.Placements())
			if (p.State.Done && p.Def && p.Def->Workshop.Any())
			{
				++all;
				if (const Shop* s = Of(p.Name))
					if (std::any_of(s->Workers.begin(), s->Workers.end(), [&](const std::string& w) { const TribeMember* m = ctx.Do.FindMember(w); return m && !m->Dead; })) ++staffed;
			}
		return "workshops " + std::to_string(staffed) + "/" + std::to_string(all) + " staffed";
	}

	// ------------------------------------------------------------------ TL4: the orders
	const char* Workshops::ModeName(Mode mode)
	{
		switch (mode)
		{
		case Mode::Keep: return "keep";
		case Mode::Count: return "count";
		case Mode::Forever: return "forever";
		case Mode::Pause: return "pause";
		default: return "auto";
		}
	}

	const Workshops::Order* Workshops::Listed(const std::string& building, const std::string& recipe) const
	{
		const Shop* shop = Of(building);
		if (!shop) return nullptr;
		for (const Order& o : shop->Orders) if (o.Recipe == recipe) return &o;
		return nullptr;
	}

	void Workshops::DropKeep(TribeContext& ctx, const std::string& building, const Order& gone) const
	{
		if (gone.Kind != Mode::Keep || !ctx.World.Recipes) return;
		const Recipe* r = ctx.World.Recipes->Find(gone.Recipe);
		if (!r) return;
		for (const auto& [name, shop] : m_Shops)   // (another workshop keeps the same thing: the goal stays, TA-4)
			for (const Order& o : shop.Orders)
				if (o.Kind == Mode::Keep && !(name == building && o.Recipe == gone.Recipe))
					if (const Recipe* q = ctx.World.Recipes->Find(o.Recipe); q && q->Output == r->Output) return;
		ctx.Colony.Goals.Off(r->Output);
	}

	Workshops::Reply Workshops::AddOrder(TribeContext& ctx, const std::string& building, const std::string& recipe, const std::string& mode, int n)
	{
		Site site;
		if (!Find(ctx, building, site)) return { false, building + " is not a finished workshop of the clan" };
		const std::vector<const Recipe*> recipes = RecipesOf(ctx, *site.Def);
		const auto r = std::find_if(recipes.begin(), recipes.end(), [&](const Recipe* x) { return x->Id == recipe; });
		if (r == recipes.end()) return { false, building + " does not make " + recipe + " (or the clan does not know how)" };
		if (Listed(building, recipe)) return { false, building + " already has an order for " + recipe };
		Order o{ recipe, Mode::Auto, 0 };
		if (!ParseMode(mode, o.Kind)) return { false, "a mode is auto, keep <n>, count <n>, forever or pause" };
		if ((o.Kind == Mode::Keep || o.Kind == Mode::Count) && (n < 1 || n > StockGoals::kMost)) return { false, std::string(ModeName(o.Kind)) + " takes a number from 1 to " + std::to_string(StockGoals::kMost) };
		if (o.Kind == Mode::Keep || o.Kind == Mode::Count) o.N = n;
		if (o.Kind == Mode::Keep)
			if (std::string why; !ctx.ColonyDo->SetGoal((*r)->Output, n, why)) return { false, why };   // (StockGoals::Set through the services)
		Shop& shop = m_Shops[building];
		shop.Orders.push_back(o);
		return { true, building + ": order " + std::to_string(shop.Orders.size()) + " " + recipe + " " + ModeName(o.Kind) + (o.N > 0 ? " " + std::to_string(o.N) : std::string()) };
	}

	Workshops::Reply Workshops::MoveOrder(const std::string& building, int index, bool up)
	{
		const auto it = m_Shops.find(building);
		if (it == m_Shops.end() || index < 1 || index > static_cast<int>(it->second.Orders.size())) return { false, building + " has no order " + std::to_string(index) };
		std::vector<Order>& list = it->second.Orders;
		const int to = up ? index - 1 : index + 1;
		if (to < 1 || to > static_cast<int>(list.size())) return { true, building + ": " + list[static_cast<size_t>(index - 1)].Recipe + " stays " + std::to_string(index) };
		std::swap(list[static_cast<size_t>(index - 1)], list[static_cast<size_t>(to - 1)]);
		return { true, building + ": " + list[static_cast<size_t>(to - 1)].Recipe + " is order " + std::to_string(to) };
	}

	Workshops::Reply Workshops::RemoveOrder(TribeContext& ctx, const std::string& building, int index)
	{
		const auto it = m_Shops.find(building);
		if (it == m_Shops.end() || index < 1 || index > static_cast<int>(it->second.Orders.size())) return { false, building + " has no order " + std::to_string(index) };
		const Order gone = it->second.Orders[static_cast<size_t>(index - 1)];
		it->second.Orders.erase(it->second.Orders.begin() + (index - 1));
		DropKeep(ctx, building, gone);
		return { true, building + ": no order for " + gone.Recipe + " now" };
	}

	Workshops::Reply Workshops::SetMode(TribeContext& ctx, const std::string& building, int index, const std::string& mode, int n)
	{
		const auto it = m_Shops.find(building);
		if (it == m_Shops.end() || index < 1 || index > static_cast<int>(it->second.Orders.size())) return { false, building + " has no order " + std::to_string(index) };
		Order now = it->second.Orders[static_cast<size_t>(index - 1)];
		const Order before = now;
		if (!ParseMode(mode, now.Kind)) return { false, "a mode is auto, keep <n>, count <n>, forever or pause" };
		if ((now.Kind == Mode::Keep || now.Kind == Mode::Count) && (n < 1 || n > StockGoals::kMost)) return { false, std::string(ModeName(now.Kind)) + " takes a number from 1 to " + std::to_string(StockGoals::kMost) };
		now.N = now.Kind == Mode::Keep || now.Kind == Mode::Count ? n : 0;
		if (now.Kind == Mode::Keep)
		{
			const Recipe* r = ctx.World.Recipes ? ctx.World.Recipes->Find(now.Recipe) : nullptr;
			if (!r) return { false, "there is no recipe " + now.Recipe };
			if (std::string why; !ctx.ColonyDo->SetGoal(r->Output, n, why)) return { false, why };
		}
		it->second.Orders[static_cast<size_t>(index - 1)] = now;
		if (before.Kind == Mode::Keep && now.Kind != Mode::Keep) DropKeep(ctx, building, before);
		return { true, building + ": order " + std::to_string(index) + " " + now.Recipe + " " + ModeName(now.Kind) + (now.N > 0 ? " " + std::to_string(now.N) : std::string()) };
	}

	std::vector<Workshops::OrderState> Workshops::Orders(const TribeContext& ctx, const std::string& building) const
	{
		std::vector<OrderState> out;
		Site site;
		if (Find(ctx, building, site)) Pick(ctx, site, nullptr, &out);
		return out;
	}

	std::string Workshops::Next(const TribeContext& ctx, const std::string& building, std::string* why) const
	{
		Site site;
		if (!Find(ctx, building, site)) return {};
		return Pick(ctx, site, why);
	}

	Workshops::Reply Workshops::Command(TribeContext& ctx, const std::vector<std::string>& w)
	{
		if (w.empty()) return { true, Report(ctx) };
		size_t k = 0;
		while (k < w.size() && w[k] != "assign" && w[k] != "unassign" && w[k] != "others" && w[k] != "order") ++k;
		const std::string building = Joined(w, 0, k);
		Site site;
		if (k == w.size()) return { Find(ctx, building, site), Status(ctx, building) };
		if (!Find(ctx, building, site)) return { false, building + " is not a finished workshop of the clan" };
		const std::string& verb = w[k];
		const size_t rest = w.size() - k - 1;
		if (verb == "assign" || verb == "unassign")
		{
			const std::string member = Joined(w, k + 1, w.size());
			if (member.empty()) return { false, "usage: game workshop <building> " + verb + " <person>" };
			if (verb == "unassign")
				return Unassign(ctx, building, member) ? Reply{ true, building + ": " + member + " no longer works here" } : Reply{ false, member + " does not work at " + building };
			std::string why;
			if (!Assign(ctx, building, member, &why)) return { false, why };
			std::string text = building + ": " + member + " works here";
			// TA-2: the work here goes before the table, even with its category at "-" (the sheet says so)
			const WorkPriorities& table = ctx.Colony.WorkTable;
			std::set<std::string> off;
			for (const Recipe* r : RecipesOf(ctx, *site.Def))
			{
				const std::string job = WorkPriorities::JobOf(ctx, ctx.Do.FindMember(member), "make", r->Id);
				if (!job.empty() && table.Of(member) && table.Number(ctx, member, job) == WorkPriorities::kOff)
					if (const WorkCategoryDef* c = ctx.Config.Work.Categories.CategoryOfJob(job)) off.insert(c->Id);
			}
			for (const std::string& c : off) text += "; " + member + " has " + c + " at - and works here all the same";
			return { true, text };
		}
		if (verb == "others")
		{
			if (rest != 1 || (w[k + 1] != "on" && w[k + 1] != "off")) return { false, "usage: game workshop <building> others on|off" };
			m_Shops[building].Others = w[k + 1] == "on";
			return { true, building + (w[k + 1] == "on" ? ": others may help" : ": only its workers make its recipes") };
		}
		// order add <recipe> <mode> [n] | order move <i> up|down | order remove <i> | order mode <i> <mode> [n]
		const std::string what = rest >= 1 ? w[k + 1] : std::string();
		int n = 0, i = 0;
		if (what == "add" && (rest == 3 || (rest == 4 && Number(w[k + 4], n)))) return AddOrder(ctx, building, w[k + 2], w[k + 3], n);
		if (what == "move" && rest == 3 && Number(w[k + 2], i) && (w[k + 3] == "up" || w[k + 3] == "down")) return MoveOrder(building, i, w[k + 3] == "up");
		if (what == "remove" && rest == 2 && Number(w[k + 2], i)) return RemoveOrder(ctx, building, i);
		if (what == "mode" && (rest == 3 || (rest == 4 && Number(w[k + 4], n))) && Number(w[k + 2], i)) return SetMode(ctx, building, i, w[k + 3], n);
		return { false, "usage: game workshop <building> order add <recipe> <auto|keep n|count n|forever|pause> | order move <i> up|down | order remove <i> | order mode <i> <mode> [n]" };
	}

	// ------------------------------------------------------------------ the reserve
	int Workshops::Reserved(const TribeContext& ctx, const std::string& item) const
	{
		if (m_Shops.empty()) return 0;
		if (ctx.Do.IsFood(item) && ctx.Do.FoodDays() < 1.0f) return 0;   // (really hungry: the reserve of food is let go)
		int n = 0;
		for (const auto& [name, shop] : m_Shops)
		{
			if (!Active(ctx, name)) continue;
			const ClanStores::Items& in = Held(ctx.Colony.Stores, In(name));
			if (const auto it = in.find(item); it != in.end()) n += it->second;
		}
		return std::min(n, ctx.Store.Count(item));
	}

	const Inventory& Workshops::Free(const TribeContext& ctx, Inventory& scratch) const
	{
		if (m_Shops.empty() || !ctx.World.Items) return ctx.Store;
		std::map<std::string, int> reserved;
		bool any = false;
		for (const ItemSlot& s : ctx.Store.Stacks())
			if (!reserved.count(s.Id)) { const int n = Reserved(ctx, s.Id); reserved[s.Id] = n; any = any || n > 0; }
		if (!any) return ctx.Store;
		scratch = ctx.Store;
		for (const auto& [id, n] : reserved) if (n > 0) scratch.Remove(id, n);
		return scratch;
	}

	void Workshops::Unreserve(const TribeContext& ctx, std::map<std::string, int>& stock) const
	{
		if (m_Shops.empty()) return;
		for (auto& [id, n] : stock) n = std::max(0, n - Reserved(ctx, id));
	}

	// ------------------------------------------------------------------ choosing the batch
	bool Workshops::Room(const TribeContext& ctx, const Site& site, const Recipe& r) const
	{
		// the same test as the clan's maker (TribeEconomy.cpp FinishEconomy, lesson 22): a batch past the product's cap is not made
		const int have = ctx.Store.Count(r.Output);
		if (have > 0 && have + r.OutputCount > ctx.Do.StoreCap(r.Output)) return false;
		return Units(Held(ctx.Colony.Stores, Out(site.Name))) + r.OutputCount <= std::max(site.Def->Workshop.Output, r.OutputCount);
	}

	std::string Workshops::Lacks(const TribeContext& ctx, const Site& site, const Recipe& r) const
	{
		const ClanStores::Items& in = Held(ctx.Colony.Stores, In(site.Name));
		for (const auto& [id, need] : r.Inputs)   // (the recipe's order: the first it lacks)
		{
			const auto it = in.find(id);
			const int here = it == in.end() ? 0 : it->second;
			if (here >= need) continue;
			const int free = ctx.Store.Count(id) - Reserved(ctx, id);
			if (here + std::max(0, free) < need) return id;
		}
		return {};
	}

	bool Workshops::Planned(const TribeContext& ctx, const std::string& recipe) const
	{
		return std::any_of(ctx.ColonyDo->Plan().Steps.begin(), ctx.ColonyDo->Plan().Steps.end(), [&](const ProductionStep& st) { return st.Recipe == recipe; });
	}

	std::string Workshops::Asked(const TribeContext& ctx, const Order& o, const Recipe& r) const
	{
		switch (o.Kind)
		{
		case Mode::Pause: return "paused";
		case Mode::Count: return o.N > 0 ? std::string() : std::string("done");
		case Mode::Forever: return {};
		case Mode::Keep:
		{
			// TA-4: the clan's goal of its product is the number (the stock tab may have changed it); the order's own while there is none
			const auto g = ctx.Colony.Goals.All().find(r.Output);
			const int goal = g != ctx.Colony.Goals.All().end() ? g->second : o.N;
			const int have = ctx.ColonyDo->GoalHave(r.Output);
			return have < goal ? std::string() : "has " + std::to_string(have) + " of " + std::to_string(goal);
		}
		default: return Planned(ctx, r.Id) ? std::string() : std::string("the clan wants none now");
		}
	}

	std::string Workshops::Pick(const TribeContext& ctx, const Site& site, std::string* why, std::vector<OrderState>* states) const
	{
		const Shop* shop = Of(site.Name);
		const std::vector<const Recipe*> recipes = RecipesOf(ctx, *site.Def);
		auto mine = [&](const std::string& id) { return std::any_of(recipes.begin(), recipes.end(), [&](const Recipe* r) { return r->Id == id; }); };
		// "" it can be made now; else why not (lesson 22: the same test of room as the one who makes it, Finish)
		auto test = [&](const std::string& id, const std::string& notAsked) -> std::string
		{
			if (!notAsked.empty()) return notAsked;
			const Recipe* r = ctx.World.Recipes->Find(id);
			if (!Room(ctx, site, *r)) return "no room for " + r->Output;
			if (const std::string item = Lacks(ctx, site, *r); !item.empty()) return "lacks " + item;   // T389: the first input it lacks, by id (the sheet draws its icon)
			return {};
		};
		std::string picked, skipped;
		bool any = false;
		auto skip = [&](const std::string& id, const std::string& w) { skipped += (skipped.empty() ? "" : ", ") + id + " (" + w + ")"; };
		// the batch under way first (it went to eat half way through), unless its order is paused
		if (shop && !shop->Recipe.empty() && shop->Done > 0.0f && mine(shop->Recipe))
		{
			const Order* o = Listed(site.Name, shop->Recipe);
			if (!o || o->Kind != Mode::Pause)
			{
				any = true;
				if (const std::string w = test(shop->Recipe, {}); w.empty()) picked = shop->Recipe;
				else skip(shop->Recipe, w);
			}
		}
		// TL4: the orders, first first
		if (shop)
			for (const Order& o : shop->Orders)
			{
				any = true;
				const Recipe* r = mine(o.Recipe) ? ctx.World.Recipes->Find(o.Recipe) : nullptr;
				std::string w = r ? test(o.Recipe, Asked(ctx, o, *r)) : std::string("not made here now");
				if (w.empty() && picked.empty()) picked = o.Recipe;
				else if (w.empty() && picked != o.Recipe) w = "after " + picked;
				else if (!w.empty() && picked.empty()) skip(o.Recipe, w);
				if (states) states->push_back({ o, w });
			}
		// then the rest of its recipes as auto, in the plan's order
		if (picked.empty())
			for (const ProductionStep& st : ctx.ColonyDo->Plan().Steps)
			{
				if (!mine(st.Recipe) || Listed(site.Name, st.Recipe) || (shop && shop->Done > 0.0f && shop->Recipe == st.Recipe)) continue;
				any = true;
				if (const std::string w = test(st.Recipe, {}); w.empty()) { picked = st.Recipe; break; }
				else skip(st.Recipe, w);
			}
		// T389: nothing asked of it says what the player can do (an order); else why each one is skipped
		if (picked.empty() && why) *why = !any || skipped.empty() ? std::string("no orders: add a recipe") : "skips " + skipped;
		return picked;
	}

	int Workshops::Fill(TribeContext& ctx, const Site& site, const Recipe& r, const glm::vec2& at, glm::vec2* from) const
	{
		ClanStores& stores = ctx.Colony.Stores;
		const std::string in = In(site.Name);
		// what the input holds that this recipe does not use goes back to the fire's share (a recipe changed)
		for (const auto& [id, n] : ClanStores::Items(Held(stores, in))) if (!r.Inputs.count(id)) stores.Take(in, id, n);
		const int per = std::max(1, Per(r));
		const int room = std::max(site.Def->Workshop.Input, per);
		int batches = room / per;
		const ClanStores::Items held = Held(stores, in);
		for (const auto& [id, need] : r.Inputs)
		{
			const auto h = held.find(id);
			const int here = h == held.end() ? 0 : h->second;
			const int free = std::max(0, ctx.Store.Count(id) - Reserved(ctx, id));
			batches = std::min(batches, (here + free) / need);
		}
		int moved = 0;
		bool fetched = false;
		for (const auto& [id, need] : r.Inputs)
		{
			const auto h = held.find(id);
			int lack = batches * need - (h == held.end() ? 0 : h->second);
			for (int guard = 0; lack > 0 && guard < 16; ++guard)
			{
				StoreLayout::Place place;
				const std::string source = stores.Source(ctx, id, lack, at, &place);
				if (source == "-" || source == in) break;
				const int n = source.empty() ? std::min(lack, stores.AtCamp(ctx, id)) : stores.Take(source, id, lack);
				if (n <= 0) break;
				stores.Put(in, id, n);
				lack -= n;
				moved += n;
				if (!source.empty() && !fetched && from) { *from = place.Door; fetched = true; }
			}
		}
		return moved;
	}

	// ------------------------------------------------------------------ the hooks
	bool Workshops::Owns(const TribeContext& ctx, const std::string& recipe) const
	{
		if (m_Shops.empty()) return false;
		for (const auto& [name, shop] : m_Shops)
		{
			Site s;
			if (!Active(ctx, name) || !Find(ctx, name, s)) continue;
			for (const Recipe* r : RecipesOf(ctx, *s.Def)) if (r->Id == recipe) return true;
		}
		return false;
	}

	void Workshops::Post(TribeContext& ctx)
	{
		if (m_Shops.empty()) return;
		// an inactive workshop lets go of its places (what they held lies by the fire): it is as before; its state goes too unless it keeps
		// orders or "others" for later (TL3, TL4), and all of it when its building is gone
		for (auto it = m_Shops.begin(); it != m_Shops.end();)
		{
			Shop& shop = it->second;
			shop.Workers.erase(std::remove_if(shop.Workers.begin(), shop.Workers.end(), [&](const std::string& w)
			{
				return std::none_of(ctx.Members.begin(), ctx.Members.end(), [&](const TribeMember& m) { return m.Name == w && !m.Dead; });
			}), shop.Workers.end());
			if (Active(ctx, it->first)) { ++it; continue; }
			for (const std::string& key : { In(it->first), Out(it->first) })
				for (const auto& [id, n] : ClanStores::Items(Held(ctx.Colony.Stores, key))) ctx.Colony.Stores.Take(key, id, n);
			Site gone;
			if (Kept(shop) && Find(ctx, it->first, gone)) { ++it; continue; }
			it = m_Shops.erase(it);
		}
		const JobRules& rules = ctx.Config.Work.Jobs;
		const EconomyRules& econ = ctx.Config.Econ;
		for (const auto& [name, shop] : m_Shops)
		{
			Site site;
			if (!Active(ctx, name) || !Find(ctx, name, site)) continue;
			const std::string recipe = Pick(ctx, site);
			const int hands = std::max(1, static_cast<int>(shop.Workers.size()) + (shop.Others ? 1 : 0));   // (no worker: anyone, one at a time)
			if (!recipe.empty())
				ctx.Board.Post("make", recipe + "@" + name, ctx.Do.SkillFamilyOf("craft"), 1.0f, econ.Production.Priority, hands,
					"make " + ctx.World.Recipes->Find(recipe)->Output + " at " + name, ctx.Time, rules);
			// others carry to its input while someone is at it and it runs low
			const int inUnits = Units(Held(ctx.Colony.Stores, In(name)));
			const Job* making = recipe.empty() ? nullptr : ctx.Board.Find("make " + recipe + "@" + name);
			const bool working = making && !making->Claims.empty();
			if (!recipe.empty() && working && static_cast<float>(inUnits) < Config.SupplyBelow * static_cast<float>(site.Def->Workshop.Input))
			{
				bool more = false;   // (something free to carry)
				for (const auto& [id, need] : ctx.World.Recipes->Find(recipe)->Inputs) more = more || ctx.Store.Count(id) - Reserved(ctx, id) >= need;
				if (more)
					ctx.Board.Post("haul", kSupply + name, "", 1.0f, econ.Logistics.Priority, 1, name + " is short of what it works", ctx.Time, rules);
			}
			// and from its output to the store
			const int outUnits = Units(Held(ctx.Colony.Stores, Out(name)));
			if (outUnits > 0 && outUnits >= std::min(std::max(1, econ.Logistics.HaulAt), site.Def->Workshop.Output))
				ctx.Board.Post("haul", kOutOf + name, "", static_cast<float>(outUnits), econ.Logistics.Priority, 1, name + " holds " + std::to_string(outUnits) + " things it made", ctx.Time, rules);
		}
	}

	float Workshops::JobScore(const TribeContext& ctx, const TribeMember& m, const Job& job) const
	{
		std::string head, building;
		if (job.Kind == "make" && job.Target.find('@') == std::string::npos && Owns(ctx, job.Target)) return 0.0f;   // (a loose make left from before the workshop took it: let go)
		if ((job.Kind != "make" && job.Kind != "haul") || !Split(job.Target, head, building)) return -1.0f;
		if (job.Kind == "haul" && head + "@" != kSupply && head + "@" != kOutOf) return -1.0f;
		Site site;
		const auto it = m_Shops.find(building);
		if (!m.Body || !Find(ctx, building, site) || it == m_Shops.end()) return 0.0f;
		const float reach = Falloff(glm::distance(ctx.Do.Where(m), site.Pos), 100.0f);
		if (job.Kind == "make")
		{
			// TA-3: with workers assigned only they make its recipes, unless the player lets others help; with none, anyone
			const std::vector<std::string>& workers = it->second.Workers;
			if (!workers.empty() && !it->second.Others && std::find(workers.begin(), workers.end(), m.Name) == workers.end()) return 0.0f;
			if (!ColonyOrders::Unfit(ctx, m).empty()) return 0.0f;   // TL3: a critical need cuts the workshop's work (its claim is let go)
			const Recipe* r = ctx.World.Recipes->Find(head);
			if (!r) return 0.0f;
			if (ctx.Knowledge.Gated() && !ctx.Knowledge.CanMake(m.Name, r->Id)) return 0.0f;
			if (!Room(ctx, site, *r) || !Lacks(ctx, site, *r).empty()) return 0.0f;
			return job.Priority * reach;
		}
		if (!EmptyHanded(ctx, m)) return 0.0f;   // it goes with an empty bag
		const float liking = 0.5f + 0.5f * std::clamp(ctx.Do.MemberWeight(m, "haul"), 0.0f, 1.5f);
		return job.Priority * liking * reach;
	}

	void Workshops::Where(const TribeContext& ctx, const std::string& target, glm::vec2& where) const
	{
		std::string head, building;
		Site site;
		if (Split(target, head, building) && Find(ctx, building, site)) where = site.Pos;
	}

	int Workshops::Execute(TribeContext& ctx, TribeMember& m, const UtilityOption& o)
	{
		std::string head, building;
		if ((o.Kind != "make" && o.Kind != "haul") || !Split(o.Target, head, building)) return -1;
		if (o.Kind == "haul" && head + "@" != kSupply && head + "@" != kOutOf) return -1;
		Site site;
		if (!m.Body || !Find(ctx, building, site)) return 0;
		const glm::vec2 spot = Beside(site.Pos, ctx.Do.IndexOf(m), site.Def->Radius() + 0.6f, m.Body);
		const auto found = m_Shops.find(building);   // (no new entry: a workshop with no worker saves nothing)
		if (found == m_Shops.end()) return 0;
		Shop& shop = found->second;
		if (o.Kind == "make")
		{
			// the batch under way goes on first (it went to eat half way through)
			std::string id = head;
			const Order* held = Listed(building, shop.Recipe);
			if (!shop.Recipe.empty() && shop.Done > 0.0f && shop.Recipe != head && ctx.World.Recipes->Find(shop.Recipe) && !(held && held->Kind == Mode::Pause)) id = shop.Recipe;   // (TL4: not a paused one)
			const Recipe* r = ctx.World.Recipes->Find(id);
			if (!r) return 0;
			// TL4: a new batch only of what the workshop would make now (a goal met or an order paused since the board's last refresh: none)
			if ((shop.Done <= 0.0f || shop.Recipe != id) && Pick(ctx, site) != id) return 0;
			if (shop.Recipe != id) { shop.Recipe = id; shop.Done = 0.0f; }
			glm::vec2 from{ 0.0f };
			std::string fetch;
			if (Fill(ctx, site, *r, ctx.Do.Where(m), &from) > 0 && from != glm::vec2(0.0f)) fetch = Go(Beside(from, ctx.Do.IndexOf(m), 0.9f, m.Body), "wait 1") + " | ";
			const ClanStores::Items& in = Held(ctx.Colony.Stores, In(building));
			for (const auto& [item, need] : r->Inputs)
				if (const auto h = in.find(item); h == in.end() || h->second < need) return 0;   // (no batch's worth: nothing to do)
			const float total = BatchSeconds(ctx, m, *r, site.Def);
			const float slice = std::max(0.1f, std::min(Config.Slice, total - shop.Done));
			if (!ctx.Do.Order(m, fetch + Go(spot, Wait(slice)))) return 0;
			m_Slices[m.Name] = slice;
			m.Job = "make";
			m.Detail = id + "@" + building;
			ctx.Do.Say(m, "goes to make " + r->Output + " at " + building);
			return 1;
		}
		if (head + "@" == kSupply)
		{
			const Recipe* r = shop.Recipe.empty() ? nullptr : ctx.World.Recipes->Find(shop.Recipe);
			if (!r) { const std::string id = Pick(ctx, site); r = id.empty() ? nullptr : ctx.World.Recipes->Find(id); }
			if (!r) return 0;
			glm::vec2 from{ 0.0f };
			const int moved = Fill(ctx, site, *r, ctx.Do.Where(m), &from);
			if (moved <= 0) return 0;
			const std::string fetch = from != glm::vec2(0.0f) ? Go(Beside(from, ctx.Do.IndexOf(m), 0.9f, m.Body), "wait 1") + " | " : Go(ctx.Do.CampSpot(m), "wait 1") + " | ";
			if (!ctx.Do.Order(m, fetch + Go(spot, "wait 1"))) return 0;
			m.Job = "haul";
			m.Detail = std::string(kSupply) + building;
			ctx.Do.Say(m, "carries " + std::to_string(moved) + " things to " + building + " for its work");
			return 1;
		}
		if (Units(Held(ctx.Colony.Stores, Out(building))) <= 0) return 0;
		if (!ctx.Do.Order(m, Go(spot, "wait 1"))) return 0;
		m.Job = "haul";
		m.Detail = std::string(kOutOf) + building;
		ctx.Do.Say(m, "goes to fetch what " + building + " made");
		return 1;
	}

	bool Workshops::Finish(TribeContext& ctx, TribeMember& m, const std::string& job)
	{
		std::string head, building;
		if ((job != "make" && job != "haul") || !Split(m.Detail, head, building)) return false;
		if (job == "haul" && head + "@" != kSupply && head + "@" != kOutOf) return false;   // (the fire's reserve@<store> is the stores')
		Site site;
		if (!m.Body || !Find(ctx, building, site)) return true;
		if (glm::distance(ctx.Do.Where(m), site.Pos) > site.Def->Radius() + 3.0f) { ctx.Do.Say(m, "could not get to " + building); return true; }
		if (job == "haul" && head + "@" == kSupply)
		{
			ctx.Board.Progress(m.Name, 1.0f, ctx.Time);
			return true;
		}
		Inventory& bag = m.Body->Bag();
		if (job == "haul")   // out@: what it made, to the store
		{
			const std::string out = Out(building);
			int room = ctx.Do.CarryLimit(m), moved = 0;
			for (const auto& [id, n] : ClanStores::Items(Held(ctx.Colony.Stores, out)))
			{
				if (room <= 0) break;
				const int k = ctx.Store.Transfer(*ctx.World.Items, bag, id, std::min(room, n));
				ctx.Colony.Stores.Take(out, id, k);
				room -= k;
				moved += k;
			}
			if (moved == 0) return true;
			ctx.Logistics.State().Hauled += moved;
			ctx.Board.Progress(m.Name, static_cast<float>(moved), ctx.Time);
			ctx.Do.Say(m, "picks up " + std::to_string(moved) + " things at " + building + " for the store");
			StoreLayout::Place to;
			std::string shed;
			if (ClanStores::Active(ctx))
				for (const ItemSlot& s : bag.Stacks())
					if (shed.empty() && s.Count > 0) shed = ctx.Colony.Stores.Destination(ctx, s.Id, ctx.Do.Where(m), &to);
			const glm::vec2 spot = shed.empty() ? ctx.Do.CampSpot(m) : Beside(to.Door, ctx.Do.IndexOf(m), 0.9f, m.Body);
			if (ctx.Do.Order(m, Go(spot, "wait 1"))) { m.Job = "deposit"; m.Detail = shed.empty() ? std::string("hauled") : "hauled@" + shed; }
			return true;
		}
		// make: one stretch of work more; the batch when it has had all of it
		const Recipe* r = ctx.World.Recipes->Find(head);
		const auto found = m_Shops.find(building);
		if (!r || found == m_Shops.end()) return true;
		Shop& shop = found->second;
		float slice = 0.0f;
		if (const auto s = m_Slices.find(m.Name); s != m_Slices.end()) { slice = s->second; m_Slices.erase(s); }
		if (shop.Recipe != head) { shop.Recipe = head; shop.Done = 0.0f; }
		shop.Done += slice;
		ctx.Board.Progress(m.Name, 0.0f, ctx.Time);   // (the claim is alive)
		const float total = BatchSeconds(ctx, m, *r, site.Def);
		if (shop.Done + 1e-3f < total) return true;
		if (!Room(ctx, site, *r))
		{
			ctx.Do.Say(m, "does not make " + r->Output + " at " + building + ": there is no room for it");
			return true;
		}
		const std::string in = In(building);
		const ClanStores::Items& held = Held(ctx.Colony.Stores, in);
		for (const auto& [id, need] : r->Inputs)
			if (const auto h = held.find(id); h == held.end() || h->second < need) { ctx.Do.Say(m, "cannot make " + r->Output + " at " + building + ": its input lacks " + id); return true; }
		const std::set<std::string> known = ctx.Knowledge.KnownRecipes(m.Name, *ctx.World.Recipes);
		if (!ctx.World.Recipes->Craft(*ctx.World.Items, ctx.Store, r->Id, r->Station, ctx.Knowledge.Gated() ? &known : nullptr))
		{
			ctx.Do.Say(m, "cannot make " + r->Output + " at " + building + ": " + ctx.World.Recipes->WhyNot(*ctx.World.Items, ctx.Store, r->Id, r->Station));
			return true;
		}
		for (const auto& [id, need] : r->Inputs) ctx.Colony.Stores.Take(in, id, need);
		ctx.Colony.Stores.Put(Out(building), r->Output, r->OutputCount);
		shop.Done = 0.0f;
		shop.Recipe.clear();
		for (auto o = shop.Orders.begin(); o != shop.Orders.end(); ++o)   // TL4: a count goes down by what was made, and goes when it is done
			if (o->Recipe == r->Id && o->Kind == Mode::Count)
			{
				o->N -= r->OutputCount;
				if (o->N <= 0) { ctx.Do.Say(m, "has made the " + r->Output + " " + building + " was asked for"); shop.Orders.erase(o); }
				break;
			}
		ctx.ColonyDo->Witnessed(m, r->Id, std::string());
		ctx.Logistics.State().Made[r->Output] += r->OutputCount;
		++m.Made;
		ctx.Do.Say(m, "makes " + std::to_string(r->OutputCount) + " " + r->Output + " at " + building);
		ctx.Do.Practise(m, "craft", "craft", 1.0f);
		ctx.Board.Progress(m.Name, 1.0f, ctx.Time);
		return true;
	}

	void Workshops::Wants(const TribeContext& ctx, std::vector<ProductionWant>& out) const
	{
		if (m_Shops.empty() || !ctx.World.Recipes) return;
		for (const auto& [name, shop] : m_Shops)
		{
			Site site;
			if (shop.Orders.empty() || !Find(ctx, name, site)) continue;
			for (const Order& o : shop.Orders)
			{
				if (!(o.Kind == Mode::Count && o.N > 0) && o.Kind != Mode::Forever) continue;
				const Recipe* r = ctx.World.Recipes->Find(o.Recipe);
				if (!r || !Room(ctx, site, *r)) continue;   // (lesson 22: what the workshop would not make is not asked for)
				// the planner sets aside what the store holds first (as StockGoals::Wants)
				const int more = o.Kind == Mode::Count ? o.N : std::max(1, r->OutputCount);
				out.push_back({ r->Output, ctx.Store.Count(r->Output) + more,
					o.Kind == Mode::Count ? "you asked " + name + " for " + std::to_string(o.N) + " more" : name + " makes it without end" });
			}
		}
	}

	// ------------------------------------------------------------------ for people and checks
	std::string Workshops::Status(const TribeContext& ctx, const std::string& building) const
	{
		Site site;
		if (!Find(ctx, building, site)) return building + " is not a finished workshop of the clan";
		auto list = [&](const std::string& key, int cap)
		{
			const ClanStores::Items& items = Held(ctx.Colony.Stores, key);
			std::string s;
			for (const auto& [id, n] : items) s += (s.empty() ? "" : ", ") + id + " " + std::to_string(n);
			return (s.empty() ? std::string("empty") : s) + " (" + std::to_string(Units(items)) + "/" + std::to_string(cap) + ")";
		};
		const Shop* shop = Of(building);
		std::string workers;
		if (shop) for (const std::string& w : shop->Workers) workers += (workers.empty() ? "" : ", ") + w;
		std::string s = building + ": " + (Active(ctx, building) ? "active" : "inactive (no worker)") + "; workers " + (workers.empty() ? std::string("none") : workers)
			+ " of " + std::to_string(site.Def->Workshop.Workers) + "; in " + list(In(building), site.Def->Workshop.Input) + "; out " + list(Out(building), site.Def->Workshop.Output);
		if (shop && !shop->Recipe.empty())
		{
			const Recipe* r = ctx.World.Recipes ? ctx.World.Recipes->Find(shop->Recipe) : nullptr;
			const TribeMember* w = nullptr;
			for (const TribeMember& m : ctx.Members) if (!m.Dead && !shop->Workers.empty() && m.Name == shop->Workers.front()) w = &m;
			const float total = r && w ? BatchSeconds(ctx, *w, *r, site.Def) : 0.0f;
			char b[96];
			std::snprintf(b, sizeof b, "; batch %s %.0f%% (%.0f/%.0f s)", shop->Recipe.c_str(), total > 0.0f ? 100.0 * static_cast<double>(std::min(1.0f, shop->Done / total)) : 0.0,
				static_cast<double>(shop->Done), static_cast<double>(total));
			s += b;
		}
		else s += "; batch none";
		if (Active(ctx, building))
		{
			std::string why;
			const std::string next = Pick(ctx, site, &why);
			s += next.empty() ? "; idle: " + why : "; next " + next;
		}
		if (shop && shop->Others) s += "; others may help";
		// TL4: "; orders 1 flint_axe keep 5 (has 5 of 5), 2 arrows count 3"
		const std::vector<OrderState> orders = Orders(ctx, building);
		for (size_t i = 0; i < orders.size(); ++i)
		{
			const Order& o = orders[i].What;
			int n = o.N;
			if (o.Kind == Mode::Keep)
				if (const Recipe* r = ctx.World.Recipes ? ctx.World.Recipes->Find(o.Recipe) : nullptr)
					if (const auto g = ctx.Colony.Goals.All().find(r->Output); g != ctx.Colony.Goals.All().end()) n = g->second;
			s += std::string(i == 0 ? "; orders " : ", ") + std::to_string(i + 1) + " " + o.Recipe + " " + ModeName(o.Kind)
				+ (o.Kind == Mode::Keep || o.Kind == Mode::Count ? " " + std::to_string(n) : std::string()) + (orders[i].Why.empty() ? std::string() : " (" + orders[i].Why + ")");
		}
		return s;
	}

	std::string Workshops::Report(const TribeContext& ctx) const
	{
		std::string s;
		for (const TribePlaced& p : ctx.Do.Placements())
			if (p.State.Done && p.Def && p.Def->Workshop.Any()) s += (s.empty() ? "" : "\n") + Status(ctx, p.Name);
		return s.empty() ? std::string("the clan has no workshop") : s;
	}

	std::vector<std::string> Workshops::Violations(const TribeContext& ctx)
	{
		// (the ledger against the total is not checked here: within an update a take that did not say where waits for the next Reconcile)
		std::vector<std::string> out;
		for (const auto& [key, items] : ctx.Colony.Stores.Ledger())
		{
			std::string building;
			bool output = false;
			if (!IsPlace(key, &building, &output)) continue;
			Site site;
			if (!Find(ctx, building, site)) { out.push_back(key + " holds things but " + building + " is no workshop standing"); continue; }
			int most = output ? site.Def->Workshop.Output : site.Def->Workshop.Input;
			for (const Recipe* r : RecipesOf(ctx, *site.Def)) most = std::max(most, output ? r->OutputCount : Per(*r));   // (a batch larger than the place still fits once)
			if (Units(items) > most) out.push_back(key + " holds " + std::to_string(Units(items)) + " over its room " + std::to_string(most));
		}
		return out;
	}

	std::string Workshops::ToJson() const
	{
		Json shops = Json::object();
		for (const auto& [name, s] : m_Shops)
		{
			Json j = { { "workers", s.Workers } };
			if (!s.Recipe.empty()) { j["recipe"] = s.Recipe; j["done"] = std::round(static_cast<double>(s.Done) * 1000.0) / 1000.0; }
			if (s.Others) j["others"] = true;   // TL3
			if (!s.Orders.empty())              // TL4
			{
				Json list = Json::array();
				for (const Order& o : s.Orders)
				{
					Json oj = { { "recipe", o.Recipe }, { "mode", ModeName(o.Kind) } };
					if (o.N != 0) oj["n"] = o.N;
					list.push_back(oj);
				}
				j["orders"] = list;
			}
			shops[name] = j;
		}
		return Json{ { "version", 2 }, { "shops", shops } }.dump();
	}

	bool Workshops::FromJson(const std::string& json)
	{
		const Json j = Json::parse(json, nullptr, false);
		if (j.is_discarded() || !j.is_object() || j.value("version", 0) < 1 || j.value("version", 0) > 2 || !j.contains("shops") || !j["shops"].is_object()) return false;   // (1: TL2, no others nor orders)
		std::map<std::string, Shop> shops;
		for (const auto& [name, o] : j["shops"].items())
		{
			if (!o.is_object() || !o.contains("workers") || !o["workers"].is_array()) return false;
			Shop s;
			for (const Json& w : o["workers"]) { if (!w.is_string()) return false; s.Workers.push_back(w.get<std::string>()); }
			if (o.contains("recipe")) { if (!o["recipe"].is_string()) return false; s.Recipe = o["recipe"].get<std::string>(); }
			if (o.contains("done")) { if (!o["done"].is_number()) return false; s.Done = std::max(0.0f, o["done"].get<float>()); }
			if (o.contains("others")) { if (!o["others"].is_boolean()) return false; s.Others = o["others"].get<bool>(); }
			if (o.contains("orders"))
			{
				if (!o["orders"].is_array()) return false;
				for (const Json& oj : o["orders"])
				{
					Order order;
					if (!oj.is_object() || !oj.contains("recipe") || !oj["recipe"].is_string() || !oj.contains("mode") || !oj["mode"].is_string() || !ParseMode(oj["mode"].get<std::string>(), order.Kind)) return false;
					order.Recipe = oj["recipe"].get<std::string>();
					if (oj.contains("n")) { if (!oj["n"].is_number_integer()) return false; order.N = oj["n"].get<int>(); }
					s.Orders.push_back(order);
				}
			}
			shops[name] = std::move(s);
		}
		m_Shops = std::move(shops);
		m_Slices.clear();
		return true;
	}

	// ------------------------------------------------------------------ T10 K12b-2: the Tribe& forms, for the hosts that hold a tribe (on tribe.Context())
	float Workshops::BatchSeconds(const Tribe& tribe, const TribeMember& m, const Recipe& r, const BuildingDef* shop) { return BatchSeconds(tribe.Context(), m, r, shop); }
	std::string Workshops::CraftWait(const Tribe& tribe, const TribeMember& m, const std::string& recipe) { return CraftWait(tribe.Context(), m, recipe); }
	bool Workshops::Find(const Tribe& tribe, const std::string& building, Site& out) { return Find(tribe.Context(), building, out); }
	std::vector<const Recipe*> Workshops::RecipesOf(const Tribe& tribe, const BuildingDef& def) { return RecipesOf(tribe.Context(), def); }
	bool Workshops::Active(const Tribe& tribe, const std::string& building) const { return Active(tribe.Context(), building); }
	bool Workshops::AnyActive(const Tribe& tribe) const { return AnyActive(tribe.Context()); }
	bool Workshops::Assign(Tribe& tribe, const std::string& building, const std::string& member, std::string* why) { TribeContext ctx = tribe.Context(); return Assign(ctx, building, member, why); }
	bool Workshops::Unassign(Tribe& tribe, const std::string& building, const std::string& member) { TribeContext ctx = tribe.Context(); return Unassign(ctx, building, member); }
	std::string Workshops::WorkplaceOf(const Tribe& tribe, const std::string& member) const { return WorkplaceOf(tribe.Context(), member); }
	bool Workshops::Mine(const Tribe& tribe, const TribeMember& m, const std::string& kind, const std::string& target) const { return Mine(tribe.Context(), m, kind, target); }
	std::string Workshops::Line(const Tribe& tribe) const { return Line(tribe.Context()); }
	Workshops::Reply Workshops::AddOrder(Tribe& tribe, const std::string& building, const std::string& recipe, const std::string& mode, int n) { TribeContext ctx = tribe.Context(); return AddOrder(ctx, building, recipe, mode, n); }
	Workshops::Reply Workshops::RemoveOrder(Tribe& tribe, const std::string& building, int index) { TribeContext ctx = tribe.Context(); return RemoveOrder(ctx, building, index); }
	Workshops::Reply Workshops::SetMode(Tribe& tribe, const std::string& building, int index, const std::string& mode, int n) { TribeContext ctx = tribe.Context(); return SetMode(ctx, building, index, mode, n); }
	std::vector<Workshops::OrderState> Workshops::Orders(const Tribe& tribe, const std::string& building) const { return Orders(tribe.Context(), building); }
	std::string Workshops::Next(const Tribe& tribe, const std::string& building, std::string* why) const { return Next(tribe.Context(), building, why); }
	Workshops::Reply Workshops::Command(Tribe& tribe, const std::vector<std::string>& words) { TribeContext ctx = tribe.Context(); return Command(ctx, words); }
	int Workshops::Reserved(const Tribe& tribe, const std::string& item) const { return Reserved(tribe.Context(), item); }
	const Inventory& Workshops::Free(const Tribe& tribe, Inventory& scratch) const { return Free(tribe.Context(), scratch); }   // (the tribe's store or `scratch`)
	void Workshops::Unreserve(const Tribe& tribe, std::map<std::string, int>& stock) const { Unreserve(tribe.Context(), stock); }
	bool Workshops::Owns(const Tribe& tribe, const std::string& recipe) const { return Owns(tribe.Context(), recipe); }
	void Workshops::Post(Tribe& tribe) { TribeContext ctx = tribe.Context(); Post(ctx); }
	float Workshops::JobScore(const Tribe& tribe, const TribeMember& m, const Job& job) const { return JobScore(tribe.Context(), m, job); }
	void Workshops::Where(const Tribe& tribe, const std::string& target, glm::vec2& where) const { Where(tribe.Context(), target, where); }
	int Workshops::Execute(Tribe& tribe, TribeMember& m, const UtilityOption& o) { TribeContext ctx = tribe.Context(); return Execute(ctx, m, o); }
	bool Workshops::Finish(Tribe& tribe, TribeMember& m, const std::string& job) { TribeContext ctx = tribe.Context(); return Finish(ctx, m, job); }
	void Workshops::Wants(const Tribe& tribe, std::vector<ProductionWant>& out) const { Wants(tribe.Context(), out); }
	std::string Workshops::Status(const Tribe& tribe, const std::string& building) const { return Status(tribe.Context(), building); }
	std::string Workshops::Report(const Tribe& tribe) const { return Report(tribe.Context()); }
	std::vector<std::string> Workshops::Violations(const Tribe& tribe) { return Violations(tribe.Context()); }
}
