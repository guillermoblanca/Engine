#include "WaterRenderer.h"
#include "Occlusion.h"
#include "WaterRipples.h"
#include "Shaders.h"
#include "GB/World/Water/LakeMesh.h"
#include "GB/World/Water/WaterWaves.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace GB
{
	WaterRenderer::WaterRenderer()
		: m_Shader(
			InjectWaveSet(Shaders::Assemble(Shaders::WaterVS)),
			InjectWaveSet(Shaders::Assemble(Shaders::WaterFS)))
	{
		RHI::Device& device = RHI::GetDevice();
		RHI::PipelineDesc pipeline;
		pipeline.Program = m_Shader.GetHandle();
		pipeline.DepthTest = true;
		pipeline.DepthWrite = false;
		pipeline.CullMode = RHI::Cull::None;
		pipeline.Blend = RHI::BlendState{ true, RHI::BlendFactor::SrcAlpha, RHI::BlendFactor::OneMinusSrcAlpha, {} };
		m_Pipeline = device.CreatePipeline(pipeline);
		RHI::PipelineDesc end;
		end.DepthWrite = true;
		end.Blend = RHI::BlendState{};
		m_End = device.CreatePipeline(end);
	}

	WaterRenderer::~WaterRenderer()
	{
		ReleaseLakes();
		RHI::Device& device = RHI::GetDevice();
		device.DestroyPipeline(m_Pipeline);
		device.DestroyPipeline(m_End);
	}

	const WaterRenderer::CachedMesh& WaterRenderer::MeshFor(const WaterSurface& surface)
	{
		const std::shared_ptr<const WaterGeometry>& geometry = surface.Geometry();
		const auto found = m_Meshes.find(geometry.get());
		if (found != m_Meshes.end() && !found->second.Source.expired())
			return found->second;

		// A geometry that is gone leaves its mesh behind: drop those before adding another.
		for (auto it = m_Meshes.begin(); it != m_Meshes.end();)
			it = it->second.Source.expired() ? m_Meshes.erase(it) : std::next(it);

		CachedMesh entry;
		entry.Source = geometry;
		if (geometry->IsRiver())
			entry.Gpu = std::make_unique<Mesh>(geometry->RiverVertices, geometry->RiverIndices);
		else
		{
			// (a sea round a shore: a million triangles, most of them behind the camera or the land)
			constexpr uint32_t kTile = 48;
			const uint32_t cells = geometry->GridSubdivisions;
			const bool tiled = surface.HasShore() && cells > 2 * kTile;
			entry.Gpu = std::make_unique<Mesh>(Mesh::CreateGrid(geometry->GridSize, cells, surface.HasShore() ? &geometry->Shore : nullptr, tiled ? kTile : 0u));
			if (tiled)
			{
				const float cell = geometry->GridSize / static_cast<float>(cells), half = 0.5f * geometry->GridSize;
				uint32_t first = 0;
				for (uint32_t j = 0; j < cells; j += kTile)
					for (uint32_t i = 0; i < cells; i += kTile)
					{
						const uint32_t i1 = std::min(i + kTile, cells), j1 = std::min(j + kTile, cells), count = 6 * (i1 - i) * (j1 - j);
						entry.Tiles.push_back({ first, count, { static_cast<float>(i) * cell - half, half - static_cast<float>(j1) * cell }, { static_cast<float>(i1) * cell - half, half - static_cast<float>(j) * cell } });
						first += count;
					}
			}
		}
		return m_Meshes[geometry.get()] = std::move(entry);
	}

	void WaterRenderer::ReleaseLakes()
	{
		RHI::Device& device = RHI::GetDevice();
		device.DestroyVertexLayout(std::exchange(m_Lakes.Layout, {}));
		device.DestroyBuffer(std::exchange(m_Lakes.Vertices, {}));
		device.DestroyBuffer(std::exchange(m_Lakes.Indices, {}));
		m_Lakes.Source.reset();
		m_Lakes.Key = nullptr;
	}

	const WaterRenderer::LakeGpu* WaterRenderer::LakesFor(const std::shared_ptr<const LakeMesh>& lakes)
	{
		if (!lakes || lakes->Empty())
			return nullptr;
		if (m_Lakes.Key == lakes.get() && !m_Lakes.Source.expired())
			return &m_Lakes;

		// one mesh at a time (a world has one): a new one replaces the buffers of the last
		ReleaseLakes();
		RHI::Device& device = RHI::GetDevice();
		m_Lakes.Source = lakes;
		m_Lakes.Key = lakes.get();
		m_Lakes.Vertices = device.CreateBuffer(lakes->Vertices.size() * sizeof(LakeVertex), lakes->Vertices.data(), false);
		m_Lakes.Indices = device.CreateBuffer(lakes->Indices.size() * sizeof(uint32_t), lakes->Indices.data(), false);
		RHI::VertexLayoutDesc layout;
		layout.Indices = m_Lakes.Indices;
		layout.Bindings.push_back({ 0, m_Lakes.Vertices, 0, static_cast<uint32_t>(sizeof(LakeVertex)), 0 });
		layout.Attribs.push_back({ 0, 3, RHI::AttribType::Float, static_cast<uint32_t>(offsetof(LakeVertex, Position)), 0 });
		layout.Attribs.push_back({ 1, 3, RHI::AttribType::Float, static_cast<uint32_t>(offsetof(LakeVertex, Normal)), 0 });
		layout.Attribs.push_back({ 4, 1, RHI::AttribType::UInt, static_cast<uint32_t>(offsetof(LakeVertex, Lake)), 0 });
		layout.Attribs.push_back({ 5, 1, RHI::AttribType::Float, static_cast<uint32_t>(offsetof(LakeVertex, Depth)), 0 });
		layout.Attribs.push_back({ 6, 1, RHI::AttribType::Float, static_cast<uint32_t>(offsetof(LakeVertex, ShoreDistance)), 0 });
		m_Lakes.Layout = device.CreateVertexLayout(layout);

		// The grid's spacing, from the first triangle (the mesh lies on the terrain's samples: its edges are one spacing along x and z).
		float spacing = 0.0f;
		for (size_t t = 0; t + 2 < lakes->Indices.size() && spacing <= 0.0f; t += 3)
			for (int e = 0; e < 3; ++e)
			{
				const glm::vec3& a = lakes->Vertices[lakes->Indices[t + static_cast<size_t>(e)]].Position;
				const glm::vec3& b = lakes->Vertices[lakes->Indices[t + static_cast<size_t>((e + 1) % 3)]].Position;
				const float d = std::max(std::fabs(a.x - b.x), std::fabs(a.z - b.z));
				if (d > 1e-4f) spacing = spacing > 0.0f ? std::min(spacing, d) : d;
			}
		m_Lakes.Spacing = spacing > 0.0f ? spacing : 1.0f;
		return &m_Lakes;
	}

	void WaterRenderer::SetLook(const WaterParams& p)
	{
		const glm::vec2 dir = glm::length(p.Direction) > 1e-4f ? glm::normalize(p.Direction) : glm::vec2(1.0f, 0.0f);
		m_Shader.SetVec2("uWaveDir", dir);
		m_Shader.SetFloat("uWaveHeight", p.WaveHeight);
		m_Shader.SetFloat("uWaveLength", p.WaveLength);
		m_Shader.SetFloat("uSteep", p.Steepness);
		m_Shader.SetFloat("uChop", p.Choppiness);
		m_Shader.SetVec3("uShallow", p.ShallowColor);
		m_Shader.SetVec3("uDeep", p.DeepColor);
		m_Shader.SetFloat("uClarity", p.Clarity);
		m_Shader.SetFloat("uRoughness", p.Roughness);
		m_Shader.SetFloat("uFoam", p.Foam);
		m_Shader.SetFloat("uFoamWidth", p.FoamWidth);
		m_Shader.SetFloat("uRippleStrength", p.RippleStrength);
		m_Shader.SetFloat("uCaustics", p.Caustics);
		m_Shader.SetFloat("uWindSea", p.WindSea);
		m_Shader.SetFloat("uLace", p.Lace);
		m_Shader.SetFloat("uStrands", p.Strands);
	}

	void WaterRenderer::Render(const Scene& scene, const Framebuffer& sceneMSAA, const Framebuffer& sceneResolved, const Framebuffer& sceneDepth, RHI::TextureHandle shadowMap, const SeenBy& seen)
	{
		const LakeGpu* lakes = LakesFor(scene.Lakes);
		if (scene.Water.empty() && !lakes)
			return;

		// The water reads the depth of everything opaque to measure how deep it is.
		Framebuffer::BlitDepth(sceneMSAA, sceneDepth);
		Framebuffer::BlitColor(sceneMSAA, sceneResolved);   // what the water refracts
		RHI::CommandList& cmd = RHI::GetDevice().Commands();
		cmd.BeginPass(sceneMSAA.Pass("water"));
		cmd.BindPipeline(m_Pipeline);
		const bool ssr = scene.ScreenSpaceReflections;
		m_Shader.SetFloat("uSSR", ssr ? 1.0f : 0.0f);
		cmd.BindTexture(1, sceneDepth.DepthTexture());
		cmd.BindTexture(3, sceneResolved.ColorTexture());
		cmd.BindTexture(0, shadowMap);   // the sun's shadow on the glitter, the body and the caustics (lib/shadow)
		const bool ripples = scene.Ripples && scene.Ripples->IsValid();
		if (ripples)
		{
			m_Shader.SetVec4("uRippleRect", scene.Ripples->GetRect());
			cmd.BindTexture(2, { scene.Ripples->GetTexture() });
		}
		else
			m_Shader.SetVec4("uRippleRect", glm::vec4(0.0f));

		// Which lake surfaces the mesh stands for: a disc at a lake's centre and level (MakeLakeSurface) is that lake. Its look is the
		// one drawn (the editor tunes the surfaces' Params live); a lake with no surface keeps the look the mesh was built with.
		std::vector<const WaterParams*> looks;
		auto bodyOf = [&](const WaterSurface& water) -> int
		{
			if (!lakes || water.IsRiver() || water.HasHole()) return -1;   // (the sea's horizon is drawn round the lake mesh, not for it)
			const LakeMesh& mesh = *scene.Lakes;
			for (size_t k = 0; k < mesh.Bodies.size(); ++k)
			{
				const WaterBodyParams& body = mesh.Bodies[k];
				if (k < mesh.Ranges.size() && mesh.Ranges[k].IndexCount > 0 && std::fabs(body.Level - water.Position.y) < 1e-3f &&
					std::fabs(body.Center.x - water.Position.x) < 0.01f && std::fabs(body.Center.y - water.Position.z) < 0.01f)
					return static_cast<int>(k);
			}
			return -1;
		};
		if (lakes)
		{
			const LakeMesh& mesh = *scene.Lakes;
			looks.assign(mesh.Bodies.size(), nullptr);
			for (const WaterSurface* water : scene.Water)
				if (water)
					if (const int k = bodyOf(*water); k >= 0) looks[static_cast<size_t>(k)] = &water->Params;

			m_Shader.SetVec3("uOrigin", glm::vec3(0.0f));   // the mesh is in world space
			m_Shader.SetInt("uRiver", 0);
			m_Shader.SetInt("uLakeMesh", 1);
			m_Shader.SetFloat("uLakeSpacing", lakes->Spacing);
			m_Shader.SetFloat("uMask", 0.0f);
			m_Shader.SetVec4("uHole", glm::vec4(1.0f, 1.0f, -1.0f, -1.0f));
			cmd.BindVertexLayout(lakes->Layout);
			for (size_t k = 0; k < mesh.Bodies.size() && k < mesh.Ranges.size(); ++k)
			{
				const LakeMesh::Range& range = mesh.Ranges[k];
				if (range.IndexCount == 0) continue;
				const WaterBodyParams& body = mesh.Bodies[k];
				m_Shader.SetFloat("uOriginY", body.Level);
				m_Shader.SetVec3("uOriginXZ", glm::vec3(body.Center.x, body.Level, body.Center.y));
				m_Shader.SetFloat("uSurf", 0.0f);
				SetLook(looks[k] ? *looks[k] : body.Look);
				cmd.DrawIndexed(range.FirstIndex, range.IndexCount);
				DrawCounter::Add(range.IndexCount / 3);
			}
		}

		m_Shader.SetInt("uLakeMesh", 0);
		for (const WaterSurface* water : scene.Water)
		{
			if (!water || bodyOf(*water) >= 0)
				continue;
			m_Shader.SetVec3("uOrigin", water->Position);
			m_Shader.SetInt("uRiver", water->IsRiver() ? 1 : 0);
			m_Shader.SetFloat("uOriginY", water->Position.y);
			m_Shader.SetVec3("uOriginXZ", water->Position);
			m_Shader.SetFloat("uMask", water->Radius);
			m_Shader.SetVec4("uHole", water->Hole);
			SetLook(water->Params);
			m_Shader.SetFloat("uSurf", water->HasShore() ? water->Params.Surf : 0.0f);
			const CachedMesh& mesh = MeshFor(*water);
			if (!seen.View || mesh.Tiles.empty()) { mesh.Gpu->Draw(); continue; }
			// (how far its waves take a point of the sheet: the sum of the swell's, WaveSet, and the shore's, Surf.h)
			const float pad = 0.5f + 2.5f * water->Params.WaveHeight + 2.5f * water->Params.Surf;
			uint32_t first = 0, count = 0;   // (tiles that follow each other go in one call)
			for (const CachedMesh::Tile& tile : mesh.Tiles)
			{
				const glm::vec3 low = water->Position + glm::vec3(tile.Min.x - pad, -pad, tile.Min.y - pad), high = water->Position + glm::vec3(tile.Max.x + pad, pad, tile.Max.y + pad);
				if (!BoxInFrustum(*seen.View, low, high) || (seen.Hidden && seen.Hidden->HiddenBox(low, high))) continue;
				if (count > 0 && first + count == tile.First) { count += tile.Count; continue; }
				if (count > 0) mesh.Gpu->DrawRange(first, count);
				first = tile.First;
				count = tile.Count;
			}
			if (count > 0) mesh.Gpu->DrawRange(first, count);
		}
		cmd.BindPipeline(m_End);
	}
}
