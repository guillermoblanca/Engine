#include "Renderer.h"
#include "AirVolume.h"
#include "GroundInteraction.h"
#include "ParticleRenderer.h"
#include "Visibility.h"
#include "Shaders.h"
#include "ShadowView.h"
#include "TerrainLayerTextures.h"
#include "GB/Log.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>
#include <cstdint>
#include <string>
#include <vector>

namespace GB
{
	Renderer::Renderer(uint32_t width, uint32_t height, uint32_t msaaSamples, uint32_t shadowMapSize)
		: m_Width(std::max(width, 1u)), m_Height(std::max(height, 1u)),
		  m_Samples(std::max(msaaSamples, 1u)), m_ShadowSize(shadowMapSize)
	{
		m_SkyShader = std::make_unique<Shader>(Shaders::Assemble(Shaders::FullscreenVS), Shaders::Assemble(Shaders::SkyFS));
		m_PBRShader = std::make_unique<Shader>(Shaders::Assemble(Shaders::PBRVS), Shaders::Assemble(Shaders::PBRFS));
		{
			const std::string_view foliage[] = { "GB_FOLIAGE" };   // T46
			// T128: the VS too, for the per-instance colour matrix (vFoliageColor)
			m_PBRFoliageShader = std::make_unique<Shader>(Shaders::Assemble(Shaders::PBRVS, foliage), Shaders::Assemble(Shaders::PBRFS, foliage));
			const std::string_view terrain[] = { "GB_TERRAIN_LAYERS" };   // T115
			m_PBRTerrainShader = std::make_unique<Shader>(Shaders::Assemble(Shaders::PBRVS), Shaders::Assemble(Shaders::PBRFS, terrain));
			const std::string_view glass[] = { "GB_GLASS" };
			m_PBRGlassShader = std::make_unique<Shader>(Shaders::Assemble(Shaders::PBRVS, glass), Shaders::Assemble(Shaders::PBRFS, glass));
			// its layer maps, made in the background from now on: a world load then finds them ready
			TerrainLayerTextures::Prefetch(TerrainLayerTextures::Size(false));
		}

		RHI::Device& device = RHI::GetDevice();
		m_EmptyVAO = device.CreateVertexLayout({});
		m_JointBuffer = device.CreateStreamBuffer();
		m_LampBuffer = device.CreateStreamBuffer();
		m_LampCellBuffer = device.CreateStreamBuffer();
		// The per-frame block: one allocation a frame (16 KiB regions leave room for the blocks of M4 and M5).
		m_FrameRing = device.CreateUploadRing(16 * 1024);
		for (auto& set : m_Timers)
			for (RHI::QueryHandle& q : set)
				q = device.CreateTimestamp();
		{
			RHI::PipelineDesc skyState;
			skyState.Program = m_SkyShader->GetHandle();
			skyState.Multisample = true;
			skyState.DepthTest = false;
			skyState.DepthWrite = false;
			m_SkyPipeline = device.CreatePipeline(skyState);
			RHI::PipelineDesc pbr;
			pbr.Program = m_PBRShader->GetHandle();
			pbr.DepthTest = true;
			pbr.DepthWrite = true;
			pbr.CullMode = RHI::Cull::Back;
			m_PBRPipeline = device.CreatePipeline(pbr);
			pbr.Program = m_PBRFoliageShader->GetHandle();
			m_PBRFoliagePipeline = device.CreatePipeline(pbr);
			pbr.Program = m_PBRTerrainShader->GetHandle();
			m_PBRTerrainPipeline = device.CreatePipeline(pbr);
			pbr.Program = m_PBRGlassShader->GetHandle();
			m_PBRGlassPipeline = device.CreatePipeline(pbr);
		}

		m_ParticleRenderer = std::make_unique<ParticleRenderer>();

		FramebufferSpec shadow;
		shadow.Width = shadow.Height = m_ShadowSize;
		shadow.Format = ColorFormat::None;
		shadow.DepthAsTexture = true;
		m_ShadowMap = std::make_unique<Framebuffer>(shadow);

		CreateTargets();
		m_PostProcessor = std::make_unique<PostProcessor>(m_Width, m_Height);
		m_GrassRenderer = std::make_unique<GrassRenderer>();
		m_LawnRenderer = std::make_unique<LawnRenderer>();
		m_WaterRenderer = std::make_unique<WaterRenderer>();
		m_ShadowRenderer = std::make_unique<ShadowRenderer>();

		m_Valid = m_FrameRing && m_ShadowRenderer->IsValid() && m_PBRShader->IsValid() && m_PBRFoliageShader->IsValid() && m_PBRTerrainShader->IsValid() && m_PBRGlassShader->IsValid() && m_SkyShader->IsValid() &&
			m_ParticleRenderer->IsValid() && m_GrassRenderer->IsValid() && m_LawnRenderer->IsValid() && m_WaterRenderer->IsValid() &&
			m_ShadowMap->IsComplete() && m_SceneMSAA->IsComplete() && m_SceneResolved->IsComplete() &&
			m_SceneDepth->IsComplete() && m_SceneAmbient->IsComplete() && m_PostProcessor->IsValid();
		if (!m_Valid)
			GB_CORE_ERROR("Renderer failed to initialize");
	}

	Renderer::~Renderer()
	{
		RHI::Device& device = RHI::GetDevice();
		device.DestroyVertexLayout(m_EmptyVAO);
		device.DestroyBuffer(m_JointBuffer);
		device.DestroyBuffer(m_LampBuffer);
		device.DestroyBuffer(m_LampCellBuffer);
		for (auto& set : m_Timers)
			for (RHI::QueryHandle q : set)
				device.DestroyTimestamp(q);
		device.DestroyPipeline(m_SkyPipeline);
		device.DestroyPipeline(m_PBRPipeline);
		device.DestroyPipeline(m_PBRFoliagePipeline);
		device.DestroyPipeline(m_PBRTerrainPipeline);
		device.DestroyPipeline(m_PBRGlassPipeline);
		m_FrameRing.reset();
	}

	void Renderer::CreateTargets()
	{
		FramebufferSpec spec;
		spec.Width = m_Width;
		spec.Height = m_Height;
		spec.Format = ColorFormat::RGBA16F;
		spec.Samples = m_Samples;
		spec.Extra = ColorFormat::R11G11B10F;   // location 1: the ambient light (no alpha needed: the blends weigh by the source alpha)
		spec.ReversedZ = true;   // T137: the scene draws with reversed Z into 32-bit float depth (Camera::GetReversedZProjection)
		m_SceneMSAA = std::make_unique<Framebuffer>(spec);

		spec.Samples = 1;
		spec.Depth = false;
		spec.ReversedZ = false;
		spec.Extra = ColorFormat::None;
		m_SceneResolved = std::make_unique<Framebuffer>(spec);
		FramebufferSpec ambientSpec = spec;
		ambientSpec.Format = ColorFormat::R11G11B10F;
		m_SceneAmbient = std::make_unique<Framebuffer>(ambientSpec);

		// Single-sample copy of the scene depth (soft particles, water depth...).
		FramebufferSpec depthSpec;
		depthSpec.Width = m_Width;
		depthSpec.Height = m_Height;
		depthSpec.Format = ColorFormat::None;
		depthSpec.Depth = true;
		depthSpec.DepthAsTexture = true;
		depthSpec.DepthCompare = false;
		depthSpec.ReversedZ = true;   // (the same 32-bit float format as the scene's: depth blits need it)
		m_SceneDepth = std::make_unique<Framebuffer>(depthSpec);

		m_SceneTransmission.reset();   // T101: made again at the new size the next time a transmissive surface is in view
	}

	void Renderer::Resize(uint32_t width, uint32_t height)
	{
		width = std::max(width, 1u);
		height = std::max(height, 1u);
		if (width == m_Width && height == m_Height)
			return;
		m_Width = width;
		m_Height = height;
		CreateTargets();
		m_PostProcessor->Resize(width, height);
	}

	void Renderer::Mark(int i)
	{
		if (m_TimerActive)
			RHI::GetDevice().Commands().WriteTimestamp(m_Timers[m_TimerHead][i]);
	}

	void Renderer::ReadTimers()
	{
		// Drain the ring oldest first while the GPU has the results (queries finish in order: the last mark of a set says the whole set is
		// done); the newest set read gives the stats. Never waits: a set still in flight stays for a later frame.
		RHI::Device& device = RHI::GetDevice();
		m_GpuRead.clear();
		while (m_TimersPending > 0)
		{
			const int set = (m_TimerHead - m_TimersPending + kTimerSets) % kTimerSets;
			if (!device.TimestampReady(m_Timers[set][kMarks - 1]))
				break;
			uint64_t t[kMarks];
			for (int i = 0; i < kMarks; ++i) t[i] = device.TimestampNs(m_Timers[set][i]);
			--m_TimersPending;
			auto ms = [&](int a, int b) { return static_cast<float>(static_cast<double>(t[b] - t[a]) * 1e-6); };
			GpuTimes g;
			g.GpuFrame = m_TimerFrame[set];
			g.GpuShadowMs = ms(kStart, kAfterLamps); g.GpuSceneMs = ms(kAfterAirFill, kAfterObjects); g.GpuGrassMs = ms(kAfterObjects, kAfterGrass);
			g.GpuWaterMs = ms(kAfterGrass, kAfterWater); g.GpuEffectsMs = ms(kAfterWater, kAfterResolve); g.GpuPostMs = ms(kAfterResolve, kAfterComposite);
			g.GpuTotalMs = ms(kStart, kAfterComposite);
			g.GpuSkyMs = ms(kAfterAirFill, kAfterSky); g.GpuTranslucentMs = ms(kAfterWater, kAfterTranslucent);
			g.GpuParticlesMs = ms(kAfterTranslucent, kAfterParticles); g.GpuResolveMs = ms(kAfterParticles, kAfterResolve);
			g.GpuBloomMs = ms(kAfterShafts, kAfterBloom); g.GpuSsaoMs = ms(kAfterBloom, kAfterSsao); g.GpuCompositeMs = ms(kAfterSsao, kAfterComposite);
			g.GpuPlainMs = ms(kAfterSky, kAfterPlain); g.GpuFoliageMs = ms(kAfterPlain, kAfterFoliage); g.GpuGroundMs = ms(kAfterFoliage, kAfterGround); g.GpuCrystalMs = ms(kAfterGround, kAfterObjects);
			g.GpuLampShadowMs = ms(kAfterShadows, kAfterLamps); g.GpuAirFillMs = ms(kAfterLamps, kAfterAirFill);
			g.GpuAirMs = ms(kAfterResolve, kAfterAir); g.GpuShaftsMs = ms(kAfterAir, kAfterShafts);
			static_cast<GpuTimes&>(m_Stats) = g;
			m_GpuRead.push_back(g);
		}
	}

	void Renderer::BindSkin(Shader& shader, const RenderObject& obj)
	{
		const bool skinned = obj.JointMatrices && !obj.JointMatrices->empty() && obj.MeshPtr->HasSkin();
		shader.SetInt("uSkinned", skinned ? 1 : 0);
		if (!skinned)
			return;
		RHI::CommandList& cmd = RHI::GetDevice().Commands();
		cmd.UploadStream(m_JointBuffer, obj.JointMatrices->size() * sizeof(glm::mat4), obj.JointMatrices->data());
		cmd.BindStorageBuffer(0, m_JointBuffer);
	}

	void Renderer::UploadFrame(const Scene& scene, const Camera& camera, const glm::mat4& viewProj, const glm::mat4& lightVP, bool shadows)
	{
		// The values the loose uniforms got before, computed the same way (the pictures must not change by a bit).
		const Environment& env = scene.Env;
		FrameConstants& f = m_Frame;
		f.ViewProj = viewProj;
		f.InvViewProj = glm::inverse(viewProj);
		f.LightVP = lightVP;
		f.CamPos = camera.Position;
		const glm::mat4 view = camera.GetView();
		f.CamRight = glm::vec3(view[0][0], view[1][0], view[2][0]);
		f.CamUp = glm::vec3(view[0][1], view[1][1], view[2][1]);
		f.NearFar = { camera.NearPlane, camera.FarPlane };
		f.Ortho = camera.Orthographic ? 1 : 0;
		f.SunDir = glm::normalize(scene.Sun.Direction);
		f.SunColor = scene.Sun.Color * scene.Sun.Intensity;
		f.SkyTop = env.SkyTop;
		f.SkyHorizon = env.SkyHorizon;
		f.SkyGround = env.SkyGround;
		f.EnvIntensity = env.Intensity;
		f.FogColor = env.FogColor;
		f.FogDensity = env.FogDensity;
		f.FogHeight = env.FogHeightFalloff;
		f.Haze = glm::vec4(env.HazeDensity, env.HazeReach, 0.0f, 0.0f);
		f.Wetness = env.Wetness;
		f.SnowCover = env.SnowCover;
		f.Stars = env.Stars;
		f.CloudCover = env.CloudCover;
		f.Time = env.Time;
		f.Wind = env.Wind;
		f.ShadowsOn = shadows ? 1 : 0;
		f.ShadowTexel = 2.0f * env.ShadowRadius / static_cast<float>(m_ShadowSize);
		f.CascadeCount = m_Cascaded ? static_cast<int32_t>(ShadowCascades::Count) : 0;
		if (m_Cascaded)
			for (uint32_t c = 0; c < ShadowCascades::Count; ++c)
			{
				const ShadowCascades::Cascade& cascade = m_Cascades.Cascades()[c];
				const float share = 1.0f / static_cast<float>(ShadowCascades::Count);
				f.CascadeVP[c] = cascade.ViewProj;
				f.Cascade[c] = glm::vec4(cascade.Texel, 3.3f * cascade.Texel / m_CascadeDepth, share * static_cast<float>(c), share);
			}
		const bool hasEnvMap = env.EnvMap && env.EnvMap->IsValid();
		f.HasEnvMap = hasEnvMap ? 1 : 0;
		if (hasEnvMap)
		{
			f.EnvMaxLod = static_cast<float>(env.EnvMap->GetMipCount() - 1);
			f.EnvRotation = env.EnvMap->Rotation / 6.2831853f;
			f.EnvExposure = env.EnvMap->Exposure;
			f.EnvTint = glm::vec4(env.EnvTint, 0.0f);
		}
		const bool next = hasEnvMap && env.EnvNext && env.EnvNext->IsValid() && env.EnvBlend > 0.0f;
		f.EnvNext = next ? glm::vec4(env.EnvNext->Rotation / 6.2831853f, env.EnvNext->Exposure, static_cast<float>(env.EnvNext->GetMipCount()) - static_cast<float>(env.EnvMap->GetMipCount()),
			std::min(env.EnvBlend, 1.0f)) : glm::vec4(0.0f);
		f.EnvNextTint = glm::vec4(env.EnvNextTint, 0.0f);
		f.SkySun = glm::vec4(env.Bodies.SunWay, env.Bodies.On ? 1.0f : 0.0f);
		f.SkySunLight = glm::vec4(env.Bodies.SunLight, 0.0f);
		f.SkyMoon = glm::vec4(env.Bodies.MoonWay, 0.0f);
		f.SkyMoonLight = glm::vec4(env.Bodies.MoonLight, 0.0f);
		if (scene.Field && scene.Field->IsValid())
		{
			const LightFieldData& field = scene.Field->Data();
			f.FieldRect = glm::vec4(field.Min, 1.0f / field.Size);
			f.FieldAmount = glm::vec4(scene.Field->Worth(scene.Sun.Color * scene.Sun.Intensity), scene.Field->SkyAmount);
		}
		if (scene.Ground && scene.Ground->IsValid())
			f.TrailRect = scene.Ground->GetRect();
		const uint32_t pushCount = static_cast<uint32_t>(std::min<size_t>(scene.Pushers.size(), FrameConstants::MaxPushers));
		f.PushCount = scene.PushBend > 0.0f || scene.PushDown > 0.0f || scene.GrassPush > 0.0f ? static_cast<int32_t>(pushCount) : 0;   // A45
		f.PushBend = scene.PushBend;
		f.PushDown = scene.PushDown;
		f.GrassPush = scene.GrassPush;
		for (uint32_t i = 0; i < pushCount; ++i) f.Pushers[i] = scene.Pushers[i];
		const uint32_t pointCount = static_cast<uint32_t>(std::min<size_t>(scene.PointLights.size(), MaxPointLights));
		f.PointCount = static_cast<int32_t>(pointCount);
		f.GrassLamps = scene.GrassLamps ? 1 : 0;

		RHI::Device& device = RHI::GetDevice();
		const RHI::RingAllocation block = m_FrameRing->Allocate(sizeof(FrameConstants), device.Limits().UniformBufferAlignment);
		if (!block)
		{
			if (!m_FrameRingFull) GB_CORE_ERROR("Renderer: the frame ring is full, the frame block is not updated");
			m_FrameRingFull = true;
			return;
		}
		std::memcpy(block.Ptr, &f, sizeof(FrameConstants));
		device.Commands().BindUniformBuffer(FrameConstants::Binding, block.Buffer, block.Offset, sizeof(FrameConstants));
	}

	static_assert(ShadowCascades::Count == FrameConstants::ShadowCascades);

	void Renderer::UploadLamps(const Scene& scene, const glm::mat4& view, const glm::mat4& projection, bool whole)
	{
		const size_t count = std::min<size_t>(scene.PointLights.size(), MaxPointLights);
		if (whole || count == 0) m_LampCells.BuildWhole(count);
		else m_LampCells.Build(scene.PointLights, count, view, projection);
		// (lib/lamps: std430, all of it in vec4)
		m_LampData.clear();
		m_LampData.push_back(glm::uintBitsToFloat(glm::uvec4(LampCells::X, LampCells::Y, LampCells::Z, m_LampCells.Whole() ? 1u : 0u)));
		m_LampData.push_back({ LampCells::Near, static_cast<float>(LampCells::Z - 2) / std::log(LampCells::Far / LampCells::Near), 0.0f, 0.0f });
		for (const LampShadows::Slot& slot : m_LampShadows.Slots())
		{
			m_LampData.push_back(glm::vec4(slot.At, 0.0f));
			for (const LampShadows::Face& face : slot.Sides)
				for (int c = 0; c < 4; ++c) m_LampData.push_back(face.ViewProj[c]);
		}
		for (size_t i = 0; i < count; ++i)
		{
			const PointLight& light = scene.PointLights[i];
			const LampShadows::Given shadow = m_LampShadows.Of(i);
			m_LampData.push_back(glm::vec4(light.Position, light.Radius));
			m_LampData.push_back(glm::vec4(light.Color * light.Intensity, light.Baked ? light.Size * light.Size : -std::max(light.Size * light.Size, 1e-6f)));
			m_LampData.push_back({ static_cast<float>(std::max(shadow.Slot, 0)), shadow.Slot >= 0 ? shadow.Weight : 0.0f, 0.0f, 0.0f });
		}
		if (count == 0) m_LampData.resize(m_LampData.size() + 3, glm::vec4(0.0f));
		RHI::CommandList& cmd = RHI::GetDevice().Commands();
		cmd.UploadStream(m_LampBuffer, m_LampData.size() * sizeof(glm::vec4), m_LampData.data());
		cmd.UploadStream(m_LampCellBuffer, m_LampCells.Data().size() * sizeof(uint32_t), m_LampCells.Data().data());
		cmd.BindStorageBuffer(4, m_LampBuffer);
		cmd.BindStorageBuffer(5, m_LampCellBuffer);
	}

	RHI::TextureHandle Renderer::SunShadow() const { return (m_Cascaded ? m_ShadowAtlas : m_ShadowMap)->DepthTexture(); }

	bool Renderer::MakeCascades()
	{
		if (m_ShadowAtlas) return m_ShadowAtlas->IsComplete();
		FramebufferSpec spec;
		spec.Width = spec.Height = std::max(m_ShadowSize / 4u * 3u, 1u);   // (three of them: 1.7 times the texels of the one map)
		spec.Format = ColorFormat::None;
		spec.DepthAsTexture = true;
		bool complete = true;
		for (std::unique_ptr<Framebuffer>& kept : m_KeptShadows) { kept = std::make_unique<Framebuffer>(spec); complete = complete && kept->IsComplete(); }
		spec.Width *= ShadowCascades::Count;
		m_ShadowAtlas = std::make_unique<Framebuffer>(spec);
		return complete && m_ShadowAtlas->IsComplete();
	}

	void Renderer::ShadowPass(const Scene& scene)
	{
		if (m_Cascaded) m_ShadowRenderer->Render(scene, m_List, m_Cascades, m_Materials, m_KeptShadows, *m_ShadowAtlas);
		else m_ShadowRenderer->Render(scene, m_List, m_Materials, *m_ShadowMap, m_Frame.LightVP);
	}

	void Renderer::ScenePass(const Scene& scene, const Camera& camera)
	{
		const Environment& env = scene.Env;

		// The ambient target is only written when the SSAO will use it (every shader of the scene writes location 1: 0 where there is none).
		const bool ambientOut = scene.Post.SSAO > 0.0f && !camera.Orthographic;
		RHI::CommandList& cmd = RHI::GetDevice().Commands();
		m_SceneMSAA->SetExtraEnabled(ambientOut);
		RHI::PassDesc pass = m_SceneMSAA->Pass("scene");
		pass.ClearColor = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
		pass.ClearDepth = true;
		cmd.BeginPass(pass);

		// The frame's values are in the block bound by UploadFrame; the environment map is the one texture they need (the sky, the objects,
		// the grass and the water read it at unit 9, and nothing else binds that unit).
		if (env.EnvMap && env.EnvMap->IsValid())
			cmd.BindTexture(9, env.EnvMap->GetHandle());
		if (env.EnvNext && env.EnvNext->IsValid())
			cmd.BindTexture(19, env.EnvNext->GetHandle());
		if (scene.Field && scene.Field->IsValid())
			cmd.BindTexture(17, scene.Field->GetHandle());   // (nothing else binds that one either)

		if (m_LampShadows.Any())
			cmd.BindTexture(18, m_LampMap->DepthTexture());

		// Background sky
		cmd.BindPipeline(m_SkyPipeline);
		cmd.BindVertexLayout(m_EmptyVAO);
		cmd.Draw(RHI::Topology::Triangles, 0, 3);
		Mark(kAfterSky);

		// Opaque geometry
		Shader& pbr = *m_PBRShader;
		cmd.BindPipeline(m_PBRPipeline);
		if (scene.Ground && scene.Ground->IsValid())
			cmd.BindTexture(8, { scene.Ground->GetTexture() });
		cmd.BindTexture(0, SunShadow());

		// `copies` > 0: an instanced draw of that many copies, their matrices already bound (m_Instances; the object's material for all). `lods`: the
		// versions of its mesh, when the frame draws them, and which
		using Clock = std::chrono::steady_clock;
		double drawMs = 0.0;   // T70: the part of the object loop spent in here (uniforms, binds, draw), the rest is culling and batching
		// T36 (render M4): the material's values are in the material buffer (lib/material, bound by MaterialBuffer::BeginFrame); the draw sets
		// its entry, uMaterialId, and binds the material's maps (still loose until M6). uModel, uInstanced and uSkinned are the object's (M5).
		// T46: the foliage materials draw with the GB_FOLIAGE program; the pipeline is switched only when the kind changes (the pipeline sets
		// the cull, so it goes first). T128: the instanced batches are sorted by it (BatchEntry::Program), so a forest switches once.
		// T115: a material with terrain layers draws with the GB_TERRAIN_LAYERS program the same way. bound: the program bound (0 base,
		// 1 foliage, 2 terrain layers, 3 glass: crystals and what mirrors the screen).
		uint32_t bound = 0;
		const auto programOf = [](const Material& m) -> uint32_t { return m.TerrainLayers ? 2u : GlassOn(m) ? 3u : FoliageOn(m) ? 1u : 0u; };
		const bool levels = scene.Performance.LodPixels > 0.0f;
		auto drawObject = [&](const RenderObject& obj, uint32_t copies = 0, const MeshLods* lods = nullptr, uint32_t lod = 0)
		{
			const auto drawStart = Clock::now();
			const Material& m = obj.Mat;
			const TerrainLayerMaps* layers = m.TerrainLayers;
			const uint32_t kind = programOf(m);
			if (kind != bound)
			{
				cmd.BindPipeline(kind == 3 ? m_PBRGlassPipeline : kind == 2 ? m_PBRTerrainPipeline : kind == 1 ? m_PBRFoliagePipeline : m_PBRPipeline);
				bound = kind;
			}
			Shader& program = kind == 3 ? *m_PBRGlassShader : kind == 2 ? *m_PBRTerrainShader : kind == 1 ? *m_PBRFoliageShader : pbr;
			if (layers)
			{
				layers->Splat->Bind(14);
				layers->Albedo->Bind(15);
				layers->Surface->Bind(16);
				program.SetVec4("uSplatRect", layers->SplatRect);
				program.SetVec4Array("uLayerParams", layers->Params, TerrainLayerMaps::kKinds);
				program.SetVec4Array("uLayerMacro", layers->MacroColor, TerrainLayerMaps::kKinds);
			}
			cmd.SetCull(m.DoubleSided ? RHI::Cull::None : RHI::Cull::Back);

			program.SetMat4("uModel", obj.Transform);
			program.SetInt("uInstanced", copies > 0 ? 1 : 0);
			BindSkin(program, obj);
			const uint32_t object = static_cast<uint32_t>(&obj - scene.Objects.data());
			program.SetInt("uMaterialId", static_cast<int>(m_Materials.Resolve(object, m)));
			if (m.SurfaceNormalMap && m.MacroMap) m.SurfaceNormalMap->Bind(10);
			if (m.MacroMap) m.MacroMap->Bind(7);
			const bool coverage = m.Alpha == AlphaMode::Mask && m_Samples > 1;   // leaf edges antialiased by the MSAA target
			cmd.SetAlphaToCoverage(coverage);
			if (m.AlbedoMap) m.AlbedoMap->Bind(1);
			if (m.NormalMap) m.NormalMap->Bind(2);
			if (m.HeightMap) m.HeightMap->Bind(3);
			if (m.MetallicRoughnessMap) m.MetallicRoughnessMap->Bind(4);
			if (m.OcclusionMap) m.OcclusionMap->Bind(5);
			if (m.EmissiveMap) m.EmissiveMap->Bind(6);
			if (m.InteriorMap) m.InteriorMap->Bind(13);   // T101 (read with LAYER_TRANSMISSION only)
			if (lods && levels)
			{
				const MeshLod& level = lods->View[lod < lods->View.size() ? lod : 0];
				if (copies > 0) obj.MeshPtr->DrawRangeInstanced(level.First, level.Count, copies);
				else obj.MeshPtr->DrawRange(level.First, level.Count);
			}
			else if (copies > 0) obj.MeshPtr->DrawInstanced(copies);
			else if (obj.IndexCount > 0) obj.MeshPtr->DrawRange(obj.IndexFirst, obj.IndexCount);
			else obj.MeshPtr->Draw();
			drawMs += std::chrono::duration<double, std::milli>(Clock::now() - drawStart).count();
		};
		// Opaque and alpha-masked first, then translucent objects back to front without depth writes. The instanced objects the camera sees
		// wait for their mesh's batch, drawn after the loop in one call each (m_Batches, sorted by mesh as the std::map of before T78 did).
		// ScenePerformance::Tight: the objects drawn alone wait too, and all of it goes from near to far (one program after another: the ground, whose
		// shading costs the most, last), so what is behind something is not shaded.
		const bool nearToFar = scene.Performance.Tight;
		m_Batches.clear();
		m_Alone.clear();
		std::vector<const RenderObject*>& translucent = m_Translucent;
		translucent.clear();
		m_Stats = {};
		// T70: the CPU time and the RHI work of the object loop (this one, the instanced batches and, below, the translucent objects)
		auto loopStart = Clock::now();
		RHI::FrameCounters loopBefore = RHI::Counters::Frame;
		auto endLoop = [&]()
		{
			m_Stats.CpuObjectsMs += static_cast<float>(std::chrono::duration<double, std::milli>(Clock::now() - loopStart).count());
			m_Stats.CpuObjectDrawMs = static_cast<float>(drawMs);
			m_Stats.ObjectSubmit += RHI::Counters::Frame.Since(loopBefore);
		};
		// What the camera sees, culled at the start of Render (RenderList::Cull: its frustum and the draw distance), in scene order
		const std::vector<RenderItem>& items = m_List.Items();
		m_Stats.ObjectsCulled = m_List.Culled();
		m_Stats.ObjectsHidden = m_List.Hidden();
		m_Stats.ShadowCasters = static_cast<uint32_t>(m_List.Casters().size());
		if (m_Cascaded)
			for (const ShadowCascades::Cascade& cascade : m_Cascades.Cascades())
			{
				m_Stats.ShadowCasters += static_cast<uint32_t>(cascade.Still.size() + cascade.Moving.size());
				m_Stats.ShadowsRedrawn += cascade.Redraw ? 1u : 0u;
			}
		for (const uint32_t i : m_List.Visible())
		{
			const RenderItem& item = items[i];
			const RenderObject& obj = scene.Objects[item.Object];
			++m_Stats.ObjectsDrawn;
			if (item.Has(RenderItem::Blend))
				translucent.push_back(&obj);
			else if (item.Has(RenderItem::Batched))
				m_Batches.push_back({ obj.MeshPtr, item.Object, programOf(obj.Mat), item.ViewLod, item.Away });
			else if (nearToFar)
				m_Alone.push_back({ programOf(obj.Mat), item.Away, i });
			else
				drawObject(obj, 0, item.Lods, item.ViewLod);
		}
		SortBatches(m_Batches);
		m_Instances.Upload(scene, m_Batches, nearToFar);
		std::sort(m_Alone.begin(), m_Alone.end(), [](const AloneDraw& a, const AloneDraw& b) { return a.Program != b.Program ? a.Program < b.Program : a.Away != b.Away ? a.Away < b.Away : a.Item < b.Item; });
		uint32_t reached = 0;   // the programs come in order here: a mark as each ends
		const auto reach = [&](uint32_t program) { for (; reached < program; ++reached) Mark(kAfterPlain + static_cast<int>(reached)); };
		size_t alone = 0;
		const auto drawAlone = [&](uint32_t program, float away)   // those that go before a batch
		{
			for (; alone < m_Alone.size() && (m_Alone[alone].Program < program || (m_Alone[alone].Program == program && m_Alone[alone].Away <= away)); ++alone)
			{
				const RenderItem& item = items[m_Alone[alone].Item];
				reach(m_Alone[alone].Program);
				drawObject(scene.Objects[item.Object], 0, item.Lods, item.ViewLod);
			}
		};
		for (const InstanceBatches::Batch& batch : m_Instances.Batches())
		{
			const BatchEntry& first = m_Batches[batch.First];   // (the batch draws with the first one's material)
			drawAlone(first.Program, batch.Away);
			reach(first.Program);
			if (batch.Count > 1)
			{
				m_Instances.Bind(batch);
				++m_Stats.InstancedDraws;
			}
			drawObject(scene.Objects[first.Object], batch.Count > 1 ? batch.Count : 0, first.MeshPtr->Lods(), first.Lod);
		}
		drawAlone(~0u, 0.0f);
		reach(3);
		cmd.SetAlphaToCoverage(false);
		endLoop();

		const uint32_t beforeGrass = DrawCounter::Calls;
		const uint64_t trianglesBeforeGrass = DrawCounter::Triangles;
		Mark(kAfterObjects);
		GrassPass(scene, camera);
		Mark(kAfterGrass);
		m_Stats.GrassCalls = DrawCounter::Calls - beforeGrass;
		m_Stats.GrassTriangles = DrawCounter::Triangles - trianglesBeforeGrass;
		const uint32_t beforeWater = DrawCounter::Calls;
		const uint64_t trianglesBeforeWater = DrawCounter::Triangles;
		WaterPass(scene);
		Mark(kAfterWater);
		m_Stats.WaterCalls = DrawCounter::Calls - beforeWater;
		m_Stats.WaterTriangles = DrawCounter::Triangles - trianglesBeforeWater;

		if (!translucent.empty())
		{
			loopStart = Clock::now();
			loopBefore = RHI::Counters::Frame;
			auto distance2 = [&](const RenderObject* o)
			{
				const glm::vec3 d = glm::vec3(o->Transform[3]) - camera.Position;
				return glm::dot(d, d);
			};
			std::sort(translucent.begin(), translucent.end(),
				[&](const RenderObject* a, const RenderObject* b) { return distance2(a) > distance2(b); });

			// T34: a transmissive surface (glass, ice) reads the scene drawn so far (opaque, grass, water) from a resolved copy: one per frame,
			// only when such a surface is in view (nothing new to pay without one). The water copies before drawing itself, so the glass needs
			// its own to see the water.
			// T101: the copy has a target of its own with a mip chain (m_SceneTransmission, made the first time a transmissive surface is in
			// view): the mips are generated only when one of them is rough enough to blur (a smooth glass reads level 0), and the shader is told
			// how many levels it may read (uSceneColorLods). The opaque depth is resolved too (unit 12) for the refraction's depth test.
			const auto isTransmissive = [](const RenderObject* o) { return o->Mat.Alpha == AlphaMode::Blend && (o->Mat.Transmission > 0.0f || o->Mat.ScreenReflection > 0.0f); };
			const bool transmissive = std::any_of(translucent.begin(), translucent.end(), isTransmissive);
			if (transmissive)
			{
				if (!m_SceneTransmission)
				{
					FramebufferSpec spec;
					spec.Width = m_Width;
					spec.Height = m_Height;
					spec.Format = ColorFormat::RGBA16F;
					spec.Depth = false;
					spec.Levels = RHI::FullMipLevels(m_Width, m_Height);
					m_SceneTransmission = std::make_unique<Framebuffer>(spec);
				}
				Framebuffer::BlitColor(*m_SceneMSAA, *m_SceneTransmission);
				// The roughness that blurs more than a pixel at 1080p and 1 m is ~0.08 (radius r^2 * 0.3 / distance screens): a
				// metal-roughness map only lowers the material's roughness, so the material's is the bound.
				const bool rough = std::any_of(translucent.begin(), translucent.end(),
					[&](const RenderObject* o) { return isTransmissive(o) && o->Mat.Roughness > kTransmissionMipRoughness; });
				float lods = 0.0f;
				if (rough)
				{
					RHI::GetDevice().GenerateMips(m_SceneTransmission->ColorTexture());
					lods = static_cast<float>(m_SceneTransmission->GetLevels() - 1);
					++m_Stats.TransmissionMips;
				}
				m_PBRShader->SetFloat("uSceneColorLods", lods);
				m_PBRGlassShader->SetFloat("uSceneColorLods", lods);
				Framebuffer::BlitDepth(*m_SceneMSAA, *m_SceneDepth);
				cmd.BindTexture(11, m_SceneTransmission->ColorTexture());
				cmd.BindTexture(12, m_SceneDepth->DepthTexture());
				++m_Stats.TransmissionCopies;
			}
			// The grass and the water bind programs of their own: the translucent objects need the PBR one back (and its shadow map and ground
			// marks units, which the grass binds too).
			cmd.BindPipeline(m_PBRPipeline);
			bound = 0;   // (no translucent material is foliage, FoliageOn, nor a terrain)
			cmd.BindTexture(0, SunShadow());
			if (scene.Ground && scene.Ground->IsValid())
				cmd.BindTexture(8, { scene.Ground->GetTexture() });

			cmd.SetBlend({ true, RHI::BlendFactor::SrcAlpha, RHI::BlendFactor::OneMinusSrcAlpha, {} });
			cmd.SetDepthWrite(false);
			for (const RenderObject* obj : translucent)
			{
				// (a clear crystal covers what it is before: its near faces hide its far ones, the light through them is in its colour already)
				const bool solid = obj->Mat.Crystal > 0.0f && obj->Mat.Transmission > 0.0f;
				if (solid) cmd.SetDepthWrite(true);
				drawObject(*obj);
				if (solid) cmd.SetDepthWrite(false);
			}
			cmd.SetDepthWrite(true);
			cmd.SetBlend({});
			endLoop();
		}
		cmd.SetCull(RHI::Cull::None);
		Mark(kAfterTranslucent);

		m_ParticleRenderer->ParticlePass(scene, camera, *m_SceneMSAA, *m_SceneDepth, AirVolume::On(scene, camera) && m_Air ? m_Air.get() : nullptr);
		Mark(kAfterParticles);

		Framebuffer::BlitColor(*m_SceneMSAA, *m_SceneResolved);
		if (ambientOut)
			Framebuffer::BlitExtra(*m_SceneMSAA, *m_SceneAmbient);
	}

	void Renderer::GrassPass(const Scene& scene, const Camera& camera)
	{
		m_GrassRenderer->Render(scene, camera, SunShadow(), m_Tight);
		m_LawnRenderer->Render(scene, camera, m_Height, SunShadow(), { &m_CameraFrustum, m_Tight.Hidden });
	}

	void Renderer::WaterPass(const Scene& scene)
	{
		m_WaterRenderer->Render(scene, *m_SceneMSAA, *m_SceneResolved, *m_SceneDepth, SunShadow(), m_Tight);
	}

	void Renderer::Render(const Scene& scene, const Camera& camera, const Framebuffer* target)
	{
		if (!m_Valid)
			return;

		glm::mat4 lightVP(1.0f);
		const bool shadows = scene.Sun.CastShadows;
		DrawCounter::Calls = 0;
		DrawCounter::Triangles = 0;
		RHI::Counters::Frame = {};
		uint32_t shadowCalls = 0;
		uint64_t shadowTriangles = 0;
		static uint64_t s_Frames = 0;
		const uint64_t frame = ++s_Frames;
		const GpuTimes gpu = m_Stats;   // (ScenePass starts its stats over: the GPU times of the frames before are kept)
		m_TimerActive = m_TimersPending < kTimerSets;   // (all the marks of a frame, or none: a set not read yet is never issued again)
		m_FrameRing->BeginFrame();
		if (m_TimerActive) m_TimerFrame[m_TimerHead] = frame;
		Mark(kStart);

		// T78: the objects once, and what the camera and the shadow map see of them in one walk (the two passes used to walk the scene each).
		// Its CPU time goes into CpuObjectsMs, which held the scene pass's own culling before.
		const auto cullStart = std::chrono::steady_clock::now();
		const float aspect = static_cast<float>(m_Width) / static_cast<float>(m_Height);
		// T137: the GPU draws with reversed Z (gpuViewProj, in the frame block); the culling planes come from GL's projection (MakeFrustum
		// reads them in that convention), the same frustum.
		const glm::mat4 view = camera.GetView();
		const glm::mat4 viewProj = camera.GetProjection(aspect) * view;
		const glm::mat4 gpuViewProj = camera.GetReversedZProjection(aspect) * view;
		m_Cascaded = shadows && scene.Env.ShadowFar > scene.Env.ShadowRadius && scene.Env.ShadowNear > 0.0f && MakeCascades();
		if (shadows)
			lightVP = ShadowViewProj(scene.Env.ShadowCenter, scene.Sun.Direction, scene.Env.ShadowRadius, m_ShadowSize);   // snapped to texels
		const Frustum cameraFrustum = MakeFrustum(viewProj), lightFrustum = MakeFrustum(lightVP);
		const ScenePerformance& save = scene.Performance;
		m_List.Build(scene.Objects, scene.DrawDistance, save.StaticObjects, save.StaticStamp);
		CullView seen;
		seen.Camera = cameraFrustum;
		seen.Eye = camera.Position;
		seen.Light = shadows && !m_Cascaded ? &lightFrustum : nullptr;
		const float texel = 2.0f * scene.Env.ShadowRadius / static_cast<float>(std::max(m_ShadowSize, 1u));
		if (save.Tight)
		{
			seen.Tight = true;
			seen.LightDirection = glm::normalize(scene.Sun.Direction);
			seen.LightReach = 4.0f * scene.Env.ShadowRadius;   // (ShadowViewProj: the box is as deep)
			seen.Margin = 8.0f * texel;
			seen.LightCentre = scene.Env.ShadowCenter;
			seen.LightBall = 2.5f * scene.Env.ShadowRadius;    // (half of it: 2 along the light, 1 each way across)
			if (save.Occluder && !save.Occluder->Empty()) seen.Lowest = save.Occluder->Lowest;
		}
		if (save.Occluder) m_Occlusion.Draw(*save.Occluder, camera, aspect);
		else m_Occlusion.Clear();
		seen.Hidden = m_Occlusion.On() ? &m_Occlusion : nullptr;
		seen.Ground = seen.Hidden ? save.Occluder : nullptr;
		if (save.LodPixels > 0.0f && !camera.Orthographic)
			seen.MetresPerPixel = save.LodPixels * 2.0f * std::tan(0.5f * glm::radians(camera.FovYDegrees)) / static_cast<float>(m_Height);
		seen.ShadowError = save.LodTexels * texel;
		m_List.Cull(seen);
		if (m_Cascaded)
		{
			ShadowCascades::Input in;
			in.Scene = &scene;
			in.Centre = scene.Env.ShadowCenter;
			in.LightDirection = glm::normalize(scene.Sun.Direction);
			in.Radius = { scene.Env.ShadowNear, scene.Env.ShadowRadius, scene.Env.ShadowFar };
			in.MapSize = m_KeptShadows[0]->GetWidth();
			in.Keep = save.KeepShadows;
			in.StaticObjects = save.StaticObjects;
			in.StaticStamp = save.StaticStamp;
			in.LodTexels = save.LodTexels;
			in.Turn = save.ShadowTurn;
			m_CascadeDepth = ShadowCascades::Depth(in);
			m_Cascades.Update(in, scene.Objects, m_List, seen);
		}
		m_LampShadows.Update(&scene, scene.PointLights, MaxPointLights, camera.Position, scene.Objects, m_List, save.LodTexels, save.Tight ? &cameraFrustum : nullptr);
		if (m_LampShadows.Any() && !m_LampMap)
		{
			FramebufferSpec spec;
			spec.Width = spec.Height = LampShadows::Tile;
			spec.Format = ColorFormat::None;
			spec.DepthAsTexture = true;
			m_LampBlank = std::make_unique<Framebuffer>(spec);
			RHI::PassDesc pass = m_LampBlank->Pass("lamp blank");
			pass.ClearDepth = true;
			RHI::GetDevice().Commands().BeginPass(pass);
			RHI::GetDevice().Commands().EndPass();
			spec.Width *= LampShadows::Faces;
			spec.Height *= LampShadows::Count;
			m_LampMap = std::make_unique<Framebuffer>(spec);
			m_LampKept = std::make_unique<Framebuffer>(spec);
			if (!m_LampMap->IsComplete() || !m_LampKept->IsComplete()) GB_CORE_ERROR("Renderer: the lamps' shadow map could not be made");
		}
		m_Tight = { save.Tight ? &m_CameraFrustum : nullptr, seen.Hidden };
		m_CameraFrustum = cameraFrustum;
		// T36: the materials' context for this frame and their buffer bound for both passes. The objects drawn alone have their material's id
		// resolved here and the new materials uploaded at once; the draws set the ids (an instanced batch resolves its first object's then).
		m_Materials.BeginFrame({ scene.Ground && scene.Ground->IsValid(), m_Samples > 1, scene.ReliefReach }, scene.Objects.size());
		{
			const std::vector<RenderItem>& items = m_List.Items();
			for (const uint32_t i : m_List.Visible())
				if (!items[i].Has(RenderItem::Batched)) m_Materials.Prepare(items[i].Object, scene.Objects[items[i].Object].Mat);
			if (shadows)
				for (const uint32_t i : m_List.Casters())
					if (!items[i].Has(RenderItem::Batched)) m_Materials.Prepare(items[i].Object, scene.Objects[items[i].Object].Mat);
			if (m_Cascaded)
				for (const ShadowCascades::Cascade& cascade : m_Cascades.Cascades())
					for (const std::vector<ShadowDraw>* draws : { &cascade.Still, &cascade.Moving })
						for (const ShadowDraw& d : *draws)
							if (!items[d.Item].Has(RenderItem::Batched)) m_Materials.Prepare(items[d.Item].Object, scene.Objects[items[d.Item].Object].Mat);
			for (const LampShadows::Slot& slot : m_LampShadows.Slots())
				for (const LampShadows::Face& face : slot.Sides)
					if (face.Redraw)
						for (const std::vector<ShadowDraw>* draws : { &face.Still, &face.Moving })
							for (const ShadowDraw& d : *draws)
								if (!items[d.Item].Has(RenderItem::Batched)) m_Materials.Prepare(items[d.Item].Object, scene.Objects[items[d.Item].Object].Mat);
			m_Materials.Flush();
		}
		const float cullMs = static_cast<float>(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - cullStart).count());
		UploadFrame(scene, camera, gpuViewProj, lightVP, shadows);
		UploadLamps(scene, view, camera.GetProjection(aspect), camera.Orthographic);

		const auto shadowStart = std::chrono::steady_clock::now();
		if (shadows)
		{
			ShadowPass(scene);
		}
		Mark(kAfterShadows);
		if (m_LampShadows.Redrawn() > 0) m_ShadowRenderer->Render(scene, m_List, m_LampShadows, m_Materials, *m_LampBlank, *m_LampKept, *m_LampMap);
		{
			shadowCalls = DrawCounter::Calls;
			shadowTriangles = DrawCounter::Triangles;
		}
		const float shadowMs = static_cast<float>(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - shadowStart).count());
		Mark(kAfterLamps);
		const RHI::FrameCounters shadowSubmit = RHI::Counters::Frame;
		if (AirVolume::On(scene, camera))
		{
			if (!m_Air)
			{
				m_Air = std::make_unique<AirVolume>();
				if (!m_Air->IsValid()) GB_CORE_ERROR("Renderer: the lit air could not be made");
			}
			m_Air->Fill(scene, camera, gpuViewProj, SunShadow(), m_LampShadows.Any() ? m_LampMap->DepthTexture() : RHI::TextureHandle{});
		}
		Mark(kAfterAirFill);

		ScenePass(scene, camera);
		Mark(kAfterResolve);
		m_Stats.CpuCullMs = cullMs;
		m_Stats.CpuObjectsMs += cullMs;
		m_Stats.CpuShadowMs = shadowMs;
		m_Stats.ShadowSubmit = shadowSubmit;
		static_cast<GpuTimes&>(m_Stats) = gpu;
		m_Stats.Frame = frame;
		m_Stats.ShadowCalls = shadowCalls;
		m_Stats.DrawCalls = DrawCounter::Calls;
		m_Stats.Triangles = DrawCounter::Triangles;
		const MaterialBuffer::Stats& materials = m_Materials.FrameStats();
		m_Stats.MaterialResolves = materials.Resolves;
		m_Stats.MaterialsPacked = materials.Packed;
		m_Stats.MaterialsHashed = materials.Hashed;
		m_Stats.MaterialsAdded = materials.Added;
		m_Stats.Materials = materials.Count;
		m_Stats.SceneCalls = m_Stats.DrawCalls - shadowCalls - m_Stats.GrassCalls - m_Stats.WaterCalls;
		m_Stats.ShadowTriangles = shadowTriangles;
		m_Stats.SceneTriangles = m_Stats.Triangles - shadowTriangles - m_Stats.GrassTriangles - m_Stats.WaterTriangles;
		const bool shafts = scene.Post.SunShafts > 0.0f && !camera.Orthographic, air = AirVolume::On(scene, camera) && m_Air;
		if (shafts || air) Framebuffer::BlitDepth(*m_SceneMSAA, *m_SceneDepth);
		if (air) m_Air->Apply(scene, *m_SceneResolved, *m_SceneDepth);
		Mark(kAfterAir);
		if (shafts)
		{
			m_PostProcessor->SunShaftsPass(*m_SceneResolved, *m_SceneDepth, scene, camera);
		}
		Mark(kAfterShafts);
		m_PostProcessor->BloomPass(*m_SceneResolved, scene.Env);
		Mark(kAfterBloom);
		{
			const PostSettings& post = scene.Post;
			const bool ao = post.SSAO > 0.0f && !camera.Orthographic, dof = post.DepthOfField > 0.0f && !camera.Orthographic;
			if (ao || dof)
				Framebuffer::BlitDepth(*m_SceneMSAA, *m_SceneDepth);
			if (ao)
				m_PostProcessor->AmbientOcclusionPass(*m_SceneDepth, post, camera);
			Mark(kAfterSsao);
			if (post.AutoExposure)
				m_PostProcessor->AdaptationPass(*m_SceneResolved, post);
		}
		m_PostProcessor->CompositePass(*m_SceneResolved, *m_SceneDepth, *m_SceneAmbient, scene.Env, scene.Post, camera, target);
		Mark(kAfterComposite);
		m_FrameRing->EndFrame();
		m_Stats.Submit = RHI::Counters::Frame;
		if (m_TimerActive)
		{
			RHI::GetDevice().Commands().Flush();   // (without it the last commands can wait in the driver's queue until the swap, and the post-processing reads as that wait)
			m_TimerHead = (m_TimerHead + 1) % kTimerSets;
			++m_TimersPending;
		}
		ReadTimers();
	}
}
