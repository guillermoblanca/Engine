#include "GB/Game/Tribe.h"
#include "GB/Game/Childhood.h"
#include "GB/Game/BushKeeper.h"
#include "GB/Game/ClanCampfire.h"
#include "GB/Game/Felling.h"
#include "GB/Game/ColonyState.h"
#include "GB/Game/FoodCeiling.h"
#include "GB/Game/FieldPlacement.h"
#include "GB/Game/FoodStock.h"
#include "GB/Game/GroundFootprint.h"
#include "GB/Game/HomeMeals.h"
#include "GB/Game/Households.h"
#include "GB/Game/NeedsRules.h"
#include "GB/Game/PostDuty.h"
#include "GB/Game/ResearchSeats.h"
#include "GB/Game/StockGoals.h"
#include "GB/Game/TechVerbs.h"
#include "GB/Game/TribePriorities.h"
#include "GB/Game/TechTiers.h"
#include "GB/Game/TechModifiers.h"
#include "GB/Game/Transplant.h"
#include "GB/Game/TribeExtension.h"
#include "GB/Game/UseLearning.h"
#include "GB/Game/WildSeeds.h"
#include "GB/Game/WorkReach.h"
#include "GB/Gameplay/ShippedContent.h"
#include "GB/Telemetry/TelemetrySink.h"
#include "GB/Gameplay/Resources.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <nlohmann/json.hpp>

namespace GB
{
	using Json = nlohmann::json;

	namespace
	{
		constexpr float kPi = 3.14159265f;
		constexpr float kReachStore = 4.0f;      // a deposit is left within this of the stockpile it was carried to (9 m of the camp: its spots ring it)
		constexpr float kSightCell = 16.0f;      // the cells the sights are filed in

		std::string Underscored(std::string s)
		{
			std::replace(s.begin(), s.end(), ' ', '_');
			return s;
		}

		const char* AbilityFor(const std::string& kind)
		{
			return kind == "tree" ? "Chop" : kind == "rock" ? "Mine" : kind == "fiber_grass" ? "PullFiber" : "Gather";
		}

		bool IsTool(const ItemLibrary& items, const std::string& id)
		{
			const ItemDef* d = items.Find(id);
			return d && d->Category == "tool";
		}

		int Carried(const ItemLibrary& items, const Inventory& bag)
		{
			int n = 0;
			for (const ItemSlot& s : bag.Stacks()) if (!IsTool(items, s.Id)) n += s.Count;
			return n;
		}

		// The tool of a trade: the role's data decides (the weights of the options do not). An unknown role has none.
		void ToolFor(const std::map<std::string, TribeRole>& roles, const std::string& role, std::string& tool, std::string& tag)
		{
			tool.clear();
			tag.clear();
			if (const auto it = roles.find(role); it != roles.end()) { tool = it->second.Tool; tag = it->second.ToolTag; }
		}

		bool IsFuel(const ItemDef& d)
		{
			return std::any_of(d.Tags.begin(), d.Tags.end(), [](const std::string& t) { return t == "Item.Resource.Wood" || t.rfind("Item.Resource.Wood.", 0) == 0; });
		}

		// The piece of fuel Stoke would put in first from this inventory: the most heat (ItemDef::Fuel), then the lowest id; "" = none.
		// A number in 0..1 from a name (FNV-1a): the only "randomness" of the brain, and it is not random.
		float Hash01(const std::string& s, int salt)
		{
			unsigned h = 2166136261u ^ static_cast<unsigned>(salt) * 16777619u;
			for (const char c : s) { h ^= static_cast<unsigned char>(c); h *= 16777619u; }
			return static_cast<float>(h % 10007u) / 10007.0f;
		}

		void Wait(char* buffer, size_t size, const glm::vec2& at, const char* tail)
		{
			std::snprintf(buffer, size, "goto %.2f %.2f | %s", static_cast<double>(at.x), static_cast<double>(at.y), tail);
		}

		void Factor(UtilityOption& o, const char* name, float value) { o.Factors.push_back({ name, value }); }

		double Rounded(float v) { return std::round(static_cast<double>(v) * 1000.0) / 1000.0; }   // 0.35f is written as 0.35

		bool HasTagUnder(const ItemDef& d, const std::string& tag)
		{
			return !tag.empty() && std::any_of(d.Tags.begin(), d.Tags.end(), [&](const std::string& t) { return t == tag || (t.size() > tag.size() && t.rfind(tag, 0) == 0 && t[tag.size()] == '.'); });
		}

		// { "night": { "<kind>": factor }, "dusk": { ... }, "day": { ... } } (other keys are left to the caller).
		std::string ReadAgenda(const Json& o, AgendaFactors& out)
		{
			for (const char* part : { "night", "dusk", "day" })
			{
				const auto p = o.find(part);
				if (p == o.end()) continue;
				if (!p->is_object()) return std::string("agenda ") + part + ": expected an object of option -> factor";
				for (const auto& [kind, v] : p->items())
				{
					if (!v.is_number() || v.get<float>() < 0.0f) return std::string("agenda ") + part + ": the factor of " + kind + " must be a number of 0 or more";
					out[part][kind] = v.get<float>();
				}
			}
			return {};
		}

		void WriteAgenda(const AgendaFactors& factors, Json& o)
		{
			for (const auto& [part, kinds] : factors)
			{
				Json k = Json::object();
				for (const auto& [kind, v] : kinds) k[kind] = Rounded(v);
				o[part] = k;
			}
		}

		// "nav": { "maxSlope", "maxWadeDepth", "slopeWeight", "waterWeight", "vegetationWeight", "loadFactor" } over the default walker.
		struct NavField { const char* Key; float NavProfile::*Field; };
		constexpr NavField kNavFields[] = { { "maxSlope", &NavProfile::MaxSlope }, { "maxWadeDepth", &NavProfile::MaxWadeDepth }, { "slopeWeight", &NavProfile::SlopeWeight },
			{ "waterWeight", &NavProfile::WaterWeight }, { "vegetationWeight", &NavProfile::VegetationWeight }, { "loadFactor", &NavProfile::LoadFactor } };
	}

	std::map<std::string, TribeRole> DefaultRoles()
	{
		// the "roles" section of the game's data (rules/tribe.json). Not a second copy here (T347: the copy had 3 of the data's 6 roles).
		static const std::map<std::string, TribeRole> roles = ShippedSection<std::map<std::string, TribeRole>>([](const std::string& doc, std::map<std::string, TribeRole>& r) { return LoadRoles(doc, r); });
		return roles;
	}

	std::string LoadRoles(const std::string& json, std::map<std::string, TribeRole>& roles)
	{
		const Json j = Json::parse(json, nullptr, false);
		if (j.is_discarded() || !j.is_object()) return "the content is not a JSON object";
		const auto section = j.find("roles");
		if (section == j.end()) return {};
		if (!section->is_object()) return "roles: expected an object of name -> role";
		std::map<std::string, TribeRole> read;
		for (const auto& [name, o] : section->items())
		{
			if (name.empty() || !o.is_object()) return "role '" + name + "': expected an object";
			TribeRole r;
			if (const auto w = o.find("weights"); w != o.end())
			{
				if (!w->is_object()) return "role '" + name + "': weights must be an object of key -> number";
				for (const auto& [key, v] : w->items())
				{
					if (!v.is_number() || v.get<float>() < 0.0f) return "role '" + name + "': the weight of " + key + " must be a number of 0 or more";
					r.Weights[key] = v.get<float>();
				}
			}
			if (const auto d = o.find("default"); d != o.end())
			{
				if (!d->is_number() || d->get<float>() < 0.0f) return "role '" + name + "': default must be a number of 0 or more";
				r.Default = d->get<float>();
			}
			if (const auto t = o.find("tool"); t != o.end() && t->is_string()) r.Tool = t->get<std::string>();
			if (const auto t = o.find("toolTag"); t != o.end() && t->is_string()) r.ToolTag = t->get<std::string>();
			if (const auto n = o.find("nav"); n != o.end())
			{
				if (!n->is_object()) return "role '" + name + "': nav must be an object";
				for (const auto& [key, v] : n->items())
				{
					const NavField* f = std::find_if(std::begin(kNavFields), std::end(kNavFields), [&](const NavField& x) { return key == x.Key; });
					if (f == std::end(kNavFields)) return "role '" + name + "': nav has no " + key;
					if (!v.is_number() || v.get<float>() < 0.0f) return "role '" + name + "': nav " + key + " must be a number of 0 or more";
					r.Nav.*(f->Field) = v.get<float>();
				}
			}
			if (const auto a = o.find("agenda"); a != o.end())
			{
				if (!a->is_object()) return "role '" + name + "': agenda must be an object";
				if (std::string e = ReadAgenda(*a, r.Agenda); !e.empty()) return "role '" + name + "': " + e;
			}
			if (const auto s = o.find("nightShift"); s != o.end())
			{
				if (!s->is_number() || std::abs(s->get<float>()) > 12.0f) return "role '" + name + "': nightShift must be a number of hours between -12 and 12";
				r.NightShift = s->get<float>();
			}
			if (const auto k = o.find("skill"); k != o.end())
			{
				if (!k->is_string()) return "role '" + name + "': skill must be the name of an aptitude family";
				r.Skill = k->get<std::string>();
			}
			if (const auto f = o.find("fixed"); f != o.end())
			{
				if (!f->is_boolean()) return "role '" + name + "': fixed must be true or false";
				r.Fixed = f->get<bool>();
			}
			if (const auto n = o.find("min"); n != o.end())
			{
				if (!n->is_number_integer() || n->get<int>() < 0) return "role '" + name + "': min must be a whole number of 0 or more";
				r.Min = n->get<int>();
			}
			if (r.Tool.empty() != r.ToolTag.empty()) return "role '" + name + "': tool and toolTag go together";
			if (!r.ToolTag.empty() && !GameplayTag::IsValidTagName(r.ToolTag)) return "role '" + name + "': bad tool tag " + r.ToolTag;
			read[name] = r;
		}
		for (auto& [name, r] : read) roles[name] = std::move(r);
		return {};
	}

	std::string LoadRolesFile(const std::string& path, std::map<std::string, TribeRole>& roles)
	{
		std::ifstream in(path, std::ios::binary);
		if (!in) return "cannot open " + path;
		std::stringstream ss;
		ss << in.rdbuf();
		const std::string error = LoadRoles(ss.str(), roles);
		return error.empty() ? error : path + ": " + error;
	}

	std::string RolesToJson(const std::map<std::string, TribeRole>& roles)
	{
		Json out = Json::object();
		for (const auto& [name, r] : roles)
		{
			Json o = Json::object();
			Json w = Json::object();
			for (const auto& [key, v] : r.Weights) w[key] = Rounded(v);
			o["weights"] = w;
			if (r.Default != TribeRole{}.Default) o["default"] = Rounded(r.Default);
			if (!r.Tool.empty()) { o["tool"] = r.Tool; o["toolTag"] = r.ToolTag; }
			Json nav = Json::object();
			for (const NavField& f : kNavFields)
				if (r.Nav.*(f.Field) != NavProfile{}.*(f.Field)) nav[f.Key] = Rounded(r.Nav.*(f.Field));
			if (!nav.empty()) o["nav"] = nav;
			if (!r.Agenda.empty()) { Json a = Json::object(); WriteAgenda(r.Agenda, a); o["agenda"] = a; }
			if (r.NightShift != 0.0f) o["nightShift"] = Rounded(r.NightShift);
			if (!r.Skill.empty()) o["skill"] = r.Skill;
			if (r.Fixed) o["fixed"] = true;
			if (r.Min > 0) o["min"] = r.Min;
			out[name] = o;
		}
		return out.dump(2);
	}

	namespace
	{
		// the "tribe" section of the game's data (rules/tribe.json): the agenda and the economy (food, stock), read once. Not a second copy here (T347).
		struct ShippedTribe { TribeAgenda Agenda; TribeEconomy Economy; };
		const ShippedTribe& TribeSection()
		{
			static const ShippedTribe tribe = []
			{
				ShippedTribe t;
				for (const std::string& doc : ShippedDocuments()) if (!LoadTribeRules(doc, t.Agenda, t.Economy).empty()) break;
				return t;
			}();
			return tribe;
		}
	}

	TribeAgenda DefaultAgenda() { return TribeSection().Agenda; }

	TribeEconomy DefaultEconomy() { return TribeSection().Economy; }

	std::string LoadTribeRules(const std::string& json, TribeConfig& config)
	{
		if (std::string e = LoadTribeRules(json, config.Agenda, config.Economy); !e.empty()) return e;
		return LoadNeedsRules(json, config.Needs);   // D112 (GB/Game/NeedsRules.h)
	}

	std::string LoadTribeRules(const std::string& json, TribeAgenda& liveAgenda, TribeEconomy& liveEconomy)
	{
		const Json j = Json::parse(json, nullptr, false);
		if (j.is_discarded() || !j.is_object()) return "the content is not a JSON object";
		const auto section = j.find("tribe");
		if (section == j.end()) return {};
		if (!section->is_object()) return "tribe: expected an object";
		const Json& t = *section;
		TribeAgenda agenda = liveAgenda;
		if (const auto a = t.find("agenda"); a != t.end())
		{
			if (!a->is_object()) return "tribe: agenda must be an object";
			agenda = TribeAgenda();
			if (const auto d = a->find("duskHours"); d != a->end())
			{
				if (!d->is_number() || d->get<float>() < 0.0f || d->get<float>() > 12.0f) return "tribe: duskHours must be a number of hours from 0 to 12";
				agenda.DuskHours = d->get<float>();
			}
			if (std::string e = ReadAgenda(*a, agenda.Factors); !e.empty()) return "tribe: " + e;
		}
		TribeEconomy economy = liveEconomy;
		if (t.contains("food") || t.contains("drink") || t.contains("stock"))
		{
			{
				// (what the content file says is replaced whole; the camp, the store and the fire are not in it and stay as they are)
				const TribeEconomy fresh;
				economy.FoodTag = fresh.FoodTag;
				economy.DrinkTag = fresh.DrinkTag;
				economy.DefaultStock = fresh.DefaultStock;
				economy.Stock.clear();
			}
			for (const auto& [key, field] : { std::pair<const char*, std::string*>{ "food", &economy.FoodTag }, std::pair<const char*, std::string*>{ "drink", &economy.DrinkTag } })
				if (const auto f = t.find(key); f != t.end())
				{
					if (!f->is_string() || (!f->get<std::string>().empty() && !GameplayTag::IsValidTagName(f->get<std::string>()))) return std::string("tribe: ") + key + " must be a tag";
					*field = f->get<std::string>();
				}
			if (const auto s = t.find("stock"); s != t.end())
			{
				if (!s->is_object()) return "tribe: stock must be an object of item -> target";
				for (const auto& [item, v] : s->items())
				{
					::GB::StockTarget target;
					if (v.is_number()) target.Min = v.get<float>();
					else if (v.is_object())
					{
						target.Min = v.value("min", 0.0f);
						target.PerMember = v.value("perMember", 0.0f);
					}
					else return "tribe: the stock of " + item + " must be a number or { min, perMember }";
					if (target.Min < 0.0f || target.PerMember < 0.0f || target.Min + target.PerMember <= 0.0f) return "tribe: the stock of " + item + " must be above 0";
					if (item == "default") economy.DefaultStock = target;
					else economy.Stock[item] = target;
				}
			}
		}
		if (const auto p = t.find("property"); p != t.end())   // N1b
		{
			if (!p->is_string() || (p->get<std::string>() != "communal" && p->get<std::string>() != "household" && p->get<std::string>() != "mixed"))
				return "tribe: property must be communal, household or mixed";
			economy.Property = p->get<std::string>();
		}
		if (const auto p = t.find("pantryPerMember"); p != t.end())
		{
			if (!p->is_number_integer() || p->get<int>() < 0 || p->get<int>() > 100) return "tribe: pantryPerMember must be a whole number from 0 to 100";
			economy.PantryPerMember = p->get<int>();
		}
		if (const auto p = t.find("membersPerWell"); p != t.end())
		{
			if (!p->is_number_integer() || p->get<int>() < 0 || p->get<int>() > 1000) return "tribe: membersPerWell must be a whole number from 0 to 1000";
			economy.MembersPerWell = p->get<int>();
		}
		if (std::string e = LoadShoreRules(t.dump(), economy.Shore); !e.empty()) return e;   // T396 (GB/Game/ShoreWater.h)
		NeedsConfig needs;   // D112: the needs block is checked with the section (TribeConfig::Needs reads it: LoadNeedsRules, DefaultNeedsConfig)
		if (std::string e = LoadNeedsRules(json, needs); !e.empty()) return e;
		liveAgenda = agenda;
		liveEconomy = economy;
		return {};
	}

	std::string LoadTribeRulesFile(const std::string& path, TribeConfig& config)
	{
		std::ifstream in(path, std::ios::binary);
		if (!in) return "cannot open " + path;
		std::stringstream ss;
		ss << in.rdbuf();
		const std::string error = LoadTribeRules(ss.str(), config);
		return error.empty() ? error : path + ": " + error;
	}

	std::string TribeRulesToJson(const TribeConfig& config)
	{
		Json out = Json::object();
		Json a = Json::object();
		a["duskHours"] = Rounded(config.Agenda.DuskHours);
		WriteAgenda(config.Agenda.Factors, a);
		out["agenda"] = a;
		out["food"] = config.Economy.FoodTag;
		out["drink"] = config.Economy.DrinkTag;
		auto target = [](const ::GB::StockTarget& s) { return s.PerMember == 0.0f ? Json(Rounded(s.Min)) : Json{ { "min", Rounded(s.Min) }, { "perMember", Rounded(s.PerMember) } }; };
		Json stock = Json::object();
		stock["default"] = target(config.Economy.DefaultStock);
		for (const auto& [item, s] : config.Economy.Stock) stock[item] = target(s);
		out["stock"] = stock;
		return out.dump(2);
	}

	Tribe::Tribe()
		: m_Colony(std::make_unique<ColonyState>())   // T10 K4b-2: where m_Stores was among the members (after m_Store), before anything reads it
		, m_HomesPart(std::make_unique<GB::Households>())   // T10 K13: the households (GB/Game/Households.h), where m_Households was
		, m_ReachPart(std::make_unique<GB::WorkReach>())   // O5 (GB/Game/WorkReach.h)
	{
		Config.Roles = DefaultRoles();
		Config.Agenda = DefaultAgenda();
		Config.Economy = DefaultEconomy();
		Config.Work = DefaultWorkRules();
		Config.Needs = DefaultNeedsConfig();   // D112: the pace of hunger and thirst of the data (GB/Game/NeedsRules.h)
	}

	Tribe::~Tribe() = default;   // T10 K4b-2: here, where ColonyState is complete (T10 K13: and Households)

	// T10 K13: the households' accessors (GB/Game/Households.h), out of line because Tribe.h only declares its type
	const std::vector<Tribe::Household>& Tribe::Households() const { return m_HomesPart->List(); }
	float Tribe::HouseholdWorkAt(const Household& h, const glm::vec2& at) const { return HouseholdWork(h, at); }
	float Tribe::HouseholdCommute() const { return m_HomesPart->Commute(Context()); }

	void Tribe::AddExtension(std::unique_ptr<ITribeExtension> extension) { if (extension) m_Extensions.push_back(std::move(extension)); }   // T10 K5

	// T10 K4b-2: the colony's accessors (GB/Game/ColonyState.h), out of line because Tribe.h only declares their types
	void Tribe::SetPlayerClan(bool on) { m_Colony->PlayerClan = on; }
	bool Tribe::PlayerClan() const { return m_Colony->PlayerClan; }
	const ClanStores& Tribe::Stores() const { return m_Colony->Stores; }
	ColonyOrders& Tribe::Colony() { return m_Colony->Orders; }
	const ColonyOrders& Tribe::Colony() const { return m_Colony->Orders; }
	ColonyDesignations& Tribe::Designations() { return m_Colony->Designations; }
	const ColonyDesignations& Tribe::Designations() const { return m_Colony->Designations; }
	WorkPriorities& Tribe::WorkTable() { return m_Colony->WorkTable; }
	const WorkPriorities& Tribe::WorkTable() const { return m_Colony->WorkTable; }
	StockGoals& Tribe::Goals() { return m_Colony->Goals; }
	FarmZones& Tribe::Zones() { return m_Colony->Zones; }
	const FarmZones& Tribe::Zones() const { return m_Colony->Zones; }
	const StockGoals& Tribe::Goals() const { return m_Colony->Goals; }
	HouseModules& Tribe::Modules() { return m_Colony->Modules; }
	const HouseModules& Tribe::Modules() const { return m_Colony->Modules; }
	RecipeChoices& Tribe::Choices() { return m_Colony->Choices; }
	const RecipeChoices& Tribe::Choices() const { return m_Colony->Choices; }
	Workshops& Tribe::Shops() { return m_Colony->Shops; }
	const Workshops& Tribe::Shops() const { return m_Colony->Shops; }
	ResearchQueue& Tribe::Research() { return m_Colony->Research; }
	const ResearchQueue& Tribe::Research() const { return m_Colony->Research; }
	const MealLog& Tribe::Meals() const { return m_Colony->Meals; }
	const Routes& Tribe::RouteLog() const { return m_Colony->RouteLog; }

	// ------------------------------------------------------------------ data: food, stock and the way a member walks
	bool Tribe::IsFood(const std::string& item) const
	{
		const ItemDef* d = m_Items ? m_Items->Find(item) : nullptr;
		return d && HasTagUnder(*d, Config.Economy.FoodTag) && !HasTagUnder(*d, Config.Economy.DrinkTag);
	}

	float Tribe::StockWanted(const std::string& item) const
	{
		return StockFor(item, m_Members.size());
	}

	float Tribe::StockFor(const std::string& item, size_t members) const
	{
		const auto it = Config.Economy.Stock.find(item);
		const ::GB::StockTarget& s = it != Config.Economy.Stock.end() ? it->second : Config.Economy.DefaultStock;
		return std::max(s.Min, static_cast<float>(members) * s.PerMember);
	}

	int Tribe::FoodIn(const Inventory& inv) const
	{
		int n = 0;
		for (const ItemSlot& s : inv.Stacks()) if (IsFood(s.Id)) n += s.Count;
		return n;
	}

	// The food eaten first from a bag or the store: what goes off soonest (E6, TribeEconomy.cpp), then the lowest id.
	std::string Tribe::FirstFood(const Inventory& inv) const
	{
		return FoodToEat(inv);
	}

	// The role's profile with the load of the bag: the things carried (not the tools) over FullLoad, or their weight over the bag's limit.
	NavProfile Tribe::Navigation(const TribeMember& m) const
	{
		const auto role = Config.Roles.find(m.Role);
		NavProfile p = role != Config.Roles.end() ? role->second.Nav : NavProfile();
		if (!m.Body || !m_Items) return p;
		Inventory& bag = m.Body->Bag();
		if (bag.MaxWeight() > 0.0f)
		{
			float w = 0.0f;
			for (const ItemSlot& s : bag.Stacks())
				if (const ItemDef* d = m_Items->Find(s.Id); d && d->Category != "tool") w += d->Weight * static_cast<float>(s.Count);
			p.Load = std::clamp(w / bag.MaxWeight(), 0.0f, 1.0f);
		}
		else p.Load = std::clamp(static_cast<float>(Carried(*m_Items, bag)) / std::max(Config.FullLoad, 1.0f), 0.0f, 1.0f);
		return p;
	}

	void Tribe::Steer(TribeMember& m) const
	{
		if (m.Body) m.Body->SetNavigation(Navigation(m));
	}

	void Tribe::Bind(EntityWorld& entities, GameplayWorld& gameplay, const ItemLibrary& items, const RecipeBook& recipes, const std::map<std::string, ResourceNodeDef>& nodes)
	{
		m_Defs = nodes;
		m_Entities = &entities;
		m_Gameplay = &gameplay;
		m_Items = &items;
		m_Recipes = &recipes;
		m_PosCache.clear();
		m_CacheEntities = 0;
		m_Perception.ListNodesAgain();   // (the nodes' sights are listed again)
		RegisterNeedContent(gameplay.Library);
	}

	void Tribe::AddMember(const std::string& name, const std::string& role, ITribeBody* body)
	{
		TribeMember m;
		m.Name = name;
		m.Role = role;
		m.Body = body;
		m_Members.push_back(m);
		m_Knowledge.Join(name);   // it knows the technologies of the start (H11)
		m_Society.Join(Config.Society, name);   // a founder: its age, genes and personality (H9, H10); a newborn is in the society already (Born)
		if (body) body->SetGrowth(m_Society.Growth(Config.Society, name));
		if (m_Gameplay)
			if (AbilitySystemComponent* asc = m_Gameplay->Find(name)) DefineNeeds(*asc);
	}

	void Tribe::Clear()
	{
		m_Members.clear();
		m_Colony->Orders.Clear();   // T268
		m_Colony->Designations.Clear();   // T270
		m_Colony->WorkTable.Clear();   // T306
		m_Colony->Goals.Clear();   // T307
		m_Colony->Zones.Clear();   // T280
		m_Colony->Works.Clear();
		m_Colony->Research.Reset();   // T324
		m_Colony->Modules.Clear(); m_Colony->Choices.Clear(); m_Colony->Shops.Clear();   // TALLERES 10, TL4 (prototype), TL2
		m_Claims.Clear();
		m_Journal.Lines().clear();
		m_Journal.Record().Clear();
		m_Telemetry.Clear();
		m_Store = Inventory(StoreSlots(), 0.0f);
		m_Colony->Stores.Clear();
		m_Time = 0.0;
		m_Clock = 0.0;
		m_ClockSet = false;
		m_Think = 0.0f;
		m_NeedTimer = 0.0f;
		m_Fire = false;
		m_WasBurning = false;
		m_PlanTimer = 0.0f;
		m_Placed.clear();
		m_PlacedAt = -1.0;
		m_Announced.clear();
		m_Colony->Ensembles.Forget();
		m_Colony->Masonry.Forget();
		m_SiteWaiting.clear();
		m_NoPlace.clear();
		m_HomesPart->Clear();   // (T10 K13: the households, the homes and the upgrades, GB/Game/Households.h)
		m_WorkPart.ForgetApprentices();   // (N3, T10 K11: ClanWork)
		m_Econ.Pantries.clear();
		m_Colony->RouteLog.Clear();   // T372
		ReplaceTrails(TrailState());   // T5c
		m_Perception.Clear();   // T10 K7: the searches, the home ground's clock, the sounds, the sights and the occluders (ClanPerception::Clear)
		m_Clan.Clear();
		m_PosCache.clear();
		m_Runtimes.clear();
		m_Cursor = 0;
		m_UpkeepTimer = m_SpoilTimer = 0.0f;
		m_CostTotalMs = m_CostPeakMs = 0.0;
		m_CostTicks = 0;
		m_LodTimer = 0.0f;
		m_WorkPart.ClearBoard();   // (the board and its two clocks, T10 K11: ClanWork)
		m_Knowledge.Clear();
		m_ExplorePart.State() = ExplorationState();   // (the regions stay: they are the world's)
		m_Society.Clear();   // (the spawner stays: it is the host's)
		m_CampTimer = 0.0f;
		m_FoodBy.clear();
		m_LastWorker.clear();
		m_Econ = EconomyState();
		m_Plan = ProductionPlan();
		m_Demand.clear();
		m_Conflict = ConflictState();   // (the combat system and the hostility stay: they are the world's)
		m_Social.Clear();
		m_Animals.clear();
		m_Players.Clear();   // H15
	}

	size_t Tribe::IndexOf(const TribeMember& m) const
	{
		for (size_t i = 0; i < m_Members.size(); ++i) if (&m_Members[i] == &m) return i;
		return 0;
	}

	// The campfire is the fire pit interactive (H3): the InteractiveSystem of the host burns its Fuel (one unit every BurnSeconds, which the tribe
	// sets to FireSeconds / FireHeat) and the members feed it with Stoke, the same ability and the same fuel rule the player uses. Without a sink
	// the stores fill and everyone rests for good. The tribe only reads its state: warm beside it while it is lit, and say when it goes out.
	bool Tribe::HasFire() const
	{
		const AbilitySystemComponent* a = m_Fire && m_Gameplay ? m_Gameplay->Find(Config.FireName) : nullptr;
		return a && a->HasTag("Interactive.Campfire");
	}

	bool Tribe::FireBurning() const
	{
		return HasFire() && InteractiveSystem::CampfireState(*m_Gameplay->Find(Config.FireName)) == "lit";
	}

	float Tribe::FireFuel() const
	{
		return HasFire() ? m_Gameplay->Find(Config.FireName)->Attributes().Current("Fuel") : 0.0f;
	}

	void Tribe::WatchFire()
	{
		const bool burning = FireBurning();
		if (burning == m_WasBurning || !HasFire()) return;
		m_WasBurning = burning;
		if (!m_Members.empty()) Say(m_Members.front(), burning ? "the campfire burns again" : "the campfire has no wood and goes out");
	}

	// What the clan needs now, the only things worth looking for far from what it knows (explore, expeditions): food when it is short of it, what
	// the building sites and the production chains lack, the wood and stone of a campfire still to light, and the seed of a crop once someone can
	// farm and the clan has none (the way to the fields). Not what the stock table would merely like more of: acorns and logs, which nothing of
	// era 1 asks for, took 54% of the clans' time.
	std::map<std::string, int> Tribe::GoalInputs() const
	{
		std::map<std::string, int> out;
		const TechTree* tree = m_Knowledge.Techs();
		if (!tree || !m_Recipes) return out;
		for (const std::string& id : m_Knowledge.Goals())
			if (const TechDef* t = tree->Find(id))
				for (const std::string& rid : t->Recipes)
					if (const Recipe* r = m_Recipes->Find(rid))
						for (const auto& [item, n] : r->Inputs)
							if (Stored(item) < n) out[item] = std::max(out[item], n - Stored(item));
		return out;
	}

	bool Tribe::NeededNow(const std::string& item, bool hungry) const
	{
		if (GoalInputs().count(item)) return true;   // P2: the material of the next step's experiment (the meat of cooking, the hides of tanning)
		if (IsFood(item)) return hungry;
		if (static_cast<int>(m_Econ.Fields.size()) < FieldsWanted() && Stored(item) == 0)
			for (const auto& [id, crop] : Config.Econ.Crops)
				if (crop.Seed == item)
					for (const TribeMember& m : m_Members) if (!m.Dead && m.Body && CanFarm(m)) return true;
		return SiteDemand().count(item) > 0 || m_Plan.Raw.count(item) > 0 || (!HasFire() && !ClanCampfire::Def(m_Buildings) && (item == "wood" || item == "stone"));   // (D116: a campfire building asks for its own)
	}

	std::string Tribe::Burnable(const Inventory& inv) const
	{
		if (!m_Items) return {};
		const std::map<std::string, int> sites = SiteDemand();
		const float hour = Hour();
		const bool night = hour < 7.0f || hour >= 19.0f;
		std::string best, needed;
		int heat = 0, neededHeat = 0;
		for (const ItemSlot& slot : inv.Stacks())
			if (const ItemDef* d = m_Items->Find(slot.Id); d && slot.Count > 0 && IsFuel(*d))
			{
				const int h = d->Fuel > 0 ? d->Fuel : 2;
				const bool wanted = sites.count(slot.Id) > 0 || m_Plan.Raw.count(slot.Id) > 0;
				std::string& pick = wanted ? needed : best;
				int& top = wanted ? neededHeat : heat;
				if (pick.empty() || h > top || (h == top && slot.Id < pick)) { pick = slot.Id; top = h; }
			}
		return !best.empty() ? best : night ? needed : std::string();
	}

	bool Tribe::KnowsNearHome(const TribeMember& m, const std::string& item) const
	{
		auto near = [&](const SpatialMemory& memory)
		{
			for (const auto& [name, e] : memory.All())
				if (const auto d = m_Defs.find(e.Kind); d != m_Defs.end() && (d->second.Item == item || d->second.ExtraItem == item) && e.Amount != 0 && HomeFactor(e.Pos) >= 1.0f) return true;
			return false;
		};
		return near(m.Mind.Memory) || near(m_Clan);
	}

	// The slots of the main store: the economy rules' (logistics.stores.main.slots), at least the kit's StoreCapacity.
	int Tribe::StoreSlots() const { return std::max(Config.Economy.StoreCapacity, Config.Econ.Main().Slots); }

	// 1 on the clan's home ground (within HomeRadius of the camp), falling off beyond it.
	float Tribe::HomeFactor(const glm::vec2& at) const
	{
		const float out = glm::distance(at, Config.Economy.Camp) - Config.Exploration.HomeRadius;
		return out <= 0.0f ? 1.0f : Falloff(out, std::max(1.0f, Config.Exploration.HomeFalloff));
	}

	// Each worker has its own place around the camp, so they do not wait on each other for the same spot.
	glm::vec2 Tribe::CampSpot(const TribeMember& m) const
	{
		if (m.HasSpot) return m.Spot;   // chosen once (a path search) and kept until a trip to it fails
		const float angle = static_cast<float>(IndexOf(m)) * 2.0f * kPi / static_cast<float>(std::max<size_t>(1, m_Members.size())) + static_cast<float>(m.SpotTries) * 0.9f;
		m.Spot = StandingSpot(m, Config.Economy.Camp, angle, 1.8f + 0.6f * static_cast<float>(m.SpotTries % 4));
		m.HasSpot = true;
		return m.Spot;
	}

	// A place around `centre` the body can be sent to: its own angle first, then turning and moving out until one is not a wall (a tree, deep water).
	glm::vec2 Tribe::StandingSpot(const TribeMember& m, const glm::vec2& centre, float angle, float radius, bool path) const
	{
		for (int ring = 0; ring < 4; ++ring)
			for (int k = 0; k < 12; ++k)
			{
				const float a = angle + static_cast<float>(k) * 0.5236f;
				const glm::vec2 p = centre + glm::vec2(std::cos(a), std::sin(a)) * (radius + 1.2f * static_cast<float>(ring));
				if (!m.Body || (path ? m.Body->CanReach(p) : m.Body->CanStandAt(p))) return p;
			}
		return centre + glm::vec2(std::cos(angle), std::sin(angle)) * radius;
	}

	glm::vec2 Tribe::FireSpot(const TribeMember& m) const
	{
		const float angle = static_cast<float>(IndexOf(m)) * 2.0f * kPi / static_cast<float>(std::max<size_t>(1, m_Members.size()));
		return StandingSpot(m, FirePos(), angle, 1.3f, false);
	}

	void Tribe::Say(const TribeMember& m, const std::string& text) { m_Journal.Say(*this, m_Telemetry, m_Time, Config.Simulation.LogLines, m, text); }

	// ------------------------------------------------------------------ T10 K4: the context of the components and the tribe's services (TribeContext.h)
	TribeContext Tribe::Context()
	{
		return { Config, { m_Gameplay, m_Items, m_Buildings, m_Entities, m_Recipes, m_Combat, m_Hostility }, m_Time, m_Members, m_Store, m_Claims, m_Clan, m_Board, m_Knowledge, m_Society, m_Journal,
			m_Logistics, m_Defs, { m_Colony->Orders, m_Colony->Zones, m_Colony->Modules, m_Colony->Stores, m_Colony->Shops, m_Colony->Goals, m_Colony->WorkTable, m_Colony->Research, m_Colony->RouteLog,
			m_Colony->Designations, m_Colony->Choices, m_Colony->Works, m_Colony->Ground, m_Colony->Ensembles, m_Colony->Masonry }, m_Do,
			&m_Do, &m_Do, &m_Do, &m_Do, &m_Do, &m_Do, &m_Do, &m_Do, &m_Do, &m_Do, &m_Do, &m_Do, &m_TrailsPart.State(), m_ReachPart.get(), m_HomesPart.get(), &m_ExplorePart };   // (K11b: the interface of each component, in TribeContext's order; K12a: LogisticsDo; K12b: LearnDo, SeedDo; K13: HouseDo, HomeDo last)
	}
	TribeContext Tribe::Context() const { return const_cast<Tribe&>(*this).Context(); }   // (only for the calls that only read: see Tribe.h)

	glm::vec2 Tribe::Services::Where(const TribeMember& m) const { return m_Tribe.Where(m); }
	size_t Tribe::Services::IndexOf(const TribeMember& m) const { return m_Tribe.IndexOf(m); }
	glm::vec2 Tribe::Services::CampSpot(const TribeMember& m) const { return m_Tribe.CampSpot(m); }
	bool Tribe::Services::Order(TribeMember& m, const std::string& orders) { return m_Tribe.Order(m, orders); }
	bool Tribe::Services::HasFailed(const TribeMember& m) const { return m_Tribe.HasFailed(m); }
	TribePlacedList Tribe::Services::Placements() const { return m_Tribe.Placements(); }
	void Tribe::Services::Say(const TribeMember& m, const std::string& text) { m_Tribe.Say(m, text); }
	int Tribe::Services::InFlight(const std::string& site, const std::string& item) const { return m_Tribe.InFlight(site, item); }
	void Tribe::Services::UpdateGoals() { m_Tribe.UpdateGoals(); }
	glm::vec2 Tribe::Services::SleepSpot(const TribeMember& m) const { return m_Tribe.SleepSpot(m); }
	bool Tribe::Services::IsFood(const std::string& item) const { return m_Tribe.IsFood(item); }
	const TribeMember* Tribe::Services::FindMember(const std::string& name) const { return m_Tribe.FindMember(name); }
	float Tribe::Services::SurvivalFactor(const Job& job) const { return m_Tribe.SurvivalFactor(job); }
	void Tribe::Services::TellClan(const std::string& text) { m_Tribe.TellClan(text); }
	void Tribe::Services::NoteClan(const std::string& text) { m_Tribe.NoteClan(text); }
	bool Tribe::Services::ClanKnows(const Recipe& r) const { return m_Tribe.ClanKnows(r); }
	float Tribe::Services::Hour() const { return m_Tribe.Hour(); }
	Season Tribe::Services::CurrentSeason() const { return m_Tribe.CurrentSeason(); }
	double Tribe::Services::WorldSeconds() const { return m_Tribe.WorldSeconds(); }
	float Tribe::Services::AgendaFactor(const std::string& role, const std::string& kind, float hour, Season season) const { return m_Tribe.AgendaFactor(role, kind, hour, season); }
	float Tribe::Services::MemberWeight(const TribeMember& m, const std::string& kind) const { return m_Tribe.MemberWeight(m, kind); }
	std::string Tribe::Services::SkillFamilyOf(const std::string& kind) const { return m_Tribe.SkillFamilyOf(kind); }
	bool Tribe::Services::HasFire() const { return m_Tribe.HasFire(); }
	std::vector<TribeSettlementSite> Tribe::Services::SettlementSites() const { return m_Tribe.SettlementSites(); }
	void Tribe::Services::EmitEvent(const char* kind, const std::string& who, const std::string& other, const std::string& result, const std::string& text) { m_Tribe.EmitEvent(kind, who, other, result, text); }
	int Tribe::Services::FoodIn(const Inventory& inv) const { return m_Tribe.FoodIn(inv); }
	const TribeHousehold* Tribe::Services::HouseholdOf(const std::string& member) const { return m_Tribe.HouseholdOf(member); }
	const Inventory* Tribe::Services::Pantry(const std::string& household) const { return m_Tribe.Pantry(household); }
	bool Tribe::Services::ModuleUseSpot(const std::string& site, glm::vec2& at) const { return m_Tribe.m_Colony->Modules.UseSpot(m_Tribe.Context(), site, at); }
	bool Tribe::Services::ModuleWorkOpenFor(const std::string& house, const std::string& kind, const TribeMember* asking) const { return m_Tribe.Modules().WorkOpenFor(m_Tribe.Context(), house, kind, asking); }
	bool Tribe::Services::HomeDines(const std::string& home) const { return HomeMeals::Dines(m_Tribe.Context(), home); }
	bool Tribe::Services::TechKnows(const std::string& verb) const { return TechVerbs::Knows(m_Tribe, verb); }
	std::string Tribe::Services::TechWhyNot(const std::string& kind, const std::string& what) const { return TechVerbs::WhyNot(m_Tribe, kind, what); }
	std::string Tribe::Services::TransplantHeld(const std::string& node, const glm::vec2& at) const { return Transplant::Held(m_Tribe, node, at); }
	std::string Tribe::Services::TransplantWhyNot(const TribeMember& m, const std::string& node, const glm::vec2& to) const { return Transplant::WhyNot(m_Tribe, m, node, to); }
	std::string Tribe::Services::TransplantPrepare(const TribeMember& m, const std::string& text, ColonyMandate& d) const { return Transplant::Prepare(m_Tribe, m, text, d); }
	int Tribe::Services::TransplantStep(TribeMember& m, ColonyMandate& d, std::string& why) { return static_cast<int>(Transplant::Step(m_Tribe, m, d, why)); }
	void Tribe::Services::TransplantAbandon(TribeMember& m, const ColonyMandate& d) { Transplant::Abandon(m_Tribe, m, d); }
	void Tribe::Services::Decide(TribeMember& m) { m_Tribe.Decide(m); }
	bool Tribe::Services::Execute(TribeMember& m, const UtilityOption& option) { return m_Tribe.Execute(m, option); }
	void Tribe::Services::Finish(TribeMember& m) { m_Tribe.Finish(m); }
	TribeMember* Tribe::Services::MemberNamed(const std::string& name) { return m_Tribe.MemberNamed(name); }
	bool Tribe::Services::IsBusy(const TribeMember& m) const { return m_Tribe.IsBusy(m); }
	std::string Tribe::Services::WhyFailed(const TribeMember& m) const { return m_Tribe.WhyFailed(m); }
	int Tribe::Services::ExecuteSettlement(TribeMember& m, const UtilityOption& o) { return m_Tribe.ExecuteSettlement(m, o); }
	bool Tribe::Services::SiteWorkable(const std::string& site) const { return m_Tribe.SiteWorkable(site); }
	void Tribe::Services::SettlementOptions(TribeMember& m, std::vector<UtilityOption>& opts) const { m_Tribe.SettlementOptions(m, opts); }
	bool Tribe::Services::ExecuteSocial(TribeMember& m, const UtilityOption& option) { return m_Tribe.ExecuteSocial(m, option); }
	std::string Tribe::Services::DepositPlace(const TribeMember& m, glm::vec2& where) const { return m_Tribe.DepositPlace(m, where); }
	float Tribe::Services::Mood(const std::string& member) const { return m_Tribe.Mood(member); }
	void Tribe::Services::TrailNote(const std::string& text) { m_Tribe.TrailNote(text); }
	std::map<std::string, int> Tribe::Services::SiteDemand() const { return m_Tribe.SiteDemand(); }
	float Tribe::Services::StockWanted(const std::string& item) const { return m_Tribe.StockWanted(item); }
	void Tribe::Services::Practise(TribeMember& m, const std::string& activity, const std::string& key, float units) { m_Tribe.Practise(m, activity, key, units); }
	void Tribe::Services::Tell(const std::vector<KnowledgeEvent>& events) { m_Tribe.Tell(events); }
	void Tribe::Services::ShareAtlas(TribeMember& m) { m_Tribe.ShareAtlas(m); }
	int Tribe::Services::StoreCap(const std::string& item) const { return m_Tribe.StoreCap(item); }
	bool Tribe::Services::KnowsNodeOf(const std::string& item, bool clanOnly) const { return m_Tribe.KnowsNodeOf(item, clanOnly); }
	bool Tribe::Services::CanGatherItem(const TribeMember& m, const std::string& item) const { return m_Tribe.CanGatherItem(m, item); }
	bool Tribe::Services::NeededNow(const std::string& item, bool hungry) const { return m_Tribe.NeededNow(item, hungry); }
	float Tribe::Services::FoodShortage() const { return m_Tribe.FoodShortage(); }
	std::string Tribe::Services::FirstFood(const Inventory& inv) const { return m_Tribe.FirstFood(inv); }
	void Tribe::Services::PostJobs() { m_Tribe.PostJobs(); }
	void Tribe::Services::Share(TribeMember& m) { m_Tribe.Share(m); }
	bool Tribe::Services::MoveCamp(const glm::vec2& to, const std::string& why) { return m_Tribe.MoveCamp(to, why); }
	const std::string& Tribe::Services::ClanName() const { return m_Tribe.ClanName(); }
	float Tribe::Services::Defense() const { return m_Tribe.Defense(); }
	void Tribe::Services::ClanEvent(const std::string& event) { m_Tribe.ClanEvent(event); }
	// K11 (ClanWork)
	void Tribe::Services::PlanEconomy() { m_Tribe.PlanEconomy(); }
	void Tribe::Services::PostSettlementJobs() { m_Tribe.PostSettlementJobs(); }
	void Tribe::Services::PostEconomyJobs() { m_Tribe.PostEconomyJobs(); }
	void Tribe::Services::PostExpedition() { m_Tribe.PostExpedition(); }
	void Tribe::Services::PostConflictJobs() { m_Tribe.PostConflictJobs(); }
	void Tribe::Services::PostStockGoals() { m_Tribe.m_Colony->Goals.Post(m_Tribe); }
	void Tribe::Services::PostBushes() { BushKeeper::Post(m_Tribe); }   // (UNI-2: the trees of the world made nodes before it, Felling::Supply in ClanWork::PostJobs)
	// UNI-2: B's slots, out of the tribe (the soil: ClanLogistics; the works and the ground host: the colony's)
	void Tribe::SetSoil(std::function<float(float, float)> fertility) { m_Logistics.SetSoil(std::move(fertility)); }
	const std::function<float(float, float)>& Tribe::Soil() const { return m_Logistics.Soil(); }
	Earthworks& Tribe::Works() { return m_Colony->Works; }
	const Earthworks& Tribe::Works() const { return m_Colony->Works; }
	void Tribe::SetGroundHost(GroundHost host) { m_Colony->Ground = std::move(host); }
	const GroundHost& Tribe::GroundChanges() const { return m_Colony->Ground; }
	int Tribe::SupplyTrees() { TribeContext ctx = Context(); return Felling::Supply(ctx, m_Logistics.FellNext()); }   // (UNI-2: its clock is ClanLogistics')
	void Tribe::Services::WithdrawUnknown(JobBoard& board) { TechVerbs::Withdraw(m_Tribe, board); }
	float Tribe::Services::StockFor(const std::string& item, size_t members) const { return m_Tribe.StockFor(item, members); }
	bool Tribe::Services::FoodCeilingReached() const { return FoodCeiling::Reached(m_Tribe); }
	float Tribe::Services::FoodUnitsFor(const std::string& item, float days, float mouths) const { return FoodStock::UnitsFor(m_Tribe, item, days, mouths); }
	float Tribe::Services::StoreKeep() const { return m_Tribe.StoreKeep(); }
	int Tribe::Services::Stored(const std::string& item) const { return m_Tribe.Stored(item); }
	bool Tribe::Services::ToolsReady() const { return m_Tribe.ToolsReady(); }
	float Tribe::Services::FireFuel() const { return m_Tribe.FireFuel(); }
	bool Tribe::Services::FireBurning() const { return m_Tribe.FireBurning(); }
	float Tribe::Services::FoodDays() const { return m_Tribe.FoodDays(); }
	std::string Tribe::Services::CraftStation(const std::string& recipe) const { return m_Tribe.CraftStation(recipe); }
	float Tribe::Services::RoleWeight(const std::string& role, const std::string& kind) const { return m_Tribe.RoleWeight(role, kind); }
	// K12a (ClanLogistics)
	int Tribe::Services::CarryLimit(const TribeMember& m) const { return m_Tribe.CarryLimit(m); }
	float Tribe::Services::TechModifier(const std::string& key) const { return TechModifiers::Of(m_Tribe, key); }
	bool Tribe::Services::StationAt(const std::string& station, glm::vec2* where) const { return m_Tribe.StationAt(station, where); }   // K12a-2 (the job pipeline)
	// K12b (ClanStores, HomeMeals, UseLearning, WildSeeds)
	bool Tribe::Services::StationAvailable(const std::string& station) const { return m_Tribe.StationAvailable(station); }
	bool Tribe::Services::ClanKnowsBuilding(const BuildingDef& def) const { return m_Tribe.ClanKnowsBuilding(def); }
	SitePlacement Tribe::Services::SitePlacementFor(const BuildingDef& def) const { return m_Tribe.SitePlacementFor(def); }
	float Tribe::Services::VillageReach() const { return m_Tribe.VillageReach(); }
	void Tribe::Services::VillageLayoutOf(LayoutFrame& out) const { out = m_Tribe.VillageFrame(); }
	std::string Tribe::Services::StartSite(const std::string& building, const glm::vec2& at, std::string* name, float yawDegrees, const std::string& over) { return m_Tribe.StartSite(building, at, name, yawDegrees, over); }
	void Tribe::Services::ForgetPlacements() { m_Tribe.ForgetPlacements(); }
	const std::vector<TribeHousehold>& Tribe::Services::Households() const { return m_Tribe.Households(); }
	bool Tribe::Services::StationAt(const std::string& station) const { return m_Tribe.StationAt(station); }
	int Tribe::Services::Beds() const { return m_Tribe.Beds(); }
	bool Tribe::Services::TelemetryOn() const { return static_cast<bool>(m_Tribe.m_Telemetry); }
	bool Tribe::Services::CanFarm(const TribeMember& m) const { return m_Tribe.CanFarm(m); }
	const std::map<std::string, std::pair<int, double>>& Tribe::Services::Searches() const { return m_Tribe.m_Perception.Searches(); }
	// T10 K13: what HouseModules (IHouseServices) and Households (IHouseholdServices) ask
	bool Tribe::Services::CanBuild(const std::string& building) const { return m_Tribe.CanBuild(building); }
	std::string Tribe::Services::CancelSite(const std::string& site, std::map<std::string, int>* returned) { return m_Tribe.CancelSite(site, returned); }
	const std::function<float(float, float)>& Tribe::Services::GroundHeight() const { return m_Tribe.m_Ground; }
	void Tribe::Services::ReadPlacementsAgain() { m_Tribe.m_PlacedAt = -1.0; m_Tribe.ForgetPlacements(); }
	const std::vector<TribeSight>& Tribe::Services::Sights() const { return m_Tribe.m_Perception.Sights(); }
	void Tribe::Services::OutsideGround(std::vector<GroundRect>& out) const { if (m_Tribe.m_Outside.Ground) m_Tribe.m_Outside.Ground(m_Tribe, out); }
	bool Tribe::Services::PlayerClan() const { return m_Tribe.PlayerClan(); }
	glm::vec2 Tribe::Services::FirePos() const { return m_Tribe.FirePos(); }
	const std::vector<TribeSight>& Tribe::Services::SightsNow()
	{
		if (m_Tribe.m_Perception.Sights().empty()) m_Tribe.m_Perception.Refresh(m_Tribe.Context(), m_Tribe.m_PosCache, m_Tribe.m_CacheEntities);   // T10 K7: the senses (GB/Game/ClanPerception.h)
		return m_Tribe.m_Perception.Sights();
	}
	// K12b-2 (FarmZones, Workshops)
	const ProductionPlan& Tribe::Services::Plan() const { return m_Tribe.Plan(); }
	bool Tribe::Services::ClanKnowsTech(const std::string& tech) const { return m_Tribe.ClanKnowsTech(tech); }
	Field& Tribe::Services::MarkField(const glm::vec2& origin, int plots) { return m_Tribe.MarkField(origin, plots); }
	Stockpile* Tribe::Services::AddStockpile(const std::string& name, const glm::vec2& pos, const std::string& kind) { return m_Tribe.AddStockpile(name, pos, kind); }
	std::vector<GroundRect> Tribe::Services::TakenGround() const { return GB::TakenGround(m_Tribe); }
	std::optional<glm::vec2> Tribe::Services::FieldOriginFor(const glm::vec2& wanted, int plots) const { return GB::FieldOriginFor(m_Tribe, wanted, plots); }
	void Tribe::Services::ForgetPosition(const std::string& node) { m_Tribe.m_PosCache.erase(node); }
	const SceneryHost& Tribe::Services::Scenery() const { return m_Tribe.Scenery(); }
	std::string Tribe::Services::FoodToEat(const Inventory& inv) const { return m_Tribe.FoodToEat(inv); }
	bool Tribe::Services::IsProfession(const TribeMember& m, const std::string& family) const { return m_Tribe.IsProfession(m, family); }
	void Tribe::Services::Witnessed(const TribeMember& m, const std::string& recipe, const std::string& node) { m_Tribe.Witnessed(m, recipe, node); }
	bool Tribe::Services::SetGoal(const std::string& what, int n, std::string& why)
	{
		const StockGoals::Reply g = m_Tribe.Goals().Set(m_Tribe, what, n);
		if (!g.Ok) why = g.Text;
		return g.Ok;
	}
	int Tribe::Services::GoalHave(const std::string& what) const { return StockGoals::Have(m_Tribe, what); }

	// T10 K7: the senses are in GB/Game/ClanPerception.h; these two keep their callers (the editor's map, and the jobs that end at the camp)
	std::vector<Tribe::ProductivityCell> Tribe::ProductivityMap(const std::string& item, float cell, float radius, float reach) const { return m_Perception.ProductivityMap(Context(), item, cell, radius, reach); }
	void Tribe::Share(TribeMember& m) { TribeContext ctx = Context(); m_Perception.Share(ctx, m); }

	void Tribe::Shout(const std::string& who, const glm::vec2& pos, float radius)
	{
		m_Perception.Sounds().Emit("scream", who, "", pos, radius, m_Time);
	}

	std::map<std::string, float> Tribe::NeedLevels(const TribeMember& m) const
	{
		std::map<std::string, float> out;
		const AbilitySystemComponent* asc = m_Gameplay ? m_Gameplay->Find(m.Name) : nullptr;
		if (!asc) return out;
		for (const char* n : { NeedName::Hunger, NeedName::Thirst, NeedName::Rest, NeedName::Warmth, NeedName::Safety, NeedName::Company, NeedName::Health, NeedName::Vigor })
			if (asc->Attributes().Has(n)) out[n] = asc->Attribute(n);
		for (const NeedDef& n : Config.DataNeeds.Needs)   // V5: and those of the packs (by their id)
			if (DataNeedActive(n)) out[n.Id] = DataNeedLevel(m, n);
		return out;
	}

	std::string Tribe::Because(const TribeMember& m) const
	{
		const AgentMind& mind = m.Mind;
		if (m.Dead) return "dead (" + m.Cause + ")";
		if (mind.Chosen < 0 || static_cast<size_t>(mind.Chosen) >= mind.Options.size()) return "no decision yet";
		const UtilityOption& o = mind.Options[static_cast<size_t>(mind.Chosen)];
		char score[32];
		std::snprintf(score, sizeof score, "%.2f", static_cast<double>(o.Score));
		std::string s = o.Kind + (o.Target.empty() ? "" : " " + o.Target) + " (score " + score + ")";
		if (!o.Note.empty()) s += ": " + o.Note;
		return s;
	}

	// ------------------------------------------------------------------ full or abstract
	bool Tribe::IsBusy(const TribeMember& m) const { return m.Abstract ? m.Agent.Busy() : m.Body->Busy(); }
	bool Tribe::HasFailed(const TribeMember& m) const { return m.Abstract ? m.Agent.Failed() : m.Body->Failed(); }
	std::string Tribe::WhyFailed(const TribeMember& m) const { return m.Abstract ? m.Agent.Error() : m.Body->Error(); }
	glm::vec2 Tribe::Where(const TribeMember& m) const { return m.Abstract ? m.Agent.Position() : m.Body->Position(); }

	bool Tribe::Run(TribeMember& m, const std::string& orders, std::string& error)
	{
		return m.Abstract ? m.Agent.Do(orders, error) : m.Body->Do(orders, error);
	}

	// Full -> abstract: the agent takes over where the body stands, with the same orders; abstract -> full: the body is put where the agent is and
	// given the orders again (from the start of the current job). The decision is the same either way; only who walks is different.
	void Tribe::SetDetail(TribeMember& m, bool full)
	{
		if (m.Abstract == !full) return;
		AbilitySystemComponent* asc = m_Gameplay->Find(m.Name);
		std::string error;
		if (!full)
		{
			m.Agent.Place(m.Body->Position());
			m.Body->SetSuspended(true);
			if (asc) { m_Runtimes[m.Name] = asc->Runtime(); asc->SetRuntime(nullptr); asc->CancelAll(); }
			m.Abstract = true;
			if (!m.Mind.Orders.empty() && !m.Job.empty() && m.Job != "dead") m.Agent.Do(m.Mind.Orders, error);
		}
		else
		{
			glm::vec2 at = m.Agent.Position();
			if (!m.Body->CanStandAt(at)) at = m.Agent.SafePosition();   // (between two waypoints of a route it always can; this is for a world that changed under it)
			m.Abstract = false;
			if (asc) { asc->CancelAll(); if (const auto r = m_Runtimes.find(m.Name); r != m_Runtimes.end()) asc->SetRuntime(r->second); }
			m.Body->Teleport(at);
			m.Body->SetSuspended(false);
			if (!m.Mind.Orders.empty() && !m.Job.empty() && m.Job != "dead" && !m.Body->Do(m.Mind.Orders, error)) m.Job.clear();
		}
	}

	// Moves the abstract members: each walks its orders with the speed its vigor allows.
	void Tribe::StepAbstract(float dt)
	{
		for (TribeMember& m : m_Members)
		{
			if (!m.Abstract || m.Dead) continue;
			AbilitySystemComponent* asc = m_Gameplay->Find(m.Name);
			const float vigor = asc && asc->Attributes().Has(NeedName::Vigor) ? asc->Attribute(NeedName::Vigor) : 1.0f;
			if (asc) ResourceSystem::SyncTools(*asc, m.Body->Bag(), *m_Items);
			ITribeBody* body = m.Body;
			m.Agent.Update(dt, asc, *m_Gameplay, [this](const std::string& entity, glm::vec2& pos)
			{
				// The cache holds what the senses list (nodes, wells); the campfire an abstract member goes to Stoke is not among them, so anything else is
				// looked up in the scene (found by the H20 sweep: abstract members failed "stoke Campfire" over and over, "the target is gone").
				auto it = m_PosCache.find(entity);
				if (it == m_PosCache.end())
				{
					const EntityId id = m_Entities->FindByName(entity);
					if (id == NullEntity) return false;
					const glm::vec4 p = m_Entities->WorldMatrix(id)[3];
					it = m_PosCache.emplace(entity, glm::vec2(p.x, p.z)).first;
				}
				pos = it->second;
				return true;
			}, 3.0f * std::max(0.3f, vigor) * TrailPace(m.Agent.Position()), [body](const glm::vec2& from, const glm::vec2& to, float reach, std::vector<glm::vec2>& points)   // (T5c: faster on a trail)
			{
				return body->Route(from, to, reach, points);   // the way the body itself would go (its grid and its profile): round the lake, not through it
			}, [body]() { return body->MayPlan(); });   // H16: its search waits its turn in the grid's plan budget, as an actor's does
		}
	}

	bool Tribe::RemoveMember(const std::string& name)
	{
		for (size_t i = 0; i < m_Members.size(); ++i)
		{
			if (m_Members[i].Name != name) continue;
			if (m_Members[i].Abstract) SetDetail(m_Members[i], true);
			m_Claims.ReleaseBy(name);
			m_Board.Release(name);
			{ TribeContext ctx = Context(); m_Colony->Orders.Drop(ctx, m_Members[i]); }   // T268 (T333: a cutting carried goes back in the ground)
			m_Members.erase(m_Members.begin() + static_cast<std::ptrdiff_t>(i));
			m_Knowledge.Leave(name);
			m_Society.Leave(name);
			m_Conflict.Members.erase(name);
			if (m_Combat) m_Combat->Leave(name);
			SocialLeft(name);   // (out of the circle of a rite in course)
			if (m_Cursor > i) --m_Cursor;

			return true;
		}
		return false;
	}

	// The agenda of the day (data: TribeAgenda, and a role's own part of it): the night is for sleeping, the dusk for coming home, being together and keeping
	// warm, and the work is for the day. Dusk and night come earlier in autumn and winter, and a role with a NightShift lives its whole day that many hours
	// later. Needs outweigh it (an agenda factor only scales an option; the default agenda does not touch eating and drinking).
	float Tribe::AgendaFactor(const std::string& roleName, const std::string& kind, float hour, Season season) const
	{
		const auto role = roleName.empty() ? Config.Roles.end() : Config.Roles.find(roleName);
		const TribeRole* r = role != Config.Roles.end() ? &role->second : nullptr;
		const float f = ScheduleFactor(Day(), Config.Agenda.Factors, r ? &r->Agenda : nullptr, r ? r->NightShift : 0.0f, kind, hour, season);
		return f < 1.0f && PartOfDay(Day(), hour, season, r ? r->NightShift : 0.0f) == DayPart::Night ? TechModifiers::AtNight(*this, f) : f;   // T331: a lamp
	}

	// What the camp uses up: thatch and rope (fibre) and the berries that spoil. Without sinks the stores fill and everyone rests for good.
	void Tribe::Upkeep(float dt)
	{
		int alive = 0;
		for (const TribeMember& m : m_Members) if (!m.Dead) ++alive;
		m_UpkeepTimer += dt;
		if (m_UpkeepTimer >= Config.Economy.UpkeepSeconds)
		{
			m_UpkeepTimer -= Config.Economy.UpkeepSeconds;
			m_Store.Remove("fiber", std::min(alive, std::max(0, m_Store.Count("fiber") - 12)));   // only the surplus: the tools still need their share
		}
		// (the berries that spoiled here every SpoilSeconds now go off by their shelf life: StepEconomy, E6)
	}

	// ------------------------------------------------------------------ the needs
	void Tribe::StepNeeds(TribeMember& m, float dt)
	{
		AbilitySystemComponent* asc = m_Gameplay->Find(m.Name);
		if (!asc || m.Dead || !m.Body) return;
		const glm::vec2 pos = Where(m);
		NeedContext ctx;
		ctx.Time = CurrentSeason();
		ctx.Hour = Hour();
		ctx.Sleeping = m.Job == "sleep";
		ctx.NearFire = FireBurning() && glm::distance(pos, FirePos()) < Config.Community.NearFireRadius;
		ctx.Sheltered = glm::distance(pos, Config.Economy.Camp) < Config.Community.NearCampRadius;
		for (const TribeMember& o : m_Members)
			if (&o != &m && !o.Dead && o.Body && glm::distance(pos, Where(o)) < Config.Community.CompanyRadius) ctx.WithOthers = true;
		if (m.Player) GuardPlayer(m, *asc);   // H15: unless the rules make it mortal, hunger and cold weaken a player and then knock it down, not kill it
		NeedsConfig needs = Config.Needs; needs.StarveDamage = Config.Society.Life.StarveDamage;   // W5: how fast hunger kills is data (society.life)
		UpdateNeeds(*asc, needs, ctx, dt);
		ShelterNeeds(m, dt);   // asleep under a roof (H8): more rest and warmth
		StepDataNeeds(m, *asc, dt);   // V5: the needs of the content packs (TribeNeeds.cpp)
		m.Hungry = asc->Attribute(NeedName::Hunger) < Config.Needs.HungryBelow;   // D112
		if (IsDead(*asc)) Die(m);
	}

	void Tribe::Die(TribeMember& m, const std::string& cause)
	{
		const std::vector<std::string>& mortal = Config.Player.MortalCauses;   // V3: some causes end a player's life whatever (old age, wounds)
		if (m.Player && !Config.Player.Mortal && std::find(mortal.begin(), mortal.end(), cause) == mortal.end()) { KnockOut(m, cause); return; }   // H15: a player falls and wakes at the camp (TribePlayer.cpp)
		const AbilitySystemComponent* asc = m_Gameplay->Find(m.Name);
		m.Dead = true;
		m.Cause = !cause.empty() ? cause : asc ? CauseOfDeath(*asc) : "Unknown";
		m_Claims.ReleaseBy(m.Name);
		m_Board.Release(m.Name);
		{ TribeContext ctx = Context(); m_Colony->Orders.Drop(ctx, m); }   // T268 (T333: a cutting carried goes back in the ground)
		m.Job = "dead";
		m.Detail.clear();
		std::string error;
		Run(m, "wait 1000000", error);
		Say(m, "dies of " + m.Cause);
		if (m_Telemetry) EmitEvent("death", m.Name, std::string(), m.Cause, "dies of " + m.Cause);   // (the killer, if any, is the "is killed by" line the fight says)
		SocialDied(m);   // social life: grief, the clan's mood and a funeral (TribeSocial.cpp)
		SocietyEvents(m_Society.Died(Config.Society, m.Name, m.Cause));   // its partner is free and the clan mourns (H9, H10)
	}

	// ------------------------------------------------------------------ the loop
	int Tribe::ThinksNeeded(float dt) const
	{
		const size_t n = m_Members.size();
		return n == 0 ? 0 : static_cast<int>(std::ceil(static_cast<float>(n) * dt / std::max(Config.Simulation.DecisionSeconds, 0.01f))) + 1;
	}

	void Tribe::Update(float dt)
	{
		if (!m_Entities || !m_Gameplay || !m_Items || !m_Recipes) return;
		// H16: the wall time of the whole update and the turns given, for the perf line and the scale tests (never read by the simulation)
		struct Timer
		{
			Tribe& T;
			std::chrono::steady_clock::time_point Start = std::chrono::steady_clock::now();
			~Timer()
			{
				T.m_Cost.Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Start).count();
				T.m_CostTotalMs += T.m_Cost.Ms;
				T.m_CostPeakMs = std::max(T.m_CostPeakMs, T.m_Cost.Ms);
				++T.m_CostTicks;
			}
		} timer{ *this };
		// (what Placements() says is kept for this Update only: the buildings' systems may have moved on since the last one)
		struct Updating
		{
			Tribe& T;
			explicit Updating(Tribe& t) : T(t) { T.ForgetPlacements(); T.m_Updating = true; }
			~Updating() { T.m_Updating = false; T.ForgetPlacements(); }
		} updating{ *this };
		if (m_Store.BaseSlots() < StoreSlots())   // (the rules came after the store was made: it grows to their size, keeping what it holds)
		{
			Inventory grown(StoreSlots(), 0.0f);
			grown.SetStacks(m_Store.Stacks());
			m_Store = std::move(grown);
		}
		m_Cost.Thinks = m_Cost.Budget = m_Cost.Due = 0;
		m_Cost.ThinkMs = 0.0;
		m_Time += static_cast<double>(dt);
		if (m_Journal.Record().Due(m_Time)) RecordRow();
		if (m_Telemetry.Due(m_Time)) EmitTelemetry();
		// (H16: the milliseconds of each part, for `stats ai` and the scale tests; laps of the wall clock, never read by the simulation)
		auto mark = std::chrono::steady_clock::now();
		auto lap = [&mark](double& into)
		{
			const auto now = std::chrono::steady_clock::now();
			into = std::chrono::duration<double, std::milli>(now - mark).count();
			mark = now;
		};
		WatchFire();
		Upkeep(dt);
		StepEconomy(dt);   // H18: spoilage and the fields (TribeEconomy.cpp)
		PlanSettlement(dt);   // what to build next (H8; nothing without buildings)
		m_ReachPart->Now(Context());   // O5: the work reach of now (GB/Game/WorkReach.h: its telemetry hears when it changes)
		{ TribeContext ctx = Context(); m_Colony->Modules.Step(ctx); }   // TALLERES 10 (prototype): the yards' modules and fences (HouseModules.h; nothing with no module)
		{ TribeContext ctx = Context(); m_Perception.KnowHome(ctx, dt, m_PosCache, m_CacheEntities); }   // the nodes round the camp are on the clan's map (T10 K7: GB/Game/ClanPerception.h)
		lap(m_Cost.EconomyMs);
		m_NeedTimer += dt;
		if (m_NeedTimer >= Config.Simulation.NeedSeconds)
		{
			const float step = m_NeedTimer;
			m_NeedTimer = 0.0f;
			for (TribeMember& m : m_Members)
			{
				StepNeeds(m, step);
				if (!m.Dead) DecaySkills(m.Skills, Config.Work.Skills, step, Config.Needs.DaySeconds);   // what it does not practise it slowly forgets
			}
		}
		StepSociety(dt);   // H9 + H10: the days of the society (ages, deaths, pairs, births, culture) and the bonds made at the camp
		StepPlayers(dt);   // H15: the days of the players' standing and the wants of their proposals (TribePlayer.cpp)
		// H7: the clan posts what it needs on the job board, and now and then reviews who does which trade
		{ TribeContext ctx = Context(); m_WorkPart.Step(ctx, dt, m_Plan, Bias); }   // (Jobs.Every: PostJobs; Roles.Review: ReviewRoles; T10 K11: ClanWork::Step)
		lap(m_Cost.SocietyMs);
		StepExploration(dt);   // H12: what the members have in view, the expedition and the home (TribeExplore.cpp)
		lap(m_Cost.ExploreMs);
		StepConflict(dt);   // H14: the members in the fights, what happened in them, the animals near and the raid (TribeConflict.cpp)
		StepSocial(dt);   // social life: omens, seasonal and recurring rites, the rite in course, traps (TribeSocial.cpp)
		lap(m_Cost.ConflictMs);
		StepAbstract(dt);
		StepTrails(dt);   // T5c: the walks wear the trails, they fade, the clan marks a stretch to pave (Trails.cpp)
		if (!m_Extensions.empty()) { TribeContext ctx = Context(); for (const auto& e : m_Extensions) e->Step(ctx, dt); }   // T10 K5 (GB/Game/TribeExtension.h)
		lap(m_Cost.AbstractMs);
		if (m_Knowledge.Tick(dt)) { TribeContext ctx = Context(); TechTiers::Raise(ctx); Tell(m_Knowledge.Lesson(KnowledgeView(true))); }   // a lesson at the camp, and what the clan forgets (H11); T323: the steps its goals open
		m_LodTimer += dt;
		if (m_LodTimer >= Config.Simulation.LodUpdateSeconds)   // the level of detail follows the viewer
		{
			m_LodTimer = 0.0f;
			for (TribeMember& m : m_Members)
			{
				if (m.Dead || !m.Body || m.Player) continue;   // (a player is always its full body: H15)
				if (m_HasViewer && Config.Performance.DetailRadius > 0.0f)
				{
					const float d = glm::distance(m_Viewer, Where(m));
					if (!m.Abstract && d > Config.Performance.DetailRadius) SetDetail(m, false);
					else if (m.Abstract && d < Config.Performance.DetailRadius - Config.Performance.DetailMargin) SetDetail(m, true);
				}
				else if (m.Abstract) SetDetail(m, true);
			}
		}

		// a talk that does not end is let go (its walk never got there: a member stood 900 s "teaching" on one spot and starved, with food in the store)
		for (TribeMember& m : m_Members)
		{
			if (m.Dead || !m.Body || m.Player) continue;
			const std::string seen = m.Job + "|" + m.Detail;
			if (seen != m.Watched) { m.Watched = seen; m.WatchedSince = m_Time; continue; }
			// (and a walk to look at a node: at the edge of the viewer's detail radius the full body and the abstract agent went opposite ways, each
			// switch gave the orders again from the start, and a member walked to and fro for 1100 s until it died of thirst: GB.exe seed 77, Tea)
			const double overdue = m.Job == "talk" ? 120.0 : m.Job == "approach" ? 300.0 : 0.0;
			if (overdue > 0.0 && m_Time - m.WatchedSince > overdue)
			{
				const bool talk = m.Job == "talk";
				if (!talk) m_Claims.Release(m.Detail);   // (the node it went to look at)
				m.Job.clear();
				m.Detail.clear();
				std::string error;
				if (Run(m, "wait 0.2", error)) m.Mind.Orders = "wait 0.2";
				Say(m, talk ? "leaves off talking: it has gone on too long" : "gives up the walk: it has gone on too long");
				m.Watched.clear();
			}
		}

		const auto thinkStart = std::chrono::steady_clock::now();
		// Each member has its own turn every DecisionSeconds; the turns of one call are limited, so with many members the work is spread over frames.
		const size_t n = m_Members.size();
		if (n == 0) return;
		// (with a budget given from outside, ClanWorld shares one among all its clans: H16)
		int budget = m_ThinkBudget >= 0 ? m_ThinkBudget : std::max(Config.Simulation.ThinkPerFrame, ThinksNeeded(dt));
		m_Cost.Budget = budget;
		bool refreshed = false;
		size_t last = m_Cursor % n;
		// its turn, or its orders just ended (a player's orders are its own: H15)
		auto due = [this](const TribeMember& m) { return !m.Dead && m.Body && (m_Time >= m.Mind.NextThink || (!m.Player && !m.Job.empty() && !IsBusy(m))); };
		TribeContext ctx = Context();   // T10 K7: one for the whole loop (the senses of each turn and the orders); the same at any point of Update
		// H16 + H15: the player's member never waits for the budget (it does not use a turn of it, nor move the cursor of the others)
		for (size_t k = 0; k < n; ++k)
		{
			const size_t i = (m_Cursor + k) % n;
			TribeMember& m = m_Members[i];
			if (!due(m)) continue;
			if (!m.Player && budget <= 0) { ++m_Cost.Due; continue; }   // (only counted: it gets one of the first turns of the next frame)
			if (!refreshed && m_Time - m_Perception.SightsTime() >= static_cast<double>(Config.Simulation.PerceptionSeconds) * 0.9)
			{
				m_Perception.Refresh(ctx, m_PosCache, m_CacheEntities);
			}
			if (!refreshed) { m_Perception.Sounds().Prune(m_Time); refreshed = true; }
			if (!m.Player) { --budget; last = (i + 1) % n; }

			const glm::vec2 before = m.Mind.HasLast ? m.Mind.LastPos : Where(m);
			m_Perception.Look(ctx, m);
			const glm::vec2 pos = Where(m);
			if (glm::distance(pos, before) > 0.2f) m_Perception.Sounds().Emit("steps", m.Name, "", pos, 8.0f, m_Time);   // the noises of the work
			if (m.Job == "gather")
				if (const MemoryEntry* node = m.Mind.Memory.Find(m.Detail); node && node->Kind == "tree" && glm::distance(pos, node->Pos) < 3.5f)
					m_Perception.Sounds().Emit("chop", m.Name, node->Name, node->Pos, 28.0f, m_Time);
			m_Perception.Listen(ctx, m);
			if (m.Player) StepPlayer(m);   // H15: a person decides for it (fights too); the clan only hears of it
			else if (ConflictTurn(m)) { m_Colony->Orders.Threat(ctx, m); m.Mind.NextThink = m_Time + static_cast<double>(Config.Simulation.DecisionSeconds) * 0.5; continue; }   // H14: a threat, a fight, a flight or a raid steers it
			else if (m_Colony->Orders.Turn(ctx, m)) {}   // T268: a direct order drives it, or is cut by a need (ColonyOrders.h)
			else if (!IsBusy(m))
			{
				if (!m.Job.empty()) Finish(m);
				if (m.Job.empty()) Decide(m);
			}
			m.Mind.NextThink = m_Time + static_cast<double>(IsBusy(m) ? Config.Simulation.BusyThinkSeconds * (m.Abstract ? 4.0f : 1.0f) : m.Job == "rest" ? Config.Simulation.IdleThinkSeconds : Config.Simulation.DecisionSeconds);
		}
		m_Cost.Thinks = m_Cost.Budget - budget;
		m_Cost.ThinkMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - thinkStart).count();
		m_Cursor = last;
		m_Colony->Stores.Reconcile(*this);   // T255: after this frame's takes, the store buildings' ledger follows the store again (GB/Game/ClanStores.h)
	}

	// Every worker has the tool of its trade: the campfire must not eat the stone a pickaxe still needs.
	bool Tribe::ToolsReady() const
	{
		for (const TribeMember& w : m_Members)
		{
			std::string tool, tag;
			ToolFor(Config.Roles, w.Role, tool, tag);
			if (!tag.empty() && !w.Dead && w.Body && !w.Player && w.Body->Bag().CountTagged(*m_Items, tag) == 0) return false;   // (a player's tool is its own business: H15)
		}
		return true;
	}

	bool Tribe::CanCraftTool(const TribeMember& m) const
	{
		std::string tool, tag;
		ToolFor(Config.Roles, m.Role, tool, tag);
		return !tool.empty() && m_Knowledge.CanMake(m.Name, tool) && m_Recipes->WhyNot(*m_Items, m_Store, tool, CraftStation(tool)).empty();   // (H8: at the station there is)
	}

	// ------------------------------------------------------------------ knowledge (H11): the logic is in GB/Game/Knowledge; these are the hooks
	std::vector<KnowledgeAgent> Tribe::KnowledgeView(bool lesson) const
	{
		std::vector<KnowledgeAgent> out;
		out.reserve(m_Members.size());
		for (const TribeMember& m : m_Members)
		{
			KnowledgeAgent a;
			a.Name = m.Name;
			a.Alive = !m.Dead && m.Body;
			a.Pos = a.Alive ? Where(m) : glm::vec2(0.0f);
			a.AtCamp = a.Alive && glm::distance(a.Pos, Config.Economy.Camp) <= Config.Community.NearCampRadius * 2.0f;
			a.Idle = m.Job.empty() || m.Job == "rest" || m.Job == "warm" || m.Job == "socialize" || m.Job == "regroup" || m.Job == "eat" || m.Job == "experiment";
			if (lesson && a.Alive && a.AtCamp)   // H9 + H10: a child learns faster, an elder teaches better, and each would rather learn from its parents
			{
				a.Learn = m_Society.LearnRate(Config.Society, m.Name, std::string());
				a.Teach = m_Society.TeachRate(Config.Society, m.Name);
				a.Mentors = m_Society.Mentors(Config.Society, m.Name);
			}
			out.push_back(a);
		}
		return out;
	}

	void Tribe::Tell(const std::vector<KnowledgeEvent>& events)
	{
		for (const KnowledgeEvent& e : events)
		{
			if (!e.Other.empty()) Relate(e.Who, e.Other, "teach");   // a lesson brings teacher and learner closer (H10)
			UseLearning::Noted(*this, e);   // T181: the telemetry of what was learnt without its requirements
			if (e.Text.rfind("learns ", 0) == 0 || e.Text.rfind("discovers ", 0) == 0) ClanEvent("learn");
			const auto m = std::find_if(m_Members.begin(), m_Members.end(), [&](const TribeMember& x) { return x.Name == e.Who; });
			if (m != m_Members.end()) { Say(*m, e.Text); continue; }
			TribeMember clan;   // the clan itself speaks
			clan.Name = "clan";
			clan.Role = "all";
			Say(clan, e.Text);
		}
	}

	void Tribe::Witnessed(const TribeMember& m, const std::string& recipe, const std::string& node)
	{
		if (!m_Knowledge.Gated()) return;
		const std::vector<KnowledgeAgent> view = KnowledgeView();
		if (!recipe.empty()) Tell(m_Knowledge.WitnessRecipe(m.Name, recipe, Where(m), view));
		if (!node.empty()) Tell(m_Knowledge.WitnessNode(m.Name, node, Where(m), view));
		Tell(UseLearning::Used(*this, m, recipe, node));   // T181: and the member itself learns by using the materials
	}

	void Tribe::SetTechs(const TechTree* techs)
	{
		m_Knowledge.SetTechs(techs);
		// T181: the world (physical gate) and the people (intellect) behind what can be learnt, forgetting what was worked out. T10 K12b: the tribe
		// hooks its own knowledge (was UseLearning::Bind); each call asks UseLearning on the context of now
		UseLearning::Forget();
		m_Knowledge.SetPhysical([this](const std::string& tech) { return UseLearning::Physical(Context(), tech); });   // T181: the world is the gate
		m_Knowledge.SetIntellect([this](const std::string& name) { return UseLearning::Intellect(Context(), name); });   // T181 (2): and the intellect, to invent
		m_Knowledge.SetChosen([this](const std::string& tech) { return m_Colony->Research.Allows(*this, tech); });   // T373: the player's clan, only its research queue
	}

	// How much the role likes an option: by the node's id, then by its kind from the most specific up ("Resource.Stone.Flint", "Resource.Stone"),
	// else by the option's name ("fire"); what it does not list gets the role's default (anyone can help). An unknown role gives 0.3 to everything.
	float Tribe::RoleWeight(const std::string& name, const std::string& kind) const
	{
		const auto role = Config.Roles.find(name);
		if (role == Config.Roles.end()) return TribeRole{}.Default;
		const std::map<std::string, float>& weights = role->second.Weights;
		if (const auto w = weights.find(kind); w != weights.end()) return w->second;
		if (const auto def = m_Defs.find(kind); def != m_Defs.end())
			for (std::string tag = ResourceKindTag(def->second); tag.find('.') != std::string::npos; tag.resize(tag.rfind('.')))
				if (const auto w = weights.find(tag); w != weights.end()) return w->second;
		return role->second.Default;
	}

	// ------------------------------------------------------------------ deciding
	// T10 K5 (TRIBE_REFACTOR.md §0, §2.5): the pipeline of a decision, in a fixed order. The list of options fills in this order and the ties go
	// to the first; the agenda scales only what phase A offered; the filter of what failed, the god's bias and the graphs come after the factors,
	// and the colony's phase C after them. The extensions' slots (GB/Game/TribeExtension.h) are inside the phases, after what each already does.
	void Tribe::Decide(TribeMember& m)
	{
		DecideFrame f;
		std::vector<UtilityOption> opts;
		DecideCore(m, f, opts);           // 1. phase A
		DecideAgenda(m, opts);            // 2. the agenda
		DecideJobs(m, opts);              // 3. phase B (+ the extensions' Options)
		DecideFactors(m, f, opts);        // 4. the factors (+ the extensions' Factors)
		DecideFilterFailed(m, f, opts);   // 5. what failed a moment ago
		DecideBias(m, opts);              // 6. the god's bias
		DecideGraphs(m, opts);            // 7. the priority graphs
		DecideColony(m, opts);            // 8. phase C of the colony (+ the extensions' Filter)
		DecideChoose(m, f, opts);         // 9. the choice
	}

	// 1. Phase A: the core's own options (eat, drink, sleep, warm, regroup, socialize, the tool, gather, deposit, the fire, stoke, explore,
	// experiment), then the settlement's, the trails', the data needs', the wild seeds' and "rest".
	void Tribe::DecideCore(TribeMember& m, DecideFrame& f, std::vector<UtilityOption>& opts)
	{
		AgentMind& mind = m.Mind;
		Inventory& bag = m.Body->Bag();
		const AbilitySystemComponent* asc = m_Gameplay->Find(m.Name);
		auto level = [&](const char* need) { return asc && asc->Attributes().Has(need) ? asc->Attribute(need) : 100.0f; };
		const float hunger = level(NeedName::Hunger), thirst = level(NeedName::Thirst), rest = level(NeedName::Rest);
		const float warmth = level(NeedName::Warmth), safety = level(NeedName::Safety), company = level(NeedName::Company);
		const glm::vec2 pos = Where(m);
		const double now = m_Time;
		const bool night = IsNight(Config.Needs, Hour());
		auto weight = [&](const std::string& kind) { return RoleWeight(m, kind); };
		char buffer[160];
		const std::map<std::string, Nearest> known = m_Perception.Scan(Context(), m);
		ClaimJob(m, known);   // H7: the job of the board worth most to it now (it adds the "job" factor below)
		auto nearest = [&](const std::string& kind, float* distance) -> std::string
		{
			const auto it = known.find(kind);
			if (it == known.end()) return {};
			if (distance) *distance = it->second.Distance;
			return it->second.Name;
		};

		std::string tool, toolTag;
		ToolFor(Config.Roles, m.Role, tool, toolTag);
		Steer(m);   // the places it weighs below are checked with the way it walks now (CanReach)
		const bool hasTool = tool.empty() || bag.CountTagged(*m_Items, toolTag) > 0;
		const int carried = Carried(*m_Items, bag);
		const int berries = FoodIn(bag), storeBerries = FoodIn(m_Store);   // food (TribeEconomy): berries in era 1
		const Household* household = HouseholdOf(m.Name);
		const Inventory* pantry = household ? Pantry(household->Id) : nullptr;
		const int pantryFood = pantry ? FoodIn(*pantry) : 0;   // N1b: what its household keeps at home
		const int foodHeld = berries + storeBerries + pantryFood;
		const float hungerUrgency = Urgency(hunger, Config.Needs.EatBelow);   // D112

		// eat: from the bag, else from the store at the camp (W1: only when hungry at all: an option of score 0 that was chosen is held by the
		// chooser while nothing beats it by the margin, and a sated member ate 4 more units at hunger 100. W5 fixed that in the chooser;
		// this stays because with every option at 0 the first one wins, and that must not be a meal)
		if (foodHeld > 0 && hungerUrgency > 0.0f)
		{
			UtilityOption o;
			o.Kind = "eat";
			o.Target = berries > 0 ? "bag" : pantryFood > 0 ? "pantry" : "store";
			o.Where = berries > 0 ? pos : CampSpot(m);
			if (o.Target == "store" && ClanStores::Active(*this))   // T255: at the nearest place that holds food (the fire's reserve, or a store building)
			{
				StoreLayout::Place shed;
				if (const std::string from = m_Colony->Stores.FoodSource(*this, pos, &shed); from != "-" && !from.empty())
				{
					o.Target = "store@" + from;
					const float a = static_cast<float>(IndexOf(m)) * 2.3999632f;   // (each its own place at the door)
					o.Where = shed.Door + 0.9f * glm::vec2(std::cos(a), std::sin(a));
				}
			}
			if (o.Target == "pantry")   // at home: in front of its house (or at the camp while it has none)
				for (const Placed& p : Placements()) if (p.Name == household->Home && p.State.Done) o.Where = SiteFrontTurned(p.Pos, *p.Def, p.Yaw);
			const float reach = Falloff(glm::distance(pos, o.Where), 60.0f);
			o.Score = 2.2f * hungerUrgency * reach;
			o.Commit = 4.0f;
			Factor(o, "hunger", hungerUrgency);
			Factor(o, "weight", 2.2f);
			Factor(o, "distance", reach);
			std::snprintf(buffer, sizeof buffer, "hunger %.0f/100, %d food in the %s", static_cast<double>(hunger), berries > 0 ? berries : pantryFood > 0 ? pantryFood : storeBerries, o.Target.c_str());
			o.Note = buffer;
			opts.push_back(o);
		}

		// drink: from the bag, else at the nearest well it knows, else (T396) at the shore of a river or a lake when that is nearer
		bool shoreNear = false;
		{
			const int water = bag.Count("water");
			std::string well;
			float wellDistance = 0.0f;
			if (water == 0) well = nearest("well", &wellDistance);
			glm::vec2 shore{ 0.0f };
			float shoreDistance = 0.0f;
			if (water == 0 && Urgency(thirst, Config.Needs.DrinkBelow) > 0.0f && m.Body && m_Shore.Find(*m.Body, pos, Config.Economy.Shore, shore))
			{
				const auto away = m.Unreachable.find("shore");   // (it failed to get there a moment ago)
				shoreDistance = glm::distance(pos, shore);
				shoreNear = away == m.Unreachable.end() || away->second.first <= m_Time;
				if (shoreNear && !well.empty() && wellDistance <= shoreDistance) shoreNear = false;   // the well is nearer: it goes there
			}
			if (water > 0 || !well.empty() || shoreNear)
			{
				UtilityOption o;
				o.Kind = "drink";
				o.Target = water > 0 ? "bag" : shoreNear ? "shore" : well;
				const MemoryEntry* e = water > 0 || shoreNear ? nullptr : mind.Memory.Find(well);
				o.Where = shoreNear ? shore : e ? e->Pos : pos;
				const float u = Urgency(thirst, Config.Needs.DrinkBelow);
				const float reach = Falloff(water > 0 ? 0.0f : shoreNear ? shoreDistance : wellDistance, 80.0f);
				o.Score = 2.0f * u * reach;
				o.Commit = 4.0f;
				Factor(o, "thirst", u);
				Factor(o, "weight", 2.0f);
				Factor(o, "distance", reach);
				std::snprintf(buffer, sizeof buffer, "thirst %.0f/100, %s", static_cast<double>(thirst), water > 0 ? "water in the bag" : shoreNear ? "water by the shore" : "knows a well");
				o.Note = buffer;
				opts.push_back(o);
			}
		}

		// sleep at the camp: tired, and the night makes it likelier
		{
			UtilityOption o;
			o.Kind = "sleep";
			o.Where = SleepSpot(m);   // its bed in a shelter, once there is one
			const float tired = 1.7f * Urgency(rest, 70.0f, 1.2f);
			const float dark = night ? 1.3f * Ramp(95.0f - rest, 0.0f, 40.0f) : 0.0f;
			o.Score = (tired + dark) * Falloff(glm::distance(pos, o.Where), 120.0f);
			o.Commit = 40.0f;
			Factor(o, "tired", tired);
			Factor(o, "night", dark);
			std::snprintf(buffer, sizeof buffer, "rest %.0f/100%s", static_cast<double>(rest), night ? ", it is night" : "");
			o.Note = buffer;
			opts.push_back(o);
		}

		// warm up beside a lit fire
		if (FireBurning())
		{
			UtilityOption o;
			o.Kind = "warm";
			o.Where = FireSpot(m);
			const float u = Urgency(warmth, 50.0f);
			o.Score = 1.5f * u * Falloff(glm::distance(pos, o.Where), 60.0f);
			o.Commit = 10.0f;
			Factor(o, "cold", u);
			std::snprintf(buffer, sizeof buffer, "warmth %.0f/100", static_cast<double>(warmth));
			o.Note = buffer;
			opts.push_back(o);
		}

		// regroup at the camp when frightened
		{
			UtilityOption o;
			o.Kind = "regroup";
			o.Where = CampSpot(m);
			const float u = Urgency(safety, 60.0f);
			o.Score = 1.5f * u;
			o.Commit = 8.0f;
			Factor(o, "fear", u);
			std::snprintf(buffer, sizeof buffer, "safety %.0f/100", static_cast<double>(safety));
			o.Note = buffer;
			opts.push_back(o);
		}

		// socialize: go to the nearest companion it knows of
		if (company < 45.0f)
		{
			std::string friendName;
			float friendDistance = 0.0f;
			for (const MemoryEntry* e : mind.Memory.OfKind("agent"))
			{
				if (e->Name == m.Name || m_Time - e->Seen > 120.0) continue;
				const float d = glm::distance(pos, e->Pos);
				if (friendName.empty() || d < friendDistance) { friendName = e->Name; friendDistance = d; }
			}
			if (!friendName.empty() && friendDistance > Config.Community.CompanyRadius * 0.5f)
			{
				UtilityOption o;
				o.Kind = "socialize";
				o.Target = friendName;
				o.Where = mind.Memory.Find(friendName)->Pos;
				const float u = Urgency(company, 45.0f);
				o.Score = 1.0f * u * Falloff(friendDistance, 40.0f);
				o.Commit = 6.0f;
				Factor(o, "lonely", u);
				std::snprintf(buffer, sizeof buffer, "company %.0f/100", static_cast<double>(company));
				o.Note = buffer;
				opts.push_back(o);
			}
		}

		const TribeContext asked = Context();   // T464: the player's clan of the colony makes nothing up on its own (GB/Game/ColonyAutonomy.h)
		const bool storeFood = storeBerries > 0;
		// the tool of the trade
		if (!hasTool && CanCraftTool(m) && ColonyAutonomy::FreeTool(asked))
		{
			UtilityOption o;
			o.Kind = "tool";
			o.Target = tool;
			const Recipe* recipe = m_Recipes->Find(tool);
			o.Where = recipe ? StationSpot(m, recipe->Station) : CampSpot(m);   // at the workbench once one stands
			o.Score = 1.25f * Falloff(glm::distance(pos, o.Where), 100.0f);
			Factor(o, "no tool", 1.0f);
			o.Note = "has no " + tool + " and the store can pay for one";
			opts.push_back(o);
		}

		// gather: one option per resource kind, the nearest it remembers
		const Recipe* wanted = !hasTool ? m_Recipes->Find(tool) : nullptr;
		const std::map<std::string, int> siteDemand = SiteDemand();
		bool lacksFood = foodHeld == 0;
		const bool foodFull = FoodCeiling::Reached(*this);   // T359 (N2): days of food enough (GB/Game/FoodCeiling.h)
		const std::map<std::string, int> research = ColonyAutonomy::On(asked) ? GoalInputs() : std::map<std::string, int>();   // T464: what the queue's experiment lacks
		for (const auto& [kind, def] : m_Defs)
		{
			if (m_Store.Count(def.Item) >= StoreCap(def.Item)) continue;   // enough of that for now
			if (foodFull && !lacksFood && IsFood(def.Item)) continue;   // T359: no more food (unless it has none at hand)
			if (!def.RequiresTag.empty() && bag.CountTagged(*m_Items, def.RequiresTag) == 0) continue;
			if (!m_Knowledge.CanGather(m.Name, kind)) continue;   // a node only those who know a technology work (H11)
			if (!ColonyAutonomy::FreeGather(asked, m, def.Item, hungerUrgency > 0.0f, storeFood, research.count(def.Item) > 0)) continue;   // T464
			float distance = 0.0f;
			const std::string node = nearest(kind, &distance);
			if (node.empty()) continue;
			const MemoryEntry* e = mind.Memory.Find(node);
			const float conf = SpatialMemory::Confidence(*e, now, Config.Memory);
			float target = TradeTarget(m_Econ.Trade, def.Item, StockWanted(def.Item));   // data (TribeEconomy::Stock), with its trade (step 4)
			const float have = static_cast<float>(m_Store.Count(def.Item) + bag.Count(def.Item));
			// more than twice what the clan wants (its stock, what its production chains and its sites need, the upkeep of the camp): enough of
			// that, unless it is food (hunger may still want it). Without this the trade's weight kept a forager pulling fibre forever (844 in a clan of 20)
			{
				float wants = target;
				if (const auto raw = m_Plan.Raw.find(def.Item); raw != m_Plan.Raw.end()) wants = std::max(wants, static_cast<float>(m_Store.Count(def.Item) + raw->second));
				if (const auto lack = siteDemand.find(def.Item); lack != siteDemand.end()) wants += static_cast<float>(lack->second);
				if (const auto u = Config.Work.Jobs.Upkeep.find(def.Item); u != Config.Work.Jobs.Upkeep.end()) wants += u->second * static_cast<float>(m_Members.size());
				if (!IsFood(def.Item) && static_cast<float>(Stored(def.Item) + bag.Count(def.Item)) >= 2.0f * std::max(wants, 1.0f)) continue;   // (H18: the stockpiles count)
				target = std::max(target, wants);
			}
			const float need = std::clamp(1.0f - have / target, 0.1f, 1.0f);
			const float w = weight(kind);
			const float reach = Falloff(distance, 30.0f);
			const float home = HomeFactor(e->Pos);   // the camp's ground first: the trip ends at the store
			UtilityOption o;
			o.Kind = "gather";
			o.Target = node;
			o.Where = e->Pos;
			o.Score = w * (0.4f + 0.7f * need) * reach * conf * home;
			Factor(o, "role", w);
			Factor(o, "need", need);
			Factor(o, "distance", reach);
			if (home < 1.0f) Factor(o, "far from home", home);
			Factor(o, "memory", conf);
			std::snprintf(buffer, sizeof buffer, "%s: the store has %d %s", kind.c_str(), m_Store.Count(def.Item), def.Item.c_str());
			o.Note = buffer;
			// help with what the tool is missing
			if (wanted)
			{
				const auto input = wanted->Inputs.find(def.Item);
				if (input != wanted->Inputs.end() && m_Store.Count(def.Item) < input->second)
				{
					const float boost = 0.7f * reach * conf;
					o.Score += boost;
					Factor(o, "helps with the tool", boost);
					o.Note += "; the " + tool + " lacks it";
				}
			}
			// help with what a construction site lacks (H8), what it gives besides included (a tree's branches)
			const std::string& lacking = siteDemand.count(def.Item) || def.ExtraItem.empty() ? def.Item : def.ExtraItem;
			if (const auto lack = siteDemand.find(lacking); lack != siteDemand.end() && m_Store.Count(lacking) < lack->second)
			{
				const float boost = 0.6f * reach * conf * home * ItemAge(lacking);   // (F4: more the longer the site has waited for it)
				o.Score += boost;
				Factor(o, "helps with a building", boost);
				o.Note += "; a building lacks it";
			}
			// food when hungry
			if (IsFood(def.Item))
			{
				const float food = (lacksFood ? 1.8f : 0.4f) * hungerUrgency * reach * conf;
				o.Score += food;
				Factor(o, "hunger", food);
			}
			opts.push_back(o);
		}

		// carry what it holds to the store (H18: the nearest store that takes it, and a basket lets it carry more before it goes)
		if (carried > 0)
		{
			UtilityOption o;
			o.Kind = "deposit";
			o.Where = CampSpot(m);
			o.Target = DepositPlace(m, o.Where);
			const int limit = CarryLimit(m);
			const float full = carried >= limit ? 1.1f + std::min(0.2f, 0.02f * static_cast<float>(carried - limit)) : 0.25f * Ramp(static_cast<float>(carried), 0.0f, static_cast<float>(limit));
			o.Score = full * Falloff(glm::distance(pos, o.Where), 120.0f);
			Factor(o, "load", full);
			o.Note = std::to_string(carried) + " things in the bag";
			if (o.Target != "-") opts.push_back(o);   // (no store has room for any of it: no trip; the planner sees the store full and wants another)
		}

		// light the campfire once the store can pay for it (D116: only a content with no campfire building; with one the clan raises it as a building)
		if (weight("fire") > 0.0f && !HasFire() && !ClanCampfire::Def(m_Buildings) && !tool.empty() && hasTool && ToolsReady() && m_Store.Count("wood") >= Config.Economy.FireWoodRequired && m_Store.Count("stone") >= Config.Economy.FireStoneRequired)
		{
			UtilityOption o;
			o.Kind = "fire";
			o.Where = CampSpot(m);
			o.Score = 1.2f * weight("fire");
			Factor(o, "role", weight("fire"));
			o.Note = "the tools are ready and the store has 4 wood and 3 stone";
			opts.push_back(o);
		}

		// feed the campfire before it goes out: a piece of wood from the store (or the bag) and Stoke, as the player does
		if (weight("fire") > 0.0f && HasFire() && FireFuel() <= Config.StokeBelow)
		{
			const bool can = asc && std::find(asc->Granted().begin(), asc->Granted().end(), "Stoke") != asc->Granted().end();
			if (can && !m_Claims.HeldByOther(Config.FireName, m.Name) && (!Burnable(bag).empty() || !Burnable(m_Store).empty()))
			{
				UtilityOption o;
				o.Kind = "stoke";
				o.Target = Config.FireName;
				o.Where = CampSpot(m);
				const float low = FireBurning() ? 1.0f : 1.3f;   // out already: more pressing
				o.Score = 1.2f * low * weight("fire") * Falloff(glm::distance(pos, o.Where), 120.0f);
				Factor(o, "fire low", low);
				Factor(o, "role", weight("fire"));
				std::snprintf(buffer, sizeof buffer, "the campfire has %.1f fuel", static_cast<double>(FireFuel()));
				o.Note = buffer;
				opts.push_back(o);
			}
		}

		// explore: nothing it knows of the thing its trade (or its stomach) asks for
		{
			float want = 0.0f;
			std::string what;
			// what it looks for is a thing, not a kind of node: a kind it has never seen is no reason to go when another kind it knows gives the same
			// (the catalogue has several woods, fibres and foods: telemetry showed the clans spending 74% of their time looking for flowers_blue and
			// fallen_trunk with the trees and the fibre grass known, and no building finished)
			std::set<std::string> within, heard;   // items of a kind it may gather and knows a place of worth going to / knows any place of
			for (const auto& [kind, def] : m_Defs)
			{
				const auto it = known.find(kind);
				if (it == known.end() || !m_Knowledge.CanGather(m.Name, kind) || (!def.RequiresTag.empty() && bag.CountTagged(*m_Items, def.RequiresTag) == 0)) continue;
				// F4: what a site has long waited for is not "known" while its only place is far from the camp: it looks for some nearer
				const MemoryEntry* at = it->second.Name.empty() ? nullptr : mind.Memory.Find(it->second.Name);
				const bool far = at && siteDemand.count(def.Item) && ItemAge(def.Item) > 1.5f && HomeFactor(at->Pos) < 1.0f && !KnowsNearHome(m, def.Item);   // (as the search's end judges it)
				if (!it->second.Name.empty() && !far) { within.insert(def.Item); if (!def.ExtraItem.empty()) within.insert(def.ExtraItem); }   // (the branches of a tree)
				if (it->second.Any) { heard.insert(def.Item); if (!def.ExtraItem.empty()) heard.insert(def.ExtraItem); }
			}
			// and only for what the clan needs now: food when it lacks it, what the building sites and the production chains lack, the wood and
			// stone of a campfire still to light (with the first fix the searches went to acorns and logs, which nothing of era 1 asks for: 54% of the time)
			for (const auto& [kind, def] : m_Defs)
			{
				if (m_Store.Count(def.Item) >= StoreCap(def.Item)) continue;
				if (!def.RequiresTag.empty() && bag.CountTagged(*m_Items, def.RequiresTag) == 0) continue;
				if (!m_Knowledge.CanGather(m.Name, kind)) continue;
				if (within.count(def.Item) || !NeededNow(def.Item, lacksFood)) continue;
				if (KnowsNearHome(m, def.Item)) continue;   // there is some on the home ground: what it lacks is the tool (a pickaxe), not a place (2906 searches for loose stones in 13 days)
				if (const auto s = m_Perception.Searches().find(def.Item); s != m_Perception.Searches().end() && s->second.second > now) continue;   // (it looked a moment ago and found none)
				float u = 0.8f * weight(kind);
				if (u < 0.5f) continue;
				if (heard.count(def.Item)) u *= 0.2f;   // it knows where they are, they are only empty for now: it only goes looking for more when it has nothing better
				if (u > want) { want = u; what = kind; }
				if (lacksFood && IsFood(def.Item))
				{
					const float starve = 0.5f + 1.2f * hungerUrgency;
					if (starve > want) { want = starve; what = kind; }
				}
			}
			// thirsty and it knows no well: it goes to look for water (F3 in documentation/04_produccion/qa/QA_SIMULACION.md: with no well in its memory there was no option
			// for water at all, and members died of thirst with food in the store)
			const auto wellSearch = m_Perception.Searches().find("well");
			if (const float dry = Urgency(thirst, Config.Needs.DrinkBelow); dry > 0.0f && !known.count("well") && !shoreNear && (wellSearch == m_Perception.Searches().end() || wellSearch->second.second <= now))
				if (const float u = 0.5f + 1.2f * dry; u > want) { want = u; what = "well"; }
			if (want > 0.0f && ColonyAutonomy::FreeExplore(asked, what, m_Defs.count(what) && IsFood(m_Defs.at(what).Item), lacksFood, storeFood))   // T464
			{
				UtilityOption o;
				o.Kind = "explore";
				o.Target = what;
				const float angle = (static_cast<float>(mind.ExploreCount) * 2.3999632f + Hash01(m.Name, 7 ^ static_cast<int>(Config.Explore.Seed)) * 2.0f * kPi);
				const float radius = Config.Exploration.ExploreRadius + Config.Exploration.RadiusPerTrip * static_cast<float>(mind.ExploreCount % 4);
				o.Where = Config.Economy.Camp + glm::vec2(std::cos(angle), std::sin(angle)) * radius;
				for (int k = 1; k < 8 && !m.Body->CanReach(o.Where); ++k)   // not into a lake or a cliff: try the next angle
					o.Where = Config.Economy.Camp + glm::vec2(std::cos(angle + 0.7f * static_cast<float>(k)), std::sin(angle + 0.7f * static_cast<float>(k))) * radius;
				o.Score = want;
				Factor(o, "unknown", want);
				o.Note = "knows no " + what;
				opts.push_back(o);
			}
		}

		// experiment (H11, E5): the materials of a recipe of a technology it does not know yet are at hand (store or bag): it tries to work it out at the camp
		{
			std::string recipe;
			if (const std::string tech = ColonyAutonomy::MayExperiment(asked, m) ? m_Knowledge.NextExperiment(m.Name, now, m_Store, bag, *m_Recipes, &recipe) : std::string(); !tech.empty())   // (T464: decision 4)
			{
				UtilityOption o;
				o.Kind = "experiment";
				o.Target = tech;
				const ResearchSeats::Seat seat = ResearchSeats::Free(Context(), m);   // T380: a free seat of a research station, else the camp
				o.Where = seat.Found() ? seat.Where : CampSpot(m);
				const float reach = Falloff(glm::distance(pos, o.Where), 60.0f);
				// curiosity, or need: the technology would let it make the tool of its trade, which it lacks (then it is worth as much as making it)
				const TechDef* def = m_Knowledge.Techs()->Find(tech);
				const bool trade = !hasTool && def && std::find(def->Recipes.begin(), def->Recipes.end(), tool) != def->Recipes.end();
				const std::vector<std::string>& goals = m_Knowledge.Goals();
				const bool step = std::find(goals.begin(), goals.end(), tech) != goals.end();   // F5: the clan's next step (a building it needs, its fields)
				float want = trade ? 1.1f : step ? 0.9f : 0.2f;
				float room = UseLearning::Room(*this, m);
				const bool queued = m_Colony->Research.Want(Context(), tech, trade, want, room);   // T432 (R1): the player's queue (ResearchQueue.h)
				o.Score = want * reach;
				Factor(o, trade ? "needs it for its tool" : queued ? "the research queue" : step ? "the clan's next step" : "curiosity", want);
				Factor(o, "distance", reach);
				if (room < 1.0f) { o.Score *= room; Factor(o, "survival first", room); }   // T181: a priority, not a block
				o.Note = "has what the " + (recipe.empty() ? tech : recipe) + " needs and does not know " + m_Knowledge.Name(tech);
				ResearchSeats::Weigh(Context(), m, o);   // T412: a posted member's try is worth its post (its rank: WorkPriorities)
				opts.push_back(o);
			}
		}
		// carry materials to a construction site and build it (H8)
		SettlementOptions(m, opts);
		TrailOptions(m, opts);   // T5c: pave the stretch of path the clan marked (Trails.cpp; the agenda of work is applied there)
		{ TribeContext ctx = Context(); m_Colony->Works.Options(ctx, m, opts); }   // the works on the ground the player marked (Earthworks.h)
		DataNeedOptions(m, opts);   // V5: the verbs of the needs the packs add (TribeNeeds.cpp)
		WildSeeds::Options(*this, m, opts);   // T328: wild seed from afar when the clan may till and has none (WildSeeds.h)

		// nothing better: stand by (and look around)
		{
			UtilityOption o;
			o.Kind = "rest";
			o.Where = pos;
			o.Score = 0.1f;
			o.Note = "nothing to do";
			opts.push_back(o);
		}
		f.Now = now;   // T10 K5: what the later phases read (all const above: the values as they were worked out)
		f.Pos = pos;
		f.Hunger = hunger;
		f.Thirst = thirst;
		f.Berries = berries;
		f.FoodHeld = foodHeld;
	}

	// 2. The agenda: it scales only what phase A offered (phase B and the rest stay out of it).
	void Tribe::DecideAgenda(TribeMember& m, std::vector<UtilityOption>& opts)
	{
		// the agenda of the day (and of the season, and of its role) scales what it would do
		const float hourNow = Hour();
		for (UtilityOption& o : opts)
		{
			const float f = AgendaFactor(m.Role, o.Kind, hourNow, CurrentSeason());
			if (f == 1.0f) continue;
			o.Score *= f;
			Factor(o, "agenda", f);
		}
	}

	// 3. Phase B: the jobs it holds and the systems around it, out of the agenda; SocialOptions also puts the mood on every option before it.
	void Tribe::DecideJobs(TribeMember& m, std::vector<UtilityOption>& opts)
	{
		TribeContext ctx = Context();   // (T10 K8: built first, for ExploreOptions too; it only gathers references)
		EconomyOptions(m, opts);   // H18: the "make", "farm" or "haul" job it holds
		ConflictOptions(m, opts);   // H14: hunting (the job it holds), resting its wounds, caring for a wounded clanmate
		ExploreOptions(ctx, m, opts);   // H12: going on with an expedition, walking to the new camp
		if (m_Outside.Options) m_Outside.Options(*this, m, opts);   // H13: what the clans around ask of it (an envoy to a meeting; Clans.cpp)
		SocialOptions(m, opts);   // social life: the mood on every option, talking, the rite of the clan, traps (TribeSocial.cpp)
		m_Colony->Designations.Options(ctx, m, opts);   // T270: the node the player marked, when it holds its job (ColonyDesignations.h)
		WorkPosts::Options(ctx, m, opts);   // T424: the work of its post, when it is of things a node gives (the colony only: WorkPosts.h)
		for (const auto& e : m_Extensions) e->Options(ctx, m, opts);   // T10 K5: the extensions' options (GB/Game/TribeExtension.h)
	}

	// 4. The passes of factors on every option there is.
	void Tribe::DecideFactors(TribeMember& m, const DecideFrame& f, std::vector<UtilityOption>& opts)
	{
		JobBonus(m, opts);   // H7: what does the job it claimed is worth more (a factor on the options, not a new chooser)
		SocietyFactors(m, opts);   // H9 + H10: its genes, personality, stage of life and the clan's culture (and the companion it likes best)
		if (!m_Extensions.empty()) { TribeContext ctx = Context(); for (const auto& e : m_Extensions) e->Factors(ctx, m, opts); }   // T10 K5
		MaslowOptions(m, f.Hunger, f.Thirst, f.Berries, f.FoodHeld > 0, opts);   // the pyramid: staying alive before anything above it (TribeWork.cpp)
	}

	// 5. The filter of what failed a moment ago.
	void Tribe::DecideFilterFailed(TribeMember& m, const DecideFrame& f, std::vector<UtilityOption>& opts)
	{
		const double now = f.Now;
		// what failed a moment ago is not offered again at once (a campfire it cannot reach, a bed it cannot get to: telemetry showed one member failing the same
		// stoke 3400 times, and envoys dying of thirst on an errand that never opened); the pause doubles with each failure in a row, and "rest" is always left
		opts.erase(std::remove_if(opts.begin(), opts.end(), [&](const UtilityOption& o)
		{
			if (o.Kind == "rest") return false;
			const auto it = m.Unreachable.find("job:" + o.Kind);
			return it != m.Unreachable.end() && it->second.first > now;
		}), opts.end());
	}

	// 6. The god's bias, after the filter.
	void Tribe::DecideBias(TribeMember& m, std::vector<UtilityOption>& opts)
	{
		if (Bias.Focus.Active()) ApplyFocusBias(*this, m, opts);   // T238: the god's focus of the clan pushes one group of options (TribeBias.cpp)
	}

	// 7. The priority graphs, after the bias.
	void Tribe::DecideGraphs(TribeMember& m, std::vector<UtilityOption>& opts)
	{
		// PRIORITY-GRAPH HOOK (2/2): the graph of its role or of itself rescores the options (only when a library is set; GB/Game/TribePriorities.cpp)
		if (Priorities) ApplyPriorityGraphs(*this, m, *Priorities, opts);
	}

	// 8. Phase C, the colony's: the player's tables and goals and what the clan knows, last before the choice.
	void Tribe::DecideColony(TribeMember& m, std::vector<UtilityOption>& opts)
	{
		m_Colony->WorkTable.Options(Context(), m, opts);   // T306: the person's table of work priorities, in the colony (WorkPriorities.h)
		m_Colony->Goals.Options(*this, m, opts);   // T307: no make past a stock goal met (StockGoals.h)
		TechVerbs::Options(*this, opts);   // T322: nothing of a verb the clan does not know (TechVerbs.h)
		if (!m_Extensions.empty()) { TribeContext ctx = Context(); for (const auto& e : m_Extensions) e->Filter(ctx, m, opts); }   // T10 K5
		Childhood::Options(Context(), m, opts);   // D18: last, nothing a child may not do (GB/Game/Childhood.h)
	}

	// 9. The choice: the best option whose orders can be given, what it shows of its mind, the telemetry and the leg of its route.
	void Tribe::DecideChoose(TribeMember& m, const DecideFrame& f, std::vector<UtilityOption>& opts)
	{
		AgentMind& mind = m.Mind;
		const double now = f.Now;
		const glm::vec2 pos = f.Pos;
		// choose, and fall back on the next best when the orders cannot be given
		Commitment current = mind.Current;
		int pick = ChooseOption(opts, current, now, Config.Chooser);
		std::vector<UtilityOption> shown = opts;
		for (size_t tries = 0; tries < opts.size() && pick >= 0; ++tries)
		{
			if (Execute(m, opts[static_cast<size_t>(pick)])) break;
			opts[static_cast<size_t>(pick)].Score = -1.0f;
			pick = ChooseOption(opts, current, now, Config.Chooser);
			if (pick >= 0 && opts[static_cast<size_t>(pick)].Score < 0.0f) pick = -1;
		}
		mind.Options = shown;
		mind.Chosen = pick;
		mind.LastDecision = now;
		if (m_Telemetry && pick >= 0) EmitDecision(m, shown, opts[static_cast<size_t>(pick)]);
		if (pick >= 0)
		{
			const UtilityOption& o = opts[static_cast<size_t>(pick)];
			if (o.Kind != mind.Current.Kind || o.Target != mind.Current.Target) { m_Colony->RouteLog.Record(Context(), m, pos, o); mind.Current = { o.Kind, o.Target, now, o.Commit }; }   // T372: a leg of its route (GB/Game/Routes.h)
		}
	}

	bool Tribe::Order(TribeMember& m, const std::string& orders)
	{
		Steer(m);   // the load may have changed since it decided (a deposit is on its way back empty)
		std::string error;
		if (!Run(m, orders, error)) { Say(m, "cannot: " + error); return false; }
		m.Mind.Orders = orders;
		return true;
	}

	// The chain (T10 K5): expedition/migrate, make/farm/haul, pave, a data need's verb, outside, hunt/recover/care, talk/rite/snare/gear, the core's, deliver/build, the extensions', rest.
	bool Tribe::Execute(TribeMember& m, const UtilityOption& o)
	{
		char go[96];
		Inventory& bag = m.Body->Bag();
		if (o.Kind == "expedition" || o.Kind == "migrate") return ExecuteExplore(m, o);   // H12 (TribeExplore.cpp)
		if (o.Kind == "make" || o.Kind == "farm" || o.Kind == "haul") return ExecuteEconomy(m, o);   // H18 (TribeEconomy.cpp)
		if (o.Kind == "pave") return ExecuteTrails(m, o);   // T5c (Trails.cpp)
		if (o.Kind == "earthwork") { TribeContext ctx = Context(); return m_Colony->Works.Execute(ctx, m, o); }   // (Earthworks.cpp)
		if (Config.DataNeeds.ByVerb(o.Kind)) return ExecuteDataNeed(m, o);   // V5 (TribeNeeds.cpp)
		if (IsOutside(o.Kind)) return m_Outside.Execute && m_Outside.Execute(*this, m, o);   // H13 (Clans.cpp)
		if (o.Kind == "hunt" || o.Kind == "recover" || o.Kind == "care") return ExecuteConflict(m, o);   // H14 (TribeConflict.cpp)
		if (o.Kind == "talk" || o.Kind == "rite" || o.Kind == "snare" || o.Kind == "gear") return ExecuteSocial(m, o);   // social life (TribeSocial.cpp)
		if (o.Kind == "eat")
		{
			if (o.Target == "bag") { if (!Order(m, "wait 2")) return false; }
			else { Wait(go, sizeof go, o.Where, "wait 2"); if (!Order(m, go)) return false; }
			m.Job = "eat";
			m.Detail = o.Target;
			return true;
		}
		if (o.Kind == "drink")
		{
			if (o.Target == "bag") { if (!Order(m, "wait 2")) return false; }
			else if (o.Target == "shore")   // T396: a walk to the water and a while there (GB/Game/ShoreWater.h)
			{
				char tail[32];
				std::snprintf(tail, sizeof tail, "wait %.1f", static_cast<double>(Config.Economy.Shore.Seconds));
				Wait(go, sizeof go, o.Where, tail);
				if (!Order(m, go)) return false;
			}
			else if (!Order(m, "ability DrawWater " + Underscored(o.Target) + " | wait 1")) return false;
			m.Job = "drink";
			m.Detail = o.Target;
			return true;
		}
		if (o.Kind == "sleep" || o.Kind == "warm" || o.Kind == "regroup" || o.Kind == "socialize")
		{
			const char* tail = o.Kind == "sleep" ? "wait 20" : o.Kind == "warm" ? "wait 10" : o.Kind == "regroup" ? "wait 8" : "wait 6";
			Wait(go, sizeof go, o.Where, tail);
			if (!Order(m, go)) return false;
			m.Job = o.Kind;
			m.Detail = o.Target;
			if (o.Kind == "sleep" && m.Mind.Current.Kind != "sleep") Say(m, "lies down to sleep");
			return true;
		}
		if (o.Kind == "tool")
		{
			Wait(go, sizeof go, o.Where, Workshops::CraftWait(Context(), m, o.Target).c_str());   // TL1: the recipe's seconds at its pace ("wait 1" without them)
			if (!Order(m, go)) return false;
			m.Job = "craft";
			m.Detail = o.Target;
			Say(m, "goes to the camp to make a " + o.Target);
			return true;
		}
		if (o.Kind == "deposit" || o.Kind == "fire")
		{
			Wait(go, sizeof go, o.Where, "wait 1");
			if (!Order(m, go)) return false;
			m.Job = o.Kind;
			m.Detail = o.Kind == "deposit" ? o.Target : std::string();   // (H18: "" = the main store, else a stockpile)
			if (o.Kind == "deposit") Say(m, "carries " + std::to_string(Carried(*m_Items, bag)) + " things to " + (o.Target.empty() ? std::string("the store") : o.Target[0] == '@' ? "the store at " + o.Target.substr(1) : o.Target));
			else Say(m, "goes to light the campfire");
			return true;
		}
		if (o.Kind == "stoke")
		{
			// it carries a piece of wood from the store unless it has one already (not what a building site waits for: Burnable)
			std::string fuel = Burnable(bag);
			if (fuel.empty())
			{
				fuel = Burnable(m_Store);
				if (fuel.empty() || m_Store.Transfer(*m_Items, bag, fuel, 1) != 1) return false;
			}
			Wait(go, sizeof go, o.Where, ("wait 1 | ability Stoke " + Underscored(Config.FireName) + " | wait 1").c_str());
			if (!Order(m, go)) return false;
			m_Claims.Claim(Config.FireName, m.Name);
			m.Job = "stoke";
			m.Detail = Config.FireName;
			Say(m, "takes " + fuel + " to feed the campfire");
			return true;
		}
		if (o.Kind == "experiment")
		{
			const TechDef* tech = m_Knowledge.Techs() ? m_Knowledge.Techs()->Find(o.Target) : nullptr;
			if (!tech) return false;
			const ResearchSeats::Seat seat = ResearchSeats::Free(Context(), m);   // T380 (the option's: the same state); at the camp a try may last longer
			const float seconds = ResearchSeats::Seconds(Context(), seat, tech->Discovery.Seconds);
			Wait(go, sizeof go, seat.Found() ? seat.Where : o.Where, ("wait " + std::to_string(std::max(1, static_cast<int>(std::lround(seconds))))).c_str());
			if (!Order(m, go)) return false;
			m.Job = "experiment";
			m.Detail = o.Target;
			TribeContext ctx = Context();
			ResearchSeats::Sit(ctx, m, seat);
			Say(m, "sits down at " + (seat.Found() ? seat.Building : std::string("the camp")) + " to work out " + m_Knowledge.Name(o.Target));
			return true;
		}
		if (o.Kind == "explore")
		{
			Wait(go, sizeof go, o.Where, "wait 1");
			if (!Order(m, go)) return false;
			m.Job = "explore";
			m.Detail = o.Target;
			++m.Mind.ExploreCount;
			Say(m, "goes to look for " + o.Target + " at " + std::to_string(static_cast<int>(o.Where.x)) + ", " + std::to_string(static_cast<int>(o.Where.y)));
			return true;
		}
		if (o.Kind == "gather")
		{
			const MemoryEntry* e = m.Mind.Memory.Find(o.Target);
			if (!e) return false;
			const std::string kind = e->Kind;
			const auto def = m_Defs.find(kind);
			const glm::vec2 pos = Where(m);
			const bool fresh = m_Time - e->Seen <= static_cast<double>(Config.Exploration.FreshSeconds) && e->Amount != 0 && !e->Heard;
			const float gap = glm::distance(pos, e->Pos);
			if (!fresh && gap > 3.5f)
			{
				// Not seen lately: walk up to it first and look, so nothing is planned from an old amount.
				const glm::vec2 away = glm::normalize(pos - e->Pos);
				Wait(go, sizeof go, e->Pos + away * 2.0f, "wait 0.1");
				if (!Order(m, go)) return false;
				m_Claims.Claim(o.Target, m.Name);
				m.Job = "approach";
				m.Detail = o.Target;
				Say(m, "heads for " + o.Target + " to see how it is");
				return true;
			}
			const AbilitySystemComponent* node = m_Gameplay->Find(o.Target);
			if (!node) { m.Mind.Memory.Forget(o.Target); return false; }
			const int amount = ResourceSystem::Amount(*node);
			if (amount <= 0)
			{
				m.Mind.Memory.Observe({ e->Name, e->Kind, e->Pos, 0, m_Time, false });
				return false;
			}
			const int per = def == m_Defs.end() ? 1 : std::max(1, def->second.PerGather);
			const AbilitySystemComponent* asc = m_Gameplay->Find(m.Name);
			const float vigor = asc && asc->Attributes().Has(NeedName::Vigor) ? asc->Attribute(NeedName::Vigor) : 1.0f;
			// H7: its aptitude for the family of the node gives more gathers per trip and less time between them (data: SkillRules Yield, Speed)
			const std::string family = SkillFamilyOf(kind);
			const float skill = SkillEffect(m.Skills, Config.Work.Skills, family, IsProfession(m, family));
			const int most = std::max(1, static_cast<int>(std::lround(static_cast<float>(Config.Economy.Swings) * vigor * (1.0f + Config.Work.Skills.Yield * skill))));
			const int swings = std::max(1, std::min(most, (amount + per - 1) / per));
			const std::string ability = def != m_Defs.end() && !def->second.Ability.empty() ? def->second.Ability : AbilityFor(kind);
			char pause[32] = "wait 1";
			const float pace = WorkPace(m, family);   // H9: children and elders work slower, strong arms faster (genes)
			if (skill > 0.0f || pace != 1.0f) std::snprintf(pause, sizeof pause, "wait %.2f", 1.0 / ((1.0 + static_cast<double>(Config.Work.Skills.Speed * skill)) * static_cast<double>(pace)));
			std::string text;
			for (int i = 0; i < swings; ++i)
				text += std::string(i ? " | " : "") + "ability " + ability + " " + Underscored(o.Target) + " | " + pause;
			if (!Order(m, text)) return false;
			m.WorkKind = kind;
			m.WorkStart = def != m_Defs.end() ? bag.Count(def->second.Item) : 0;
			m_Claims.Claim(o.Target, m.Name);
			m.Job = "gather";
			m.Detail = o.Target;
			Say(m, "goes to " + o.Target + " (" + ability + ")");
			return true;
		}
		if (const int settled = ExecuteSettlement(m, o); settled >= 0) return settled > 0;
		if (!m_Extensions.empty())   // T10 K5: an option of an extension (GB/Game/TribeExtension.h), last of the chain before the default
		{
			TribeContext ctx = Context();
			for (const auto& e : m_Extensions)
			{
				bool handled = false;
				const bool given = e->Execute(ctx, m, o, handled);
				if (handled) return given;
			}
		}
		// rest
		{
			const std::string reason = [&]()
			{
				std::string r;
				const TribeContext ctx = Context();   // T10 K7: one for every kind
				for (const auto& [kind, def] : m_Defs)
				{
					if (RoleWeight(m, kind) < 0.5f) continue;
					r += (r.empty() ? "" : "; ") + m_Perception.WhyNot(ctx, m, kind);
				}
				return r;
			}();
			if (m.Detail != "nothing to do") Say(m, "has nothing to do and rests: " + reason);
			m.Why = reason;
			m.Job = "rest";
			m.Detail = "nothing to do";
			m.Mind.Orders.clear();
			return true;
		}
	}

	// ------------------------------------------------------------------ what a finished job leaves
	void Tribe::Eat(TribeMember& m)
	{
		AbilitySystemComponent* asc = m_Gameplay->Find(m.Name);
		// N1b: what it carries first, then its household's pantry, then the clan's store
		const Household* household = HouseholdOf(m.Name);
		const auto pantry = household ? m_Econ.Pantries.find(household->Id) : m_Econ.Pantries.end();
		std::string carried = FirstFood(m.Body->Bag());
		if (carried.empty() && pantry != m_Econ.Pantries.end())
			if (const std::string home = FirstFood(pantry->second); !home.empty() && pantry->second.RemoveOldest(home, 1) == 1) carried = home;   // (eaten: taken now, as from the bag)
		const bool fromHome = !carried.empty() && FirstFood(m.Body->Bag()) != carried;
		// T255: the store's food where it went to eat ("store@<building>": that building's; else the fire's, the whole store while it has none)
		const std::string shed = m.Detail.rfind("store@", 0) == 0 ? m.Detail.substr(6) : std::string();
		std::string stored = carried.empty() ? FirstFood(m_Colony->Stores.At(*this, shed)) : std::string();
		if (!fromHome && shed.empty()) ChooseMeal(m, carried, stored);   // social life: a varied meal from the store when it can (TribeSocial.cpp)
		const bool ate = fromHome || (!carried.empty() && m.Body->Bag().RemoveOldest(carried, 1) == 1) || (!stored.empty() && m_Store.RemoveOldest(stored, 1) == 1);   // the oldest (E6)
		if (ate && carried.empty() && !shed.empty()) m_Colony->Stores.Take(shed, stored, 1);
		if (ate)
		{
			++m.Meals;
			if (asc)
			{
				SatisfyNeed(*asc, NeedName::Hunger, static_cast<float>(Config.Needs.FoodHunger));
				SatisfyNeed(*asc, NeedName::Thirst, MealLog::Thirst(Config.Social.Diet, Config.Social.On, Config.Needs.FoodThirst, carried.empty() ? stored : carried));   // D112: the food's own (P-A1)
			}
			Ate(m, carried.empty() ? stored : carried);   // social life: what it sates and the variety of the diet (TribeSocial.cpp)
			const std::string eaten = carried.empty() ? stored : carried, from = MealLog::Source(fromHome, !carried.empty(), shed);   // T277 (GB/Game/MealLog.h)
			const float sated = MealLog::Nutrition(Config.Social.Diet, Config.Social.On, Config.Needs.FoodHunger, eaten);
			m_Colony->Meals.Record(eaten, from, sated);
			if (fromHome) HomeMeals::Ate(*this, m);   // T372: "eats at home" when its house dines (GB/Game/HomeMeals.h)
			if (m_Telemetry) EmitEvent("ate", m.Name, eaten, from, "eats " + eaten + " from the " + from + " (" + std::to_string(static_cast<int>(std::lround(sated))) + " nutrition)");
			if (m.Hungry) Say(m, "eats again");
			if (carried.empty()) SharedFood(m);   // what another brought (H10)
		}
		else if (!m.Hungry) Say(m, "is hungry: there is nothing to eat");
		m.Hungry = !ate;
	}

	void Tribe::Drink(TribeMember& m)
	{
		AbilitySystemComponent* asc = m_Gameplay->Find(m.Name);
		if (!asc) return;
		int units = 0;
		while (asc->Attribute(NeedName::Thirst) <= 100.0f - static_cast<float>(Config.Needs.WaterThirst) * 0.7f && m.Body->Bag().Remove("water", 1) == 1)
		{
			SatisfyNeed(*asc, NeedName::Thirst, static_cast<float>(Config.Needs.WaterThirst));
			++units;
		}
		if (units) Say(m, "drinks");
	}

	// T396: at the end of a walk to the shore: only where it got to (a walk that failed drank nothing, as a deposit leaves nothing)
	void Tribe::DrinkAtShore(TribeMember& m)
	{
		AbilitySystemComponent* asc = m_Gameplay->Find(m.Name);
		if (!asc || !m.Body || !m_Items) return;
		if (HasFailed(m)) return;   // (Finish said why, and keeps it from the shore for a while)
		if (!ShoreWater::AtWater(*m.Body, Where(m), Config.Economy.Shore))
		{
			auto& away = m.Unreachable["shore"];   // it stopped short of the water: not there again for a while, as a walk that failed
			away.first = m_Time + 120.0 * static_cast<double>(1 << std::min(away.second, 5));
			++away.second;
			Say(m, "could not get to the water");
			return;
		}
		m.Unreachable.erase("shore");
		ShoreWater::Drink(*asc, m.Body->Bag(), *m_Items, Config.Economy.Shore, Config.Needs.WaterThirst);
		Say(m, "drinks at the river");
		if (m_Telemetry)
		{
			char at[48];
			std::snprintf(at, sizeof at, "%.0f, %.0f", static_cast<double>(Where(m).x), static_cast<double>(Where(m).y));
			EmitEvent("drank", m.Name, "shore", at, "drinks at the river");
		}
	}

	// The chain (T10 K5): the common prologue; the core's; economy, conflict, social, data needs; craft, fire, eat, drink, expedition/migrate, outside; trails, settlement; sleep/warm/regroup/socialize/explore; the extensions'.
	void Tribe::Finish(TribeMember& m)
	{
		Inventory& bag = m.Body->Bag();
		const std::string job = m.Job;
		m.Job.clear();
		m.Why.clear();
		m.Mind.Orders.clear();
		std::string reason = job != "rest" && HasFailed(m) ? WhyFailed(m) : std::string();
		// a gather queues its swings at once: the one after the node's last unit fails "Depleted". That is the trip done, not a fault (it counted
		// as "empty" and the member was cross with whoever emptied it, itself included: 85% of the gathers looked failed)
		bool emptiedIt = false;
		if (job == "gather" && reason.find("Depleted") != std::string::npos)
			if (const auto def = m_Defs.find(m.WorkKind); def != m_Defs.end() && bag.Count(def->second.Item) > m.WorkStart)
			{
				emptiedIt = true;
				reason.clear();
			}
		// F7: the Build orders still queued when the phase (or the building) ends fail "needs Building.Ready": the work is done, not a fault
		const bool phaseOver = job == "build" && HasFailed(m) && !SiteWorkable(m.Detail);
		if (phaseOver) reason.clear();
		if (!job.empty() && job != "rest")   // T388: the trips that could not get there, in a row (the "stuck" alert of the player's clan; nothing else reads it). Any
		{                                    // other end halves the run: one walled in still does a few things where it stands (D94: Dan, 211 in a run with an "ok"
			                                 // talk among them), a free one ends it in a few. Only the failures to get there count: with every failure counted, 7
			                                 // healthy people of the D94 game passed 5 for a moment (a craft, a gather that failed where they stood)
			const bool failed = HasFailed(m) && !emptiedIt && !phaseOver && reason.find("Depleted") == std::string::npos;
			const bool away = failed && (reason.find("reach") != std::string::npos || reason.find("headway") != std::string::npos || reason.find("get next to") != std::string::npos);
			m.FailRun = away ? m.FailRun + 1 : m.FailRun / 2;
			if (away)   // where: the building or the node it was going to (a store's "store@<b>" or "@<b>": the building); else the camp (a talk, a try, its bed)
			{
				std::string to = m.Detail.rfind("store@", 0) == 0 ? m.Detail.substr(6) : m.Detail.rfind('@', 0) == 0 ? m.Detail.substr(1) : m.Detail;
				m.FailedTo = !to.empty() && m_Entities && m_Entities->FindByName(to) != NullEntity ? to : std::string("the camp");
			}
		}
		if (m_Telemetry && !job.empty() && job != "rest")   // how every task ended: the base of the loops and repetitions the analysis looks for (a rest is no task: the samples show who idles)
		{
			const char* result = reason.empty() ? (job != "rest" && HasFailed(m) && !emptiedIt && !phaseOver ? "failed" : "ok") : reason.find("Depleted") != std::string::npos ? "empty" : reason.find("cannot get next to") != std::string::npos ? "unreachable" : "failed";
			EmitEvent("task_end", m.Name, job, result, m.Detail + (reason.empty() ? std::string() : ": " + reason));
			TelemetryTask task;
			task.Clan = m_Telemetry.Clan();
			task.Member = m.Name;
			task.Kind = job;
			task.Target = m.Detail;
			task.Start = m.Mind.Current.Since;   // when the commitment it belongs to began
			task.End = m_Time;
			task.Result = result;
			task.Reason = reason;
			m_Telemetry.Sink()->Task(task);
		}
		if (emptiedIt)   // it took the last of it: it remembers the node empty (it regrows), and nobody is to blame
		{
			if (const MemoryEntry* e = m.Mind.Memory.Find(m.Detail)) m.Mind.Memory.Observe({ e->Name, e->Kind, e->Pos, 0, m_Time, false });
		}
		else if (!reason.empty() && job == "gather" && reason.find("Depleted") != std::string::npos)   // someone (or the rabbits) emptied it on the way: not a fault
		{
			if (const MemoryEntry* e = m.Mind.Memory.Find(m.Detail)) m.Mind.Memory.Observe({ e->Name, e->Kind, e->Pos, 0, m_Time, false });
			Say(m, "finds " + m.Detail + " empty");
			Quarrel(m, m.Detail);   // someone else took it (H10)
		}
		else if (!reason.empty() && (job == "approach" || job == "gather" || job == "drink"))   // cannot get next to it, or cannot reach it (a gather too: tried again at once it failed on the same step, thousands of times; telemetry showed 540 in a row on one fiber grass) (trees and bushes in the way): treat it as empty for a while instead of trying again at once
		{
			if (job != "drink")   // (a well is not emptied: it is just out of reach for now)
				if (const MemoryEntry* e = m.Mind.Memory.Find(m.Detail)) m.Mind.Memory.Observe({ e->Name, e->Kind, e->Pos, 0, m_Time, false });
			{
				auto& away = m.Unreachable[m.Detail];   // not that one again for 2 minutes, doubling each time it fails (up to an hour)
				away.first = m_Time + 120.0 * static_cast<double>(1 << std::min(away.second, 5));
				++away.second;
			}
			Say(m, "cannot get next to " + m.Detail + ": " + reason);
		}
		else if (!reason.empty() && job == "explore") Say(m, "cannot get to " + m.Detail + " ground: " + reason);   // a lake or a cliff in the way: it tries another way next time
		else if (job == "build" && HasFailed(m) && !SiteWorkable(m.Detail)) {}   // the phase ended (or the building stands) under its last Build: not a fault (H8)
		else if (job != "rest" && HasFailed(m) && !emptiedIt)   // (a rest has no orders: an old failure would count again every half second)
		{
			++m.Failures;
			{
				auto& again = m.Unreachable["job:" + job];   // the same job failing again and again waits longer each time (3 s, 6 s... up to 96 s); a long calm forgets it
				if (m_Time > again.first + 300.0) again.second = 0;
				again.first = m_Time + 3.0 * static_cast<double>(1 << std::min(again.second, 5));
				++again.second;
			}
			if (job != "gather") { m.HasSpot = false; ++m.SpotTries; }   // the place it was sent to cannot be reached: choose another next time
			Say(m, "could not finish " + job + (m.Detail.empty() ? "" : " " + m.Detail) + (WhyFailed(m).empty() ? "" : " (" + WhyFailed(m) + ")"));
		}
		if (job == "gather")
		{
			m_Claims.Release(m.Detail);
			// what it gathered on this trip is what it practised (H7)
			if (const auto def = m_Defs.find(m.WorkKind); def != m_Defs.end())
			{
				const int gathered = bag.Count(def->second.Item) - m.WorkStart;
				if (gathered > 0)
				{
					Practise(m, "gather", m.WorkKind, static_cast<float>(gathered));
					m_LastWorker[m.Detail] = m.Name;
					Worked(m);   // side by side with others: closer to them (H10)
					if (m_Outside.Gathered) m_Outside.Gathered(*this, m, m.Detail, gathered);   // H13: whose land it was on
					if (const Job* held = m_Board.ClaimOf(m.Name); held && held->Kind == "gather" && held->Target == def->second.Item) m_Board.Progress(m.Name, 0.0f, m_Time);
					TribeContext ctx = Context();
					m_Colony->Designations.Gathered(ctx, m);   // T270: a mark's claim stays alive
					m_Colony->WorkTable.Posts().Gathered(ctx, m, def->second.Item, gathered);   // T431: the bar of its post (only with a post)
				}
			}
			m.WorkKind.clear();
			m.WorkStart = 0;
			if (reason.empty())
				if (const MemoryEntry* e = m.Mind.Memory.Find(m.Detail)) Witnessed(m, std::string(), e->Kind);   // others see how it works a node of a technology
		}
		else if (job == "experiment")
		{
			const bool seated = !ResearchSeats::SeatOf(Context(), m.Name).empty();   // T380: a try at the camp also waits longer for the next one
			TribeContext ctx = Context();
			ResearchSeats::Stand(ctx, m);   // T380
			if (!HasFailed(m))
			{
				Tell(m_Knowledge.Experiment(m.Name, m_Time, m_Store, bag, *m_Recipes, UseLearning::Pace(*this, m)));   // T181: curiosity speeds it
				if (PostDuty::NoWait(ctx, m)) m_Knowledge.ClearNextTry(m.Name, m_Time);   // T431: the researcher on its hours does not wait (PostDuty.h)
				else if (!seated) m_Knowledge.SlowNextTry(m.Name, m_Time, ResearchSeats::Seconds(Context(), ResearchSeats::Seat{}, 1.0f));
				else if (!ResearchSeats::PostOf(Context(), m.Name).empty()) m_Knowledge.ClearNextTry(m.Name, m_Time);   // D103: an assigned researcher does not wait
				Practise(m, "craft", "craft", 1.0f);   // trying a recipe is crafting practice (H7)
			}
			Share(m);
		}
		else if (job == "stoke")
		{
			m_Claims.Release(Config.FireName);
			if (!HasFailed(m))
			{
				Say(m, "feeds the campfire (fuel " + std::to_string(static_cast<int>(std::lround(FireFuel()))) + ")");
				ClanEvent("stoke");
				Practise(m, "stoke", "stoke", 1.0f);
				if (const Job* held = m_Board.ClaimOf(m.Name); held && held->Kind == "stoke") m_Board.Progress(m.Name, 1.0f, m_Time);
			}
		}
		else if (job == "approach")
		{
			m_Claims.Release(m.Detail);
			m_Perception.Look(Context(), m);   // it is next to the node now: what it sees is what is there
		}
		else if (job == "deposit")
		{
			const bool atCamp = m.Detail.empty() || m.Detail == "hauled";
			const std::string shed = m.Detail.find('@') == std::string::npos ? std::string() : m.Detail.substr(m.Detail.find('@') + 1);   // T255: a store building
			StoreLayout::Place building;
			const bool inShed = !shed.empty() && ClanStores::Find(*this, shed, building);
			const Stockpile* pile = atCamp || !shed.empty() ? nullptr : FindStockpile(m.Detail);
			// only where it got to: a trip that failed left the things in the store all the same, from wherever the member stood (T255: at the
			// store building it was carried to, not 9 m from the fire)
			const glm::vec2 there = inShed ? building.Pos : pile ? pile->Pos : Config.Economy.Camp;
			if ((!shed.empty() && !inShed) || glm::distance(Where(m), there) > (inShed ? building.Reach : pile ? kReachStore : 9.0f))
				Say(m, "could not get to " + (atCamp ? std::string("the store") : inShed ? shed : m.Detail) + ": it keeps what it carries");
			else
			{
				const int moved = DepositAt(m, m.Detail);   // H18: the main store or a stockpile (TribeEconomy.cpp)
				m.Deposited += moved;
				Say(m, "leaves " + std::to_string(moved) + " in " + (atCamp ? std::string("the store") : inShed ? "the store at " + shed : m.Detail));
				if (atCamp || inShed) HandOut(m, shed);   // at the camp or a store building: a better tool or a basket from what lies there
			}
			Share(m);
		}
		else if (FinishEconomy(m, job)) {}   // H18: "make", "farm", "haul" (TribeEconomy.cpp)
		else if (FinishConflict(m, job)) {}   // H14: "hunt", "recover", "care" (TribeConflict.cpp)
		else if (FinishSocial(m, job)) {}   // social life: "talk", "rite", "snare" (TribeSocial.cpp)
		else if (FinishDataNeed(m, job)) {}   // V5: the verb of a need of the packs (TribeNeeds.cpp)
		else if (job == "craft")
		{
			const std::set<std::string> known = m_Knowledge.KnownRecipes(m.Name, *m_Recipes);   // H11: only what it knows how to make
			const std::set<std::string>* gate = m_Knowledge.Gated() ? &known : nullptr;
			if (m_Recipes->Craft(*m_Items, m_Store, m.Detail, CraftStation(m.Detail), gate))   // (H8: at the station there is: the camp's, or a building's)
			{
				Witnessed(m, m.Detail, std::string());
				m_Store.Transfer(*m_Items, bag, m.Detail, 1);
				if (AbilitySystemComponent* asc = m_Gameplay->Find(m.Name)) ResourceSystem::SyncTools(*asc, bag, *m_Items);   // the new tool counts at once
				++m.Made;
				Say(m, "makes a " + m.Detail + " and takes it");
				ClanEvent("craft");
				Practise(m, "craft", "craft", 1.0f);
				if (const Job* held = m_Board.ClaimOf(m.Name); held && held->Kind == "craft") { m_Board.Progress(m.Name, 1.0f, m_Time); m_Board.Release(m.Name); }
			}
			else Say(m, "cannot make the " + m.Detail + ": " + m_Recipes->WhyNot(*m_Items, m_Store, m.Detail, CraftStation(m.Detail), gate));
			Share(m);
		}
		else if (job == "fire")
		{
			m_Store.Transfer(*m_Items, bag, "wood", 4);
			m_Store.Transfer(*m_Items, bag, "stone", 3);
			if (m_Knowledge.CanMake(m.Name, "campfire") && m_Recipes->Craft(*m_Items, bag, "campfire", ""))
			{
				Witnessed(m, "campfire", std::string());
				bag.Remove("campfire", 1);
				BuildFire(Config.FireHeat);   // the kit's wood is the first fuel: it burns FireSeconds
				++m.Made;
				Say(m, "lights the campfire");
				ClanEvent("fire");
				Practise(m, "fire", "fire", 1.0f);
				if (const Job* held = m_Board.ClaimOf(m.Name); held && held->Kind == "fire") { m_Board.Progress(m.Name, 1.0f, m_Time); m_Board.Release(m.Name); }
			}
			else
			{
				// give back what was taken
				bag.Transfer(*m_Items, m_Store, "wood", 4);
				bag.Transfer(*m_Items, m_Store, "stone", 3);
				Say(m, "cannot build the campfire: " + (m_Knowledge.CanMake(m.Name, "campfire") ? m_Recipes->WhyNot(*m_Items, bag, "campfire", "") : "does not know how"));
			}
		}
		else if (job == "eat")
		{
			Eat(m);
			Share(m);
		}
		else if (job == "drink" && m.Detail == "shore") DrinkAtShore(m);   // T396 (GB/Game/ShoreWater.h)
		else if (job == "drink") Drink(m);
		else if (job == "expedition" || job == "migrate") FinishExplore(m, job);   // H12 (TribeExplore.cpp)
		else if (IsOutside(job)) { if (m_Outside.Finish) m_Outside.Finish(*this, m, job); }   // H13 (Clans.cpp)
		else if (FinishTrails(m, job)) {}   // T5c: "pave" (Trails.cpp)
		else if ([&] { TribeContext c = Context(); return m_Colony->Works.Finish(c, m, job); }()) {}   // "earthwork" (Earthworks.cpp)
		else if (FinishSettlement(m, job)) {}
		else if (job == "sleep" || job == "warm" || job == "regroup" || job == "socialize" || job == "explore")
		{
			Share(m);
			// F2: a search that found nothing makes the clan wait before it looks for that again (110 trips after a wild grain the valley does not have)
			if (job == "explore")
			{
				const auto def = m_Defs.find(m.Detail);
				const std::string item = def != m_Defs.end() ? def->second.Item : m.Detail;
				// found: a place of it on the home ground, as the search asked (F4 looks again for what it knows only far away: with "any place
				// anywhere" here the wait was undone at every return, and a clan walked 119 searches for stone in three days)
				const bool found = def != m_Defs.end() ? KnowsNearHome(m, item) : m_Perception.Scan(Context(), m).count(m.Detail) > 0;
				auto& s = m_Perception.Searches()[item];
				if (found) s = { 0, 0.0 };
				else
				{
					s.second = m_Time + std::min(3600.0, 120.0 * static_cast<double>(1 << std::min(s.first, 5)));
					++s.first;
				}
			}
		}
		if (!m_Extensions.empty()) { TribeContext ctx = Context(); for (const auto& e : m_Extensions) e->Finish(ctx, m, job); }   // T10 K5: last of the chain, with Detail still set
		if (job != "rest") m.Detail.clear();
	}

	// The campfire is the fire pit of the interactives (Config.FireDef), built at the camp under the name Config.FireName, lit with `fuel` and burning
	// at the tribe's pace. Its ability system is made here (a scene loaded later brings it back from its component); the host's InteractiveSystem
	// picks it up on its next update. An older one of the same name goes (the visual-only campfire of saves from before the interactive).
	void Tribe::BuildFire(float fuel)
	{
		m_Fire = true;
		if (!m_Entities || !m_Gameplay) return;
		InteractiveDef def = DefaultInteractives().at("fire_pit");
		if (m_InteractiveDefs)
			if (const auto it = m_InteractiveDefs->find(Config.FireDef); it != m_InteractiveDefs->end() && it->second.Kind == "campfire") def = it->second;
		if (const EntityId old = m_Entities->FindByName(Config.FireName); old != NullEntity) m_Entities->Destroy(old);
		const EntityId id = BuildInteractive(*m_Entities, def, Config.FireName, NullEntity, { FirePos().x, Config.Economy.CampY, FirePos().y });
		Entity& e = *m_Entities->Find(id);
		const bool lit = fuel >= 1.0f;
		GameplayComponent& g = *e.Gameplay;
		g.Tags.erase(std::remove_if(g.Tags.begin(), g.Tags.end(), [](const std::string& t) { return t == "State.Unlit" || t == "State.Lit" || t == "State.Out"; }), g.Tags.end());
		g.Tags.push_back(lit ? "State.Lit" : "State.Out");
		for (GameplayAttribute& a : g.Attributes) if (a.Name == "Fuel") a.Value = std::min(std::max(fuel, a.Min), a.Max);
		g.Attributes.push_back({ "BurnSeconds", Config.Economy.FireSeconds / std::max(Config.FireHeat, 0.01f), 0.0f, 1e6f });
		for (const char* part : { " Flame", " Light" })
			if (const EntityId p = m_Entities->FindByName(e.Name + part); p != NullEntity) m_Entities->Find(p)->Active = lit;
		AbilitySystemComponent* a = m_Gameplay->Find(e.Name);   // reused when there is one: the interactives keep their listeners on it
		if (!a) a = m_Gameplay->Create(e.Name);
		a->FromComponent(g);
		m_WasBurning = lit;
	}

	// D116: the campfire that stands takes the clan's fire: the camp's centre moves so that the fire (FirePos) is on it, and every other campfire of
	// the clan comes down. Its site's two branches are the first fuel; a fire taken from an older campfire keeps what it had.
	void Tribe::WatchCampfire()
	{
		if (!m_Buildings || !m_Entities || !m_Gameplay) return;
		const PlacedList placed = Placements();   // (kept: `fire` points into it)
		const Placed* fire = ClanCampfire::ToLight(*placed.List, HasFire(), FirePos());
		if (!fire) return;
		const glm::vec2 at = fire->Pos;
		const std::string name = fire->Name;
		{ TribeContext ctx = Context(); ClanCampfire::PullDown(ctx, &at); }
		const float fuel = HasFire() ? FireFuel() : Config.FireHeat;
		Config.Economy.Camp = at - glm::vec2(1.5f, 0.0f);   // (FirePos is the camp + 1.5 m in x)
		if (ExplorationState& x = m_ExplorePart.State(); !x.Moves.empty()) x.Moves.back().To = Config.Economy.Camp;   // (the last move ends at the fire: SimQA's camp)
		if (m_ExplorePart.Height()) Config.Economy.CampY = m_ExplorePart.Height()(at.x, at.y);
		BuildFire(fuel);
		for (TribeMember& m : m_Members) { m.HasSpot = false; m.SpotTries = 0; }
		ClanEvent("fire");
		TellClan("lights the campfire at " + name + ": the camp gathers round it");   // ("lights the campfire": the words of the old way, editor_demo_h3 reads them)
	}

	std::string Tribe::Report() const
	{
		std::string s = "store:";
		for (const std::string& id : m_Items->Ids())
			if (const int n = m_Store.Count(id)) s += " " + id + " x" + std::to_string(n);
		if (m_Store.Stacks().empty()) s += " empty";
		s += !HasFire() ? "; no campfire yet\n" : FireBurning() ? "; the campfire is lit\n" : "; the campfire is out\n";
		for (const TribeMember& m : m_Members)
		{
			s += m.Name + " (" + m.Role + "): " + (m.Dead ? "dead of " + m.Cause : m.Job.empty() ? "idle" : m.Job + (m.Detail.empty() ? "" : " " + m.Detail))
				+ ", carried " + std::to_string(m.Deposited) + " to the store, made " + std::to_string(m.Made) + ", ate " + std::to_string(m.Meals) + (m.Hungry ? " (hungry)" : "") + (m.Why.empty() ? "" : " [" + m.Why + "]");
			const std::map<std::string, float> needs = NeedLevels(m);
			if (!needs.empty())
			{
				// a member may lack some of the needs (its ability system is still being filled): a missing one reads 0, never an exception
				auto level = [&](const char* n) { const auto it = needs.find(n); return static_cast<double>(it == needs.end() ? 0.0f : it->second); };
				char b[160];
				std::snprintf(b, sizeof b, ", hunger %.0f thirst %.0f rest %.0f warmth %.0f health %.0f", level(NeedName::Hunger), level(NeedName::Thirst), level(NeedName::Rest),
					level(NeedName::Warmth), level(NeedName::Health));
				s += b;
			}
			if (m.Failures) s += ", " + std::to_string(m.Failures) + " failed trips";
			if (!m.Skills.empty())   // H7: its aptitudes, the best first
			{
				std::vector<std::pair<std::string, float>> skills(m.Skills.begin(), m.Skills.end());
				std::stable_sort(skills.begin(), skills.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
				s += ", skills";
				for (const auto& [family, level] : skills) s += " " + family + " " + std::to_string(static_cast<int>(level));
			}
			if (const Job* held = m_Board.ClaimOf(m.Name)) s += ", job: " + held->Id;
			s += "\n";
		}
		if (m_Buildings) s += SettlementReport();
		return s;
	}

	// ------------------------------------------------------------------ saving
	std::string Tribe::ToJson() const
	{
		Json j;
		j["time"] = m_Time;
		j["clock"] = m_Clock;
		j["clockSet"] = m_ClockSet ? 1 : 0;
		j["think"] = m_Think;
		j["upkeep"] = m_UpkeepTimer;
		j["spoil"] = m_SpoilTimer;
		j["cursor"] = m_Cursor;
		j["sights"] = m_Perception.SightsTime();
		j["needTimer"] = m_NeedTimer;
		if (m_LodTimer != 0.0f) j["lod"] = m_LodTimer;   // the clock of the level of detail: abstract members walk otherwise, so a load must look at the viewer when the run did
		if (m_PlanTimer != 0.0f) j["plan"] = m_PlanTimer;   // the settlement planner's clock (its sites are entities, saved with the scene)
		if (m_Colony->PlayerClan) j["playerClan"] = 1;   // T388: the player's clan of the colony (its planner places nothing from a load's first tick: T376)
		j["fire"] = m_Fire ? 1 : 0;   // its state is the interactive's (tags and attributes, saved with the gameplay)
		j["camp"] = Json::array({ Config.Economy.Camp.x, Config.Economy.Camp.y, Config.Economy.CampY });
		j["store"] = Json::parse(m_Store.ToJson());
		if (!m_Colony->Stores.Empty()) j["stores"] = Json::parse(m_Colony->Stores.ToJson());   // T255 (an older save has none: everything lies by the fire)
		j["clan"] = Json::parse(m_Clan.ToJson());
		j["soundSeq"] = m_Perception.Sounds().LastSeq();
		Json claims = Json::object();
		for (const auto& [node, who] : m_Claims.All()) claims[node] = who;
		j["claims"] = claims;
		Json log = Json::array();
		for (size_t i = m_Journal.Lines().size() > 200 ? m_Journal.Lines().size() - 200 : 0; i < m_Journal.Lines().size(); ++i) log.push_back(m_Journal.Lines()[i]);
		j["log"] = log;
		j["board"] = Json::parse(m_Board.ToJson());   // H7 (an older save has none: the board starts empty and the skills at 0)
		j["boardTimer"] = m_WorkPart.BoardTimer();
		j["reviewTimer"] = m_WorkPart.ReviewTimer();
		j["explore"] = Json::parse(m_ExplorePart.State().ToJson());   // H12 (an older save has none: the clan knows no region and has sent nobody)
		j["society"] = Json::parse(m_Society.ToJson());   // H9 + H10 (an older save has none: the members are founders with their ages and genes from their names)
		j["campTimer"] = m_CampTimer;
		j["foodBy"] = m_FoodBy;
		Json workers = Json::object();
		for (const auto& [node, who] : m_LastWorker) workers[node] = who;
		j["lastWorker"] = workers;
		j["economy"] = Json::parse(m_Econ.ToJson());   // H18 (an older save has none: no fields, no stockpiles; its stacks are fresh)
		j["conflict"] = Json::parse(m_Conflict.ToJson());
		j["social"] = Json::parse(m_Social.ToJson());   // social life (an older save has none: moods at their start, no rites on the agenda)   // H14 (an older save has none: no threats, no raid; the fights themselves are the combat system's)
		if (Trails().Ready()) j["trails"] = Json::parse(Trails().ToJson());   // T5c (an older save has none: the ground is unworn)
		j["village"] = Json::parse(m_Village.ToJson());   // the village's grammar, axis and anchors (an older save has none: weighed again from what stands)
		Json members = Json::array();
		for (const TribeMember& m : m_Members)
			members.push_back(Json{ { "name", m.Name }, { "role", m.Role }, { "job", m.Job }, { "detail", m.Detail }, { "deposited", m.Deposited }, { "made", m.Made },
				{ "failures", m.Failures }, { "why", m.Why }, { "meals", m.Meals }, { "hungry", m.Hungry ? 1 : 0 }, { "dead", m.Dead ? 1 : 0 }, { "cause", m.Cause },
				{ "mind", Json::parse(m.Mind.ToJson()) }, { "skills", Json::parse(SkillsToJson(m.Skills)) }, { "workKind", m.WorkKind }, { "workStart", m.WorkStart } });
		for (size_t i = 0; i < m_Members.size(); ++i) if (m_Members[i].Player) members[i]["player"] = 1;   // H15 (only a player's says so)
		for (size_t i = 0; i < m_Members.size(); ++i) if (m_Members[i].FailRun > 0) { members[i]["failRun"] = m_Members[i].FailRun; members[i]["failedTo"] = m_Members[i].FailedTo; }   // T388 (only while a run lasts)
		j["members"] = members;
		if (!m_Colony->Orders.Empty()) j["orders"] = Json::parse(m_Colony->Orders.ToJson());   // T268 (only with a direct order in course)
		if (!m_Colony->Designations.Empty()) j["designations"] = Json::parse(m_Colony->Designations.ToJson());   // T270 (only with a mark or a queue of sites)
		if (!m_Colony->WorkTable.Empty()) j["priorities"] = Json::parse(m_Colony->WorkTable.ToJson());   // T306 (only with a table)
		if (!m_Colony->WorkTable.Posts().Empty()) j["posts"] = Json::parse(m_Colony->WorkTable.Posts().ToJson());   // T424 (only with a post)
		if (!m_Colony->Goals.Empty() || m_Colony->Goals.Seeded()) j["stock"] = Json::parse(m_Colony->Goals.ToJson());   // T307 (only with a goal; T464: or once the suggested ones were set)
		if (!m_Colony->Zones.Empty()) j["farmzones"] = Json::parse(m_Colony->Zones.ToJson());   // T280 (only with a zone)
		if (!m_Colony->Works.Empty()) j["earthworks"] = Json::parse(m_Colony->Works.ToJson());   // (only with a work)
		if (!m_Colony->Research.Empty()) j["research"] = Json::parse(m_Colony->Research.ToJson());   // T324 (only with a queue; T412: or a research post)
		if (!m_Colony->Modules.Empty()) j["modules"] = Json::parse(m_Colony->Modules.ToJson());   // TALLERES 10, prototype (only with a module)
		if (!m_Colony->Modules.NoHouses()) j["yards"] = Json::parse(m_Colony->Modules.HousesToJson());   // T367: sizes, closures, works on houses (only with one)
		if (!m_Colony->Choices.Empty()) j["recipeChoices"] = Json::parse(m_Colony->Choices.ToJson());   // TL4, prototype (only with a choice)
		if (!m_Colony->Shops.Empty()) j["workshops"] = Json::parse(m_Colony->Shops.ToJson());   // TL2 (only with a workshop at work)
		if (!m_Players.Players.empty() || !m_Players.Proposals.empty() || !m_Players.Aim.empty()) j["player"] = Json::parse(m_Players.ToJson());   // H15: standing and proposals
		for (const auto& e : m_Extensions)   // T10 K5: each extension's own key, only when it has one and something to keep (GB/Game/TribeExtension.h)
			if (const char* key = e->SaveKey())
			{
				Json s;
				e->Save(s);
				if (!s.is_null()) j[key] = std::move(s);
			}
		return j.dump();
	}

	std::vector<std::pair<std::string, std::string>> Tribe::SavedMembers(const std::string& json)
	{
		std::vector<std::pair<std::string, std::string>> out;
		const Json j = Json::parse(json, nullptr, false);
		if (j.is_discarded() || !j.is_object() || !j.contains("members") || !j["members"].is_array()) return out;
		for (const Json& m : j["members"])
			if (m.is_object()) out.emplace_back(m.value("name", std::string()), m.value("role", std::string()));
		return out;
	}

	bool Tribe::FromJson(const std::string& json, bool reissue)
	{
		const Json j = Json::parse(json, nullptr, false);
		if (j.is_discarded() || !j.is_object() || !j.contains("members") || !j["members"].is_array() || !j.contains("store") || !j.contains("clan")) return false;
		Inventory store;
		SpatialMemory clan;
		if (!store.FromJson(j["store"].dump()) || !clan.FromJson(j["clan"].dump())) return false;
		ClanStores stores;   // T255 (an older save has none)
		if (j.contains("stores") && !stores.FromJson(j["stores"].dump())) return false;
		JobBoard board;
		if (j.contains("board") && !board.FromJson(j["board"].dump())) return false;
		ExplorationState explore;
		if (j.contains("explore") && !explore.FromJson(j["explore"].dump())) return false;
		Society society = m_Society;   // (an older save keeps the founders AddMember made)
		if (j.contains("society") && !society.FromJson(j["society"].dump())) return false;
		EconomyState econ;
		if (j.contains("economy") && !econ.FromJson(j["economy"].dump())) return false;
		ConflictState conflict;
		if (j.contains("conflict") && !conflict.FromJson(j["conflict"].dump())) return false;
		SocialState social;   // (an older save has none)
		if (j.contains("social") && !social.FromJson(j["social"].dump())) return false;
		TrailState trails;   // T5c (an older save has none)
		if (j.contains("trails") && !trails.FromJson(j["trails"].dump(), Config.Trails)) return false;
		VillagePlan village;   // (an older save has none)
		if (j.contains("village") && !village.FromJson(j["village"].dump())) return false;
		PlayerSociety players;   // H15 (an older save has none)
		if (j.contains("player") && !players.FromJson(j["player"].dump())) return false;
		ColonyOrders orders;   // T268 (a save with no order in course has none)
		if (j.contains("orders") && !orders.FromJson(j["orders"].dump())) return false;
		ColonyDesignations designations;   // T270 (a save with no mark nor queue has none)
		if (j.contains("designations") && !designations.FromJson(j["designations"].dump())) return false;
		WorkPriorities work;   // T306 (a save with no table has none)
		if (j.contains("priorities") && !work.FromJson(j["priorities"].dump())) return false;
		if (j.contains("posts") && !work.Posts().FromJson(j["posts"].dump())) return false;   // T424 (a save with no post has none)
		StockGoals goals;   // T307 (a save with no goal has none)
		if (j.contains("stock") && !goals.FromJson(j["stock"].dump())) return false;
		FarmZones zones;   // T280 (a save with no zone has none)
		if (j.contains("farmzones") && !zones.FromJson(j["farmzones"].dump())) return false;
		Earthworks works;   // (a save with no work has none)
		if (j.contains("earthworks") && !works.FromJson(j["earthworks"].dump())) return false;
		ResearchQueue research;   // T324 (a save with no queue has none)
		if (j.contains("research") && !research.FromJson(j["research"].dump())) return false;
		HouseModules modules;   // TALLERES 10, prototype (a save with no module has none)
		if (j.contains("modules") && !modules.FromJson(j["modules"].dump())) return false;
		if (j.contains("yards") && !modules.HousesFromJson(j["yards"].dump())) return false;   // T367
		RecipeChoices choices;   // TL4, prototype (a save with no choice: every recipe allowed)
		if (j.contains("recipeChoices") && !choices.FromJson(j["recipeChoices"].dump())) return false;
		Workshops shops;   // TL2 (a save with none: no workshop at work)
		if (j.contains("workshops") && !shops.FromJson(j["workshops"].dump())) return false;
		std::vector<AgentMind> minds(m_Members.size());
		std::vector<bool> found(m_Members.size(), false);
		for (const Json& jm : j["members"])
		{
			if (!jm.is_object()) return false;
			for (size_t i = 0; i < m_Members.size(); ++i)
				if (m_Members[i].Name == jm.value("name", std::string()))
				{
					if (!jm.contains("mind") || !minds[i].FromJson(jm["mind"].dump())) return false;
					found[i] = true;
				}
		}
		// all checked: nothing above changed the tribe
		m_Store = store;
		m_Colony->Stores = std::move(stores);
		m_Clan = clan;
		m_Time = j.value("time", 0.0);
		m_Clock = j.value("clock", 0.0);
		m_ClockSet = j.value("clockSet", 0) != 0;
		m_Think = j.value("think", 0.0f);
		m_UpkeepTimer = j.value("upkeep", 0.0f);
		m_SpoilTimer = j.value("spoil", 0.0f);
		m_Cursor = j.value("cursor", static_cast<size_t>(0));
		m_Perception.SetSightsTime(j.value("sights", -1e9));
		m_NeedTimer = j.value("needTimer", 0.0f);
		m_LodTimer = j.value("lod", 0.0f);
		m_Board = std::move(board);
		m_ExplorePart.State() = std::move(explore);
		m_Econ = std::move(econ);
		m_Conflict = std::move(conflict);
		m_Social = std::move(social);
		ReplaceTrails(std::move(trails));
		m_Village = std::move(village);
		m_Players = std::move(players);
		m_Colony->Orders = std::move(orders);
		m_Colony->Designations = std::move(designations);   // T270
		work.SetActive(m_Colony->WorkTable.Active());   // T306 (the host's switch is not saved)
		m_Colony->WorkTable = std::move(work);
		m_Colony->Goals = std::move(goals);   // T307
		zones.SetPlayer(m_Colony->Zones.Player());   // T280 (the host's switch is not saved)
		m_Colony->Zones = std::move(zones);
		m_Colony->Works = std::move(works);
		m_Colony->Research = std::move(research);   // T324
		m_Colony->Modules = std::move(modules); m_Colony->Choices = std::move(choices); shops.Config = m_Colony->Shops.Config; m_Colony->Shops = std::move(shops);   // TALLERES 10, TL4 (prototype), TL2
		m_WorkPart.SetTimers(j.value("boardTimer", 0.0f), j.value("reviewTimer", 0.0f));
		m_Society = std::move(society);
		m_CampTimer = j.value("campTimer", 0.0f);
		m_FoodBy = j.value("foodBy", std::string());
		m_LastWorker.clear();
		if (j.contains("lastWorker") && j["lastWorker"].is_object())
			for (const auto& [node, who] : j["lastWorker"].items()) if (who.is_string()) m_LastWorker[node] = who.get<std::string>();
		m_PlanTimer = j.value("plan", 0.0f);   // (H8; a save from before has none)
		m_Colony->PlayerClan = j.value("playerClan", 0) != 0;   // T388 (an older save: the host sets it after the first tick)
		// (T181: an older save's "era" is ignored: there are no eras)
		m_Fire = j.value("fire", 0) != 0;
		if (j.contains("camp") && j["camp"].is_array() && j["camp"].size() == 3)
		{
			Config.Economy.Camp = { j["camp"][0].get<float>(), j["camp"][1].get<float>() };
			Config.Economy.CampY = j["camp"][2].get<float>();
		}
		m_Claims.Clear();
		if (j.contains("claims") && j["claims"].is_object())
			for (const auto& [node, who] : j["claims"].items()) if (who.is_string()) m_Claims.Claim(node, who.get<std::string>());
		m_Journal.Lines().clear();
		if (j.contains("log") && j["log"].is_array())
			for (const Json& l : j["log"]) if (l.is_string()) m_Journal.Lines().push_back(l.get<std::string>());
		m_Perception.Sounds().Clear();
		m_Perception.Sounds().SetSeq(j.value("soundSeq", static_cast<uint64_t>(0)));
		// A save from before the campfire was an interactive kept its own burning state: the fire pit is built from it, with the heat it had left
		// (what was put in and not burnt, and the rest of the current burn when it was burning).
		if (m_Fire && j.contains("burning") && m_Gameplay && !m_Gameplay->Find(Config.FireName))
		{
			const bool burning = j.value("burning", 0) != 0;
			const float timer = j.value("fireTimer", 0.0f), heat = j.value("fireHeat", 0.0f);
			const float left = heat + (burning ? Config.FireHeat * std::max(0.0f, 1.0f - timer / std::max(Config.Economy.FireSeconds, 0.01f)) : 0.0f);
			BuildFire(std::ceil(left - 0.001f));
		}
		m_WasBurning = FireBurning();
		for (const Json& jm : j["members"])
			for (size_t i = 0; i < m_Members.size(); ++i)
			{
				TribeMember& m = m_Members[i];
				if (!found[i] || m.Name != jm.value("name", std::string())) continue;
				m.Role = jm.value("role", m.Role);
				m.Job = jm.value("job", std::string());
				m.Detail = jm.value("detail", std::string());
				m.Deposited = jm.value("deposited", 0);
				m.Made = jm.value("made", 0);
				m.Failures = jm.value("failures", 0);
				m.FailRun = jm.value("failRun", 0);   // T388
				m.FailedTo = jm.value("failedTo", std::string());
				m.Why = jm.value("why", std::string());
				m.Meals = jm.value("meals", 0);
				m.Hungry = jm.value("hungry", 0) != 0;
				m.Dead = jm.value("dead", 0) != 0;
				m.Cause = jm.value("cause", std::string());
				m.Mind = std::move(minds[i]);
				m.Skills = jm.contains("skills") ? SkillsFromJson(jm["skills"].dump()) : SkillSet();
				m.WorkKind = jm.value("workKind", std::string());
				m.WorkStart = jm.value("workStart", 0);
				m.Player = jm.value("player", 0) != 0;   // H15
				if (m.Body) m.Body->SetGrowth(m_Society.Growth(Config.Society, m.Name));   // a child's actor comes back at its size (H9)
				if (reissue && !m.Dead && m.Body && !m.Player && !m.Job.empty() && m.Job != "rest")
				{
					std::string error;
					if (m.Mind.Orders.empty() || !Run(m, m.Mind.Orders, error)) { m_Claims.Release(m.Detail); m.Job.clear(); m.Mind.Orders.clear(); }
				}
			}
		for (const auto& e : m_Extensions)   // T10 K5: once the tribe is loaded; a save without the key gives a null value (the extension starts fresh)
			if (const char* key = e->SaveKey()) e->Load(j.contains(key) ? j[key] : Json());
		return true;
	}
}
