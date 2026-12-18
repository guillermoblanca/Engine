// H7 · roles and the work of the clan (E3 aptitudes by practice, E8 job board): see ClanWork.h. Deterministic like the rest: maps in id order,
// ties to the first, no randomness.
// T10 K11: the bodies are the tribe's of before (TribeWork.cpp), moved as they were; only the reads of the tribe go through the context (ctx.X
// for its core, ctx.Do.X and ctx.WorkDo->X for its methods). The score of a job for a member stays in the tribe (Tribe::JobScore) and comes in as `score`.
#include "GB/Game/ClanWork.h"
#include "GB/AI/Memory.h"
#include "GB/AI/Needs.h"
#include "GB/AI/Utility.h"
#include "GB/Game/ClanCampfire.h"
#include "GB/Game/ClanLogistics.h"
#include "GB/Game/ColonyAutonomy.h"
#include "GB/Game/ColonyDesignations.h"
#include "GB/Game/ColonyObey.h"
#include "GB/Game/StockKeeper.h"
#include "GB/Game/Felling.h"
#include "GB/Game/Quarrying.h"
#include "GB/Game/Households.h"
#include "GB/Game/Production.h"
#include "GB/Game/Skills.h"
#include "GB/Game/Society.h"
#include "GB/Game/TribeBias.h"
#include "GB/Game/WorkPriorities.h"
#include "GB/Gameplay/Items.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

namespace GB
{
	namespace
	{
		// Wood and what is under it burns (the same rule as Stoke and Tribe.cpp's IsFuel).
		bool IsFuel(const ItemDef& d)
		{
			return std::any_of(d.Tags.begin(), d.Tags.end(), [](const std::string& t) { return t == "Item.Resource.Wood" || t.rfind("Item.Resource.Wood.", 0) == 0; });
		}

		bool HasFuel(const ItemLibrary& items, const Inventory& inv)
		{
			for (const ItemSlot& s : inv.Stacks())
				if (const ItemDef* d = items.Find(s.Id); d && s.Count > 0 && IsFuel(*d)) return true;
			return false;
		}
	}

	// ------------------------------------------------------------------ the clocks (Tribe::Update, step 13 and 14)
	void ClanWork::Step(TribeContext& ctx, float dt, const ProductionPlan& plan, const TribeBias& bias)
	{
		// H7: the clan posts what it needs on the job board, and now and then reviews who does which trade
		m_BoardTimer += dt;
		if (m_BoardTimer >= ctx.Config.Work.Jobs.Every) { m_BoardTimer = 0.0f; PostJobs(ctx, plan); }
		m_ReviewTimer += dt;
		if (m_ReviewTimer >= ctx.Config.Work.Roles.Review) { m_ReviewTimer = 0.0f; ReviewRoles(ctx, bias); }
	}

	// ------------------------------------------------------------------ the trades
	std::vector<std::string> ClanWork::PlanRoles(const TribeContext& ctx, int count, bool current) const
	{
		std::vector<std::string> out;
		std::vector<std::string> names;
		for (const auto& [name, r] : ctx.Config.Roles) if (!r.Fixed) names.push_back(name);
		if (names.empty() || count <= 0) return out;
		const size_t members = static_cast<size_t>(count);

		// What each role is the best at: every item the nodes give is wanted (its stock target for a clan of this size) and that want goes to the roles
		// with the highest weight for one of its nodes (split when they tie). With `current`, an item the store already has is wanted less (a quarter
		// of its target stays: the clan always needs some of everything), and one it has more than enough of less still, down to a tenth of that
		// quarter at twice its target: a surplus frees hands (a clan of 20 kept 15 foragers while 844 fibre piled up).
		std::map<std::string, std::vector<std::string>> kindsOf;
		for (const auto& [kind, def] : ctx.Defs) kindsOf[def.Item].push_back(kind);
		std::map<std::string, float> demand;
		for (const auto& [item, kinds] : kindsOf)
		{
			float want = ctx.WorkDo->StockFor(item, members);
			if (current) want = TradeTarget(ctx.Logistics.State().Trade, item, want);   // step 4: what it trades shifts its hands
			if (current)
			{
				float have = static_cast<float>(ctx.Store.Count(item));
				for (const TribeMember& m : ctx.Members) if (!m.Dead && m.Body) have += static_cast<float>(m.Body->Bag().Count(item));
				const float ratio = have / std::max(want, 1e-3f);
				want *= ratio < 1.0f ? 0.25f + 0.75f * (1.0f - ratio) : 0.25f * std::clamp(2.0f - ratio, 0.1f, 1.0f);
			}
			float best = 0.0f;
			std::vector<std::string> who;
			for (const std::string& role : names)
			{
				float w = 0.0f;
				for (const std::string& kind : kinds) w = std::max(w, ctx.WorkDo->RoleWeight(role, kind));
				if (w > best + 1e-6f) { best = w; who.assign(1, role); }
				else if (w > 0.0f && std::fabs(w - best) <= 1e-6f) who.push_back(role);
			}
			for (const std::string& role : who) demand[role] += want / static_cast<float>(who.size());
		}
		{
			// the campfire is kept by the roles that like it most
			float best = 0.0f;
			std::vector<std::string> who;
			for (const std::string& role : names)
			{
				const float w = ctx.WorkDo->RoleWeight(role, "fire");
				if (w > best + 1e-6f) { best = w; who.assign(1, role); }
				else if (w > 0.0f && std::fabs(w - best) <= 1e-6f) who.push_back(role);
			}
			for (const std::string& role : who) demand[role] += ctx.Config.Work.Roles.FireDemand / static_cast<float>(who.size());
		}
		// N3: what is to be made, built and farmed now goes to the trades that like that work most (a crafter, a builder, a farmer): never at the
		// founding (`current` false), so a new clan gathers first
		if (current)
		{
			float craft = 0.0f, build = 0.0f, farm = 0.0f;
			for (const Job* j : m_Board.Ordered())
			{
				if (j->Kind == "make") craft += 2.0f * j->Amount;
				else if (j->Kind == "farm") farm += 1.5f * j->Amount;
			}
			for (const TribePlaced& p : ctx.Do.Placements())
				if (!p.State.Done)
				{
					build += 4.0f;
					for (const auto& [item, n] : p.State.Missing) build += static_cast<float>(n);
				}
			// a clan that lives well specialises more (RoleRules::Specialise)
			const float special = 1.0f + ctx.Config.Work.Roles.Specialise * std::clamp(2.0f * ((ctx.Homes ? ctx.Homes->QualityOfLife(ctx) : 0.0f) - 0.5f), 0.0f, 1.0f);
			craft *= special;
			build *= special;
			farm *= special;
			for (const auto& [activity, want] : { std::pair<const char*, float>{ "craft", craft }, { "build", build }, { "farm", farm } })
			{
				if (want <= 0.0f) continue;
				float best = 0.0f;
				std::vector<std::string> who;
				for (const std::string& role : names)
				{
					const float w = ctx.WorkDo->RoleWeight(role, activity);
					if (w > best + 1e-6f) { best = w; who.assign(1, role); }
					else if (w > 0.0f && std::fabs(w - best) <= 1e-6f) who.push_back(role);
				}
				if (best < 0.9f) continue;   // (only a trade made for it: the gatherers like building a little, and keep gathering)
				for (const std::string& role : who) demand[role] += want / static_cast<float>(who.size());
			}
		}

		// Shared out one member at a time: each goes to the role with the most demand per member already in it (ties: the first by name).
		std::map<std::string, int> taken;
		for (size_t i = 0; i < members; ++i)
		{
			std::string pick;
			float value = -1.0f;
			for (const std::string& role : names)
			{
				const float v = demand[role] / static_cast<float>(1 + taken[role]);
				if (v > value + 1e-6f) { value = v; pick = role; }
			}
			if (value <= 0.0f) pick = names[i % names.size()];   // nothing to gather at all: round the roles
			++taken[pick];
			out.push_back(pick);
		}
		// The hands every clan keeps in a trade (TribeRole::Min, by name): a trade short of them takes the last member given to the trade with the
		// most hands above its own minimum (a clan of three whose stores were full of wood had no woodcutter left: no axe, no wood, no fire)
		for (const std::string& role : names)
			while (taken[role] < ctx.Config.Roles.at(role).Min)
			{
				std::string from;
				int spare = 0;
				for (const std::string& other : names)
					if (other != role && taken[other] - ctx.Config.Roles.at(other).Min > spare) { spare = taken[other] - ctx.Config.Roles.at(other).Min; from = other; }
				if (from.empty()) break;   // (fewer members than the minimums ask for)
				*std::find(out.rbegin(), out.rend(), from) = role;
				--taken[from];
				++taken[role];
			}
		return out;
	}

	// Now and then the clan looks at who does what: if a trade has fewer hands than the needs ask for, one member of a trade with too many takes it
	// (the one best at it, its skill in its own trade counting against the move); else a member far better at another trade than at its own
	// takes that one. At most one change per review, a clan below MinClan does not specialise, and nobody takes a trade whose tool it cannot get.
	bool ClanWork::ReviewRoles(TribeContext& ctx, const TribeBias& bias)
	{
		const RoleRules& rules = ctx.Config.Work.Roles;
		std::vector<TribeMember*> flexible;
		int alive = 0;
		for (TribeMember& m : ctx.Members)
		{
			if (m.Dead || !m.Body) continue;
			++alive;
			const auto role = ctx.Config.Roles.find(m.Role);
			if ((role == ctx.Config.Roles.end() || !role->second.Fixed) && !ctx.People.IsChild(ctx.Config.Society, m.Name) && !m.Player) flexible.push_back(&m);   // (a child keeps its child's trade, H9; a player chooses its own, H15)
		}
		if (alive < rules.MinClan || flexible.empty()) return false;

		std::map<std::string, int> ideal, actual;
		for (const std::string& r : PlanRoles(ctx, static_cast<int>(flexible.size()), true)) ++ideal[r];
		for (const TribeMember* m : flexible) ++actual[m->Role];
		auto skillOf = [&](const TribeMember& m, const std::string& role)
		{
			const auto r = ctx.Config.Roles.find(role);
			return (r == ctx.Config.Roles.end() || r->second.Skill.empty() ? 0.0f : SkillLevel(m.Skills, r->second.Skill)) + bias.CallingSkill(m.Name, role);   // (T239: a calling's points)
		};
		auto canTake = [&](const TribeMember& m, const std::string& role)
		{
			const auto r = ctx.Config.Roles.find(role);
			if (r == ctx.Config.Roles.end() || r->second.Fixed) return false;
			const TribeRole& t = r->second;
			return t.Tool.empty() || m.Body->Bag().CountTagged(*ctx.World.Items, t.ToolTag) > 0 || (ctx.Knowledge.CanMake(m.Name, t.Tool) && ctx.World.Recipes->WhyNot(*ctx.World.Items, ctx.Store, t.Tool, ctx.WorkDo->CraftStation(t.Tool)).empty());   // (H11: and it knows how)
		};
		auto change = [&](TribeMember& m, const std::string& role, const std::string& why)
		{
			ctx.Do.Say(m, "takes up the trade of " + role + " (" + why + ")");
			m.Role = role;
		};

		// T239: a calling goes first (the oldest one), with the review's gates: its tool, and the last hands of an essential trade stay (TribeBias.h)
		if (TribeMember* called = bias.Callings.empty() || !ColonyAutonomy::OwnTrades(ctx) ? nullptr : PickCalling(bias, flexible, [&](const TribeMember& m, const std::string& role)
			{ const auto own = ctx.Config.Roles.find(m.Role); return canTake(m, role) && actual[m.Role] > (own == ctx.Config.Roles.end() ? 0 : own->second.Min); })) { change(*called, bias.Callings.at(called->Name).Role, "a calling: it dreamt of it"); return true; }

		// N3: a young member takes up its household's trade, from its mother (else its father), with a part of what the parent knows of it
		for (TribeMember* m : flexible)
		{
			if (m_Apprentices.count(m->Name)) continue;
			m_Apprentices.insert(m->Name);
			const Person* p = ctx.People.Find(m->Name);
			if (!p || p->Generation == 0) continue;   // (the founders came with their trades)
			const TribeMember* parent = nullptr;
			for (const std::string& who : { p->Mother, p->Father })
				if (const TribeMember* o = who.empty() ? nullptr : ctx.Do.FindMember(who); !parent && o && !o->Dead && !ctx.People.IsChild(ctx.Config.Society, o->Name) && ctx.Config.Roles.count(o->Role) && !ctx.Config.Roles.at(o->Role).Fixed) parent = o;
			if (!parent || parent->Role == m->Role || !canTake(*m, parent->Role)) continue;
			const std::string& family = ctx.Config.Roles.at(parent->Role).Skill;
			if (!family.empty()) m->Skills[family] = std::max(SkillLevel(m->Skills, family), 0.3f * SkillLevel(parent->Skills, family));
			change(*m, parent->Role, "learnt at home from " + parent->Name);
			return true;
		}
		if (!ColonyAutonomy::OwnTrades(ctx)) return false;   // T464: in the player's clan the trade stays a suggestion: only the player changes it (ColonyAutonomy.h)
		// N3: how much of a trade's work lies near a member's house (0..1 over the trades): it leans to the trade its home ground is good for
		auto nearHome = [&](const TribeMember& m)
		{
			std::map<std::string, float> v;
			glm::vec2 home = ctx.Config.Economy.Camp;
			if (const TribeHousehold* h = ctx.Do.HouseholdOf(m.Name); h && !h->Home.empty())
				for (const TribePlaced& p : ctx.Do.Placements()) if (p.Name == h->Home) home = p.Pos;
			for (const auto& [name, e] : ctx.ClanMemory.All())
			{
				const auto def = ctx.Defs.find(e.Kind);
				if (def == ctx.Defs.end() || glm::distance(e.Pos, home) > 60.0f) continue;
				const float amount = static_cast<float>(e.Amount >= 0 ? e.Amount : def->second.Capacity);
				for (const auto& [role, r] : ctx.Config.Roles) if (!r.Fixed) v[role] += ctx.WorkDo->RoleWeight(role, e.Kind) * amount * Falloff(glm::distance(e.Pos, home), 25.0f);
			}
			float top = 0.0f;
			for (const auto& [role, x] : v) top = std::max(top, x);
			if (top > 0.0f) for (auto& [role, x] : v) x /= top;
			return v;
		};

		// 1) a trade short of hands
		std::string shortRole;
		int gap = 0;
		for (const auto& [role, n] : ideal)
			if (n - actual[role] > gap) { gap = n - actual[role]; shortRole = role; }
		if (gap >= 1)
		{
			TribeMember* best = nullptr;
			float value = -1e9f;
			for (TribeMember* m : flexible)
			{
				if (m->Role == shortRole || actual[m->Role] <= ideal[m->Role] || !canTake(*m, shortRole) || HeldByCalling(bias, m->Name, m->Role)) continue;   // (T239: a calling holds it)
				const std::map<std::string, float> near = nearHome(*m);
				auto at = [&](const std::string& role) { const auto it = near.find(role); return it == near.end() ? 0.0f : it->second; };
				const float v = skillOf(*m, shortRole) - rules.Inertia * skillOf(*m, m->Role) + 15.0f * (at(shortRole) - at(m->Role));   // (N3: its home ground's work)
				if (v > value) { value = v; best = m; }
			}
			if (best)
			{
				change(*best, shortRole, "the clan needs more hands there: " + std::to_string(actual[shortRole]) + " of " + std::to_string(ideal[shortRole]));
				return true;
			}
		}

		// 2) a member much better at another trade than at its own
		TribeMember* who = nullptr;
		std::string to;
		float margin = 0.0f;
		auto minOf = [&](const std::string& role) { const auto r = ctx.Config.Roles.find(role); return r == ctx.Config.Roles.end() ? 0 : r->second.Min; };
		for (TribeMember* m : flexible)
		{
			if (actual[m->Role] <= minOf(m->Role) || HeldByCalling(bias, m->Name, m->Role)) continue;   // the last hands of an essential trade stay in it (and a called one, T239)
			const float own = skillOf(*m, m->Role);
			for (const auto& [role, r] : ctx.Config.Roles)
			{
				if (role == m->Role || r.Fixed || r.Skill.empty() || actual[role] >= ideal[role] + 1 || !canTake(*m, role)) continue;
				const float d = skillOf(*m, role) - own;
				if (d >= rules.SkillSwitch && d > margin) { margin = d; who = m; to = role; }
			}
		}
		if (who)
		{
			char why[96];
			std::snprintf(why, sizeof why, "it is %.0f points better at it than at its own", static_cast<double>(margin));
			change(*who, to, why);
			return true;
		}
		return false;
	}

	// ------------------------------------------------------------------ the job board
	// The ordered chain of the clan's posters (TRIBE_REFACTOR.md §2.5, step 13): the order is that of the board's ids, so it does not change.
	void ClanWork::PostJobs(TribeContext& ctx, const ProductionPlan& plan)
	{
		if (!ctx.World.Items || !ctx.World.Recipes) return;
		const JobRules& rules = ctx.Config.Work.Jobs;
		auto priority = [&](const char* kind) { const auto p = rules.Priority.find(kind); return p != rules.Priority.end() ? p->second : 1.0f; };
		int alive = 0;
		std::map<std::string, int> carried;
		for (const TribeMember& m : ctx.Members)
		{
			if (m.Dead || !m.Body) continue;
			++alive;
			for (const ItemSlot& s : m.Body->Bag().Stacks()) carried[s.Id] += s.Count;
		}
		ColonyAutonomy::Seed(ctx);   // T464: the suggested stock goals of the player's clan, once at its founding (ColonyAutonomy.h)
		const bool own = ColonyAutonomy::OwnStock(ctx);   // T464: false in the player's clan of the colony: only what the player asked
		ctx.WorkDo->PlanEconomy();   // H18: the production plan of now (its raw shortages are wanted by the gather jobs below)
		m_Board.Begin();
		if (alive > 0)
		{
			// gather: every item a node gives that the store holds less of than it wants (with the upkeep of the camp and the wood for the campfire)
			std::map<std::string, std::string> kindOf;   // item -> the first node (by id) that gives it: the family of the job
			for (const auto& [kind, def] : ctx.Defs) kindOf.emplace(def.Item, kind);
			std::string fuel;   // the fuel the campfire burns best: it wants FireWood more of it while there is a fire
			int heat = 0;
			for (const auto& [item, kind] : kindOf)
				if (const ItemDef* d = ctx.World.Items->Find(item); d && IsFuel(*d) && (d->Fuel > 0 ? d->Fuel : 2) > heat) { heat = d->Fuel > 0 ? d->Fuel : 2; fuel = item; }
			for (const auto& [item, kind] : kindOf)
			{
				if (ctx.Store.Count(item) >= ctx.Do.StoreCap(item)) continue;
				float wanted = own ? ctx.WorkDo->StockFor(item, ctx.Members.size()) : 0.0f;   // (T464: the player's clan has no stock table of its own)
				std::string extra;
				if (const float traded = own ? TradeTarget(ctx.Logistics.State().Trade, item, wanted) : wanted; traded != wanted)
				{
					extra = traded > wanted ? " (with what the clan trades away)" : " (the rest comes by trade)";
					wanted = traded;
				}
				if (const auto raw = plan.Raw.find(item); raw != plan.Raw.end() && static_cast<float>(ctx.Store.Count(item) + raw->second) > wanted)
				{
					wanted = static_cast<float>(ctx.Store.Count(item) + raw->second);   // H18: what the production chains need of it
					extra = " (with what the clan wants to make)";
				}
				if (const auto u = rules.Upkeep.find(item); own && u != rules.Upkeep.end() && u->second > 0.0f) { wanted += u->second * static_cast<float>(alive); extra = " (with the upkeep of the camp)"; }
				if (own && item == fuel && ctx.Do.HasFire()) { wanted += rules.FireWood; extra += " (and the campfire)"; }
				if (ctx.Do.IsFood(item) && ctx.WorkDo->FoodCeilingReached()) continue;   // T359 (N2): days of food enough: no food gathering (GB/Game/FoodCeiling.h)
				// the pyramid: a clan wants the days of food it lives on in hand, whatever the stock table says of it
				if (own && ctx.Do.IsFood(item))
				{
					const float winter = ctx.World.Items->Find(item) ? WinterStockDays(ctx.Config.Econ, ctx.Config.Seasons, ctx.Do.WorldSeconds(), *ctx.World.Items->Find(item), ctx.Config.Econ.Main().SpoilRate * ctx.WorkDo->StoreKeep()) : 0.0f;   // W1
					const float days = std::min(ctx.WorkDo->FoodUnitsFor(item, rules.SurvivalDays + winter, static_cast<float>(alive)), static_cast<float>(ctx.Do.StoreCap(item)));   // T346: in what it sates
					if (days > wanted) { wanted = days; extra += " (the days of food the clan lives on)"; }
				}
				const float have = static_cast<float>(ctx.Do.Stored(item) + carried[item]);   // (H18: the stockpiles count too)
				if (have >= wanted || wanted <= 0.0f) continue;
				const float need = std::clamp(1.0f - have / wanted, 0.0f, 1.0f);
				const int slots = std::clamp(static_cast<int>(std::ceil((wanted - have) / rules.SlotUnits)), 1, std::max(1, rules.MaxSlots));
				char why[128];
				std::snprintf(why, sizeof why, "the store has %d of %.0f %s", ctx.Store.Count(item), static_cast<double>(wanted), item.c_str());
				m_Board.Post("gather", item, ctx.Do.SkillFamilyOf(kind), wanted - have, priority("gather") * (0.3f + 0.7f * need) * (ctx.Do.IsFood(item) ? 1.0f + rules.SurvivalBoost * FoodShortage(ctx) : 1.0f), slots, why + extra, ctx.Time, rules);
			}
			// craft: the tool of a trade that a member lacks
			std::map<std::string, int> lacking;
			for (const TribeMember& m : ctx.Members)
			{
				if (m.Dead || !m.Body || !own) continue;   // (T464: the player asks for tools: a goal or a workshop's order)
				const auto role = ctx.Config.Roles.find(m.Role);
				if (role == ctx.Config.Roles.end() || role->second.Tool.empty()) continue;
				if (m.Body->Bag().CountTagged(*ctx.World.Items, role->second.ToolTag) == 0) ++lacking[role->second.Tool];
			}
			for (const auto& [tool, n] : lacking)
				m_Board.Post("craft", tool, ctx.Do.SkillFamilyOf("craft"), static_cast<float>(n), priority("craft"), n, std::to_string(n) + " of the clan lack a " + tool, ctx.Time, rules);
			// the campfire: to light once the tools are made and the store can pay for it, to feed when it runs low
			if (!ctx.Do.HasFire() && !ClanCampfire::Def(ctx.World.Buildings) && ctx.WorkDo->ToolsReady() && ctx.Store.Count("wood") >= 4 && ctx.Store.Count("stone") >= 3)
				m_Board.Post("fire", ctx.Config.FireName, ctx.Do.SkillFamilyOf("fire"), 1.0f, priority("fire"), 1, "the tools are ready and the store can pay for the campfire", ctx.Time, rules);
			if (ctx.Do.HasFire() && ctx.WorkDo->FireFuel() <= ctx.Config.StokeBelow)
			{
				bool fuelAt = HasFuel(*ctx.World.Items, ctx.Store);
				for (const TribeMember& m : ctx.Members) fuelAt = fuelAt || (!m.Dead && m.Body && HasFuel(*ctx.World.Items, m.Body->Bag()));
				char why[96];
				std::snprintf(why, sizeof why, "the campfire has %.1f fuel%s", static_cast<double>(ctx.WorkDo->FireFuel()), ctx.WorkDo->FireBurning() ? "" : " and is out");
				if (fuelAt) m_Board.Post("stoke", ctx.Config.FireName, ctx.Do.SkillFamilyOf("stoke"), 1.0f, priority("stoke") * (ctx.WorkDo->FireBurning() ? 1.0f : 1.3f), 1, why, ctx.Time, rules);
			}
			ctx.WorkDo->PostSettlementJobs();   // H8: carry materials to the construction sites and work their phases (Settlement.cpp)
		}
		if (alive > 0) ctx.WorkDo->PostEconomyJobs();   // H18: make, farm and haul (TribeEconomy.cpp)
		ctx.WorkDo->PostExpedition();   // H12: a party forming or out (TribeExplore.cpp)
		if (alive > 0 && own) ctx.WorkDo->PostConflictJobs();   // H14: hunts (TribeConflict.cpp; T464: not the player's clan's own: a goal of meat posts its hunt)
		ctx.Colony.Designations.Post(ctx);   // T270: the nodes the player marked (ColonyDesignations.h)
		ctx.WorkDo->PostStockGoals();   // T307: the hunts of a stock goal (StockGoals.h)
		StockKeeper::Post(ctx);   // T424: the goals a node gives, as the player's work (the colony only: StockKeeper.h)
		(void)Felling::Supply(ctx, ctx.Logistics.FellNext());   // the trees of the world by the camp made nodes when the clan knows too few (Felling.h; UNI-2: here, before the bushes as in B)
		(void)Quarrying::Supply(ctx, ctx.Logistics.QuarryNext());   // D0: the rocks of the world by the camp made nodes when the clan wants stone (Quarrying.h)
		ctx.WorkDo->PostBushes();   // T335: a berry bush moved by the camp when there is none (BushKeeper.h)
		ctx.WorkDo->WithdrawUnknown(m_Board);   // T322: no job of a verb the clan does not know (TechVerbs.h)
		for (const std::string& gone : m_Board.End(ctx.Time, rules)) (void)gone;   // (met needs and lapsed claims: the member chooses again when it next decides)
		ColonyObey::Cut(ctx);   // T420: a mark of the player nobody holds takes the best placed from work of a worse rank (the colony only: ColonyObey.h)
	}

	// Called as the member decides: it keeps its claim unless it can no longer do that work or another job is worth clearly more (JobRules::Switch:
	// hysteresis on top of the chooser's), and with none it takes the best one with room, if it is worth MinScore.
	void ClanWork::ClaimJob(TribeContext& ctx, TribeMember& m, const std::function<float(const Job&)>& score)
	{
		if (ctx.Colony.WorkTable.Active())   // (the player's clan only: the AI clans' claims run as before)
			if (const Job* held = m_Board.ClaimOf(m.Name); held && ColonyObey::Keeps(ctx, m, score(*held))) return;   // T420/T422: the player's work it holds (the colony only)
		if (ctx.Colony.WorkTable.Claim(ctx, m, [&](const Job& j) { return score(j) * SurvivalFactor(ctx, j); })) return;   // T306: the table of priorities, in the colony
		const JobRules& rules = ctx.Config.Work.Jobs;
		const Job* held = m_Board.ClaimOf(m.Name);
		float heldScore = held ? score(*held) * SurvivalFactor(ctx, *held) : 0.0f;
		if (held && heldScore <= 0.0f)
		{
			m_Board.Release(m.Name);
			held = nullptr;
		}
		const Job* best = nullptr;
		float bestScore = 0.0f;
		for (const auto& [id, job] : m_Board.Jobs())
		{
			if (&job == held || !m_Board.HasRoom(job)) continue;
			const float s = score(job) * SurvivalFactor(ctx, job);
			if (s > bestScore) { bestScore = s; best = &job; }
		}
		if (!best || bestScore < rules.MinScore || (held && bestScore <= heldScore + rules.Switch)) return;
		const std::string id = best->Id;
		if (m_Board.Claim(id, m.Name, ctx.Time)) ctx.Do.Say(m, "takes the job " + id + " from the board");
	}

	// ------------------------------------------------------------------ the pyramid of needs (Maslow)
	// The lowest tier is staying alive: food, water, warmth. While the clan is short of food nothing above it is worth doing, and the food jobs are
	// worth more; once the clan has the days of food it wants, the pyramid steps aside and the rest of the board (tools, buildings, knowledge) goes on.
	float ClanWork::FoodShortage(const TribeContext& ctx) const
	{
		const float wanted = ctx.Config.Work.Jobs.SurvivalDays;
		if (wanted <= 0.0f) return 0.0f;
		return std::clamp(1.0f - ctx.Do.FoodDays() / wanted, 0.0f, 1.0f);
	}

	float ClanWork::SurvivalFactor(const TribeContext& ctx, const Job& job) const
	{
		const float shortage = FoodShortage(ctx);
		if (shortage <= 0.0f) return 1.0f;
		const JobRules& r = ctx.Config.Work.Jobs;
		if ((job.Kind == "gather" || job.Kind == "expedition") && ctx.Do.IsFood(job.Target)) return 1.0f + r.SurvivalBoost * shortage;
		if (job.Kind == "stoke" || job.Kind == "fire" || job.Kind == "farm" || job.Kind == "haul" || job.Kind == "hunt") return 1.0f;   // warmth, fields and meat are staying alive too
		if (job.Kind == "supply" || job.Kind == "keep") return 1.0f;   // T422, T424: the material of the first site the player queued (a shelter is warmth); only the colony posts it
		return 1.0f + (r.SurvivalDamp - 1.0f) * shortage;
	}

	void ClanWork::MaslowOptions(const TribeContext& ctx, const TribeMember& m, float hunger, float thirst, int foodInBag, bool foodHeld, const TribeOutside& outside, std::vector<UtilityOption>& options) const
	{
		auto IsOutside = [&](const std::string& kind) { return std::find(outside.Kinds.begin(), outside.Kinds.end(), kind) != outside.Kinds.end(); };   // (Tribe::IsOutside)
		const JobRules& r = ctx.Config.Work.Jobs;
		float hungry = FoodShortage(ctx);
		// its own stomach, whatever the clan's days say: with no food in hand it goes for some from 55; with food in hand it eats it before it goes on (from 33)
		const float critical = foodHeld ? r.CriticalHunger * 0.6f : r.CriticalHunger;
		if (hunger < critical)
			hungry = std::max(hungry, std::clamp(1.0f - hunger / std::max(critical, 1.0f), 0.0f, 1.0f));
		// and its thirst the same way (F3: only the hunger counted, and a member at thirst 0 still left on an expedition)
		const float thirsty = thirst < r.CriticalHunger ? std::clamp(1.0f - thirst / std::max(r.CriticalHunger, 1.0f), 0.0f, 1.0f) : 0.0f;
		const float severity = std::max(hungry, thirsty);
		if (severity <= 0.0f) return;
		const float foodBoost = 1.0f + r.SurvivalBoost * hungry;   // (food is worth more for the hunger, not for the thirst)
		const float damp = 1.0f + (r.SurvivalDamp - 1.0f) * severity;
		const bool weak = hunger < r.CriticalHunger * 0.5f || thirst < r.CriticalHunger * 0.5f;   // too hungry or thirsty to go far from the camp
		for (UtilityOption& o : options)
		{
			if (weak && (o.Kind == "expedition" || IsOutside(o.Kind)))
			{
				o.Score = 0.0f;
				o.Factors.push_back({ "too weak to leave", 0.0f });
				continue;
			}
			if (o.Kind == "drink" || (o.Kind == "explore" && o.Target == "well"))   // water first of all when it is thirsty
			{
				const float f = thirsty > 0.0f ? (1.0f + r.SurvivalBoost * thirsty) * 2.0f : 1.0f;
				o.Score *= f;
				if (f != 1.0f) o.Factors.push_back({ "survival", f });
				continue;
			}
			bool food = false, neutral = false;
			if (o.Kind == "eat") food = true;
			else if (o.Kind == "gather")
			{
				const MemoryEntry* e = m.Mind.Memory.Find(o.Target);
				const auto def = e ? ctx.Defs.find(e->Kind) : ctx.Defs.end();
				food = def != ctx.Defs.end() && ctx.Do.IsFood(def->second.Item);
			}
			else if (o.Kind == "explore")
			{
				const auto def = ctx.Defs.find(o.Target);
				food = def != ctx.Defs.end() && ctx.Do.IsFood(def->second.Item);
			}
			else if (o.Kind == "deposit") food = foodInBag > 0;   // food in the bag goes to the store, where the clan eats it
			else if (o.Kind == "expedition") { const Job* held = m_Board.ClaimOf(m.Name); food = held && ctx.Do.IsFood(held->Target); }
			else if (o.Kind == "snare") food = true;   // a snare is food too (social life, TribeSocial.cpp)
			else if (IsOutside(o.Kind)) food = true;   // the clans around: a meeting or a trade is how a hungry clan eats too, so it weighs like food
			else neutral = o.Kind == "sleep" || o.Kind == "warm" || o.Kind == "regroup" || o.Kind == "rest" || o.Kind == "stoke" || o.Kind == "fire" || o.Kind == "farm"
				|| o.Kind == "haul" || o.Kind == "hunt" || o.Kind == "gear" || o.Kind == "recover" || o.Kind == "care" || o.Kind == "migrate";
			if (neutral) continue;
			if (food && hungry <= 0.0f) continue;   // only thirsty: food is neither more nor less worth than before
			// eating when it can comes first of all: the stomach is not a job to weigh against the others
			const float f = o.Kind == "eat" ? foodBoost * 2.0f : food ? foodBoost : damp;
			o.Score *= f;
			o.Factors.push_back({ food ? "survival" : "survival (not now)", f });
		}
	}

	void ClanWork::JobBonus(const TribeContext& ctx, const TribeMember& m, std::vector<UtilityOption>& options) const
	{
		const Job* held = m_Board.ClaimOf(m.Name);
		if (!held) return;
		const float factor = 1.0f + ctx.Config.Work.Jobs.Bonus;
		for (UtilityOption& o : options)
		{
			bool match = false;
			if (held->Kind == "gather")
			{
				if (o.Kind == "gather")
					if (const MemoryEntry* e = m.Mind.Memory.Find(o.Target))
						if (const auto def = ctx.Defs.find(e->Kind); def != ctx.Defs.end()) match = def->second.Item == held->Target;
			}
			else if (held->Kind == "craft") match = o.Kind == "tool" && o.Target == held->Target;
			else if (held->Kind == "designate") match = o.Kind == "gather" && o.Target == held->Target;   // T270: the node the player marked
			else if (held->Kind == "deliver" || held->Kind == "build") match = o.Kind == held->Kind && o.Target == held->Target;   // that site (H8)
			else match = o.Kind == held->Kind;   // "fire", "stoke"
			if (!match) continue;
			o.Score *= factor;
			o.Factors.push_back({ "job", factor });
			o.Note += "; job: " + held->Id;
		}
	}

	std::string ClanWork::Report(const TribeContext& ctx) const
	{
		std::string s = m_Board.Report();
		for (const TribeMember& m : ctx.Members)
		{
			if (m.Dead) continue;
			const Job* held = m_Board.ClaimOf(m.Name);
			const std::string best = BestSkill(m.Skills);
			s += m.Name + " (" + m.Role + "): " + (held ? held->Id : std::string("no job"));
			if (!best.empty()) s += ", best at " + best + " " + std::to_string(static_cast<int>(SkillLevel(m.Skills, best)));
			s += "\n";
		}
		return s;
	}
}
