#pragma once
// The shadows of the point lights that ask for them (PointLight::CastsShadow): the Count nearest have six faces each in one depth map, and a face is
// drawn again only when the camera can see what it shades and something in it moved, came or went. What stands still in it is kept apart, in a second map,
// so a face where only a wheel turns costs the wheel; a lamp that moves draws whole the faces that are seen. The CPU part, without a GPU type: which
// lamps, and what is drawn in which face. ShadowRenderer draws it; lib/lamps reads it.
#include "Light.h"
#include "RenderList.h"
#include "ShadowCascades.h"
#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>
#include <glm/glm.hpp>

namespace GB
{
	class LampShadows
	{
	public:
		static constexpr uint32_t Count = 8, Faces = 6;
		static constexpr uint32_t Tile = 384;        // texels a side of a face
		static constexpr float Farthest = 18.0f;     // metres from the eye to a lamp's reach: from there on none is worth it
		static constexpr float Fade = 4.0f;          // ... and over how many before that, or before the lamp that got no place, the shadow comes in
		static constexpr uint32_t Budget = 4;        // the faces a frame draws again of the lamps that stand still (a new lamp, or one that moves, does not wait)
		static constexpr uint32_t Settled = 30;      // frames a mesh has to go without moving to be among what stands still

		struct Face
		{
			glm::mat4 ViewProj{ 1.0f };              // GL's convention; a little wider than 90 degrees, so a softened edge stays in it
			bool Redraw = false;                     // this frame: the kept face (or an empty one, with Direct) and Moving over it
			bool RedrawStill = false;                // ... and before that, the kept one with Still
			bool Direct = false;                     // ... without the kept one: Moving has it all
			std::vector<ShadowDraw> Still, Moving;
			uint64_t Key = 0, StillKey = 0;          // of what was drawn
			bool Valid = false, StillValid = false;  // whether it was drawn with the lamp where it is
			uint32_t Waited = 0;
		};
		struct Slot
		{
			bool Used = false;
			glm::vec3 At{ 0.0f };
			float Radius = 0.0f;
			std::array<Face, Faces> Sides;
		};
		// What a light of the scene has: its slot (-1: none) and how much of its shadow counts.
		struct Given { int32_t Slot = -1; float Weight = 0.0f; };

		// After RenderList::Build. `lodTexels`: ScenePerformance's. `camera`: the faces that shade nothing in it are left as they are; null: all count.
		void Update(const void* scene, const std::vector<PointLight>& lights, size_t count, const glm::vec3& eye, const std::vector<RenderObject>& objects, const RenderList& list, float lodTexels, const Frustum* camera = nullptr);
		const std::array<Slot, Count>& Slots() const { return m_Slots; }
		Given Of(size_t light) const { return light < m_Given.size() ? m_Given[light] : Given{}; }
		bool Any() const { return m_Any; }
		uint32_t Redrawn() const { return m_Redrawn; }   // faces, this frame

	private:
		struct Record { const Mesh* Of = nullptr; uint64_t Frame = 0; };
		std::unordered_map<uint64_t, Record> m_Records;          // what is near the lamps, by its key: one that is not there any more has moved
		std::unordered_map<const Mesh*, uint64_t> m_Restless;    // ... and its mesh, when that was
		std::array<Slot, Count> m_Slots;
		std::vector<Given> m_Given;
		const void* m_Scene = nullptr;
		uint64_t m_Frame = 0;
		uint32_t m_Redrawn = 0;
		bool m_Any = false;
	};
}
