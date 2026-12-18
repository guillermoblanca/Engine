#pragma once
#include "GB/Effects/WaterfallMist.h"
#include "GB/Game/Entity.h"
#include "GB/Renderer/GrassGpu.h"
#include "GB/Renderer/Renderer.h"
#include "GB/Renderer/RocksGpu.h"
#include "GB/Renderer/TerrainGpu.h"
#include "GB/Renderer/TreesGpu.h"
#include "GB/World/FishSchools.h"
#include "GB/World/Birds.h"
#include "GB/World/Grass.h"
#include "GB/World/Rocks.h"
#include "GB/World/Terrain.h"
#include "GB/World/Trees.h"
#include "GB/World/Water.h"
#include "GB/World/Water/LakeMesh.h"
#include "GB/World/WorldGen.h"
#include <functional>
#include <memory>
#include <vector>

namespace GB::Editor
{
	// A generated world turned into renderable things: terrain, grass, lake and river water, plus the tree and rock
	// recipes. The individual trees and rocks are not drawn from here: the editor makes an entity for each
	// (see SceneEditor::PopulateEnvironment), so they can be selected, moved and deleted, and draws them through AddProp.
	// It owns every GPU resource the scene refers to, so reset it only after the scene stopped using them.
	class WorldInstance
	{
	public:
		void Build(const WorldDesc& desc, Scene& scene);
		void Build(GeneratedWorld&& world, Scene& scene);
		void Clear(Scene& scene);
		bool IsBuilt() const { return m_World != nullptr; }
		// How many worlds this instance has built: what reads the world (a site chooser holding its terrain) is renewed when it changes, also when
		// the new world is the same seed again at the same address.
		uint64_t BuildCount() const { return m_BuildCount; }

		const GeneratedWorld& World() const { return *m_World; }
		Terrain& GetTerrain() { return *m_Terrain; }
		TerrainGpu& GetTerrainGpu() { return *m_TerrainGpu; }   // its mesh, textures and material (the macro map the trails tint)
		WaterSurface* Lake() { return m_Lake.get(); }
		WaterSurface* River() { return m_River.get(); }
		WaterSurface* Sea();                                    // the sea's surface (an island's), or null
		WaterSurface* SeaHorizon() { return m_SeaHorizon.get(); }   // the sea round the map out to the horizon, or null
		// T105: every lake of the terrain's WaterField (the main one first, then lake_fill's) as one mesh on the terrain grid, its triangles only
		// on the lakes' cells and a skirt under the ground (GB/World/Water/LakeMesh.h), for the renderer to draw in one call instead of a disc
		// per lake. Null without lakes. Built with the world; the disc surfaces (Lake(), scene.Water) stay until the renderer changes over.
		// Shared and immutable, as WaterSurface::Geometry: a renderer may key its GPU buffers on it.
		const std::shared_ptr<const LakeMesh>& GetLakeMesh() const { return m_LakeMesh; }
		size_t TreeCount() const { return m_World ? m_World->Trees.size() : 0; }
		size_t RockCount() const { return m_World ? m_World->Rocks.size() : 0; }
		size_t GrassBlades() const { return m_Grass ? m_Grass->GetBladeCount() : 0; }
		// Draws one tree or rock entity (the EntityRenderer's prop builder). False when the variant does not exist.
		bool AddProp(const PropComponent& prop, const glm::mat4& world, Scene& scene) const;
		// Local bounding sphere of a prop, for picking.
		bool PropBounds(const PropComponent& prop, glm::vec3& center, float& radius) const;
		// T458: a ray (o + t d) against a tree entity as AddProp draws it (its place, turn and size; not one AddProp leaves out far away): its
		// trunk, branches, leaf cards and cut ends filled into cells of a few hand widths (the variant's TreePickGrid), the first cell it enters.
		// False: not a tree with a variant. `hit` false: it passes the tree or the tree is not drawn; else `t` (units of d)
		bool RayHitTree(const PropComponent& prop, const glm::mat4& world, const glm::vec3& o, const glm::vec3& d, bool& hit, float& t) const;
		// T458: how far from its foot a prop reaches at size 1, the far trees' drawn size included (0: no such variant): the pick's cheap test
		float PropReach(const PropComponent& prop) const;
		std::function<float(float, float)> GroundFunction() const { return m_Terrain ? m_Terrain->MakeGroundFunction(true) : nullptr; }
		// Keeps the grass field around the camera (a world can be much bigger than the field). Call once a frame before drawing.
		void FollowCamera(const glm::vec3& position);
		// Ground trodden by people, where the grass grows short and thin or not at all: a clearing (full `strength` within `inner` metres, none past
		// `outer`) or a path between two points `width` wide. Call RegrowGrass once they are all added.
		void AddClearing(const glm::vec2& at, float inner, float outer, float strength);
		void AddPath(const glm::vec2& from, const glm::vec2& to, float width, float strength);
		void RegrowGrass() { if (m_Grass) m_Grass->Regrow(); }
		float TroddenAt(float x, float z) const;   // 0 = untouched, 1 = bare
		// T5c (TrailsView.cpp): the clans' trails, 0..1 at a place: how much grass they take away (TroddenAt) and how much of the undergrowth's cost
		// they take away for the navigation (PlayerMode::SyncNavigation reads TrailEase). Unset: none.
		std::function<float(float, float)> TrailTrodden, TrailEase;
		// T332 (TrailsView.cpp): the ground under the clans' fields and under the buildings and sites, 0..1: no grass grows there (TroddenAt). Unset: none.
		std::function<float(float, float)> GroundCleared;
		bool RegrowGrassAreas(const std::vector<glm::vec4>& rects) { return m_Grass && m_Grass->RegrowAreas(rects); }
		// The schools of fish of the world's still water (GB/World/FishSchools.h), planned with the world: each frame AddFish moves them on by `dt`
		// and adds the fish near the camera (FollowCamera) to the scene, instanced by kind and colour.
		void AddFish(Scene& scene, float dt);
		// The undergrowth near the viewer (GeneratedWorld::Undergrowth: shrubs, fallen trunks, stumps), each frame: visual only, not entities.
		void AddUndergrowth(Scene& scene) const;
		// One of it taken away (a fallen trunk or a shrub made a resource node: Felling.h, EditorApp::SceneScenery), till the next Build.
		void HideUndergrowth(size_t index) { if (m_World && index < m_World->Undergrowth.size()) { m_UndergrowthGone.resize(m_World->Undergrowth.size(), 0); m_UndergrowthGone[index] = 1; } }
		bool UndergrowthGone(size_t index) const { return index < m_UndergrowthGone.size() && m_UndergrowthGone[index]; }
		// The air of the climate zone at `at` (a continent's zones, a desert world's dust; nothing elsewhere), on top of the sky and the weather each frame: the marsh's
		// low green mist, thickest at dawn (`hours`), the taiga's cold blue haze and low light, the tundra's pale snow-light, and the desert's and the steppe's warm haze and cream horizon. Visual only.
		void ApplyLocalAir(Scene& scene, const glm::vec3& at, float hours) const;
		// The spray and mist at the foot of the river's waterfalls (GB/Effects/WaterfallMist.h), near the camera (FollowCamera): moved on by `dt`
		// and added to the scene each frame.
		void AddWaterfalls(Scene& scene, float dt);
		const std::vector<FishSchool>& FishSchools() const { return m_FishSchools; }
		const std::vector<BirdFlock>& Birds() const { return m_Birds; }   // gulls over the coast, crows, pigeons and eagles over the land (GB/World/Birds.h)
		bool ShowFish = true;
		// T411: how full each school's fishing spot is (by school, 0..1; FishingSites.h): a school whose spot was fished empty shows fewer fish,
		// none at 0. Empty or shorter than the schools: full. Visual only.
		std::vector<float> FishFullness;
		// The land and the sea past the map's edge (the backdrop, the sea's horizon) are not built: the chunks of a large world's plan stand
		// there (PlanWorldView). Read by the next Build.
		bool NoSurroundings = false;
		// How far its trees are drawn: all of them to TreeReach; with ThinReach or SparseReach above it, one in 3 to ThinReach and one in 8 to
		// SparseReach, bigger (the plan world's chunks round it draw theirs so: PlanWorldView)
		float TreeReach = 340.0f, ThinReach = 0.0f, SparseReach = 0.0f;

	private:
		float WaterLevelAt(float x, float z) const;
		void BuildFish(uint32_t seed);

		std::unique_ptr<GeneratedWorld> m_World;
		std::unique_ptr<WaterfallMist> m_FallMist;
		std::unique_ptr<Terrain> m_Terrain;
		std::unique_ptr<TerrainGpu> m_TerrainGpu;   // after m_Terrain: destroyed before it
		std::unique_ptr<TreesGpu> m_TreesGpu;   // the bark and leaf textures every variant below points at: destroyed after them
		std::vector<std::unique_ptr<TreeGpu>> m_TreeVariants;
		std::vector<std::unique_ptr<TreeGpu>> m_UndergrowthVariants;   // GeneratedWorld::UndergrowthRecipes, uploaded
		std::vector<uint8_t> m_UndergrowthGone;   // HideUndergrowth
		std::vector<std::unique_ptr<TreeGpu>> m_TreeVariantsFar;   // the same trees with half the foliage (TreeParams::Detail 0), drawn past kTreeLodDistance
		static constexpr float kTreeLodDistance = 70.0f;
		// T458: a tree variant's drawn shape for the pick: which cells of a grid over its bounds hold any of its triangles (made on the CPU from
		// the same Tree the GPU variant was uploaded from)
		struct TreePickGrid
		{
			glm::vec3 Lo{ 0.0f };
			float Cell = 0.25f;
			glm::ivec3 Size{ 0 };
			std::vector<uint8_t> Solid;   // x fastest, then y, then z
			float Reach = 0.0f;           // the farthest corner of the grid from the foot (unscaled): the ball the cheap test uses
			bool At(int x, int y, int z) const { return Solid[static_cast<size_t>((z * Size.y + y) * Size.x + x)] != 0; }
		};
		static TreePickGrid MakePickGrid(const Tree& tree);
		std::vector<TreePickGrid> m_TreePick;   // one per m_TreeVariants
		float DrawnTreeSize(const glm::vec3& position, float scale) const;   // the size AddProp draws a tree at (0: it leaves it out)
		glm::vec3 m_Viewer{ 0.0f };   // the camera, for the trees' level of detail (FollowCamera)
		std::vector<std::unique_ptr<RockGpu>> m_RockVariants;
		std::unique_ptr<GrassField> m_Grass;
		std::unique_ptr<GrassGpu> m_GrassGpu;   // after m_Grass: destroyed before it
		std::unique_ptr<WaterSurface> m_Lake, m_River;
		std::vector<std::unique_ptr<WaterSurface>> m_MoreLakes;   // WaterField::MoreLakes(), drawn like the lake
		std::vector<std::unique_ptr<WaterSurface>> m_MoreRivers;  // WaterField::MoreRivers(), drawn like the river
		std::unique_ptr<WaterSurface> m_SeaHorizon;               // the sea past the map's edge (MakeSeaHorizonSurface)
		std::unique_ptr<Mesh> m_BackdropMesh;                      // the land past the map's edge (GB/World/Backdrop.h)
		std::unique_ptr<Texture2D> m_BackdropColour, m_BackdropStrata;
		void BuildBackdropLand(Scene& scene);
		std::shared_ptr<const LakeMesh> m_LakeMesh;               // GetLakeMesh
		std::vector<FishSchool> m_FishSchools;
		struct FishLook { std::unique_ptr<Mesh> Body; Material Mat; };
		std::vector<FishLook> m_FishLooks[kFishKinds];   // the colours of each kind (a school takes one by its seed)
		std::vector<FishPose> m_FishPoses;
		std::vector<BirdFlock> m_Birds;
		FishLook m_BirdLooks[kBirdKinds][3];   // each kind's wings down, level, up
		double m_FishTime = 0.0;
		static constexpr float kFishDistance = 110.0f;
		uint64_t m_BuildCount = 0;
		struct Trodden { glm::vec2 A, B; float Inner, Outer, Strength; };   // A == B: a clearing; else a path (Inner: half its width)
		std::vector<Trodden> m_Trodden;
	};
}
