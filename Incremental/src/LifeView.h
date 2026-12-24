#pragma once
#include "Look.h"
#include "GB/Renderer/Particles.h"
#include "GB/Renderer/Scene.h"
#include "GB/Renderer/Texture.h"
#include "GB/Visual/SceneVisuals.h"
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace GB::Incremental
{
	// A gull in the air: `at` its middle, the bill toward +z; flap -1 (wings down) .. 1 (up), 0 gliding.
	void DrawGull(GB::VisualCache& visuals, GB::Scene& scene, const glm::mat4& at, float flap);

	// What lives and moves by itself in a look (LookLife): gulls, dolphins, bass, butterflies, lizards, the boat under sail, and the particles of
	// each place (leaves, pollen, spray, smoke, bees, fireflies). Only to look at; what is far from the eye costs nothing.
	class LifeView
	{
	public:
		void Init(const LookLife& life, const std::string& textures, const glm::vec3& wind, const std::function<float(float, float)>& ground);
		// `walker`: somebody the lizards see; `built`: whether a goal is.
		void Update(GB::Scene& scene, const glm::vec3& eye, float time, float dt, bool walker, const std::function<bool(const std::string&)>& built, float hour);
		void Draw(GB::VisualCache& visuals, GB::Scene& scene) const;
		const GB::Texture2D* Bits() const { return m_Bits.get(); }   // the sheet of splinters, bark, shards and leaves (JuiceFx too)

	private:
		struct Place { LookLife::Effect Def; std::unique_ptr<GB::ParticleSystem> System; std::vector<float> Next; bool Zone = false, On = false; float Rate = 0.0f; };
		struct Lizard { LookLife::Lizard Def; float Run = 0.0f, Gone = 0.0f; bool Fled = false; };   // Run: metres run toward its hole
		float Random();

		LookLife m_Life;
		std::function<float(float, float)> m_Ground;
		std::unique_ptr<GB::Texture2D> m_Bits, m_Spray;
		std::vector<Place> m_Places;
		std::unique_ptr<GB::ParticleSystem> m_Splash;      // of a dolphin through the surface
		std::vector<std::vector<bool>> m_Out;              // school -> fish -> out of the water at the last update
		std::vector<Lizard> m_Lizards;
		glm::vec3 m_Eye{ 0.0f };
		float m_Time = 0.0f;
		float m_Gulls = 1.0f, m_Small = 1.0f;              // the share of them that is about at this hour
		uint32_t m_Rng = 0x51F15E3Du;
	};
}
