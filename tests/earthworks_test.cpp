// Earthworks (GB/Game/Earthworks.h): the ground the player marks and the clan's people work. On a generated world run as GBSim runs it (SimRun),
// with a ground host that rewrites the world's own heightmap: a level is marked at the mean of its ground and the people dig and fill it toward
// that height; a clear work is worked patch by patch; a forest gets its saplings as nodes of the data; the works survive the tribe's JSON. CPU only.
#include "GB/Game/Earthworks.h"
#include "GB/Game/GameContent.h"
#include "GB/Game/SimQA.h"
#include "GB/Game/Tribe.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/ContentPack.h"
#include "GB/Gameplay/ShippedContent.h"
#include "GB/World/Terrain.h"
#include "GB/World/WorldGen.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
	}

	std::vector<glm::vec2> Square(glm::vec2 a, float side) { return { a, { a.x + side, a.y }, a + glm::vec2(side), { a.x, a.y + side } }; }

	// the largest gap between the ground and a level's target inside its perimeter (where the target counts fully)
	float WorstGap(const GB::Earthworks::Zone& z, const GB::Terrain& terrain)
	{
		float worst = 0.0f;
		for (int j = 0; j < z.Rows; ++j)
			for (int i = 0; i < z.Columns; ++i)
			{
				const size_t k = static_cast<size_t>(j * z.Columns + i);
				if (z.Weight[k] < 0.999f) continue;
				const glm::vec2 p = z.Origin + glm::vec2(static_cast<float>(i), static_cast<float>(j)) * GB::Earthworks::kCell;
				worst = std::max(worst, std::abs(terrain.GetHeight(p.x, p.y) - GB::Earthworks::Target(z, p.x, p.y)));
			}
		return worst;
	}
}

int GBTest_earthworks(int, char**)
{
	using namespace GB;
	ContentTargets to;
	ItemLibrary items;
	RecipeBook recipes;
	std::map<std::string, ResourceNodeDef> nodes;
	TribeConfig config;
	TechTree techs;
	std::map<std::string, BuildingDef> buildings;
	to.Items = &items; to.Recipes = &recipes; to.Nodes = &nodes; to.Techs = &techs; to.Buildings = &buildings;
	to.Roles = &config.Roles; to.Agenda = &config.Agenda; to.Economy = &config.Economy; to.Work = &config.Work;
	to.Explore = &config.Explore; to.Econ = &config.Econ; to.Player = &config.Player; to.Social = &config.Social; to.Society = &config.Society;
	to.Needs = &config.DataNeeds; to.Climate = &config.Seasons.Climate; to.Founding = &config.Founding;
	ContentPacks packs;
	AddContentSections(packs, to);
	Check(packs.Load(GamePack(), std::string(GB_ASSETS_DIR) + "/data").empty(), "the game's pack loads");
	WorldDesc d;   // GB.exe's `generate temperate 5`
	d.Type = WorldType::Temperate;
	d.Seed = 5;
	GeneratedWorld world = WorldGenerator::GenerateData(d);
	Terrain* terrain = world.TerrainPtr.get();
	Check(terrain != nullptr, "the world keeps its terrain");
	if (!terrain) return 1;
	SimSetup setup;
	setup.World = &world;
	setup.Items = &items; setup.Recipes = &recipes; setup.Nodes = &nodes; setup.Config = &config; setup.Techs = &techs; setup.Buildings = &buildings;
	setup.Members = 6;
	SimRun run(setup);
	Check(run.Ok(), "a run on the generated world");
	if (!run.Ok()) return 1;
	Tribe& t = run.Brain();
	const glm::vec2 camp = run.Camp();

	// without the technology, a ground host or a perimeter, nothing is marked
	Check(!t.Works().Mark(t, Earthworks::Kind::Level, Square(camp + glm::vec2(12.0f), 9.0f), 0.0f, 2.0f, false, 5.0f).Ok, "no level without a ground host");
	Check(!t.Works().Mark(t, Earthworks::Kind::Clear, { camp, camp + glm::vec2(1.0f) }, 0.0f, 2.0f, false, 5.0f).Ok, "no work of two points");

	// the host: the world's own heightmap (the editor's does the same on its terrain, then redraws it)
	int shaped = 0;
	GroundHost host;
	host.Shape = [terrain, &shaped](const glm::vec2& lo, const glm::vec2& hi, const std::function<float(float, float, float)>& shape)
	{
		Heightmap& hm = terrain->GetEditableHeightmap();
		const int n = static_cast<int>(hm.GetResolution());
		const float sp = hm.GetSpacing();
		const glm::vec2 mn = hm.GetMin();
		const int i0 = std::max(0, static_cast<int>(std::ceil((lo.x - mn.x) / sp))), i1 = std::min(n - 1, static_cast<int>(std::floor((hi.x - mn.x) / sp)));
		const int j0 = std::max(0, static_cast<int>(std::ceil((lo.y - mn.y) / sp))), j1 = std::min(n - 1, static_cast<int>(std::floor((hi.y - mn.y) / sp)));
		double moved = 0.0;
		for (int j = j0; j <= j1; ++j)
			for (int i = i0; i <= i1; ++i)
			{
				float& h = hm.At(static_cast<uint32_t>(i), static_cast<uint32_t>(j));
				const glm::vec2 p = hm.SamplePosition(static_cast<uint32_t>(i), static_cast<uint32_t>(j));
				const float now = shape(p.x, p.y, h);
				moved += std::abs(now - h) * sp * sp;
				h = now;
			}
		++shaped;
		return static_cast<float>(moved);
	};
	host.Water = [terrain](float x, float z) { return terrain->HasLake() ? std::max(terrain->GetWaterLevelAt(x, z), terrain->GetWaterLevel()) : terrain->GetWaterLevelAt(x, z); };
	t.SetGroundHost(host);
	Check(!t.Works().Mark(t, Earthworks::Kind::Level, Square(camp + glm::vec2(12.0f), 9.0f), 0.0f, 2.0f, false, 5.0f).Ok, "no level before the clan tills");
	for (std::vector<std::string> todo{ "tillage", "plant_care" }; !todo.empty();)
	{
		const std::string id = todo.back();
		todo.pop_back();
		const TechDef* tech = t.Knowledge().Techs() ? t.Knowledge().Techs()->Find(id) : nullptr;
		if (!tech) { std::fprintf(stderr, "  (no technology %s)\n", id.c_str()); continue; }
		t.Knowledge().GrantClan(id);
		todo.insert(todo.end(), tech->Requires.begin(), tech->Requires.end());
	}
	t.Store().Add(items, "digging_stick", 3);

	// ---- level: a square near the camp, at the mean of its ground
	const float side = 9.0f;
	std::vector<glm::vec2> level;
	Earthworks::Survey survey;
	// UNI-2: past the clan's work reach (GB/Game/WorkReach.h) a work is refused; the squares tried are the nearest to the camp first, all within it
	{
		const Earthworks::Reply far = Earthworks::Check(t, Earthworks::Kind::Clear, Square(camp + glm::vec2(70.0f, 0.0f), 6.0f), 0.0f, 0.0f, 5.0f);
		std::fprintf(stderr, "  past the reach: %s\n", far.Text.c_str());
		Check(!far.Ok && far.Text.find("outside_reach") != std::string::npos, "a work past the work reach is refused (outside_reach)");
	}
	std::vector<glm::vec2> corners;
	for (int k = 0; k < 64; ++k) corners.push_back(glm::round(camp + glm::vec2(-40.0f + 10.0f * static_cast<float>(k % 8), -40.0f + 10.0f * static_cast<float>(k / 8))));
	std::stable_sort(corners.begin(), corners.end(), [&](const glm::vec2& a, const glm::vec2& b) { return glm::distance(a + glm::vec2(0.5f * side), camp) < glm::distance(b + glm::vec2(0.5f * side), camp); });
	for (const glm::vec2& a : corners)
	{
		if (!level.empty()) break;
		if (glm::distance(a + glm::vec2(0.5f * side), camp) < 10.0f) continue;
		Earthworks::Survey s;
		Earthworks::Check(t, Earthworks::Kind::Level, Square(a, side), 0.0f, 2.0f, 5.0f, &s);   // (the mean, whatever the height is refused for)
		const float height = std::round(s.Mean * 10.0f) / 10.0f;
		if (s.High - s.Low < 1.0f) continue;   // (a slope: something to dig and to fill)
		if (Earthworks::Check(t, Earthworks::Kind::Level, Square(a, side), height, 2.0f, 5.0f, &survey).Ok) level = Square(a, side);
	}
	Check(!level.empty(), "a sloping square near the camp where a level can be marked");
	if (!level.empty())
	{
		const float height = std::round(survey.Mean * 10.0f) / 10.0f;
		std::fprintf(stderr, "  level at %.0f, %.0f: ground %.2f..%.2f (mean %.2f), %.1f m3 to dig, %.1f to fill, %d to clear\n", static_cast<double>(level[0].x), static_cast<double>(level[0].y),
			static_cast<double>(survey.Low), static_cast<double>(survey.High), static_cast<double>(survey.Mean), static_cast<double>(survey.Cut), static_cast<double>(survey.Fill), survey.Clear);
		Check(survey.Mean > survey.Low && survey.Mean < survey.High, "the survey's mean lies within the ground");
		const Earthworks::Reply r = t.Works().Mark(t, Earthworks::Kind::Level, level, height, 2.0f, true, 5.0f);
		std::fprintf(stderr, "  %s\n", r.Text.c_str());
		Check(r.Ok, "the level is marked");
		const std::string name = t.Works().Find("1");
		Check(name == "works 1", "its name");
		const Earthworks::Zone* z = t.Works().Of(name);
		const float before = z ? WorstGap(*z, *terrain) : 0.0f;
		bool seen = false;
		for (int i = 0; i < 40 && z && !z->Done; ++i)
		{
			run.Run(30.0);
			for (const TribeMember& m : t.Members()) seen = seen || m.Job == "earthwork";
			if (i % 8 == 7) std::fprintf(stderr, "  %4.0f s: %s\n", 30.0 * (i + 1), t.Works().Report(t, name).c_str());
			z = t.Works().Of(name);
		}
		const float after = z ? WorstGap(*z, *terrain) : 0.0f;
		std::fprintf(stderr, "  %s | worst gap %.2f -> %.2f m, %d shapes\n", t.Works().Report(t, name).c_str(), static_cast<double>(before), static_cast<double>(after), shaped);
		Check(seen, "someone takes the work");
		Check(shaped > 0 && z && z->Moved > 0.5f, "the ground is moved");
		Check(after < before, "the ground comes closer to the height");
		Check(z && z->Done && after <= Earthworks::kTolerance + 0.05f, "the level is done at its height");
	}

	// ---- clear: patches worked (the grass cut), what stands inside cleared
	{
		std::vector<glm::vec2> clear;
		for (int k = 0; k < 64 && clear.empty(); ++k)
		{
			const glm::vec2 a = glm::round(camp + glm::vec2(-40.0f + 10.0f * static_cast<float>(k % 8), 30.0f - 10.0f * static_cast<float>(k / 8)));
			if (glm::distance(a + glm::vec2(3.0f), camp) < 10.0f) continue;
			if (Earthworks::Check(t, Earthworks::Kind::Clear, Square(a, 6.0f), 0.0f, 0.0f, 5.0f).Ok) clear = Square(a, 6.0f);
		}
		Check(!clear.empty(), "a square near the camp to clear");
		const Earthworks::Reply r = t.Works().Mark(t, Earthworks::Kind::Clear, clear, 0.0f, 0.0f, false, 5.0f);
		std::fprintf(stderr, "  %s\n", r.Text.c_str());
		Check(r.Ok, "the clear work is marked");
		const std::string name = t.Works().Find(r.Text.substr(0, r.Text.find(' ', 6)));
		const Earthworks::Zone* z = t.Works().Of(name);
		for (int i = 0; i < 30 && z && !z->Done; ++i) { run.Run(30.0); z = t.Works().Of(name); }
		std::fprintf(stderr, "  %s\n", t.Works().Report(t, name).c_str());
		Check(z && z->Done && !z->Worked.empty(), "the ground is cleared, patch by patch");
	}

	// ---- forest: saplings planted as nodes of the data
	{
		std::vector<glm::vec2> wood;
		for (int k = 0; k < 64 && wood.empty(); ++k)
		{
			const glm::vec2 a = glm::round(camp + glm::vec2(20.0f - 10.0f * static_cast<float>(k % 8), -60.0f + 12.0f * static_cast<float>(k / 8)));
			if (glm::distance(a + glm::vec2(6.0f), camp) < 12.0f) continue;
			Earthworks::Survey s;
			if (Earthworks::Check(t, Earthworks::Kind::Forest, Square(a, 12.0f), 0.0f, 0.0f, 4.0f, &s).Ok && s.Saplings >= 3) wood = Square(a, 12.0f);
		}
		Check(!wood.empty(), "a square near the camp to plant");
		const Earthworks::Reply r = t.Works().Mark(t, Earthworks::Kind::Forest, wood, 0.0f, 0.0f, false, 4.0f);
		std::fprintf(stderr, "  %s\n", r.Text.c_str());
		Check(r.Ok, "the forest is marked");
		const std::string name = t.Works().Find(r.Text.substr(0, r.Text.find(' ', 6)));
		const Earthworks::Zone* z = t.Works().Of(name);
		for (int i = 0; i < 30 && z && !z->Done; ++i) { run.Run(30.0); z = t.Works().Of(name); }
		std::fprintf(stderr, "  %s\n", t.Works().Report(t, name).c_str());
		Check(z && !z->Planted.empty(), "saplings are planted");
		int nodes = 0;
		for (const auto& [id, e] : run.View().Entities->All()) nodes += e.Name.rfind("planted ", 0) == 0 ? 1 : 0;
		Check(z && nodes >= static_cast<int>(z->Planted.size()), "each a node of the world");
	}

	// ---- the works go through the tribe's JSON and back
	{
		const std::string json = t.Works().ToJson();
		Earthworks back;
		Check(back.FromJson(json), "the works read back");
		Check(back.All() == t.Works().All(), "the same works");
		Check(back.ToJson() == json, "and the same JSON");
		Earthworks bad;
		Check(!bad.FromJson("{\"zones\": 3}") && bad.Empty(), "a broken JSON changes nothing");
		const std::string name = t.Works().Find("1");
		Check(t.Works().Remove(t, name).Ok && !t.Works().Of(name), "a work is removed");
	}

	std::fprintf(stderr, failures ? "earthworks: %d failures\n" : "earthworks: ok\n", failures);
	return failures ? 1 : 0;
}
