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
#include "GB/Game/ClanCampfire.h"
#include "GB/Game/ResearchQueue.h"
#include "GB/Game/StockGoals.h"
#include "GB/Game/Tribe.h"
#include "GB/Gameplay/Items.h"
#include "GB/Gameplay/ShippedContent.h"
#include "GB/Gameplay/Techs.h"
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <fstream>
#include <imgui.h>
#include <imgui_internal.h>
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
			if (const auto own = m_Buildings.Defs.find(s); own != m_Buildings.Defs.end() && own->second.Station == s) return Link("building:" + s);   // (T417: the workbench's own building first)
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
			if (capacity > 0)   // (T419: it grows back by its regrowth's seconds, not by the units each regrowth gives)
				e->Notes.push_back(JNum(n, "regenSeconds") > 0.0f ? Fact("Holds {0} at a time and grows back", { { Number(static_cast<float>(capacity)) } })
					: Fact("Holds {0} and does not grow back", { { Number(static_cast<float>(capacity)) } }));
			// T419 (ARRANQUE_NOMADA §D3.6): what it leaves once empty (a felled tree its stump and seed) and what it grows into
			if (const auto oe = n.find("onEmpty"); oe != n.end())
			{
				if (oe->is_string() && oe->get<std::string>() == "remove") e->Notes.push_back(Fact("Gone once it is empty"));
				else if (oe->is_object())
				{
					if (const std::string becomes = JStr(*oe, "becomes"); !becomes.empty())
					{
						e->Notes.push_back(Fact("Once empty it leaves {0}", { { Link("node:" + becomes) } }));
						if (CodexEntry* left = entry("node:" + becomes)) left->Sources.push_back(Fact("Left by {0} once it is empty", { { Link("node:" + id) } }));
					}
					if (const auto g = oe->find("gives"); g != oe->end() && g->is_object())
						if (const std::string got = JStr(*g, "item"); !got.empty())
						{
							ix.NodeItems[id].push_back(got);
							e->Uses.push_back(Fact("Felled to the end it also gives {0}", { { Link("item:" + got, static_cast<int>(JNum(*g, "count", 1.0f))) } }));
							if (CodexEntry* it = entry("item:" + got)) it->Sources.push_back(Fact("Given by {0} when it is felled to the end", { { Link("node:" + id) } }));
						}
				}
			}
			if (const auto gi = n.find("growsInto"); gi != n.end() && gi->is_object())
				if (const std::string into = JStr(*gi, "node"); !into.empty())
				{
					e->Notes.push_back(Fact("Planted, it grows into {0} in {1} days (not in winter)", { { Link("node:" + into) }, { Number(std::round(JNum(*gi, "seconds") / daySeconds * 10.0f) / 10.0f) } }));
					if (CodexEntry* grown = entry("node:" + into)) grown->Sources.push_back(Fact("Grows from {0} planted", { { Link("node:" + id) } }));
				}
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
		// ================================================================== T417: what the templates need, from the same data
		{
			std::map<std::string, const Json*> itemJson;
			for (const Json& i : items) if (const std::string id = JStr(i, "id"); !id.empty()) itemJson[id] = &i;
			auto categoryOf = [&](const std::string& id) { const auto it = itemJson.find(id); return it == itemJson.end() ? std::string() : JStr(*it->second, "category"); };
			auto use = [&](const std::string& item, const std::string& group, const std::string& tpl, const std::string& target = std::string(), int count = 0, const std::string& other = std::string())
			{
				CodexEntry* e = entry(item.find(':') == std::string::npos ? "item:" + item : item);
				if (!e) return;
				for (const CodexUse& u : e->UseList) if (u.Template == tpl && u.Target == target && u.Other == other) return;   // (once)
				e->UseList.push_back({ group, tpl, target, other, count });
			};
			// ---- the nodes: units a stroke, the tool they ask, the items they give
			std::map<std::string, std::vector<std::string>> nodesOfItem;   // item -> node ids
			for (const Json& n : nodes)
			{
				const std::string id = JStr(n, "id");
				if (id.empty()) continue;
				ix.NodeGather[id] = JNum(n, "perGather", 1.0f);
				if (const std::string req = JStr(n, "requires"); !req.empty()) ix.NodeRequires[id] = req;
				if (const auto it = ix.NodeItems.find(id); it != ix.NodeItems.end())
					for (const std::string& item : it->second) nodesOfItem[item].push_back(id);
			}
			// ---- where each node comes out: nodes a hectare by biome (MODO_COLONIA.md "Enciclopedia (T417)", the scale of abundance)
			//   nodes.json spawn: perHectare in its biomes (a spawn in "zones" gathers in a few places: a quarter of it, a step down);
			//   bosques.json patches: the patch's share of the biome x its fill and the ground its patches cover x the node's share of the mix x
			//   the nodes a hectare its spacing packs;
			//   trees.json species: the tree's node and the node of its yield, 0.5 a hectare in the biomes it grows in (the kits place them, no density).
			// The climates of a spawn are not read: the page tells what the data spreads, not this world's climate.
			std::map<std::string, std::map<std::string, float>> nodeBiomes;
			for (const Json& n : nodes)
				if (const auto sp = n.find("spawn"); sp != n.end() && sp->is_object())
				{
					const float per = JNum(*sp, "perHectare") * (sp->contains("zones") ? 0.25f : 1.0f);
					for (const std::string& b : JStrs(*sp, "biomes")) nodeBiomes[JStr(n, "id")][b] += per;
				}
			const Json bosques = ReadJson(dir + "/bosques.json");
			if (bosques.is_object() && bosques.contains("nature") && bosques["nature"].is_object() && bosques["nature"].contains("patches") && bosques["nature"]["patches"].is_array())
				for (const Json& p : bosques["nature"]["patches"])
				{
					const auto mix = p.find("mix");
					const auto biomes = p.find("biomes");
					if (mix == p.end() || !mix->is_array() || biomes == p.end() || !biomes->is_object()) continue;
					float total = 0.0f;
					for (const Json& m : *mix) total += JNum(m, "weight");
					if (total <= 0.0f) continue;
					const float cell = std::max(1.0f, JNum(p, "cell", 60.0f)), r = 0.5f * (JNum(p, "radiusMin") + JNum(p, "radiusMax"));
					const float cover = std::min(1.0f, 3.14159f * r * r / (cell * cell)) * JNum(p, "fill", 1.0f) * (1.0f - JNum(p, "clearings"));
					const float spacing = std::max(0.5f, JNum(p, "spacing", 4.0f));
					const float packed = 10000.0f / (spacing * spacing);
					for (const Json& m : *mix)
						for (auto b = biomes->begin(); b != biomes->end(); ++b)
							if (b.value().is_number()) nodeBiomes[JStr(m, "node")][b.key()] += packed * cover * JNum(m, "weight") / total * b.value().get<float>();
				}
			const Json trees = ReadJson(dir + "/trees.json");
			if (trees.is_object() && trees.contains("species") && trees["species"].is_object())
				for (auto s = trees["species"].begin(); s != trees["species"].end(); ++s)
					for (const std::string& b : JStrs(s.value(), "biomes"))
						for (const char* field : { "node", "yield" })
							if (const std::string node = JStr(s.value(), field); !node.empty()) nodeBiomes[node][b] += 0.5f;
			for (const auto& [node, by] : nodeBiomes)
				if (CodexEntry* e = entry("node:" + node))
					for (const auto& [b, v] : by) e->Biomes[b] += v;
			// an item: the sum of the nodes that give it (an extra found by chance, by its chance)
			for (const Json& n : nodes)
			{
				const std::string id = JStr(n, "id");
				const auto by = nodeBiomes.find(id);
				if (const std::string item = JStr(n, "item"); !item.empty())
					if (CodexEntry* e = entry("item:" + item))
					{
						e->SourceNodes.push_back("node:" + id);
						if (by != nodeBiomes.end()) for (const auto& [b, v] : by->second) e->Biomes[b] += v;
					}
				if (const auto x = n.find("extra"); x != n.end() && x->is_object())
					if (CodexEntry* e = entry("item:" + JStr(*x, "item")))
					{
						e->SourceNodes.push_back("node:" + id);
						const float chance = x->contains("chance") ? JNum(*x, "chance") : 1.0f;
						if (by != nodeBiomes.end()) for (const auto& [b, v] : by->second) e->Biomes[b] += v * chance;
					}
			}
			// ---- the tools: their family, what they add, the nodes the family opens, the trades that use it
			for (const Json& i : items)
			{
				const std::string id = JStr(i, "id"), cat = JStr(i, "category");
				CodexEntry* e = entry("item:" + id);
				if (!e) continue;
				for (const std::string& tag : JStrs(i, "tags"))
					if (tag.rfind("Item.Tool.", 0) == 0 || tag.rfind("Item.Weapon.", 0) == 0)
					{
						e->Family = ToolFamily(tag);
						break;
					}
				e->Ability = JStr(i, "ability");
				e->Power = static_cast<int>(JNum(i, "power"));
				e->Speed = JNum(i, "speed", 1.0f);
				if (!e->Family.empty() && (cat == "tool" || cat == "weapon")) ix.Families[e->Family].push_back(id);
				const std::vector<std::string>& tags = tagsOf[id];
				for (const auto& [node, req] : ix.NodeRequires)
					if (std::any_of(tags.begin(), tags.end(), [&](const std::string& t) { return TagMeets(t, req); })) e->Unlocks.push_back("node:" + node);
				for (auto r = roles.begin(); r != roles.end(); ++r)
					if (const std::string tt = JStr(r.value(), "toolTag"); !tt.empty() && std::any_of(tags.begin(), tags.end(), [&](const std::string& t) { return TagMeets(t, tt); }))
						e->Users.push_back("role:" + r.key());
			}
			for (auto& [family, list] : ix.Families)
				std::sort(list.begin(), list.end(), [&](const std::string& a, const std::string& b)
				{
					const CodexEntry& x = ix.Entries.at("item:" + a);
					const CodexEntry& y = ix.Entries.at("item:" + b);
					return x.Power != y.Power ? x.Power < y.Power : x.Speed != y.Speed ? x.Speed < y.Speed : a < b;
				});
			// ---- the templates
			for (auto& [key, e] : ix.Entries)
			{
				if (e.Kind != "item") { e.Template = e.Kind; continue; }
				const std::string cat = categoryOf(e.Id);
				const bool made = std::any_of(ix.RecipeOutputs.begin(), ix.RecipeOutputs.end(), [&](const auto& r) { return r.second == e.Id; });
				const bool wild = nodesOfItem.count(e.Id) > 0 || std::any_of(ix.HuntItems.begin(), ix.HuntItems.end(), [&](const auto& h) { return std::find(h.second.begin(), h.second.end(), e.Id) != h.second.end(); });
				if ((cat == "tool" || cat == "weapon") && !e.Family.empty()) e.Template = "tool";
				else if (made && !wild) e.Template = "crafted";
				else e.Template = "natural";
			}
			// ---- the chains: how each item is made
			for (const Json& r : recipes)
			{
				const std::string rid = JStr(r, "id"), out = JStr(r, "output"), st = JStr(r, "station");
				CodexEntry* e = entry("item:" + out);
				if (!e) continue;
				CodexChain c;
				c.Recipe = rid;
				c.Tool = JStr(r, "tool");
				c.Count = std::max(1, static_cast<int>(JNum(r, "count", 1.0f)));
				c.Seconds = JNum(r, "seconds");
				if (!st.empty())
				{
					const CodexRef s = station(st);
					if (!s.Key.empty()) c.Station = s.Key;
					else c.StationWord = st;
				}
				if (const auto in = r.find("inputs"); in != r.end() && in->is_object())
					for (auto it = in->begin(); it != in->end(); ++it) c.Inputs.push_back({ "item:" + it.key(), it.value().is_number() ? it.value().get<int>() : 1 });
				if (const auto t = techsOfRecipe.find(rid); t != techsOfRecipe.end() && !t->second.empty()) c.Tech = "tech:" + t->second.front();
				e->Chains.push_back(c);
				if (out == "campfire") for (const auto& [in, n] : c.Inputs) ix.CampfireNeeds[IdOf(in)] = n;
				// the uses of its inputs and of its tool
				const std::string outCat = categoryOf(out);
				const std::string group = outCat == "tool" || outCat == "weapon" ? "tools" : outCat == "container" ? "carry" : outCat == "food" ? "food" : "craft";
				for (const auto& [in, n] : c.Inputs) use(in, group, outCat == "food" ? "To cook {0}" : "To make {0}", "item:" + out, n);
				if (!c.Tool.empty())
					for (const auto& [id, tags] : tagsOf)
						if (std::any_of(tags.begin(), tags.end(), [&](const std::string& t) { return TagMeets(t, c.Tool); })) use(id, "craft", "As the tool to make {0}", "item:" + out);
			}
			// the job that makes it (the work categories' "make:<tag>")
			for (const Json& cj : categories)
				if (const auto js = cj.find("jobs"); js != cj.end() && js->is_array())
					for (const Json& j : *js)
						for (const std::string& pattern : JStrs(j, "match"))
							if (pattern.rfind("make:Item.", 0) == 0)
								for (const auto& [rid, out] : ix.RecipeOutputs)
									if (CodexEntry* e = entry("item:" + out); e && e->Maker.empty())
									{
										const std::vector<std::string>& tags = tagsOf[out];
										if (std::any_of(tags.begin(), tags.end(), [&](const std::string& t) { return TagMeets(t, pattern.substr(5)); })) e->Maker = "work:" + JStr(j, "id");
									}
			// ---- the buildings: their materials and what stands in for them, where they are worth standing
			for (const auto& [id, def] : m_Buildings.Defs)
			{
				const std::string bkey = "building:" + id;
				for (const auto& [item, n] : def.TotalNeeds()) use(item, "build", "To build {0}", bkey, n);
				for (const BuildingPhase& ph : def.Phases)
					for (const auto& [item, subs] : ph.Substitutes)
						for (const std::string& s : subs)
						{
							use(s, "build", "To build {0} instead of {1}", bkey, 0, "item:" + item);
							if (CodexEntry* e = entry("item:" + item); e && std::find(e->Substitutes.begin(), e->Substitutes.end(), std::make_pair("item:" + s, bkey)) == e->Substitutes.end())
								e->Substitutes.push_back({ "item:" + s, bkey });
							if (CodexEntry* e = entry("item:" + s); e && std::find(e->StandsFor.begin(), e->StandsFor.end(), std::make_pair("item:" + item, bkey)) == e->StandsFor.end())
								e->StandsFor.push_back({ "item:" + item, bkey });
						}
				CodexEntry* b = entry(bkey);
				if (!def.Near.empty())
					b->Place.push_back(def.Near == "field" ? Fact("Best beside the fields") : Fact("Best beside {0}", { { entry("node:" + def.Near) ? Link("node:" + def.Near) : Word(def.Near, "node") } }));
				for (const std::string& s : def.Layout.Seek)
				{
					if (s.rfind("node:", 0) == 0) b->Place.push_back(Fact("Best near {0}", { { Link(s) } }));
					else if (s.rfind("item:", 0) == 0) b->Place.push_back(Fact("Best near where the {0} comes from", { { Link(s) } }));
					else if (s == "water") b->Place.push_back(Fact("Best by the water"));
					else if (s == "forest") b->Place.push_back(Fact("Best by the wood"));
					else if (s.rfind("zone:", 0) == 0) b->Place.push_back(Fact("Best with the {0} of the village", { { Word(s.substr(5), "zone") } }));
					else if (entry("building:" + s)) b->Place.push_back(Fact("Best near {0}", { { Link("building:" + s) } }));
				}
				if (def.Layout.Repel > 0.0f) b->Place.push_back(Fact("Keep it away from the houses: it smells, burns or makes noise"));
				if (def.AllowWater) b->Place.push_back(Fact("It may stand in the water"));
				if (def.Layout.Plaza) b->Place.push_back(Fact("It may stand in the middle of the village"));
				if (def.Well) b->Place.push_back(Fact("Where they dig it, water comes out: put it near the houses"));
				if (!def.Zone.empty()) b->Place.push_back(Fact("The village puts it with its {0}", { { Word(def.Zone, "zone") } }));
				if (b->Place.empty()) b->Place.push_back(Fact("Anywhere in the camp: it does not ask for a place"));
			}
			// ---- the other uses of an item, in the player's words
			int fuelBest = 0;
			std::string fuelItem;
			for (const Json& i : items) if (const int f = static_cast<int>(JNum(i, "fuel")); f > fuelBest) { fuelBest = f; fuelItem = JStr(i, "id"); }
			for (const Json& i : items)
			{
				const std::string id = JStr(i, "id");
				if (!entry("item:" + id)) continue;
				const std::vector<std::string>& tags = tagsOf[id];
				auto meets = [&](const std::string& tag) { return std::any_of(tags.begin(), tags.end(), [&](const std::string& t) { return TagMeets(t, tag); }); };
				if (const int f = static_cast<int>(JNum(i, "fuel")); f > 0)
				{
					if (f < fuelBest) use(id, "fire", "Burns in the fire: {0} of them heat as much as one {1}", std::string(), (fuelBest + f - 1) / f, "item:" + fuelItem);
					else use(id, "fire", "Burns in the fire");
				}
				if (const auto d = diet.find("foods"); d != diet.end() && d->is_object() && d->contains(id)) use(id, "food", "The clan eats it");
				else if (JStr(i, "ability") == "Drink") use(id, "drink", "They drink it");
				if (JStr(i, "ability") == "Place") use(id, "fire", "Set down on the ground, it makes a fire");
				if (JNum(i, "bagSlots") > 0.0f) use(id, "carry", "Gives more room in the bag");
				if (meets(JStr(farming, "tool"))) use(id, "farm", "To till the fields");
				for (auto w = weapons.begin(); w != weapons.end(); ++w)
					if (const std::string tag = JStr(w.value(), "tag"); meets(tag)) { use(id, "hunt", "A weapon for the hunt and the fight"); break; }
				if (const auto v = worth.find(id); v != worth.end() && v->is_number() && v->get<float>() > 0.0f) use(id, "trade", "Other clans take it in trade");
				for (const std::string& node : entry("item:" + id)->Unlocks) use(id, "gather", "To gather from {0}", node);
				for (const std::string& role : entry("item:" + id)->Users) use(id, "work", "The tool of the {0}", role);
			}
			for (const Json& tj : techs)
				if (const auto ph = tj.find("physical"); ph != tj.end() && ph->is_object())
					for (const std::string& m : JStrs(*ph, "materials")) use(m, "research", "Needed at hand to find out {0}", "tech:" + JStr(tj, "id"));
			for (auto it = species.begin(); it != species.end(); ++it)
			{
				const std::string tag = JStr(it.value(), "tag");
				for (auto h = hunts.begin(); h != hunts.end(); ++h)
					if (JStr(h.value(), "tag") == tag)
					{
						if (const std::string tool = JStr(h.value(), "toolTag"); !tool.empty())
							for (const CodexRef& r : itemsTagged(tool)) if (!r.Key.empty()) use(r.Key, "hunt", "To hunt {0}", "animal:" + it.key());
						if (h.value().value("fightsBack", false)) entry("animal:" + it.key())->Danger = true;
					}
				for (auto tr = traps.begin(); tr != traps.end(); ++tr)
					if (JStr(tr.value(), "tag") == tag)
						if (const auto c = tr.value().find("cost"); c != tr.value().end() && c->is_object())
							for (auto ci = c->begin(); ci != c->end(); ++ci) use(ci.key(), "hunt", "To set traps for {0}", "animal:" + it.key());
				for (auto p = predators.begin(); p != predators.end(); ++p) if (JStr(p.value(), "tag") == tag) entry("animal:" + it.key())->Danger = true;
				if (const auto hab = it.value().find("habitat"); hab != it.value().end() && hab->is_object())
					for (const std::string& b : JStrs(*hab, "biomes")) entry("animal:" + it.key())->Biomes[b] = -1.0f;   // (lives there: no density)
			}
			for (const Json& c : crops)
			{
				const std::string seed = JStr(c, "seed");
				if (const auto y = c.find("yield"); y != c.end() && y->is_object())
					for (auto it = y->begin(); it != y->end(); ++it) if (it.key() != seed) { use(seed, "farm", "Sown in a field, it gives {0}", "item:" + it.key()); break; }
			}
			for (const Json& n : nodes)
				if (const auto tr = n.find("transplant"); tr != n.end() && tr->is_object())
					use(JStr(*tr, "item"), "farm", "Planted where you choose, it grows into {0}", "node:" + JStr(n, "id"));
			for (const auto& [id, def] : m_Buildings.Defs)
				for (const auto& bonus : def.Workshop.Bonus)
					if (!bonus.Tool.empty())
						for (const auto& [item, tags] : tagsOf)
							if (std::any_of(tags.begin(), tags.end(), [&](const std::string& t) { return TagMeets(t, bonus.Tool); })) use(item, "craft", "Makes the work at {0} faster", "building:" + id);
			// ---- a technology: what it opens, as uses (the page shows only what the clan knows)
			for (const Json& tj : techs)
			{
				const std::string tkey = "tech:" + JStr(tj, "id");
				for (const std::string& r : JStrs(tj, "recipes"))
					if (const auto o = ix.RecipeOutputs.find(r); o != ix.RecipeOutputs.end()) use(tkey, "craft", "Lets them make {0}", "item:" + o->second);
				for (const std::string& bname : JStrs(tj, "buildings"))
				{
					std::string bid = bname;
					for (const auto& [did, def] : m_Buildings.Defs) if (def.Name == bname) bid = did;
					if (entry("building:" + bid)) use(tkey, "build", "Lets them build {0}", "building:" + bid);
				}
				for (const std::string& n : JStrs(tj, "nodes")) use(tkey, "gather", "Lets them work {0}", "node:" + n);
				if (const auto a = techsAfter.find(JStr(tj, "id")); a != techsAfter.end()) for (const std::string& next : a->second) use(tkey, "research", "Opens the way to {0}", "tech:" + next);
			}
			// ---- a building: what it does, as uses
			for (const auto& [id, def] : m_Buildings.Defs)
			{
				const std::string bkey = "building:" + id;
				if (!def.Station.empty())
					for (const Json& r : recipes) if (JStr(r, "station") == def.Station) if (const std::string out = JStr(r, "output"); !out.empty()) use(bkey, "craft", "Where they make {0}", "item:" + out);
				for (const std::string& w : def.Works) if (entry("work:" + w)) use(bkey, "work", "The base of the work {0}", "work:" + w);
				for (const std::string& s : def.Supersedes) if (entry("building:" + s)) use(bkey, "build", "Better than {0}: it takes its place", "building:" + s);
			}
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
		// (T417: a recipe it knows at a station it does not know is not "can make": the copper axe of the forge stays a silhouette)
		for (const auto& [recipe, out] : ix.RecipeOutputs)
		{
			if (RecipeUnknown(t, recipe)) continue;
			bool station = true;
			if (const CodexEntry* e = ix.Find("item:" + out))
				for (const CodexChain& ch : e->Chains)
					if (ch.Recipe == recipe && !ch.Station.empty())
						if (const auto d = m_Buildings.Defs.find(IdOf(ch.Station)); d != m_Buildings.Defs.end() && BuildingUnknown(t, d->second)) station = false;
			if (station) items.insert(out);
		}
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
		CodexRelevance(t);
		return k;
	}

	// ------------------------------------------------------------------ T417: what matters now for the clan
	// The weights (MODO_COLONIA.md "Enciclopedia (T417)", the rule of relevance), each added to the entries and the groups of uses it names:
	//   4  an item a work the clan has begun still lacks (its site's Missing)
	//   3  what the tutorial's step asks: its building and the items it lacks, or the group of uses it is about (fire, food, drink)
	//   2  an item of a stock goal short of its number; the technology being studied and what it needs at hand; the research when the step asks for it
	// An entry weighs its own weight plus the best weight of its uses whose target weighs (an item that builds what is wanted).
	void EditorApp::CodexRelevance(const Tribe& t)
	{
		CodexState& c = m_Codex;
		const CodexIndex& ix = c.Index;
		c.Weight.clear();
		c.Aims.clear();
		auto add = [&](const std::string& key, float w) { c.Weight[key] += w; };
		auto have = [&](const std::string& item) { return StockGoals::Have(t, item); };
		auto lacks = [&](const std::map<std::string, int>& needs)
		{
			std::map<std::string, int> out;
			for (const auto& [item, n] : needs) if (const int short_ = n - have(item); short_ > 0) out[item] = short_;
			return out;
		};
		auto buildingKey = [&](const std::string& nameOrId)
		{
			if (ix.Entries.count("building:" + nameOrId)) return "building:" + nameOrId;
			for (const auto& [id, def] : m_Buildings.Defs) if (def.Name == nameOrId) return "building:" + id;
			return std::string();
		};
		// the works begun
		for (const Tribe::SettlementSite& s : t.SettlementSites())
		{
			if (s.State.Done || s.State.Missing.empty()) continue;
			const std::string key = buildingKey(s.Building);
			c.Aims.push_back({ "work", key, s.State.Missing });
			add(key, 4.0f);
			for (const auto& [item, n] : s.State.Missing) add("item:" + item, 4.0f);
		}
		// the tutorial's step
		const ColonyGuideState& g = m_Guide;
		if (g.Tutorial && !g.Steps.empty())
		{
			const std::string done = g.Steps[static_cast<size_t>(std::clamp(g.At, 0, static_cast<int>(g.Steps.size()) - 1))].Done;
			auto building = [&](const std::string& id)
			{
				const auto d = m_Buildings.Defs.find(id);
				if (d == m_Buildings.Defs.end()) return;
				const std::string key = "building:" + id;
				add(key, 3.0f);
				// (SettlementSites() returns a copy: one list, not begin() of one copy and end() of another, which walked garbage into a bad_alloc)
				const std::vector<Tribe::SettlementSite> sites = t.SettlementSites();
				const bool begun = std::any_of(sites.begin(), sites.end(), [&](const Tribe::SettlementSite& s) { return buildingKey(s.Building) == key; });
				if (begun) return;   // (its site's Missing says it)
				const std::map<std::string, int> short_ = lacks(d->second.TotalNeeds());
				c.Aims.push_back({ "build", key, short_ });
				for (const auto& [item, n] : d->second.TotalNeeds()) add("item:" + item, 3.0f);
			};
			auto cheapest = [&](const std::function<bool(const BuildingDef&)>& fits)
			{
				std::string best;
				int bestCost = 1 << 30;
				for (const auto& [id, def] : m_Buildings.Defs)
				{
					if (!fits(def) || BuildingUnknown(t, def) || !def.Rank.empty()) continue;
					int cost = 0;
					for (const auto& [item, n] : def.TotalNeeds()) cost += n;
					if (cost < bestCost) { bestCost = cost; best = id; }
				}
				return best;
			};
			if (done == "fire" && !t.HasFire())
			{
				add("group:fire", 3.0f);
				if (const BuildingDef* fire = ClanCampfire::Def(&m_Buildings.Defs)) building(fire->Id);   // D116: the campfire is a building
				else
				{
					c.Aims.push_back({ "fire", std::string(), lacks(ix.CampfireNeeds) });
					for (const auto& [item, n] : ix.CampfireNeeds) add("item:" + item, 3.0f);
				}
			}
			else if (done == "all_bedded") building(cheapest([](const BuildingDef& d) { return d.Shelter > 0; }));
			else if (done.rfind("built:", 0) == 0) building(done.substr(6));
			else if (done == "store_food")
			{
				building(cheapest([](const BuildingDef& d) { return !d.Store.empty() || d.StoreCap > 0 || d.FoodCap > 0; }));
				add("group:food", 3.0f);
			}
			else if (done == "winter_ready")
			{
				add("group:food", 3.0f);
				add("group:fire", 3.0f);
				const GuideProgress p = GuideStepProgress(done, t);
				if (p.Values.size() >= 4 && p.Values[2] < p.Values[3])
					if (const ItemLibrary* lib = t.Items())
					{
						std::map<std::string, int> fuel;
						for (const std::string& id : lib->Ids()) if (const ItemDef* d = lib->Find(id); d && d->Fuel > 0) fuel[id] = (p.Values[3] - p.Values[2] + d->Fuel - 1) / d->Fuel;
						c.Aims.push_back({ "winter", std::string(), fuel });
					}
			}
			else if (done == "found_water_food") { add("group:food", 3.0f); add("group:drink", 3.0f); }
			else if (done == "research_queued" || done == "post:researcher" || done.rfind("learned:", 0) == 0) add("group:research", 2.0f);
			else if (done.rfind("stock:", 0) == 0) { const std::string rest = done.substr(6); add("item:" + rest.substr(0, rest.rfind(':')), 3.0f); }   // T465
			else if (done == "known:stone") add("item:stone", 3.0f);
			else if (done == "first_home") building(cheapest([](const BuildingDef& d) { return d.Settles; }));
		}
		// the stock goals short of their number
		for (const auto& [what, n] : t.Goals().All())
		{
			const std::string item = StockGoals::ItemFor(t, what);
			if (item.empty()) continue;
			if (const int short_ = n - have(what); short_ > 0) { c.Aims.push_back({ "goal", "item:" + item, { { item, short_ } } }); add("item:" + item, 2.0f); }
		}
		// the technology being studied
		if (const std::string studying = t.Research().Current(t); !studying.empty()) add("tech:" + studying, 2.0f);
	}

	float EditorApp::CodexWeight(const std::string& key) const
	{
		const CodexState& c = m_Codex;
		auto weight = [&](const std::string& k) { const auto it = c.Weight.find(k); return it == c.Weight.end() ? 0.0f : it->second; };
		float best = 0.0f;
		if (const CodexEntry* e = c.Index.Find(key))
			for (const CodexUse& u : e->UseList) best = std::max(best, weight(u.Target) * (u.Target.empty() ? 0.0f : 1.0f) + weight("group:" + u.Group));
		return weight(key) + best;
	}

	int EditorApp::CodexLacks(const std::string& key, std::string* aim) const
	{
		const std::string item = IdOf(key);
		for (const CodexState::Aim& a : m_Codex.Aims)
			if (const auto it = a.Lacks.find(item); it != a.Lacks.end() && it->second > 0)
			{
				if (aim) *aim = a.Why + (a.Target.empty() ? std::string() : ":" + a.Target);
				return it->second;
			}
		return 0;
	}

	bool EditorApp::CodexGetNow(const Tribe& t, const std::string& key) const
	{
		const CodexIndex& ix = m_Codex.Index;
		const CodexEntry* e = ix.Find(key);
		if (!e) return false;
		if (e->Kind == "building") { const auto d = m_Buildings.Defs.find(e->Id); return d != m_Buildings.Defs.end() && t.CanBuild(e->Id); }
		if (e->Kind == "node") return std::any_of(t.ClanMemory().All().begin(), t.ClanMemory().All().end(), [&](const auto& m) { return m.second.Kind == e->Id && m.second.Amount != 0; });
		if (e->Kind != "item") return false;
		// a source it remembers, not empty when last seen, that it can work (the tool it asks, at hand)
		for (const auto& [name, m] : t.ClanMemory().All())
		{
			if (m.Amount == 0) continue;
			if (std::find(e->SourceNodes.begin(), e->SourceNodes.end(), "node:" + m.Kind) == e->SourceNodes.end()) continue;
			const auto req = ix.NodeRequires.find(m.Kind);
			if (req == ix.NodeRequires.end() || StockGoals::Have(t, req->second) > 0) return true;
		}
		// a recipe it knows with every input at hand
		for (const CodexChain& ch : e->Chains)
		{
			if (RecipeUnknown(t, ch.Recipe)) continue;
			if (std::all_of(ch.Inputs.begin(), ch.Inputs.end(), [&](const auto& in) { return StockGoals::Have(t, IdOf(in.first)) >= in.second; })) return true;
		}
		return false;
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

	namespace
	{
		// T417: the scale of abundance (MODO_COLONIA.md "Enciclopedia (T417)"): nodes a hectare the data spreads in a biome
		int AbundanceLevel(float perHectare)
		{
			if (perHectare < 0.0f) return -1;   // (an animal: it lives there)
			if (perHectare >= 4.0f) return 3;
			if (perHectare >= 0.5f) return 2;
			if (perHectare > 0.0f) return 1;
			return 0;
		}
		const char* AbundanceWord(int level)
		{
			switch (level)
			{
			case 3: return "abundant";
			case 2: return "scarce";
			case 1: return "rare";
			case 0: return "none";
			default: return "lives here";
			}
		}
		const std::vector<std::string>& LandBiomes()
		{
			static const std::vector<std::string> kBiomes = { "Forest", "Meadow", "Shore", "Water", "Rock", "Snow", "Dunes" };
			return kBiomes;
		}
		// what a tool's ability does, in the player's words
		const char* AbilityLine(const std::string& ability, const std::string& family)
		{
			if (ability == "Chop") return "Fells trees and cuts wood";
			if (ability == "Mine") return "Breaks stone and digs out ore";
			if (ability == "Dig") return "Digs and tills the ground";
			if (ability == "Gather") return "Reaps the crops faster";
			if (family.rfind("Item.Weapon", 0) == 0) return "A weapon for the hunt and the fight";
			if (family == "Item.Tool.Fishing") return "Catches fish";
			if (family == "Item.Tool.Knife") return "Cuts and skins";
			if (family == "Item.Tool.Flail") return "Threshes the grain";
			return "A tool of the clan";
		}
	}

	CodexPage EditorApp::CodexPageOf(const std::string& key, const Lang& L, const std::set<std::string>* known, const Tribe* t) const
	{
		CodexPage page;
		const CodexIndex& ix = m_Codex.Index;
		const CodexEntry* e = ix.Find(key);
		if (!e) return page;
		using Line = CodexPage::Line;
		using Piece = Line::Piece;
		page.Key = key;
		page.Template = e->Template;
		for (const auto& [id, title] : CodexSections()) if (id == e->Section) page.Section = L.Text(title);
		page.Icon = e->Icon;
		page.Known = !known || known->count(key) > 0;
		const bool es = L.Code() == "es" && L.On();
		auto isKnown = [&](const std::string& k) { return k.empty() || !known || known->count(k) > 0; };
		auto there = [&](const std::string& k) { return !k.empty() && ix.Entries.count(k) > 0; };
		auto iconOf = [&](const std::string& k) { const CodexEntry* x = ix.Find(k); return x ? x->Icon : std::string(); };
		auto num = [&](float v) { std::string s = NumText(v); if (es) for (char& ch : s) if (ch == '.') ch = ','; return s; };
		auto plain = [&](const std::string& s, const std::string& cid = std::string())
		{
			Line l;
			l.Pieces.push_back({ s, std::string(), std::string() });
			l.Concept = cid;
			return l;
		};
		auto link = [&](const std::string& k, const std::string& prefix = std::string()) { return Piece{ prefix + CodexName(k, L), k, iconOf(k) }; };
		// fills a translated template: {0} {1}... with pieces; false when a piece names what the clan does not know
		auto fill = [&](const std::string& english, const std::vector<std::vector<Piece>>& args, Line& out)
		{
			const std::string tpl = L.Text(english);
			std::string run;
			for (size_t i = 0; i < tpl.size(); ++i)
			{
				if (tpl[i] == '{' && i + 2 < tpl.size() && std::isdigit(static_cast<unsigned char>(tpl[i + 1])) && tpl[i + 2] == '}')
				{
					if (!run.empty()) out.Pieces.push_back({ run, std::string(), std::string() });
					run.clear();
					const size_t n = static_cast<size_t>(tpl[i + 1] - '0');
					if (n < args.size())
						for (size_t p = 0; p < args[n].size(); ++p)
						{
							if (p > 0) out.Pieces.push_back({ ", ", std::string(), std::string() });
							out.Pieces.push_back(args[n][p]);
						}
					i += 2;
					continue;
				}
				run += tpl[i];
			}
			if (!run.empty()) out.Pieces.push_back({ run, std::string(), std::string() });
			if (!out.Pieces.empty()) out.Pieces.front().Text = Lang::Cap(out.Pieces.front().Text);
		};
		// a fact of the index (an English template and its arguments) as a line, the names the clan does not know left out; false when
		// an argument has nothing left (the line would name the unknown)
		auto factLine = [&](const CodexFact& f, Line& out, const std::string& cid = std::string()) -> bool
		{
			std::vector<std::vector<Piece>> args;
			for (const CodexArg& a : f.Args)
			{
				std::vector<Piece> pieces;
				for (const CodexRef& r : a)
				{
					std::string count = r.Count > 0 ? std::to_string(r.Count) + " " : std::string();
					if (!r.Key.empty()) { if (isKnown(r.Key)) pieces.push_back(link(r.Key, count)); }
					else if (r.Number) pieces.push_back({ count + num(std::strtof(r.Text.c_str(), nullptr)), std::string(), std::string() });
					else if (r.Kind == "ui") pieces.push_back({ count + L.Text(r.Text), std::string(), std::string() });
					else if (r.Kind.empty()) pieces.push_back({ count + r.Text, std::string(), std::string() });
					else if (r.Kind == "tech" || r.Kind == "building" || r.Kind == "item" || r.Kind == "node" || r.Kind == "animal") continue;   // (a name with no entry: never shown)
					else pieces.push_back({ count + L.Name(r.Kind, r.Text, Spaced(r.Text)), std::string(), std::string() });
				}
				if (pieces.empty() && !a.empty()) return false;
				args.push_back(std::move(pieces));
			}
			out.Concept = cid;
			fill(f.Template, args, out);
			return true;
		};
		auto facts = [&](const std::vector<CodexFact>& list, const std::string& cid)
		{
			std::vector<Line> out;
			for (const CodexFact& f : list) { Line l; if (factLine(f, l, cid)) out.push_back(std::move(l)); }
			return out;
		};
		// a use as a line: {0} its target (or its count when it has none), {1} the other entry it names; the units only where they matter now
		auto useLine = [&](const CodexUse& u)
		{
			Line l;
			l.Concept = "use." + u.Group;
			std::vector<std::vector<Piece>> args;
			if (!u.Target.empty()) args.push_back({ link(u.Target) });
			else args.push_back({ Piece{ std::to_string(u.Count), std::string(), std::string() } });
			if (!u.Other.empty()) args.push_back({ link(u.Other) });
			fill(u.Template, args, l);
			if (!u.Target.empty() && u.Count > 0 && CodexWeight(u.Target) > 0.0f)
				l.Pieces.push_back({ " (" + L.Text("it takes {0}", u.Count) + ")", std::string(), std::string() });
			return l;
		};
		// the block of the uses: those whose entries the clan knows, the most relevant now first; three in sight, the rest folded
		// how much a use matters now: the weight of what it serves and of its group (CodexRelevance), then the stage's own order of the groups
		// (building and fire first on the first days), then whether the clan can raise or make its target now
		auto useWeight = [&](const CodexUse& u)
		{
			static const std::map<std::string, float> kGroup = { { "build", 0.6f }, { "fire", 0.55f }, { "food", 0.5f }, { "drink", 0.5f }, { "tools", 0.45f },
				{ "carry", 0.4f }, { "craft", 0.35f }, { "gather", 0.35f }, { "hunt", 0.3f }, { "research", 0.25f }, { "work", 0.2f }, { "farm", 0.15f }, { "trade", 0.1f } };
			const auto g = m_Codex.Weight.find("group:" + u.Group);
			const auto base = kGroup.find(u.Group);
			float w = (u.Target.empty() ? 0.0f : CodexWeight(u.Target)) + (g == m_Codex.Weight.end() ? 0.0f : g->second) + (base == kGroup.end() ? 0.0f : base->second);
			if (!u.Other.empty() && u.Group == "build") w -= 0.3f;   // (standing in for another material: after its own uses)
			if (t && !u.Target.empty())
			{
				const CodexEntry* x = ix.Find(u.Target);
				if (x && x->Kind == "building")
					if (const auto d = m_Buildings.Defs.find(x->Id); d != m_Buildings.Defs.end())
					{
						int cost = 0;
						for (const auto& [item, n] : d->second.TotalNeeds()) cost += n;
						w += 0.3f * 10.0f / (10.0f + static_cast<float>(cost));   // (the cheap ones first: the first days raise them)
					}
				if (x && x->Kind == "building" && t->CanBuild(x->Id)) w += 0.5f;
				else if (x && x->Kind == "item" && std::any_of(x->Chains.begin(), x->Chains.end(), [&](const CodexChain& ch) { return !RecipeUnknown(*t, ch.Recipe); })) w += 0.5f;
			}
			return w;
		};
		// the block of the uses: those whose entries the clan knows, one line per verb (its targets together, the weightiest first), the most
		// relevant now first; three in sight, the rest folded under "+N more"
		auto usesBlock = [&](const char* title, const std::vector<CodexUse>& uses, std::vector<Line> first = {})
		{
			CodexPage::Block b;
			b.Title = L.Text(title);
			b.Concept = "benefit";
			struct Group { float W = -1.0f; const CodexUse* Head = nullptr; std::vector<std::pair<float, const CodexUse*>> Targets; std::vector<std::string> Others; };
			std::vector<Group> groups;
			static const CodexUse kBurns = { "fire", "Burns in the fire", std::string(), std::string(), 0 };
			for (const CodexUse& use : uses)
			{
				// (a fuel compared with one the clan does not know yet says only that it burns)
				const CodexUse& u = use.Group == "fire" && !use.Other.empty() && (!there(use.Other) || !isKnown(use.Other)) ? kBurns : use;
				if ((!u.Target.empty() && (!there(u.Target) || !isKnown(u.Target))) || (!u.Other.empty() && (!there(u.Other) || !isKnown(u.Other)))) continue;   // (the unknown is not named nor counted)
				const float w = useWeight(u);
				// (one line a verb: the same template with another target, or standing in for another material, joins the line)
				auto same = std::find_if(groups.begin(), groups.end(), [&](const Group& g) { return g.Head->Group == u.Group && g.Head->Template == u.Template && (g.Head->Other == u.Other || !u.Other.empty()) && !u.Target.empty(); });
				if (same == groups.end()) { groups.push_back(Group{}); same = groups.end() - 1; same->Head = &u; }
				same->W = std::max(same->W, w);
				if (std::none_of(same->Targets.begin(), same->Targets.end(), [&](const auto& x) { return x.second->Target == u.Target; })) same->Targets.push_back({ w, &u });
				if (!u.Other.empty() && std::find(same->Others.begin(), same->Others.end(), u.Other) == same->Others.end()) same->Others.push_back(u.Other);
			}
			std::stable_sort(groups.begin(), groups.end(), [](const Group& a, const Group& x) { return a.W > x.W; });
			std::vector<Line> all = std::move(first);
			for (Group& g : groups)
			{
				std::stable_sort(g.Targets.begin(), g.Targets.end(), [](const auto& a, const auto& x) { return a.first > x.first; });
				if ((g.Targets.size() == 1 && g.Others.size() <= 1) || g.Head->Target.empty()) { all.push_back(useLine(*g.Targets.front().second)); continue; }
				Line l;
				l.Concept = "use." + g.Head->Group;
				std::vector<Piece> names;
				for (size_t i = 0; i < g.Targets.size() && i < 3; ++i) names.push_back(link(g.Targets[i].second->Target));
				std::vector<std::vector<Piece>> args = { names };
				if (!g.Others.empty()) { std::vector<Piece> others; for (const std::string& o : g.Others) others.push_back(link(o)); args.push_back(others); }
				fill(g.Head->Template, args, l);
				if (g.Targets.size() > 3) l.Pieces.push_back({ " " + L.Text("and {0} more", static_cast<int>(g.Targets.size() - 3)), std::string(), std::string() });
				all.push_back(l);
			}
			for (size_t i = 0; i < all.size(); ++i) (i < 3 ? b.Lines : b.More).push_back(std::move(all[i]));
			return b;
		};
		auto chips = [&](const std::map<std::string, float>& biomes, bool all)
		{
			// the biomes as chips: icon, word and pips; "none" kept together on one line of its own
			Line on, off;
			on.Kind = "chips";
			off.Concept = "biome.none";
			std::string none;
			for (const std::string& b : LandBiomes())
			{
				const auto it = biomes.find(b);
				const int level = AbundanceLevel(it == biomes.end() ? 0.0f : it->second);
				if (level == 0) { none += (none.empty() ? "" : ", ") + L.Text(b); continue; }
				on.Pieces.push_back({ L.Text(b) + ": " + L.Text(AbundanceWord(level)), std::string(), m_Codex.Concepts.count("biome." + b) ? m_Codex.Concepts.at("biome." + b).Icon : std::string(), level });
			}
			std::vector<Line> out;
			if (!on.Pieces.empty()) out.push_back(on);
			if (all && !none.empty()) out.push_back(plain(L.Text("None in: {0}", none), "danger"));
			return out;
		};
		auto chainLine = [&](const CodexChain& ch, const std::string& product)
		{
			Line l;
			l.Kind = "chain";
			l.Concept = "chain";
			for (const auto& [in, n] : ch.Inputs)
				l.Pieces.push_back(isKnown(in) ? link(in, std::to_string(n) + " ") : Piece{ std::to_string(n) + " ?", std::string(), "?" });
			l.Pieces.push_back({ "->", std::string(), std::string() });
			if (!ch.Station.empty()) l.Pieces.push_back(isKnown(ch.Station) ? link(ch.Station) : Piece{ "?", std::string(), "?" });
			else l.Pieces.push_back({ L.Text("by hand"), std::string(), "make" });
			l.Pieces.push_back({ "->", std::string(), std::string() });
			l.Pieces.push_back(link(product, ch.Count > 1 ? std::to_string(ch.Count) + " " : std::string()));
			return l;
		};
		// ---- not known yet: a silhouette and how to come across it, naming nothing the clan does not know
		if (!page.Known)
		{
			page.Title = "?";
			CodexPage::Block hint;
			hint.Title = L.Text("How to find it");
			hint.Concept = "source";
			if (e->Kind == "item" || e->Kind == "node" || e->Kind == "animal")
				for (Line& l : chips(e->Biomes, false)) { l.Concept = "source"; hint.Lines.push_back(std::move(l)); }
			for (Line& l : facts(e->Hint, "technique"))
			{
				const bool names = std::any_of(l.Pieces.begin(), l.Pieces.end(), [](const Piece& p) { return !p.Key.empty(); });
				if (names || e->Kind != "item") hint.Lines.push_back(std::move(l));   // (a hint of only words, as "Found in: Forest", is said by the chips)
			}
			if (e->Kind == "item" && !e->Chains.empty() && (!t || std::all_of(e->Chains.begin(), e->Chains.end(), [&](const CodexChain& ch) { return RecipeUnknown(*t, ch.Recipe); })))
				hint.Lines.push_back(plain(L.Text("Made with a technique your clan does not know yet"), "technique"));
			if (hint.Lines.empty()) hint.Lines.push_back(plain(L.Text("Your clan has not come across it yet")));
			page.Blocks.push_back(hint);
			return page;
		}
		page.Title = Lang::Cap(CodexName(key, L));
		page.Desc = e->Desc.empty() ? std::string() : L.Text(e->Desc);
		// ---- the head: what the clan has of it, the nearest source it knows, what the aim lacks
		if (t && e->Kind == "item")
		{
			const int have = StockGoals::Have(*t, e->Id);
			page.Context.push_back(plain(L.Text("In store and in the bags: {0}", have), "storage"));
			if (e->Template != "crafted" || !e->SourceNodes.empty())
			{
				const glm::vec2 from = t->Config.Economy.Camp;
				float best = FLT_MAX;
				std::string bestNode;
				for (const auto& [name, m] : t->ClanMemory().All())
				{
					if (m.Amount == 0 || std::find(e->SourceNodes.begin(), e->SourceNodes.end(), "node:" + m.Kind) == e->SourceNodes.end()) continue;
					// (a source it cannot work yet counts as farther: the nearest it can work is the answer)
					const auto req = ix.NodeRequires.find(m.Kind);
					const bool workable = req == ix.NodeRequires.end() || StockGoals::Have(*t, req->second) > 0;
					if (const float d = glm::distance(m.Pos, from) + (workable ? 0.0f : 100000.0f); d < best) { best = d; bestNode = "node:" + m.Kind; }
				}
				if (!bestNode.empty())
				{
					Line l;
					l.Concept = "source";
					fill("Nearest source you know: {0}, {1} m from the camp", { { link(bestNode) }, { Piece{ std::to_string(static_cast<int>(std::fmod(best, 100000.0f))), std::string(), std::string() } } }, l);
					page.Context.push_back(l);
				}
				else if (!e->SourceNodes.empty())
				{
					std::string where;
					float top = 0.0f;
					for (const auto& [b, v] : e->Biomes) if (v > top) { top = v; where = b; }
					page.Context.push_back(plain(where.empty() ? L.Text("No source known yet: explore") : L.Text("No source known yet: look in the {0}", L.Text(where)), "source"));
				}
			}
			std::string aim;
			if (const int lacks = CodexLacks(key, &aim); lacks > 0)
			{
				Line l;
				l.Concept = "aim";
				const std::string why = aim.substr(0, aim.find(':'));
				const std::string target = aim.find(':') == std::string::npos ? std::string() : aim.substr(aim.find(':') + 1);
				if (!target.empty() && there(target) && (why == "work" || why == "build"))
					fill(why == "work" ? "You lack {0} for the work of {1}" : "You lack {0} for {1}", { { Piece{ std::to_string(lacks), std::string(), std::string() } }, { link(target) } }, l);
				else if (why == "fire") fill("You lack {0} for the campfire", { { Piece{ std::to_string(lacks), std::string(), std::string() } } }, l);
				else if (why == "winter") fill("You lack {0} for the winter", { { Piece{ std::to_string(lacks), std::string(), std::string() } } }, l);
				else fill("You lack {0} for your stock goal", { { Piece{ std::to_string(lacks), std::string(), std::string() } } }, l);
				page.Context.push_back(l);
			}
			else page.Context.push_back(plain(L.Text("Your current aim does not ask for it"), "aim"));
		}
		else if (t && e->Kind == "building")
		{
			int standing = 0;
			for (const Tribe::SettlementSite& s : t->SettlementSites()) if (s.State.Done && (s.Building == e->Id || s.Building == e->Name)) ++standing;
			page.Context.push_back(plain(L.Text("Standing in your camp: {0}", standing), "camp"));
			for (const CodexState::Aim& a : m_Codex.Aims)
				if (a.Target == key && !a.Lacks.empty())
				{
					Line l;
					l.Concept = "aim";
					std::vector<Piece> lacks;
					for (const auto& [item, n] : a.Lacks) if (there("item:" + item)) lacks.push_back(link("item:" + item, std::to_string(n) + " "));
					fill("You lack: {0}", { lacks }, l);
					page.Context.push_back(l);
					break;
				}
		}
		const std::string& tpl = e->Template;
		// ---- the templates
		if (tpl == "natural" || tpl == "crafted" || tpl == "tool")
		{
			if (tpl == "natural")
			{
				CodexPage::Block where;
				where.Title = L.Text("Where it comes out");
				where.Concept = "source";
				where.Lines = chips(e->Biomes, true);
				if (where.Lines.empty()) where.Lines.push_back(plain(L.Text("It does not grow in the wild")));
				page.Blocks.push_back(where);
			}
			// the sources: the nodes it knows, by what they ask; the hunts
			CodexPage::Block source;
			source.Title = L.Text(tpl == "natural" ? "Source" : "How it is got");
			source.Concept = "source";
			{
				std::map<std::string, std::vector<Piece>> byTool;   // the tag a node asks ("" = by hand) -> the known nodes
				bool unknownSource = false;
				for (const std::string& n : e->SourceNodes)
				{
					if (!isKnown(n)) { unknownSource = true; continue; }
					const auto req = ix.NodeRequires.find(IdOf(n));
					std::vector<Piece>& list = byTool[req == ix.NodeRequires.end() ? std::string() : req->second];
					if (std::none_of(list.begin(), list.end(), [&](const Piece& p) { return p.Key == n; })) list.push_back(link(n));
				}
				for (const auto& [tool, nodesOf] : byTool)
				{
					Line l;
					if (tool.empty()) { fill("From {0}: by hand, no tool needed", { nodesOf }, l); l.Concept = "source"; }
					else
					{
						std::vector<Piece> tools;
						if (const auto f = ix.Families.find(ToolFamily(tool)); f != ix.Families.end())
							for (const std::string& id : f->second) if (isKnown("item:" + id)) { tools.push_back(link("item:" + id)); break; }
						if (tools.empty()) tools.push_back({ L.Text("a tool your clan cannot make yet"), std::string(), std::string() });
						fill("From {0}: needs {1}", { nodesOf, tools }, l);
						l.Concept = "tool";
					}
					source.Lines.push_back(l);
				}
				for (const auto& [animal, gives] : ix.HuntItems)
					if (std::find(gives.begin(), gives.end(), e->Id) != gives.end() && isKnown("animal:" + animal))
					{
						Line l;
						l.Concept = "use.hunt";
						fill("Hunting {0} gives it", { { link("animal:" + animal) } }, l);
						source.Lines.push_back(l);
					}
				if (byTool.empty() && tpl == "natural" && unknownSource && source.Lines.empty()) source.Lines.push_back(plain(L.Text("Your clan has not found where it comes from yet: explore"), "source"));
				// the techniques its nodes ask
				for (const std::string& n : e->SourceNodes)
					if (const CodexEntry* node = ix.Find(n); node && !node->Techs.empty() && isKnown(n))
					{
						std::vector<Piece> techs;
						for (const std::string& tech : node->Techs) if (isKnown("tech:" + tech)) techs.push_back(link("tech:" + tech));
						if (techs.empty()) source.Lines.push_back(plain(L.Text("Some of its sources need a technique your clan does not know yet"), "technique"));
						else { Line l; l.Concept = "technique"; fill("Worked with {0}", { techs }, l); source.Lines.push_back(l); }
						break;
					}
			}
			// how it is made
			CodexPage::Block made;
			made.Title = L.Text("How it is made");
			made.Concept = "chain";
			for (const CodexChain& ch : e->Chains)
			{
				if (made.Lines.size() >= 2) break;
				const bool open = !t || !RecipeUnknown(*t, ch.Recipe);
				if (!open && known) continue;   // (a way of making it the clan does not know: not shown)
				made.Lines.push_back(chainLine(ch, key));
				if (ch.Seconds > 0.0f) made.Lines.push_back(plain(L.Text("A batch takes {0} s of work", num(ch.Seconds)), "time"));
				if (!ch.Tool.empty())
				{
					std::vector<Piece> tools;
					if (const auto f = ix.Families.find(ToolFamily(ch.Tool)); f != ix.Families.end())
						for (const std::string& id : f->second) if (isKnown("item:" + id)) { tools.push_back(link("item:" + id)); break; }
					Line l;
					l.Concept = "tool";
					if (tools.empty()) l = plain(L.Text("Needs a tool your clan cannot make yet"), "tool");
					else fill("Needs {0} at hand", { tools }, l);
					made.Lines.push_back(l);
				}
			}
			if (made.Lines.empty() && !e->Chains.empty()) made.Lines.push_back(plain(L.Text("Your clan does not know how to make it yet"), "technique"));
			if (!e->Maker.empty() && !made.Lines.empty()) { Line l; l.Concept = "trade"; fill("Made by whoever does {0}", { { link(e->Maker) } }, l); made.Lines.push_back(l); }
			if (tpl == "crafted")
			{
				// where its ingredients lack
				for (const CodexChain& ch : e->Chains)
				{
					for (const auto& [in, n] : ch.Inputs)
					{
						const CodexEntry* x = ix.Find(in);
						if (!x || !isKnown(in) || x->Template != "natural" || x->Biomes.empty()) continue;
						std::string none;
						for (const std::string& b : LandBiomes()) if (b != "Water" && AbundanceLevel(x->Biomes.count(b) ? x->Biomes.at(b) : 0.0f) == 0) none += (none.empty() ? "" : ", ") + L.Text(b);
						if (none.empty()) continue;
						Line l;
						l.Concept = "danger";
						fill("No {0} in: {1}", { { link(in) }, { Piece{ none, std::string(), std::string() } } }, l);
						made.More.push_back(l);
					}
					break;
				}
			}
			// a tool: what for, the benefit against the hand and the last tool, the wear, who, the next one
			if (tpl == "tool")
			{
				CodexPage::Block what;
				what.Title = L.Text("What it is for");
				what.Concept = "use.tools";
				what.Lines.push_back(plain(L.Text(AbilityLine(e->Ability, e->Family)), "use.tools"));
				page.Blocks.push_back(what);
				CodexPage::Block gain;
				gain.Title = L.Text("What it gains");
				gain.Concept = "benefit";
				// the pace of the work (T427, ColonyNumbers.h: the simulation's formulas, as the card and the tooltips): the swing's speed times the
				// units a strike over the nodes the tool works, with their hardness
				const NumbersData numbers = NumbersOf(t);
				auto rate = [&](const CodexEntry& x) { const ItemDef* d = m_Items.Find(x.Id); return d ? ToolRate(numbers, *d) : x.Speed; };
				const CodexEntry* base = nullptr;
				if (const auto f = ix.Families.find(e->Family); f != ix.Families.end())
					for (const std::string& id : f->second) if (const CodexEntry* x = ix.Find("item:" + id); x && x != e && isKnown(x->Key) && rate(*x) < rate(*e) - 1e-3f) { if (!base || rate(*x) < rate(*base)) base = x; }
				const float mine = rate(*e);
				const float top = std::max(mine, base ? rate(*base) : 1.0f);
				if (!e->Unlocks.empty() && !base)
				{
					Line hand;
					hand.Kind = "bar";
					hand.Concept = "benefit";
					hand.Value = 0.0f;
					hand.Max = top;
					hand.Pieces.push_back({ L.Text("By hand: it cannot be done"), std::string(), std::string() });
					gain.Lines.push_back(hand);
				}
				if (base)
				{
					Line l;
					l.Kind = "bar";
					l.Concept = "benefit";
					l.Value = rate(*base);
					l.Max = top;
					fill("{0}: x1", { { link(base->Key) } }, l);
					gain.Lines.push_back(l);
				}
				{
					Line l;
					l.Kind = "bar";
					l.Concept = "benefit";
					l.Value = mine;
					l.Max = top;
					if (base) fill("{0}: x{1}, faster than {2}", { { link(key) }, { Piece{ num(std::round(mine / rate(*base) * 10.0f) / 10.0f), std::string(), std::string() } }, { link(base->Key) } }, l);
					else fill("{0}: x1", { { link(key) } }, l);
					gain.Lines.push_back(l);
				}
				std::vector<Piece> opens;
				for (const std::string& n : e->Unlocks) if (isKnown(n) && there(n)) opens.push_back(link(n));
				if (!opens.empty()) { Line l; l.Concept = "use.gather"; fill(base ? "By hand it cannot be done; it opens: {0}" : "It opens: {0}", { opens }, l); gain.Lines.push_back(l); }
				else if (!e->Unlocks.empty()) gain.Lines.push_back(plain(L.Text("Opens sources your clan has not found yet"), "use.gather"));
				// T427: the numbers, from the data: against the plainest and the one before it, the pace, the power node by node, in a fight
				if (const ItemDef* d = m_Items.Find(e->Id))
					for (const std::string& fact : ToolFacts(L, numbers, *d)) gain.Lines.push_back(plain(fact, "benefit"));
				page.Blocks.push_back(gain);
				CodexPage::Block wear;
				wear.Title = L.Text("Wear and who uses it");
				wear.Concept = "durability";
				wear.Lines.push_back(plain(L.Text("It does not wear out nor break: it needs no repair"), "durability"));
				std::vector<Piece> users;
				for (const std::string& r : e->Users) if (there(r)) users.push_back(link(r));
				if (!users.empty()) { Line l; l.Concept = "trade"; fill("Anyone who carries it; it is the tool of the {0}", { users }, l); wear.Lines.push_back(l); }
				else wear.Lines.push_back(plain(L.Text("Anyone who carries it"), "trade"));
				page.Blocks.push_back(wear);
				// the next one: the next tool of its family that does more (a silhouette while the clan does not know it)
				if (const auto f = ix.Families.find(e->Family); f != ix.Families.end())
				{
					const CodexEntry* next = nullptr;
					for (const std::string& id : f->second) if (const CodexEntry* x = ix.Find("item:" + id); x && rate(*x) > mine + 1e-3f) { next = x; break; }
					if (next)
					{
						Line l;
						l.Concept = "upgrade";
						if (isKnown(next->Key)) fill("The next one: {0}, x{1}", { { link(next->Key) }, { Piece{ num(std::round(rate(*next) / mine * 10.0f) / 10.0f), std::string(), std::string() } } }, l);
						else { l.Pieces.push_back({ L.Text("The next one:") + " ", std::string(), std::string() }); l.Pieces.push_back({ "?", std::string(), "?" }); }
						made.Lines.push_back(l);
					}
				}
			}
			if (tpl == "natural") { page.Blocks.push_back(source); if (!made.Lines.empty()) page.Blocks.push_back(made); }
			else { page.Blocks.push_back(made); if (!source.Lines.empty()) page.Blocks.push_back(source); }
			// what can stand in for it, and what it stands in for
			CodexPage::Block subs;
			subs.Title = L.Text("Instead");
			subs.Concept = "substitute";
			{
				// one line for each thing that can stand in for it, with the buildings where it can (three named, the rest counted)
				std::map<std::string, std::vector<std::string>> by;
				for (const auto& [item, building] : e->Substitutes) if (isKnown(item) && isKnown(building) && there(building)) by[item].push_back(building);
				for (const auto& [item, buildings] : by)
				{
					Line l;
					l.Concept = "substitute";
					std::vector<Piece> names;
					for (size_t i = 0; i < buildings.size() && i < 3; ++i) names.push_back(link(buildings[i]));
					fill("{0} can be brought instead of it for {1}", { { link(item) }, names }, l);
					if (buildings.size() > 3) l.Pieces.push_back({ " " + L.Text("and {0} more", static_cast<int>(buildings.size() - 3)), std::string(), std::string() });
					(subs.Lines.size() < 3 ? subs.Lines : subs.More).push_back(l);
				}
			}
			if (tpl != "tool") page.Blocks.push_back(usesBlock("What it is for", e->UseList));
			else
			{
				std::vector<CodexUse> others;
				for (const CodexUse& u : e->UseList) if (u.Group != "gather" && u.Group != "work") others.push_back(u);
				if (!others.empty()) page.Blocks.push_back(usesBlock("Other uses", others));
			}
			if (!subs.Lines.empty()) page.Blocks.push_back(subs);   // (what stands in for it: after what it is for)
			// the buttons: the sources on the map; ask them to gather it (a stock goal: StockGoals posts the gathering)
			if (tpl == "natural")
			{
				Line map = plain(L.Text("See the sources on the map"), "map");
				map.Command = "colony codex map " + e->Id;
				page.Buttons.push_back(map);
				bool workable = false;
				for (const std::string& n : e->SourceNodes)
					if (isKnown(n)) { const auto req = ix.NodeRequires.find(IdOf(n)); if (req == ix.NodeRequires.end() || (t && StockGoals::Have(*t, req->second) > 0)) workable = true; }
				if (workable && t)
				{
					const int have = StockGoals::Have(*t, e->Id);
					int more = CodexLacks(key);
					if (more <= 0) more = std::max(1, m_Colony.StockCount);
					Line ask = plain(L.Text("Ask them to gather {0} (keep {1} in store)", more, have + more), "use.gather");
					ask.Command = "colony stock set " + e->Id + " " + std::to_string(have + more);
					page.Buttons.push_back(ask);
				}
			}
			return page;
		}
		if (tpl == "building")
		{
			std::vector<Line> first;
			for (const Provision& p : e->Gives) first.push_back(plain(Lang::Cap(GiveLineOf(p, false, L).Text), "benefit"));
			page.Blocks.push_back(usesBlock("What it does for the clan", e->UseList, std::move(first)));
			CodexPage::Block cost;
			cost.Title = L.Text("Cost");
			cost.Concept = "use.build";
			const auto d = m_Buildings.Defs.find(e->Id);
			if (d != m_Buildings.Defs.end())
			{
				Line all;
				all.Kind = "chips";
				for (const auto& [item, n] : d->second.TotalNeeds())
					all.Pieces.push_back(isKnown("item:" + item) ? link("item:" + item, std::to_string(n) + " ") : Piece{ std::to_string(n) + " ?", std::string(), "?" });
				if (!all.Pieces.empty()) cost.Lines.push_back(all);
				for (const BuildingPhase& ph : d->second.Phases)
					for (const auto& [item, list] : ph.Substitutes)
					{
						std::vector<Piece> s;
						for (const std::string& x : list) if (isKnown("item:" + x) && there("item:" + x)) s.push_back(link("item:" + x));
						if (s.empty() || !isKnown("item:" + item)) continue;
						Line l;
						l.Concept = "substitute";
						fill("Instead of {0}: {1}", { { link("item:" + item) }, s }, l);
						auto seen = [&](const std::vector<Line>& v) { return std::any_of(v.begin(), v.end(), [&](const Line& x) { return x.Concept == "substitute" && x.Pieces.size() == l.Pieces.size() && x.Pieces[1].Key == l.Pieces[1].Key; }); };
						if (!seen(cost.Lines) && !seen(cost.More)) (cost.Lines.size() < 3 ? cost.Lines : cost.More).push_back(l);
					}
				for (const std::string& tech : e->Techs)
					if (isKnown("tech:" + tech)) { Line l; l.Concept = "technique"; fill("Opened by {0}", { { link("tech:" + tech) } }, l); cost.More.push_back(l); }
			}
			page.Blocks.push_back(cost);
			CodexPage::Block place;
			place.Title = L.Text("Where to put it");
			place.Concept = "place";
			place.Lines = facts(e->Place, "place");
			page.Blocks.push_back(place);
			return page;
		}
		// ---- a technology, an animal, a plant or node, a work, a trade, a need: what it opens or solves, what it asks first, what it changes
		if (!e->Biomes.empty())
		{
			CodexPage::Block where;
			where.Title = L.Text(e->Kind == "animal" ? "Where it lives" : "Where it comes out");
			where.Concept = "source";
			where.Lines = chips(e->Biomes, e->Kind != "animal");
			if (!where.Lines.empty()) page.Blocks.push_back(where);
		}
		{
			std::vector<Line> first;
			if (e->Danger) first.push_back(plain(L.Text("Dangerous: it fights back or hunts people"), "danger"));
			if (e->Kind == "tech" || e->Kind == "building")
			{
				CodexPage::Block b = usesBlock(e->Kind == "tech" ? "What it opens" : "What it does for the clan", e->UseList, std::move(first));
				for (const GiveLine& g : TechImproves(e->ModifierValues, L)) (b.Lines.size() < 3 ? b.Lines : b.More).push_back(plain(L.Text("Improves: {0}", g.Text), "benefit"));
				if (b.Lines.empty()) b.Lines.push_back(plain(L.Text("Nothing your clan knows yet")));
				page.Blocks.push_back(b);
			}
			else
			{
				CodexPage::Block b;
				b.Title = L.Text(e->Kind == "need" ? "What meets it" : e->Kind == "animal" ? "What it gives" : "What it is for");
				b.Concept = "benefit";
				std::vector<Line> all = std::move(first);
				for (Line& l : facts(e->Uses, "benefit")) all.push_back(std::move(l));
				for (size_t i = 0; i < all.size(); ++i) (i < 3 ? b.Lines : b.More).push_back(std::move(all[i]));
				if (b.Lines.empty()) b.Lines.push_back(plain(L.Text("Nothing your clan knows yet")));
				page.Blocks.push_back(b);
			}
		}
		{
			CodexPage::Block b;
			b.Title = L.Text(e->Kind == "tech" ? "What it asks first" : e->Kind == "need" ? "Where it comes from" : "How to get it");
			b.Concept = "technique";
			std::vector<Line> all;
			for (const CodexFact& f : e->Sources)
				if (e->Biomes.empty() || (f.Template.rfind("Lives in", 0) != 0 && f.Template.rfind("Found in", 0) != 0)) { Line l; if (factLine(f, l, "technique")) all.push_back(std::move(l)); }   // (the biomes: in their own block)
			for (size_t i = 0; i < all.size(); ++i) (i < 3 ? b.Lines : b.More).push_back(std::move(all[i]));
			if (!b.Lines.empty()) page.Blocks.push_back(b);
		}
		{
			CodexPage::Block b;
			b.Title = L.Text("What changes");
			b.Concept = "benefit";
			std::vector<Line> all = facts(e->Notes, "benefit");
			for (size_t i = 0; i < all.size(); ++i) (i < 3 ? b.Lines : b.More).push_back(std::move(all[i]));
			if (!b.Lines.empty()) page.Blocks.push_back(b);
		}
		return page;
	}

	// ------------------------------------------------------------------ `colony codex ...`
	CommandResult EditorApp::CodexCommand(const std::vector<std::string>& a)
	{
		const char* usage = "colony codex [open|close|status|<id>|search <text>|section <id>|back|forward|links [<where>]|follow [<where>] <n>|filter now|lack|off|known [on|off]|more|map <item>|audit|reload]";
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
			m_Guide.Big = false;       // (T417: the big map and the encyclopedia both stand in the middle: one at a time)
			m_Colony.Tab = "codex";
		};
		// a line of a page as text: a link's name in [ ], a chip's pips as "(2/3)", a bar as its value, a button with what it queues
		auto lineText = [](const CodexPage::Line& l)
		{
			std::string s;
			for (size_t i = 0; i < l.Pieces.size(); ++i)
			{
				const CodexPage::Line::Piece& p = l.Pieces[i];
				if (l.Kind == "chips" && i > 0) s += "; ";
				else if (l.Kind == "chain" && i > 0) s += " ";
				s += p.Key.empty() ? p.Text : "[" + p.Text + "]";
				if (p.Level >= 0) s += " (" + std::to_string(p.Level) + "/3)";
			}
			if (l.Kind == "bar") { char v[48]; std::snprintf(v, sizeof v, " {bar %.2f/%.2f}", static_cast<double>(l.Value), static_cast<double>(l.Max)); s += v; }
			if (!l.Command.empty()) s += " {" + l.Command + "}";
			return s;
		};
		auto status = [&]() -> std::string
		{
			const bool on = m_Colony.Tab == "codex";
			std::string filters = std::string(c.OnlyKnown ? ", only known" : "") + (c.Filter.empty() ? std::string() : ", filter " + c.Filter);
			if (c.Current.empty()) return std::string("codex ") + (on ? "open" : "closed") + ", no entry; section " + c.Section + (c.Search.empty() ? std::string() : ", search '" + c.Search + "'") + filters;
			const std::set<std::string>* known = t ? &CodexKnown(*t, true) : nullptr;
			const CodexPage p = CodexPageOf(c.Current, english, known, t);
			std::string s = std::string("codex ") + (on ? "open" : "closed") + ": " + p.Key + " \"" + p.Title + "\" (" + p.Section + "), known: " + (p.Known ? "yes" : "no")
				+ "; template " + p.Template;
			if (!p.Known) s += "; a silhouette, nothing named";
			s += "; back " + std::to_string(c.Back.size()) + ", forward " + std::to_string(c.Forward.size()) + filters;
			for (const CodexPage::Line& l : p.Context) s += "\n  > " + lineText(l);
			for (const CodexPage::Line& l : p.Buttons) s += "\n  [button] " + lineText(l);
			const bool unfolded = c.Unfolded.count(c.Current) > 0;
			for (const CodexPage::Block& b : p.Blocks)
			{
				s += "\n  " + b.Title + ": ";
				for (size_t i = 0; i < b.Lines.size(); ++i) s += (i > 0 ? " | " : "") + lineText(b.Lines[i]);
				if (!b.More.empty())
				{
					s += " | +" + std::to_string(b.More.size()) + " more" + (unfolded ? ":" : "");
					if (unfolded) for (const CodexPage::Line& l : b.More) s += " | " + lineText(l);
				}
			}
			return s;
		};
		if (sub == "status") return { true, status() };
		// T417: the list's filters, the "+N more" of a page, the sources of an item on the map
		if (sub == "filter")
		{
			const std::string f = a.size() > 2 ? a[2] : "off";
			if (f == "now" || f == "lack") c.Filter = c.Filter == f && a.size() < 4 ? std::string() : f;
			else if (f == "off" || f == "none") c.Filter.clear();
			else return { false, "usage: colony codex filter now|lack|off" };
			if (!c.Filter.empty()) { c.Search.clear(); c.SearchBuf[0] = 0; }
			std::string list;
			int n = 0;
			if (t && !c.Filter.empty())
			{
				const std::set<std::string>& known = CodexKnown(*t, true);
				for (const std::string& key : CodexList(*t, known)) { if (n < 12) list += (n == 0 ? ": " : ", ") + key; ++n; }
			}
			return { true, c.Filter.empty() ? std::string("filter off") : "filter " + c.Filter + ": " + std::to_string(n) + " entries" + list };
		}
		if (sub == "known")
		{
			c.OnlyKnown = a.size() > 2 ? a[2] == "on" : !c.OnlyKnown;
			return { true, std::string("only known ") + (c.OnlyKnown ? "on" : "off") };
		}
		if (sub == "more")
		{
			if (c.Current.empty()) return { false, "no entry open" };
			if (!c.Unfolded.erase(c.Current)) c.Unfolded.insert(c.Current);
			return { true, status() };
		}
		if (sub == "map")
		{
			if (a.size() < 3) return { false, "usage: colony codex map <item>" };
			const std::string key = CodexResolve(a[2]);
			if (key.rfind("item:", 0) != 0) return { false, "no item '" + a[2] + "' in the encyclopedia" };
			if (!t) return { false, "no colony: director colony on, and a world with clans" };
			if (m_Colony.Tab == "codex") m_Colony.Tab.clear();
			const CommandResult item = Execute("colony map item " + IdOf(key));
			Execute("colony map big on");
			return { item.Ok, item.Message };
		}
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
			c.Filter.clear();
			const std::vector<std::string> found = CodexFind(text, t ? &CodexKnown(*t, true) : nullptr);   // (T417: the search names only what the clan knows)
			std::string s = "search '" + text + "': " + std::to_string(found.size()) + " found";
			for (size_t i = 0; i < found.size() && i < 12; ++i) s += (i == 0 ? ": " : ", ") + found[i];
			return { true, s };
		}
		if (sub == "links")
		{
			// T421: `links <where>` only those of a sheet (their numbers stay those of `follow <n>`); a word of running text between quotes; and the
			// names found of what the clan does not know, which are not links
			const bool now = !c.LinksNow.empty() || !c.UnlinkedNow.empty();   // (both lists of the same frame)
			const std::vector<CodexState::Link>& links = now ? c.LinksNow : c.Links;
			const std::vector<CodexState::Link>& unlinked = now ? c.UnlinkedNow : c.Unlinked;
			const std::string only = a.size() > 2 ? a[2] : std::string();
			std::string rows;
			int n = 0;
			for (size_t i = 0; i < links.size(); ++i)
			{
				if (!only.empty() && links[i].Where != only) continue;
				++n;
				rows += "\n  " + std::to_string(i) + " " + links[i].Where + " -> " + links[i].Key + (links[i].Word.empty() ? std::string() : " '" + links[i].Word + "'");
			}
			for (const CodexState::Link& u : unlinked)
				if (only.empty() || u.Where == only) rows += "\n  not linked (unknown): " + u.Where + " -> " + u.Key + " '" + u.Word + "'";
			return { true, std::to_string(n) + " links drawn" + (only.empty() ? std::string() : " in " + only) + rows };
		}
		if (sub == "follow")
		{
			const std::vector<CodexState::Link>& links = !c.LinksNow.empty() || !c.UnlinkedNow.empty() ? c.LinksNow : c.Links;   // (the frame `links` lists)
			int n = a.size() > 2 ? std::atoi(a[2].c_str()) : -1;
			if (a.size() > 3)   // T421: `follow <where> <n>`, the n-th link of a sheet (0 the first)
			{
				n = -1;
				for (int i = 0, k = std::atoi(a[3].c_str()); i < static_cast<int>(links.size()); ++i)
					if (links[static_cast<size_t>(i)].Where == a[2] && k-- == 0) { n = i; break; }
			}
			if (n < 0 || n >= static_cast<int>(links.size())) return { false, "no link " + (a.size() > 2 ? a[2] : std::string("?")) + " (colony codex links)" };
			const std::string command = "colony codex " + links[static_cast<size_t>(n)].Key;   // (what the click queues)
			const CommandResult r = Execute(command);
			return { r.Ok, command + " -> " + r.Message };
		}
		if (sub == "audit")
		{
			// T417: the entries by template, the fields each template asks that the data does not give, the "what it is for" over three in sight,
			// and the leaks: a page of what the clan knows that names (links) what it does not, or a page of the unknown with a name
			std::string s = "codex: " + std::to_string(c.Index.Entries.size()) + " entries";
			for (const auto& [id, title] : CodexSections()) s += "; " + id + " " + std::to_string(c.Index.BySection[id].size());
			std::map<std::string, int> byTemplate;
			std::map<std::string, std::vector<std::string>> missing;   // field -> entries
			std::vector<std::string> over, leaks, noDesc, noWord;
			const std::set<std::string>* known = t ? &CodexKnown(*t, true) : nullptr;
			for (const auto& [key, e] : c.Index.Entries)
			{
				++byTemplate[e.Template];
				(void)CodexPageOf(key, m_Lang, nullptr, t);   // (every page drawn once in the player's language: `lang missing` then lists what it lacks)
				(void)CodexPageOf(key, m_Lang, known, t);
				if (e.Desc.empty()) noDesc.push_back(key);
				else if (m_Lang.On() && m_Lang.Text(e.Desc) == e.Desc) noWord.push_back(key);
				const std::string& tp = e.Template;
				const bool anyBiome = std::any_of(e.Biomes.begin(), e.Biomes.end(), [](const auto& b) { return b.second > 0.0f; });
				const bool hunted = std::any_of(c.Index.HuntItems.begin(), c.Index.HuntItems.end(), [&](const auto& h) { return std::find(h.second.begin(), h.second.end(), e.Id) != h.second.end(); });
				if (tp == "natural")
				{
					if (!anyBiome && !hunted) missing["biomes and abundance"].push_back(key);
					if (e.SourceNodes.empty() && !hunted) missing["source"].push_back(key);
					missing["season"].push_back(key);
				}
				if (tp == "crafted" || tp == "tool")
				{
					if (e.Chains.empty()) missing["production chain"].push_back(key);
					if (e.Maker.empty()) missing["trade that makes it"].push_back(key);
				}
				if (tp == "tool")
				{
					missing["durability and repair"].push_back(key);
					if (e.Unlocks.empty() && e.Power == 0 && e.Speed == 1.0f) missing["compared benefit"].push_back(key);
				}
				if (tp == "building" && e.Place.size() == 1 && e.Place.front().Template.rfind("Anywhere", 0) == 0) missing["place (none in the data)"].push_back(key);
				if (tp == "animal" || tp == "node") if (!anyBiome && std::none_of(e.Biomes.begin(), e.Biomes.end(), [](const auto& b) { return b.second < 0.0f; })) missing["biomes"].push_back(key);
				// the uses in sight and the leaks, as the clan knows today (or as if it knew everything)
				const CodexPage p = CodexPageOf(key, english, known, t);
				for (const CodexPage::Block& b : p.Blocks) if (b.Lines.size() > 3) over.push_back(key + " (" + b.Title + ")");
				if (known)
				{
					if (!p.Known && p.Title != "?") leaks.push_back(key + " (title)");
					auto check = [&](const CodexPage::Line& l) { for (const CodexPage::Line::Piece& piece : l.Pieces) if (!piece.Key.empty() && !known->count(piece.Key)) leaks.push_back(key + " -> " + piece.Key); };
					for (const CodexPage::Line& l : p.Context) check(l);
					for (const CodexPage::Block& b : p.Blocks) { for (const CodexPage::Line& l : b.Lines) check(l); for (const CodexPage::Line& l : b.More) check(l); }
				}
			}
			s += "\nby template:";
			for (const auto& [tp, n] : byTemplate) s += " " + tp + " " + std::to_string(n);
			auto list = [&](const std::string& title, const std::vector<std::string>& keys)
			{
				s += "\n" + title + " (" + std::to_string(keys.size()) + "):";
				for (size_t i = 0; i < keys.size() && i < 40; ++i) s += " " + keys[i];
				if (keys.size() > 40) s += " ...";
			};
			for (const auto& [field, keys] : missing) list("missing " + field, keys);
			list("over three uses in sight", over);
			if (known) list("leaks of the unknown", leaks);
			else s += "\nleaks of the unknown: no colony to check against";
			list("without a description", noDesc);
			list("description not translated", noWord);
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

	std::vector<std::string> EditorApp::CodexFind(const std::string& text, const std::set<std::string>* known) const
	{
		std::vector<std::string> out;
		const std::string want = Lower(text);
		for (const auto& [section, title] : CodexSections())
		{
			const auto keys = m_Codex.Index.BySection.find(section);
			if (keys == m_Codex.Index.BySection.end()) continue;
			for (const std::string& key : keys->second)
			{
				if (known && !known->count(key)) continue;
				const CodexEntry& e = m_Codex.Index.Entries.at(key);
				if (Lower(CodexName(key, m_Lang)).find(want) != std::string::npos || Lower(e.Name).find(want) != std::string::npos || e.Id.find(want) != std::string::npos) out.push_back(key);
			}
		}
		return out;
	}

	// T417: the list as the panel shows it: what the search found (known only), or what a filter keeps across the sections, or the section;
	// the most relevant now first (CodexWeight), then what the clan knows, then by name; the unknown only as silhouettes, never with "only known"
	std::vector<std::string> EditorApp::CodexList(const Tribe& t, const std::set<std::string>& known) const
	{
		const CodexState& c = m_Codex;
		std::vector<std::string> keys;
		if (!c.Search.empty()) keys = CodexFind(c.Search, &known);
		else if (!c.Filter.empty())
		{
			for (const auto& [key, e] : c.Index.Entries)
			{
				if (!known.count(key)) continue;
				if (c.Filter == "now" && e.Kind == "item" && CodexGetNow(t, key)) keys.push_back(key);
				else if (c.Filter == "lack" && e.Kind == "item" && CodexLacks(key) > 0) keys.push_back(key);
			}
		}
		else if (const auto s = c.Index.BySection.find(c.Section); s != c.Index.BySection.end())
			for (const std::string& key : s->second) if (!c.OnlyKnown || known.count(key)) keys.push_back(key);
		std::map<std::string, float> w;
		for (const std::string& k : keys) w[k] = known.count(k) ? CodexWeight(k) : 0.0f;
		std::stable_sort(keys.begin(), keys.end(), [&](const std::string& a, const std::string& b)
		{
			const bool ka = known.count(a) > 0, kb = known.count(b) > 0;
			if (ka != kb) return ka;
			if (w[a] != w[b]) return w[a] > w[b];
			return false;   // (the section's order: by English name)
		});
		return keys;
	}

	// ------------------------------------------------------------------ the links of every sheet
	void EditorApp::CodexFrame()
	{
		CodexState& c = m_Codex;
		if (const int frame = ImGui::GetFrameCount(); frame != c.LinksFrame)
		{
			c.Links = std::move(c.LinksNow);
			c.LinksNow.clear();
			c.Unlinked = std::move(c.UnlinkedNow);
			c.UnlinkedNow.clear();
			c.LinksFrame = frame;
		}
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

	// T451 (director's note 16): the short card of an entry inside an open tooltip: its sentence and the first lines of what it is for and how to get
	// it, from the same page the encyclopedia shows (what the clan does not know stays unnamed there too)
	void EditorApp::CodexBrief(const std::string& key, const Tribe* t)
	{
		if (!m_Codex.Index.Built) CodexBuild();
		if (key.empty() || !m_Codex.Index.Find(key)) return;
		const std::set<std::string>* known = t ? &CodexKnown(*t, false) : nullptr;
		const CodexPage page = CodexPageOf(key, m_Lang, known, t);
		ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24.0f);
		if (!page.Desc.empty()) ImGui::TextUnformatted(page.Desc.c_str());
		int shown = 0;
		for (const CodexPage::Block& b : page.Blocks)
		{
			if (b.Lines.empty() || shown >= 2) continue;
			++shown;
			ImGui::Spacing();
			ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Ochre), "%s", b.Title.c_str());
			for (size_t i = 0; i < b.Lines.size() && i < 2; ++i)
			{
				std::string text;
				for (const auto& piece : b.Lines[i].Pieces) text += piece.Text;
				if (!text.empty()) ImGui::TextUnformatted(("  " + Lang::Cap(text)).c_str());
			}
		}
		ImGui::TextDisabled("%s", m_Lang.Text("Click: open it in the encyclopedia").c_str());
		ImGui::PopTextWrapPos();
	}

	// ------------------------------------------------------------------ T421: running text with links
	namespace
	{
		// lower case, the capitals of Latin-1 written in UTF-8 too ("Ámbar" -> "ámbar"): the same bytes long, so a place in it is a place in the text
		std::string LowerText(std::string s)
		{
			for (size_t i = 0; i < s.size(); ++i)
			{
				const unsigned char c = static_cast<unsigned char>(s[i]);
				if (c >= 'A' && c <= 'Z') s[i] = static_cast<char>(c + 32);
				else if (c == 0xC3 && i + 1 < s.size())
				{
					const unsigned char d = static_cast<unsigned char>(s[i + 1]);
					if (d >= 0x80 && d <= 0x9E && d != 0x97) s[i + 1] = static_cast<char>(d + 0x20);   // (0x97 is the times sign)
					++i;
				}
			}
			return s;
		}
		// whether the character that starts at (or ends just before) a place of the text is part of a word: a letter, a digit, or a letter of
		// Latin-1 in UTF-8 ("ñ", "á": 0xC3 and the byte after it); the signs written with 0xC2 ("«", "¿", "·") and the rest are not
		bool WordByte(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }
		bool LetterAt(const std::string& s, size_t at) { return at < s.size() && (WordByte(static_cast<unsigned char>(s[at])) || static_cast<unsigned char>(s[at]) == 0xC3); }
		bool LetterBefore(const std::string& s, size_t at)
		{
			if (at == 0) return false;
			const unsigned char c = static_cast<unsigned char>(s[at - 1]);
			if (c < 0x80) return WordByte(c);
			return (c & 0xC0) == 0x80 && at >= 2 && static_cast<unsigned char>(s[at - 2]) == 0xC3;
		}
	}

	void EditorApp::CodexNames()
	{
		CodexState& c = m_Codex;
		if (!c.Index.Built) CodexBuild();
		const std::string of = m_Lang.Code() + "/" + std::to_string(c.Index.Entries.size());
		if (c.NamesOf == of) return;
		c.NamesOf = of;
		c.Names.clear();
		c.Spans.clear();
		// what a text may name (the work entries are verbs, "comer", and would link every sentence); a name both an object and a node or a
		// building ("sílex") goes to the first kind of this list
		static const char* const kKinds[] = { "item", "building", "tech", "animal", "role", "need", "node" };
		// short or everyday words that are also names: never links (four letters at least, and these)
		static const std::set<std::string> kCommon = { "saber", "player", "jugador", "rest", "company", "purpose", "learning", "health", "warmth",
			"la rueda", "the wheel" };   // (the tutorial's "rueda del ratón" is the mouse's)
		std::map<std::string, std::pair<int, std::string>> best;   // lower name -> (rank of its kind, key)
		for (const auto& [key, e] : c.Index.Entries)
		{
			const auto kind = std::find_if(std::begin(kKinds), std::end(kKinds), [&](const char* k) { return e.Kind == k; });
			if (kind == std::end(kKinds)) continue;
			const int rank = static_cast<int>(kind - std::begin(kKinds));
			std::string name = LowerText(CodexName(key, m_Lang));
			while (!name.empty() && name.back() == ' ') name.pop_back();
			if (name.size() < 4 || kCommon.count(name)) continue;
			const auto it = best.find(name);
			if (it == best.end() || rank < it->second.first) best[name] = { rank, key };
		}
		for (const auto& [name, rk] : best) c.Names.push_back({ name, rk.second });
		std::stable_sort(c.Names.begin(), c.Names.end(), [](const CodexState::Name& a, const CodexState::Name& b) { return a.Lower.size() > b.Lower.size(); });
	}

	const std::vector<CodexSpan>& EditorApp::CodexSpans(const std::string& text)
	{
		CodexNames();
		CodexState& c = m_Codex;
		if (const auto it = c.Spans.find(text); it != c.Spans.end()) return it->second;
		if (c.Spans.size() > 4096) c.Spans.clear();   // (the texts change with the days: the cache does not grow for ever)
		std::vector<CodexSpan> out;
		const std::string low = LowerText(text);
		std::vector<char> taken(low.size(), 0);
		for (const CodexState::Name& n : c.Names)   // (the longest first: "carne asada" before "carne")
		{
			for (size_t at = low.find(n.Lower); at != std::string::npos; at = low.find(n.Lower, at + 1))
			{
				size_t end = at + n.Lower.size();
				// a plural: "conejo" -> "conejos", "piel" -> "pieles"
				if (end < low.size() && low[end] == 's' && !LetterAt(low, end + 1)) ++end;
				else if (end + 1 < low.size() && low[end] == 'e' && low[end + 1] == 's' && !LetterAt(low, end + 2)) end += 2;
				if (LetterBefore(low, at) || LetterAt(low, end)) continue;   // (whole words only)
				if (std::any_of(taken.begin() + static_cast<std::ptrdiff_t>(at), taken.begin() + static_cast<std::ptrdiff_t>(end), [](char k) { return k != 0; })) continue;
				std::fill(taken.begin() + static_cast<std::ptrdiff_t>(at), taken.begin() + static_cast<std::ptrdiff_t>(end), char(1));
				out.push_back({ at, end, n.Key });
				break;   // (an entry once a text)
			}
		}
		std::sort(out.begin(), out.end(), [](const CodexSpan& a, const CodexSpan& b) { return a.Begin < b.Begin; });
		return c.Spans.emplace(text, std::move(out)).first->second;
	}

	bool EditorApp::CodexTextAt(ImDrawList* dl, float x, float y, const std::string& text, float wrap, unsigned ink, const char* where)
	{
		ImFont* font = ImGui::GetFont();
		const float size = ImGui::GetFontSize(), scale = size / font->FontSize;
		// the links: the names of what the clan knows (the rest are kept for `colony codex links`, as names found and not linked)
		std::vector<CodexSpan> links;
		if (const Tribe* t = ColonyTribe(); t && !text.empty())
		{
			const std::vector<CodexSpan>& spans = CodexSpans(text);
			if (!spans.empty())
			{
				const std::set<std::string>& known = CodexKnown(*t);
				CodexFrame();
				for (const CodexSpan& s : spans)
				{
					if (known.count(s.Key)) links.push_back(s);
					else m_Codex.UnlinkedNow.push_back({ s.Key, where, text.substr(s.Begin, s.End - s.Begin) });
				}
			}
		}
		if (links.empty())
		{
			dl->AddText(font, size, ImVec2(x, y), ink, text.c_str(), text.c_str() + text.size(), wrap);
			return false;
		}
		// the lines as ImFont::RenderText makes them (a '\n' ends one; a wrap cuts at a word and the next starts after the blanks), each drawn in
		// pieces: the plain text in its ink, a name in ochre (the ink's alpha kept: a fading note fades its links too)
		const float alpha = static_cast<float>((ink >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
		const ImU32 linkInk = T::Faded(ink == T::Ochre ? T::OchreHover : T::Ochre, alpha);
		const char* const begin = text.c_str();
		const char* const end = begin + text.size();
		const bool canHover = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && alpha > 0.3f;
		bool hot = false;
		std::set<size_t> listed;   // (a name cut over two lines is one link)
		float cy = y;
		const char* s = begin;
		while (s < end)
		{
			const char* nl = static_cast<const char*>(std::memchr(s, '\n', static_cast<size_t>(end - s)));
			const char* lineEnd = nl ? nl : end;
			const char* cut = wrap > 0.0f ? font->CalcWordWrapPositionA(scale, s, lineEnd, wrap) : lineEnd;
			while (cut < lineEnd && (static_cast<unsigned char>(*cut) & 0xC0) == 0x80) ++cut;   // (no room for one letter: ImGui draws the whole letter)
			// the pieces of [s, cut)
			const char* p = s;
			while (p < cut)
			{
				const size_t at = static_cast<size_t>(p - begin);
				const CodexSpan* link = nullptr;
				size_t stop = static_cast<size_t>(cut - begin);
				for (const CodexSpan& l : links)
				{
					if (l.Begin <= at && at < l.End) { link = &l; stop = std::min(stop, l.End); break; }
					if (l.Begin > at) { stop = std::min(stop, l.Begin); break; }
				}
				const char* q = begin + stop;
				const float px = x + font->CalcTextSizeA(size, FLT_MAX, 0.0f, s, p).x;
				dl->AddText(font, size, ImVec2(px, cy), link ? linkInk : ink, p, q);
				if (link)
				{
					const float qx = x + font->CalcTextSizeA(size, FLT_MAX, 0.0f, s, q).x;
					const ImVec2 mn(px, cy), mx(qx, cy + size);
					const size_t index = static_cast<size_t>(link - links.data());
					if (listed.insert(index).second)
					{
						CodexState::Link entry{ link->Key, where, text.substr(link->Begin, link->End - link->Begin) };
						if (m_Codex.LinksNow.empty() || m_Codex.LinksNow.back().Key != entry.Key || m_Codex.LinksNow.back().Where != entry.Where || m_Codex.LinksNow.back().Word != entry.Word)
							m_Codex.LinksNow.push_back(std::move(entry));
					}
					if (ink == T::Ochre) dl->AddLine(ImVec2(mn.x, mx.y), ImVec2(mx.x, mx.y), T::Faded(T::OchreHover, 0.5f * alpha), 1.0f);   // (ochre text: the line marks it)
					if (canHover && ImGui::IsMouseHoveringRect(mn, mx))
					{
						hot = true;
						ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
						dl->AddLine(ImVec2(mn.x, mx.y), ImVec2(mx.x, mx.y), T::OchreHover, 1.0f);
						ImGui::SetTooltip("%s", (Lang::Cap(CodexName(link->Key, m_Lang)) + "\n" + m_Lang.Text("Open it in the encyclopedia")).c_str());
						if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) m_UiCommands.push_back("colony codex " + link->Key);
					}
				}
				p = q;
			}
			cy += size;
			if (cut < lineEnd)   // (a wrap: the next line starts after the blanks, and after the '\n' they reach)
			{
				s = cut;
				while (s < lineEnd && (*s == ' ' || *s == '\t')) ++s;
				if (s == lineEnd && nl) s = nl + 1;
			}
			else s = nl ? nl + 1 : end;
		}
		return hot;
	}

	bool EditorApp::CodexText(const std::string& text, const char* where, unsigned ink, bool wrapped)
	{
		// ImGui lays the text out as it always did (the same size, wrap and line), drawn without ink; the pieces go over it
		ImGuiWindow* window = ImGui::GetCurrentWindow();
		const bool edge = wrapped && window->DC.TextWrapPos < 0.0f;   // (TextWrapped: the window's edge when no wrap was pushed)
		if (edge) ImGui::PushTextWrapPos(0.0f);
		if (!ColonyTribe() || CodexSpans(text).empty())   // (no name in it: the text as it was)
		{
			ImGui::PushStyleColor(ImGuiCol_Text, ink);
			ImGui::TextUnformatted(text.c_str(), text.c_str() + text.size());
			ImGui::PopStyleColor();
			if (edge) ImGui::PopTextWrapPos();
			return false;
		}
		const float wrapPos = window->DC.TextWrapPos;
		const float wrap = wrapPos >= 0.0f ? ImGui::CalcWrapWidthForPos(window->DC.CursorPos, wrapPos) : 0.0f;
		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0, 0, 0, 0));
		ImGui::TextUnformatted(text.c_str(), text.c_str() + text.size());
		ImGui::PopStyleColor();
		if (edge) ImGui::PopTextWrapPos();
		if (!ImGui::IsItemVisible()) return false;
		const ImVec2 at = ImGui::GetItemRectMin();
		return CodexTextAt(window->DrawList, at.x, at.y, text, wrap, ink, where);
	}

	// ------------------------------------------------------------------ T417: the icons of the concepts
	const IconConcept& EditorApp::Concept(const std::string& id)
	{
		CodexState& c = m_Codex;
		if (!c.ConceptsLoaded)
		{
			c.ConceptsLoaded = true;
			const Json doc = ReadJson(m_AssetRoot + "/ui/icon_concepts.json");
			if (doc.is_object() && doc.contains("concepts") && doc["concepts"].is_object())
				for (auto it = doc["concepts"].begin(); it != doc["concepts"].end(); ++it)
				{
					IconConcept k;
					k.Icon = JStr(it.value(), "icon");
					k.Family = JStr(it.value(), "family");
					k.Word = JStr(it.value(), "word");
					k.Provisional = it.value().value("provisional", false);
					c.Concepts[it.key()] = k;
				}
		}
		static const IconConcept kNone;
		const auto it = c.Concepts.find(id);
		return it == c.Concepts.end() ? kNone : it->second;
	}

	// the icon of a cid in its family's frame (origin: a green ring; production: an ochre square; benefit: a blue diamond; danger and
	// requirement: a red triangle), then `word` (none: only the frame and the icon; every caller puts its own words beside it). The width drawn.
	float EditorApp::DrawConcept(ImDrawList* dl, const std::string& id, float x, float y, float size, const std::string& word, unsigned tint)
	{
		const IconConcept& k = Concept(id);
		const std::string& family = k.Family;
		const ImU32 colour = family == "origin" ? T::Good : family == "benefit" ? T::News : family == "danger" ? T::Bad : T::Ochre;
		const ImVec2 c(x + size * 0.5f, y + size * 0.5f);
		const float r = size * 0.5f;
		if (family == "origin") { dl->AddCircleFilled(c, r, T::HideRaised, 20); dl->AddCircle(c, r - 0.5f, colour, 20, 1.5f); }
		else if (family == "benefit")
		{
			dl->AddQuadFilled(ImVec2(c.x, y), ImVec2(x + size, c.y), ImVec2(c.x, y + size), ImVec2(x, c.y), T::HideRaised);
			dl->AddQuad(ImVec2(c.x, y), ImVec2(x + size, c.y), ImVec2(c.x, y + size), ImVec2(x, c.y), colour, 1.5f);
		}
		else if (family == "danger")
		{
			dl->AddTriangleFilled(ImVec2(c.x, y - 1.0f), ImVec2(x + size + 1.0f, y + size), ImVec2(x - 1.0f, y + size), T::HideRaised);
			dl->AddTriangle(ImVec2(c.x, y - 1.0f), ImVec2(x + size + 1.0f, y + size), ImVec2(x - 1.0f, y + size), colour, 1.5f);
		}
		else if (!family.empty()) { dl->AddRectFilled(ImVec2(x, y), ImVec2(x + size, y + size), T::HideRaised, 2.0f); dl->AddRect(ImVec2(x, y), ImVec2(x + size, y + size), colour, 2.0f, 0, 1.5f); }
		const float inner = family.empty() ? size : size * (family == "danger" ? 0.56f : 0.68f);
		const float ix = c.x - inner * 0.5f, iy = family == "danger" ? y + size - inner - 1.0f : c.y - inner * 0.5f;
		if (!IconAt(dl, k.Icon, ix, iy, inner, tint)) dl->AddCircleFilled(c, inner * 0.25f, colour);
		if (word.empty()) return size;
		const float lh = ImGui::GetTextLineHeight();
		dl->AddText(ImVec2(x + size + 5.0f, c.y - lh * 0.5f), T::Bone, word.c_str());
		return size + 5.0f + ImGui::CalcTextSize(word.c_str()).x;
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
		if (m_Guide.FoldedBottom > 0.0f) top = std::max(top, m_Guide.FoldedBottom + T::Gap);   // (below the folded tutorial)
		const float room = std::max(right - left, 400.0f);
		const float w = std::min(room, 1040.0f), h = std::clamp(bottom - top, 240.0f, 660.0f);
		PanelPlace("codex", (left + right) * 0.5f, bottom, 0.5f, 1.0f);   // QoL (T453): where the player left it, if it was dragged
		ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
		const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
			| ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse;
		if (!ImGui::Begin("Codex##colony", nullptr, flags)) { ImGui::End(); return; }
		PanelGrip("codex");
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const float lh = ImGui::GetTextLineHeight();
		const ImU32 silhouette = IM_COL32(12, 9, 6, 230);
		auto icon = [&](ImDrawList* to, const CodexEntry& e, float x, float y, float size, bool on)
		{
			const unsigned tint = on ? 0xFFFFFFFFu : silhouette;   // (the unknown: its shape in black, never its name)
			if (IconAt(to, e.Icon, x, y, size, tint)) return;
			if (!e.Fallback.empty() && IconAt(to, e.Fallback, x, y, size, tint)) return;
			IconAt(to, Concept("kind." + e.Kind).Icon, x, y, size, tint);
		};
		// ---- the head: the title, the search, back and forward, the count in small letters, the close
		{
			const float b = ImGui::GetFrameHeight();
			ImGui::AlignTextToFramePadding();
			ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Ochre), "%s", L.Text("Encyclopedia").c_str());
			ImGui::SameLine(0.0f, 16.0f);
			ImGui::SetNextItemWidth(240.0f);
			if (ImGui::InputTextWithHint("###codexsearch", L.Text("Search what your clan knows...").c_str(), c.SearchBuf, sizeof c.SearchBuf))
				run(std::string("colony codex search ") + c.SearchBuf);
			ImGui::SameLine(0.0f, 16.0f);
			ImGui::BeginDisabled(c.Back.empty());
			if (ImGui::Button((L.Text("Back") + "###codexback").c_str())) run("colony codex back");
			ImGui::EndDisabled();
			ImGui::SameLine();
			ImGui::BeginDisabled(c.Forward.empty());
			if (ImGui::Button((L.Text("Forward") + "###codexforward").c_str())) run("colony codex forward");
			ImGui::EndDisabled();
			ImGui::SameLine(0.0f, 16.0f);
			int knownN = 0;
			for (const auto& [key, e] : c.Index.Entries) if (known.count(key)) ++knownN;
			ImGui::AlignTextToFramePadding();
			ImGui::SetWindowFontScale(0.85f);
			ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::BoneDim), "%s", L.Text("{0} of {1} discovered", knownN, static_cast<int>(c.Index.Entries.size())).c_str());
			ImGui::SetWindowFontScale(1.0f);
			ImGui::SameLine(ImGui::GetContentRegionMax().x - b - 4.0f);
			if (ImGui::Button("\xC3\x97###codexclose", ImVec2(b + 4.0f, b))) run("colony codex close");
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L.Text("Close the panel (Esc)").c_str());
		}
		ImGui::Separator();
		const float bodyH = ImGui::GetContentRegionAvail().y, listW = std::min(290.0f, w * 0.30f);
		// ---- left: the filters, the sections and their entries (the unknown as silhouettes), or what the search or a filter found
		ImGui::BeginChild("codexlist", ImVec2(listW, bodyH), ImGuiChildFlags_None);
		{
			ImDrawList* ll = ImGui::GetWindowDrawList();
			// the filters: words on the buttons, lit when on
			auto filter = [&](const char* id, const std::string& label, bool on, const std::string& command, const std::string& help)
			{
				if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(T::HideActive));
				if (ImGui::SmallButton((label + "###" + id).c_str())) run(command);
				if (on) ImGui::PopStyleColor();
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", help.c_str());
			};
			filter("fknown", (c.OnlyKnown ? "[x] " : "[ ] ") + L.Text("Only known"), c.OnlyKnown, "colony codex known", L.Text("Hide the silhouettes of what your clan has not discovered"));
			ImGui::SameLine();
			filter("fnow", L.Text("Can get now"), c.Filter == "now", "colony codex filter now", L.Text("What your clan can gather or make right now"));
			filter("flack", L.Text("Missing to build"), c.Filter == "lack", "colony codex filter lack", L.Text("What the work under way or your current aim still lacks"));
			ImGui::Separator();
			int row = 0;
			auto entryRow = [&](const std::string& key)
			{
				const CodexEntry& e = c.Index.Entries.at(key);
				const bool on = known.count(key) > 0, open = c.Current == key;
				const ImVec2 at = ImGui::GetCursorScreenPos();
				ImGui::PushID(key.c_str());
				// a known entry: its name and, when it matters now, a mark; an unknown one: its silhouette and "?" (never its name)
				const std::string label = on ? Lang::Cap(CodexName(key, L)) : std::string("?");
				ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(on ? T::Bone : T::BoneDim));
				ImGui::SetCursorScreenPos(ImVec2(at.x + 22.0f, at.y));
				if (ImGui::Selectable((label + "###row").c_str(), open, ImGuiSelectableFlags_None, ImVec2(listW - 40.0f, lh + 4.0f))) run("colony codex " + key);
				if (open && c.ScrollTo) { ImGui::SetScrollHereY(0.3f); c.ScrollTo = false; }   // (the entry just opened, in sight)
				ImGui::PopStyleColor();
				ImGui::PopID();
				icon(ll, e, at.x, at.y + 1.0f, lh + 2.0f, on);
				if (on && CodexWeight(key) > 0.0f) ll->AddCircleFilled(ImVec2(at.x + listW - 22.0f, at.y + lh * 0.6f), 3.5f, T::Ochre);   // (it matters now)
				++row;
			};
			const std::vector<std::string> list = CodexList(*t, known);
			if (!c.Search.empty() || !c.Filter.empty())
			{
				ImGui::TextDisabled("%s", (c.Search.empty() ? L.Text(c.Filter == "now" ? "Can get now" : "Missing to build") : L.Text("{0} found", static_cast<int>(list.size()))).c_str());
				ImGui::BeginChild("codexfound", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None);
				ll = ImGui::GetWindowDrawList();
				for (const std::string& key : list) entryRow(key);
				if (list.empty()) ImGui::TextWrapped("%s", L.Text(c.Search.empty() ? "Nothing right now" : "Nothing your clan knows by that name").c_str());
				ImGui::EndChild();
			}
			else
			{
				// the sections, each with how many of its entries the clan knows (small); under them, the entries of the one chosen
				for (const auto& [id, title] : CodexSections())
				{
					const auto keys = c.Index.BySection.find(id);
					const int all = keys == c.Index.BySection.end() ? 0 : static_cast<int>(keys->second.size());
					int have = 0;
					if (keys != c.Index.BySection.end()) for (const std::string& key : keys->second) if (known.count(key)) ++have;
					const bool on = c.Section == id;
					ImGui::PushID(id.c_str());
					const ImVec2 at = ImGui::GetCursorScreenPos();
					if (ImGui::Selectable(("###section" + id).c_str(), on, ImGuiSelectableFlags_None, ImVec2(listW - 12.0f, lh + 2.0f))) run("colony codex section " + id);
					ImGui::PopID();
					const std::string count = std::to_string(have) + "/" + std::to_string(all);
					const float countX = at.x + listW - 16.0f - ImGui::CalcTextSize(count.c_str()).x * 0.85f;
					ll->PushClipRect(at, ImVec2(countX - 6.0f, at.y + lh + 4.0f), true);
					ll->AddText(ImVec2(at.x + 4.0f, at.y + 1.0f), on ? T::Ochre : T::Bone, L.Text(title).c_str());
					ll->PopClipRect();
					ll->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.85f, ImVec2(countX, at.y + 2.0f), T::BoneDim, count.c_str());
				}
				ImGui::Separator();
				ImGui::BeginChild("codexentries", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None);
				ll = ImGui::GetWindowDrawList();
				for (const std::string& key : list) entryRow(key);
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
			const float space = ImGui::CalcTextSize(" ").x;
			// a line word by word, wrapped at the page's edge: its cid's icon first (the family's frame), a link's words in ochre opening its
			// entry, an icon before a piece that has one, a chip's pips, a chain's arrows, a bar under it
			auto drawLine = [&](const CodexPage::Line& l, float indentPx)
			{
				const float x0 = ImGui::GetCursorPosX() + indentPx;
				const float edge = ImGui::GetCursorScreenPos().x + pageW - 12.0f;
				ImGui::SetCursorPosX(x0);
				if (!l.Concept.empty() && Concept(l.Concept).Family.size())
				{
					const ImVec2 at = ImGui::GetCursorScreenPos();
					DrawConcept(pl, l.Concept, at.x, at.y, lh + 2.0f);
					ImGui::Dummy(ImVec2(lh + 2.0f, lh));
					ImGui::SameLine(0.0f, 6.0f);
				}
				const float indent = ImGui::GetCursorPosX();
				bool first = true, spaced = false;
				for (size_t pi = 0; pi < l.Pieces.size(); ++pi)
				{
					const CodexPage::Line::Piece& piece = l.Pieces[pi];
					if (l.Kind == "chain" && piece.Text == "->")
					{
						// an arrow drawn (the font has no arrow)
						ImGui::SameLine(0.0f, 6.0f);
						const ImVec2 at = ImGui::GetCursorScreenPos();
						const float y = at.y + lh * 0.55f;
						pl->AddLine(ImVec2(at.x, y), ImVec2(at.x + 16.0f, y), T::Ochre, 2.0f);
						pl->AddTriangleFilled(ImVec2(at.x + 20.0f, y), ImVec2(at.x + 13.0f, y - 4.5f), ImVec2(at.x + 13.0f, y + 4.5f), T::Ochre);
						ImGui::Dummy(ImVec2(20.0f, lh));
						spaced = true;
						continue;
					}
					if (l.Kind == "chips" || (l.Kind == "chain" && !first)) { ImGui::SameLine(0.0f, l.Kind == "chips" ? 14.0f : 6.0f); spaced = false; }
					if (l.Kind == "chips" && !first && ImGui::GetCursorScreenPos().x + ImGui::CalcTextSize(piece.Text.c_str()).x + lh + 40.0f > edge) { ImGui::NewLine(); ImGui::SetCursorPosX(indent); }
					if (!piece.Icon.empty())
					{
						if (!first && l.Kind == "text") ImGui::SameLine(0.0f, spaced ? space : 0.0f);
						const ImVec2 at = ImGui::GetCursorScreenPos();
						if (piece.Icon == "?") { pl->AddCircleFilled(ImVec2(at.x + lh * 0.5f + 1.0f, at.y + lh * 0.5f + 1.0f), lh * 0.5f, silhouette); }
						else if (!IconAt(pl, piece.Icon, at.x, at.y, lh + 2.0f)) pl->AddCircleFilled(ImVec2(at.x + lh * 0.5f, at.y + lh * 0.5f), 3.0f, T::BoneDim);
						ImGui::Dummy(ImVec2(lh + 2.0f, lh));
						ImGui::SameLine(0.0f, 3.0f);
						first = false;
						spaced = false;
					}
					size_t i = 0;
					bool firstWord = true;
					while (i < piece.Text.size())
					{
						if (piece.Text[i] == ' ') { spaced = true; ++i; continue; }
						const size_t end = std::min(piece.Text.find(' ', i), piece.Text.size());
						const std::string word = piece.Text.substr(i, end - i);
						i = end;
						const float ww = ImGui::CalcTextSize(word.c_str()).x;
						if (!first && !(firstWord && !piece.Icon.empty()))
						{
							ImGui::SameLine(0.0f, spaced ? space : 0.0f);
							if (spaced && ImGui::GetCursorScreenPos().x + ww > edge) { ImGui::NewLine(); ImGui::SetCursorPosX(indent); }
						}
						first = false;
						firstWord = false;
						spaced = false;
						if (piece.Key.empty()) ImGui::TextUnformatted(word.c_str());
						else
						{
							ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Ochre), "%s", word.c_str());
							CodexLinkItem(piece.Key, "codex", false);
						}
					}
					if (piece.Level >= 0)
					{
						// the abundance: three pips, filled to its level (the word beside it says it too)
						ImGui::SameLine(0.0f, 5.0f);
						const ImVec2 at = ImGui::GetCursorScreenPos();
						for (int k = 0; k < 3; ++k)
						{
							const ImVec2 p(at.x + 5.0f + static_cast<float>(k) * 10.0f, at.y + lh * 0.55f);
							if (k < piece.Level) pl->AddCircleFilled(p, 3.5f, T::Good);
							else pl->AddCircle(p, 3.5f, T::BoneDim, 12, 1.2f);
						}
						ImGui::Dummy(ImVec2(30.0f, lh));
					}
				}
				if (first) ImGui::NewLine();
				if (l.Kind == "bar" && l.Max > 0.0f)
				{
					// the comparison: the hand, the last tool and this one on the same scale
					const ImVec2 at = ImGui::GetCursorScreenPos();
					const float bw = std::min(pageW - indent - 20.0f, 320.0f), bx = at.x + indent - ImGui::GetCursorPosX();
					pl->AddRectFilled(ImVec2(bx, at.y + 1.0f), ImVec2(bx + bw, at.y + 9.0f), T::HideRaised, 3.0f);
					if (l.Value > 0.0f) pl->AddRectFilled(ImVec2(bx, at.y + 1.0f), ImVec2(bx + bw * std::min(1.0f, l.Value / l.Max), at.y + 9.0f), T::Good, 3.0f);
					else pl->AddLine(ImVec2(bx, at.y + 5.0f), ImVec2(bx + 12.0f, at.y + 5.0f), T::Bad, 2.0f);
					ImGui::Dummy(ImVec2(bw, 11.0f));
				}
			};
			if (c.Current.empty())
			{
				ImGui::Spacing();
				ImGui::TextWrapped("%s", L.Text("How to play with what the world gives: where each thing comes out, what it is for now and how to get it. The orange dot marks what matters for your current aim.").c_str());
				ImGui::Spacing();
				ImGui::TextWrapped("%s", L.Text("What your clan has not discovered is a dark silhouette: it shows once they come across it.").c_str());
			}
			else if (const CodexEntry* e = c.Index.Find(c.Current))
			{
				const CodexPage page = CodexPageOf(c.Current, L, &known, t);
				// the title: the big icon in its ring, the name, what it is in one line
				const ImVec2 at = ImGui::GetCursorScreenPos();
				const float ring = 52.0f;
				ImGui::Dummy(ImVec2(ring, ring));
				pl->AddCircleFilled(ImVec2(at.x + ring * 0.5f, at.y + ring * 0.5f), ring * 0.5f, T::HideRaised, 24);
				pl->AddCircle(ImVec2(at.x + ring * 0.5f, at.y + ring * 0.5f), ring * 0.5f, page.Known ? T::Ochre : T::HideLine, 24, 2.0f);
				icon(pl, *e, at.x + 9.0f, at.y + 9.0f, ring - 18.0f, page.Known);
				ImGui::SameLine(0.0f, 12.0f);
				ImGui::BeginGroup();
				ImGui::SetWindowFontScale(1.35f);
				ImGui::TextUnformatted(page.Title.c_str());
				ImGui::SetWindowFontScale(1.0f);
				ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + pageW - ring - 24.0f);
				if (!page.Desc.empty()) ImGui::TextUnformatted(page.Desc.c_str());
				else ImGui::TextDisabled("%s", (page.Section + (page.Known ? std::string() : "  \xC2\xB7  " + L.Text("not discovered yet"))).c_str());
				ImGui::PopTextWrapPos();
				ImGui::EndGroup();
				// the head: the clan's own numbers, on a raised band
				if (!page.Context.empty())
				{
					ImGui::Spacing();
					const ImVec2 b0 = ImGui::GetCursorScreenPos();
					pl->ChannelsSplit(2);
					pl->ChannelsSetCurrent(1);
					ImGui::Dummy(ImVec2(1.0f, 3.0f));
					for (const CodexPage::Line& l : page.Context) drawLine(l, 6.0f);
					ImGui::Dummy(ImVec2(1.0f, 3.0f));
					pl->ChannelsSetCurrent(0);
					pl->AddRectFilled(b0, ImVec2(b0.x + pageW - 8.0f, ImGui::GetCursorScreenPos().y), T::HideRaised, 4.0f);
					pl->ChannelsMerge();
				}
				// the buttons: words, an icon of the same table
				if (!page.Buttons.empty())
				{
					ImGui::Spacing();
					bool firstButton = true;
					for (const CodexPage::Line& bt : page.Buttons)
					{
						if (!firstButton) ImGui::SameLine(0.0f, 10.0f);
						firstButton = false;
						std::string label;
						for (const CodexPage::Line::Piece& p : bt.Pieces) label += p.Text;
						const ImVec2 p0 = ImGui::GetCursorScreenPos();
						const float bh = ImGui::GetFrameHeight() + 4.0f, bw = ImGui::CalcTextSize(label.c_str()).x + bh + 18.0f;
						ImGui::PushID(bt.Command.c_str());
						if (ImGui::InvisibleButton("b", ImVec2(bw, bh))) run(bt.Command);
						const bool hovered = ImGui::IsItemHovered();
						ImGui::PopID();
						pl->AddRectFilled(p0, ImVec2(p0.x + bw, p0.y + bh), hovered ? T::HideHover : T::HideRaised, T::Radius);
						pl->AddRect(p0, ImVec2(p0.x + bw, p0.y + bh), T::Ochre, T::Radius, 0, 1.5f);
						DrawConcept(pl, bt.Concept, p0.x + 5.0f, p0.y + 4.0f, bh - 8.0f);
						pl->AddText(ImVec2(p0.x + bh + 6.0f, p0.y + (bh - lh) * 0.5f), T::Bone, label.c_str());
					}
				}
				const bool unfolded = c.Unfolded.count(c.Current) > 0;
				for (const CodexPage::Block& b : page.Blocks)
				{
					ImGui::Spacing();
					ImGui::Spacing();
					{
						// the block's title: its cid's icon and word, in ochre
						const ImVec2 tp = ImGui::GetCursorScreenPos();
						DrawConcept(pl, b.Concept, tp.x, tp.y, lh + 2.0f);
						ImGui::Dummy(ImVec2(lh + 2.0f, lh));
						ImGui::SameLine(0.0f, 6.0f);
						ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Ochre), "%s", b.Title.c_str());
						const ImVec2 under = ImGui::GetCursorScreenPos();
						pl->AddLine(ImVec2(under.x, under.y), ImVec2(under.x + pageW - 8.0f, under.y), T::Faded(T::HideLine, 0.8f), 1.0f);
						ImGui::Dummy(ImVec2(1.0f, 3.0f));
					}
					for (const CodexPage::Line& l : b.Lines) drawLine(l, 4.0f);
					if (!b.More.empty())
					{
						const std::string more = unfolded ? L.Text("Show less") : L.Text("+{0} more", static_cast<int>(b.More.size()));
						ImGui::SetCursorPosX(ImGui::GetCursorPosX() + lh + 12.0f);
						ImGui::PushID(b.Title.c_str());
						ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(T::OchreHover));
						if (ImGui::SmallButton((more + "###more").c_str())) run("colony codex more");
						ImGui::PopStyleColor();
						ImGui::PopID();
						if (unfolded) for (const CodexPage::Line& l : b.More) drawLine(l, 4.0f);
					}
				}
			}
		}
		ImGui::EndChild();
		m_Colony.TabBox = { ImGui::GetWindowPos().x, ImGui::GetWindowPos().y, ImGui::GetWindowPos().x + ImGui::GetWindowSize().x, ImGui::GetWindowPos().y + ImGui::GetWindowSize().y };
		ImGui::End();
	}
}
