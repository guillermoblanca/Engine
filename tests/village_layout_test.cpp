// The layout of a village (GB/Game/VillageLayout.h) and the planner's use of it (SettlementPlanner.h: the plaza, the spots turned to the
// centre). Checked: the shipped grammars read and the default exists; a wrong section is refused; the yaw that faces the centre, in steps of
// 15 degrees, and its error; the band's score (0 inside, less the further out); only a building with layout.plaza stands in the plaza; a spot
// placed with FaceCentre looks at the centre and is the same every time; the measure of a village; and the shipped buildings: the hearth, the
// lore stone and the totem may stand in the plaza, and every zone a building names has a band in the default grammar (but the defences,
// which go where they are needed). Phase 2: each shipped grammar has its zones' bands; a grammar's fit and the clan's taste; the choice with
// hysteresis; the site's facts from a made-up ground (water, slope, a neighbour, fights, lineages); lineages by the mother; the frame of a
// street (bands off it, facing its foot) and of lineage hamlets (a house by its anchor); and the plan: the camp's grammar until it settles,
// a river village on the shore, weighed again only at its marks, and the same clan choosing the same. CPU only.
#include "GB/Game/SettlementPlanner.h"
#include "GB/Game/Society.h"
#include "GB/Game/Trails.h"
#include "GB/Game/VillageLayout.h"
#include "GB/Gameplay/ShippedContent.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <set>
#include <string>

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
	}

	GB::BuildingDef Def(const std::string& id, const std::string& zone, int shelter = 0)
	{
		GB::BuildingDef d;
		d.Id = id;
		d.Name = id;
		d.Zone = zone;
		d.Shelter = shelter;
		d.Footprint = { 3.0f, 3.0f };
		return d;
	}
}

int GBTest_village_layout(int, char**)
{
	using namespace GB;
	// the section
	{
		VillageLayoutRules shipped;
		const std::string error = LoadShippedSection(shipped, [](const std::string& doc, VillageLayoutRules& r) { return LoadVillageLayoutRules(doc, r); });
		Check(error.empty(), "the shipped layouts read: " + error);
		Check(shipped.Pick() && shipped.Pick()->Id == "hearth_ring" && shipped.Pick()->PlazaRadius > 0.0f, "the default grammar is the hearth ring, with a plaza");
		Check(DefaultVillageLayoutRules() == shipped, "DefaultVillageLayoutRules is the shipped section");
		VillageLayoutRules r;
		Check(LoadVillageLayoutRules(R"({ "other": 1 })", r).empty() && r.Grammars.empty(), "a document with no layouts changes nothing");
		Check(LoadVillageLayoutRules(R"({ "layouts": { "default": "a", "grammars": { "a": { "plazaRadius": 5, "face": "plaza", "bands": { "homes": [ 8, 20 ] } } } } })", r).empty()
			&& r.Pick() && r.Pick()->Bands.at("homes") == glm::vec2(8.0f, 20.0f), "a grammar reads");
		VillageLayoutRules bad;
		Check(!LoadVillageLayoutRules(R"({ "layouts": { "grammars": { "a": { "colour": 1 } } } })", bad).empty(), "an unknown key is refused");
		Check(!LoadVillageLayoutRules(R"({ "layouts": { "grammars": { "a": { "bands": { "homes": [ 20, 8 ] } } } } })", bad).empty(), "a band with min over max is refused");
		Check(!LoadVillageLayoutRules(R"({ "layouts": { "grammars": { "a": { "face": "street" } } } })", bad).empty(), "an unknown way of facing is refused");
		Check(!LoadVillageLayoutRules(R"({ "layouts": { "default": "b", "grammars": { "a": {} } } })", bad).empty(), "a default that is no grammar is refused");
		Check(bad.Grammars.empty(), "a refused section changes nothing");
	}
	// facing the centre
	{
		const glm::vec2 c(0.0f);
		Check(FaceYaw({ 0.0f, -10.0f }, c) == 0.0f, "a building south of the centre (z -10) is not turned: its front looks along +z");
		Check(std::fabs(FaceYaw({ 10.0f, 0.0f }, c) + 90.0f) < 1e-3f, "east of the centre it turns -90 (front to -x)");
		Check(std::fabs(FaceYaw({ 0.0f, 10.0f }, c) - 180.0f) < 1e-3f, "north of the centre it turns 180");
		Check(std::fmod(std::fabs(FaceYaw({ 7.0f, 3.0f }, c)), 15.0f) < 1e-3f, "the yaw goes in steps of 15 degrees");
		for (int k = 0; k < 36; ++k)
		{
			const float a = static_cast<float>(k) * 0.1745f;
			const glm::vec2 at(12.0f * std::cos(a), 12.0f * std::sin(a));
			Check(FacingError(at, FaceYaw(at, c), c) <= 7.6f, "a building turned by FaceYaw looks at the centre (within half a step)");
		}
		Check(std::fabs(FacingError({ 0.0f, 10.0f }, 0.0f, c) - 180.0f) < 1e-2f, "an unturned building north of the centre looks right away from it");
	}
	// the band
	{
		VillageGrammar g;
		g.Bands["homes"] = { 8.0f, 20.0f };
		g.BandWeight = 1.0f;
		g.BandScale = 10.0f;
		const BuildingDef hut = Def("hut", "", 4);
		Check(LayoutZoneOf(hut) == "homes", "a building with beds and no zone counts as a home");
		Check(LayoutScore(g, hut, { 12.0f, 0.0f }, glm::vec2(0.0f)) == 0.0f, "inside its band a spot costs nothing");
		Check(std::fabs(LayoutScore(g, hut, { 30.0f, 0.0f }, glm::vec2(0.0f)) + 1.0f) < 1e-4f, "10 m out of it costs BandWeight");
		Check(std::fabs(LayoutScore(g, hut, { 3.0f, 0.0f }, glm::vec2(0.0f)) + 0.5f) < 1e-4f, "5 m inside it costs half");
		BuildingDef own = hut;
		own.Layout.Band = { 30.0f, 40.0f };
		Check(LayoutBandOf(g, own) == glm::vec2(30.0f, 40.0f), "a building's own band wins over its zone's");
		Check(LayoutScore(g, Def("rack", "food"), { 90.0f, 0.0f }, glm::vec2(0.0f)) == 0.0f, "a zone with no band in the grammar has no preference");
	}
	// the planner: the plaza and the spots turned to the centre
	{
		BuildingDef hut = Def("hut", "homes", 4);
		BuildingDef hearth = Def("hearth", "civic");
		hearth.Footprint = { 2.0f, 2.0f };
		hearth.Layout.Plaza = true;
		SitePlacement s;
		s.Def = &hut;
		s.Camp = { 0.0f, 0.0f };
		s.Fire = { 1.5f, 0.0f };
		s.Centre = s.Camp;
		s.PlazaRadius = 6.0f;
		Check(SiteFits(s, { 0.0f, -7.5f }) == "in the plaza", "a house whose footprint reaches into the plaza does not fit: " + SiteFits(s, { 0.0f, -7.5f }));
		Check(SiteFits(s, { 0.0f, -10.0f }).empty(), "past the plaza it fits");
		s.Def = &hearth;
		Check(SiteFits(s, { 0.0f, -5.0f }).empty(), "the hearth may stand in the plaza");
		s.Def = &hut;
		s.FaceCentre = true;
		s.Prefer = [](const glm::vec2& p) { return -glm::distance(p, glm::vec2(10.0f, 10.0f)); };
		s.Rings = 6;
		const std::optional<SiteSpot> a = PlaceSiteTurned(s), b = PlaceSiteTurned(s);
		Check(a && b && a->Pos == b->Pos && a->Yaw == b->Yaw, "the same scene gives the same spot and yaw");
		Check(a && glm::distance(a->Pos, s.Centre) >= s.PlazaRadius + hut.Radius() - 1e-3f, "the house stands off the plaza");
		Check(a && FacingError(a->Pos, a->Yaw, s.Centre) <= 7.6f, "its front looks at the centre");
		Check(a && a->Yaw != 0.0f && SiteFrontTurned(a->Pos, hut, a->Yaw) != SiteFront(a->Pos, hut), "its builders stand at its turned front");
		s.FaceCentre = false;
		const std::optional<SiteSpot> c = PlaceSiteTurned(s);
		Check(c && c->Yaw == 0.0f && PlaceSite(s) == c->Pos, "without FaceCentre the planner's buildings are not turned, as before");
	}
	// the measure
	{
		VillageGrammar g;
		g.Id = "test";
		g.PlazaRadius = 6.0f;
		g.Face = "plaza";
		g.Bands["homes"] = { 8.0f, 20.0f };
		const BuildingDef hut = Def("hut", "homes", 4);
		std::vector<LayoutPiece> pieces = {
			{ &hut, { 0.0f, -10.0f }, 0.0f, true },      // in band, facing the centre
			{ &hut, { 0.0f, 10.0f }, 0.0f, true },       // in band, its back to it
			{ &hut, { 3.0f, 0.0f }, -90.0f, false },     // in the plaza, out of band, facing it
			{ &hut, { 90.0f, 0.0f }, 0.0f, true },       // an old camp's, past the widest band: left out
		};
		const LayoutStats st = MeasureLayout(g, pieces, glm::vec2(0.0f));
		Check(st.Count == 3 && st.Elsewhere == 1 && st.Banded == 3 && st.InBand == 2, "two of three homes in their band; the far one left out");
		Check(st.Facing == 3 && std::fabs(st.FacingError - 60.0f) < 0.1f, "the mean facing error is 60 degrees");
		Check(st.InPlaza == 1, "one stands in the plaza");
		Check(st.Zones.at("homes").Count == 3 && std::fabs(st.Zones.at("homes").MedianDistance - 10.0f) < 1e-3f, "the homes' median distance");
		Check(LayoutLine(st).rfind("layout: test, 3 buildings, 2/3 in band", 0) == 0, "the line: " + LayoutLine(st));
		const std::string csv = LayoutCsv("C", g, pieces, glm::vec2(0.0f));
		Check(std::count(csv.begin(), csv.end(), '\n') == 4, "one CSV row per building, the far one too");
		Check(csv.rfind("C,hut,homes,0.00,-10.00,10.00,180.0,0.0,", 0) == 0, "the row: distance 10, bearing 180: " + csv.substr(0, csv.find('\n')));
		Check(csv.find(",1,1,1,0\n") != std::string::npos && csv.substr(csv.rfind(",")) == ",1\n", "in band, faces, done; the last one elsewhere");
	}
	// the shipped buildings
	{
		const VillageGrammar* g = DefaultVillageLayoutRules().Pick();
		const auto& defs = Shipped().Buildings;
		for (const char* id : { "hearth", "lore_stone", "totem" })
			Check(defs.count(id) && defs.at(id).Layout.Plaza, std::string(id) + " may stand in the plaza");
		int noZone = 0;
		for (const auto& [id, def] : defs)
		{
			const std::string zone = LayoutZoneOf(def);
			if (zone.empty()) { ++noZone; std::fprintf(stderr, "no zone: %s\n", id.c_str()); continue; }
			if (g && zone != "defense" && def.Layout.Band.y <= 0.0f) Check(g->Bands.count(zone) > 0, id + "'s zone " + zone + " has a band in the default grammar");
		}
		Check(noZone == 0, "every shipped building has a zone (or beds)");
	}
	// phase 2: the shipped grammars
	{
		const VillageLayoutRules& rules = DefaultVillageLayoutRules();
		for (const char* id : { "hearth_ring", "river_line", "road_line", "lineage_clusters" }) Check(rules.Find(id) != nullptr, std::string("a shipped grammar: ") + id);
		const auto& defs = Shipped().Buildings;
		for (const auto& [gid, g] : rules.Grammars)
			for (const auto& [id, def] : defs)
				if (const std::string zone = LayoutZoneOf(def); !zone.empty() && zone != "defense" && def.Layout.Band.y <= 0.0f)
					Check(g.Bands.count(zone) > 0, gid + " has a band for " + id + "'s zone " + zone);
		Check(rules.Find("river_line")->Shape == "line" && rules.Find("lineage_clusters")->Shape == "clusters", "the shapes read");
		VillageLayoutRules bad;
		Check(!LoadVillageLayoutRules(R"({ "layouts": { "grammars": { "a": { "shape": "star" } } } })", bad).empty(), "an unknown shape is refused");
		Check(!LoadVillageLayoutRules(R"({ "layouts": { "grammars": { "a": { "score": { "luck": 1 } } } } })", bad).empty(), "an unknown factor is refused");
		Check(!LoadVillageLayoutRules(R"({ "layouts": { "reassess": [ 30, 15 ] } })", bad).empty(), "reassess must rise");
	}
	// the fit, the taste and the choice
	{
		VillageLayoutRules r;
		Check(LoadVillageLayoutRules(R"({ "layouts": { "default": "ring", "bias": 0.1, "hysteresis": 0.2, "grammars": {
			"ring": { "score": { "base": 0.5 } }, "river": { "shape": "line", "score": { "water": 1.0 } }, "kin": { "shape": "clusters", "score": { "lineages": 1.0 } } } } })", r).empty(), "rules read");
		VillageSiteFacts dry, wet, kin;
		wet.Water = 1.0f;
		kin.Lineages = 6;
		Check(std::fabs(GrammarFit(*r.Find("river"), wet) - 1.0f) < 1e-5f && GrammarFit(*r.Find("river"), dry) == 0.0f, "the fit is the weighted facts");
		Check(LineagesFactor(1) == 0.0f && LineagesFactor(3) == 0.5f && LineagesFactor(5) == 1.0f && LineagesFactor(9) == 1.0f, "the lineages factor: none with one, full from 5");
		const float taste = GrammarBias("Clan 1", "river", 0.15f);
		Check(taste >= 0.85f && taste <= 1.15f && taste == GrammarBias("Clan 1", "river", 0.15f), "a clan's taste is within the bias and always the same");
		bool differs = false;
		for (int k = 0; k < 8; ++k) differs |= GrammarBias("Clan " + std::to_string(k), "river", 0.15f) != taste;
		Check(differs, "clans differ in taste");
		Check(ChooseGrammar(r, dry, "C", "") == "ring", "dry, flat, few lineages: the ring");
		Check(ChooseGrammar(r, wet, "C", "") == "river", "on the water: the river line");
		Check(ChooseGrammar(r, kin, "C", "") == "kin", "many lineages: their hamlets");
		VillageSiteFacts some;
		some.Water = 0.6f;   // the river 0.6 +- 0.06 against the ring's 0.5 +- 0.05: the river unless the ring is held
		Check(ChooseGrammar(r, some, "C", "ring") == "ring", "the grammar in use is kept unless another beats it by the hysteresis");
	}
	// the site's facts
	{
		const auto depth = [](const glm::vec2& p) { return p.x > 12.0f ? 1.0f : 0.0f; };   // a river east of x 12
		const auto flat = [](float, float) { return 5.0f; };
		const auto steep = [](float x, float) { return 0.4f * x; };
		const VillageSiteFacts f = ProbeVillageSite({ 0.0f, 0.0f }, flat, depth, nullptr, false, { { 300.0f, 0.0f } }, 1, 4);
		Check(f.Water == 1.0f && f.WaterDir.x > 0.99f, "the river 12 m east: water 1, the way east");
		Check(f.Slope == 0.0f && f.Fertile == 0.0f, "flat; not farming: no fertility counted");
		Check(std::fabs(f.Neighbour - 0.6f) < 1e-4f && f.NeighbourDir.x > 0.99f, "a clan 300 m east: neighbour 0.6, east");
		Check(f.Threat == 0.5f && f.Lineages == 4, "one killed in a fight: threat 0.5; the lineages as counted");
		Check(ProbeVillageSite({ 0.0f, 0.0f }, steep, nullptr, nullptr, false, {}, 0, 0).Slope == 1.0f, "a grade of 0.4: steep");
		Check(ProbeVillageSite({ 0.0f, 0.0f }, flat, [](const glm::vec2&) { return 0.0f; }, [](float, float) { return 0.8f; }, true, {}, 0, 0).Fertile > 0.79f, "farming fertile land");
		// step 3: a hilltop and open water
		Check(f.Rise == 0.0f && f.Open == 1.0f, "flat; the water east of x 12 runs on: open water (a lake's or the sea's shore)");
		const auto river = [](const glm::vec2& p) { return p.x > 12.0f && p.x < 24.0f ? 1.0f : 0.0f; };   // a river 12 m wide
		const VillageSiteFacts bank = ProbeVillageSite({ 0.0f, 0.0f }, flat, river, nullptr, false, {}, 0, 0);
		Check(bank.Water == 1.0f && bank.Open == 0.0f, "a river's bank: water, but not open");
		const auto hill = [](float x, float z) { return 20.0f * std::exp(-(x * x + z * z) / (2.0f * 30.0f * 30.0f)); };   // a hill 20 m high
		const VillageSiteFacts top = ProbeVillageSite({ 0.0f, 0.0f }, hill, nullptr, nullptr, false, {}, 0, 0);
		const VillageSiteFacts foot = ProbeVillageSite({ 90.0f, 0.0f }, hill, nullptr, nullptr, false, {}, 0, 0);
		Check(top.Rise == 1.0f && foot.Rise == 0.0f, "on the crown of a hill 20 m high: rise 1; at its foot: 0");
		const VillageLayoutRules& shipped = DefaultVillageLayoutRules();
		Check(shipped.Find("hill_fort") && shipped.Find("harbour"), "the shipped hill fort and harbour");
		VillageSiteFacts crown = top;
		crown.Threat = 0.5f;
		Check(GrammarFit(*shipped.Find("hill_fort"), crown) > GrammarFit(*shipped.Find("hearth_ring"), crown) + 2.0f * shipped.Bias,
			"a hilltop that lived a threat: the hill fort, whatever the clan's taste");
		Check(GrammarFit(*shipped.Find("hill_fort"), ProbeVillageSite({ 0.0f, 0.0f }, flat, nullptr, nullptr, false, {}, 0, 0))
			< GrammarFit(*shipped.Find("hearth_ring"), ProbeVillageSite({ 0.0f, 0.0f }, flat, nullptr, nullptr, false, {}, 0, 0)) - 2.0f * shipped.Bias, "flat ground: never a hill fort");
		Check(GrammarFit(*shipped.Find("harbour"), f) > GrammarFit(*shipped.Find("river_line"), f) + 2.0f * shipped.Bias, "open water: the harbour");
		Check(GrammarFit(*shipped.Find("river_line"), bank) > GrammarFit(*shipped.Find("harbour"), bank) + 2.0f * shipped.Bias, "a river's bank: the river line");
	}
	// lineages
	{
		Society people;
		SocietyRules rules;
		people.Join(rules, "Ada");
		people.Join(rules, "Bo");
		people.Bear(rules, "Cy", "Ada", "Bo");
		people.Bear(rules, "Di", "Ada", "Bo");
		people.Bear(rules, "Ed", "Cy", "Bo");
		Check(LineageOf(people, "Ed") == "Ada" && LineageOf(people, "Bo") == "Bo" && LineageOf(people, "Nobody") == "Nobody", "a lineage goes up by the mother");
		const std::vector<std::string> dense = DenseLineages(people, { "Ada", "Bo", "Cy", "Di", "Ed" });
		Check(dense == std::vector<std::string>{ "Ada" }, "Ada's line has four living, Bo's one: one lineage with dense kin");
	}
	// a street and lineage hamlets
	{
		VillageGrammar line;
		line.Id = "line";
		line.Shape = "line";
		line.AxisLength = 40.0f;
		line.Face = "plaza";
		line.Bands["homes"] = { 4.0f, 10.0f };
		LayoutFrame f;
		f.Grammar = &line;
		f.Axis = { 0.0f, 1.0f };   // the street runs along z through the centre
		const BuildingDef hut = Def("hut", "homes", 4);
		Check(std::fabs(LayoutDistance(f, hut, { 6.0f, 15.0f }) - 6.0f) < 1e-4f, "a line's band counts metres off the street");
		Check(LayoutScoreIn(f, hut, { 6.0f, 15.0f }) == 0.0f && LayoutScoreIn(f, hut, { 6.0f, 30.0f }) < 0.0f, "in its band near the centre: 0; past half the street's length: less");
		Check(LayoutScoreIn(f, hut, { 20.0f, 0.0f }) < 0.0f, "far off the street: less");
		Check(std::fabs(FaceYaw({ 6.0f, 15.0f }, LayoutTarget(f, hut, { 6.0f, 15.0f })) + 90.0f) < 1e-3f, "a house east of the street faces west, to it");
		VillageGrammar kin;
		kin.Id = "kin";
		kin.Shape = "clusters";
		kin.Face = "plaza";
		kin.HomeBand = { 3.0f, 9.0f };
		kin.Bands["homes"] = { 8.0f, 22.0f };
		LayoutFrame k;
		k.Grammar = &kin;
		k.Anchors["Ada"] = { 0.0f, 22.0f };
		Check(LayoutTarget(k, hut, { 5.0f, 22.0f }, "Ada") == glm::vec2(0.0f, 22.0f) && LayoutBandIn(k, hut, "Ada") == glm::vec2(3.0f, 9.0f), "Ada's house faces her lineage's anchor, in the hamlet's band");
		Check(LayoutTarget(k, hut, { 5.0f, 22.0f }, "") == glm::vec2(0.0f) && LayoutBandIn(k, hut, "") == glm::vec2(8.0f, 22.0f), "a house of no anchored lineage: round the core");
		Check(LayoutScoreIn(k, hut, { 5.0f, 22.0f }, "Ada") == 0.0f && LayoutScoreIn(k, hut, { 0.0f, -15.0f }, "Ada") < 0.0f, "by the anchor: 0; across the village: less");
		std::vector<LayoutPiece> pieces = { { &hut, { 5.0f, 22.0f }, FaceYaw({ 5.0f, 22.0f }, { 0.0f, 22.0f }), true } };
		const LayoutStats st = MeasureLayout(k, pieces);
		Check(st.InBand == 1 && st.FacingError < 8.0f, "the measure counts a hamlet's house from its anchor");
		// placed in the frame: facing the street's foot
		SitePlacement s;
		s.Def = &hut;
		s.SiteRadius = 7.0f;
		s.Rings = 6;
		LayoutPlacement(s, hut, f);
		s.Prefer = [&](const glm::vec2& p) { return LayoutScoreIn(f, hut, p); };
		const std::optional<SiteSpot> spot = PlaceSiteTurned(s);
		Check(spot && LayoutScoreIn(f, hut, spot->Pos) == 0.0f, "the planner puts the house in the street's band");
		Check(spot && FacingError(spot->Pos, spot->Yaw, LayoutTarget(f, hut, spot->Pos)) <= 7.6f, "with its front to the street");
		SitePlacement tight = s;   // only the plaza has room: it gives way rather than nothing being built
		tight.PlazaRadius = 40.0f;
		tight.Rings = 1;
		Check(PlaceSiteTurned(tight).has_value(), "the plaza is a preference: with no room outside it, a building still finds a site");
	}
	// the plan
	{
		VillageLayoutRules r;
		LoadVillageLayoutRules(R"({ "layouts": { "default": "ring", "bias": 0.0, "hysteresis": 0.1, "reassess": [ 10 ], "grammars": {
			"ring": { "score": { "base": 0.5 } }, "river": { "shape": "line", "axis": "water", "score": { "water": 1.0 } },
			"kin": { "shape": "clusters", "anchorRadius": 20, "score": { "lineages": 1.0 } } } } })", r);
		VillageSiteFacts wet;
		wet.Water = 1.0f;
		wet.WaterDir = { 1.0f, 0.0f };
		VillagePlan plan;
		plan.Update(r, false, wet, {}, "C", 6, {}, nullptr);
		Check(plan.Grammar() == "ring", "a camp not settled keeps the camp's grammar, even on the water");
		Check(plan.Update(r, true, wet, {}, "C", 6, {}, nullptr) && plan.Grammar() == "river", "settled on the water: the river line");
		Check(std::fabs(plan.Frame(r).Axis.y) > 0.99f, "its street runs along the shore (across the way to the water)");
		VillageSiteFacts kin = wet;
		kin.Water = 0.0f;
		kin.Lineages = 6;
		VillageSiteFacts damp = wet;   // a little less water, two lineages: nothing that moves the facts enough
		damp.Water = 0.6f;
		damp.Lineages = 1;
		Check(!VillageFactsMoved(r, wet, damp) && !plan.Update(r, true, damp, {}, "C", 9, {}, nullptr) && plan.Grammar() == "river",
			"between marks, with the facts barely moved, the grammar is not weighed again");
		Check(VillageFactsMoved(r, wet, kin), "six lineages and no water: the facts moved");
		const std::vector<std::string> lines = { "Ada", "Bo", "Cy" };
		Check(plan.Update(r, true, kin, {}, "C", 9, lines, nullptr) && plan.Grammar() == "kin" && plan.Changes() == 2, "the facts moved, before the mark: the lineages' hamlets");
		const LayoutFrame f = plan.Frame(r);
		Check(f.Anchors.size() == 3, "an anchor for each lineage");
		float closest = 1e9f;
		for (const auto& [a, p] : f.Anchors)
		{
			Check(std::fabs(glm::length(p) - 20.0f) < 1e-3f, "each anchor 20 m from the centre");
			for (const auto& [b, q] : f.Anchors) if (a != b) closest = std::min(closest, glm::distance(p, q));
		}
		Check(closest > 15.0f, "the hamlets apart from each other");
		plan.Update(r, true, kin, {}, "C", 11, { "Ada", "Bo", "Cy", "Di" }, [](const glm::vec2& p) { return p.y < 0.0f; });
		Check(plan.Frame(r).Anchors.size() == 4 && plan.Frame(r).Anchors.at("Ada") == f.Anchors.at("Ada") && plan.Frame(r).Anchors.at("Di").y < 0.0f,
			"anchors stay where they are; a new lineage gets a dry one");
		VillagePlan again;
		again.Update(r, true, wet, {}, "C", 6, {}, nullptr);
		Check(again.Grammar() == "river" && again.Line().rfind("village: river (settled", 0) == 0, "the same clan chooses the same: " + again.Line());
		again.Update(r, true, kin, { 100.0f, 0.0f }, "C", 6, lines, nullptr);
		Check(again.Grammar() == "kin", "a camp moved: weighed anew there");
		VillagePlan back;   // saved and loaded: the same grammar, axis, anchors and line
		Check(back.FromJson(plan.ToJson()) && back.ToJson() == plan.ToJson() && back.Grammar() == plan.Grammar() && back.Line() == plan.Line()
			&& back.Frame(r).Anchors == plan.Frame(r).Anchors, "the plan round-trips");
		VillagePlan broken = back;
		Check(!broken.FromJson(R"({ "grammar": 3 })") && broken.ToJson() == back.ToJson(), "a broken plan is refused and changes nothing");
	}
	// the civic lots kept by the plaza, and the defence's band on the edge
	{
		VillageLayoutRules r;
		Check(LoadVillageLayoutRules(R"({ "layouts": { "grammars": { "ring": { "plazaRadius": 6, "civicLots": 2, "lotSize": 8, "bands": { "civic": [ 6, 16 ] } } } } })", r).empty()
			&& r.Grammars.at("ring").CivicLots == 2 && r.Grammars.at("ring").LotSize == 8.0f, "civicLots and lotSize read");
		VillageLayoutRules bad;
		Check(!LoadVillageLayoutRules(R"({ "layouts": { "grammars": { "ring": { "civicLots": 1.5 } } } })", bad).empty(), "half a lot is refused");
		LayoutFrame f = RingFrame(&r.Grammars.at("ring"), { 0.0f, 0.0f });
		f.WaterDir = { 1.0f, 0.0f };
		const std::vector<glm::vec2> lots = CivicLotsOf(f);
		Check(lots.size() == 2 && lots[0].x < -9.0f && std::fabs(glm::length(lots[0]) - 10.5f) < 1e-3f, "a ring's first lot away from the water, past the plaza");
		BuildingDef hall = Def("town_hall", "civic");
		hall.Layout.Lot = true;
		const BuildingDef hut = Def("hut", "homes", 4);
		Check(LayoutLotScore(f, hall, lots[0]) == kLotWeight && LayoutLotScore(f, hut, lots[0]) == -kLotWeight, "the hall gains on a free lot; a house pays for it");
		Check(LayoutLotScore(f, hut, { 0.0f, 30.0f }) == 0.0f, "far from the lots: nothing");
		f.Around = { { &hall, lots[0] } };
		bool civic = false;
		Check(LotTaken(f, lots[0], &civic) && civic && LayoutLotScore(f, hut, lots[0]) == 0.0f, "taken by the hall: no longer kept");
		Check(LayoutLotScore(f, hall, lots[0] + glm::vec2(0.0f, 1.0f)) < LayoutLotScore(f, hall, lots[1]), "the next hall goes to the free one");
		std::vector<LayoutPiece> pieces = { { &hall, lots[0], 0.0f, true }, { &hut, lots[1], 0.0f, true } };
		const LayoutStats st = MeasureLayout(f, pieces);
		Check(st.Lots == 2 && st.LotsCivic == 1 && st.LotsOther == 1 && LayoutLine(st).find("lots 1 civic 1 other of 2") != std::string::npos, "the measure: " + LayoutLine(st));
		{
			// a workshop raised on a lot before the village chose its grammar: the lot passes to the next free place, never under it
			LayoutFrame w = f;
			const BuildingDef bench = Def("workbench", "craft");
			w.Around = { { &bench, lots[0] } };
			const std::vector<glm::vec2> moved = CivicLotsOf(w);
			bool clear = moved.size() == 2;
			for (const glm::vec2& lot : moved) clear = clear && glm::distance(lot, lots[0]) >= 4.0f;
			Check(clear && glm::distance(moved[0], lots[1]) < 1e-3f, "a lot under a workshop passes to the next free place");
			Check(LayoutLotScore(w, hut, moved[1]) == -kLotWeight, "and that one is kept as the first was");
			w.Around.push_back({ &hall, lots[0] + glm::vec2(1.0f, 0.0f) });
			Check(glm::distance(CivicLotsOf(w)[0], lots[0]) < 1e-3f, "a hall beside the workshop keeps that lot its own");
		}
		VillageGrammar line = r.Grammars.at("ring");
		line.Shape = "line";
		LayoutFrame lf = RingFrame(&line, {});
		lf.Axis = { 0.0f, 1.0f };
		lf.WaterDir = { 1.0f, 0.0f };
		for (const glm::vec2& lot : CivicLotsOf(lf)) Check(lot.x < 0.0f, "a street on the water keeps its lots on the land side");
		VillageGrammar grid = line;
		grid.Shape = "grid";
		grid.Block = 18.0f;
		grid.CivicLots = 4;
		for (const glm::vec2& lot : CivicLotsOf(RingFrame(&grid, {}))) Check(std::fabs(std::fabs(lot.x) - 9.0f) < 1e-3f && std::fabs(std::fabs(lot.y) - 9.0f) < 1e-3f, "a grid's lots: the blocks round the crossing");
		// the shipped data
		for (const auto& [id, g] : DefaultVillageLayoutRules().Grammars)
		{
			Check(g.CivicLots > 0, id + " keeps civic lots");
			const auto homes = g.Bands.find("homes"), defense = g.Bands.find("defense");
			Check(defense != g.Bands.end() && homes != g.Bands.end() && defense->second.x >= homes->second.y, id + ": the defence stands past the houses");
		}
		for (const char* id : { "town_hall", "chief_hall", "temple" }) Check(Shipped().Buildings.count(id) && Shipped().Buildings.at(id).Layout.Lot, std::string(id) + " takes a lot");
	}
	// weighed again when the facts move: a neighbour met and trade begun, a grammar's requirements met
	{
		VillageLayoutRules r;
		Check(LoadVillageLayoutRules(R"({ "layouts": { "default": "ring", "bias": 0.0, "hysteresis": 0.1, "reassess": [ 50 ], "grammars": {
			"ring": { "score": { "base": 0.5 } }, "road": { "shape": "line", "axis": "neighbour", "score": { "neighbour": 0.35, "trade": 0.35 } },
			"grid": { "shape": "grid", "requires": { "techs": [ "writing" ] }, "score": { "base": 0.9 } } } } })", r).empty() && r.Grammars.at("road").Score.Trade == 0.35f,
			"the trade weight read");
		Check(VillageTradeFactor(0) == 0.0f && VillageTradeFactor(kTradesFull / 2) == 0.5f && VillageTradeFactor(kTradesFull + 3) == 1.0f, "the trade factor");
		VillageSiteFacts alone;
		VillagePlan plan;
		plan.Update(r, true, alone, {}, "C", 6, {}, nullptr);
		Check(plan.Grammar() == "ring", "alone: the ring");
		VillageSiteFacts met = alone;
		met.Neighbour = 1.0f;
		met.NeighbourDir = { 0.0f, 1.0f };
		Check(!plan.Update(r, true, met, {}, "C", 7, {}, nullptr) && plan.Grammar() == "ring", "a neighbour met but no trade: still the ring (0.35 against 0.5)");
		VillageSiteFacts trading = met;
		trading.Trade = VillageTradeFactor(kTradesFull);
		Check(plan.Update(r, true, trading, {}, "C", 8, {}, nullptr) && plan.Grammar() == "road", "trade with it: the road towards it, before any mark");
		Check(std::fabs(plan.Frame(r).Axis.y - 1.0f) < 1e-4f, "its street runs towards the neighbour");
		VillageSiteFacts writing = trading;
		writing.Techs = { "writing" };
		Check(VillageFactsMoved(r, trading, writing) && plan.Update(r, true, writing, {}, "C", 9, {}, nullptr) && plan.Grammar() == "grid",
			"writing learnt: the grid is weighed at once");
	}
	std::printf("village_layout: %s\n", failures ? "FAILED" : "ok");
	// natural and planned: jitter and skew, the shore street, the grid and what a grammar requires
	{
		VillageLayoutRules r;
		const std::string err = LoadVillageLayoutRules(R"({ "layouts": { "default": "ring", "bias": 0.0, "hysteresis": 0.0, "reassess": [ 1 ], "grammars": {
			"ring": { "jitter": 1.5, "skew": 0.4, "score": { "base": 0.5 } },
			"shore": { "shape": "line", "axis": "water", "follow": "shore", "streetOffset": 10, "score": { "base": 0.1 } },
			"grid": { "shape": "grid", "axis": "neighbour", "block": 20, "setback": [ 1, 3 ], "requires": { "techs": [ "writing" ], "buildings": [ "town_hall", "chief_hall" ] },
				"score": { "base": 2.0 } } } } })", r);
		Check(err.empty(), "the new keys read: " + err);
		const VillageGrammar* ring = r.Find("ring");
		const VillageGrammar* shore = r.Find("shore");
		const VillageGrammar* grid = r.Find("grid");
		Check(ring && ring->Jitter == 1.5f && ring->Skew == 0.4f, "jitter and skew read");
		Check(shore && shore->Follow == "shore" && shore->StreetOffset == 10.0f, "follow and streetOffset read");
		Check(grid && grid->Shape == "grid" && grid->Block == 20.0f && grid->Setback == glm::vec2(1.0f, 3.0f) && grid->RequireTechs.size() == 1 && grid->RequireBuildings.size() == 2,
			"a grid's block, setback and requirements read");
		VillageLayoutRules bad;
		Check(!LoadVillageLayoutRules(R"({ "layouts": { "default": "x", "grammars": { "x": { "shape": "spiral" } } } })", bad).empty(), "an unknown shape is refused");
		if (ring && shore && grid)
		{
			VillageSiteFacts plain;
			Check(!GrammarAllowed(*grid, plain), "no writing, no hall: no grid");
			plain.Techs = { "writing" };
			Check(!GrammarAllowed(*grid, plain), "writing without a hall standing: no grid");
			plain.Standing = { "chief_hall" };
			Check(GrammarAllowed(*grid, plain) && GrammarAllowed(*ring, {}), "writing and one of the halls: the grid may be chosen (a grammar without requirements always may)");
			VillagePlan plan;
			plan.Update(r, true, {}, {}, "C", 30, {}, nullptr);
			Check(plan.Grammar() == "ring", "the best fit is not chosen while it is not allowed");
			VillagePlan town;
			town.Update(r, true, plain, {}, "C", 30, {}, nullptr);
			Check(town.Grammar() == "grid", "allowed, the grid wins");
			// the grid's lots: square to the nearest street, the edge in the middle of the setback
			LayoutFrame g;
			g.Grammar = grid;
			g.Axis = { 1.0f, 0.0f };
			const BuildingDef hut = Def("hut", "homes", 4);   // 3 x 3: its centre 1.5 + 2 = 3.5 m off the street
			const glm::vec2 lot = LayoutSnap(g, hut, { 6.0f, 9.0f });   // nearest street: x = 0 (6 m), then z = 0 and z = 20 (9 and 11 m)
			Check(std::fabs(lot.x - 3.5f) < 1e-4f && lot.y == 9.0f, "a lot 3.5 m off its street, moved square to it");
			Check(LayoutScoreIn(g, hut, lot) == 0.0f && LayoutScoreIn(g, hut, { 0.5f, 9.0f }) < 0.0f && LayoutScoreIn(g, hut, { 9.5f, 9.5f }) < 0.0f,
				"on its lot: 0; on the street or in the block's middle: less");
			Check(LayoutSnap(g, hut, { 25.0f, 4.0f }) == glm::vec2(25.0f, 3.5f) && LayoutSnap(LayoutFrame{}, hut, { 6.0f, 9.0f }) == glm::vec2(6.0f, 9.0f), "every street of the grid; no grammar: as it is");
			SitePlacement s;
			s.Def = &hut;
			s.Rings = 6;
			LayoutPlacement(s, hut, g);
			Check(s.Snap != nullptr && s.Jitter == 0.0f, "a grid's placement moves each spot onto its lot");
			s.Prefer = [&](const glm::vec2& p) { return LayoutScoreIn(g, hut, p); };
			const std::optional<SiteSpot> spot = PlaceSiteTurned(s);
			Check(spot && LayoutScoreIn(g, hut, spot->Pos) == 0.0f, "the planner puts the house on a lot");
			// the shore street: a fixed offset from a bent shore
			LayoutFrame sh;
			sh.Grammar = shore;
			sh.Axis = { 0.0f, 1.0f };
			sh.WaterDir = { 1.0f, 0.0f };
			sh.ShoreDistance = [](const glm::vec2& p) { return 30.0f + 0.2f * p.y - p.x; };   // the shore at x = 30 + 0.2 z
			const glm::vec2 foot = LayoutTarget(sh, hut, { 5.0f, 20.0f });
			Check(std::fabs(foot.x - 24.0f) < 1e-3f && foot.y == 20.0f, "the street bends with the shore, 10 m off it");
			Check(std::fabs(LayoutDistance(sh, hut, { 30.0f, 20.0f }) - 6.0f) < 1e-3f, "a shore street's band counts metres off it");
			// jitter and skew: the same scene, the same village; and they do move it
			SitePlacement a;
			a.Def = &hut;
			a.Rings = 4;
			LayoutPlacement(a, hut, RingFrame(ring, {}));
			Check(a.Jitter == 1.5f && a.Skew == 0.4f, "a grammar's jitter and skew reach the placement");
			a.Prefer = [](const glm::vec2& p) { return -glm::length(p - glm::vec2(9.0f, 4.0f)); };
			const std::optional<SiteSpot> one = PlaceSiteTurned(a), two = PlaceSiteTurned(a);
			Check(one && two && one->Pos == two->Pos && one->Yaw == two->Yaw, "the same spot every time");
			SitePlacement still = a;
			still.Jitter = still.Skew = 0.0f;
			const std::optional<SiteSpot> plainSpot = PlaceSiteTurned(still);
			Check(one && plainSpot && one->Pos != plainSpot->Pos, "with jitter the spots are not on the rings");
		}
	}
	// phase 3: a trade's footprint (repel and seek), measured
	{
		BuildingDef house = Def("hut", "homes", 4), kiln = Def("kiln", "craft"), wheel = Def("potter_wheel", "craft"), store = Def("storage", "store");
		kiln.Layout.Repel = 10.0f;
		kiln.Layout.Seek = { "potter_wheel", "zone:store" };
		Check(LayoutSeeks("zone:store", store) && LayoutSeeks("potter_wheel", wheel) && !LayoutSeeks("zone:store", wheel), "a seek names an id or a zone");
		LayoutFrame f;   // (no grammar: the trades still weigh)
		f.Around = { { &house, { 0.0f, 0.0f } }, { &wheel, { 30.0f, 0.0f } } };
		const float byHouse = LayoutTradeScore(f, kiln, { 5.0f, 0.0f }), apart = LayoutTradeScore(f, kiln, { 20.0f, 0.0f }), byWheel = LayoutTradeScore(f, kiln, { 26.0f, 0.0f });
		Check(byHouse < 0.0f && apart > byHouse && byWheel > apart, "a kiln keeps from the houses and goes by the potter's wheel");
		Check(byHouse >= -kRepelWeight && byWheel <= kSeekWeight, "soft: never more than its weights");
		LayoutFrame g;
		g.Around = { { &kiln, { 0.0f, 0.0f } } };
		Check(LayoutTradeScore(g, house, { 4.0f, 0.0f }) < LayoutTradeScore(g, house, { 16.0f, 0.0f }) && LayoutTradeScore(g, house, { 16.0f, 0.0f }) == 0.0f,
			"a house keeps from the kiln, and past its reach does not mind it");
		Check(LayoutTradeScore(g, wheel, { 4.0f, 0.0f }) == 0.0f, "a building that neither smells nor seeks: nothing");
		// step 2 of the village trades: a work place seeks its resource (LayoutFrame::ResourceGap), a house its household's work place
		BuildingDef post = Def("fishing_post", "work");
		post.Layout.Seek = { "node:fish_shoal", "water" };
		Check(LayoutSeeksResource("node:fish_shoal") && LayoutSeeksResource("water") && LayoutSeeksResource("forest") && LayoutSeeksResource("item:wood")
			&& !LayoutSeeksResource("zone:store") && !LayoutSeeksResource("kiln"), "the resources a seek can name");
		LayoutFrame r;
		r.ResourceGap = [](const std::string& target, const glm::vec2& at) { return target == "water" ? std::fabs(at.x - 40.0f) : -1.0f; };   // (a shore along x = 40)
		const float shore = LayoutTradeScore(r, post, { 38.0f, 0.0f }), inland = LayoutTradeScore(r, post, { 10.0f, 0.0f });
		Check(shore > inland && shore <= kResourceWeight && inland > 0.0f, "a fishing post goes by the shore; soft: never more than its weight");
		Check(LayoutTradeScore(r, house, { 38.0f, 0.0f }) == 0.0f, "a house with no work does not seek the shore");
		r.HasWork = true;
		r.Work = { 40.0f, 0.0f };
		Check(LayoutTradeScore(r, house, { 34.0f, 0.0f }) > LayoutTradeScore(r, house, { 10.0f, 0.0f }) && LayoutTradeScore(r, house, { 34.0f, 0.0f }) <= kWorkWeight,
			"the house of a household of fishers goes by its fishing post");
		VillageGrammar ring;
		ring.Bands["homes"] = { 8.0f, 22.0f };
		ring.Bands["craft"] = { 12.0f, 26.0f };
		Check(LayoutBandOf(ring, kiln) == glm::vec2(22.0f, 30.0f) && LayoutBandOf(ring, wheel) == glm::vec2(12.0f, 26.0f), "what smells stands past the houses' band; a wheel keeps its zone's");
		std::vector<LayoutPiece> pieces = { { &house, { 0.0f, 0.0f }, 0.0f, true }, { &house, { 30.0f, 0.0f }, 0.0f, true }, { &kiln, { 8.0f, 0.0f }, 0.0f, true },
			{ &wheel, { 12.0f, 0.0f }, 0.0f, true } };
		const TradeStats st = MeasureTrades(pieces);
		Check(st.Houses == 2 && st.Smoked == 1 && st.Repellers == 1, "one house of two within the kiln's smoke");
		Check(st.Seekers == 1 && st.SeekMet == 1 && st.SeekGap < 2.0f, "the kiln has its wheel at hand (the store it seeks is not built: not counted)");
		Check(TradesLine(st, 12.5f).rfind("trades: smoke on 1/2 houses (1 repellers), seek met 1/1", 0) == 0 && TradesLine(st, 12.5f).find("commute 12.5 m") != std::string::npos,
			"the report's line: " + TradesLine(st, 12.5f));
		// the shipped data: what smells keeps away, and every seek names a building or a zone that exists
		const auto& lib = Shipped().Buildings;
		for (const char* id : { "kiln", "forge", "smithy", "hide_frame", "smoking_rack" })
			Check(lib.count(id) && lib.at(id).Layout.Repel > 0.0f, std::string(id) + " keeps from the houses");
		std::set<std::string> zones;
		for (const auto& [id, d] : lib) zones.insert(LayoutZoneOf(d));
		for (const auto& [id, d] : lib)
			for (const std::string& e : d.Layout.Seek)
			{
				bool exists = lib.count(e) > 0;
				if (e.rfind("zone:", 0) == 0) exists = zones.count(e.substr(5)) > 0;
				else if (e.rfind("node:", 0) == 0) exists = Shipped().Nodes.count(e.substr(5)) > 0;
				else if (e.rfind("item:", 0) == 0) exists = Shipped().Items.Find(e.substr(5)) != nullptr;
				else if (e == "forest" || e == "water") exists = true;
				Check(exists, id + " seeks " + e + ", which exists");
			}
	}
	// the fields' way round the camp: the sun's side (+z: the world's north, -z, is cold) and the water's
	{
		VillageLayoutRules r;
		Check(LoadVillageLayoutRules(R"({ "layouts": { "fieldSouth": 0.2, "fieldWater": 0.1 } })", r).empty() && r.FieldSouth == 0.2f && r.FieldWater == 0.1f, "fieldSouth and fieldWater read");
		VillageLayoutRules bad;
		Check(!LoadVillageLayoutRules(R"({ "layouts": { "fieldSouth": 3 } })", bad).empty(), "a weight past 1 is refused");
		const glm::vec2 east(1.0f, 0.0f);
		Check(FieldWayScore(r, { 0.0f, 1.0f }, {}) > FieldWayScore(r, east, {}) && FieldWayScore(r, east, {}) > FieldWayScore(r, { 0.0f, -1.0f }, {}), "south before east before north");
		Check(FieldWayScore(r, east, east) > FieldWayScore(r, east, {}) && FieldWayScore(r, { -1.0f, 0.0f }, east) == 0.0f, "towards the water: more; away from it: nothing");
		Check(DefaultVillageLayoutRules().FieldSouth > 0.05f, "the shipped rules beat the 0.05 kept for the wanted way with the south");
	}
	// the streets as trails: the plaza and the street's points, kept worn in the clan's trail grid
	{
		VillageGrammar ring;
		ring.Id = "ring";
		ring.PlazaRadius = 3.0f;
		LayoutFrame f;
		Check(LayoutStreetPoints(f, 2.0f).empty(), "no grammar: no streets");
		f.Grammar = &ring;
		std::vector<glm::vec2> pts = LayoutStreetPoints(f, 2.0f);
		Check(!pts.empty() && std::all_of(pts.begin(), pts.end(), [](const glm::vec2& p) { return glm::length(p) <= 3.0f + 1e-4f; }), "a ring: only its plaza");
		VillageGrammar line;
		line.Id = "line";
		line.Shape = "line";
		line.AxisLength = 60.0f;
		line.PlazaRadius = 2.0f;
		f.Grammar = &line;
		f.Axis = { 1.0f, 0.0f };
		f.Around = { { nullptr, { 14.0f, 4.0f } } };
		pts = LayoutStreetPoints(f, 1.0f);
		float reach = 0.0f;
		for (const glm::vec2& p : pts) reach = std::max(reach, std::fabs(p.x));
		Check(reach >= 14.0f && reach <= 19.0f, "a line's street runs as far as its buildings, a bit past (" + std::to_string(reach) + " m)");
		f.Around = { { nullptr, { 200.0f, 0.0f } } };
		reach = 0.0f;
		for (const glm::vec2& p : LayoutStreetPoints(f, 1.0f)) reach = std::max(reach, std::fabs(p.x));
		Check(reach <= 30.0f + 1e-3f, "... never past half its length");
		line.Bands["homes"] = { 4.0f, 12.0f };
		reach = 0.0f;
		for (const glm::vec2& p : LayoutStreetPoints(f, 1.0f)) reach = std::max(reach, std::fabs(p.x));
		Check(reach <= 2.0f + 4.0f + 1e-3f, "a building past the widest band (an old camp's) draws no street");
		VillageGrammar grid;
		grid.Id = "grid";
		grid.Shape = "grid";
		grid.Block = 10.0f;
		grid.PlazaRadius = 2.0f;
		f.Grammar = &grid;
		f.Around = { { nullptr, { 18.0f, 0.0f } } };
		pts = LayoutStreetPoints(f, 1.0f);
		const bool onLines = std::all_of(pts.begin(), pts.end(), [](const glm::vec2& p) {
			const float dx = std::fabs(p.x - 10.0f * std::round(p.x / 10.0f)), dz = std::fabs(p.y - 10.0f * std::round(p.y / 10.0f));
			return glm::length(p) <= 2.0f + 1e-4f || dx < 1e-3f || dz < 1e-3f;
		});
		Check(onLines, "a grid's streets lie on its lines every block");
		// the trail grid keeps them worn
		TrailRules tr;
		Check(LoadTrailRules(R"({ "trails": { "streetWear": 25 } })", tr).empty() && tr.StreetWear == 25.0f, "streetWear read");
		TrailRules bad;
		Check(!LoadTrailRules(R"({ "trails": { "streetWear": -1 } })", bad).empty(), "a negative street wear is refused");
		TrailRules r;
		TrailState t;
		t.Reset({ 0.0f, 0.0f }, r);
		int i = 0, j = 0;
		Check(t.CellOf({ 0.0f, 0.0f }, i, j), "the centre has a cell");
		const int k = t.Index(i, j);
		Check(t.TierAt(k, r) == TrailTier::None && t.Lay(k, r.StreetWear, r) && t.TierAt(k, r) == TrailTier::Worn, "a laid street is worn at once");
		Check(!t.Lay(k, r.StreetWear, r), "laid again: nothing to do");
		bool all = false;
		Check(!t.TakeChanged(all).empty() || all, "the views hear of it");
		Check(!t.Lay(k, 1.0f, r) && t.Wear(k) >= r.StreetWear, "a lesser wear never lowers it");
	}
	return failures == 0 ? 0 : 1;
}
