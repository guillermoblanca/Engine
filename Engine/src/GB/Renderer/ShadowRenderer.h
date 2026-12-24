#pragma once

#include "Framebuffer.h"
#include "InstanceBatches.h"
#include "LampShadows.h"
#include "MaterialBuffer.h"
#include "RenderList.h"
#include "Scene.h"
#include "Shader.h"
#include "ShadowCascades.h"
#include <glm/glm.hpp>
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace GB
{
	// Renders the scene's shadow casters into a caller-owned depth framebuffer.
	//
	// Skinning uses the same SSBO contract as the forward shaders: joint matrices
	// are uploaded to binding 0 for each skinned object.
	class ShadowRenderer
	{
	public:
		ShadowRenderer();
		~ShadowRenderer();
		ShadowRenderer(const ShadowRenderer&) = delete;
		ShadowRenderer& operator=(const ShadowRenderer&) = delete;

		bool IsValid() const { return m_Shader.IsValid(); }

		// The framebuffer must have a depth attachment (normally DepthAsTexture).
		// The pass clears its depth and draws at its size. It draws the casters of `list`, culled with the frustum of `lightVP`
		// (RenderList::Cull; T78: the culling is shared with the scene pass): in scene order, and the instanced batches after them.
		// The time and the wind come from the frame block (FrameConstants), bound by Renderer::Render; each
		// object's material from `materials` (T36: its id, resolved per draw; MaterialBuffer::BeginFrame done).
		void Render(const Scene& scene, const RenderList& list, MaterialBuffer& materials, const Framebuffer& target, const glm::mat4& lightVP);

		// The cascades (ShadowCascades.h), after their Update: each kept map brought up to date, and `atlas` (the three side by side) made of them
		// with what moves drawn on top.
		void Render(const Scene& scene, const RenderList& list, const ShadowCascades& cascades, MaterialBuffer& materials,
			const std::array<std::unique_ptr<Framebuffer>, ShadowCascades::Count>& kept, const Framebuffer& atlas);

		// The lamps' (LampShadows.h), after their Update: the faces to draw again, each in its place of `kept` (what stands still)
		// and of `atlas` (a row a lamp), emptied with `blank`, a cleared map of one face.
		void Render(const Scene& scene, const RenderList& list, const LampShadows& lamps, MaterialBuffer& materials, const Framebuffer& blank, const Framebuffer& kept, const Framebuffer& atlas);

	private:
		// `draws` into the pass begun, in their order but for the instanced ones, a call per mesh after the rest.
		void Draw(const Scene& scene, const RenderList& list, const std::vector<ShadowDraw>& draws, MaterialBuffer& materials, const glm::mat4& lightVP, bool still);
		void BindSkin(const RenderObject& object);

		std::vector<BatchEntry> m_Batches;   // the instanced casters of the frame, sorted by mesh (kept between frames)
		std::vector<ShadowDraw> m_Draws;
		InstanceBatches m_Instances;         // their matrices

		Shader m_Shader;
		RHI::BufferHandle m_JointBuffer;
		RHI::PipelineHandle m_Pipeline;       // depth test and writes, polygon offset
		RHI::PipelineHandle m_End;            // the polygon offset off again for the passes after
	};
}
