#include "GB/Game/SettlementPlanner.h"
#include "GB/Game/BuildingUpgrades.h"
#include "GB/Game/VillageLayout.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <set>

namespace GB
{
	glm::vec2 SiteFront(const glm::vec2& pos, const BuildingDef& def, float side) { return pos + glm::vec2(side, 0.5f * def.Footprint.y + 0.8f); }

	namespace
	{
		// T269: an offset in the building's own axes (x, z) on the ground, turned `yawDegrees` as GroundRect and Transform.Rotation.y turn it.
		// At yaw 0 it is the offset itself (the planner's sites, never turned, take the same numbers as before).
		glm::vec2 Turned(const glm::vec2& local, float yawDegrees)
		{
			if (yawDegrees == 0.0f) return local;
			const float a = glm::radians(yawDegrees), c = std::cos(a), s = std::sin(a);
			return { local.x * c + local.y * s, -local.x * s + local.y * c };
		}
	}

	glm::vec2 SiteFrontTurned(const glm::vec2& pos, const BuildingDef& def, float yawDegrees, float side)
	{
		if (yawDegrees == 0.0f) return SiteFront(pos, def, side);
		return pos + Turned({ side, 0.5f * def.Footprint.y + 0.8f }, yawDegrees);
	}

	std::vector<BuildingNeed> PlanBuildingNeeds(const SettlementFacts& f)
	{
		std::vector<BuildingNeed> out;
		if (!f.Buildings) return out;
		int open = 0, beds = 0;
		std::map<std::string, int> count;   // buildings of each kind, done or not
		for (const PlannerSite& p : f.Sites)
		{
			if (!p.Done) ++open;
			beds += p.Def->Shelter;   // a shelter being built already answers the need for beds
			++count[p.Def->Id];
		}
		beds += f.BedsComing;   // (T367)
		int bedsBuilding = f.BedsComing;   // beds on the way (open sites): no second home for the same people
		for (const PlannerSite& p : f.Sites) if (!p.Done) bedsBuilding += p.Def->Shelter;
		const int alive = f.Alive;
		if (alive == 0) return out;
		// (TALLERES 10, prototype: a module that is not "standalone" only stands in a house's yard, by `game module`: never planned on its own)
		const auto known = [&](const BuildingDef& d) { return (!d.Module.Any() || d.Module.Standalone || (f.ModuleRoom && f.ModuleRoom(d))) && !(f.Absorbed && f.Absorbed(d)) && (!f.Known || f.Known(d)); };   // (T367i)
		// D116: the campfire, above beds for all (3.0) while the clan has no fire, even with every site it may open taken (a clan that moved left
		// its sites behind and its fire went out) and whether or not the land is known to give its branches (they, or the wood that stands in for
		// them, are gathered by hand: without it a clan in a land of no fallen branches never had a fire); never a second one (the loop skips it)
		{
			int fires = 0;   // standing or being built
			for (const PlannerSite& p : f.Sites) if (p.Def->Fire) ++fires;
			if (!f.HasFire && fires == 0)
				for (const auto& [id, def] : *f.Buildings)
					if (def.Fire && known(def)) { out.push_back({ id, 3.5f, "the clan has no fire" }); break; }
		}
		if (open >= f.MaxOpenSites) return out;
		const auto payable = [&](const BuildingDef& d) { return !f.Payable || f.Payable(d); };

		char why[160];
		// the things a building costs in all (its phases' needs): what a bed of it costs
		const auto things = [](const BuildingDef& d) { int n = 0; for (const BuildingPhase& p : d.Phases) for (const auto& [item, k] : p.Needs) n += k; return n; };
		// a better home the clan can raise takes the place of the ones it supersedes (the hut over the shelter): those are not raised for beds any more
		std::set<std::string> superseded;
		for (const auto& [id, def] : *f.Buildings)
			if (!def.Supersedes.empty() && known(def) && payable(def)) superseded.insert(def.Supersedes.begin(), def.Supersedes.end());
		// T256: the best food store the clan knows and can pay (the lowest keep, then the most room for food, then the id), and the food stores it has
		const BuildingDef* bestFood = nullptr;
		for (const auto& [id, def] : *f.Buildings)
			if (def.FoodCap > 0 && def.Keep < 1.0f && known(def) && payable(def)
				&& (!bestFood || def.Keep < bestFood->Keep - 1e-4f || (std::abs(def.Keep - bestFood->Keep) <= 1e-4f && def.FoodCap > bestFood->FoodCap))) bestFood = &def;
		// D47: the stores that keep food (room for food, or a store that slows its spoiling: a cache pit, a granary, a jar store, a cellar) are one
		// for every FoodStoresPer living at most, whichever rule asks for them (with T256 on: FoodStoreAt > 0). A better one comes by rebuilding an
		// old one (ClanStores::PlanUpgrade), not beside it. Before, the pile's, the full store's and T256's rules each added their own: 11 for 19.
		const auto keepsFood = [](const BuildingDef& d) { return d.Works.empty() && (d.FoodCap > 0 || (d.Keep < 1.0f && (d.StoreCap > 0 || !d.Store.empty()))); };
		int foodStores = 0, foodStoresDone = 0;
		bool foodSiteOpen = false;
		for (const PlannerSite& p : f.Sites)
			if (keepsFood(*p.Def)) { ++foodStores; foodStoresDone += p.Done ? 1 : 0; foodSiteOpen = foodSiteOpen || !p.Done; }
		// A clan with no food store standing yet may raise the plain one beside the better one it waits for: "payable" only says where the things
		// come from, not that they come (GBSim seed 77: a granary waited 20 days for its stone and the clan of 20 had no food store at all, food days 3)
		const bool noFoodStore = foodStoresDone == 0;
		// T380: a place to research, one per clan (any building with the station, done or being built)
		const bool researchWanted = !f.ResearchStation.empty()
			&& std::none_of(f.Sites.begin(), f.Sites.end(), [&](const PlannerSite& p) { return p.Def->Station == f.ResearchStation; });
		const bool foodStoresFull = f.FoodStoreAt > 0 && foodStores >= std::max(1, alive / std::max(1, f.FoodStoresPer)) + (noFoodStore && foodSiteOpen ? 1 : 0);
		const auto passedOver = [&](const std::string& id) { return superseded.count(id) > 0 && !noFoodStore; };
		// a building rebuilt in place (GB/Game/BuildingUpgrades.h): the old one counts as the new one, which comes by rebuilding it; and the old
		// one's provisions are not planned once the clan can raise the better one
		const auto covered = [&](const BuildingDef& def)
		{
			int n = count[def.Id];
			for (const std::string& old : def.Supersedes)
				if (const auto o = f.Buildings->find(old); o != f.Buildings->end() && UpgradesInPlace(o->second) && UpgradeCovers(def, o->second)) n += count[old];
			return n;
		};
		// ... and once rebuilt, the old one is not raised again beside the better one that replaced it
		const auto replaced = [&](const BuildingDef& def)
		{
			for (const PlannerSite& p : f.Sites)
				if (std::find(p.Def->Supersedes.begin(), p.Def->Supersedes.end(), def.Id) != p.Def->Supersedes.end() && UpgradesInPlace(def) && UpgradeCovers(*p.Def, def)) return true;
			return false;
		};
		std::set<std::string> rebuiltBetter;
		for (const auto& [id, def] : *f.Buildings)
			if (known(def) && payable(def))
				for (const std::string& old : def.Supersedes)
					if (const auto o = f.Buildings->find(old); o != f.Buildings->end() && UpgradesInPlace(o->second) && UpgradeCovers(def, o->second)) rebuiltBetter.insert(old);
		for (const auto& [id, def] : *f.Buildings)
		{
			if (def.Fire) continue;   // D116: wanted above or never (its warmth and station would ask for a second one)
			if (!known(def) || !payable(def)) continue;   // H11 decides what is known
			// D47 (a home that keeps food is still a home); nor a food store the clan knows a better one of (a cache pit pulled down for a granary was
			// raised again at once for the full store)
			if (keepsFood(def) && def.Shelter == 0 && (foodStoresFull || passedOver(id))) continue;
			BuildingNeed need;
			need.Building = id;
			auto want = [&](float urgency, const std::string& text) { if (urgency > need.Urgency) { need.Urgency = urgency; need.Why = text; } };
			// H3: a common house for those with no roof, a barracks for the unattached (four or more of them, and beds short): each only for its
			// own; a family home as always for beds for all
			if (def.Housing == "common")
			{
				// D102: the common roof only when it is the cheaper roof for those who lack one: its things over the beds it would fill, against the
				// cheapest family home's (with a fifth off for being one site, not several). For one or two with no roof a shelter does: in the desert
				// (seeds 5-12, clans of 4) the 12-bed roof waited days for its fiber, counted as 12 beds coming the while (no other home was raised)
				// and held a site, so nothing else started.
				bool cheaper = true;
				if (f.Unhoused > 0)
					for (const auto& [otherId, other] : *f.Buildings)
						if (other.Shelter > 0 && (other.Housing.empty() || other.Housing == "family") && known(other) && payable(other) && !superseded.count(otherId))
						{
							const int homes = (f.Unhoused + other.Shelter - 1) / other.Shelter;   // (as many of it as it takes for all of them)
							const float perBedOther = static_cast<float>(things(other) * homes) / static_cast<float>(f.Unhoused);
							const float perBed = static_cast<float>(things(def)) / static_cast<float>(std::max(1, std::min(def.Shelter, f.Unhoused)));
							if (0.8f * perBed > perBedOther) cheaper = false;
						}
				if (f.Unhoused > 0 && cheaper && count[id] < 1 + alive / 30)
				{
					std::snprintf(why, sizeof why, "%d of the clan have no roof", f.Unhoused);
					want(std::min(3.0f, 2.0f + 0.25f * static_cast<float>(f.Unhoused)), why);
				}
			}
			else if (def.Housing == "barracks")
			{
				if (f.Unattached >= 4 && beds < alive && count[id] < std::max(1, f.Unattached / 10))
				{
					std::snprintf(why, sizeof why, "beds for %d unattached (beds for %d of %d)", f.Unattached, beds, alive);
					want(3.0f * static_cast<float>(alive - beds) / static_cast<float>(alive) + 0.2f, why);
				}
			}
			else if (def.Shelter > 0 && beds < alive && !superseded.count(id))
			{
				need.Urgency = std::max(need.Urgency, 3.0f * static_cast<float>(alive - beds) / static_cast<float>(alive));
				std::snprintf(why, sizeof why, "beds for %d of %d", beds, alive);
				need.Why = why;
			}
			// also when people sleep outside with beds to spare in other families' homes (those are not lent): the village grows a home for them
			if (def.Shelter > 0 && (def.Housing.empty() || def.Housing == "family") && f.Unhoused > bedsBuilding && !superseded.count(id))
			{
				std::snprintf(why, sizeof why, "%d of the clan sleep outside", f.Unhoused);
				want(std::min(2.5f, 1.0f + 0.3f * static_cast<float>(f.Unhoused)), why);
			}
			// (one more for every 25 living while the store stays full: a big village keeps more than one granary; a work place, BuildingDef::Works,
			// keeps only its own items and is not a store for these rules)
			if (def.Works.empty() && (!def.Store.empty() || def.StoreCap > 0 || def.FoodCap > 0) && !f.FullItem.empty() && count[id] < std::max(1, alive / 25))
				want(2.0f, "the store is full of " + f.FullItem + " (" + std::to_string(f.FullCount) + "/" + std::to_string(f.StoreCap) + ")");
			// T255: a pile by the fire that no store building has room for: one more store for every 120 units of it (at most one for every 6 living)
			// (the food's pile asks for a building that keeps food, the rest's for one that keeps anything)
			if (const int pile = !def.Works.empty() ? 0 : def.FoodCap > 0 ? f.CampFood : (!def.Store.empty() || def.StoreCap > 0) ? f.CampPile - f.CampFood : 0;
				pile >= 120 && count[id] < std::max(1, alive / 25) + std::min(pile / 120, std::max(1, alive / 6)))
				if (!(def.FoodCap > 0 && passedOver(id))) want(1.5f, std::to_string(pile) + " things lie by the fire: the stores are full");   // (T256: not a store the clan knows a better one of)
			// T256: food that went off lately and food by the fire with no room ask for the best food store the clan knows, one at a time (above the
			// pile's rule; under beds for all)
			if (&def == bestFood && f.FoodStoreAt > 0 && !foodSiteOpen)
				if (const int pressure = f.SpoiledLately + f.CampFood; pressure >= f.FoodStoreAt && !foodStoresFull)
				{
					std::snprintf(why, sizeof why, "%d food went off lately and %d lies by the fire with no room", f.SpoiledLately, f.CampFood);
					want(std::min(2.5f, 1.6f + 0.25f * static_cast<float>(pressure) / static_cast<float>(f.FoodStoreAt)), why);
				}
			// the generic provisions (docs/PROGRESION.md), each only for the first of its kind
			if (covered(def) == 0 && !rebuiltBetter.count(id) && !replaced(def))
			{
				if (def.Keep < 1.0f && f.Spoiled > 0) want(1.2f, std::to_string(f.Spoiled) + " food went off in the store");
				if (def.Healing > 0.0f) want(f.Wounded > 0 ? 1.2f : 0.3f, f.Wounded > 0 ? std::to_string(f.Wounded) + " wounded to tend" : std::string("a place to tend the wounded"));
				if (def.Defense > 0.0f) want(f.Raided > 0 ? 2.0f : 0.35f, f.Raided > 0 ? "raided " + std::to_string(f.Raided) + " times" : std::string("walls against raiders"));
				if (def.Culture > 0.0f && def.Aura > 0.0f) want(std::min(0.8f, 0.3f + 0.05f * static_cast<float>(alive)), "a place for the clan to meet");
				if (def.Shelter == 0 && def.Warmth > 0.0f && def.Aura > 0.0f) want(0.4f, "a fire to gather round");
				if (def.Trade > 0.0f) want(f.Contracts > 0 ? 1.0f : 0.45f, f.Contracts > 0 ? "a place for the goods it trades by contract" : "a place to trade with the other clans");   // V4 (step 4)
				if (researchWanted && def.Station == f.ResearchStation) want(0.6f, "a place to work out what the clan does not know");   // T380
				if (!def.Values.empty()) want(0.5f, "what the clan holds dear");   // V4: a building of its culture (only built where the culture holds it)
				if (!def.Rank.empty()) want(0.6f, "the hall of a " + def.Rank);   // V7: what a settlement of its rank raises
				for (const auto& [provision, amount] : def.Provides)   // V5: the place for a need of the packs (a temple to pray in)
					if (const auto w = f.Wanting.find(provision); w != f.Wanting.end() && w->second > 0.0f) want(0.4f + 1.2f * w->second, "a place for " + provision);
			}
			if (def.Well && f.MembersPerWell > 0)
			{
				int wells = f.Wells;   // (and those being dug)
				for (const PlannerSite& p : f.Sites) if (p.Def->Well && !p.Done) ++wells;
				if (alive > wells * f.MembersPerWell)
				{
					std::snprintf(why, sizeof why, "%d drink from %d wells", alive, wells);
					want(std::min(2.5f, 1.0f + static_cast<float>(alive - wells * f.MembersPerWell) / static_cast<float>(f.MembersPerWell)), why);
				}
			}
			if (!def.Station.empty() && covered(def) == 0 && !replaced(def))
			{
				const bool there = f.StationThere && f.StationThere(def.Station);
				// a recipe needs the station: the tool of a role here, or one whose inputs the store holds
				const std::string recipe = f.RecipeNeeding ? f.RecipeNeeding(def.Station) : std::string();
				if (!there && !recipe.empty() && 1.5f > need.Urgency) { need.Urgency = 1.5f; need.Why = "the recipe " + recipe + " needs a " + def.Station; }
				else if (there && 0.5f > need.Urgency && f.StationIsImprovised && f.StationIsImprovised(def.Station))
				{
					need.Urgency = 0.5f;
					need.Why = "the camp only has an improvised " + def.Station;
				}
			}
			// a work place by its resource (BuildingDef::Works): once the clan has brought WorksAt of its items in all, one (and one more for every
			// four times that, up to one for every 15 living: what was brought is counted for ever); a little, as a store is
			if (!def.Works.empty() && def.WorksAt > 0 && !f.WorkFar.count(id))
			{
				int brought = 0;
				for (const std::string& item : def.Works) if (const auto b = f.Brought.find(item); b != f.Brought.end()) brought += b->second;
				if (brought >= def.WorksAt && count[id] < std::min(1 + brought / (4 * def.WorksAt), 1 + f.Alive / 15))
				{
					std::snprintf(why, sizeof why, "%d %s brought in: a place for that work by where it comes from", brought, def.Works.front().c_str());
					want(0.5f, why);
				}
			}
			// a building ensemble it completes (a hearth among the houses, a workbench by the storage): wanted a little, and whatever it is wanted
			// for, placed by the others
			if (const auto e = f.EnsembleWant.find(id); e != f.EnsembleWant.end() && !superseded.count(id))
			{
				if (e->second.Urgency > need.Urgency) { need.Urgency = e->second.Urgency; need.Why = e->second.Why; }
				need.Near = e->second.Near;
				need.Within = e->second.Within;
			}
			if (need.Urgency > 0.0f) out.push_back(need);
		}
		// a finished building rebuilt better in its place: one at a time, the biggest gain first; walls sooner when the clan was raided
		bool rebuilding = false;
		for (const PlannerSite& n : f.Sites)
			if (!n.Done)
				for (const PlannerSite& o : f.Sites)
					if (o.Done && RebuildsOn(*n.Def, n.Pos, *o.Def, o.Pos) && UpgradeCovers(*n.Def, *o.Def)) rebuilding = true;
		if (!rebuilding)
		{
			BuildingNeed best;
			for (const PlannerSite& o : f.Sites)
			{
				if (!o.Done || !UpgradesInPlace(*o.Def)) continue;
				for (const auto& [id, def] : *f.Buildings)
				{
					if (std::find(def.Supersedes.begin(), def.Supersedes.end(), o.Def->Id) == def.Supersedes.end() || !UpgradeCovers(def, *o.Def) || !known(def) || !payable(def)) continue;
					const float urgency = def.Defense > o.Def->Defense && f.Raided > 0 ? 1.8f : 0.5f;
					if (urgency > best.Urgency || (urgency == best.Urgency && UpgradeGain(def, *o.Def) > UpgradeGain(f.Buildings->at(best.Building), *o.Def)))
					{
						best.Building = id;
						best.Urgency = urgency;
						best.Why = "rebuild the " + o.Def->Name + " better: " + UpgradeGains(def, *o.Def);
						best.Near = o.Pos;
						best.Upgrade = true;
					}
				}
			}
			if (best.Upgrade) out.push_back(best);
		}
		std::sort(out.begin(), out.end(), [](const BuildingNeed& a, const BuildingNeed& b) { return a.Urgency != b.Urgency ? a.Urgency > b.Urgency : a.Building < b.Building; });
		return out;
	}

	std::string SiteFits(const SitePlacement& s, const glm::vec2& p)
	{
		if (!s.Def) return "no building";
		const BuildingDef& def = *s.Def;
		const float r = def.Radius();
		if (s.ReachRadius > 0.0f && glm::distance(p, s.ReachCentre) > s.ReachRadius)   // O5: first, so that the reason is the same wherever the spot falls
		{
			char why[128];   // (WorkReach::Why's words: the reason's id first, WorkReach::kOutside)
			std::snprintf(why, sizeof why, "outside_reach (%.0f m from the camp, the reach is %.0f m)", static_cast<double>(glm::distance(p, s.ReachCentre)), static_cast<double>(s.ReachRadius));
			return why;
		}
		if (glm::distance(p, s.Camp) < r + 2.5f) return "too near the camp";
		if (glm::distance(p, s.Fire) < r + 2.5f) return "too near the fire";
		if (s.PlazaRadius > 0.0f && !def.Layout.Plaza && glm::distance(p, s.Centre) < s.PlazaRadius + r) return "in the plaza";
		for (const PlannerSite& o : s.Others) if (glm::distance(p, o.Pos) < r + o.Def->Radius() + 1.5f) return "too near " + o.Def->Name;
		for (const glm::vec2& o : s.Obstacles) if (glm::distance(p, o) < r + 1.2f) return "something stands there";
		if (std::string on = GroundFree(BuildingGround(def, p, s.Yaw), s.Taken, kFieldGap); !on.empty()) return on;   // T260 (a field has no circle in Others); T269 turned
		if (std::string wet = SiteInWater(def, p, s.WaterDepth, s.Yaw); !wet.empty()) return wet;
		if (!s.CanStand) return {};
		if (!s.CanStand(p)) return "nobody can stand there";
		for (int k = 0; k < 4; ++k)   // the corners too: not half in the lake
		{
			const glm::vec2 c = p + Turned(glm::vec2((k & 1) ? 0.5f : -0.5f, (k & 2) ? 0.5f : -0.5f) * def.Footprint, s.Yaw);
			if (!s.CanStand(c)) return "a corner is on ground nobody can stand on";
		}
		if (!s.CanStand(SiteFrontTurned(p, def, s.Yaw))) return "its front is on ground nobody can stand on";
		return {};
	}

	std::string SiteInWater(const BuildingDef& def, const glm::vec2& at, const std::function<float(const glm::vec2&)>& waterDepth, float yawDegrees)
	{
		if (def.AllowWater || !waterDepth) return {};
		// a grid over the whole footprint (edges and corners included), then the spot in front where its builders stand
		const int nx = std::max(1, static_cast<int>(std::ceil(def.Footprint.x / kWetStep)));
		const int nz = std::max(1, static_cast<int>(std::ceil(def.Footprint.y / kWetStep)));
		float deepest = 0.0f;
		for (int i = 0; i <= nx; ++i)
			for (int j = 0; j <= nz; ++j)
			{
				const glm::vec2 q = at + Turned(glm::vec2((static_cast<float>(i) / static_cast<float>(nx) - 0.5f) * def.Footprint.x, (static_cast<float>(j) / static_cast<float>(nz) - 0.5f) * def.Footprint.y), yawDegrees);
				deepest = std::max(deepest, waterDepth(q));
			}
		const float front = waterDepth(SiteFrontTurned(at, def, yawDegrees));
		if (deepest <= kWetDepth && front <= kWetDepth) return {};
		char why[96];
		if (deepest > kWetDepth) std::snprintf(why, sizeof why, "there is water under it (%.2f m deep)", static_cast<double>(deepest));
		else std::snprintf(why, sizeof why, "its front is in the water (%.2f m deep)", static_cast<double>(front));
		return why;
	}

	std::optional<glm::vec2> PlaceField(const glm::vec2& wanted, int plots, int columns, float spacing, const std::function<bool(const glm::vec2&)>& free, int rings,
		const std::function<bool(const glm::vec2&)>& room)
	{
		if (!free && !room) return wanted;
		const int c = std::max(1, columns);
		auto fits = [&](const glm::vec2& origin)
		{
			if (room && !room(origin)) return false;
			if (!free) return true;
			if (!free(origin + glm::vec2(-spacing, 0.0f))) return false;   // (its store, beside the first plot: Tribe::MarkField)
			for (int i = 0; i < std::max(0, plots); ++i)
				if (!free(origin + glm::vec2(static_cast<float>(i % c), static_cast<float>(i / c)) * spacing)) return false;
			return true;
		};
		if (fits(wanted)) return wanted;
		for (int ring = 1; ring <= rings; ++ring)
			for (int k = 0; k < 12; ++k)
			{
				const float a = static_cast<float>(k) * 0.5236f;
				const glm::vec2 p = wanted + glm::vec2(std::cos(a), std::sin(a)) * (spacing * static_cast<float>(ring));
				if (fits(p)) return p;
			}
		return std::nullopt;
	}

	std::optional<glm::vec2> PlaceSite(const SitePlacement& s)
	{
		const std::optional<SiteSpot> spot = PlaceSiteTurned(s);
		return spot ? std::optional<glm::vec2>(spot->Pos) : std::nullopt;
	}

	namespace
	{
		std::optional<SiteSpot> PlaceSiteTurnedIn(const SitePlacement& placement);
	}

	std::optional<SiteSpot> PlaceSiteTurned(const SitePlacement& placement)
	{
		if (placement.PlazaRadius <= 0.0f) return PlaceSiteTurnedIn(placement);
		if (std::optional<SiteSpot> spot = PlaceSiteTurnedIn(placement)) return spot;
		SitePlacement open = placement;   // nothing fits outside the plaza: it gives way (a preference, never a veto on building)
		open.PlazaRadius = 0.0f;
		return PlaceSiteTurnedIn(open);
	}

	namespace
	{
	std::optional<SiteSpot> PlaceSiteTurnedIn(const SitePlacement& placement)
	{
		const float start = 0.6f + 1.1f * static_cast<float>(placement.Others.size());
		SitePlacement s = placement;   // (its Yaw is the spot's: towards the centre with FaceCentre)
		// a spot's own dice (VillageGrammar::Jitter, Skew): a hash of where it is, the same on every platform
		const auto dice = [](const glm::vec2& p, uint32_t salt)
		{
			uint32_t h = static_cast<uint32_t>(static_cast<int32_t>(std::floor(p.x * 8.0f))) * 73856093u ^ static_cast<uint32_t>(static_cast<int32_t>(std::floor(p.y * 8.0f))) * 19349663u ^ salt * 83492791u;
			h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
			return static_cast<float>(h % 10007u) / 10006.0f;   // 0..1
		};
		const auto moved = [&](glm::vec2 p)
		{
			if (placement.Snap) p = placement.Snap(p);
			if (placement.Jitter <= 0.0f) return p;
			return p + placement.Jitter * glm::vec2(2.0f * dice(p, 1u) - 1.0f, 2.0f * dice(p, 2u) - 1.0f);
		};
		const auto yawAt = [&](const glm::vec2& p)
		{
			if (!placement.FaceCentre) return placement.Yaw;
			float yaw = FaceYaw(p, placement.FaceTarget ? placement.FaceTarget(p) : placement.Centre);
			if (placement.Skew > 0.0f && dice(p, 3u) < placement.Skew) yaw += dice(p, 4u) < 0.5f ? -15.0f : 15.0f;
			if (yaw > 180.0f) yaw -= 360.0f;
			if (yaw <= -180.0f) yaw += 360.0f;
			return yaw;
		};
		auto fits = [&](const glm::vec2& p) { s.Yaw = yawAt(p); return SiteFits(s, p).empty(); };
		if (s.Prefer)
		{
			std::optional<SiteSpot> best;
			float top = -1e30f;
			for (int ring = 0; ring < std::max(1, s.Rings); ++ring)
				for (int k = 0; k < 24; ++k)
				{
					const float a = start + static_cast<float>(k) * 0.2618f;
					const glm::vec2 p = moved(s.Camp + glm::vec2(std::cos(a), std::sin(a)) * (s.SiteRadius + 3.0f * static_cast<float>(ring)));
					if (!fits(p)) continue;
					if (const float v = s.Prefer(p); v > top) { top = v; best = SiteSpot{ p, s.Yaw }; }
				}
			return best;
		}
		for (int ring = 0; ring < 5; ++ring)
			for (int k = 0; k < 12; ++k)
			{
				const float a = start + static_cast<float>(k) * 0.5236f;
				const glm::vec2 p = s.Camp + glm::vec2(std::cos(a), std::sin(a)) * (s.SiteRadius + 3.0f * static_cast<float>(ring));
				if (fits(p)) return SiteSpot{ p, s.Yaw };
			}
		return std::nullopt;
	}
	}
}
