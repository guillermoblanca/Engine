// The kinds of stone and what a building of each gives (see Masonry.h).
#include "GB/Game/Masonry.h"
#include "GB/Game/TribeContext.h"
#include "GB/Gameplay/AbilitySystemComponent.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/GameplayWorld.h"
#include "GB/Gameplay/ShippedContent.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <nlohmann/json.hpp>
#include <set>

namespace GB
{
	using Json = nlohmann::json;

	namespace
	{
		bool Number(const Json& o, const char* key, float& out, float lo, float hi, std::string& error, const std::string& where)
		{
			const auto it = o.find(key);
			if (it == o.end()) return true;
			if (!it->is_number() || it->get<float>() < lo || it->get<float>() > hi) { error = where + "." + key + ": a number out of range"; return false; }
			out = it->get<float>();
			return true;
		}

		bool GivesAnything(const EnsembleGives& g) { return !(g == EnsembleGives{}); }
	}

	const StoneKind* MasonryRules::ByItem(const std::string& item) const
	{
		for (const auto& [id, k] : Kinds)
			if (k.Item == item && GivesAnything(k.Gives)) return &k;
		return nullptr;
	}

	std::string LoadMasonryRules(const std::string& json, MasonryRules& live)
	{
		const Json doc = Json::parse(json, nullptr, false);
		if (doc.is_discarded() || !doc.is_object()) return "the content is not a JSON object";
		const auto section = doc.find("stones");
		if (section == doc.end()) return {};
		if (!section->is_object()) return "stones: expected an object of kinds of stone";
		MasonryRules r = live;
		for (const auto& [id, o] : section->items())
		{
			const std::string where = "stones." + id;
			if (!o.is_object()) return where + ": expected an object";
			for (const auto& [key, v] : o.items())
				if (key != "name" && key != "item" && key != "gives" && key != "note") return where + ": unknown key '" + key + "'";
			StoneKind k;
			k.Id = id;
			k.Name = o.value("name", id);
			k.Item = o.value("item", "");
			if (k.Item.empty()) return where + ".item: the item a rock of it gives";
			if (const auto gives = o.find("gives"); gives != o.end())
			{
				if (!gives->is_object()) return where + ".gives: expected an object";
				for (const auto& [key, v] : gives->items())
				{
					static const std::set<std::string> kKeys = { "warmth", "culture", "rest", "healing", "defense", "storeCap", "keep", "mood" };
					if (!kKeys.count(key)) return where + ".gives: unknown key '" + key + "'";
				}
				EnsembleGives& g = k.Gives;
				float cap = 0.0f;
				std::string error;
				if (!Number(*gives, "warmth", g.Warmth, 0.0f, 5.0f, error, where + ".gives") || !Number(*gives, "culture", g.Culture, 0.0f, 5.0f, error, where + ".gives")
					|| !Number(*gives, "rest", g.Rest, 0.0f, 5.0f, error, where + ".gives") || !Number(*gives, "healing", g.Healing, 0.0f, 10.0f, error, where + ".gives")
					|| !Number(*gives, "defense", g.Defense, 0.0f, 10.0f, error, where + ".gives") || !Number(*gives, "storeCap", cap, 0.0f, 1000.0f, error, where + ".gives")
					|| !Number(*gives, "keep", g.Keep, 0.05f, 1.0f, error, where + ".gives") || !Number(*gives, "mood", g.Mood, 1.0f, 2.0f, error, where + ".gives"))
					return error;
				g.StoreCap = static_cast<int>(cap);
			}
			r.Kinds[id] = std::move(k);
		}
		live = std::move(r);
		return {};
	}

	const MasonryRules& DefaultMasonryRules()
	{
		static const MasonryRules rules = ShippedSection<MasonryRules>([](const std::string& doc, MasonryRules& r) { return LoadMasonryRules(doc, r); });
		return rules;
	}

	BuildingStone StoneOfBuilding(const MasonryRules& rules, const std::function<float(const std::string& item)>& built)
	{
		BuildingStone s;
		float total = built("stone"), best = 0.0f;
		std::set<std::string> counted = { "stone" };
		for (const auto& [id, k] : rules.Kinds)   // (id order: ties go to the first)
		{
			if (!counted.insert(k.Item).second) continue;
			const float n = built(k.Item);
			total += n;
			if (n > best && GivesAnything(k.Gives)) { best = n; s.Kind = &k; }
		}
		s.Units = static_cast<int>(std::lround(total));
		s.Share = total > 0.0f ? best / total : 0.0f;
		if (!s.Kind) s.Share = 0.0f;
		return s;
	}

	BuildingStone StoneOfBuilding(const MasonryRules& rules, const AbilitySystemComponent& building)
	{
		const AttributeSet& at = building.Attributes();
		return StoneOfBuilding(rules, [&](const std::string& item)
		{
			const std::string name = "Built." + item;
			return at.Has(name) ? at.Base(name) : 0.0f;
		});
	}

	EnsembleGives GivesAt(const EnsembleGives& g, float share)
	{
		const float t = std::clamp(share, 0.0f, 1.0f);
		EnsembleGives o;
		o.Warmth = g.Warmth * t;
		o.Culture = g.Culture * t;
		o.Rest = g.Rest * t;
		o.Healing = g.Healing * t;
		o.Defense = g.Defense * t;
		o.StoreCap = static_cast<int>(std::lround(static_cast<float>(g.StoreCap) * t));
		o.Keep = 1.0f + (g.Keep - 1.0f) * t;
		o.Mood = 1.0f + (g.Mood - 1.0f) * t;
		o.Build = 1.0f + (g.Build - 1.0f) * t;
		return o;
	}

	const MasonryRules& ClanMasonry::Rules() const { return m_Rules ? *m_Rules : DefaultMasonryRules(); }

	const std::vector<ClanMasonry::Piece>& ClanMasonry::Pieces(const TribeContext& ctx) const
	{
		if (!ctx.World.Buildings || !ctx.World.Gameplay) { m_Cache.clear(); return m_Cache; }
		const MasonryRules& rules = Rules();
		if (rules.Kinds.empty()) { m_Cache.clear(); return m_Cache; }
		if (m_At >= 0.0 && ctx.Time >= m_At && ctx.Time - m_At < 1.0) return m_Cache;
		m_At = ctx.Time;
		m_Cache.clear();
		for (const TribePlaced& p : ctx.Do.Placements())
		{
			if (!p.State.Done || !p.Def) continue;
			const AbilitySystemComponent* a = ctx.World.Gameplay->Find(p.Name);
			if (!a) continue;
			Piece piece;
			piece.Stone = StoneOfBuilding(rules, *a);
			if (!piece.Stone.Kind) continue;
			piece.Name = p.Name;
			piece.Building = p.Def->Id;
			piece.Pos = p.Pos;
			piece.Reach = p.Def->Radius() + 3.0f;
			piece.Store = p.Def->StoreCap > 0 || p.Def->FoodCap > 0 || !p.Def->Store.empty();
			piece.Gives = GivesAt(piece.Stone.Kind->Gives, piece.Stone.Share);
			m_Cache.push_back(std::move(piece));
		}
		return m_Cache;
	}

	EnsembleGives ClanMasonry::Bonus(const TribeContext& ctx) const
	{
		EnsembleGives g;
		for (const Piece& p : Pieces(ctx))
		{
			g.Defense += p.Gives.Defense;
			g.Mood *= p.Gives.Mood;
			if (!p.Store) continue;
			g.StoreCap += p.Gives.StoreCap;
			g.Keep = std::min(g.Keep, p.Gives.Keep);
		}
		return g;
	}

	const ClanMasonry::Piece* ClanMasonry::Of(const TribeContext& ctx, const std::string& name) const
	{
		for (const Piece& p : Pieces(ctx)) if (p.Name == name) return &p;
		return nullptr;
	}

	std::string ClanMasonry::Report(const TribeContext& ctx) const
	{
		std::string s;
		char b[64];
		for (const Piece& p : Pieces(ctx))
		{
			std::snprintf(b, sizeof b, " %.0f%% of %d", static_cast<double>(100.0f * p.Stone.Share), p.Stone.Units);
			s += p.Name + " (" + p.Building + "): " + p.Stone.Kind->Id + b + " - " + DescribeGives(p.Gives) + "\n";
		}
		const EnsembleGives total = Bonus(ctx);
		s += Pieces(ctx).empty() ? std::string("no building of a kind of stone\n") : "the clan: " + DescribeGives(total) + "\n";
		return s;
	}
}
