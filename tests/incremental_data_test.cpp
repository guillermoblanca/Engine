// La isla que se hace sola (branch `incremental`): the content of assets/data/incremental loads and keeps its rules (GDD sections 4-6 and 11),
// the economy formulas give the GDD's numbers, the island of the map v3 is a climb that keeps its promises (the paths at most 20 %
// steep measured on the ground, the pine crowns seen from the sand, the far coast hidden from it, the first loaded trip short, the zones
// opened one by one by the hitos),
// and the visuals stay inside the budgets of diseno-elementos.md 1 per element (at most 24 primitives, 40 for a big machine or building,
// 6 materials, 20000 triangles, only the palette's colours; a Blender model (shape "model", a .glb of assets/models/incremental made by
// Incremental/tools/blender) counts as one primitive, its triangles read from the file, its materials named by inc_ ids), every machine
// moves, and every element stands on land in its zone.
//     GBRenderTests incremental_data [content dir]
#include "Look.h"
#include "IncrementalData.h"
#include "IslandShape.h"
#include "Colliders.h"
#include "GB/Visual/VisualDefs.h"
#include <glm/gtc/matrix_transform.hpp>
#include <map>
#include <queue>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <vector>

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

	// A Blender model (.glb): its triangles (indexed or not) and its materials as the engine reads them (KitMaterialId). ok false if unreadable.
	struct GlbStats { bool Ok = false; int Triangles = 0; std::vector<std::string> Materials; };
	GlbStats ReadGlb(const std::string& path)
	{
		GlbStats st;
		std::ifstream f(path, std::ios::binary);
		uint32_t head[5] = {};
		if (!f.read(reinterpret_cast<char*>(head), sizeof(head)) || head[0] != 0x46546C67u || head[4] != 0x4E4F534Au) return st;
		std::string text(head[3], '\0');
		if (!f.read(text.data(), static_cast<std::streamsize>(text.size()))) return st;
		const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
		if (j.is_discarded()) return st;
		for (const auto& mesh : j.value("meshes", nlohmann::json::array()))
			for (const auto& prim : mesh.value("primitives", nlohmann::json::array()))
			{
				const int acc = prim.contains("indices") ? prim["indices"].get<int>() : prim["attributes"]["POSITION"].get<int>();
				st.Triangles += j["accessors"][static_cast<size_t>(acc)]["count"].get<int>() / 3;
			}
		for (const auto& m : j.value("materials", nlohmann::json::array()))
			st.Materials.push_back(GB::KitMaterialId(m.value("name", std::string())));
		st.Ok = true;
		return st;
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
	const bool look = argc > 1 && std::string(argv[1]) == "real";   // (on the ground of the game's look)
	const std::string dir = !look && argc > 1 && std::string(argv[1]).rfind("--", 0) != 0 ? argv[1] : DefaultContentDir();

	Content content;
	const std::string error = content.Load(dir);
	if (look)
	{
		Look real;
		if (const std::string bad = LoadLook(dir, "real", real); !bad.empty()) { std::printf("FAIL: %s\n", bad.c_str()); return 1; }
		ApplyLookGround(real, content);
	}
	Expect(error.empty(), "content loads: " + error);
	if (!error.empty()) return 1;
	std::printf("content: %zu zones, %zu paths, %zu ages, %zu hitos, %zu machines, %zu stations, %zu goals\n", content.Island.Zones.size(),
		content.Island.Paths.size(), content.Ages.size(), content.Econ.Hitos.size(), content.Machines.size(), content.Stations.size(), content.Econ.Goals.size());

	// instrucciones 2026-12-18 section 4: the five hitos and their prices
	Expect(content.Econ.Hitos.size() == 5, "five hitos");
	if (const Hito* h = content.FindHito("hito1")) Expect(h->Cost.count("coin") && h->Cost.at("coin") == 110000, "hito 1 costs 110 K coins (economia-progresion-v3.md 2.2)");
	// the key purchases on one curve (economia-progresion-v3.md 2.2, economy.json keyCurve): about x2 each up to hito 1 and x2.5 to x3 after,
	// with the ids of the later blocks reserved in their place; every goal, tool and hito of the game costs what its entry says, in its order.
	// No gap is allowed (the x11 jump the high chute left is gone)
	{
		const auto& curve = content.Econ.KeyCurve;
		Expect(curve.size() >= 15 && !curve.empty() && curve.front().Id == "workbench", "the curve lists the key purchases from the workbench");
		bool afterHito = false;
		for (size_t i = 1; i < curve.size(); ++i)
		{
			const double ratio = curve[i].Coin / curve[i - 1].Coin;
			const bool ok = afterHito ? ratio >= 2.4 && ratio <= 3.1 : ratio >= 1.3 && ratio <= 3.05;
			char buf[64];
			std::snprintf(buf, sizeof buf, "%.2f", ratio);
			Expect(ok, curve[i].Id + " costs x" + buf + " " + curve[i - 1].Id + (afterHito ? " (x2.5 to x3 after hito 1)" : " (about x2 up to hito 1)"));
			if (curve[i].Id == "hito1") afterHito = true;
		}
		std::printf("key curve:");
		for (const Economy::CurveEntry& c : curve) std::printf(" %s %.0f%s", c.Id.c_str(), c.Coin, c.Reserved ? "*" : "");
		std::printf("  (* reserved for a later block)\n");
		// what the game asks: the goals in coins, the tools' coins, the hitos' coins
		std::vector<std::pair<std::string, double>> asked;
		for (const Goal& g : content.Econ.Goals) if (g.Resource == "coin") asked.push_back({ g.Id, g.Amount });
		// (the sickle, the lantern and the rod are a branch of their own: no goal waits for them)
		for (const Tool& tl : content.Hand.Tools) if ((tl.Role == "fell" || tl.Role == "saw") && tl.CraftCost.count("coin")) asked.push_back({ tl.Id, tl.CraftCost.at("coin") });
		for (const Hito& h : content.Econ.Hitos) if (h.Cost.count("coin") && !h.After.empty()) asked.push_back({ h.Id, h.Cost.at("coin") });
		for (const auto& [id, coins] : asked)
		{
			const Economy::CurveEntry* entry = nullptr;
			for (const Economy::CurveEntry& c : curve) if (c.Id == id) entry = &c;
			Expect(entry && !entry->Reserved && std::fabs(entry->Coin - coins) < 0.5, id + " costs what its keyCurve entry says (" + std::to_string(static_cast<long long>(coins)) + ")");
		}
		// the goals are played in the curve's order (the sites stand in the goals' order)
		size_t last = 0;
		for (const Goal& g : content.Econ.Goals)
			for (size_t i = 0; i < curve.size(); ++i)
				if (curve[i].Id == g.Id) { Expect(i >= last, g.Id + " stands in the goals in the curve's order"); last = i; }
		Expect(!content.Econ.FindGoal("log_chute_high"), "no high chute");
	}
	// the house that fills up (propuesta-casa-y-dormir.md 4, option B; decisiones 2026-12-22 22-25): the night from the start (10 %, 10 min,
	// no recharge), four rooms (the pallet's corner, the bedroom of F1, the kitchen of F2 with the garden, the workshop of F3), 11
	// pieces paid in coins only, the paid ones of F1 and F3 at 68.8 K in all; no charging post among them (they are bought at their zones)
	{
		const Hands& hd = content.Hand;
		Expect(hd.BedAfter.empty() && !hd.SleepRecharge && std::fabs(hd.NightShare - 0.10f) < 1e-4f && std::fabs(hd.NightCap - 600.0f) < 1e-3f,
			"sleeping from the start: the night pays 10 % of 10 min and recharges no automaton");
		std::vector<std::string> rooms;
		for (const Hands::Room& r : hd.Rooms) rooms.push_back(r.Id);
		Expect(rooms == std::vector<std::string>{ "corner", "bedroom", "kitchen", "workshop" }, "the house's rooms: corner, bedroom, kitchen, workshop");
		const Hands::Room* kitchen = hd.FindRoom("kitchen");
		Expect(kitchen && !kitchen->Closed && kitchen->After == "house2" && kitchen->After == hd.Garden.After, "the kitchen opens with the garden: the house's F2");
		double paid = 0.0;
		for (const Hands::Furniture& f : hd.FurnitureList)
		{
			Expect(f.Id.rfind("furn_", 0) == 0 && f.Id.find("post") == std::string::npos, f.Id + ": a furn_ piece and no charging post");
			if (f.Room == "bedroom" || f.Room == "workshop") paid += f.Cost;
		}
		Expect(hd.FurnitureList.size() == 11, "11 pieces (" + std::to_string(hd.FurnitureList.size()) + ")");
		Expect(std::fabs(paid - 68800.0) < 0.5, "the bedroom's and the workshop's pieces cost 68.8 K coins (" + std::to_string(paid) + ")");
		std::printf("house: %zu rooms, %zu pieces, %.1f K coins for F1 and F3\n", hd.Rooms.size(), hd.FurnitureList.size(), paid / 1000.0);
	}

	// the upgrade tree (economia-progresion-v3.md 4, the director 2026-12-22): 13 branches in his order, in three groups, 27 nodes (Carga rapida, 2026-12-22); no pine nuts,
	// no tool trees; the tools strike any material, the better one with its multiplier
	{
		const Hands& hd = content.Hand;
		const std::vector<std::string> order{ "damage", "swing", "crit", "luck", "move", "carry", "load", "sale", "saleLuck", "botGather", "botFell", "botMove", "botLoad" };
		std::vector<std::string> got;
		for (const PerkBranch& b : hd.Branches) got.push_back(b.Id);
		Expect(got == order, "the 13 branches in the director's order");
		Expect(hd.PerkGroups == std::vector<std::string>{ "you", "trade", "bots" }, "three groups: you, trade, automatons");
		Expect(hd.Perks.size() == 27, "27 nodes (" + std::to_string(hd.Perks.size()) + ")");
		int levels = 0;
		double total = 0.0;
		for (const Perk& p : hd.Perks)
		{
			levels += p.Levels;
			const double g = p.Growth > 0.0f ? p.Growth : hd.PerkCostGrowth;
			for (int l = 0; l < p.Levels; ++l) total += std::round(p.Cost * std::pow(g, l));
			Expect(p.Resource == "coin", p.Id + " is paid in coins");
			Expect(p.Id.find("nut") == std::string::npos && !p.Effects.count("nut"), "no pine nuts: " + p.Id);
		}
		std::printf("tree: %zu branches, %zu nodes, %d levels, %.2f M coins in all\n", hd.Branches.size(), hd.Perks.size(), levels, total / 1e6);
		Expect(levels == 321, "321 levels in all (" + std::to_string(levels) + ")");
		Expect(total > 2.0e6 && total < 3.5e6, "the whole tree costs about 2.8 M coins");
		for (const PerkBranch& b : hd.Branches)
		{
			int n = 0;
			for (const Perk& p : hd.Perks) n += p.Branch == b.Id;
			Expect(n >= 1, "branch " + b.Id + " has its nodes");
		}
		const Tool* axe = hd.FindTool("axe");
		const Tool* pick = hd.FindTool("pick");
		const Tool* big = hd.FindTool("crosscut_saw");
		Expect(axe && std::fabs(axe->MultOn("wood") - 4.0f) < 1e-4f && std::fabs(axe->MultOn("stone") - 1.5f) < 1e-4f, "the axe: x4 on wood, x1.5 on stone");
		Expect(pick && std::fabs(pick->MultOn("stone") - 5.0f) < 1e-4f && pick->CraftAt.empty(), "the pick: x5 on stone, defined but not made in this version (house F4)");
		Expect(big && big->Role == "saw" && std::fabs(big->MultOn("wood") - 10.0f) < 1e-4f && !hd.FindTool("chainsaw"), "the chainsaw is the big two-man crosscut saw (x10 on wood)");
		const NodeRule* pine = hd.FindNode("pine");
		Expect(pine && pine->Plant && std::fabs(pine->RegrowSeconds - 60.0f) < 1e-4f, "the pine grows back alone in 60 s (decision 10)");
	}
	if (const Hito* h = content.FindHito("hito5")) Expect(h->Cost.count("coin") && h->Cost.at("coin") == 20000 && h->Cost.count("block") && h->Cost.at("block") == 30, "hito 5 costs 20000 coins and 30 blocks");

	// GDD 6.1: cost of the n-th repeatable unit and the prestige multiplier
	const Economy& ec = content.Econ;
	Expect(ec.RepeatCost(10, 1) == 10, "first unit costs the base");
	Expect(ec.RepeatCost(100, 2) == 112, "second unit costs base * 1.12");
	Expect(ec.RepeatCost(100, 11) == 311, "eleventh unit costs base * 1.12^10 (311)");
	Expect(std::fabs(ec.PrestigeMultiplier(0.0) - 1.0f) < 1e-5f, "no coins, no prestige bonus");
	Expect(std::fabs(ec.PrestigeMultiplier(64000.0) - 3.0f) < 1e-4f, "64000 coins: 1 + 0.25 * 8 = 3");
	Expect(std::fabs(ec.OfflineMaxHours - 8.0f) < 1e-5f && std::fabs(ec.OfflineRate - 0.6f) < 1e-5f, "offline: 8 h at 60 %");

	// the island, map v3: a climb. The heights of the profile (mapa-v3-perfil.png) stand where the zones are
	const IslandDesc& is = content.Island;
	const float sea = is.SeaLevel;
	auto groundAt = [&](glm::vec2 plan) { const glm::vec2 w = PlanToWorld(plan); return IslandHeight(is, w.x, w.y); };
	auto zoneHeight = [&](const char* id)
	{
		const Zone* z = is.FindZone(id);
		Expect(z != nullptr, std::string("zone ") + id + " exists");
		return z ? groundAt(z->Center) : 0.0f;
	};
	const float cala = zoneHeight("cala"), casa = zoneHeight("casa"), serreria = zoneHeight("serreria"), pinar = zoneHeight("pinar"), bosque = zoneHeight("bosque"),
		monte = zoneHeight("monte");
	std::printf("profile: cove %.1f, house %.1f, sawmill %.1f, pines %.1f, forest %.1f, monte %.1f m\n", cala, casa, serreria, pinar, bosque, monte);
	Expect(cala < 2.0f && casa > 2.5f && casa < 3.5f && serreria > 8.5f && serreria < 9.5f && pinar > 11.5f && pinar < 13.5f && bosque > 13.5f && bosque < 15.5f && monte > 20.0f,
		"the profile climbs: cove 0-2, house 3, sawmill 9, pines 12-13, forest 14-15, monte over 20 m");
	for (const Zone& z : is.Zones)
		Expect((look && z.Opens.empty() && z.Beach == false && groundAt(z.Center) > z.HeightAt(z.Center)) ||   // (a look raises crags on the headlands and the ridges nobody walks)
			std::fabs(groundAt(z.Center) - z.HeightAt(z.Center)) < 1.2f || PathInfluence(is, z.Center) > 0.0f,
			"zone " + z.Id + " stands at its height (" + std::to_string(groundAt(z.Center)) + " m against " + std::to_string(z.HeightAt(z.Center)) + ")");
	const glm::vec2 spawn{ is.SpawnX, is.SpawnY };
	Expect(groundAt(spawn) > sea + 0.05f && groundAt(spawn) < sea + 1.5f, "the spawn is on the cove's sand (" + std::to_string(groundAt(spawn)) + " m)");
	for (const Placement& p : content.Layout)
		Expect(IslandHeight(is, p.X, p.Z) > sea + 0.2f, p.Element + " at plan (" + std::to_string(p.X) + ", " + std::to_string(-p.Z) + ") stands on land");

	// nothing floats (plan-isla-referencia phase 2): every element of the island, the layout's and the features' (cave mouths, rubble,
	// pillars), measured on the game's own ground (the terrain the game builds and stands everything on, with its roughness and bumps).
	// The game stands an element with its base (y 0 of its models) on the ground at its centre, so a corner of its footprint whose ground
	// lies more than 0.25 m below the base floats; a rigid prop more than 0.35 m above it is buried. Rocks and plants may sink into a slope
	// (that is how they sit) and plants are measured on their trunk, not their crown.
	{
		const IslandGround real = BuildIslandGround(is);
		auto realAt = [&](glm::vec2 world) { return real.TerrainPtr->GetHeight(world.x, world.y); };
		// --ground <file>: the game's heights as raw floats (resolution^2, row by row from the map's min corner) for the layout tools
		// (Incremental/tools/hmap.py --ground), so they measure on this ground and not on their own port of it
		for (int i = 1; i + 1 < argc; ++i)
			if (std::string(argv[i]) == "--ground")
				if (FILE* f = std::fopen(argv[i + 1], "wb"))
				{
					const GB::Heightmap& hm = real.TerrainPtr->GetHeightmap();
					for (uint32_t j = 0; j < hm.GetResolution(); ++j)
						for (uint32_t k = 0; k < hm.GetResolution(); ++k) { const float h = hm.At(k, j); std::fwrite(&h, sizeof h, 1, f); }
					std::fclose(f);
				}
		// built on posts or piles: the dock and the pier stand in the water on their piles, the chutes' mouths on their trestles (the
		// trestles reach the ground: AddChuteLine), the lighthouse ruin on its rocks; the water saw straddles its stream, its wheel in the bed
		const std::set<std::string> onPosts{ "dock", "pier", "boat", "log_chute", "water_saw" };
		// a work of the map v3 no goal builds yet (Element::Site): the game draws only its stakes, measured below with the goals' sites
		auto unbuiltSite = [&](const Element& e)
		{
			if (!e.Site || content.Econ.FindStall(e.Id)) return false;   // a stall: its stakes until its goal, then itself (both measured)
			for (const Goal& g : content.Econ.Goals) if (g.Unlocks == e.Id || g.Replaces == e.Id) return false;
			return true;
		};
		const std::set<std::string> plants{ "pine", "pine_big", "pine_young", "pine_sprout", "pine_stump", "shrub", "cypress", "olive" };
		const std::set<std::string> natural{ "rock", "stone_rock", "rock_mound", "cliff", "cave_mouth", "rubble_pass", "clay_pit" };
		std::vector<Placement> all = content.Layout;
		const std::vector<Placement> features = FeaturePlacements(content, [&](float x, float z) { return realAt({ x, z }); });
		all.insert(all.end(), features.begin(), features.end());
		std::map<std::string, int> floating;
		int measured = 0;
		for (const Placement& p : all)
		{
			const Element* e = content.FindElement(p.Element);
			if (!e || onPosts.count(p.Element) || unbuiltSite(*e)) continue;
			// the game draws the nodes at their scale and the piles, stalls and goal sites at 1 (IncrementalApp BuildElements, UpdateSceneObjects)
			bool unit = p.Element == "log_pile" || p.Element == "plank_pile" || p.Element == content.Econ.SaleElement || content.Econ.FindStall(p.Element);
			for (const Goal& g : content.Econ.Goals) unit |= g.Unlocks == p.Element || g.Replaces == p.Element;
			const float scale = unit && !content.Hand.FindNode(p.Element) ? 1.0f : p.Scale;
			const bool plant = plants.count(p.Element) > 0, sinks = plant || natural.count(p.Element) > 0;
			const glm::vec2 half = 0.5f * scale * (plant ? glm::vec2(0.8f) : e->Footprint);
			const float yaw = glm::radians(p.Yaw);
			const glm::vec2 ax{ std::cos(yaw), -std::sin(yaw) }, az{ std::sin(yaw), std::cos(yaw) };   // world (x, z) of the local X and Z axes
			const float base = StandHeight(*e, { p.X, p.Z }, p.Yaw, scale, [&](float x, float z) { return realAt({ x, z }); });
			float low = base, high = base;
			for (int i = 0; i < 4; ++i)
			{
				const glm::vec2 c = glm::vec2(p.X, p.Z) + ax * (half.x * (i & 1 ? 1.0f : -1.0f)) + az * (half.y * (i & 2 ? 1.0f : -1.0f));
				const float h = realAt(c);
				low = std::min(low, h);
				high = std::max(high, h);
			}
			++measured;
			// a rock or heap that sits low may sink, but not out of sight: at most half its height under its centre's ground
			const float sunk = realAt({ p.X, p.Z }) - base;
			if (e->SitsLow && sunk > 0.5f * e->Height * scale)
			{
				++floating[p.Element + " sunk"];
				Expect(false, p.Element + " at plan (" + std::to_string(p.X) + ", " + std::to_string(-p.Z) + ") sinks " + std::to_string(sunk) + " m into the slope (more than half its height)");
				continue;
			}
			const bool floats = base - low > 0.25f, buried = !sinks && high - base > 0.35f;
			if (!floats && !buried) continue;
			++floating[p.Element + (floats ? " floating" : " buried")];
			char what[200];
			std::snprintf(what, sizeof what, "%s (%s) at plan (%.1f, %.1f) stands on the ground: %s %.2f m", p.Element.c_str(), p.Zone.empty() ? "feature" : p.Zone.c_str(),
				p.X, -p.Z, floats ? "a corner floats" : "a corner is buried", floats ? base - low : high - base);
			Expect(false, what);
		}
		// the stakes of a goal's site before it is built (UpdateSceneObjects: pile_marker scaled to the footprint's longer side, at most x2:
		// StakesScale), and the building rising on them: each stake on the ground; a stall's stakes before its goal
		for (const Placement& p : content.Layout)
		{
			const Goal* goal = nullptr;
			for (const Goal& g : content.Econ.Goals) if (g.Unlocks == p.Element && g.Replaces.empty() && !g.Placed) goal = &g;
			const Element* e = content.FindElement(p.Element);
			const Element* marker = content.FindElement("pile_marker");
			if ((!goal && !(e && (unbuiltSite(*e) || content.Econ.FindStall(e->Id)))) || !e || !marker || onPosts.count(p.Element)) continue;
			const float half = 0.5f * marker->Footprint.x * std::min(std::max(e->Footprint.x, e->Footprint.y) / 2.4f, 2.0f), base = realAt({ p.X, p.Z });
			const float yaw = glm::radians(p.Yaw);
			const glm::vec2 ax{ std::cos(yaw), -std::sin(yaw) }, az{ std::sin(yaw), std::cos(yaw) };
			float low = base;
			for (int i = 0; i < 4; ++i) low = std::min(low, realAt(glm::vec2(p.X, p.Z) + ax * (half * (i & 1 ? 1.0f : -1.0f)) + az * (half * (i & 2 ? 1.0f : -1.0f))));
			++measured;
			if (base - low > 0.25f)
			{
				++floating["site stakes of " + p.Element + " floating"];
				Expect(false, "the site stakes of " + p.Element + " stand on the ground (a corner floats " + std::to_string(base - low) + " m)");
			}
		}
		// the log flume's trough (hands.json flume, drawn by the game from BuildFlumeRun): never under the ground, and wherever it runs more
		// than 0.3 m over it a trestle (from the ground up to it) within 1 m along the run; its ends rest on the mouth's spout and on the water
		// saw's own chute (exempt, like the chutes' mouths on their trestles)
		if (!content.Hand.Flume.Element.empty())
		{
			const FlumeRun run = BuildFlumeRun(content, [&](float x, float z) { return realAt({ x, z }); });
			Expect(run.Line.size() >= 2, "the log flume has its trough");
			int unsupported = 0, buried = 0;
			float walked = 0.0f;
			for (size_t i = 1; i < run.Line.size(); ++i)
			{
				const glm::vec3 a = run.Line[i - 1], b = run.Line[i];
				const float seg = glm::length(b - a);
				for (int k = 0; k <= 8; ++k)
				{
					const glm::vec3 q = a + (b - a) * (static_cast<float>(k) / 8.0f);
					const float under = q.y - realAt({ q.x, q.z });
					const float s = walked + seg * static_cast<float>(k) / 8.0f;
					if (under < -0.02f) ++buried;
					if (s < 0.8f || s > run.Length() - 0.8f || under <= 0.3f) continue;   // the ends rest on the mouth and the saw
					bool held = false;
					for (const FlumeRun::Leg& leg : run.Legs)
						held |= glm::length(glm::vec2(leg.Base.x - q.x, leg.Base.z - q.z)) <= 1.0f;
					if (!held) ++unsupported;
				}
				walked += seg;
			}
			for (const FlumeRun::Leg& leg : run.Legs)
				if (std::fabs(leg.Base.y - realAt({ leg.Base.x, leg.Base.z })) > 0.01f) ++unsupported;   // each trestle stands on the ground
			measured += static_cast<int>(run.Line.size());
			std::printf("log flume: %.1f m of trough on %zu trestles, falling %.2f m; %d points under the ground, %d without a trestle\n", run.Length(), run.Legs.size(),
				run.Line.front().y - run.Line.back().y, buried, unsupported);
			Expect(buried == 0 && unsupported == 0, "the log flume's trough stands on its trestles and never runs under the ground");
			for (size_t i = 1; i < run.Line.size(); ++i) Expect(run.Line[i].y <= run.Line[i - 1].y + 1e-4f, "the log flume's water never runs uphill");
		}
		std::string summary;
		for (const auto& [k, n] : floating) summary += " " + k + " x" + std::to_string(n);
		std::printf("grounded: %d elements measured on the game's ground; floating or buried:%s\n", measured, summary.empty() ? " none" : summary.c_str());
	}

	// the paths: walkable, at most maxGrade measured on the ground every half metre (the zigzag of the slope, the stairs of the summit)
	for (const Path& path : is.Paths)
	{
		float worst = 0.0f, worstAt = 0.0f, walked = 0.0f;
		glm::vec2 prev = path.Points.front().At;
		float prevH = groundAt(prev);
		for (size_t i = 1; i < path.Points.size(); ++i)
		{
			const glm::vec2 a = path.Points[i - 1].At, b = path.Points[i].At;
			const int steps = std::max(1, static_cast<int>(glm::length(b - a) / 0.5f));
			for (int k = 1; k <= steps; ++k)
			{
				const glm::vec2 q = a + (b - a) * (static_cast<float>(k) / static_cast<float>(steps));
				const float h = groundAt(q), run = glm::length(q - prev);
				walked += run;
				if (run > 0.0f && std::fabs(h - prevH) / run > worst) { worst = std::fabs(h - prevH) / run; worstAt = walked; }
				prev = q;
				prevH = h;
			}
		}
		std::printf("path %-16s %5.1f m, steepest %4.1f %% at %.1f m\n", path.Id.c_str(), path.Length(), 100.0f * worst, worstAt);
		Expect(worst <= is.MaxGrade + 0.03f, "path " + path.Id + " is at most " + std::to_string(static_cast<int>(is.MaxGrade * 100.0f)) + " % steep on the ground (" +
			std::to_string(100.0f * worst) + " % at " + std::to_string(worstAt) + " m)");
	}

	// what the sand promises: from the spawn at eye height the pine crowns up the island are in sight; the far coast and the lighthouse are not
	auto inSight = [&](glm::vec2 from, float fromH, glm::vec2 to, float toH)
	{
		const int steps = static_cast<int>(glm::length(to - from) / 0.5f);
		for (int k = 1; k < steps; ++k)
		{
			const float t = static_cast<float>(k) / static_cast<float>(steps);
			if (groundAt(from + (to - from) * t) > fromH + (toH - fromH) * t) return false;
		}
		return true;
	};
	const float eye = groundAt(spawn) + 1.7f;
	for (const Feature& c : is.Caves)
		if (c.Id == "cueva_silex") Expect(inSight(spawn, eye, c.At, groundAt(c.At) + 1.2f), "the closed cave of the slope is seen from the sand");
	int crowns = 0;
	for (const Placement& p : content.Layout)
		if (p.Zone == "pinar" && p.Element == "pine" && inSight(spawn, eye, WorldToPlan(p.X, p.Z), IslandHeight(is, p.X, p.Z) + 4.8f * p.Scale)) ++crowns;
	std::printf("pine crowns of the pines seen from the sand: %d\n", crowns);
	Expect(crowns >= 3, "pine crowns are seen from the sand (" + std::to_string(crowns) + ")");
	if (const Zone* far = is.FindZone("costa")) Expect(!inSight(spawn, eye, far->Center, groundAt(far->Center) + 1.7f), "the far coast is hidden from the sand");
	if (const Zone* rocks = is.FindZone("faro")) Expect(!inSight(spawn, eye, rocks->Center, groundAt(rocks->Center) + 6.0f), "the lighthouse rocks are hidden from the sand");

	// the first loaded trip: down the path from where the pines start to the workbench in the sawmill (map v3 7: 25-30 m from the pines'
	// south edge, about 17 s; the pines stand over the sawmill so T1 rolls down)
	{
		const Path* climb = is.Paths.empty() ? nullptr : &is.Paths.front();
		for (const Path& p : is.Paths) if (p.Id == "serreria_pinar") climb = &p;   // the sawmill's path up to the pines
		const Zone* shelf = is.FindZone("pinar");
		glm::vec2 bench{ 0.0f };
		for (const Placement& p : content.Layout) if (p.Element == "workbench") bench = WorldToPlan(p.X, p.Z);
		float along = 0.0f, atBench = -1.0f, atShelf = -1.0f, nearest = 1e9f;
		for (size_t i = 1; climb && shelf && i < climb->Points.size(); ++i)
		{
			const glm::vec2 a = climb->Points[i - 1].At, b = climb->Points[i].At;
			const int steps = std::max(1, static_cast<int>(glm::length(b - a) / 0.5f));
			for (int k = 0; k < steps; ++k)
			{
				const glm::vec2 q = a + (b - a) * (static_cast<float>(k) / static_cast<float>(steps));
				if (glm::length(q - bench) < nearest) { nearest = glm::length(q - bench); atBench = along; }
				if (atShelf < 0.0f && shelf->Outside(q) <= 0.0f) atShelf = along;
				along += glm::length(b - a) / static_cast<float>(steps);
			}
		}
		const float trip = atShelf - atBench + nearest;
		std::printf("first loaded trip: %.1f m from the pine ledge to the workbench, %.1f s carrying\n", trip, trip / 4.2f);
		Expect(atShelf > atBench && trip < 45.0f, "the first loaded trip is short (" + std::to_string(trip) + " m)");
	}

	// the chutes never cross a path (Guille 2026-12-19: the canal blocked the climb): each chute's line, from its mouth to the pile,
	// keeps clear of every walked route by more than the path's width
	{
		auto placed = [&](const std::string& element) { for (const Placement& p : content.Layout) if (p.Element == element) return WorldToPlan(p.X, p.Z); return glm::vec2(1e9f); };
		auto segDist = [](glm::vec2 p, glm::vec2 a, glm::vec2 b) { const glm::vec2 d = b - a; const float t = std::clamp(glm::dot(p - a, d) / std::max(glm::dot(d, d), 1e-6f), 0.0f, 1.0f); return glm::length(p - (a + d * t)); };
		std::vector<std::pair<std::string, std::string>> chutes;
		// (T1 rolls down to the pile; T2 and T3 run down to the dock along their own lines and pass over the paths on bridges, mapa-isla-v3.md 5:
		// the game lifts them 2.3 m over a path, ChuteLine)
		for (const auto& c : content.Hand.Chutes) if (c.Logs()) chutes.push_back({ c.Element, "log_pile" });
		for (const auto& [from, to] : chutes)
		{
			const glm::vec2 a = placed(from), b = placed(to);
			float nearest = 1e9f;
			std::string where;
			for (const Path& path : is.Paths)
				for (size_t i = 1; i < path.Points.size(); ++i)
					for (int k = 0; k <= 10; ++k)
					{
						const glm::vec2 q = path.Points[i - 1].At + (path.Points[i].At - path.Points[i - 1].At) * (static_cast<float>(k) / 10.0f);
						const float d = segDist(q, a, b);
						if (d < nearest) { nearest = d; where = path.Id; }
					}
			std::printf("chute %s -> %s: %.1f m from the nearest path (%s)\n", from.c_str(), to.c_str(), nearest, where.c_str());
			Expect(nearest > is.WidestPath(), "the chute " + from + " keeps off the paths (" + std::to_string(nearest) + " m from " + where + ")");
		}
	}

	const GB::Heightmap ground = BuildIslandHeightmap(is);
	const GB::LakeBody body = BuildSea(is, ground);
	Expect(body.Present && body.Sea, "the sea is a sea body");
	Expect(!body.Covers(PlanToWorld(spawn)), "the sea does not cover the spawn");
	Expect(body.Covers(PlanToWorld({ 0.0f, -15.0f })), "the sea covers the water off the cove");
	if (const Zone* z = is.FindZone("bosque")) Expect(!body.Covers(PlanToWorld(z->Center)), "the sea does not cover the forest");

	// the hitos open the island one by one: walking from the spawn as the player does (the controller of hands.json: up slopes of at most
	// maxSlope on ground it can stand on, up steps of stepHeight and jumps of jumpStepHeight over the last ground it stood on, down anything;
	// wading 0.6 m deep), with the rubble of the passes and the cave mouths of the hitos not yet bought in the way, the zones of the bought
	// hitos (and the start's) can be reached and no other can. The lighthouse rocks wait for the breakwater, not built yet
	{
		const int n = static_cast<int>(ground.GetResolution());
		const GB::Incremental::Hands::ControllerDef& climb = content.Hand.Controller;
		const float spacing = ground.GetSpacing(), wade = 0.6f;
		const GB::Incremental::Element* rubble = content.FindElement("rubble_pass");
		const GB::Incremental::Element* mouth = content.FindElement("cave_mouth");
		Expect(rubble && mouth, "the rubble and the cave mouth are elements");
		auto at = [&](int i, int j) { return ground.At(static_cast<uint32_t>(i), static_cast<uint32_t>(j)); };
		auto cellOf = [&](glm::vec2 plan)
		{
			const glm::vec2 m = ground.GetMin(), w = PlanToWorld(plan);
			return glm::ivec2(static_cast<int>(std::lround((w.x - m.x) / spacing)), static_cast<int>(std::lround((w.y - m.y) / spacing)));
		};
		// the ground over wading depth, and its slope across each cell (the player stands on it up to maxSlope)
		std::vector<uint8_t> dry(static_cast<size_t>(n) * static_cast<size_t>(n), 0);
		std::vector<float> steep(dry.size(), 1e9f);
		for (int j = 1; j < n - 1; ++j)
			for (int i = 1; i < n - 1; ++i)
			{
				const float gx = at(i + 1, j) - at(i - 1, j), gz = at(i, j + 1) - at(i, j - 1);
				const size_t cell = static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(i);
				// over wading depth, and off the cliff coasts' strip, which the walker's world makes deep water (Colliders.h CloseCliffCoasts)
				const glm::vec2 wp = ground.SamplePosition(static_cast<uint32_t>(i), static_cast<uint32_t>(j));
				dry[cell] = at(i, j) >= sea - wade && !GB::Incremental::OnCliffCoast(is, WorldToPlan(wp.x, wp.y));
				steep[cell] = std::sqrt(gx * gx + gz * gz) / (2.0f * spacing);
			}

		// the works that open the island, in the order they are played (economy.json keyCurve: the house's F2 opens the vega and F4 the mine,
		// decisiones 2026-12-22 2; the hitos their passes), then the hitos of later versions
		std::vector<std::string> gates;
		const auto opener = [&](const std::string& id)
		{
			bool named = false;
			for (const Zone& z : is.Zones) named |= z.Opens == id;
			for (const Feature& f : is.Passes) named |= f.Id == id;
			for (const Feature& f : is.Caves) named |= f.Opens == id;
			return named && std::find(gates.begin(), gates.end(), id) == gates.end();
		};
		for (const Economy::CurveEntry& c : content.Econ.KeyCurve) if (opener(c.Id)) gates.push_back(c.Id);
		for (const Hito& h : content.Econ.Hitos) if (opener(h.Id)) gates.push_back(h.Id);
		std::set<std::string> bought;
		for (size_t stage = 0; stage <= gates.size(); ++stage)
		{
			if (stage > 0) bought.insert(gates[stage - 1]);
			std::vector<glm::vec2> blockers;   // world centres
			std::vector<float> radii;
			for (const Feature& f : is.Passes) if (rubble && !bought.count(f.Id)) { blockers.push_back(PlanToWorld(f.At)); radii.push_back(rubble->Obstacle + 0.3f); }
			for (const Feature& f : is.Caves) if (mouth && !bought.count(f.Opens)) { blockers.push_back(PlanToWorld(f.At)); radii.push_back(mouth->Obstacle + 0.3f); }

			// each cell with the highest "stable ground" (CharacterController::GetStableGround) it can be got to with: on ground it can stand on,
			// that ground; elsewhere the lowest since. From a cell, a neighbour is got to up a slope it can stand on, or up to a jump's step over
			// that stable ground (the jump's own reach, 0.3 m over the feet, left out: this errs toward reaching more); down the same, a slope
			// it can stand on or a step, or (fall = true) down anything, as the engine lets the player drop off a cliff
			auto flood = [&](bool fall, const GB::Incremental::Hands::ControllerDef& climb)
			{
				const float maxSlope = climb.MaxSlope;
				auto standable = [&](size_t cell) { return steep[cell] <= maxSlope; };
				std::vector<int> parent(static_cast<size_t>(n) * static_cast<size_t>(n), -2);   // -2 not reached; else the cell it was first got to from
				std::vector<float> stable(parent.size(), -1e9f);
				std::priority_queue<std::pair<float, int>> open;   // highest stable ground first (a cell comes in again when its best rises)
				const glm::ivec2 start = cellOf(spawn);
				const int startCell = start.y * n + start.x;
				parent[static_cast<size_t>(startCell)] = -1;
				stable[static_cast<size_t>(startCell)] = at(start.x, start.y);
				open.push({ stable[static_cast<size_t>(startCell)], startCell });
				while (!open.empty())
				{
					const auto [s, c] = open.top();
					open.pop();
					if (s < stable[static_cast<size_t>(c)]) continue;
					const int i = c % n, j = c / n;
					const int di[4] = { 1, -1, 0, 0 }, dj[4] = { 0, 0, 1, -1 };
					for (int k = 0; k < 4; ++k)
					{
						const int i2 = i + di[k], j2 = j + dj[k];
						const size_t cell = static_cast<size_t>(j2) * static_cast<size_t>(n) + static_cast<size_t>(i2);
						if (i2 < 1 || j2 < 1 || i2 >= n - 1 || j2 >= n - 1 || !dry[cell]) continue;
						const float from = at(i, j), to = at(i2, j2);
						const bool slope = standable(cell) && std::fabs(to - from) / spacing <= maxSlope;
						const bool ok = to <= from ? fall || slope || from - to <= climb.StepHeight : slope || to <= s + climb.JumpStepHeight;
						if (!ok) continue;
						const float next = standable(cell) ? to : std::min(s, to);
						if (next <= stable[cell]) continue;
						const glm::vec2 w = ground.SamplePosition(static_cast<uint32_t>(i2), static_cast<uint32_t>(j2));
						bool blocked = false;
						for (size_t q = 0; q < blockers.size() && !blocked; ++q) blocked = glm::length(w - blockers[q]) < radii[q];
						if (blocked) continue;
						stable[cell] = next;
						if (parent[cell] == -2) parent[cell] = c;   // the route back: the first way in (a later, higher one could loop)
						open.push({ next, j2 * n + i2 });
					}
				}
				return parent;
			};
			// the closed zones reached, with where the route gets in, and the open zones missed
			auto survey = [&](const std::vector<int>& parent, std::string& leaked, std::string& missed)
			{
				for (const Zone& z : is.Zones)
				{
					const glm::ivec2 c = cellOf(z.Center);
					const bool reached = c.x >= 0 && c.y >= 0 && c.x < n && c.y < n && parent[static_cast<size_t>(c.y) * static_cast<size_t>(n) + static_cast<size_t>(c.x)] != -2;
					const bool openZone = z.Opens.empty() || bought.count(z.Opens);
					if (!openZone && reached)
					{
						// where the walk gets in: the first cell of its route (from the spawn) inside a zone still closed
						std::vector<int> route;
						for (int k = c.y * n + c.x; k >= 0; k = parent[static_cast<size_t>(k)]) route.push_back(k);
						glm::vec2 entry{ 0.0f };
						for (auto it = route.rbegin(); it != route.rend(); ++it)
						{
							const glm::vec2 w = ground.SamplePosition(static_cast<uint32_t>(*it % n), static_cast<uint32_t>(*it / n));
							bool closed = false;
							for (const Zone& y : is.Zones) closed |= !y.Opens.empty() && !bought.count(y.Opens) && y.Outside(WorldToPlan(w.x, w.y)) <= 0.0f;
							if (closed) { entry = WorldToPlan(w.x, w.y); break; }
						}
						char where[64];
						std::snprintf(where, sizeof where, " %s (in at %.1f, %.1f)", z.Id.c_str(), entry.x, entry.y);
						leaked += where;
					}
					// the zones meant to be walked: the start's, and every zone a bought hito opens (the headlands and the ridge are cliffs)
					const bool start = z.Id == "cala" || z.Id == "casa" || z.Id == "cantera" || z.Id == "estacion" || z.Id == "serreria" || z.Id == "salto" || z.Id == "pinar";
					if (!reached && !z.Island && (start || (!z.Opens.empty() && bought.count(z.Opens)))) missed += " " + z.Id;
				}
			};
			// with the controller of hands.json, and with the one before its tuning (commit 8c7eb7c: steps of 0.4 m, jumps no higher, slopes
			// of 0.85), with which this walk model already gets into some closed zones along the coast (steep ground within a step, wading;
			// not confirmed with the controller itself): reported, not failed. What the tuning must not do is open a closed zone the model
			// with the old values could not get to
			std::string leaked, missed, oldLeaked, oldMissed;
			survey(flood(false, climb), leaked, missed);
			GB::Incremental::Hands::ControllerDef old;
			old.StepHeight = old.JumpStepHeight = 0.4f;
			old.MaxSlope = 0.85f;
			survey(flood(false, old), oldLeaked, oldMissed);
			std::string added;
			{
				std::set<std::string> before;
				for (const Zone& z : is.Zones) if (oldLeaked.find(" " + z.Id + " (") != std::string::npos) before.insert(z.Id);
				for (const Zone& z : is.Zones)
					if (const size_t at = leaked.find(" " + z.Id + " ("); at != std::string::npos && !before.count(z.Id))
						added += leaked.substr(at, leaked.find(')', at) + 1 - at);
			}
			const std::string after = stage == 0 ? std::string("the start") : gates[stage - 1];
			std::printf("walk after %s: closed zones reached:%s (new with the tuning:%s); open zones missed:%s\n", after.c_str(), leaked.empty() ? " none" : leaked.c_str(),
				added.empty() ? " none" : added.c_str(), missed.empty() ? " none" : missed.c_str());
			if (!oldLeaked.empty()) std::printf("  the walk model with the old values reaches it too (not verified with the controller):%s\n", oldLeaked.c_str());
			Expect(added.empty(), "after " + after + " no closed zone can be walked to (reached:" + added + ")");
			Expect(missed.empty(), "after " + after + " its zones can be walked to (missed:" + missed + ")");
			// dropping off the cliffs too, as the engine lets the player walk off any height (confirmed with the controller, 2026-12-22: from the
			// upland into the vega, from the forest down to the village's slope; the walls pretil_* of isla_v3.py close them)
			std::string fallLeaked, fallMissed;
			survey(flood(true, climb), fallLeaked, fallMissed);
			if (!fallLeaked.empty()) std::printf("  dropping off cliffs too, the walk reaches:%s\n", fallLeaked.c_str());
			Expect(fallLeaked.empty(), "after " + after + " no closed zone is got to by dropping off a cliff (reached:" + fallLeaked + ")");
		}
	}

	// the pause menu's save of the controller (hands.json controller): on a copy, only that line changes and the file still reads
	{
		const std::filesystem::path copy = std::filesystem::temp_directory_path() / "gb_incremental_hands_copy.json";
		std::error_code ec;
		std::filesystem::copy_file(dir + "/hands.json", copy, std::filesystem::copy_options::overwrite_existing, ec);
		Expect(!ec, "hands.json copied for the save test");
		GB::Incremental::Hands::ControllerDef tuned = content.Hand.Controller;
		tuned.StepHeight = 0.45f;
		tuned.JumpStepHeight = 1.2f;
		const std::string error = GB::Incremental::SaveControllerLine(copy.string(), tuned);
		Expect(error.empty(), "the controller line is saved: " + error);
		std::ifstream in(copy);
		const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
		Expect(!j.is_discarded() && j.contains("controller") && std::fabs(j["controller"].value("jumpStepHeight", 0.0f) - 1.2f) < 1e-4f
			&& std::fabs(j["controller"].value("stepHeight", 0.0f) - 0.45f) < 1e-4f && std::fabs(j.value("hitSeconds", 0.0f) - content.Hand.HitSeconds) < 1e-4f,
			"the saved hands.json has the tuned controller and the rest as it was");
		in.close();
		std::filesystem::remove(copy, ec);
	}

	// visuals: every material is a colour of the palette (diseno-elementos.md 2), every model only primitives of inc_ materials
	GB::VisualLibrary lib;
	const std::string assetRoot = std::filesystem::path(dir).parent_path().parent_path().generic_string();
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
			if (p.Shape != "model") continue;
			const GlbStats glb = ReadGlb(assetRoot + "/" + p.Model);
			Expect(glb.Ok, id + ": part " + p.Name + ": " + p.Model + " is not a readable .glb under the assets");
			for (const std::string& m : glb.Materials)
				Expect(lib.Materials.count(m) == 1 && m.rfind("inc_", 0) == 0, id + ": " + p.Model + " has the material " + m + ", not an inc_ material of the visuals");
		}
	}

	// the garden's crops (hands.json garden): their three looks and the piece harvested are models of the visuals, at most 40 primitives
	// (a bed's twelve plants and their fruit)
	for (const Hands::Crop& c : content.Hand.Garden.Crops)
	{
		std::vector<std::string> models = c.Models;
		models.push_back(c.Item);
		for (const std::string& m : models)
		{
			const auto it = lib.Models.find(m);
			Expect(it != lib.Models.end(), "garden crop " + c.Id + ": the model " + m + " is in visuals_incremental.json");
			if (it == lib.Models.end()) continue;
			int prims = 0;
			for (const GB::VisualPart& p : it->second.Parts) prims += std::max(1, p.Count);
			Expect(prims <= 40, m + ": " + std::to_string(prims) + " primitives (at most 40, a bed's 12 plants)");
		}
	}
	std::printf("garden: %zu crops, %zu beds' prices, the kitchen's hearth %s\n", content.Hand.Garden.Crops.size(), content.Hand.Garden.BedCosts.size(), content.Hand.Garden.KitchenElement.c_str());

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
			for (const GB::VisualPart& p : it->second.Parts)
			{
				if (p.Shape != "model") { materials.insert(p.Material); continue; }
				const GlbStats glb = ReadGlb(assetRoot + "/" + p.Model);
				tris += glb.Triangles - 12 * std::max(p.Count, 1);   // (Triangles counted the part as a box)
				for (const std::string& m : glb.Materials) materials.insert(m);
			}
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
