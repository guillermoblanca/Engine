// Building ensembles (GB/Game/Ensembles.h, assets/data/ensembles.json): buildings that stand together give more. Checked: the shipped sets read and
// name only buildings of the data, a mistake in the section is refused; a set stands with one finished building of each slot within its distance
// (a site does not count, one too far does not either; the best group wins); what the standing sets give adds up and multiplies; the planner asks
// for the missing piece, near the others, and not for a slot that has a site open. And in a clan: a hearth by a hut warms and rests more, a
// workbench by the storage makes each Build on the clan's sites count more, the log tells when a set is completed and lost. CPU only.
#include "GB/Game/Ensembles.h"
#include "GB/Game/SettlementPlanner.h"
#include "GB/Game/Tribe.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/Interactives.h"
#include "GB/Gameplay/Resources.h"
#include "GB/Gameplay/ShippedContent.h"
#include "GB/Log.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <sstream>
#include <string>

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
	}
	bool Near(float a, float b) { return std::abs(a - b) < 1e-4f; }
}

using namespace GB;

// File-local copies of settlement_test's body and clan (T51: one executable, one definition per name)
namespace
{
class EnsBody : public ITribeBody
{
public:
	EnsBody(const std::string& name, GameplayWorld& gameplay, EntityWorld& entities, glm::vec2 start) : m_Name(name), m_Gameplay(gameplay), m_Entities(entities), m_Pos(start) {}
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
	void Update(float dt)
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
		if (s.Seconds > 0.0f) { s.Seconds -= dt; if (s.Seconds > 0.0f) return; m_Pos = m_Target; }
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

// Four members by their camp with every building known (no technologies set) and the planner asleep: only the works asked for move.
struct EnsClan
{
	EnsClan()
	{
		RegisterEraOneItems(Items, Recipes, Defs);
		RegisterResourceContent(Gameplay.Library, Defs);
		RegisterInteractiveContent(Gameplay.Library);
		RegisterBuildingContent(Gameplay.Library);
		const char* names[] = { "Ana", "Biel", "Cleo", "Dan" };
		for (const char* n : names)
		{
			Entity& e = *Entities.Find(Entities.Create(n));
			e.Gameplay.emplace();
			e.Gameplay->Abilities = { "Chop", "Mine", "Gather", "PullFiber", "Collect", "Stoke", "DrawWater", "Build" };
		}
		Gameplay.Load(Entities);
		const glm::vec2 camp(0.0f, -8.0f);
		for (const char* n : names)
		{
			bodies.push_back(std::make_unique<EnsBody>(n, Gameplay, Entities, camp));
			bodies.back()->m_Items = &Items;
		}
		Builds.Bind(Gameplay);
		Tribe_.Bind(Entities, Gameplay, Items, Recipes, Defs);
		Tribe_.SetBuildings(&Builds.Defs);
		Tribe_.Config.Economy.Camp = camp;
		Tribe_.Config.PlanSeconds = 1.0e9f;
		for (const char* item : { "wood", "branch", "cordage", "stone", "daub", "reed", "fiber", "stake", "nuts", "cooked_meat", "water" }) Tribe_.Store().Add(Items, item, 60);   // (food too: a hungry clan does not build)
		for (size_t i = 0; i < 4; ++i) Tribe_.AddMember(names[i], "forager", bodies[i].get());
	}
	void Step(float dt)
	{
		Gameplay.Update(dt);
		for (auto& b : bodies) b->Update(dt);
		Builds.Update(dt, &Entities);
		Tribe_.Update(dt);
	}
	template <class Done> bool Run(float seconds, Done done)
	{
		for (float t = 0.0f; t < seconds; t += 0.25f) { Step(0.25f); if (done()) return true; }
		return false;
	}
	ItemLibrary Items;
	RecipeBook Recipes;
	std::map<std::string, ResourceNodeDef> Defs;
	EntityWorld Entities;
	GameplayWorld Gameplay;
	BuildingSystem Builds;
	Tribe Tribe_;
	std::vector<std::unique_ptr<EnsBody>> bodies;
};

void Tail(const Tribe& t, size_t n = 12)
{
	const auto& log = t.Log();
	for (size_t i = log.size() > n ? log.size() - n : 0; i < log.size(); ++i) std::fprintf(stderr, "  %s\n", log[i].c_str());
}

bool Logged(const Tribe& t, const std::string& what)
{
	for (const std::string& line : t.Log()) if (line.find(what) != std::string::npos) return true;
	return false;
}
}

int GBTest_ensembles(int, char**)
{
	Log::Init();
	// ---- the shipped sets
	{
		EnsembleRules shipped;
		const std::string error = LoadShippedSection(shipped, [](const std::string& doc, EnsembleRules& r) { return LoadEnsembleRules(doc, r); });
		if (!error.empty()) std::fprintf(stderr, "  %s\n", error.c_str());
		Check(error.empty() && shipped.Sets.size() >= 5, "the shipped ensembles read");
		Check(DefaultEnsembleRules().Sets.size() == shipped.Sets.size(), "and DefaultEnsembleRules is them");
		const std::map<std::string, BuildingDef> defs = DefaultBuildings();
		bool known = true;
		for (const EnsembleDef& e : shipped.Sets)
			for (const auto& slot : e.Slots)
				for (const std::string& id : slot)
					if (!defs.count(id)) { std::fprintf(stderr, "  %s names an unknown building %s\n", e.Id.c_str(), id.c_str()); known = false; }
		Check(known, "every building a set names is in the data");
		Check(shipped.Find("hearth_home") && shipped.Find("builders_yard"), "the hearth and home and the builders' yard are there");
	}
	// ---- the loader
	{
		EnsembleRules r;
		Check(LoadEnsembleRules(R"({ "ensembles": { "a": { "name": "A", "within": 10, "slots": [ [ "x" ], [ "y", "z" ] ], "gives": { "warmth": 0.2, "keep": 0.5, "build": 1.5, "storeCap": 3 } } } })", r).empty(), "a set reads");
		Check(r.Sets.size() == 1 && r.Sets[0].Slots.size() == 2 && r.Sets[0].Slots[1].size() == 2 && Near(r.Sets[0].Within, 10.0f), "its slots and distance");
		Check(Near(r.Sets[0].Gives.Warmth, 0.2f) && Near(r.Sets[0].Gives.Keep, 0.5f) && Near(r.Sets[0].Gives.Build, 1.5f) && r.Sets[0].Gives.StoreCap == 3, "and what it gives");
		Check(LoadEnsembleRules(R"({ "ensembles": { "a": { "slots": [ [ "x" ], [ "w" ] ], "gives": { "mood": 1.1 } } } })", r).empty() && r.Sets.size() == 1 && r.Sets[0].Slots[1][0] == "w", "a set of the same id is replaced whole");
		EnsembleRules bad;
		Check(!LoadEnsembleRules(R"({ "ensembles": { "a": { "slots": [ [ "x" ] ], "gives": { "warmth": 0.1 } } } })", bad).empty(), "one slot is refused");
		Check(!LoadEnsembleRules(R"({ "ensembles": { "a": { "slots": [ [ "x" ], [ "y" ] ], "gives": { "speed": 2 } } } })", bad).empty(), "an unknown bonus is refused");
		Check(!LoadEnsembleRules(R"({ "ensembles": { "a": { "slots": [ [ "x" ], [ "y" ] ], "gives": { "keep": 2.0 } } } })", bad).empty(), "a keep above 1 is refused");
		Check(!LoadEnsembleRules(R"({ "ensembles": { "a": { "slots": [ [ "x" ], [ "y" ] ], "gives": { "warmth": 0.1 }, "colour": 1 } } })", bad).empty(), "an unknown key is refused");
		Check(bad.Sets.empty(), "and a refused section changes nothing");
	}
	// ---- which group stands
	EnsembleDef home;
	home.Id = "home";
	home.Name = "Home";
	home.Within = 12.0f;
	home.Slots = { { "hearth" }, { "hut", "longhouse" } };
	home.Gives.Warmth = 0.1f;
	home.Gives.Keep = 0.8f;
	home.Gives.Mood = 1.05f;
	home.Gives.Build = 1.2f;
	home.Gives.StoreCap = 2;
	{
		const std::vector<EnsemblePiece> near = { { "hearth", "Hearth 1", { 0.0f, 0.0f }, true }, { "hut", "Hut 1", { 8.0f, 0.0f }, true } };
		const EnsembleState s = EvaluateEnsemble(home, near);
		Check(s.Complete && s.Have == 2 && s.Filled[0] == "Hearth 1" && s.Filled[1] == "Hut 1", "a hearth with a hut 8 m away stands");
		const std::vector<EnsemblePiece> far = { { "hearth", "Hearth 1", { 0.0f, 0.0f }, true }, { "hut", "Hut 1", { 20.0f, 0.0f }, true } };
		Check(!EvaluateEnsemble(home, far).Complete && EvaluateEnsemble(home, far).Have == 1, "one 20 m away does not");
		const std::vector<EnsemblePiece> site = { { "hearth", "Hearth 1", { 0.0f, 0.0f }, true }, { "hut", "Hut 1", { 8.0f, 0.0f }, false } };
		Check(!EvaluateEnsemble(home, site).Complete, "a site does not give yet");
		Check(EvaluateEnsemble(home, site, true).Complete, "but it counts for the planner");
		const std::vector<EnsemblePiece> two = { { "hearth", "Hearth 1", { 50.0f, 0.0f }, true }, { "hearth", "Hearth 2", { 0.0f, 0.0f }, true }, { "longhouse", "Long 1", { 0.0f, 9.0f }, true } };
		const EnsembleState best = EvaluateEnsemble(home, two);
		Check(best.Complete && best.Filled[0] == "Hearth 2" && Near(best.Centre.x, 0.0f), "the best group wins: the hearth by the longhouse");
		const std::vector<EnsemblePiece> none = { { "hut", "Hut 1", { 0.0f, 0.0f }, true } };
		const EnsembleState alone = EvaluateEnsemble(home, none);
		Check(!alone.Complete && alone.Have == 1 && alone.Filled[0].empty(), "a hut alone is one of two");

		EnsembleDef other = home;
		other.Id = "other";
		other.Gives = {};
		other.Gives.Warmth = 0.05f;
		other.Gives.Keep = 0.5f;
		other.Gives.Defense = 0.3f;
		const EnsembleGives g = CombinedGives({ EvaluateEnsemble(home, near), EvaluateEnsemble(other, near), EvaluateEnsemble(other, far) });
		Check(Near(g.Warmth, 0.15f) && Near(g.Keep, 0.4f) && Near(g.Defense, 0.3f) && Near(g.Mood, 1.05f) && Near(g.Build, 1.2f) && g.StoreCap == 2, "the standing sets add and multiply (a broken one gives nothing)");
		Check(DescribeGives(home.Gives).find("building x1.20") != std::string::npos, "and are told");
	}
	// ---- what the planner asks for
	{
		EnsembleRules rules;
		rules.Sets.push_back(home);
		const std::vector<EnsemblePiece> hearth = { { "hearth", "Hearth 1", { 4.0f, 5.0f }, true } };
		const auto wish = EnsembleWishes(rules, hearth);
		Check(wish.count("hut") && wish.count("longhouse") && !wish.count("hearth"), "a hearth alone asks for a house");
		Check(wish.count("hut") && Near(wish.at("hut").Near.x, 4.0f) && Near(wish.at("hut").Within, 12.0f) && wish.at("hut").Why.find("completes the set Home (home)") != std::string::npos, "by the hearth, to complete the set");
		Check(EnsembleWishes(rules, {}).empty(), "nothing for a set with no piece yet");
		const std::vector<EnsemblePiece> open = { { "hearth", "Hearth 1", { 4.0f, 5.0f }, true }, { "hut", "Hut 1", { 60.0f, 5.0f }, false } };
		Check(!EnsembleWishes(rules, open).count("hut"), "nor while a house is being built (a hearth by it may be)");
		const std::vector<EnsemblePiece> two = { { "hearth", "Hearth 1", { 4.0f, 5.0f }, true }, { "hut", "Hut 1", { 60.0f, 5.0f }, true }, { "hut", "Hut 2", { 60.0f, 15.0f }, true } };
		Check(!EnsembleWishes(rules, two).count("hut"), "nor when two houses already stand elsewhere");
		Check(EnsembleWishes(rules, two).count("hearth"), "then a hearth by the houses is asked for instead");
		const std::vector<EnsemblePiece> done = { { "hearth", "Hearth 1", { 4.0f, 5.0f }, true }, { "hut", "Hut 1", { 8.0f, 5.0f }, true } };
		Check(EnsembleWishes(rules, done).empty(), "nor once it stands");

		std::map<std::string, BuildingDef> defs = DefaultBuildings();
		SettlementFacts f;
		f.Buildings = &defs;
		f.Alive = 4;
		f.MaxOpenSites = 2;
		BuildingDef& hearthDef = defs.at("hearth");
		f.Sites.push_back({ &hearthDef, { 4.0f, 5.0f }, true });
		for (int i = 0; i < 2; ++i) f.Sites.push_back({ &defs.at("hut"), { 30.0f + 6.0f * static_cast<float>(i), 0.0f }, true });   // (beds for four: no house is wanted for beds)
		f.Known = [](const BuildingDef& d) { return d.Id == "hut" || d.Id == "hearth" || d.Id == "storage"; };
		f.EnsembleWant = wish;
		const std::vector<BuildingNeed> needs = PlanBuildingNeeds(f);
		const BuildingNeed* hut = nullptr;
		for (const BuildingNeed& n : needs) if (n.Building == "hut") hut = &n;
		Check(hut && hut->Within > 0.0f && Near(hut->Near.x, 4.0f) && hut->Why.find("completes") != std::string::npos, "the planner wants the hut that completes the set, by the hearth");
	}
	// ---- in a clan
	{
		EnsClan c;
		EnsembleRules rules = DefaultEnsembleRules();
		Check(c.Tribe_.Ensembles().empty() && Near(c.Tribe_.Defense(), 0.0f), "without rules no set counts");
		c.Tribe_.SetEnsembles(&rules);
		std::string hearth, hut, bench, storage;
		Check(c.Tribe_.RaiseBuilding("hearth", { -14.0f, -18.0f }, 0.0f, &hearth).empty(), "a hearth stands");
		c.Tribe_.SetEnsembles(&rules);   // (look again now)
		{
			const EnsembleState* hh = nullptr;
			for (const EnsembleState& e : c.Tribe_.Ensembles()) if (e.Def->Id == "hearth_home") hh = &e;
			Check(hh && !hh->Complete && hh->Have == 1, "alone it is no set");
		}
		Check(c.Tribe_.RaiseBuilding("hut", { -6.0f, -20.0f }, 0.0f, &hut).empty(), "a hut beside it");
		Check(c.Tribe_.RaiseBuilding("workbench", { 10.0f, -16.0f }, 0.0f, &bench).empty() && c.Tribe_.RaiseBuilding("storage", { 15.0f, -18.0f }, 0.0f, &storage).empty(), "a workbench by the storage");
		c.Tribe_.SetEnsembles(nullptr);
		const float keep0 = c.Tribe_.StoreKeep(), defense0 = c.Tribe_.Defense();
		const int cap0 = c.Tribe_.StoreBonus();
		c.Tribe_.SetEnsembles(&rules);
		const EnsembleGives g = c.Tribe_.EnsembleBonus();
		const EnsembleDef& homeSet = *rules.Find("hearth_home");
		const EnsembleDef& yard = *rules.Find("builders_yard");
		Check(Near(g.Warmth, homeSet.Gives.Warmth) && Near(g.Build, yard.Gives.Build), "the hearth and home and the builders' yard stand");
		Check(g.StoreCap > 0 && c.Tribe_.StoreBonus() == cap0 + g.StoreCap, "the store takes more");
		Check(Near(c.Tribe_.StoreKeep(), keep0 * g.Keep) && Near(c.Tribe_.Defense(), defense0 + g.Defense), "the food keeps and the camp defends as the sets say");
		Check(c.Tribe_.EnsembleReport().find("hearth_home (Hearth and home): complete") != std::string::npos, "the report says so");
		// a site of the clan: each Build counts as much as the builders' yard says (PlanSettlement sets it; the BuildingSystem reads it)
		c.Tribe_.Config.PlanSeconds = 0.5f;
		std::string shelter;
		Check(c.Tribe_.StartSite("shelter", { 0.0f, 10.0f }, &shelter).empty(), "a shelter is started");
		c.Run(2.0f, [] { return false; });
		AbilitySystemComponent* site = c.Gameplay.Find(shelter);
		Check(site && site->Attributes().Has("WorkRate") && Near(site->Attributes().Base("WorkRate"), yard.Gives.Build), "the site works at the builders' yard's rate");
		if (site)
		{
			const BuildingDef& def = c.Builds.Defs.at("shelter");
			for (const auto& [item, k] : ReadSite(*site, def).Missing) DeliverToSite(*site, def, item, k);
			const float before = ReadSite(*site, def).Work;
			site->SendEvent({ "Event.Building.Work", nullptr, site });
			Check(Near(ReadSite(*site, def).Work - before, c.Builds.WorkPerUse * yard.Gives.Build), "and a Build puts in that much more work");
		}
		Check(!Logged(c.Tribe_, "completes the set"), "what stood at the first look is not news");
		// a set lost and won again is told
		c.Tribe_.CancelSite(shelter);
		std::string hut2;
		Check(c.Tribe_.RaiseBuilding("hut", { -6.0f, 12.0f }, 0.0f, &hut2).empty(), "another hut");
		rules.Sets.erase(std::remove_if(rules.Sets.begin(), rules.Sets.end(), [](const EnsembleDef& e) { return e.Id != "hearth_home"; }), rules.Sets.end());
		c.Tribe_.SetEnsembles(&rules);
		c.Run(2.0f, [] { return false; });
		std::vector<EnsembleDef> kept = rules.Sets;
		rules.Sets[0].Within = 1.0f;   // (the hut is now too far: the set falls)
		c.Tribe_.SetEnsembles(&rules);
		c.Run(1.0f, [] { return false; });
		c.Run(2.0f, [] { return false; });
		Check(Logged(c.Tribe_, "the clan loses the set Hearth and home (hearth_home)"), "a set that falls is told");
		rules.Sets = kept;
		c.Tribe_.SetEnsembles(&rules);
		c.Run(2.0f, [] { return false; });
		Check(Logged(c.Tribe_, "the clan completes the set Hearth and home (hearth_home)"), "and one that stands again too");
		Tail(c.Tribe_, 6);
	}
	std::printf("ensembles: %s\n", failures ? "FAILED" : "ok");
	return failures ? 1 : 0;
}
