#pragma once
#include "GB/Game/Nomads.h"
#include "GB/Scene/Image.h"
#include "GB/World/Plan/WorldPlan.h"
#include <functional>
#include <vector>

namespace GB
{
	// The strategy map of the nomad phase, made without a window (the 3D view of a large world waits for the chunks): the plan's map
	// (RenderWorldPlan) with what a band has not seen darkened (fogBand; -1 shows everything), every band's trail in its colour, its camps as
	// small dots, its village as a ringed disc and where it stands now. With `materials`, a dot of colour on each cell holding a material the
	// band has seen (all of them with fogBand -1). One pixel every `step` cells, north (-z) at the top.
	Image RenderNomadMap(const WorldPlan& plan, const WorldBiomeCatalog& catalog, const NomadWorld& world, int fogBand = -1, uint32_t step = 1,
		bool materials = false, uint32_t scale = 3);
	void BandColour(int band, uint8_t& r, uint8_t& g, uint8_t& b);

	// A photo of a village from above, as it stands on the day it is taken: the ground of the chunks (GB/World/Plan/PlanChunks.h), its huts
	// (one a family, about five people), its granary, its fields (as many hectares as it works, on dry ground, nearest first), its roads (wider
	// the more worn), a palisade once it has fought, the trees of its biome (cut back around it as it grows and burns wood), and the
	// villages and bands nearby. `size` metres a side, `metresPerPixel`. Deterministic.
	Image RenderVillage(const WorldPlan& plan, const WorldBiomeCatalog& catalog, const NomadWorld& world, int band, float size = 1200.0f,
		float metresPerPixel = 1.2f);

	// Where a village's things stand (RenderVillage's photo and the editor's 3D view of the plan's chunks draw the same village): its huts (one a
	// family, about five people, at least 16 m apart in the hamlet), its field plots (as many as its hectares, on dry, gentle ground it can walk
	// to, nearest first), its granary in the middle, a palisade once it has fought, and how far round it the trees are cut. A band not settled
	// has no huts nor fields. `dry(p, slope)` says whether a point of the plan (world metres) is dry land and, when slope is given, its slope
	// (rise over run); `size` metres a side bounds the fields. Deterministic.
	struct VillagePlot
	{
		glm::vec2 Centre{ 0.0f };
		float Half = 20.0f;       // metres from its centre to its edge (a square)
		int Crop = 0;             // 0 grain, 1 barley, 2 pulses, 3 fallow
	};
	struct VillageLayout
	{
		int Band = -1;
		glm::vec2 Centre{ 0.0f };
		bool Settled = false;
		int People = 0;
		float Hamlet = 0.0f;      // metres round the centre the huts stand in
		float Cleared = 25.0f;    // metres round it the trees are cut
		float Granary = 0.0f;     // half its side (0: none)
		bool Palisade = false, Kiln = false, Furnace = false;
		std::vector<glm::vec2> Huts;
		std::vector<VillagePlot> Plots;
	};
	using VillageGround = std::function<bool(glm::vec2 p, float* slope)>;
	VillageLayout LayVillage(const NomadWorld& world, int band, const VillageGround& dry, float size = 1200.0f);

	// Where villager `index` of a village is at `hour` (0..24) of day `day`: asleep at home at night (Visible false), out to the fields and the
	// granary by day, walking between them at dawn and dusk. A pure function of its arguments (the editor draws the villages of the nomad
	// phase round the map played with it: nothing is simulated or saved). Yaw: radians about +y, 0 = +z.
	struct Villager
	{
		glm::vec2 Position{ 0.0f };
		float Yaw = 0.0f;
		bool Visible = true;
		bool Child = false;
	};
	Villager VillagerAt(const VillageLayout& village, int index, int day, float hour);
}
