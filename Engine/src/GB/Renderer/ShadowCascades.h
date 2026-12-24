#pragma once
// The sun's shadow in cascades that are kept from one frame to the next (Environment::ShadowNear, ShadowFar; ScenePerformance::KeepShadows).
//
// Three boxes round the same centre: a small sharp one, the middle one (Environment::ShadowRadius) and one for the far ground. What stands still is
// drawn once into a depth map each cascade keeps, and every frame gets a copy of it with what moves drawn on top. A kept map is drawn again only
// when the centre has gone a part of its radius away, the sun turned, or something in it moved or went; what comes to rest is added to it.
//
// This is the CPU part, without a GPU type: which cascade is drawn again and with what. ShadowRenderer draws it.
#include "RenderList.h"
#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>
#include <glm/glm.hpp>

namespace GB
{
	// One caster of a pass of the shadow map: an item of the list and the version of its mesh.
	struct ShadowDraw
	{
		uint32_t Item = 0;
		uint32_t Lod = 0;
	};

	class ShadowCascades
	{
	public:
		static constexpr uint32_t Count = 3;
		static constexpr float Slack = 0.15f;        // of its radius: how far the centre goes before a cascade is drawn again round it
		static constexpr uint32_t SettleFrames = 30; // an object of the changing part of the scene that has not changed for so many is still...
		static constexpr uint32_t SettleMost = 7200; // ... and four times as many each time one with its mesh was taken for still and moved, up to these:
		                                             // a worker that stops and goes would have the maps drawn again at every step

		struct Input
		{
			const void* Scene = nullptr;             // which scene (its address: another one starts over)
			glm::vec3 Centre{ 0.0f };
			glm::vec3 LightDirection{ 0.0f, -1.0f, 0.0f };   // where the light goes (unit)
			std::array<float, Count> Radius{};
			uint32_t MapSize = 1;                    // texels a side of one cascade
			bool Keep = false;                       // false: everything is drawn every frame
			size_t StaticObjects = 0;                // ScenePerformance
			uint64_t StaticStamp = 0;
			float LodTexels = 0.0f;
			float Turn = 0.0f;                       // a sun that moves: how far it goes (radians) before a kept map is drawn again, one cascade a
			                                         // frame; 0: any turn draws them all
		};

		struct Cascade
		{
			glm::mat4 ViewProj{ 1.0f };              // GL's convention, as ShadowViewProj
			float Texel = 0.0f;                      // metres
			bool Redraw = false;                     // the kept map is cleared and `Still` is all of it; otherwise `Still` is added to it
			bool Compose = false;                    // the frame's map is made again: the kept one and `Moving` over it
			std::vector<ShadowDraw> Still, Moving;

		private:
			friend class ShadowCascades;
			glm::vec3 At{ 0.0f };                    // the centre in the light's axes
			glm::vec3 Way{ 0.0f, -1.0f, 0.0f };      // the light's direction it was drawn with
			Frustum Box;
			bool Valid = false, HadMoving = false, Stale = false;
		};

		// Metres along the light that every cascade's box covers: the same for all, so a hill far up the light shadows the near one too.
		static float Depth(const Input& in) { return 4.0f * in.Radius[Count - 1]; }

		// After RenderList::Cull. `view`: the frame's, whose Light, Margin and LightBall are set here for each cascade.
		void Update(const Input& in, const std::vector<RenderObject>& objects, RenderList& list, CullView view);

		// What the shadow of an object that has no bones depends on, in one number.
		static uint64_t KeyOf(const RenderObject& object);

		const std::array<Cascade, Count>& Cascades() const { return m_Cascades; }

	private:
		// An object outside the still part of the scene, by what its shadow depends on: any change is another record.
		struct Record
		{
			uint64_t Frame = 0, Since = 0;
			const Mesh* Of = nullptr;
			uint32_t Kept = 0;                       // the cascades whose kept map has it (bits)
		};
		std::array<Cascade, Count> m_Cascades;
		Input m_Last;
		std::unordered_map<uint64_t, Record> m_Records;
		std::unordered_map<const Mesh*, uint32_t> m_Restless;   // the frames a mesh has to rest, of those that moved after they had
		std::vector<Record*> m_ItemRecords;          // of the list's items, null for those of the still part
		uint64_t m_Frame = 0;
	};
}
