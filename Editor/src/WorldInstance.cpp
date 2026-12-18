#include "WorldInstance.h"
#include "GB/Log.h"
#include "GB/World/Water/WaterPresets.h"
#include "GB/World/TerrainNoise.h"
#include "GB/World/Backdrop.h"
#include "GB/Visual/ProcMesh.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <chrono>

namespace GB::Editor
{
	namespace
	{
		// How far from the water a rock still looks wet, in lake radii and river half-widths (the band the shader darkens).
		constexpr float kWetLakeReach = 1.5f, kWetRiverReach = 3.0f;
	}

	void WorldInstance::Clear(Scene& scene)
	{
		m_Trodden.clear();
		scene.Objects.clear();
		scene.Grass.clear();
		scene.Water.clear();
		scene.Lakes.reset();
		scene.Ripples = nullptr;
		scene.Ground = nullptr;
		m_Lake.reset(); m_MoreLakes.clear(); m_MoreRivers.clear(); m_LakeMesh.reset(); m_River.reset(); m_GrassGpu.reset(); m_Grass.reset();
		m_FishSchools.clear(); for (auto& looks : m_FishLooks) looks.clear();
		m_FallMist.reset();
		m_Birds.clear(); for (auto& looks : m_BirdLooks) for (auto& look : looks) look.Body.reset();
		m_RockVariants.clear(); m_TreeVariants.clear(); m_TreePick.clear(); m_TreeVariantsFar.clear(); m_UndergrowthVariants.clear(); m_TreesGpu.reset();
		m_BackdropMesh.reset(); m_BackdropColour.reset(); m_BackdropStrata.reset();
		m_TerrainGpu.reset();
		m_Terrain.reset();
		m_World.reset();
	}

	float WorldInstance::WaterLevelAt(float x, float z) const
	{
		return m_Terrain->Water().LevelNear(x, z, kWetLakeReach, kWetRiverReach);
	}

	bool WorldInstance::AddProp(const PropComponent& prop, const glm::mat4& world, Scene& scene) const
	{
		if (!m_World) return false;
		TransformComponent t;
		t.FromMatrix(world);
		const float yaw = glm::radians(t.Rotation.y);
		const float scale = (t.Scale.x + t.Scale.y + t.Scale.z) / 3.0f;   // the factories place uniformly scaled copies
		const size_t variant = static_cast<size_t>(std::max(prop.Variant, 0));
		if (prop.Kind == PropKind::Tree)
		{
			if (variant >= m_TreeVariants.size()) return false;
			const float size = DrawnTreeSize(t.Position, scale);
			if (size <= 0.0f) return true;
			const float reach = std::max({ TreeReach, ThinReach, SparseReach });
			const bool far = variant < m_TreeVariantsFar.size() && glm::distance(t.Position, m_Viewer) > kTreeLodDistance;
			(far ? m_TreeVariantsFar : m_TreeVariants)[variant]->AddToScene(scene, t.Position, yaw, size, reach);
			return true;
		}
		if (variant >= m_RockVariants.size()) return false;
		m_RockVariants[variant]->AddToScene(scene, t.Position, yaw, scale, 0.12f * scale, WaterLevelAt(t.Position.x, t.Position.z));
		return true;
	}

	bool WorldInstance::PropBounds(const PropComponent& prop, glm::vec3& center, float& radius) const
	{
		const size_t variant = static_cast<size_t>(std::max(prop.Variant, 0));
		if (prop.Kind == PropKind::Tree)
		{
			if (variant >= m_TreeVariants.size()) return false;
			const TreeGpu& tree = *m_TreeVariants[variant];
			center = { 0.0f, tree.Height * 0.5f, 0.0f };
			radius = std::max(tree.Height * 0.5f, tree.CrownRadius);
			return true;
		}
		if (variant >= m_RockVariants.size()) return false;
		center = { 0.0f, m_RockVariants[variant]->Height * 0.5f, 0.0f };
		radius = m_RockVariants[variant]->Radius;
		return true;
	}

	float WorldInstance::DrawnTreeSize(const glm::vec3& position, float scale) const
	{
		const float d = glm::distance(glm::vec2(position.x, position.z), glm::vec2(m_Viewer.x, m_Viewer.z));
		if (d > std::max({ TreeReach, ThinReach, SparseReach })) return 0.0f;
		if (d <= TreeReach) return scale;
		// (one in 3, then one in 8, by a hash of its place: the same ones every frame)
		const uint32_t h = (static_cast<uint32_t>(std::lround(position.x * 4.0f)) * 73856093u) ^ (static_cast<uint32_t>(std::lround(position.z * 4.0f)) * 19349663u);
		const bool sparse = d > ThinReach;
		if (h % (sparse ? 8u : 3u) != 0u) return 0.0f;
		return scale * (sparse ? 1.35f : 1.15f);
	}

	WorldInstance::TreePickGrid WorldInstance::MakePickGrid(const Tree& tree)
	{
		// T458: every triangle of the trunk and branches, the leaf cards and the cut ends (not the earth patch at the foot), sampled at under half
		// a cell so that no cell it crosses is missed. A cell of 1/48 of the tree's largest measure, 12 to 35 cm: a trunk is two or three cells
		// across, a gap between leaf cards wider than a cell stays a gap
		TreePickGrid g;
		glm::vec3 lo(1e9f), hi(-1e9f);
		const MeshData* meshes[] = { &tree.Trunk, &tree.Foliage, &tree.Cuts };
		for (const MeshData* m : meshes)
			for (const Vertex& v : m->Vertices) { lo = glm::min(lo, v.Position); hi = glm::max(hi, v.Position); }
		if (lo.x > hi.x) return g;
		const glm::vec3 extent = hi - lo;
		g.Cell = std::clamp(std::max({ extent.x, extent.y, extent.z }) / 48.0f, 0.12f, 0.35f);
		g.Lo = lo - glm::vec3(0.5f * g.Cell);
		g.Size = glm::max(glm::ivec3(glm::ceil((extent + glm::vec3(g.Cell)) / g.Cell)), glm::ivec3(1));
		for (int k = 0; k < 8; ++k)
			g.Reach = std::max(g.Reach, glm::length(g.Lo + glm::vec3(g.Size) * g.Cell * glm::vec3(k & 1, (k >> 1) & 1, (k >> 2) & 1)));
		g.Solid.assign(static_cast<size_t>(g.Size.x) * static_cast<size_t>(g.Size.y) * static_cast<size_t>(g.Size.z), 0);
		auto mark = [&](const glm::vec3& p)
		{
			const glm::ivec3 c = glm::clamp(glm::ivec3(glm::floor((p - g.Lo) / g.Cell)), glm::ivec3(0), g.Size - 1);
			g.Solid[static_cast<size_t>((c.z * g.Size.y + c.y) * g.Size.x + c.x)] = 1;
		};
		for (const MeshData* m : meshes)
			for (size_t i = 0; i + 2 < m->Indices.size(); i += 3)
			{
				const glm::vec3 a = m->Vertices[m->Indices[i]].Position, b = m->Vertices[m->Indices[i + 1]].Position, c = m->Vertices[m->Indices[i + 2]].Position;
				const float longest = std::max({ glm::distance(a, b), glm::distance(b, c), glm::distance(c, a) });
				const int n = std::clamp(static_cast<int>(std::ceil(longest / (0.45f * g.Cell))), 1, 256);
				for (int u = 0; u <= n; ++u)
					for (int v = 0; u + v <= n; ++v)
						mark(a + (b - a) * (static_cast<float>(u) / static_cast<float>(n)) + (c - a) * (static_cast<float>(v) / static_cast<float>(n)));
			}
		return g;
	}

	float WorldInstance::PropReach(const PropComponent& prop) const
	{
		const size_t variant = static_cast<size_t>(std::max(prop.Variant, 0));
		if (prop.Kind == PropKind::Tree) return variant < m_TreePick.size() ? 1.36f * m_TreePick[variant].Reach : 0.0f;   // (the thinned far trees are drawn up to 1.35 times bigger)
		glm::vec3 center(0.0f);
		float radius = 0.0f;
		return PropBounds(prop, center, radius) ? glm::length(center) + radius : 0.0f;
	}

	bool WorldInstance::RayHitTree(const PropComponent& prop, const glm::mat4& world, const glm::vec3& o, const glm::vec3& d, bool& hit, float& t) const
	{
		hit = false;
		const size_t variant = static_cast<size_t>(std::max(prop.Variant, 0));
		if (prop.Kind != PropKind::Tree || variant >= m_TreeVariants.size() || variant >= m_TreePick.size()) return false;
		const TreePickGrid& g = m_TreePick[variant];
		if (g.Solid.empty()) return true;
		// first a ball round the foot as big as the tree may be drawn: all but a few trees are turned away here, before the matrix is taken apart
		// (SceneEditor::PickAll makes the same test before it makes the matrix of a tree with no parent; a node's crown comes here)
		{
			const glm::vec3 foot(world[3]);
			const float r = PropReach(prop) * std::max({ glm::length(glm::vec3(world[0])), glm::length(glm::vec3(world[1])), glm::length(glm::vec3(world[2])) });
			const glm::vec3 w = foot - o;
			const float along = glm::dot(w, d) / glm::dot(d, d);
			if (glm::dot(w, w) > r * r && (along < 0.0f || glm::length(w - d * along) > r)) return true;
		}
		// the frame AddProp draws it in (TreeGpu::AddToScene: its place, its yaw, one size)
		TransformComponent tc;
		tc.FromMatrix(world);
		const float size = DrawnTreeSize(tc.Position, (tc.Scale.x + tc.Scale.y + tc.Scale.z) / 3.0f);
		if (size <= 0.0f) return true;
		const glm::mat4 drawn = glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), tc.Position), glm::radians(tc.Rotation.y), glm::vec3(0, 1, 0)), glm::vec3(size));
		const glm::mat4 back = glm::inverse(drawn);
		// the ray in the tree's frame (affine: t is the same in both)
		const glm::vec3 lo(back * glm::vec4(o, 1.0f)), v(back * glm::vec4(d, 0.0f));
		// the box over the grid: where the ray is inside it (the cheap test that turns away all but a few trees)
		const glm::vec3 boxLo = g.Lo, boxHi = g.Lo + glm::vec3(g.Size) * g.Cell;
		float t0 = 0.0f, t1 = 1e30f;
		for (int i = 0; i < 3; ++i)
		{
			if (std::abs(v[i]) < 1e-9f) { if (lo[i] < boxLo[i] || lo[i] > boxHi[i]) return true; continue; }
			float a = (boxLo[i] - lo[i]) / v[i], b = (boxHi[i] - lo[i]) / v[i];
			if (a > b) std::swap(a, b);
			t0 = std::max(t0, a);
			t1 = std::min(t1, b);
			if (t0 > t1) return true;
		}
		// then cell by cell along the ray (Amanatides and Woo), from where it enters the box
		const glm::vec3 p = lo + v * t0;
		glm::ivec3 c = glm::clamp(glm::ivec3(glm::floor((p - g.Lo) / g.Cell)), glm::ivec3(0), g.Size - 1);
		glm::ivec3 step(0);
		glm::vec3 next(1e30f), delta(1e30f);
		for (int i = 0; i < 3; ++i)
		{
			if (std::abs(v[i]) < 1e-9f) continue;
			step[i] = v[i] > 0.0f ? 1 : -1;
			const float edge = g.Lo[i] + static_cast<float>(c[i] + (v[i] > 0.0f ? 1 : 0)) * g.Cell;
			next[i] = (edge - lo[i]) / v[i];
			delta[i] = g.Cell / std::abs(v[i]);
		}
		// (a tree the camera stands in: the cells round the camera are not under the mouse; the first one past them is)
		bool skipping = t0 <= 0.0f && g.At(c.x, c.y, c.z);
		float enter = t0;
		for (int guard = g.Size.x + g.Size.y + g.Size.z + 3; guard > 0; --guard)
		{
			const bool solid = g.At(c.x, c.y, c.z);
			if (solid && !skipping) { hit = true; t = enter; return true; }
			if (!solid) skipping = false;
			const int i = next.x < next.y ? (next.x < next.z ? 0 : 2) : (next.y < next.z ? 1 : 2);
			enter = next[i];
			if (enter > t1) break;
			c[i] += step[i];
			if (c[i] < 0 || c[i] >= g.Size[i]) break;
			next[i] += delta[i];
		}
		return true;
	}

	void WorldInstance::Build(const WorldDesc& desc, Scene& scene)
	{
		Build(WorldGenerator::GenerateData(desc), scene);
	}

	void WorldInstance::AddClearing(const glm::vec2& at, float inner, float outer, float strength) { m_Trodden.push_back({ at, at, inner, std::max(outer, inner + 0.1f), strength }); }
	void WorldInstance::AddPath(const glm::vec2& from, const glm::vec2& to, float width, float strength) { m_Trodden.push_back({ from, to, 0.5f * width, 0.5f * width + 1.0f, strength }); }

	float WorldInstance::TroddenAt(float x, float z) const
	{
		float trodden = TrailTrodden ? std::clamp(TrailTrodden(x, z), 0.0f, 1.0f) : 0.0f;   // T5c: the clans' trails
		if (GroundCleared) trodden = std::max(trodden, std::clamp(GroundCleared(x, z), 0.0f, 1.0f));   // T332: fields and buildings
		const glm::vec2 p(x, z);
		for (const Trodden& t : m_Trodden)
		{
			const glm::vec2 ab = t.B - t.A;
			const float along = glm::dot(ab, ab) > 1e-6f ? glm::clamp(glm::dot(p - t.A, ab) / glm::dot(ab, ab), 0.0f, 1.0f) : 0.0f;
			const float d = glm::distance(p, t.A + along * ab);
			if (d < t.Outer) trodden = std::max(trodden, t.Strength * (1.0f - glm::smoothstep(t.Inner, t.Outer, d)));
		}
		return trodden;
	}

	void WorldInstance::FollowCamera(const glm::vec3& position)
	{
		m_Viewer = position;
		if (m_Grass) m_Grass->Recenter({ position.x, position.z });
	}

	void WorldInstance::Build(GeneratedWorld&& generated, Scene& scene)
	{
		Clear(scene);
		m_World = std::make_unique<GeneratedWorld>(std::move(generated));
		++m_BuildCount;
		m_UndergrowthGone.clear();
		m_Terrain = std::move(m_World->TerrainPtr);
		m_TerrainGpu = std::make_unique<TerrainGpu>(*m_Terrain);   // uploads what the generation prepared (or prepares it here first)
		m_TerrainGpu->AddToScene(scene);
		const Terrain* terrain = m_Terrain.get();
		const GeneratedWorld* world = m_World.get();
		const WorldDesc& desc = world->Desc;

		// every world has grass where its soil holds it (GeneratedWorld::GrassDensityAt reads the fertility): thick on rich ground, thin tufts on
		// poor, a dry one or two in a desert's hollows
		{
			GrassParams gp;
			gp.Seed = desc.Seed;
			// the field follows the camera (FollowCamera): a square a little wider than what is drawn, farther in an open world
			gp.DrawDistance = desc.Extent() > 1000.0f ? 60.0f : gp.DrawDistance;
			gp.Size = std::min(std::max(190.0f, 2.0f * (gp.DrawDistance + gp.ChunkSize)), std::max(desc.Extent() * 0.5f, 2.0f * (gp.DrawDistance + gp.ChunkSize)));
			gp.Density = 30.0f;
			if (desc.Extent() > 1000.0f)   // an open world: a thick sward around the camera, a deeper green
			{
				gp.Density = 55.0f; gp.Width = 0.055f; gp.Size = 2.0f * (gp.DrawDistance + gp.ChunkSize);
				gp.TipColor = { 0.29f, 0.31f, 0.16f }; gp.DryColor = { 0.52f, 0.47f, 0.22f };
			}
			if (desc.Type == WorldType::Desert) { gp.TipColor = { 0.5f, 0.5f, 0.24f }; gp.DryColor = { 0.68f, 0.58f, 0.34f }; gp.DryAmount = 0.6f; }
			if (desc.Type == WorldType::Alpine) gp.Height = { 0.16f, 0.42f };   // a mountain pasture's short turf
			gp.HeightFn = terrain->MakeGroundFunction();
			const Heightmap* hm = &terrain->GetHeightmap();
			gp.NormalFn = [hm](float x, float z) { return hm->GetNormal(x, z); };
			gp.DensityFn = [this, world](float x, float z) { return world->GrassDensityAt(x, z) * (1.0f - TroddenAt(x, z)); };
			// Its look by place, from the soil (GeneratedWorld::FertilityAt): on rich ground a deep, lush green and tall; on poor ground pale,
			// toward straw, and short. In an open world also drier and warmer where the ground is dry, in patches of tens of metres, and tall
			// clumps and short turf in smaller patches.
			const uint32_t seed = desc.Seed;
			const bool open = desc.Extent() > 1000.0f;
			gp.TintFn = [world, seed, open](float x, float z)
			{
				const float rich = glm::smoothstep(0.2f, 0.75f, world->FertilityAt(x, z));
				glm::vec3 tint = glm::mix(glm::vec3(1.08f, 1.0f, 0.72f), glm::vec3(0.86f, 1.04f, 0.84f), rich);
				float dry = 0.45f * (1.0f - rich);
				if (open)
				{
					const float wet = world->MoistureAt(x, z);
					const float patch = TerrainNoise::Fbm(x / 26.0f, z / 26.0f, 3, seed * 31u + 501u);
					dry = std::max(dry, glm::clamp((0.5f - wet) * 1.4f + (patch - 0.5f) * 1.1f, 0.0f, 1.0f) * 0.4f);
					tint *= glm::mix(glm::vec3(0.97f, 0.97f, 0.98f), glm::vec3(1.04f, 1.0f, 0.9f), glm::clamp(patch * 1.3f - 0.15f, 0.0f, 1.0f));
				}
				// a temperate world's summer meadow: a warm yellow-green, sun-cured in patches
				if (world->Desc.Type == WorldType::Temperate)
				{
					const float sun = TerrainNoise::Fbm(x / 34.0f, z / 34.0f, 3, seed * 31u + 509u);
					tint *= glm::mix(glm::vec3(1.04f, 1.04f, 0.92f), glm::vec3(1.12f, 1.06f, 0.88f), glm::smoothstep(0.35f, 0.7f, sun));
					dry = std::max(dry, 0.3f * glm::smoothstep(0.5f, 0.75f, sun));
				}
				// a continent's zones (GeneratedWorld::ClimateAt): the steppe's grass sun-cured to straw, the desert's few tufts bleached, the
				// taiga's a darker, cooler green, the tundra's brown and mossy, the marsh's a deep, wet green
				if (world->HasClimate())
				{
					const ClimateSample c = world->ClimateAt(x, z);
					const float taiga = c.Of(ClimateZone::Taiga), steppe = c.Of(ClimateZone::Steppe), desert = c.Of(ClimateZone::Desert);
					const float tundra = c.Of(ClimateZone::Tundra), wetland = c.Of(ClimateZone::Wetland);
					// (strong: each zone reads at a glance; the taiga's dark blue-green, the steppe's gold, the desert's pale straw, the tundra's
					// russet-olive, the marsh's deep lush green)
					// (the bench: the paintings' tundra and taiga greens are greyer than these were, the savanna's straw more golden)
					tint *= glm::vec3(1.0f) + taiga * glm::vec3(-0.18f, -0.1f, 0.02f) + steppe * glm::vec3(0.9f, 0.42f, -0.05f) + desert * glm::vec3(0.42f, 0.2f, -0.3f)
						+ tundra * glm::vec3(0.16f, 0.0f, -0.16f) + wetland * glm::vec3(-0.24f, 0.08f, -0.1f);
					dry = glm::mix(dry, 1.0f, steppe + desert) * (1.0f - 0.5f * taiga - 0.8f * wetland);
					const float savanna = steppe * glm::smoothstep(0.55f, 0.75f, c.Temperature);   // (the warm steppe's straw: a warm gold, not the cold steppe's grey-olive)
					tint *= glm::mix(glm::vec3(1.0f), glm::vec3(1.1f, 1.0f, 0.74f), savanna);
					dry = std::max(dry, 0.95f * tundra);
					const float reeds = glm::smoothstep(0.1f, 0.4f, wetland) * (1.0f - glm::smoothstep(1.0f, 6.0f, world->WaterDistanceAt(x, z)));   // (the reeds: olive, their tips browning)
					tint *= glm::mix(glm::vec3(1.0f), glm::vec3(1.12f, 1.0f, 0.7f), reeds);
					dry = std::max(dry, 0.35f * reeds);
				}
				return glm::vec4(tint, dry);
			};
			gp.HeightScaleFn = [this, world, seed, open](float x, float z)
			{
				const float soil = 0.6f + 0.55f * glm::smoothstep(0.15f, 0.8f, world->FertilityAt(x, z));
				const float clump = open ? 0.55f + 0.6f * glm::smoothstep(0.35f, 0.75f, TerrainNoise::Fbm(x / 7.0f, z / 7.0f, 3, seed * 31u + 503u)) : 1.0f;
				// (the savanna's grass grazed short and open, the marsh's tall, the taiga's is short under the trees, the tundra's a low mat)
				const ClimateSample c = world->ClimateAt(x, z);
				const float climate = 1.0f - 0.3f * c.Of(ClimateZone::Steppe) + 0.5f * c.Of(ClimateZone::Wetland) - 0.25f * c.Of(ClimateZone::Taiga) - 0.55f * c.Of(ClimateZone::Tundra);
				// the marsh's reeds: a tall, dense fringe round its pools
				const float reeds = glm::smoothstep(0.1f, 0.4f, c.Of(ClimateZone::Wetland)) * (1.0f - glm::smoothstep(1.0f, 6.0f, world->WaterDistanceAt(x, z)));
				return std::min(soil * clump * climate * (1.0f - 0.6f * TroddenAt(x, z)) + 2.4f * reeds, 3.4f);
			};
			m_Grass = std::make_unique<GrassField>(gp);
			m_GrassGpu = std::make_unique<GrassGpu>(*m_Grass);   // uploads when first drawn, and again after every Recenter or Regrow
			scene.Grass.push_back(m_GrassGpu.get());
		}

		m_TreesGpu = std::make_unique<TreesGpu>();
		for (const TreeParams& tp : world->TreeRecipes)
		{
			const std::unique_ptr<Tree> tree = TreeFactory::Create(tp);
			m_TreeVariants.push_back(m_TreesGpu->Upload(*tree));
			m_TreePick.push_back(MakePickGrid(*tree));   // T458: its drawn shape for the pick
			TreeParams farParams = tp;   // the level of detail of the far trees: the same silhouette, half the leaf cards
			farParams.Detail = 0;
			m_TreeVariantsFar.push_back(m_TreesGpu->Create(farParams));
			GB_CLIENT_INFO("tree variant {}: {} triangles, {} far", m_TreeVariants.size() - 1, m_TreeVariants.back()->TriangleCount, m_TreeVariantsFar.back()->TriangleCount);
		}
		for (const TreeParams& tp : world->UndergrowthRecipes)
		{
			m_UndergrowthVariants.push_back(m_TreesGpu->Create(tp));
			GB_CLIENT_INFO("undergrowth variant {}: {} triangles", m_UndergrowthVariants.size() - 1, m_UndergrowthVariants.back()->TriangleCount);
		}
		if (!world->Undergrowth.empty()) GB_CLIENT_INFO("undergrowth: {} shrubs, trunks and stumps", world->Undergrowth.size());
		for (const RockParams& rp : world->RockRecipes)
			m_RockVariants.push_back(RocksGpu::Create(rp));

		// The water is drawn from the terrain's own WaterField: the surfaces and how they look come from GB/World/Water.
		m_Lake = MakeLakeSurface(terrain->Water());
		if (m_Lake) scene.Water.push_back(m_Lake.get());
		m_MoreLakes = MakeMoreLakeSurfaces(terrain->Water());   // the lakes a terrain graph filled (lake_fill, TERRENO_V5 E1), one surface each
		for (const auto& lake : m_MoreLakes) scene.Water.push_back(lake.get());
		m_River = MakeRiverSurface(terrain->Water());
		if (m_River) scene.Water.push_back(m_River.get());
		m_MoreRivers = MakeMoreRiverSurfaces(terrain->Water());   // its tributaries and its delta's branches
		for (const auto& river : m_MoreRivers) scene.Water.push_back(river.get());
		// an island's sea goes on past the map to the horizon: a wide grid round it, its hole the map (the lake mesh draws the sea on the map)
		if (!NoSurroundings) m_SeaHorizon = MakeSeaHorizonSurface(terrain->Water(), terrain->GetHeightmap().GetMin(), terrain->GetHeightmap().GetMax());
		if (m_SeaHorizon) scene.Water.push_back(m_SeaHorizon.get());
		if (!terrain->Water().Lakes().empty())   // T105: the same lakes as one mesh on the terrain grid, for the renderer to take (GetLakeMesh)
		{
			const auto t0 = std::chrono::steady_clock::now();
			auto lakeMesh = std::make_shared<LakeMesh>(BuildLakeMesh(terrain->Water(), terrain->GetHeightmap()));
			const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
			GB_CLIENT_INFO("lake mesh: {} lakes, {} vertices, {} triangles in {:.1f} ms", lakeMesh->Bodies.size(), lakeMesh->Vertices.size(), lakeMesh->TriangleCount(), ms);
			m_LakeMesh = std::move(lakeMesh);
			scene.Lakes = m_LakeMesh;   // T138: the renderer draws the lakes from it (and skips their discs)
		}
		BuildFish(desc.Seed);
		if (!NoSurroundings) BuildBackdropLand(scene);
		{
			std::vector<RiverFall> falls;   // (of every river)
			for (const RiverData* river : m_Terrain->Water().Rivers()) falls.insert(falls.end(), river->Falls.begin(), river->Falls.end());
			if (!falls.empty())
			{
				m_FallMist = std::make_unique<WaterfallMist>(falls, desc.Seed);
				GB_CLIENT_INFO("waterfalls: {} on the rivers", falls.size());
			}
		}
		scene.Env.ShadowRadius = 70.0f;
		GB_CLIENT_INFO("World built: {} trees, {} rocks, {} grass blades{}{}{}{}", world->Trees.size(), world->Rocks.size(), GrassBlades(),
			terrain->HasLake() ? ", lake" : "", m_MoreLakes.empty() ? std::string() : ", " + std::to_string(m_MoreLakes.size()) + " more lakes",
			terrain->GetRiver() ? ", river" : "", m_MoreRivers.empty() ? std::string() : " and " + std::to_string(m_MoreRivers.size()) + " more");
	}

	// ---- the land past the map's edge: ranges, hills or mesas by the land at the nearest edge; round a sea world, islands out to the horizon
	void WorldInstance::BuildBackdropLand(Scene& scene)
	{
		const WorldDesc& desc = m_World->Desc;
		const bool sea = IsSeaWorld(desc.Type);
		if (sea && !m_SeaHorizon) return;
		const auto t0 = std::chrono::steady_clock::now();
		const Heightmap& hm = m_Terrain->GetHeightmap();
		BackdropDesc bd;
		bd.Min = hm.GetMin(); bd.Max = hm.GetMax();
		bd.Seed = desc.Seed * 977u + 5u;
		bd.Reach = 1100.0f;   // (the camera's far plane is 1500 m)
		bd.Cells = 240;
		bd.ColourSize = 384;
		const Terrain* terrain = m_Terrain.get();
		const GeneratedWorld* world = m_World.get();
		const glm::vec2 lo = bd.Min + glm::vec2(1.0f), hi = bd.Max - glm::vec2(1.0f);
		bd.EdgeHeight = [terrain, lo, hi](float x, float z) { return terrain->GetHeight(std::clamp(x, lo.x, hi.x), std::clamp(z, lo.y, hi.y)); };
		const WorldType type = desc.Type;
		if (sea) bd.SeaLevel = m_SeaHorizon->Position.y;
		bd.ShapeAt = [world, type, &desc](float x, float z) -> BackdropShape
		{
			switch (type)
			{
			case WorldType::Island:
			case WorldType::Archipelago: { BackdropShape s; s.Islets = 1.0f; return s; }
			case WorldType::Desert:   // mesas; east, the canyon country goes on: its plateau and its gorge
			{
				BackdropShape s;
				s.Canyon = glm::smoothstep(0.15f * desc.Size + 40.0f, 0.15f * desc.Size + 100.0f, x);
				s.Mesas = 1.0f - s.Canyon;
				return s;
			}
			case WorldType::Alpine: return { 1.0f, 0.0f, 0.0f };
			case WorldType::Temperate: return { 0.3f, 0.7f, 0.0f };
			default:
			{
				const ClimateSample c = world->ClimateAt(x, z);
				BackdropShape s;
				s.Peaks = c.Of(ClimateZone::Taiga);
				s.Hills = c.Of(ClimateZone::Temperate) + c.Of(ClimateZone::Wetland) + c.Of(ClimateZone::Tundra);
				s.Mesas = c.Of(ClimateZone::Desert) + c.Of(ClimateZone::Steppe);
				s.Bare = c.Of(ClimateZone::Tundra);
				return s;
			}
			}
		};
		if (type == WorldType::Desert)
		{
			bd.Sand = { 0.62f, 0.46f, 0.3f };
			bd.Bed = { 0.36f, 0.17f, 0.09f };   // (the map's sandstone walls are dark: the far ones as dark, before the haze)
			bd.Cells = 420; bd.ColourSize = 1024;   // (the gorge's walls are sheer: a finer grid and colour)
			const uint32_t seed = desc.Seed;
			bd.Gorge = [seed](float x, float z) { return TerrainNoise::CanyonGorge({ x, z }, seed); };
			// the plateau's and the gorge's heights where the canyon country meets the east edge
			float top = -1e9f, floor = 1e9f;
			for (float z = bd.Min.y + 2.0f; z < bd.Max.y - 2.0f; z += 2.0f)
			{
				const float h = terrain->GetHeight(bd.Max.x - 2.0f, z);
				top = std::max(top, h);
				if (bd.Gorge(bd.Max.x - 2.0f, z) > 0.9f) floor = std::min(floor, h);
			}
			bd.PlateauTop = top;
			bd.GorgeFloor = floor < 1e8f ? floor : top - 50.0f;
		}
		bd.StrataContrast = type == WorldType::Desert ? 1.0f : type == WorldType::Continent ? 0.4f : 0.15f;
		Backdrop land = BuildBackdrop(bd);
		if (land.Mesh.Empty()) return;
		m_BackdropMesh = std::make_unique<Mesh>(land.Mesh.Vertices, land.Mesh.Indices);
		m_BackdropColour = std::make_unique<Texture2D>(land.Colour, TextureEncoding::SRGB);
		m_BackdropStrata = std::make_unique<Texture2D>(land.Strata, TextureEncoding::SRGB);
		RenderObject o;
		o.MeshPtr = m_BackdropMesh.get();
		o.Mat.Albedo = glm::vec3(0.95f);
		o.Mat.Roughness = 0.92f;
		o.Mat.HeightScale = 0.0f;
		o.Mat.CavityStrength = 0.0f;
		o.Mat.AlbedoMap = m_BackdropStrata.get();
		o.Mat.MacroMap = m_BackdropColour.get();
		o.Mat.MacroRect = land.ColourRect;
		scene.Objects.push_back(std::move(o));
		GB_CLIENT_INFO("backdrop: {} triangles in {:.0f} ms", land.Mesh.Triangles(),
			std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
	}

	// ---- fish
	namespace
	{
		// One fish a metre long along +X, nose at +0.5: a flattened body, a forked tail fin and a dorsal fin (scaled by its school's Length).
		MeshData FishMesh(uint32_t seed, float deep)
		{
			MeshData fish = ProcMesh::Blob({ 0.5f, 0.15f * deep, 0.07f }, 2, 0.04f, seed);
			fish.Append(ProcMesh::Blob({ 0.12f, 0.13f * deep, 0.012f }, 1, 0.0f, seed + 1u),
				glm::rotate(glm::translate(glm::mat4(1.0f), { -0.54f, 0.04f, 0.0f }), glm::radians(30.0f), glm::vec3(0, 0, 1)));
			fish.Append(ProcMesh::Blob({ 0.12f, 0.13f * deep, 0.012f }, 1, 0.0f, seed + 2u),
				glm::rotate(glm::translate(glm::mat4(1.0f), { -0.54f, -0.04f, 0.0f }), glm::radians(-30.0f), glm::vec3(0, 0, 1)));
			fish.Append(ProcMesh::Blob({ 0.16f, 0.07f * deep, 0.01f }, 1, 0.0f, seed + 3u), glm::translate(glm::mat4(1.0f), { -0.02f, 0.13f * deep, 0.0f }));
			fish.ComputeTangents();
			return fish;
		}

		glm::mat4 At(const glm::vec3& p, float rollDeg = 0.0f, float yawDeg = 0.0f, float pitchDeg = 0.0f)
		{
			glm::mat4 m = glm::translate(glm::mat4(1.0f), p);
			m = glm::rotate(m, glm::radians(yawDeg), glm::vec3(0, 1, 0));
			m = glm::rotate(m, glm::radians(pitchDeg), glm::vec3(0, 0, 1));
			return glm::rotate(m, glm::radians(rollDeg), glm::vec3(1, 0, 0));
		}

		// A dolphin a metre long (scaled by its pod's Length): a long body, a beak, a dorsal fin swept back, flippers and horizontal flukes.
		MeshData DolphinMesh(uint32_t seed)
		{
			MeshData d = ProcMesh::Blob({ 0.5f, 0.1f, 0.095f }, 2, 0.02f, seed);
			d.Append(ProcMesh::Blob({ 0.09f, 0.03f, 0.03f }, 1, 0.0f, seed + 1u), At({ 0.5f, -0.02f, 0.0f }));
			d.Append(ProcMesh::Blob({ 0.07f, 0.09f, 0.012f }, 1, 0.0f, seed + 2u), At({ -0.04f, 0.12f, 0.0f }, 0.0f, 0.0f, -35.0f));
			for (float s : { -1.0f, 1.0f })
			{
				d.Append(ProcMesh::Blob({ 0.07f, 0.01f, 0.04f }, 1, 0.0f, seed + 3u), At({ 0.22f, -0.06f, 0.09f * s }, 25.0f * s, 30.0f * s));
				d.Append(ProcMesh::Blob({ 0.06f, 0.01f, 0.1f }, 1, 0.0f, seed + 4u), At({ -0.52f, 0.0f, 0.06f * s }, 0.0f, 25.0f * s));
			}
			d.ComputeTangents();
			return d;
		}

		// A sea turtle a metre long: a domed shell, a head, four flippers (the front ones long).
		MeshData TurtleMesh(uint32_t seed)
		{
			MeshData t = ProcMesh::Blob({ 0.4f, 0.13f, 0.33f }, 2, 0.08f, seed, -0.4f);
			t.Append(ProcMesh::Blob({ 0.1f, 0.07f, 0.075f }, 1, 0.02f, seed + 1u), At({ 0.45f, 0.0f, 0.0f }));
			for (float s : { -1.0f, 1.0f })
			{
				t.Append(ProcMesh::Blob({ 0.24f, 0.015f, 0.07f }, 1, 0.0f, seed + 2u), At({ 0.2f, -0.02f, 0.38f * s }, 0.0f, -35.0f * s));
				t.Append(ProcMesh::Blob({ 0.1f, 0.015f, 0.06f }, 1, 0.0f, seed + 3u), At({ -0.36f, -0.02f, 0.22f * s }, 0.0f, 30.0f * s));
			}
			t.ComputeTangents();
			return t;
		}

		// A gull in metres: a white body and head, a short tail, the wings `flap` degrees up (negative: down) from level.
		MeshData GullMesh(float flap)
		{
			MeshData g = ProcMesh::Blob({ 0.2f, 0.065f, 0.065f }, 1, 0.0f, 3u);
			g.Append(ProcMesh::Blob({ 0.06f, 0.055f, 0.05f }, 1, 0.0f, 4u), At({ 0.2f, 0.04f, 0.0f }));
			g.Append(ProcMesh::Box({ 0.12f, 0.012f, 0.1f }), At({ -0.22f, 0.0f, 0.0f }));
			for (float s : { -1.0f, 1.0f })
			{
				// the inner wing from the shoulder, the outer bent a little more
				const glm::mat4 inner = At({ 0.03f, 0.03f, 0.0f }, -flap * s);
				g.Append(ProcMesh::Box({ 0.17f, 0.012f, 0.34f }), inner * At({ 0.0f, 0.0f, 0.18f * s }));
				g.Append(ProcMesh::Box({ 0.11f, 0.01f, 0.32f }), inner * At({ 0.0f, 0.0f, 0.34f * s }, -0.6f * flap * s) * At({ -0.03f, 0.0f, 0.16f * s }, 0.0f, 12.0f * s));
			}
			g.ComputeTangents();
			return g;
		}
	}

	void WorldInstance::BuildFish(uint32_t seed)
	{
		m_FishSchools = PlanFishSchools(*m_Terrain, FishSchoolRules{}, seed, m_World ? m_World->Probe() : HabitatProbe{});   // (each kind in its water)
		m_FishTime = 0.0;
		struct Colour { glm::vec3 Albedo; float Metallic, Roughness, Deep; };
		const std::vector<Colour> colours[kFishKinds] = {
			{ { { 1.0f, 0.78f, 0.08f }, 0.0f, 0.4f, 1.5f }, { { 0.12f, 0.42f, 0.95f }, 0.1f, 0.35f, 1.3f }, { { 1.0f, 0.42f, 0.12f }, 0.0f, 0.4f, 1.2f }, { { 0.2f, 0.85f, 0.75f }, 0.1f, 0.35f, 1.0f } },   // reef
			{ { { 0.72f, 0.76f, 0.8f }, 0.65f, 0.28f, 1.0f }, { { 0.45f, 0.55f, 0.65f }, 0.5f, 0.32f, 1.1f } },   // open water: silver
			{ { { 0.42f, 0.47f, 0.28f }, 0.15f, 0.45f, 1.1f }, { { 0.55f, 0.5f, 0.35f }, 0.15f, 0.45f, 1.0f } },  // lake: olive and bronze
			{ { { 0.48f, 0.52f, 0.58f }, 0.1f, 0.3f, 1.0f } },                                                   // dolphin: grey
			{ { { 0.38f, 0.36f, 0.22f }, 0.0f, 0.55f, 1.0f }, { { 0.45f, 0.33f, 0.2f }, 0.0f, 0.55f, 1.0f } },   // turtle: olive and brown shells
			{ { { 0.52f, 0.5f, 0.4f }, 0.3f, 0.4f, 1.2f }, { { 0.6f, 0.48f, 0.42f }, 0.25f, 0.4f, 1.1f } },     // trout: speckled grey-olive and a pinkish flank
		};
		for (int k = 0; k < kFishKinds; ++k)
			for (size_t c = 0; c < colours[k].size(); ++c)
			{
				const Colour& col = colours[k][c];
				const uint32_t s = seed + static_cast<uint32_t>(k * 16 + c);
				const FishKind kind = static_cast<FishKind>(k);
				const MeshData data = kind == FishKind::Dolphin ? DolphinMesh(s) : kind == FishKind::Turtle ? TurtleMesh(s) : FishMesh(s, col.Deep);
				FishLook look;
				look.Body = std::make_unique<Mesh>(data.Vertices, data.Indices);
				look.Mat.Albedo = col.Albedo;
				look.Mat.Metallic = col.Metallic;
				look.Mat.Roughness = col.Roughness;
				look.Mat.HeightScale = 0.0f;
				m_FishLooks[k].push_back(std::move(look));
			}
		int kinds[kFishKinds] = {};
		for (const FishSchool& s : m_FishSchools) ++kinds[static_cast<int>(s.Kind)];
		GB_CLIENT_INFO("fish: {} schools ({} reef, {} open water, {} lake, {} trout), {} dolphin pods, {} turtles", m_FishSchools.size() - kinds[3] - kinds[4], kinds[0], kinds[1], kinds[2], kinds[5], kinds[3], kinds[4]);
		m_Birds = PlanGullFlocks(*m_Terrain, SeaBirdRules{}, seed);
		const std::vector<BirdFlock> land = PlanLandBirds(*m_Terrain, LandBirdRules{}, seed, m_World ? m_World->Probe() : HabitatProbe{});
		m_Birds.insert(m_Birds.end(), land.begin(), land.end());
		const glm::vec3 plumage[kBirdKinds] = { { 0.92f, 0.92f, 0.94f }, { 0.05f, 0.05f, 0.06f }, { 0.48f, 0.5f, 0.56f }, { 0.34f, 0.22f, 0.12f }, { 0.16f, 0.13f, 0.11f }, { 0.6f, 0.63f, 0.68f } };
		const float flaps[3] = { -25.0f, 5.0f, 35.0f };
		for (int k = 0; k < kBirdKinds; ++k)
			for (int f = 0; f < 3; ++f)
			{
				const MeshData data = GullMesh(flaps[f]);
				m_BirdLooks[k][f].Body = std::make_unique<Mesh>(data.Vertices, data.Indices);
				m_BirdLooks[k][f].Mat.Albedo = plumage[k];
				m_BirdLooks[k][f].Mat.Roughness = k == static_cast<int>(BirdKind::Crow) ? 0.45f : 0.7f;
				m_BirdLooks[k][f].Mat.HeightScale = 0.0f;
			}
		int flocks[kBirdKinds] = {};
		for (const BirdFlock& b : m_Birds) ++flocks[static_cast<int>(b.Kind)];
		GB_CLIENT_INFO("birds: {} flocks of gulls, {} of crows, {} of pigeons, {} eagles' rounds, {} of vultures, {} herons' rounds", flocks[0], flocks[1], flocks[2], flocks[3], flocks[4], flocks[5]);
	}

	void WorldInstance::ApplyLocalAir(Scene& scene, const glm::vec3& at, float hours) const
	{
		if (!m_World) return;
		const bool desertWorld = m_World->Desc.Type == WorldType::Desert;
		if (!desertWorld && !m_World->HasClimate()) return;
		const ClimateSample c = desertWorld ? ClimateSample{} : m_World->ClimateAt(at.x, at.z);
		const float marsh = desertWorld ? 0.0f : c.Of(ClimateZone::Wetland);
		const float desert = desertWorld ? 1.0f : std::min(c.Of(ClimateZone::Desert) + 0.6f * c.Of(ClimateZone::Steppe), 1.0f);   // (the steppe's dust too)
		Environment& env = scene.Env;
		if (marsh > 0.01f)
		{
			// the mist lies in the hollows (a steep fall with height) and lifts as the day warms
			const float h = std::fmod(hours, 24.0f);
			const float dawn = glm::smoothstep(4.0f, 6.5f, h) * (1.0f - glm::smoothstep(9.0f, 12.0f, h));
			const float mist = marsh * (0.55f + 0.45f * dawn);
			env.FogDensity = std::max(env.FogDensity, 0.024f * mist);
			env.FogHeightFalloff = glm::mix(env.FogHeightFalloff, 0.04f, mist);
			const float lum = glm::dot(env.FogColor, glm::vec3(0.3f, 0.55f, 0.15f));
			env.FogColor = glm::mix(env.FogColor, lum * glm::vec3(0.98f, 1.04f, 0.84f), 0.8f * mist);   // (greenish, not the sky's blue)
		}
		const float taiga = desertWorld ? 0.0f : c.Of(ClimateZone::Taiga) * (1.0f - glm::smoothstep(0.1f, 0.4f, marsh)), tundra = desertWorld ? 0.0f : c.Of(ClimateZone::Tundra);   // (the marsh's own mist wins)
		if (taiga > 0.01f)   // the taiga: a cold, damp air, blue-grey haze between the trunks, the light held low
		{
			env.FogDensity = std::max(env.FogDensity, 0.009f * taiga);
			const float lum = glm::dot(env.FogColor, glm::vec3(0.3f, 0.55f, 0.15f));
			env.FogColor = glm::mix(env.FogColor, lum * glm::vec3(0.9f, 0.98f, 1.06f), 0.6f * taiga);
			env.Exposure *= 1.0f + 0.1f * taiga;   // (the biome bench: the paintings' taiga is a grey, open light, L 43; held low it read 28)
		}
		if (tundra > 0.01f)   // the tundra: the open snow-light of the north, pale and even
		{
			env.Exposure *= 1.0f + 0.22f * tundra;   // (the bench: the paintings' tundra is pale, L 70)
			env.FogColor = glm::mix(env.FogColor, glm::vec3(glm::dot(env.FogColor, glm::vec3(0.3f, 0.55f, 0.15f))) * 1.08f, 0.5f * tundra);
		}
		// the temperate country and the steppe in their paintings' light (the bench: a little brighter; the savanna golden at the horizon)
		const float temperate = desertWorld ? 0.0f : c.Of(ClimateZone::Temperate), steppe = desertWorld ? 0.0f : c.Of(ClimateZone::Steppe);
		if (temperate > 0.01f) env.Exposure *= 1.0f + 0.1f * temperate;
		if (steppe > 0.01f)
		{
			env.Exposure *= 1.0f + 0.18f * steppe;
			env.SkyHorizon = glm::mix(env.SkyHorizon, env.SkyHorizon * glm::vec3(1.18f, 1.06f, 0.78f), 0.7f * steppe);
			env.FogColor = glm::mix(env.FogColor, env.FogColor * glm::vec3(1.12f, 1.02f, 0.84f), 0.6f * steppe);
			// the warm steppe is the savanna: its painting's whole sky is a hazy gold, the blue only high up and pale
			const float savanna = steppe * glm::smoothstep(0.55f, 0.75f, c.Temperature);
			if (savanna > 0.01f)
			{
				env.SkyHorizon = glm::mix(env.SkyHorizon, env.SkyHorizon * glm::vec3(1.14f, 1.04f, 0.8f), savanna);
				const float top = glm::dot(env.SkyTop, glm::vec3(0.3f, 0.55f, 0.15f));
				env.SkyTop = glm::mix(env.SkyTop, top * glm::vec3(1.08f, 1.02f, 0.86f), 0.55f * savanna);
				env.FogColor = glm::mix(env.FogColor, env.FogColor * glm::vec3(1.08f, 1.0f, 0.82f), 0.6f * savanna);
				env.FogDensity = std::max(env.FogDensity, 0.0016f * savanna);   // (the dry season's dust: the far mesas fade into the gold)
			}
		}
		if (desert > 0.01f)
		{
			env.FogDensity = std::max(env.FogDensity, 0.0013f * desert);
			env.FogColor = glm::mix(env.FogColor, env.FogColor * glm::vec3(1.1f, 0.98f, 0.82f), 0.7f * desert);   // (dust in the air: a warm haze)
			env.SkyHorizon = glm::mix(env.SkyHorizon, env.SkyHorizon * glm::vec3(1.16f, 1.04f, 0.8f), 0.7f * desert);   // (and a cream horizon)
			env.SkyTop = glm::mix(env.SkyTop, env.SkyTop * glm::vec3(1.06f, 1.02f, 0.88f), 0.5f * desert);
		}
	}

	void WorldInstance::AddUndergrowth(Scene& scene) const
	{
		if (!m_World) return;
		constexpr float kReach = 140.0f;   // metres: past this the shrubs are lost in the grass and the haze (and the macro map paints the wood)
		for (size_t i = 0; i < m_World->Undergrowth.size(); ++i)
		{
			const TreePlacement& pl = m_World->Undergrowth[i];
			if (UndergrowthGone(i)) continue;   // (made a resource node: drawn as that)
			const size_t variant = static_cast<size_t>(pl.Variant);
			if (variant >= m_UndergrowthVariants.size()) continue;
			const glm::vec2 d(pl.Position.x - m_Viewer.x, pl.Position.z - m_Viewer.z);
			if (glm::dot(d, d) > kReach * kReach) continue;
			if (TroddenAt(pl.Position.x, pl.Position.z) > 0.5f) continue;   // (none on the clans' paths, fields and building plots)
			m_UndergrowthVariants[variant]->AddToScene(scene, pl.Position, pl.Yaw, pl.Scale, kReach);
		}
	}

	void WorldInstance::AddWaterfalls(Scene& scene, float dt)
	{
		if (!m_FallMist) return;
		m_FallMist->SetWind(scene.Env.Wind);
		m_FallMist->Update(dt, m_Viewer);
		m_FallMist->AddToScene(scene);
	}

	void WorldInstance::AddFish(Scene& scene, float dt)
	{
		m_FishTime += static_cast<double>(dt);
		if (!ShowFish) return;
		const glm::vec2 viewer(m_Viewer.x, m_Viewer.z);
		std::vector<BirdPose> birds;
		for (const BirdFlock& f : m_Birds)
		{
			if (glm::distance(viewer, f.Centre) > 2.0f * kFishDistance + f.Radius) continue;
			const float scale[kBirdKinds] = { 1.0f, 0.85f, 0.65f, 2.1f, 2.3f, 1.4f };   // (the gull's mesh, made bigger or smaller: wingspans of about 1.3, 1.1, 0.85, 2.7, 3 and 1.8 m)
			const float size = scale[static_cast<int>(f.Kind)];
			birds.clear();
			PoseFlock(f, m_FishTime, birds);
			for (const BirdPose& p : birds)
			{
				const FishLook& look = m_BirdLooks[static_cast<int>(f.Kind)][p.Flap > 0.33f ? 2 : p.Flap < -0.33f ? 0 : 1];
				RenderObject o;
				o.MeshPtr = look.Body.get();
				o.Mat = look.Mat;
				o.Instanced = true;
				o.BoundingRadius = 0.7f * size;
				o.MaxDistance = 2.0f * kFishDistance;
				glm::mat4 m = glm::translate(glm::mat4(1.0f), p.Position);
				m = glm::rotate(m, p.Yaw, glm::vec3(0, 1, 0));
				o.Transform = glm::scale(glm::rotate(m, p.Bank, glm::vec3(1, 0, 0)), glm::vec3(size));
				scene.Objects.push_back(std::move(o));
			}
		}
		for (size_t si = 0; si < m_FishSchools.size(); ++si)
		{
			const FishSchool& s = m_FishSchools[si];
			if (glm::distance(viewer, s.Home) > kFishDistance + s.Radius) continue;
			const float full = si < FishFullness.size() ? std::clamp(FishFullness[si], 0.0f, 1.0f) : 1.0f;   // T411: its fishing spot fished empty
			if (full <= 0.0f) continue;
			const std::vector<FishLook>& looks = m_FishLooks[static_cast<int>(s.Kind)];
			if (looks.empty()) continue;
			const FishLook& look = looks[s.Seed % looks.size()];
			m_FishPoses.clear();
			PoseSchool(s, m_FishTime, m_FishPoses);
			if (full < 1.0f) m_FishPoses.resize(static_cast<size_t>(std::max(1.0f, std::ceil(full * static_cast<float>(m_FishPoses.size())))));
			for (const FishPose& p : m_FishPoses)
			{
				RenderObject o;
				o.MeshPtr = look.Body.get();
				o.Mat = look.Mat;
				o.Instanced = true;
				o.BoundingRadius = 0.6f;
				o.MaxDistance = kFishDistance;
				// nose along its heading, a little up or down, the body swinging with the tail beat
				glm::mat4 m = glm::translate(glm::mat4(1.0f), p.Position);
				m = glm::rotate(m, p.Yaw + 0.12f * p.Beat, glm::vec3(0, 1, 0));
				m = glm::rotate(m, p.Pitch, glm::vec3(0, 0, 1));
				o.Transform = glm::scale(m, glm::vec3(s.Length));
				scene.Objects.push_back(std::move(o));
			}
		}
	}

	WaterSurface* WorldInstance::Sea()
	{
		// MakeMoreLakeSurfaces made one surface per present lake of MoreLakes(), in order: the sea's is the one at its place among them
		if (!m_Terrain) return nullptr;
		size_t k = 0;
		for (const LakeBody& body : m_Terrain->Water().MoreLakes())
		{
			if (!body.Present) continue;
			if (body.Sea) return k < m_MoreLakes.size() ? m_MoreLakes[k].get() : nullptr;
			++k;
		}
		return nullptr;
	}
}
