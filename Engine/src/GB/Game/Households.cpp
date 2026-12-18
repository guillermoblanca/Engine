// T10 K13 (documentation/02_tecnico/arquitectura/TRIBE_REFACTOR.md section 3.1): the households of the clan and their houses, out of Settlement.cpp with
// their bodies as they were (the tribe's parts reached through the context). See Households.h.
#include "GB/Game/Households.h"
#include "GB/Game/Ensembles.h"
#include "GB/Game/WorkReach.h"
#include "GB/Game/ClanJournal.h"
#include "GB/Game/ClanLogistics.h"
#include "GB/Game/ColonyState.h"
#include "GB/Game/GroundFootprint.h"
#include "GB/Game/HomeMeals.h"
#include "GB/Game/SettlementPlanner.h"
#include "GB/Game/Society.h"
#include "GB/Game/VillageLayout.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/GameplayWorld.h"
#include "GB/AI/Needs.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <set>

namespace GB
{
	namespace { constexpr float kStationWork = 40.0f; }   // a station's weight as work, as a node of 40 units

	int Households::Beds(const TribeContext& ctx) const
	{
		int beds = 0;
		for (const TribePlaced& p : ctx.Do.Placements()) if (p.State.Done) beds += p.Def->Shelter;
		return beds;
	}

	const TribeHousehold* Households::HouseholdOf(const std::string& member) const
	{
		for (const TribeHousehold& h : m_Households)
			if (std::find(h.Members.begin(), h.Members.end(), member) != h.Members.end()) return &h;
		return nullptr;
	}

	const TribeHousehold* Households::HouseholdAt(const std::string& building) const
	{
		for (const TribeHousehold& h : m_Households) if (!h.Home.empty() && h.Home == building) return &h;
		return nullptr;
	}

	void Households::UpdateHouseholds(TribeContext& ctx)
	{
		std::set<std::string> alive;
		for (const TribeMember& m : ctx.Members) if (!m.Dead) alive.insert(m.Name);
		// the key of a member's household: its couple's first name; else its mother's (or father's) household; else its own name
		std::function<std::string(const std::string&, int)> key = [&](const std::string& name, int depth) -> std::string
		{
			const Person* p = ctx.People.Find(name);
			if (!p || depth > 6) return name;
			if (!p->Partner.empty() && alive.count(p->Partner)) return std::min(name, p->Partner);
			if (!p->Mother.empty() && alive.count(p->Mother)) return key(p->Mother, depth + 1);
			if (!p->Father.empty() && alive.count(p->Father)) return key(p->Father, depth + 1);
			return name;
		};
		std::map<std::string, TribeHousehold> by;
		for (const std::string& name : alive)
		{
			TribeHousehold& h = by[key(name, 0)];
			h.Id = key(name, 0);
			h.Members.push_back(name);
		}
		// the houses: kept by their household while it lives and the house stands; a free one goes to the biggest household without one
		std::set<std::string> shelters;
		// (a house being built is already its household's; H3: a common house or a barracks is nobody's, GB/Game/Housing.h)
		for (const TribePlaced& p : ctx.Do.Placements()) if (p.Def->Shelter > 0 && (p.Def->Housing.empty() || p.Def->Housing == "family")) shelters.insert(p.Name);
		// N1c: a better house that stands replaces the one it was built for: the household moves, the old house comes down
		for (auto it = m_Upgrades.begin(); it != m_Upgrades.end();)
		{
			bool standing = false, gone = true;
			for (const TribePlaced& p : ctx.Do.Placements())
			{
				if (p.Name == it->first) { gone = false; standing = p.State.Done; }
			}
			if (gone) { it = m_Upgrades.erase(it); continue; }
			if (!standing) { ++it; continue; }
			const std::string old = it->second;
			if (ctx.World.Entities)
				if (const EntityId e = ctx.World.Entities->FindByName(old); e != NullEntity) ctx.World.Entities->Destroy(e);
			if (ctx.World.Gameplay) ctx.World.Gameplay->Remove(old);
			m_Homes.erase(old);
			shelters.erase(old);
			ctx.ColonyDo->ForgetPlacements();
			char t[48];
			std::snprintf(t, sizeof t, "%6.1f ", ctx.Time);
			ctx.Journal.Lines().push_back(std::string(t) + (m_Homes.count(it->first) ? m_Homes[it->first] + "'s household" : std::string("a household")) + " moves into " + it->first + " and pulls down " + old);
			it = m_Upgrades.erase(it);
		}
		for (auto it = m_Homes.begin(); it != m_Homes.end();)
			it = !shelters.count(it->first) || !by.count(it->second) ? m_Homes.erase(it) : std::next(it);
		for (const auto& [building, id] : m_Homes)   // (while its better house is being built, a household lives in the one that stands)
			if (by[id].Home.empty() || !m_Upgrades.count(building)) by[id].Home = building;
		std::vector<TribeHousehold*> homeless;
		for (auto& [id, h] : by) if (h.Home.empty()) homeless.push_back(&h);
		std::stable_sort(homeless.begin(), homeless.end(), [](const TribeHousehold* a, const TribeHousehold* b) { return a->Members.size() > b->Members.size(); });
		size_t next = 0;
		for (const std::string& building : shelters)
		{
			if (m_Homes.count(building) || next >= homeless.size()) continue;
			m_Homes[building] = homeless[next]->Id;
			homeless[next]->Home = building;
			++next;
		}
		m_Households.clear();
		for (auto& [id, h] : by) m_Households.push_back(std::move(h));
		for (auto it = ctx.Logistics.State().Pantries.begin(); it != ctx.Logistics.State().Pantries.end();)   // N1b: a household that is gone leaves its pantry to the clan
		{
			if (by.count(it->first)) { ++it; continue; }
			if (ctx.World.Items) for (const ItemSlot& s : std::vector<ItemSlot>(it->second.Stacks())) it->second.Transfer(*ctx.World.Items, ctx.Store, s.Id, s.Count);
			it = ctx.Logistics.State().Pantries.erase(it);
		}
		HomeMeals::Release(ctx);   // T372: a communal clan's pantry whose kitchen came down goes back to the store (GB/Game/HomeMeals.h)
	}

	float Households::HouseholdWork(const TribeContext& ctx, const TribeHousehold& h, const glm::vec2& at) const
	{
		float v = 0.0f;
		for (const auto& [name, e] : ctx.ClanMemory.All())
		{
			const auto def = ctx.Defs.find(e.Kind);
			if (def == ctx.Defs.end() || glm::distance(e.Pos, at) > 90.0f) continue;
			float like = 0.0f;
			for (const std::string& who : h.Members) if (const TribeMember* m = ctx.Do.FindMember(who)) like += ctx.Do.MemberWeight(*m, e.Kind);
			like /= static_cast<float>(std::max<size_t>(1, h.Members.size()));
			const float amount = static_cast<float>(e.Amount >= 0 ? e.Amount : def->second.Capacity) * (def->second.RegenSeconds > 0.0f ? 2.0f : 1.0f);
			v += like * amount * Falloff(glm::distance(e.Pos, at), 25.0f);
		}
		// phase 3 (a trade's footprint): the stations its crafters work at count as its work too, like a rich node each
		float craft = 0.0f;
		for (const std::string& who : h.Members) if (const TribeMember* m = ctx.Do.FindMember(who)) craft += ctx.Do.MemberWeight(*m, "craft");
		craft /= static_cast<float>(std::max<size_t>(1, h.Members.size()));
		if (craft > 0.0f)
		{
			const TribePlacedList placed = ctx.Do.Placements();
			for (const TribePlaced& p : placed)
				if (p.State.Done && p.Def && (p.Def->Workshop.Workers > 0 || !p.Def->Station.empty()) && glm::distance(p.Pos, at) <= 90.0f)
					v += craft * kStationWork * Falloff(glm::distance(p.Pos, at), 25.0f);
		}
		return v;
	}

	float Households::Commute(const TribeContext& ctx) const
	{
		const TribePlacedList placed = ctx.Do.Placements();
		float total = 0.0f;
		int n = 0;
		for (const TribeHousehold& h : m_Households)
		{
			const TribePlaced* house = nullptr;
			for (const TribePlaced& p : placed) if (p.Name == h.Home && p.State.Done) house = &p;
			if (!house) continue;
			float w = 0.0f, wd = 0.0f, craft = 0.0f;
			const glm::vec2 at = house->Pos;
			for (const std::string& who : h.Members) if (const TribeMember* m = ctx.Do.FindMember(who)) craft += ctx.Do.MemberWeight(*m, "craft");
			craft /= static_cast<float>(std::max<size_t>(1, h.Members.size()));
			for (const auto& [name, e] : ctx.ClanMemory.All())
			{
				const auto def = ctx.Defs.find(e.Kind);
				const float d = glm::distance(e.Pos, at);
				if (def == ctx.Defs.end() || d > 90.0f) continue;
				float like = 0.0f;
				for (const std::string& who : h.Members) if (const TribeMember* m = ctx.Do.FindMember(who)) like += ctx.Do.MemberWeight(*m, e.Kind);
				like /= static_cast<float>(std::max<size_t>(1, h.Members.size()));
				const float amount = static_cast<float>(e.Amount >= 0 ? e.Amount : def->second.Capacity) * (def->second.RegenSeconds > 0.0f ? 2.0f : 1.0f);
				w += like * amount;
				wd += like * amount * d;
			}
			if (craft > 0.0f)
				for (const TribePlaced& p : placed)
					if (p.State.Done && p.Def && (p.Def->Workshop.Workers > 0 || !p.Def->Station.empty()) && glm::distance(p.Pos, at) <= 90.0f)
					{
						w += craft * kStationWork;
						wd += craft * kStationWork * glm::distance(p.Pos, at);
					}
			if (w <= 0.0f) continue;
			total += wd / w;
			++n;
		}
		return n ? total / static_cast<float>(n) : -1.0f;
	}

	glm::vec2 Households::SleepSpot(const TribeContext& ctx, const TribeMember& m) const
	{
		auto bed = [](const TribePlaced& p, int slot)
		{
			const float x = (-0.5f + (static_cast<float>(slot) + 0.5f) / static_cast<float>(p.Def->Shelter)) * 0.7f * p.Def->Footprint.x;
			return p.Pos + glm::vec2(x, 0.0f);
		};
		// N1: its bed in its household's house
		if (const TribeHousehold* h = HouseholdOf(m.Name); h && !h->Home.empty())
			for (const TribePlaced& p : ctx.Do.Placements())
				if (p.Name == h->Home && p.State.Done && p.Def->Shelter > 0)
				{
					const int slot = static_cast<int>(std::find(h->Members.begin(), h->Members.end(), m.Name) - h->Members.begin());
					if (slot < p.Def->Shelter) return bed(p, slot);
				}
		// T388 (F5): who has no bed of its own takes a spare one (H3: a barracks only an unattached adult), in every clan the same way
		const TribePlacedList placed = ctx.Do.Placements();
		const std::vector<std::pair<const TribePlaced*, int>> given = SpareAssignment(ctx, placed);
		const size_t i = static_cast<size_t>(&m - ctx.Members.data());
		if (i < given.size() && given[i].first) return bed(*given[i].first, given[i].second);
		return ctx.Do.CampSpot(m);
	}

	bool Households::HasOwnBed(const TribeContext& ctx, const TribeMember& m) const
	{
		const TribeHousehold* h = HouseholdOf(m.Name);
		if (!h || h->Home.empty()) return false;
		const int slot = static_cast<int>(std::find(h->Members.begin(), h->Members.end(), m.Name) - h->Members.begin());
		for (const TribePlaced& p : ctx.Do.Placements())
			if (p.Name == h->Home) return p.State.Done && slot < p.Def->Shelter;
		return false;
	}

	// T388 (F5): the beds of the standing houses nobody sleeps in: a house nobody owns, all of it; also those its household
	// leaves (a hut of five for one), after the household's own. In house order. H3 (UNI-2): a barracks' beds apart (`barracks`), as only an
	// unattached adult takes one; with no `barracks` they count with the rest.
	int Households::SpareBeds(const TribeContext&, const TribePlacedList& placed, std::vector<std::pair<const TribePlaced*, int>>* beds,
		std::vector<std::pair<const TribePlaced*, int>>* barracks) const
	{
		int n = 0;
		for (const TribePlaced& p : placed)
		{
			if (!p.State.Done || p.Def->Shelter <= 0) continue;
			int first = 0;
			if (m_Homes.count(p.Name))
			{
				const TribeHousehold* h = HouseholdAt(p.Name);
				first = h && h->Home == p.Name ? std::min(static_cast<int>(h->Members.size()), p.Def->Shelter) : p.Def->Shelter;
			}
			if (first >= p.Def->Shelter) continue;
			if (barracks && p.Def->Housing == "barracks") { barracks->push_back({ &p, first }); continue; }
			if (beds) beds->push_back({ &p, first });
			n += p.Def->Shelter - first;
		}
		return n;
	}

	// T388 + H3 (UNI-2): the spare beds of the player's clan given out, by member index (nullptr: none): the barracks' to the unattached adults with
	// no bed of their own, in the members' order; the rest (the family houses' spare beds, the common houses': GB/Game/Housing.h) to everyone
	// still without one, in the members' order. The same answer every call (SleepSpot asks it per member; Unbedded counts it).
	std::vector<std::pair<const TribePlaced*, int>> Households::SpareAssignment(const TribeContext& ctx, const TribePlacedList& placed) const
	{
		std::vector<std::pair<const TribePlaced*, int>> out(ctx.Members.size(), { nullptr, 0 });
		std::vector<std::pair<const TribePlaced*, int>> beds, barracks;
		SpareBeds(ctx, placed, &beds, &barracks);
		auto next = [](std::vector<std::pair<const TribePlaced*, int>>& list, size_t& house, int& slot, std::pair<const TribePlaced*, int>& to)
		{
			while (house < list.size() && list[house].second + slot >= list[house].first->Def->Shelter) { ++house; slot = 0; }
			if (house >= list.size()) return false;
			to = { list[house].first, list[house].second + slot };
			++slot;
			return true;
		};
		std::vector<size_t> rest;
		size_t house = 0;
		int slot = 0;
		for (size_t i = 0; i < ctx.Members.size(); ++i)
		{
			const TribeMember& o = ctx.Members[i];
			if (o.Dead || HasOwnBed(ctx, o)) continue;
			if (!(Unattached(ctx, o) && next(barracks, house, slot, out[i]))) rest.push_back(i);
		}
		house = 0;
		slot = 0;
		for (const size_t i : rest) if (!next(beds, house, slot, out[i])) break;
		return out;
	}

	int Households::Unbedded(const TribeContext& ctx) const
	{
		const TribePlacedList placed = ctx.Do.Placements();
		const std::vector<std::pair<const TribePlaced*, int>> given = SpareAssignment(ctx, placed);
		int without = 0;
		for (size_t i = 0; i < ctx.Members.size(); ++i)
			if (!ctx.Members[i].Dead && !HasOwnBed(ctx, ctx.Members[i]) && !given[i].first) ++without;
		return without;
	}

	Households::Room Households::FreeRoom(const TribeContext& ctx) const
	{
		const TribePlacedList placed = ctx.Do.Placements();
		std::vector<std::pair<const TribePlaced*, int>> beds, barracks;
		SpareBeds(ctx, placed, &beds, &barracks);
		int spare = 0, spareBarracks = 0;
		for (const auto& [p, first] : beds) spare += p->Def->Shelter - first;
		for (const auto& [p, first] : barracks) spareBarracks += p->Def->Shelter - first;
		const std::vector<std::pair<const TribePlaced*, int>> given = SpareAssignment(ctx, placed);
		std::set<std::string> slept;   // houses someone sleeps in on a spare bed: not free, even with nobody's name on them
		for (size_t i = 0; i < ctx.Members.size(); ++i)
			if (!ctx.Members[i].Dead && given[i].first && !HasOwnBed(ctx, ctx.Members[i]))
			{
				--(given[i].first->Def->Housing == "barracks" ? spareBarracks : spare);
				slept.insert(given[i].first->Name);
			}
		Room r;
		r.CoupleBeds = std::max(0, spare);
		r.Beds = r.CoupleBeds + std::max(0, spareBarracks);
		for (const TribePlaced& p : placed)
		{
			HousingKind kind = HousingKind::Family;
			if (p.State.Done && p.Def->Shelter > 0 && ParseHousingKind(p.Def->Housing, kind) && kind == HousingKind::Family && !m_Homes.count(p.Name) && !slept.count(p.Name)) ++r.Homes;
		}
		return r;
	}

	// What the finished buildings give the people in and around them: rest and warmth to who sleeps under a roof (one roof), and within a building's
	// aura its warmth (a building without beds: the communal hearth) and its company (the hearth, the totem: a meeting place, H10).
	void Households::ShelterNeeds(TribeContext& ctx, TribeMember& m, float dt) const
	{
		if (!ctx.World.Buildings) return;
		AbilitySystemComponent* asc = ctx.World.Gameplay->Find(m.Name);
		if (!asc) return;
		const glm::vec2 pos = ctx.Do.Where(m);
		bool roof = m.Job != "sleep", underRoof = false;
		std::string roofName;
		for (const TribePlaced& p : ctx.Do.Placements())
		{
			if (!p.State.Done) continue;
			const BuildingDef& d = *p.Def;
			const float distance = glm::distance(pos, p.Pos);
			if (!roof && d.Shelter > 0 && distance < d.Radius() + 0.6f)
			{
				roof = underRoof = true;
				roofName = p.Name;
				if (d.Rest > 0.0f) SatisfyNeed(*asc, NeedName::Rest, d.Rest * dt);
				if (d.Warmth > 0.0f) SatisfyNeed(*asc, NeedName::Warmth, d.Warmth * dt);
				continue;
			}
			if (d.Aura <= 0.0f || distance > d.Reach()) continue;
			if (d.Shelter == 0 && d.Warmth > 0.0f) SatisfyNeed(*asc, NeedName::Warmth, d.Warmth * dt);
			if (d.Culture > 0.0f) SatisfyNeed(*asc, NeedName::Company, d.Culture * dt);
		}
		// the standing ensembles round it (a hearth among the houses warms the yard between them; who sleeps there rests better)
		for (const EnsembleState& e : ctx.Colony.Ensembles.States(ctx))
		{
			if (!e.Complete || glm::distance(pos, e.Centre) > e.Reach()) continue;
			const EnsembleGives& g = e.Def->Gives;
			if (g.Warmth > 0.0f) SatisfyNeed(*asc, NeedName::Warmth, g.Warmth * dt);
			if (g.Culture > 0.0f) SatisfyNeed(*asc, NeedName::Company, g.Culture * dt);
			if (g.Rest > 0.0f && underRoof) SatisfyNeed(*asc, NeedName::Rest, g.Rest * dt);
		}
		// the stone of the buildings (GB/Game/Masonry.h): warmth and rest under a roof of basalt or slate, company round a marble hall
		for (const ClanMasonry::Piece& p : ctx.Colony.Masonry.Pieces(ctx))
		{
			const EnsembleGives& g = p.Gives;
			if (underRoof && p.Name == roofName)
			{
				if (g.Warmth > 0.0f) SatisfyNeed(*asc, NeedName::Warmth, g.Warmth * dt);
				if (g.Rest > 0.0f) SatisfyNeed(*asc, NeedName::Rest, g.Rest * dt);
			}
			if (g.Culture > 0.0f && glm::distance(pos, p.Pos) <= p.Reach) SatisfyNeed(*asc, NeedName::Company, g.Culture * dt);
		}
	}

	bool Households::Unattached(const TribeContext& ctx, const TribeMember& m)
	{
		if (ctx.People.IsChild(ctx.Config.Society, m.Name)) return false;
		const Person* p = ctx.People.Find(m.Name);
		if (!p) return true;
		if (!p->Partner.empty())
			if (const TribeMember* q = ctx.Do.FindMember(p->Partner); q && !q->Dead) return false;
		for (const TribeMember& o : ctx.Members)
		{
			if (o.Dead) continue;
			const Person* c = ctx.People.Find(o.Name);
			if (c && (c->Mother == m.Name || c->Father == m.Name) && ctx.People.IsChild(ctx.Config.Society, o.Name)) return false;
		}
		return true;
	}

	// N1c: one household at a time gets a better house (more beds, the data's "supersedes": the hut over the shelter, the long house over both), the
	// clan knows it and can pay it, when nothing is more pressing and a site is free: built beside its house, which it pulls down when it stands.
	bool Households::UpgradeHouse(TribeContext& ctx)
	{
		if (!ctx.World.Buildings || !m_Upgrades.empty() || !ctx.Do.HasFire() || !ctx.WorkDo->ToolsReady()) return false;
		int open = 0, alive = 0;
		for (const TribePlaced& p : ctx.Do.Placements()) if (!p.State.Done) ++open;
		for (const TribeMember& m : ctx.Members) if (!m.Dead) ++alive;
		if (open >= std::max(1, ctx.Config.Econ.Construction.SitesFor(alive))) return false;
		auto payable = [&](const BuildingDef& def)
		{
			for (const auto& [item, n] : def.TotalNeeds())
			{
				bool from = ctx.Store.Count(item) > 0;
				for (const auto& [kind, node] : ctx.Defs) from = from || node.Item == item;
				if (!from) return false;
			}
			return true;
		};
		// first a household with no house at all gets one (the beds may be enough, but they are someone else's): the smallest shelter it fits in
		{
			const TribeHousehold* homeless = nullptr;
			for (const TribeHousehold& h : m_Households)
				if (h.Home.empty() && h.Members.size() >= 2 && (!homeless || h.Members.size() > homeless->Members.size())) homeless = &h;   // (one alone sleeps in a free bed)
			if (homeless)
			{
				const BuildingDef* pick = nullptr;
				for (const auto& [id, def] : *ctx.World.Buildings)
				{
					if (def.Shelter <= 0 || !ctx.ColonyDo->ClanKnowsBuilding(def) || !payable(def) || HouseModules::Absorbs(def.Id)) continue;   // (T367: a longhouse is a hut grown)
					if (!def.Housing.empty() && def.Housing != "family") continue;   // (H3: a common house or a barracks is nobody's home, GB/Game/Housing.h)
					const bool fits = def.Shelter >= static_cast<int>(homeless->Members.size());
					const bool pickFits = pick && pick->Shelter >= static_cast<int>(homeless->Members.size());
					if (!pick || (fits && (!pickFits || def.Shelter < pick->Shelter)) || (!fits && !pickFits && def.Shelter > pick->Shelter)) pick = &def;
				}
				if (pick)
				{
					SitePlacement where;
					where.Camp = ctx.Config.Economy.Camp;
					where.Fire = ctx.HomeDo->FirePos();
					where.SiteRadius = ctx.Config.SiteRadius;
					if (ctx.Reach) ctx.Reach->Bound(ctx, where);   // O5: within the work reach (GB/Game/WorkReach.h)
					where.Def = pick;
					for (const TribePlaced& p : ctx.Do.Placements()) where.Others.push_back({ p.Def, p.Pos, p.State.Done });
					for (const TribeSight& sight : ctx.HomeDo->SightsNow()) where.Obstacles.push_back(sight.Pos);   // T10 K7, K13: the senses (looked at first when nothing is seen yet: ClanPerception::Refresh)
					where.Taken = ctx.ColonyDo->TakenGround();   // T260
					for (const TribeMember& m : ctx.Members) if (!m.Dead && m.Body) { const ITribeBody* body = m.Body; where.CanStand = [body](const glm::vec2& p) { return body->CanStandAt(p); }; where.WaterDepth = [body](const glm::vec2& p) { return body->WaterDepthAt(p); }; break; }
					const TribeHousehold home = *homeless;
					const float reach = std::max(ctx.Config.Exploration.HomeRadius, 20.0f);
					where.Rings = std::max(5, static_cast<int>((ctx.ColonyDo->VillageReach() - where.SiteRadius) / 3.0f));
					where.Prefer = [this, &ctx, home, reach](const glm::vec2& p) { return std::log1p(HouseholdWork(ctx, home, p)) - 2.0f * glm::distance(p, ctx.Config.Economy.Camp) / reach; };
					std::string site;
					LayoutFrame frame;
					ctx.ColonyDo->VillageLayoutOf(frame);
					const std::string lineage = HouseholdLineage(ctx.People, homeless->Members, frame);
					LayoutPlacement(where, *pick, frame, lineage);   // out of the plaza, facing it, by its lineage's anchor (GB/Game/VillageLayout.h)
					if (frame.Grammar) where.Prefer = [before = where.Prefer, frame, d = pick, lineage](const glm::vec2& p) { return before(p) + LayoutScoreIn(frame, *d, p, lineage); };
					if (const std::optional<SiteSpot> spot = PlaceSiteTurned(where); spot && ctx.ColonyDo->StartSite(pick->Id, spot->Pos, &site, spot->Yaw).empty() && !site.empty())
					{
						m_Homes[site] = home.Id;
						ctx.Journal.Lines().back() += ": the house of " + home.Id + "'s household, which has none";
						return true;
					}
				}
			}
		}
		if (ctx.Colony.Modules.PlanGrow(ctx)) return true;   // T367i (Y-1): the house of a household short of beds grows in its place first
		const TribeHousehold* who = nullptr;
		const TribePlaced* house = nullptr;
		const BuildingDef* better = nullptr;
		const TribePlacedList placed = ctx.Do.Placements();   // (kept while `house` points into it: outside an Update the list is a new one each call)
		for (const TribeHousehold& h : m_Households)
		{
			if (h.Home.empty() || (who && who->Members.size() >= h.Members.size())) continue;
			const TribePlaced* home = nullptr;
			for (const TribePlaced& p : placed) if (p.Name == h.Home && p.State.Done) home = &p;
			if (!home) continue;
			const BuildingDef* best = nullptr;
			for (const auto& [id, def] : *ctx.World.Buildings)
			{
				if (def.Shelter <= home->Def->Shelter || std::find(def.Supersedes.begin(), def.Supersedes.end(), home->Def->Id) == def.Supersedes.end()) continue;
				if (!def.Housing.empty() && def.Housing != "family") continue;   // (H3: never a household's home)
				if (!ctx.ColonyDo->ClanKnowsBuilding(def) || HouseModules::Absorbs(def.Id)) continue;   // (T367: grown into, not raised beside)
				if (payable(def) && (!best || def.Shelter > best->Shelter)) best = &def;
			}
			if (best) { who = &h; house = home; better = best; }
		}
		if (!who) return false;
		SitePlacement where;
		where.Camp = ctx.Config.Economy.Camp;
		where.Fire = ctx.HomeDo->FirePos();
		where.SiteRadius = ctx.Config.SiteRadius;
		if (ctx.Reach) ctx.Reach->Bound(ctx, where);   // O5: within the work reach (GB/Game/WorkReach.h)
		where.Def = better;
		for (const TribePlaced& p : ctx.Do.Placements()) where.Others.push_back({ p.Def, p.Pos, p.State.Done });
		for (const TribeSight& sight : ctx.HomeDo->SightsNow()) where.Obstacles.push_back(sight.Pos);   // T10 K7, K13: the senses (looked at first when nothing is seen yet: ClanPerception::Refresh)
		where.Taken = ctx.ColonyDo->TakenGround();   // T260
		for (const TribeMember& m : ctx.Members) if (!m.Dead && m.Body) { const ITribeBody* body = m.Body; where.CanStand = [body](const glm::vec2& p) { return body->CanStandAt(p); }; where.WaterDepth = [body](const glm::vec2& p) { return body->WaterDepthAt(p); }; break; }
		const glm::vec2 old = house->Pos;
		where.Rings = std::max(5, static_cast<int>((ctx.ColonyDo->VillageReach() - where.SiteRadius) / 3.0f));
		where.Prefer = [old](const glm::vec2& p) { return -glm::distance(p, old); };   // as near the old house as it fits
		{
			LayoutFrame frame;
			ctx.ColonyDo->VillageLayoutOf(frame);
			LayoutPlacement(where, *better, frame, HouseholdLineage(ctx.People, who->Members, frame));   // out of the plaza, facing it (GB/Game/VillageLayout.h)
		}
		const std::optional<SiteSpot> spot = PlaceSiteTurned(where);
		if (!spot) return false;
		std::string site;
		if (!ctx.ColonyDo->StartSite(better->Id, spot->Pos, &site, spot->Yaw).empty() || site.empty()) return false;
		m_Homes[site] = who->Id;
		m_Upgrades[site] = house->Name;
		ctx.Journal.Lines().back() += ": a better house for " + who->Id + "'s household (" + std::to_string(better->Shelter) + " beds instead of " + std::to_string(house->Def->Shelter) + ")";
		return true;
	}

	// H3 (UNI-2: B's, out of the tribe): the housing ledger, and a hungry beggar fed from the store
	void Households::UpdateHousing(TribeContext& ctx)
	{
		bool village = false;
		for (const TribePlaced& p : ctx.Do.Placements()) village = village || (p.State.Done && p.Def->Shelter > 0);
		std::map<std::string, bool> inBed;
		for (const TribeMember& m : ctx.Members)
			if (!m.Dead) inBed[m.Name] = SleepSpot(ctx, m) != ctx.Do.CampSpot(m);
		m_Housing.Update(inBed, village, ctx.Time);
		char t[48];
		std::snprintf(t, sizeof t, "%6.1f ", ctx.Time);
		for (const std::string& change : m_Housing.Changes()) ctx.Journal.Lines().push_back(std::string(t) + change);
		// a beggar (or one of the outskirts) who is hungry asks, and the clan gives from its store: a meal, if it has one (the common house the
		// planner then raises is what gives them a roof)
		if (!ctx.World.Gameplay || !ctx.World.Items) return;
		for (TribeMember& m : ctx.Members)
		{
			if (m.Dead || m.Player) continue;
			const HousingStatus status = m_Housing.Of(m.Name);
			if (status != HousingStatus::Beggar && status != HousingStatus::Outskirts) continue;
			AbilitySystemComponent* asc = ctx.World.Gameplay->Find(m.Name);
			if (!asc || !asc->Attributes().Has(NeedName::Hunger) || asc->Attribute(NeedName::Hunger) >= ctx.Config.Needs.HungryBelow) continue;   // D112
			const std::string food = ctx.HomeDo->FoodToEat(ctx.Store);
			if (food.empty() || ctx.Store.RemoveOldest(food, 1) != 1) continue;
			SatisfyNeed(*asc, NeedName::Hunger, static_cast<float>(ctx.Config.Needs.FoodHunger));
			ctx.Journal.Lines().push_back(std::string(t) + m.Name + " begs and is given " + food + " from the store");
		}
	}

	// How good life is in the clan, 0..1: its members' mood, its food laid by and a roof for all (UNI-2: B's, out of the tribe)
	float Households::QualityOfLife(const TribeContext& ctx) const
	{
		int alive = 0;
		float mood = 0.0f;
		for (const TribeMember& m : ctx.Members)
			if (!m.Dead && m.Body) { ++alive; mood += ctx.ColonyDo->Mood(m.Name); }
		if (alive == 0) return 0.0f;
		const float unhoused = static_cast<float>(m_Housing.Count(HousingStatus::Homeless) + m_Housing.Count(HousingStatus::Beggar) + m_Housing.Count(HousingStatus::Outskirts));
		return std::clamp(0.4f * mood / static_cast<float>(alive) + 0.3f * std::clamp(ctx.Do.FoodDays() / 10.0f, 0.0f, 1.0f)
			+ 0.3f * (1.0f - std::clamp(unhoused / static_cast<float>(alive), 0.0f, 1.0f)), 0.0f, 1.0f);
	}
}
