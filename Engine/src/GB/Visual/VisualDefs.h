#pragma once
#include "GB/Effects/WorkFxLook.h"
#include "GB/Renderer/MaterialLayers.h"
#include "GB/Visual/ProcMesh.h"
#include "GB/Visual/TextureGraph.h"
#include "GB/World/TilledGround.h"
#include <glm/glm.hpp>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	// What things look like, as data (the "visuals" section of a content pack, assets/data/visuals.json): procedural models for the resource
	// nodes, the props the tribe carries, the piles in the stores, the creatures and the buildings phase by phase, made of a few shapes (box,
	// cylinder, blob, blade) with materials that use the procedural textures (ProcTexture). Pure data plus the CPU builders that turn a
	// description and a state (how full a node is, which phase a building is in) into meshes; the GL side is VisualCache, the drawing hook
	// SceneVisuals. Nothing here changes the simulation: a node, a building or a member looks like its state, the state does not depend on it.

	// Windows set in a wall drawn with this material ("windows" of a wall material, VisualCache::Emit): `Count` panes of `Glass` in a frame of
	// `Frame`, `Width` x `Height` m, centred at `At` of the wall's height, the first `Turn` degrees round from the building's +x and the others
	// evenly round it. A window falls where the wall is: one whose line from the middle meets no wall (a doorway) is left out.
	struct VisualWindows
	{
		std::string Glass, Frame;
		int Count = 0;
		float Width = 0.55f, Height = 0.6f;
		float At = 0.55f;
		float Turn = 90.0f;
		bool operator==(const VisualWindows&) const = default;
	};

	struct VisualMaterial
	{
		glm::vec3 Color{ 0.7f };          // linear albedo, multiplied with the texture
		std::string Texture;              // a recipe (VisualLibrary::Textures) or a ProcTexture kind ("bark"); "" = flat colour
		float UVScale = 1.0f;             // texture repeats per metre
		float Roughness = 0.8f;
		float Metallic = 0.0f;
		glm::vec3 Emissive{ 0.0f };
		float Grain = 0.0f;               // the renderer's noise bump (rocks)
		float Wind = 0.0f;                // sway in the wind (crowns, grass)
		// A11: where a kit piece (shape "model") of this material is held still: "bottom" (the plants: it sways more the higher) or "top" (a
		// thatch, tied at the ridge and free at the eave). Measured on each glTF primitive's own height; the procedural parts sway from the
		// model's ground up, as before.
		std::string WindRoot = "bottom";
		// T332: the height (m, in the model) over which the procedural parts sway from nothing at the ground to all of Wind: low plants (a crop
		// under a metre) sway at their tips with 1, the trees with the default 3
		float WindHeight = 3.0f;
		bool Seasonal = false;            // takes the season's foliage colour (crowns, bushes)
		// A11: 0..1, how much of the season's hue it takes, at the same brightness (straw that greens in spring and browns in autumn): the
		// colour (or a kit piece's painted texture) times mix(1, foliage / luminance(foliage), SeasonTint). 0: none. See SeasonTint().
		float SeasonTint = 0.0f;
		bool DoubleSided = false;         // blades of grass and straw
		bool Push = false;                // A45: leans away from the people walking through it ("workFx.push"; needs Wind)
		std::string Surface = "opaque";   // "opaque", "cutout" (alpha-tested) or "translucent" (blended); see MATERIALES.md
		MaterialLayers Layers;            // procedural layers ("moss", "grain"...) and their parameters (GB/Renderer/MaterialLayers.h)
		// T101: the procedural interior map of the transmission layer ("layers": {"transmission": {"interior": {"map": "<kind>", "depth",
		// "strength", "tint"}}}); "" = none. Its numbers go into Layers["transmission"] as "interior.depth"... The texture is made by
		// ProcTexture::GenerateInterior and set as Material::InteriorMap by whoever builds the render material (VisualCache).
		std::string InteriorMap;
		// The stone of the buildings ("masonry"): "base" = the plain stone of a building's parts, which a building built mostly of another stone
		// draws with that stone's material instead; "kind" = the material of a kind of stone, named as its item ("granite", "marble"). A building
		// remembers what it was built with ("Built.<item>", GB/Gameplay/Buildings.h). "wash" = the daub of its walls, which takes some of that
		// stone's hue (a granite house's walls pinker, a basalt one's darker), and "roof" = the thatch of its roofs. A "kind" names the materials
		// its buildings' walls and roofs are drawn with instead (`Wall`: the daub becomes dressed stone; `Roof`: the thatch becomes slabs);
		// without them the walls only take its hue and the roofs stay. "" = none of these.
		std::string Masonry;
		std::string Wall, Roof;
		VisualWindows Windows;            // windows in a wall of this material ("windows"; Count 0 = none)
		bool operator==(const VisualMaterial&) const = default;
	};

	// One shape of a model, repeated `Count` times by `Layout`. Its state window: it is drawn while the state fraction f (a node's Amount over
	// its capacity, 1 for a model without state) is in (ShowFrom, ShowTo]; ShowFrom < 0 includes the depleted node (f = 0), so [-1, 0] is a part
	// that only a depleted node has (the stump). With `Progressive` the copies go one by one: copy i is drawn while f > ShowFrom + (ShowTo -
	// ShowFrom) * i / Count, so a bush loses a cluster of berries for every few taken.
	struct VisualPart
	{
		std::string Name;
		std::string Shape = "box";        // "box", "cylinder" (Size = bottom diameter, height, top diameter; top 0 = cone), "blob" (Size = radii),
		                                  // "blade" (Size = width, height, lean), "model" (a kit piece: Model)
		glm::vec3 Position{ 0.0f };
		glm::vec3 Size{ 1.0f };
		glm::vec3 Rotation{ 0.0f };       // degrees: pitch (x), yaw (y), roll (z)
		std::string Material;
		std::string Model;                // shape "model": a piece of a modular kit (a glTF/GLB under the assets, drawn as it is; Size scales it).
		                                  // Its Material, if any, only lends its layers (moss...) to the whole piece. A11: each glTF material
		                                  // named like a visuals material (KitMaterialId) takes that material's roughness, metallic, wind and
		                                  // season (Seasonal, SeasonTint); its painted textures and colour stay the glTF's
		std::vector<std::string> Models;  // shape "model": one piece per variant (copy of variant v uses Models[v % size]); overrides Model
		int Sides = 8;                    // cylinder
		float Bend = 0.0f;                // cylinder: the top leans this far (metres)
		int Detail = 1;                   // blob: subdivisions (0..3)
		float Rough = 0.25f;              // blob: how lumpy
		float Flat = -2.0f;               // blob: flatten below this (in unit radii; > -1 sits it on the ground)
		int Count = 1;
		std::string Layout = "ring";      // "ring" (Radius, Arc degrees), "row" (along X, Spacing), "stack" (rows of Columns along X, Spacing apart, layers
		                                  // up by Size.y... of logs), "scatter" (a golden-angle disc of Radius)
		float Radius = 0.0f, Arc = 360.0f, Spacing = 0.3f;
		int Columns = 3;
		float Jitter = 0.0f;              // 0..1: copies vary in size, place and turn by the variant's seed
		bool Face = true;                 // ring and scatter copies turn to face out
		float ShowFrom = -1.0f, ShowTo = 1.0f;
		bool Progressive = false;
		bool operator==(const VisualPart&) const = default;
	};

	struct VisualModel
	{
		std::vector<VisualPart> Parts;
		int Variants = 3;                 // instances pick one by a hash of their name: not every tree the same
		std::string Note;
		bool operator==(const VisualModel&) const = default;
	};

	// A building raised in phases (foundation stakes, frame, walls, roof...). The parts of the phases before the current one are all there; those of
	// the current one appear in order as its progress goes from 0 to 1 (copy by copy, part by part), so a site grows stake by stake. A phase past the
	// last is the finished building.
	struct BuildingVisualPhase
	{
		std::string Name;
		std::vector<VisualPart> Parts;
		bool operator==(const BuildingVisualPhase&) const = default;
	};

	// T256: a spot inside a store building where one pile of what it keeps is drawn (in the building's own frame, under its roof or its raised
	// floor), the pile model scaled down to fit.
	struct StoreSlot
	{
		glm::vec3 Pos{ 0.0f };
		float Scale = 0.5f;
		float Yaw = 0.0f;                 // degrees
		bool operator==(const StoreSlot&) const = default;
	};

	struct BuildingVisual
	{
		std::vector<BuildingVisualPhase> Phases;
		glm::vec2 Footprint{ 3.0f };      // metres (x, z): what H8 clears and reserves
		std::vector<StoreSlot> StoreSlots;   // T256: where what a store building holds is drawn, the fullest kind first (none: in the middle)
		std::string Note;
		bool operator==(const BuildingVisual&) const = default;
	};

	// How a carried thing is drawn and where (see PropVisuals.h): a model and the socket it hangs from, moved by an offset in the socket's frame.
	// The kit pieces of a model (parts of shape "model") that are visible: the part's index and where the copy goes in the model.
	std::vector<std::pair<size_t, glm::mat4>> ModelPieces(const struct VisualModel& model, const std::vector<bool>& visible, int variant);
	// The glTF a kit part draws for a variant: Models[variant % size] when it has a list, else Model.
	const std::string& KitModel(const VisualPart& part, int variant);

	struct PropLook
	{
		std::string Model;                // a model of VisualLibrary::Models
		glm::vec3 Offset{ 0.0f };         // metres, in the socket's frame
		glm::vec3 Rotation{ 0.0f };       // degrees
		bool operator==(const PropLook&) const = default;
	};

	// A creature drawn by the visuals instead of its primitives: a glTF model with its clips (the fox), or a procedural model (the rabbit).
	struct CreatureVisual
	{
		std::string Model;                // a glTF/FBX path under the assets, or "" for Procedural
		std::string Procedural;           // a model of VisualLibrary::Models
		float Length = 0.6f;              // the model is scaled so its longest side is this (metres)
		float Yaw = 0.0f;                 // degrees that turn the model's front to +Z
		std::string Idle, Walk, Run;      // clip names (glTF)
		float RunSpeed = 1.6f;            // m/s from which it runs
		bool operator==(const CreatureVisual&) const = default;
	};

	// Piles in a store: per item tag (most specific match wins), a model whose copies (Progressive, state = units / Full) show how much there is.
	struct PileVisual
	{
		std::string Model;
		int Full = 20;                    // units at which the pile is drawn whole
		bool operator==(const PileVisual&) const = default;
	};

	// What the tribe carries (PropVisuals.h): the look of each item, where a tool family rests while walking and which family each work uses,
	// what a load in the arms looks like and with which locomotion set it is carried.
	struct CarryRule
	{
		std::vector<std::string> Tags;    // the load is of these (by tag prefix); empty = anything
		std::string Look;                 // a PropLook
		std::string Set;                  // locomotion set while carrying it ("box", "holding", "wheelbarrow")
		int MinUnits = 3;                 // carried in the arms from this many units (fewer go in the bag)
		bool operator==(const CarryRule&) const = default;
	};

	struct PropRules
	{
		std::map<std::string, PropLook> Looks;                // look id -> model, offset
		std::map<std::string, std::string> Items;             // item id -> look id (what it looks like when shown)
		std::map<std::string, std::string> RestSockets;       // tool family / container tag -> socket while not in use ("hip_r", "back")
		std::map<std::string, std::string> WorkTools;         // ability or activity -> tool family taken in the right hand ("Chop" -> Item.Tool.Axe)
		std::map<std::string, std::string> HandLooks;         // activity -> look in the left hand ("stoke" -> firewood, "eat" -> berries)
		std::vector<CarryRule> Carry;                         // first match wins, by order
		std::vector<std::string> CarryJobs{ "deposit", "haul" };   // the jobs that carry the load in the arms
		int MaxShown = 3;                                     // at most this many props at once
		// U5: what a member of a role wears ("outfits": { "<role>": { "color": [r, g, b], "props": [ { "name", "socket", "look" } ] } }): its trade's
		// colour on the model's darker materials (the clan's is on the brightest) and pieces always on it (a cap, a satchel, a tool on the back)
		struct OutfitPiece
		{
			std::string Name, Socket, Look;                   // the prop's name ("outfit:<name>"), where it hangs and how it looks
			bool operator==(const OutfitPiece&) const = default;
		};
		struct Outfit
		{
			glm::vec3 Color{ -1.0f };                         // negative = none
			std::vector<OutfitPiece> Props;
			bool operator==(const Outfit&) const = default;
		};
		std::map<std::string, Outfit> Outfits;
		bool operator==(const PropRules&) const = default;
	};

	// Where the hands go during an action (TribeVisuals' reach layer): the contact point of the target, as a height above its origin and a
	// distance from it toward the actor, between two fractions of the montage, with a weight.
	struct ReachRule
	{
		std::string Hand = "right";       // "right", "left" or "both"
		float Height = 1.0f;
		float Toward = 0.2f;              // metres from the target's centre toward whoever acts
		float From = 0.25f, To = 0.75f;   // window of the montage
		float Weight = 0.7f;
		bool operator==(const ReachRule&) const = default;
	};

	// How a building's walls and roof are drawn by what they were made of ("styles": {"share", "walls": {id: {...}}, "roofs": {id: {...}}}):
	// a style takes the part when its items are more than `share` of what that part's phases asked for ("Built.walls.<item>",
	// "Built.roof.<item>", GB/Gameplay/Buildings.h). The part is then drawn with `material`, or, with `ofKind`, with the wall or roof of the
	// kind of stone it took most of (a granite wall rubble of granite). None: the building's own daub and thatch.
	struct VisualStyle
	{
		std::vector<std::string> Items;
		std::string Material;
		bool OfKind = false;
		std::string Walls;   // a roof's: the material of the walls under it when they have no style of their own ("walls"; "" = keep them)
		float Share = 0.0f;  // its own share of the part it needs ("share"; 0 = VisualStyles::Share): glass shows from a little of it
		bool operator==(const VisualStyle&) const = default;
	};
	struct VisualStyles
	{
		float Share = 0.5f;
		std::map<std::string, VisualStyle> Walls, Roofs;
		bool operator==(const VisualStyles&) const = default;
	};

	struct VisualLibrary
	{
		TextureRecipes Textures;                                      // procedural textures as data ("textures", TextureGraph.h); one named as a ProcTexture kind takes its place
		std::map<std::string, VisualMaterial> Materials;
		std::map<std::string, VisualModel> Models;                    // nodes (by their model id: "tree", "berry_bush"...), props, piles, creatures
		std::map<std::string, BuildingVisual> Buildings;
		std::map<std::string, CreatureVisual> Creatures;              // by species tag ("Animal.Fox")
		std::map<std::string, PileVisual> Piles;                      // by item tag
		std::map<std::string, ReachRule> Reach;                       // by ability or activity
		PropRules Props;
		TilledLook Fields;                                            // T332: the tilled ground of the fields ("fields", GB/World/TilledGround.h)
		WorkFxLook WorkFx;                                            // A45: the field work's particles and the pushed plants ("workFx", GB/Effects/WorkFxLook.h)
		VisualStyles Styles;                                          // the look of walls and roofs by what they were made of ("styles")
		bool operator==(const VisualLibrary&) const = default;
	};

	// The "visuals" section: { "textures": {id: {recipe}} (TextureGraph.h), "materials": {id: {...}}, "models": {id: {"variants", "note", "parts": [...]}}, "buildings": {id: {"footprint", "phases":
	// [{"name", "parts"}]}}, "creatures", "piles", "reach", "props": {"looks", "items", "rest", "work", "hand", "carry", "carryJobs", "maxShown"}, "fields": {...} (TilledLook), "workFx": {...} (WorkFxLook) }.
	// A material may say its "surface" (opaque, cutout, translucent) and switch on "layers" of the registry ({"moss": {"amount": 0.4, "color":
	// [r, g, b]}}); an unknown layer or parameter, a value of the wrong type or out of range is a mistake. A model part may give "models": [one
	// glTF per variant] instead of "model".
	// Entries replace those of the same id (a pack can redraw one model); a part's fields that are missing take their defaults. Checks that every
	// part names a known shape and an existing material, every look an existing model and every building phase has parts; on any mistake
	// returns what is wrong and changes nothing.
	std::string LoadVisuals(const std::string& json, VisualLibrary& library);
	// The style a building's walls (roof = false) or roof take, by the units of each item that part took (`took`) out of the `asked` units its
	// phases needed, and the material that draws them; {"", ""} = its own (VisualStyles).
	std::pair<std::string, std::string> StyleOf(const VisualLibrary& library, bool roof, const std::function<float(const std::string&)>& took, float asked);
	std::string LoadVisualsFile(const std::string& path, VisualLibrary& library);
	// The library as a document LoadVisuals reads back to the same library.
	std::string VisualsToJson(const VisualLibrary& library);

	// ---- the CPU builders

	// One mesh per material of the visible parts of a model.
	struct VisualPiece
	{
		MeshData Mesh;
		std::string Material;
	};

	// Which copies of each part are drawn at state fraction `fraction` (see VisualPart): one flag per copy, part after part. Equal masks give the
	// same mesh, so they key the GPU cache.
	std::vector<bool> VisibleCopies(const VisualModel& model, float fraction);
	std::string MaskKey(const std::vector<bool>& mask);
	// MaskKey(VisibleCopies(model, fraction)) appended to `key`, without the two in between (VisualCache::AddModel, every node every frame).
	void AppendMaskKey(const VisualModel& model, float fraction, std::string& key);
	// The meshes of a model in a state: `variant` (0..Variants-1) seeds the jitter of the copies.
	// `ownPlace`: the materials whose copies each take a place of their own in the texture (a scattered one: without it every block of a wall,
	// mapped from its own corner, would show the same piece of it).
	std::vector<VisualPiece> BuildVisual(const VisualModel& model, const std::vector<bool>& visible, int variant,
		const std::function<bool(const std::string& material)>& ownPlace = {});
	inline std::vector<VisualPiece> BuildVisual(const VisualModel& model, float fraction, int variant) { return BuildVisual(model, VisibleCopies(model, fraction), variant); }
	// The variant of a named instance (a hash of the name modulo the model's variants).
	int VisualVariant(const VisualModel& model, const std::string& instance);

	// A building in a phase with a progress (0..1) through it, as a model: every part of the phases up to `phase` and, in `visible`, which copies
	// are up (all of the phases before, the first `progress` of the current one, copy by copy in the order they are listed). `phase` >= the number
	// of phases is the finished building; a negative phase is an empty site.
	VisualModel BuildingModel(const BuildingVisual& building, int phase, float progress, std::vector<bool>& visible);
	// How many copies of the current phase are up at `progress` (and of all the phase): the adapter's report and the tests' measure.
	int BuildingCopies(const BuildingVisual& building, int phase, float progress, int* total = nullptr);

	// A11: what a material with a SeasonTint multiplies its colour by in a season whose leaves are `foliage` (VisualCache::Foliage): the
	// season's hue at the same luminance, mixed with white by `amount` (0..1). Neutral (1, 1, 1) at 0 and for a grey foliage.
	glm::vec3 SeasonTint(const glm::vec3& foliage, float amount);
	// A11: the visuals material id a glTF material name stands for: the name without a Blender duplicate suffix (".001"), "" for "".
	std::string KitMaterialId(const std::string& gltfName);

	// Triangles of a set of pieces (the budget checks).
	size_t VisualTriangles(const std::vector<VisualPiece>& pieces);
}
