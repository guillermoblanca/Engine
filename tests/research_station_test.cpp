// T380 (documentation/01_diseno/HOGARES_Y_SABER.md B8): the research station. The rule of the shipped data (knowledge.researchStation) and the
// lore stone that gives it; the rule round-trips and a tree without it names no station; the planner asks for one place to research per clan;
// the ledger of what moved a technology on, by origin, and its save; T412: the research posts are saved with the queue. CPU only, no Tribe.
#include "GB/Game/Knowledge.h"
#include "GB/Game/ResearchQueue.h"
#include "GB/Game/SettlementPlanner.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/ShippedContent.h"
#include "GB/Gameplay/Techs.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
	}

	bool Wants(const std::vector<GB::BuildingNeed>& needs, const std::string& id)
	{
		return std::any_of(needs.begin(), needs.end(), [&](const GB::BuildingNeed& n) { return n.Building == id; });
	}
}

int GBTest_research_station(int, char**)
{
	using namespace GB;
	// ---- the data: the rule and the building that gives the station
	const TechTree shipped = DefaultTechs();
	const ResearchStationRule& rule = shipped.Rules.ResearchStation;
	Check(rule.Station == "research" && rule.Without == 0.75f && rule.Seats == 2, "the shipped rule: station research, 0.75 without it (T432, R4), 2 seats");
	const std::map<std::string, BuildingDef> buildings = DefaultBuildings();
	const auto lore = buildings.find("lore_stone");
	Check(lore != buildings.end() && lore->second.Station == "research" && lore->second.Tech.empty(), "the lore stone gives the station research");
	bool locked = false;
	for (const auto& [id, t] : shipped.Techs) locked = locked || std::find(t.Buildings.begin(), t.Buildings.end(), "lore_stone") != t.Buildings.end();
	Check(!locked, "and is common knowledge: no technology opens it");

	TechTree back;
	Check(LoadTechs(TechsToJson(shipped), back).empty() && back.Rules.ResearchStation == rule, "the rule round-trips");
	TechTree bare;
	Check(LoadTechs(R"({ "knowledge": { "seed": 3 } })", bare).empty() && bare.Rules.ResearchStation.Station.empty(), "without the rule no station is named");
	TechTree odd = bare;
	Check(!LoadTechs(R"({ "knowledge": { "researchStation": { "station": "research", "without": 0 } } })", odd).empty(), "a station that gives nothing without it (without 0) is refused");
	Check(!LoadTechs(R"({ "knowledge": { "researchStation": { "station": "research", "seats": 0 } } })", odd).empty(), "a station with no seats is refused");

	// ---- the planner: one place to research per clan
	{
		std::map<std::string, BuildingDef> defs;
		defs["lore"].Id = "lore";
		defs["lore"].Name = "lore";
		defs["lore"].Station = "research";
		SettlementFacts f;
		f.Buildings = &defs;
		f.Alive = 4;
		f.MaxOpenSites = 2;
		Check(!Wants(PlanBuildingNeeds(f), "lore"), "without the rule the planner does not ask for it");
		f.ResearchStation = "research";
		const std::vector<BuildingNeed> needs = PlanBuildingNeeds(f);
		Check(Wants(needs, "lore") && needs.front().Urgency > 0.3f && needs.front().Urgency < 1.5f, "with it, it asks for one, low-middle (under a station a recipe needs)");
		f.Sites.push_back({ &defs["lore"], { 10.0f, 0.0f }, false });
		Check(!Wants(PlanBuildingNeeds(f), "lore"), "one being built answers it");
	}

	// ---- the ledger: what moved a technology on, by origin, and its save
	{
		TechTree tree;
		Check(LoadTechs(R"({ "techs": [ { "id": "basketry", "discovery": { "experiment": 0.0, "observe": 0.1, "teach": 0.1 } } ], "knowledge": { "seed": 3 } })", tree).empty(), "a small tree");
		ClanKnowledge k;
		k.SetTechs(&tree);
		k.Join("Ana");
		k.Instruct("Ana", "basketry", 0.08f, "by working fiber", LearnFrom::Using);
		k.Instruct("Ana", "basketry", 0.05f, "from an envoy");
		const AgentKnowledge* a = k.Of("Ana");
		const ResearchLedger l = a && a->Ledger.count("basketry") ? a->Ledger.at("basketry") : ResearchLedger{};
		Check(a && std::abs(l.Using - 0.08f) < 1e-4f && std::abs(l.Other - 0.05f) < 1e-4f && l.Tries == 0, "using the material and an envoy are told apart");
		ClanKnowledge again;
		again.SetTechs(&tree);
		again.Join("Ana");
		Check(again.FromJson(k.ToJson()) && again.Of("Ana")->Ledger == a->Ledger, "the ledger is saved with the clan's knowledge");
		ClanKnowledge old;
		old.SetTechs(&tree);
		old.Join("Ana");
		Check(old.FromJson(R"({ "known": [], "lesson": 0, "agents": { "Ana": { "progress": { "basketry": 0.2 } } } })") && old.Of("Ana")->Ledger.empty(), "a save from before has none");
		k.Instruct("Ana", "basketry", 1.0f, "by working fiber", LearnFrom::Using);
		Check(k.Knows("Ana", "basketry") && k.Of("Ana")->Ledger.empty(), "a technology learnt leaves the ledger");
	}

	// ---- T412: the research posts, saved with the queue (a save from before has none)
	{
		ResearchQueue q;
		Check(q.Empty() && q.Posts().empty(), "no queue and no post: empty (nothing saved)");
		q.SetPost("Ana", { "Lore stone 1", 1 });
		Check(!q.Empty() && q.PostOf("Ana") && q.PostOf("Ana")->Seat == 1 && !q.PostOf("Biel"), "a post alone makes it worth saving");
		ResearchQueue back;
		Check(back.FromJson(q.ToJson()) && back.Posts() == q.Posts(), "the posts round-trip");
		ResearchQueue old;
		Check(old.FromJson(R"({ "version": 1, "queue": [ "pottery" ] })") && old.Posts().empty() && old.All().size() == 1, "a save from before has no post");
		Check(!old.FromJson(R"({ "version": 1, "queue": [], "posts": [ { "member": "Ana", "building": "Lore stone 1", "seat": -1 } ] })") && old.All().size() == 1,
			"a post with no seat is refused (and nothing changes)");
		Check(back.DropPost("Ana") && back.Empty() && !back.DropPost("Ana"), "a post dropped");
	}

	if (failures) std::fprintf(stderr, "%d failure(s)\n", failures);
	else std::printf("research_station: all checks passed\n");
	return failures ? 1 : 0;
}
