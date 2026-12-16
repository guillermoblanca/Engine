// The ages of the material on the large map (2026-12-16, GB/Game/Nomads.h: NomadAge, NomadAgesFrom): the ladder comes from the tree's ages
// (rules/knowledge.json) and names the tree's technologies (the id both layers share); a village works out the copper age only with ore at hand,
// by each of its ways: its own land, an expedition to a deposit it has seen, trade along a road; a lesson of a people that knows it counts only
// for one that has the ore (knowing without the material is not enough); craftsmen to spare are asked; the metal counts in a site's score only
// for a band that knows pottery; the player's band with no order settles by itself. CPU only, on a small world.
#include "GB/Core/Jobs.h"
#include "GB/Game/Nomads.h"
#include "GB/Gameplay/Techs.h"
#include "GB/World/Plan/RegionSummary.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
	}

	constexpr int kCopper = static_cast<int>(GB::WorldMaterial::Copper);

	int AgeIndex(const std::vector<GB::NomadAge>& ages, const std::string& id)
	{
		for (size_t i = 0; i < ages.size(); ++i)
			if (ages[i].Id == id) return static_cast<int>(i);
		return -1;
	}

	// Sends the band to `p` to settle there; true once it has.
	bool SettleAt(GB::NomadWorld& w, int band, glm::vec2 p, int days = 90)
	{
		GB::BandOrder o;
		o.Kind = GB::BandOrderKind::Settle;
		o.Target = p;
		o.HasTarget = true;
		if (!w.Order(band, o)) return false;
		for (int d = 0; d < days && w.Find(band)->State != GB::BandState::Settled; ++d) w.Step();
		return w.Find(band)->State == GB::BandState::Settled && glm::length(w.Find(band)->Position - p) < 600.0f;
	}

	bool WalkTo(GB::NomadWorld& w, int band, glm::vec2 p, int days = 60)
	{
		GB::BandOrder o;
		o.Kind = GB::BandOrderKind::GoTo;
		o.Target = p;
		o.HasTarget = true;
		if (!w.Order(band, o)) return false;
		for (int d = 0; d < days && w.Find(band)->State == GB::BandState::Moving; ++d) w.Step();
		return glm::length(w.Find(band)->Position - p) < 600.0f;
	}

	void Prepare(GB::NomadWorld& w, int band)
	{
		w.Know(band, "flint_knapping", "test");
		w.Know(band, "pottery", "test");
	}
}

int GBTest_nomad_ages(int, char**)
{
	GB::Jobs::SetThreads(2);
	// The ladder from the tree: the ages of rules/knowledge.json whose technology has a step of the tree and whose requirements the large map
	// models, in their order, each by the tree's id.
	const GB::TechTree tree = GB::DefaultTechs();
	std::string left;
	const std::vector<GB::NomadAge> ages = GB::NomadAgesFrom(tree, &left);
	const int stone = AgeIndex(ages, "stone"), clay = AgeIndex(ages, "clay"), copper = AgeIndex(ages, "copper"), bronze = AgeIndex(ages, "bronze");
	Check(stone == 0 && clay == 1 && copper == 2 && bronze == 3, "the ladder is stone, clay, copper, bronze, in the order of the tree's ages");
	if (copper < 0 || bronze < 0) return 1;
	Check(ages[stone].Tech == "flint_knapping" && !ages[stone].Studied && ages[clay].Tech == "pottery" && !ages[clay].Studied, "stone and clay are skills of the land");
	Check(ages[copper].Tech == "smelting" && ages[copper].Studied && ages[copper].Skill == static_cast<int>(GB::BandSkill::Smelting) &&
		ages[copper].Materials == GB::MaterialBit(GB::WorldMaterial::Copper), "the copper age is smelting, worked out with copper ore");
	Check(ages[bronze].Tech == "alloying" && ages[bronze].Studied && (ages[bronze].Materials & GB::MaterialBit(GB::WorldMaterial::Tin)) &&
		std::find(ages[bronze].Requires.begin(), ages[bronze].Requires.end(), "smelting") != ages[bronze].Requires.end(), "the bronze age is alloying, with tin, after smelting");
	bool shared = true;
	for (const GB::NomadAge& a : ages)
	{
		const GB::TechDef* def = tree.Find(a.Tech);
		bool inAge = false;
		for (const GB::MaterialAge& m : tree.Rules.Ages)
			if (m.Id == a.Id) inAge = std::find(m.Techs.begin(), m.Techs.end(), a.Tech) != m.Techs.end();
		shared = shared && def && def->Tier == a.Tier && inAge;
	}
	Check(shared, "every age of the large map is an age of the tree, named by a technology of the tree with its step");
	Check(left.find("glass") != std::string::npos && left.find("mudbrick_building") != std::string::npos, "the glass age waits: what it requires is not modelled on the large map");
	Check(left.find("iron") != std::string::npos && left.find("no step") != std::string::npos, "the iron age waits: forging has no step of the tree yet");

	GB::WorldBiomeCatalog catalog;
	if (const std::string error = GB::LoadWorldBiomesFile(std::string(GB_ASSETS_DIR) + "/data/world/biomes.json", catalog); !error.empty())
	{
		std::fprintf(stderr, "FAIL: %s\n", error.c_str());
		return 1;
	}
	GB::WorldPlanDesc desc;
	desc.Seed = 3;
	desc.Size = 40000.0f;
	desc.ContinentScale = 28000.0f;
	desc.MountainScale = 13000.0f;
	const GB::WorldPlan plan = GB::BuildWorldPlan(desc, catalog);
	const GB::WorldSummary summary = GB::WorldSummary::Build(plan, catalog);

	GB::NomadParams params;
	params.Seed = 3;
	params.Bands = 1;
	params.StartPopulation = 30.0f;
	params.Ages = ages;
	params.AgeStudyDays = 200.0f;          // (some four months of study with ore at hand: the test needs no decade)
	params.SpecialistsPerAge = 0.0f;       // (the gate of the craftsmen is checked apart)

	// A copper deposit A and a farmable place B without copper in its land, some 6 to 12 km from the nearest deposit (A).
	glm::vec2 A{ 0.0f }, B{ 0.0f };
	bool found = false;
	{
		GB::NomadWorld probe(summary, params);
		for (uint32_t j = 4; j + 4 < summary.N() && !found; j += 2)
			for (uint32_t i = 4; i + 4 < summary.N() && !found; i += 2)
			{
				const GB::SummaryCell& c = summary.At(i, j);
				const glm::vec2 p = summary.CellCentre(i, j);
				const float d = probe.DepositDistance(p, GB::WorldMaterial::Copper);
				if (!c.Land() || c.Fertility < 0.4f || c.FreshWater > 1500.0f || d < 6000.0f || d > 12000.0f) continue;
				// the deposit: the nearest copper cell (searched round B)
				float best = 1e9f;
				for (uint32_t jj = 0; jj < summary.N(); ++jj)
					for (uint32_t ii = 0; ii < summary.N(); ++ii)
						if ((summary.At(ii, jj).Materials & GB::MaterialBit(GB::WorldMaterial::Copper)) && summary.At(ii, jj).Land())
							if (const float dd = glm::length(summary.CellCentre(ii, jj) - p); dd < best) { best = dd; A = summary.CellCentre(ii, jj); }
				B = p;
				found = best < 12500.0f;
			}
	}
	Check(found, "the world has a copper deposit and a fertile place some kilometres from it");
	if (!found) return 1;

	// 1. Its own land: a village on the deposit digs it and works out smelting.
	{
		GB::NomadWorld w(summary, params);
		Check(SettleAt(w, 0, A), "a band settles on the copper deposit");
		Prepare(w, 0);
		w.RunDays(500);
		const GB::Band& b = *w.Find(0);
		Check(b.Land & GB::MaterialBit(GB::WorldMaterial::Copper), "its land holds copper");
		Check(b.OreBy[kCopper][static_cast<size_t>(GB::OreRoute::Land)] > 0.0f, "it digs copper from its own land");
		Check(w.KnowsTech(b, "smelting") && b.Knows(GB::BandSkill::Smelting) && w.AgeName(b) == "copper", "it reaches the copper age (smelting)");
		bool route = false;
		for (const GB::NomadAgeStep& s : b.Steps) route = route || (s.Age == copper && s.Route == "own land");
		Check(route, "by its own land");
	}

	// The craftsmen: with none to spare (a village too small for the step), no study, whatever ore it has.
	{
		GB::NomadParams p = params;
		p.SpecialistsPerAge = 50.0f;
		GB::NomadWorld w(summary, p);
		Check(SettleAt(w, 0, A), "a band settles on the deposit (no craftsmen)");
		Prepare(w, 0);
		w.RunDays(500);
		const GB::Band& b = *w.Find(0);
		Check(!w.KnowsTech(b, "smelting") && (b.AgeStudy.empty() || b.AgeStudy[static_cast<size_t>(copper)] == 0.0f), "without craftsmen to spare it does not study smelting");
	}

	// 2. An expedition: a village whose land lacks copper sends a party to the deposit it has seen.
	{
		GB::NomadParams p = params;
		p.TradeOre = 0.0f;
		GB::NomadWorld w(summary, p);
		Check(WalkTo(w, 0, A), "the band walks by the deposit (and sees it)");
		Check(SettleAt(w, 0, B), "then settles away from it");
		Prepare(w, 0);
		Check(!(w.Find(0)->Land & GB::MaterialBit(GB::WorldMaterial::Copper)), "the village's land has no copper");
		w.RunDays(900);
		const GB::Band& b = *w.Find(0);
		Check(b.Expeditions > 0 && b.OreBy[kCopper][static_cast<size_t>(GB::OreRoute::Expedition)] > 0.0f, "it sends expeditions and they bring copper");
		bool route = false;
		for (const GB::NomadAgeStep& s : b.Steps) route = route || (s.Age == copper && s.Route == "expedition");
		Check(route, "it works out smelting by the ore of its expeditions");
		bool logged = false;
		for (const GB::NomadEvent& e : w.Events()) logged = logged || (e.Band == 0 && e.Text.find("to dig copper") != std::string::npos);
		Check(logged, "an expedition is told");
	}

	// 3. Trade and teaching: a village on the deposit that knows smelting, a neighbour along a road that does not dig nor send expeditions.
	auto neighbours = [&](float tradeOre, GB::NomadWorld*& out) -> bool
	{
		GB::NomadParams p = params;
		p.Bands = 2;
		p.PlayerBand = -1;
		p.ExpeditionDays = 0.0f;
		p.TradeOre = tradeOre;
		p.Rivalry = 0.0f;          // (at peace: the test is about what moves along the road, not about the quarrels of neighbours)
		p.QuarrelChance = 0.0f;
		out = new GB::NomadWorld(summary, p);
		GB::NomadWorld& w = *out;
		if (!SettleAt(w, 0, A) || !SettleAt(w, 1, B)) return false;
		Prepare(w, 0);
		Prepare(w, 1);
		w.Know(0, "smelting", "test");
		w.RunDays(900);
		return true;
	};
	{
		GB::NomadWorld* w = nullptr;
		Check(neighbours(3.0f, w), "two villages settle, on the deposit and away from it");
		const GB::Band& seller = *w->Find(0);
		const GB::Band& buyer = *w->Find(1);
		Check(!w->Routes().empty(), "they open a road");
		Check(buyer.OreBy[kCopper][static_cast<size_t>(GB::OreRoute::Trade)] > 0.0f && buyer.Got[GB::kGoodMaterial + kCopper] > 0.0f &&
			seller.Given[GB::kGoodMaterial + kCopper] > 0.0f, "the copper goes along the road, on both ledgers");
		Check(!w->Routes().empty() && w->Routes()[0].Goods[GB::kGoodMaterial + kCopper] > 0.0f, "the road's ledger counts the copper");
		Check(!buyer.AgeTaught.empty() && buyer.AgeTaught[static_cast<size_t>(copper)] > 0.0f && seller.Given[GB::kGoodKnowledge] > 0.0f, "the one with the ore is taught smelting");
		bool route = false;
		for (const GB::NomadAgeStep& s : buyer.Steps) route = route || (s.Age == copper && s.Route.find("trade") != std::string::npos);
		Check(w->KnowsTech(buyer, "smelting") && route, "it reaches the copper age by traded ore");
		delete w;
	}
	{
		// the same with no ore moving: the neighbour knows the people who smelt but has nothing to smelt
		GB::NomadWorld* w = nullptr;
		Check(neighbours(0.0f, w), "two villages settle (no ore trade)");
		const GB::Band& other = *w->Find(1);
		Check(other.Trades > 0, "they still meet and trade food");
		Check((other.AgeTaught.empty() || other.AgeTaught[static_cast<size_t>(copper)] == 0.0f) && !w->KnowsTech(other, "smelting"),
			"knowing without the material is not enough: no lesson, no smelting");
		delete w;
	}

	// The site with memory: the metal counts for a band that knows pottery, on a site it could live on, by MetalSite at most.
	{
		GB::NomadWorld w(summary, params);
		const GB::SiteScore before = w.EvaluateSite(A, 0);
		Check(before.Metal == 0.0f, "a band that does not know pottery sees no metal");
		w.Know(0, "pottery", "test");
		const GB::SiteScore after = w.EvaluateSite(A, 0);
		Check(after.Metal >= 0.0f && after.Metal <= 1.0f && std::abs(after.Total - before.Total - params.MetalSite * after.Metal) < 1e-5f, "the metal adds MetalSite x its share");
		Check(after.Metal == 0.0f || (after.CanFarm && !after.Has(GB::SiteWarning::NoWater) && !after.Has(GB::SiteWarning::LittleFood)), "only on a site it could live on");
	}

	// The player's band with no order settles by itself, as the others (unless told to wait).
	{
		GB::NomadParams p = params;
		p.Ages.clear();
		GB::NomadWorld w(summary, p);
		Check(w.Find(0)->Player, "band 0 is the player's");
		w.RunDays(4 * 365);
		Check(w.Find(0)->State == GB::BandState::Settled, "the player's band in auto settles by itself");
		p.PlayerSettlesAuto = false;
		GB::NomadWorld waits(summary, p);
		waits.RunDays(4 * 365);
		Check(waits.Find(0)->State != GB::BandState::Settled, "told to wait, it does not");
	}

	if (failures == 0) std::printf("nomad_ages: ok\n");
	return failures == 0 ? 0 : 1;
}
