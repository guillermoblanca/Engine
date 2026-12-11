#pragma once
// The layout of a village (distribución del pueblo, docs/DISTRIBUCION_PUEBLO.md): where each kind of building likes to stand, as a field of
// preference over the spots the planner already tries (PlaceSite), never a veto on whether it is built. A grammar (the "layouts" section,
// assets/data/layouts.json) says how far from the village's centre each zone of buildings likes to stand (a band), how big the plaza kept free
// round the centre is, and which way the buildings face. A building may carry its own band, facing and leave to stand in the plaza ("layout" of
// buildings.json: BuildingLayout). Phase 1 ships one grammar, hearth_ring: a plaza round the fire with the lore stone and the totem at its
// edge, the houses round it with their doors to it, stores and workshops further out, fields beyond.
//
// Everything here is pure: it reads a grammar, a building and places, and answers numbers. The planner (Tribe::PlanSettlement) adds the score
// to its preference and the yaw to the site; GBSim's --report prints LayoutLine (phase 0: the measure, to compare versions). CPU only.
#include "GB/Gameplay/Buildings.h"
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	struct VillageGrammar
	{
		std::string Id, Name;                       // "hearth_ring"; Name in English (the interface translates it)
		float PlazaRadius = 0.0f;                   // metres round the centre no building stands in but those with layout.plaza (0: no plaza)
		std::map<std::string, glm::vec2> Bands;     // zone -> metres from the centre (min, max) its buildings like to stand at
		std::string Face = "none";                  // how the buildings face by default: "plaza" (the door to the centre) or "none" (never turned)
		float BandWeight = 1.2f;                    // how much standing out of the band costs: BandWeight for every BandScale metres out
		float BandScale = 10.0f;
		bool operator==(const VillageGrammar&) const = default;
	};

	struct VillageLayoutRules
	{
		std::map<std::string, VillageGrammar> Grammars;
		std::string Default;                        // the grammar of a village that has not chosen one ("" or unknown: none, the rings as before)
		const VillageGrammar* Find(const std::string& id) const;
		const VillageGrammar* Pick() const { return Find(Default); }
		bool operator==(const VillageLayoutRules&) const = default;
	};

	// The "layouts" section over `rules`: "" or why it is wrong (then nothing changed). A grammar is added or replaced whole, by id.
	//   { "layouts": { "default": "<id>", "grammars": { "<id>": { "name": ..., "plazaRadius": m, "face": "plaza|none", "bandWeight": w,
	//     "bandScale": m, "bands": { "<zone>": [ min, max ], ... } } } } }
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
	};
	struct SitePlacement;
	// The plaza and the facing of the default grammar on a placement (its Centre, PlazaRadius and FaceCentre) for `def` around `centre`;
	// nothing when no grammar is chosen. The band (LayoutScore) is left to the caller's Prefer: a house or a better store keeps its own.
	void LayoutPlacement(SitePlacement& where, const BuildingDef& def, const glm::vec2& centre);

	LayoutStats MeasureLayout(const VillageGrammar& g, const std::vector<LayoutPiece>& pieces, const glm::vec2& centre);
	// One line: "layout: hearth_ring, 14 buildings, 9/12 in band, facing off 12 deg (10), 0 in the plaza, legibility 81; homes 5 at 12 m spread 0.80; ..."
	std::string LayoutLine(const LayoutStats& s);
	// Phase 0, kept for comparing runs: one CSV row per piece (LayoutCsvHeader's columns), prefixed with `clan`: its zone, where it stands,
	// its distance and bearing from `centre` (degrees, 0 = +z, clockwise to +x), its yaw and facing error, whether it is in its band, faces
	// the centre or stands elsewhere (past the widest band). GBSim --layout=<file.csv>.
	const char* LayoutCsvHeader();
	std::string LayoutCsv(const std::string& clan, const VillageGrammar& g, const std::vector<LayoutPiece>& pieces, const glm::vec2& centre);
}
