#pragma once
#include "GB/Scene/Camera.h"
#include "LawnGpu.h"
#include "Scene.h"
#include "Shader.h"
#include "Visibility.h"

namespace GB
{
	// Draws Scene::Lawns into the scene pass, after the opaque objects. The frame block and the environment map are bound by the renderer.
	class LawnRenderer
	{
	public:
		LawnRenderer();
		~LawnRenderer();
		LawnRenderer(const LawnRenderer&) = delete;
		LawnRenderer& operator=(const LawnRenderer&) = delete;

		bool IsValid() const { return m_Shader.IsValid(); }
		void Render(const Scene& scene, const Camera& camera, uint32_t viewHeight, RHI::TextureHandle shadowTexture, const SeenBy& seen);

	private:
		Shader m_Shader;
		RHI::VertexLayoutHandle m_Layout;   // empty: a blade is worked out from its number
		RHI::BufferHandle m_Tiles[LawnField::kLevels];
		RHI::PipelineHandle m_Pipeline;
		LawnField::Picked m_Picked;
	};
}
