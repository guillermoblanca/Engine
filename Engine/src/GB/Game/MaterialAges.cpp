#include "GB/Game/MaterialAges.h"
#include "GB/Game/Knowledge.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/TribeContext.h"
#include "GB/Game/UseLearning.h"
#include "GB/Gameplay/Techs.h"
#include <algorithm>

namespace GB
{
	namespace
	{
		const std::vector<MaterialAge>* Ages(const TribeContext& ctx)
		{
			const TechTree* tree = ctx.Knowledge.Techs();
			return tree && !tree->Rules.Ages.empty() ? &tree->Rules.Ages : nullptr;
		}

		// The age's first technology the clan does not know and the tree has ("" = none).
		std::string OpenTech(const TribeContext& ctx, const MaterialAge& age)
		{
			const TechTree* tree = ctx.Knowledge.Techs();
			for (const std::string& t : age.Techs)
				if (tree && tree->Find(t) && !ctx.Knowledge.Clan().count(t)) return t;
			return {};
		}

		bool Found(const TribeContext& ctx, const std::string& item) { return UseLearning::Have(ctx, item) > 0.0f; }
	}

	bool MaterialAges::Reached(const TribeContext& ctx, int index)
	{
		const std::vector<MaterialAge>* ages = Ages(ctx);
		if (!ages || index < 0 || index >= static_cast<int>(ages->size())) return false;
		const MaterialAge& age = (*ages)[static_cast<size_t>(index)];
		return std::any_of(age.Techs.begin(), age.Techs.end(), [&](const std::string& t) { return ctx.Knowledge.Clan().count(t) != 0; });
	}

	int MaterialAges::Current(const TribeContext& ctx)
	{
		const std::vector<MaterialAge>* ages = Ages(ctx);
		if (!ages) return -1;
		for (int i = static_cast<int>(ages->size()) - 1; i >= 0; --i)
			if (Reached(ctx, i)) return i;
		return -1;
	}

	const MaterialAge* MaterialAges::CurrentAge(const TribeContext& ctx)
	{
		const std::vector<MaterialAge>* ages = Ages(ctx);
		const int i = Current(ctx);
		return ages && i >= 0 ? &(*ages)[static_cast<size_t>(i)] : nullptr;
	}

	std::vector<AgeFrontier> MaterialAges::Frontier(const TribeContext& ctx)
	{
		std::vector<AgeFrontier> out;
		const std::vector<MaterialAge>* ages = Ages(ctx);
		if (!ages) return out;
		const int last = std::min(Current(ctx) + 1, static_cast<int>(ages->size()) - 1);
		const int reach = ctx.Knowledge.OpenTier() + 1;
		for (int i = 0; i <= last; ++i)
		{
			if (Reached(ctx, i)) continue;
			const MaterialAge& age = (*ages)[static_cast<size_t>(i)];
			const std::string tech = OpenTech(ctx, age);
			if (tech.empty() || ctx.Knowledge.TierOf(tech) > reach || !ctx.Knowledge.Chosen(tech)) continue;   // (the player's clan: only what it chose)
			for (const std::string& m : age.Materials)
				if (!Found(ctx, m)) out.push_back({ m, age.Id, tech, i });
		}
		return out;
	}

	std::string MaterialAges::Prospect(const TribeContext& ctx)
	{
		for (const AgeFrontier& f : Frontier(ctx))
			for (const auto& [kind, def] : ctx.Defs)
				if (def.Item == f.Material) return f.Material;   // (a material no node gives is made, not found)
		return {};
	}

	std::set<std::string> MaterialAges::Led(const TribeContext& ctx)
	{
		std::set<std::string> out;
		const std::vector<MaterialAge>* ages = Ages(ctx);
		const TechTree* tree = ctx.Knowledge.Techs();
		if (!ages || !tree) return out;
		const int last = std::min(Current(ctx) + 1, static_cast<int>(ages->size()) - 1);
		for (int i = 0; i <= last; ++i)
		{
			if (Reached(ctx, i)) continue;
			const MaterialAge& age = (*ages)[static_cast<size_t>(i)];
			if (!std::all_of(age.Materials.begin(), age.Materials.end(), [&](const std::string& m) { return Found(ctx, m); })) continue;
			const std::string tech = OpenTech(ctx, age);
			const TechDef* def = tech.empty() ? nullptr : tree->Find(tech);
			if (!def || ctx.Knowledge.TierOf(tech) > ctx.Knowledge.OpenTier() + 1) continue;
			if (std::all_of(def->Requires.begin(), def->Requires.end(), [&](const std::string& r) { return ctx.Knowledge.Clan().count(r) != 0; })) out.insert(tech);
		}
		return out;
	}

	std::string MaterialAges::Goal(const TribeContext& ctx)
	{
		const std::vector<MaterialAge>* ages = Ages(ctx);
		if (!ages) return {};
		const int last = std::min(Current(ctx) + 1, static_cast<int>(ages->size()) - 1);
		for (int i = 0; i <= last; ++i)
		{
			if (Reached(ctx, i)) continue;
			const MaterialAge& age = (*ages)[static_cast<size_t>(i)];
			if (!std::all_of(age.Materials.begin(), age.Materials.end(), [&](const std::string& m) { return Found(ctx, m); })) continue;
			if (const std::string tech = OpenTech(ctx, age); !tech.empty() && ctx.Knowledge.TierOpen(tech) && UseLearning::Physical(ctx, tech)) return tech;
		}
		return {};
	}

	std::string MaterialAges::Text(const TribeContext& ctx)
	{
		const std::vector<MaterialAge>* ages = Ages(ctx);
		if (!ages) return "no ages";
		const int i = Current(ctx);
		std::string s = "age: ";
		if (i < 0) s += "none";
		else
		{
			const MaterialAge& a = (*ages)[static_cast<size_t>(i)];
			std::string knows;
			for (const std::string& t : a.Techs) if (ctx.Knowledge.Clan().count(t)) knows += (knows.empty() ? "" : ", ") + t;
			s += a.Id + " (" + knows + ")";
		}
		if (i + 1 < static_cast<int>(ages->size()))
		{
			const MaterialAge& n = (*ages)[static_cast<size_t>(i + 1)];
			s += "; next: " + n.Id;
			for (const std::string& m : n.Materials) s += std::string(", ") + m + (Found(ctx, m) ? " found" : " not found");
		}
		const std::string goal = Goal(ctx), prospect = Prospect(ctx);
		if (!goal.empty()) s += "; reaches for " + goal;
		if (!prospect.empty()) s += "; prospects for " + prospect;
		return s;
	}

	std::string MaterialAges::Text(const Tribe& tribe) { return Text(tribe.Context()); }
}
