#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/ShippedContent.h"
#include "GB/Navigation/NavGrid.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <nlohmann/json.hpp>

namespace GB
{
	using Json = nlohmann::json;

	namespace
	{
		constexpr const char* kSite = "Building.Site";
		constexpr const char* kDone = "Building.Done";
		constexpr const char* kReady = "Building.Ready";
		constexpr const char* kKindPrefix = "Building.Kind.";
		const char* const kParts[] = { "slab", "posts", "walls", "roof", "table", "rack" };

		double Round(float v) { return std::round(static_cast<double>(v) * 1000.0) / 1000.0; }   // 0.35f is written as 0.35

		std::string Delivered(const std::string& item) { return "Delivered." + item; }

		bool KnownPart(const std::string& p) { return std::any_of(std::begin(kParts), std::end(kParts), [&](const char* k) { return p == k; }); }

		void SetTag(AbilitySystemComponent& a, const char* tag, bool on)
		{
			const bool has = a.Tags().HasExact(tag);
			if (on && !has) a.Tags().Add(tag);
			else if (!on && has) a.Tags().RemoveAll(tag);
		}

		int PhaseOf(const AbilitySystemComponent& a) { return static_cast<int>(std::lround(a.Attributes().Base("Phase"))); }

		// The current phase's materials as attributes (Delivered.<item>, 0 of what it needs); those of an earlier phase stay at 0 so the set only grows.
		void StartPhase(AbilitySystemComponent& a, const BuildingDef& def, int phase)
		{
			for (const AttributeSet::Attribute& at : std::vector<AttributeSet::Attribute>(a.Attributes().All()))
				if (at.Name.rfind("Delivered.", 0) == 0) a.Attributes().SetBase(at.Name, 0.0f);
			a.Attributes().Define("Phase", static_cast<float>(phase), 0.0f, static_cast<float>(def.Phases.size()));
			a.Attributes().SetBase("Phase", static_cast<float>(phase));
			a.Attributes().Define("Work", 0.0f, 0.0f, 1e6f);
			a.Attributes().SetBase("Work", 0.0f);
			const bool done = phase >= static_cast<int>(def.Phases.size());
			if (!done)
				for (const auto& [item, n] : def.Phases[static_cast<size_t>(phase)].Needs)
					if (!a.Attributes().Has(Delivered(item))) a.Attributes().Define(Delivered(item), 0.0f, 0.0f, 1e6f);
			SetTag(a, kSite, !done);
			SetTag(a, kDone, done);
			SetTag(a, kReady, !done && ReadSite(a, def).Missing.empty());
		}

		// One primitive under `parent`, in the parent's space.
		EntityId Part(EntityWorld& w, EntityId parent, const std::string& name, const glm::vec3& pos, const glm::vec3& scale, const glm::vec3& color)
		{
			const EntityId id = w.Create(name, parent);
			Entity* e = w.Find(id);
			e->Transform.Position = pos;
			e->Transform.Scale = scale;
			e->Mesh.emplace();
			e->Mesh->Shape = MeshShape::Cube;
			e->Mesh->Size = 1.0f;
			e->Mesh->Albedo = color;
			e->Mesh->Roughness = 0.9f;
			return id;
		}

		// The pieces of one phase's look, under its group (which grows in height with the phase's progress). Heights are from the ground.
		void BuildPart(EntityWorld& w, EntityId group, const std::string& n, const std::string& part, const glm::vec2& f, const glm::vec3& c)
		{
			const float hx = 0.5f * f.x, hz = 0.5f * f.y;
			const glm::vec3 dark = c * 0.75f, light = glm::min(c * 1.3f, glm::vec3(1.0f));
			if (part == "slab") Part(w, group, n + " Slab", { 0.0f, 0.1f, 0.0f }, { f.x, 0.2f, f.y }, glm::vec3(0.45f, 0.43f, 0.4f));
			else if (part == "posts" || part == "rack")
			{
				int k = 0;
				for (const float x : { -hx + 0.1f, hx - 0.1f })
					for (const float z : { -hz + 0.1f, hz - 0.1f })
						Part(w, group, n + " Post " + std::to_string(++k), { x, 1.0f, z }, { 0.12f, 2.0f, 0.12f }, dark);
				if (part == "rack")
					for (int i = 0; i < 3; ++i)
						Part(w, group, n + " Bar " + std::to_string(i + 1), { 0.0f, 0.9f + 0.4f * static_cast<float>(i), 0.0f }, { f.x - 0.2f, 0.05f, 0.05f }, light);
				else
					Part(w, group, n + " Beam", { 0.0f, 1.95f, 0.0f }, { f.x, 0.1f, 0.1f }, dark);
			}
			else if (part == "walls")
			{
				Part(w, group, n + " Back", { 0.0f, 0.8f, -hz + 0.05f }, { f.x, 1.6f, 0.1f }, c);
				Part(w, group, n + " Left", { -hx + 0.05f, 0.8f, 0.0f }, { 0.1f, 1.6f, f.y }, c);
				Part(w, group, n + " Right", { hx - 0.05f, 0.8f, 0.0f }, { 0.1f, 1.6f, f.y }, c);
			}
			else if (part == "roof") Part(w, group, n + " Thatch", { 0.0f, 2.1f, 0.0f }, { f.x + 0.4f, 0.25f, f.y + 0.4f }, glm::vec3(0.62f, 0.55f, 0.3f));
			else if (part == "table")
			{
				Part(w, group, n + " Top", { 0.0f, 0.8f, 0.0f }, { f.x, 0.1f, f.y }, light);
				for (const float x : { -hx + 0.15f, hx - 0.15f }) Part(w, group, n + " Leg " + (x < 0.0f ? "L" : "R"), { x, 0.4f, 0.0f }, { 0.12f, 0.8f, f.y - 0.2f }, dark);
			}
		}

		std::string Words(const Json& v, const char* what, std::vector<std::string>& out)
		{
			if (!v.is_array()) return std::string(what) + " must be a list of ids";
			for (const Json& s : v)
			{
				if (!s.is_string() || s.get<std::string>().empty()) return std::string(what) + " must be a list of ids";
				out.push_back(s.get<std::string>());
			}
			return {};
		}

		// TL2: "workshop": { "workers", "input", "output", "area", "speed", "recipes", "bonus" }
		std::string ReadWorkshop(const Json& v, BuildingWorkshop& w)
		{
			if (!v.is_object()) return "expected an object";
			for (const auto& [key, x] : v.items())
				if (key != "workers" && key != "input" && key != "output" && key != "area" && key != "speed" && key != "recipes" && key != "bonus") return "has no " + key;
			for (const auto& [key, field] : std::initializer_list<std::pair<const char*, int*>>{ { "workers", &w.Workers }, { "input", &w.Input }, { "output", &w.Output } })
				if (const auto f = v.find(key); f != v.end())
				{
					if (!f->is_number_integer() || f->get<int>() < 0 || f->get<int>() > 1000) return std::string(key) + " must be a whole number from 0 to 1000";
					*field = f->get<int>();
				}
			if (w.Workers < 1) return "workers must be at least 1";
			if (w.Input < 1 || w.Output < 1) return "input and output must be at least 1";
			if (const auto f = v.find("area"); f != v.end())
			{
				if (!f->is_number() || f->get<float>() < 0.0f || f->get<float>() > 500.0f) return "area must be a number of metres from 0 to 500";
				w.Area = f->get<float>();
			}
			if (const auto f = v.find("speed"); f != v.end())
			{
				if (!f->is_number() || !(f->get<float>() > 0.0f) || f->get<float>() > 20.0f) return "speed must be a number above 0 and up to 20";
				w.Speed = f->get<float>();
			}
			if (const auto f = v.find("recipes"); f != v.end())
				if (const std::string e = Words(*f, "recipes", w.Recipes); !e.empty()) return e;
			if (const auto f = v.find("bonus"); f != v.end())
			{
				if (!f->is_array()) return "bonus must be a list";
				for (const Json& b : *f)
				{
					if (!b.is_object()) return "every bonus must be an object";
					WorkshopBonus x;
					for (const auto& [key, y] : b.items())
						if (key != "near" && key != "nearNode" && key != "tech" && key != "tool" && key != "within" && key != "recipes" && key != "speed" && key != "output") return "a bonus has no " + key;
					for (const auto& [key, field] : std::initializer_list<std::pair<const char*, std::string*>>{ { "near", &x.Near }, { "nearNode", &x.NearNode }, { "tech", &x.Tech }, { "tool", &x.Tool } })
						if (const auto s = b.find(key); s != b.end())
						{
							if (!s->is_string() || s->get<std::string>().empty()) return std::string("bonus.") + key + " must be an id";
							*field = s->get<std::string>();
						}
					for (const auto& [key, field] : std::initializer_list<std::pair<const char*, float*>>{ { "within", &x.Within }, { "speed", &x.Speed }, { "output", &x.Output } })
						if (const auto s = b.find(key); s != b.end())
						{
							if (!s->is_number() || s->get<float>() < 0.0f || s->get<float>() > 500.0f) return std::string("bonus.") + key + " must be a number from 0 to 500";
							*field = s->get<float>();
						}
					if (const auto s = b.find("recipes"); s != b.end())
						if (const std::string e = Words(*s, "bonus.recipes", x.Recipes); !e.empty()) return e;
					if (x.Near.empty() && x.NearNode.empty() && x.Tech.empty() && x.Tool.empty()) return "a bonus needs near, nearNode, tech or tool";
					if ((!x.Near.empty() || !x.NearNode.empty()) && x.Within <= 0.0f) return "a bonus with near or nearNode needs within (metres)";
					if (x.Speed <= 0.0f && x.Output <= 0.0f) return "a bonus needs speed or output";
					w.Bonus.push_back(x);
				}
			}
			return {};
		}

		std::string ReadDef(const std::string& id, const Json& o, BuildingDef& d)
		{
			if (!o.is_object()) return "expected an object";
			if (!GameplayTag::IsValidTagName(std::string(kKindPrefix) + id)) return "the id must be letters, digits and _";
			d.Id = id;
			d.Name = o.value("name", id);
			if (const auto f = o.find("footprint"); f != o.end())
			{
				if (!f->is_array() || f->size() != 2 || !(*f)[0].is_number() || !(*f)[1].is_number() || (*f)[0].get<float>() <= 0.0f || (*f)[1].get<float>() <= 0.0f)
					return "footprint must be [x, z] in metres, both more than 0";
				d.Footprint = { (*f)[0].get<float>(), (*f)[1].get<float>() };
			}
			if (const auto c = o.find("color"); c != o.end())
			{
				if (!c->is_array() || c->size() != 3 || !(*c)[0].is_number() || !(*c)[1].is_number() || !(*c)[2].is_number()) return "color must be [r, g, b]";
				d.Color = { (*c)[0].get<float>(), (*c)[1].get<float>(), (*c)[2].get<float>() };
			}
			for (const auto& [key, field] : std::initializer_list<std::pair<const char*, float*>>{ { "rest", &d.Rest }, { "warmth", &d.Warmth }, { "defense", &d.Defense },
				{ "healing", &d.Healing }, { "culture", &d.Culture }, { "aura", &d.Aura }, { "trade", &d.Trade } })
				if (const auto v = o.find(key); v != o.end())
				{
					if (!v->is_number() || v->get<float>() < 0.0f) return std::string(key) + " must be a number of 0 or more";
					*field = v->get<float>();
				}
			for (const auto& [key, field] : std::initializer_list<std::pair<const char*, int*>>{ { "shelter", &d.Shelter }, { "storeCap", &d.StoreCap }, { "foodCap", &d.FoodCap } })
				if (const auto v = o.find(key); v != o.end())
				{
					if (!v->is_number_integer() || v->get<int>() < 0) return std::string(key) + " must be a whole number of 0 or more";
					*field = v->get<int>();
				}
			for (const auto& [key, field] : std::initializer_list<std::pair<const char*, std::string*>>{ { "station", &d.Station }, { "tech", &d.Tech }, { "store", &d.Store }, { "near", &d.Near }, { "zone", &d.Zone }, { "rank", &d.Rank }, { "housing", &d.Housing } })
				if (const auto v = o.find(key); v != o.end())
				{
					if (!v->is_string()) return std::string(key) + " must be a string";
					*field = v->get<std::string>();
				}
			if (!d.Housing.empty() && d.Housing != "family" && d.Housing != "common" && d.Housing != "barracks")
				return "housing must be family, common or barracks";
			if (const auto v = o.find("provides"); v != o.end())   // V5: the needs of the packs it answers
			{
				if (!v->is_object()) return "provides must be an object: provision -> amount";
				for (const auto& [name, t] : v->items())
				{
					if (!t.is_number() || t.get<float>() <= 0.0f || t.get<float>() > 10.0f) return "what a building provides must be a number above 0 and up to 10";
					d.Provides[name] = t.get<float>();
				}
			}
			if (const auto v = o.find("values"); v != o.end())   // V4: the culture it asks for
			{
				if (!v->is_object()) return "values must be an object: value -> threshold";
				for (const auto& [name, t] : v->items())
				{
					if (!t.is_number_integer() || t.get<int>() == 0 || std::abs(t.get<int>()) > 50) return "a value threshold must be a whole number from -50 to 50, not 0";
					d.Values[name] = t.get<int>();
				}
			}
			if (const auto v = o.find("well"); v != o.end())
			{
				if (!v->is_boolean()) return "well must be true or false";
				d.Well = v->get<bool>();
			}
			if (const auto v = o.find("fire"); v != o.end())   // D116
			{
				if (!v->is_boolean()) return "fire must be true or false";
				d.Fire = v->get<bool>();
			}
			if (const auto v = o.find("settles"); v != o.end())   // O5
			{
				if (!v->is_boolean()) return "settles must be true or false";
				d.Settles = v->get<bool>();
			}
			if (const auto v = o.find("dining"); v != o.end())   // T372
			{
				if (!v->is_boolean()) return "dining must be true or false";
				d.Dining = v->get<bool>();
			}
			if (const auto v = o.find("layout"); v != o.end())   // where it stands in its village (GB/Game/VillageLayout.h)
			{
				if (!v->is_object()) return "layout must be an object: band, face, plaza, repel, seek";
				for (const auto& [key, x] : v->items())
					if (key != "band" && key != "face" && key != "plaza" && key != "repel" && key != "seek" && key != "lot") return "layout has no " + key;
				if (const auto r = v->find("repel"); r != v->end())
				{
					if (!r->is_number() || r->get<float>() < 0.0f || r->get<float>() > 100.0f) return "layout.repel must be metres from the houses, 0..100";
					d.Layout.Repel = r->get<float>();
				}
				if (const auto sk = v->find("seek"); sk != v->end())
				{
					if (!sk->is_array()) return "layout.seek must be a list of building ids, zone:<zone>, node:<kind>, item:<item>, forest or water";
					for (const auto& x : *sk)
					{
						if (!x.is_string() || x.get<std::string>().empty()) return "layout.seek must be a list of building ids, zone:<zone>, node:<kind>, item:<item>, forest or water";
						d.Layout.Seek.push_back(x.get<std::string>());
					}
				}
				if (const auto b = v->find("band"); b != v->end())
				{
					if (!b->is_array() || b->size() != 2 || !(*b)[0].is_number() || !(*b)[1].is_number() || (*b)[0].get<float>() < 0.0f || (*b)[1].get<float>() <= (*b)[0].get<float>()
						|| (*b)[1].get<float>() > 500.0f)
						return "layout.band must be [min, max] in metres from the centre, 0 <= min < max <= 500";
					d.Layout.Band = { (*b)[0].get<float>(), (*b)[1].get<float>() };
				}
				if (const auto f = v->find("face"); f != v->end())
				{
					if (!f->is_string() || (f->get<std::string>() != "plaza" && f->get<std::string>() != "none")) return "layout.face must be plaza or none";
					d.Layout.Face = f->get<std::string>();
				}
				if (const auto pl = v->find("plaza"); pl != v->end())
				{
					if (!pl->is_boolean()) return "layout.plaza must be true or false";
					d.Layout.Plaza = pl->get<bool>();
				}
				if (const auto lt = v->find("lot"); lt != v->end())
				{
					if (!lt->is_boolean()) return "layout.lot must be true or false";
					d.Layout.Lot = lt->get<bool>();
				}
			}
			if (const auto v = o.find("allowWater"); v != o.end())
			{
				if (!v->is_boolean()) return "allowWater must be true or false";
				d.AllowWater = v->get<bool>();
			}
			if (const auto v = o.find("keep"); v != o.end())
			{
				if (!v->is_number() || v->get<float>() <= 0.0f || v->get<float>() > 1.0f) return "keep must be a number more than 0 and at most 1";
				d.Keep = v->get<float>();
			}
			if (const auto v = o.find("works"); v != o.end())   // the work place of these items (BuildingDef::Works)
			{
				if (!v->is_array() || v->empty()) return "works must be a list of item ids";
				for (const auto& x : *v)
				{
					if (!x.is_string() || x.get<std::string>().empty()) return "works must be a list of item ids";
					d.Works.push_back(x.get<std::string>());
				}
			}
			if (const auto v = o.find("worksAt"); v != o.end())
			{
				if (!v->is_number_integer() || v->get<int>() < 0) return "worksAt must be a whole number of 0 or more";
				d.WorksAt = v->get<int>();
			}
			if (d.WorksAt > 0 && d.Works.empty()) return "worksAt needs works";
			if (const auto v = o.find("supersedes"); v != o.end())
			{
				if (!v->is_array()) return "supersedes must be a list of building ids";
				for (const Json& s : *v)
				{
					if (!s.is_string() || s.get<std::string>().empty() || s.get<std::string>() == id) return "supersedes must be a list of other buildings' ids";
					d.Supersedes.push_back(s.get<std::string>());
				}
			}
			if (const auto v = o.find("module"); v != o.end())   // TALLERES section 10 (prototype): a module of a house's yard
			{
				if (!v->is_object()) return "module must be an object";
				const auto slots = v->find("slots");
				if (slots == v->end() || !slots->is_array() || slots->empty()) return "module.slots must be a list of slot kinds";
				for (const Json& k : *slots)
				{
					if (!k.is_string() || k.get<std::string>().empty()) return "module.slots must be a list of slot kinds";
					d.Module.Slots.push_back(k.get<std::string>());
				}
				if (const auto st = v->find("standalone"); st != v->end())
				{
					if (!st->is_boolean()) return "module.standalone must be true or false";
					d.Module.Standalone = st->get<bool>();
				}
				if (const auto c = v->find("category"); c != v->end())
				{
					if (!c->is_string()) return "module.category must be a string";
					d.Module.Category = c->get<std::string>();
				}
				if (const auto h = v->find("hosts"); h != v->end())
				{
					if (!h->is_array()) return "module.hosts must be a list of building ids";
					for (const Json& k : *h)
					{
						if (!k.is_string() || k.get<std::string>().empty()) return "module.hosts must be a list of building ids";
						d.Module.Hosts.push_back(k.get<std::string>());
					}
				}
			}
			if (const auto v = o.find("yard"); v != o.end())   // TALLERES section 10 (prototype): the yard of a house
			{
				if (!v->is_object()) return "yard must be an object";
				for (const auto& [key, field] : std::initializer_list<std::pair<const char*, float*>>{ { "margin", &d.Yard.Margin }, { "marginBack", &d.Yard.MarginBack },
					{ "marginFront", &d.Yard.MarginFront }, { "eave", &d.Yard.Eave }, { "cornerR", &d.Yard.CornerR }, { "gateW", &d.Yard.GateW }, { "slotStep", &d.Yard.SlotStep } })
					if (const auto f = v->find(key); f != v->end())
					{
						if (!f->is_number() || f->get<float>() < 0.0f || f->get<float>() > 20.0f) return std::string("yard.") + key + " must be a number from 0 to 20";
						*field = f->get<float>();
					}
				d.Yard.MaxModules = 3;
				if (const auto m = v->find("maxModules"); m != v->end())
				{
					if (!m->is_number_integer() || m->get<int>() < 1 || m->get<int>() > 16) return "yard.maxModules must be a whole number from 1 to 16";
					d.Yard.MaxModules = m->get<int>();
				}
				if (d.Yard.SlotStep < 0.5f) return "yard.slotStep must be at least 0.5";
			}
			if (const auto v = o.find("workshop"); v != o.end())   // TL2 (TALLERES §2): a workshop with its workers, input and output
			{
				if (const std::string e = ReadWorkshop(*v, d.Workshop); !e.empty()) return "workshop: " + e;
			}
			const auto phases = o.find("phases");
			if (phases == o.end() || !phases->is_array() || phases->empty()) return "phases must be a list of at least one phase";
			for (const Json& p : *phases)
			{
				BuildingPhase ph;
				if (!p.is_object() || !p.contains("name") || !p["name"].is_string() || p["name"].get<std::string>().empty()) return "every phase needs a name";
				ph.Name = p["name"].get<std::string>();
				if (const auto w = p.find("work"); w != p.end())
				{
					if (!w->is_number() || w->get<float>() <= 0.0f) return "phase " + ph.Name + ": work must be a number of seconds more than 0";
					ph.Work = w->get<float>();
				}
				if (const auto n = p.find("needs"); n != p.end())
				{
					if (!n->is_object()) return "phase " + ph.Name + ": needs must be an object of item -> units";
					for (const auto& [item, v] : n->items())
					{
						if (!v.is_number_integer() || v.get<int>() <= 0) return "phase " + ph.Name + ": the units of " + item + " must be a whole number more than 0";
						ph.Needs[item] = v.get<int>();
					}
				}
				if (const auto sub = p.find("substitutes"); sub != p.end())
				{
					if (!sub->is_object()) return "phase " + ph.Name + ": substitutes must be an object of item -> [items]";
					for (const auto& [item, list] : sub->items())
					{
						if (!ph.Needs.count(item)) return "phase " + ph.Name + ": a substitute for " + item + ", which the phase does not need";
						if (!list.is_array()) return "phase " + ph.Name + ": the substitutes of " + item + " must be a list of items";
						for (const Json& x : list)
						{
							if (!x.is_string() || x.get<std::string>().empty()) return "phase " + ph.Name + ": the substitutes of " + item + " must be item ids";
							if (ph.Needs.count(x.get<std::string>())) return "phase " + ph.Name + ": " + x.get<std::string>() + " is a need of the phase and cannot stand in for " + item;
							ph.Substitutes[item].push_back(x.get<std::string>());
						}
					}
				}
				if (const auto part = p.find("part"); part != p.end())
				{
					if (!part->is_string() || !KnownPart(part->get<std::string>())) return "phase " + ph.Name + ": part must be slab, posts, walls, roof, table or rack";
					ph.Part = part->get<std::string>();
				}
				if (std::any_of(d.Phases.begin(), d.Phases.end(), [&](const BuildingPhase& q) { return q.Name == ph.Name; })) return "two phases are called " + ph.Name;
				d.Phases.push_back(ph);
			}
			return {};
		}
	}

	std::map<std::string, int> BuildingDef::TotalNeeds() const
	{
		std::map<std::string, int> out;
		for (const BuildingPhase& p : Phases) for (const auto& [item, n] : p.Needs) out[item] += n;
		return out;
	}

	float BuildingDef::TotalWork() const
	{
		float w = 0.0f;
		for (const BuildingPhase& p : Phases) w += p.Work;
		return w;
	}

	std::map<std::string, BuildingDef> DefaultBuildings()
	{
		return Shipped().Buildings;   // what the data says (assets/data/buildings.json): there is no second list in the code
	}

	std::string LoadBuildings(const std::string& json, std::map<std::string, BuildingDef>& defs)
	{
		const Json j = Json::parse(json, nullptr, false);
		if (j.is_discarded() || !j.is_object()) return "the content is not a JSON object";
		const auto section = j.find("buildings");
		if (section == j.end()) return {};
		if (!section->is_object()) return "buildings: expected an object of id -> building";
		std::map<std::string, BuildingDef> read;
		for (const auto& [id, o] : section->items())
		{
			BuildingDef d;
			if (id.empty()) return "buildings: an empty id";
			if (const std::string e = ReadDef(id, o, d); !e.empty()) return "building '" + id + "': " + e;
			read[id] = std::move(d);
		}
		for (auto& [id, d] : read) defs[id] = std::move(d);
		return {};
	}

	std::string LoadBuildingsFile(const std::string& path, std::map<std::string, BuildingDef>& defs)
	{
		std::ifstream in(path, std::ios::binary);
		if (!in) return "cannot open " + path;
		std::stringstream ss;
		ss << in.rdbuf();
		const std::string error = LoadBuildings(ss.str(), defs);
		return error.empty() ? error : path + ": " + error;
	}

	std::string BuildingsToJson(const std::map<std::string, BuildingDef>& defs)
	{
		const BuildingDef plain;
		Json out = Json::object();
		for (const auto& [id, d] : defs)
		{
			Json o = Json::object();
			o["name"] = d.Name;
			o["footprint"] = Json::array({ Round(d.Footprint.x), Round(d.Footprint.y) });
			Json phases = Json::array();
			for (const BuildingPhase& p : d.Phases)
			{
				Json needs = Json::object();
				for (const auto& [item, n] : p.Needs) needs[item] = n;
				Json ph = { { "name", p.Name }, { "work", Round(p.Work) }, { "needs", needs }, { "part", p.Part } };
				if (!p.Substitutes.empty()) ph["substitutes"] = p.Substitutes;
				phases.push_back(ph);
			}
			o["phases"] = phases;
			if (d.Shelter) o["shelter"] = d.Shelter;
			if (!d.Housing.empty()) o["housing"] = d.Housing;
			if (d.Rest != 0.0f) o["rest"] = Round(d.Rest);
			if (d.Warmth != 0.0f) o["warmth"] = Round(d.Warmth);
			if (!d.Store.empty()) o["store"] = d.Store;
			if (!d.Near.empty()) o["near"] = d.Near;
			if (!d.Zone.empty()) o["zone"] = d.Zone;
			if (d.Layout.Any())
			{
				Json lay = Json::object();
				if (d.Layout.Band.y > 0.0f) lay["band"] = { Round(d.Layout.Band.x), Round(d.Layout.Band.y) };
				if (!d.Layout.Face.empty()) lay["face"] = d.Layout.Face;
				if (d.Layout.Plaza) lay["plaza"] = true;
				if (d.Layout.Lot) lay["lot"] = true;
				if (d.Layout.Repel > 0.0f) lay["repel"] = Round(d.Layout.Repel);
				if (!d.Layout.Seek.empty()) lay["seek"] = d.Layout.Seek;
				o["layout"] = lay;
			}
			if (!d.Rank.empty()) o["rank"] = d.Rank;
			if (!d.Station.empty()) o["station"] = d.Station;
			if (!d.Tech.empty()) o["tech"] = d.Tech;
			if (d.StoreCap) o["storeCap"] = d.StoreCap;
			if (d.FoodCap) o["foodCap"] = d.FoodCap;
			if (d.Keep != 1.0f) o["keep"] = Round(d.Keep);
			if (d.Well) o["well"] = true;
			if (d.Fire) o["fire"] = true;
			if (d.Dining) o["dining"] = true;
			if (d.Settles) o["settles"] = true;
			if (d.AllowWater) o["allowWater"] = true;
			if (d.Defense != 0.0f) o["defense"] = Round(d.Defense);
			if (d.Healing != 0.0f) o["healing"] = Round(d.Healing);
			if (d.Culture != 0.0f) o["culture"] = Round(d.Culture);
			if (d.Aura != 0.0f) o["aura"] = Round(d.Aura);
			if (d.Trade != 0.0f) o["trade"] = Round(d.Trade);
			if (!d.Values.empty()) o["values"] = d.Values;
			if (!d.Provides.empty()) { Json p = Json::object(); for (const auto& [k, v] : d.Provides) p[k] = Round(v); o["provides"] = p; }
			if (!d.Supersedes.empty()) o["supersedes"] = d.Supersedes;
			if (!d.Works.empty()) o["works"] = d.Works;
			if (d.WorksAt) o["worksAt"] = d.WorksAt;
			if (d.Color != plain.Color) o["color"] = Json::array({ Round(d.Color.r), Round(d.Color.g), Round(d.Color.b) });
			if (d.Module.Any())   // TALLERES section 10 (prototype)
			{
				Json m = { { "slots", d.Module.Slots }, { "standalone", d.Module.Standalone } };
				if (!d.Module.Category.empty()) m["category"] = d.Module.Category;
				if (!d.Module.Hosts.empty()) m["hosts"] = d.Module.Hosts;
				o["module"] = m;
			}
			if (d.Yard.Any())
				o["yard"] = { { "margin", Round(d.Yard.Margin) }, { "marginBack", Round(d.Yard.MarginBack) }, { "marginFront", Round(d.Yard.MarginFront) }, { "eave", Round(d.Yard.Eave) },
					{ "cornerR", Round(d.Yard.CornerR) }, { "gateW", Round(d.Yard.GateW) }, { "slotStep", Round(d.Yard.SlotStep) }, { "maxModules", d.Yard.MaxModules } };
			if (d.Workshop.Any())   // TL2 (only when it is one)
			{
				const BuildingWorkshop& w = d.Workshop;
				Json ws = { { "workers", w.Workers }, { "input", w.Input }, { "output", w.Output } };
				if (w.Area != 0.0f) ws["area"] = Round(w.Area);
				if (w.Speed != 1.0f) ws["speed"] = Round(w.Speed);
				if (!w.Recipes.empty()) ws["recipes"] = w.Recipes;
				if (!w.Bonus.empty())
				{
					Json list = Json::array();
					for (const WorkshopBonus& b : w.Bonus)
					{
						Json x = Json::object();
						if (!b.Near.empty()) x["near"] = b.Near;
						if (!b.NearNode.empty()) x["nearNode"] = b.NearNode;
						if (!b.Tech.empty()) x["tech"] = b.Tech;
						if (!b.Tool.empty()) x["tool"] = b.Tool;
						if (b.Within != 0.0f) x["within"] = Round(b.Within);
						if (!b.Recipes.empty()) x["recipes"] = b.Recipes;
						if (b.Speed != 0.0f) x["speed"] = Round(b.Speed);
						if (b.Output != 0.0f) x["output"] = Round(b.Output);
						list.push_back(x);
					}
					ws["bonus"] = list;
				}
				o["workshop"] = ws;
			}
			out[id] = o;
		}
		return out.dump(2);
	}

	std::vector<std::string> CheckWorkshops(const std::map<std::string, BuildingDef>& defs, const std::function<bool(const std::string&)>& isRecipe,
		const std::function<bool(const std::string&)>& isNode, const std::function<bool(const std::string&)>& isTech)
	{
		std::vector<std::string> out;
		for (const auto& [id, d] : defs)
		{
			if (!d.Workshop.Any()) continue;
			const std::string who = "building '" + id + "': workshop ";
			for (const std::string& r : d.Workshop.Recipes) if (isRecipe && !isRecipe(r)) out.push_back(who + "recipe '" + r + "' is not a recipe");
			for (const WorkshopBonus& b : d.Workshop.Bonus)
			{
				if (!b.Near.empty() && !defs.count(b.Near)) out.push_back(who + "bonus near '" + b.Near + "' is not a building");
				if (!b.NearNode.empty() && isNode && !isNode(b.NearNode)) out.push_back(who + "bonus nearNode '" + b.NearNode + "' is not a node");
				if (!b.Tech.empty() && isTech && !isTech(b.Tech)) out.push_back(who + "bonus tech '" + b.Tech + "' is not a technology");
				for (const std::string& r : b.Recipes) if (isRecipe && !isRecipe(r)) out.push_back(who + "bonus recipe '" + r + "' is not a recipe");
			}
		}
		return out;
	}

	void RegisterBuildingContent(GameplayLibrary& library)
	{
		AbilityDef a;
		a.Name = "Build";
		a.Tag = "Ability.Build";
		a.NeedsTarget = true;
		a.MoveToTarget = true;
		a.BlockedTags = { "State.Busy", "State.Carrying" };
		a.ActiveTags = { "State.Busy" };
		a.TargetRequiredTags = { kSite, kReady };
		a.Montages = { "plant" };
		a.Duration = 2.0f;
		a.Events.push_back({ "build", 0.5f, "Event.Building.Work", {}, {} });
		a.CooldownSeconds = 0.2f;
		a.Note = "works a construction site whose phase has its materials (Building.Ready): its work moves the phase on";
		library.AddAbility(a);
	}

	const BuildingDef* BuildingOf(const AbilitySystemComponent& a, const std::map<std::string, BuildingDef>& defs)
	{
		if (!a.HasTag("Building")) return nullptr;
		for (const auto& [id, d] : defs)
			if (a.Tags().HasExact(kKindPrefix + id)) return &d;
		return nullptr;
	}

	SiteState ReadSite(const AbilitySystemComponent& a, const BuildingDef& def)
	{
		SiteState s;
		s.Building = def.Id;
		s.Phases = static_cast<int>(def.Phases.size());
		s.Phase = std::clamp(PhaseOf(a), 0, s.Phases);
		s.Done = s.Phase >= s.Phases;
		const float total = std::max(def.TotalWork(), 1e-3f);
		float before = 0.0f;
		for (int i = 0; i < s.Phase && i < s.Phases; ++i) before += def.Phases[static_cast<size_t>(i)].Work;
		if (s.Done) { s.Progress = 1.0f; return s; }
		const BuildingPhase& p = def.Phases[static_cast<size_t>(s.Phase)];
		s.PhaseName = p.Name;
		s.WorkNeeded = p.Work;
		s.Work = std::min(a.Attributes().Base("Work"), p.Work);
		auto delivered = [&](const std::string& item) { return a.Attributes().Has(Delivered(item)) ? static_cast<int>(std::lround(a.Attributes().Base(Delivered(item)))) : 0; };
		for (const auto& [item, n] : p.Needs)
		{
			int have = delivered(item);
			const auto sub = p.Substitutes.find(item);
			if (sub != p.Substitutes.end()) for (const std::string& other : sub->second) have += delivered(other);   // (what stood in for it)
			if (have < n)
			{
				s.Missing[item] = n - have;
				if (sub != p.Substitutes.end()) s.Substitutes[item] = sub->second;
			}
		}
		s.Ready = s.Missing.empty();
		s.Progress = std::clamp((before + s.Work) / total, 0.0f, 1.0f);
		return s;
	}

	std::string BuiltPart(const BuildingPhase& phase)
	{
		return phase.Part == "walls" || phase.Part == "roof" ? phase.Part : std::string();
	}

	int DeliverToSite(AbilitySystemComponent& a, const BuildingDef& def, const std::string& item, int count)
	{
		const SiteState s = ReadSite(a, def);
		auto it = s.Missing.find(item);
		if (it == s.Missing.end())   // a substitute: it counts for the missing material it stands in for
			for (const auto& [need, subs] : s.Substitutes)
				if (std::find(subs.begin(), subs.end(), item) != subs.end()) { it = s.Missing.find(need); break; }
		if (s.Done || it == s.Missing.end() || count <= 0) return 0;
		const int taken = std::min(count, it->second);
		if (!a.Attributes().Has(Delivered(item))) a.Attributes().Define(Delivered(item), 0.0f, 0.0f, 1e6f);
		a.Attributes().AddBase(Delivered(item), static_cast<float>(taken));
		// what it is built of, for good (Delivered starts again with each phase): the look and the provisions of its stone (GB/Game/Masonry.h)
		const std::string built = "Built." + item;
		if (!a.Attributes().Has(built)) a.Attributes().Define(built, 0.0f, 0.0f, 1e6f);
		a.Attributes().AddBase(built, static_cast<float>(taken));
		// and what its walls and its roof were made of ("Built.walls.<item>", "Built.roof.<item>"): their look (visuals.json "styles")
		if (const std::string part = s.Phase < s.Phases ? BuiltPart(def.Phases[static_cast<size_t>(s.Phase)]) : std::string(); !part.empty())
		{
			const std::string of = "Built." + part + "." + item;
			if (!a.Attributes().Has(of)) a.Attributes().Define(of, 0.0f, 0.0f, 1e6f);
			a.Attributes().AddBase(of, static_cast<float>(taken));
		}
		SetTag(a, kReady, ReadSite(a, def).Missing.empty());
		return taken;
	}

	bool WorkOnSite(AbilitySystemComponent& a, const BuildingDef& def, float seconds)
	{
		const SiteState s = ReadSite(a, def);
		if (s.Done || !s.Ready || seconds <= 0.0f) return false;
		a.Attributes().AddBase("Work", seconds);
		if (a.Attributes().Base("Work") + 1e-4f < s.WorkNeeded) return false;
		StartPhase(a, def, s.Phase + 1);
		return true;
	}

	float GroundUnder(const std::function<float(float, float)>& ground, const glm::vec2& at, float radius)
	{
		float lowest = ground(at.x, at.y);
		for (const float r : { radius, radius * 0.5f })
			for (int i = 0; i < 8; ++i)
			{
				const float a = static_cast<float>(i) * 0.785398163f;   // every 45 degrees: the corners of a square footprint at any yaw fall near one
				lowest = std::min(lowest, ground(at.x + r * std::cos(a), at.y + r * std::sin(a)));
			}
		return lowest;
	}

	EntityId BuildSite(EntityWorld& w, const BuildingDef& def, const std::string& name, const glm::vec3& pos, float yaw)
	{
		const EntityId id = w.Create(name);
		{
			Entity& e = *w.Find(id);
			e.Transform.Position = pos;
			e.Transform.Rotation = glm::vec3(0.0f, yaw, 0.0f);
			e.Interact.emplace();
			InteractionPoint p;
			p.Name = "work";
			p.Position = { 0.0f, 0.0f, 0.5f * def.Footprint.y + 0.8f };
			p.Yaw = 180.0f;   // facing the site
			e.Interact->Points.push_back(p);
			e.Gameplay.emplace();
			e.Gameplay->Tags = { "Building", kKindPrefix + def.Id, def.Phases.empty() ? kDone : kSite };
			e.Gameplay->Attributes.push_back({ "Phase", 0.0f, 0.0f, static_cast<float>(def.Phases.size()) });
			e.Gameplay->Attributes.push_back({ "Work", 0.0f, 0.0f, 1e6f });
			if (!def.Phases.empty())
			{
				for (const auto& [item, n] : def.Phases.front().Needs) e.Gameplay->Attributes.push_back({ Delivered(item), 0.0f, 0.0f, 1e6f });
				if (def.Phases.front().Needs.empty()) e.Gameplay->Tags.push_back(kReady);
			}
		}
		const std::string n = w.Find(id)->Name;
		for (const BuildingPhase& p : def.Phases)
		{
			const EntityId group = w.Create(n + " " + p.Name, id);
			Entity& g = *w.Find(group);
			g.Transform.Scale = { 1.0f, 0.05f, 1.0f };
			g.Active = false;
			BuildPart(w, group, n + " " + p.Name, p.Part, def.Footprint, def.Color);
		}
		return id;
	}

	void SyncSiteVisuals(EntityWorld& w, const std::string& name, const BuildingDef& def, const SiteState& s)
	{
		for (int i = 0; i < static_cast<int>(def.Phases.size()); ++i)
		{
			const EntityId id = w.FindByName(name + " " + def.Phases[static_cast<size_t>(i)].Name);
			Entity* g = id == NullEntity ? nullptr : w.Find(id);
			if (!g) continue;
			const bool shown = i <= s.Phase;
			float height = 1.0f;
			if (i == s.Phase && !s.Done)
			{
				// the materials lie there first (a fifth), then the work raises it
				const BuildingPhase& p = def.Phases[static_cast<size_t>(i)];
				int needed = 0, missing = 0;
				for (const auto& [item, k] : p.Needs) needed += k;
				for (const auto& [item, k] : s.Missing) missing += k;
				const float brought = needed > 0 ? 1.0f - static_cast<float>(missing) / static_cast<float>(needed) : 1.0f;
				height = 0.05f + 0.15f * brought + 0.8f * (s.WorkNeeded > 0.0f ? s.Work / s.WorkNeeded : 1.0f);
			}
			if (g->Active != shown) g->Active = shown;
			if (g->Transform.Scale.y != height) g->Transform.Scale.y = height;
		}
	}

	void ConvertBuilding(EntityWorld& w, AbilitySystemComponent& a, const std::string& name, const BuildingDef& from, const BuildingDef& to)
	{
		a.Tags().RemoveAll(GameplayTag(kKindPrefix + from.Id));
		a.Tags().Add(GameplayTag(kKindPrefix + to.Id));
		StartPhase(a, to, static_cast<int>(to.Phases.size()));   // (done: its last phase's end)
		const EntityId root = w.FindByName(name);
		if (root == NullEntity) return;
		for (const BuildingPhase& p : from.Phases)
			if (const EntityId g = w.FindByName(name + " " + p.Name); g != NullEntity && w.Find(g) && w.Find(g)->Parent == root) w.Destroy(g);
		for (const BuildingPhase& p : to.Phases)
		{
			const EntityId group = w.Create(name + " " + p.Name, root);
			BuildPart(w, group, name + " " + p.Name, p.Part, to.Footprint, to.Color);
		}
		if (Entity* e = w.Find(root))
		{
			if (e->Interact && !e->Interact->Points.empty()) e->Interact->Points.front().Position = { 0.0f, 0.0f, 0.5f * to.Footprint.y + 0.8f };
			e->Gameplay = a.ToComponent();
		}
		SyncSiteVisuals(w, name, to, ReadSite(a, to));
	}

	void BuildingObstacles(const EntityWorld& world, const GameplayWorld& gameplay, const std::map<std::string, BuildingDef>& defs, std::vector<CircleObstacle>& out)
	{
		for (const GameplayWorld::Tagged& t : gameplay.WithTag("Building"))
		{
			const BuildingDef* def = BuildingOf(*t.System, defs);
			if (!def || def->Well || def->AllowWater) continue;
			const EntityId id = world.FindByName(*t.Name);
			if (id == NullEntity || !world.IsActive(id)) continue;
			int walls = -1;
			for (size_t i = 0; i < def->Phases.size() && walls < 0; ++i) if (def->Phases[i].Part == "walls") walls = static_cast<int>(i);
			const bool house = def->Shelter > 0 || walls >= 0;
			const int phases = static_cast<int>(def->Phases.size());
			const int phase = std::clamp(PhaseOf(*t.System), 0, phases);
			const bool done = phase >= phases || t.System->HasTag(kDone);
			if (!(done || (house && walls >= 0 && phase >= walls))) continue;
			const glm::mat4 m = world.WorldMatrix(id);
			glm::vec2 ax(m[0].x, m[0].z), az(m[2].x, m[2].z);
			ax = glm::length(ax) > 1e-4f ? glm::normalize(ax) : glm::vec2(1.0f, 0.0f);
			az = glm::length(az) > 1e-4f ? glm::normalize(az) : glm::vec2(0.0f, 1.0f);
			FootprintObstacles({ m[3].x, m[3].z }, ax, az, def->Footprint, house ? FootprintShape::Open : FootprintShape::Solid, out);
		}
	}

	void BuildingSystem::Bind(GameplayWorld& gameplay)
	{
		m_Gameplay = &gameplay;
		// a system that is still there keeps one listener: Bind again (the editor rebinds on every scene change) must not add a second, or each Build would count twice
		for (const auto& [name, bound] : m_Bound)
			if (gameplay.Find(name) == bound.first) bound.first->RemoveListener(bound.second);
		m_Bound.clear();
		m_Shown.clear();
		for (const std::string& name : gameplay.Names()) Listen(name, gameplay.Find(name));
	}

	void BuildingSystem::Listen(const std::string& name, AbilitySystemComponent* a)
	{
		if (!a || !a->HasTag("Building")) return;
		m_Bound[name] = { a, 0 };
		m_Bound[name].second = a->AddListener("Event.Building", [this, a](const GameplayEventData& e)
		{
			if (e.Tag != "Event.Building.Work") return;
			// (a site may carry a "WorkRate": what its clan's builders' yard makes of each Build, Tribe::SetEnsembles; none = 1)
			const float rate = a->Attributes().Has("WorkRate") ? a->Attributes().Base("WorkRate") : 1.0f;
			if (const BuildingDef* def = BuildingOf(*a, Defs)) WorkOnSite(*a, *def, WorkPerUse * rate);
		});
	}

	void BuildingSystem::Update(float, EntityWorld* entities)
	{
		if (!m_Gameplay) return;
		for (const TaggedSystems::Entry& entry : m_Sites.Of(*m_Gameplay))   // the sites only (no system is made or removed here)
		{
			const std::string& name = *entry.Name;
			AbilitySystemComponent* a = entry.System;
			if (const auto it = m_Bound.find(name); it == m_Bound.end() || it->second.first != a) Listen(name, a);   // a new site, or a reloaded one (a new system)
			if (!entities) continue;
			const BuildingDef* def = BuildingOf(*a, Defs);
			if (!def) continue;
			const SiteState s = ReadSite(*a, *def);
			int missing = 0;
			for (const auto& [item, k] : s.Missing) missing += k;
			const float key = static_cast<float>(s.Phase) * 1000.0f + s.Work - 0.001f * static_cast<float>(missing);
			if (const auto shown = m_Shown.find(name); shown != m_Shown.end() && shown->second == key) continue;
			m_Shown[name] = key;
			SyncSiteVisuals(*entities, name, *def, s);
		}
	}

	std::vector<std::string> BuildingSystem::Sites() const
	{
		std::vector<std::string> out;
		if (!m_Gameplay) return out;
		for (const std::string& name : m_Gameplay->Names())
			if (const AbilitySystemComponent* a = m_Gameplay->Find(name); a && a->HasTag("Building")) out.push_back(name);
		return out;
	}

	std::string BuildingSystem::Report() const
	{
		std::string s;
		for (const std::string& name : Sites())
		{
			const AbilitySystemComponent* a = m_Gameplay->Find(name);
			const BuildingDef* def = BuildingOf(*a, Defs);
			if (!def) { s += name + ": a building of unknown kind\n"; continue; }
			const SiteState st = ReadSite(*a, *def);
			if (st.Done) { s += name + " (" + def->Id + "): done\n"; continue; }
			char line[160];
			std::snprintf(line, sizeof line, "%s (%s): phase %d/%d %s, work %.0f/%.0f s, %.0f%% built", name.c_str(), def->Id.c_str(), st.Phase + 1, st.Phases, st.PhaseName.c_str(),
				static_cast<double>(st.Work), static_cast<double>(st.WorkNeeded), static_cast<double>(st.Progress * 100.0f));
			s += line;
			if (!st.Missing.empty())
			{
				s += ", lacks";
				for (const auto& [item, n] : st.Missing) s += " " + item + " x" + std::to_string(n);
			}
			s += "\n";
		}
		return s.empty() ? "no buildings or sites\n" : s;
	}
}
