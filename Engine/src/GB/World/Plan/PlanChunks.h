#pragma once
#include "GB/World/Climate.h"
#include "GB/World/Heightmap.h"
#include "GB/World/Water/WaterField.h"
#include "GB/World/Plan/WorldPlan.h"
#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <map>
#include <vector>

namespace GB
{
	// H6: the plan of a large world (256 m cells) brought down to the ground in chunks, built only near where someone looks or lives and dropped
	// when nobody is near. Every sample of a chunk is a pure function of the plan, the chunk description and the edits at its world position:
	// two neighbouring chunks built apart share their border samples bit for bit (no seam), and a chunk dropped and built again is the same
	// chunk. CPU only, plain data (GB_WorldGen): the drawing (WorldTilesGpu-like meshes of the resident chunks) is the renderer's.
	struct ChunkDesc
	{
		float Size = 512.0f;          // metres a side
		uint32_t Samples = 129;       // per side, borders included (Size / (Samples - 1) = 4 m)
		float Detail = 1.0f;          // the relief the plan does not hold (hills, hollows): 0 leaves the plan's smooth relief
		float DetailScale = 260.0f;   // metres of its broadest shapes
		float NodesPerKm2 = 6.0f;     // deposits of each material a cell holds, per km2 (ores, coal and salt a third)
		bool Coasts = true;           // the coast's shape (ChunkGroundAt): bays and headlands, cliffs, stacks; false = the plan's smooth shore
	};

	struct ChunkKey
	{
		int32_t X = 0, Z = 0;
		uint64_t Packed() const { return static_cast<uint64_t>(static_cast<uint32_t>(Z)) << 32 | static_cast<uint32_t>(X); }
		bool operator==(const ChunkKey& o) const { return X == o.X && Z == o.Z; }
		bool operator!=(const ChunkKey& o) const { return !(*this == o); }
	};

	// A deposit of a material on the ground (a clay bank, a flint outcrop, a copper vein): the era-1 node WorldMaterialNode names. Its Id is
	// stable (the plan cell, the material and its number there), so what a clan takes from it can be kept by id when the chunk goes.
	struct ChunkNode
	{
		glm::vec2 Position{ 0.0f };
		WorldMaterial Material = WorldMaterial::Clay;
		uint32_t Id = 0;
	};

	// An earthwork that stays: the ground within Radius raised (Delta > 0) or lowered, fully at the centre and smoothly to nothing at the rim.
	struct ChunkEdit
	{
		glm::vec2 Centre{ 0.0f };
		float Radius = 4.0f;
		float Delta = 0.0f;
	};

	struct WorldChunk
	{
		ChunkKey Key;
		glm::vec2 Min{ 0.0f };
		float Size = 0.0f;
		uint32_t Samples = 0;
		std::vector<float> Height;    // the ground, metres above the sea
		std::vector<float> Surface;   // the water's surface where there is water; the ground elsewhere
		std::vector<uint8_t> Water;   // WorldWater
		std::vector<uint8_t> Biome;   // WorldBiomeCatalog index (kNoBiome under water)
		std::vector<ChunkNode> Nodes; // those whose position is in [Min, Min + Size)
		uint32_t Edits = 0;           // how many edits touch it

		float Spacing() const { return Size / static_cast<float>(Samples - 1); }
		size_t Index(uint32_t i, uint32_t j) const { return static_cast<size_t>(j) * Samples + i; }
		glm::vec2 SamplePosition(uint32_t i, uint32_t j) const { return Min + glm::vec2(static_cast<float>(i), static_cast<float>(j)) * Spacing(); }
		float HeightAt(float x, float z) const;   // bilinear, clamped to the chunk
		size_t Bytes() const;
	};
	uint64_t ChunkHash(const WorldChunk& chunk);

	// The ground at a point, as every chunk computes it (no edits): the plan's relief (bicubic), the detail, the river beds and the lake floors.
	// `water`, `surface` and `biome` (any may be null) take what lies there.
	// `outcrop` (may be null): bare rock the tundra's ridges show (0..1, ZoneReliefAt's).
	float ChunkGroundAt(const WorldPlan& plan, const ChunkDesc& desc, glm::vec2 p, uint8_t* water = nullptr, float* surface = nullptr, uint8_t* biome = nullptr,
		float* outcrop = nullptr);
	// Where a river's bed is measured from: the beds lie along the lines between river cells' centres in this warped space (the meanders), so
	// a point p is on a river's axis when RiverWarp(p) is on its line.
	glm::vec2 RiverWarp(const WorldPlan& plan, glm::vec2 p);
	// The climate zones at a point (indexed by ClimateZone, summing to 1): those of the plan's biomes around it (WorldPlan::BiomeZones), blended
	// between the cells' centres over a wavering border, so a zone ends in a band some hundreds of metres wide. All temperate under water.
	std::array<float, kClimateZoneCount> PlanZonesAt(const WorldPlan& plan, glm::vec2 p);
	ChunkKey ChunkKeyAt(const WorldPlan& plan, const ChunkDesc& desc, glm::vec2 p);
	int ChunksPerSide(const WorldPlan& plan, const ChunkDesc& desc);
	// `edits`: all the world's (only those that reach the chunk count), applied in their order.
	WorldChunk BuildChunk(const WorldPlan& plan, const ChunkDesc& desc, ChunkKey key, const std::vector<ChunkEdit>& edits = {});

	// The ground of a local map (a settled clan's, the editor's view of a site) cut from the plan: the same samples a chunk has (ChunkGroundAt,
	// the edits), on a square of `Size` metres centred on `Site` with the map's own origin at its centre (local = world - Site), and its water
	// as the engine's WaterField holds it: each lake a body with its mask and level, the sea one body (Sea), each river of the plan a polyline
	// along its bed (the meander warp inverted point by point) with its level and width. Plus what the local generator places by: the local
	// biome of each sample (Biome: water, shore, meadow, forest, rock, snow, dunes), a moisture whose forest threshold is the plan's wood, and
	// the plan's fertility. Plain CPU data (GB_WorldGen); WorldDesc::Ground hands it to the generator (GB/World/WorldGen.h).
	struct PlanLocalGround
	{
		glm::vec2 Site{ 0.0f };
		float Size = 0.0f;
		Heightmap Height{ 2, 1.0f };
		WaterField Water;
		std::vector<uint8_t> LocalBiome;   // Biome (GB/World/Biome.h), per sample of Height
		std::vector<uint8_t> PlanBiome;    // the catalogue's biome (kNoBiome under water)
		std::vector<float> Moisture;       // 0..1: forest where it is over ForestThreshold
		std::vector<float> Fertility;      // 0..1, the plan's
		std::vector<float> Dryness;        // 0..1: dry grass (steppe, savanna, desert's edge)
		std::vector<float> Wetness;        // 0..1: damp ground (wetland, mangrove, a river's banks)
		// The climate as a continent's graph publishes it (GeneratedWorld::ZoneFields, TemperatureField, VariantField): the zones' weights
		// per sample (PlanZonesAt), the temperature (0 cold .. 1 hot) and the variant of the zone (patches of some 170 m).
		std::array<std::vector<float>, kClimateZoneCount> Zones;
		std::vector<float> Temperature, Variant;
		std::vector<float> Outcrop;        // 0..1: bare rock on the tundra's ridges
		std::vector<float> Trodden;        // 0..1: trodden earth (a village's yards and tracks); empty: none
		std::vector<uint8_t> Cleared;      // 1: no tree stands there (a village's clearing, fields, yards and tracks); empty: none
		float ForestThreshold = 0.5f;
		bool Desert = false;               // most of the land is a desert biome: dunes, no forest
		float ForestShare = 0.0f;          // of the land, the share that is forest (LocalBiome)
		int Lakes = 0, Rivers = 0;
		bool Sea = false;

		size_t Index(uint32_t i, uint32_t j) const { return static_cast<size_t>(j) * Height.GetResolution() + i; }
	};
	PlanLocalGround BuildPlanLocalGround(const WorldPlan& plan, const WorldBiomeCatalog& catalog, glm::vec2 site, float size, uint32_t resolution,
		const ChunkDesc& desc = ChunkDesc(), const std::vector<ChunkEdit>& edits = {});

	struct ChunkStreamConfig
	{
		float LoadRadius = 1000.0f;   // m from a focus to the nearest point of a chunk: nearer, it is wanted
		float DropRadius = 1400.0f;   // farther than this from every focus, it goes (the gap keeps a chunk at the border from coming and going)
		int MaxBuilds = 32;           // chunks built in one update (the nearest first, in parallel): a fast move never stalls a frame for long
		size_t MaxResident = 512;     // past this, the farthest go even inside DropRadius
	};

	class ChunkStreamer
	{
	public:
		ChunkStreamer(const WorldPlan& plan, const ChunkDesc& desc = ChunkDesc());

		struct Work
		{
			std::vector<ChunkKey> Built, Dropped;
			int Wanted = 0;           // chunks within LoadRadius of a focus not yet resident before the update (left over: next update)
		};
		// The foci: the player's view, the clans simulated in full... Builds the missing chunks nearest a focus (in parallel, GB/Core/Jobs.h)
		// and drops those far from all of them. Deterministic: the same foci give the same chunks whatever the threads.
		Work Update(const std::vector<glm::vec2>& foci, const ChunkStreamConfig& config = ChunkStreamConfig());

		const WorldChunk* Find(ChunkKey key) const;
		const WorldChunk* At(glm::vec2 p) const;
		bool HeightAt(glm::vec2 p, float& height) const;   // false when its chunk is not resident
		ChunkKey KeyAt(glm::vec2 p) const { return ChunkKeyAt(m_Plan, m_Desc, p); }
		bool Inside(ChunkKey key) const;
		float Distance(ChunkKey key, glm::vec2 p) const;   // to the nearest point of the chunk (0 inside)

		// An edit is kept for good (a chunk built later has it) and the resident chunks it reaches are built again at once.
		void Edit(const ChunkEdit& edit);
		const std::vector<ChunkEdit>& Edits() const { return m_Edits; }

		const std::map<uint64_t, WorldChunk>& Chunks() const { return m_Chunks; }
		size_t ResidentCount() const { return m_Chunks.size(); }
		size_t Bytes() const;
		uint64_t BuiltCount() const { return m_BuiltCount; }   // all the builds so far
		const ChunkDesc& Desc() const { return m_Desc; }

		// A heightmap of the ground (edits included) around a point, from the resident chunks and, where none is, the same function: what a
		// local map (GB/Game/SettleBridge.h) or a terrain of the renderer takes.
		Heightmap Stitch(glm::vec2 centre, float size, uint32_t resolution) const;

	private:
		std::vector<ChunkEdit> EditsFor(ChunkKey key) const;

		const WorldPlan& m_Plan;
		ChunkDesc m_Desc;
		std::map<uint64_t, WorldChunk> m_Chunks;
		std::vector<ChunkEdit> m_Edits;
		uint64_t m_BuiltCount = 0;
	};
}
