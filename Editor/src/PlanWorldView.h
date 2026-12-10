#pragma once
// Step 2 of docs/SIGUIENTES_PASOS.md: a large world's plan walked in 3D in the editor. The chunks of the plan (GB/Game/PlanWorld.h: each a
// world of the generator on the plan's ground, 512 m) round the camera are built on worker threads, uploaded a few a frame and drawn round
// the map being played (the editor's own world: a map of whole chunks, PlaySite), which they leave out; far ones are dropped. Each chunk
// draws its terrain (its layers, tints and zones), its trees and rocks near the camera, its lakes and rivers; one sea at the plan's level
// (0 m) runs under them all. Coordinates: the editor's are the play map's (local = world - Origin).
#include "GB/Game/NomadMap.h"
#include "GB/Game/PlanFauna.h"
#include "GB/Game/PlanWorld.h"
#include "GB/Renderer/Mesh.h"
#include "GB/Renderer/RocksGpu.h"
#include "GB/Renderer/Scene.h"
#include "GB/Renderer/Texture.h"
#include "GB/Renderer/TerrainGpu.h"
#include "GB/Renderer/TreesGpu.h"
#include "GB/Visual/SceneVisuals.h"
#include "GB/World/Terrain.h"
#include "GB/World/Water.h"
#include <chrono>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace GB::Editor
{
	class PlanWorldView
	{
	public:
		~PlanWorldView();

		// Builds the plan of `seed` and `km` (and reads the biome catalogue): "" or what went wrong. Drops what was open.
		std::string Open(const std::string& assetRoot, uint32_t seed, float km, Scene& scene);
		void Close(Scene& scene);
		bool IsOpen() const { return m_Plan != nullptr; }
		const WorldPlan& Plan() const { return *m_Plan; }
		const WorldBiomeCatalog& Catalog() const { return *m_Catalog; }
		const ChunkDesc& Chunks() const { return m_Chunks; }
		uint32_t Seed() const { return m_Seed; }
		float Km() const { return m_Km; }

		// Where the editor's map stands on the plan (its centre, world metres) and the chunks it covers (not drawn here).
		void SetPlay(const PlaySite& site);
		const PlaySite& Play() const { return m_Play; }
		glm::vec2 Origin() const { return m_Play.Site; }
		glm::vec2 ToWorld(const glm::vec3& local) const { return m_Play.Site + glm::vec2(local.x, local.z); }
		glm::vec3 ToLocal(glm::vec2 world, float y = 0.0f) const { return { world.x - m_Play.Site.x, y, world.y - m_Play.Site.y }; }

		// Each frame: what to build, drop and upload round the camera (editor coordinates), then the chunks into the scene.
		void Update(const glm::vec3& camera);
		void AddToScene(Scene& scene, const glm::vec3& camera);
		// The ground under a point of the plan as the chunks have it (ChunkGroundAt; editor coordinates): for the camera over far chunks.
		float GroundAt(float x, float z) const;

		std::string Status() const;
		// The plan from above (RenderWorldPlan: biomes, relief, water), made on first use (on the GL thread): the editor's map window.
		const Texture2D* MapTexture();
		// Where a pixel of that picture is on the plan (u, v in 0..1, north up) and back.
		glm::vec2 MapToWorld(glm::vec2 uv) const;
		glm::vec2 WorldToMap(glm::vec2 world) const;
		// Two levels of detail: near (to LoadRadius) the chunk's whole world (a sample every 4 m, its trees and rocks); far (to FarRadius) its
		// ground only, a sample every 16 m, no trees (the terrain's colours paint the woods). A far chunk the camera comes near is built again near
		// and the far one goes once the near one is up (and the other way round past DropRadius).
		float LoadRadius = 1100.0f;   // m from the camera to a chunk's nearest point: nearer, its near world is wanted
		float DropRadius = 1500.0f;   // a near one farther than this goes (the far one stands in)
		float FarRadius = 4500.0f;    // far ones to here
		float FarDrop = 5200.0f;
		uint32_t FarResolution = 33;  // samples a side of a far chunk
		uint32_t FarSurfaceMap = 64;  // texels a side of a far chunk's normal and colour maps
		float TreeReach = 380.0f;     // every tree drawn to here
		float ThinReach = 700.0f;     // ... and one in ThinEvery to here (past it the terrain's colours paint the woods)
		int ThinEvery = 3;
		float SparseReach = 1500.0f;  // ... and one in SparseEvery to here, bigger (an aerial view: the wood fades into the painted canopy, no line)
		int SparseEvery = 8;
		float RockReach = 220.0f;
		// The herds of the near chunks (PlanFauna.h: the ecology's grazing species by habitat, visual only), drawn to FaunaReach m; null species:
		// none. The editor gives its ecology's species.
		const std::map<std::string, SpeciesDef>* Species = nullptr;
		float FaunaReach = 260.0f;
		int HerdsDrawn() const { return m_HerdsDrawn; }
		std::string HerdsNear(glm::vec2 eye, int most) const;   // the nearest herds: "<species> x<count> at <x> <z>" (editor coordinates), one a line
		// The villages of the nomad phase round the map played (NomadMap.h's LayVillage: the same huts, fields, granary and palisade as its photo),
		// in world metres; the editor gives them (`nomads`: those near the map, again when its days go by). Their buildings are the era 1's own
		// models (visuals.json through Visuals: hut, granary, kiln, palisade...), their fields sheets of the crops' materials by the season of
		// Day, drawn to VillageReach on the ground of the plan (none inside the map played), their people (VillagerAt, by Day and Hour) to
		// PeopleReach. The chunks they touch are built again with their clearing (meadow, no wood), their fields and their trodden yards and
		// tracks (PlanVillageGround). Visual only. Test villages (`planworld village`) are kept apart from the nomads' and drawn with them.
		void SetVillages(std::vector<VillageLayout> villages);
		void SetTestVillages(std::vector<VillageLayout> villages);
		// the roads between them (MarkRoads: tracks of trodden earth on the chunks' ground; set with the villages)
		void SetRoads(std::vector<PlanVillageGround::Track> roads) { m_Roads = std::move(roads); }
		const std::vector<VillageLayout>& Villages() const { return m_VillageLayouts; }
		const std::vector<VillageLayout>& TestVillages() const { return m_TestVillages; }
		size_t NomadVillages() const { return m_NomadVillages.size(); }
		VisualCache* Visuals = nullptr;   // the editor's (its library's buildings and materials); null: no buildings drawn
		float VillageReach = 1500.0f;
		float PeopleReach = 320.0f;
		int Day = 0;
		float Hour = 12.0f;
		int PeopleDrawn() const { return m_PeopleDrawn; }
		std::string VillagesNear(glm::vec2 eye, int most) const;   // "<band> at <x> <z>: <huts> huts, <plots> plots, <people> people" (editor coordinates)
		int Workers = 3;              // chunks built at once
		int UploadsPerFrame = 1;

	private:
		struct Chunk
		{
			ChunkKey Key;
			int Lod = 0;                 // 0 near, 1 far
			glm::vec2 Centre{ 0.0f };   // world metres
			std::future<std::unique_ptr<GeneratedWorld>> Pending;
			std::unique_ptr<GeneratedWorld> World;   // only until it is uploaded: then its trees and rocks are kept and the rest goes
			std::vector<TreePlacement> TreeSpots;    // (empty when its recipes are not the shared ones)
			std::vector<RockPlacement> RockSpots;
			std::vector<PlanHerd> Herds;
			std::unique_ptr<Terrain> Ground;
			std::unique_ptr<TerrainGpu> Gpu;   // after Ground: destroyed before it
			std::vector<std::unique_ptr<WaterSurface>> Water;
			std::vector<std::shared_ptr<RockGpu>> Rocks;   // by the world's rock recipe (shared between chunks: RockKey)
			double BuildMs = 0.0;
			bool Stale = false;   // built before the villages' ground changed: dropped (and built again)
			bool Ready() const { return Gpu != nullptr; }
		};
		void Upload(Chunk& c);
		float Distance(const Chunk& c, glm::vec2 cameraWorld) const;

		std::shared_ptr<const WorldPlan> m_Plan;
		std::shared_ptr<const WorldBiomeCatalog> m_Catalog;
		ChunkDesc m_Chunks;
		PlanWorldDesc m_Desc;
		uint32_t m_Seed = 0;
		float m_Km = 0.0f;
		PlaySite m_Play;
		std::map<std::pair<uint64_t, int>, Chunk> m_Resident;   // by key and level of detail
		bool Drawn(ChunkKey key, int lod) const;
		// the trees every chunk shares (the plan's chunks all have the continent's kit: the same recipes), near and far
		std::unique_ptr<TreesGpu> m_TreesGpu;
		std::vector<std::unique_ptr<TreeGpu>> m_Trees, m_TreesFar;
		std::vector<std::string> m_TreeIds;   // the species of each (a chunk with other recipes draws no trees)
		std::unique_ptr<WaterSurface> m_Sea;
		std::unique_ptr<Texture2D> m_Map;
		std::vector<WaterSurface*> m_Added;   // what this view put in scene.Water last frame (taken out before the next)
		double m_TotalMs = 0.0;
		double m_PartMs[3] = { 0.0, 0.0, 0.0 };   // the upload's parts: terrain, water, rocks and trees
		int m_Built = 0;
		std::map<uint64_t, std::shared_ptr<RockGpu>> m_RockCache;
		std::unique_ptr<Mesh> m_Sphere, m_Cube;   // the herds' bodies (unit primitives, scaled), as the ecology's animals are built
		std::chrono::steady_clock::time_point m_Start = std::chrono::steady_clock::now();
		int m_HerdsDrawn = 0;
		void AddHerds(Scene& scene, const Chunk& c, const glm::vec3& off, glm::vec2 eye, double time);   // a procedural rock costs tens of ms: made once for every chunk with it
		struct VillageMesh
		{
			glm::vec2 Centre{ 0.0f };     // world metres
			float Cleared = 0.0f;
			float Extent = 0.0f;         // metres from the centre to its farthest field
			size_t Layout = 0;            // its index in m_VillageLayouts
			std::vector<std::pair<std::string, glm::mat4>> Things;   // the buildings (visuals.json ids) and where (editor coordinates less the centre)
			struct Field { std::unique_ptr<Mesh> Sheet; int Crop = 0; float Bright = 1.0f; };
			std::vector<Field> Fields;   // by crop and a shade
		};
		void LayVillageMeshes();
		std::vector<VillageLayout> m_NomadVillages, m_TestVillages, m_VillageLayouts;
		std::vector<PlanVillageGround::Track> m_Roads;
		std::vector<VillageMesh> m_VillageMeshes;
		int m_PeopleDrawn = 0;
		bool InPlay(glm::vec2 world) const;   // inside the map played (drawn by it, not here)
		void AddVillages(Scene& scene, glm::vec2 eye);
		bool InClearing(glm::vec2 world, uint32_t salt, const std::vector<int>& near) const;   // a tree there is cut (a village's clearing, thinning out at its edge, or its fields)
		bool OnVillageGround(glm::vec2 world, const std::vector<int>& near) const;   // in a hamlet, on a field or a track (no rock there)
	};
}
