#pragma once
#include "GB/Renderer/Particles.h"
#include <array>
#include <functional>
#include <glm/glm.hpp>
#include <memory>
#include <string>

namespace GB { struct Scene; }

// La isla que se hace sola: the particles of "un día de jugo" (the director 2026-12-22): what flies off a strike (splinters and needles from
// the pines, dust and shards from the stone; sparks on a critical, gold on a fortune or a golden one), the rock that bursts, the pine that hits
// the ground (dust along its trunk, needles from its crown), the logs appearing, the coins of a sale and the gold motes of a work built.
// One engine particle system per look (GB::ParticleSystem, alpha blended but for the sparks and the gold), all emitted with EmitAt; colours
// from the palette of elements.json (Pino tronco, Madera clara, Verde pino, Verde olivo, Caliza, Arena, Silex, Trigo dorado, Fuego) in linear RGB.
namespace GB::Incremental
{
	class JuiceFx
	{
	public:
		// ground: the terrain height (the pieces bounce on it)
		void Init(std::function<float(float, float)> ground);
		// Adds the systems to scene.Particles (once; they live as long as this object).
		// The sheet of real bits (LifeView::Bits: splinters, bark, shards, leaves) in place of the plain chunk; null: as they were.
		void Dress(const GB::Texture2D* bits);
		void AddToScene(GB::Scene& scene) const;
		void Update(float dt);

		// level: 0 a plain strike, 1 a critical, 2 a fortune strike or a golden pine or load. toward: from the struck point to the viewer.
		void Strike(const glm::vec3& at, const glm::vec3& toward, const std::string& material, int level);
		// Needles shaken off a pine's crown by a strike (crown: the top of the tree).
		void Needles(const glm::vec3& crown, float radius, int count);
		void RockBreak(const glm::vec3& at);
		void Sparks(const glm::vec3& at, const glm::vec3& way, int count);   // off a braked wheel
		// The felled pine on the ground: from its base along `fall` (unit, horizontal), `length` metres.
		void TreeLands(const glm::vec3& base, const glm::vec3& fall, float length);
		void LogsAppear(const glm::vec3& at);
		void Coins(const glm::vec3& at, int amount);
		void Built(const glm::vec3& centre, float radius, float height);

		size_t Live() const;

	private:
		enum Sys { Splinter, Bark, Leaf, LeafOlive, Dust, Shard, ShardDark, Spark, Gold, Mote, Count };
		void Emit(Sys s, const glm::vec3& at, const glm::vec3& direction, float cone, glm::vec2 speed, int count);

		std::array<std::unique_ptr<GB::ParticleSystem>, Count> m_Systems;
		uint32_t m_Rng = 0x2F6B1D3Bu;
		float Random();   // [0, 1)
	};
}
