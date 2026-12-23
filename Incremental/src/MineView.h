#pragma once
#include "Game.h"
#include "MineShape.h"
#include "GB/Renderer/Mesh.h"
#include "GB/Renderer/Scene.h"
#include "GB/Visual/SceneVisuals.h"
#include <future>
#include <memory>
#include <vector>

namespace GB::Incremental
{
	// The mine as drawn: a scene of its own (its rock and timbers from MineShape, the lanterns' light, the day through the skylight), apart
	// from the island's. Prepare makes the meshes on a thread of its own as soon as the mine can be entered; the first Update waits for them.
	class MineView
	{
	public:
		void Prepare(const MineShape& shape, bool real);
		bool Started() const { return m_Shape != nullptr; }
		GB::Scene& Scene() { return m_Scene; }
		// The scene as the game stands: what never moves plus the wagons, the miners, the heaps and the lanterns' flicker.
		void Update(const Game& game, GB::VisualCache& visuals, float dt, float time);
		// The wagon `k` of the train: its place and way in the world.
		glm::mat4 WagonMatrix(const Game& game, int k) const;

	private:
		void Upload(GB::VisualCache& visuals);
		void AddLoad(const std::map<std::string, int>& load, int count, const glm::mat4& at, unsigned seed);

		struct Piece { std::unique_ptr<GB::Mesh> MeshPtr; GB::Material Mat; glm::vec3 Center{ 0.0f }; float Radius = 0.0f; int Vein = -1; bool Barrier = false, Shadow = true; };
		const MineShape* m_Shape = nullptr;
		bool m_Real = false;
		struct Made { std::vector<MineShape::Part> Parts; MineShape::FloorTint Tint; };
		std::future<Made> m_Making;
		std::vector<std::unique_ptr<GB::Texture2D>> m_Pictures;
		std::unique_ptr<GB::Texture2D> m_Tint;   // the floor's (MineShape::Tint)
		std::vector<Piece> m_Pieces;
		std::vector<std::unique_ptr<GB::Mesh>> m_Heaps;
		std::map<std::string, GB::Material> m_OreMaterials;
		std::unique_ptr<GB::ParticleSystem> m_Beam, m_Motes;
		glm::vec3 m_SkyTop{ 0.0f }, m_BeamDir{ 0.0f, -1.0f, 0.0f };
		float m_BeamLength = 20.0f, m_BeamClock = 0.0f;
		uint32_t m_Rng = 77u;
		float Random() { m_Rng ^= m_Rng << 13; m_Rng ^= m_Rng >> 17; m_Rng ^= m_Rng << 5; return static_cast<float>(m_Rng & 0xFFFFFF) / 16777216.0f; }
		GB::Scene m_Scene;
	};
}
