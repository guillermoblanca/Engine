// T427: the numbers of the tools and the genes for the colony's screen (ColonyNumbers.h). The formulas are copies of the simulation's, each
// with the line it copies: if one of those changes, this file changes with it.
#include "ColonyNumbers.h"
#include "Lang.h"
#include "GB/Game/Skills.h"
#include "GB/Game/Society.h"
#include "GB/Gameplay/Combat.h"
#include "GB/Gameplay/GameplayTag.h"
#include "GB/Gameplay/Items.h"
#include "GB/Gameplay/Techs.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <tuple>

namespace GB::Editor
{
	namespace
	{
		// Society.cpp:32: a gene (or trait) v in 0..1 with a bias b: an average one is untouched, one at 1 gets 1 + b, one at 0 gets 1 - b
		float Centred(float b, float v) { return 1.0f + b * (2.0f * v - 1.0f); }

		// a factor as a signed percent: 1.088 -> "+9 %"
		std::string Pct(float factor)
		{
			const long p = std::lround((static_cast<double>(factor) - 1.0) * 100.0);
			return std::string(p < 0 ? "-" : "+") + std::to_string(std::labs(p)) + " %";
		}
		std::string Signed(int n) { return std::string(n < 0 ? "-" : "+") + std::to_string(std::abs(n)); }

		std::string Joined(const std::vector<std::string>& parts, const char* sep)
		{
			std::string s;
			for (const std::string& p : parts) s += (s.empty() ? "" : sep) + p;
			return s;
		}

		bool CarriesTag(const ItemDef& d, const std::string& tag)
		{
			return !tag.empty() && std::any_of(d.Tags.begin(), d.Tags.end(), [&](const std::string& t) { return GameplayTag::TagMatches(tag, t); });
		}

		bool Farming(const NumbersData& data, const ItemDef& d) { return CarriesTag(d, data.Farming); }

		std::string ItemWord(const Lang& L, const NumbersData& data, const std::string& id)
		{
			const ItemDef* d = data.Items ? data.Items->Find(id) : nullptr;
			return L.Name("item", id, d && !d->Name.empty() ? d->Name : std::string());
		}

		// Resources.cpp:494-512: the power wears the hardness down first (strikes = 1 + max(0, hardness - power)); what is left adds units
		GatherStroke Stroke(int hardness, int perGather, int power)
		{
			GatherStroke s;
			s.Strikes = 1 + std::max(0, hardness - std::max(0, power));
			s.Units = std::max(1, perGather) + std::max(0, std::max(0, power) - std::max(0, hardness));
			return s;
		}

		// The kinds of node a tool works (a node asks a tool its tag carries), once each: hardness, units a gather by itself, the item.
		struct NodeKind { int Hardness = 0, PerGather = 1; std::string Item; };
		std::vector<NodeKind> KindsFor(const NumbersData& data, const ItemDef& tool)
		{
			std::set<std::tuple<int, int, std::string>> seen;
			if (data.Nodes)
				for (const auto& [id, n] : *data.Nodes)
					if (!n.Decor && !n.Item.empty() && CarriesTag(tool, n.RequiresTag)) seen.insert({ std::max(0, n.Hardness), std::max(1, n.PerGather), n.Item });
			std::vector<NodeKind> out;
			for (const auto& [h, per, item] : seen) out.push_back({ h, per, item });
			return out;
		}

		// the items of some kinds, named once each, at most `most` ("wood", "stone, flint")
		std::string ItemsOf(const Lang& L, const NumbersData& data, const std::vector<std::string>& ids, size_t most = 3)
		{
			std::vector<std::string> words;
			for (const std::string& id : ids)
				if (const std::string w = ItemWord(L, data, id); std::find(words.begin(), words.end(), w) == words.end() && words.size() < most) words.push_back(w);
			return Joined(words, ", ");
		}

		bool Better(const ItemDef& a, const ItemDef& b)   // as Inventory::BestTool weighs them
		{
			return a.Power != b.Power ? a.Power > b.Power : a.Speed != b.Speed ? a.Speed > b.Speed : a.Id < b.Id;
		}
	}

	std::string ToolFamilyOf(const ItemDef& d)
	{
		for (const std::string& tag : d.Tags)
			if (tag.rfind("Item.Tool.", 0) == 0 || tag.rfind("Item.Weapon.", 0) == 0) return ToolFamily(tag);
		return {};
	}

	std::vector<const ItemDef*> ToolLadder(const ItemLibrary& items, const std::string& family)
	{
		std::vector<const ItemDef*> out;
		if (family.empty()) return out;
		for (const std::string& id : items.Ids())
			if (const ItemDef* d = items.Find(id); d && ToolFamilyOf(*d) == family) out.push_back(d);
		std::sort(out.begin(), out.end(), [](const ItemDef* a, const ItemDef* b)
		{
			return a->Power != b->Power ? a->Power < b->Power : a->Speed != b->Speed ? a->Speed < b->Speed : a->Id < b->Id;
		});
		return out;
	}

	GatherStroke StrokeOf(const ResourceNodeDef& node, int power) { return Stroke(node.Hardness, node.PerGather, power); }

	std::string ToolGainLine(const Lang& L, const NumbersData& data, const ItemDef& tool, const ItemDef* than)
	{
		const std::string name = Lang::Cap(ItemWord(L, data, tool.Id));
		const bool farm = Farming(data, tool);
		const std::vector<NodeKind> kinds = farm ? std::vector<NodeKind>() : KindsFor(data, tool);
		if (!than)
		{
			if (farm) return L.Text("{0}: without one the fields cannot be tilled", name);   // (ClanLogistics.cpp:594: till asks the hoe)
			std::vector<std::string> ids;
			for (const NodeKind& k : kinds) ids.push_back(k.Item);
			if (ids.empty()) return L.Text("{0}: the base tool of its kind", name);
			return L.Text("{0}: without a tool of its kind no {1} can be had", name, ItemsOf(L, data, ids));
		}
		std::vector<std::string> parts;
		if (!farm)
		{
			// the swing's speed (AbilityTasks.cpp:34)
			const float r = tool.Speed / std::max(than->Speed, 0.01f);
			if (std::lround((r - 1.0f) * 100.0f) != 0) parts.push_back(L.Text("strokes {0} faster", Pct(r)));
			// the units of a stroke on the soft nodes, and the strikes on the hard ones, grouped by what changes
			std::map<int, std::vector<std::string>> units;                       // units more -> items
			std::map<std::pair<int, int>, std::vector<std::string>> strikes;     // (strikes with it, without) -> items
			for (const NodeKind& k : kinds)
			{
				const GatherStroke a = Stroke(k.Hardness, k.PerGather, tool.Power), b = Stroke(k.Hardness, k.PerGather, than->Power);
				if (a.Units != b.Units) units[a.Units - b.Units].push_back(k.Item);
				if (a.Strikes != b.Strikes) strikes[{ a.Strikes, b.Strikes }].push_back(k.Item);
			}
			// (one line: the first two of each, two items named each; the encyclopedia's "Power" line has them all)
			int shown = 0;
			for (const auto& [n, items] : units) if (shown++ < 2) parts.push_back(L.Text("{0} of {1} a stroke", Signed(n), ItemsOf(L, data, items, 2)));
			shown = 0;
			for (auto it = strikes.rbegin(); it != strikes.rend(); ++it)   // (the hardest first: where it changes most)
				if (shown++ < 2)
					parts.push_back(it->first.first == 1 ? L.Text("{0}: 1 strike instead of {1}", ItemsOf(L, data, it->second, 2), it->first.second)
						: L.Text("{0}: {1} strikes instead of {2}", ItemsOf(L, data, it->second, 2), it->first.first, it->first.second));
		}
		else if (tool.Power != than->Power) parts.push_back(L.Text("{0} of the crop a plot", Signed(tool.Power - than->Power)));   // (ClanLogistics.cpp:744)
		const std::string other = ItemWord(L, data, than->Id);
		if (parts.empty()) return L.Text("{0} against {1}: no better", name, other);
		return L.Text("{0} against {1}: {2}", name, other, Joined(parts, ", "));
	}

	std::string ToolGainFor(const Lang& L, const NumbersData& data, const ItemDef& tool, const Inventory* bag)
	{
		if (!data.Items) return {};
		const std::string family = ToolFamilyOf(tool);
		if (family.empty()) return {};
		if (bag)
			if (const ItemDef* mine = bag->BestTool(*data.Items, family); mine && mine->Id != tool.Id) return ToolGainLine(L, data, tool, mine);
		const std::vector<const ItemDef*> ladder = ToolLadder(*data.Items, family);
		if (!ladder.empty() && ladder.front()->Id != tool.Id) return ToolGainLine(L, data, tool, ladder.front());
		return L.Text("{0}: the base tool of its kind", Lang::Cap(ItemWord(L, data, tool.Id)));
	}

	std::string ToolGainForClan(const Lang& L, const NumbersData& data, const ItemDef& tool, const std::vector<const Inventory*>& bags, const Inventory* store)
	{
		if (!data.Items) return {};
		const std::string family = ToolFamilyOf(tool);
		if (family.empty()) return {};
		const ItemDef* weakest = nullptr;
		bool lacking = false;
		for (const Inventory* bag : bags)
		{
			const ItemDef* best = bag ? bag->BestTool(*data.Items, family) : nullptr;
			if (!best) { lacking = true; continue; }
			if (!weakest || Better(*weakest, *best)) weakest = best;
		}
		// one without any takes the store's best at the camp (ClanLogistics.cpp:111-131): that is the one it would stand for
		if (lacking)
			if (const ItemDef* kept = store ? store->BestTool(*data.Items, family) : nullptr) { if (!weakest || Better(*weakest, *kept)) weakest = kept; lacking = false; }
		if (lacking || !weakest) return ToolGainLine(L, data, tool, nullptr);
		if (weakest->Id == tool.Id) return L.Text("{0}: each of them carries one already", Lang::Cap(ItemWord(L, data, tool.Id)));
		return ToolGainLine(L, data, tool, weakest);
	}

	float ToolRate(const NumbersData& data, const ItemDef& tool)
	{
		if (Farming(data, tool)) return 1.0f + static_cast<float>(std::max(0, tool.Power));   // (its speed is not read in the fields: the crop a plot)
		const std::vector<NodeKind> kinds = KindsFor(data, tool);
		if (kinds.empty()) return tool.Speed;
		float sum = 0.0f;
		for (const NodeKind& k : kinds)
		{
			const GatherStroke s = Stroke(k.Hardness, k.PerGather, tool.Power);
			sum += static_cast<float>(s.Units) / static_cast<float>(s.Strikes);
		}
		return tool.Speed * sum / static_cast<float>(kinds.size());
	}

	std::vector<std::string> ToolFacts(const Lang& L, const NumbersData& data, const ItemDef& tool)
	{
		std::vector<std::string> out;
		if (!data.Items) return out;
		const std::string family = ToolFamilyOf(tool);
		const std::vector<const ItemDef*> ladder = ToolLadder(*data.Items, family);
		const bool farm = Farming(data, tool);
		const ItemDef* base = ladder.empty() ? nullptr : ladder.front();
		const ItemDef* before = nullptr;
		for (size_t i = 1; i < ladder.size(); ++i) if (ladder[i]->Id == tool.Id) before = ladder[i - 1];
		// against the plainest of its kind and the one before it
		if (!base || base->Id == tool.Id) out.push_back(L.Text("The base tool of its kind: the others are measured against it"));
		else
		{
			out.push_back(ToolGainLine(L, data, tool, base));
			if (before && before->Id != base->Id) out.push_back(ToolGainLine(L, data, tool, before));
		}
		// the pace: the swing's speed (the pause between two strokes is the person's)
		if (!farm) out.push_back(L.Text("Pace: each stroke x{0} (the swing; the pause between strokes is the person's)", L.Num(tool.Speed, 2)));
		else if (std::lround(tool.Speed * 100.0f) != 100) out.push_back(L.Text("Pace x{0}: it does not change the work of the fields yet", L.Num(tool.Speed, 2)));
		// the power, kind of node by kind of node (or the crop a plot)
		if (farm) { if (tool.Power > 0) out.push_back(L.Text("Power {0}: {1} of the crop a plot", tool.Power, Signed(tool.Power))); }
		else
		{
			std::map<int, std::vector<std::string>> soft;                         // units a stroke -> items
			std::map<std::pair<int, int>, std::vector<std::string>> hard;         // (strikes, units) -> items
			for (const NodeKind& k : KindsFor(data, tool))
			{
				const GatherStroke s = Stroke(k.Hardness, k.PerGather, tool.Power);
				if (s.Strikes == 1) soft[s.Units].push_back(k.Item);
				else hard[{ s.Strikes, s.Units }].push_back(k.Item);
			}
			std::vector<std::string> parts;
			for (const auto& [n, items] : soft) parts.push_back(L.Text("{0} of {1} a stroke", n, ItemsOf(L, data, items, 4)));
			for (const auto& [su, items] : hard) parts.push_back(L.Text("{0}: {1} strikes for {2}", ItemsOf(L, data, items, 4), su.first, su.second));
			if (!parts.empty()) out.push_back(L.Text("Power {0}: {1}", tool.Power, Joined(parts, "; ")));
		}
		// in a fight (Combat.cpp:476): the weapon its tag makes it, and the damage its power adds
		if (data.Combat)
		{
			float best = -1.0f, plain = -1.0f;
			for (const auto& [id, w] : data.Combat->Weapons)
				if (!w.Tag.empty() && CarriesTag(tool, w.Tag))
				{
					best = std::max(best, w.Damage + w.Power * static_cast<float>(tool.Power));
					if (base) plain = std::max(plain, w.Damage + w.Power * static_cast<float>(base->Power));
				}
			if (best >= 0.0f)
			{
				if (!base || base->Id == tool.Id || std::lround(best) == std::lround(plain)) out.push_back(L.Text("In a fight: {0} damage a blow", L.Num(best, 0)));
				else out.push_back(L.Text("In a fight: {0} damage a blow ({1} with {2})", L.Num(best, 0), L.Num(plain, 0), ItemWord(L, data, base->Id)));
			}
		}
		return out;
	}

	std::set<std::string> GatherFamilies(const SkillRules& skills, const std::map<std::string, ResourceNodeDef>& nodes)
	{
		std::set<std::string> out;
		for (const auto& [id, def] : nodes)
			if (const std::string f = SkillFamily(skills, id, &nodes); !f.empty()) out.insert(f);
		return out;
	}

	std::vector<GeneNumbers> GeneLines(const Lang& L, const SocietyRules& rules, const TechTree* tree, const std::set<std::string>& gatherFamilies,
		bool fights, const Person& p)
	{
		// the word of what a bias names: a family of work ("woodcutting") or an option of the brain ("explore")
		auto word = [&](const std::string& key)
		{
			const std::string skill = L.Name("skill", key, "-");
			return skill != "-" ? skill : L.Name("option", key, key);
		};
		// the biases of a map, the same factor joined ("woodcutting, mining: pace +9 %")
		auto grouped = [&](const std::map<std::string, float>& biases, float v, const char* tpl, const std::set<std::string>* live, const char* deadTpl)
		{
			std::vector<std::string> out;
			std::vector<std::pair<std::string, std::vector<std::string>>> by;   // (percent, dead?) -> words, in the data's order
			for (const auto& [key, b] : biases)
			{
				const bool dead = live && !live->count(key);
				const std::string at = Pct(Centred(b, v)) + (dead ? "!" : "");
				auto it = std::find_if(by.begin(), by.end(), [&](const auto& e) { return e.first == at; });
				if (it == by.end()) by.push_back({ at, { word(key) } });
				else it->second.push_back(word(key));
			}
			for (const auto& [at, words] : by)
			{
				const bool dead = at.back() == '!';
				const std::string pct = dead ? at.substr(0, at.size() - 1) : at;
				out.push_back(L.Text(dead ? deadTpl : tpl, Joined(words, ", "), pct));
			}
			return out;
		};
		auto add = [](std::vector<std::string>& to, std::vector<std::string> more) { to.insert(to.end(), more.begin(), more.end()); };
		std::vector<GeneNumbers> out, traits;
		for (const auto& [id, v] : p.Genes)
		{
			GeneNumbers g;
			g.Gene = id;
			g.Value = v;
			if (const auto def = rules.Genes.find(id); def != rules.Genes.end())
			{
				add(g.Parts, grouped(def->second.Pace, v, "{0}: pace {1}", &gatherFamilies, "{0}: pace {1} (no effect yet)"));   // Society.cpp:252, Tribe.cpp:2014
				add(g.Parts, grouped(def->second.Learn, v, "{0}: learns {1}", nullptr, ""));                                       // Society.cpp:233
				add(g.Parts, grouped(def->second.Effects, v, "keener to {0} {1}", nullptr, ""));                                   // Society.cpp:278
			}
			if (id == "longevity" && rules.Life.Longevity != 0.0f)   // Society.cpp:331
			{
				const float limit = std::max(rules.Life.MaxAge + rules.Life.Longevity * (2.0f * v - 1.0f), rules.Life.ElderFrom + 1.0f);
				g.Parts.push_back(L.Text("lives {0} years at most", L.Num(limit, 0)));
			}
			if (tree && !tree->Rules.IntellectGene.empty() && id == tree->Rules.IntellectGene && !tree->Techs.empty())   // Knowledge.cpp:125, Techs.cpp:123
			{
				int reach = 0;
				for (const auto& [tech, def] : tree->Techs) if (Complexity(*tree, tech) <= v + 1e-6f) ++reach;
				g.Parts.push_back(L.Text("works out on its own the ideas of complexity up to {0} ({1} of {2}); harder ones it learns slower, down to x{3}",
					L.Num(v, 2), reach, static_cast<int>(tree->Techs.size()), L.Num(tree->Rules.GraspFloor, 2)));
			}
			if (fights && (id == "strength" || id == "endurance" || id == "dexterity")) g.Parts.push_back(L.Text("also in a fight"));   // TribeConflict.cpp:61-63
			const auto trait = rules.Traits.find(id);
			if (trait != rules.Traits.end())
			{
				// a personality gene: the trait grows from it and from the upbringing (Society.h: Heritability); the trait is what the brain reads
				const auto tv = p.Traits.find(id);
				const float t = tv != p.Traits.end() ? tv->second : v;
				g.Parts.push_back(L.Text("the root of its {0} ({1} with its upbringing)", L.Name("gene", id, id), L.Num(t, 2)));
				add(g.Parts, grouped(trait->second.Effects, t, "keener to {0} {1}", nullptr, ""));
			}
			if (g.Parts.empty()) g.Parts.push_back(L.Text("no effect yet"));
			(trait != rules.Traits.end() ? traits : out).push_back(std::move(g));
		}
		out.insert(out.end(), traits.begin(), traits.end());
		return out;
	}
}

// ------------------------------------------------------------------ the editor's side: the data of the clan and the commands
#include "EditorApp.h"
#include "GB/Game/Tribe.h"

namespace GB::Editor
{
	NumbersData EditorApp::NumbersOf(const Tribe* t) const
	{
		NumbersData d;
		d.Items = &m_Items;
		d.Nodes = t && !t->NodeDefs().empty() ? &t->NodeDefs() : &m_NodeDefs;
		d.Farming = t ? t->Config.Econ.Farming.ToolTag : EconomyRules().Farming.ToolTag;
		d.Combat = t && t->Combat() ? &t->Combat()->Rules : nullptr;
		return d;
	}

	std::vector<const Inventory*> EditorApp::TradeBags(const Tribe& t, const std::string& family) const
	{
		// who would carry it: the living whose trade's tool is of that kind (as Production.cpp:211-220 counts them); none: every living one
		std::vector<const Inventory*> trade, all;
		for (const TribeMember& m : t.Members())
		{
			if (m.Dead || !m.Body) continue;
			all.push_back(&m.Body->Bag());
			if (const auto r = t.Config.Roles.find(m.Role); r != t.Config.Roles.end() && !r->second.ToolTag.empty() && ToolFamily(r->second.ToolTag) == family)
				trade.push_back(&m.Body->Bag());
		}
		return trade.empty() ? all : trade;
	}

	CommandResult EditorApp::NumbersCommand(const std::vector<std::string>& a)
	{
		const Tribe* t = ColonyTribe();
		if (!t) return { false, "no colony: director colony on, and a world with clans" };
		Lang english;   // (the commands answer in the code's English)
		const NumbersData data = NumbersOf(t);
		auto spaced = [](std::string s) { for (char& c : s) if (c == '_') c = ' '; return s; };
		if (a[0] == "card")   // `colony card unfold|fold <family|memories|genes>`: the folded parts of the person's card, on the next frame
		{
			if (a.size() < 3 || (a[1] != "unfold" && a[1] != "fold")) return { false, "usage: colony card unfold|fold <family|memories|genes>" };
			m_Colony.CardFold[a[2]] = a[1] == "unfold";
			return { true, "card: " + a[2] + (a[1] == "unfold" ? " unfolded" : " folded") };
		}
		if (a[0] == "genes")
		{
			if (a.size() < 2) return { false, "usage: colony genes <person>" };
			const std::string name = spaced(a[1]);
			const Person* p = t->People().Find(name);
			if (!p) return { false, "no person '" + name + "' in the clan" };
			std::string s = "genes of " + name + ":";
			for (const GeneNumbers& g : GeneLines(english, t->Config.Society, t->Knowledge().Techs(), GatherFamilies(t->Config.Work.Skills, *data.Nodes), t->Combat() != nullptr, *p))
				s += "\n  " + g.Gene + " " + english.Num(g.Value, 2) + ": " + [&]() { std::string j; for (const std::string& x : g.Parts) j += (j.empty() ? "" : "; ") + x; return j; }();
			return { true, s };
		}
		// toolinfo <item> [for <person>|clan]
		if (a.size() < 2) return { false, "usage: colony toolinfo <item> [for <person>|clan]" };
		const ItemDef* tool = m_Items.Find(a[1]);
		if (!tool) return { false, "no item '" + a[1] + "'" };
		const std::string family = ToolFamilyOf(*tool);
		if (family.empty()) return { false, a[1] + " is no tool" };
		std::string s = "tool " + tool->Id + " (" + family + ", power " + std::to_string(tool->Power) + ", speed " + english.Num(tool->Speed, 2) + "):";
		for (const std::string& f : ToolFacts(english, data, *tool)) s += "\n  " + f;
		if (a.size() >= 4 && a[2] == "for")
		{
			const std::string name = spaced(a[3]);
			const TribeMember* m = t->FindMember(name);
			if (!m || !m->Body) return { false, "no person '" + name + "' in the clan" };
			s += "\n  for " + name + ": " + ToolGainFor(english, data, *tool, &m->Body->Bag());
		}
		else if (a.size() >= 3 && a[2] == "clan") s += "\n  for the clan: " + ToolGainForClan(english, data, *tool, TradeBags(*t, family), &t->Store());
		return { true, s };
	}
}
