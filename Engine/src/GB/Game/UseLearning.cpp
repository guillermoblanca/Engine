#include "GB/Game/UseLearning.h"
#include "GB/AI/Utility.h"
#include "GB/Game/Tribe.h"
#include <algorithm>
#include <cstdio>

// T181: no eras. Knowledge won by using materials, sped by curiosity and by what one already knows, gated only by what the world gives (UseLearning.h).
namespace GB
{
	namespace
	{
		const UseRules* Rules(const TribeContext& ctx)
		{
			const TechTree* tree = ctx.Knowledge.Techs();
			return tree ? &tree->Rules.Use : nullptr;
		}

		int Alive(const TribeContext& ctx)
		{
			return static_cast<int>(std::count_if(ctx.Members.begin(), ctx.Members.end(), [](const TribeMember& m) { return !m.Dead; }));
		}

		// The physical gate is asked for every technology every time a member weighs what to try or a lesson is held: what the clan has found
		// changes slowly, so it is worked out once per tribe and instant (pure: the same state gives the same answer, so it stays deterministic).
		struct PhysicalCache
		{
			const ClanKnowledge* Of = nullptr;   // (T10 K12b: the tribe's knowledge stands for the tribe: one per tribe, where it was)
			double At = -1.0;
			std::map<std::string, bool> Answers;
		};
		thread_local PhysicalCache s_Physical;
	}

	std::vector<KnowledgeEvent> UseLearning::Handled(TribeContext& ctx, const TribeMember& m, const std::vector<std::string>& items)
	{
		std::vector<KnowledgeEvent> out;
		const UseRules* use = Rules(ctx);
		if (!use || use->Materials.empty() || m.Dead) return out;
		float pace = -1.0f;   // (worked out once, on the first material that leads somewhere)
		for (const std::string& item : items)
		{
			const auto leads = use->Materials.find(item);
			if (leads == use->Materials.end()) continue;
			for (const auto& [tech, rate] : leads->second)
			{
				if (rate <= 0.0f || !ctx.Knowledge.CanLearn(m.Name, tech) || !ctx.Knowledge.TierOpen(tech)) continue;   // (CanLearn: the physical gate; T323: finding it by use is inventing: its step open)
				if (pace < 0.0f) pace = Pace(ctx, m);
				for (KnowledgeEvent& e : ctx.Knowledge.Instruct(m.Name, tech, rate * pace, "by working " + item, LearnFrom::Using))   // (T380: the ledger counts it as use)
					if (!e.Tech.empty()) out.push_back(std::move(e));   // (the small steps stay quiet: one a trip would flood the log)
			}
		}
		return out;
	}

	std::vector<KnowledgeEvent> UseLearning::Used(TribeContext& ctx, const TribeMember& m, const std::string& recipe, const std::string& node)
	{
		std::vector<std::string> items;
		if (!recipe.empty() && ctx.World.Recipes)
			if (const Recipe* r = ctx.World.Recipes->Find(recipe))
				for (const auto& [input, n] : r->Inputs) items.push_back(input);
		if (!node.empty())
			if (const auto def = ctx.Defs.find(node); def != ctx.Defs.end() && !def->second.Item.empty()) items.push_back(def->second.Item);
		return items.empty() ? std::vector<KnowledgeEvent>() : Handled(ctx, m, items);
	}

	std::vector<KnowledgeEvent> UseLearning::Built(TribeContext& ctx, const TribeMember& m, const BuildingDef& def, int phase)
	{
		if (def.Phases.empty()) return {};
		const BuildingPhase& p = def.Phases[static_cast<size_t>(std::clamp(phase, 0, static_cast<int>(def.Phases.size()) - 1))];
		std::vector<std::string> items;
		for (const auto& [item, n] : p.Needs) items.push_back(item);
		return Handled(ctx, m, items);
	}

	bool UseLearning::Physical(const TribeContext& ctx, const std::string& tech)
	{
		const TechTree* tree = ctx.Knowledge.Techs();
		const TechDef* def = tree ? tree->Find(tech) : nullptr;
		if (!def || def->Physical.Empty()) return true;
		if (s_Physical.Of != &ctx.Knowledge || s_Physical.At != ctx.Time) { s_Physical.Of = &ctx.Knowledge; s_Physical.At = ctx.Time; s_Physical.Answers.clear(); }
		if (const auto it = s_Physical.Answers.find(tech); it != s_Physical.Answers.end()) return it->second;
		bool ok = std::all_of(def->Physical.Materials.begin(), def->Physical.Materials.end(), [&](const std::string& item) { return Have(ctx, item) > 0.0f; });
		if (ok && !def->Physical.Stations.empty())
			ok = std::any_of(def->Physical.Stations.begin(), def->Physical.Stations.end(), [&](const std::string& s)
				{ return (!tree->Rules.Use.FireStation.empty() && s == tree->Rules.Use.FireStation) ? ctx.Do.HasFire() : ctx.LearnDo->StationAt(s); });   // (a lit campfire: Use.FireStation)
		s_Physical.Answers[tech] = ok;
		return ok;
	}

	void UseLearning::Forget()
	{
		s_Physical = PhysicalCache();
	}

	float UseLearning::Intellect(const TribeContext& ctx, const std::string& name)
	{
		const TechTree* tree = ctx.Knowledge.Techs();
		if (!tree || tree->Rules.IntellectGene.empty()) return 1.0f;
		const auto gene = ctx.Config.Society.Genes.find(tree->Rules.IntellectGene);
		if (gene == ctx.Config.Society.Genes.end()) return 1.0f;   // a society without the gene: everyone reaches every idea
		if (const Person* p = ctx.People.Find(name))
			if (const auto g = p->Genes.find(tree->Rules.IntellectGene); g != p->Genes.end()) return g->second;
		return gene->second.Mean;   // (a member from an older save, without the gene)
	}

	bool UseLearning::Basics(const TribeContext& ctx)
	{
		const UseRules* use = Rules(ctx);
		if (!use) return true;
		const int alive = Alive(ctx);
		if (alive <= 0) return false;
		if (static_cast<float>(ctx.Do.FoodIn(ctx.Store)) < use->BasicsFood * static_cast<float>(alive)) return false;
		if (use->BasicsFire && !ctx.Do.HasFire()) return false;
		if (static_cast<float>(ctx.LearnDo->Beds()) < use->BasicsBeds * static_cast<float>(alive)) return false;
		return true;
	}

	bool UseLearning::Fed(const TribeContext& ctx)
	{
		const UseRules* use = Rules(ctx);
		if (!use) return true;
		const int alive = Alive(ctx);
		return alive > 0 && static_cast<float>(ctx.Do.FoodIn(ctx.Store)) >= use->BasicsFood * static_cast<float>(alive);
	}

	float UseLearning::Pace(const TribeContext& ctx, const TribeMember& m)
	{
		const UseRules* use = Rules(ctx);
		if (!use || use->Effect.empty()) return 1.0f;
		const Society::Factors f = ctx.People.OptionFactor(ctx.Config.Society, m.Name, use->Effect, std::string());
		// (nature: the trait; culture: the clan's norm. The stage of life has its own pace for lessons.) T181 (2): kept within PaceMin..PaceMax
		return std::clamp(f.Nature * f.Culture, use->PaceMin, std::max(use->PaceMin, use->PaceMax));
	}

	float UseLearning::Room(const TribeContext& ctx, const TribeMember& m)
	{
		const UseRules* use = Rules(ctx);
		if (!use || Basics(ctx)) return 1.0f;
		return use->Damp * Pace(ctx, m);
	}

	float UseLearning::Have(const TribeContext& ctx, const std::string& item)
	{
		float have = static_cast<float>(ctx.Store.Count(item));
		for (const TribeMember& m : ctx.Members)
			if (!m.Dead && m.Body) have += static_cast<float>(m.Body->Bag().Count(item));
		const UseRules* use = Rules(ctx);
		const float half = use ? use->Near : 300.0f;
		for (const auto& [name, mem] : ctx.ClanMemory.All())
			if (const auto d = ctx.Defs.find(mem.Kind); d != ctx.Defs.end() && d->second.Item == item)
				have += static_cast<float>(mem.Amount >= 0 ? mem.Amount : d->second.Capacity) * Falloff(glm::distance(mem.Pos, ctx.Config.Economy.Camp), half);
		return have;
	}

	std::string UseLearning::NextStep(const TribeContext& ctx)
	{
		const TechTree* tree = ctx.Knowledge.Techs();
		if (!tree) return {};
		const std::set<std::string>& known = ctx.Knowledge.Clan();
		std::string rung;
		for (const std::string& id : tree->Rules.Progression)   // the basics: gathering, the fire, a roof, the first tools
			if (!known.count(id) && tree->Find(id) && ctx.Knowledge.TierOpen(id)) { rung = id; break; }   // (T323: within the open step)
		const UseRules& use = tree->Rules.Use;
		if (use.Materials.empty() || !Basics(ctx)) return rung;   // survival first: what the clan found pulls once it eats and sleeps under a roof
		float best = rung.empty() ? -1.0f : 1.0f;   // (the ladder of the basics pulls 1)
		for (const auto& [item, techs] : use.Materials)
		{
			const float have = Have(ctx, item);
			if (have <= 0.0f) continue;
			const float pull = use.Pull + 2.0f * std::min(1.0f, have / std::max(1.0f, use.Enough));
			for (const auto& [tech, rate] : techs)
				if (rate > 0.0f && !known.count(tech) && tree->Find(tech) && Physical(ctx, tech) && ctx.Knowledge.TierOpen(tech) && pull > best) { best = pull; rung = tech; }
		}
		return rung;
	}

	float UseLearning::LeapYears(const TribeContext& ctx)
	{
		const TechTree* tree = ctx.Knowledge.Techs();
		return tree ? tree->Rules.LeapYears : 0.0f;   // (one value of the data: no eras, no formula; the leap itself goes in a task of its own)
	}

	void UseLearning::Noted(TribeContext& ctx, const KnowledgeEvent& e)
	{
		if (e.Tech.empty() || e.Who.empty() || !ctx.LearnDo->TelemetryOn()) return;
		const TechTree* tree = ctx.Knowledge.Techs();
		const TechDef* def = tree ? tree->Find(e.Tech) : nullptr;
		const AgentKnowledge* k = ctx.Knowledge.Of(e.Who);
		if (!def || !k) return;
		std::string skipped;
		for (const std::string& r : def->Requires)
			if (!k->Known.count(r)) skipped += (skipped.empty() ? "" : ",") + r;
		const bool physical = Physical(ctx, e.Tech);
		char mind[64];
		std::snprintf(mind, sizeof(mind), "intellect: %.2f; complexity: %.2f", static_cast<double>(Intellect(ctx, e.Who)), static_cast<double>(Complexity(*tree, e.Tech)));
		ctx.ColonyDo->EmitEvent("learn", e.Who, e.Tech, skipped.empty() ? "full" : "skipped",
			"skipped: " + skipped + "; physical: " + (physical ? "ok" : "MISSING") + "; " + mind + "; " + e.Text);
	}

	// ------------------------------------------------------------------ T10 K12b: the same for the hosts that hold a tribe (on tribe.Context())
	std::vector<KnowledgeEvent> UseLearning::Used(Tribe& t, const TribeMember& m, const std::string& recipe, const std::string& node) { TribeContext ctx = t.Context(); return Used(ctx, m, recipe, node); }
	std::vector<KnowledgeEvent> UseLearning::Built(Tribe& t, const TribeMember& m, const BuildingDef& def, int phase) { TribeContext ctx = t.Context(); return Built(ctx, m, def, phase); }
	std::vector<KnowledgeEvent> UseLearning::Handled(Tribe& t, const TribeMember& m, const std::vector<std::string>& items) { TribeContext ctx = t.Context(); return Handled(ctx, m, items); }
	bool UseLearning::Physical(const Tribe& t, const std::string& tech) { return Physical(t.Context(), tech); }
	float UseLearning::Intellect(const Tribe& t, const std::string& name) { return Intellect(t.Context(), name); }
	bool UseLearning::Basics(const Tribe& t) { return Basics(t.Context()); }
	float UseLearning::Pace(const Tribe& t, const TribeMember& m) { return Pace(t.Context(), m); }
	float UseLearning::Room(const Tribe& t, const TribeMember& m) { return Room(t.Context(), m); }
	float UseLearning::Have(const Tribe& t, const std::string& item) { return Have(t.Context(), item); }
	std::string UseLearning::NextStep(const Tribe& t) { return NextStep(t.Context()); }
	float UseLearning::LeapYears(const Tribe& t) { return LeapYears(t.Context()); }
	void UseLearning::Noted(Tribe& t, const KnowledgeEvent& e) { TribeContext ctx = t.Context(); Noted(ctx, e); }
}
