// TL1 + TL2: the time of a batch and the building as a workshop with its input and its output (see Workshops.h).
#include "GB/Game/Workshops.h"
#include "GB/Game/ClanStores.h"
#include "GB/Game/FoodStock.h"
#include "GB/Game/Skills.h"
#include "GB/Game/Tribe.h"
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
		bool EmptyHanded(const Tribe& tribe, const TribeMember& m)
		{
			if (!m.Body || !tribe.Items()) return false;
			for (const ItemSlot& s : m.Body->Bag().Stacks())
			{
				const ItemDef* d = tribe.Items()->Find(s.Id);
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
	}

	// ------------------------------------------------------------------ TL1
	float Workshops::BatchTime(float recipeSeconds, float plainSeconds, float speed, float skillSpeed, float skillEffect)
	{
		if (recipeSeconds <= 0.0f && speed <= 0.0f) return plainSeconds;
		const float base = recipeSeconds > 0.0f ? recipeSeconds : plainSeconds;
		const float pace = std::max(1e-3f, (speed > 0.0f ? speed : 1.0f) * (1.0f + skillSpeed * std::max(0.0f, skillEffect)));
		return base / pace;
	}

	float Workshops::BatchSeconds(const Tribe& tribe, const TribeMember& m, const Recipe& r, const BuildingDef* shop)
	{
		const float plain = tribe.Config.Econ.Production.Seconds;
		if (r.Seconds <= 0.0f && !shop) return plain;   // (M0: a recipe with no seconds outside a workshop, as always)
		const SkillRules& rules = tribe.Config.Work.Skills;
		const std::string family = tribe.SkillFamilyOf("craft");
		const float effect = family.empty() ? 0.0f : SkillEffect(m.Skills, rules, family, tribe.IsProfession(m, family));
		return BatchTime(r.Seconds, plain, shop ? shop->Workshop.Speed : 0.0f, rules.Speed, effect);
	}

	std::string Workshops::CraftWait(const Tribe& tribe, const TribeMember& m, const std::string& recipe)
	{
		const Recipe* r = tribe.m_Recipes ? tribe.m_Recipes->Find(recipe) : nullptr;
		if (!r || r->Seconds <= 0.0f) return "wait 1";
		return Wait(BatchSeconds(tribe, m, *r));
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

	bool Workshops::Find(const Tribe& tribe, const std::string& building, Site& out)
	{
		for (const Tribe::Placed& p : tribe.Placements())
			if (p.Name == building && p.State.Done && p.Def && p.Def->Workshop.Any())
			{
				out = { p.Name, p.Def, p.Pos };
				return true;
			}
		return false;
	}

	std::vector<const Recipe*> Workshops::RecipesOf(const Tribe& tribe, const BuildingDef& def)
	{
		std::vector<const Recipe*> out;
		if (!tribe.m_Recipes) return out;
		for (const std::string& id : tribe.m_Recipes->Ids())
		{
			const Recipe* r = tribe.m_Recipes->Find(id);
			const bool here = (!def.Station.empty() && r->Station == def.Station) || std::find(def.Workshop.Recipes.begin(), def.Workshop.Recipes.end(), id) != def.Workshop.Recipes.end();
			if (here && tribe.ClanKnows(*r)) out.push_back(r);
		}
		return out;
	}

	bool Workshops::Active(const Tribe& tribe, const std::string& building) const
	{
		const auto it = m_Shops.find(building);
		if (it == m_Shops.end() || it->second.Workers.empty()) return false;
		Site s;
		if (!Find(tribe, building, s)) return false;
		for (const std::string& w : it->second.Workers)
			for (const TribeMember& m : tribe.m_Members)
				if (m.Name == w && !m.Dead && m.Body) return true;
		return false;
	}

	bool Workshops::AnyActive(const Tribe& tribe) const
	{
		for (const auto& [name, shop] : m_Shops) if (Active(tribe, name)) return true;
		return false;
	}

	const Workshops::Shop* Workshops::Of(const std::string& building) const
	{
		const auto it = m_Shops.find(building);
		return it == m_Shops.end() ? nullptr : &it->second;
	}

	bool Workshops::Assign(Tribe& tribe, const std::string& building, const std::string& member, std::string* why)
	{
		Site s;
		if (!Find(tribe, building, s)) { if (why) *why = building + " is not a finished workshop of the clan"; return false; }
		const auto m = std::find_if(tribe.m_Members.begin(), tribe.m_Members.end(), [&](const TribeMember& x) { return x.Name == member && !x.Dead; });
		if (m == tribe.m_Members.end()) { if (why) *why = "no living member is called " + member; return false; }
		Shop& shop = m_Shops[building];
		if (std::find(shop.Workers.begin(), shop.Workers.end(), member) != shop.Workers.end()) return true;
		if (static_cast<int>(shop.Workers.size()) >= s.Def->Workshop.Workers) { if (why) *why = building + " has no free place"; return false; }
		for (auto& [other, o] : m_Shops) if (other != building) o.Workers.erase(std::remove(o.Workers.begin(), o.Workers.end(), member), o.Workers.end());   // (one workshop a person)
		shop.Workers.push_back(member);
		return true;
	}

	bool Workshops::Unassign(Tribe& tribe, const std::string& building, const std::string& member)
	{
		const auto it = m_Shops.find(building);
		if (it == m_Shops.end()) return false;
		std::vector<std::string>& w = it->second.Workers;
		const size_t before = w.size();
		w.erase(std::remove(w.begin(), w.end(), member), w.end());
		(void)tribe;
		return w.size() != before;
	}

	// ------------------------------------------------------------------ the reserve
	int Workshops::Reserved(const Tribe& tribe, const std::string& item) const
	{
		if (m_Shops.empty()) return 0;
		if (tribe.IsFood(item) && FoodStock::Days(tribe) < 1.0f) return 0;   // (really hungry: the reserve of food is let go)
		int n = 0;
		for (const auto& [name, shop] : m_Shops)
		{
			if (!Active(tribe, name)) continue;
			const ClanStores::Items& in = Held(tribe.m_Stores, In(name));
			if (const auto it = in.find(item); it != in.end()) n += it->second;
		}
		return std::min(n, tribe.m_Store.Count(item));
	}

	const Inventory& Workshops::Free(const Tribe& tribe, Inventory& scratch) const
	{
		if (m_Shops.empty() || !tribe.m_Items) return tribe.m_Store;
		std::map<std::string, int> reserved;
		bool any = false;
		for (const ItemSlot& s : tribe.m_Store.Stacks())
			if (!reserved.count(s.Id)) { const int n = Reserved(tribe, s.Id); reserved[s.Id] = n; any = any || n > 0; }
		if (!any) return tribe.m_Store;
		scratch = tribe.m_Store;
		for (const auto& [id, n] : reserved) if (n > 0) scratch.Remove(id, n);
		return scratch;
	}

	void Workshops::Unreserve(const Tribe& tribe, std::map<std::string, int>& stock) const
	{
		if (m_Shops.empty()) return;
		for (auto& [id, n] : stock) n = std::max(0, n - Reserved(tribe, id));
	}

	// ------------------------------------------------------------------ choosing the batch
	bool Workshops::Room(const Tribe& tribe, const Site& site, const Recipe& r) const
	{
		// the same test as the clan's maker (TribeEconomy.cpp FinishEconomy, lesson 22): a batch past the product's cap is not made
		const int have = tribe.m_Store.Count(r.Output);
		if (have > 0 && have + r.OutputCount > tribe.StoreCap(r.Output)) return false;
		return Units(Held(tribe.m_Stores, Out(site.Name))) + r.OutputCount <= std::max(site.Def->Workshop.Output, r.OutputCount);
	}

	bool Workshops::Inputs(const Tribe& tribe, const Site& site, const Recipe& r) const
	{
		const ClanStores::Items& in = Held(tribe.m_Stores, In(site.Name));
		for (const auto& [id, need] : r.Inputs)
		{
			const auto it = in.find(id);
			const int here = it == in.end() ? 0 : it->second;
			if (here >= need) continue;
			const int free = tribe.m_Store.Count(id) - Reserved(tribe, id);
			if (here + std::max(0, free) < need) return false;
		}
		return true;
	}

	std::string Workshops::Pick(const Tribe& tribe, const Site& site, std::string* why) const
	{
		const auto it = m_Shops.find(site.Name);
		const std::vector<const Recipe*> recipes = RecipesOf(tribe, *site.Def);
		auto mine = [&](const std::string& id) { return std::any_of(recipes.begin(), recipes.end(), [&](const Recipe* r) { return r->Id == id; }); };
		std::vector<std::string> order;
		if (it != m_Shops.end() && !it->second.Recipe.empty() && it->second.Done > 0.0f && mine(it->second.Recipe)) order.push_back(it->second.Recipe);   // the batch under way first
		for (const ProductionStep& st : tribe.m_Plan.Steps)
			if (mine(st.Recipe) && std::find(order.begin(), order.end(), st.Recipe) == order.end()) order.push_back(st.Recipe);
		std::string skipped;
		for (const std::string& id : order)
		{
			const Recipe* r = tribe.m_Recipes->Find(id);
			if (!Room(tribe, site, *r)) { skipped += (skipped.empty() ? "" : ", ") + id + " (no room for " + r->Output + ")"; continue; }
			if (!Inputs(tribe, site, *r)) { skipped += (skipped.empty() ? "" : ", ") + id + " (lacks its inputs)"; continue; }
			return id;
		}
		if (why) *why = order.empty() ? std::string("the clan wants nothing it makes") : "skips " + skipped;
		return {};
	}

	int Workshops::Fill(Tribe& tribe, const Site& site, const Recipe& r, const glm::vec2& at, glm::vec2* from) const
	{
		ClanStores& stores = tribe.m_Stores;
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
			const int free = std::max(0, tribe.m_Store.Count(id) - Reserved(tribe, id));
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
				const std::string source = stores.Source(tribe, id, lack, at, &place);
				if (source == "-" || source == in) break;
				const int n = source.empty() ? std::min(lack, stores.AtCamp(tribe, id)) : stores.Take(source, id, lack);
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
	bool Workshops::Owns(const Tribe& tribe, const std::string& recipe) const
	{
		if (m_Shops.empty()) return false;
		for (const auto& [name, shop] : m_Shops)
		{
			Site s;
			if (!Active(tribe, name) || !Find(tribe, name, s)) continue;
			for (const Recipe* r : RecipesOf(tribe, *s.Def)) if (r->Id == recipe) return true;
		}
		return false;
	}

	void Workshops::Post(Tribe& tribe)
	{
		if (m_Shops.empty()) return;
		// an inactive workshop lets go of its places (what they held lies by the fire) and of its state: it is as before
		for (auto it = m_Shops.begin(); it != m_Shops.end();)
		{
			Shop& shop = it->second;
			shop.Workers.erase(std::remove_if(shop.Workers.begin(), shop.Workers.end(), [&](const std::string& w)
			{
				return std::none_of(tribe.m_Members.begin(), tribe.m_Members.end(), [&](const TribeMember& m) { return m.Name == w && !m.Dead; });
			}), shop.Workers.end());
			if (Active(tribe, it->first)) { ++it; continue; }
			for (const std::string& key : { In(it->first), Out(it->first) })
				for (const auto& [id, n] : ClanStores::Items(Held(tribe.m_Stores, key))) tribe.m_Stores.Take(key, id, n);
			it = m_Shops.erase(it);
		}
		const JobRules& rules = tribe.Config.Work.Jobs;
		const EconomyRules& econ = tribe.Config.Econ;
		for (const auto& [name, shop] : m_Shops)
		{
			Site site;
			if (!Find(tribe, name, site)) continue;
			const std::string recipe = Pick(tribe, site);
			if (!recipe.empty())
				tribe.m_Board.Post("make", recipe + "@" + name, tribe.SkillFamilyOf("craft"), 1.0f, econ.Production.Priority, static_cast<int>(shop.Workers.size()),
					"make " + tribe.m_Recipes->Find(recipe)->Output + " at " + name, tribe.m_Time, rules);
			// others carry to its input while its worker is at it and it runs low
			const int inUnits = Units(Held(tribe.m_Stores, In(name)));
			bool working = false;
			for (const std::string& w : shop.Workers)
				if (const Job* held = tribe.m_Board.ClaimOf(w); held && held->Kind == "make" && held->Target == recipe + "@" + name) working = true;
			if (!recipe.empty() && working && static_cast<float>(inUnits) < Config.SupplyBelow * static_cast<float>(site.Def->Workshop.Input))
			{
				bool more = false;   // (something free to carry)
				for (const auto& [id, need] : tribe.m_Recipes->Find(recipe)->Inputs) more = more || tribe.m_Store.Count(id) - Reserved(tribe, id) >= need;
				if (more)
					tribe.m_Board.Post("haul", kSupply + name, "", 1.0f, econ.Logistics.Priority, 1, name + " is short of what it works", tribe.m_Time, rules);
			}
			// and from its output to the store
			const int outUnits = Units(Held(tribe.m_Stores, Out(name)));
			if (outUnits > 0 && outUnits >= std::min(std::max(1, econ.Logistics.HaulAt), site.Def->Workshop.Output))
				tribe.m_Board.Post("haul", kOutOf + name, "", static_cast<float>(outUnits), econ.Logistics.Priority, 1, name + " holds " + std::to_string(outUnits) + " things it made", tribe.m_Time, rules);
		}
	}

	float Workshops::JobScore(const Tribe& tribe, const TribeMember& m, const Job& job) const
	{
		std::string head, building;
		if ((job.Kind != "make" && job.Kind != "haul") || !Split(job.Target, head, building)) return -1.0f;
		if (job.Kind == "haul" && head + "@" != kSupply && head + "@" != kOutOf) return -1.0f;
		Site site;
		const auto it = m_Shops.find(building);
		if (!m.Body || !Find(tribe, building, site) || it == m_Shops.end()) return 0.0f;
		const float reach = Falloff(glm::distance(tribe.Where(m), site.Pos), 100.0f);
		if (job.Kind == "make")
		{
			// TA-3: with workers assigned only they make its recipes (TL3 adds "others may help")
			if (std::find(it->second.Workers.begin(), it->second.Workers.end(), m.Name) == it->second.Workers.end()) return 0.0f;
			const Recipe* r = tribe.m_Recipes->Find(head);
			if (!r) return 0.0f;
			if (tribe.m_Knowledge.Gated() && !tribe.m_Knowledge.CanMake(m.Name, r->Id)) return 0.0f;
			if (!Room(tribe, site, *r) || !Inputs(tribe, site, *r)) return 0.0f;
			return job.Priority * reach;
		}
		if (!EmptyHanded(tribe, m)) return 0.0f;   // it goes with an empty bag
		const float liking = 0.5f + 0.5f * std::clamp(tribe.MemberWeight(m, "haul"), 0.0f, 1.5f);
		return job.Priority * liking * reach;
	}

	void Workshops::Where(const Tribe& tribe, const std::string& target, glm::vec2& where) const
	{
		std::string head, building;
		Site site;
		if (Split(target, head, building) && Find(tribe, building, site)) where = site.Pos;
	}

	int Workshops::Execute(Tribe& tribe, TribeMember& m, const UtilityOption& o)
	{
		std::string head, building;
		if ((o.Kind != "make" && o.Kind != "haul") || !Split(o.Target, head, building)) return -1;
		if (o.Kind == "haul" && head + "@" != kSupply && head + "@" != kOutOf) return -1;
		Site site;
		if (!m.Body || !Find(tribe, building, site)) return 0;
		const glm::vec2 spot = Beside(site.Pos, tribe.IndexOf(m), site.Def->Radius() + 0.6f, m.Body);
		const auto found = m_Shops.find(building);   // (no new entry: a workshop with no worker saves nothing)
		if (found == m_Shops.end()) return 0;
		Shop& shop = found->second;
		if (o.Kind == "make")
		{
			// the batch under way goes on first (it went to eat half way through)
			std::string id = head;
			if (!shop.Recipe.empty() && shop.Done > 0.0f && shop.Recipe != head && tribe.m_Recipes->Find(shop.Recipe)) id = shop.Recipe;
			const Recipe* r = tribe.m_Recipes->Find(id);
			if (!r) return 0;
			if (shop.Recipe != id) { shop.Recipe = id; shop.Done = 0.0f; }
			glm::vec2 from{ 0.0f };
			std::string fetch;
			if (Fill(tribe, site, *r, tribe.Where(m), &from) > 0 && from != glm::vec2(0.0f)) fetch = Go(Beside(from, tribe.IndexOf(m), 0.9f, m.Body), "wait 1") + " | ";
			const ClanStores::Items& in = Held(tribe.m_Stores, In(building));
			for (const auto& [item, need] : r->Inputs)
				if (const auto h = in.find(item); h == in.end() || h->second < need) return 0;   // (no batch's worth: nothing to do)
			const float total = BatchSeconds(tribe, m, *r, site.Def);
			const float slice = std::max(0.1f, std::min(Config.Slice, total - shop.Done));
			if (!tribe.Order(m, fetch + Go(spot, Wait(slice)))) return 0;
			m_Slices[m.Name] = slice;
			m.Job = "make";
			m.Detail = id + "@" + building;
			tribe.Say(m, "goes to make " + r->Output + " at " + building);
			return 1;
		}
		if (head + "@" == kSupply)
		{
			const Recipe* r = shop.Recipe.empty() ? nullptr : tribe.m_Recipes->Find(shop.Recipe);
			if (!r) { const std::string id = Pick(tribe, site); r = id.empty() ? nullptr : tribe.m_Recipes->Find(id); }
			if (!r) return 0;
			glm::vec2 from{ 0.0f };
			const int moved = Fill(tribe, site, *r, tribe.Where(m), &from);
			if (moved <= 0) return 0;
			const std::string fetch = from != glm::vec2(0.0f) ? Go(Beside(from, tribe.IndexOf(m), 0.9f, m.Body), "wait 1") + " | " : Go(tribe.CampSpot(m), "wait 1") + " | ";
			if (!tribe.Order(m, fetch + Go(spot, "wait 1"))) return 0;
			m.Job = "haul";
			m.Detail = std::string(kSupply) + building;
			tribe.Say(m, "carries " + std::to_string(moved) + " things to " + building + " for its work");
			return 1;
		}
		if (Units(Held(tribe.m_Stores, Out(building))) <= 0) return 0;
		if (!tribe.Order(m, Go(spot, "wait 1"))) return 0;
		m.Job = "haul";
		m.Detail = std::string(kOutOf) + building;
		tribe.Say(m, "goes to fetch what " + building + " made");
		return 1;
	}

	bool Workshops::Finish(Tribe& tribe, TribeMember& m, const std::string& job)
	{
		std::string head, building;
		if ((job != "make" && job != "haul") || !Split(m.Detail, head, building)) return false;
		if (job == "haul" && head + "@" != kSupply && head + "@" != kOutOf) return false;   // (the fire's reserve@<store> is the stores')
		Site site;
		if (!m.Body || !Find(tribe, building, site)) return true;
		if (glm::distance(tribe.Where(m), site.Pos) > site.Def->Radius() + 3.0f) { tribe.Say(m, "could not get to " + building); return true; }
		if (job == "haul" && head + "@" == kSupply)
		{
			tribe.m_Board.Progress(m.Name, 1.0f, tribe.m_Time);
			return true;
		}
		Inventory& bag = m.Body->Bag();
		if (job == "haul")   // out@: what it made, to the store
		{
			const std::string out = Out(building);
			int room = tribe.CarryLimit(m), moved = 0;
			for (const auto& [id, n] : ClanStores::Items(Held(tribe.m_Stores, out)))
			{
				if (room <= 0) break;
				const int k = tribe.m_Store.Transfer(*tribe.m_Items, bag, id, std::min(room, n));
				tribe.m_Stores.Take(out, id, k);
				room -= k;
				moved += k;
			}
			if (moved == 0) return true;
			tribe.m_Econ.Hauled += moved;
			tribe.m_Board.Progress(m.Name, static_cast<float>(moved), tribe.m_Time);
			tribe.Say(m, "picks up " + std::to_string(moved) + " things at " + building + " for the store");
			StoreLayout::Place to;
			std::string shed;
			if (ClanStores::Active(tribe))
				for (const ItemSlot& s : bag.Stacks())
					if (shed.empty() && s.Count > 0) shed = tribe.m_Stores.Destination(tribe, s.Id, tribe.Where(m), &to);
			const glm::vec2 spot = shed.empty() ? tribe.CampSpot(m) : Beside(to.Door, tribe.IndexOf(m), 0.9f, m.Body);
			if (tribe.Order(m, Go(spot, "wait 1"))) { m.Job = "deposit"; m.Detail = shed.empty() ? std::string("hauled") : "hauled@" + shed; }
			return true;
		}
		// make: one stretch of work more; the batch when it has had all of it
		const Recipe* r = tribe.m_Recipes->Find(head);
		const auto found = m_Shops.find(building);
		if (!r || found == m_Shops.end()) return true;
		Shop& shop = found->second;
		float slice = 0.0f;
		if (const auto s = m_Slices.find(m.Name); s != m_Slices.end()) { slice = s->second; m_Slices.erase(s); }
		if (shop.Recipe != head) { shop.Recipe = head; shop.Done = 0.0f; }
		shop.Done += slice;
		tribe.m_Board.Progress(m.Name, 0.0f, tribe.m_Time);   // (the claim is alive)
		const float total = BatchSeconds(tribe, m, *r, site.Def);
		if (shop.Done + 1e-3f < total) return true;
		if (!Room(tribe, site, *r))
		{
			tribe.Say(m, "does not make " + r->Output + " at " + building + ": there is no room for it");
			return true;
		}
		const std::string in = In(building);
		const ClanStores::Items& held = Held(tribe.m_Stores, in);
		for (const auto& [id, need] : r->Inputs)
			if (const auto h = held.find(id); h == held.end() || h->second < need) { tribe.Say(m, "cannot make " + r->Output + " at " + building + ": its input lacks " + id); return true; }
		const std::set<std::string> known = tribe.m_Knowledge.KnownRecipes(m.Name, *tribe.m_Recipes);
		if (!tribe.m_Recipes->Craft(*tribe.m_Items, tribe.m_Store, r->Id, r->Station, tribe.m_Knowledge.Gated() ? &known : nullptr))
		{
			tribe.Say(m, "cannot make " + r->Output + " at " + building + ": " + tribe.m_Recipes->WhyNot(*tribe.m_Items, tribe.m_Store, r->Id, r->Station));
			return true;
		}
		for (const auto& [id, need] : r->Inputs) tribe.m_Stores.Take(in, id, need);
		tribe.m_Stores.Put(Out(building), r->Output, r->OutputCount);
		shop.Done = 0.0f;
		shop.Recipe.clear();
		tribe.Witnessed(m, r->Id, std::string());
		tribe.m_Econ.Made[r->Output] += r->OutputCount;
		++m.Made;
		tribe.Say(m, "makes " + std::to_string(r->OutputCount) + " " + r->Output + " at " + building);
		tribe.Practise(m, "craft", "craft", 1.0f);
		tribe.m_Board.Progress(m.Name, 1.0f, tribe.m_Time);
		return true;
	}

	// ------------------------------------------------------------------ for people and checks
	std::string Workshops::Status(const Tribe& tribe, const std::string& building) const
	{
		Site site;
		if (!Find(tribe, building, site)) return building + " is not a finished workshop of the clan";
		auto list = [&](const std::string& key, int cap)
		{
			const ClanStores::Items& items = Held(tribe.m_Stores, key);
			std::string s;
			for (const auto& [id, n] : items) s += (s.empty() ? "" : ", ") + id + " " + std::to_string(n);
			return (s.empty() ? std::string("empty") : s) + " (" + std::to_string(Units(items)) + "/" + std::to_string(cap) + ")";
		};
		const Shop* shop = Of(building);
		std::string workers;
		if (shop) for (const std::string& w : shop->Workers) workers += (workers.empty() ? "" : ", ") + w;
		std::string s = building + ": " + (Active(tribe, building) ? "active" : "inactive (no worker)") + "; workers " + (workers.empty() ? std::string("none") : workers)
			+ " of " + std::to_string(site.Def->Workshop.Workers) + "; in " + list(In(building), site.Def->Workshop.Input) + "; out " + list(Out(building), site.Def->Workshop.Output);
		if (shop && !shop->Recipe.empty())
		{
			const Recipe* r = tribe.m_Recipes ? tribe.m_Recipes->Find(shop->Recipe) : nullptr;
			const TribeMember* w = nullptr;
			for (const TribeMember& m : tribe.m_Members) if (!m.Dead && !shop->Workers.empty() && m.Name == shop->Workers.front()) w = &m;
			const float total = r && w ? BatchSeconds(tribe, *w, *r, site.Def) : 0.0f;
			char b[96];
			std::snprintf(b, sizeof b, "; batch %s %.0f%% (%.0f/%.0f s)", shop->Recipe.c_str(), total > 0.0f ? 100.0 * static_cast<double>(std::min(1.0f, shop->Done / total)) : 0.0,
				static_cast<double>(shop->Done), static_cast<double>(total));
			s += b;
		}
		else s += "; batch none";
		if (Active(tribe, building))
		{
			std::string why;
			const std::string next = Pick(tribe, site, &why);
			s += next.empty() ? "; idle: " + why : "; next " + next;
		}
		return s;
	}

	std::string Workshops::Report(const Tribe& tribe) const
	{
		std::string s;
		for (const Tribe::Placed& p : tribe.Placements())
			if (p.State.Done && p.Def && p.Def->Workshop.Any()) s += (s.empty() ? "" : "\n") + Status(tribe, p.Name);
		return s.empty() ? std::string("the clan has no workshop") : s;
	}

	std::vector<std::string> Workshops::Violations(const Tribe& tribe)
	{
		// (the ledger against the total is not checked here: within an update a take that did not say where waits for the next Reconcile)
		std::vector<std::string> out;
		for (const auto& [key, items] : tribe.m_Stores.Ledger())
		{
			std::string building;
			bool output = false;
			if (!IsPlace(key, &building, &output)) continue;
			Site site;
			if (!Find(tribe, building, site)) { out.push_back(key + " holds things but " + building + " is no workshop standing"); continue; }
			int most = output ? site.Def->Workshop.Output : site.Def->Workshop.Input;
			for (const Recipe* r : RecipesOf(tribe, *site.Def)) most = std::max(most, output ? r->OutputCount : Per(*r));   // (a batch larger than the place still fits once)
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
			shops[name] = j;
		}
		return Json{ { "version", 1 }, { "shops", shops } }.dump();
	}

	bool Workshops::FromJson(const std::string& json)
	{
		const Json j = Json::parse(json, nullptr, false);
		if (j.is_discarded() || !j.is_object() || j.value("version", 0) < 1 || !j.contains("shops") || !j["shops"].is_object()) return false;
		std::map<std::string, Shop> shops;
		for (const auto& [name, o] : j["shops"].items())
		{
			if (!o.is_object() || !o.contains("workers") || !o["workers"].is_array()) return false;
			Shop s;
			for (const Json& w : o["workers"]) { if (!w.is_string()) return false; s.Workers.push_back(w.get<std::string>()); }
			if (o.contains("recipe")) { if (!o["recipe"].is_string()) return false; s.Recipe = o["recipe"].get<std::string>(); }
			if (o.contains("done")) { if (!o["done"].is_number()) return false; s.Done = std::max(0.0f, o["done"].get<float>()); }
			shops[name] = std::move(s);
		}
		m_Shops = std::move(shops);
		m_Slices.clear();
		return true;
	}
}
