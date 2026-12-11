// The layout of a village (GB/Game/VillageLayout.h) and the planner's use of it (SettlementPlanner.h: the plaza, the spots turned to the
// centre). Checked: the shipped grammars read and the default exists; a wrong section is refused; the yaw that faces the centre, in steps of
// 15 degrees, and its error; the band's score (0 inside, less the further out); only a building with layout.plaza stands in the plaza; a spot
// placed with FaceCentre looks at the centre and is the same every time; the measure of a village; and the shipped buildings: the hearth, the
// lore stone and the totem may stand in the plaza, and every zone a building names has a band in the default grammar (but the defences,
// which go where they are needed). CPU only.
#include "GB/Game/SettlementPlanner.h"
#include "GB/Game/VillageLayout.h"
#include "GB/Gameplay/ShippedContent.h"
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
	std::printf("village_layout: %s\n", failures ? "FAILED" : "ok");
	return failures == 0 ? 0 : 1;
}
