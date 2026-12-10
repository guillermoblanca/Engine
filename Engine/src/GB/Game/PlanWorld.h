#pragma once
// Step 2 of docs/SIGUIENTES_PASOS.md: a large world's plan walked in 3D, chunk by chunk. Each chunk of the plan (PlanChunks.h: 512 m, a sample
// every 4 m) is made a small world of the generator on the plan's own ground (SettleBridge.h's LocalWorldFor + UsePlanGround, centred on the
// chunk): its terrain with the material layers, tints and zones of its climate, its trees and rocks by zone and its water. The ground of every
// chunk is ChunkGroundAt at the same points, so two neighbours built apart share their border heights (no seam). The editor streams them
// round the camera (Editor/src/PlanWorldView.cpp) and plays a clan on a map of whole chunks (PlaySite), the chunks round it drawn as the land.
//
// CPU only (GB_Sim over GB_WorldGen), deterministic, any thread (the plan and the catalogue are only read).
#include "GB/World/Plan/PlanChunks.h"
#include "GB/World/Plan/WorldBiomes.h"
#include "GB/World/WorldGen.h"
#include <array>
#include <memory>
#include <vector>
#include <glm/vec2.hpp>

namespace GB
{
	// What villages make of the ground round them (the editor's view of the nomad phase's villages, world metres): no wood in a clearing (its
	// edge ragged over Edge metres) nor on a field, trodden earth in the yards and along the tracks. A chunk it touches is built with it.
	struct PlanVillageGround
	{
		struct Clearing { glm::vec2 Centre{ 0.0f }; float Radius = 0.0f, Edge = 40.0f; bool operator==(const Clearing&) const = default; };
		struct Track { glm::vec2 A{ 0.0f }, B{ 0.0f }; float Width = 4.0f; bool operator==(const Track&) const = default; };
		struct Yard { glm::vec2 Centre{ 0.0f }; float Radius = 6.0f, Trodden = 0.8f; bool operator==(const Yard&) const = default; };
		std::vector<Clearing> Clearings;
		std::vector<std::array<glm::vec2, 4>> Fields;
		std::vector<Track> Tracks;
		std::vector<Yard> Yards;
		bool Touches(glm::vec2 min, glm::vec2 max) const;
		bool operator==(const PlanVillageGround&) const = default;
	};
	// Marks a chunk's ground (PlanLocalGround of a chunk or a map) with them: forest made meadow and its moisture under the woods' threshold, Trodden.
	void ApplyVillageGround(PlanLocalGround& ground, const PlanVillageGround& villages);

	struct PlanWorldDesc
	{
		std::shared_ptr<const PlanVillageGround> Villages;   // (null: none)
		uint32_t Resolution = 129;   // samples a side of a chunk's world (129: the chunks' 4 m)
		float TreeShare = 1.0f;      // the chunk's tree budget times this (a far chunk may want fewer)
		float MeshDetail = 0.3f;     // WorldDesc::MeshDetail of a chunk (<= 0: no refinement, the 4 m grid: a far chunk)
		uint32_t SurfaceMap = 512;   // texels a side of its terrain's normal and colour maps (Terrain::SetSurfaceMapLimit: 1 m at 512)
		float Skirt = 8.0f;          // metres of skirt under its edge (Terrain::SetSkirt): no slit beside a chunk of the other detail
	};

	// The middle of a chunk (world metres).
	glm::vec2 ChunkCentre(const WorldPlan& plan, const ChunkDesc& desc, ChunkKey key);
	// The world of one chunk, in its own coordinates (local = world - ChunkCentre): what the editor draws there.
	WorldDesc PlanChunkDesc(const WorldPlan& plan, const WorldBiomeCatalog& catalog, const ChunkDesc& chunks, ChunkKey key, const PlanWorldDesc& desc = {});
	// (its rocks' recipes take the plan's seed, not the chunk's: the same shapes in every chunk, so a renderer makes each once; where they
	// stand is the chunk's own)
	GeneratedWorld BuildPlanChunkWorld(const WorldPlan& plan, const WorldBiomeCatalog& catalog, const ChunkDesc& chunks, ChunkKey key, const PlanWorldDesc& desc = {});

	// The map a clan is played on round a point: `chunks` x `chunks` whole chunks (1 or 2), centred on the chunk under the point (or on the
	// corner nearest it for an even count). `site` and `size` for LocalWorldFor; the keys it covers in `covered` (the view draws the others).
	struct PlaySite
	{
		glm::vec2 Site{ 0.0f };
		float Size = 0.0f;
		ChunkKey First;   // the lowest key it covers
		int Chunks = 1;   // per side
		bool Covers(ChunkKey k) const { return k.X >= First.X && k.Z >= First.Z && k.X < First.X + Chunks && k.Z < First.Z + Chunks; }
	};
	PlaySite PlaySiteAt(const WorldPlan& plan, const ChunkDesc& desc, glm::vec2 at, int chunks = 1);
}
