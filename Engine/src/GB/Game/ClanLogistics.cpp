// H18 · the logistics of the clan (E6 spoilage, E11 stores and stockpiles, N1b pantries): see ClanLogistics.h. Deterministic like the rest:
// maps in id order, ties to the first, no randomness (the rain on the fields comes from the season, not from dice).
// T10 K12a: the bodies are the tribe's of before (TribeEconomy.cpp, and InFlight of Settlement.cpp), moved as they were; only the reads of the
// tribe go through the context (ctx.X for its core, ctx.Do.X and ctx.LogisticsDo->X for its methods; K12b: the store buildings' ledger and the
// households' pantries straight, ctx.Colony.Stores and HomeMeals). Who last brought food (`foodBy`) and the production plan (`plan`) stay in the tribe and come in as parameters.
// T10 K12a-2: the job pipeline (make, farm, haul; from TribeEconomy.cpp) too, moved as it was: the workshops, the farm zones, the store buildings
// and the recipe choices on the context (ctx.Colony.Shops, Zones, Stores, Choices); a station's place through ctx.LogisticsDo->StationAt.
#include "GB/Game/ClanLogistics.h"
#include "GB/Game/ClanStores.h"
#include "GB/Game/Earthworks.h"
#include "GB/Game/FarmZones.h"
#include "GB/Game/HomeMeals.h"
#include "GB/Game/PostDuty.h"
#include "GB/Game/Production.h"
#include "GB/Game/RecipeChoices.h"
#include "GB/Game/StoreLayout.h"
#include "GB/Game/Workshops.h"
#include "GB/Gameplay/GameplayTag.h"
#include "GB/Gameplay/GameplayWorld.h"
#include "GB/Gameplay/Items.h"
#include "GB/Gameplay/Resources.h"
#include "GB/Gameplay/Spoilage.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <sstream>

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

		// T10 K12a-2: from TribeEconomy.cpp with the job pipeline (what it carries besides what it keeps; its orders; a stockpile's reach; the camp's pile)
		int Carried(const ItemLibrary& items, const Inventory& bag)
		{
			int n = 0;
			for (const ItemSlot& s : bag.Stacks()) if (!Kept(items, s.Id)) n += s.Count;
			return n;
		}

		std::string Go(const glm::vec2& at, const std::string& tail)
		{
			char b[64];
			std::snprintf(b, sizeof b, "goto %.2f %.2f | ", static_cast<double>(at.x), static_cast<double>(at.y));
			return b + tail;
		}

		std::string Seconds(float s)
		{
			char b[32];
			std::snprintf(b, sizeof b, "wait %.2f", static_cast<double>(std::max(0.1f, s)));
			return b;
		}

		constexpr float kReachStore = 4.0f;   // what a stockpile holds is picked up within this of it
		const std::string kCampPile = "the pile by the fire";   // T255: the target of a haul from the camp to the store buildings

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

	void ClanLogistics::Brought(const TribeContext& ctx, const TribeMember& m, const std::string& item, int count)
	{
		m_Econ.Brought[item] += count;
		if (const TribeHousehold* h = ctx.Do.HouseholdOf(m.Name)) m_Econ.BroughtBy[h->Id][item] += count;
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
				if (const int home = ToPantry(ctx, m, s.Id, count); home > 0) { moved += home; count -= home; m_Econ.FoodToday += home; foodBy = m.Name; Brought(ctx, m, s.Id, home); }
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
			if (n > 0 && !hauled) Brought(ctx, m, s.Id, n);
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
			const FieldEvents ev = field.Update(step, season, rain, econ.Farming.MoistureSeconds, econ.Crops, &econ.Farming.Soil, econ.Farming.CareFade);   // (T431: the care fades)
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
		const TribePlacedList placed = ctx.Do.Placements();   // (kept while `state` points into it: outside an Update the list is a new one each call)
		for (const TribePlaced& p : placed) if (p.Name == site) state = &p.State;
		int n = 0;
		for (const TribeMember& o : ctx.Members)
			if (o.Job == "deliver" && o.Detail == site && o.Body) n += state ? WithSubstitutes(o.Body->Bag(), *state, item) : o.Body->Bag().Count(item);
		return n;
	}

	// ------------------------------------------------------------------ the jobs
	void ClanLogistics::PostEconomyJobs(TribeContext& ctx, const ProductionPlan& plan)
	{
		const JobRules& rules = ctx.Config.Work.Jobs;
		const EconomyRules& econ = ctx.Config.Econ;
		// make: every step of the plan that can start now (its inputs are in the store); a deeper step (an intermediate) is a little more pressing
		for (const ProductionStep& st : plan.Steps)
		{
			if (!st.Ready || ctx.Colony.Shops.Owns(ctx, st.Recipe)) continue;   // TL2: an active workshop's recipe is posted tied to it (Workshops::Post)
			ctx.Board.Post("make", st.Recipe, ctx.Do.SkillFamilyOf("craft"), static_cast<float>(st.Batches), econ.Production.Priority * (st.Depth > 0 ? 1.1f : 1.0f), 1,
				"make " + st.Output + ": " + st.Why, ctx.Time, rules);
		}

		ctx.Colony.Zones.Post(ctx);   // farm: the clan's fields and the player's zones (T280: FarmZones.h)
		ctx.Colony.Works.Post(ctx);   // the player's works on the ground (Earthworks.h; UNI-2: here again, right after the farm zones, as in B)
		ctx.Colony.Shops.Post(ctx);   // TL2: make at a workshop, supply its input, haul from its output (Workshops.h)

		// haul: a stockpile whose kind is hauled holds things: someone carries them to the main store
		for (const Stockpile& p : m_Econ.Stockpiles)
		{
			const auto kind = econ.Logistics.Stores.find(p.Kind);
			if (kind == econ.Logistics.Stores.end() || !kind->second.Haul) continue;
			int units = 0;
			bool fits = false;   // L2: no haul while the main store has no room for any of it (the hauler would carry it back and forth)
			for (const ItemSlot& s : p.Store.Stacks())
			{
				if (ctx.Store.Count(s.Id) >= ctx.Do.StoreCap(s.Id)) continue;   // T248: past the main store's cap it stays where it is (it would be thrown away there)
				units += s.Count;
				if (!fits) { Inventory probe = ctx.Store; fits = probe.Add(*ctx.World.Items, s.Id, 1) > 0; }
			}
			if (fits && units >= econ.Logistics.HaulAt)
				ctx.Board.Post("haul", p.Name, "", static_cast<float>(units), econ.Logistics.Priority, 1, p.Name + " holds " + std::to_string(units) + " things for the store", ctx.Time, rules);
		}
		// T255: the pile by the fire past its reserve is carried to the store buildings with room for it (the first one built empties the old pile)
		if (ClanStores::Active(ctx))
		{
			int units = 0;
			std::set<std::string> seen;
			for (const ItemSlot& s : ctx.Store.Stacks())
				if (seen.insert(s.Id).second)
					if (const int n = ctx.Colony.Stores.Surplus(ctx, s.Id); n > 0 && !ctx.Colony.Stores.Destination(ctx, s.Id, ctx.Config.Economy.Camp).empty()) units += n;
			if (units >= econ.Logistics.HaulAt)
				ctx.Board.Post("haul", kCampPile, "", static_cast<float>(units), econ.Logistics.Priority, units >= 4 * econ.Logistics.HaulAt ? 2 : 1,
					"the pile by the fire holds " + std::to_string(units) + " things for the store buildings", ctx.Time, rules);
			ctx.Colony.Stores.PostRestock(ctx);   // T256: and the fire's reserve is filled again from the buildings
		}
	}

	float ClanLogistics::EconomyJobScore(const TribeContext& ctx, const TribeMember& m, const Job& job) const
	{
		if (!m.Body || !ctx.World.Items || !ctx.World.Recipes) return 0.0f;
		if (const float shop = ctx.Colony.Shops.JobScore(ctx, m, job); shop >= 0.0f) return shop;   // TL2: a workshop's job (Workshops.h)
		const AbilitySystemComponent* asc = ctx.World.Gameplay ? ctx.World.Gameplay->Find(m.Name) : nullptr;
		const float vigor = asc && asc->Attributes().Has(NeedName::Vigor) ? asc->Attribute(NeedName::Vigor) : 1.0f;
		const glm::vec2 pos = ctx.Do.Where(m);
		Inventory& bag = m.Body->Bag();
		auto liking = [&](const char* kind) { return 0.5f + 0.5f * std::clamp(ctx.Do.MemberWeight(m, kind), 0.0f, 1.5f); };
		if (job.Kind == "make")
		{
			const Recipe* r = ctx.World.Recipes->Find(job.Target);
			glm::vec2 at;
			if (!r || !ctx.LogisticsDo->StationAt(r->Station, &at)) return 0.0f;
			ctx.Colony.Choices.Spot(ctx, *r, pos, at);   // T367d: the nearest of its stations (a module's work point), as the make goes there
			if (ctx.Knowledge.Gated() && !ctx.Knowledge.CanMake(m.Name, r->Id)) return 0.0f;   // only who knows how (H11)
			Inventory scratch;
			if (!ctx.World.Recipes->WhyNot(*ctx.World.Items, ctx.Colony.Shops.Free(ctx, scratch), r->Id, r->Station).empty()) return 0.0f;   // the inputs are not (or no longer) in the store (TL2: free of the workshops' inputs)
			return job.Priority * liking("craft") * Falloff(glm::distance(pos, at), 100.0f) * vigor;
		}
		if (job.Kind == "farm")
		{
			if (m_Econ.Fields.empty() || !ctx.Do.CanFarm(m)) return 0.0f;
			const std::string& tag = ctx.Config.Econ.Farming.ToolTag;
			if (job.Target == "till" && !tag.empty() && bag.CountTagged(*ctx.World.Items, tag) == 0 && ctx.Store.CountTagged(*ctx.World.Items, tag) == 0) return 0.0f;
			if (job.Target == "harvest" && Carried(*ctx.World.Items, bag) >= ctx.Do.CarryLimit(m)) return 0.0f;   // no room for the harvest
			return job.Priority * liking("farm") * Falloff(glm::distance(pos, ctx.Colony.Zones.WorkPlace(ctx, job.Target)), 60.0f) * vigor;   // T280
		}
		if (job.Kind == "haul")
		{
			const Stockpile* pile = nullptr;
			for (const Stockpile& p : m_Econ.Stockpiles) if (p.Name == job.Target) pile = &p;
			const bool camp = job.Target == kCampPile || job.Target == ClanStores::kRestock;   // T255, T256
			if ((!pile && !camp) || Carried(*ctx.World.Items, bag) > 0) return 0.0f;   // it goes with an empty bag
			const float load = std::clamp(static_cast<float>(ctx.Do.CarryLimit(m)) / static_cast<float>(std::max(1, ctx.Config.Economy.DepositAt)), 1.0f, 3.0f) / 3.0f;   // L3: who carries more (a basket) hauls
			return job.Priority * liking("haul") * Falloff(glm::distance(pos, camp ? ctx.Config.Economy.Camp : pile->Pos), 60.0f) * vigor * (0.5f + 0.5f * load);
		}
		return 0.0f;
	}

	// The option that does the economy job a member holds: one, where the work is (JobBonus then adds the "job" factor).
	void ClanLogistics::EconomyOptions(TribeContext& ctx, TribeMember& m, std::vector<UtilityOption>& options)
	{
		const Job* held = ctx.Board.ClaimOf(m.Name);
		if (!held || (held->Kind != "make" && held->Kind != "farm" && held->Kind != "haul")) return;
		if (EconomyJobScore(ctx, m, *held) <= 0.0f) return;
		UtilityOption o;
		o.Kind = held->Kind;
		o.Target = held->Target;
		o.Where = ctx.Config.Economy.Camp;
		if (held->Kind == "make") { if (const Recipe* r = ctx.World.Recipes->Find(held->Target)) { ctx.LogisticsDo->StationAt(r->Station, &o.Where); ctx.Colony.Choices.Spot(ctx, *r, ctx.Do.Where(m), o.Where); } }   // (T367d: the nearest)
		else if (held->Kind == "farm") o.Where = ctx.Colony.Zones.WorkPlace(ctx, held->Target);   // T280
		else for (const Stockpile& p : m_Econ.Stockpiles) if (p.Name == held->Target) o.Where = p.Pos;
		ctx.Colony.Shops.Where(ctx, held->Target, o.Where);   // TL2: a workshop's job is at the workshop
		const float reach = Falloff(glm::distance(ctx.Do.Where(m), o.Where), 100.0f);
		o.Score = 0.9f * reach;
		o.Commit = 5.0f;
		o.Factors.push_back({ "work", 0.9f });
		o.Factors.push_back({ "distance", reach });
		o.Note = held->Why;
		options.push_back(o);
	}

	bool ClanLogistics::ExecuteEconomy(TribeContext& ctx, TribeMember& m, const UtilityOption& o)
	{
		if (const int shop = ctx.Colony.Shops.Execute(ctx, m, o); shop >= 0) return shop > 0;   // TL2: a workshop's job (Workshops.h)
		Inventory& bag = m.Body->Bag();
		const EconomyRules& econ = ctx.Config.Econ;
		if (o.Kind == "make")
		{
			const Recipe* r = ctx.World.Recipes->Find(o.Target);
			glm::vec2 at;
			if (!r || !ctx.LogisticsDo->StationAt(r->Station, &at)) return false;
			glm::vec2 spot = at == ctx.Config.Economy.Camp ? ctx.Do.CampSpot(m) : Around(at, ctx.Do.IndexOf(m), 1.2f, m.Body);
			ctx.Colony.Choices.Spot(ctx, *r, ctx.Do.Where(m), spot);   // TL4 / TALLERES 10 (prototype): a building that allows it, at its module's work point (RecipeChoices.h)
			// T255: what the fire lacks of the inputs it fetches on the way from the store building that holds them (they are made with by the fire's share)
			std::string fetch;
			if (ClanStores::Active(ctx))
				for (const auto& [id, n] : r->Inputs)
				{
					const int lack = n - ctx.Colony.Stores.AtCamp(ctx, id);
					StoreLayout::Place from;
					if (lack <= 0) continue;
					if (const std::string source = ctx.Colony.Stores.Source(ctx, id, lack, ctx.Do.Where(m), &from); !source.empty() && source != "-" && ctx.Colony.Stores.Take(source, id, lack) > 0 && fetch.empty())
						fetch = Go(Around(from.Door, ctx.Do.IndexOf(m), 0.9f, m.Body), "wait 1") + " | ";
				}
			if (!ctx.Do.Order(m, fetch + Go(spot, Seconds(Workshops::BatchSeconds(ctx, m, *r))))) return false;   // TL1: its seconds at its pace (production.seconds without them)
			m.Job = "make";
			m.Detail = r->Id;
			ctx.Do.Say(m, "goes to make " + r->Output + (r->Station.empty() ? std::string() : " at the " + r->Station));
			return true;
		}
		if (o.Kind == "haul")
		{
			if (o.Target == ClanStores::kRestock) return ctx.Colony.Stores.StartRestock(ctx, m);   // T256: to a store building for the fire's reserve
			if (o.Target == kCampPile)   // T255: to the pile by the fire
			{
				if (!ctx.Do.Order(m, Go(ctx.Do.CampSpot(m), "wait 1"))) return false;
				m.Job = "haul";
				m.Detail = kCampPile;
				ctx.Do.Say(m, "goes to carry the pile by the fire to the store");
				return true;
			}
			const Stockpile* pile = FindStockpile(o.Target);
			if (!pile) return false;
			if (!ctx.Do.Order(m, Go(Around(pile->Pos, ctx.Do.IndexOf(m), 0.9f, m.Body), "wait 1"))) return false;
			m.Job = "haul";
			m.Detail = pile->Name;
			ctx.Do.Say(m, "goes to fetch what " + pile->Name + " holds");
			return true;
		}
		// farm: up to PlotsPerTrip plots of the first field with that work (T280: whose plan has it; to sow, the crop of the field: FarmZones.h)
		const FarmRules& f = econ.Farming;
		const std::string& action = o.Target;
		const size_t most = static_cast<size_t>(std::max(1, f.PlotsPerTrip));
		size_t fieldIndex = 0;
		std::vector<size_t> plots;
		std::string crop = "-";
		if (!ctx.Colony.Zones.Pick(ctx, action, most, fieldIndex, plots, crop)) return false;
		if (action == "till" && !f.ToolTag.empty() && bag.CountTagged(*ctx.World.Items, f.ToolTag) == 0)
		{
			// it takes the hoe from the store (and keeps it: the farmer's tool)
			const ItemDef* hoe = ctx.Store.BestTool(*ctx.World.Items, f.ToolTag);
			if (!hoe || ctx.Store.Transfer(*ctx.World.Items, bag, hoe->Id, 1) != 1) return false;
			ctx.Do.Say(m, "takes the " + hoe->Id + " from the store");
		}
		if (action == "sow")
		{
			const std::string& seed = econ.Crops.at(crop).Seed;
			const int have = bag.Count(seed);
			if (have < static_cast<int>(plots.size())) ctx.Store.Transfer(*ctx.World.Items, bag, seed, static_cast<int>(plots.size()) - have);
			plots.resize(std::min(plots.size(), static_cast<size_t>(bag.Count(seed))));
			if (plots.empty()) return false;
		}
		if (action == "amend")   // the soil: one of the amendment per plot, from the store
		{
			const int have = bag.Count(crop);
			if (have < static_cast<int>(plots.size())) ctx.Store.Transfer(*ctx.World.Items, bag, crop, static_cast<int>(plots.size()) - have);
			plots.resize(std::min(plots.size(), static_cast<size_t>(bag.Count(crop))));
			if (plots.empty()) return false;
		}
		const Field& field = m_Econ.Fields[fieldIndex];
		std::string orders, detail = action + " " + std::to_string(fieldIndex) + " " + crop;
		for (size_t i : plots)
		{
			const glm::vec2 plot = field.PlotPos(i);   // T215: a plot on a rock or a trunk (a field of an older save) is worked from beside it
			orders += (orders.empty() ? "" : " | ") + Go(m.Body->CanStandAt(plot) ? plot : Around(plot, 0, 0.9f, m.Body), Seconds(f.WorkSeconds));
			detail += " " + std::to_string(i);
		}
		if (!ctx.Do.Order(m, orders)) return false;
		m.Job = "farm";
		m.Detail = detail;
		ctx.Do.Say(m, "goes to " + action + " " + std::to_string(plots.size()) + " plots of " + field.Name);
		return true;
	}

	bool ClanLogistics::FinishEconomy(TribeContext& ctx, TribeMember& m, const std::string& job)
	{
		if (job != "make" && job != "farm" && job != "haul") return false;
		Inventory& bag = m.Body->Bag();
		const EconomyRules& econ = ctx.Config.Econ;
		if (ctx.Do.HasFailed(m)) return true;   // (said above, in Finish; a farmer keeps the seeds it took and leaves them at the store)
		if (ctx.Colony.Shops.Finish(ctx, m, job)) return true;   // TL2: a workshop's job (Workshops.h)
		if (job == "make")
		{
			const Recipe* r = ctx.World.Recipes->Find(m.Detail);
			if (!r) return true;
			const std::set<std::string> known = ctx.Knowledge.KnownRecipes(m.Name, *ctx.World.Recipes);
			const std::set<std::string>* gate = ctx.Knowledge.Gated() ? &known : nullptr;
			if (ctx.Store.Count(r->Output) > 0 && ctx.Store.Count(r->Output) + r->OutputCount > ctx.Do.StoreCap(r->Output))   // (a batch past the cap: 102 dried berries in a store of 100)
			{
				ctx.Do.Say(m, "does not make " + r->Output + ": the store is full of it");
				return true;
			}
			Inventory scratch;   // TL2: not out of a workshop's input (the same test as the job's score)
			if (const Inventory& free = ctx.Colony.Shops.Free(ctx, scratch); &free != &ctx.Store)
				if (const std::string why = ctx.World.Recipes->WhyNot(*ctx.World.Items, free, r->Id, r->Station, gate); !why.empty())
				{
					ctx.Do.Say(m, "cannot make " + r->Output + ": " + why + " (a workshop keeps the rest)");
					ctx.ExploreDo->Share(m);
					return true;
				}
			if (ctx.LogisticsDo->StationAt(r->Station) && ctx.World.Recipes->Craft(*ctx.World.Items, ctx.Store, r->Id, r->Station, gate))
			{
				ctx.ColonyDo->Witnessed(m, r->Id, std::string());
				m_Econ.Made[r->Output] += r->OutputCount;
				++m.Made;
				ctx.Do.Say(m, "makes " + std::to_string(r->OutputCount) + " " + r->Output + " for the store");
				ctx.Do.Practise(m, "craft", "craft", 1.0f);
				if (const Job* held = ctx.Board.ClaimOf(m.Name); held && held->Kind == "make") ctx.Board.Progress(m.Name, 1.0f, ctx.Time);
				if (glm::distance(ctx.Do.Where(m), ctx.Config.Economy.Camp) < 6.0f) HandOut(ctx, m);
			}
			else ctx.Do.Say(m, "cannot make " + r->Output + ": " + (ctx.LogisticsDo->StationAt(r->Station) ? ctx.World.Recipes->WhyNot(*ctx.World.Items, ctx.Store, r->Id, r->Station, gate) : "there is no " + r->Station));
			ctx.ExploreDo->Share(m);
			return true;
		}
		// T255: where a hauler carries what it picked up: the store building the first of it goes to ("hauled@<building>"), else the fire
		auto carryOn = [&]()
		{
			StoreLayout::Place to;
			std::string shed;
			if (ClanStores::Active(ctx))
				for (const ItemSlot& s : bag.Stacks())
					if (shed.empty() && !Kept(*ctx.World.Items, s.Id)) shed = ctx.Colony.Stores.Destination(ctx, s.Id, ctx.Do.Where(m), &to);
			const glm::vec2 spot = shed.empty() ? ctx.Do.CampSpot(m) : Around(to.Door, ctx.Do.IndexOf(m), 0.9f, m.Body);
			if (ctx.Do.Order(m, Go(spot, "wait 1"))) { m.Job = "deposit"; m.Detail = shed.empty() ? std::string("hauled") : "hauled@" + shed; }
		};
		if (job == "haul" && m.Detail.rfind(ClanStores::kRestock, 0) == 0) return ctx.Colony.Stores.FinishRestock(ctx, m);   // T256
		if (job == "haul" && m.Detail == kCampPile)
		{
			if (glm::distance(ctx.Do.Where(m), ctx.Config.Economy.Camp) > 9.0f) { ctx.Do.Say(m, "could not get to the pile by the fire"); return true; }
			// the most of one building's things, past the fire's reserve
			int room = ctx.Do.CarryLimit(m), moved = 0;
			std::string shed;
			std::set<std::string> seen;
			for (const ItemSlot& s : std::vector<ItemSlot>(ctx.Store.Stacks()))
			{
				if (room <= 0 || !seen.insert(s.Id).second) continue;
				const int surplus = ctx.Colony.Stores.Surplus(ctx, s.Id);
				StoreLayout::Place place;
				const std::string to = surplus > 0 ? ctx.Colony.Stores.Destination(ctx, s.Id, ctx.Config.Economy.Camp, &place) : std::string();
				if (to.empty() || (!shed.empty() && to != shed)) continue;
				shed = to;
				const int n = ctx.Store.Transfer(*ctx.World.Items, bag, s.Id, std::min({ room, surplus, StoreLayout::Free(ctx, place, s.Id) }));
				room -= n;
				moved += n;
			}
			if (moved == 0) return true;
			m_Econ.Hauled += moved;
			if (const Job* held = ctx.Board.ClaimOf(m.Name); held && held->Kind == "haul") ctx.Board.Progress(m.Name, static_cast<float>(moved), ctx.Time);
			ctx.Do.Say(m, "picks up " + std::to_string(moved) + " things from the pile by the fire for the store at " + shed);
			carryOn();
			return true;
		}
		if (job == "haul")
		{
			Stockpile* pile = FindStockpile(m.Detail);
			if (!pile) return true;
			if (glm::distance(ctx.Do.Where(m), pile->Pos) > kReachStore) { ctx.Do.Say(m, "could not get to " + pile->Name); return true; }   // (what it holds is not picked up from afar)
			int room = ctx.Do.CarryLimit(m), moved = 0;
			for (const ItemSlot& s : std::vector<ItemSlot>(pile->Store.Stacks()))
			{
				if (room <= 0) break;
				const int wanted = std::min(s.Count, ctx.Do.StoreCap(s.Id) - ctx.Store.Count(s.Id) - bag.Count(s.Id));   // T248: only what the main store still takes
				if (wanted <= 0) continue;
				const int n = pile->Store.Transfer(*ctx.World.Items, bag, s.Id, std::min(room, wanted));
				room -= n;
				moved += n;
			}
			if (moved == 0) return true;
			m_Econ.Hauled += moved;
			if (const Job* held = ctx.Board.ClaimOf(m.Name); held && held->Kind == "haul") ctx.Board.Progress(m.Name, static_cast<float>(moved), ctx.Time);
			ctx.Do.Say(m, "picks up " + std::to_string(moved) + " things at " + pile->Name + " for the store");
			// and carries them straight to the main store (a deposit whose place is not a stockpile: the main store; T255: its store building)
			carryOn();
			return true;
		}
		// farm: "<action> <field> <crop|-> <plot> <plot>..."
		std::istringstream in(m.Detail);
		std::string action, crop;
		size_t fieldIndex = 0;
		in >> action >> fieldIndex >> crop;
		if (fieldIndex >= m_Econ.Fields.size()) return true;
		Field& field = m_Econ.Fields[fieldIndex];
		const FarmRules& f = econ.Farming;
		int done = 0;
		std::map<std::string, int> got;
		// a better hoe reaps more: its Power is added to what each plot gives of its crop (not of its seed)
		const ItemDef* hoe = f.ToolTag.empty() ? nullptr : bag.BestTool(*ctx.World.Items, f.ToolTag);
		const int reap = hoe ? std::max(0, hoe->Power) : 0;
		const float care = PostDuty::CareGain(ctx, m);   // T431: what a tend of this member adds to a plot's care (the player's farmer only)
		for (size_t i; in >> i;)
		{
			if (i >= field.Plots.size()) continue;
			FieldPlot& p = field.Plots[i];
			if (action == "till" && p.State == "grass") { p.State = "dug"; ++done; }
			else if (action == "sow" && p.State == "dug" && econ.Crops.count(crop) && bag.Remove(econ.Crops.at(crop).Seed, 1) == 1)
			{
				p = FieldPlot{ "sown", crop, 0.0f, f.MoistureSeconds };   // sown and watered
				++done;
			}
			else if ((action == "tend" || action == "care") && (p.State == "sown" || p.State == "sprout"))   // (T431: "care" is the farmer's own tending)
			{
				p.Moisture = f.MoistureSeconds;
				p.Care = std::min(1.0f, p.Care + care);   // T431: only the player's farmer (0 for anyone else)
				++done;
			}
			else if (action == "amend" && p.State == "dug" && field.HasSoil() && f.Soil.Amend.count(crop) && bag.Remove(crop, 1) == 1)
			{
				f.Soil.Amended(f.Soil.Amend.at(crop), field.Soil[i], field.Land[i]);
				++done;
			}
			else if (action == "harvest" && p.State == "grown")
			{
				if (const auto c = econ.Crops.find(p.Crop); c != econ.Crops.end())
				{
					// what the plot gives must fit in the bag: else the rest stays ripe for the next trip (it used to go straight into the store past
					// its cap: 870 grain in a store of 100 after twelve days of five fields)
					std::map<std::string, int> yield = c->second.Yield;
					// the soil: a rich plot gives more of its produce, a poor one less (SoilRules; the seed is the seed)
					for (auto& [item, n] : yield) if (item != c->second.Seed) n = field.YieldOf(i, n, f.Soil) + reap;
					const float rest = field.CareRest;   // T431: the care of the plot gives more of its produce (its carry back if it does not fit)
					for (auto& [item, n] : yield) if (item != c->second.Seed) n = field.CareYield(i, n, f.CareMost);
					Inventory probe = bag;
					bool fits = true;
					for (const auto& [item, n] : yield) fits = fits && probe.Add(*ctx.World.Items, item, n) == n;
					if (!fits) { field.CareRest = rest; break; }
					for (const auto& [item, n] : yield)
					{
						bag.Add(*ctx.World.Items, item, n);
						got[item] += n;
						m_Econ.Harvested[item] += n;
					}
				}
				if (const auto c = econ.Crops.find(p.Crop); c != econ.Crops.end()) field.Harvested(i, c->second, f.Soil);   // the crop takes from the soil
				p = FieldPlot{ "dug", "", 0.0f, 0.0f };   // the soil stays tilled for the next sowing
				++done;
			}
		}
		if (done > 0)
		{
			if (const Job* held = ctx.Board.ClaimOf(m.Name); held && held->Kind == "farm") ctx.Board.Progress(m.Name, static_cast<float>(done), ctx.Time);
			std::string what;
			for (const auto& [item, n] : got) what += (what.empty() ? ": " : ", ") + std::to_string(n) + " " + item;
			const char* verb = action == "till" ? "tills" : action == "sow" ? "sows" : action == "tend" ? "waters" : action == "care" ? "tends" : action == "amend" ? "amends" : "harvests";
			ctx.Do.Say(m, std::string(verb) + " " + std::to_string(done) + " plots of " + field.Name + (action == "sow" || action == "amend" ? " with " + crop : std::string()) + what);
			ctx.Do.Practise(m, "farm", "farm", static_cast<float>(done));   // N3: the farmer's trade
		}
		return true;
	}
}
