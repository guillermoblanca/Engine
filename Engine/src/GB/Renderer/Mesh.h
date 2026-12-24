#pragma once
#include "GB/Renderer/MeshLod.h"
#include "GB/Renderer/RHI/RHI.h"
#include "GB/Scene/SkinVertex.h"
#include "GB/Scene/Vertex.h"
#include <cstdint>
#include <glm/glm.hpp>
#include <unordered_map>
#include <utility>
#include <vector>

namespace GB
{
	// A piece of a mesh's surface: a point of it, the way it faces and the area it stands for (m2, both sides of a sheet counted once).
	struct SurfaceSample { glm::vec3 Position{ 0.0f }; float Area = 0.0f; glm::vec3 Normal{ 0.0f }; };

	// Immutable indexed triangle mesh stored on the GPU.
	class Mesh
	{
	public:
		// `skin` (optional) must have one entry per vertex.
		Mesh(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices,
			const std::vector<SkinVertex>* skin = nullptr);
		// The same triangles in a better order, with their lighter versions (MeshLod.h).
		explicit Mesh(const RefinedMesh& refined);
		~Mesh();
		Mesh(const Mesh&) = delete;
		Mesh& operator=(const Mesh&) = delete;
		Mesh(Mesh&& other) noexcept;
		Mesh& operator=(Mesh&& other) noexcept;

		void Draw() const;
		void DrawInstanced(uint32_t count) const;   // `count` copies in one call (gl_InstanceID tells them apart)
		void DrawRange(uint32_t firstIndex, uint32_t indexCount) const;   // part of the triangles (a terrain's tile)
		void DrawRangeInstanced(uint32_t firstIndex, uint32_t indexCount, uint32_t count) const;
		// Overwrites `count` vertices starting at `first` (e.g. terrain that erodes). The mesh keeps its topology.
		void UpdateVertices(uint32_t first, const Vertex* vertices, uint32_t count);
		uint32_t GetIndexCount() const { return m_IndexCount; }   // of the full mesh (its lighter versions come after)
		// The versions of the whole mesh, or of the tile that starts at `first`; null when it has none.
		static constexpr uint32_t WholeMesh = 0xFFFFFFFFu;
		const MeshLods* Lods(uint32_t first = WholeMesh) const
		{
			if (m_Lods.empty()) return nullptr;
			const auto found = m_Lods.find(first);
			return found != m_Lods.end() ? &found->second : nullptr;
		}
		// Makes the versions of the tiles of a mesh (first index, count) that was made of these vertices and indices. The vertices can still be
		// overwritten after (UpdateVertices): the versions use the same ones.
		void AddTileLods(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, const std::vector<std::pair<uint32_t, uint32_t>>& tiles);
		// Samples of the surface, for the light worked out on the CPU (LightField.h). Only of the meshes made since KeepSurfaces(true) (off by
		// default, for the whole process); empty for the others and for skinned ones.
		static void KeepSurfaces(bool keep);
		const std::vector<SurfaceSample>& Surface() const { return m_Surface; }
		bool HasSkin() const { return static_cast<bool>(m_SkinVBO); }

		// Procedural primitives (counter-clockwise, outward normals).
		static Mesh CreateSphere(float radius = 0.5f, uint32_t segments = 64, uint32_t rings = 32);
		static Mesh CreatePlane(float size = 1.0f, float uvScale = 1.0f);
		// Plane in XZ (normal +Y) with (subdivisions+1)^2 vertices, UV 0..1; for displacement mapping.
		// `tile` > 0: its cells go in square tiles of that many a side, one after another, rows from +z to -z: the renderer draws the ones in view.
		static Mesh CreateGrid(float size, uint32_t subdivisions, const std::vector<glm::vec4>* tangents = nullptr, uint32_t tile = 0);
		static Mesh CreateCube(float size = 1.0f);

	private:
		void Release();
		void MakeLayout();
		RHI::VertexLayoutHandle m_VAO;
		RHI::BufferHandle m_VBO, m_IBO, m_SkinVBO;
		uint32_t m_IndexCount = 0;
		std::unordered_map<uint32_t, MeshLods> m_Lods;   // by first index (WholeMesh: all of it)
		std::vector<SurfaceSample> m_Surface;
	};
}
