// Building ensembles (see Ensembles.h).
#include "GB/Game/Ensembles.h"
#include "GB/Gameplay/ShippedContent.h"
#include <algorithm>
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

		bool InSlot(const std::vector<std::string>& slot, const std::string& id) { return std::find(slot.begin(), slot.end(), id) != slot.end(); }

		std::string Fixed(float v, const char* format)
		{
			char b[32];
			std::snprintf(b, sizeof b, format, static_cast<double>(v));
			return b;
		}
	}

	const EnsembleDef* EnsembleRules::Find(const std::string& id) const
	{
		for (const EnsembleDef& d : Sets) if (d.Id == id) return &d;
		return nullptr;
	}

	std::string LoadEnsembleRules(const std::string& json, EnsembleRules& live)
	{
		const Json doc = Json::parse(json, nullptr, false);
		if (doc.is_discarded() || !doc.is_object()) return "the content is not a JSON object";
		const auto section = doc.find("ensembles");
		if (section == doc.end()) return {};
		if (!section->is_object()) return "ensembles: expected an object of id -> set";
		EnsembleRules r = live;
		std::string error;
		for (const auto& [id, o] : section->items())
		{
			const std::string where = "ensembles." + id;
			if (!o.is_object()) return where + ": expected an object";
			for (const auto& [key, v] : o.items())
				if (key != "name" && key != "within" && key != "slots" && key != "gives" && key != "note") return where + ": unknown key '" + key + "'";
			EnsembleDef d;
			d.Id = id;
			d.Name = o.value("name", id);
			if (!Number(o, "within", d.Within, 1.0f, 200.0f, error, where)) return error;
			const auto slots = o.find("slots");
			if (slots == o.end() || !slots->is_array() || slots->size() < 2) return where + ".slots: expected a list of at least two slots";
			for (const Json& s : *slots)
			{
				if (!s.is_array() || s.empty()) return where + ".slots: each slot is a non-empty list of building ids";
				std::vector<std::string> slot;
				for (const Json& b : s)
				{
					if (!b.is_string() || b.get<std::string>().empty()) return where + ".slots: a building id is a non-empty string";
					slot.push_back(b.get<std::string>());
				}
				d.Slots.push_back(std::move(slot));
			}
			const auto gives = o.find("gives");
			if (gives == o.end() || !gives->is_object() || gives->empty()) return where + ".gives: expected an object of what it gives";
			for (const auto& [key, v] : gives->items())
			{
				static const std::set<std::string> kKeys = { "warmth", "culture", "rest", "healing", "defense", "storeCap", "keep", "mood", "build" };
				if (!kKeys.count(key)) return where + ".gives: unknown key '" + key + "'";
			}
			EnsembleGives& g = d.Gives;
			float cap = 0.0f;
			if (!Number(*gives, "warmth", g.Warmth, 0.0f, 5.0f, error, where + ".gives") || !Number(*gives, "culture", g.Culture, 0.0f, 5.0f, error, where + ".gives")
				|| !Number(*gives, "rest", g.Rest, 0.0f, 5.0f, error, where + ".gives") || !Number(*gives, "healing", g.Healing, 0.0f, 10.0f, error, where + ".gives")
				|| !Number(*gives, "defense", g.Defense, 0.0f, 10.0f, error, where + ".gives") || !Number(*gives, "storeCap", cap, 0.0f, 1000.0f, error, where + ".gives")
				|| !Number(*gives, "keep", g.Keep, 0.05f, 1.0f, error, where + ".gives") || !Number(*gives, "mood", g.Mood, 1.0f, 2.0f, error, where + ".gives")
				|| !Number(*gives, "build", g.Build, 1.0f, 3.0f, error, where + ".gives"))
				return error;
			g.StoreCap = static_cast<int>(cap);
			const auto old = std::find_if(r.Sets.begin(), r.Sets.end(), [&](const EnsembleDef& e) { return e.Id == id; });
			if (old != r.Sets.end()) *old = std::move(d);
			else r.Sets.push_back(std::move(d));
		}
		live = std::move(r);
		return {};
	}

	const EnsembleRules& DefaultEnsembleRules()
	{
		static const EnsembleRules rules = ShippedSection<EnsembleRules>([](const std::string& doc, EnsembleRules& r) { return LoadEnsembleRules(doc, r); });
		return rules;
	}

	namespace
	{
		// Every group of `pieces` for `def`: one for each piece and each slot it fills (its anchor), the other slots filled with the nearest
		// distinct piece within reach. In the order of the pieces and the slots.
		std::vector<EnsembleState> Groups(const EnsembleDef& def, const std::vector<EnsemblePiece>& pieces, bool openToo)
		{
			std::vector<EnsembleState> out;
			const auto counts = [&](const EnsemblePiece& p) { return p.Done || openToo; };
			for (size_t a = 0; a < pieces.size(); ++a)
			{
				const EnsemblePiece& anchor = pieces[a];
				if (!counts(anchor)) continue;
				for (size_t s = 0; s < def.Slots.size(); ++s)
				{
					if (!InSlot(def.Slots[s], anchor.Id)) continue;
					EnsembleState st;
					st.Def = &def;
					st.Filled.assign(def.Slots.size(), std::string());
					st.Filled[s] = anchor.Name;
					st.Have = 1;
					st.Centre = anchor.Pos;
					st.Anchor = anchor.Name;
					std::vector<bool> used(pieces.size(), false);
					used[a] = true;
					for (size_t o = 0; o < def.Slots.size(); ++o)
					{
						if (o == s) continue;
						int pick = -1;
						float nearest = def.Within + 1e-4f;
						for (size_t k = 0; k < pieces.size(); ++k)
						{
							const EnsemblePiece& p = pieces[k];
							if (used[k] || !counts(p) || !InSlot(def.Slots[o], p.Id)) continue;
							const float d = glm::distance(p.Pos, anchor.Pos);
							if (d <= nearest && (pick < 0 || d < nearest || p.Name < pieces[static_cast<size_t>(pick)].Name)) { nearest = d; pick = static_cast<int>(k); }
						}
						if (pick < 0) continue;
						used[static_cast<size_t>(pick)] = true;
						st.Filled[o] = pieces[static_cast<size_t>(pick)].Name;
						++st.Have;
					}
					st.Complete = st.Have == static_cast<int>(def.Slots.size());
					out.push_back(std::move(st));
				}
			}
			return out;
		}
	}

	EnsembleState EvaluateEnsemble(const EnsembleDef& def, const std::vector<EnsemblePiece>& pieces, bool openToo)
	{
		EnsembleState best;
		best.Def = &def;
		best.Filled.assign(def.Slots.size(), std::string());
		for (const EnsembleState& g : Groups(def, pieces, openToo))   // (the most slots filled; ties: the anchor's name)
			if (best.Have == 0 || g.Have > best.Have || (g.Have == best.Have && g.Anchor < best.Anchor)) best = g;
		best.Complete = !def.Slots.empty() && best.Have == static_cast<int>(def.Slots.size());
		return best;
	}

	std::vector<EnsembleState> EvaluateEnsembles(const EnsembleRules& rules, const std::vector<EnsemblePiece>& pieces, bool openToo)
	{
		std::vector<EnsembleState> out;
		out.reserve(rules.Sets.size());
		for (const EnsembleDef& d : rules.Sets) out.push_back(EvaluateEnsemble(d, pieces, openToo));
		return out;
	}

	EnsembleGives CombinedGives(const std::vector<EnsembleState>& states)
	{
		EnsembleGives g;
		for (const EnsembleState& s : states)
		{
			if (!s.Complete || !s.Def) continue;
			const EnsembleGives& e = s.Def->Gives;
			g.Warmth += e.Warmth;
			g.Culture += e.Culture;
			g.Rest += e.Rest;
			g.Healing += e.Healing;
			g.Defense += e.Defense;
			g.StoreCap += e.StoreCap;
			g.Keep *= e.Keep;
			g.Mood *= e.Mood;
			g.Build *= e.Build;
		}
		return g;
	}

	std::string DescribeGives(const EnsembleGives& g)
	{
		std::string s;
		auto add = [&](const std::string& part) { s += (s.empty() ? "" : ", ") + part; };
		if (g.Warmth > 0.0f) add("warmth +" + Fixed(g.Warmth, "%.2f") + " around it");
		if (g.Culture > 0.0f) add("company +" + Fixed(g.Culture, "%.2f") + " around it");
		if (g.Rest > 0.0f) add("rest +" + Fixed(g.Rest, "%.2f") + " for who sleeps there");
		if (g.Healing > 0.0f) add("wounds heal +" + Fixed(g.Healing, "%.1f") + " there");
		if (g.Defense > 0.0f) add("defense +" + Fixed(g.Defense, "%.2f"));
		if (g.StoreCap > 0) add("+" + std::to_string(g.StoreCap) + " store cap");
		if (g.Keep < 1.0f) add("food keeps x" + Fixed(1.0f / g.Keep, "%.2f"));
		if (g.Mood > 1.0f) add("mood x" + Fixed(g.Mood, "%.2f"));
		if (g.Build > 1.0f) add("building x" + Fixed(g.Build, "%.2f"));
		return s.empty() ? std::string("nothing") : s;
	}

	std::map<std::string, EnsembleWish> EnsembleWishes(const EnsembleRules& rules, const std::vector<EnsemblePiece>& pieces)
	{
		std::map<std::string, EnsembleWish> out;
		for (const EnsembleDef& def : rules.Sets)
		{
			if (EvaluateEnsemble(def, pieces, true).Complete) continue;
			const int slots = static_cast<int>(def.Slots.size());
			// a slot may not be asked for: a site of it is open, or two of it already stand (a group that keeps falling apart is not chased for ever)
			std::vector<bool> askable(def.Slots.size(), false);
			for (size_t s = 0; s < def.Slots.size(); ++s)
			{
				int open = 0, done = 0;
				for (const EnsemblePiece& p : pieces)
					if (InSlot(def.Slots[s], p.Id)) (p.Done ? done : open) += 1;
				askable[s] = open == 0 && done < 2;
			}
			// the groups with the most slots filled first; each missing slot is asked for by the best group that may ask for it
			std::vector<EnsembleState> groups = Groups(def, pieces, true);
			std::stable_sort(groups.begin(), groups.end(), [](const EnsembleState& a, const EnsembleState& b) { return a.Have > b.Have; });
			std::vector<bool> asked(def.Slots.size(), false);
			for (const EnsembleState& st : groups)
				for (size_t s = 0; s < def.Slots.size(); ++s)
				{
					if (!st.Filled[s].empty() || !askable[s] || asked[s]) continue;
					asked[s] = true;
					const float urgency = 0.45f + 0.35f * static_cast<float>(st.Have) / static_cast<float>(slots);
					char why[200];
					if (st.Have + 1 == slots) std::snprintf(why, sizeof why, "it completes the set %s (%s)", def.Name.c_str(), def.Id.c_str());
					else std::snprintf(why, sizeof why, "for the set %s (%s): %d of %d", def.Name.c_str(), def.Id.c_str(), st.Have, slots);
					for (const std::string& id : def.Slots[s])
					{
						EnsembleWish& w = out[id];
						if (urgency > w.Urgency) w = { urgency, why, st.Centre, def.Within };
					}
				}
		}
		return out;
	}
}
