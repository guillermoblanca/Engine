#include "LawnRenderer.h"
#include "Occlusion.h"
#include "RenderStats.h"
#include "Shaders.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	LawnRenderer::LawnRenderer() : m_Shader(Shaders::Assemble(Shaders::LawnVS), Shaders::Assemble(Shaders::LawnFS))
	{
		RHI::Device& device = RHI::GetDevice();
		m_Layout = device.CreateVertexLayout({});
		for (RHI::BufferHandle& tiles : m_Tiles) tiles = device.CreateStreamBuffer();
		RHI::PipelineDesc pipeline;
		pipeline.Program = m_Shader.GetHandle();
		pipeline.CullMode = RHI::Cull::None;
		pipeline.DepthTest = true;
		pipeline.DepthWrite = true;
		pipeline.AlphaToCoverage = false;
		m_Pipeline = device.CreatePipeline(pipeline);
	}

	LawnRenderer::~LawnRenderer()
	{
		RHI::Device& device = RHI::GetDevice();
		device.DestroyVertexLayout(m_Layout);
		for (const RHI::BufferHandle tiles : m_Tiles) device.DestroyBuffer(tiles);
		device.DestroyPipeline(m_Pipeline);
	}

	void LawnRenderer::Render(const Scene& scene, const Camera& camera, uint32_t viewHeight, RHI::TextureHandle shadowTexture, const SeenBy& seen)
	{
		if (scene.Lawns.empty() || scene.GrassDistanceScale <= 0.0f)
			return;
		RHI::CommandList& cmd = RHI::GetDevice().Commands();
		cmd.BindPipeline(m_Pipeline);
		cmd.BindTexture(0, shadowTexture);
		cmd.BindVertexLayout(m_Layout);
		for (const LawnGpu* lawn : scene.Lawns)
		{
			if (!lawn) continue;
			const LawnField& field = lawn->Field();
			const LawnParams& p = field.Params;
			const float reach = p.Reach * std::min(scene.GrassDistanceScale, 1.0f);
			field.Pick(camera.Position, reach, [&](const glm::vec3& min, const glm::vec3& max)
			{
				return (!seen.View || BoxInFrustum(*seen.View, min, max)) && !(seen.Hidden && seen.Hidden->Hidden((min + max) * 0.5f, glm::length(max - min) * 0.5f));
			}, m_Picked);
			cmd.BindStorageBuffer(7, lawn->Ground());
			m_Shader.SetVec4("uLawnRect", { p.Center - p.Size * 0.5f, 1.0f / p.GroundCell, static_cast<float>(field.Side) });
			m_Shader.SetVec4("uLawnReach", { p.FullReach, reach, LawnField::kTile, static_cast<float>(p.Seed % 4096u) });
			m_Shader.SetVec4("uLawnBlade", { p.Height, p.Width, p.Clump });
			// (the size of a pixel a metre away)
			m_Shader.SetVec4("uLawnLook", { p.Translucency, p.Gloss, p.Wind, 2.0f * std::tan(glm::radians(camera.FovYDegrees) * 0.5f) / static_cast<float>(std::max(viewHeight, 1u)) });
			m_Shader.SetVec3("uFresh", p.Fresh);
			m_Shader.SetVec3("uDeep", p.Deep);
			m_Shader.SetVec3("uLush", p.Lush);
			m_Shader.SetVec3("uDry", p.Dry);
			m_Shader.SetFloat("uDryShare", p.DryShare);
			m_Shader.SetInt("uFull", static_cast<int>(field.BladesOf(0)));
			for (uint32_t level = 0; level < LawnField::kLevels; ++level)
			{
				const std::vector<glm::vec2>& tiles = m_Picked.Tiles[level];
				if (tiles.empty()) continue;
				const uint32_t blades = field.BladesOf(level), segments = LawnField::SegmentsOf(level);
				cmd.UploadStream(m_Tiles[level], tiles.size() * sizeof(glm::vec2), tiles.data());
				cmd.BindStorageBuffer(6, m_Tiles[level]);
				m_Shader.SetInt("uBlades", static_cast<int>(blades));
				m_Shader.SetInt("uSegments", static_cast<int>(segments));
				const uint32_t instances = blades * static_cast<uint32_t>(tiles.size());
				cmd.DrawInstanced(RHI::Topology::TriangleStrip, 0, 2 * segments + 1, instances);
				DrawCounter::Add(static_cast<uint64_t>(2 * segments - 1) * instances);
			}
		}
	}
}
