#pragma once
#include "Colliders.h"
#include "Day.h"
#include "IncrementalData.h"
#include "GB/Renderer/AirSettings.h"
#include "GB/World/Birds.h"
#include "GB/World/FishSchools.h"
#include "GB/World/Terrain.h"
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

// The look of the island (look_real.json; LoadLook takes the name of its file): its light and sky, its ground's pictures, the visuals laid over
// visuals_incremental.json and the plants and stones scattered for the eye alone. Its heavy files are in a pack of their own (assets/realistic,
// made by Incremental/tools/realistic/build_pack.py); without the pack the island is drawn with its plain shapes. CPU only: the game reads the
// pictures and draws. Decor has no part in the loop; only the models the look names in "solids" stand in the way.
namespace GB::Incremental
{
	struct LookLayer   // a kind of the ground from pictures (TerrainLayerTextures::PhotoLayer)
	{
		std::string Kind, Albedo, Surface;   // "sand", "rock", "path", "dry", "grass", "gravel", "litter"; the pictures' paths under the assets
		float TileMetres = 3.0f, Contrast = 0.5f;
		bool Triplanar = false, BrokenTiles = false;
	};

	struct DecorRule   // copies of a model spread over the ground
	{
		std::string Model;                   // a model of the visuals
		std::string Where;                   // "meadow", "cliff", "brink", "foot", "beach", "shallows", "coast", "terrace", "ground", "verge" (DecorSpot)
		float Per100 = 10.0f;                // tries per 100 m2 of ground
		float Clump = 0.0f;                  // 0..1: gathered in patches of ~5 m
		glm::vec2 Scale{ 0.8f, 1.2f };
		float Sink = 0.0f;                   // metres (times the scale) it goes into the ground
		bool Tilt = false;                   // lies along the ground's slope (stones of the bed) instead of upright
		bool Rest = false;                   // only where the ground bears it: a loose rock does not hang on the wall of a cliff
		float Reach = 0.0f;                  // drawn up to this far (m; 0: always)
		glm::vec4 Box{ -1e6f, -1e6f, 1e6f, 1e6f };   // plan: min x, min y, max x, max y
	};

	struct DecorPiece   // one copy, by hand or from a rule
	{
		std::string Model, Needs, Until;     // Needs: a goal that must be built for it to be there ("" = always); Until: one with which it goes
		bool Hand = false;                   // placed by the look's list, not by a rule
		glm::vec3 Up{ 0.0f, 1.0f, 0.0f };    // the way its top points
		bool Stack = false;                  // a wall: courses of it go down under the piece until they reach the ground
		bool Verge = false;                  // of a "verge" rule: small, on the worn edge of a path
		bool OnCrag = false;                 // the crags do not keep off it: it stands on them
		bool AtSea = false;                  // stands on the sea's level, wherever it is (the mountains across the water)
		glm::vec2 At{ 0.0f };                // world x, z
		float Height = 0.0f;                 // world y (from the ground when LoadLook reads it: PlaceDecor adds the ground)
		float Yaw = 0.0f, Scale = 1.0f, Reach = 0.0f;
		std::vector<glm::vec2> Ride;         // a wagon of a line in the open, by hand only: its way (world x, z), from out of sight to its end; full out, `Back` home
		std::string Back, Wheels;            // its model empty; its axle (at the wheels' centre, 0.29 m up and 0.4 m each way of its middle)
		float Spin = 0.0f;                   // turns a minute round its own z (a water wheel), by hand only
		Motion Move;                         // moves by itself ("motion", as an element's part: a buoy bobs, a lantern swings), by hand only
	};

	struct LookPerson   // somebody of the village (village.json), while what they need is there and it is their hour
	{
		size_t Body = 0;                     // which of people.json
		glm::vec2 At{ 0.0f };                // world x, z
		float Yaw = 0.0f, Lift = 0.0f;       // degrees; metres over the ground (the seat of who sits)
		std::string Act, Needs;
		float Every = 0.0f, Lasts = 1e9f;    // seconds: does it again so often, for so long (0: all the time)
		glm::vec2 Hours{ 0.0f };
	};

	struct LookLight   // a lantern, lit from dusk to dawn (DayLook::Lit)
	{
		glm::vec2 At{ 0.0f };                // world x, z
		float Height = 0.0f;                 // world y (from the sea's level); with OnGround, over the ground there ("lift")
		bool OnGround = false;
		bool Shadow = false;                 // what stands round it throws a shadow (GB::LampShadows)
		float Intensity = 4.0f, Radius = 4.0f;
		glm::vec3 Color{ 1.0f, 0.55f, 0.2f };
		std::string Needs, Until;            // a goal that must be built for it to be there, and one that takes it away
		bool Always = false;                 // it burns by day too
		float Early = 0.0f;                  // hours it is lit before the others
		glm::vec2 Hours{ 0.0f };             // it burns only from one hour to another (past midnight too), whatever the others do
		float Shy = 0.0f;                    // it goes out while the player is within so many metres
		float Turn = 0.0f;                   // 0..1: when, among them, it is lit
	};

	// A place with an air of its own (the ruined village: haze, less sun, paler), at whatever hour it is: all of it inside the box, none of it Edge
	// metres outside, and in between a mix. It is the player's eye that is in it.
	struct LookAir   // (over the hour's own light: DayLook)
	{
		glm::vec4 Box{ 0.0f };               // plan: min x, min y, max x, max y
		float Edge = 12.0f;
		float Sun = 1.0f, Sky = 1.0f, Shafts = 1.0f, Saturation = 1.0f;   // times the hour's
		glm::vec3 Tint{ 1.0f }, FogTint{ 1.0f };                          // of the sky and of the haze
		float FogDensity = 0.0f;             // more of it
		float Mist = 0.0f;                   // wisps of mist lying on its ground (alive at once)
		glm::vec3 MistColor{ 0.4f };
		bool Has() const { return Box.z > Box.x; }
		float At(glm::vec2 plan) const;      // 0 outside .. 1 inside
	};

	struct LookMist   // the lit air (GB::AirSettings), and the places where there is more of it
	{
		struct Place { glm::vec4 Box{ 0.0f }; float Edge = 12.0f, More = 1.0f, Sun = 1.0f, Dust = 1.0f; };   // plan, as LookAir; times the density, what the sun is worth in it, the dust
		GB::AirSettings Air;
		std::vector<Place> Places;
	};

	struct LookLamp   // the lamp of the lighthouse, once lit (LighthouseView)
	{
		glm::vec2 At{ 0.0f };                // world x, z
		float Height = 0.0f, Period = 14.0f; // world height; seconds a turn takes
		float Reach = 70.0f, Beam = 0.05f, Intensity = 20.0f;   // metres of beam, its light, the light on the gallery
		glm::vec3 Color{ 1.0f, 0.8f, 0.5f };
		bool Has() const { return Height != 0.0f; }
	};

	struct LookCrow   // a crow (or a gull) on its perch; it flies off when somebody comes near
	{
		glm::vec3 At{ 0.0f };                // world
		float Yaw = 0.0f;
		bool Gull = false, OnGround = false; // OnGround: no height was given, it stands on the ground
	};

	// What lives and moves by itself (LifeView): only to look at, nothing of it is in the game. World x, z everywhere.
	struct LookLife
	{
		struct Flutter { glm::vec2 At{ 0.0f }; float Radius = 3.0f; int Count = 3, Kind = 0; };        // butterflies over a flowered spot
		struct Lizard { glm::vec2 At{ 0.0f }, Hide{ 0.0f }; float Lift = 0.0f; };                      // basks at At, runs to Hide when somebody comes
		struct Sail { glm::vec2 Centre{ 0.0f }, Half{ 100.0f }; float Speed = 2.0f, Start = 0.0f; };   // a boat round an ellipse; Start: a share of it
		struct Effect   // particles of a place: "leaves", "pollen", "bees", "fireflies" fill a zone round the eye; "spray", "smoke" come from At
		{
			std::string Kind, Needs, Until;  // Needs, Until: goals between which it is there
			glm::vec4 Box{ 0.0f };           // plan: min x, min y, max x, max y
			std::vector<glm::vec3> At;       // world
			float Count = 40.0f, Reach = 60.0f, Size = 1.0f;
			glm::vec2 Hours{ 0.0f };         // from one to another (past midnight too); 0, 0: at every hour
		};
		std::vector<BirdFlock> Flocks;
		std::vector<FishSchool> Schools;
		std::vector<Flutter> Butterflies;
		std::vector<Lizard> Lizards;
		std::vector<Sail> Sails;
		std::vector<Effect> Effects;
		glm::vec2 GullHours{ 0.0f }, SmallHours{ 0.0f };   // when the gulls are about (they come from the sea and go back to it), and butterflies and lizards; 0, 0: always
	};
	// The boat's place on its way at `time`, its heading (radians round +y from +z) in Yaw.
	glm::vec2 SailAt(const LookLife::Sail& sail, double time, float& yaw);

	struct Look
	{
		LookLife Life;
		std::string Story;                   // the hidden story's file of the content folder (Story.h; "" none)
		LookAir Air;
		LookMist Mist;
		DayLook Day;                         // the light by the hour (none: the look's own stays, as it is written)
		std::vector<LookCrow> Crows;
		std::set<std::string> Lanterns;      // the models of the decor whose glass shines only while they burn (as the light within a metre of them does)
		std::string HandLantern, OrderBoard;
		bool Elders = false;                  // the old automatons that can be mended (elders.json) are there
		std::vector<LookPerson> Villagers;
		glm::vec2 Hearth{ 0.0f }, Anvil{ 0.0f };   // the forge's, plan x, y
		bool Village = false;                 // the village can be repaired (village.json)
		bool Clay = false;                    // the old kiln of the vega (clay.json) is there
		LookLamp Lamp;
		// Zones and the pass at Pass that open with another hito in this look (the village's, whose own is not in this version yet: nothing is
		// sold, bought or worked there)
		struct Gate { std::string From, To; std::set<std::string> Zones; glm::vec2 Pass{ 0.0f }; };
		std::vector<Gate> Gates;
		std::string Pack, Visuals, Models;   // the folder that must exist; a visuals file; the folder whose models replace those of the same name
		std::string SkyMap;                  // an HDR sky
		float SkyTurn = 0.0f, SkyExposure = 1.0f;     // turns, 0..1
		float SunAzimuth = 160.0f, SunElevation = 45.0f, SunIntensity = 3.0f;   // degrees (azimuth from +z toward +x: where the sun stands)
		glm::vec3 SunColor{ 1.0f }, SkyTop{ 0.2f, 0.4f, 0.8f }, SkyHorizon{ 0.7f }, SkyGround{ 0.3f }, FogColor{ 0.7f };
		float Ambient = 1.0f, FogDensity = 0.0008f, ShadowRadius = 40.0f, ShadowNear = 0.0f, ShadowFar = 0.0f;   // (near, far: the shadow in cascades)
		float FieldSky = 0.0f, FieldBounce = 0.0f;   // the light field: how much what stands about hides the sky, what the bounced light is worth (both 0: none)
		float SunShafts = 0.0f;              // PostSettings::SunShafts
		float EyeKey = 0.0f, EyeMost = 1.0f;  // the eye opens in the shade: the light it brings the view to, up to EyeMost times (0: it does not)
		float SSAO = 0.0f, SSAORadius = 0.7f, Contrast = 1.06f, Saturation = 1.0f, SplitTone = 1.0f;
		glm::vec3 SeaShallow{ 0.0f }, SeaDeep{ 0.0f };
		std::vector<IslandDesc::WaterPoint> StreamWater;   // the stream's water (IslandDesc::StreamWater) and its look
		glm::vec3 StreamShallow{ 0.20f, 0.42f, 0.34f }, StreamDeep{ 0.02f, 0.13f, 0.12f };
		float StreamClarity = 1.6f;
		float SeaWindSea = 0.0f, SeaSurf = 0.0f, SeaLace = 0.0f;   // WaterParams::WindSea, Surf, Lace
		float SeaClarity = 1.8f, SeaFoam = 1.0f, SeaFoamWidth = 0.35f, SeaWaves = 1.0f;
		glm::vec3 GrassBase{ 0.1f }, GrassTip{ 0.4f }, GrassDry{ 0.5f };
		float GrassHeight = 1.0f;
		bool RaggedCoast = false;            // IslandDesc::RaggedCoast
		float CragHeight = 0.0f;             // IslandDesc::CragHeight
		std::set<std::string> CragFree;      // IslandDesc::CragFree
		std::vector<IslandDesc::CragBlock> Cliffs;   // IslandDesc::CragBlocks
		std::vector<Zone> Terraces;                  // rect zones of its own
		std::vector<glm::vec3> BedKeeps;             // plan x, y, radius: the floors of those the paths' beds do not climb onto ("keep")
		struct Way { std::vector<PathPoint> Points; float Width = 0.0f, Shoulder = 0.0f; };   // (no points: the island's own; width 0: the island's own)
		std::map<std::string, Way> Paths;    // a path of the island -> the way it goes in this look
		float PathBed = 0.0f;                // IslandDesc::PathBed
		float Seabed = 0.0f;                 // IslandDesc::Seabed
		std::set<std::string> Litter;        // IslandDesc::Litter
		std::vector<Zone> LitterPatches;     // IslandDesc::LitterPatches
		std::vector<glm::vec3> Open;         // plan x, y, radius: views kept open, with no crag and no tree of a rule
		std::vector<Zone> Trodden;           // IslandDesc::Trodden
		std::vector<glm::vec3> TroddenTint;  // IslandDesc::TroddenTint
		// What stands in a box of the plan (min x, min y, max x, max y, as layout.json has it) moved by By: the house nearer the cove. Gone: the
		// props in it are not there in this look, whose own pieces take their place. Turn: degrees more of its yaw.
		struct Move { glm::vec4 Box{ 0.0f }; glm::vec2 By{ 0.0f }; float Turn = 0.0f; bool Gone = false; std::string Element; };   // Gone: the props in the box, or with Element the ones of that element, whatever their kind
		std::vector<Move> Moves;
		std::map<std::string, float> Shoal;  // zone -> its Zone::Shoal in this look
		struct FarModel { std::string Model; float From = 30.0f; };
		std::vector<LookLight> Lights;
		// The automatons sitting on the station's stands: a trade's id -> the model that takes the place of the one on its feet while it charges
		// there; "" -> the one asleep on each stand until an automaton is bought for it.
		std::map<std::string, std::string> Seated;
		std::map<std::string, FarModel> Far;   // model -> its light version, drawn past From m (and the one that casts the shadow)
		// What stands in the way of a piece of the model, in its frame (metres): the middle x, z, the size along x and z (0 along z: round, x its
		// diameter), its top and bottom, and the one variant of the model it is of (-1: any; DecorVariant). And the ground its floor covers (size along x, z): no grass and no scatter there.
		struct SolidBox { glm::vec2 At{ 0.0f }, Size{ 1.0f }; float Height = 1.0f, Bottom = -0.5f; int Variant = -1; };   // (into the ground: a slope leaves no gap under it)
		std::map<std::string, std::vector<SolidBox>> Solids;
		std::map<std::string, std::vector<SolidBox>> ElementSolids;   // element id -> its solids where the look's model has another shape than colliders.json's (or none: walked through)
		std::set<std::string> Soft;            // the models that are walked through: plants, floors, small things (every model placed is in Solids or here)
		// A floor one walks on over the ground (the dock's planks and the way up to them): a box of the plan, its height at its south and north
		// edges over the ground of the place `Over`.
		struct Deck { glm::vec2 Min{ 0.0f }, Max{ 0.0f }, Over{ 0.0f }; float South = 0.0f, North = 0.0f; };
		std::vector<Deck> Decks;
		// The ground a model needs under it (half its size along x and z, and the most it may sink, metres at scale 1): it goes down until no
		// side of it hangs over a slope, and a rule's copy that would have to go deeper is not there.
		struct Seat { glm::vec2 Half{ 0.3f }; float Most = 0.3f; };
		std::map<std::string, Seat> Seats;
		std::set<std::string> Tilts;         // elements of the layout that lie along the ground's slope (a beached boat) instead of level
		std::map<std::string, glm::vec2> Clears;
		std::map<std::string, float> Spread;          // model -> how far what it is reaches from its middle, at scale 1: a piece put by a rule keeps that far from what is placed by hand
		std::vector<LookLayer> Layers;
		std::map<std::string, std::array<float, 3>> Tint;   // IslandDesc::Tint
		std::vector<DecorRule> Rules;
		std::vector<DecorPiece> Pieces;
	};

	// The look's shape of the island onto the content's: the coast, the terraces, the moved elements, the crags with all that they keep clear
	// of, the shoals, the tints. Once per content.
	void ApplyLookGround(const Look& look, Content& content);

	// Reads look_<name>.json of the content folder: "" or what is wrong (and `look` as it was).
	std::string LoadLook(const std::string& dir, const std::string& name, Look& look);

	// Which of its variants a piece at a world point is drawn as (0..2; a model with fewer goes round again).
	inline int DecorVariant(float x, float z) { return static_cast<int>(std::abs(x * 7.3f) + std::abs(z * 3.1f)) % 3; }

	// The least a rule's piece must be to stand in the way (m, over its base): the small rocks strewn about are walked over.
	constexpr float kSmallPiece = 0.6f;
	// The look's own shapes of the game's elements (Look::ElementSolids) in place of colliders.json's.
	void ApplyLookSolids(const Look& look, ColliderSet& colliders);
	// The solids of the placed pieces that are there (`built`: whether a goal is), for the player's world.
	void AddDecorSolids(const Look& look, const std::vector<DecorPiece>& placed, const std::function<bool(const std::string&)>& built, std::vector<GB::SolidObstacle>& out);

	// The look's decks as ground for who walks in `world` (and dry: no water stands over them).
	void AddDecks(const Look& look, GB::CharacterWorld& world);

	// Whether a rule's place fits a world point, and the way it faces there (world x, z; down the slope or toward the drop; zero = any way).
	bool DecorSpot(const std::string& where, const Terrain& terrain, const IslandDesc& desc, glm::vec2 at, glm::vec2& facing);
	// How far under `base` the lowest ground lies that a piece's seat covers (metres, 0 = none of it hangs).
	float SeatGap(const Look::Seat& seat, const Terrain& terrain, const DecorPiece& piece, float base);
	bool IsDecorPlace(const std::string& where);

	// The pieces of the look on their ground and the rules' copies; `taken`: where nothing may stand (the footprints). Deterministic.
	std::vector<DecorPiece> PlaceDecor(const Look& look, const Terrain& terrain, const IslandDesc& desc, const std::function<bool(float, float)>& taken);
}
