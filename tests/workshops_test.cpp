// TL1 + TL2 (documentation/01_diseno/TALLERES.md §2, §7.1): the time a batch takes (a recipe's seconds at the maker's pace; none: the old 4 s)
// and the building as a workshop (GB/Game/Workshops.h). Checked: with no workshop at work nothing changes and nothing is saved; a quern with a
// worker fills its input in one trip, makes batches in its seconds and leaves them in its output; what its input holds is reserved (another
// recipe that wants the same grain does not get it) unless the clan starves; the half batch and the workers save and load; `game workshop`'s
// line. TL3 + TL4: Cleo, with crafting at "-", works at the bench she is assigned to (TA-2) and only she (TA-3); a critical hunger cuts it; with
// nobody assigned anyone makes it as before; keep 5 is the clan's stock goal and stops at 5 with no loop of plan and refusal (lesson 22); count 2
// makes two and goes; pause makes nothing and says why; the worker, others and the orders save and load. CPU only, the stand-in bodies and
// village of clan_stores_test.
#include "GB/Log.h"
#include "GB/Game/ClanStores.h"
#include "GB/Game/FoodStock.h"
#include "GB/Game/StockGoals.h"
#include "GB/Game/StoreLayout.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/WorkPriorities.h"
#include "GB/Game/Workshops.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/Interactives.h"
#include "GB/Gameplay/Resources.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <sstream>

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
	}
	constexpr float dt = 1.0f / 20.0f;
}

using namespace GB;

// File-local (T51: several tests share one executable)
namespace
{
class FakeBody : public ITribeBody
{
public:
	FakeBody(const std::string& name, GameplayWorld& gameplay, EntityWorld& entities, glm::vec2 start) : m_Name(name), m_Gameplay(gameplay), m_Entities(entities), m_Pos(start) {}
	bool Busy() const override { return !m_Steps.empty(); }
	bool Failed() const override { return m_Failed; }
	glm::vec2 Position() const override { return m_Pos; }
	Inventory& Bag() override { return m_Bag; }
	void Teleport(const glm::vec2& p) override { m_Pos = p; m_Steps.clear(); m_Started = false; }
	bool Do(const std::string& tasks, std::string& error) override
	{
		m_Steps.clear();
		m_Failed = false;
		std::stringstream ss(tasks);
		std::string part;
		while (std::getline(ss, part, '|'))
		{
			std::stringstream ws(part);
			Step s;
			ws >> s.Kind;
			if (s.Kind == "goto") ws >> s.X >> s.Z;
			else if (s.Kind == "wait") ws >> s.Seconds;
			else if (s.Kind == "ability") { ws >> s.Ability >> s.Node; for (char& c : s.Node) if (c == '_') c = ' '; }
			else { error = "unknown task " + s.Kind; m_Steps.clear(); return false; }
			m_Steps.push_back(s);
		}
		m_Started = false;
		return true;
	}
	void Update(float step)
	{
		AbilitySystemComponent* me = m_Gameplay.Find(m_Name);
		ResourceSystem::SyncTools(*me, m_Bag, *m_Items);
		if (m_Steps.empty()) return;
		Step& s = m_Steps.front();
		if (!m_Started)
		{
			m_Started = true;
			if (s.Kind == "goto") { s.Seconds = glm::distance(m_Pos, glm::vec2(s.X, s.Z)) / 3.0f; m_Target = { s.X, s.Z }; }
			if (s.Kind == "ability")
			{
				const EntityId id = m_Entities.FindByName(s.Node);
				const glm::vec4 p = id == NullEntity ? glm::vec4(0.0f) : m_Entities.WorldMatrix(id)[3];
				s.Seconds = glm::distance(m_Pos, glm::vec2(p.x, p.z)) / 3.0f;
				m_Target = { p.x, p.z };
				s.Walking = true;
			}
		}
		if (s.Seconds > 0.0f) { s.Seconds -= step; if (s.Seconds > 0.0f) return; m_Pos = m_Target; }
		if (s.Kind == "ability" && s.Walking)
		{
			s.Walking = false;
			std::string why;
			if (!me->Activate(s.Ability, m_Gameplay.Find(s.Node), &why, s.Node)) { m_Failed = true; m_Steps.clear(); return; }
			return;
		}
		if (s.Kind == "ability" && me->AnyActive()) return;
		m_Steps.erase(m_Steps.begin());
		m_Started = false;
	}
	const ItemLibrary* m_Items = nullptr;
private:
	struct Step { std::string Kind, Ability, Node; float X = 0, Z = 0, Seconds = 0; bool Walking = false; };
	std::string m_Name;
	GameplayWorld& m_Gameplay;
	EntityWorld& m_Entities;
	glm::vec2 m_Pos, m_Target{ 0.0f };
	Inventory m_Bag{ 12, 0.0f };
	std::vector<Step> m_Steps;
	bool m_Started = false, m_Failed = false;
};

// A clan of four with a patch of resource nodes, a well and the four buildings no technology locks (as settlement_test's plain settlement).
struct Village
{
	Village()
	{
		for (const auto& [id, t] : Techs.Techs)
			for (const std::string& b : t.Buildings) Builds.Defs.erase(b);
		RegisterEraOneItems(Items, Recipes, Defs);
		RegisterResourceContent(Gameplay.Library, Defs);
		RegisterInteractiveContent(Gameplay.Library);
		RegisterBuildingContent(Gameplay.Library);
		BuildResourcePatch(Entities, glm::vec3(0.0f), Defs, 4);
		BuildInteractive(Entities, DefaultInteractives().at("well"), "Well", NullEntity, { 4.0f, 0.0f, -14.0f });
		const char* names[] = { "Ana", "Biel", "Cleo", "Dan" };
		const char* roles[] = { "forager", "woodcutter", "miner", "forager" };
		for (const char* n : names)
		{
			Entity& e = *Entities.Find(Entities.Create(n));
			e.Gameplay.emplace();
			e.Gameplay->Abilities = { "Chop", "Mine", "Gather", "PullFiber", "Collect", "Stoke", "DrawWater", "Build" };
		}
		Gameplay.Load(Entities);
		for (const char* n : names)
		{
			bodies.push_back(std::make_unique<FakeBody>(n, Gameplay, Entities, Camp));
			bodies.back()->m_Items = &Items;
		}
		auto bagOf = [this](const std::string& who) -> Inventory* { for (size_t i = 0; i < Tribe_.Members().size(); ++i) if (Tribe_.Members()[i].Name == who) return &bodies[i]->Bag(); return nullptr; };
		Resources.Bind(Gameplay, Defs, [this, bagOf](const std::string& who, const std::string& item, int n) { if (Inventory* b = bagOf(who)) b->Add(Items, item, n); });
		Fires.Items = &Items;
		Fires.Bind(Gameplay, [bagOf](const std::string& who, const std::string& item, int n) { Inventory* b = bagOf(who); return b ? b->Remove(item, n) : 0; },
			[this, bagOf](const std::string& who, const std::string& item, int n) { Inventory* b = bagOf(who); return b ? b->Add(Items, item, n) : 0; });
		Builds.Bind(Gameplay);
		Tribe_.Bind(Entities, Gameplay, Items, Recipes, Defs);
		Tribe_.SetBuildings(&Builds.Defs);
		Tribe_.Config.Economy.Camp = Camp;
		Tribe_.Config.Simulation.LogLines = 1000000;   // (the whole log is read)
		Tribe_.Config.PlanSeconds = 1e9f;              // (the planner does not start sites of its own: the test does)
		Tribe_.Store().Add(Items, "wood", 10);
		Tribe_.Store().Add(Items, "stone", 12);
		for (size_t i = 0; i < 4; ++i) Tribe_.AddMember(names[i], roles[i], bodies[i].get());
	}
	void Step()
	{
		Gameplay.Update(dt);
		Resources.Update(Gameplay, dt);
		for (auto& b : bodies) b->Update(dt);
		Resources.SyncVisuals(Gameplay, Entities);
		Fires.Update(dt, &Entities);
		Builds.Update(dt, &Entities);
		Tribe_.Update(dt);
	}
	bool Logged(const std::string& part) const
	{
		for (const std::string& l : Tribe_.Log()) if (l.find(part) != std::string::npos) return true;
		return false;
	}
	// for every item the buildings hold no more than the store
	bool LedgerWithinStore() const
	{
		for (const auto& [b, items] : Tribe_.Stores().Ledger())
			for (const auto& [id, n] : items) if (n <= 0 || Tribe_.Stores().InBuildings(id) > Tribe_.Store().Count(id)) return false;
		return true;
	}
	const glm::vec2 Camp{ 0.0f, -8.0f };
	ItemLibrary Items;
	RecipeBook Recipes;
	std::map<std::string, ResourceNodeDef> Defs;
	EntityWorld Entities;
	GameplayWorld Gameplay;
	ResourceSystem Resources;
	InteractiveSystem Fires;
	BuildingSystem Builds;
	TechTree Techs = DefaultTechs();
	Tribe Tribe_;
	std::vector<std::unique_ptr<FakeBody>> bodies;
};
}

int GBTest_workshops(int, char**)
{
	Log::Init();

	// ---- TL1: the time of a batch
	{
		Check(Workshops::BatchTime(60.0f, 4.0f, 0.0f, 0.4f, 0.0f) == 60.0f, "a recipe of 60 s takes 60 s at pace 1");
		Check(std::abs(Workshops::BatchTime(60.0f, 4.0f, 0.0f, 0.4f, 1.5f) - 37.5f) < 1e-3f, "and 37.5 s for a maker of its trade at aptitude 100 (x1.6)");
		Check(Workshops::BatchTime(0.0f, 4.0f, 0.0f, 0.4f, 1.5f) == 4.0f, "a recipe with no seconds takes the 4 s of always, whatever the aptitude");
		Check(std::abs(Workshops::BatchTime(0.0f, 4.0f, 2.0f, 0.4f, 0.0f) - 2.0f) < 1e-3f, "in an active workshop of speed 2 it takes half");
		ItemLibrary items;
		RecipeBook recipes;
		std::map<std::string, ResourceNodeDef> nodes;
		items.Add({ "wood", "Wood" });
		items.Add({ "plank", "Plank" });
		Check(LoadContent(R"({ "recipes": [ { "id": "slow", "inputs": { "wood": 1 }, "output": "plank", "seconds": 60 } ] })", items, recipes, nodes).empty(), "a recipe with seconds loads");
		Check(recipes.Find("slow") && recipes.Find("slow")->Seconds == 60.0f, "with its seconds");
		Check(ContentToJson(items, recipes, nodes).find("\"seconds\": 60") != std::string::npos, "and writes them back");
		Check(!LoadContent(R"({ "recipes": [ { "id": "bad", "inputs": { "wood": 1 }, "output": "plank", "seconds": 0 } ] })", items, recipes, nodes).empty(), "seconds 0 is refused");
		std::map<std::string, BuildingDef> defs;
		Check(LoadBuildings(R"({ "buildings": { "mill": { "phases": [ { "name": "a" } ], "station": "quern", "workshop": { "workers": 1, "input": 18, "output": 12,
			"bonus": [ { "tech": "threshing", "speed": 0.25 }, { "near": "granary", "within": 15, "speed": 0.1 } ] } } } })", defs).empty() && defs["mill"].Workshop.Input == 18, "a workshop loads");
		Check(BuildingsToJson(defs).find("\"workshop\"") != std::string::npos, "and writes back");
		std::map<std::string, BuildingDef> again;
		Check(LoadBuildings("{ \"buildings\": " + BuildingsToJson(defs) + " }", again).empty() && again == defs, "what it writes reads back the same");
		const auto yes = [](const std::string&) { return true; };
		Check(CheckWorkshops(defs, yes, yes, yes).size() == 1, "its near names no building: one problem at the end of the pack");
		std::map<std::string, BuildingDef> bad;
		Check(!LoadBuildings(R"({ "buildings": { "mill": { "phases": [ { "name": "a" } ], "workshop": { "workers": 0, "input": 1, "output": 1 } } } })", bad).empty(), "a workshop with no worker's place is refused");
		const std::map<std::string, BuildingDef> shipped = DefaultBuildings();
		Check(shipped.count("quern") && shipped.at("quern").Workshop.Any() && shipped.at("quern").Workshop.Input == 18 && shipped.at("quern").Workshop.Output == 12, "the shipped quern is a workshop (18 in, 12 out)");
	}

	// ---- M0: a village with no workshop at work saves nothing of it, and a recipe with no seconds takes production.seconds
	{
		Village v;
		for (int i = 0; i < static_cast<int>(60.0f / dt); ++i) v.Step();
		Check(v.Tribe_.Shops().Empty() && v.Tribe_.ToJson().find("\"workshops\"") == std::string::npos, "no workshop at work: nothing saved");
		const Recipe* plain = nullptr;
		for (const std::string& id : v.Recipes.Ids()) if (v.Recipes.Find(id)->Seconds <= 0.0f) { plain = v.Recipes.Find(id); break; }
		Check(plain && Workshops::BatchSeconds(v.Tribe_, v.Tribe_.Members()[0], *plain) == v.Tribe_.Config.Econ.Production.Seconds, "a recipe with no seconds: production.seconds");
		const std::string family = v.Tribe_.SkillFamilyOf("craft");
		Check(!family.empty(), "making trains a family of aptitude");
		v.Tribe_.Members()[0].Skills[family] = v.Tribe_.Config.Work.Skills.Max;
		Check(plain && Workshops::BatchSeconds(v.Tribe_, v.Tribe_.Members()[0], *plain) == v.Tribe_.Config.Econ.Production.Seconds, "even with aptitude 100");
		const Recipe* flour = v.Recipes.Find("flour");
		v.Tribe_.Members()[1].Skills[family] = 0.0f;   // pace 1: no aptitude of its own (the run so far may have trained some)
		Check(flour && flour->Seconds == 60.0f && Workshops::BatchSeconds(v.Tribe_, v.Tribe_.Members()[1], *flour) == 60.0f, "flour takes 60 s at pace 1");
		const float skilled = flour ? Workshops::BatchSeconds(v.Tribe_, v.Tribe_.Members()[0], *flour) : 0.0f;
		std::fprintf(stderr, "  flour at aptitude 100: %.2f s\n", static_cast<double>(skilled));
		Check(std::abs(skilled - 37.5f) < 1e-3f || std::abs(skilled - 60.0f / 1.4f) < 1e-3f, "and less with aptitude 100 (37.5 s in its trade, 42.9 s out of it)");
	}

	// ---- TL2: a quern with a worker
	{
		Village v;
		v.Builds.Defs["quern"] = DefaultBuildings().at("quern");
		std::string quern;
		Check(v.Tribe_.RaiseBuilding("quern", v.Camp + glm::vec2(8.0f, 2.0f), 0.0f, &quern).empty() && !quern.empty(), "a quern stands 8 m from the fire");
		Workshops::Site site;
		Check(Workshops::Find(v.Tribe_, quern, site), "it is a workshop");
		Check(!v.Tribe_.Shops().Active(v.Tribe_, quern), "inactive with no worker");
		v.Tribe_.Store().Add(v.Items, "grain", 30);
		v.Tribe_.Store().Add(v.Items, "berry", 60);   // (food enough: the reserve holds)
		v.Tribe_.Config.Econ.Production.Stock["flour"] = 8;   // the clan wants flour
		std::string why;
		Check(v.Tribe_.Shops().Assign(v.Tribe_, quern, "Ana", &why), "Ana is its worker");
		Check(v.Tribe_.Shops().Active(v.Tribe_, quern), "and it is active");
		int firstIn = -1, made = 0;
		bool tied = false, loose = false, within = true, open = false;
		double firstBatch = -1.0, started = -1.0;
		for (int i = 0; i < static_cast<int>(900.0f / dt) && made < 2; ++i)
		{
			v.Step();
			const int in = v.Tribe_.Stores().Held(Workshops::In(quern), "grain");
			if (firstIn < 0 && in > 0) { firstIn = in; started = v.Tribe_.Time(); }
			for (const auto& [id, job] : v.Tribe_.Board().Jobs())
			{
				tied = tied || id == "make flour@" + quern;
				loose = loose || id == "make flour";
			}
			within = within && Workshops::Violations(v.Tribe_).empty();
			if (v.Tribe_.Stores().Held(Workshops::Out(quern), "flour") > 0)
				open = open || v.Tribe_.Stores().Source(v.Tribe_, "flour", 1, v.Camp + glm::vec2(8.0f, 0.0f)) == Workshops::Out(quern);
			if (v.Tribe_.Economy().Made.count("flour") && v.Tribe_.Economy().Made.at("flour") / 2 > made)
			{
				made = v.Tribe_.Economy().Made.at("flour") / 2;
				if (firstBatch < 0.0) firstBatch = v.Tribe_.Time();
			}
		}
		Check(firstIn == 18, "the worker fills the input in one trip: 18 grain (six batches)");
		Check(tied && !loose, "the flour is posted tied to the quern, not loose");
		Check(made >= 2, "it makes batches");
		Check(v.Logged("makes 2 flour at " + quern), "at the quern (the log says so)");
		Check(v.Tribe_.Stores().Held(Workshops::Out(quern), "flour") > 0 || v.Logged("things at " + quern + " for the store"), "and leaves the flour in its output");
		Check(firstBatch > 0.0 && started > 0.0 && firstBatch - started >= 59.0, "a batch takes its 60 s");
		Check(within, "its places within their room");
		Check(open, "its output is open: the flour is taken there (ClanStores::Source)");
		const std::string status = v.Tribe_.Shops().Status(v.Tribe_, quern);
		std::fprintf(stderr, "  %s\n", status.c_str());
		Check(status.find("active; workers Ana") != std::string::npos && status.find("in grain") != std::string::npos && status.find("out ") != std::string::npos && status.find("batch") != std::string::npos,
			"game workshop shows its workers, input, output and batch");

		// the reserve: another recipe that wants the same grain does not get what the input holds
		const int inGrain = v.Tribe_.Stores().Held(Workshops::In(quern), "grain");
		Check(inGrain > 0, "the input still holds grain");
		v.Tribe_.Store().Remove("grain", v.Tribe_.Store().Count("grain") - inGrain);   // (only the quern's grain is left)
		Check(v.Tribe_.Shops().Reserved(v.Tribe_, "grain") == inGrain, "its grain is reserved");
		Inventory scratch;
		const Inventory& freeStore = v.Tribe_.Shops().Free(v.Tribe_, scratch);
		Check(freeStore.Count("grain") == 0, "nothing of it is free");
		Check(!v.Recipes.WhyNot(v.Items, freeStore, "parched_grain", "hearth").empty() && v.Recipes.WhyNot(v.Items, v.Tribe_.Store(), "parched_grain", "hearth").empty(),
			"parched grain at the hearth cannot be made from it (from the total it could)");
		std::map<std::string, int> stock{ { "grain", v.Tribe_.Store().Count("grain") } };
		v.Tribe_.Shops().Unreserve(v.Tribe_, stock);
		Check(stock["grain"] == 0, "nor does the plan count it");
		v.Tribe_.Store().Remove("grain", 1);   // a take that does not say where (Reconcile, in the next step, trims the input last)
		v.Step();
		Check(v.Tribe_.Stores().Held(Workshops::In(quern), "grain") <= v.Tribe_.Store().Count("grain"), "the ledger follows the total");

		// save and load: the workers and the half batch
		const std::string json = v.Tribe_.ToJson();
		const Workshops::Shop before = *v.Tribe_.Shops().Of(quern);
		const int inNow = v.Tribe_.Stores().Held(Workshops::In(quern), "grain");
		Check(json.find("\"workshops\"") != std::string::npos, "the workshop is saved");
		Check(v.Tribe_.FromJson(json, false) && v.Tribe_.Shops().Of(quern) && *v.Tribe_.Shops().Of(quern) == before, "and loads as it was");
		Check(v.Tribe_.Stores().Held(Workshops::In(quern), "grain") == inNow, "its input is in the ledger's save");
		Check(v.Tribe_.ToJson() == json, "and saves again the same text");

		// unless the clan starves: then the reserve of food is let go
		v.Tribe_.Store().Remove("berry", v.Tribe_.Store().Count("berry"));
		for (TribeMember& m : v.Tribe_.Members())
			if (m.Body) for (const ItemSlot& s : std::vector<ItemSlot>(m.Body->Bag().Stacks())) if (v.Tribe_.IsFood(s.Id)) m.Body->Bag().Remove(s.Id, s.Count);
		for (const ItemSlot& s : std::vector<ItemSlot>(v.Tribe_.Store().Stacks())) if (s.Id != "grain" && v.Tribe_.IsFood(s.Id)) v.Tribe_.Store().Remove(s.Id, s.Count);
		Check(FoodStock::Days(v.Tribe_) < 1.0f, "with only the quern's grain the clan has less than a day of food");
		Check(v.Tribe_.Shops().Reserved(v.Tribe_, "grain") == 0, "then the reserve of food is let go");

		// unassigned: inactive, its places let go (they lie by the fire), nothing more saved
		const int grain = v.Tribe_.Store().Count("grain");
		v.Tribe_.Shops().Unassign(v.Tribe_, quern, "Ana");
		for (int i = 0; i < static_cast<int>(10.0f / dt); ++i) v.Step();
		Check(!v.Tribe_.Shops().Active(v.Tribe_, quern) && v.Tribe_.Stores().Held(Workshops::In(quern), "grain") == 0 && v.Tribe_.Shops().Empty(), "with no worker it is as before");
		Check(v.Tribe_.Store().Count("grain") <= grain && v.Tribe_.ToJson().find("\"workshops\"") == std::string::npos, "its grain lies by the fire and nothing of it is saved");
	}

	// ---- TL3: workers and precedence. Cleo, with crafting at "-" in her table, works at the bench she is assigned to; a critical hunger cuts
	// it; with nobody assigned anyone makes the bench's recipes as before
	{
		Village v;
		v.Builds.Defs["lean_to_bench"] = DefaultBuildings().at("lean_to_bench");
		std::string bench;
		Check(v.Tribe_.RaiseBuilding("lean_to_bench", v.Camp + glm::vec2(8.0f, 2.0f), 0.0f, &bench).empty() && !bench.empty(), "a lean-to bench stands 8 m from the fire");
		v.Tribe_.Store().Add(v.Items, "berry", 60);
		v.Tribe_.Store().Add(v.Items, "flint", 30);
		v.Tribe_.Store().Add(v.Items, "branch", 30);
		v.Tribe_.Store().Add(v.Items, "cordage", 12);
		auto words = [&](std::initializer_list<std::string> tail)
		{
			std::vector<std::string> w;
			std::stringstream ss(bench);
			for (std::string x; ss >> x;) w.push_back(x);
			w.insert(w.end(), tail.begin(), tail.end());
			return w;
		};
		auto makes = [&](const std::string& item)
		{
			int n = 0;
			for (const std::string& l : v.Tribe_.Log()) if (l.find("makes 1 " + item + " at " + bench) != std::string::npos) ++n;
			return n;
		};

		// nobody assigned: the clan makes the axes it keeps as today (loose, by anyone), and nothing of the workshop is kept
		Check(v.Tribe_.Goals().Set(v.Tribe_, "flint_axe", 1).Ok, "the clan keeps one flint axe");
		bool loose = false;
		for (int i = 0; i < static_cast<int>(300.0f / dt) && !(v.Tribe_.Economy().Made.count("flint_axe")); ++i)
		{
			v.Step();
			loose = loose || v.Tribe_.Board().Find("make flint_axe") != nullptr;
		}
		Check(loose && v.Tribe_.Economy().Made.count("flint_axe") && v.Tribe_.Shops().Empty(), "with nobody assigned anyone makes it, loose, as before");
		v.Tribe_.Goals().Off("flint_axe");

		// Cleo's table: crafting "-"
		v.Tribe_.WorkTable().SetActive(true);
		Check(v.Tribe_.WorkTable().Set(v.Tribe_, "Cleo", "crafting", WorkPriorities::kOff).Ok, "Cleo has crafting at -");
		const Workshops::Reply assigned = v.Tribe_.Shops().Command(v.Tribe_, words({ "assign", "Cleo" }));
		std::fprintf(stderr, "  %s\n", assigned.Text.c_str());
		Check(assigned.Ok && assigned.Text.find("Cleo works here") != std::string::npos && assigned.Text.find("crafting at -") != std::string::npos, "game workshop ... assign Cleo (it says her crafting is at -)");
		Check(v.Tribe_.Shops().WorkplaceOf(v.Tribe_, "Cleo") == bench, "her post is the bench");
		Check(v.Tribe_.Shops().Line(v.Tribe_) == "workshops 1/1 staffed", "game status: workshops 1/1 staffed");
		Check(!v.Tribe_.Shops().Command(v.Tribe_, words({ "assign", "Nobody" })).Ok, "nobody called so is refused");
		Check(v.Tribe_.Shops().Command(v.Tribe_, words({ "order", "add", "flint_axe", "count", "4" })).Ok, "and the bench is asked for four flint axes");
		bool cleoHeld = false, otherHeld = false, looseAgain = false;
		for (int i = 0; i < static_cast<int>(400.0f / dt) && makes("flint_axe") < 1; ++i)
		{
			v.Step();
			for (const TribeMember& m : v.Tribe_.Members())
				if (const Job* j = v.Tribe_.Board().ClaimOf(m.Name); j && j->Id == "make flint_axe@" + bench) (m.Name == "Cleo" ? cleoHeld : otherHeld) = true;
			if (const Job* j = v.Tribe_.Board().Find("make flint_axe"); j && !j->Claims.empty() && i > static_cast<int>(20.0f / dt)) { looseAgain = true; std::fprintf(stderr, "  loose make held by %s\n", j->Claims.front().Member.c_str()); }
		}
		Check(cleoHeld && makes("flint_axe") >= 1, "Cleo, with crafting at -, makes flint axes at the bench (TA-2)");
		Check(!otherHeld, "only she does: nobody else takes the bench's make (TA-3)");
		Check(!looseAgain, "and a loose make of them left from before is let go");
		std::fprintf(stderr, "  %s\n", v.Tribe_.Shops().Status(v.Tribe_, bench).c_str());

		// a critical hunger cuts it: she holds the bench's make, is made very hungry, lets go of it (when she next decides: at the end of the
		// stretch of work she is on, Rules::Slice, and the walk) and does not take it again; fed, she takes it again (the order still asks)
		auto atBench = [&]() { const Job* j = v.Tribe_.Board().ClaimOf("Cleo"); return j && j->Id.find("@" + bench) != std::string::npos; };
		bool holding = false;
		for (int i = 0; i < static_cast<int>(120.0f / dt) && !holding; ++i) { v.Step(); holding = atBench(); }
		Check(holding, "Cleo holds the bench's make");
		const float weak = v.Tribe_.Config.Work.Jobs.CriticalHunger * 0.25f;
		int letGo = -1;
		bool again = false;
		for (int i = 0; i < static_cast<int>(60.0f / dt); ++i)
		{
			v.Gameplay.Find("Cleo")->Attributes().SetBase(NeedName::Hunger, weak);
			v.Step();
			if (letGo < 0 && !atBench()) letGo = i;
			else if (letGo >= 0 && atBench()) again = true;
		}
		std::fprintf(stderr, "  very hungry: lets go after %.1f s\n", static_cast<double>(static_cast<float>(letGo) * dt));
		Check(letGo >= 0 && static_cast<float>(letGo) * dt <= v.Tribe_.Shops().Config.Slice + 10.0f, "very hungry, she lets go of the bench's work within a stretch of it");
		Check(!again, "and does not take it again while very hungry");
		Check(!v.Tribe_.Shops().Of(bench)->Orders.empty(), "(the order still asks for axes)");
		bool back = false;
		for (int i = 0; i < static_cast<int>(120.0f / dt) && !back; ++i)
		{
			v.Gameplay.Find("Cleo")->Attributes().SetBase(NeedName::Hunger, 90.0f);
			v.Step();
			back = atBench();
		}
		Check(back, "fed, she takes it again");

		// others may help; unassign
		Check(v.Tribe_.Shops().Command(v.Tribe_, words({ "others", "on" })).Ok && v.Tribe_.Shops().Of(bench)->Others, "others on");
		Check(v.Tribe_.Shops().Command(v.Tribe_, words({ "unassign", "Cleo" })).Ok && v.Tribe_.Shops().WorkplaceOf(v.Tribe_, "Cleo").empty(), "unassign Cleo");
		Check(!v.Tribe_.Shops().Command(v.Tribe_, words({ "unassign", "Cleo" })).Ok, "twice: she does not work there");
	}

	// ---- TL4: the orders. keep 5 is the clan's stock goal and stops at 5 (no loop of plan and refusal); count 2 makes two and goes; pause makes
	// nothing; why each order is skipped is read; orders, others and the worker save and load
	{
		Village v;
		v.Builds.Defs["lean_to_bench"] = DefaultBuildings().at("lean_to_bench");
		std::string bench;
		Check(v.Tribe_.RaiseBuilding("lean_to_bench", v.Camp + glm::vec2(8.0f, 2.0f), 0.0f, &bench).empty(), "a lean-to bench");
		v.Tribe_.Store().Add(v.Items, "berry", 80);
		v.Tribe_.Store().Add(v.Items, "flint", 40);
		v.Tribe_.Store().Add(v.Items, "branch", 40);
		v.Tribe_.Store().Add(v.Items, "cordage", 20);
		auto makes = [&]()
		{
			int n = 0;
			for (const std::string& l : v.Tribe_.Log()) if (l.find("makes 1 flint_axe at " + bench) != std::string::npos) ++n;
			return n;
		};
		auto refusals = [&]()
		{
			int n = 0;
			for (const std::string& l : v.Tribe_.Log())
				if (l.find("does not make flint_axe") != std::string::npos || l.find("cannot make flint_axe") != std::string::npos) ++n;
			return n;
		};
		std::string why;
		Check(v.Tribe_.Shops().Assign(v.Tribe_, bench, "Cleo", &why), "Cleo works at the bench");
		const Workshops::Reply keep = v.Tribe_.Shops().AddOrder(v.Tribe_, bench, "flint_axe", "keep", 5);
		std::fprintf(stderr, "  %s\n", keep.Text.c_str());
		Check(keep.Ok && v.Tribe_.Goals().All().count("flint_axe") && v.Tribe_.Goals().All().at("flint_axe") == 5, "keep 5 flint_axe writes the clan's stock goal (TA-4)");
		Check(!v.Tribe_.Shops().AddOrder(v.Tribe_, bench, "flint_axe", "count", 2).Ok, "one order per recipe");
		Check(!v.Tribe_.Shops().AddOrder(v.Tribe_, bench, "flour", "count", 2).Ok, "a recipe the bench does not make is refused");
		int reached = -1;
		for (int i = 0; i < static_cast<int>(1500.0f / dt); ++i)
		{
			v.Step();
			if (reached < 0 && StockGoals::Have(v.Tribe_, "flint_axe") >= 5) reached = i;
			if (reached >= 0 && i - reached > static_cast<int>(240.0f / dt)) break;
		}
		const int have = StockGoals::Have(v.Tribe_, "flint_axe");
		std::fprintf(stderr, "  keep 5: %d at the bench, the clan has %d, %d refusals\n", makes(), have, refusals());
		std::fprintf(stderr, "  %s\n", v.Tribe_.Shops().Status(v.Tribe_, bench).c_str());
		Check(reached >= 0, "the bench makes them until the clan has 5");
		Check(have <= 6 && v.Tribe_.Board().Find("make flint_axe@" + bench) == nullptr, "and stops (one batch under way at most past it): nothing more is posted");
		Check(refusals() <= 1, "no loop of plan and refusal");
		std::vector<Workshops::OrderState> states = v.Tribe_.Shops().Orders(v.Tribe_, bench);
		Check(states.size() == 1 && states[0].Why.rfind("has ", 0) == 0, "why it is skipped is read: it has what it keeps");

		// count 2: two more, then the order goes (and the keep's goal with it)
		const int before = makes();
		const Workshops::Reply count = v.Tribe_.Shops().SetMode(v.Tribe_, bench, 1, "count", 2);
		Check(count.Ok && !v.Tribe_.Goals().All().count("flint_axe"), "order mode 1 count 2 (the keep's stock goal goes)");
		for (int i = 0; i < static_cast<int>(600.0f / dt) && !v.Tribe_.Shops().Of(bench)->Orders.empty(); ++i) v.Step();
		for (int i = 0; i < static_cast<int>(120.0f / dt); ++i) v.Step();
		std::fprintf(stderr, "  count 2: %d more\n", makes() - before);
		Check(v.Tribe_.Shops().Of(bench)->Orders.empty() && makes() - before == 2, "count 2 makes two and goes");

		// pause: nothing, and why
		Check(v.Tribe_.Shops().AddOrder(v.Tribe_, bench, "flint_axe", "pause", 0).Ok, "order add flint_axe pause");
		Check(v.Tribe_.Shops().AddOrder(v.Tribe_, bench, "flint_pickaxe", "auto", 0).Ok, "and flint_pickaxe auto");
		Check(v.Tribe_.Shops().MoveOrder(bench, 2, true).Ok && v.Tribe_.Shops().Of(bench)->Orders[0].Recipe == "flint_pickaxe", "order move 2 up");
		Check(v.Tribe_.Goals().Set(v.Tribe_, "flint_axe", 9).Ok, "(the clan would keep 9 axes)");
		const int paused = makes();
		for (int i = 0; i < static_cast<int>(200.0f / dt); ++i) v.Step();
		states = v.Tribe_.Shops().Orders(v.Tribe_, bench);
		Check(makes() == paused, "pause makes nothing");
		Check(states.size() == 2 && states[1].What.Kind == Workshops::Mode::Pause && states[1].Why == "paused", "and says so");
		v.Tribe_.Goals().Off("flint_axe");

		// save and load: the worker, others and the orders
		std::vector<std::string> on;
		{ std::stringstream ss(bench); for (std::string x; ss >> x;) on.push_back(x); }
		on.push_back("others");
		on.push_back("on");
		Check(v.Tribe_.Shops().Command(v.Tribe_, on).Ok, "others on");
		const std::string json = v.Tribe_.ToJson();
		const Workshops::Shop saved = *v.Tribe_.Shops().Of(bench);
		Check(saved.Others && saved.Orders.size() == 2 && saved.Workers == std::vector<std::string>{ "Cleo" }, "a workshop with a worker, others on and two orders");
		const bool loaded = v.Tribe_.FromJson(json, false);
		const Workshops::Shop* back = v.Tribe_.Shops().Of(bench);
		Check(loaded && back && back->Workers == saved.Workers && back->Others && back->Orders == saved.Orders && back->Recipe == saved.Recipe && std::abs(back->Done - saved.Done) < 1e-3f, "loads as it was");
		Check(v.Tribe_.ToJson() == json, "and saves again the same text");
		Check(v.Tribe_.Shops().RemoveOrder(v.Tribe_, bench, 1).Ok && v.Tribe_.Shops().RemoveOrder(v.Tribe_, bench, 1).Ok && !v.Tribe_.Shops().RemoveOrder(v.Tribe_, bench, 1).Ok, "order remove");
		Workshops old;
		Check(old.FromJson(R"({ "version": 1, "shops": { "Quern 1": { "workers": [ "Ana" ] } } })") && old.Of("Quern 1") && !old.Of("Quern 1")->Others, "a TL2 save (version 1) still loads");
	}

	// ---- TL4, lesson 22 at the clan's cap: forever makes flint blades (3 a batch) until one more batch would pass StoreCap, then stops with
	// "no room" and posts nothing more (no loop of plan and refusal)
	{
		Village v;
		v.Builds.Defs["lean_to_bench"] = DefaultBuildings().at("lean_to_bench");
		std::string bench;
		Check(v.Tribe_.RaiseBuilding("lean_to_bench", v.Camp + glm::vec2(8.0f, 2.0f), 0.0f, &bench).empty(), "a lean-to bench");
		v.Tribe_.Store().Add(v.Items, "berry", 60);
		v.Tribe_.Store().Add(v.Items, "flint", 30);
		const int cap = v.Tribe_.StoreCap("flint_blade");
		Check(v.Tribe_.Store().Add(v.Items, "flint_blade", cap - 7) == cap - 7, "the store holds 7 blades under the clan's cap");
		std::string why;
		Check(v.Tribe_.Shops().Assign(v.Tribe_, bench, "Cleo", &why) && v.Tribe_.Shops().AddOrder(v.Tribe_, bench, "flint_blade", "forever", 0).Ok, "Cleo makes flint blades forever");
		int most = 0;
		for (int i = 0; i < static_cast<int>(400.0f / dt); ++i)
		{
			v.Step();
			most = std::max(most, v.Tribe_.Store().Count("flint_blade"));
		}
		int made = 0, refused = 0;
		for (const std::string& l : v.Tribe_.Log())
		{
			if (l.find("makes 3 flint_blade at " + bench) != std::string::npos) ++made;
			if (l.find("does not make flint_blade") != std::string::npos || l.find("cannot make flint_blade") != std::string::npos) ++refused;
		}
		const int now = v.Tribe_.Store().Count("flint_blade");
		const std::vector<Workshops::OrderState> states = v.Tribe_.Shops().Orders(v.Tribe_, bench);
		std::fprintf(stderr, "  forever: %d batches, most %d of cap %d, now %d; %s\n", made, most, cap, now, states.empty() ? "-" : states[0].Why.c_str());
		Check(made >= 2 && most <= cap, "forever makes batches and never past the cap");
		Check(now + 3 <= cap || (states.size() == 1 && states[0].Why == "no room for flint_blade"), "at the cap it stops: no room for flint_blade");
		Check(refused == 0 && (now + 3 <= cap || !v.Tribe_.Board().Find("make flint_blade@" + bench)), "no refusal and nothing posted past it (lesson 22)");
	}

	// ---- T389: every station of a trade is a workshop (the hearth and the drying rack are not); a workshop nothing is asked of says "no orders:
	// add a recipe"; one whose order lacks a material names the first one it lacks, by id
	{
		const std::map<std::string, BuildingDef> shipped = DefaultBuildings();
		for (const char* id : { "workbench", "craft_lodge", "kiln", "smoking_rack", "hide_frame", "loom_frame", "bread_oven", "potter_wheel", "forge" })
			Check(shipped.count(id) && shipped.at(id).Workshop.Any(), (std::string("the shipped ") + id + " is a workshop").c_str());
		for (const char* id : { "hearth", "yard_hearth", "drying_rack", "yard_store" })
			Check(shipped.count(id) && !shipped.at(id).Workshop.Any(), (std::string("the shipped ") + id + " is a station for anyone, no workshop").c_str());
		Village v;
		v.Builds.Defs["workbench"] = shipped.at("workbench");
		std::string bench;
		Check(v.Tribe_.RaiseBuilding("workbench", v.Camp + glm::vec2(8.0f, 2.0f), 0.0f, &bench).empty() && !bench.empty(), "a workbench stands");
		v.Tribe_.Store().Add(v.Items, "berry", 60);
		std::string why;
		Check(v.Tribe_.Shops().Assign(v.Tribe_, bench, "Cleo", &why), "Cleo works at the workbench");
		why.clear();
		Check(v.Tribe_.Shops().Next(v.Tribe_, bench, &why).empty() && why == "no orders: add a recipe", "nothing asked of it: no orders, add a recipe");
		std::fprintf(stderr, "  %s\n", v.Tribe_.Shops().Status(v.Tribe_, bench).c_str());
		Check(v.Tribe_.Shops().Status(v.Tribe_, bench).find("idle: no orders: add a recipe") != std::string::npos, "game workshop says so");
		v.Tribe_.Store().Remove("flint", v.Tribe_.Store().Count("flint"));
		Check(v.Tribe_.Goals().Set(v.Tribe_, "flint_blade", 3).Ok, "the clan keeps 3 flint blades (the Stock tab)");
		Check(v.Tribe_.Shops().AddOrder(v.Tribe_, bench, "flint_blade", "keep", 3).Ok && v.Tribe_.Goals().All().at("flint_blade") == 3, "a keep of 3 leaves the goal at 3");
		why.clear();
		v.Tribe_.Shops().Next(v.Tribe_, bench, &why);
		const std::vector<Workshops::OrderState> states = v.Tribe_.Shops().Orders(v.Tribe_, bench);
		std::fprintf(stderr, "  %s\n", why.c_str());
		Check(states.size() == 1 && states[0].Why == "lacks flint" && why == "skips flint_blade (lacks flint)", "with no flint: lacks flint (the first input it lacks, by id)");
	}

	if (failures == 0) std::printf("workshops: all checks passed\n");
	return failures == 0 ? 0 : 1;
}
