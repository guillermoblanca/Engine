#pragma once
// Step 3 of docs/SIGUIENTES_PASOS.md: the nomad phase in the editor (`nomads`, NomadsCommand.cpp). The plan of a large world, its regional
// summary and the bands of NomadWorld (GB/Game/Nomads.h), with the strategy map (NomadMap.h) in a window; a band is played in full on a map
// of the plan cut at its village (SettleBridge.h, PlanWorld.h: the chunks of the plan round it, PlanWorldView) and comes back with what
// happened to it (NomadWorld::SyncDetailed).
#include "GB/Game/Nomads.h"
#include "GB/Game/SettleBridge.h"
#include "GB/Renderer/Texture.h"
#include "GB/World/Plan/RegionSummary.h"
#include "GB/World/Plan/WorldBiomes.h"
#include "GB/World/Plan/WorldPlan.h"
#include <memory>

namespace GB::Editor
{
	struct NomadSession
	{
		uint32_t Seed = 7;
		float Km = 64.0f;
		std::unique_ptr<WorldBiomeCatalog> Catalog;
		std::unique_ptr<WorldPlan> Plan;
		std::unique_ptr<WorldSummary> Summary;   // (NomadWorld keeps a reference to it: it lives as long)
		std::unique_ptr<NomadWorld> World;
		int Playing = -1;                        // the band played in full now (-1: none)
		SettlerSeed Settlers;                    // what it brought to its map (the members stand for its people)
		std::unique_ptr<Texture2D> Map;          // the strategy map, made again when Dirty
		bool Dirty = true;
		int MapWidth = 0, MapHeight = 0;
		// the villages drawn round the map played (PlanWorldView::SetVillages): laid out again when the days go by or the map moves
		int VillagesDay = -1, VillagesPlaying = -2;
		glm::vec2 VillagesSite{ 0.0f };
		float VillagesNear = 6000.0f;            // metres from the map played: the villages nearer are drawn
	};
}
