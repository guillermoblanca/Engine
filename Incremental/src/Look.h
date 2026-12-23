#pragma once
#include "Colliders.h"
#include "IncrementalData.h"
#include "GB/World/Terrain.h"
#include <functional>
#include <string>
#include <vector>

// A look of the island besides the game's own (--look=<name>: assets/data/incremental/look_<name>.json): its light and sky, its ground's
// pictures, the visuals laid over visuals_incremental.json and the plants and stones scattered for the eye alone. Its heavy files are in a
// pack of their own (assets/realistic, made by Incremental/tools/realistic/build_pack.py, not in git); without the pack the game keeps its own
// look. CPU only: the game reads the pictures and draws. Decor has no part in the loop; only the models the look
// names in "solids" stand in the way.
namespace GB::Incremental
{
	struct LookLayer   // a kind of the ground from pictures (TerrainLayerTextures::PhotoLayer)
	{
		std::string Kind, Albedo, Surface;   // "sand", "rock", "path", "dry", "grass"; the pictures' paths under the assets
		float TileMetres = 3.0f, Contrast = 0.5f;
		bool Triplanar = false, BrokenTiles = false;
	};

	struct DecorRule   // copies of a model spread over the ground
	{
		std::string Model;                   // a model of the visuals
		std::string Where;                   // "meadow", "cliff", "brink", "foot", "beach", "shallows", "coast" (DecorSpot)
		float Per100 = 10.0f;                // tries per 100 m2 of ground
		float Clump = 0.0f;                  // 0..1: gathered in patches of ~5 m
		glm::vec2 Scale{ 0.8f, 1.2f };
		float Sink = 0.0f;                   // metres (times the scale) it goes into the ground
		float Reach = 0.0f;                  // drawn up to this far (m; 0: always)
		glm::vec4 Box{ -1e6f, -1e6f, 1e6f, 1e6f };   // plan: min x, min y, max x, max y
	};

	struct DecorPiece   // one copy, by hand or from a rule
	{
		std::string Model, Needs;            // Needs: a goal that must be built for it to be there ("" = always)
		bool OnCrag = false;                 // the crags do not keep off it: it stands on them
		bool AtSea = false;                  // stands on the sea's level, wherever it is (the mountains across the water)
		glm::vec2 At{ 0.0f };                // world x, z
		float Height = 0.0f;                 // world y (from the ground when LoadLook reads it: PlaceDecor adds the ground)
		float Yaw = 0.0f, Scale = 1.0f, Reach = 0.0f;
	};

	struct Look
	{
		std::string Pack, Visuals, Models;   // the folder that must exist; a visuals file; the folder whose models replace those of the same name
		std::string SkyMap;                  // an HDR sky
		float SkyTurn = 0.0f, SkyExposure = 1.0f;     // turns, 0..1
		float SunAzimuth = 160.0f, SunElevation = 45.0f, SunIntensity = 3.0f;   // degrees (azimuth from +z toward +x: where the sun stands)
		glm::vec3 SunColor{ 1.0f }, SkyTop{ 0.2f, 0.4f, 0.8f }, SkyHorizon{ 0.7f }, SkyGround{ 0.3f }, FogColor{ 0.7f };
		float Ambient = 1.0f, FogDensity = 0.0008f, ShadowRadius = 40.0f;
		float SSAO = 0.0f, SSAORadius = 0.7f, Contrast = 1.06f, Saturation = 1.0f, SplitTone = 1.0f;
		glm::vec3 SeaShallow{ 0.0f }, SeaDeep{ 0.0f };
		float SeaWindSea = 0.0f, SeaLace = 0.0f;   // WaterParams::WindSea, Lace
		float SeaClarity = 1.8f, SeaFoam = 1.0f, SeaFoamWidth = 0.35f, SeaWaves = 1.0f;
		glm::vec3 GrassBase{ 0.1f }, GrassTip{ 0.4f }, GrassDry{ 0.5f };
		float GrassHeight = 1.0f;
		bool RaggedCoast = false;            // IslandDesc::RaggedCoast
		float CragHeight = 0.0f;             // IslandDesc::CragHeight
		std::set<std::string> CragFree;      // IslandDesc::CragFree
		std::vector<IslandDesc::CragBlock> Cliffs;   // IslandDesc::CragBlocks
		std::vector<Zone> Terraces;                  // rect zones of its own
		std::map<std::string, std::vector<PathPoint>> Paths;   // a path of the island -> the way it goes in this look
		// What stands in a box of the plan (min x, min y, max x, max y, as layout.json has it) moved by By: the house nearer the cove.
		struct Move { glm::vec4 Box{ 0.0f }; glm::vec2 By{ 0.0f }; };
		std::vector<Move> Moves;
		std::map<std::string, float> Shoal;  // zone -> its Zone::Shoal in this look
		struct FarModel { std::string Model; float From = 30.0f; };
		std::map<std::string, FarModel> Far;   // model -> its light version, drawn past From m (and the one that casts the shadow)
		// What stands in the way of a piece of the model, in its frame (metres): the middle x, z, the size along x and z (0 along z: round, x its
		// diameter) and the height. And the ground its floor covers (size along x, z): no grass and no scatter there.
		struct SolidBox { glm::vec2 At{ 0.0f }, Size{ 1.0f }; float Height = 1.0f; };
		std::map<std::string, std::vector<SolidBox>> Solids;
		std::map<std::string, glm::vec2> Clears;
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

	// The solids of the placed pieces that are there (`built`: whether a goal is), for the player's world.
	void AddDecorSolids(const Look& look, const std::vector<DecorPiece>& placed, const std::function<bool(const std::string&)>& built, std::vector<GB::SolidObstacle>& out);

	// Whether a rule's place fits a world point, and the way it faces there (world x, z; down the slope or toward the drop; zero = any way).
	bool DecorSpot(const std::string& where, const Terrain& terrain, const IslandDesc& desc, glm::vec2 at, glm::vec2& facing);
	bool IsDecorPlace(const std::string& where);

	// The pieces of the look on their ground and the rules' copies; `taken`: where nothing may stand (the footprints). Deterministic.
	std::vector<DecorPiece> PlaceDecor(const Look& look, const Terrain& terrain, const IslandDesc& desc, const std::function<bool(float, float)>& taken);
}
