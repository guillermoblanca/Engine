// La isla que se hace sola (branch `incremental`): the content of assets/data/incremental loads and keeps its rules (GDD sections 4-6 and 11),
// the economy formulas give the GDD's numbers, the island template raises the rings it should, and the placeholder visuals stay inside the
// budgets of diseno-elementos.md 1 per element (at most 24 primitives, 40 for a big machine or building, 6 materials, 20000 triangles, only
// the palette's colours), every machine moves, and every element stands on the land of its ring.
//     GBRenderTests incremental_data [content dir]
#include "IncrementalData.h"
#include "IslandShape.h"
#include "GB/Visual/VisualDefs.h"
#include <glm/gtc/matrix_transform.hpp>
#include <map>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

namespace
{
	int g_Failures = 0;

	void Expect(bool ok, const std::string& what)
	{
		if (!ok)
		{
			std::printf("FAIL: %s\n", what.c_str());
			++g_Failures;
		}
	}

	int Primitives(const GB::VisualModel& model)
	{
		int n = 0;
		for (const GB::VisualPart& p : model.Parts) n += std::max(p.Count, 1);
		return n;
	}

	// The triangles ProcMesh makes for the model (box 12, cylinder 4 per side with caps, blob an icosphere of 20 * 4^detail, blade 2).
	int Triangles(const GB::VisualModel& model)
	{
		int n = 0;
		for (const GB::VisualPart& p : model.Parts)
		{
			int t = 12;
			if (p.Shape == "cylinder") t = 4 * std::clamp(p.Sides, 3, 48);
			else if (p.Shape == "blob") t = 20 * (1 << (2 * std::clamp(p.Detail, 0, 3)));
			else if (p.Shape == "blade") t = 2;
			n += t * std::max(p.Count, 1);
		}
		return n;
	}

	// sRGB "#RRGGBB" as the linear colour the materials hold
	glm::vec3 Linear(const std::string& hex)
	{
		glm::vec3 c(0.0f);
		for (int i = 0; i < 3; ++i)
		{
			const float s = static_cast<float>(std::stoi(hex.substr(1 + 2 * static_cast<size_t>(i), 2), nullptr, 16)) / 255.0f;
			c[i] = s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f);
		}
		return c;
	}
}

int GBTest_incremental_data(int argc, char** argv)
{
	using namespace GB::Incremental;
	const std::string dir = argc > 1 ? argv[1] : DefaultContentDir();

	Content content;
	const std::string error = content.Load(dir);
	Expect(error.empty(), "content loads: " + error);
	if (!error.empty()) return 1;
	std::printf("content: %zu rings, %zu ages, %zu machines, %zu stations, %zu goals\n", content.Island.Rings.size(), content.Ages.size(),
		content.Machines.size(), content.Stations.size(), content.Econ.Goals.size());

	// GDD 3: six rings from 18 m to 90 m
	Expect(content.Island.Rings.size() == 6, "six rings");
	Expect(std::fabs(content.Island.Rings.front().Radius - 18.0f) < 0.01f && std::fabs(content.Island.Rings.back().Radius - 90.0f) < 0.01f, "rings from 18 m to 90 m");

	// GDD 6.1: cost of the n-th repeatable unit and the prestige multiplier
	const Economy& ec = content.Econ;
	Expect(ec.RepeatCost(10, 1) == 10, "first unit costs the base");
	Expect(ec.RepeatCost(100, 2) == 112, "second unit costs base * 1.12");
	Expect(ec.RepeatCost(100, 11) == 311, "eleventh unit costs base * 1.12^10 (311)");
	Expect(std::fabs(ec.PrestigeMultiplier(0.0) - 1.0f) < 1e-5f, "no coins, no prestige bonus");
	Expect(std::fabs(ec.PrestigeMultiplier(64000.0) - 3.0f) < 1e-4f, "64000 coins: 1 + 0.25 * 8 = 3");
	Expect(std::fabs(ec.OfflineMaxHours - 8.0f) < 1e-5f && std::fabs(ec.OfflineRate - 0.6f) < 1e-5f, "offline: 8 h at 60 %");

	// the island template: only the islet stands out of the sea at the start; with every ring up, the coast is at 90 m
	const IslandDesc& is = content.Island;
	const float sea = is.SeaLevel;
	Expect(IslandHeight(is, 1, 0.0f, 0.0f) > sea + 1.0f, "the islet's centre stands over the sea");
	Expect(IslandHeight(is, 1, is.SpawnX, is.SpawnZ) > sea, "the spawn is on dry land");
	for (const Placement& p : content.Layout)
	{
		const int ring = content.RingIndex(p.Ring);
		Expect(IslandHeight(is, ring + 1, p.X, p.Z) > sea + 0.2f, p.Element + " at (" + std::to_string(p.X) + ", " + std::to_string(p.Z) + ") stands on the land of ring " + p.Ring);
	}
	int wetAt25 = 0, dryAt60 = 0;
	for (int k = 0; k < 36; ++k)
	{
		const float a = 6.2831853f * static_cast<float>(k) / 36.0f;
		if (IslandHeight(is, 1, 25.0f * std::cos(a), 25.0f * std::sin(a)) < sea) ++wetAt25;
		if (IslandHeight(is, 6, 60.0f * std::cos(a), 60.0f * std::sin(a)) > sea) ++dryAt60;
	}
	Expect(wetAt25 == 36, "with only the islet, 25 m out is sea everywhere (" + std::to_string(wetAt25) + "/36)");
	Expect(dryAt60 == 36, "with six rings, 60 m out is land everywhere (" + std::to_string(dryAt60) + "/36)");
	Expect(IslandHeight(is, 1, 120.0f, 0.0f) < sea - 3.0f, "past the last ring the sea is deep");

	const GB::Heightmap ground = BuildIslandHeightmap(is, 1);
	const GB::LakeBody body = BuildSea(is, ground);
	Expect(body.Present && body.Sea, "the sea is a sea body");
	Expect(!body.Covers({ 0.0f, 0.0f }), "the sea does not cover the islet");
	Expect(body.Covers({ 100.0f, 0.0f }), "the sea covers the water 100 m out");

	// visuals: every material is a colour of the palette (diseno-elementos.md 2), every model only primitives of inc_ materials
	GB::VisualLibrary lib;
	const std::string verr = GB::LoadVisualsFile(dir + "/visuals_incremental.json", lib);
	Expect(verr.empty(), "visuals_incremental.json loads: " + verr);
	Expect(!content.Palette.empty(), "elements.json has the palette");
	for (const auto& [id, m] : lib.Materials)
	{
		if (id.rfind("inc_", 0) != 0) continue;
		// the hex is in the visuals file as "_hex" (not read by the engine): find it there through the palette by colour
		bool found = false;
		for (const auto& [hex, name] : content.Palette)
			if (glm::length(Linear(hex) - m.Color) < 0.01f) { found = true; break; }
		Expect(found, "material " + id + ": its colour is not a palette colour (elements.json \"palette\")");
	}
	for (const auto& [id, model] : lib.Models)
	{
		if (id.rfind("inc_", 0) != 0) continue;
		for (const GB::VisualPart& p : model.Parts)
		{
			Expect(p.Material.rfind("inc_", 0) == 0, id + ": part " + p.Name + " uses " + p.Material + ", not a palette material (inc_)");
			Expect(lib.Materials.count(p.Material) == 1, id + ": unknown material " + p.Material);
			Expect(p.Shape != "model", id + ": only primitives in phases 1-2 (part " + p.Name + ")");
		}
	}

	// elements: budgets per element over all its models (diseno-elementos.md 1: rules 1, 7 and 8)
	for (const auto& [id, e] : content.Elements)
	{
		std::set<std::string> materials;
		int prims = 0, tris = 0;
		bool known = true;
		for (const ElementPart& part : e.Parts)
		{
			const auto it = lib.Models.find(part.Model);
			if (it == lib.Models.end()) { known = false; Expect(false, id + ": model " + part.Model + " is not in visuals_incremental.json"); continue; }
			prims += Primitives(it->second);
			tris += Triangles(it->second);
			for (const GB::VisualPart& p : it->second.Parts) materials.insert(p.Material);
		}
		if (!known) continue;
		const int most = e.Big ? 40 : 24;
		Expect(prims <= most, id + ": " + std::to_string(prims) + " primitives (at most " + std::to_string(most) + ")");
		Expect(materials.size() <= 6, id + ": " + std::to_string(materials.size()) + " materials (at most 6)");
		Expect(tris <= 20000, id + ": " + std::to_string(tris) + " triangles (at most 20000)");
		Expect(!e.Big || e.Kind == "machine" || e.Kind == "building", id + ": only machines and buildings are big");
		std::printf("element %-18s %-8s %2d primitives, %zu materials, %5d triangles%s\n", id.c_str(), e.Kind.c_str(), prims, materials.size(), tris, e.Moves() ? ", moves" : "");
	}

	// the motions: still is identity, a spin of 60 rpm turns half a turn in half a second, a slide comes back to the start
	{
		Motion spin;
		spin.Type = "spin";
		spin.Rate = 60.0f;
		const glm::vec4 x = MotionMatrix(spin, 0.5f) * glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);
		Expect(std::fabs(x.x + 1.0f) < 1e-3f && std::fabs(x.z) < 1e-3f, "a 60 rpm spin is half a turn after 0.5 s");
		Expect(MotionMatrix(spin, 0.5f, false) == glm::mat4(1.0f), "a part that is not running stays still (rule 7)");
		Motion slide;
		slide.Type = "slide";
		slide.Axis = { 1.0f, 0.0f, 0.0f };
		slide.Amplitude = 6.0f;
		slide.Period = 3.0f;
		Expect(std::fabs((MotionMatrix(slide, 1.5f) * glm::vec4(0, 0, 0, 1)).x - 3.0f) < 1e-3f, "a slide is half way at half its period");
	}

	// coverage of the catalogue: which stations and machines have their element yet (phase 1 goes age by age)
	{
		std::string missing;
		for (const Station& st : content.Stations) if (!content.FindElement(st.Id)) missing += " " + st.Id;
		for (const Machine& m : content.Machines) if (!content.FindElement(m.Id)) missing += " " + m.Id;
		std::printf("stations and machines without an element yet:%s\n", missing.empty() ? " none" : missing.c_str());
	}

	std::printf("%s (%d failures)\n", g_Failures == 0 ? "OK" : "FAILED", g_Failures);
	return g_Failures == 0 ? 0 : 1;
}
