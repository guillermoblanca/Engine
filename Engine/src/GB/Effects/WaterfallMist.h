#pragma once
#include "GB/Renderer/Particles.h"
#include "GB/Renderer/Renderer.h"
#include "GB/World/RiverData.h"
#include <memory>
#include <vector>

namespace GB
{
	// The white water thrown up at the foot of a river's waterfalls (RiverData::Falls): drops of spray leaping out of the pool and falling back,
	// and a soft mist that rises from it and drifts away. Only the falls within Radius of the camera emit, each as much as its drop and width.
	class WaterfallMist
	{
	public:
		explicit WaterfallMist(std::vector<RiverFall> falls, uint32_t seed = 1);

		float Radius = 90.0f;        // only falls within this distance of the camera emit
		float Intensity = 1.0f;      // 0..1

		bool Empty() const { return m_Falls.empty(); }
		void SetWind(const glm::vec3& velocity) { m_Wind = velocity; }
		void Update(float dt, const glm::vec3& viewer);   // viewer: the camera's position
		void AddToScene(Scene& scene) const;

	private:
		float Random();

		std::vector<RiverFall> m_Falls;
		std::vector<float> m_Carry;   // spray and mist owed by each fall (two per fall)
		std::unique_ptr<ParticleSystem> m_Spray, m_Mist;
		glm::vec3 m_Wind{ 1.0f, 0.0f, 0.5f };
		uint64_t m_Rng;
	};
}
