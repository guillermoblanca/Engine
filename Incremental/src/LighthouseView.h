#pragma once
#include "Look.h"
#include "GB/Renderer/Particles.h"
#include "GB/Renderer/Scene.h"
#include "GB/World/Water.h"
#include <memory>
#include <vector>

namespace GB::Incremental
{
	// The end of the hidden story as seen: the lighthouse lit (two beams that go round in the haze, the light on its gallery) or the island left
	// in peace (a quieter sea). Told by Game::Told; with neither, the scene is exactly the look's own.
	class LighthouseView
	{
	public:
		void Init(const LookLamp& lamp, const std::vector<GB::WaterSurface*>& seas);
		void Update(GB::Scene& scene, bool lit, bool peace, float dt);

	private:
		LookLamp m_Lamp;
		std::unique_ptr<GB::ParticleSystem> m_Beam;
		struct Sea { GB::WaterSurface* Surface; float Wind, Surf; };
		std::vector<Sea> m_Seas;   // and their own WindSea
		float m_Turn = 0.0f, m_Calm = 0.0f;
		bool m_Lit = false, m_First = true;
	};
}
