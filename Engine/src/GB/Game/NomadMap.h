#pragma once
#include "GB/Game/Nomads.h"
#include "GB/Scene/Image.h"
#include "GB/World/Climate.h"
#include "GB/World/Plan/WorldPlan.h"
#include <array>
#include <functional>
#include <string>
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
	// 2026-12-16: the colour of an age of the material (NomadWorld::AgeName: "stone" grey, "clay" terracotta, "copper" green, "bronze" gold): the
	// ring round each village on the map and the swatch in the corner of its photo. The trails fade with their age (a village's wanderings before
	// it settled are faint) and a dashed line goes to where its last expedition dug.
	void AgeColour(const std::string& age, uint8_t& r, uint8_t& g, uint8_t& b);

	// A photo of a village from above, as it stands on the day it is taken: the ground of the chunks (GB/World/Plan/PlanChunks.h), its huts
	// (one a family, about five people), its granary, its fields (as many hectares as it works, on dry ground, nearest first), its roads (wider
	// the more worn), a palisade once it has fought, the trees of its biome (cut back around it as it grows and burns wood), and the
	// villages and bands nearby. `size` metres a side, `metresPerPixel`. Deterministic.
	Image RenderVillage(const WorldPlan& plan, const WorldBiomeCatalog& catalog, const NomadWorld& world, int band, float size = 1200.0f,
		float metresPerPixel = 1.2f);

	// Where a village's things stand (RenderVillage's photo and the editor's 3D view of the plan's chunks draw the same village): its huts (one a
	// family, about five people, at least 12 m apart in a hamlet longer one way than the other), its field plots (as many as its hectares, on dry, gentle ground it can walk
	// to, nearest first), its granary in the middle, a palisade once it has fought, and how far round it the trees are cut. A band not settled
	// has no huts nor fields. `dry(p, slope)` says whether a point of the plan (world metres) is dry land and, when slope is given, its slope
	// (rise over run); `size` metres a side bounds the fields. Deterministic.
	// The fields are a patchwork, not a grid: rings of plots round the hamlet, each ring cut into fields whose sides slant and whose corners
	// wobble (neighbours share their sides), some cut again into long strips, a few left as meadow, a balk of grass between any two.
	struct VillagePlot
	{
		std::array<glm::vec2, 4> Corners{};   // in order round it (world metres): inner side first
		glm::vec2 Centre{ 0.0f };             // the middle of its corners
		float Half = 20.0f;       // half the side of a square of its area (metres)
		int Crop = 0;             // 0 grain, 1 barley, 2 pulses, 3 fallow
		bool Inside(glm::vec2 p, float margin = 0.0f) const;   // p within the field (grown by margin metres)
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
		bool Bronze = false;      // 2026-12-16: it knows alloying (the bronze age): a second smiths' hearth by the furnace
		std::vector<glm::vec2> Huts;
		std::vector<VillagePlot> Plots;
		// the palisade's line (closed, a point every few metres: the huts' outline grown by some metres and wobbled, not a circle) and the
		// points of it that are gates (left open), when there is a palisade
		std::vector<glm::vec2> Wall;
		std::vector<int> Gates;
		// the tracks out of the hamlet to the fields (each a line of points from the middle; trodden earth)
		std::vector<std::vector<glm::vec2>> Paths;
		ClimateZone Zone = ClimateZone::Temperate;   // where it stands: its houses (hide shelters on the tundra, a longhouse among the taiga's huts)
	};
	using VillageGround = std::function<bool(glm::vec2 p, float* slope)>;
	// (`zone`: the climate where it stands; in a desert its fields keep near water, an oasis's, where elsewhere they keep off the banks)
	VillageLayout LayVillage(const NomadWorld& world, int band, const VillageGround& dry, float size = 1200.0f, ClimateZone zone = ClimateZone::Temperate);
	// The same for a village given by its numbers (a test village anywhere: `planworld village`): its band's id seeds the layout.
	struct VillageSpec
	{
		int Band = 0;
		glm::vec2 Centre{ 0.0f };
		float People = 25.0f;
		float Years = 10.0f;      // since it settled
		float Fields = 4.0f;      // hectares it works
		bool Fought = false, Pottery = false, Smelting = false, Bronze = false;
		ClimateZone Zone = ClimateZone::Temperate;
	};
	// What a village makes of the ground round it (PlanWorld.h): its clearing, its fields, its yards (each hut's and the hamlet's) and its tracks,
	// added to `out`; the editor's chunks round the map played and the map of a village played are built with them.
	struct PlanVillageGround;
	void MarkVillageGround(const VillageLayout& village, PlanVillageGround& out);
	// The roads between villages (NomadWorld::Routes: a smooth curve through the centres of their cells, as the photos draw them, 3 to 7 m wide
	// as they wear) within `radius` of `near`, as tracks of trodden earth; none across water (a ford, a ferry).
	void MarkRoads(const NomadWorld& world, const WorldPlan& plan, glm::vec2 near, float radius, const VillageGround& dry, PlanVillageGround& out);
	// The hectares a village of `people` would work in a climate (a test village's default): fewer in the taiga and the desert, none on the tundra.
	float VillageFieldsFor(ClimateZone zone, float people);
	VillageLayout LayVillage(const VillageSpec& spec, const VillageGround& dry, float size = 1200.0f);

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
