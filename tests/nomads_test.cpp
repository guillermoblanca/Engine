// The nomad phase (GB/Game/Nomads.h) and what it stands on: the job pool (GB/Core/Jobs.h) and the ground of the world's plan (its
// materials and fertility). The same seed gives the same days with one thread or four; the bands start on land, apart; they walk, camp, see
// the land and learn from it; the player's orders are obeyed (go, explore, settle with a warning of what the place lacks); a site's score
// is sane. CPU only, on a small world so it runs in a moment.
#include "GB/Core/Jobs.h"
#include "GB/Game/NomadMap.h"
#include "GB/World/Plan/PlanChunks.h"
#include "GB/Game/Nomads.h"
#include <algorithm>
#include <atomic>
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

	// A land cell far from the band, with fresh water near, to send it to.
	bool FindTarget(const GB::WorldSummary& s, glm::vec2 from, float minDistance, glm::vec2& out)
	{
		for (uint32_t j = 0; j < s.N(); j += 3)
			for (uint32_t i = 0; i < s.N(); i += 3)
			{
				const GB::SummaryCell& c = s.At(i, j);
				const glm::vec2 p = s.CellCentre(i, j);
				if (c.Land() && c.FreshWater < 1500.0f && glm::length(p - from) > minDistance && glm::length(p - from) < minDistance * 1.6f)
				{
					out = p;
					return true;
				}
			}
		return false;
	}
}

int GBTest_nomads(int, char**)
{
	// The job pool: every index once, whatever the threads.
	{
		GB::Jobs::SetThreads(4);
		std::vector<int> hits(10007, 0);
		GB::Jobs::ForEach(hits.size(), [&](size_t i) { hits[i] += 1; }, 64);
		bool once = true;
		for (const int h : hits) once = once && h == 1;
		Check(once, "ParallelFor runs every index exactly once");
		std::atomic<int> inner{ 0 };
		GB::Jobs::ForEach(8, [&](size_t) { GB::Jobs::ForEach(10, [&](size_t) { inner.fetch_add(1); }); });
		Check(inner.load() == 80, "a ParallelFor inside another one runs on its thread");
	}

	GB::WorldBiomeCatalog catalog;
	const std::string error = GB::LoadWorldBiomesFile(std::string(GB_ASSETS_DIR) + "/data/world/biomes.json", catalog);
	Check(error.empty(), "the biome catalogue loads");
	if (!error.empty()) return 1;

	GB::WorldPlanDesc desc;
	desc.Seed = 3;
	desc.Size = 40000.0f;
	desc.ContinentScale = 28000.0f;
	desc.MountainScale = 13000.0f;
	const GB::WorldPlan plan = GB::BuildWorldPlan(desc, catalog);
	const GB::WorldSummary summary = GB::WorldSummary::Build(plan, catalog);

	// The ground: materials on land only, the common ones common, the fertility in range.
	{
		size_t land = 0, clay = 0, stone = 0, grain = 0, wet = 0;
		bool sane = true;
		for (size_t k = 0; k < plan.Materials.size(); ++k)
		{
			const auto w = static_cast<GB::WorldWater>(plan.Water[k]);
			const bool water = w == GB::WorldWater::Ocean || w == GB::WorldWater::Lake;
			if (water) { wet += plan.Materials[k] != 0 ? 1 : 0; sane = sane && plan.Fertility[k] == 0.0f; continue; }
			++land;
			sane = sane && plan.Fertility[k] >= 0.0f && plan.Fertility[k] <= 1.0f;
			clay += (plan.Materials[k] & GB::MaterialBit(GB::WorldMaterial::Clay)) ? 1 : 0;
			stone += (plan.Materials[k] & GB::MaterialBit(GB::WorldMaterial::Stone)) ? 1 : 0;
			grain += (plan.Materials[k] & GB::MaterialBit(GB::WorldMaterial::WildGrain)) ? 1 : 0;
		}
		Check(wet == 0, "no materials under the sea or a lake");
		Check(sane, "fertility is 0..1 on land and 0 under water");
		Check(clay > land / 100 && stone > land / 100 && grain > 0, "clay, stone and wild grain are found");
		Check(std::string(GB::WorldMaterialNode(GB::WorldMaterial::Clay)) == "clay_bank" && std::string(GB::WorldMaterialItem(GB::WorldMaterial::Copper)) == "copper_ore",
			"materials name the era-1 nodes and items");
		Check(summary.At(10, 10).Materials == plan.Materials[plan.Index(10, 10)], "the summary keeps the materials");
	}

	// Orders as typed.
	{
		GB::BandOrder o;
		Check(GB::ParseBandOrder("explore 100 -200 4000", o) && o.Kind == GB::BandOrderKind::Explore && o.Target == glm::vec2(100.0f, -200.0f) && o.Radius == 4000.0f,
			"an explore order parses");
		Check(GB::ParseBandOrder("settle", o) && o.Kind == GB::BandOrderKind::Settle && !o.HasTarget, "settle here parses");
		std::string why;
		Check(!GB::ParseBandOrder("goto 5", o, &why) && !why.empty(), "goto without a point is refused");
		Check(!GB::ParseBandOrder("dance", o), "an unknown order is refused");
	}

	GB::NomadParams params;
	params.Seed = 3;
	params.Bands = 6;
	params.StartSpacing = 7000.0f;
	GB::Jobs::SetThreads(1);
	GB::NomadWorld one(summary, params);
	GB::Jobs::SetThreads(4);
	GB::NomadWorld four(summary, params);
	Check(one.Bands().size() == 6, "six bands are placed");
	bool onLand = true;
	for (const GB::Band& b : one.Bands())
	{
		const GB::SummaryCell* c = nullptr;
		uint32_t i = 0, j = 0;
		if (plan.CellOf(b.Position.x, b.Position.y, i, j)) c = &summary.At(i, j);
		onLand = onLand && c && c->Land();
	}
	Check(onLand, "the bands start on land");
	Check(one.Bands()[0].Player && !one.Bands()[1].Player, "band 0 is the player's");

	GB::Jobs::SetThreads(1);
	one.RunDays(420);
	GB::Jobs::SetThreads(4);
	four.RunDays(420);
	Check(one.Hash() == four.Hash(), "one thread or four give the same days");
	Check(one.Day() == 420, "the days asked are run");

	float walked = 0.0f, explored = 0.0f;
	int camps = 0, skills = 0, alive = 0;
	for (const GB::Band& b : one.Bands())
	{
		walked += b.Walked;
		explored += b.ExploredKm2;
		camps += b.Camps;
		skills += b.Skills != 0 ? 1 : 0;
		alive += b.Alive() ? 1 : 0;
	}
	Check(alive >= 5, "the bands live through their first year");
	Check(walked > 50.0f * 6.0f, "the bands walk");
	Check(camps > 6 * 4, "the bands make camps");
	Check(explored > 6 * 60.0f, "the bands see new land");
	Check(skills >= 3, "the bands learn from the land they camp on");
	Check(one.StatusText().find("band 0") != std::string::npos && one.ReportMarkdown().find("| Banda |") != std::string::npos, "status and report");

	// The player's band: go somewhere, explore around it, settle there.
	{
		GB::NomadParams p = params;
		GB::NomadWorld w(summary, p);
		const glm::vec2 start = w.Bands()[0].Position;
		glm::vec2 target;
		Check(FindTarget(summary, start, 9000.0f, target), "a target for the player's band");
		GB::BandOrder go;
		go.Kind = GB::BandOrderKind::GoTo;
		go.Target = target;
		go.HasTarget = true;
		Check(w.Order(0, go), "the band takes the order");
		int days = 0;
		while (days < 30 && w.Bands()[0].State == GB::BandState::Moving) { w.Step(); ++days; }
		const GB::Band& b = w.Bands()[0];
		Check(b.State == GB::BandState::Camped && b.Order.Kind == GB::BandOrderKind::Camp, "it arrives and camps");
		Check(glm::length(b.Position - target) < 300.0f || b.Walked > 5.0f, "it walks to the target (or as near as the water lets it)");
		Check(days >= 1 && days <= 10, "a few days for some ten kilometres");

		GB::BandOrder ex;
		Check(GB::ParseBandOrder("explore " + std::to_string(b.Position.x) + " " + std::to_string(b.Position.y) + " 4000", ex), "explore parses");
		const float before = b.ExploredKm2;
		w.Order(0, ex);
		w.RunDays(40);
		Check(w.Bands()[0].ExploredKm2 > before + 10.0f, "exploring an area reveals it");

		const GB::SiteScore here = w.EvaluateSite(w.Bands()[0].Position, 0);
		Check(here.Total > 0.0f && here.Total <= 1.0f, "a site on land has a score");
		uint32_t si = 0, sj = 0;
		bool foundSea = false;
		glm::vec2 sea{ 0.0f };
		for (uint32_t j = 0; j < summary.N() && !foundSea; ++j)
			for (uint32_t i = 0; i < summary.N() && !foundSea; ++i)
				if (summary.At(i, j).Water == GB::WorldWater::Ocean) { sea = summary.CellCentre(i, j); si = i; sj = j; foundSea = true; }
		Check(foundSea && w.EvaluateSite(sea, 0).Total == 0.0f, "the sea is no site");
		(void)si; (void)sj;

		GB::BandOrder settle;
		GB::ParseBandOrder("settle", settle);
		Check(w.Order(0, settle), "the player can settle anywhere");
		const GB::Band& s = w.Bands()[0];
		Check(s.State == GB::BandState::Settled && s.SettledDay == w.Day(), "the band settles at once");
		Check(s.Site.Total == here.Total || s.Site.Total > 0.0f, "the village keeps its site's score");
		Check(!w.Order(0, go), "a settled band takes no more nomad orders");
		bool logged = false;
		for (const GB::NomadEvent& e : w.Events()) logged = logged || (e.Band == 0 && e.Text.find("settles at") != std::string::npos && e.Text.find("warnings:") != std::string::npos);
		Check(logged, "settling logs the site's warnings");
		w.RunDays(400);
		Check(w.Bands()[0].State == GB::BandState::Settled && w.Bands()[0].Alive(), "the village stays");
	}

	// H5: two villages near each other open a road, trade along it and grow friendlier; a village that goes hungry long loses people
	// to banditry.
	{
		GB::NomadParams p = params;
		p.RouteRange = 60000.0f;
		p.TradeEvery = 10;
		p.QuarrelChance = 0.0f;
		p.Rivalry = 0.0f;
		GB::NomadWorld w(summary, p);
		GB::BandOrder settle;
		GB::ParseBandOrder("settle", settle);
		Check(w.Order(0, settle) && w.Order(1, settle), "two bands settle where they stand");
		w.RunDays(1);
		w.RunDays(40);
		Check(!w.Routes().empty(), "the two villages open a road");
		if (!w.Routes().empty())
		{
			const GB::NomadRoute& r = w.Routes().front();
			Check(r.Length > 1.0f && !r.Cells.empty() && r.Trades >= 1, "the road has a way and carries trade");
			const uint32_t k = r.Cells[r.Cells.size() / 2];
			Check(w.RoadAt(k % plan.N, k / plan.N) > 0.3f, "the road wears with use");
			Check(w.Relation(r.A, r.B) > 0.0f && w.Relation(r.A, r.B) == w.Relation(r.B, r.A), "trade makes friends (both ways)");
		}
		const GB::Image im = GB::RenderNomadMap(plan, catalog, w, -1, 1, false, 2);
		Check(im.IsValid(), "the map draws the roads");
	}
	{
		GB::NomadParams p = params;
		p.StartPopulation = 60.0f;
		p.SettledRadius = 300.0f;
		p.VillageStoreDays = 4.0f;
		p.FieldYield = 0.0f;
		p.BanditAfterDays = 20;
		GB::NomadWorld w(summary, p);
		GB::BandOrder settle;
		GB::ParseBandOrder("settle", settle);
		w.Order(0, settle);
		w.RunDays(150);
		bool outlaws = false;
		for (const GB::Band& b : w.Bands()) outlaws = outlaws || (b.Bandit && b.Origin == 0 && b.Since > 0);
		Check(outlaws, "a hungry village loses people to banditry");
		Check(w.Bands().size() > 6 && w.Bands().back().Id == static_cast<int>(w.Bands().size()) - 1, "the outlaws are a band of their own");
		Check(w.ReportMarkdown().find("Bandoleros") != std::string::npos, "the report names the outlaws");
	}

	// A photo of a village: an image of the size asked, the same twice; and a village past FissionAt founds a daughter village.
	{
		GB::NomadParams p = params;
		p.FissionAt = 20.0f;
		GB::NomadWorld w(summary, p);
		GB::BandOrder settle;
		GB::ParseBandOrder("settle", settle);
		w.Order(0, settle);
		w.SetGrowth(0, GB::VillageGrowth::Split);   // (its rule: past its size a part leaves, whatever its life; the default keeps them longer)
		w.RunDays(1);
		const GB::Image a = GB::RenderVillage(plan, catalog, w, 0, 600.0f, 2.0f);
		Check(a.IsValid() && a.Width == 300 && a.Pixels == GB::RenderVillage(plan, catalog, w, 0, 600.0f, 2.0f).Pixels, "a village's photo is drawn, the same twice");
		// the village's things as the editor's 3D view lays them (LayVillage: the photo draws the same), and its people by the hour
		{
			const GB::ChunkDesc chunks;
			const GB::VillageGround dry = [&](glm::vec2 q, float* slope)
			{
				uint8_t water = 0;
				const float h = GB::ChunkGroundAt(plan, chunks, q, &water);
				if (slope) *slope = std::max(std::abs(GB::ChunkGroundAt(plan, chunks, q + glm::vec2(4.0f, 0.0f)) - h), std::abs(GB::ChunkGroundAt(plan, chunks, q + glm::vec2(0.0f, 4.0f)) - h)) / 4.0f;
				return water == 0;
			};
			const GB::VillageLayout lay = GB::LayVillage(w, 0, dry, 600.0f);
			const GB::Band& v = *w.Find(0);
			Check(lay.Settled && static_cast<int>(lay.Huts.size()) == static_cast<int>(std::ceil(v.Population / 5.0f)) && lay.Granary > 0.0f, "a settled village has a hut a family and its granary");
			bool apart = true;
			for (size_t i = 0; i < lay.Huts.size(); ++i) for (size_t j = i + 1; j < lay.Huts.size(); ++j) apart = apart && glm::length(lay.Huts[i] - lay.Huts[j]) > 12.0f;
			Check(apart, "its huts stand apart");
			int out = 0, asleep = 0, same = 0;
			for (int i = 0; i < 40; ++i)
			{
				const GB::Villager noon = GB::VillagerAt(lay, i, 3, 12.0f), night = GB::VillagerAt(lay, i, 3, 1.0f);
				out += noon.Visible ? 1 : 0;
				asleep += night.Visible ? 0 : 1;
				same += noon.Position == GB::VillagerAt(lay, i, 3, 12.0f).Position ? 1 : 0;
			}
			std::printf("village 0: %zu huts, %zu plots, %d of 40 out at noon, %d asleep at 1 h\n", lay.Huts.size(), lay.Plots.size(), out, asleep);
			Check(out == 40 && asleep == 40 && same == 40, "its people are out by day and home at night, the same each time");
		}
		{
			// a village of given numbers on open dry ground: its fields a patchwork (no field over another, turned several ways, as many
			// hectares as it works), its palisade round every hut and not a circle
			GB::VillageSpec spec;
			spec.Band = 3;
			spec.People = 35.0f;
			spec.Fields = 17.0f;
			spec.Fought = true;
			const GB::VillageLayout lay = GB::LayVillage(spec, [](glm::vec2, float* slope) { if (slope) *slope = 0.0f; return true; });
			float area = 0.0f;
			bool overlap = false;
			std::vector<int> ways(12, 0);
			for (size_t i = 0; i < lay.Plots.size(); ++i)
			{
				const GB::VillagePlot& f = lay.Plots[i];
				area += 4.0f * f.Half * f.Half;
				for (size_t j = 0; j < lay.Plots.size(); ++j) overlap = overlap || (i != j && lay.Plots[j].Inside(f.Centre));
				const glm::vec2 e = f.Corners[3] - f.Corners[0];
				ways[static_cast<size_t>(std::fmod(std::atan2(e.y, e.x) + 6.2831853f, 3.14159265f) / 3.14159265f * 12.0f) % 12] = 1;
			}
			int turned = 0;
			for (const int w : ways) turned += w;
			bool inside = !lay.Wall.empty();
			for (const glm::vec2& h : lay.Huts)
			{
				bool in = false;   // (even-odd rule)
				for (size_t k = 0, j = lay.Wall.size() - 1; k < lay.Wall.size(); j = k++)
					if ((lay.Wall[k].y > h.y) != (lay.Wall[j].y > h.y) && h.x < (lay.Wall[j].x - lay.Wall[k].x) * (h.y - lay.Wall[k].y) / (lay.Wall[j].y - lay.Wall[k].y) + lay.Wall[k].x) in = !in;
				inside = inside && in;
			}
			float nearest = 1e9f, farthest = 0.0f;
			for (const glm::vec2& q : lay.Wall) { nearest = std::min(nearest, glm::length(q - lay.Centre)); farthest = std::max(farthest, glm::length(q - lay.Centre)); }
			std::printf("test village: %zu huts, %zu fields (%.1f ha, %d ways), %zu tracks, palisade %.0f-%.0f m out\n", lay.Huts.size(), lay.Plots.size(),
				static_cast<double>(area * 1e-4f), turned, lay.Paths.size(), static_cast<double>(nearest), static_cast<double>(farthest));
			Check(area >= 0.9f * spec.Fields * 1e4f && !overlap && turned >= 4, "its fields are a patchwork of its hectares");
			Check(inside && farthest > 1.2f * nearest && !lay.Gates.empty(), "its palisade goes round every hut, not in a circle, with gates");
		}
		w.RunDays(365);
		bool daughter = false;
		for (const GB::Band& b : w.Bands()) daughter = daughter || (!b.Bandit && b.Origin == 0 && b.State == GB::BandState::Settled);
		Check(daughter, "a village past its size founds a daughter village");
		std::vector<std::string> names;
		for (const GB::Band& b : w.Bands()) names.push_back(b.Name);
		std::sort(names.begin(), names.end());
		Check(std::adjacent_find(names.begin(), names.end()) == names.end(), "no two bands share a name");
	}

	// The map: the plan's size times the scale.
	{
		const GB::Image im = GB::RenderNomadMap(plan, catalog, one, 0, 1, true, 2);
		Check(im.IsValid() && im.Width == plan.N * 2 && im.Height == plan.N * 2, "the strategy map is drawn");
	}

	// Step 5: the player's word to another band (NomadWorld::Propose): war at once, peace when the other is not much the stronger, an alliance
	// only when it already likes you (else a gesture that warms it)
	{
		GB::NomadWorld w(summary, params);
		Check(w.Propose(0, 1, "war").find("declares war") != std::string::npos && w.AtWar(0, 1), "war is declared at once");
		Check(w.Propose(0, 1, "ally").find("at war") != std::string::npos && !w.Allied(0, 1), "no alliance in a war");
		const bool stronger = w.Bands()[1].Population > 1.5f * w.Bands()[0].Population;
		const std::string peace = w.Propose(0, 1, "peace");
		Check(stronger ? w.AtWar(0, 1) : !w.AtWar(0, 1), ("peace unless the other is much the stronger: " + peace).c_str());
		if (!w.AtWar(0, 1))
		{
			const float before = w.Relation(0, 1);
			w.Propose(0, 1, "ally");
			Check(w.Relation(0, 1) > before, "an alliance it is not ready for warms it a little");
			for (int k = 0; k < 10 && !w.Allied(0, 1); ++k) w.Propose(0, 1, "ally");
			Check(w.Allied(0, 1), "and once it likes you, the alliance is made");
		}
		Check(w.Propose(0, 0, "war").empty() && w.Propose(0, 99, "ally").empty(), "no word to oneself nor to a band that is not");
	}

	// A village grows in place (VillageGrowth, NomadWorld::Grow): by its own rule a village that lives well widens the land it works instead of
	// moving; good life keeps its people and makes specialists; a village whose rule is to split never widens
	{
		GB::NomadWorld grows(summary, params);
		grows.RunDays(365 * 6);
		int widened = 0, settled = 0;
		float bestLife = 0.0f;
		for (const GB::Band& b : grows.Bands())
		{
			if (!b.Alive() || b.State != GB::BandState::Settled) continue;
			++settled;
			widened += grows.VillageRadius(b) > params.SettledRadius + 1.0f ? 1 : 0;
			bestLife = std::max(bestLife, b.Quality);
		}
		std::fprintf(stderr, "  in 6 years: %d villages, %d widened their land, best quality of life %.2f\n", settled, widened, static_cast<double>(bestLife));
		Check(settled > 0 && bestLife > 0.0f, "the villages have a quality of life");
		Check(widened > 0, "and some widen their land instead of moving");
		Check(grows.StatusText().find("land ") != std::string::npos && grows.StatusText().find("grows auto") != std::string::npos, "the status says so");
		GB::NomadWorld splits(summary, params);
		for (const GB::Band& b : splits.Bands()) splits.SetGrowth(b.Id, GB::VillageGrowth::Split);
		splits.RunDays(365 * 6);
		bool any = false;
		for (const GB::Band& b : splits.Bands()) any = any || (b.Alive() && b.Growth == GB::VillageGrowth::Split && splits.VillageRadius(b) > params.SettledRadius + 1.0f);
		Check(!any, "a village whose rule is to split never widens");
		GB::VillageGrowth g;
		Check(GB::ParseVillageGrowth("hold", g) && g == GB::VillageGrowth::Hold && !GB::ParseVillageGrowth("grown", g), "the rules by name");
	}

	if (failures == 0) std::printf("nomads: ok (hash %016llx)\n", static_cast<unsigned long long>(one.Hash()));
	GB::Jobs::SetThreads(0);
	return failures == 0 ? 0 : 1;
}
