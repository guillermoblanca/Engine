#pragma once
#include "GB/Gameplay/Ecology.h"
#include <functional>
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	// Agriculture (E7, H18): crops as data and fields of plots that follow the seasons. Pure CPU and deterministic.
	//
	// A field is a grid of plots with the same cycle as the plots of the vegetable garden (GB/Gameplay/Garden.h): grass -> dug (tilled with a hoe)
	// -> sown (a seed of a crop) -> sprout -> grown -> harvested (back to dug). The growth follows the garden's rule: a plot grows only while it is
	// moist (watered by a tender, or by the rain) and at the pace of the season (SeasonClock::GrowthRate: nothing grows in winter), StageSeconds
	// per stage. What the garden does not have, the field adds: crops with identity (what seed they take, what they yield, in which seasons they
	// can be sown) and the seasons ruining a harvest: the frost of winter kills what is sown, sprouting or ripe and left in the field.
	// The garden's plots are scene entities with abilities (the player's); a clan's field is plain data the tribe works with task lists, so a
	// field of many plots costs nothing per frame. The state names are the garden's (GardenSystem::SoilState).

	struct CropDef
	{
		std::string Id;                          // "grain"
		std::string Seed;                        // the item sown, one per plot ("grain_seed")
		std::map<std::string, int> Yield;        // what a ripe plot gives at harvest ({"grain": 3, "grain_seed": 2})
		float StageSeconds = 90.0f;              // seconds of moist growth at rate 1 from sown to sprout and from sprout to grown
		std::vector<std::string> Sow;            // seasons it can be sown in ("spring", "summer"); empty = any but winter
		// T280 (P-F4 of documentation/01_diseno/AGRICULTURA.md §4.1): the crop's own pace by season ("spring": 1.2, ...), in place of the common
		// curve of SeasonClock::GrowthRate; a season it does not list grows at that curve's rate. Empty = the common curve (as before).
		std::map<std::string, float> Seasons;
		// T344 (P-F13 of documentation/01_diseno/ALIMENTACION.md §16.3): the technology the clan must know to sow this crop, on top of the
		// field's own (FarmRules::Tech); "" = only that one (as before). A crop whose technology the clan does not know is neither sown nor offered.
		std::string Tech;
		// How much of the soil's fertility (0..1) one harvest takes (SoilRules): a hungry crop more, a legume less than nothing (it gives back).
		float Draw = 0.0f;
		bool operator==(const CropDef&) const = default;
		bool SowsIn(Season s) const;
		float Rate(Season s) const;              // its growth rate in a season (Seasons, else SeasonClock::GrowthRate)
	};

	// The soil of the fields (the "soil" block of the farming rules): with it each plot has a fertility (0..1), which starts at the land's own
	// (the world's fertility mask, GeneratedWorld::FertilityAt, read by the tribe: Tribe::SetSoil) and decides how fast what is sown grows and
	// how much a harvest gives. Poor land can be farmed, but it grows slowly and gives little. Each harvest takes the crop's Draw; a plot left
	// fallow drifts back to its land's own. An amendment (an item spread on a tilled plot: the farm action "amend") lifts the plot at once, up to
	// Above over its land, and a little of it stays in the land itself (the land's own rises: Improve x how rich it already is), so making poor
	// land rich takes many amendments and years, and rich land is easier to keep rich. Off (the default, data without "soil"): every plot grows
	// and yields as before.
	struct SoilRules
	{
		bool On = false;
		float GrowthPoor = 0.6f, GrowthRich = 1.3f;   // the growth rate at fertility 0 and 1 (linear between)
		float YieldPoor = 0.5f, YieldRich = 1.5f;     // what a harvest gives of its produce (not its seed), at fertility 0 and 1
		float RecoverSeconds = 20000.0f;              // seconds of fallow (a plot not growing) that close two thirds of the gap to the land's own
		float Above = 0.3f;                           // the most an amendment lifts a plot over its land's own
		float Improve = 0.15f;                        // the share of an amendment that stays in the land, times (land + 0.1): harder on poor land
		std::map<std::string, float> Amend;           // the items that amend a plot (one per plot) and how much each lifts it (of what is left to 1)
		bool operator==(const SoilRules&) const = default;
		float Growth(float fertility) const;
		float Yield(float fertility) const;
		// One amendment of `gain` on a plot of fertility `soil` on land of `land`: both changed.
		void Amended(float gain, float& soil, float& land) const;
	};

	struct FieldPlot
	{
		std::string State = "grass";             // "grass", "dug", "sown", "sprout", "grown"
		std::string Crop;                        // the crop sown ("" while grass or dug)
		float Growth = 0.0f;                     // 0..1 through the current stage
		float Moisture = 0.0f;                   // seconds it stays moist
		// T431 (MODO_COLONIA §4.6): how well it has been looked after, 0..1. Only the player's farmer (a post) raises it, a step each time it
		// tends the plot (FarmRules::CareGain); it fades while nobody does (FarmRules::CareFade) and a harvest gives up to FarmRules::CareMost
		// more of its produce (Field::CareYield). 0 (every clan of the AI) changes nothing. Sowing, the harvest and the frost reset it.
		float Care = 0.0f;
		bool operator==(const FieldPlot&) const = default;
	};

	// What happened to a field in one step, for the log and the counters.
	struct FieldEvents
	{
		int Sprouted = 0, Ripened = 0, Ruined = 0;
	};

	class Field
	{
	public:
		std::string Name;                        // "field 1"
		glm::vec2 Origin{ 0.0f };                // the middle of the first plot (x, z)
		int Columns = 3;
		float Spacing = 2.0f;
		std::vector<FieldPlot> Plots;
		// T280: the cell of the grid (row x Columns + column, ascending) of each plot, for a field of any shape (a zone painted as a polygon);
		// empty = plot i is cell i (a rectangle, as every field before)
		std::vector<int> Cells;
		// The soil (SoilRules): the fertility of each plot now, and its land's own (what it drifts back to). Empty: a field of no known soil (a
		// tribe without SetSoil, a field of an older save): it grows and yields as before.
		std::vector<float> Soil, Land;
		// T431: what a harvest of cared plots gave past whole units (CareYield): carried to the next one, so +25 % of 10 is 12 then 13
		float CareRest = 0.0f;
		bool HasSoil() const { return Soil.size() == Plots.size() && Land.size() == Plots.size() && !Plots.empty(); }
		float SoilOf(size_t plot) const { return HasSoil() && plot < Soil.size() ? Soil[plot] : 0.5f; }
		// Sets each plot's soil and land from a fertility function of its place (x, z).
		void SetLand(const std::function<float(float, float)>& fertility);
		// The mean fertility of the plots (0.5 with no soil).
		float MeanSoil() const;

		Field() = default;
		Field(const std::string& name, const glm::vec2& origin, int plots, int columns, float spacing);
		glm::vec2 PlotPos(size_t i) const;
		int GridCells() const { return Cells.empty() ? static_cast<int>(Plots.size()) : Cells.back() + 1; }   // the cells of its bounding grid
		glm::vec2 Centre() const;
		// Grows what is moist (StageSeconds per stage at the crop's rate of the season, CropDef::Rate), dries the soil, and in winter the frost ruins what is in the ground.
		// `rain`: it rains, so every plot is watered (as the garden does). Unknown crops do not grow.
		// T431: `careFade` > 0: the care of each plot fades by dt / careFade (all of it in that many seconds); 0: it stays.
		FieldEvents Update(float dt, Season season, bool rain, float moistureSeconds, const std::map<std::string, CropDef>& crops, const SoilRules* soil = nullptr, float careFade = 0.0f);
		// After a harvest of a plot: its soil gives the crop's Draw (with soil rules on and a soil known).
		void Harvested(size_t plot, const CropDef& crop, const SoilRules& soil);
		// What a harvest of a plot gives of `n` units of produce: n x the soil's Yield, rounded, at least 1 (n with no soil).
		int YieldOf(size_t plot, int n, const SoilRules& soil) const;
		// T431: `n` units of produce of a plot with its care: n x (1 + most x care), the part past whole units carried in CareRest. A plot of no
		// care (or most 0) gives n and touches nothing.
		int CareYield(size_t plot, int n, float most);
		// T431: the plots growing (sown or sprouting) whose care is under `below`, the least cared first (ties by index), up to `most`.
		std::vector<size_t> Uncared(size_t most, float below) const;
		// T431: the mean care of the plots that are sown, sprouting or ripe (-1 with none).
		float MeanCare() const;
		// How many plots are in a state ("grass", "dug", ...), and which ones (in order) up to `most`.
		int Count(const std::string& state) const;
		std::vector<size_t> Find(const std::string& state, size_t most) const;
		// Plots of a crop growing that need water now (sown or sprouting and dry).
		std::vector<size_t> Dry(size_t most) const;
		std::string Report() const;              // "field 1 at 12, -3: 6 plots: 2 grass, 1 dug, 3 sprout (grain)"
		bool operator==(const Field&) const = default;
	};

	std::string FieldsToJson(const std::vector<Field>& fields);
	bool FieldsFromJson(const std::string& json, std::vector<Field>& fields);   // false (and nothing changed) on a mistake
}
