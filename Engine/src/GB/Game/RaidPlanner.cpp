#include "GB/Game/RaidPlanner.h"
#include "GB/AI/Needs.h"
#include "GB/Game/JobBoard.h"
#include "GB/Gameplay/Combat.h"
#include "GB/Gameplay/GameplayWorld.h"
#include "GB/Gameplay/Items.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	namespace
	{
		// (copies of TribeConflict.cpp's, which still uses them: the same orders, written the same way)
		constexpr float kScan = 0.5f;       // seconds between two refreshes of the stats in the fights and of the animals near

		std::string GoTo(const glm::vec2& at, const std::string& tail, bool run = false)
		{
			char b[64];
			std::snprintf(b, sizeof b, "goto %.2f %.2f%s | ", static_cast<double>(at.x), static_cast<double>(at.y), run ? " run" : "");
			return b + tail;
		}

		std::string WaitFor(float s)
		{
			char b[32];
			std::snprintf(b, sizeof b, "wait %.1f", static_cast<double>(std::max(0.1f, s)));
			return b;
		}

		glm::vec2 Rotate(const glm::vec2& v, float radians)
		{
			const float c = std::cos(radians), s = std::sin(radians);
			return { v.x * c - v.y * s, v.x * s + v.y * c };
		}
	}

	bool RaidPlanner::Start(TribeContext& ctx, ConflictState& conflict, const std::string& clan, std::string* why)
	{
		auto fail = [&](const std::string& w) { if (why) *why = w; return false; };
		if (!ctx.World.Combat || !ctx.World.Hostility) return fail("the clan has no combat or no hostility (SetCombat)");
		RaidState& raid = conflict.Raid;
		if (raid.Active()) return fail("it is raiding " + raid.Target + " already");
		ctx.World.Hostility->Settled(ctx.RaidDo->ClanName(), ctx.Config.Economy.Camp, &ctx.Store, ctx.RaidDo->Defense());
		const RaidTarget* target = nullptr;
		const std::vector<RaidTarget> targets = ctx.World.Hostility->RaidTargets(ctx.RaidDo->ClanName());
		for (const RaidTarget& t : targets) if (t.Clan == clan) target = &t;
		if (!target) return fail("no camp of " + clan + " to raid (it must be hostile and have told where it lives)");
		std::vector<RaiderCandidate> candidates;
		for (const TribeMember& m : ctx.Members)
		{
			if (m.Dead || !m.Body || m.Player) continue;   // (a player joins a raid by itself: H15)
			const AbilitySystemComponent* asc = ctx.World.Gameplay->Find(m.Name);
			const Combatant* c = ctx.World.Combat->Find(m.Name);
			candidates.push_back({ m.Name, asc ? asc->Attribute(NeedName::Health) : 100.0f, c ? c->Boldness : 0.5f, c ? c->Strength : 0.5f, ctx.People.IsChild(ctx.Config.Society, m.Name),
				ctx.World.Combat->InFight(m.Name) || m.Job == "expedition" || m.Job == "migrate" });
		}
		const std::vector<std::string> party = ChooseRaidParty(ctx.World.Combat->Rules.Raids, candidates);
		if (party.empty()) return fail("too few fit adults (" + std::to_string(ctx.World.Combat->Rules.Raids.Party) + " at least)");
		const RaidState before = raid;
		raid = RaidState();
		raid.Raids = before.Raids;
		raid.Stolen = before.Stolen;
		raid.NextAllowed = before.NextAllowed;
		raid.Phase = "march";
		raid.Target = clan;
		raid.TargetCamp = target->Camp;
		raid.Party = party;
		raid.Started = ctx.Time;
		raid.Why = why && !why->empty() ? *why : "ordered";
		std::string names;
		for (TribeMember& m : ctx.Members)
		{
			if (std::find(party.begin(), party.end(), m.Name) == party.end()) continue;
			if (m.Job == "gather") ctx.Claims.Release(m.Detail);
			ctx.Board.Release(m.Name);
			m.Job = "raid";
			m.Detail = clan;
			conflict.Members[m.Name].Ordered = false;
			m.Mind.NextThink = ctx.Time;
			names += (names.empty() ? "" : ", ") + m.Name;
		}
		ctx.Do.TellClan("raids " + clan + ": " + names + " (" + raid.Why + ")");
		return true;
	}

	void RaidPlanner::Step(TribeContext& ctx, ConflictState& conflict, float dt)
	{
		CombatSystem& cs = *ctx.World.Combat;
		const RaidRules& rules = cs.Rules.Raids;
		RaidState& raid = conflict.Raid;
		if (raid.Active())
		{
			int out = 0;
			for (const std::string& name : raid.Party)
			{
				const TribeMember* m = nullptr;
				for (const TribeMember& x : ctx.Members) if (x.Name == name) m = &x;
				if (!m || m->Dead) raid.Home[name] = true;
				const Combatant* c = cs.Find(name);
				if (raid.Home[name] || (c && c->Mode == FightMode::Flee)) ++out;
			}
			const int party = static_cast<int>(raid.Party.size());
			// a pact made meanwhile (a truce, an alliance: the hostility no longer lets it raid them) calls the raid off
			conflict.RaidTimer += dt;
			if (raid.Phase != "retreat" && ctx.World.Hostility && conflict.RaidTimer >= kScan)
			{
				conflict.RaidTimer = 0.0f;
				const std::vector<RaidTarget> targets = ctx.World.Hostility->RaidTargets(ctx.RaidDo->ClanName());
				if (std::none_of(targets.begin(), targets.end(), [&](const RaidTarget& t) { return t.Clan == raid.Target; }))
				{
					raid.Phase = "retreat";
					ctx.Do.TellClan("calls off the raid on " + raid.Target + ": it may not raid them now (a pact, or the ill will is gone)");
				}
			}
			if (raid.Phase != "retreat" && (ctx.Time - raid.Started > static_cast<double>(rules.MaxSeconds) || static_cast<float>(out) >= rules.Retreat * static_cast<float>(party)))
			{
				raid.Phase = "retreat";
				ctx.Do.TellClan("turns back from the raid on " + raid.Target);
			}
			if (std::all_of(raid.Party.begin(), raid.Party.end(), [&](const std::string& n) { return raid.Home[n]; }))
			{
				std::string loot;
				for (const auto& [item, units] : raid.Loot) loot += (loot.empty() ? "" : ", ") + std::to_string(units) + " " + item;
				ctx.Do.TellClan("is back from the raid on " + raid.Target + (loot.empty() ? std::string(": nothing taken") : ": " + loot));
				++raid.Raids;
				raid.NextAllowed = ctx.Time + static_cast<double>(rules.Cooldown);
				raid.Phase.clear();
				ctx.RaidDo->ClanEvent("raid");
				for (const std::string& n : raid.Party) conflict.Members[n].Ordered = false;
			}
			return;
		}
		// weigh a raid now and then: on the clan whose camp the motive is strongest for
		conflict.RaidTimer += dt;
		if (conflict.RaidTimer < rules.Every || !ctx.World.Hostility) return;
		conflict.RaidTimer = 0.0f;
		if (ctx.Time < raid.NextAllowed) return;
		int adults = 0, alive = 0;
		float boldness = 0.0f;
		for (const TribeMember& m : ctx.Members)
		{
			if (m.Dead || !m.Body) continue;
			++alive;
			if (ctx.People.IsChild(ctx.Config.Society, m.Name)) continue;
			++adults;
			if (const Combatant* c = cs.Find(m.Name)) boldness += c->Boldness;
		}
		if (adults < rules.Party) return;
		boldness /= static_cast<float>(adults);
		const float hunger = std::clamp(1.0f - static_cast<float>(ctx.Do.FoodIn(ctx.Store)) / (static_cast<float>(alive) * 3.0f), 0.0f, 1.0f);
		std::string best;
		RaidMotive bestMotive;
		for (const RaidTarget& t : ctx.World.Hostility->RaidTargets(ctx.RaidDo->ClanName()))
		{
			const RaidMotive motive = WeighRaid(rules, boldness, hunger, ctx.World.Hostility->Grievance(ctx.RaidDo->ClanName(), t.Clan), ctx.World.Hostility->Hostility(ctx.RaidDo->ClanName(), t.Clan), t.Defense);
			if (motive.Score > bestMotive.Score || best.empty()) { best = t.Clan; bestMotive = motive; }
		}
		if (best.empty() || bestMotive.Score < rules.Want) return;
		std::string why = bestMotive.Why();
		Start(ctx, conflict, best, &why);
	}

	bool RaidPlanner::Turn(TribeContext& ctx, ConflictState& conflict, TribeMember& m, MemberConflict& mc, CombatSystem& cs)
	{
		// a raid it is on
		RaidState& raid = conflict.Raid;
		if (!raid.Active() || std::find(raid.Party.begin(), raid.Party.end(), m.Name) == raid.Party.end() || raid.Home[m.Name]) return false;
		// one dying of thirst, hunger or tiredness leaves the raid: it must see to itself
		if (const AbilitySystemComponent* need = ctx.World.Gameplay->Find(m.Name))
			if (need->Attribute(NeedName::Hunger) < 25.0f || need->Attribute(NeedName::Thirst) < 25.0f || need->Attribute(NeedName::Rest) < 20.0f)
			{
				raid.Home[m.Name] = true;
				mc.Ordered = false;
				m.Job.clear();
				m.Detail.clear();
				ctx.Do.Say(m, "abandons the raid on " + raid.Target + ": in need");
				return false;
			}
		const glm::vec2 pos = ctx.Do.Where(m);
		const RaidRules& rules = cs.Rules.Raids;
		m.Job = "raid";
		m.Detail = raid.Target;
		const bool took = raid.Took.count(m.Name) > 0;
		if (raid.Phase == "retreat" || took)
		{
			if (glm::distance(pos, ctx.Config.Economy.Camp) > ctx.Config.Community.NearCampRadius)
			{
				if (!mc.Ordered || !ctx.Do.IsBusy(m)) { const glm::vec2 home = ctx.Do.CampSpot(m); if (ctx.Do.Order(m, GoTo(home, "wait 0.5"))) { mc.Goal = home; mc.Ordered = true; } }
				return true;
			}
			// home: what it took goes into the store
			int brought = 0;
			if (const auto t = raid.Took.find(m.Name); t != raid.Took.end())
				for (const auto& [item, units] : t->second)
				{
					const int moved = m.Body->Bag().Transfer(*ctx.World.Items, ctx.Store, item, units);
					raid.Loot[item] += moved;
					brought += moved;
				}
			raid.Stolen += brought;
			raid.Home[m.Name] = true;
			mc.Ordered = false;
			m.Job.clear();
			m.Detail.clear();
			ctx.Do.Say(m, "is back from the raid on " + raid.Target + (brought > 0 ? " with " + std::to_string(brought) + " things for the store" : std::string(" empty-handed")));
			return false;
		}
		const size_t index = static_cast<size_t>(std::find(raid.Party.begin(), raid.Party.end(), m.Name) - raid.Party.begin());
		const glm::vec2 spot = raid.TargetCamp + Rotate(glm::vec2(rules.Reach * 0.5f, 0.0f), static_cast<float>(index) * 1.3f);
		if (glm::distance(pos, raid.TargetCamp) > rules.Reach)
		{
			if (!mc.Ordered || !ctx.Do.IsBusy(m)) { if (ctx.Do.Order(m, GoTo(spot, "wait 0.3"))) { mc.Goal = spot; mc.Ordered = true; } }
			return true;
		}
		if (ctx.Do.IsBusy(m) && mc.Ordered) return true;
		// at the store: it takes what it can carry, food first
		Inventory* store = nullptr;
		if (ctx.World.Hostility)
			for (const RaidTarget& rt : ctx.World.Hostility->RaidTargets(ctx.RaidDo->ClanName())) if (rt.Clan == raid.Target) store = rt.Store;
		std::map<std::string, int>& took2 = raid.Took[m.Name];
		int left = rules.Carry;
		if (store)
		{
			std::vector<std::string> order;
			for (const std::string& tag : rules.Steal)
				for (const ItemSlot& s : store->Stacks())
					if (const ItemDef* d = ctx.World.Items->Find(s.Id); d && std::any_of(d->Tags.begin(), d->Tags.end(), [&](const std::string& x) { return x == tag || x.rfind(tag + ".", 0) == 0; })
						&& std::find(order.begin(), order.end(), s.Id) == order.end()) order.push_back(s.Id);
			for (const ItemSlot& s : store->Stacks()) if (std::find(order.begin(), order.end(), s.Id) == order.end()) order.push_back(s.Id);
			for (const std::string& item : order)
			{
				if (left <= 0) break;
				const int moved = store->Transfer(*ctx.World.Items, m.Body->Bag(), item, left);
				if (moved > 0) { took2[item] += moved; left -= moved; }
			}
		}
		const int n = rules.Carry - left;
		if (raid.Phase == "march")
		{
			raid.Phase = "steal";
			if (ctx.World.Hostility) ctx.World.Hostility->Wronged(raid.Target, ctx.RaidDo->ClanName(), "raid", rules.Wrong);
		}
		ctx.Do.Say(m, n > 0 ? "takes " + std::to_string(n) + " things from the store of " + raid.Target : "finds nothing to take in the store of " + raid.Target);
		if (ctx.Do.Order(m, WaitFor(rules.StealSeconds))) mc.Ordered = true;
		return true;
	}
}
