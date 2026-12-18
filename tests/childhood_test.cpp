// D18 (GB/Game/Childhood.h): children do not work. The rules as the data gives them and as the section reads them; the stage and what each stage
// may do (by the job ids of work.categories); and on a real clan (a SimRun): a child of 2 takes no work at all and one of 8 only an errand, and both
// refuse the player's order to build.
#include "GB/Game/Childhood.h"
#include "GB/Game/ColonyOrders.h"
#include "GB/Game/JobBoard.h"
#include "GB/Game/SimQA.h"
#include "GB/Game/Society.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/WorkPriorities.h"
#include "GB/World/WorldGen.h"
#include <algorithm>
#include <cstdio>
#include <string>

using namespace GB;

namespace
{
	int g_Fail = 0;
	void Check(bool ok, const std::string& what) { if (!ok) { ++g_Fail; std::fprintf(stderr, "FAIL: %s\n", what.c_str()); } }
}

int GBTest_childhood(int, char**)
{
	const SocietyRules society = DefaultSocietyRules();
	const ChildhoodRules& rules = society.Childhood;
	const float adult = society.Life.ChildUntil;
	Check(rules.NoWorkBelow == 4.0f && adult == 14.0f, "the data: no work below 4, a child until 14");
	Check(Childhood::StageAt(rules, 2.0f, adult) == Childhood::Stage::Infant && Childhood::StageAt(rules, 8.0f, adult) == Childhood::Stage::Errands
		&& Childhood::StageAt(rules, 14.0f, adult) == Childhood::Stage::Adult, "2 is too young, 8 runs errands, 14 is grown");

	// the work as the categories of the data name it
	const WorkCategories& cats = DefaultWorkRules().Categories;
	for (const std::string& e : rules.Errands) Check(cats.CategoryOfJob(e) != nullptr, "the errand " + e + " is a job of work.categories");
	const std::string forage = cats.JobOf("gather", "berry_bush", "berries", { "Item.Food", "Item.Food.Fruit" });
	const std::string build = cats.JobOf("build", "Hut", "", {});
	const std::string research = cats.JobOf("experiment", "pottery", "", {});
	const std::string wood = cats.JobOf("gather", "tree", "wood", { "Item.Resource", "Item.Resource.Wood" });
	Check(forage == "forage" && build == "build" && research == "research" && wood == "wood", "forage, build, research and wood are what the categories say");
	using S = Childhood::Stage;
	for (const std::string& job : { forage, build, research, wood, cats.JobOf("hunt", "deer", "", {}), cats.JobOf("make", "stone_axe", "", {}) })
		Check(!Childhood::Refuses(rules, S::Infant, job, false, 1.0f).empty(), "a child of 2 does no " + job);
	Check(Childhood::Refuses(rules, S::Infant, cats.JobOf("eat", "", "", {}), false, 1.0f).empty() && Childhood::Refuses(rules, S::Infant, cats.JobOf("sleep", "", "", {}), false, 1.0f).empty(),
		"but it eats and sleeps (free: no category takes them)");
	Check(Childhood::Refuses(rules, S::Errands, forage, false, 10.0f).empty(), "a child of 8 forages by hand near the camp");
	Check(!Childhood::Refuses(rules, S::Errands, forage, true, 10.0f).empty(), "not at a node that asks for a tool");
	Check(!Childhood::Refuses(rules, S::Errands, forage, false, rules.Reach + 1.0f).empty(), "nor far from the camp");
	for (const std::string& job : { build, research, wood }) Check(!Childhood::Refuses(rules, S::Errands, job, false, 1.0f).empty(), "a child of 8 does no " + job);
	Check(Childhood::Refuses(rules, S::Adult, build, true, 500.0f).empty(), "a grown one does anything");

	// the section
	SocietyRules r = DefaultSocietyRules();
	Check(LoadSocietyRules(R"({ "society": { "childhood": { "noWorkBelow": 5, "errands": [ "forage" ] } } })", r).empty() && r.Childhood.NoWorkBelow == 5.0f
		&& r.Childhood.Errands == std::vector<std::string>{ "forage" } && r.Childhood.Reach == ChildhoodRules{}.Reach, "the section reads (what it does not say is the default)");
	SocietyRules keep = DefaultSocietyRules();
	Check(!LoadSocietyRules(R"({ "society": { "childhood": { "adultAt": 14 } } })", keep).empty() && keep == DefaultSocietyRules(), "an unknown key is refused (adulthood is life.childUntil)");
	Check(!LoadSocietyRules(R"({ "society": { "childhood": { "noWorkBelow": 20 } } })", keep).empty(), "no work below an age past adulthood is refused");
	Check(!LoadSocietyRules(R"({ "society": { "childhood": { "errands": "forage" } } })", keep).empty(), "errands must be a list");

	// a real clan
	WorldDesc d;
	d.Type = WorldType::Temperate;
	d.Seed = 3;
	d.Resolution = 129;
	const GeneratedWorld world = WorldGenerator::GenerateData(d);
	SimSetup setup;
	setup.World = &world;
	setup.Members = 5;
	SimRun run(setup);
	Check(run.Ok(), "a clan of five" + (run.Ok() ? std::string() : ": " + run.Error()));
	if (run.Ok())
	{
		Tribe& t = run.Brain();
		const std::string baby = t.Members()[0].Name, kid = t.Members()[1].Name;
		t.People().SetAge(baby, 2.0f);
		t.People().SetAge(kid, 8.0f);
		const NewcomerArrival outlook = t.NewcomerOutlook();   // D110: what the interface reads
		Check(t.FreeBeds() == std::max(0, t.Beds() - 5) && outlook.Count == 0 && !outlook.Why.empty(), "D110: the free beds and why nobody comes to a new camp: " + outlook.Why
			+ " (" + std::to_string(t.FreeBeds()) + " free of " + std::to_string(t.Beds()) + ")");
		const ColonyOrders::Reply b = t.Colony().Give(t, baby, "build", { "nothing" }), k = t.Colony().Give(t, kid, "build", { "nothing" });
		Check(!b.Ok && b.Text.find("too young") != std::string::npos, "the child of 2 refuses to build: " + b.Text);
		Check(!k.Ok && k.Text.find("a child") != std::string::npos, "and the one of 8: " + k.Text);
		int babyWork = 0, kidWrong = 0, kidErrands = 0, adultWork = 0;
		for (int step = 0; step < 120; ++step)
		{
			run.Run(5.0);
			for (const TribeMember& m : t.Members())
			{
				if (m.Dead) continue;
				const std::string job = WorkPriorities::JobOf(t, &m, m.Mind.Current.Kind, m.Mind.Current.Target);
				const Job* claim = t.Board().ClaimOf(m.Name);
				const std::string claimed = claim ? WorkPriorities::JobOf(t, &m, claim->Kind, claim->Target) : std::string();
				auto errand = [&](const std::string& j) { return j.empty() || std::find(rules.Errands.begin(), rules.Errands.end(), j) != rules.Errands.end(); };
				if (m.Name == baby) babyWork += !job.empty() || !claimed.empty();
				else if (m.Name == kid) { kidWrong += !errand(job) || !errand(claimed); kidErrands += !job.empty(); }
				else adultWork += !job.empty();
			}
		}
		std::printf("over 600 s: grown ones at work %d, the child of 2 %d, the child of 8 on errands %d and on other work %d (samples)\n", adultWork, babyWork, kidErrands, kidWrong);
		Check(adultWork > 0, "the grown ones work (" + std::to_string(adultWork) + ")");
		Check(babyWork == 0, "the child of 2 never takes work (" + std::to_string(babyWork) + ")");
		Check(kidWrong == 0, "the child of 8 takes only errands (" + std::to_string(kidWrong) + " times other work; " + std::to_string(kidErrands) + " on errands)");
		for (const TribeMember& m : t.Members())
			if (m.Name == kid) Check(t.CarryLimit(m) <= static_cast<int>(rules.Carry), "and carries little (" + std::to_string(t.CarryLimit(m)) + ")");
	}

	std::printf("childhood: %s\n", g_Fail ? "FAILED" : "ok");
	return g_Fail ? 1 : 0;
}
