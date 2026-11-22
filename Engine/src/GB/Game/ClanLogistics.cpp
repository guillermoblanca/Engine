// H18 · the logistics of the clan (E6 spoilage, E11 stores and stockpiles, N1b pantries): see ClanLogistics.h. Deterministic like the rest:
// maps in id order, ties to the first, no randomness (the rain on the fields comes from the season, not from dice).
// T10 K12a: the bodies are the tribe's of before (TribeEconomy.cpp, and InFlight of Settlement.cpp), moved as they were; only the reads of the
// tribe go through the context (ctx.X for its core, ctx.Do.X and ctx.LogisticsDo->X for its methods; K12b: the store buildings' ledger and the
// households' pantries straight, ctx.Colony.Stores and HomeMeals). Who last brought food (`foodBy`) and the production plan (`plan`) stay in the tribe and come in as parameters.
#include "GB/Game/ClanLogistics.h"
#include "GB/Game/ClanStores.h"
#include "GB/Game/HomeMeals.h"
#include "GB/Game/Production.h"
#include "GB/Game/StoreLayout.h"
#include "GB/Gameplay/GameplayTag.h"
#include "GB/Gameplay/GameplayWorld.h"
#include "GB/Gameplay/Items.h"
#include "GB/Gameplay/Resources.h"
#include "GB/Gameplay/Spoilage.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace GB
{
	namespace
	{
		// (the same as TribeEconomy.cpp's: a member's own place round a store; what is not stored; what a stockpile takes)
		// T214: with a body, a place it can stand on: a station by the river put some members' places in the water, where the way failed trip
		// after trip ("no way to 34.2 17.7", temperate seed 77, 18 times). The next places round the circle are tried; none: its own, as before.
		glm::vec2 Around(const glm::vec2& at, size_t index, float radius, const ITribeBody* body = nullptr)
		{
			for (size_t k = 0; k < 8; ++k)
			{
				const float a = static_cast<float>(index + k) * 2.3999632f;
				const glm::vec2 p = at + glm::vec2(std::cos(a), std::sin(a)) * radius;
				if (!body || body->CanStandAt(p)) return p;
			}
			const float a = static_cast<float>(index) * 2.3999632f;
			return at + glm::vec2(std::cos(a), std::sin(a)) * radius;
		}

		bool Tagged(const ItemDef& d, const std::string& tag)
		{
			if (tag.empty()) return false;
			for (const std::string& t : d.Tags) if (GameplayTag::TagMatches(tag, t)) return true;
			return false;
		}

		// What a member keeps when it empties its bag at a store: its tools and its container (a basket is carried, not stored).
		bool Kept(const ItemLibrary& items, const std::string& id)
		{
			const ItemDef* d = items.Find(id);
			return d && (d->Category == "tool" || Tagged(*d, "Item.Container"));
		}

		bool Takes(const StoreKind& kind, const ItemDef* d)
		{
			if (kind.Accepts.empty()) return true;
			if (!d) return false;
			for (const std::string& tag : kind.Accepts) if (Tagged(*d, tag)) return true;
			return false;
		}

		// (the same as Settlement.cpp's) What `inv` holds of a site's missing material, its substitutes included (SiteState::Substitutes)
		int WithSubstitutes(const Inventory& inv, const SiteState& site, const std::string& item)
		{
			int n = inv.Count(item);
			if (const auto sub = site.Substitutes.find(item); sub != site.Substitutes.end()) for (const std::string& other : sub->second) n += inv.Count(other);
			return n;
		}
	}

	// ------------------------------------------------------------------ stores
	Stockpile* ClanLogistics::FindStockpile(const std::string& name)
	{
		for (Stockpile& p : m_Econ.Stockpiles) if (p.Name == name) return &p;
		return nullptr;
	}


	// At the camp: a better tool of its trade than the one it carries, and a container if it has none, are taken from the store (the old tool goes back).
	void ClanLogistics::HandOut(TribeContext& ctx, TribeMember& m, const std::string& at)
	{
		if (!m.Body || !ctx.World.Items) return;
		Inventory& bag = m.Body->Bag();
		bool changed = false;
		// T255: only what lies where it stands: the fire's share at the camp, a building's in it (the whole store while the clan has none)
		const Inventory here = ctx.Colony.Stores.At(ctx, at);
		auto take = [&](const std::string& id)
		{
			if (here.Count(id) <= 0 || ctx.Store.Transfer(*ctx.World.Items, bag, id, 1) != 1) return false;
			ctx.Colony.Stores.Take(at, id, 1);
			return true;
		};
		auto leave = [&](const std::string& id) { if (bag.Transfer(*ctx.World.Items, ctx.Store, id, 1) == 1) ctx.Colony.Stores.Put(at, id, 1); };
		if (const auto role = ctx.Config.Roles.find(m.Role); role != ctx.Config.Roles.end() && !role->second.ToolTag.empty())
		{
			const std::string& tag = role->second.ToolTag;
			const ItemDef* best = here.BestTool(*ctx.World.Items, tag);
			const ItemDef* mine = bag.BestTool(*ctx.World.Items, tag);
			if (best && (!mine || best->Power > mine->Power || (best->Power == mine->Power && best->Speed > mine->Speed)) && take(best->Id))
			{
				const std::string old = mine ? mine->Id : std::string();
				if (!old.empty()) leave(old);
				ctx.Do.Say(m, "takes the " + best->Id + " from the store" + (old.empty() ? std::string() : " and leaves its " + old));
				changed = true;
			}
		}
		if (!bag.BestContainer(*ctx.World.Items))
			if (const ItemDef* c = here.BestContainer(*ctx.World.Items); c && take(c->Id))
			{
				ctx.Do.Say(m, "takes a " + c->Id + " from the store: it can carry more");
				changed = true;
			}
		if (changed)
		{
			bag.SyncCapacity(*ctx.World.Items);
			if (AbilitySystemComponent* asc = ctx.World.Gameplay ? ctx.World.Gameplay->Find(m.Name) : nullptr) ResourceSystem::SyncTools(*asc, bag, *ctx.World.Items);
		}
	}

	// ------------------------------------------------------------------ where things are left
	// Where it leaves what it carries: the nearest store that has room for some of it (the main store at the camp, "" ; a stockpile, by name;
	// "-" when none has: then it does not go). A stockpile must be clearly nearer than the camp, unless the main store is full: 1399 trips in a
	// row left 0 in a full store while three storages stood empty.
	std::string ClanLogistics::DepositPlace(const TribeContext& ctx, const TribeMember& m, glm::vec2& where) const
	{
		if (!m.Body || !ctx.World.Items) return {};
		const glm::vec2 pos = ctx.Do.Where(m);
		auto room = [&](const Inventory& to, const StoreKind* kind, bool capped = true)   // a copy is tried: the slots, the stacks and the caps decide
		{
			Inventory probe = to;
			for (const ItemSlot& s : m.Body->Bag().Stacks())
			{
				if (Kept(*ctx.World.Items, s.Id)) continue;
				if (kind && (!Takes(*kind, ctx.World.Items->Find(s.Id)) || to.Count(s.Id) >= kind->Cap)) continue;
				if (!kind && capped && to.Count(s.Id) >= ctx.Do.StoreCap(s.Id)) continue;   // T248: the main store's cap too (else 539 units thrown away in 3 days, the storage empty)
				if (probe.Add(*ctx.World.Items, s.Id, 1) > 0) return true;
			}
			return false;
		};
		const bool main = room(ctx.Store, nullptr);
		float best = main ? glm::distance(pos, ctx.Config.Economy.Camp) - 1.0f : 1e30f;
		std::string place = main ? std::string() : std::string("-");
		// T255: with store buildings the main store is them: each thing goes to its building (ClanStores::Destination), or to the fire while the
		// fire is short of its reserve or no building has room for it; the trip is to the nearest of those places ("@<building>" or "")
		if (main && ClanStores::Active(ctx))
		{
			best = 1e30f;
			for (const ItemSlot& s : m.Body->Bag().Stacks())
			{
				if (Kept(*ctx.World.Items, s.Id) || ctx.Store.Count(s.Id) >= ctx.Do.StoreCap(s.Id)) continue;
				StoreLayout::Place building;
				const std::string to = ctx.Colony.Stores.ReserveShort(ctx, s.Id) > 0 ? std::string() : ctx.Colony.Stores.Destination(ctx, s.Id, pos, &building);
				const float d = to.empty() ? glm::distance(pos, ctx.Config.Economy.Camp) - 1.0f : glm::distance(pos, building.Door);
				if (d >= best) continue;
				best = d;
				place = to.empty() ? std::string() : "@" + to;
				where = to.empty() ? ctx.Do.CampSpot(m) : Around(building.Door, ctx.Do.IndexOf(m), 0.9f, m.Body);
			}
		}
		for (const Stockpile& p : m_Econ.Stockpiles)
		{
			const auto kind = ctx.Config.Econ.Logistics.Stores.find(p.Kind);
			if (kind == ctx.Config.Econ.Logistics.Stores.end() || !room(p.Store, &kind->second)) continue;
			if (main && kind->second.Haul) continue;   // L1: what is left at a hauled stockpile is carried again to the main store: only when that is full
			const float d = glm::distance(pos, p.Pos);
			if (d < best) { best = d; place = p.Name; where = Around(p.Pos, ctx.Do.IndexOf(m), 0.9f, m.Body); }
		}
		if (place == "-" && room(ctx.Store, nullptr, false)) place.clear();   // no store has room under its cap: to the main store all the same (it leaves what is past the cap; a bag never clogs)
		return place;
	}

	int ClanLogistics::ToPantry(TribeContext& ctx, TribeMember& m, const std::string& item, int count)
	{
		if (!m.Body || !ctx.World.Items || count <= 0) return 0;
		const std::string property = HomeMeals::PropertyOf(ctx, m.Name);   // T372: "household" when its house dines (GB/Game/HomeMeals.h)
		if (property == "communal" || property.empty()) return 0;
		const TribeHousehold* h = ctx.Do.HouseholdOf(m.Name);
		if (!h) return 0;
		Inventory& pantry = m_Econ.Pantries.try_emplace(h->Id, Inventory(12, 0.0f)).first->second;
		const int room = std::max(0, ctx.Config.Economy.PantryPerMember * static_cast<int>(h->Members.size()) - ctx.Do.FoodIn(pantry));
		const int share = property == "mixed" ? (count + 1) / 2 : count;
		const int moved = m.Body->Bag().Transfer(*ctx.World.Items, pantry, item, std::min(share, room));
		HomeMeals::Stored(ctx, m, item, moved);   // T372: "leaves 3 berry in the pantry of <house>" (only when its house dines)
		return moved;
	}

	int ClanLogistics::DepositAt(TribeContext& ctx, TribeMember& m, const std::string& place, std::string& foodBy)
	{
		Inventory& bag = m.Body->Bag();
		// T255: "" or "hauled" the fire; "@<building>" or "hauled@<building>" a store building of the main store; else a stockpile
		const size_t at = place.find('@');
		const std::string building = at == std::string::npos ? std::string() : place.substr(at + 1);
		const bool hauled = place.rfind("hauled", 0) == 0;
		Stockpile* pile = place.empty() || hauled || !building.empty() ? nullptr : FindStockpile(place);
		const StoreKind* kind = nullptr;
		if (pile)
			if (const auto k = ctx.Config.Econ.Logistics.Stores.find(pile->Kind); k != ctx.Config.Econ.Logistics.Stores.end()) kind = &k->second;
		Inventory& to = pile && kind ? pile->Store : ctx.Store;
		StoreLayout::Place shed;   // the store building it leaves things in (T255)
		const bool inShed = !building.empty() && ClanStores::Find(ctx, building, shed);
		const bool sorted = !pile && !m.Player && ClanStores::Active(ctx);   // the fire takes only its reserve and what no building has room for (a player leaves all)
		auto mainTakes = [&](const std::string& id, int count)
		{
			if (inShed)
			{
				const auto held = ctx.Colony.Stores.Ledger().find(building);
				shed.Held = held != ctx.Colony.Stores.Ledger().end() ? held->second : ClanStores::Items();
				return std::min(count, StoreLayout::Free(ctx, shed, id));
			}
			if (!sorted) return count;
			if (const int reserve = ctx.Colony.Stores.ReserveShort(ctx, id); reserve > 0) return std::min(count, reserve);
			return ctx.Colony.Stores.Destination(ctx, id, ctx.Do.Where(m)).empty() ? count : 0;
		};
		int moved = 0;
		const Job* held = ctx.Board.ClaimOf(m.Name);
		const std::string jobItem = held && held->Kind == "gather" ? held->Target : std::string();
		auto PileTakes = [&](const std::string& id)   // T248: a stockpile with room for it (the main store's surplus is kept there, not thrown away)
		{
			for (const Stockpile& p : m_Econ.Stockpiles)
				if (const auto k = ctx.Config.Econ.Logistics.Stores.find(p.Kind); k != ctx.Config.Econ.Logistics.Stores.end() && Takes(k->second, ctx.World.Items->Find(id)) && p.Store.Count(id) < k->second.Cap)
					if (Inventory probe = p.Store; probe.Add(*ctx.World.Items, id, 1) > 0) return true;
			return false;
		};
		for (const ItemSlot& s : std::vector<ItemSlot>(bag.Stacks()))
		{
			if (Kept(*ctx.World.Items, s.Id)) continue;
			int count = s.Count;
			if (pile && kind)
			{
				if (!Takes(*kind, ctx.World.Items->Find(s.Id))) continue;   // what this stockpile does not take stays in the bag (for the main store)
				count = std::min(count, std::max(0, kind->Cap - to.Count(s.Id)));
			}
			if (!pile && !hauled && ctx.Do.IsFood(s.Id))   // N1b: the household's share goes home
				if (const int home = ToPantry(ctx, m, s.Id, count); home > 0) { moved += home; count -= home; m_Econ.FoodToday += home; foodBy = m.Name; }
			if (!(pile && kind))
			{
				// the main store takes each thing up to its cap; what is past it is left (else 900 grain in a store of 100 filled every slot, and
				// the stone of the building sites and the wood of the fire found no room: the clans stopped building and having children)
				const int room = std::max(0, ctx.Do.StoreCap(s.Id) - to.Count(s.Id));
				if (count > room)
				{
					const int over = count - room;
					if (!PileTakes(s.Id)) { bag.Remove(s.Id, over); ctx.Do.Say(m, "leaves " + std::to_string(over) + " " + s.Id + ": the store has all it can keep of it"); }
					count = room;   // T248: what a stockpile (a storage) still takes stays in the bag and goes there on the next trip
				}
				count = mainTakes(s.Id, count);   // T255: what this building (or the fire) does not take stays in the bag for the next trip
			}
			const int n = count > 0 ? bag.Transfer(*ctx.World.Items, to, s.Id, count) : 0;
			if (n > 0 && inShed) ctx.Colony.Stores.Put(building, s.Id, n);
			moved += n;
			if (n > 0 && s.Id == jobItem) ctx.Board.Progress(m.Name, static_cast<float>(n), ctx.Time);   // delivered: the claim is alive
			if (n > 0 && !hauled && ctx.Do.IsFood(s.Id)) { m_Econ.FoodToday += n; foodBy = m.Name; }   // (hauled food was counted where it was first left; who feeds the others, H10)
		}
		return moved;
	}

	// ------------------------------------------------------------------ the clock: spoilage, the fields and the day's food
	void ClanLogistics::StepEconomy(TribeContext& ctx, float dt)
	{
		if (!ctx.World.Items) return;
		ctx.Colony.Stores.Reconcile(ctx);   // T255: the ledger of the store buildings follows the store (GB/Game/ClanStores.h)
		const EconomyRules& econ = ctx.Config.Econ;
		// the day's food (the clan's carrying capacity: how many it feeds)
		const double now = ctx.Do.WorldSeconds();
		const double day = static_cast<double>(std::max(ctx.Config.Needs.DaySeconds, 1.0f));
		if (now < m_Econ.DayStart) m_Econ.DayStart = now;
		if (now - m_Econ.DayStart >= day)
		{
			m_Econ.FoodYesterday = m_Econ.FoodToday;
			m_Econ.FoodToday = 0;
			m_Econ.DayStart += day * std::floor((now - m_Econ.DayStart) / day);
		}
		m_Econ.SpoilTimer += dt;
		if (m_Econ.SpoilTimer < econ.Spoilage.Step) return;
		const float step = m_Econ.SpoilTimer;
		m_Econ.SpoilTimer = 0.0f;
		const Season season = ctx.Do.CurrentSeason();
		const auto sf = econ.Spoilage.Seasons.find(SeasonClock::Name(season));
		const float cold = sf != econ.Spoilage.Seasons.end() ? sf->second : 1.0f;
		const float jars = ctx.LogisticsDo->TechModifier("spoil");   // T331: glazed jars keep the store's and the houses' food longer

		// E6: everything perishable ages where it is; what goes off is gone (or turns into what it spoils into)
		auto tell = [&](const std::vector<SpoilEvent>& events, const std::string& where)
		{
			for (const SpoilEvent& e : events)
			{
				m_Econ.Spoiled[e.Item] += e.Count;
				if (ctx.Do.IsFood(e.Item)) ctx.Colony.Stores.NoteSpoiled(e.Count, ctx.Time, econ.Logistics.SpoilMemory);   // T256: the planner answers it
				ctx.Do.TellClan("loses " + std::to_string(e.Count) + " " + e.Item + " in " + where + ": they went off" + (e.Into.empty() ? std::string() : " (now " + e.Into + ")"));
			}
		};
		tell(AgeInventory(ctx.Store, *ctx.World.Items, step, econ.Main().SpoilRate * ctx.Colony.Stores.Keep(ctx) * cold * jars), "the store");   // T255: as well as where its food lies keeps it
		for (Stockpile& p : m_Econ.Stockpiles)
		{
			const auto k = econ.Logistics.Stores.find(p.Kind);
			tell(AgeInventory(p.Store, *ctx.World.Items, step, (k != econ.Logistics.Stores.end() ? k->second.SpoilRate : 1.0f) * cold), p.Name);
		}
		for (TribeMember& m : ctx.Members)
			if (!m.Dead && m.Body) tell(AgeInventory(m.Body->Bag(), *ctx.World.Items, step, econ.Spoilage.Bag * cold), m.Name + "'s bag");
		for (auto& [id, pantry] : m_Econ.Pantries) tell(AgeInventory(pantry, *ctx.World.Items, step, econ.Main().SpoilRate * cold * jars), id + "'s pantry");   // N1b: a house keeps as the store does

		// E7: the fields grow with the season and the rain of the day (T14: SeasonClock::WeatherAt, from the game's seed), and the frost ruins what winter finds in them
		const bool rain = SeasonClock::Rains(ctx.Config.Seasons.WeatherAt(now));
		for (Field& field : m_Econ.Fields)
		{
			const FieldEvents ev = field.Update(step, season, rain, econ.Farming.MoistureSeconds, econ.Crops);
			if (ev.Ripened) ctx.Do.TellClan("sees " + std::to_string(ev.Ripened) + " plots of " + field.Name + " ripen");
			if (ev.Ruined)
			{
				m_Econ.Ruined += ev.Ruined;
				ctx.Do.TellClan("loses " + std::to_string(ev.Ruined) + " plots of " + field.Name + " to the frost");
			}
		}
	}

	// ------------------------------------------------------------------ for people
	std::string ClanLogistics::EconomyReport(const TribeContext& ctx, const ProductionPlan& plan) const
	{
		std::string s;
		auto list = [](const std::map<std::string, int>& m)
		{
			std::string out;
			for (const auto& [k, n] : m) out += " " + k + " " + std::to_string(n);
			return out.empty() ? std::string(" none") : out;
		};
		s += "main store (cap " + std::to_string(ctx.Do.StoreCap({})) + " per item):";
		for (const ItemSlot& st : ctx.Store.Stacks())
		{
			s += " " + st.Id + " x" + std::to_string(st.Count);
			if (const ItemDef* d = ctx.World.Items ? ctx.World.Items->Find(st.Id) : nullptr; d && d->Perishable())
			{
				char b[48];
				std::snprintf(b, sizeof b, " (%.0f s left)", static_cast<double>(LifeLeft(*ctx.World.Items, st)));
				s += b;
			}
		}
		s += "\n";
		for (const Stockpile& p : m_Econ.Stockpiles)
		{
			char at[48];
			std::snprintf(at, sizeof at, " at %.0f, %.0f:", static_cast<double>(p.Pos.x), static_cast<double>(p.Pos.y));
			s += p.Name + " (" + p.Kind + ")" + at;
			for (const ItemSlot& st : p.Store.Stacks()) s += " " + st.Id + " x" + std::to_string(st.Count);
			if (p.Store.Stacks().empty()) s += " empty";
			s += "\n";
		}
		int alive = 0, carry = 0;
		for (const TribeMember& m : ctx.Members) if (!m.Dead && m.Body) { ++alive; carry += ctx.Do.CarryLimit(m); }
		char b[192];
		std::snprintf(b, sizeof b, "food brought in: %d today, %d yesterday, for %d members; they carry %d things per trip in all\n", m_Econ.FoodToday, m_Econ.FoodYesterday, alive, carry);
		s += b;
		s += "made:" + list(m_Econ.Made) + "; spoiled:" + list(m_Econ.Spoiled) + "; harvested:" + list(m_Econ.Harvested) + "; hauled " + std::to_string(m_Econ.Hauled)
			+ "; plots lost to the frost " + std::to_string(m_Econ.Ruined) + "\n";
		s += "plan:\n" + PlanReport(plan);
		return s;
	}

	std::string ClanLogistics::FieldReport(const TribeContext& ctx) const
	{
		if (m_Econ.Fields.empty())
		{
			const FarmRules& f = ctx.Config.Econ.Farming;
			std::string s = "no field yet: the clan marks one out when a member knows " + (f.Tech.empty() ? std::string("how") : f.Tech) + " and the store has seeds of";
			if (ctx.Config.Econ.Crops.empty()) return s + " a crop (no crops in the loaded content)";
			for (const auto& [id, c] : ctx.Config.Econ.Crops) s += " " + c.Seed + " (" + std::to_string(ctx.Do.Stored(c.Seed)) + ")";
			return s;
		}
		std::string s;
		for (const Field& f : m_Econ.Fields) s += f.Report() + "\n";
		s += "season: ";
		s += SeasonClock::Name(ctx.Do.CurrentSeason());
		for (const auto& [id, c] : ctx.Config.Econ.Crops) s += "; " + id + (c.SowsIn(ctx.Do.CurrentSeason()) ? " can be sown now" : " cannot be sown now") + " (seed " + c.Seed + ": " + std::to_string(ctx.Do.Stored(c.Seed)) + ")";
		return s;
	}

	// ------------------------------------------------------------------ the building sites (T10 K12a: from Settlement.cpp)
	int ClanLogistics::InFlight(const TribeContext& ctx, const std::string& site, const std::string& item) const
	{
		const SiteState* state = nullptr;   // (what is carried for it may be a substitute)
		for (const TribePlaced& p : ctx.Do.Placements()) if (p.Name == site) state = &p.State;
		int n = 0;
		for (const TribeMember& o : ctx.Members)
			if (o.Job == "deliver" && o.Detail == site && o.Body) n += state ? WithSubstitutes(o.Body->Bag(), *state, item) : o.Body->Bag().Count(item);
		return n;
	}
}
