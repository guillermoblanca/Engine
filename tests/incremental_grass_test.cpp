// La isla que se hace sola (branch `incremental`), 22-12: the ground and the 3D grass of the island, without a window.
//   - the ground's layers are a partition (they sum to 1) and the meadow is shared between straw (Dry) and green (Grass): both are there,
//     the straw the larger share (a mediterranean summer);
//   - the 3D grass (IslandGrass.h): no blade on a path, the sand, the rock, under the sea, in the stream's channel, on a slope steeper than
//     its limit, nor inside the footprint of a building of the layout (the house's plot); blades on the meadow; each quality has more blades
//     than the one below and off has none; a quality round trip gives the same field (deterministic);
//   - the crisp meadow maps (TerrainLayerTextures::LookSet::CrispMeadow) keep the standard mean colours and are deterministic.
//
//     GBRenderTests incremental_grass [content dir]
#include "Elements.h"
#include "IncrementalData.h"
#include "IslandGrass.h"
#include "IslandShape.h"
#include "GB/Renderer/TerrainLayerTextures.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace GB::Incremental;

namespace
{
	int g_Failures = 0;

	void Expect(bool ok, const std::string& what)
	{
		if (!ok)
		{
			++g_Failures;
			std::printf("FAIL: %s\n", what.c_str());
		}
	}

	float ToLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
}

int GBTest_incremental_grass(int argc, char** argv)
{
	const std::string dir = argc > 1 ? argv[1] : DefaultContentDir();
	Content content;
	if (const std::string error = content.Load(dir); !error.empty())
	{
		std::printf("FAIL: the content does not load: %s\n", error.c_str());
		return 1;
	}
	const IslandDesc& is = content.Island;
	const IslandGround island = BuildIslandGround(is);
	const GB::Terrain& terrain = *island.TerrainPtr;
	const auto ground = [&](float x, float z) { return terrain.GetHeight(x, z); };
	std::vector<Placement> placements = content.Layout;
	{
		const std::vector<Placement> features = FeaturePlacements(content, ground);
		placements.insert(placements.end(), features.begin(), features.end());
	}

	// ---- the layers: a partition, the meadow straw and green
	{
		const std::vector<GB::SurfaceLayer>& layers = terrain.GetSurfaceLayers();
		const size_t count = layers.empty() ? 0 : layers[0].Weights.size();
		double worst = 0.0, dry = 0.0, green = 0.0;
		for (size_t c = 0; c < count; ++c)
		{
			double sum = 0.0;
			for (const GB::SurfaceLayer& l : layers)
			{
				sum += l.Weights[c];
				if (l.Kind == GB::SurfaceLayerKind::Dry) dry += l.Weights[c];
				if (l.Kind == GB::SurfaceLayerKind::Grass) green += l.Weights[c];
			}
			worst = std::max(worst, std::abs(sum - 1.0));
		}
		std::printf("ground: %zu layers, partition error %.4f, meadow %.0f%% straw / %.0f%% green\n", layers.size(), worst,
			100.0 * dry / std::max(dry + green, 1e-9), 100.0 * green / std::max(dry + green, 1e-9));
		Expect(terrain.SurfaceLayersArePartition() && worst < 1e-3, "the ground's layers sum to 1 everywhere");
		Expect(green > 0.1 * (dry + green) && dry > green, "the meadow is mostly straw with green patches");
	}

	// ---- the 3D grass at each quality
	const std::shared_ptr<const IslandGrassGround> grassGround = std::make_shared<IslandGrassGround>(content, terrain, placements);
	size_t previous = 0;
	for (GrassQuality q : { GrassQuality::Off, GrassQuality::Low, GrassQuality::Medium, GrassQuality::High })
	{
		const GB::GrassField field(MakeIslandGrassParams(grassGround, q));
		const size_t n = field.GetBladeCount();
		std::printf("grass %-6s %7zu blades in %zu chunks, drawn to %.0f m\n", GrassQualityName(q), n, field.GetChunks().size(), field.Params.DrawDistance);
		if (q == GrassQuality::Off) Expect(n == 0, "no grass when it is off");
		else Expect(n > previous, std::string("more blades at ") + GrassQualityName(q) + " than at the quality below");
		previous = n;
		if (q != GrassQuality::Medium) continue;

		int onPath = 0, onSand = 0, onRock = 0, underSea = 0, steep = 0, inPlot = 0;
		const float cosMax = std::cos(glm::radians(field.Params.MaxSlopeDegrees));
		const auto house = content.Elements.find("house_f0");
		for (const GB::GrassBlade& b : field.GetBlades())
		{
			const float x = b.PositionYaw.x, z = b.PositionYaw.z;
			if (terrain.SurfaceLayerWeight(GB::SurfaceLayerKind::Path, x, z) > 0.5f) ++onPath;
			if (terrain.SurfaceLayerWeight(GB::SurfaceLayerKind::Sand, x, z) > 0.5f) ++onSand;
			if (terrain.SurfaceLayerWeight(GB::SurfaceLayerKind::Rock, x, z) > 0.5f) ++onRock;
			if (terrain.GetHeight(x, z) < is.SeaLevel + 0.2f) ++underSea;
			if (terrain.GetHeightmap().GetNormal(x, z).y < cosMax - 1e-3f) ++steep;
			if (house != content.Elements.end())
				for (const Placement& p : placements)
					if (p.Element == "house_f0" && std::abs(x - p.X) < 0.5f * house->second.Footprint.x && std::abs(z - p.Z) < 0.5f * house->second.Footprint.y) ++inPlot;
		}
		std::printf("  blades on a path %d, on sand %d, on rock %d, under the sea %d, too steep %d, in the house's plot %d\n", onPath, onSand, onRock, underSea, steep, inPlot);
		Expect(onPath == 0 && onSand == 0 && onRock == 0, "no blade where the path, the sand or the rock is the ground's main layer");
		Expect(underSea == 0, "no blade under the sea");
		Expect(steep == 0, "no blade on a slope steeper than the grass's limit");
		Expect(inPlot == 0, "no blade inside the house's plot");
		// the stream's channel
		int inStream = 0;
		for (const GB::GrassBlade& b : field.GetBlades())
		{
			const glm::vec2 plan = WorldToPlan(b.PositionYaw.x, b.PositionYaw.z);
			for (size_t i = 1; i < is.Stream.size(); ++i)
			{
				const glm::vec2 a = is.Stream[i - 1], ab = is.Stream[i] - a;
				const float t = std::clamp(glm::dot(plan - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
				if (glm::length(plan - (a + ab * t)) < is.StreamWidth * 0.5f) { ++inStream; break; }
			}
		}
		Expect(inStream == 0, "no blade in the stream's channel");

		// deterministic: the same recipe twice, the same blades
		const GB::GrassField again(MakeIslandGrassParams(grassGround, q));
		bool same = again.GetBladeCount() == n;
		for (size_t i = 0; same && i < n; i += 997) same = again.GetBlades()[i].PositionYaw == field.GetBlades()[i].PositionYaw;
		Expect(same, "the grass is the same every time it grows");
	}

	// ---- the crisp meadow maps: the standard means, deterministic
	{
		using namespace GB::TerrainLayerTextures;
		const Maps a = Generate(64, LookSet::CrispMeadow), b = Generate(64, LookSet::CrispMeadow);
		Expect(a.Albedo.size() == static_cast<size_t>(kKinds) && a.Albedo[4].Pixels == b.Albedo[4].Pixels, "the crisp meadow maps are deterministic");
		for (int k : { 2, 4, 11 })
		{
			const glm::vec3 target = Looks(LookSet::CrispMeadow)[static_cast<size_t>(k)].MeanColor;
			const glm::vec3 want(ToLinear(target.r), ToLinear(target.g), ToLinear(target.b));
			const glm::vec3 got = a.MeanLinear[static_cast<size_t>(k)];
			Expect(glm::length(got - want) < 0.03f, std::string("the crisp ") + Looks(LookSet::CrispMeadow)[static_cast<size_t>(k)].Name + " keeps its mean colour");
			Expect(std::string(Looks(LookSet::CrispMeadow)[static_cast<size_t>(k)].Pattern).rfind("crisp_", 0) == 0 && Looks(LookSet::CrispMeadow)[static_cast<size_t>(k)].BrokenTiles,
				"the crisp set draws its meadow kinds with the blade strokes, their tiles broken");
			Expect(Looks(LookSet::Standard)[static_cast<size_t>(k)].MacroColor == Looks(LookSet::CrispMeadow)[static_cast<size_t>(k)].MacroColor,
				"the crisp set keeps the standard macro colour (the far ground does not change)");
		}
	}

	if (g_Failures == 0) std::printf("incremental_grass: ok\n");
	return g_Failures ? 1 : 0;
}
