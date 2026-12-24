#include "ShadowRenderer.h"

#include "Shaders.h"

namespace GB
{
	ShadowRenderer::ShadowRenderer()
		: m_Shader(Shaders::Assemble(Shaders::ShadowVS), Shaders::Assemble(Shaders::ShadowFS))
	{
		RHI::Device& device = RHI::GetDevice();
		m_JointBuffer = device.CreateStreamBuffer();
		RHI::PipelineDesc pipeline;
		pipeline.Program = m_Shader.GetHandle();
		pipeline.DepthTest = true;
		pipeline.DepthWrite = true;
		pipeline.Offset = RHI::PolygonOffset{ true, 2.0f, 4.0f };
		m_Pipeline = device.CreatePipeline(pipeline);
		RHI::PipelineDesc end;
		end.Offset = RHI::PolygonOffset{};
		m_End = device.CreatePipeline(end);
	}

	ShadowRenderer::~ShadowRenderer()
	{
		RHI::Device& device = RHI::GetDevice();
		device.DestroyBuffer(m_JointBuffer);
		device.DestroyPipeline(m_Pipeline);
		device.DestroyPipeline(m_End);
	}

	void ShadowRenderer::BindSkin(const RenderObject& object)
	{
		const bool skinned = object.JointMatrices && !object.JointMatrices->empty() &&
			object.MeshPtr && object.MeshPtr->HasSkin();
		m_Shader.SetInt("uSkinned", skinned ? 1 : 0);
		if (!skinned)
			return;

		RHI::CommandList& cmd = RHI::GetDevice().Commands();
		cmd.UploadStream(m_JointBuffer, object.JointMatrices->size() * sizeof(glm::mat4), object.JointMatrices->data());
		cmd.BindStorageBuffer(0, m_JointBuffer);
	}

	void ShadowRenderer::Render(const Scene& scene, const RenderList& list, MaterialBuffer& materials, const Framebuffer& target, const glm::mat4& lightVP)
	{
		RHI::CommandList& cmd = RHI::GetDevice().Commands();
		RHI::PassDesc pass = target.Pass("shadows");
		pass.ClearDepth = true;
		cmd.BeginPass(pass);
		m_Draws.clear();
		for (const uint32_t i : list.Casters()) m_Draws.push_back({ i, list.Items()[i].ShadowLod });
		Draw(scene, list, m_Draws, materials, lightVP, false);
		cmd.EndPass();
	}

	void ShadowRenderer::Render(const Scene& scene, const RenderList& list, const ShadowCascades& cascades, MaterialBuffer& materials,
		const std::array<std::unique_ptr<Framebuffer>, ShadowCascades::Count>& kept, const Framebuffer& atlas)
	{
		RHI::CommandList& cmd = RHI::GetDevice().Commands();
		for (uint32_t c = 0; c < ShadowCascades::Count; ++c)
		{
			const ShadowCascades::Cascade& cascade = cascades.Cascades()[c];
			if (cascade.Redraw || !cascade.Still.empty())
			{
				RHI::PassDesc pass = kept[c]->Pass("shadows kept");
				pass.ClearDepth = cascade.Redraw;
				cmd.BeginPass(pass);
				if (!cascade.Still.empty()) Draw(scene, list, cascade.Still, materials, cascade.ViewProj, true);
				cmd.EndPass();
			}
			if (!cascade.Compose) continue;
			const uint32_t size = kept[c]->GetWidth();
			Framebuffer::CopyDepth(*kept[c], atlas, c * size, 0);
			if (cascade.Moving.empty()) continue;
			RHI::PassDesc pass = atlas.Pass("shadows");
			pass.X = c * size;
			pass.Width = size;
			cmd.BeginPass(pass);
			Draw(scene, list, cascade.Moving, materials, cascade.ViewProj, false);
			cmd.EndPass();
		}
	}

	void ShadowRenderer::Render(const Scene& scene, const RenderList& list, const LampShadows& lamps, MaterialBuffer& materials, const Framebuffer& blank, const Framebuffer& kept, const Framebuffer& atlas)
	{
		constexpr uint32_t kTile = LampShadows::Tile;
		RHI::CommandList& cmd = RHI::GetDevice().Commands();
		for (uint32_t s = 0; s < LampShadows::Count; ++s)
			for (uint32_t k = 0; k < LampShadows::Faces; ++k)
			{
				const LampShadows::Face& face = lamps.Slots()[s].Sides[k];
				if (!face.Redraw) continue;
				const auto into = [&](const Framebuffer& target, const std::vector<ShadowDraw>& draws)
				{
					if (draws.empty()) return;
					RHI::PassDesc pass = target.Pass("lamp shadows");
					pass.X = k * kTile;
					pass.Y = s * kTile;
					pass.Width = pass.Height = kTile;
					cmd.BeginPass(pass);
					Draw(scene, list, draws, materials, face.ViewProj, true);
					cmd.EndPass();
				};
				if (face.RedrawStill)
				{
					Framebuffer::CopyDepth(blank, 0, 0, kTile, kTile, kept, k * kTile, s * kTile);
					into(kept, face.Still);
				}
				if (face.Direct) Framebuffer::CopyDepth(blank, 0, 0, kTile, kTile, atlas, k * kTile, s * kTile);
				else Framebuffer::CopyDepth(kept, k * kTile, s * kTile, kTile, kTile, atlas, k * kTile, s * kTile);
				into(atlas, face.Moving);
			}
	}

	void ShadowRenderer::Draw(const Scene& scene, const RenderList& list, const std::vector<ShadowDraw>& draws, MaterialBuffer& materials, const glm::mat4& lightVP, bool still)
	{
		RHI::CommandList& cmd = RHI::GetDevice().Commands();
		cmd.BindPipeline(m_Pipeline);
		m_Shader.SetMat4("uShadowVP", lightVP);
		m_Shader.SetInt("uStill", still ? 1 : 0);
		// T36 (render M4): wind, UV scale, alpha mask and displacement come from the material buffer at uMaterialId; the draw binds the maps
		// the shaders sample (the albedo of a masked caster, the height map of a displaced one).
		const std::vector<RenderItem>& items = list.Items();
		auto draw = [&](const RenderObject& object, uint32_t copies, const MeshLods* lods, uint32_t lod)
		{
			m_Shader.SetMat4("uModel", object.Transform);
			m_Shader.SetInt("uInstanced", copies > 0 ? 1 : 0);
			BindSkin(object);
			const uint32_t index = static_cast<uint32_t>(&object - scene.Objects.data());
			m_Shader.SetInt("uMaterialId", static_cast<int>(materials.Resolve(index, object.Mat)));

			const bool masked = object.Mat.Alpha == AlphaMode::Mask && object.Mat.AlbedoMap;
			if (masked)
				object.Mat.AlbedoMap->Bind(1);
			const bool displaced = object.Mat.HeightMap && object.Mat.HeightScale != 0.0f;
			if (displaced)
				object.Mat.HeightMap->Bind(3);
			if (lods && scene.Performance.LodTexels > 0.0f && !displaced)
			{
				const std::vector<MeshLod>& levels = object.Mat.Alpha == AlphaMode::Mask ? lods->View : lods->Shadow;
				const MeshLod& level = levels[lod < levels.size() ? lod : 0];
				if (copies > 0) object.MeshPtr->DrawRangeInstanced(level.First, level.Count, copies);
				else object.MeshPtr->DrawRange(level.First, level.Count);
			}
			else if (copies > 0) object.MeshPtr->DrawInstanced(copies);
			else if (object.IndexCount > 0) object.MeshPtr->DrawRange(object.IndexFirst, object.IndexCount);
			else object.MeshPtr->Draw();
		};
		// The casters (no translucent objects but the transmissive ones with a shadow density, T101; the culling against the light's frustum is done), in scene order. The instanced ones wait for
		// their mesh's batch: one call per mesh after the loop, by mesh address and in scene order inside one (RenderObject::Instanced).
		m_Batches.clear();
		for (const ShadowDraw& d : draws)
		{
			const RenderItem& item = items[d.Item];
			const RenderObject& object = scene.Objects[item.Object];
			if (item.Has(RenderItem::Batched)) m_Batches.push_back({ object.MeshPtr, item.Object, 0, d.Lod });
			else draw(object, 0, item.Lods, d.Lod);
		}
		SortBatches(m_Batches);
		m_Instances.Upload(scene, m_Batches);
		for (const InstanceBatches::Batch& batch : m_Instances.Batches())
		{
			const BatchEntry& first = m_Batches[batch.First];
			if (batch.Count > 1) m_Instances.Bind(batch);
			draw(scene.Objects[first.Object], batch.Count > 1 ? batch.Count : 0, first.MeshPtr->Lods(), first.Lod);
		}
		cmd.BindPipeline(m_End);
	}
}
