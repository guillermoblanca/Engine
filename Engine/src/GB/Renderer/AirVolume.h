#pragma once
// Air with something in it, lit: mist, haze and floating dust that the sun and the lamps shine through (Scene::Air).
//
// The view is cut into cells (kAcross x kUp, kDeep slices that grow with the distance, to AirSettings::Reach). Each frame every cell gets how thick
// the air is there and the light that comes to it: the sun, through its shadow map, the lamps, through theirs, and the sky. Added up along
// each view ray, that is the light the air sends to the eye and the part of what is behind that still gets through. A trunk, a window or a hole in a roof cuts shafts
// out of it wherever the sun stands, also behind the camera. The cells keep most of what they had the frame before (moved to where the camera is
// now), so few samples are enough.
//
// The particles read the same cells: a mote shines inside a shaft and is lost in the shade beside it. Dust is a cloud of them round the eye that
// the GPU places by itself.
//
// Cells are texels of one picture (kTiles x kTiles slices), drawn by a full screen triangle: the RHI has no compute passes or 3D textures.
#include "Camera.h"
#include "Framebuffer.h"
#include "Scene.h"
#include "Shader.h"
#include <memory>

namespace GB
{
	class AirVolume
	{
	public:
		static constexpr uint32_t kAcross = 160, kUp = 90, kTiles = 8, kDeep = kTiles * kTiles;

		AirVolume();
		~AirVolume();
		AirVolume(const AirVolume&) = delete;
		AirVolume& operator=(const AirVolume&) = delete;

		bool IsValid() const;
		static bool On(const Scene& scene, const Camera& camera) { return scene.Air.Density > 0.0f && scene.Air.Reach > 0.0f && !camera.Orthographic; }

		// After the shadow maps, before the scene: the cells' light. The frame block and the lamps' buffers are bound.
		void Fill(const Scene& scene, const Camera& camera, const glm::mat4& viewProj, RHI::TextureHandle sunShadow, RHI::TextureHandle lampShadows);
		// Over the scene, resolved, with its depth.
		void Apply(const Scene& scene, const Framebuffer& sceneResolved, const Framebuffer& sceneDepth);
		// The floating dust, into the bound scene pass (blended: draws after the particles).
		void DrawDust(const Scene& scene, const Camera& camera, uint32_t viewHeight);

		// What the particles read: rgb the light at a cell, a how thick the air is.
		RHI::TextureHandle Light() const { return m_Cells[m_Current]->ColorTexture(); }

	private:
		std::unique_ptr<Shader> m_Fill, m_Sum, m_Apply, m_Dust;
		std::unique_ptr<Framebuffer> m_Cells[2], m_Total;
		RHI::PipelineHandle m_FillPipe, m_SumPipe, m_ApplyPipe, m_DustPipe, m_EndPipe;
		RHI::VertexLayoutHandle m_Empty;
		int m_Current = 0;
		uint32_t m_Frame = 0;
		bool m_Kept = false;             // the other picture holds the frame before
		const void* m_Of = nullptr;      // ... of this scene
		glm::mat4 m_Before{ 1.0f };
		glm::vec3 m_Eye{ 0.0f }, m_Sun{ 0.0f };
		float m_Reach = 0.0f;
	};
}
