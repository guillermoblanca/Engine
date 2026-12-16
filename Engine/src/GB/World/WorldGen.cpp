#include "WorldGen.h"
#include "GB/Log.h"
#include "GB/World/Plan/PlanChunks.h"
#include "GB/World/TreeLibrary.h"
#include "GB/World/Water/WaterPresets.h"
#include "GB/World/Graph/ITerrainTarget.h"
#include "GB/World/Graph/TerrainGraphIO.h"
#include "GB/World/Graph/TerrainGraphPresets.h"
#include "GB/World/Graph/Nodes/ScatterNode.h"
#include "GB/World/Graph/Nodes/SurfaceLayerNodes.h"
#include "GB/World/WorldGenInternal.h"
#include <algorithm>
#include <functional>
#include <cmath>
#include <cstdlib>
#include <glm/gtc/constants.hpp>

namespace GB
{
	namespace
	{
		using WorldGenDetail::Hash2;
		using WorldGenDetail::Noise2;
		using WorldGenDetail::Fbm2;

		// The ground's colour by place (Terrain::SetGroundTint): a desert's sand in hues from cream to rust and its reg darkened by the desert's
		// varnish; on a continent, each zone's own ground (the taiga's dark, cool green, the steppe's gold, the tundra's russet, the marsh's deep
		// green, the desert's sand and reg as a desert world's); in every world, grey granite for the rock and patches in the grass. Visual only:
		// nothing reads it but the macro map.
		// The seed of a world's stone provinces (rocks.json "geology"): the plan's on a map of a plan, so neighbouring maps agree.
		uint32_t GeologySeed(const WorldDesc& desc) { return (desc.NoiseSeed ? desc.NoiseSeed : desc.Seed) * 2654435761u + 91u; }

		// The rock layer of the ground in a stone province: the province's colour over the kit's own, softened (granite pinker, marble paler,
		// basalt and slate darker), so the bare rock round the rocks is of their stone. 1 outside the provinces.
		std::function<glm::vec3(float, float)> StoneTintOf(const WorldDesc& desc)
		{
			std::shared_ptr<const RockLibrary> rocks = ShippedRockLibrary();
			const std::string kit = desc.Type == WorldType::Desert ? "desert" : desc.Type == WorldType::Alpine ? "alpine" : "temperate";
			const auto* list = rocks->Geology.Of(kit);
			if (!list) return {};
			const uint32_t seed = GeologySeed(desc);
			const auto base = rocks->Recipes.find(list->front().first);
			if (base == rocks->Recipes.end()) return {};
			std::vector<glm::vec3> tints;
			for (const auto& [recipe, weight] : *list)
			{
				const auto r = rocks->Recipes.find(recipe);
				const glm::vec3 ratio = r == rocks->Recipes.end() ? glm::vec3(1.0f) : r->second.Color / glm::max(base->second.Color, glm::vec3(0.02f));
				tints.push_back(glm::clamp(glm::mix(glm::vec3(1.0f), ratio, 0.55f), glm::vec3(0.35f), glm::vec3(2.2f)));
			}
			return [rocks, kit, seed, tints](float x, float z)
			{
				const int e = rocks->Geology.Pick(kit, x, z, seed);
				return e > 0 && e < static_cast<int>(tints.size()) ? tints[static_cast<size_t>(e)] : glm::vec3(1.0f);
			};
		}

		Terrain::GroundTint GroundTintOf(const WorldDesc& desc, const GeneratedWorld& w)
		{
			const std::function<glm::vec3(float, float)> stoneTint = StoneTintOf(desc);
			const bool desertWorld = desc.Type == WorldType::Desert;
			const float summer = desc.Type == WorldType::Temperate ? 1.0f : 0.0f;   // (a temperate world's meadows: a warm summer green)
			const uint32_t seed = (desc.NoiseSeed ? desc.NoiseSeed : desc.Seed) * 131u + 17u;
			const glm::vec2 origin = desc.NoiseOrigin;   // (a map of a plan: its noises where it lies, with the plan's seed)
			return [desertWorld, summer, seed, origin, stoneTint, &w](float x, float z, SurfaceLayerKind kind) -> glm::vec3
			{
				const float nx = x + origin.x, nz = z + origin.y;
				const float hue = glm::smoothstep(0.32f, 0.68f, Fbm2(nx / 190.0f, nz / 190.0f, seed));   // (cream to rust, in sweeps of a few hundred metres)
				const float shade = 0.9f + 0.18f * Fbm2(nx / 55.0f, nz / 55.0f, seed + 7u);
				const glm::vec3 sand = glm::mix(glm::vec3(1.12f, 1.04f, 0.9f), glm::vec3(1.12f, 0.88f, 0.68f), hue) * shade;
				const glm::vec3 reg = glm::vec3(1.8f, 0.98f, 0.6f) * (0.85f + 0.3f * Fbm2(nx / 40.0f, nz / 40.0f, seed + 11u));
				const glm::vec3 sandstone(1.32f, 0.96f, 0.72f);
				const glm::vec3 granite(0.92f, 0.95f, 1.0f);
				float desert = desertWorld ? 1.0f : 0.0f;
				float taiga = 0.0f, steppe = 0.0f, tundra = 0.0f, wetland = 0.0f;
				if (!desertWorld && w.HasClimate())
				{
					const ClimateSample c = w.ClimateAt(x, z);
					desert = c.Of(ClimateZone::Desert); taiga = c.Of(ClimateZone::Taiga); steppe = c.Of(ClimateZone::Steppe);
					tundra = c.Of(ClimateZone::Tundra); wetland = c.Of(ClimateZone::Wetland);
				}
				const glm::vec3 one(1.0f);
				switch (kind)
				{
				case SurfaceLayerKind::Sand: return glm::mix(one, sand, desert);
				case SurfaceLayerKind::Gravel:
				case SurfaceLayerKind::Scree: return glm::mix(one, reg, desert) * (one + tundra * glm::vec3(0.06f, -0.02f, -0.08f));
				case SurfaceLayerKind::Rock:
				case SurfaceLayerKind::Cliff: return glm::mix(granite, sandstone, std::max(desert, 0.6f * steppe)) * (stoneTint ? stoneTint(nx, nz) : one);   // (grey granite, not the texture's brown, but in the dry country; and the stone of its province)
				case SurfaceLayerKind::Grass:
				case SurfaceLayerKind::GrassWet:
				case SurfaceLayerKind::Forest:
				{
					// (and in patches of tens of metres, lusher and paler, so no zone is one flat colour)
					const float patch = Fbm2(nx / 70.0f, nz / 70.0f, seed + 23u) - 0.5f;
					// (the savanna in patches: greener round the hollows, bleached straw and bare red earth on the rises)
					const float dryPatch = glm::smoothstep(0.3f, 0.7f, Fbm2(nx / 38.0f, nz / 38.0f, seed + 29u));
					const glm::vec3 savanna = glm::mix(glm::vec3(0.88f, 1.0f, 0.82f), glm::vec3(1.2f, 0.98f, 0.9f), dryPatch);
					return glm::mix(glm::vec3(1.0f), savanna, steppe) * glm::mix(glm::vec3(1.0f), glm::vec3(1.06f, 1.0f, 0.9f), summer) * glm::max(one + taiga * glm::vec3(-0.42f, -0.26f, -0.08f) + steppe * glm::vec3(0.75f, 0.32f, 0.1f) + tundra * glm::vec3(0.22f, 0.02f, -0.2f)
						+ wetland * glm::vec3(-0.35f, -0.08f, -0.2f) + desert * glm::vec3(0.6f, 0.3f, -0.35f), glm::vec3(0.3f)) * (one + patch * glm::vec3(0.3f, 0.16f, -0.12f));
				}
				case SurfaceLayerKind::Dry: return one + steppe * glm::vec3(0.25f, 0.05f, 0.25f) + tundra * glm::vec3(0.3f, -0.04f, -0.22f);   // (the tundra's turf russet and ochre)
				case SurfaceLayerKind::Mud:
				case SurfaceLayerKind::MudDry: return one + desert * glm::vec3(0.2f, 0.06f, -0.1f) + wetland * glm::vec3(-0.12f, -0.08f, -0.04f);
				default: return one;
				}
			};
		}

		constexpr float kBiomeCell = 1.0f;   // meters between the samples of the baked biome map (BiomeMap)

		// The salt of a placement hash mixed with the seed of the world (generator 2): without it, accepting or rejecting a tree at a place and
		// choosing its species came out the same in every seed (generator 1 keeps the bare salts).
		uint32_t SeedSalt(uint32_t seed, uint32_t salt)
		{
			uint32_t h = seed * 0x9E3779B1u ^ (salt + 0x7F4A7C15u);
			h ^= h >> 16; h *= 0x85EBCA6Bu;
			h ^= h >> 13; h *= 0xC2B2AE35u;
			return h ^ (h >> 16);
		}

		// A graph's placements ("trees", "rocks") on the ground: the height of each comes from the terrain (the species and the rock variant are
		// chosen below, as for the built-in scatter).
		std::vector<TreePlacement> PlacementsOf(const TgPlacements& placements, const Heightmap& ground)
		{
			std::vector<TreePlacement> spots;
			spots.reserve(placements.Items.size());
			for (const TgPlacement& p : placements.Items)
				spots.push_back({ std::max(p.Variant, 0), { p.Position.x, ground.GetHeight(p.Position.x, p.Position.y), p.Position.y }, p.Yaw, p.Scale });
			return spots;
		}

		// The material layers a graph published ("splat_dry", "splat_forest", "splat_rock", "splat_snow", "splat_grass", "splat_sand"), in that order
		// of painting: the canopy covers the dry meadow, rock both, snow the rock, grass and sand all of them. A field of another size than the
		// terrain is left out. The layers of TERRENO_V5 ("splat_cliff" ... "splat_path") follow them, in the order of SurfaceLayerKind: a graph
		// that publishes any of them publishes a partition (layer_normalize), which the terrain paints as one (Terrain.h).
		std::vector<SurfaceLayer> SurfaceLayersOf(const TgResult& result, const Heightmap& ground)
		{
			std::vector<SurfaceLayer> layers;
			const std::pair<const char*, SurfaceLayerKind> slots[] = { { "splat_dry", SurfaceLayerKind::Dry }, { "splat_forest", SurfaceLayerKind::Forest },
				{ "splat_rock", SurfaceLayerKind::Rock }, { "splat_snow", SurfaceLayerKind::Snow },
				{ "splat_grass", SurfaceLayerKind::Grass }, { "splat_sand", SurfaceLayerKind::Sand },
				{ "splat_cliff", SurfaceLayerKind::Cliff }, { "splat_scree", SurfaceLayerKind::Scree }, { "splat_gravel", SurfaceLayerKind::Gravel },
				{ "splat_mud", SurfaceLayerKind::Mud }, { "splat_mud_dry", SurfaceLayerKind::MudDry }, { "splat_grass_wet", SurfaceLayerKind::GrassWet },
				{ "splat_path", SurfaceLayerKind::Path } };
			for (const auto& [name, kind] : slots)
			{
				const auto it = result.Outputs.find(name);
				if (it == result.Outputs.end() || it->second.N != ground.GetResolution()) continue;
				layers.push_back({ kind, it->second.Values });
			}
			return layers;
		}

		// The tree_species node that feeds a graph's "trees" output (Nodes/SurfaceLayerNodes.h), or null: with one, the graph chose each tree's
		// species and the world keeps it.
		const TgNode* TreeSpeciesNodeOf(const TerrainGraph* graph)
		{
			if (!graph) return nullptr;
			for (const TgNode& out : graph->Nodes)
				if (out.Type == "output" && out.Source == "trees")
					for (const TgEdge& e : graph->Edges)
						if (e.To == out.Id)
							if (const TgNode* from = graph->FindNode(e.From); from && from->Type == "tree_species") return from;
			return nullptr;
		}

		// The recipe of a species a tree_species node names ("Broadleaf/<style>", "Conifer/<style>", "Bare", "Palm[/<style>]"), the k-th of its
		// variety: TreeParams' species and style, a height of its habit, a seed of its own. An unknown species is a broadleaf, with a warning.
		TreeParams TreeRecipeOf(const std::string& id, uint32_t seed, int k)
		{
			const size_t slash = id.find('/');
			const std::string species = id.substr(0, slash);
			TreeParams tp;
			tp.Seed = seed;
			tp.Style = slash == std::string::npos ? -1 : std::atoi(id.c_str() + slash + 1);
			if (species == "Conifer") tp.Species = TreeSpecies::Conifer;
			else if (species == "Palm") tp.Species = TreeSpecies::Palm;
			else if (species == "Bare") tp.Species = TreeSpecies::Bare;
			else if (species != "Broadleaf") GB_CORE_WARN("trees: the graph names the species '{}', which is not Broadleaf, Conifer, Bare or Palm; a broadleaf takes its place", id);
			const float vary = 1.0f + 0.12f * static_cast<float>(k);
			switch (tp.Species)
			{
			case TreeSpecies::Broadleaf: tp.Height = (tp.Style == 2 ? 12.0f : tp.Style == 1 ? 10.5f : 9.0f) * vary; if (k % 2 == 1) tp.LeafTint = { 1.08f, 1.0f, 0.82f }; break;
			case TreeSpecies::Conifer: tp.Height = (tp.Style == 1 ? 12.5f : tp.Style == 2 ? 11.0f : 13.5f) * vary; break;
			case TreeSpecies::Palm: tp.Height = 7.0f * vary; break;
			case TreeSpecies::Bare: tp.Height = 8.0f * vary; break;
			}
			return tp;
		}

		// What a world of generator 4 asks of its graph (TerrainGraphPresets.h): the WorldDesc's type, water, erosion, budgets and forest.
		WorldGraphOptions WorldGraphOptionsOf(const WorldDesc& desc)
		{
			WorldGraphOptions o;
			o.Kind = desc.Type == WorldType::Alpine ? WorldGraphOptions::Ground::Mountains : desc.Type == WorldType::Desert ? WorldGraphOptions::Ground::Dunes
				: IsSeaWorld(desc.Type) ? WorldGraphOptions::Ground::Island : WorldGraphOptions::Ground::Hills;
			o.Islands = desc.Type == WorldType::Archipelago ? 8 : 1;   // (as many as fit: the node places them)
			o.Climate = desc.Type == WorldType::Continent;
			o.MapSize = desc.Size;
			// (an island's lake is in its high ground, its river runs to the sea: TerrainGraphPresets.cpp)
			o.Lake = desc.Lake;
			o.River = desc.River;
			o.Erosion = desc.Erosion;
			const WaterGenParams water = DefaultWaterGen(desc.Type == WorldType::Alpine, true);
			o.LakeRadius = water.LakeRadius;
			o.LakeDepth = water.LakeDepth;
			o.LakeLevelAbove = water.LakeLevelAboveBasin;
			o.LakeIrregularity = water.LakeIrregularity;
			o.RiverWidth = water.RiverWidth;
			o.TreeCount = desc.TreeBudget * 3;
			o.RockCount = desc.RockBudget * 3;
			o.ForestMoisture = 0.8f - 0.5f * desc.ForestAmount;
			return o;
		}

		bool UsesInput(const TerrainGraph& graph)
		{
			return std::any_of(graph.Nodes.begin(), graph.Nodes.end(), [](const TgNode& n) { return n.Type == "height_input"; });
		}

		// The graph of a world (its own, or the one MakeWorldGraph makes for it) evaluated over the WorldDesc's footprint, with the built-in ground
		// as the "height" input when the graph reads one. `graph` is set to the graph that ran (`preset` holds generator 4's).
		bool EvaluateGraphOf(const WorldDesc& desc, TerrainGraph& preset, const TerrainGraph*& graph, TgResult& result, std::string& error)
		{
			graph = desc.TerrainGraphDefinition.get();
			if (!graph) { preset = MakeWorldGraph(WorldGraphOptionsOf(desc)); graph = &preset; }
			const bool desert = desc.Type == WorldType::Desert;
			const TerrainStyle style = desert ? TerrainStyle::Desert : desc.Type == WorldType::Alpine ? TerrainStyle::Snow : TerrainStyle::Meadow;

			TgContext context;
			context.Seed = desc.Seed;
			context.Resolution = desc.Resolution;
			context.Size = desc.Size;
			std::map<std::string, TgField> inputs;
			if (UsesInput(*graph))   // the built-in ground of the world's type, for a height_input node (the dunes, or the hills before any water)
			{
				HillParams hp;
				hp.Seed = desc.Seed;
				hp.Height = desc.Type == WorldType::Alpine ? 58.0f : 16.0f;
				hp.Scale = desc.Type == WorldType::Alpine ? 190.0f : 140.0f;
				hp.Flatten = desc.Type == WorldType::Alpine ? 0.05f : 0.25f;
				hp.SurfaceMaps = false;
				DuneParams dp;
				dp.Seed = desc.Seed;
				const auto base = desert ? Terrain::CreateDunes(dp, desc.Size, desc.Resolution, style) : Terrain::CreateHills(hp, desc.Size, desc.Resolution, style);
				const Heightmap& hm = base->GetHeightmap();
				TgField& f = inputs["height"];
				f.Resize(hm.GetResolution(), hm.GetSize(), (hm.GetMin() + hm.GetMax()) * 0.5f);
				for (uint32_t j = 0; j < f.N; ++j)
					for (uint32_t i = 0; i < f.N; ++i) f.At(i, j) = hm.At(i, j);
				context.Inputs = &inputs;
			}
			return EvaluateTerrainGraph(*graph, MakeDefaultTerrainNodeRegistry(), context, result, error, desc.GraphCache.get());
		}

		// The ground of a world built by a terrain graph: the WorldDesc's own graph, or (generator 4) the one MakeWorldGraph makes for it. Fills
		// w.TerrainPtr (the graph's height, its water as it carved it, its material layers), w.Hills (the recipe it was built with) and the snow line,
		// and leaves what else the graph published in `result`. False, with a warning, when the graph fails or publishes no usable height.
		bool GraphTerrain(const WorldDesc& desc, GeneratedWorld& w, TgResult& result)
		{
			TerrainGraph preset;
			const TerrainGraph* graph = nullptr;
			const bool desert = desc.Type == WorldType::Desert;
			const TerrainStyle style = desert ? TerrainStyle::Desert : desc.Type == WorldType::Alpine ? TerrainStyle::Snow : TerrainStyle::Meadow;
			std::string error;
			if (!EvaluateGraphOf(desc, preset, graph, result, error))
			{
				GB_CORE_WARN("terrain graph '{}' failed ({}); the world is built by generator 3", graph->Id, error);
				return false;
			}
			Heightmap ground(desc.Resolution, desc.Size);
			HeightmapTerrainTarget target(ground);
			if (!ApplyTerrainGraph(result, "height", target, error))
			{
				GB_CORE_WARN("terrain graph '{}' has no usable height ({}); the world is built by generator 3", graph->Id, error);
				return false;
			}

			HillParams recipe;   // only the refinement and the surface maps: the graph dug the water
			recipe.Seed = desc.Seed;
			recipe.DetailThreshold = desc.MeshDetail;
			recipe.SurfaceMaps = true;
			const auto water = result.WaterOutputs.find("water");
			w.TerrainPtr = water != result.WaterOutputs.end() ? Terrain::CreateFromHeightmap(ground, water->second, recipe, style)
				: Terrain::CreateFromHeightmap(ground, recipe, style);
			w.TerrainPtr->SetSurfaceLayers(SurfaceLayersOf(result, ground));
			if (desert)   // the wind of the default dunes (DuneParams): the ripples and the blowing sand follow it
			{
				const DuneParams dp;
				w.TerrainPtr->SetWind(glm::radians(dp.WindAngleDegrees), dp.Wavelength);
			}
			if (water != result.WaterOutputs.end() && water->second.HasLake())   // (the recipe as a record of the world's water)
			{
				const LakeBody& lake = water->second.Lake();
				recipe.LakeCenter = lake.Center; recipe.LakeRadius = lake.Radius; recipe.WaterLevel = lake.Level; recipe.LakeIrregularity = lake.Outline.Irregularity;
			}
			w.Hills = recipe;
			if (desc.Type == WorldType::Alpine)
				w.SnowLine = ground.GetMinHeight() + 0.68f * (ground.GetMaxHeight() - ground.GetMinHeight());
			return true;
		}

		// The ground of a world plan's site (WorldDesc::Ground): its heights and water as they are, and its biomes, groves and fertility as the
		// fields a graph would publish (the baked map and the placements below read them).
		void PlanTerrain(const WorldDesc& desc, GeneratedWorld& w)
		{
			const PlanLocalGround& g = *desc.Ground;
			const TerrainStyle style = desc.Type == WorldType::Desert ? TerrainStyle::Desert : desc.Type == WorldType::Alpine ? TerrainStyle::Snow : TerrainStyle::Meadow;
			HillParams recipe;
			recipe.Seed = desc.Seed;
			recipe.DetailThreshold = desc.MeshDetail;
			recipe.SurfaceMaps = true;
			w.TerrainPtr = Terrain::CreateFromHeightmap(g.Height, g.Water, recipe, style);
			if (g.Water.HasLake())
			{
				const LakeBody& lake = g.Water.Lake();
				recipe.LakeCenter = lake.Center; recipe.LakeRadius = lake.Radius; recipe.WaterLevel = lake.Level;
			}
			w.Hills = recipe;
			const uint32_t n = g.Height.GetResolution();
			auto field = [&](TgField& f) { f.Resize(n, g.Size, { 0.0f, 0.0f }); };
			field(w.BiomeField);
			field(w.MoistureField);
			field(w.FertilityField);
			// the climate zones, as a continent's graph publishes them: its trees, rocks, grass and air follow them (HasClimate)
			const bool zoned = g.Zones[0].size() == static_cast<size_t>(n) * n;
			if (zoned)
			{
				field(w.TemperatureField);
				field(w.VariantField);
				for (int z = 0; z < kClimateZoneCount; ++z)
				{
					field(w.ZoneFields[static_cast<size_t>(z)]);
					w.ZoneFields[static_cast<size_t>(z)].Values = g.Zones[static_cast<size_t>(z)];
				}
				w.TemperatureField.Values = g.Temperature;
				w.VariantField.Values = g.Variant;
			}
			// (the moisture moved so the generator's forest threshold, 0.8 - 0.5 x ForestAmount, falls where the plan's groves end)
			const float shift = (0.8f - 0.5f * desc.ForestAmount) - g.ForestThreshold;
			for (uint32_t j = 0; j < n; ++j)
				for (uint32_t i = 0; i < n; ++i)
				{
					const size_t k = g.Index(i, j);
					w.BiomeField.At(i, j) = static_cast<float>(g.LocalBiome[k]);
					w.MoistureField.At(i, j) = g.Moisture[k] + shift;
					w.FertilityField.At(i, j) = g.Fertility[k];
				}
			for (size_t k = 0; k < g.LocalBiome.size(); ++k)
				if (g.LocalBiome[k] == static_cast<uint8_t>(Biome::Snow)) w.SnowLine = std::min(w.SnowLine, g.Height.Data()[k]);

			// The material layers a graph would paint, from the local biomes: grass, forest floor, dry grass, damp grass, rock and cliff by the
			// slope, scree under them, mud and gravel under the water, sand and dried mud on the shore; softened over a few metres and normalised.
			const SurfaceLayerKind kinds[] = { SurfaceLayerKind::Grass, SurfaceLayerKind::Forest, SurfaceLayerKind::Dry, SurfaceLayerKind::GrassWet, SurfaceLayerKind::Rock,
				SurfaceLayerKind::Cliff, SurfaceLayerKind::Scree, SurfaceLayerKind::Mud, SurfaceLayerKind::Gravel, SurfaceLayerKind::Sand, SurfaceLayerKind::MudDry, SurfaceLayerKind::Snow };
			constexpr size_t L = sizeof kinds / sizeof kinds[0];
			const size_t count = static_cast<size_t>(n) * n;
			std::vector<std::vector<float>> layer(L, std::vector<float>(count, 0.0f));
			std::vector<float> path(g.Trodden.empty() ? 0 : count, 0.0f);   // the trodden earth (Path), only where a village marked some
			const Heightmap& hm = g.Height;
			const float sp = hm.GetSpacing();
			for (uint32_t j = 0; j < n; ++j)
				for (uint32_t i = 0; i < n; ++i)
				{
					const size_t k = g.Index(i, j);
					const uint32_t il = i > 0 ? i - 1 : i, ir = std::min(n - 1, i + 1), jl = j > 0 ? j - 1 : j, jr = std::min(n - 1, j + 1);
					const float gx = (hm.At(ir, j) - hm.At(il, j)) / (static_cast<float>(ir - il) * sp), gz = (hm.At(i, jr) - hm.At(i, jl)) / (static_cast<float>(jr - jl) * sp);
					const float deg = glm::degrees(std::atan(std::sqrt(gx * gx + gz * gz)));
					const float cliff = glm::smoothstep(42.0f, 55.0f, deg), rock = glm::smoothstep(24.0f, 38.0f, deg) * (1.0f - cliff), scree = glm::smoothstep(16.0f, 26.0f, deg) * (1.0f - rock - cliff);
					float soft = std::max(0.0f, 1.0f - cliff - rock - scree);
					float* v[L];
					for (size_t l = 0; l < L; ++l) v[l] = &layer[l][k];
					*v[4] += rock; *v[5] += cliff; *v[6] += scree;
					const float outcrop = g.Outcrop.empty() ? 0.0f : std::min(g.Outcrop[k], soft);   // (the tundra's ridges: bare rock, as the graph's outcrop)
					*v[4] += outcrop;
					soft -= outcrop;
					const float trod = g.Trodden.empty() ? 0.0f : std::clamp(g.Trodden[k], 0.0f, soft);   // (a village's yards and tracks)
					if (trod > 0.0f) { path[k] = trod; soft -= trod; }
					switch (static_cast<Biome>(g.LocalBiome[k]))
					{
					case Biome::Water: *v[7] += 0.6f * soft; *v[8] += 0.4f * soft; break;
					case Biome::Shore: *v[9] += (g.Sea ? 0.7f : 0.35f) * soft; *v[10] += (g.Sea ? 0.3f : 0.4f) * soft; *v[3] += (g.Sea ? 0.0f : 0.25f) * soft; break;
					case Biome::Dunes: *v[9] += soft; break;
					case Biome::Snow: *v[11] += soft; break;
					case Biome::Forest: *v[1] += 0.75f * soft; *v[0] += 0.25f * soft; break;
					default:
					{
						const float dry = g.Dryness[k], wet = std::max(g.Wetness[k], 0.0f);
						*v[2] += dry * soft;
						*v[3] += wet * (1.0f - dry) * soft;
						*v[0] += (1.0f - dry) * (1.0f - wet) * soft;
						break;
					}
					}
				}
			// two box passes of one sample (a soft ramp of some metres between materials), then each sample's weights summed to 1
			std::vector<float> tmp(count);
			if (!path.empty()) layer.push_back(std::move(path));
			for (auto& f : layer)
				for (int pass = 0; pass < 2; ++pass)
				{
					for (uint32_t j = 0; j < n; ++j)
						for (uint32_t i = 0; i < n; ++i)
							tmp[g.Index(i, j)] = (f[g.Index(i > 0 ? i - 1 : i, j)] + f[g.Index(i, j)] + f[g.Index(std::min(n - 1, i + 1), j)]) / 3.0f;
					for (uint32_t j = 0; j < n; ++j)
						for (uint32_t i = 0; i < n; ++i)
							f[g.Index(i, j)] = (tmp[g.Index(i, j > 0 ? j - 1 : j)] + tmp[g.Index(i, j)] + tmp[g.Index(i, std::min(n - 1, j + 1))]) / 3.0f;
				}
			for (size_t k = 0; k < count; ++k)
			{
				float sum = 0.0f;
				for (auto& f : layer) sum += f[k];
				if (sum <= 1e-6f) { layer[0][k] = 1.0f; continue; }
				for (auto& f : layer) f[k] /= sum;
			}
			std::vector<SurfaceLayer> layers;
			for (size_t l = 0; l < layer.size(); ++l) layers.push_back({ l < L ? kinds[l] : SurfaceLayerKind::Path, std::move(layer[l]) });
			w.TerrainPtr->SetSurfaceLayers(std::move(layers));
		}

		// The biome from what is measured at a point. `riverD` and `riverLevel` are the distance to the river axis and the water level at its
		// nearest point (1e9 and -1e9 without a river, or far from it).
		Biome Classify(const GeneratedWorld& w, float x, float z, float riverD, float riverLevel, float riverHalf)
		{
			const Terrain& t = *w.TerrainRef;
			const float h = t.GetHeight(x, z);
			if (t.HasLake() && h < t.GetWaterLevel() - 0.02f && glm::distance(glm::vec2(x, z), t.GetLakeCenter()) < t.GetLakeRadius() * 1.3f) return Biome::Water;
			const RiverData* river = t.GetRiver();
			if (river && riverD <= riverHalf * 1.2f && h < riverLevel) return Biome::Water;
			float nearWater = 1e9f;
			if (t.HasLake()) nearWater = std::min(nearWater, std::max(h - t.GetWaterLevel(), 0.0f) + (glm::distance(glm::vec2(x, z), t.GetLakeCenter()) > t.GetLakeRadius() * 1.8f ? 1e9f : 0.0f));
			if (river && riverD < riverHalf * 1.8f) nearWater = std::min(nearWater, std::max(h - riverLevel, 0.0f));
			if (nearWater < 0.7f) return Biome::Shore;
			if (h > w.SnowLine) return Biome::Snow;
			const glm::vec3 n = t.GetHeightmap().GetNormal(x, z);
			const float slopeDeg = glm::degrees(std::acos(glm::clamp(n.y, -1.0f, 1.0f)));
			const float rockStart = w.Desc.Type == WorldType::Alpine ? 26.0f : 33.0f;
			if (slopeDeg > rockStart) return Biome::Rock;
			const float m = w.MoistureAt(x, z);
			return m > 0.8f - 0.5f * w.Desc.ForestAmount ? Biome::Forest : Biome::Meadow;
		}

		// Exact Euclidean distance transform in one dimension (Felzenszwalb and Huttenlocher): `f` holds squared distances, replaced by
		// the lower envelope of the parabolas rooted at each sample.
		void DistanceTransform1D(std::vector<float>& f, int n, std::vector<float>& d, std::vector<int>& v, std::vector<float>& zs)
		{
			constexpr float kInf = 1e20f;   // no water on this line (yet): such samples root no parabola
			auto F = [&](int i) { return f[static_cast<size_t>(i)]; };
			int k = -1;
			for (int q = 0; q < n; ++q)
			{
				if (F(q) >= kInf) continue;
				if (k < 0) { k = 0; v[0] = q; zs[0] = -kInf; zs[1] = kInf; continue; }
				float s;
				for (;;)
				{
					const int p = v[static_cast<size_t>(k)];
					s = ((F(q) + static_cast<float>(q) * static_cast<float>(q)) - (F(p) + static_cast<float>(p) * static_cast<float>(p))) / (2.0f * static_cast<float>(q - p));
					if (s <= zs[static_cast<size_t>(k)]) { --k; continue; }   // zs[0] is -infinity: k never drops below 0
					break;
				}
				++k;
				v[static_cast<size_t>(k)] = q; zs[static_cast<size_t>(k)] = s; zs[static_cast<size_t>(k) + 1] = kInf;
			}
			if (k < 0) return;   // nothing finite: the line stays at infinity
			k = 0;
			for (int q = 0; q < n; ++q)
			{
				while (zs[static_cast<size_t>(k) + 1] < static_cast<float>(q)) ++k;
				const int p = v[static_cast<size_t>(k)];
				const float dq = static_cast<float>(q - p);
				d[static_cast<size_t>(q)] = dq * dq + F(p);
			}
			for (int q = 0; q < n; ++q) f[static_cast<size_t>(q)] = d[static_cast<size_t>(q)];
		}

		constexpr float kGrassBlend = 14.0f;   // metres over which the grass cover changes from one biome's to the next

		float BiomeGrass(Biome b)
		{
			switch (b)
			{
			case Biome::Meadow: return 1.0f;
			case Biome::Forest: return 0.55f;
			case Biome::Shore: return 0.25f;
			case Biome::Rock: return 0.12f;
			default: return 0.0f;
			}
		}

		// The biome a terrain graph's "biome" field holds at a point: its nearest sample (biome ids do not interpolate).
		Biome GraphBiome(const TgField& field, float x, float z)
		{
			const float maxIndex = static_cast<float>(field.N - 1);
			const glm::vec2 lo = field.Min();
			const uint32_t i = static_cast<uint32_t>(glm::clamp(std::floor((x - lo.x) / field.Spacing() + 0.5f), 0.0f, maxIndex));
			const uint32_t j = static_cast<uint32_t>(glm::clamp(std::floor((z - lo.y) / field.Spacing() + 0.5f), 0.0f, maxIndex));
			return static_cast<Biome>(std::clamp(static_cast<int>(std::lround(field.At(i, j))), 0, static_cast<int>(Biome::Dunes)));
		}

		// Bakes the biome of every sample and the distance from it to the water: measured (Classify), or read from a terrain graph's biome field.
		BiomeMap BakeBiomes(const GeneratedWorld& w)
		{
			BiomeMap m;
			const Heightmap& hm = w.TerrainRef->GetHeightmap();
			m.N = std::max(2, static_cast<int>(std::ceil(hm.GetSize() / kBiomeCell)) + 1);
			m.Cell = hm.GetSize() / static_cast<float>(m.N - 1);
			m.Min = hm.GetMin();
			const size_t count = static_cast<size_t>(m.N) * static_cast<size_t>(m.N);
			m.Biomes.assign(count, static_cast<uint8_t>(Biome::Dunes));
			m.WaterDistance.assign(count, 1e9f);
			const bool fromGraph = w.BiomeField.N > 1;
			if (w.Desc.Type == WorldType::Desert && !fromGraph) return m;

			// The river's distance and level, rasterized segment by segment around the river only: a sample takes the first segment that is strictly
			// nearest, like the loop over all the segments of Terrain, and a sample farther than `reach` from every segment does not need it.
			std::vector<float> riverD(count, 1e9f), riverLevel(count, -1e9f), riverHalf(count, 0.0f);   // (riverHalf: the half-width of the river at the nearest point)
			for (const RiverData* r : w.TerrainRef->Water().Rivers())   // (every river: a tributary is water as the main one is)
			{
				const float reach = r->HalfWidth * 1.8f + m.Cell;
				for (size_t k = 0; k + 1 < r->Points.size(); ++k)
				{
					const glm::vec2 a(r->Points[k].x, r->Points[k].z), b(r->Points[k + 1].x, r->Points[k + 1].z);
					const glm::vec2 lo = glm::min(a, b) - reach, hi = glm::max(a, b) + reach;
					const int i0 = std::max(0, static_cast<int>(std::floor((lo.x - m.Min.x) / m.Cell))), i1 = std::min(m.N - 1, static_cast<int>(std::ceil((hi.x - m.Min.x) / m.Cell)));
					const int j0 = std::max(0, static_cast<int>(std::floor((lo.y - m.Min.y) / m.Cell))), j1 = std::min(m.N - 1, static_cast<int>(std::ceil((hi.y - m.Min.y) / m.Cell)));
					for (int j = j0; j <= j1; ++j)
						for (int i = i0; i <= i1; ++i)
						{
							const glm::vec2 p = m.SamplePosition(i, j);
							const RiverSample s = ProbeRiverSegment(*r, k, p.x, p.y);   // (the same geometry as Terrain's river queries: GB/World/Water)
							const size_t o = static_cast<size_t>(j) * static_cast<size_t>(m.N) + static_cast<size_t>(i);
							if (s.Distance < riverD[o]) { riverD[o] = s.Distance; riverLevel[o] = s.Level; riverHalf[o] = s.HalfWidth; }
						}
				}
			}
			std::vector<float> f(count);
			for (int j = 0; j < m.N; ++j)
				for (int i = 0; i < m.N; ++i)
				{
					const size_t o = static_cast<size_t>(j) * static_cast<size_t>(m.N) + static_cast<size_t>(i);
					const glm::vec2 p = m.SamplePosition(i, j);
					const Biome b = fromGraph ? GraphBiome(w.BiomeField, p.x, p.y) : Classify(w, p.x, p.y, riverD[o], riverLevel[o], riverHalf[o]);
					m.Biomes[o] = static_cast<uint8_t>(b);
					f[o] = b == Biome::Water ? 0.0f : 1e20f;
				}

			// Squared distance in samples: columns, then rows.
			const int n = m.N;
			std::vector<float> line(static_cast<size_t>(n)), d(static_cast<size_t>(n)), zs(static_cast<size_t>(n) + 1);
			std::vector<int> v(static_cast<size_t>(n));
			for (int i = 0; i < n; ++i)
			{
				for (int j = 0; j < n; ++j) line[static_cast<size_t>(j)] = f[static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(i)];
				DistanceTransform1D(line, n, d, v, zs);
				for (int j = 0; j < n; ++j) f[static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(i)] = line[static_cast<size_t>(j)];
			}
			for (int j = 0; j < n; ++j)
			{
				for (int i = 0; i < n; ++i) line[static_cast<size_t>(i)] = f[static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(i)];
				DistanceTransform1D(line, n, d, v, zs);
				for (int i = 0; i < n; ++i)
				{
					const float sq = line[static_cast<size_t>(i)];
					m.WaterDistance[static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(i)] = sq >= 1e19f ? 1e9f : std::sqrt(sq) * m.Cell;
				}
			}
			// The grass cover: the density of each biome, blurred over kGrassBlend metres (two box passes = a soft ramp), so the grass thins out across the
			// border between a meadow and a forest, a shore or bare rock instead of stopping at a line.
			{
				m.Grass.resize(count);
				for (size_t o = 0; o < count; ++o) m.Grass[o] = BiomeGrass(static_cast<Biome>(m.Biomes[o]));
				const int r = std::max(1, static_cast<int>(std::lround(kGrassBlend * 0.5f / m.Cell)));
				std::vector<float> tmp(count);
				for (int pass = 0; pass < 2; ++pass)
				{
					for (int j = 0; j < n; ++j)   // along x
					{
						float sum = 0.0f;
						const size_t row = static_cast<size_t>(j) * static_cast<size_t>(n);
						for (int i = -r; i <= r; ++i) sum += m.Grass[row + static_cast<size_t>(std::clamp(i, 0, n - 1))];
						for (int i = 0; i < n; ++i)
						{
							tmp[row + static_cast<size_t>(i)] = sum / static_cast<float>(2 * r + 1);
							sum += m.Grass[row + static_cast<size_t>(std::clamp(i + r + 1, 0, n - 1))] - m.Grass[row + static_cast<size_t>(std::clamp(i - r, 0, n - 1))];
						}
					}
					for (int i = 0; i < n; ++i)   // along z
					{
						float sum = 0.0f;
						for (int j = -r; j <= r; ++j) sum += tmp[static_cast<size_t>(std::clamp(j, 0, n - 1)) * static_cast<size_t>(n) + static_cast<size_t>(i)];
						for (int j = 0; j < n; ++j)
						{
							m.Grass[static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(i)] = sum / static_cast<float>(2 * r + 1);
							sum += tmp[static_cast<size_t>(std::clamp(j + r + 1, 0, n - 1)) * static_cast<size_t>(n) + static_cast<size_t>(i)]
								- tmp[static_cast<size_t>(std::clamp(j - r, 0, n - 1)) * static_cast<size_t>(n) + static_cast<size_t>(i)];
						}
					}
				}
			}
			return m;
		}
	}

	// BiomeName moved to GB/World/Biome.cpp (the enum now lives in GB/World/Biome.h, included by WorldGen.h, so a terrain graph node can use it
	// without WorldGen.h's heavier includes); every existing `#include "GB/World/WorldGen.h"` still gets GB::BiomeName unchanged.

	size_t BiomeMap::Nearest(float x, float z) const
	{
		const int i = std::clamp(static_cast<int>(std::floor((x - Min.x) / Cell + 0.5f)), 0, N - 1);
		const int j = std::clamp(static_cast<int>(std::floor((z - Min.y) / Cell + 0.5f)), 0, N - 1);
		return static_cast<size_t>(j) * static_cast<size_t>(N) + static_cast<size_t>(i);
	}

	float BiomeMap::WaterDistanceAt(float x, float z) const
	{
		if (Empty()) return 1e9f;
		const float maxIndex = static_cast<float>(N - 1);
		const float fx = glm::clamp((x - Min.x) / Cell, 0.0f, maxIndex), fz = glm::clamp((z - Min.y) / Cell, 0.0f, maxIndex);
		const int i0 = std::min(static_cast<int>(fx), N - 2), j0 = std::min(static_cast<int>(fz), N - 2);
		const float tx = fx - static_cast<float>(i0), tz = fz - static_cast<float>(j0);
		auto D = [&](int i, int j) { return WaterDistance[static_cast<size_t>(j) * static_cast<size_t>(N) + static_cast<size_t>(i)]; };
		return glm::mix(glm::mix(D(i0, j0), D(i0 + 1, j0), tx), glm::mix(D(i0, j0 + 1), D(i0 + 1, j0 + 1), tx), tz);
	}

	float GeneratedWorld::MoistureAt(float x, float z) const { return MoistureField.N > 1 ? MoistureField.Sample(x, z) : Fbm2(x / 60.0f, z / 60.0f, Desc.Seed * 7u + 3u); }

	HabitatProbe GeneratedWorld::Probe() const
	{
		return [this](float x, float z, HabitatSample& out)
		{
			out.Cover = BiomeAt(x, z);
			out.Climate = ClimateAt(x, z);
			out.Water = WaterDistanceAt(x, z);
			return true;
		};
	}

	ClimateSample GeneratedWorld::ClimateAt(float x, float z) const
	{
		ClimateSample s;
		if (TemperatureField.N > 1) s.Temperature = TemperatureField.Sample(x, z);
		if (VariantField.N > 1) s.Variant = std::clamp(VariantField.Sample(x, z), 0.0f, 1.0f);
		if (HasClimate())
		{
			float sum = 0.0f;
			for (size_t k = 0; k < s.Weights.size(); ++k) sum += s.Weights[k] = std::max(ZoneFields[k].Sample(x, z), 0.0f);
			if (sum > 1e-6f) for (float& wgt : s.Weights) wgt /= sum;
			else s.Weights = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
		}
		return s;
	}

	float GeneratedWorld::FertilityAt(float x, float z) const
	{
		if (FertilityField.N > 1) return std::clamp(FertilityField.Sample(x, z), 0.0f, 1.0f);
		// a world whose graph published none (generators 1-3, an old graph): from the biome, the moisture and the water's silt
		float f = 0.0f;
		switch (BiomeAt(x, z))
		{
		case Biome::Water: return 0.0f;
		case Biome::Shore: f = 0.55f; break;
		case Biome::Meadow: f = 0.5f; break;
		case Biome::Forest: f = 0.6f; break;
		case Biome::Rock: f = 0.15f; break;
		case Biome::Snow: f = 0.05f; break;
		case Biome::Dunes: f = 0.1f; break;
		}
		if (Desc.Type != WorldType::Desert) f += 0.3f * (MoistureAt(x, z) - 0.5f) + 0.25f * (1.0f - std::clamp(WaterDistanceAt(x, z) / 30.0f, 0.0f, 1.0f));
		return std::clamp(f, 0.0f, 1.0f);
	}

	Biome GeneratedWorld::ComputeBiome(float x, float z) const
	{
		if (BiomeField.N > 1) return GraphBiome(BiomeField, x, z);
		if (Desc.Type == WorldType::Desert) return Biome::Dunes;
		float riverD = 1e9f, riverLevel = -1e9f, riverHalf = 0.0f;
		if (TerrainRef->GetRiver())
		{
			const RiverSample s = TerrainRef->Water().NearestRiver(x, z);
			riverD = s.Distance;
			riverLevel = s.Level;
			riverHalf = s.HalfWidth;
		}
		return Classify(*this, x, z, riverD, riverLevel, riverHalf);
	}

	Biome GeneratedWorld::BiomeAt(float x, float z) const
	{
		return Maps.Empty() ? ComputeBiome(x, z) : static_cast<Biome>(Maps.Biomes[Maps.Nearest(x, z)]);
	}

	float GeneratedWorld::WaterDistanceAt(float x, float z) const { return Maps.WaterDistanceAt(x, z); }

	float BiomeMap::GrassAt(float x, float z) const
	{
		const float maxIndex = static_cast<float>(N - 1);
		const float fx = glm::clamp((x - Min.x) / Cell, 0.0f, maxIndex), fz = glm::clamp((z - Min.y) / Cell, 0.0f, maxIndex);
		const int i0 = std::min(static_cast<int>(fx), N - 2), j0 = std::min(static_cast<int>(fz), N - 2);
		const float tx = fx - static_cast<float>(i0), tz = fz - static_cast<float>(j0);
		auto G = [&](int i, int j) { return Grass[static_cast<size_t>(j) * static_cast<size_t>(N) + static_cast<size_t>(i)]; };
		return glm::mix(glm::mix(G(i0, j0), G(i0 + 1, j0), tx), glm::mix(G(i0, j0 + 1), G(i0 + 1, j0 + 1), tx), tz);
	}

	namespace
	{
		// 0..1: how much grass the lakes a terrain graph filled (WaterField::MoreLakes, lake_fill) leave at (x, z). None under one, nor on its wet
		// rim -- a point within one grid sample of its water and less than 0.2 m above its level --, full from 0.5 m above. The biome of a graph
		// may not know these lakes (a frozen biome_classify sees only the main lake: TERRENO_V5 §12.5), so the grass asks the water itself.
		float MoreLakesLeaveGrass(const Terrain& t, float x, float z)
		{
			const WaterField& water = t.Water();
			const float sp = t.GetHeightmap().GetSpacing();
			const LakeBody* lake = water.MoreLakeAt(x, z);
			for (int k = 0; k < 8 && !lake; ++k)
			{
				static constexpr int kDi[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, kDj[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
				lake = water.MoreLakeAt(x + static_cast<float>(kDi[k]) * sp, z + static_cast<float>(kDj[k]) * sp);
			}
			if (!lake) return 1.0f;
			return std::clamp((t.GetHeight(x, z) - lake->Level - 0.2f) / 0.3f, 0.0f, 1.0f);
		}
	}

	float GeneratedWorld::GrassDensityAt(float x, float z) const
	{
		// the baked cover is a soft blend of the biomes around the point (water stays bare: the blend of water and meadow fades out toward the bank)
		const Biome biome = BiomeAt(x, z);
		float grass = !Maps.Empty() && !Maps.Grass.empty() && biome != Biome::Water ? Maps.GrassAt(x, z) : BiomeGrass(biome);
		// the soil: a rich meadow is a thick sward, a poor one thin tufts; on sand only the few richer hollows hold a dry tuft or two
		const float fertility = FertilityAt(x, z);
		if (biome == Biome::Dunes) grass = 0.35f * glm::smoothstep(0.14f, 0.3f, fertility);
		else grass *= 0.15f + 0.85f * glm::smoothstep(0.08f, 0.5f, fertility);
		if (TerrainRef && !TerrainRef->Water().MoreLakes().empty()) grass *= MoreLakesLeaveGrass(*TerrainRef, x, z);
		float reeds = 0.0f;   // (a marsh's bank: a thick fringe of reeds down to the water, in the mud too)
		if (HasClimate())   // a continent: the desert is bare but by the water (an oasis), the tundra thin
		{
			const ClimateSample c = ClimateAt(x, z);
			const float oasis = 1.0f - glm::smoothstep(4.0f, 22.0f, WaterDistanceAt(x, z));
			grass *= 1.0f - c.Of(ClimateZone::Desert) * 0.92f * (1.0f - oasis) - 0.35f * c.Of(ClimateZone::Tundra);
			if (biome != Biome::Water)
			{
				reeds = glm::smoothstep(0.1f, 0.4f, c.Of(ClimateZone::Wetland)) * (1.0f - glm::smoothstep(1.0f, 6.0f, WaterDistanceAt(x, z)));
				if (TerrainRef && !TerrainRef->Water().MoreLakes().empty()) reeds *= MoreLakesLeaveGrass(*TerrainRef, x, z);
				grass = std::max(grass, 0.9f * reeds);
			}
		}
		if (!TerrainRef || !TerrainRef->SurfaceLayersArePartition()) return grass;
		// a world painted with material layers (GRAFO_TERRENO §13) keeps no grass on bare ground: none where the path, gravel, mud, cliff
		// and scree (dried mud counts half) cover half the sample, and it thins toward that
		const Terrain& t = *TerrainRef;
		const float bare = t.SurfaceLayerWeight(SurfaceLayerKind::Path, x, z) + t.SurfaceLayerWeight(SurfaceLayerKind::Gravel, x, z)
			+ t.SurfaceLayerWeight(SurfaceLayerKind::Mud, x, z) + t.SurfaceLayerWeight(SurfaceLayerKind::Cliff, x, z)
			+ t.SurfaceLayerWeight(SurfaceLayerKind::Scree, x, z) + 0.5f * t.SurfaceLayerWeight(SurfaceLayerKind::MudDry, x, z);
		// sand (a beach, a dune): only a tuft of dune grass here and there, in clumps
		const float sandy = t.SurfaceLayerWeight(SurfaceLayerKind::Sand, x, z);
		const float dune = sandy > 0.0f ? sandy * (1.0f - 0.12f * glm::smoothstep(0.55f, 0.8f, Fbm2(x / 9.0f, z / 9.0f, Desc.Seed * 13u + 71u))) : 0.0f;
		return grass * std::clamp(1.0f - 2.0f * bare * (1.0f - reeds) - 1.6f * dune, 0.0f, 1.0f);
	}

	std::vector<float> GeneratedWorld::BiomeShares(int samples) const
	{
		std::vector<float> shares(7, 0.0f);
		const Heightmap& hm = TerrainRef->GetHeightmap();
		for (int j = 0; j < samples; ++j)
			for (int i = 0; i < samples; ++i)
			{
				const float x = hm.GetMin().x + (static_cast<float>(i) + 0.5f) / static_cast<float>(samples) * hm.GetSize();
				const float z = hm.GetMin().y + (static_cast<float>(j) + 0.5f) / static_cast<float>(samples) * hm.GetSize();
				shares[static_cast<size_t>(BiomeAt(x, z))] += 1.0f / static_cast<float>(samples * samples);
			}
		return shares;
	}

	GeneratedWorld WorldGenerator::Generate(const WorldDesc& desc)
	{
		GeneratedWorld w = GenerateData(desc);
		PrepareRenderData(w);
		return w;
	}

	std::string WorldGraphJson(const WorldDesc& desc)
	{
		return desc.TerrainGraphDefinition ? TerrainGraphToJsonCompact(*desc.TerrainGraphDefinition) : std::string();
	}

	std::string SetWorldGraphJson(WorldDesc& desc, const std::string& json)
	{
		if (json.empty()) { desc.TerrainGraphDefinition.reset(); return {}; }
		TerrainGraph graph;
		if (std::string e = TerrainGraphFromJson(json, graph); !e.empty()) return "the world's terrain graph does not read: " + e;
		const std::vector<TgIssue> issues = ValidateTerrainGraph(graph, MakeDefaultTerrainNodeRegistry());
		if (HasTgErrors(issues)) return "the world's terrain graph '" + graph.Id + "' has errors: " + TgIssuesText(issues);
		desc.TerrainGraphDefinition = std::make_shared<const TerrainGraph>(std::move(graph));
		return {};
	}

	TerrainGraph WorldGraphFor(const WorldDesc& desc) { return MakeWorldGraph(WorldGraphOptionsOf(desc)); }

	bool EvaluateWorldGraph(const WorldDesc& desc, TgResult& result, std::string& error)
	{
		TerrainGraph preset;
		const TerrainGraph* graph = nullptr;
		return EvaluateGraphOf(desc, preset, graph, result, error);
	}

	void WorldGenerator::PrepareRenderData(GeneratedWorld& world)
	{
		if (world.TerrainPtr) world.TerrainPtr->PrepareRenderData();
	}

	GeneratedWorld WorldGenerator::GenerateData(const WorldDesc& desc)
	{
		if (desc.Tiles > 1)
		{
			// H16: several tiles are one bigger map of the same generator (seamless because it is one heightmap). The world keeps the desc it was
			// asked for (per-tile Size, the Tiles), so a save writes it back as it came.
			const int t = std::min(desc.Tiles, 4);
			WorldDesc big = desc;
			big.Tiles = 1;
			big.Size = desc.Size * static_cast<float>(t);
			big.Resolution = (desc.Resolution - 1u) * static_cast<uint32_t>(t) + 1u;
			big.TreeBudget = desc.TreeBudget * t * t;
			big.RockBudget = desc.RockBudget * t * t;
			GeneratedWorld w = GenerateData(big);
			w.Desc = desc;
			w.Desc.Tiles = t;
			w.Desc.GraphCache.reset();
			return w;
		}
		GeneratedWorld w;
		w.Desc = desc;
		// T84: the world does not keep the memo it was evaluated with (it never changes the world, and it holds hundreds of MB): its owner, the
		// editor's Terrain Graph panel, decides how long it lives.
		w.Desc.GraphCache.reset();
		const bool desert = desc.Type == WorldType::Desert;
		// Generator 1 is kept exactly as it was (a saved world rebuilds its baseline from the seed): fixed salts, and the trees and rocks placed
		// with the biome measured at each point. Generator 2 mixes the seed into the salts and bakes the biome map before placing anything.
		const bool v1 = desc.GeneratorVersion <= kWorldGeneratorV1;
		auto salt = [&](uint32_t s) { return v1 ? s : SeedSalt(desc.Seed, s); };
		TgResult graph;   // what the world's terrain graph published (WorldDesc::TerrainGraphDefinition), when it has one and it ran

		// Generator 4 (and any world given a graph of its own) is a terrain graph; generators 1-3 keep their code (WorldGenLegacy.cpp). A graph that
		// fails leaves a warning and the world of generator 3.
		if (desc.Ground)
			PlanTerrain(desc, w);
		else if (!(desc.TerrainGraphDefinition || desc.GeneratorVersion >= kWorldGeneratorV4) || !GraphTerrain(desc, w, graph))
		{
			graph = TgResult();
			WorldGenDetail::LegacyTerrain(desc, w);
		}

		w.TerrainRef = w.TerrainPtr.get();
		// a graph's biome and moisture replace the measured ones (the baked map, the grass and the placements below read them)
		if (const auto it = graph.Outputs.find("biome"); it != graph.Outputs.end()) w.BiomeField = it->second;
		if (const auto it = graph.Outputs.find("moisture"); it != graph.Outputs.end()) w.MoistureField = it->second;
		if (const auto it = graph.Outputs.find("fertility"); it != graph.Outputs.end()) w.FertilityField = it->second;
		if (const auto it = graph.Outputs.find("temperature"); it != graph.Outputs.end()) w.TemperatureField = it->second;
		if (const auto it = graph.Outputs.find("zone_variant"); it != graph.Outputs.end()) w.VariantField = it->second;
		for (int z = 0; z < kClimateZoneCount; ++z)
			if (const auto it = graph.Outputs.find(std::string("zone_") + ClimateZoneName(static_cast<ClimateZone>(z))); it != graph.Outputs.end())
				w.ZoneFields[static_cast<size_t>(z)] = it->second;
		if (!std::all_of(w.ZoneFields.begin(), w.ZoneFields.end(), [](const TgField& f) { return f.N > 1; }))   // (all of them or none)
			w.ZoneFields = {};
		// what the graph published for settling (Settle.h): read as they are, nothing above depends on them
		if (const auto it = graph.PathOutputs.find("settlements"); it != graph.PathOutputs.end()) DecodeSites(it->second, w.Settlements);
		if (const auto it = graph.PathOutputs.find("trails"), info = graph.PathOutputs.find("trail_info"); it != graph.PathOutputs.end() && info != graph.PathOutputs.end())
			DecodeTrails(it->second, info->second, w.Trails);
		if (const auto it = graph.PathOutputs.find("fords"); it != graph.PathOutputs.end()) DecodeFords(it->second, w.Fords);
		if (const auto it = graph.Outputs.find("path"); it != graph.Outputs.end()) w.PathField = it->second;
		Terrain& terrain = *w.TerrainPtr;
		if (!graph.Outputs.empty() || desc.Ground) terrain.SetGroundTint(GroundTintOf(desc, w));
		terrain.SetNoiseOrigin(desc.NoiseOrigin);   // (a map of a plan: its surface maps' noises where it lies)   // (a graph's world: generators 1-3 keep their look)
		if (!v1) w.Maps = BakeBiomes(w);   // generator 2 places everything below on the baked map

		// Spawn: the flattest dry point near the middle.
		{
			float best = 1e9f;
			for (int k = 0; k < 200; ++k)
			{
				const float x = (Hash2(static_cast<float>(k), 1.0f, desc.Seed) - 0.5f) * desc.Size * 0.4f, z = (Hash2(static_cast<float>(k), 2.0f, desc.Seed) - 0.5f) * desc.Size * 0.4f;
				const glm::vec3 n = terrain.GetHeightmap().GetNormal(x, z);
				const float wet = w.BiomeAt(x, z) == Biome::Water ? 10.0f : 0.0f;
				const float score = (1.0f - n.y) * 10.0f + wet;
				if (score < best) { best = score; w.Spawn = { x, z }; }
			}
		}

		// ---- trees: species recipes and placement by biome. The recipes are data (assets/data/trees.json, GB/World/TreeLibrary.h): the kits of the
		// world's type in order (desert; common, then temperate, sea or continent), each recipe a species at a height and a seed. The placements
		// below pick them by index, as they did when they were code.
		{
			const std::shared_ptr<const TreeLibrary> treeLibrary = ShippedTreeLibrary();
			auto addKit = [&](const char* name)
			{
				const TreeLibrary* library = treeLibrary.get();
				const std::vector<TreeVariantDef>* kit = library->Kit(name);
				if (!kit || kit->size() != TreeKitSize(name))
				{
					GB_CORE_WARN("trees: {} has no '{}' kit of {} recipes; the built-in one is used", library->Source, name, TreeKitSize(name));
					library = &BuiltinTreeLibrary();
					kit = library->Kit(name);
				}
				for (const TreeVariantDef& v : *kit) { w.TreeRecipes.push_back(v.Params); w.TreeSpeciesIds.push_back(v.Species); }
			};
			if (desert) addKit("desert");
			else
			{
				addKit("common");                                          // 0-2 broadleaf, 3-5 conifers, 6 dead tree
				if (desc.Type == WorldType::Temperate) addKit("temperate");   // 7-9 two birches and an ovate broadleaf (a third of the temperate wood)
				if (IsSeaWorld(desc.Type)) addKit("sea");                     // 7-9 coconut palms, for the coast
				if (desc.Type == WorldType::Continent) addKit("continent");   // each zone's trees (kContinentTrees): 7-9 acacias, 10-11 birches, 12-13 spruces,
				                                                             // 14-15 pines, 16-17 dwarf conifers, 18-19 swamp trees, 20-22 date palms
			}
		}
		// a graph whose trees come from tree_species chose their species: the recipes are its palette, Variety of each (Variant indexes them)
		const TgNode* speciesNode = graph.PlacementOutputs.count("trees") ? TreeSpeciesNodeOf(desc.TerrainGraphDefinition.get()) : nullptr;
		if (speciesNode)
		{
			const std::vector<std::string> palette = TreeSpeciesPalette(*speciesNode);
			const int variety = TreeSpeciesVariety(*speciesNode);
			w.TreeRecipes.clear();
			w.TreeSpeciesIds.clear();
			for (size_t kind = 0; kind < palette.size(); ++kind)
				for (int k = 0; k < variety; ++k)
				{
					w.TreeRecipes.push_back(TreeRecipeOf(palette[kind], static_cast<uint32_t>(kind * 8 + static_cast<size_t>(k) + 1), k));
					w.TreeSpeciesIds.push_back(palette[kind]);   // (the graph's name: "Broadleaf/2"...)
				}
			if (w.TreeRecipes.empty()) speciesNode = nullptr;
		}
		{
			const float minH = terrain.GetHeightmap().GetMinHeight(), maxH = terrain.GetHeightmap().GetMaxHeight();
			const GeneratedWorld* self = &w;
			const uint32_t palmSalt = salt(5u), loneSalt = salt(9u), rockTreeSalt = salt(11u);
			auto density = [self, desert, palmSalt, loneSalt, rockTreeSalt](float x, float z)
			{
				if (desert) return Hash2(x, z, palmSalt) < 0.04f ? 1.0f : 0.0f;   // sparse palms (the scatter's spacing does the rest)
				switch (self->BiomeAt(x, z))
				{
				case Biome::Forest: return 1.0f;
				case Biome::Meadow: return Hash2(x, z, loneSalt) < 0.06f ? 1.0f : 0.0f;   // lone trees
				case Biome::Rock: return Hash2(x, z, rockTreeSalt) < 0.12f ? 1.0f : 0.0f;
				default: return 0.0f;
				}
			};
			const uint32_t acceptSalt = salt(31u);
			const auto graphTrees = graph.PlacementOutputs.find("trees");
			auto spots = graphTrees != graph.PlacementOutputs.end() ? PlacementsOf(graphTrees->second, terrain.GetHeightmap()) :
				ScatterTrees(terrain.GetHeightmap(), desc.TreeBudget * 3, static_cast<int>(w.TreeRecipes.size()), desert ? 18.0f : 4.2f, desc.Seed + 11, -1e9f, w.SnowLine, 38.0f,
				[&](float x, float z) { return Hash2(x, z, acceptSalt) < density(x, z) && (!terrain.GetRiver() || terrain.DistanceToRiver(x, z) > terrain.GetRiver()->HalfWidth * 2.2f); });
			if (graphTrees != graph.PlacementOutputs.end())   // (a density read between its samples may let one through: a tree never stands in the water or on a shore)
				spots.erase(std::remove_if(spots.begin(), spots.end(), [&](const TreePlacement& p) { const Biome b = w.BiomeAt(p.Position.x, p.Position.z); return b == Biome::Water || b == Biome::Shore; }), spots.end());
			if (static_cast<int>(spots.size()) > desc.TreeBudget) spots.resize(static_cast<size_t>(desc.TreeBudget));
			const uint32_t palmVariantSalt = salt(3u), speciesSalt = salt(13u), coniferSalt = salt(17u), broadleafSalt = salt(19u), zoneSalt = salt(23u), zoneTreeSalt = salt(29u);
			const bool zoned = desc.Type == WorldType::Continent && w.TreeRecipes.size() >= 23;
			const bool temperateBirches = desc.Type == WorldType::Temperate && w.TreeRecipes.size() >= 10;
			for (TreePlacement& pl : spots)
			{
				if (speciesNode) { pl.Variant = std::clamp(pl.Variant, 0, static_cast<int>(w.TreeRecipes.size()) - 1); w.Trees.push_back(pl); continue; }
				if (desert) { pl.Variant = static_cast<int>(Hash2(pl.Position.x, pl.Position.z, palmVariantSalt) * 2.99f); w.Trees.push_back(pl); continue; }
				if (zoned)   // a continent: each tree belongs to one zone, drawn by the zones' weights where it stands (the bands between them mix)
				{
					const ClimateSample climate = w.ClimateAt(pl.Position.x, pl.Position.z);
					const float pick = Hash2(pl.Position.x, pl.Position.z, zoneSalt), r = Hash2(pl.Position.x, pl.Position.z, zoneTreeSalt);
					const float r2 = Hash2(pl.Position.x, pl.Position.z, coniferSalt);
					const float v = climate.Variant;
					auto two = [&](int first) { return first + (r2 < 0.5f ? 0 : 1); };
					float acc = 0.0f;
					ClimateZone zone = ClimateZone::Temperate;
					for (int k = 0; k < kClimateZoneCount; ++k)
						if (pick < (acc += climate.Weights[static_cast<size_t>(k)])) { zone = static_cast<ClimateZone>(k); break; }
					bool placed = true;
					switch (zone)
					{
					case ClimateZone::Taiga:   // a dark spruce forest, pines on the drier side (the variant), a birch in ten
						if (r < 0.1f) pl.Variant = two(10);
						else pl.Variant = r < (v < 0.5f ? 0.2f : 0.45f) ? two(14) : two(12);
						break;
					case ClimateZone::Steppe:   // a savanna of thorn trees, or open grassland with few
						if (r < (v < 0.5f ? 0.1f : 0.7f)) { placed = false; break; }
						pl.Variant = 7 + static_cast<int>(r2 * 2.99f);
						break;
					case ClimateZone::Desert:   // a dead tree here and there; the palms are the oases'
						if (r < 0.85f) { placed = false; break; }
						pl.Variant = 6;
						break;
					case ClimateZone::Tundra:   // dwarf conifers, a dead one
						pl.Variant = r < 0.15f ? 6 : two(16);
						break;
					case ClimateZone::Wetland:   // the swamp wood's big mossy trees, a birch now and then
						pl.Variant = r < 0.12f ? two(10) : two(18);
						break;
					default:   // temperate: an oak and beech wood, a birch grove, or both (the variant); pines on the heights below
						if (v > 0.62f && r < 0.55f) { pl.Variant = r < 0.4f ? two(10) : 2; break; }
						placed = false;
						break;
					}
					if (placed) { w.Trees.push_back(pl); continue; }
					if (zone != ClimateZone::Temperate) continue;
				}
				// (an island's heights are measured from the sea's level, not from the sea floor)
				const float low = IsSeaWorld(desc.Type) ? std::max(minH, 0.0f) : minH;
				const float alt = glm::clamp((pl.Position.y - low) / std::max(maxH - low, 1.0f), 0.0f, 1.0f);
				const float r = Hash2(pl.Position.x, pl.Position.z, speciesSalt);
				// conifers high up (and on a mountain); on an island the lowland is broadleaf, more so where the soil is rich
				const float conifer = IsSeaWorld(desc.Type) ? glm::clamp(-0.25f + 1.9f * alt - 0.4f * (w.FertilityAt(pl.Position.x, pl.Position.z) - 0.5f), 0.0f, 0.9f)
					: zoned ? glm::clamp(0.05f + 0.45f * alt, 0.0f, 0.5f)   // (a continent's temperate woods: oak and beech, pines on the heights)
					: desc.Type == WorldType::Alpine ? glm::clamp(0.65f + 1.6f * alt, 0.0f, 0.97f)
					: glm::clamp((alt - 0.78f) * 2.0f, 0.0f, 0.4f);   // (a temperate world: oak, beech and birch woods, a few conifers on the tops)
				const Biome b = w.BiomeAt(pl.Position.x, pl.Position.z);
				if (b == Biome::Rock && r < 0.15f) pl.Variant = 6;
				else if (r < conifer) pl.Variant = 3 + static_cast<int>(Hash2(pl.Position.x, pl.Position.z, coniferSalt) * 2.99f);
				else if (temperateBirches && Hash2(pl.Position.z, pl.Position.x, broadleafSalt) < 0.3f) pl.Variant = 7 + static_cast<int>(Hash2(pl.Position.x, pl.Position.z, broadleafSalt) * 2.99f);
				else pl.Variant = static_cast<int>(Hash2(pl.Position.x, pl.Position.z, broadleafSalt) * 2.99f);
				w.Trees.push_back(pl);
			}
			// an island's coast: coconut palms along the top of the beach, a few metres to a few tens from the sea, in groves and alone, leaning
			// and apart from the trees inland (the salt and the sand keep the others back)
			if (IsSeaWorld(desc.Type) && !speciesNode && w.TreeRecipes.size() >= 10)
			{
				const uint32_t groveSalt = salt(37u), palmSalt2 = salt(41u), palmPickSalt = salt(43u);
				const std::vector<TreePlacement> inland = w.Trees;
				auto palms = ScatterTrees(terrain.GetHeightmap(), std::max(desc.TreeBudget / 3, 12) * 3, 3, 3.2f, desc.Seed + 29, -1e9f, w.SnowLine, 30.0f, [&](float x, float z)
				{
					const Biome b = w.BiomeAt(x, z);
					if (b == Biome::Water) return false;
					const float d = w.WaterDistanceAt(x, z);
					const float band = glm::smoothstep(1.5f, 4.0f, d) * (1.0f - glm::smoothstep(16.0f, 34.0f, d));
					const float grove = 0.25f + 0.75f * glm::smoothstep(0.4f, 0.7f, Fbm2(x / 30.0f, z / 30.0f, groveSalt));
					if (Hash2(x, z, palmSalt2) >= band * grove) return false;
					for (const TreePlacement& t : inland) if (glm::distance(glm::vec2(t.Position.x, t.Position.z), glm::vec2(x, z)) < 3.5f) return false;
					return true;
				});
				const size_t most = static_cast<size_t>(std::max(desc.TreeBudget / 4, 8));
				if (palms.size() > most) palms.resize(most);
				for (TreePlacement& pl : palms)
				{
					pl.Variant = 7 + static_cast<int>(Hash2(pl.Position.x, pl.Position.z, palmPickSalt) * 2.99f);
					w.Trees.push_back(pl);
				}
			}
			// a continent's savanna: acacias over the steppe's open grass, tens of metres apart and now and then two or three together (the
			// budget above goes to the woods first, so the steppe's own trees are a pass of their own)
			if (zoned && !speciesNode)
			{
				const uint32_t savSalt = salt(47u), clumpSalt = salt(53u), acaciaSalt = salt(59u);
				const std::vector<TreePlacement> others = w.Trees;
				auto acacias = ScatterTrees(terrain.GetHeightmap(), std::max(desc.TreeBudget / 4, 12) * 3, 3, 9.0f, desc.Seed + 31, -1e9f, w.SnowLine, 20.0f, [&](float x, float z)
				{
					const Biome b = w.BiomeAt(x, z);
					if (b != Biome::Meadow) return false;
					const float steppe = w.ClimateAt(x, z).Of(ClimateZone::Steppe);
					if (steppe < 0.5f || w.WaterDistanceAt(x, z) < 4.0f) return false;
					const float clump = 0.1f + 0.5f * glm::smoothstep(0.5f, 0.75f, Fbm2(x / 45.0f, z / 45.0f, clumpSalt));
					if (Hash2(x, z, savSalt) >= clump * steppe) return false;
					for (const TreePlacement& t : others) if (glm::distance(glm::vec2(t.Position.x, t.Position.z), glm::vec2(x, z)) < 6.0f) return false;
					return true;
				});
				const size_t most = static_cast<size_t>(std::max(desc.TreeBudget / 5, 8));
				if (acacias.size() > most) acacias.resize(most);
				for (TreePlacement& pl : acacias)
				{
					pl.Variant = 7 + static_cast<int>(Hash2(pl.Position.x, pl.Position.z, acaciaSalt) * 2.99f);
					w.Trees.push_back(pl);
				}
			}
			// an oasis (a pond of the oasis node, in a desert world or a continent's desert): a grove of date palms round its shore, thick at the
			// water and thinning out, none in the water
			const bool continentPalms = zoned;
			if ((desert || continentPalms) && !speciesNode)
			{
				const int firstPalm = desert ? 0 : 20;
				const uint32_t ringSalt = salt(47u), angleSalt = salt(53u), pickSalt = salt(59u);
				const Heightmap& hm = terrain.GetHeightmap();
				int pondIndex = 0;
				for (const LakeBody& pond : terrain.Water().MoreLakes())
				{
					++pondIndex;
					if (pond.Sea || pond.Radius > 30.0f) continue;
					if (continentPalms && w.ClimateAt(pond.Center.x, pond.Center.y).Of(ClimateZone::Desert) < 0.3f) continue;
					std::vector<glm::vec2> grove;
					const int want = 10 + static_cast<int>(pond.Radius * 0.8f);
					for (int k = 0; k < want * 8 && static_cast<int>(grove.size()) < want; ++k)
					{
						const float fk = static_cast<float>(k) + 0.37f * static_cast<float>(pondIndex);
						const float a = Hash2(fk, 1.0f, angleSalt) * 6.2831853f;
						const float t = Hash2(fk, 2.0f, ringSalt);
						const float d = pond.Radius * pond.Outline.RadiusFactor(a) + 1.8f + 14.0f * t * t;   // (crowded at the water)
						const glm::vec2 p = pond.Center + d * glm::vec2(std::cos(a), std::sin(a));
						if (pond.Covers(p) || w.BiomeAt(p.x, p.y) == Biome::Water) continue;
						if (hm.GetNormal(p.x, p.y).y < 0.8f) continue;
						if (std::any_of(grove.begin(), grove.end(), [&](const glm::vec2& q) { return glm::distance(p, q) < 3.4f; })) continue;
						grove.push_back(p);
						TreePlacement pl;
						pl.Position = { p.x, hm.GetHeight(p.x, p.y), p.y };
						pl.Yaw = Hash2(p.x, p.y, pickSalt) * 6.2831853f;
						pl.Scale = 0.85f + 0.3f * Hash2(p.y, p.x, pickSalt);
						pl.Variant = firstPalm + static_cast<int>(Hash2(p.x, p.y, pickSalt + 1u) * 2.99f);
						w.Trees.push_back(pl);
					}
				}
			}
			// whichever pass placed it, a tree never stands in the water nor on its edge (a canyon's floor or a pond's bank can turn to shore
			// between the samples a pass read)
			w.Trees.erase(std::remove_if(w.Trees.begin(), w.Trees.end(), [&](const TreePlacement& t)
			{
				const Biome b = w.BiomeAt(t.Position.x, t.Position.z);
				return b == Biome::Water || b == Biome::Shore;
			}), w.Trees.end());
			// ... nor where a village cleared the land (its clearing, fields, yards and tracks: PlanLocalGround::Cleared)
			if (desc.Ground && !desc.Ground->Cleared.empty())
			{
				const PlanLocalGround& g = *desc.Ground;
				const Heightmap& hm = g.Height;
				const glm::vec2 first = hm.SamplePosition(0, 0);
				const float sp = hm.GetSpacing();
				const int n = static_cast<int>(hm.GetResolution());
				w.Trees.erase(std::remove_if(w.Trees.begin(), w.Trees.end(), [&](const TreePlacement& t)
				{
					const int i = std::clamp(static_cast<int>(std::lround((t.Position.x - first.x) / sp)), 0, n - 1);
					const int j = std::clamp(static_cast<int>(std::lround((t.Position.z - first.y) / sp)), 0, n - 1);
					return g.Cleared[g.Index(static_cast<uint32_t>(i), static_cast<uint32_t>(j))] != 0;
				}), w.Trees.end());
			}
			// ... and on a world of zones, never outside the climate of its species (trees.json "zones"): the woods of each zone are chosen by
			// zone, but at the edges between zones a pass could leave a beech in the taiga or a swamp tree in the steppe. In an ecotone any zone
			// with a fifth of the spot will do.
			if (w.HasClimate() && w.TreeSpeciesIds.size() == w.TreeRecipes.size())
			{
				const std::shared_ptr<const TreeLibrary> lib = ShippedTreeLibrary();
				w.Trees.erase(std::remove_if(w.Trees.begin(), w.Trees.end(), [&](const TreePlacement& t)
				{
					if (t.Variant < 0 || static_cast<size_t>(t.Variant) >= w.TreeSpeciesIds.size()) return false;
					const auto sp = lib->Species.find(w.TreeSpeciesIds[static_cast<size_t>(t.Variant)]);
					if (sp == lib->Species.end() || sp->second.Zones.empty()) return false;
					const ClimateSample c = w.ClimateAt(t.Position.x, t.Position.z);
					if (w.TemperatureField.N > 1 && (c.Temperature < sp->second.WarmthMin || c.Temperature > sp->second.WarmthMax)) return true;   // (its warmth)
					for (int k = 0; k < kClimateZoneCount; ++k)
						if (c.Weights[static_cast<size_t>(k)] >= 0.2f
							&& std::find(sp->second.Zones.begin(), sp->second.Zones.end(), ClimateZoneName(static_cast<ClimateZone>(k))) != sp->second.Zones.end()) return false;
					return true;
				}), w.Trees.end());
			}
		}

		// ---- the undergrowth: shrubs (saplings of a broadleaf and of a conifer, the steppe's thorn scrub), fallen trunks and stumps. Visual only
		// (GeneratedWorld::Undergrowth): thick in the forest, thin at its edge and in the meadows, none on snow, sand or in the water; on a
		// continent, by zone (scrub in the steppe, dwarf conifers in the tundra and the taiga, few in the desert); a desert world, thorn scrub.
		if (!speciesNode)
		{
			auto recipe = [&](TreeSpecies sp, TreeStage stage, TreePart part, float h, uint32_t sd, glm::vec3 tint, float leaves)
			{
				TreeParams tp; tp.Species = sp; tp.Stage = stage; tp.Part = part; tp.Height = h; tp.Seed = sd; tp.LeafTint = tint; tp.LeafDensity = leaves;
				tp.FallAzimuth = 0.0f; tp.Detail = 0;
				w.UndergrowthRecipes.push_back(tp);
			};
			recipe(TreeSpecies::Broadleaf, TreeStage::Sapling, TreePart::Standing, 7.0f, 301u, { 0.9f, 0.95f, 0.85f }, 1.0f);   // 0-1 hazel, holly
			recipe(TreeSpecies::Broadleaf, TreeStage::Sapling, TreePart::Standing, 6.0f, 302u, { 0.85f, 0.88f, 0.8f }, 1.0f);
			recipe(TreeSpecies::Conifer, TreeStage::Sapling, TreePart::Standing, 9.0f, 303u, { 0.9f, 0.95f, 0.9f }, 1.0f);      // 2 a young spruce
			recipe(TreeSpecies::Bare, TreeStage::Old, TreePart::FallenTrunk, 10.0f, 304u, glm::vec3(1.0f), 1.0f);             // 3 a fallen trunk
			recipe(TreeSpecies::Bare, TreeStage::Mature, TreePart::Stump, 9.0f, 305u, glm::vec3(1.0f), 1.0f);                 // 4 a stump
			recipe(TreeSpecies::Broadleaf, TreeStage::Sapling, TreePart::Standing, 6.0f, 306u, { 0.85f, 0.8f, 0.48f }, 0.6f);   // 5 thorn scrub
			const uint32_t spotSalt = salt(61u), keepSalt = salt(67u), kindSalt = salt(71u), turnSalt = salt(73u);
			const Heightmap& hm = terrain.GetHeightmap();
			const glm::vec2 lo = hm.GetMin();
			const float extent = hm.GetSize();
			constexpr float kCell = 4.5f;   // metres: one candidate per cell, jittered
			const int cells = static_cast<int>(extent / kCell);
			for (int j = 0; j < cells; ++j)
				for (int i = 0; i < cells; ++i)
				{
					const float fi = static_cast<float>(i), fj = static_cast<float>(j);
					const float x = lo.x + (fi + Hash2(fi, fj, spotSalt)) * kCell, z = lo.y + (fj + Hash2(fj, fi, spotSalt)) * kCell;
					const Biome b = w.BiomeAt(x, z);
					float chance = desert ? 0.035f   // (a desert world: a thorn scrub here and there)
						: b == Biome::Forest ? 0.55f : b == Biome::Meadow ? 0.05f : b == Biome::Rock ? 0.04f : 0.0f;
					if (chance <= 0.0f || w.WaterDistanceAt(x, z) < 2.0f || hm.GetNormal(x, z).y < 0.82f || terrain.GetHeight(x, z) > w.SnowLine) continue;
					float steppe = 0.0f, tundra = 0.0f, taiga = 0.0f, bank = 0.0f;
					if (w.HasClimate())
					{
						const ClimateSample c = w.ClimateAt(x, z);
						steppe = c.Of(ClimateZone::Steppe); tundra = c.Of(ClimateZone::Tundra); taiga = c.Of(ClimateZone::Taiga);
						chance *= 1.0f - 0.9f * c.Of(ClimateZone::Desert);
						chance = std::max(chance, 0.06f * steppe + 0.15f * tundra);   // (the open steppe's scrub, the tundra's dwarf shrubs)
						bank = c.Of(ClimateZone::Wetland) * (1.0f - glm::smoothstep(4.0f, 14.0f, w.WaterDistanceAt(x, z)));
						chance = std::max(chance, 0.4f * bank);   // (the marsh's banks: willow scrub and drowned trunks)
					}
					if (Hash2(x, z, keepSalt) >= chance) continue;
					const float r = Hash2(z, x, kindSalt);
					TreePlacement pl;
					pl.Position = { x, terrain.GetHeight(x, z), z };
					pl.Yaw = Hash2(x, z, turnSalt) * 6.2831853f;
					pl.Scale = 1.6f + 1.4f * Hash2(z, x, turnSalt);   // (a sapling is a metre or so: grown into a shrub of 1.5-4 m)
					if (desert) { pl.Variant = 5; pl.Scale = 1.1f + 1.2f * Hash2(z, x, turnSalt); }
					else if (bank > 0.3f && r < 0.18f) { pl.Variant = 3; pl.Scale = 0.8f + 0.15f * pl.Scale; pl.Position.y -= 0.15f; }   // (a trunk fallen by the water)
					else if (bank > 0.3f) pl.Variant = r < 0.6f ? 1 : 0;
					else if (b == Biome::Forest && r < 0.07f) { pl.Variant = 3; pl.Scale = 0.8f + 0.15f * pl.Scale; pl.Position.y -= 0.1f; }   // (bedded in the litter)
					else if (b == Biome::Forest && r < 0.12f) { pl.Variant = 4; pl.Scale = 1.0f; }
					else if (Hash2(x, z, kindSalt + 1u) < steppe) pl.Variant = 5;
					else if (r < 0.12f + 0.6f * std::max(tundra, taiga) || desc.Type == WorldType::Alpine) pl.Variant = 2;
					else pl.Variant = r < 0.56f ? 0 : 1;
					if (pl.Variant == 2 && tundra > 0.5f) pl.Scale *= 0.5f;
					w.Undergrowth.push_back(pl);
				}
		}

		// ---- rocks: mostly on rocky ground and by the water. The recipes are data (assets/data/rocks.json, ROCAS.md): the kit of the world's type,
		// its variants in order (a spot's variant indexes it, and its Size is what the navigation blocks, so the shipped kits keep the six sizes
		// of before), or the rocks a graph's scatter node names by id ("Rock:<recipe>[/<formation>]", ScatterPalette).
		{
			const std::shared_ptr<const RockLibrary> rockLibrary = ShippedRockLibrary();
			const char* kitName = desert ? "desert" : desc.Type == WorldType::Alpine ? "alpine" : "temperate";
			const RockLibrary* kitLibrary = rockLibrary.get();
			const std::vector<RockVariantDef>* kit = kitLibrary->Kit(kitName);
			if (!kit) { GB_CORE_WARN("rocks: {} has no '{}' kit; the built-in one is used", rockLibrary->Source, kitName); kitLibrary = &BuiltinRockLibrary(); kit = kitLibrary->Kit(kitName); }
			for (uint32_t i = 0; i < static_cast<uint32_t>(kit->size()); ++i)
			{
				RockParams rp;
				kitLibrary->Resolve((*kit)[i], rp);   // (the loader checked its formation)
				rp.Seed = desc.Seed * 31u + i + 1u;
				w.RockRecipes.push_back(rp);
				w.RockStoneIds.push_back(kitLibrary->StoneOf((*kit)[i].Recipe));
			}
			// a graph that names its rocks: the node that feeds its "rocks" output
			std::vector<std::pair<std::string, double>> palette;
			if (const TerrainGraph* def = desc.TerrainGraphDefinition.get())
				for (const TgNode& out : def->Nodes)
					if (out.Type == "output" && out.Source == "rocks")
						for (const TgEdge& e : def->Edges)
							if (e.To == out.Id)
								if (const TgNode* from = def->FindNode(e.From)) palette = ScatterPalette(*from);
			if (!palette.empty())
			{
				std::vector<RockParams> named;
				std::vector<std::string> namedStones;
				for (size_t j = 0; j < palette.size(); ++j)
				{
					const std::string& id = palette[j].first;
					const size_t slash = id.find('/');
					RockParams rp;
					if (!rockLibrary->Resolve(id.substr(0, slash), slash == std::string::npos ? std::string() : id.substr(slash + 1), rp))
					{
						GB_CORE_WARN("rocks: the graph names '{}', which {} does not have; variant {} of the kit takes its place", id,
							rockLibrary->Source.empty() ? std::string("the built-in library") : rockLibrary->Source, j % w.RockRecipes.size());
						rp = w.RockRecipes[j % w.RockRecipes.size()];
					}
					rp.Seed = desc.Seed * 31u + 1000u + static_cast<uint32_t>(j);
					named.push_back(rp);
					namedStones.push_back(rockLibrary->StoneOf(id.substr(0, slash)));
				}
				w.RockRecipes = std::move(named);
				w.RockStoneIds = std::move(namedStones);
			}
			const GeneratedWorld* self = &w;
			const uint32_t desertRockSalt = salt(41u), rockSalt = salt(43u);
			const auto graphRocks = graph.PlacementOutputs.find("rocks");
			auto spots = graphRocks != graph.PlacementOutputs.end() ? PlacementsOf(graphRocks->second, terrain.GetHeightmap()) :
				ScatterTrees(terrain.GetHeightmap(), desc.RockBudget * 3, 6, 5.0f, desc.Seed + 21, -1e9f, 1e9f, 55.0f,
				[&](float x, float z)
				{
					if (desert) return Hash2(x, z, desertRockSalt) < 0.05f;
					const Biome b = self->BiomeAt(x, z);
					if (b == Biome::Water) return false;
					const float p = b == Biome::Rock ? 0.5f : b == Biome::Shore ? 0.35f : b == Biome::Snow ? 0.25f : 0.05f;
					return Hash2(x, z, rockSalt) < p;
				});
			if (graphRocks != graph.PlacementOutputs.end())
				spots.erase(std::remove_if(spots.begin(), spots.end(), [&](const TreePlacement& p) { return w.BiomeAt(p.Position.x, p.Position.z) == Biome::Water; }), spots.end());
			if (static_cast<int>(spots.size()) > desc.RockBudget) spots.resize(static_cast<size_t>(desc.RockBudget));
			// a continent's rocks are its zones' (with the kit's own sizes, so the navigation blocks the same): bare, sun-reddened stone in the
			// desert and the steppe, lichen-grey in the tundra, the mossy kit in the woods and the marsh
			const int kitSize = static_cast<int>(w.RockRecipes.size());
			int desertKit = -1, coldKit = -1;
			if (w.HasClimate() && palette.empty())
				for (const char* name : { "desert", "alpine" })
					if (const std::vector<RockVariantDef>* more = kitLibrary->Kit(name); more && static_cast<int>(more->size()) == kitSize)
					{
						(std::string(name) == "desert" ? desertKit : coldKit) = static_cast<int>(w.RockRecipes.size());
						for (uint32_t i = 0; i < static_cast<uint32_t>(more->size()); ++i)
						{
							RockParams rp;
							kitLibrary->Resolve((*more)[i], rp);
							rp.Seed = desc.Seed * 31u + static_cast<uint32_t>(w.RockRecipes.size()) + 1u;
							w.RockRecipes.push_back(rp);
							w.RockStoneIds.push_back(kitLibrary->StoneOf((*more)[i].Recipe));
						}
					}
			// the stone provinces (rocks.json "geology"): each kit used gets its variants again in every other stone of its list, with that
			// stone's colour and layers and the kit's sizes (the navigation blocks the same); a rock takes the stone of the patch it lies in
			std::map<std::string, std::vector<int>> provinces;   // kit -> the first recipe of each entry of its geology
			if (palette.empty())
				for (const auto& [name, first] : { std::pair<std::string, int>{ kitName, 0 }, { "desert", desertKit }, { "alpine", coldKit } })
				{
					const auto* list = first >= 0 ? kitLibrary->Geology.Of(name) : nullptr;
					if (!list || provinces.count(name)) continue;
					std::vector<int>& starts = provinces[name];
					starts.push_back(first);
					for (size_t k = 1; k < list->size(); ++k)
					{
						starts.push_back(static_cast<int>(w.RockRecipes.size()));
						for (int i = 0; i < kitSize; ++i)
						{
							RockParams rp;
							kitLibrary->WithMaterial(w.RockRecipes[static_cast<size_t>(first + i)], (*list)[k].first, rp);
							rp.Seed = desc.Seed * 31u + static_cast<uint32_t>(w.RockRecipes.size()) + 1u;
							w.RockRecipes.push_back(rp);
							w.RockStoneIds.push_back(kitLibrary->StoneOf((*list)[k].first));
						}
					}
				}
			const uint32_t rockZoneSalt = salt(47u), geologySeed = GeologySeed(desc);
			for (const TreePlacement& pl : spots)
			{
				int variant = pl.Variant % kitSize;
				std::string kitHere = kitName;
				if (desertKit >= 0 || coldKit >= 0)
				{
					const ClimateSample c = w.ClimateAt(pl.Position.x, pl.Position.z);
					const float pick = Hash2(pl.Position.x, pl.Position.z, rockZoneSalt);
					const float dry = c.Of(ClimateZone::Desert) + 0.8f * c.Of(ClimateZone::Steppe), cold = c.Of(ClimateZone::Tundra);
					if (desertKit >= 0 && pick < dry) { variant += desertKit; kitHere = "desert"; }
					else if (coldKit >= 0 && pick < dry + cold) { variant += coldKit; kitHere = "alpine"; }
				}
				if (const auto pr = provinces.find(kitHere); pr != provinces.end())
				{
					const int entry = kitLibrary->Geology.Pick(kitHere, pl.Position.x + desc.NoiseOrigin.x, pl.Position.z + desc.NoiseOrigin.y, geologySeed);
					if (entry > 0 && entry < static_cast<int>(pr->second.size())) variant = variant - pr->second[0] + pr->second[static_cast<size_t>(entry)];
				}
				w.Rocks.push_back({ variant, pl.Position, pl.Yaw, pl.Scale });
			}
		}
		if (v1) w.Maps = BakeBiomes(w);   // generator 1 placed with the measured biome; from here on the queries read the map
		// a map on a large world's plan: its colours by altitude on the plan's scale, so it and the chunks round it agree (PlanWorld.h)
		if (desc.Ground && w.TerrainPtr) w.TerrainPtr->SetSurfaceAltitudeRange(-50.0f, 2500.0f);
		return w;
	}
}
