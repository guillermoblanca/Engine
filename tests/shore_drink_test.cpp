// T396 (O2 of documentation/01_diseno/ARRANQUE_NOMADA.md, D3.2): drinking at the shore (GB/Game/ShoreWater.h). Checked: the data's rule
// (rules/tribe.json, tribe.shore) reads, and a bad one is refused; the shore point is dry ground by the water; a clan of three with no well and a
// river 20 m from its camp lives two days, walks to the water to drink ("drinks at the river") and comes back; with a well by the camp and the
// river farther it drinks at the well. CPU only: a stand-in body whose world has water beyond a line (x > RiverX), as the real bodies read the
// world's water (ITribeBody::WaterDepthAt).
#include "GB/AI/Needs.h"
#include "GB/Game/ShoreWater.h"
#include "GB/Game/Tribe.h"
#include "GB/Gameplay/Interactives.h"
#include "GB/Gameplay/Resources.h"
#include <algorithm>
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
	constexpr float dt = 0.1f;
}

using namespace GB;

// File-local (T51: several tests share one executable, where two classes with one name would break the one-definition rule)
namespace
{
// The stand-in of the other tests (goto and wait take time, "ability A node" walks to the node and waits for it), with a river: water 1 m deep
// beyond x = RiverX, where it cannot stand.
class ShoreBody : public ITribeBody
{
public:
	ShoreBody(const std::string& name, GameplayWorld& gameplay, EntityWorld& entities, glm::vec2 start, float riverX)
		: m_Name(name), m_Gameplay(gameplay), m_Entities(entities), m_Pos(start), m_River(riverX) {}
	bool Busy() const override { return !m_Steps.empty(); }
	bool Failed() const override { return m_Failed; }
	glm::vec2 Position() const override { return m_Pos; }
	Inventory& Bag() override { return m_Bag; }
	float WaterDepthAt(const glm::vec2& p) const override { return p.x > m_River ? 1.0f : 0.0f; }
	bool CanStandAt(const glm::vec2& p) const override { return p.x <= m_River; }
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
			if (s.Kind == "goto")
			{
				m_Target = { std::min(s.X, m_River), s.Z };   // (not into the river)
				s.Seconds = glm::distance(m_Pos, m_Target) / 3.0f;
			}
			if (s.Kind == "ability")
			{
				const EntityId id = m_Entities.FindByName(s.Node);
				const glm::vec4 p = id == NullEntity ? glm::vec4(0.0f) : m_Entities.WorldMatrix(id)[3];
				s.Seconds = glm::distance(m_Pos, glm::vec2(p.x, p.z)) / 3.0f;
				m_Target = { p.x, p.z };
				s.Walking = true;
			}
		}
		if (s.Seconds > 0.0f) { s.Seconds -= step; if (s.Seconds > 0.0f) return; if (s.Kind == "goto" || s.Walking) m_Pos = m_Target; }
		if (s.Kind == "ability" && s.Walking)
		{
			s.Walking = false;
			if (!me->Activate(s.Ability, m_Gameplay.Find(s.Node), nullptr, s.Node)) { m_Failed = true; m_Steps.clear(); return; }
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
	float m_River;
	Inventory m_Bag{ 12, 0.0f };
	std::vector<Step> m_Steps;
	bool m_Started = false, m_Failed = false;
};

// A clan of `n` on a patch, its camp at (0, -8), a river beyond x = riverX, and a well by the camp or none.
struct Clan
{
	Clan(int n, float riverX, bool well)
	{
		RegisterEraOneItems(Items, Recipes, Defs);
		RegisterResourceContent(Gameplay.Library, Defs);
		RegisterInteractiveContent(Gameplay.Library);
		const ResourceCounts c = ScaledResources(n);
		BuildResources(Entities, glm::vec3(-12.0f, 0.0f, 0.0f), Defs, c.Trees, c.Rocks, c.Bushes, c.Grass);   // (the patch west of the camp, away from the river)
		if (well) BuildInteractives(Entities, glm::vec3(0.0f, 0.0f, -8.0f));
		Tribe_.Bind(Entities, Gameplay, Items, Recipes, Defs);
		const std::vector<std::string> roles = Tribe_.PlanRoles(n);
		for (int i = 0; i < n; ++i)
		{
			const std::string name = MemberName(Tribe_.Config.Work, static_cast<size_t>(i));
			Entity& e = *Entities.Find(Entities.Create(name));
			e.Gameplay.emplace();
			e.Gameplay->Abilities = { "Chop", "Mine", "Gather", "PullFiber", "Stoke", "DrawWater" };
			Names.push_back(name);
		}
		Gameplay.Load(Entities);
		for (int i = 0; i < n; ++i)
		{
			bodies.push_back(std::make_unique<ShoreBody>(Names[static_cast<size_t>(i)], Gameplay, Entities, Camp + glm::vec2(static_cast<float>(i) * 0.7f, 0.0f), riverX));
			bodies.back()->m_Items = &Items;
		}
		Resources.Bind(Gameplay, Defs, [this](const std::string& who, const std::string& item, int k)
		{
			for (size_t i = 0; i < Names.size(); ++i) if (Names[i] == who) bodies[i]->Bag().Add(Items, item, k);
		});
		Rules.Items = &Items;
		Rules.Bind(Gameplay, [this](const std::string& who, const std::string& item, int k)
		{
			for (size_t i = 0; i < Names.size(); ++i) if (Names[i] == who) return bodies[i]->Bag().Remove(item, k);
			return 0;
		}, [this](const std::string& who, const std::string& item, int k)
		{
			for (size_t i = 0; i < Names.size(); ++i) if (Names[i] == who) return bodies[i]->Bag().Add(Items, item, k);
			return 0;
		});
		Tribe_.Config.Economy.Camp = Camp;
		Tribe_.Store().Add(Items, "wood", 2 + 2 * n);
		Tribe_.Store().Add(Items, "stone", 3 * n);
		Tribe_.Store().Add(Items, "berry", 10 * n);
		for (int i = 0; i < n; ++i) Tribe_.AddMember(Names[static_cast<size_t>(i)], roles[static_cast<size_t>(i)], bodies[static_cast<size_t>(i)].get());
	}
	void Run(double seconds, float riverX)
	{
		const int frames = static_cast<int>(seconds / static_cast<double>(dt));
		for (int i = 0; i < frames; ++i)
		{
			Gameplay.Update(dt);
			Resources.Update(Gameplay, dt);
			for (auto& b : bodies) b->Update(dt);
			Rules.Update(dt, &Entities);
			Tribe_.Update(dt);
			for (size_t k = 0; k < bodies.size(); ++k)
			{
				const glm::vec2 p = bodies[k]->Position();
				if (p.x > riverX - 3.0f) AtRiver[k] = true;
				else if (AtRiver[k] && glm::distance(p, Camp) < 10.0f) Back[k] = true;
			}
			for (const TribeMember& m : Tribe_.Members())
				if (const AbilitySystemComponent* asc = Gameplay.Find(m.Name); asc && !m.Dead)
				{
					const float th = asc->Attribute(NeedName::Thirst);
					ThirstSum += th;
					++ThirstSamples;
					MinThirst = std::min(MinThirst, th);
				}
		}
	}
	int Logged(const std::string& part) const
	{
		return static_cast<int>(std::count_if(Tribe_.Log().begin(), Tribe_.Log().end(), [&](const std::string& l) { return l.find(part) != std::string::npos; }));
	}
	int Dead() const
	{
		return static_cast<int>(std::count_if(Tribe_.Members().begin(), Tribe_.Members().end(), [](const TribeMember& m) { return m.Dead; }));
	}
	glm::vec2 Camp{ 0.0f, -8.0f };
	ItemLibrary Items;
	RecipeBook Recipes;
	std::map<std::string, ResourceNodeDef> Defs;
	EntityWorld Entities;
	GameplayWorld Gameplay;
	ResourceSystem Resources;
	InteractiveSystem Rules;
	Tribe Tribe_;
	std::vector<std::string> Names;
	std::vector<std::unique_ptr<ShoreBody>> bodies;
	std::map<size_t, bool> AtRiver, Back;
	double ThirstSum = 0.0;
	long ThirstSamples = 0;
	float MinThirst = 100.0f;
};
}

int GBTest_shore_drink(int, char**)
{
	// ---- the data's rule
	{
		const Tribe t;
		const ShoreRules& r = t.Config.Economy.Shore;
		std::fprintf(stderr, "  shore: on %d, reach %.1f, seconds %.1f, fill %d, max %.0f\n", r.On ? 1 : 0, static_cast<double>(r.Reach), static_cast<double>(r.Seconds), r.Fill, static_cast<double>(r.MaxDistance));
		Check(r.On && r.Reach == 1.5f && r.Seconds == 5.0f && r.Fill == 2 && r.MaxDistance == 60.0f, "the data's shore (rules/tribe.json, D8): reach 1.5, seconds 5, fill 2, maxDistance 60");
		ShoreRules bad = r;
		Check(!LoadShoreRules(R"({ "shore": { "reach": -1 } })", bad).empty() && bad == r, "a bad reach is refused (nothing changed)");
		Check(!LoadShoreRules(R"({ "shore": { "fill": 1.5 } })", bad).empty() && bad == r, "a fill that is no whole number is refused");
		ShoreRules off;
		Check(LoadShoreRules(R"({ "stock": {} })", off).empty() && !off.On, "without the key the clan never drinks at the shore");
	}

	const float dayS = DefaultDaySeconds();
	// ---- the shore point: dry ground by the water, the nearest one
	{
		Clan k(1, 12.0f, false);
		ShoreWater shore;
		glm::vec2 at{ 0.0f };
		Check(shore.Find(*k.bodies[0], k.Camp, k.Tribe_.Config.Economy.Shore, at), "a river 12 m from the camp is found");
		std::fprintf(stderr, "  shore point from the camp: %.1f, %.1f\n", static_cast<double>(at.x), static_cast<double>(at.y));
		Check(at.x <= 12.0f && at.x > 9.0f && ShoreWater::AtWater(*k.bodies[0], at, k.Tribe_.Config.Economy.Shore), "on dry ground at the water's edge");
		Check(!ShoreWater::AtWater(*k.bodies[0], k.Camp, k.Tribe_.Config.Economy.Shore), "the camp itself is not at the water");
		Clan far(1, 90.0f, false);
		ShoreWater other;   // (a memo of its own: the first one keeps the camp's cell of the other river)
		Check(!other.Find(*far.bodies[0], far.Camp, far.Tribe_.Config.Economy.Shore, at), "a river farther than maxDistance (60 m) is not");
	}

	// ---- no well, a river 20 m away: two days, nobody dies of thirst, they drink at the river and come back
	{
		const float river = 20.0f;   // (the camp at x 0: the water 20 m east, D3.2's "camped 20 m from the lake")
		Clan k(3, river, false);
		k.Run(2.0 * static_cast<double>(dayS), river);
		const int drank = k.Logged("drinks at the river"), back = static_cast<int>(std::count_if(k.Back.begin(), k.Back.end(), [](const auto& b) { return b.second; }));
		const double mean = k.ThirstSamples ? k.ThirstSum / static_cast<double>(k.ThirstSamples) : 0.0;
		std::fprintf(stderr, "  no well: %d dead, %d drinks at the river, %d came back, thirst mean %.0f, least %.0f\n", k.Dead(), drank, back, mean, static_cast<double>(k.MinThirst));
		Check(k.Dead() == 0, "no well and a river by the camp: nobody dies in two days");
		Check(drank >= 3, "they drink at the river (\"drinks at the river\")");
		Check(back >= 1, "and come back from it");
		Check(mean > 50.0, "the thirst stays above half on the mean (D3.2)");
		Check(k.Logged("dies of") == 0, "nobody dies");
	}
	// ---- a well by the camp and the river farther: the well
	{
		const float river = 40.0f;
		Clan k(3, river, true);
		k.Run(static_cast<double>(dayS), river);
		std::fprintf(stderr, "  with a well: %d dead, %d drinks at the river, %d drinks\n", k.Dead(), k.Logged("drinks at the river"), k.Logged(") drinks"));
		Check(k.Dead() == 0 && k.Logged("drinks at the river") == 0 && k.Logged(") drinks") > 0, "with a well nearer than the river they drink at the well");
	}

	if (failures) std::fprintf(stderr, "%d check(s) failed\n", failures);
	else std::printf("shore drink: ok\n");
	return failures ? 1 : 0;
}
