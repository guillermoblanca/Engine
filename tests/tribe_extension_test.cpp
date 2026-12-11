// T10 K5 (documentation/02_tecnico/arquitectura/TRIBE_REFACTOR.md §3.5): the tribe calls the slots of an extension (GB/Game/TribeExtension.h).
// A clan of six on a generated world (a SimRun, as tribe_roundtrip) with an extension that only counts its calls lives a minute: Step runs
// every update, and each decision goes through Options, Factors and Filter once. Its save key is written and read back. CPU only.
#include "GB/Game/SimQA.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/TribeExtension.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/Ecology.h"
#include "GB/World/WorldGen.h"
#include <cstdio>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>

using namespace GB;

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
	}

	struct Counts
	{
		int Step = 0, Options = 0, Factors = 0, Filter = 0, Saves = 0, Loads = 0;
	};

	// Counts into the test's struct; keeps nothing of the tribe.
	class Counter final : public ITribeExtension
	{
	public:
		explicit Counter(Counts* counts) : m_Counts(counts) {}
		void Step(TribeContext&, float) override { ++m_Counts->Step; }
		void Options(TribeContext&, TribeMember&, std::vector<UtilityOption>&) override { ++m_Counts->Options; }
		void Factors(TribeContext&, TribeMember&, std::vector<UtilityOption>&) override { ++m_Counts->Factors; }
		void Filter(TribeContext&, TribeMember&, std::vector<UtilityOption>&) override { ++m_Counts->Filter; }
		const char* SaveKey() const override { return "counter"; }
		void Save(nlohmann::json& out) const override { ++m_Counts->Saves; out = m_Counts->Step; }
		void Load(const nlohmann::json& in) override { if (in.is_number_integer()) ++m_Counts->Loads; }

	private:
		Counts* m_Counts;
	};
}

int GBTest_tribe_extension(int, char**)
{
	WorldDesc d;
	d.Type = WorldType::Temperate;
	d.Seed = 5;
	d.Resolution = 129;
	const GeneratedWorld world = WorldGenerator::GenerateData(d);
	const std::map<std::string, BuildingDef> buildings = DefaultBuildings();
	const std::map<std::string, SpeciesDef> species = DefaultSpecies();
	SimSetup s;
	s.World = &world;
	s.Members = 6;
	s.Buildings = &buildings;
	s.Species = &species;
	s.GameSeeds = true;
	SimRun run(s);
	Check(run.Ok(), "a clan of six" + (run.Ok() ? std::string() : ": " + run.Error()));
	if (!run.Ok()) return 1;

	Counts counts;
	run.Brain().AddExtension(std::make_unique<Counter>(&counts));
	run.Run(60.0);
	std::printf("step %d, options %d, factors %d, filter %d\n", counts.Step, counts.Options, counts.Factors, counts.Filter);
	Check(counts.Step > 0, "Step is called");
	Check(counts.Options > 0, "Options is called");
	Check(counts.Filter > 0, "Filter is called");
	Check(counts.Options == counts.Factors && counts.Options == counts.Filter, "each decision goes through Options, Factors and Filter once");

	const int saves = counts.Saves, loads = counts.Loads;   // (the run may have saved on its own)
	const std::string saved = run.Brain().ToJson();
	const nlohmann::json j = nlohmann::json::parse(saved, nullptr, false);
	Check(counts.Saves == saves + 1 && j.is_object() && j.contains("counter"), "the extension's key is saved");
	Check(run.Brain().FromJson(saved, false) && counts.Loads == loads + 1, "and loaded back");

	if (failures) std::fprintf(stderr, "%d failure(s)\n", failures);
	else std::printf("tribe_extension: ok\n");
	return failures ? 1 : 0;
}
