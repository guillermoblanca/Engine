#include "GB/Game/Production.h"
#include "GB/Game/ClanCooking.h"
#include "GB/Game/Economy.h"
#include "GB/Game/FoodStock.h"
#include "GB/Game/TribeTypes.h"
#include "GB/Gameplay/GameplayTag.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	std::vector<const Recipe*> RecipesFor(const RecipeBook& recipes, const std::string& item)
	{
		std::vector<const Recipe*> out;
		for (const std::string& id : recipes.Ids())   // (Ids is in id order)
			if (const Recipe* r = recipes.Find(id); r && r->Output == item) out.push_back(r);
		return out;
	}

	namespace
	{
		struct Planner
		{
			const RecipeBook& Recipes;
			const ProductionQuery& Query;
			std::map<std::string, int> Avail;
			ProductionPlan Plan;

			bool Known(const Recipe& r) const { return !Query.Known || Query.Known(r); }
			bool HasStation(const std::string& s) const { return s.empty() || !Query.Station || Query.Station(s); }

			void Blocked(const std::string& text)
			{
				if (std::find(Plan.Blocked.begin(), Plan.Blocked.end(), text) == Plan.Blocked.end()) Plan.Blocked.push_back(text);
			}

			// Wants `units` of `item` at `depth`: sets aside what is at hand, then makes the rest (and wants its inputs one level deeper).
			void Want(const std::string& item, int units, int depth, const std::string& why, bool emit = true)
			{
				int& have = Avail[item];
				const int take = std::min(have, units);
				have -= take;
				units -= take;
				if (units <= 0) return;
				const std::vector<const Recipe*> makers = RecipesFor(Recipes, item);
				if (makers.empty()) { Plan.Raw[item] += units; return; }   // nothing makes it: it is gathered
				const Recipe* use = nullptr;
				const Recipe* unknown = nullptr;
				std::string station;
				const Recipe* forbidden = nullptr;   // TL4 (prototype): the player forbids it at every building of its station
				for (const Recipe* r : makers)
				{
					if (!HasStation(r->Station)) { if (station.empty()) station = r->Station; continue; }
					if (Query.Allowed && !Query.Allowed(*r)) { if (!forbidden) forbidden = r; continue; }
					if (!Known(*r)) { if (!unknown) unknown = r; continue; }
					use = r;
					break;
				}
				if (!use)
				{
					if (unknown)
					{
						Blocked(item + ": does not know how to make it (" + unknown->Id + ")");
						// to try it (E5) the clan needs one batch of its inputs at hand
						if (Query.Experiment && depth < Query.Depth && (!Query.Learnable || Query.Learnable(*unknown)))
							for (const auto& [input, n] : unknown->Inputs) Want(input, n, depth + 1, input + " to try " + unknown->Id);
					}
					else if (forbidden) Blocked(item + ": the player forbids " + forbidden->Id);
					else Blocked(item + ": no " + station + " to make it at");
					return;
				}
				const int per = std::max(1, use->OutputCount);
				const int batches = std::clamp((units + per - 1) / per, 1, std::max(1, Query.MaxBatches));
				// ready: one batch of every input is at hand now (before this step's inputs are set aside below)
				bool ready = true;
				for (const auto& [input, n] : use->Inputs) ready = ready && Avail[input] >= n;
				auto step = std::find_if(Plan.Steps.begin(), Plan.Steps.end(), [&](const ProductionStep& s) { return s.Recipe == use->Id; });
				if (!emit) {}   // (made by someone else: only its inputs below)
				else if (step == Plan.Steps.end())
					Plan.Steps.push_back({ use->Id, use->Output, batches, depth, ready, why });
				else
				{
					step->Batches = std::min(std::max(1, Query.MaxBatches), step->Batches + batches);
					step->Ready = step->Ready || ready;
					step->Depth = std::min(step->Depth, depth);
				}
				if (depth >= Query.Depth) return;   // deep enough: what its inputs need is not planned
				for (const auto& [input, n] : use->Inputs) Want(input, n * batches, depth + 1, input + " for " + use->Id + " (" + why + ")");
			}
		};
	}

	ProductionPlan PlanProduction(const std::vector<ProductionWant>& wants, const std::map<std::string, int>& stock, const RecipeBook& recipes, const ProductionQuery& query)
	{
		Planner p{ recipes, query, stock, {} };
		for (const ProductionWant& w : wants)
			if (!w.Item.empty() && w.Units > 0) p.Want(w.Item, w.Units, 0, w.Why, w.Make);
		return std::move(p.Plan);
	}

	const Recipe* BestToolRecipe(const RecipeBook& recipes, const ItemLibrary& items, const std::string& tag, int above, const ToolRecipeQuery& query, bool& known)
	{
		auto tagged = [&](const ItemDef& d) { return !tag.empty() && std::any_of(d.Tags.begin(), d.Tags.end(), [&](const std::string& t) { return GameplayTag::TagMatches(tag, t); }); };
		auto ready = [&](const Recipe& r) { return query.Have && std::all_of(r.Inputs.begin(), r.Inputs.end(), [&](const auto& in) { return query.Have(in.first) >= in.second; }); };
		const Recipe* best = nullptr;
		const ItemDef* bestDef = nullptr;
		bool bestReady = false;
		known = false;
		for (int pass = 0; pass < 2 && !best; ++pass)
			for (const std::string& id : recipes.Ids())
			{
				const Recipe* r = recipes.Find(id);
				const ItemDef* d = r ? items.Find(r->Output) : nullptr;
				if (!d || !tagged(*d) || d->Power <= above || (query.Station && !query.Station(r->Station))) continue;
				if (pass == 0 && query.Known && !query.Known(*r)) continue;
				const bool isReady = pass == 0 && ready(*r);   // (P-F10: only among the known; a recipe to try stays the best one)
				if (!best || (isReady && !bestReady) || (isReady == bestReady && (d->Power > bestDef->Power || (d->Power == bestDef->Power && d->Speed > bestDef->Speed))))
				{
					best = r;
					bestDef = d;
					bestReady = isReady;
				}
			}
		known = best && (!query.Known || query.Known(*best));
		return best;
	}

	std::string PlanReport(const ProductionPlan& plan)
	{
		std::string s;
		for (const ProductionStep& st : plan.Steps)
			s += std::string(static_cast<size_t>(st.Depth) * 2, ' ') + "make " + st.Output + " x" + std::to_string(st.Batches) + " (" + st.Recipe + (st.Ready ? ", ready" : ", waiting for inputs") + "): " + st.Why + "\n";
		if (!plan.Raw.empty())
		{
			s += "to gather:";
			for (const auto& [item, n] : plan.Raw) s += " " + item + " " + std::to_string(n);
			s += "\n";
		}
		for (const std::string& b : plan.Blocked) s += "blocked: " + b + "\n";
		if (s.empty()) s = "nothing to make\n";
		return s;
	}

	namespace
	{
		bool Tagged(const ItemDef& d, const std::string& tag)   // (as TribeEconomy.cpp's)
		{
			if (tag.empty()) return false;
			for (const std::string& t : d.Tags) if (GameplayTag::TagMatches(tag, t)) return true;
			return false;
		}

		// T358, T300: what ClanCooking reads of a clan, as TribeEconomy.cpp CookingQuery builds it with the clan's knowledge as `Known`: its items
		// and recipes, what is food, the diet (nutrition and group) and its stations
		ClanCooking::Query CookingQuery(const ProductionInput& in)
		{
			const TribeConfig& Config = *in.Config;
			ClanCooking::Query q;
			q.Items = in.Items;
			q.Recipes = in.Recipes;
			q.IsFood = in.IsFood;
			q.Nutrition = in.Nutrition;
			q.Group = [config = in.Config](const std::string& item)
			{
				const TribeConfig& Config = *config;
				if (!Config.Social.On) return std::string();
				const auto f = Config.Social.Diet.Foods.find(item);
				return f != Config.Social.Diet.Foods.end() ? f->second.Group : std::string();
			};
			q.Known = in.Known;
			q.Station = in.Station;
			q.MaxBatches = Config.Econ.Production.MaxBatches;
			return q;
		}
	}

	// ------------------------------------------------------------------ what the clan wants made (T10 K10: the body of Tribe::Wants)

	std::vector<ProductionWant> ProductionWants(const ProductionInput& in)
	{
		std::vector<ProductionWant> out;
		if (!in.Items || !in.Recipes) return out;
		const TribeConfig& Config = *in.Config;
		const ProductionRules& p = Config.Econ.Production;
		const std::vector<std::string> ids = in.Recipes->Ids();
		// The recipe of a tool whose output carries `tag`: known first (P-F10: one with its inputs in the store or the bags before a better one
		// without), else one to try (E5). GB/Game/Production.h BestToolRecipe.
		std::map<std::string, int> atHand;   // (counted once per plan: the upgrade asks once per member)
		const ToolRecipeQuery toolQuery{ [&](const Recipe& r) { return in.Known(r); }, [&](const std::string& s) { return in.Station(s); }, [&](const std::string& item)
		{
			auto [it, fresh] = atHand.try_emplace(item, 0);
			if (fresh) { it->second = in.Stored(item); for (const ProductionMember& m : in.Members) if (!m.Dead && m.Bag) it->second += m.Bag->Count(item); }
			return it->second;
		} };
		auto bestMaking = [&](const std::string& tag, int above, bool& known) { return BestToolRecipe(*in.Recipes, *in.Items, tag, above, toolQuery, known); };

		if (!in.AskedOnly)   // T464: the player's clan of the colony makes no tool, basket nor hoe of its own (ColonyAutonomy.h)
		{
			// 1) the tool of a trade a member lacks: the member makes it itself ("craft" job), but what it is made of is planned here
			std::map<std::string, int> lacking;
			for (const ProductionMember& m : in.Members)
			{
				if (m.Dead || !m.Bag) continue;
				const auto role = Config.Roles.find(m.Role);
				if (role == Config.Roles.end() || role->second.Tool.empty()) continue;
				if (m.Bag->CountTagged(*in.Items, role->second.ToolTag) == 0) ++lacking[role->second.Tool];
			}
			for (const auto& [tool, n] : lacking) out.push_back({ tool, n, std::to_string(n) + " of the clan lack a " + tool, false });

			// 2) a better tool of a member's trade, once the clan knows how to make one (a flint axe for a woodcutter with a stone one)
			if (p.Upgrade)
			{
				std::map<std::string, int> better;
				for (const ProductionMember& m : in.Members)
				{
					if (m.Dead || !m.Bag) continue;
					const auto role = Config.Roles.find(m.Role);
					if (role == Config.Roles.end() || role->second.ToolTag.empty()) continue;
					const ItemDef* mine = m.Bag->BestTool(*in.Items, role->second.ToolTag);
					if (!mine) continue;   // (it lacks one: that is 1)
					bool known = false;
					if (const Recipe* r = bestMaking(role->second.ToolTag, mine->Power, known); r && known) ++better[r->Output];
				}
				for (const auto& [tool, n] : better) out.push_back({ tool, n, std::to_string(n) + " of the clan could use a " + tool });
			}

			// 3) a container (a basket) for each member that carries none: more is carried per trip (E11)
			if (p.ContainersPerMember > 0.0f)
			{
				int without = 0;
				for (const ProductionMember& m : in.Members) if (!m.Dead && m.Bag && !m.Bag->BestContainer(*in.Items)) ++without;
				const ItemDef* best = nullptr;
				const Recipe* recipe = nullptr;
				// an input the clan can come by: in the store, from a node, or made where it can make it (leather wants a tannery: without one, the basket)
				auto obtainable = [&](const std::string& item, int pass)
				{
					if (in.Store->Count(item) > 0) return true;
					for (const auto& [kind, node] : *in.Nodes) if (node.Item == item) return true;
					for (const std::string& rid : ids)
						if (const Recipe* q = in.Recipes->Find(rid); q && q->Output == item && in.Station(q->Station) && (pass == 1 || in.Known(*q))) return true;
					return false;
				};
				for (int pass = 0; pass < 2 && !best; ++pass)
					for (const std::string& id : ids)
					{
						const Recipe* r = in.Recipes->Find(id);
						const ItemDef* d = r ? in.Items->Find(r->Output) : nullptr;
						if (!d || !Tagged(*d, "Item.Container") || !in.Station(r->Station) || (pass == 0 && !in.Known(*r))) continue;
						if (!std::all_of(r->Inputs.begin(), r->Inputs.end(), [&](const auto& in) { return obtainable(in.first, pass); })) continue;
						if (!best || d->BagSlots > best->BagSlots) { best = d; recipe = r; }
					}
				const int units = static_cast<int>(std::ceil(static_cast<float>(without) * p.ContainersPerMember - 1e-4f));
				if (best && recipe && units > 0) out.push_back({ best->Id, units, std::to_string(without) + " of the clan carry no container" });
			}

			// 4) the farm tool (a hoe) once there is a field to till, or the clan could mark one out (it knows how and has seeds)
			const FarmRules& farm = Config.Econ.Farming;
			if (!farm.ToolTag.empty())
			{
				bool farming = in.Fields > 0;
				if (!farming && in.Fields < in.FieldsWanted)
				{
					bool seeds = false, can = false;
					for (const auto& [id, crop] : Config.Econ.Crops) seeds = seeds || in.Stored(crop.Seed) > 0;
					for (const ProductionMember& m : in.Members) can = can || (!m.Dead && m.Bag && m.CanFarm);
					farming = seeds && can;
				}
				if (farming)
				{
					int hoes = in.Store->CountTagged(*in.Items, farm.ToolTag);
					for (const ProductionMember& m : in.Members) if (!m.Dead && m.Bag) hoes += m.Bag->CountTagged(*in.Items, farm.ToolTag);
					bool known = false;
					if (const Recipe* r = bestMaking(farm.ToolTag, -1, known); r && hoes == 0) out.push_back({ r->Output, 1, "the field needs a " + r->Output });
				}
			}
		}

		// 5) what others ask for (a building site's materials, H8)
		for (const auto& [source, items] : *in.Demand)
			for (const auto& [item, n] : items) out.push_back({ item, n, source + " needs " + std::to_string(n) + " " + item });

		in.Asked(out);   // T307: the stock goals of the player (StockGoals.h); TL4: the count and forever orders of the workshops (Workshops.h)

		// 6) the intermediates the store keeps (cordage: so that what needs it can be made, or tried, at once; T464: not the player's clan of the colony)
		for (const auto& [item, n] : p.Stock)
			if (n > 0 && !in.AskedOnly) out.push_back({ item, n, "the store keeps " + std::to_string(n) + " " + item });

		// 7) preserving (E6): perishable food above PreserveAbove x its stock target is turned into something that keeps longer, when a known recipe
		// and its station allow (berries -> dried berries at the drying rack); of several, the one whose output keeps longest (meat: smoked before
		// cooked). T358 (N1): only by a recipe none of whose other perishable inputs outlives its output (ClanCooking::Keeps: two lentils were spent
		// to save one leaf, and two thirds of that pottage went off), and with PreserveDays only up to that many days of what the clan eats of the
		// output's group, with the winter stock on top in the season before the lean one (thousands of dried berries filled the jars in spring)
		if (p.PreserveAbove > 0.0f)
		{
			const ClanCooking::Query cooking = CookingQuery(in);
			int alive = 0;
			for (const ProductionMember& m : in.Members) if (!m.Dead) ++alive;
			std::vector<std::string> foods;
			for (const ItemSlot& s : in.Store->Stacks()) if (std::find(foods.begin(), foods.end(), s.Id) == foods.end()) foods.push_back(s.Id);
			std::sort(foods.begin(), foods.end());
			for (const std::string& food : foods)
			{
				const ItemDef* d = in.Items->Find(food);
				if (!d || !d->Perishable() || !in.IsFood(food)) continue;
				const int surplus = in.Store->Count(food) - static_cast<int>(std::ceil(p.PreserveAbove * in.StockWanted(food)));
				if (surplus <= 0) continue;
				const Recipe* best = nullptr;
				float bestLife = 0.0f;
				for (const std::string& id : ids)
				{
					const Recipe* r = in.Recipes->Find(id);
					const ItemDef* out_ = r ? in.Items->Find(r->Output) : nullptr;
					if (!out_ || !ClanCooking::Keeps(cooking, *r, food) || !in.Known(*r) || !in.Station(r->Station)) continue;
					const float life = ClanCooking::Life(*out_);   // (what never goes off keeps longest)
					if (!best || life > bestLife) { best = r; bestLife = life; }
				}
				if (!best) continue;
				const int per = std::max(1, best->OutputCount);
				// (a store full of what keeps: no more of it; 2000 dried berries in twelve days filled every slot). The same test the maker makes (a
				// batch past the cap is not made): with "below the cap" a store at 79 of 80 planned a batch the maker refused, 2800 times in 12 days
				const int room = (in.StoreCap(best->Output) - in.Store->Count(best->Output)) / per;
				int batches = std::min(surplus / std::max(1, best->Inputs.at(food)), room);
				if (p.PreserveDays > 0.0f && batches >= 1)
				{
					// what the clan eats of the group a day: its plain meals over the diet's groups (a varied diet eats from Varied of them)
					const ItemDef& kept = *in.Items->Find(best->Output);
					const std::string group = cooking.Group(best->Output);
					const float share = group.empty() ? 1.0f : 1.0f / static_cast<float>(std::max(1, Config.Social.Diet.Varied));
					const float days = p.PreserveDays + WinterStockDays(Config.Econ, Config.Seasons, in.Now, kept, Config.Econ.Main().SpoilRate * in.StoreKeep());
					const float wanted = days * FoodStock::PerDay(Config.Needs) * static_cast<float>(alive) * share;
					// what the clan already keeps of it: the food of that group (or that food) that keeps as long, in the store and the pantries
					float held = 0.0f;
					auto count = [&](const Inventory& inv)
					{
						for (const ItemSlot& s : inv.Stacks())
						{
							const ItemDef* k = in.Items->Find(s.Id);
							if (!k || !in.IsFood(s.Id) || ClanCooking::Life(*k) < ClanCooking::Life(kept)) continue;
							if (group.empty() ? s.Id == best->Output : cooking.Group(s.Id) == group) held += static_cast<float>(s.Count) * in.Meals(s.Id);
						}
					};
					count(*in.Store);
					for (const auto& [house, pantry] : *in.Pantries) count(pantry);
					const float each = std::max(1e-3f, in.Meals(best->Output));
					const int units = static_cast<int>(std::ceil((wanted - held) / each - 1e-4f));
					batches = units > 0 ? std::min(batches, (units + per - 1) / per) : 0;
				}
				if (batches >= 1)
					out.push_back({ best->Output, in.Store->Count(best->Output) + batches * per, "keeps " + std::to_string(surplus) + " " + food + " from spoiling" });
			}
		}
		return out;
	}

	ProductionPlan PlanProductionNow(const ProductionInput& in)
	{
		if (!in.Items || !in.Recipes) return {};
		const TribeConfig& Config = *in.Config;
		std::map<std::string, int> stock;
		for (const ItemSlot& s : in.Store->Stacks()) stock[s.Id] += s.Count;
		in.Unreserve(stock);   // TL2: what the workshops' inputs reserve is not there for the plan
		const ProductionRules& p = Config.Econ.Production;
		ProductionQuery q;
		q.Depth = p.Depth;
		q.Experiment = p.Experiment;
		q.MaxBatches = p.MaxBatches;
		q.Known = in.Known;
		q.Learnable = in.Learnable;
		q.Station = in.Station;
		q.Allowed = in.Allowed;   // TL4 (prototype: RecipeChoices.h; nullptr while the player forbids nothing)
		std::vector<ProductionWant> wants = ProductionWants(in);
		const std::vector<ProductionStep> cooked = in.Cook(wants);   // T300 (TL4: not a forbidden one)
		ProductionPlan plan = PlanProduction(wants, stock, *in.Recipes, q);
		for (const ProductionStep& c : cooked)   // (the planner may have the same recipe for a want of its own: the larger of the two)
		{
			const auto st = std::find_if(plan.Steps.begin(), plan.Steps.end(), [&](const ProductionStep& x) { return x.Recipe == c.Recipe; });
			if (st == plan.Steps.end()) plan.Steps.push_back(c);
			else { st->Batches = std::max(st->Batches, c.Batches); st->Ready = true; }
		}
		return plan;
	}
}
