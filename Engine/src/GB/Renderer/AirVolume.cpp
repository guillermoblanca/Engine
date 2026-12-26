#include "AirVolume.h"
#include "RenderStats.h"
#include "Shaders.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace GB
{
	AirVolume::AirVolume()
	{
		const std::string fullscreen = Shaders::Assemble(Shaders::FullscreenVS);
		m_Fill = std::make_unique<Shader>(fullscreen, Shaders::Assemble(Shaders::AirFillFS));
		m_Sum = std::make_unique<Shader>(fullscreen, Shaders::Assemble(Shaders::AirSumFS));
		m_Apply = std::make_unique<Shader>(fullscreen, Shaders::Assemble(Shaders::AirApplyFS));
		m_Dust = std::make_unique<Shader>(Shaders::Assemble(Shaders::AirDustVS), Shaders::Assemble(Shaders::AirDustFS));
		RHI::Device& device = RHI::GetDevice();
		m_Empty = device.CreateVertexLayout({});
		RHI::PipelineDesc desc;
		desc.DepthTest = false;
		desc.Blend = RHI::BlendState{};
		desc.Program = m_Fill->GetHandle();
		m_FillPipe = device.CreatePipeline(desc);
		desc.Program = m_Sum->GetHandle();
		m_SumPipe = device.CreatePipeline(desc);
		desc.Program = m_Apply->GetHandle();
		desc.Blend = RHI::BlendState{ true, RHI::BlendFactor::One, RHI::BlendFactor::SrcAlpha, {} };
		m_ApplyPipe = device.CreatePipeline(desc);
		RHI::PipelineDesc dust;
		dust.Program = m_Dust->GetHandle();
		dust.DepthTest = true;
		dust.DepthWrite = false;
		dust.CullMode = RHI::Cull::None;
		dust.Blend = RHI::BlendState{ true, RHI::BlendFactor::SrcAlpha, RHI::BlendFactor::One, {} };
		m_DustPipe = device.CreatePipeline(dust);
		RHI::PipelineDesc end;
		end.DepthTest = true;
		end.DepthWrite = true;
		end.Blend = RHI::BlendState{};
		m_EndPipe = device.CreatePipeline(end);
		FramebufferSpec spec;
		spec.Width = kAcross * kTiles;
		spec.Height = kUp * kTiles;
		spec.Format = ColorFormat::RGBA16F;
		spec.Depth = false;
		for (std::unique_ptr<Framebuffer>& cells : m_Cells) cells = std::make_unique<Framebuffer>(spec);
		m_Total = std::make_unique<Framebuffer>(spec);
	}

	AirVolume::~AirVolume()
	{
		RHI::Device& device = RHI::GetDevice();
		device.DestroyVertexLayout(m_Empty);
		for (const RHI::PipelineHandle p : { m_FillPipe, m_SumPipe, m_ApplyPipe, m_DustPipe, m_EndPipe }) device.DestroyPipeline(p);
	}

	bool AirVolume::IsValid() const
	{
		return m_Fill->IsValid() && m_Sum->IsValid() && m_Apply->IsValid() && m_Dust->IsValid() && m_Cells[0]->IsComplete() && m_Cells[1]->IsComplete() && m_Total->IsComplete();
	}

	void AirVolume::Fill(const Scene& scene, const Camera& camera, const glm::mat4& viewProj, RHI::TextureHandle sunShadow, RHI::TextureHandle lampShadows)
	{
		const AirSettings& air = scene.Air;
		// What was kept is of no use in another scene, after a jump, or when the light is suddenly another
		const glm::vec3 sun = scene.Sun.Color * scene.Sun.Intensity;
		const bool keep = m_Kept && m_Of == &scene && m_Reach == air.Reach && glm::length(camera.Position - m_Eye) < 4.0f && glm::length(sun - m_Sun) < 0.25f * (glm::length(m_Sun) + 0.1f);
		m_Current ^= 1;
		++m_Frame;
		RHI::CommandList& cmd = RHI::GetDevice().Commands();
		cmd.BindPipeline(m_FillPipe);
		cmd.BindVertexLayout(m_Empty);
		cmd.BeginPass(m_Cells[m_Current]->Pass("air light"));
		cmd.BindTexture(0, sunShadow);
		cmd.BindTexture(1, m_Cells[m_Current ^ 1]->ColorTexture());
		if (scene.Field && scene.Field->IsValid()) cmd.BindTexture(17, scene.Field->GetHandle());
		if (lampShadows.Id != 0) cmd.BindTexture(18, lampShadows);
		m_Fill->SetFloat("uAirReach", air.Reach);
		m_Fill->SetMat4("uBeforeVP", m_Before);
		m_Fill->SetVec4("uStep", { std::fmod(static_cast<float>(m_Frame % 1024u) * 0.61803399f, 1.0f), keep ? 0.88f : 0.0f, keep ? 2.0f : 8.0f, air.SunReach > 0.0f ? 1.0f / air.SunReach : 0.0f });
		m_Fill->SetVec4("uAirDense", { air.Density, air.High, std::max(air.Depth, 0.1f), air.Patches });
		m_Fill->SetVec4("uAirLights", { air.Sun, air.Lamps, air.Sky, std::clamp(air.Forward, 0.0f, 0.95f) });
		m_Fill->SetVec4("uAirColor", glm::vec4(air.Color, air.Lowest));
		cmd.Draw(RHI::Topology::Triangles, 0, 3);

		cmd.BindPipeline(m_SumPipe);
		cmd.BeginPass(m_Total->Pass("air sum"));
		cmd.BindTexture(0, m_Cells[m_Current]->ColorTexture());
		m_Sum->SetFloat("uAirReach", air.Reach);
		cmd.Draw(RHI::Topology::Triangles, 0, 3);
		cmd.BindPipeline(m_EndPipe);
		m_Kept = true;
		m_Of = &scene;
		m_Before = viewProj;
		m_Eye = camera.Position;
		m_Sun = sun;
		m_Reach = air.Reach;
	}

	void AirVolume::Apply(const Scene& scene, const Framebuffer& sceneResolved, const Framebuffer& sceneDepth)
	{
		RHI::CommandList& cmd = RHI::GetDevice().Commands();
		cmd.BindPipeline(m_ApplyPipe);
		cmd.BindVertexLayout(m_Empty);
		cmd.BeginPass(sceneResolved.Pass("air"));
		cmd.BindTexture(0, m_Total->ColorTexture());
		cmd.BindTexture(1, sceneDepth.DepthTexture());
		m_Apply->SetFloat("uAirReach", scene.Air.Reach);
		cmd.Draw(RHI::Topology::Triangles, 0, 3);
		cmd.BindPipeline(m_EndPipe);
	}

	void AirVolume::DrawDust(const Scene& scene, const Camera& camera, uint32_t viewHeight)
	{
		if (scene.Air.Dust <= 0.0f) return;
		const uint32_t count = static_cast<uint32_t>(std::min(scene.Air.Dust, 8.0f) * 5000.0f);
		RHI::CommandList& cmd = RHI::GetDevice().Commands();
		cmd.BindPipeline(m_DustPipe);
		cmd.BindVertexLayout(m_Empty);
		cmd.BindTexture(0, Light());
		m_Dust->SetFloat("uAirReach", scene.Air.Reach);
		m_Dust->SetVec4("uDust", { 16.0f, 2.0f * std::tan(glm::radians(camera.FovYDegrees) * 0.5f) / static_cast<float>(std::max(viewHeight, 1u)), scene.Air.DustSize, 0.0f });
		cmd.DrawInstanced(RHI::Topology::TriangleStrip, 0, 4, count);
		DrawCounter::Add(2ull * count);
		cmd.BindPipeline(m_EndPipe);
	}
}
