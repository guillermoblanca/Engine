// T413 (documentation/01_diseno/MODO_COLONIA.md, T413): the encyclopedia of the colony's screen ([Encyclopedia] on the bar, F1, a click on a
// name in a sheet). Every entry is made from the data the game plays, the pack's files (items, recipes, nodes, buildings, technologies, the
// animals of fauna/social/world, the hunts of combat, the crops, the diet, the work categories and trades, the needs): what it is, what it is
// for (recipes that take it, buildings that ask for it, what it gives) and how it is got (nodes and tools, recipes and stations, hunts,
// technologies), each name a link to its own entry. Only the sentences of "what it is" (and the nodes' names) are written, in
// assets/ui/codex.json by key, translated in assets/ui/lang/es.json.
// What the player's clan does not know yet (ARBOL_TECNICO §11.2.5, with the director's decision of 2026-12-11) shows its name and a hint of
// how to get it, and "?" for the rest; it fills in once the clan knows it: a technology a living member knows, a building such a technology
// opens, a node in the clan's memory, an item it has or had (its store, the bags, the chronicle's rows), can make, has seen in the wild or
// brought from a hunt, an animal it has hunted or has in sight.
// The UI decides nothing: every click queues `colony codex ...`, which the scripts run headless (`status` prints the page as the panel draws it).
#include "EditorApp.h"
#include "GameTheme.h"
#include "SceneEditor.h"
#include "UnknownTech.h"
#include "GB/Game/Tribe.h"
#include "GB/Gameplay/ShippedContent.h"
#include "GB/Gameplay/Techs.h"
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <fstream>
#include <imgui.h>
#include <map>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <vector>

namespace GB::Editor
{
	namespace
	{
		using Json = nlohmann::json;
		namespace T = GameTheme;

		Json ReadJson(const std::string& path)
		{
			std::ifstream in(path, std::ios::binary);
			if (!in) return Json();
			return Json::parse(in, nullptr, false);
		}

		std::string Spaced(std::string id) { for (char& c : id) if (c == '_') c = ' '; return id; }
		std::string Lower(std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
		std::string KindOf(const std::string& key) { const size_t c = key.find(':'); return c == std::string::npos ? std::string() : key.substr(0, c); }
		std::string IdOf(const std::string& key) { const size_t c = key.find(':'); return c == std::string::npos ? key : key.substr(c + 1); }

		// a number as the data has it: "4", "1.5", "0.05"
		std::string NumText(float v)
		{
			char s[32];
			if (std::fabs(v - std::round(v)) < 1e-3f) std::snprintf(s, sizeof s, "%ld", std::lround(v));
			else if (std::fabs(v * 10.0f - std::round(v * 10.0f)) < 1e-3f) std::snprintf(s, sizeof s, "%.1f", static_cast<double>(v));
			else std::snprintf(s, sizeof s, "%.2f", static_cast<double>(v));
			return s;
		}

		CodexRef Link(const std::string& key, int count = 0) { CodexRef r; r.Key = key; r.Count = count; return r; }
		CodexRef Word(const std::string& text, const char* kind = "ui") { CodexRef r; r.Text = text; r.Kind = kind; return r; }
		CodexRef Number(float v) { CodexRef r; r.Text = NumText(v); r.Number = true; return r; }
		CodexFact Fact(const std::string& tpl, std::vector<CodexArg> args = {}) { CodexFact f; f.Template = tpl; f.Args = std::move(args); return f; }

		float JNum(const Json& j, const char* key, float fallback = 0.0f) { const auto it = j.find(key); return it != j.end() && it->is_number() ? it->get<float>() : fallback; }
		std::string JStr(const Json& j, const char* key) { const auto it = j.find(key); return it != j.end() && it->is_string() ? it->get<std::string>() : std::string(); }
		std::vector<std::string> JStrs(const Json& j, const char* key)
		{
			std::vector<std::string> out;
			const auto it = j.find(key);
			if (it != j.end() && it->is_array()) for (const Json& s : *it) if (s.is_string()) out.push_back(s.get<std::string>());
			return out;
		}

		// a tag that asks for a kind of thing ("Item.Tool.Axe") is met by an item tagged with it or with something under it ("Item.Tool.Axe.Flint")
		bool TagMeets(const std::string& have, const std::string& asked)
		{
			return !asked.empty() && (have == asked || (have.size() > asked.size() && have.compare(0, asked.size(), asked) == 0 && have[asked.size()] == '.'));
		}

		const char* KindIcon(const std::string& kind)
		{
			if (kind == "building") return "build";
			if (kind == "tech") return "experiment";
			if (kind == "animal") return "hunt";
			if (kind == "node") return "gather";
			if (kind == "role") return "make";
			if (kind == "need") return "state.happy";
			return "collect";
		}

		// the basic needs of a person (AI/Needs.h, the names of Lang's "need" table) and their icon; Vigor is the strength they leave
		const std::vector<std::pair<std::string, std::string>>& BasicNeeds()
		{
			static const std::vector<std::pair<std::string, std::string>> kNeeds = {
				{ "Hunger", "state.hungry" }, { "Thirst", "state.thirsty" }, { "Rest", "state.tired" }, { "Warmth", "state.cold" },
				{ "Health", "state.wounded" }, { "Safety", "state.afraid" }, { "Company", "talk" }, { "Vigor", "state.full" } };
			return kNeeds;
		}

		// a kind of work of the patterns ("snare", "deliver") in the player's words
		std::string CodexWork(const std::string& kind)
		{
			static const std::map<std::string, std::string> kWords = {
				{ "hunt", "hunting" }, { "snare", "setting snares" }, { "fish", "fishing" }, { "build", "building" }, { "deliver", "carrying material to the works" },
				{ "haul", "hauling to the store" }, { "repair", "repairing" }, { "pave", "paving" }, { "earthwork", "earthworks" }, { "craft", "making tools" },
				{ "tool", "making tools" }, { "make", "making things" }, { "farm", "tending the fields" }, { "care", "caring for the sick and the wounded" },
				{ "fire", "keeping the fire" }, { "stoke", "keeping the fire" }, { "experiment", "trying things out to discover" }, { "teach", "teaching others" },
				{ "gather", "gathering anything" } };
			const auto it = kWords.find(kind);
			return it == kWords.end() ? Spaced(kind) : it->second;
		}

		const char* RoleIcon(const std::string& role)
		{
			if (role == "crafter") return "make";
			if (role == "builder") return "build";
			if (role == "farmer") return "till";
			if (role == "forager") return "gather";
			if (role == "miner") return "mine";
			if (role == "woodcutter") return "chop";
			return "make";
		}
	}

	// ------------------------------------------------------------------ the index, from the data
	void EditorApp::CodexBuild()
	{
		CodexIndex& ix = m_Codex.Index;
		ix = CodexIndex();
		ix.Built = true;
		const std::string dir = m_AssetRoot + "/data";
		const Json pack = ReadJson(dir + "/" + GamePack() + ".pack.json");
		if (!pack.is_object() || !pack.contains("files") || !pack["files"].is_array()) { ix.Error = "no " + dir + "/" + GamePack() + ".pack.json"; return; }
		// every file of the pack, its sections gathered as the game reads them
		Json items = Json::array(), recipes = Json::array(), nodes = Json::array(), techs = Json::array(), needs = Json::array(), crops = Json::array(), categories = Json::array();
		Json species = Json::object(), hunts = Json::object(), predators = Json::object(), diet = Json::object(), roles = Json::object(), interactives = Json::object();
		Json weapons = Json::object(), rites = Json::object(), traps = Json::object(), talks = Json::object(), worth = Json::object(), farming = Json::object();
		float daySeconds = 1200.0f;
		for (const Json& f : pack["files"])
		{
			if (!f.is_string()) continue;
			const Json doc = ReadJson(dir + "/" + f.get<std::string>());
			if (!doc.is_object()) continue;
			auto append = [&](Json& to, const Json& from) { if (from.is_array()) for (const Json& e : from) if (e.is_object()) to.push_back(e); };
			auto merge = [&](Json& to, const Json& from) { if (from.is_object()) for (auto it = from.begin(); it != from.end(); ++it) to[it.key()] = it.value(); };
			if (doc.contains("items")) append(items, doc["items"]);
			if (doc.contains("recipes")) append(recipes, doc["recipes"]);
			if (doc.contains("nodes")) append(nodes, doc["nodes"]);
			if (doc.contains("techs")) append(techs, doc["techs"]);
			if (doc.contains("needs")) append(needs, doc["needs"]);
			if (doc.contains("species")) merge(species, doc["species"]);
			if (doc.contains("roles")) merge(roles, doc["roles"]);
			if (doc.contains("interactives")) merge(interactives, doc["interactives"]);
			if (const auto c = doc.find("combat"); c != doc.end() && c->is_object())
			{
				if (c->contains("hunts")) merge(hunts, (*c)["hunts"]);
				if (c->contains("predators")) merge(predators, (*c)["predators"]);
				if (c->contains("weapons")) merge(weapons, (*c)["weapons"]);
			}
			if (const auto e = doc.find("economy"); e != doc.end() && e->is_object() && e->contains("farming")) merge(farming, (*e)["farming"]);
			if (const auto d = doc.find("diplomacy"); d != doc.end() && d->is_object() && d->contains("trade") && (*d)["trade"].is_object() && (*d)["trade"].contains("values"))
				merge(worth, (*d)["trade"]["values"]);
			if (const auto e = doc.find("economy"); e != doc.end() && e->is_object() && e->contains("crops")) append(crops, (*e)["crops"]);
			if (const auto s = doc.find("social"); s != doc.end() && s->is_object())
			{
				if (s->contains("diet")) merge(diet, (*s)["diet"]);
				if (s->contains("rites")) merge(rites, (*s)["rites"]);
				if (s->contains("hunting") && (*s)["hunting"].is_object() && (*s)["hunting"].contains("traps")) merge(traps, (*s)["hunting"]["traps"]);
				if (s->contains("talk") && (*s)["talk"].is_object() && (*s)["talk"].contains("kinds")) merge(talks, (*s)["talk"]["kinds"]);
			}
			if (const auto w = doc.find("work"); w != doc.end() && w->is_object() && w->contains("categories") && (*w)["categories"].is_object() && (*w)["categories"].contains("list"))
				append(categories, (*w)["categories"]["list"]);
			if (const auto c = doc.find("climate"); c != doc.end() && c->is_object()) daySeconds = std::max(1.0f, JNum(*c, "daySeconds", daySeconds));
		}
		// the sentences and the nodes' names (assets/ui/codex.json)
		const Json codex = ReadJson(m_AssetRoot + "/ui/codex.json");
		const Json descs = codex.is_object() && codex.contains("desc") ? codex["desc"] : Json::object();
		const Json names = codex.is_object() && codex.contains("names") ? codex["names"] : Json::object();
		auto add = [&](const std::string& kind, const std::string& id, const std::string& section, const std::string& name, const std::string& icon) -> CodexEntry&
		{
			const std::string key = kind + ":" + id;
			CodexEntry& e = ix.Entries[key];
			e.Key = key;
			e.Kind = kind;
			e.Id = id;
			e.Section = section;
			e.Name = names.contains(key) && names[key].is_string() ? names[key].get<std::string>() : name.empty() ? Spaced(id) : name;
			e.Icon = icon;
			if (descs.contains(key) && descs[key].is_string()) e.Desc = descs[key].get<std::string>();
			return e;
		};
		auto entry = [&](const std::string& key) -> CodexEntry* { const auto it = ix.Entries.find(key); return it == ix.Entries.end() ? nullptr : &it->second; };

		// ---- the entries
		std::map<std::string, std::vector<std::string>> tagsOf;   // item -> its tags
		for (const Json& i : items)
		{
			const std::string id = JStr(i, "id");
			if (id.empty()) continue;
			add("item", id, JStr(i, "category") == "food" ? "food" : "resources", JStr(i, "name"), id);
			tagsOf[id] = JStrs(i, "tags");
		}
		for (const auto& [id, def] : m_Buildings.Defs) add("building", id, "buildings", def.Name, "building." + id);
		for (const Json& tj : techs) if (const std::string id = JStr(tj, "id"); !id.empty()) add("tech", id, "techs", JStr(tj, "name"), "tech." + id);
		std::map<std::string, std::string> speciesOfTag;   // "Animal.Deer" -> "deer"
		for (auto it = species.begin(); it != species.end(); ++it)
		{
			add("animal", it.key(), "animals", JStr(it.value(), "name"), "animal." + it.key());
			speciesOfTag[JStr(it.value(), "tag")] = it.key();
		}
		for (const Json& n : nodes) if (const std::string id = JStr(n, "id"); !id.empty()) add("node", id, "nodes", std::string(), "node." + id);
		for (const Json& c : categories)
		{
			const std::string id = JStr(c, "id");
			if (id.empty()) continue;
			add("work", id, "work", Spaced(id), WorkIconOf(id));
			if (const auto jobs = c.find("jobs"); jobs != c.end() && jobs->is_array())
				for (const Json& j : *jobs) if (const std::string jid = JStr(j, "id"); !jid.empty()) add("work", jid, "work", Spaced(jid), WorkIconOf(jid));
		}
		for (auto it = roles.begin(); it != roles.end(); ++it) add("role", it.key(), "work", it.key(), RoleIcon(it.key()));
		for (const auto& [need, icon] : BasicNeeds()) add("need", need, "needs", need, icon);
		for (const Json& n : needs)
			if (const std::string id = JStr(n, "id"); !id.empty())
			{
				CodexEntry& e = add("need", id, "needs", JStr(n, "name"), "rite");
				if (const std::string tech = JStr(n, "tech"); !tech.empty()) e.Techs.push_back(tech);
			}

		// ---- what links what
		auto itemsTagged = [&](const std::string& tag)
		{
			CodexArg out;
			for (const auto& [id, tags] : tagsOf)
				if (std::any_of(tags.begin(), tags.end(), [&](const std::string& t) { return TagMeets(t, tag); })) out.push_back(Link("item:" + id));
			if (out.empty()) out.push_back(Word(tag.substr(tag.find_last_of('.') + 1)));
			return out;
		};
		auto station = [&](const std::string& s) -> CodexRef
		{
			for (const auto& [id, def] : m_Buildings.Defs) if (def.Station == s) return Link("building:" + id);
			return Word(s, "station");
		};
		// the technologies that open a recipe, a building and a node
		std::map<std::string, std::vector<std::string>> techsOfRecipe, techsOfBuilding, techsOfNode, techsAfter;
		for (const Json& tj : techs)
		{
			const std::string id = JStr(tj, "id");
			for (const std::string& r : JStrs(tj, "recipes")) techsOfRecipe[r].push_back(id);
			for (const std::string& b : JStrs(tj, "buildings"))
			{
				std::string bid = b;
				for (const auto& [did, def] : m_Buildings.Defs) if (def.Name == b) bid = did;
				techsOfBuilding[bid].push_back(id);
			}
			for (const std::string& n : JStrs(tj, "nodes")) techsOfNode[n].push_back(id);
			for (const std::string& r : JStrs(tj, "requires")) techsAfter[r].push_back(id);
		}
		for (const auto& [id, def] : m_Buildings.Defs)
			if (!def.Tech.empty() && std::find(techsOfBuilding[id].begin(), techsOfBuilding[id].end(), def.Tech) == techsOfBuilding[id].end()) techsOfBuilding[id].push_back(def.Tech);
		auto techList = [&](const std::vector<std::string>& ids) { CodexArg a; for (const std::string& t : ids) a.push_back(Link("tech:" + t)); return a; };

		// ---- items: the recipes
		for (const Json& r : recipes)
		{
			const std::string rid = JStr(r, "id"), out = JStr(r, "output"), st = JStr(r, "station"), tool = JStr(r, "tool");
			const int count = static_cast<int>(JNum(r, "count", 1.0f));
			if (out.empty()) continue;
			ix.RecipeOutputs[rid] = out;
			CodexArg inputs;
			if (const auto in = r.find("inputs"); in != r.end() && in->is_object())
				for (auto it = in->begin(); it != in->end(); ++it)
				{
					const int n = it.value().is_number() ? it.value().get<int>() : 1;
					inputs.push_back(Link("item:" + it.key(), n));
					if (CodexEntry* e = entry("item:" + it.key()))
						e->Uses.push_back(st.empty() ? Fact("Goes into {0} (x{1})", { { Link("item:" + out) }, { Number(static_cast<float>(n)) } })
							: Fact("Goes into {0} (x{1}) at {2}", { { Link("item:" + out) }, { Number(static_cast<float>(n)) }, { station(st) } }));
				}
			if (!tool.empty())
				for (const auto& [id, tags] : tagsOf)
					if (std::any_of(tags.begin(), tags.end(), [&](const std::string& t) { return TagMeets(t, tool); }))
						if (CodexEntry* e = entry("item:" + id)) e->Uses.push_back(Fact("Needed as a tool to make {0}", { { Link("item:" + out) } }));
			if (CodexEntry* e = entry("item:" + out))
			{
				e->Sources.push_back(st.empty() ? Fact("Made from {0}", { inputs }) : Fact("Made from {0} at {1}", { inputs, { station(st) } }));
				if (count > 1) e->Notes.push_back(Fact("One batch makes {0}", { { Number(static_cast<float>(count)) } }));
				if (const auto t = techsOfRecipe.find(rid); t != techsOfRecipe.end()) e->Sources.push_back(Fact("Learn {0} to make it", { techList(t->second) }));
				if (const auto t = techsOfRecipe.find(rid); t != techsOfRecipe.end() && e->Hint.empty()) e->Hint.push_back(Fact("Learn {0} to make it", { techList(t->second) }));
			}
		}
		// ---- items: what they are (food, fuel, keeping, spoiling, tools)
		for (const Json& i : items)
		{
			const std::string id = JStr(i, "id");
			CodexEntry* e = entry("item:" + id);
			if (!e) continue;
			if (const auto d = diet.find("foods"); d != diet.end() && d->is_object() && d->contains(id))
			{
				const Json& food = (*d)[id];
				e->Uses.push_back(Fact("Food: {0} nourishment, of the {1} group", { { Number(JNum(food, "nutrition")) }, { Word(JStr(food, "group")) } }));
			}
			else if (JStr(i, "ability") == "Drink") e->Uses.push_back(Fact("They drink it"));
			if (const float fuel = JNum(i, "fuel"); fuel > 0.0f) e->Uses.push_back(Fact("Burns in the fire: {0} of fuel", { { Number(fuel) } }));
			if (const float life = JNum(i, "shelfLife"); life > 0.0f) e->Notes.push_back(Fact("Keeps about {0} days before it goes off", { { Number(std::round(life / daySeconds * 10.0f) / 10.0f) } }));
			if (const std::string to = JStr(i, "spoilsTo"); !to.empty())
			{
				e->Notes.push_back(Fact("Turns into {0} when it goes off", { { Link("item:" + to) } }));
				if (CodexEntry* t = entry("item:" + to)) t->Sources.push_back(Fact("What {0} becomes when it goes off", { { Link("item:" + id) } }));
			}
			if (const float slots = JNum(i, "bagSlots"); slots > 0.0f) e->Uses.push_back(Fact("Carried, it gives {0} more places in the bag", { { Number(slots) } }));
			if (const float power = JNum(i, "power"); power > 0.0f) e->Uses.push_back(Fact("A better tool: {0} more each stroke", { { Number(power) } }));
			if (JStr(i, "ability") == "Place") e->Uses.push_back(Fact("Set down on the ground, it makes a fire"));
			const std::vector<std::string>& tags = tagsOf[id];
			auto meets = [&](const std::string& tag) { return std::any_of(tags.begin(), tags.end(), [&](const std::string& t) { return TagMeets(t, tag); }); };
			for (auto w = weapons.begin(); w != weapons.end(); ++w)
				if (const std::string tag = JStr(w.value(), "tag"); meets(tag)) { e->Uses.push_back(Fact("A weapon in a fight: {0} damage", { { Number(JNum(w.value(), "damage")) } })); break; }
			if (meets(JStr(farming, "tool"))) e->Uses.push_back(Fact("Needed to till the fields"));
			if (const auto v = worth.find(id); v != worth.end() && v->is_number()) e->Uses.push_back(Fact("Worth {0} in trade with other clans", { { Number(v->get<float>()) } }));
		}
		// ---- buildings: their phases, what they give, the stations, the works, the yards
		for (const auto& [id, def] : m_Buildings.Defs)
		{
			CodexEntry* b = entry("building:" + id);
			b->Gives = ProvisionsOf(def);
			std::map<std::string, int> total;
			for (const BuildingPhase& ph : def.Phases)
			{
				CodexArg wants;
				for (const auto& [item, n] : ph.Needs) { wants.push_back(Link("item:" + item, n)); total[item] += n; }
				if (!wants.empty()) b->Sources.push_back(Fact("{0}: {1}", { { Word(ph.Name, "phase") }, wants }));
				for (const auto& [item, subs] : ph.Substitutes)
					for (const std::string& s : subs)
						if (CodexEntry* e = entry("item:" + s))
						{
							CodexFact f = Fact("Can stand in for {0} when building {1}", { { Link("item:" + item) }, { Link("building:" + id) } });
							if (std::none_of(e->Uses.begin(), e->Uses.end(), [&](const CodexFact& u) { return u.Template == f.Template && u.Args[0][0].Key == f.Args[0][0].Key && u.Args[1][0].Key == f.Args[1][0].Key; }))
								e->Uses.push_back(f);
						}
			}
			for (const auto& [item, n] : total)
				if (CodexEntry* e = entry("item:" + item)) e->Uses.push_back(Fact("Material for {0} ({1} in all)", { { Link("building:" + id) }, { Number(static_cast<float>(n)) } }));
			if (const auto t = techsOfBuilding.find(id); t != techsOfBuilding.end() && !t->second.empty())
			{
				b->Sources.push_back(Fact("Learn {0} to build it", { techList(t->second) }));
				b->Hint.push_back(Fact("Learn {0} to build it", { techList(t->second) }));
				b->Techs = t->second;
			}
			if (!def.Rank.empty()) b->Sources.push_back(Fact("Only for a clan that has reached {0}", { { Word(def.Rank, "rank") } }));
			if (!def.Station.empty())
			{
				CodexArg made;
				for (const Json& r : recipes) if (JStr(r, "station") == def.Station) if (const std::string out = JStr(r, "output"); !out.empty()) made.push_back(Link("item:" + out));
				if (!made.empty()) b->Uses.push_back(Fact("Where they make {0}", { made }));
			}
			if (!def.Works.empty())
			{
				CodexArg works;
				for (const std::string& w : def.Works) works.push_back(entry("work:" + w) ? Link("work:" + w) : Word(w, "work"));
				b->Uses.push_back(Fact("Base for the work: {0}", { works }));
				for (const std::string& w : def.Works) if (CodexEntry* j = entry("work:" + w)) j->Uses.push_back(Fact("Done from {0}", { { Link("building:" + id) } }));
			}
			if (def.Module.Any())
			{
				CodexArg hosts;
				for (const std::string& h : def.Module.Hosts) hosts.push_back(Link("building:" + h));
				b->Notes.push_back(hosts.empty() ? Fact("A module: it stands in the yard of a house") : Fact("A module: it stands in the yard of {0}", { hosts }));
			}
			for (const std::string& s : def.Supersedes) if (CodexEntry* old = entry("building:" + s)) old->Notes.push_back(Fact("Replaced by {0} once the clan can build it", { { Link("building:" + id) } }));
			// a workshop's bonuses: a tool that speeds it, a technology that speeds it
			for (const auto& bonus : def.Workshop.Bonus)
			{
				if (!bonus.Tool.empty())
					for (const auto& [item, tags] : tagsOf)
						if (std::any_of(tags.begin(), tags.end(), [&](const std::string& t) { return TagMeets(t, bonus.Tool); }))
							if (CodexEntry* e = entry("item:" + item)) e->Uses.push_back(Fact("Makes the work at {0} faster", { { Link("building:" + id) } }));
				if (!bonus.Tech.empty())
					if (CodexEntry* e = entry("tech:" + bonus.Tech)) e->Uses.push_back(Fact("Makes the work at {0} faster", { { Link("building:" + id) } }));
			}
			if (def.Well)
				for (const Json& i : items) if (JStr(i, "ability") == "Drink") if (CodexEntry* e = entry("item:" + JStr(i, "id"))) e->Sources.push_back(Fact("Drawn from {0}", { { Link("building:" + id) } }));
		}
		// ---- nodes: what they give, what they ask, where they grow
		for (const Json& n : nodes)
		{
			const std::string id = JStr(n, "id"), item = JStr(n, "item"), req = JStr(n, "requires");
			CodexEntry* e = entry("node:" + id);
			if (!e) continue;
			if (!item.empty())
			{
				e->Icon = "node." + id;
				e->Fallback = item;
				ix.NodeItems[id].push_back(item);
				e->Uses.push_back(Fact("Gives {0}, {1} each time", { { Link("item:" + item) }, { Number(JNum(n, "perGather", 1.0f)) } }));
			}
			if (const auto x = n.find("extra"); x != n.end() && x->is_object())
				if (const std::string extra = JStr(*x, "item"); !extra.empty())
				{
					ix.NodeItems[id].push_back(extra);
					const bool chance = x->contains("chance");
					e->Uses.push_back(Fact(chance ? "Sometimes also gives {0}" : "Also gives {0}", { { Link("item:" + extra) } }));
					if (CodexEntry* it = entry("item:" + extra)) it->Sources.push_back(Fact(chance ? "Sometimes found while gathering {0}" : "Also comes from {0}", { { Link("node:" + id) } }));
				}
			if (const auto tr = n.find("transplant"); tr != n.end() && tr->is_object())
				if (const std::string clump = JStr(*tr, "item"); !clump.empty())
				{
					e->Uses.push_back(Fact("Can be dug up as {0} and planted where you choose", { { Link("item:" + clump) } }));
					if (CodexEntry* it = entry("item:" + clump))
					{
						it->Sources.push_back(Fact("Dug up from {0}", { { Link("node:" + id) } }));
						it->Uses.push_back(Fact("Planted where you choose, it grows into {0}", { { Link("node:" + id) } }));
					}
				}
			const int capacity = static_cast<int>(JNum(n, "capacity"));
			if (capacity > 0)
				e->Notes.push_back(JNum(n, "regen") > 0.0f ? Fact("Holds {0} at a time and grows back", { { Number(static_cast<float>(capacity)) } })
					: Fact("Holds {0} and does not grow back", { { Number(static_cast<float>(capacity)) } }));
			if (!req.empty()) e->Sources.push_back(Fact("Needs {0} to work it", { itemsTagged(req) }));
			if (const auto sp = n.find("spawn"); sp != n.end() && sp->is_object())
			{
				CodexArg where;
				for (const std::string& b : JStrs(*sp, "biomes")) where.push_back(Word(b));
				if (!where.empty())
				{
					e->Sources.push_back(Fact("Found in: {0}", { where }));
					e->Hint.push_back(Fact("Found in: {0}", { where }));
				}
				if (JNum(*sp, "waterWithin") > 0.0f) e->Sources.push_back(Fact("Close to the water"));
				if (JNum(*sp, "depthMax") > 0.0f) e->Sources.push_back(Fact("Under the water"));
			}
			else if (n.contains("patch")) e->Sources.push_back(Fact("Grows beside the trees and plants it belongs to"));
			if (const auto t = techsOfNode.find(id); t != techsOfNode.end())
			{
				e->Sources.push_back(Fact("Learn {0} to work it", { techList(t->second) }));
				e->Techs = t->second;
			}
			if (!item.empty())
				if (CodexEntry* it = entry("item:" + item))
				{
					CodexFact* same = nullptr;   // one line per tool: "Gathered from berry bush, herb patch..."
					const std::string tpl = req.empty() ? "Gathered from {0}" : "Gathered from {0} with {1}";
					for (CodexFact& f : it->Sources)
						if (f.Template == tpl && (req.empty() || (f.Args.size() > 1 && f.Args[1].size() == itemsTagged(req).size() && f.Args[1].front().Key == itemsTagged(req).front().Key))) same = &f;
					if (same) same->Args[0].push_back(Link("node:" + id));
					else it->Sources.push_back(req.empty() ? Fact(tpl, { { Link("node:" + id) } }) : Fact(tpl, { { Link("node:" + id) }, itemsTagged(req) }));
				}
		}
		// the tools: what a tag of a node lets them gather
		for (const auto& [id, tags] : tagsOf)
		{
			CodexEntry* e = entry("item:" + id);
			CodexArg gathers;
			for (const Json& n : nodes)
				if (const std::string req = JStr(n, "requires"); !req.empty() && std::any_of(tags.begin(), tags.end(), [&](const std::string& t) { return TagMeets(t, req); }))
					gathers.push_back(Link("node:" + JStr(n, "id")));
			if (!gathers.empty()) e->Uses.push_back(Fact("Lets them work {0}", { gathers }));
		}
		// ---- the crops: a seed grows into its harvest
		for (const Json& c : crops)
		{
			const std::string seed = JStr(c, "seed");
			CodexArg yield;
			if (const auto y = c.find("yield"); y != c.end() && y->is_object())
				for (auto it = y->begin(); it != y->end(); ++it)
				{
					const int n = it.value().is_number() ? it.value().get<int>() : 1;
					yield.push_back(Link("item:" + it.key(), n));
					if (it.key() != seed) if (CodexEntry* e = entry("item:" + it.key())) e->Sources.push_back(Fact("Harvested from a field sown with {0}", { { Link("item:" + seed) } }));
				}
			if (CodexEntry* e = entry("item:" + seed)) e->Uses.push_back(Fact("Sown in a field, a plot gives {0}", { yield }));
		}
		// ---- the technologies
		for (const Json& tj : techs)
		{
			const std::string id = JStr(tj, "id");
			CodexEntry* e = entry("tech:" + id);
			if (!e) continue;
			CodexArg made, built, nodesOf, verbs, after, needsAt, stations;
			for (const std::string& r : JStrs(tj, "recipes"))
				if (const auto o = ix.RecipeOutputs.find(r); o != ix.RecipeOutputs.end())
					if (std::none_of(made.begin(), made.end(), [&](const CodexRef& x) { return x.Key == "item:" + o->second; })) made.push_back(Link("item:" + o->second));
			for (const std::string& b : JStrs(tj, "buildings"))
			{
				std::string bid = b;
				for (const auto& [did, def] : m_Buildings.Defs) if (def.Name == b) bid = did;
				built.push_back(entry("building:" + bid) ? Link("building:" + bid) : Word(b, "building"));
			}
			for (const std::string& n : JStrs(tj, "nodes")) nodesOf.push_back(Link("node:" + n));
			for (const std::string& v : JStrs(tj, "verbs")) verbs.push_back(Word(v, "verb"));
			if (const auto a = techsAfter.find(id); a != techsAfter.end()) after = techList(a->second);
			if (!made.empty()) e->Uses.push_back(Fact("Lets them make {0}", { made }));
			if (!built.empty()) e->Uses.push_back(Fact("Lets them build {0}", { built }));
			if (!nodesOf.empty()) e->Uses.push_back(Fact("Lets them work {0}", { nodesOf }));
			if (!verbs.empty()) e->Uses.push_back(Fact("New work: {0}", { verbs }));
			if (const auto m = tj.find("modifiers"); m != tj.end() && m->is_object())
				for (auto it = m->begin(); it != m->end(); ++it) if (it.value().is_number()) e->ModifierValues[it.key()] = it.value().get<float>();
			if (!after.empty()) e->Uses.push_back(Fact("Opens the way to {0}", { after }));
			// how it is found
			const std::vector<std::string> before = JStrs(tj, "requires");
			if (tj.value("known", false)) e->Sources.push_back(Fact("Known from the start"));
			if (!before.empty())
			{
				e->Sources.push_back(Fact("Comes after {0}", { techList(before) }));
				e->Hint.push_back(Fact("Comes after {0}", { techList(before) }));
			}
			if (const auto ph = tj.find("physical"); ph != tj.end() && ph->is_object())
			{
				for (const std::string& m : JStrs(*ph, "materials"))
				{
					needsAt.push_back(Link("item:" + m));
					if (CodexEntry* it = entry("item:" + m)) it->Uses.push_back(Fact("Needed at hand to find out {0}", { { Link("tech:" + id) } }));
				}
				for (const std::string& s : JStrs(*ph, "stations")) stations.push_back(station(s));
			}
			if (!needsAt.empty()) { e->Sources.push_back(Fact("Needs at hand: {0}", { needsAt })); e->Hint.push_back(Fact("Needs at hand: {0}", { needsAt })); }
			if (!stations.empty()) { e->Sources.push_back(Fact("Needs nearby: {0}", { stations })); e->Hint.push_back(Fact("Needs nearby: {0}", { stations })); }
			if (const auto d = tj.find("discovery"); d != tj.end() && d->is_object())
			{
				if (JNum(*d, "experiment") > 0.0f) e->Sources.push_back(Fact("Found by trying things out (who has Knowledge in Work)"));
				if (JNum(*d, "observe") > 0.0f) e->Sources.push_back(Fact("Learnt by watching someone who knows it"));
				if (JNum(*d, "teach") > 0.0f) e->Sources.push_back(Fact("Taught by someone who knows it"));
			}
			if (const auto tier = tj.find("tier"); tier != tj.end() && tier->is_number()) e->Notes.push_back(Fact("Step {0} of the tree", { { Number(tier->get<float>()) } }));
			else e->Notes.push_back(Fact("Of a later age"));
			if (const std::string branch = JStr(tj, "branch"); !branch.empty()) e->Notes.push_back(Fact("Branch: {0}", { { Word(branch, "branch") } }));
		}
		for (auto r = rites.begin(); r != rites.end(); ++r)
			if (const std::string tech = JStr(r.value(), "tech"); !tech.empty())
				if (CodexEntry* t = entry("tech:" + tech)) t->Uses.push_back(Fact("Lets them hold the rite: {0}", { { Word(JStr(r.value(), "name").empty() ? r.key() : JStr(r.value(), "name"), "ritename") } }));
		for (auto k = talks.begin(); k != talks.end(); ++k)
			if (const std::string tech = JStr(k.value(), "tech"); !tech.empty())
				if (CodexEntry* t = entry("tech:" + tech)) t->Uses.push_back(Fact("A new way to talk: they {0} others", { { Word(k.key(), "talk") } }));
		if (const std::string tech = JStr(farming, "tech"); !tech.empty())
			if (CodexEntry* t = entry("tech:" + tech)) t->Uses.push_back(Fact("Lets them mark out fields and farm them"));
		// ---- the animals: the hunt, the danger, where they live
		for (auto it = species.begin(); it != species.end(); ++it)
		{
			const std::string id = it.key(), tag = JStr(it.value(), "tag");
			CodexEntry* e = entry("animal:" + id);
			e->Name = JStr(it.value(), "name").empty() ? Spaced(id) : JStr(it.value(), "name");
			for (auto h = hunts.begin(); h != hunts.end(); ++h)
			{
				if (JStr(h.value(), "tag") != tag) continue;
				CodexArg gives;
				std::vector<std::string>& out = ix.HuntItems[id];
				auto give = [&](const std::string& item, int n)
				{
					if (item.empty() || n <= 0) return;
					gives.push_back(Link("item:" + item, n));
					out.push_back(item);
					if (CodexEntry* i = entry("item:" + item)) i->Sources.push_back(Fact("Hunting {0} gives {1}", { { Link("animal:" + id) }, { Number(static_cast<float>(n)) } }));
				};
				give(JStr(h.value(), "item"), static_cast<int>(JNum(h.value(), "units")));
				give(JStr(h.value(), "byproduct"), static_cast<int>(JNum(h.value(), "byproductUnits")));
				if (const auto y = h.value().find("yields"); y != h.value().end() && y->is_object())
					for (auto yi = y->begin(); yi != y->end(); ++yi) give(yi.key(), yi.value().is_number() ? yi.value().get<int>() : 0);
				if (!gives.empty()) e->Uses.push_back(Fact("Hunting it gives {0}", { gives }));
				if (const int hunters = static_cast<int>(JNum(h.value(), "hunters")); hunters > 1) e->Sources.push_back(Fact("Hunted by {0} people together", { { Number(static_cast<float>(hunters)) } }));
				if (h.value().value("fightsBack", false)) e->Notes.push_back(Fact("It fights back"));
				if (const std::string tool = JStr(h.value(), "toolTag"); !tool.empty())
				{
					e->Sources.push_back(Fact("Needs {0} to hunt it", { itemsTagged(tool) }));
					for (const CodexRef& r : itemsTagged(tool)) if (CodexEntry* i = entry(r.Key)) i->Uses.push_back(Fact("Needed to hunt {0}", { { Link("animal:" + id) } }));
				}
			}
			for (auto tr = traps.begin(); tr != traps.end(); ++tr)
			{
				if (JStr(tr.value(), "tag") != tag) continue;
				const std::string trap = JStr(tr.value(), "name").empty() ? Spaced(tr.key()) : JStr(tr.value(), "name");
				CodexArg gives, cost;
				if (const auto y = tr.value().find("yields"); y != tr.value().end() && y->is_object())
					for (auto yi = y->begin(); yi != y->end(); ++yi)
					{
						const int n = yi.value().is_number() ? yi.value().get<int>() : 0;
						if (n <= 0) continue;
						gives.push_back(Link("item:" + yi.key(), n));
						ix.HuntItems[id].push_back(yi.key());
						if (CodexEntry* i = entry("item:" + yi.key())) i->Sources.push_back(Fact("Caught in {0} set for {1}", { { Word(trap) }, { Link("animal:" + id) } }));
					}
				if (const auto c = tr.value().find("cost"); c != tr.value().end() && c->is_object())
					for (auto ci = c->begin(); ci != c->end(); ++ci)
					{
						cost.push_back(Link("item:" + ci.key(), ci.value().is_number() ? ci.value().get<int>() : 1));
						if (CodexEntry* i = entry("item:" + ci.key())) i->Uses.push_back(Fact("Set as {0} to catch {1}", { { Word(trap) }, { Link("animal:" + id) } }));
					}
				if (!gives.empty()) e->Uses.push_back(Fact("Caught in {0}, it gives {1}", { { Word(trap) }, gives }));
				if (!cost.empty()) e->Sources.push_back(Fact("Caught in {0} made with {1}", { { Word(trap) }, cost }));
				if (const std::string tech = JStr(tr.value(), "tech"); !tech.empty())
					if (CodexEntry* t = entry("tech:" + tech)) t->Uses.push_back(Fact("Lets them set {0} for {1}", { { Word(trap) }, { Link("animal:" + id) } }));
			}
			for (auto p = predators.begin(); p != predators.end(); ++p)
				if (JStr(p.value(), "tag") == tag)
					e->Notes.push_back(JStr(p.value(), "prey") == "child" ? Fact("Dangerous: it goes for children left alone") : Fact("Dangerous: it goes for the weak and the wounded"));
			CodexArg prey;
			for (const std::string& eat : JStrs(it.value(), "eats"))
				if (const auto s = speciesOfTag.find(eat); s != speciesOfTag.end()) prey.push_back(Link("animal:" + s->second));
			if (!prey.empty()) e->Notes.push_back(Fact("Hunts {0}", { prey }));
			else e->Notes.push_back(Fact("Grazes on plants"));
			if (const auto hab = it.value().find("habitat"); hab != it.value().end() && hab->is_object())
			{
				CodexArg where;
				for (const std::string& b : JStrs(*hab, "biomes")) where.push_back(Word(b));
				if (!where.empty()) { e->Sources.push_back(Fact("Lives in: {0}", { where })); e->Hint.push_back(Fact("Lives in: {0}", { where })); }
			}
			if (e->Hint.empty()) e->Hint.push_back(Fact("Not seen nor hunted yet"));
		}
		for (auto it = species.begin(); it != species.end(); ++it)   // (the prey's side, once every hunter is known)
			for (const std::string& eat : JStrs(it.value(), "eats"))
				if (const auto s = speciesOfTag.find(eat); s != speciesOfTag.end())
					if (CodexEntry* prey = entry("animal:" + s->second)) prey->Notes.push_back(Fact("Prey of {0}", { { Link("animal:" + it.key()) } }));
		// ---- work: the categories and their jobs, the trades
		for (const Json& c : categories)
		{
			const std::string id = JStr(c, "id");
			CodexEntry* e = entry("work:" + id);
			if (!e) continue;
			CodexArg jobs, suited;
			if (const auto js = c.find("jobs"); js != c.end() && js->is_array())
				for (const Json& j : *js)
					if (const std::string jid = JStr(j, "id"); !jid.empty())
					{
						jobs.push_back(Link("work:" + jid));
						if (CodexEntry* job = entry("work:" + jid))
						{
							// what the job covers, from its patterns ("gather:Item.Resource.Wood", "make:Item.Food", "hunt")
							CodexArg kinds;
							for (const std::string& pattern : JStrs(j, "match"))
							{
								const size_t colon = pattern.find(':');
								const std::string kind = pattern.substr(0, colon), what = colon == std::string::npos ? std::string() : pattern.substr(colon + 1);
								CodexArg got;
								if ((kind == "gather" || kind == "make") && what.rfind("Item.", 0) == 0)
								{
									std::set<std::string> seen;
									auto take = [&](const std::string& item)
									{
										const auto tg = tagsOf.find(item);
										if (tg == tagsOf.end() || !seen.insert(item).second) return;
										if (std::any_of(tg->second.begin(), tg->second.end(), [&](const std::string& t) { return TagMeets(t, what); })) got.push_back(Link("item:" + item));
									};
									if (kind == "gather") { for (const auto& [node, list] : ix.NodeItems) for (const std::string& item : list) take(item); }
									else for (const auto& [recipe, out] : ix.RecipeOutputs) take(out);
									if (!got.empty()) job->Uses.push_back(Fact(kind == "gather" ? "Gathers {0}" : "Makes {0}", { got }));
								}
								else if (kind == "farm" && !what.empty()) kinds.push_back(Word("farm:" + what, "verb"));
								else if (std::none_of(kinds.begin(), kinds.end(), [&](const CodexRef& r) { return r.Text == CodexWork(kind); })) kinds.push_back(Word(CodexWork(kind)));
							}
							if (!kinds.empty()) job->Uses.push_back(Fact("Covers: {0}", { kinds }));
							job->Notes.push_back(Fact("Part of {0}", { { Link("work:" + id) } }));
							job->Sources.push_back(Fact("Set who does it first in the Work sheet (unfold {0})", { { Link("work:" + id) } }));
						}
					}
			if (const auto s = c.find("suggest"); s != c.end() && s->is_object())
				for (auto it = s->begin(); it != s->end(); ++it)
				{
					suited.push_back(Link("role:" + it.key()));
					if (CodexEntry* r = entry("role:" + it.key())) r->Uses.push_back(Fact("Does {0} first", { { Link("work:" + id) } }));
				}
			if (!jobs.empty()) e->Uses.push_back(Fact("Groups the jobs: {0}", { jobs }));
			if (!suited.empty()) e->Notes.push_back(Fact("First for: {0}", { suited }));
			e->Sources.push_back(Fact("Set who does it first in the Work sheet"));
		}
		for (auto it = roles.begin(); it != roles.end(); ++it)
		{
			CodexEntry* e = entry("role:" + it.key());
			if (const std::string skill = JStr(it.value(), "skill"); !skill.empty()) e->Uses.push_back(Fact("Gets better at {0} with practice", { { Word(skill, "skill") } }));
			if (const std::string tool = JStr(it.value(), "tool"); !tool.empty())
			{
				e->Uses.push_back(Fact("Works with {0}", { { Link("item:" + tool) } }));
				if (CodexEntry* i = entry("item:" + tool)) i->Uses.push_back(Fact("The tool of the {0}", { { Link("role:" + it.key()) } }));
			}
			e->Sources.push_back(Fact("Each person takes the trade that suits them best; you can fix it on their sheet"));
		}
		// ---- the needs: what meets each one, from the data
		{
			auto buildingsWith = [&](const std::function<bool(const BuildingDef&)>& has)
			{
				CodexArg a;
				for (const auto& [id, def] : m_Buildings.Defs) if (has(def)) a.push_back(Link("building:" + id));
				return a;
			};
			CodexArg foods;
			if (const auto d = diet.find("foods"); d != diet.end() && d->is_object())
			{
				std::vector<std::pair<float, std::string>> best;
				for (auto it = d->begin(); it != d->end(); ++it) if (entry("item:" + it.key())) best.push_back({ -JNum(it.value(), "nutrition"), it.key() });
				std::sort(best.begin(), best.end());
				for (const auto& [n, id] : best) foods.push_back(Link("item:" + id));
			}
			auto use = [&](const std::string& need, const std::string& tpl, CodexArg arg)
			{
				CodexEntry* e = entry("need:" + need);
				if (!e || arg.empty()) return;
				e->Uses.push_back(Fact(tpl, { std::move(arg) }));
			};
			use("Hunger", "Met by eating: {0}", foods);
			if (CodexEntry* e = entry("need:Hunger")) e->Notes.push_back(Fact("A varied diet keeps them healthier than always the same food"));
			CodexArg drink;
			for (const Json& i : items) if (JStr(i, "ability") == "Drink") drink.push_back(Link("item:" + JStr(i, "id")));
			use("Thirst", "Met by drinking {0}", drink);
			use("Thirst", "Water nearby from {0}", buildingsWith([](const BuildingDef& d) { return d.Well; }));
			use("Rest", "Sleeping under the roof of {0}", buildingsWith([](const BuildingDef& d) { return d.Rest > 0.0f; }));
			use("Warmth", "Warmed by {0}", buildingsWith([](const BuildingDef& d) { return d.Warmth > 0.0f; }));
			if (CodexEntry* e = entry("need:Warmth"); e && !interactives.empty())
				for (auto it = interactives.begin(); it != interactives.end(); ++it)
					if (JStr(it.value(), "kind") == "campfire") { e->Uses.push_back(Fact("Sitting by a lit fire")); break; }
			use("Health", "Wounds heal faster near {0}", buildingsWith([](const BuildingDef& d) { return d.Healing > 0.0f; }));
			CodexArg healers;
			for (const Json& tj : techs) if (const auto m = tj.find("modifiers"); m != tj.end() && m->is_object() && m->contains("heal")) healers.push_back(Link("tech:" + JStr(tj, "id")));
			use("Health", "Healing is better with {0}", healers);
			use("Safety", "Safer behind {0}", buildingsWith([](const BuildingDef& d) { return d.Defense > 0.0f; }));
			use("Company", "Company near {0}", buildingsWith([](const BuildingDef& d) { return d.Culture > 0.0f; }));
			if (CodexEntry* e = entry("need:Company")) e->Uses.push_back(Fact("Talking and living with the others"));
			if (CodexEntry* e = entry("need:Vigor"))
			{
				e->Uses.push_back(Fact("Their strength to work: {0} lower it when they are low", { { Link("need:Hunger"), Link("need:Thirst"), Link("need:Health") } }));
				e->Sources.push_back(Fact("Comes back when they eat, drink and heal"));
			}
			for (const auto& [need, icon] : BasicNeeds())
				if (CodexEntry* e = entry("need:" + need); e && need != "Vigor") e->Sources.push_back(Fact("Every person has it; it drops with the hours"));
			for (const Json& n : needs)
			{
				const std::string id = JStr(n, "id");
				CodexEntry* e = entry("need:" + id);
				if (!e) continue;
				if (const std::string verb = JStr(n, "verb"); !verb.empty()) e->Uses.push_back(Fact("Met when they {0}", { { Word(verb, "kind") } }));
				use(id, "Met at {0}", buildingsWith([&](const BuildingDef& d) { return d.Provides.count(id) > 0; }));
				if (const std::string tech = JStr(n, "tech"); !tech.empty())
				{
					e->Sources.push_back(Fact("Appears once the clan knows {0}", { { Link("tech:" + tech) } }));
					e->Hint.push_back(Fact("Appears once the clan knows {0}", { { Link("tech:" + tech) } }));
				}
				if (const float members = JNum(n, "members"); members > 0.0f) e->Sources.push_back(Fact("Only in a clan of {0} people or more", { { Number(members) } }));
			}
		}
		// ---- the items' hints (what an item not known yet shows): where it grows, the hunt, the recipe
		for (auto& [key, e] : ix.Entries)
		{
			if (e.Kind != "item") continue;
			std::vector<CodexFact> hint;
			for (const CodexFact& f : e.Sources)
				if (f.Template.rfind("Gathered from", 0) == 0 || f.Template.rfind("Hunting", 0) == 0 || f.Template.rfind("Harvested", 0) == 0 || f.Template.rfind("Dug up", 0) == 0
					|| f.Template.rfind("Sometimes found", 0) == 0 || f.Template.rfind("Also comes", 0) == 0 || f.Template.rfind("Drawn", 0) == 0)
					hint.push_back(f);
			for (const CodexFact& f : e.Hint) hint.push_back(f);   // ("Learn X to make it")
			if (hint.empty()) for (const CodexFact& f : e.Sources) if (f.Template.rfind("Made from", 0) == 0) { hint.push_back(Fact("Made by the clan once it knows how")); break; }
			e.Hint = hint;
		}
		// links only to entries that are there: anything else becomes its word
		for (auto& [key, e] : ix.Entries)
			for (std::vector<CodexFact>* list : { &e.Uses, &e.Sources, &e.Notes, &e.Hint })
				for (CodexFact& f : *list)
					for (CodexArg& a : f.Args)
						for (CodexRef& r : a)
							if (!r.Key.empty() && !ix.Entries.count(r.Key)) { r.Text = IdOf(r.Key); r.Kind = KindOf(r.Key); r.Key.clear(); }
		// lines that say the same but for one name become one line ("Also comes from oak, beech, pine")
		auto same = [](const CodexRef& a, const CodexRef& b) { return a.Key == b.Key && a.Text == b.Text && a.Kind == b.Kind && a.Count == b.Count && a.Number == b.Number; };
		auto sameArg = [&](const CodexArg& a, const CodexArg& b) { return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), same); };
		for (auto& [key, e] : ix.Entries)
			for (std::vector<CodexFact>* list : { &e.Uses, &e.Sources, &e.Notes, &e.Hint })
			{
				std::vector<CodexFact> merged;
				for (CodexFact& f : *list)
				{
					bool done = false;
					for (CodexFact& m : merged)
					{
						if (m.Template != f.Template || m.Args.size() != f.Args.size() || f.Args.empty()) continue;
						int differs = -1, count = 0;
						for (size_t i = 0; i < f.Args.size(); ++i) if (!sameArg(m.Args[i], f.Args[i])) { differs = static_cast<int>(i); ++count; }
						if (count == 0) { done = true; break; }   // (the same line twice)
						if (count != 1 || f.Args[static_cast<size_t>(differs)].size() != 1 || f.Args[static_cast<size_t>(differs)].front().Number) continue;
						CodexArg& to = m.Args[static_cast<size_t>(differs)];
						if (to.front().Number) continue;
						to.push_back(f.Args[static_cast<size_t>(differs)].front());
						done = true;
						break;
					}
					if (!done) merged.push_back(std::move(f));
				}
				*list = std::move(merged);
			}
		// the sections, by English name
		for (const auto& [key, e] : ix.Entries) ix.BySection[e.Section].push_back(key);
		for (auto& [section, keys] : ix.BySection)
			std::sort(keys.begin(), keys.end(), [&](const std::string& a, const std::string& b) { return Lower(ix.Entries.at(a).Name) < Lower(ix.Entries.at(b).Name); });
	}

	// ------------------------------------------------------------------ what the player's clan knows
	const std::set<std::string>& EditorApp::CodexKnown(const Tribe& t, bool force)
	{
		CodexState& c = m_Codex;
		if (!c.Index.Built) CodexBuild();
		const int frame = ImGui::GetFrameCount();
		if (!force && c.KnownOf == &t && frame >= c.KnownFrame && frame - c.KnownFrame < 30) return c.Known;
		if (c.KnownOf != &t || c.EverOf != m_World.BuildCount()) { c.Ever.clear(); c.EverOf = m_World.BuildCount(); }   // (another clan, another world: nothing carried over)
		c.KnownOf = &t;
		c.KnownFrame = frame;
		std::set<std::string>& k = c.Known;
		k.clear();
		const CodexIndex& ix = c.Index;
		std::set<std::string> items;   // the items it has, had, can make or has seen
		for (const TribeMember& m : t.Members())
			if (!m.Dead && m.Body)
				for (const ItemSlot& s : m.Body->Bag().Stacks()) if (s.Count > 0) items.insert(s.Id);
		for (const auto& row : t.Record().Rows())
			for (const auto& [item, n] : row.Store) if (n > 0) items.insert(item);
		for (const auto& [key, e] : ix.Entries)
			if (e.Kind == "item" && t.Stored(e.Id) > 0) items.insert(e.Id);
		for (const auto& [name, mem] : t.ClanMemory().All())
		{
			if (!ix.Entries.count("node:" + mem.Kind)) continue;
			k.insert("node:" + mem.Kind);
			if (const auto it = ix.NodeItems.find(mem.Kind); it != ix.NodeItems.end()) items.insert(it->second.begin(), it->second.end());
		}
		for (const auto& [recipe, out] : ix.RecipeOutputs) if (!RecipeUnknown(t, recipe)) items.insert(out);
		// the animals: hunted (ConflictState::Hunted, kept with the game) or in sight of a living member now
		std::vector<glm::vec2> eyes;
		for (const TribeMember& m : t.Members()) if (!m.Dead && m.Body) eyes.push_back(m.Body->Position());
		const EntityWorld& world = m_SceneEditor.World();
		for (const auto& [sid, sp] : m_Ecology.Species)
		{
			const std::string key = "animal:" + sid;
			if (!ix.Entries.count(key)) continue;
			const auto h = t.Conflict().Hunted.find(sp.Tag);
			bool seen = h != t.Conflict().Hunted.end() && h->second > 0;
			if (seen)
				if (const auto it = ix.HuntItems.find(sid); it != ix.HuntItems.end()) items.insert(it->second.begin(), it->second.end());
			if (!seen)
				for (const GameplayWorld::Tagged& a : m_Gameplay.WithTag(sp.Tag))
				{
					const EntityId id = world.FindByName(*a.Name);
					if (id == NullEntity) continue;
					const glm::vec3 p(world.WorldMatrix(id)[3]);
					for (const glm::vec2& e : eyes) if (glm::distance(e, glm::vec2(p.x, p.z)) < 30.0f) { seen = true; break; }
					if (seen) break;
				}
			if (seen) k.insert(key);
		}
		for (const auto& [key, e] : ix.Entries)
		{
			if (e.Kind == "item") { if (items.count(e.Id)) k.insert(key); }
			if (c.Ever.count(key)) k.insert(key);   // (once known, it stays known: an animal out of sight, a node the memory forgot)
			else if (e.Kind == "work" || e.Kind == "role") k.insert(key);
			else if (e.Kind == "need") { if (e.Techs.empty() || ClanKnowsAnyTech(t, e.Techs)) k.insert(key); }
			else if (e.Kind == "tech") { if (ClanKnowsAnyTech(t, { e.Id })) k.insert(key); }
			else if (e.Kind == "building")
			{
				const auto d = m_Buildings.Defs.find(e.Id);
				if (d != m_Buildings.Defs.end() && !BuildingUnknown(t, d->second)) k.insert(key);
			}
		}
		c.Ever.insert(k.begin(), k.end());
		return k;
	}

	// ------------------------------------------------------------------ names and pages
	std::string EditorApp::CodexResolve(const std::string& id) const
	{
		const CodexIndex& ix = m_Codex.Index;
		if (ix.Entries.count(id)) return id;
		for (const char* kind : { "item", "building", "tech", "animal", "node", "work", "role", "need" })
			if (ix.Entries.count(std::string(kind) + ":" + id)) return std::string(kind) + ":" + id;
		// a name as the player reads it (either language)
		const std::string want = Lower(Spaced(id));
		for (const auto& [key, e] : ix.Entries) if (Lower(e.Name) == want || Lower(CodexName(key, m_Lang)) == want) return key;
		return {};
	}

	std::string EditorApp::CodexName(const std::string& key, const Lang& L) const
	{
		const CodexEntry* e = m_Codex.Index.Find(key);
		if (!e) return Spaced(IdOf(key));
		if (e->Kind == "item" || e->Kind == "building" || e->Kind == "tech" || e->Kind == "work" || e->Kind == "need") return L.Name(e->Kind, e->Id, e->Name);
		if (e->Kind == "animal") return L.Name("animal", e->Name, e->Name);
		if (e->Kind == "role") return L.Name("role", e->Id, e->Name);
		// a node: the name the world gives its things (Lang's "entity" table), else its English name from codex.json (the "ui" table)
		if (L.On()) { const std::string spaced = Spaced(e->Id), world = L.Entity(spaced); if (world != spaced) return world; }
		return L.Text(e->Name);
	}

	CodexPage EditorApp::CodexPageOf(const std::string& key, const Lang& L, const std::set<std::string>* known) const
	{
		CodexPage page;
		const CodexEntry* e = m_Codex.Index.Find(key);
		if (!e) return page;
		page.Key = key;
		page.Title = Lang::Cap(CodexName(key, L));
		for (const auto& [id, title] : CodexSections()) if (id == e->Section) page.Section = L.Text(title);
		page.Icon = e->Icon;
		page.Known = !known || known->count(key) > 0;
		const bool es = L.Code() == "es" && L.On();
		auto line = [&](const CodexFact& f)
		{
			CodexPage::Line out;
			auto text = [&](const std::string& s) { if (!s.empty()) out.Pieces.push_back({ s, std::string() }); };
			const std::string tpl = L.Text(f.Template);
			std::string run;
			for (size_t i = 0; i < tpl.size(); ++i)
			{
				if (tpl[i] == '{' && i + 2 < tpl.size() && std::isdigit(static_cast<unsigned char>(tpl[i + 1])) && tpl[i + 2] == '}')
				{
					text(run);
					run.clear();
					const size_t n = static_cast<size_t>(tpl[i + 1] - '0');
					if (n < f.Args.size())
						for (size_t p = 0; p < f.Args[n].size(); ++p)
						{
							const CodexRef& r = f.Args[n][p];
							if (p > 0) text(", ");
							if (r.Count > 0) text(std::to_string(r.Count) + " ");
							if (!r.Key.empty()) out.Pieces.push_back({ CodexName(r.Key, L), r.Key });
							else if (r.Number) { std::string v = r.Text; if (es) for (char& ch : v) if (ch == '.') ch = ','; text(v); }
							else if (r.Kind == "ui") text(L.Text(r.Text));
							else if (r.Kind.empty()) text(r.Text);
							else text(L.Name(r.Kind, r.Text, Spaced(r.Text)));
						}
					i += 2;
					continue;
				}
				run += tpl[i];
			}
			text(run);
			if (!out.Pieces.empty()) out.Pieces.front().Text = Lang::Cap(out.Pieces.front().Text);
			return out;
		};
		auto block = [&](const char* title, const std::vector<CodexFact>& facts)
		{
			CodexPage::Block b;
			b.Title = L.Text(title);
			for (const CodexFact& f : facts) b.Lines.push_back(line(f));
			return b;
		};
		auto plain = [&](const std::string& s) { CodexPage::Line l; l.Pieces.push_back({ s, std::string() }); return l; };
		const CodexPage::Line unknown = plain("?");
		if (!page.Known)
		{
			// ARBOL_TECNICO §11.2.5 with the director's decision (2026-12-11): the name and how to get it; "?" for the rest
			CodexPage::Block what;
			what.Title = L.Text("What it is");
			what.Lines.push_back(unknown);
			page.Blocks.push_back(what);
			CodexPage::Block hint = block("How to find out", e->Hint);
			if (hint.Lines.empty()) hint.Lines.push_back(plain(L.Text("Your clan has not come across it yet")));
			page.Blocks.push_back(hint);
			CodexPage::Block uses;
			uses.Title = L.Text("What it is for");
			uses.Lines.push_back(unknown);
			page.Blocks.push_back(uses);
			return page;
		}
		page.Desc = e->Desc.empty() ? std::string() : L.Text(e->Desc);
		CodexPage::Block what = block("What it is", e->Notes);
		if (!page.Desc.empty()) what.Lines.insert(what.Lines.begin(), plain(page.Desc));
		if (!what.Lines.empty()) page.Blocks.push_back(what);
		CodexPage::Block uses;
		uses.Title = L.Text("What it is for");
		for (const Provision& p : e->Gives) uses.Lines.push_back(plain(Lang::Cap(GiveLineOf(p, false, L).Text)));   // (a building: the sheets' "Gives")
		for (const CodexFact& f : e->Uses) uses.Lines.push_back(line(f));
		for (const GiveLine& g : TechImproves(e->ModifierValues, L)) uses.Lines.push_back(plain(L.Text("Improves: {0}", g.Text)));
		if (uses.Lines.empty()) uses.Lines.push_back(plain(L.Text("Nothing in the game uses it yet")));
		page.Blocks.push_back(uses);
		CodexPage::Block how = block(e->Kind == "need" ? "Where it comes from" : "How to get it", e->Sources);
		if (how.Lines.empty()) how.Lines.push_back(plain(L.Text("The data does not say how to get it")));
		page.Blocks.push_back(how);
		return page;
	}

	// ------------------------------------------------------------------ `colony codex ...`
	CommandResult EditorApp::CodexCommand(const std::vector<std::string>& a)
	{
		const char* usage = "colony codex [open|close|status|<id>|search <text>|section <id>|back|forward|links|follow <n>|audit|reload]";
		if (!m_Codex.Index.Built) CodexBuild();
		CodexState& c = m_Codex;
		if (!c.Index.Error.empty()) return { false, "no encyclopedia: " + c.Index.Error };
		const std::string sub = a.size() > 1 ? a[1] : "status";
		const Tribe* t = ColonyTribe();
		Lang english;   // (the commands answer in the code's English)
		auto open = [&]()
		{
			if (!m_Hand.Menu.empty() || !m_Hand.Building.empty()) Execute("director hand off");   // (one panel over the bar at a time)
			m_Observer.Tree = false;   // (a name followed from the tree of knowledge: its entry must show)
			m_Colony.Tab = "codex";
		};
		auto status = [&]() -> std::string
		{
			const bool on = m_Colony.Tab == "codex";
			if (c.Current.empty()) return std::string("codex ") + (on ? "open" : "closed") + ", no entry; section " + c.Section + (c.Search.empty() ? std::string() : ", search '" + c.Search + "'");
			const std::set<std::string>* known = t ? &CodexKnown(*t, true) : nullptr;
			const CodexPage p = CodexPageOf(c.Current, english, known);
			std::string s = std::string("codex ") + (on ? "open" : "closed") + ": " + p.Key + " \"" + p.Title + "\" (" + p.Section + "), known: " + (p.Known ? "yes" : "no");
			if (!p.Known) s += "; hint shown, the rest ?";
			s += "; back " + std::to_string(c.Back.size()) + ", forward " + std::to_string(c.Forward.size());
			for (const CodexPage::Block& b : p.Blocks)
			{
				s += "\n  " + b.Title + ": ";
				for (size_t i = 0; i < b.Lines.size(); ++i)
				{
					if (i > 0) s += " | ";
					for (const CodexPage::Line::Piece& piece : b.Lines[i].Pieces) s += piece.Key.empty() ? piece.Text : "[" + piece.Text + "]";
				}
			}
			return s;
		};
		if (sub == "status") return { true, status() };
		if (sub == "reload") { CodexBuild(); return { c.Index.Error.empty(), c.Index.Error.empty() ? "codex: " + std::to_string(c.Index.Entries.size()) + " entries" : c.Index.Error }; }
		if (sub == "open") { if (!t) return { false, "no colony: director colony on, and a world with clans" }; open(); return { true, status() }; }
		if (sub == "close" || sub == "off") { if (m_Colony.Tab == "codex") m_Colony.Tab.clear(); return { true, "codex closed" }; }
		if (sub == "back" || sub == "forward")
		{
			std::vector<std::string>& from = sub == "back" ? c.Back : c.Forward;
			std::vector<std::string>& to = sub == "back" ? c.Forward : c.Back;
			if (from.empty()) return { true, "nothing " + sub + "; " + status() };
			if (!c.Current.empty()) to.push_back(c.Current);
			c.Current = from.back();
			from.pop_back();
			if (const CodexEntry* e = c.Index.Find(c.Current)) c.Section = e->Section;
			c.ScrollTo = true;
			return { true, status() };
		}
		if (sub == "section")
		{
			if (a.size() < 3) return { false, usage };
			if (std::none_of(CodexSections().begin(), CodexSections().end(), [&](const auto& s) { return s.first == a[2]; })) return { false, "no section " + a[2] };
			c.Section = a[2];
			c.Search.clear();
			c.SearchBuf[0] = 0;
			c.Current.clear();
			return { true, "section " + a[2] + ": " + std::to_string(c.Index.BySection[a[2]].size()) + " entries" };
		}
		if (sub == "search")
		{
			std::string text;
			for (size_t i = 2; i < a.size(); ++i) text += (text.empty() ? "" : " ") + a[i];
			c.Search = text;
			std::snprintf(c.SearchBuf, sizeof c.SearchBuf, "%s", text.c_str());
			if (text.empty()) return { true, "search cleared" };
			const std::vector<std::string> found = CodexFind(text);
			std::string s = "search '" + text + "': " + std::to_string(found.size()) + " found";
			for (size_t i = 0; i < found.size() && i < 12; ++i) s += (i == 0 ? ": " : ", ") + found[i];
			return { true, s };
		}
		if (sub == "links")
		{
			const std::vector<CodexState::Link>& links = c.LinksNow.empty() ? c.Links : c.LinksNow;
			std::string s = std::to_string(links.size()) + " links drawn";
			for (size_t i = 0; i < links.size(); ++i) s += "\n  " + std::to_string(i) + " " + links[i].Where + " -> " + links[i].Key;
			return { true, s };
		}
		if (sub == "follow")
		{
			const std::vector<CodexState::Link>& links = c.LinksNow.empty() ? c.Links : c.LinksNow;
			const int n = a.size() > 2 ? std::atoi(a[2].c_str()) : -1;
			if (n < 0 || n >= static_cast<int>(links.size())) return { false, "no link " + (a.size() > 2 ? a[2] : std::string("?")) + " (colony codex links)" };
			const std::string command = "colony codex " + links[static_cast<size_t>(n)].Key;   // (what the click queues)
			const CommandResult r = Execute(command);
			return { r.Ok, command + " -> " + r.Message };
		}
		if (sub == "audit")
		{
			std::string s = "codex: " + std::to_string(c.Index.Entries.size()) + " entries";
			for (const auto& [id, title] : CodexSections()) s += "; " + id + " " + std::to_string(c.Index.BySection[id].size());
			std::string noUse, noDesc, noWord;
			int nUse = 0, nDesc = 0, nWord = 0;
			for (const auto& [key, e] : c.Index.Entries)
			{
				(void)CodexPageOf(key, m_Lang, nullptr);   // (every page drawn once in the player's language: `lang missing` then lists what it lacks)
				if (e.Uses.empty() && e.Gives.empty() && e.ModifierValues.empty()) { noUse += " " + key; ++nUse; }
				if (e.Desc.empty()) { noDesc += " " + key; ++nDesc; }
				else if (m_Lang.On() && m_Lang.Text(e.Desc) == e.Desc) { noWord += " " + key; ++nWord; }
			}
			s += "\nwithout a use (" + std::to_string(nUse) + "):" + noUse;
			s += "\nwithout a description (" + std::to_string(nDesc) + "):" + noDesc;
			s += "\ndescription not translated (" + std::to_string(nWord) + "):" + noWord;
			return { true, s };
		}
		// an entry
		std::string id;
		for (size_t i = 1; i < a.size(); ++i) id += (id.empty() ? "" : " ") + a[i];
		const std::string key = CodexResolve(id);
		if (key.empty()) return { false, "no entry '" + id + "' in the encyclopedia (" + usage + ")" };
		if (!t) return { false, "no colony: director colony on, and a world with clans" };
		if (!c.Current.empty() && c.Current != key) { c.Back.push_back(c.Current); c.Forward.clear(); }
		c.Current = key;
		c.Section = c.Index.Entries.at(key).Section;   // (the list on the left follows the entry)
		c.ScrollTo = true;
		open();
		return { true, status() };
	}

	std::vector<std::string> EditorApp::CodexFind(const std::string& text) const
	{
		std::vector<std::string> out;
		const std::string want = Lower(text);
		for (const auto& [section, title] : CodexSections())
		{
			const auto keys = m_Codex.Index.BySection.find(section);
			if (keys == m_Codex.Index.BySection.end()) continue;
			for (const std::string& key : keys->second)
			{
				const CodexEntry& e = m_Codex.Index.Entries.at(key);
				if (Lower(CodexName(key, m_Lang)).find(want) != std::string::npos || Lower(e.Name).find(want) != std::string::npos || e.Id.find(want) != std::string::npos) out.push_back(key);
			}
		}
		return out;
	}

	// ------------------------------------------------------------------ the links of every sheet
	void EditorApp::CodexFrame()
	{
		CodexState& c = m_Codex;
		if (const int frame = ImGui::GetFrameCount(); frame != c.LinksFrame) { c.Links = std::move(c.LinksNow); c.LinksNow.clear(); c.LinksFrame = frame; }
	}

	bool EditorApp::CodexLinkItem(const std::string& key, const char* where, bool tip)
	{
		if (!m_Codex.Index.Built) CodexBuild();
		if (key.empty() || !m_Codex.Index.Find(key)) return false;
		CodexState& c = m_Codex;
		CodexFrame();
		if (c.LinksNow.empty() || c.LinksNow.back().Key != key || c.LinksNow.back().Where != where) c.LinksNow.push_back({ key, where });
		if (!ImGui::IsItemHovered()) return false;
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
		ImGui::GetWindowDrawList()->AddLine(ImVec2(mn.x, mx.y), ImVec2(mx.x, mx.y), T::Ochre, 1.0f);
		if (tip) ImGui::SetTooltip("%s", m_Lang.Text("Open it in the encyclopedia").c_str());
		if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left)) return false;
		m_UiCommands.push_back("colony codex " + key);
		return true;
	}

	// ------------------------------------------------------------------ the panel
	void EditorApp::DrawCodexPanel(float left, float right, float top, float bottom)
	{
		const Tribe* t = ColonyTribe();
		if (!t) return;
		if (!m_Codex.Index.Built) CodexBuild();
		CodexState& c = m_Codex;
		const Lang& L = m_Lang;
		const std::set<std::string>& known = CodexKnown(*t);
		auto run = [&](const std::string& command) { m_UiCommands.push_back(command); };
		const float room = std::max(right - left, 400.0f);
		const float w = std::min(room, 1000.0f), h = std::clamp(bottom - top, 240.0f, 640.0f);
		ImGui::SetNextWindowPos(ImVec2((left + right) * 0.5f, bottom), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
		ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
		const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
			| ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse;
		if (!ImGui::Begin("Codex##colony", nullptr, flags)) { ImGui::End(); return; }
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const float lh = ImGui::GetTextLineHeight();
		auto icon = [&](ImDrawList* to, const CodexEntry& e, float x, float y, float size, bool on)
		{
			const unsigned tint = on ? 0xFFFFFFFFu : T::Faded(0xFFFFFFFFu, 0.35f);
			if (IconAt(to, e.Icon, x, y, size, tint)) return;
			if (!e.Fallback.empty() && IconAt(to, e.Fallback, x, y, size, tint)) return;
			IconAt(to, KindIcon(e.Kind), x, y, size, tint);
		};
		// ---- the head: the title, the search, back and forward, the close
		{
			const float b = ImGui::GetFrameHeight();
			ImGui::AlignTextToFramePadding();
			ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Ochre), "%s", L.Text("Encyclopedia").c_str());
			ImGui::SameLine(0.0f, 16.0f);
			ImGui::SetNextItemWidth(260.0f);
			if (ImGui::InputTextWithHint("###codexsearch", L.Text("Search...").c_str(), c.SearchBuf, sizeof c.SearchBuf))
				run(std::string("colony codex search ") + c.SearchBuf);
			ImGui::SameLine(0.0f, 16.0f);
			ImGui::BeginDisabled(c.Back.empty());
			if (ImGui::Button("<###codexback", ImVec2(b * 1.4f, b))) run("colony codex back");
			ImGui::EndDisabled();
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", L.Text("Back").c_str());
			ImGui::SameLine();
			ImGui::BeginDisabled(c.Forward.empty());
			if (ImGui::Button(">###codexforward", ImVec2(b * 1.4f, b))) run("colony codex forward");
			ImGui::EndDisabled();
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", L.Text("Forward").c_str());
			ImGui::SameLine();
			int knownN = 0;
			for (const auto& [key, e] : c.Index.Entries) if (known.count(key)) ++knownN;
			ImGui::AlignTextToFramePadding();
			ImGui::TextDisabled("%s", L.Text("Your clan knows {0} of {1}", knownN, static_cast<int>(c.Index.Entries.size())).c_str());
			ImGui::SameLine(ImGui::GetContentRegionMax().x - b - 4.0f);
			if (ImGui::Button("\xC3\x97###codexclose", ImVec2(b + 4.0f, b))) run("colony codex close");
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L.Text("Close the panel (Esc)").c_str());
		}
		ImGui::Separator();
		const float bodyH = ImGui::GetContentRegionAvail().y, listW = std::min(270.0f, w * 0.32f);
		// ---- left: the sections and their entries, or what the search found
		ImGui::BeginChild("codexlist", ImVec2(listW, bodyH), ImGuiChildFlags_None);
		{
			ImDrawList* ll = ImGui::GetWindowDrawList();
			auto row = [&](const std::string& key)
			{
				const CodexEntry& e = c.Index.Entries.at(key);
				const bool on = known.count(key) > 0, open = c.Current == key;
				const ImVec2 at = ImGui::GetCursorScreenPos();
				ImGui::PushID(key.c_str());
				const std::string label = Lang::Cap(CodexName(key, L)) + (on ? std::string() : "  ?");
				ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(on ? T::Bone : T::BoneDim));
				ImGui::SetCursorScreenPos(ImVec2(at.x + 22.0f, at.y));
				if (ImGui::Selectable(label.c_str(), open, ImGuiSelectableFlags_None, ImVec2(listW - 40.0f, lh + 4.0f))) run("colony codex " + key);
				if (open && c.ScrollTo) { ImGui::SetScrollHereY(0.3f); c.ScrollTo = false; }   // (the entry just opened, in sight)
				ImGui::PopStyleColor();
				ImGui::PopID();
				icon(ll, e, at.x, at.y + 1.0f, lh + 2.0f, on);
			};
			if (!c.Search.empty())
			{
				const std::vector<std::string> found = CodexFind(c.Search);
				ImGui::TextDisabled("%s", L.Text("{0} found", static_cast<int>(found.size())).c_str());
				std::string section;
				for (const std::string& key : found)
				{
					const CodexEntry& e = c.Index.Entries.at(key);
					if (e.Section != section)
					{
						section = e.Section;
						for (const auto& [id, title] : CodexSections()) if (id == section) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Ochre), "%s", L.Text(title).c_str());
					}
					row(key);
				}
				if (found.empty()) ImGui::TextWrapped("%s", L.Text("Nothing by that name").c_str());
			}
			else
			{
				// the sections, each with how many of its entries the clan knows; under them, the entries of the one chosen
				for (const auto& [id, title] : CodexSections())
				{
					const auto keys = c.Index.BySection.find(id);
					const int all = keys == c.Index.BySection.end() ? 0 : static_cast<int>(keys->second.size());
					int have = 0;
					if (keys != c.Index.BySection.end()) for (const std::string& key : keys->second) if (known.count(key)) ++have;
					const bool on = c.Section == id;
					ImGui::PushID(id.c_str());
					ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(on ? T::Ochre : T::Bone));
					const ImVec2 at = ImGui::GetCursorScreenPos();
					if (ImGui::Selectable(("###section" + id).c_str(), on, ImGuiSelectableFlags_None, ImVec2(listW - 12.0f, lh + 2.0f))) run("colony codex section " + id);
					ImGui::PopStyleColor();
					ImGui::PopID();
					const std::string count = std::to_string(have) + "/" + std::to_string(all);
					const float countX = at.x + listW - 16.0f - ImGui::CalcTextSize(count.c_str()).x;
					ll->PushClipRect(at, ImVec2(countX - 6.0f, at.y + lh + 4.0f), true);   // (a long title stops short of its count)
					ll->AddText(ImVec2(at.x + 4.0f, at.y + 1.0f), on ? T::Ochre : T::Bone, L.Text(title).c_str());
					ll->PopClipRect();
					ll->AddText(ImVec2(countX, at.y + 1.0f), T::BoneDim, count.c_str());
					if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L.Text(title).c_str());
				}
				ImGui::Separator();
				ImGui::BeginChild("codexentries", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None);
				ll = ImGui::GetWindowDrawList();
				if (const auto keys = c.Index.BySection.find(c.Section); keys != c.Index.BySection.end())
					for (const std::string& key : keys->second) row(key);
				ImGui::EndChild();
			}
		}
		ImGui::EndChild();
		ImGui::SameLine(0.0f, 0.0f);
		{
			const ImVec2 at = ImGui::GetCursorScreenPos();
			dl->AddLine(at, ImVec2(at.x, at.y + bodyH), T::HideLine, 1.0f);
		}
		ImGui::SameLine(0.0f, 10.0f);
		// ---- right: the page
		ImGui::BeginChild("codexpage", ImVec2(0.0f, bodyH), ImGuiChildFlags_None);
		{
			ImDrawList* pl = ImGui::GetWindowDrawList();
			const float pageW = ImGui::GetContentRegionAvail().x;
			if (c.Current.empty())
			{
				ImGui::Spacing();
				ImGui::TextWrapped("%s", L.Text("Everything the game has, and what it is for. Choose a section on the left or search by name; the names in ochre open their own entry.").c_str());
				ImGui::Spacing();
				ImGui::TextWrapped("%s", L.Text("What your clan has not come across yet shows its name, a hint of how to find it and \"?\" for the rest: it fills in once they know it.").c_str());
			}
			else if (const CodexEntry* e = c.Index.Find(c.Current))
			{
				const CodexPage page = CodexPageOf(c.Current, L, &known);
				const ImVec2 at = ImGui::GetCursorScreenPos();
				const float ring = 48.0f;
				ImGui::Dummy(ImVec2(ring, ring));
				pl->AddCircleFilled(ImVec2(at.x + ring * 0.5f, at.y + ring * 0.5f), ring * 0.5f, T::HideRaised, 24);
				pl->AddCircle(ImVec2(at.x + ring * 0.5f, at.y + ring * 0.5f), ring * 0.5f, page.Known ? T::Ochre : T::HideLine, 24, 2.0f);
				icon(pl, *e, at.x + 9.0f, at.y + 9.0f, ring - 18.0f, page.Known);
				ImGui::SameLine(0.0f, 12.0f);
				ImGui::BeginGroup();
				ImGui::SetWindowFontScale(1.35f);
				ImGui::TextUnformatted(page.Title.c_str());
				ImGui::SetWindowFontScale(1.0f);
				ImGui::TextDisabled("%s", (page.Section + "  \xC2\xB7  " + (page.Known ? L.Text("known to your clan") : L.Text("not discovered yet"))).c_str());
				ImGui::EndGroup();
				ImGui::Spacing();
				const float edge = ImGui::GetCursorScreenPos().x + pageW - 8.0f;
				const float space = ImGui::CalcTextSize(" ").x;
				for (const CodexPage::Block& b : page.Blocks)
				{
					ImGui::Spacing();
					ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Ochre), "%s", b.Title.c_str());
					const ImVec2 under = ImGui::GetCursorScreenPos();
					pl->AddLine(ImVec2(under.x, under.y), ImVec2(under.x + pageW - 8.0f, under.y), T::Faded(T::HideLine, 0.8f), 1.0f);
					ImGui::Dummy(ImVec2(1.0f, 2.0f));
					for (const CodexPage::Line& l : b.Lines)
					{
						// the line word by word, wrapped at the page's edge; a link's words in ochre, each one opening its entry
						const float indent = ImGui::GetCursorPosX() + 14.0f;
						const ImVec2 dot = ImGui::GetCursorScreenPos();
						pl->AddCircleFilled(ImVec2(dot.x + 5.0f, dot.y + lh * 0.55f), 2.0f, T::BoneDim);
						ImGui::SetCursorPosX(indent);
						bool first = true, spaced = false;
						for (const CodexPage::Line::Piece& piece : l.Pieces)
						{
							size_t i = 0;
							while (i < piece.Text.size())
							{
								if (piece.Text[i] == ' ') { spaced = true; ++i; continue; }
								const size_t end = std::min(piece.Text.find(' ', i), piece.Text.size());
								const std::string word = piece.Text.substr(i, end - i);
								i = end;
								const float ww = ImGui::CalcTextSize(word.c_str()).x;
								if (!first)
								{
									ImGui::SameLine(0.0f, spaced ? space : 0.0f);
									if (spaced && ImGui::GetCursorScreenPos().x + ww > edge) { ImGui::NewLine(); ImGui::SetCursorPosX(indent); }
								}
								first = false;
								spaced = false;
								if (piece.Key.empty()) ImGui::TextUnformatted(word.c_str());
								else
								{
									ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(known.count(piece.Key) ? T::Ochre : T::Faded(T::Ochre, 0.6f)), "%s", word.c_str());
									CodexLinkItem(piece.Key, "codex", false);
								}
							}
						}
						if (first) ImGui::NewLine();
					}
				}
			}
		}
		ImGui::EndChild();
		m_Colony.TabBox = { ImGui::GetWindowPos().x, ImGui::GetWindowPos().y, ImGui::GetWindowPos().x + ImGui::GetWindowSize().x, ImGui::GetWindowPos().y + ImGui::GetWindowSize().y };
		ImGui::End();
	}
}
