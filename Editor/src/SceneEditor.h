#pragma once
#include "Commands.h"
#include "Properties.h"
#include "GB/Game/Entity.h"
#include "GB/Renderer/Camera.h"
#include "GB/World/WorldGen.h"
#include <functional>
#include <string>
#include <vector>

namespace GB::Editor
{
	struct Ray
	{
		glm::vec3 Origin{ 0.0f };
		glm::vec3 Dir{ 0.0f, 0.0f, -1.0f };
	};

	// Ray through a point of the viewport (`mouse` in 0..1, origin top-left).
	Ray ScreenRay(const Camera& camera, glm::vec2 mouse, float aspect);
	// Nearest hit with the entity's bounds (primitives: their exact shape; models and lights: a sphere). `t` is in units of ray.Dir.
	bool RayHitEntity(const EntityWorld& world, EntityId id, const Ray& ray, float& t);
	// The same for an entity whose world matrix is already known (T458: the pick makes it once per parent, not up the chain for each).
	bool RayHitEntityAt(const Entity& entity, const glm::mat4& world, const Ray& ray, float& t);
	// Where a ray meets a height field (marching out to 1.5 km, then halving the step): `t` in units of ray.Dir. False: the sky, or the ray
	// starts under the ground. (T458: the radial's ground and the pick's.)
	bool RayGround(const std::function<float(float, float)>& height, const Ray& ray, float& t);
	// Parameter along the axis (origin + t * dir) closest to the ray: the basis of dragging along a gizmo axis.
	float RayAxisParam(const Ray& ray, const glm::vec3& axisOrigin, const glm::vec3& axisDir);
	// Screen position (pixels, origin top-left) of a world point; false when it is behind the camera.
	bool ProjectToScreen(const glm::mat4& viewProj, const glm::vec3& p, glm::vec2 viewportSize, glm::vec2& out);

	// The scene being edited: an EntityWorld plus selection, undo/redo and the commands that change it. No GL and no
	// ImGui, so scripts, agents and tests drive exactly what the panels do.
	class SceneEditor
	{
	public:
		SceneEditor();

		EntityWorld& World() { return m_World; }
		const EntityWorld& World() const { return m_World; }

		// Where new entities appear (the editor keeps it at the camera's focus point).
		void SetSpawnPoint(const glm::vec3& p) { m_Spawn = p; }
		EntityId Selected() const { return m_Selected; }
		void Select(EntityId id);
		EntityId Pick(const Ray& ray) const;
		EntityId Resolve(const std::string& token) const;   // "12", a name, or "sel"

		// Undo works on whole-scene snapshots (JSON). Commit records the current state when it changed. A scene of more than kUndoEntities
		// (the trees and wild nodes of a map of kilometres) keeps no snapshots: writing one is seconds, and a hundred of them gigabytes.
		static constexpr size_t kUndoEntities = 20000;
		void Commit();
		void MarkDirty() { m_Dirty = true; }                 // a property was edited; committed once nothing is being dragged
		void Tick(bool interacting) { if (m_Dirty && !interacting) { m_Dirty = false; Commit(); } }
		bool Undo();
		bool Redo();
		size_t UndoDepth() const { return m_Undo.size(); }
		size_t RedoDepth() const { return m_Redo.size(); }

		// Exposes the selected entity as "sel.*" properties (rebuilt whenever the selection or its components change).
		void Bind(PropertyRegistry& props);
		void Register(CommandRunner& commands);

		// The editor's asset folder: model paths are stored relative to it.
		void SetAssetRoot(std::string root) { m_AssetRoot = std::move(root); }
		// `add <cube|sphere|plane|light|file.glb> [x y z]`: a primitive, a light or a glTF model (validated), selected afterwards.
		CommandResult Add(const std::vector<std::string>& args);

		// The generated world's trees and rocks live in the scene as entities (PropComponent), so they can be picked,
		// moved and deleted like anything else. Returns how many were created; the undo history starts afresh.
		size_t PopulateEnvironment(const std::vector<TreePlacement>& trees, const std::vector<RockPlacement>& rocks);
		void RemoveEnvironment();                              // entities tagged "world" (what the user added stays)
		void ResetHistory();
		// Local bounding sphere of a prop (trees and rocks have no mesh): lets the ray pick them.
		using PropBoundsFn = std::function<bool(const PropComponent&, glm::vec3& center, float& radius)>;
		void SetPropBounds(PropBoundsFn fn) { m_PropBounds = std::move(fn); }
		// T458: a prop's own drawn shape for the pick (a tree: its trunk, branches and leaves as drawn, WorldInstance::RayHitTree), instead of the
		// sphere of PropBounds, whose radius of half a tree's height covered the trees behind it (PropBounds stays the wall the clans walk round).
		// NoShape: the prop has none of its own (a rock: its sphere); Miss: the ray passes it, or it is not drawn; Hit: `t` (units of ray.Dir)
		enum class PropHit { NoShape, Miss, Hit };
		using PropHitFn = std::function<PropHit(const PropComponent&, const glm::mat4& world, const Ray& ray, float& t)>;
		void SetPropHit(PropHitFn fn) { m_PropHit = std::move(fn); }
		// T458: how far from its foot a prop may reach as drawn at size 1 (0: not known): a prop with no parent whose ball the ray misses is
		// turned away before its matrix is made (the pick walks every entity of a map: tens of thousands of trees)
		using PropReachFn = std::function<float(const PropComponent&)>;
		void SetPropReach(PropReachFn fn) { m_PropReach = std::move(fn); }
		// T458: where the ray meets the ground (false: it does not, or starts under it): what is behind the ground is not under the mouse
		using GroundHitFn = std::function<bool(const Ray& ray, float& t)>;
		void SetGroundHit(GroundHitFn fn) { m_GroundHit = std::move(fn); }
		// T458: everything the ray meets in front of the ground, the first first (Pick takes it; `pick ray` lists them)
		struct PickHit { EntityId Id = NullEntity; float T = 0.0f; };
		std::vector<PickHit> PickAll(const Ray& ray, float* groundAt = nullptr) const;

		// Called by NewScene so the application can drop the generated world too (an empty scene: camera and sun only).
		std::function<void()> OnNewScene;
		// Called when the world is replaced by another whose ids mean other entities: NewScene (after the Clear), Load (a scene file) and
		// ReplaceWorld (a loaded game). The application forgets what it keeps by id there (the EntityRenderer's playing models: T53). Not called
		// by undo and redo (the same ids are the same entities) nor by PopulateEnvironment (new entities take new ids).
		std::function<void()> OnWorldReplaced;

		// Puts another scene in place (a loaded game): selection and undo history start afresh.
		void ReplaceWorld(EntityWorld&& world);

		CommandResult NewScene();
		CommandResult Save(const std::string& path);
		CommandResult Load(const std::string& path);
		std::string Describe(EntityId id) const;

	private:
		CommandResult EntityCommand(const std::vector<std::string>& args);
		void Rebind();
		void Restore(const std::string& snapshot);

		EntityId Group(const std::string& name);

		std::string m_AssetRoot;
		PropBoundsFn m_PropBounds;
		PropHitFn m_PropHit;
		PropReachFn m_PropReach;
		GroundHitFn m_GroundHit;
		EntityWorld m_World;
		EntityId m_Selected = NullEntity;
		PropertyRegistry* m_Props = nullptr;
		std::string m_Current;
		std::vector<std::string> m_Undo, m_Redo;
		bool m_Dirty = false;
		glm::vec3 m_Spawn{ 0.0f };
	};
}
