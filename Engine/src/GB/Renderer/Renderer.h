#pragma once
#include "Camera.h"
#include "Framebuffer.h"
#include "FrameConstants.h"
#include "PostProcessor.h"
#include "GrassRenderer.h"
#include "LawnRenderer.h"
#include "MaterialBuffer.h"
#include "RenderList.h"
#include "Scene.h"
#include "ShadowCascades.h"
#include "LampCells.h"
#include "LampShadows.h"
#include "ShadowRenderer.h"
#include "Shader.h"
#include "WaterRenderer.h"
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace GB
{
	// Forward PBR renderer: shadow map -> MSAA HDR scene -> bloom -> ACES tonemap.
	class Renderer
	{
	public:
		static constexpr uint32_t MaxPointLights = 256;

		Renderer(uint32_t width, uint32_t height, uint32_t msaaSamples = 4, uint32_t shadowMapSize = 2048);
		~Renderer();
		Renderer(const Renderer&) = delete;
		Renderer& operator=(const Renderer&) = delete;

		bool IsValid() const { return m_Valid; }
		void Resize(uint32_t width, uint32_t height);
		const RenderStats& GetStats() const { return m_Stats; }
		// The GPU times that came in with the last Render, oldest first: none, one or several frames (GetStats has the newest). For whoever wants every frame's.
		const std::vector<GpuTimes>& GpuTimesRead() const { return m_GpuRead; }

		// Renders into `target`, or the default framebuffer when null.
		void Render(const Scene& scene, const Camera& camera, const Framebuffer* target = nullptr);

	private:
		void CreateTargets();
		// T69: fills m_Frame for this frame, writes it into m_FrameRing and binds it at FrameConstants::Binding (before the shadow pass).
		void UploadFrame(const Scene& scene, const Camera& camera, const glm::mat4& viewProj, const glm::mat4& lightVP, bool shadows);
		void ShadowPass(const Scene& scene);
		void ScenePass(const Scene& scene, const Camera& camera);
		void GrassPass(const Scene& scene, const Camera& camera);
		void WaterPass(const Scene& scene);

		RenderStats m_Stats;
		std::vector<GpuTimes> m_GpuRead;
		// T78: the frame's objects and what the camera and the shadow map see of them (built and culled once at the start of Render), and the
		// buffers of the scene pass: the instanced objects by mesh, the translucent ones, the matrices of a batch. Kept between frames.
		RenderList m_List;
		std::vector<BatchEntry> m_Batches;
		std::vector<const RenderObject*> m_Translucent;
		InstanceBatches m_Instances;
		struct AloneDraw { uint32_t Program = 0; float Away = 0.0f; uint32_t Item = 0; };   // an object drawn on its own, when they go from near to far
		std::vector<AloneDraw> m_Alone;
		OcclusionBuffer m_Occlusion;        // what the ground hides from this frame's camera (ScenePerformance::Occluder)
		Frustum m_CameraFrustum{};
		SeenBy m_Tight;                     // ... for the grass and the water
		uint32_t m_Width, m_Height, m_Samples, m_ShadowSize;
		bool m_Valid = false;

		std::unique_ptr<ShadowRenderer> m_ShadowRenderer;
		std::unique_ptr<Shader> m_PBRShader, m_SkyShader;
		// T46: the PBR program with GB_FOLIAGE, for the opaque and masked materials with the foliage layer (FoliageOn, MaterialTable.h): its
		// terms are compiled out of the base program, which they made ~6% slower on every object even when not taken (ObjectShaders.h).
		std::unique_ptr<Shader> m_PBRFoliageShader;
		// T115: the PBR program with GB_TERRAIN_LAYERS, for a partition terrain drawn by its material layers (Material::TerrainLayers,
		// TerrainGpu): the layers' lookups and blend are compiled into this program only.
		std::unique_ptr<Shader> m_PBRTerrainShader;
		// The PBR program with GB_GLASS (lib/glass), for the materials with an inside (Material::Crystal) or that mirror the screen (GlassOn).
		std::unique_ptr<Shader> m_PBRGlassShader;
		std::unique_ptr<class ParticleRenderer> m_ParticleRenderer;
		std::unique_ptr<GrassRenderer> m_GrassRenderer;
		std::unique_ptr<LawnRenderer> m_LawnRenderer;
		std::unique_ptr<class AirVolume> m_Air;   // Scene::Air: made the first time a scene has it
		std::unique_ptr<WaterRenderer> m_WaterRenderer;
		// The sun's shadow in cascades (Environment::ShadowFar), made the first time a scene asks for them: the kept maps, and the three side by side as
		// the shaders read them.
		bool MakeCascades();
		RHI::TextureHandle SunShadow() const;
		ShadowCascades m_Cascades;
		std::array<std::unique_ptr<Framebuffer>, ShadowCascades::Count> m_KeptShadows;
		std::unique_ptr<Framebuffer> m_ShadowAtlas;
		float m_CascadeDepth = 1.0f;
		// The point lights: which reach each part of the view, and the shadows of those that ask for one, with their map (made the first time)
		void UploadLamps(const Scene& scene, const glm::mat4& view, const glm::mat4& projection, bool whole);
		LampCells m_LampCells;
		LampShadows m_LampShadows;
		std::unique_ptr<Framebuffer> m_LampMap, m_LampKept, m_LampBlank;
		RHI::BufferHandle m_LampBuffer, m_LampCellBuffer;
		std::vector<glm::vec4> m_LampData;
		bool m_Cascaded = false;
		std::unique_ptr<Framebuffer> m_ShadowMap, m_SceneMSAA, m_SceneResolved, m_SceneDepth;
		// The scene's ambient (indirect) light, written by the forward pass as a second target and resolved here: the SSAO only darkens this
		// part in the composite, not the sun or the lamps.
		std::unique_ptr<Framebuffer> m_SceneAmbient;
		// T101: the copy of the scene the transmissive surfaces see, with a mip chain for the rough ones; made the first time one is in view
		// (a scene without glass or ice never has it).
		std::unique_ptr<Framebuffer> m_SceneTransmission;
		static constexpr float kTransmissionMipRoughness = 0.08f;
		std::unique_ptr<PostProcessor> m_PostProcessor;
		RHI::VertexLayoutHandle m_EmptyVAO;
		RHI::BufferHandle m_JointBuffer;
		// The state of the scene pass: the sky (no depth), the objects (depth, back faces culled).
		RHI::PipelineHandle m_SkyPipeline, m_PBRPipeline, m_PBRFoliagePipeline;   // (the foliage one: the same state, the GB_FOLIAGE program)
		RHI::PipelineHandle m_PBRTerrainPipeline;   // T115: the same state, the GB_TERRAIN_LAYERS program
		RHI::PipelineHandle m_PBRGlassPipeline;     // the same state, the GB_GLASS program
		// T69 (render M3): the per-frame block and the ring it is written into, one region per frame in flight. m_Frame is kept between
		// frames: the ground marks window and the environment map's values are only rewritten when there are marks or a map, as the loose
		// uniforms they replace kept their last value.
		FrameConstants m_Frame;
		std::unique_ptr<RHI::UploadRing> m_FrameRing;
		bool m_FrameRingFull = false;   // (logged once)
		// T36 (render M4): the materials of the scene by id and their storage buffer, shared by the shadow and scene passes.
		MaterialBuffer m_Materials;

		void BindSkin(Shader& shader, const RenderObject& obj);

		// GPU timestamps of a frame, in the order they are issued: start, after the sun's shadows, the lamps', the lit air's cells, the sky, the objects (the plain ones, the plants, the ground, the crystals), the grass, the water, the
		// translucent objects, the particles, the resolve, the air over the picture, the sun's shafts, the bloom, the SSAO and the composite (the last one is always the last issued: it says
		// the set is done). A ring of sets in flight, read oldest first when the GPU has them, never waiting: the CPU runs a frame or two
		// ahead, and with only two sets the one due for reuse was never ready, so the times froze. A set is not issued again until it has
		// been read; a frame that finds the ring full is not measured (the stats keep the last times read).
		enum TimerMark { kStart, kAfterShadows, kAfterLamps, kAfterAirFill, kAfterSky, kAfterPlain, kAfterFoliage, kAfterGround, kAfterObjects, kAfterGrass, kAfterWater, kAfterTranslucent, kAfterParticles, kAfterResolve,
			kAfterAir, kAfterShafts, kAfterBloom, kAfterSsao, kAfterComposite, kMarks };
		static constexpr int kTimerSets = 5;
		RHI::QueryHandle m_Timers[kTimerSets][kMarks] = {};
		uint64_t m_TimerFrame[kTimerSets] = {};   // RenderStats::Frame of each set
		int m_TimerHead = 0;          // the set the next measured frame writes
		int m_TimersPending = 0;      // sets issued and not read yet, the oldest at m_TimerHead - m_TimersPending
		bool m_TimerActive = false;   // this frame is being measured (the ring had room when it started)
		void Mark(int i);
		void ReadTimers();
	};
}
