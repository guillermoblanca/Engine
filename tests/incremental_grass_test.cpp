// La isla que se hace sola (branch `incremental`), 22-12: the ground and the 3D grass of the island, without a window.
//   - the ground's layers are a partition (they sum to 1) and the meadow is shared between straw (Dry) and green (Grass): both are there,
//     the straw the larger share (a mediterranean summer);
//   - the 3D grass (IslandGrass.h): no blade on a path, the sand, the rock, under the sea, in the stream's channel, on a slope steeper than
//     its limit, nor inside the footprint of a building of the layout (the house's plot in every phase, the bed and the furniture), nor
//     through a floor of its own on the ground (the shed's boards, which meet the house's east wall); blades on the meadow; each quality has more blades
//     than the one below and off has none; a quality round trip gives the same field (deterministic);
//   - the crisp meadow maps (TerrainLayerTextures::LookSet::CrispMeadow) keep the standard mean colours and are deterministic.
//
//     GBRenderTests incremental_grass [content dir]
#include "Elements.h"
#include "IncrementalData.h"
#include "IslandGrass.h"
#include "IslandShape.h"
#include "GB/Renderer/TerrainLayerTextures.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <set>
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
					if (p.Element == "house_f0" && std::abs(x - p.X - house->second.Floor.x) < 0.5f * house->second.Floor.z && std::abs(z - p.Z - house->second.Floor.y) < 0.5f * house->second.Floor.w) ++inPlot;
		}
		std::printf("  blades on a path %d, on sand %d, on rock %d, under the sea %d, too steep %d, in the house's plot %d\n", onPath, onSand, onRock, underSea, steep, inPlot);
		Expect(onPath == 0 && onSand == 0 && onRock == 0, "no blade where the path, the sand or the rock is the ground's main layer");
		Expect(underSea == 0, "no blade under the sea");
		Expect(steep == 0, "no blade on a slope steeper than the grass's limit");
		Expect(inPlot == 0, "no blade inside the house's plot");
		// the house's plot in every phase, the bed and the furniture, turned by their yaw and a hand wider; and every floor of its own on the
		// ground (the house's tiles are inside its plot; the shed's boards, the station's, the works' and the flume's), 0.2 m wider: no blade
		// through a floor (int_casa_taller.png, 22-12: a strip of meadow between the house's east wall and the shed's boards)
		{
			nlohmann::json elements, visuals;
			std::ifstream(dir + "/elements.json") >> elements;
			std::ifstream(dir + "/visuals_incremental.json") >> visuals;
			const nlohmann::json& models = visuals["visuals"]["models"];
			struct Rect { std::string What; glm::vec2 Centre, Frame, Half; float Yaw = 0.0f, Scale = 1.0f; };
			std::vector<Rect> rects;
			for (const Placement& p : placements)
			{
				const auto it = content.Elements.find(p.Element);
				if (it == content.Elements.end()) continue;
				const bool house = p.Element.rfind("house_f", 0) == 0 || p.Element.rfind("furn_", 0) == 0 || p.Element == "bed";
				if (house) rects.push_back({ p.Element + " plot", { p.X, p.Z }, glm::vec2(it->second.Floor), 0.5f * glm::vec2(it->second.Floor.z, it->second.Floor.w) + glm::vec2(0.2f), p.Yaw, p.Scale });
				if (!elements["elements"].contains(p.Element)) continue;
				for (const nlohmann::json& part : elements["elements"][p.Element]["parts"])
				{
					const std::string model = part.value("model", "");
					if (!models.contains(model)) continue;
					const glm::vec3 off = part.contains("pos") ? glm::vec3(part["pos"][0], part["pos"][1], part["pos"][2]) : glm::vec3(0.0f);
					for (const nlohmann::json& q : models[model].value("parts", nlohmann::json::array()))
					{
						const std::string name = q.value("name", "");
						if (name.rfind("Floor", 0) != 0 || q.value("shape", "") != "box" || !q.contains("pos") || !q.contains("size")) continue;
						const float top = off.y + static_cast<float>(q["pos"][1]) + 0.5f * static_cast<float>(q["size"][1]);
						if (top > 0.4f) continue;   // (a raised deck: the pier's over the sea)
						rects.push_back({ p.Element + " " + model + " " + name, { p.X, p.Z },
							{ off.x + static_cast<float>(q["pos"][0]), off.z + static_cast<float>(q["pos"][2]) },
							0.5f * glm::vec2(q["size"][0], q["size"][2]) + glm::vec2(0.2f), p.Yaw, p.Scale });
					}
				}
			}
			int floors = 0, through = 0;
			for (const Rect& r : rects)
			{
				floors += r.What.find("plot") == std::string::npos;
				const float yaw = glm::radians(r.Yaw);
				const glm::vec2 ax{ std::cos(yaw), -std::sin(yaw) }, az{ std::sin(yaw), std::cos(yaw) };
				int n = 0;
				for (const GB::GrassBlade& b : field.GetBlades())
				{
					const glm::vec2 d = glm::vec2(b.PositionYaw.x, b.PositionYaw.z) - r.Centre;
					if (glm::dot(d, d) > 400.0f) continue;
					const glm::vec2 local = glm::vec2(glm::dot(d, ax), glm::dot(d, az)) / r.Scale - r.Frame;
					if (std::abs(local.x) < r.Half.x && std::abs(local.y) < r.Half.y) ++n;
				}
				if (n > 0) std::printf("  %d blades in %s\n", n, r.What.c_str());
				through += n;
			}
			std::printf("  blades in the house's plots, the furniture and %d floors of their own: %d\n", floors, through);
			Expect(floors >= 4 && through == 0, "no blade in the house's plot in any phase, under the furniture or through a floor of its own");

			// the shed's boards meet the house's east wall (its collider's outer face): no strip of ground between them
			nlohmann::json colliders;
			std::ifstream(dir + "/colliders.json") >> colliders;
			float wallFace = -1e9f, shedWest = 1e9f;
			for (const nlohmann::json& c : colliders["elements"]["house_f2"])
				if (c.contains("box")) wallFace = std::max(wallFace, static_cast<float>(c["box"][0]) + 0.5f * static_cast<float>(c["box"][2]));
			for (const nlohmann::json& q : models["inc_house_annex"]["parts"])
				if (q.value("name", "") == "Floor") shedWest = static_cast<float>(q["pos"][0]) - 0.5f * static_cast<float>(q["size"][0]);
			std::printf("  the house's east wall at x %.2f, the shed's boards from x %.2f\n", wallFace, shedWest);
			Expect(shedWest <= wallFace + 0.01f, "the shed's floor reaches the house's east wall");
		}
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

	// ---- the dense lawn (ultra)
	{
		const GB::LawnField lawn(MakeIslandLawnParams(grassGround));
		const glm::vec2 corner = lawn.Params.Center - lawn.Params.Size * 0.5f;
		size_t grown = 0, wrong = 0, floating = 0;
		for (int j = 0; j < lawn.Side; ++j)
			for (int i = 0; i < lawn.Side; ++i)
			{
				const GB::LawnField::Cell& cell = lawn.Cells[static_cast<size_t>(j) * static_cast<size_t>(lawn.Side) + static_cast<size_t>(i)];
				if ((cell.Rest & 255u) == 0u) continue;
				const glm::vec2 at = corner + glm::vec2(i, j) * lawn.Params.GroundCell;
				++grown;
				if (grassGround->InFootprint(at.x, at.y) || terrain.SurfaceLayerWeight(GB::SurfaceLayerKind::Path, at.x, at.y) > 0.5f || terrain.GetHeight(at.x, at.y) < is.SeaLevel + 0.2f) ++wrong;
				if (std::abs(cell.Height - terrain.GetHeight(at.x, at.y)) > 1e-3f) ++floating;
			}
		std::printf("lawn: grows on %.0f m2, %zu blades at most in a square metre\n", static_cast<double>(static_cast<float>(grown) * lawn.Params.GroundCell * lawn.Params.GroundCell), static_cast<size_t>(lawn.Params.Density));
		Expect(grown > 40000, "the lawn covers the meadow");
		Expect(wrong == 0, "the lawn leaves out the floors, the paths and the sea");
		Expect(floating == 0, "the lawn stands on the ground");

		// what is drawn: each tile once, never with fewer blades than its nearest corner keeps, none past its reach
		GB::LawnField::Picked picked;
		const glm::vec3 eye(5.0f, terrain.GetHeight(5.0f, -47.0f) + 1.7f, -47.0f);
		lawn.Pick(eye, 1000.0f, {}, picked);
		std::set<std::pair<float, float>> seen;
		bool enough = true, near = true;
		for (uint32_t level = 0; level < GB::LawnField::kLevels; ++level)
			for (const glm::vec2& tile : picked.Tiles[level])
			{
				Expect(seen.insert({ tile.x, tile.y }).second, "a tile is drawn once");
				const glm::ivec2 which(glm::round((tile - corner) / GB::LawnField::kTile));
				const GB::LawnField::Tile& box = lawn.Boxes[static_cast<size_t>(which.y) * static_cast<size_t>(lawn.Tiles) + static_cast<size_t>(which.x)];
				const float distance = glm::length(glm::clamp(eye, glm::vec3(tile.x, box.Low, tile.y), glm::vec3(tile.x + GB::LawnField::kTile, box.High, tile.y + GB::LawnField::kTile)) - eye);
				near = near && distance <= lawn.Params.Reach + 1.0f;
				enough = enough && static_cast<float>(lawn.BladesOf(level)) + 1.0f >= lawn.Keep(distance) * lawn.Params.Density * GB::LawnField::kTile * GB::LawnField::kTile;
			}
		std::printf("lawn: %zu blades in %zu tiles all round the eye\n", picked.Blades, seen.size());
		Expect(near && enough && picked.Blades > 200000 && picked.Blades < 3000000, "the lawn thins out with the distance, and not more than its blades do");
		GB::LawnField::Picked few;
		lawn.Pick(eye, 10.0f, {}, few);
		Expect(few.Blades < picked.Blades && few.Blades > 0, "a shorter reach, fewer blades");
	}

	if (g_Failures == 0) std::printf("incremental_grass: ok\n");
	return g_Failures ? 1 : 0;
}
