#pragma once
#include "Look.h"
#include "GB/Renderer/EnvironmentMap.h"
#include "GB/Renderer/Particles.h"
#include "GB/Renderer/Scene.h"
#include "GB/World/Water.h"
#include "GB/Visual/SceneVisuals.h"
#include <functional>
#include <memory>
#include <vector>

namespace GB::Incremental
{
	// The ruined village as seen: its light, sky and fog (LookAir), mixed with the island's by where the eye is; the mist on its ground and the
	// crows. Outside its box and its edge the scene is exactly the look's own.
	class RuinsView
	{
	public:
		// After the look's light is in the scene. `sky`: the look's sky file and what was made of it (null: it has none).
		void Init(const Look& look, const std::string& assets, GB::EnvironmentMap* sky, GB::Scene& scene, const std::vector<GB::WaterSurface*>& seas, const std::function<float(float, float)>& ground);
		// The scene's light for an eye at `eye`; the mist and the crows move on by dt. `walker`: somebody whom the crows see.
		void Update(GB::Scene& scene, const glm::vec3& eye, float dt, bool walker);
		void Draw(GB::VisualCache& visuals, GB::Scene& scene, float time) const;
		float Inside() const { return m_Inside; }
		bool Startled() { const bool s = m_Startled; m_Startled = false; return s; }   // a crow has just flown off

	private:
		static constexpr int kSkies = 12;
		struct Crow { LookCrow Perch; float Away = -1.0f; glm::vec3 Way{ 0.0f }; };   // Away: seconds since it flew off (< 0: on its perch)
		struct Sea { GB::WaterSurface* Surface; glm::vec3 Shallow, Deep; };
		LookAir m_Air;
		GB::Environment m_Env;                                       // the look's own, to go back to
		GB::DirectionalLight m_Sun;
		float m_Shafts = 0.0f, m_Saturation = 1.0f, m_EyeMost = 1.0f, m_Inside = -1.0f, m_BaseLight = 1.0f, m_AirLight = 1.0f;
		std::vector<std::unique_ptr<GB::EnvironmentMap>> m_Skies;    // the mixes, from near the look's to all the air's
		std::vector<float> m_SkyLight;                               // their mean light
		std::vector<Sea> m_Seas;
		std::unique_ptr<GB::ParticleSystem> m_Mist;
		std::vector<Crow> m_Crows;
		bool m_Startled = false;
	};
}
