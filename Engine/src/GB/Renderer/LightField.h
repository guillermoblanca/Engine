#pragma once
#include "GB/Renderer/RHI/RHI.h"
#include "GB/Renderer/RenderObject.h"
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <memory>
#include <vector>

namespace GB
{
	// The light that has bounced once, and how much of the sky a place sees: without it everything gets the same sky, under a roof as in the open,
	// and what is in the shade beside a sunny wall gets nothing from it. Worked out on the CPU for a sun that stays where it is: rays from points
	// at kLevels heights over the ground, every few metres, through the scene cut in cubes. The objects and the grass read it (lib/light_field)
	// between the points; where the field ends the light is as without it. No GL but for the texture (LightField).

	struct LightFieldData;
	struct LightFieldSettings;

	// The scene in cubes: how much of the light that crosses each is stopped, its colour and the way it faces.
	class LightVolume
	{
	public:
		struct Desc
		{
			glm::vec2 Min{ 0.0f }, Max{ 0.0f };   // the ground covered (world x, z)
			float Cube = 0.75f;                    // metres
			float SeaLevel = -1000.0f;             // the ground under it is water
			std::function<float(float, float)> Height;       // the ground (called from several threads)
			std::function<glm::vec3(float, float)> Colour;   // its albedo, linear
		};
		explicit LightVolume(const Desc& desc);

		// A piece of a surface (area in m2). `solid`: a wall, that lets nothing through; else leaves.
		void Add(const glm::vec3& at, const glm::vec3& normal, float area, const glm::vec3& albedo, bool solid);
		// The surfaces of what a scene draws (Mesh::Surface), but for what is see-through or shown only near or only far.
		void Add(const RenderObject& object);

	private:
		friend struct LightFieldBaker;
		friend LightFieldData BakeLightField(const LightVolume& volume, const LightFieldSettings& settings);
		struct Cell { glm::vec3 Colour{ 0.0f }; float Area = 0.0f; glm::vec3 Normal{ 0.0f }; float Stops = 0.0f; };
		Desc m_Desc;
		int m_X = 0, m_Y = 0, m_Z = 0;
		float m_Low = 0.0f;
		std::vector<float> m_Ground;      // by column
		std::vector<uint32_t> m_Index;    // by cube: 0 empty, else its cell + 1
		std::vector<Cell> m_Cells;
	};

	struct LightFieldData
	{
		static constexpr int kLevels = 4;
		static constexpr float kHeights[kLevels] = { 0.4f, 1.7f, 4.5f, 10.0f };   // metres over the ground (lib/light_field has them too)
		// A place: what comes to it, by direction n: Bounce.rgb * max(1 + 2 dot(Way, n), 0) of light, and of the sky Sky + 2 dot(SkyWay, n)
		struct Point { glm::vec3 Bounce{ 0.0f }; float Sky = 1.0f; glm::vec3 Way{ 0.0f }; float Ground = 0.0f; glm::vec3 SkyWay{ 0.0f }; float Spare = 0.0f; };
		int Width = 0, Depth = 0;
		glm::vec2 Min{ 0.0f }, Size{ 0.0f };   // of the points' cells: point i stands at Min + (i + 0.5) * Size / Width
		glm::vec3 Sun{ 0.0f };                 // the sun it was worked out for (colour * intensity)
		std::vector<Point> Points;             // rows of z, rows of x, levels

		const Point& At(int x, int z, int level) const { return Points[static_cast<size_t>((level * Depth + z) * Width + x)]; }
		// As the shader reads it: between the points, for a surface at p that faces n.
		float SkyAt(const glm::vec3& p, const glm::vec3& n) const;
		glm::vec3 BounceAt(const glm::vec3& p, const glm::vec3& n) const;
	private:
		Point Between(const glm::vec3& p) const;
	};

	struct LightFieldSettings
	{
		float Spacing = 1.25f;       // metres between points
		int Rays = 64;
		float Reach = 28.0f;         // metres a ray goes
		glm::vec3 SunWay{ 0.0f, -1.0f, 0.0f }, Sun{ 1.0f };   // the way the light travels; colour * intensity
		glm::vec3 Sky{ 0.0f };       // the mean light of the sky (radiance)
		bool Parallel = true;        // on every worker of Jobs; false: on the calling thread alone (beside a game that runs)
	};
	LightFieldData BakeLightField(const LightVolume& volume, const LightFieldSettings& settings);

	// The field on the GPU (Scene::Field). Showing another one goes from the last to it little by little (Step).
	class LightField
	{
	public:
		LightField() = default;
		~LightField();
		LightField(const LightField&) = delete;
		LightField& operator=(const LightField&) = delete;

		void Show(LightFieldData data, float seconds = 0.0f);
		void Step(float dt);
		bool IsValid() const { return static_cast<bool>(m_Texture); }
		RHI::TextureHandle GetHandle() const { return m_Texture; }
		const LightFieldData& Data() const { return m_Data; }

		float SkyAmount = 1.0f;      // 0: the sky everywhere, as without a field
		float BounceAmount = 1.0f;

	private:
		void Upload();
		RHI::TextureHandle m_Texture;
		LightFieldData m_Data, m_From, m_To;
		float m_Left = 0.0f, m_Seconds = 0.0f;
	};
}
