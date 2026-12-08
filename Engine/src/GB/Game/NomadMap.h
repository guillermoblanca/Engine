#pragma once
#include "GB/Game/Nomads.h"
#include "GB/Scene/Image.h"
#include "GB/World/Plan/WorldPlan.h"

namespace GB
{
	// The strategy map of the nomad phase, made without a window (the 3D view of a large world waits for the chunks): the plan's map
	// (RenderWorldPlan) with what a band has not seen darkened (fogBand; -1 shows everything), every band's trail in its colour, its camps as
	// small dots, its village as a ringed disc and where it stands now. With `materials`, a dot of colour on each cell holding a material the
	// band has seen (all of them with fogBand -1). One pixel every `step` cells, north (-z) at the top.
	Image RenderNomadMap(const WorldPlan& plan, const WorldBiomeCatalog& catalog, const NomadWorld& world, int fogBand = -1, uint32_t step = 1,
		bool materials = false, uint32_t scale = 3);
	void BandColour(int band, uint8_t& r, uint8_t& g, uint8_t& b);
}
