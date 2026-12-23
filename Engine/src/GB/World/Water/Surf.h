#pragma once
#include <functional>
#include <glm/glm.hpp>
#include <vector>

namespace GB
{
	// The waves that come in to a shore: they rise as the water shoals, their fronts steepen, they break into a roller of foam and run up the
	// sand and back. They follow the shore's shape, so the water has to know it: ShoreField says how far each point of a map is from the
	// waterline and whether that shore is a beach or a cliff. CPU only; the shader's copy of SurfAt is lib/water_waves (Renderer/ShaderLib/Pieces.h):
	// change both.
	struct ShoreSample
	{
		float Distance = 1000.0f;            // metres from the waterline: > 0 in the water, < 0 on land
		float Beach = 0.0f;                  // 1 a gentle shore, where waves break and run up; 0 a cliff, where they only heave
		glm::vec2 Away{ 0.0f };              // the unit direction out to sea (x, z)
	};

	class ShoreField
	{
	public:
		// `ground` is the height of the ground at a world x, z; beyond min..max it is open sea.
		ShoreField(const std::function<float(float, float)>& ground, float level, glm::vec2 min, glm::vec2 max, float cell = 1.0f);
		ShoreSample At(float x, float z) const;   // bilinear; outside the map, farther by the distance to it

	private:
		glm::vec2 m_Min;
		float m_Cell;
		int m_Width, m_Height;
		std::vector<ShoreSample> m_Samples;
	};

	struct SurfPoint
	{
		float Height = 0.0f;                 // metres over the water at rest
		float Foam = 0.0f;                   // 0..1: how much white water lies there
	};
	// A shore's waves at a point of the sea and a time. `height`: metres of the highest crest before it breaks.
	SurfPoint SurfAt(const ShoreSample& shore, glm::vec2 xz, float time, float height);
}
