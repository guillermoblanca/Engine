#pragma once
// The layout of a village (distribución del pueblo, docs/DISTRIBUCION_PUEBLO.md): where each kind of building likes to stand, as a field of
// preference over the spots the planner already tries (PlaceSite), never a veto on whether it is built. A grammar (the "layouts" section,
// assets/data/layouts.json) says how far from the village's centre each zone of buildings likes to stand (a band), how big the plaza kept free
// round the centre is, and which way the buildings face. A building may carry its own band, facing and leave to stand in the plaza ("layout" of
// buildings.json: BuildingLayout). hearth_ring is only the first grammar, the camp's: a plaza round the fire with the lore stone and the totem
// at its edge, the houses round it with their doors to it, stores and workshops further out, fields beyond. Phase 2: a grammar has a shape:
// "ring" (bands from the centre), "line" (a street: bands are metres off its axis, along the shore or towards the neighbour) or "clusters" (each
// lineage's houses round their own anchor, round a common core). Once settled the clan chooses one from what it measures of its site
// (VillageSiteFacts: water, slope, threat, fertility, lineages, a neighbour) and a small bias of its own (VillagePlan), and weighs it again
// as it grows, with hysteresis: a new grammar is only for the buildings still to come, so the village keeps the layers of its history.
//
// Everything here is pure: it reads a grammar, a building and places, and answers numbers. The planner (Tribe::PlanSettlement) adds the score
// to its preference and the yaw to the site; GBSim's --report prints LayoutLine (phase 0: the measure, to compare versions). CPU only.
#include "GB/Gameplay/Buildings.h"
#include <glm/glm.hpp>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	class Society;

	// What a site gives a grammar, each 0..1 (VillageSiteFacts), times these weights, plus Base: how well the grammar suits the site.
	struct GrammarWeights
	{
		float Base = 0.0f, Water = 0.0f, Slope = 0.0f, Threat = 0.0f, Fertile = 0.0f, Lineages = 0.0f, Neighbour = 0.0f, Trade = 0.0f;
		float Rise = 0.0f, Open = 0.0f;   // step 3: a hilltop (hill_fort) and open water, a lake or the sea (harbour)
		bool operator==(const GrammarWeights&) const = default;
	};

	struct VillageGrammar
	{
		std::string Id, Name;                       // "hearth_ring"; Name in English (the interface translates it)
		std::string Shape = "ring";                 // "ring", "line", "clusters" or "grid" (see above)
		std::string Axis = "water";                 // a line's street: "water" (along the shore) or "neighbour" (towards the nearest clan)
		float AxisLength = 70.0f;                   // a line's length: past half of it from the centre a building pays as out of its band (half)
		float AnchorRadius = 22.0f;                 // clusters: how far from the centre each lineage's anchor stands
		glm::vec2 HomeBand{ 3.0f, 10.0f };          // clusters: metres from its lineage's anchor a house likes to stand at
		GrammarWeights Score;                       // how well it suits a site (ChooseGrammar)
		// What the clan must have for the grammar to be weighed at all: every technology of RequireTechs known, and one of RequireBuildings
		// standing (an O; empty: none). The planned grid waits for writing and an authority (a chief's or town hall).
		std::vector<std::string> RequireTechs, RequireBuildings;
		// A line along the water: "straight" (the axis across the way to the water) or "shore" (a street that follows the shore StreetOffset
		// metres from it: LayoutFrame::ShoreDistance).
		std::string Follow = "straight";
		float StreetOffset = 12.0f;
		// Grid: a block's side in metres (streets every Block metres along and across the axis, the main avenue through the centre), and how far
		// from its street a building's edge likes to stand (Setback, [min, max]); the bands from the centre still sort the zones.
		float Block = 18.0f;
		glm::vec2 Setback{ 0.5f, 4.0f };
		// How natural it looks: each spot tried moves up to Jitter metres (fixed by where it is: the same scene, the same spot), and a turned
		// building is a step of 15 degrees off its facing with the chance Skew. 0, 0: drawn with a ruler.
		float Jitter = 0.0f, Skew = 0.0f;
		float PlazaRadius = 0.0f;                   // metres round the centre no building stands in but those with layout.plaza (0: no plaza)
		// Lots kept by the plaza for the large civic buildings that come late (layout.lot: the council's, the chief's, the temple): CivicLots of
		// them, LotSize metres across (CivicLotsOf). Soft: the others pay for standing on a free one, a lot building gains for taking one.
		int CivicLots = 0;
		float LotSize = 8.0f;
		std::map<std::string, glm::vec2> Bands;     // zone -> metres from the centre (min, max) its buildings like to stand at
		std::string Face = "none";                  // how the buildings face by default: "plaza" (the door to the centre) or "none" (never turned)
		float BandWeight = 1.2f;                    // how much standing out of the band costs: BandWeight for every BandScale metres out
		float BandScale = 10.0f;
		bool operator==(const VillageGrammar&) const = default;
	};

	struct VillageLayoutRules
	{
		std::map<std::string, VillageGrammar> Grammars;
		std::string Default;                        // the grammar of a camp that has not settled ("" or unknown: none, the rings as before)
		float Bias = 0.15f;                         // each clan's own taste: every grammar's fit times 1 +- Bias (its seed: GrammarBias)
		float Hysteresis = 0.1f;                    // what another grammar must beat the one in use by to replace it
		std::vector<int> Reassess{ 15, 30, 60, 100 };   // the people at which a settled village weighs its grammar again
		// Where its fields go (FieldOriginFor, each of the 8 ways round the camp): + FieldSouth x the way's southing (+z: the sun's side; the
		// world's north, -z, is cold) and + FieldWater x its share towards the water (the frame's WaterDir), as mean fertility (0..1) is weighed.
		float FieldSouth = 0.1f, FieldWater = 0.08f;
		// The village grows outward with its people: the bands of GrowZones reach GrowPerPerson metres further for every living member past
		// GrowFrom (at most GrowMost); the core (the plaza, civic and sacred) stays. "growth": { "from", "perPerson", "most", "zones" }.
		int GrowFrom = 0;
		float GrowPerPerson = 0.0f, GrowMost = 0.0f;
		std::vector<std::string> GrowZones;
		float GrowthFor(int people) const { return std::min(GrowMost, GrowPerPerson * static_cast<float>(std::max(0, people - GrowFrom))); }
		// Quarters: once the village has QuarterFrom family houses, new houses open a quarter QuarterGap metres past the houses' band and fill it
		// (QuarterSize houses within QuarterRadius) before the next opens. "growth.quarters": { "from", "size", "gap", "radius" }; from 0: none.
		int QuarterFrom = 0, QuarterSize = 5;
		float QuarterGap = 12.0f, QuarterRadius = 9.0f;
		const VillageGrammar* Find(const std::string& id) const;
		const VillageGrammar* Pick() const { return Find(Default); }
		bool operator==(const VillageLayoutRules&) const = default;
	};

	// The village's streets and plaza as points every `step` metres, for the trails to keep worn (TrailRules::StreetWear): the plaza's disc
	// (any grammar), a line's street (straight, or along the shore) as long as the village stands along it, and a grid's streets over the
	// built ground (round the frame's Around). Nothing without a grammar.
	struct LayoutFrame;
	std::vector<glm::vec2> LayoutStreetPoints(const LayoutFrame& f, float step);
	// The way round the camp a field likes (VillageLayoutRules::FieldSouth, FieldWater): `dir` a unit vector from the camp.
	float FieldWayScore(const VillageLayoutRules& rules, const glm::vec2& dir, const glm::vec2& waterDir);
	// The "layouts" section over `rules`: "" or why it is wrong (then nothing changed). A grammar is added or replaced whole, by id.
	//   { "layouts": { "default": "<id>", "bias": b, "hysteresis": h, "reassess": [ people, ... ], "fieldSouth": w, "fieldWater": w, "grammars": { "<id>": { "name": ...,
	//     "shape": "ring|line|clusters", "axis": "water|neighbour", "axisLength": m, "anchorRadius": m, "homeBand": [ min, max ],
	//     "plazaRadius": m, "face": "plaza|none", "bandWeight": w, "bandScale": m, "bands": { "<zone>": [ min, max ], ... },
	//     "score": { "base", "water", "slope", "threat", "fertile", "lineages", "neighbour" } } } } }
	std::string LoadVillageLayoutRules(const std::string& json, VillageLayoutRules& rules);
	// The section as the game's data ships it (read once).
	const VillageLayoutRules& DefaultVillageLayoutRules();

	// The zone a building counts in for the bands: its own, else "homes" for one with beds, else "" (no band).
	std::string LayoutZoneOf(const BuildingDef& def);
	// Its band: its own (layout.band), else its zone's in the grammar; (0, 0) when it has none.
	glm::vec2 LayoutBandOf(const VillageGrammar& g, const BuildingDef& def);
	// Whether the planner turns it to face the centre (layout.face, else the grammar's; never a module of a yard, which its slot turns).
	bool LayoutFaces(const VillageGrammar& g, const BuildingDef& def);
	// Whether it may stand in the plaza.
	inline bool LayoutInPlaza(const BuildingDef& def) { return def.Layout.Plaza; }
	// The yaw (degrees, as Transform.Rotation.y) that turns a building at `at` so its front (SiteFrontTurned) looks at `centre`, in steps of 15
	// degrees (stable footprints; -180 < yaw <= 180, exactly 0 when the centre is straight in front of an unturned one).
	float FaceYaw(const glm::vec2& at, const glm::vec2& centre);
	// How far off (0..180 degrees) a building turned `yaw` at `at` looks from `centre`.
	float FacingError(const glm::vec2& at, float yaw, const glm::vec2& centre);
	// What the grammar adds to a spot's preference for this building: 0 inside its band (or with none), less the further out.
	float LayoutScore(const VillageGrammar& g, const BuildingDef& def, const glm::vec2& at, const glm::vec2& centre);

	// ---- phase 2: the site, the choice and the frame a grammar is laid in

	// What the clan measures of its site, each 0..1 (ProbeVillageSite): water near (1 within 15 m, 0 past 60 m) and the way to it, how steep
	// the ground round the centre is, the threat it has lived (members killed in fights), how fertile the land round it is where the clan
	// farms, its lineages with dense kin (LineageCount) and how near the nearest other clan is (1 within 100 m, 0 past 600 m) and the way to it.
	// Step 3: how far the centre stands above the dry ground round it (Rise: 1 from kRiseFull metres over the ground 40-70 m away, a hilltop)
	// and how much of its water is open (Open: the directions where, from the first water within 150 m, the water runs on kOpenRun metres or
	// more; 1 from kOpenRays of the 24: a lake's or the sea's shore, not a river's bank).
	inline constexpr float kRiseFull = 6.0f, kOpenRun = 50.0f;
	inline constexpr int kOpenRays = 6;
	struct VillageSiteFacts
	{
		float Water = 0.0f;
		glm::vec2 WaterDir{ 0.0f };
		float Slope = 0.0f;
		float Threat = 0.0f;
		float Fertile = 0.0f;
		float Rise = 0.0f;
		float Open = 0.0f;
		int Lineages = 0;
		float Neighbour = 0.0f;
		glm::vec2 NeighbourDir{ 0.0f };
		float Trade = 0.0f;                   // the trades with the clans it knows, 0..1 (VillageTradeFactor)
		std::vector<std::string> Techs;       // the technologies the clan knows of those a grammar requires
		std::vector<std::string> Standing;    // the buildings it has standing of those a grammar requires
	};
	// Whether the clan has what `g` requires (RequireTechs all known, one of RequireBuildings standing).
	bool GrammarAllowed(const VillageGrammar& g, const VillageSiteFacts& f);
	// The lineages factor: 0 with one lineage of dense kin (or none), a quarter more with each other, 1 from 5.
	float LineagesFactor(int lineages);
	// The trade factor: the trades made with the clans it knows, 0 none, 1 from kTradesFull.
	inline constexpr int kTradesFull = 10;
	float VillageTradeFactor(int trades);
	// Whether a settled village's facts moved enough since its grammar was chosen (`then`) to weigh it again: the neighbour, the trade or the
	// lineages factor by kFactsMoved or more, the water by twice that, or the set of grammars the clan has what they require for changed.
	inline constexpr float kFactsMoved = 0.25f;
	bool VillageFactsMoved(const VillageLayoutRules& rules, const VillageSiteFacts& then, const VillageSiteFacts& now);
	// How well `g` suits the site: Base + the weighted facts.
	float GrammarFit(const VillageGrammar& g, const VillageSiteFacts& f);
	// A clan's taste for a grammar: 1 +- bias, from a hash of `seedKey` and the grammar's id (the same clan, the same taste).
	float GrammarBias(const std::string& seedKey, const std::string& grammar, float bias);
	// The grammar a settled village takes: the best fit times its taste; `current` (in use) wins unless another beats it by Hysteresis. The
	// camp's (Default) is a grammar like the others here. Ties: the first id. `scores` (optional): each grammar's, taste included.
	std::string ChooseGrammar(const VillageLayoutRules& rules, const VillageSiteFacts& f, const std::string& seedKey, const std::string& current,
		std::map<std::string, float>* scores = nullptr);

	// The ground round a centre: `height` (null: flat), `waterDepth` (null: no water), the other clans' ground and the rest as counted. Pure.
	VillageSiteFacts ProbeVillageSite(const glm::vec2& centre, const std::function<float(float, float)>& height, const std::function<float(const glm::vec2&)>& waterDepth,
		const std::function<float(float, float)>& fertility, bool farms, const std::vector<glm::vec2>& neighbours, int killedInFights, int lineages);

	// Lineages: a member's is its topmost known ancestor, by the mother first, else the father (a founder's is itself).
	std::string LineageOf(const Society& people, const std::string& member);
	// The lineages of `living` with at least `dense` of them each (dense kin), sorted.
	std::vector<std::string> DenseLineages(const Society& people, const std::vector<std::string>& living, int dense = 3);

	struct LayoutFrame;
	// The lineage a household's house is laid by: the first of its members' lineages (LineageOf) that has an anchor in `frame`, else "".
	std::string HouseholdLineage(const Society& people, const std::vector<std::string>& members, const LayoutFrame& frame);

	// Where a village is laid: its grammar, centre, street axis (a unit vector) and each lineage's anchor.
	struct LayoutFrame
	{
		const VillageGrammar* Grammar = nullptr;
		glm::vec2 Centre{ 0.0f };
		glm::vec2 Axis{ 1.0f, 0.0f };
		std::map<std::string, glm::vec2> Anchors;
		glm::vec2 WaterDir{ 0.0f };                                 // the way to the water (a shore street's)
		std::function<float(const glm::vec2&)> ShoreDistance;      // metres from a point to the water along WaterDir (null: none known)
		std::vector<std::pair<const BuildingDef*, glm::vec2>> Around;   // the village's buildings and sites (phase 3: repel and seek)
		float Grow = 0.0f;                                          // metres its outer bands reach further with its people (VillageLayoutRules::GrowthFor)
		std::vector<std::string> GrowZones;                         // the zones that grow (the "defense" band moves out whole: walls on the edge)
		// Metres from a point to the nearest resource a layout.seek names (LayoutSeeksResource: "node:<kind>", "item:<item>", "forest", "water")
		// as the clan knows it; < 0: none known. Null: none (a frame of the tests, a clan with no body).
		std::function<float(const std::string& target, const glm::vec2& at)> ResourceGap;
		// The work place of the household whose house is being laid (the one of what it brings in most, BuildingDef::Works): its house likes
		// to stand near it. Set only while laying that house.
		bool HasWork = false;
		glm::vec2 Work{ 0.0f };
		// The quarter a new family house goes to (LayoutQuarter): its house likes to stand within QuarterRadius of it, not in the homes' band.
		bool HasQuarter = false;
		glm::vec2 Quarter{ 0.0f };
		float QuarterRadius = 0.0f;
	};
	// Where the next family house goes once the core is full (VillageLayoutRules quarters): the open quarter with room, else a new one past the
	// houses' band, on the side with the most free ground and away from the water. False: the core still has room (or no grammar, or a grid,
	// or lineage clusters, which have their own anchors). Uses f.Around.
	bool LayoutQuarter(const LayoutFrame& f, const VillageLayoutRules& rules, glm::vec2& out);
	// Metres from `at` to water deeper than 0.2 m walking along `dir`, up to `most` (then `most`): a shore street's measure.
	float MarchToWater(const std::function<float(const glm::vec2&)>& depth, const glm::vec2& at, const glm::vec2& dir, float most = 80.0f);
	inline LayoutFrame RingFrame(const VillageGrammar* g, const glm::vec2& centre) { LayoutFrame f; f.Grammar = g; f.Centre = centre; return f; }
	// A house of `lineage` in a clusters village has its anchor (else the core): the anchor, or null.
	const glm::vec2* LayoutAnchor(const LayoutFrame& f, const BuildingDef& def, const std::string& lineage);
	// The point a building's band is measured from and it faces: a ring's centre, the foot of a line's street, its lineage's anchor.
	glm::vec2 LayoutTarget(const LayoutFrame& f, const BuildingDef& def, const glm::vec2& at, const std::string& lineage = {});
	// Its distance as its band counts it (to the centre, off the street, to the anchor) and the band.
	float LayoutDistance(const LayoutFrame& f, const BuildingDef& def, const glm::vec2& at, const std::string& lineage = {});
	glm::vec2 LayoutBandIn(const LayoutFrame& f, const BuildingDef& def, const std::string& lineage = {});
	// Phase 3, a trade's footprint (BuildingLayout::Repel, Seek), weighed against the frame's Around: minus kRepelWeight x sqrt(1 - gap / repel)
	// (strong to the edge of its reach) for the nearest house within a repeller's reach (or the nearest repeller, for a house), plus kSeekWeight x Falloff(gap, kSeekHalf) for
	// the nearest building it seeks (gap: metres between the footprints' edges, roughly). Soft: never more than an ensemble's +4.
	inline constexpr float kRepelBand = 8.0f;   // a repeller's band: from the houses' outer edge, this deep at least (LayoutBandOf)
	inline constexpr float kRepelWeight = 2.0f, kSeekWeight = 0.8f, kSeekHalf = 8.0f;
	// A seek of a resource rather than a building: "node:<kind>", "item:<item>", "forest" (standing trees), "water" (the shore). Its pull is
	// kResourceWeight x 1 / (1 + gap / kResourceHalf) by the nearest (LayoutFrame::ResourceGap); a house's to its household's work place
	// kWorkWeight x 1 / (1 + gap / kSeekHalf).
	bool LayoutSeeksResource(const std::string& entry);
	inline constexpr float kResourceWeight = 2.0f, kResourceHalf = 6.0f, kWorkWeight = 1.5f;
	float LayoutTradeScore(const LayoutFrame& f, const BuildingDef& def, const glm::vec2& at);
	// The civic lots of a frame (VillageGrammar::CivicLots, LotSize), in order: a ring's and the hamlets' on the side away from the water (else
	// along the axis), then across; a line's across its street at the plaza, the land side first (none on a wet one); a grid's the four blocks
	// round the central crossing. Then further places in the same order (a second ring, further along the street, the next blocks): a place
	// another building already stands on (not a lot building) or at the water's edge passes its lot to the next, so the lots stay free from the
	// camp's first day whatever grammar comes later. Pure.
	std::vector<glm::vec2> CivicLotsOf(const LayoutFrame& f);
	// Whether a lot is taken: a building of the frame's Around within half a lot of it (`civic`: set to whether it was a lot building).
	bool LotTaken(const LayoutFrame& f, const glm::vec2& lot, bool* civic = nullptr);
	// What the free lots add to a spot: + kLotWeight x (1 - d / LotSize) by the nearest for a lot building, - kLotWeight x (1 - gap / half a
	// lot) for any other standing on one (not the plaza's own: the hearth, the lore stone).
	inline constexpr float kLotWeight = 1.5f;
	float LayoutLotScore(const LayoutFrame& f, const BuildingDef& def, const glm::vec2& at);
	// Whether `d` is what a Seek entry names: its id, or "zone:<zone>".
	bool LayoutSeeks(const std::string& entry, const BuildingDef& d);
	// What the frame adds to a spot's preference (LayoutScore of the frame's shape; a line also pays past half its length along the street).
	float LayoutScoreIn(const LayoutFrame& f, const BuildingDef& def, const glm::vec2& at, const std::string& lineage = {});

	// A grid's lot for `at`: the spot moved square to its nearest street until the building's edge is in the middle of the Setback (other shapes,
	// and the plaza's buildings: `at` itself). LayoutPlacement sets it as SitePlacement::Snap.
	glm::vec2 LayoutSnap(const LayoutFrame& f, const BuildingDef& def, const glm::vec2& at);

	// The planner's pull towards the village (its base preference when nothing else is weighed): -0.5 x distance / reach from the centre; in a
	// line village the distance off the street counts whole and along it only AlongPull of it, so the village grows as a street.
	inline constexpr float kAlongPull = 0.25f;
	float LayoutPull(const LayoutFrame& f, const glm::vec2& at, float reach);

	// A clan's choice of grammar, kept while it plans and saved with the tribe (ToJson: an older save has none; it is weighed again from what stands).
	class VillagePlan
	{
	public:
		// The camp's grammar until `settled`; then the chosen one, weighed again when the people pass a Reassess mark, a threat first appears,
		// the facts move (VillageFactsMoved: a neighbour met, trade begun, lineages grown, a grammar's requirements met) or the centre moves. Lineage anchors are kept once placed (a new dense lineage gets the free bearing farthest from the others on dry
		// ground: `dry`, null: all). True when the grammar changed.
		bool Update(const VillageLayoutRules& rules, bool settled, const VillageSiteFacts& facts, const glm::vec2& centre, const std::string& seedKey, int people,
			const std::vector<std::string>& lineages, const std::function<bool(const glm::vec2&)>& dry,
			const std::function<float(const glm::vec2&)>& waterDepth = nullptr);
		LayoutFrame Frame(const VillageLayoutRules& rules) const;
		const std::string& Grammar() const { return m_Grammar; }
		int Changes() const { return m_Changes; }
		// "village: river_line (2 changes, at 15 people; water 0.8 slope 0.1 threat 0.0 fertile 0.4 lineages 1 neighbour 0.3; scores ...)"
		std::string Line() const;
		void Clear() { *this = VillagePlan(); }
		// Saved with the tribe ("village"): the grammar, its axis and the lineages' anchors stay as they were after a load. FromJson: false (and
		// nothing changed) on a mistake.
		std::string ToJson() const;
		bool FromJson(const std::string& json);
	private:
		std::string m_Grammar;
		bool m_Settled = false, m_Chosen = false;
		glm::vec2 m_Centre{ 0.0f };
		glm::vec2 m_Axis{ 1.0f, 0.0f };
		std::map<std::string, glm::vec2> m_Anchors;
		std::function<float(const glm::vec2&)> m_Depth;
		int m_Mark = -1;               // the last Reassess mark passed
		bool m_Threat = false;
		int m_Changes = 0, m_People = 0;
		VillageSiteFacts m_Facts;
		VillageSiteFacts m_ChosenOn;   // the facts the grammar was last weighed on
		std::map<std::string, float> m_Scores;
	};

	// Phase 0: the measure of a village, to compare versions (not a goal to optimise blindly).
	struct LayoutPiece
	{
		const BuildingDef* Def = nullptr;
		glm::vec2 Pos{ 0.0f };
		float Yaw = 0.0f;
		bool Done = false;
	};
	struct LayoutZoneStats
	{
		int Count = 0;
		float MedianDistance = 0.0f;   // metres from the centre
		float Spread = 0.0f;           // 0: all on one bearing from the centre, 1: all round it (1 - the length of the mean of their bearings)
	};
	struct LayoutStats
	{
		std::string Grammar;
		int Count = 0;
		int Elsewhere = 0;                 // left out: farther than the widest band (an old camp's, before the clan moved)
		int Banded = 0, InBand = 0;        // buildings with a band, and those inside it
		int Facing = 0;                    // buildings that should face the centre
		float FacingError = 0.0f;          // their mean error, degrees
		int InPlaza = 0;                   // buildings in the plaza that may not be there
		std::map<std::string, LayoutZoneStats> Zones;   // by LayoutZoneOf ("" = none)
		float Legibility = 0.0f;           // 0..100: the mean of in band, facing (1 - error / 180) and the plaza kept (1 - in plaza / count)
		int Lots = 0, LotsCivic = 0, LotsOther = 0;   // the civic lots, those a lot building took and those another took
		std::vector<std::string> LotOthers;               // ... the kinds of the others that took one
	};
	// Phase 3, a trade's footprint measured: the houses within a repeller's reach (BuildingLayout::Repel) and the buildings that seek something
	// with it standing near (gap within 2 x kSeekHalf; counted only when what they seek stands somewhere in the village).
	struct TradeStats
	{
		int Houses = 0, Smoked = 0, Repellers = 0;
		int Seekers = 0, SeekMet = 0;
		float SeekGap = 0.0f;   // the seekers' mean gap to the nearest building they seek, metres
	};
	TradeStats MeasureTrades(const std::vector<LayoutPiece>& pieces);
	// "trades: smoke on S/H houses (R repellers), seek met M/N (gap G m)"; with commute >= 0: ", commute C m" (Tribe::HouseholdCommute).
	std::string TradesLine(const TradeStats& s, float commute = -1.0f);
	struct SitePlacement;
	// The plaza and the facing of the default grammar on a placement (its Centre, PlazaRadius and FaceCentre) for `def` around `centre`;
	// nothing when no grammar is chosen. The band (LayoutScore) is left to the caller's Prefer: a house or a better store keeps its own.
	void LayoutPlacement(SitePlacement& where, const BuildingDef& def, const glm::vec2& centre);
	// The same in a frame (its plaza, and the facing towards LayoutTarget); nothing without a grammar.
	void LayoutPlacement(SitePlacement& where, const BuildingDef& def, const LayoutFrame& frame, const std::string& lineage = {});

	LayoutStats MeasureLayout(const VillageGrammar& g, const std::vector<LayoutPiece>& pieces, const glm::vec2& centre);
	// The same in a frame: a house of a clusters village is measured from its nearest anchor.
	LayoutStats MeasureLayout(const LayoutFrame& f, const std::vector<LayoutPiece>& pieces);
	// One line: "layout: hearth_ring, 14 buildings, 9/12 in band, facing off 12 deg (10), 0 in the plaza, legibility 81; homes 5 at 12 m spread 0.80; ..."
	std::string LayoutLine(const LayoutStats& s);
	// Phase 0, kept for comparing runs: one CSV row per piece (LayoutCsvHeader's columns), prefixed with `clan`: its zone, where it stands,
	// its distance and bearing from `centre` (degrees, 0 = +z, clockwise to +x), its yaw and facing error, whether it is in its band, faces
	// the centre or stands elsewhere (past the widest band). GBSim --layout=<file.csv>.
	const char* LayoutCsvHeader();
	std::string LayoutCsv(const std::string& clan, const VillageGrammar& g, const std::vector<LayoutPiece>& pieces, const glm::vec2& centre);
	std::string LayoutCsv(const std::string& clan, const LayoutFrame& f, const std::vector<LayoutPiece>& pieces);
}
