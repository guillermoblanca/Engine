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
		glm::vec3 Daylight{ 1.0f };   // what comes in from outside, over that of the look's own hour (the skylight's sun or moon, the mouth)
		bool LampShadows = true;   // the lanterns throw shadows (GB::LampShadows)
		struct Other { glm::vec3 Head{ 0.0f }, Look{ 0.0f, 0.0f, 1.0f }; bool Lantern = false; };
		std::vector<Other> Others;   // the rest of a shared game who are in the mine: their lamps
		void Prepare(const MineShape& shape, bool real, const MineOpenings& open);
		bool Started() const { return m_Shape != nullptr; }
		GB::Scene& Scene() { return m_Scene; }
		// The air of the galleries, damp and dusty: the lanterns have a halo and the skylight a shaft.
		void SetMist(bool on);
		// The scene as the game stands: what never moves plus the wagons, the miners, the heaps and the lanterns' flicker. `eye`, `look`: who sees it
		// (their lamp, the light round them).
		void Update(const Game& game, GB::VisualCache& visuals, float dt, float time, const glm::vec3& eye, const glm::vec3& look);
		// The wagon `k` of the train: its place and way in the world.
		glm::mat4 WagonMatrix(const Game& game, int k) const;

	private:
		void Upload(GB::VisualCache& visuals);
		void AddLoad(const std::map<std::string, int>& load, int count, const glm::mat4& at, unsigned seed);

		// The lanterns of a stretch just restored: the shares of their light are worked out on a thread, the meshes that change sent a few a frame,
		// and then they are lit one after another.
		void Light(const MineOpenings& open, float dt);

		static constexpr size_t kNoPart = ~size_t(0);
		struct Piece { std::unique_ptr<GB::Mesh> MeshPtr; GB::Material Mat; glm::vec3 Center{ 0.0f }; float Radius = 0.0f; int Vein = -1, Barrier = -1, Until = -1; bool Shadow = true, LampShadow = true; size_t Part = 0; };
		const MineShape* m_Shape = nullptr;
		bool m_Real = false;
		struct Made { std::vector<MineShape::Part> Parts; std::vector<GB::RefinedMesh> Refined; /* with their versions for the shadows */ MineShape::FloorTint Tint; MineShape::LightGrid Grid; };
		std::future<Made> m_Making;
		Made m_Made;                                      // (kept: its tangents change as the lanterns are lit)
		std::future<std::vector<char>> m_Relighting;
		std::vector<float> m_Lit, m_Asked, m_Burn;        // each light's share: the meshes', the one being worked out, as it burns now
		std::vector<size_t> m_ToSend;                     // pieces whose tangents changed
		float m_Lean = 0.0f, m_Swing = 0.0f, m_SwingSpeed = 0.0f, m_Arm = -1.0f;   // the train's boxes on their springs, its lanterns on their hooks (rad); the points' lever
		float m_Round = -1.0f;                            // how lit it is round who sees it, 0..1 (< 0: not known yet)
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
