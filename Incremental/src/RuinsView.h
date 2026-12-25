#pragma once
#include "Look.h"
#include "GB/Renderer/Particles.h"
#include "GB/Renderer/Scene.h"
#include "GB/Visual/SceneVisuals.h"
#include <functional>
#include <memory>
#include <vector>

namespace GB::Incremental
{
	// The ruined village as seen: its haze over the hour's light (LookAir), by where the eye is; the mist on its ground and the
	// crows. Outside its box and its edge the scene is as the hour has it.
	class RuinsView
	{
	public:
		void Init(const Look& look, const std::function<float(float, float)>& ground);
		// The scene's light, which has just been set for the hour, as an eye at `eye` has it; the mist and the crows move on by dt. `gloom`: how much of its air is left (0..1). `walker`: somebody
		// whom the crows see.
		void Update(GB::Scene& scene, const glm::vec3& eye, float dt, bool walker, float gloom = 1.0f);
		void Draw(GB::VisualCache& visuals, GB::Scene& scene, float time) const;
		float Inside() const { return m_Inside; }
		bool Startled() { const bool s = m_Startled; m_Startled = false; return s; }   // a crow has just flown off

	private:
		struct Crow { LookCrow Perch; float Away = -1.0f; glm::vec3 Way{ 0.0f }; };   // Away: seconds since it flew off (< 0: on its perch)
		LookAir m_Air;
		float m_Inside = 0.0f;
		std::unique_ptr<GB::ParticleSystem> m_Mist;
		std::vector<Crow> m_Crows;
		bool m_Startled = false;
	};
}
