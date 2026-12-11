#include "GB/Game/NeedPacks.h"
#include "GB/AI/Needs.h"
#include "GB/AI/Utility.h"
#include "GB/Game/SettlementPlanner.h"
#include "GB/Gameplay/GameplayWorld.h"
#include <algorithm>
#include <cstdio>

// V5: the needs a content pack adds in data (DataNeeds.h): their fall, the verb that answers them and what doing it gives. The six needs the
// engine knows stay in Tribe.cpp (StepNeeds, Decide); these only add a level, an option and its end.
namespace GB
{
	namespace
	{
		std::string Attr(const NeedDef& n) { return "Need." + n.Id; }
	}

	bool NeedPacks::Active(const TribeContext& ctx, const NeedDef& n)
	{
		// T181: no eras: the society is there (it knows the need's technology and is big enough)
		if (!n.Tech.empty() && ctx.Knowledge.Gated() && !ctx.Knowledge.Clan().count(n.Tech)) return false;
		if (n.Members > 0 && std::count_if(ctx.Members.begin(), ctx.Members.end(), [](const TribeMember& m) { return !m.Dead; }) < n.Members) return false;
		return true;
	}

	float NeedPacks::Level(const TribeContext& ctx, const TribeMember& m, const NeedDef& n)
	{
		const AbilitySystemComponent* asc = ctx.World.Gameplay ? ctx.World.Gameplay->Find(m.Name) : nullptr;
		return asc && asc->Attributes().Has(Attr(n)) ? asc->Attribute(Attr(n)) : 100.0f;
	}

	void NeedPacks::Step(TribeContext& ctx, TribeMember&, AbilitySystemComponent& asc, float dt)
	{
		for (const NeedDef& n : ctx.Config.DataNeeds.Needs)
		{
			if (!Active(ctx, n)) continue;
			const std::string a = Attr(n);
			if (!asc.Attributes().Has(a)) asc.Attributes().Define(a, 100.0f, 0.0f, 100.0f);   // (a newborn, an older save, an era just reached)
			SatisfyNeed(asc, a.c_str(), -n.DecayPerDay * dt / std::max(1.0f, ctx.Config.Needs.DaySeconds));
		}
	}

	const TribePlaced* NeedPacks::ProvidingBuilding(const TribeContext& ctx, const glm::vec2& from, const std::string& provision, std::vector<TribePlaced>& keep)
	{
		const TribePlaced* best = nullptr;
		if (!ctx.World.Buildings || provision.empty()) return best;
		float bestDistance = 0.0f;
		for (const TribePlaced& p : ctx.Do.Placements())
		{
			if (!p.State.Done) continue;
			const auto it = p.Def->Provides.find(provision);
			if (it == p.Def->Provides.end() || it->second <= 0.0f) continue;
			const float d = glm::distance(from, p.Pos);
			if (!best || d < bestDistance || (d == bestDistance && p.Name < best->Name)) { keep.assign(1, p); best = &keep.front(); bestDistance = d; }
		}
		return best;
	}

	void NeedPacks::Options(TribeContext& ctx, TribeMember& m, std::vector<UtilityOption>& opts)
	{
		if (m.Player || ctx.Config.DataNeeds.Needs.empty()) return;
		const glm::vec2 pos = ctx.Do.Where(m);
		for (const NeedDef& n : ctx.Config.DataNeeds.Needs)
		{
			if (!Active(ctx, n)) continue;
			const float level = Level(ctx, m, n);
			if (level >= n.Threshold) continue;
			UtilityOption o;
			o.Kind = n.Verb;
			o.Target = n.Id;
			std::vector<TribePlaced> keep;
			if (const TribePlaced* p = ProvidingBuilding(ctx, pos, n.Provision, keep))
				o.Where = SiteFrontTurned(p->Pos, *p->Def, p->Yaw, 0.6f * (static_cast<float>(ctx.Do.IndexOf(m) % 3) - 1.0f));
			else if (!n.Item.empty() && (m.Body->Bag().Count(n.Item) > 0 || ctx.Store.Count(n.Item) > 0))
				o.Where = ctx.Do.CampSpot(m);
			else continue;   // nowhere to do it yet: the need waits (the planner may raise what provides it)
			o.Score = n.Weight * Urgency(level, n.Threshold) * Falloff(glm::distance(pos, o.Where), 60.0f);
			o.Commit = n.Seconds;
			o.Note = n.Name;
			opts.push_back(o);
		}
	}

	bool NeedPacks::Execute(TribeContext& ctx, TribeMember& m, const UtilityOption& o)
	{
		const NeedDef* n = ctx.Config.DataNeeds.ByVerb(o.Kind);
		if (!n) return false;
		Inventory& bag = m.Body->Bag();
		std::string detail;
		std::vector<TribePlaced> keep;
		if (const TribePlaced* p = ProvidingBuilding(ctx, ctx.Do.Where(m), n->Provision, keep)) detail = p->Name;
		else if (!n->Item.empty())
		{
			if (bag.Count(n->Item) == 0 && ctx.Store.Transfer(*ctx.World.Items, bag, n->Item, 1) == 0) return false;
			detail = n->Item;
		}
		else return false;
		char go[96];
		std::snprintf(go, sizeof go, "goto %.2f %.2f | wait %.1f", static_cast<double>(o.Where.x), static_cast<double>(o.Where.y), static_cast<double>(n->Seconds));
		if (!ctx.Do.Order(m, go)) return false;
		m.Job = o.Kind;
		m.Detail = detail;
		return true;
	}

	bool NeedPacks::Finish(TribeContext& ctx, TribeMember& m, const std::string& job)
	{
		const NeedDef* n = ctx.Config.DataNeeds.ByVerb(job);
		if (!n) return false;
		AbilitySystemComponent* asc = ctx.World.Gameplay ? ctx.World.Gameplay->Find(m.Name) : nullptr;
		if (!asc || ctx.Do.HasFailed(m)) return true;
		float gain = n->Amount;
		if (!n->Provision.empty())
		{
			std::vector<TribePlaced> keep;
			const TribePlaced* p = ProvidingBuilding(ctx, ctx.Do.Where(m), n->Provision, keep);
			if (p && p->Name == m.Detail && glm::distance(ctx.Do.Where(m), p->Pos) <= p->Def->Reach() + 2.0f) gain *= std::max(1.0f, p->Def->Provides.at(n->Provision));
			else if (n->Item.empty() || m.Detail != n->Item) return true;   // it did not get there
		}
		if (!n->Item.empty() && m.Detail == n->Item && m.Body->Bag().Remove(n->Item, 1) == 0) return true;
		const std::string a = Attr(*n);
		if (!asc->Attributes().Has(a)) asc->Attributes().Define(a, 100.0f, 0.0f, 100.0f);
		SatisfyNeed(*asc, a.c_str(), gain);
		const std::string& v = n->Verb;   // (the log speaks of the member: "prays", "washes")
		const bool es = v.back() == 's' || v.back() == 'x' || (v.size() > 1 && (v.compare(v.size() - 2, 2, "sh") == 0 || v.compare(v.size() - 2, 2, "ch") == 0));
		ctx.Do.Say(m, v + (es ? "es" : "s") + (m.Detail.empty() ? std::string() : " at " + m.Detail) + " (" + n->Name + ")");
		return true;
	}
}
