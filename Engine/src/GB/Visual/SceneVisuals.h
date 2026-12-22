#pragma once
#include "GB/Assets/Model.h"
#include "GB/Assets/ModelInstance.h"
#include "GB/Scene/Entity.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/Items.h"
#include "GB/Renderer/Mesh.h"
#include "GB/Renderer/ModelGpu.h"
#include "GB/Renderer/Renderer.h"
#include "GB/Renderer/Texture.h"
#include "GB/Visual/TextureBaker.h"
#include "GB/Visual/VisualDefs.h"
#include <functional>
#include <map>
#include <memory>
#include <string>

namespace GB
{
	// The GPU side of the visual descriptions: meshes built from a model in a state (cached by model, variant and which copies show) and the
	// procedural textures (made once, the first time a material needs them: the recipes of the library or the patterns of ProcTexture, with the
	// normal, occlusion and roughness maps they have; docs/TEXTURAS.md). Needs a GL context; keep it alive while the scene is drawn.
	class VisualCache
	{
	public:
		explicit VisualCache(const VisualLibrary& library) : m_Library(library) {}
		const VisualLibrary& Library() const { return m_Library; }
		std::string AssetDir;   // where the kit pieces' paths start (the visuals' asset folder)

		// Forgets every mesh and texture (after the library was reloaded, or the quality changed).
		void Clear() { m_Meshes.clear(); ClearTextures(); }
		void ClearTextures();
		// The side of the textures in pixels (a power of two, 16..4096); a recipe's "detail" makes its own larger or smaller, up to
		// kMaxTexture or this size if it is more. Changing it makes them again.
		void SetTextureSize(uint32_t size);
		uint32_t TextureSize() const { return m_TextureSize; }
		static constexpr uint32_t kMaxTexture = 2048;   // (4096 px: 256 MB of GPU memory for one texture's three maps)
		uint32_t TextureSizeOf(const std::string& kind) const;
		// The GPU memory of the textures that are made, in bytes, mip levels included.
		size_t TextureBytes() const;
		// Whether a texture is made on threads of its own: the first time it is needed a small one is drawn, and the whole one takes its place in
		// an UpdateTextures of a later frame (the pointers do not change). Off (the default): made whole at once, so a picture never depends on
		// the threads (captures, tests).
		void SetAsyncTextures(bool async);
		bool AsyncTextures() const { return m_Baker != nullptr; }
		// Uploads up to `most` of the textures finished since the last call; once a frame, before the scene is drawn. Returns how many.
		int UpdateTextures(int most = 1);
		size_t PendingTextures() const { return m_Baker ? m_Baker->Pending() : 0; }
		// How strong the textures' relief is drawn: 1 as the recipes say, 0 none (the albedo alone).
		void SetRelief(float strength) { if (strength != m_Relief) { m_Relief = strength; ++m_MaterialStamp; } }
		float Relief() const { return m_Relief; }
		// The colour of the season's leaves: seasonal materials (crowns, bushes) multiply their colour by it.
		glm::vec3 Foliage{ 0.22f, 0.45f, 0.16f };

		// Adds the model to the scene at `world`, with the copies `visible` shows (VisibleCopies / BuildingModel). False for an unknown model.
		// `stone`: a material of a kind of stone (VisualMaterial::Masonry "kind": "granite", "marble"...) that takes the place of the plain
		// stone of the model (Masonry "base"; on a kit piece, its glTF colour tinted by the kind's over the base's); "" = as drawn.
		// `wall`, `roof`: the materials its walls (Masonry "wash": the daub) and its roof (Masonry "roof": the thatch) are drawn with instead, the
		// roof as a smooth shell over the thatch (VisualStyles, StyleOf); "" = its own.
		bool Add(const std::string& key, const VisualModel& model, const std::vector<bool>& visible, int variant, const glm::mat4& world, Scene& scene, float maxDistance = 0.0f,
			const std::string& stone = "", const std::string& wall = "", const std::string& roof = "");
		// A model of the library in a state (fraction, see VisualPart) or a building in a phase.
		bool AddModel(const std::string& model, float fraction, int variant, const glm::mat4& world, Scene& scene, float maxDistance = 0.0f, const std::string& stone = "");
		bool AddBuilding(const std::string& building, int phase, float progress, const glm::mat4& world, Scene& scene, const std::string& stone = "",
			const std::string& wall = "", const std::string& roof = "");
		// The stone of a building or node: of the materials of kinds of stone (Masonry "kind", named as their items), the one `count` gives the
		// most of, when it is more than `plain` (the units of plain stone); "" = none. `count` reads "Built.<item>" of a building.
		std::string StoneOf(const std::function<float(const std::string& item)>& count, float plain) const;
		Material MaterialFor(const std::string& id) const;
		const Texture2D* TextureFor(const std::string& kind) const;   // its albedo
		// Every map of a texture on the GPU; Normal and Surface null for one without a relief.
		struct TextureSet
		{
			std::unique_ptr<Texture2D> Albedo, Normal, Surface;
			uint64_t Ticket = 0;                                                  // the bake it waits for (0: none)
		};
		const TextureSet* TextureSetFor(const std::string& kind) const;
		// A11: what a visuals material lends to a glTF material of a kit piece named like it (KitMaterialId): its roughness and metallic (they
		// win over the glTF's factors, so a change in visuals.json shows on every model without exporting it again), its wind (held still at
		// the bottom of the primitive, its local heights minY..maxY, or at the top with WindRoot "top") and its season (Seasonal: times the
		// leaves' colour; SeasonTint), multiplied on the glTF's colour and painted texture, which stay.
		static void ApplyKitSurface(const VisualMaterial& v, const glm::vec3& foliage, float minY, float maxY, Material& m);
		size_t CachedMeshes() const { return m_Meshes.size(); }
		size_t CachedTextures() const { return m_Textures.size(); }

	private:
		struct KitPiece;
		struct KitDraw
		{
			std::string Path;                                                     // the glTF (the variant's, KitModel)
			glm::mat4 At{ 1.0f };                                                 // where in the model
			std::string Material;                                                 // the part's material: its layers go on the piece ("" = none)
			const KitPiece* Piece = nullptr;                                      // (m_Kits never forgets one: the pointer stays good)
			std::vector<GB::Material> Materials;                                  // per object of the piece, with the stamp of Entry::MaterialStamp
			std::vector<const Mesh*> Meshes;                                      // per object: another mesh to draw it with (null = its own)
			struct Extra { size_t Object = 0; const Mesh* MeshPtr = nullptr; GB::Material Mat; };
			std::vector<Extra> Extras;                                            // more meshes drawn where an object is (the windows in a wall)
		};
		struct Entry
		{
			std::vector<std::pair<std::unique_ptr<Mesh>, std::string>> Pieces;   // mesh, material
			std::vector<KitDraw> Kit;                                             // kit pieces
			glm::vec3 Center{ 0.0f };
			float Radius = 0.0f;
			// the pieces' MaterialFor, made when the entry was last drawn with another m_MaterialStamp (T59: not looked up again for every
			// node every frame; the library is not edited without Clear, see SceneVisuals::Library)
			std::vector<Material> PieceMaterials;
			uint64_t MaterialStamp = 0;
			std::string Stone;   // the kind of stone its plain stone is drawn as (Add's `stone`)
			std::string Wall, Roof;   // the materials of its walls and roof (Add's `wall`, `roof`)
		};
		Entry& EntryFor(const std::string& key, const VisualModel& model, const std::vector<bool>& visible, int variant);
		void Emit(Entry& entry, const glm::mat4& world, Scene& scene, float maxDistance);
		uint64_t m_MaterialStamp = 1;                 // moves when what MaterialFor gives may change: the foliage colour, the texture size
		glm::vec3 m_StampFoliage{ -1.0f };
		std::string m_Key;                            // AddModel's key, kept to reuse its memory
		// a kit piece (a glTF of a modular kit), loaded once: its primitives in the rest pose
		struct KitPiece
		{
			std::shared_ptr<Model> Source;
			std::vector<RenderObject> Objects;
			// per object: the visuals material its glTF material stands for ("" = none) and its primitive's local height range (A11)
			struct Surface
			{
				std::string Material;
				float MinY = 0.0f, MaxY = 0.0f;
				const Model::Primitive* Prim = nullptr;   // (its geometry, in Source)
				// the same primitive with its texture laid in courses around the building (Dressed): a stone wall or roof drawn over it
				// tiles in metres instead of over the glTF's atlas; made the first time a building of a kind of stone needs it
				mutable std::shared_ptr<Mesh> Projected;
				mutable std::shared_ptr<Mesh> Smoothed;   // a roof's smooth shell over it (RoofShell), made the same way
				// the windows a wall material sets in it (VisualWindows), by that material: their frames and their panes
				mutable std::map<std::string, std::pair<std::shared_ptr<Mesh>, std::shared_ptr<Mesh>>> Windows;
			};
			std::vector<Surface> Surfaces;
			glm::vec3 Min{ 0.0f }, Max{ 0.0f };
			bool Failed = false;
		};
		const KitPiece* Kit(const std::string& path);
		static const Mesh* Projected(const KitPiece::Surface& s);
		static const Mesh* Smoothed(const KitPiece::Surface& s);
		static const std::pair<std::shared_ptr<Mesh>, std::shared_ptr<Mesh>>& Windows(const KitPiece::Surface& s, const std::string& material, const VisualWindows& w);
		std::map<std::string, KitPiece> m_Kits;
		const VisualLibrary& m_Library;
		uint32_t m_TextureSize = 512;
		float m_Relief = 1.0f;
		mutable std::unique_ptr<TextureBaker> m_Baker;                            // SetAsyncTextures
		std::map<std::string, Entry> m_Meshes;
		mutable std::map<std::string, TextureSet> m_Textures;
	};

	// Draws the entities whose look is data: resource nodes (by the node's model, in the state of its Amount), buildings (H8's construction sites and
	// buildings: tag "Building.Kind.<id>" with the attributes Phase and Work, or the standalone "Building.<id>" with Phase and Progress of
	// BuildingVisuals.h) and creatures (gameplay tag "Animal.<x>": the fox as the animated Fox.glb, the
	// rabbit as a procedural body). It is the EntityRenderer's visual hook: an entity it draws is not drawn by its own primitives, nor are its
	// children, so the scene data (and the save) keep the primitive parts as they were and a build without the visuals still shows them.
	class SceneVisuals
	{
	public:
		explicit SceneVisuals(std::string assetDir = "") : m_AssetDir(std::move(assetDir)), m_Cache(Library) { m_Cache.AssetDir = m_AssetDir; }
		void SetAssetDir(std::string dir) { m_AssetDir = std::move(dir); m_Cache.AssetDir = m_AssetDir; }

		VisualLibrary Library;   // the live "visuals" section (the content packs load it; call Cache().Clear() after a reload)
		VisualCache& Cache() { return m_Cache; }
		bool Enabled = true;
		// H16: resource nodes farther than this from the camera are not drawn (0: no limit). A procedural node is up to ~2900 triangles; a forest of
		// them far away is the cost, not the look. The editor sets it from the quality preset.
		float NodeDrawDistance = 0.0f;
		// A45: told of every creature drawn (its entity's name and where it stands), so the crops it walks through lean (GB/Effects/WorkEffects.h)
		std::function<void(const std::string& name, const glm::vec3& at)> CreatureDrawn;

		// The node definitions (model and capacity of each kind); the attribute reader gives the live value of an entity's attribute (the gameplay
		// world's), without it the entity's own GameplayComponent is read.
		void SetNodes(const std::map<std::string, ResourceNodeDef>* nodes) { m_Nodes = nodes; }
		// H8's building definitions (phases and the work each takes): a site's progress is its phase plus the work done over the work needed, and
		// it is drawn with the visual phases of the same id at the same share of the whole build (H8's three shelter phases over the four visual ones).
		void SetBuildings(const std::map<std::string, BuildingDef>* buildings) { m_Buildings = buildings; }
		using AttributeReader = std::function<bool(const std::string& entity, const std::string& attribute, float& value)>;
		void SetAttributes(AttributeReader reader) { m_Read = std::move(reader); }

		// What an entity is drawn as (CPU, no GL): kind "node", "building" or "creature", the model and its state.
		struct Look
		{
			std::string Kind, Model;
			float Fraction = 1.0f;
			int Variant = 0;
			int Phase = 0;
			float Progress = 1.0f;
			std::string Stone;   // the material of the kind of stone it is built of or made of ("" = its own: VisualCache::Add)
			std::string Wall, Roof;   // the materials of its walls and roof by what they were made of ("" = its own: VisualCache::Add)
		};
		bool Describe(const Entity& entity, Look& look) const;
		void DressOf(const Entity& entity, const std::string& building, Look& look) const;   // its Wall and Roof

		// The EntityRenderer hook. True when it drew the entity.
		bool Draw(const EntityWorld& world, EntityId id, const glm::mat4& matrix, Scene& scene);
		// Advances the creatures' animations (and measures how fast each moved, for its clip).
		void Update(float dt);
		// Forgets the creatures' instances (the world was rebuilt).
		void Reset() { m_Creatures.clear(); }

	private:
		bool ReadAttribute(const Entity& e, const std::string& name, float& value) const;
		bool DrawCreature(const Entity& e, EntityId id, const CreatureVisual& c, const glm::mat4& matrix, Scene& scene);

		std::string m_AssetDir;
		VisualCache m_Cache;
		const std::map<std::string, ResourceNodeDef>* m_Nodes = nullptr;
		const std::map<std::string, BuildingDef>* m_Buildings = nullptr;
		AttributeReader m_Read;
		std::map<std::string, std::unique_ptr<Model>> m_Models;   // creature models by path (null: failed, not retried)
		struct Creature
		{
			std::unique_ptr<ModelInstance> Instance;
			glm::vec3 Last{ 0.0f };
			float Speed = 0.0f;
			std::string Clip;
			bool Seen = false;
		};
		std::map<EntityId, Creature> m_Creatures;
		float m_Dt = 0.0f;
	};
}
