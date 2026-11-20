// TL1 + TL2 (documentation/01_diseno/TALLERES.md §2, §7.1): the time a batch takes (a recipe's seconds at the maker's pace; none: the old 4 s)
// and the building as a workshop (GB/Game/Workshops.h). Checked: with no workshop at work nothing changes and nothing is saved; a quern with a
// worker fills its input in one trip, makes batches in its seconds and leaves them in its output; what its input holds is reserved (another
// recipe that wants the same grain does not get it) unless the clan starves; the half batch and the workers save and load; `game workshop`'s
// line. CPU only, the stand-in bodies and village of clan_stores_test.
#include "GB/Log.h"
#include "GB/Game/ClanStores.h"
#include "GB/Game/FoodStock.h"
#include "GB/Game/StoreLayout.h"
#include "GB/Game/Tribe.h"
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

	if (failures == 0) std::printf("workshops: all checks passed\n");
	return failures == 0 ? 0 : 1;
}
