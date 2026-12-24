#include "Mesh.h"
#include "RenderStats.h"
#include "GB/Core/Jobs.h"
#include <cstddef>
#include <algorithm>
#include <cmath>
#include <utility>

namespace GB
{
	namespace
	{
		bool s_KeepSurfaces = false;

		// One sample every so much area, more where a triangle is big: at most some thousands, at least a quarter of a square metre apart.
		std::vector<SurfaceSample> SampleSurface(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, size_t count)
		{
			std::vector<SurfaceSample> out;
			double total = 0.0;
			const auto area = [&](size_t t) { return 0.5f * glm::length(glm::cross(vertices[indices[t + 1]].Position - vertices[indices[t]].Position, vertices[indices[t + 2]].Position - vertices[indices[t]].Position)); };
			for (size_t t = 0; t + 2 < count; t += 3) total += area(t);
			if (total <= 0.0) return out;
			const float each = static_cast<float>(std::max({ 0.06, total / 3000.0 })), one = std::min(each, static_cast<float>(total));
			float owed = 0.0f;
			for (size_t t = 0; t + 2 < count; t += 3)
			{
				const Vertex &a = vertices[indices[t]], &b = vertices[indices[t + 1]], &c = vertices[indices[t + 2]];
				owed += area(t);
				const int n = static_cast<int>(owed / one + 1e-4f);
				if (n == 0) continue;
				const glm::vec3 normal = a.Normal + b.Normal + c.Normal;
				const float len = glm::length(normal);
				for (int k = 0; k < n; ++k)
				{
					float u = std::fmod(0.5f + 0.7548777f * static_cast<float>(k), 1.0f), v = std::fmod(0.5f + 0.5698403f * static_cast<float>(k), 1.0f);
					if (n == 1) u = v = 1.0f / 3.0f;
					else if (u + v > 1.0f) { u = 1.0f - u; v = 1.0f - v; }
					out.push_back({ a.Position + u * (b.Position - a.Position) + v * (c.Position - a.Position), one, len > 1e-6f ? normal / len : glm::vec3(0.0f) });
				}
				owed -= static_cast<float>(n) * one;
			}
			return out;
		}
	}

	void Mesh::KeepSurfaces(bool keep) { s_KeepSurfaces = keep; }

	Mesh::Mesh(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices,
		const std::vector<SkinVertex>* skin)
		: m_IndexCount(static_cast<uint32_t>(indices.size()))
	{
		RHI::Device& device = RHI::GetDevice();
		m_VBO = device.CreateBuffer(vertices.size() * sizeof(Vertex), vertices.data(), true);
		m_IBO = device.CreateBuffer(indices.size() * sizeof(uint32_t), indices.data(), false);

		if (skin && skin->size() == vertices.size())
			m_SkinVBO = device.CreateBuffer(skin->size() * sizeof(SkinVertex), skin->data(), false);
		else if (s_KeepSurfaces) m_Surface = SampleSurface(vertices, indices, indices.size());
		MakeLayout();
	}

	Mesh::Mesh(const RefinedMesh& refined) : Mesh(refined.Vertices, refined.Indices)
	{
		m_IndexCount = refined.FullCount;
		if (s_KeepSurfaces) m_Surface = SampleSurface(refined.Vertices, refined.Indices, refined.FullCount);
		if (!refined.Lods.View.empty()) m_Lods[WholeMesh] = refined.Lods;
	}

	void Mesh::MakeLayout()
	{
		RHI::VertexLayoutDesc layout;
		layout.Indices = m_IBO;
		layout.Bindings.push_back({ 0, m_VBO, 0, sizeof(Vertex), 0 });
		layout.Attribs.push_back({ 0, 3, RHI::AttribType::Float, offsetof(Vertex, Position), 0 });
		layout.Attribs.push_back({ 1, 3, RHI::AttribType::Float, offsetof(Vertex, Normal), 0 });
		layout.Attribs.push_back({ 2, 2, RHI::AttribType::Float, offsetof(Vertex, UV), 0 });
		layout.Attribs.push_back({ 3, 4, RHI::AttribType::Float, offsetof(Vertex, Tangent), 0 });
		if (m_SkinVBO)
		{
			layout.Bindings.push_back({ 1, m_SkinVBO, 0, sizeof(SkinVertex), 0 });
			layout.Attribs.push_back({ 4, 4, RHI::AttribType::UInt, offsetof(SkinVertex, Joints), 1 });
			layout.Attribs.push_back({ 5, 4, RHI::AttribType::Float, offsetof(SkinVertex, Weights), 1 });
		}
		m_VAO = RHI::GetDevice().CreateVertexLayout(layout);
	}

	void Mesh::AddTileLods(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, const std::vector<std::pair<uint32_t, uint32_t>>& tiles)
	{
		std::vector<std::vector<uint32_t>> added(tiles.size());
		std::vector<MeshLods> lods(tiles.size());
		const uint32_t base = static_cast<uint32_t>(indices.size());
		Jobs::ForEach(tiles.size(), [&](size_t t) { lods[t] = TileLods(vertices, indices, tiles[t].first, tiles[t].second, base, added[t]); });
		std::vector<uint32_t> all = indices;
		for (size_t t = 0; t < tiles.size(); ++t)
		{
			const uint32_t shift = static_cast<uint32_t>(all.size()) - base;
			for (std::vector<MeshLod>* levels : { &lods[t].View, &lods[t].Shadow })
				for (MeshLod& l : *levels) if (l.First >= base) l.First += shift;   // (the full one stays where it was)
			all.insert(all.end(), added[t].begin(), added[t].end());
			m_Lods[tiles[t].first] = std::move(lods[t]);
		}
		RHI::Device& device = RHI::GetDevice();
		device.DestroyVertexLayout(std::exchange(m_VAO, {}));
		device.DestroyBuffer(std::exchange(m_IBO, {}));
		m_IBO = device.CreateBuffer(all.size() * sizeof(uint32_t), all.data(), false);
		MakeLayout();
	}

	void Mesh::UpdateVertices(uint32_t first, const Vertex* vertices, uint32_t count)
	{
		if (count == 0) return;
		RHI::GetDevice().UpdateBuffer(m_VBO, static_cast<size_t>(first) * sizeof(Vertex), static_cast<size_t>(count) * sizeof(Vertex), vertices);
	}

	void Mesh::Release()
	{
		RHI::Device& device = RHI::GetDevice();
		device.DestroyVertexLayout(std::exchange(m_VAO, {}));
		device.DestroyBuffer(std::exchange(m_VBO, {}));
		device.DestroyBuffer(std::exchange(m_IBO, {}));
		device.DestroyBuffer(std::exchange(m_SkinVBO, {}));
	}

	Mesh::~Mesh() { Release(); }

	Mesh::Mesh(Mesh&& other) noexcept
		: m_VAO(std::exchange(other.m_VAO, {})), m_VBO(std::exchange(other.m_VBO, {})),
		  m_IBO(std::exchange(other.m_IBO, {})), m_SkinVBO(std::exchange(other.m_SkinVBO, {})),
		  m_IndexCount(std::exchange(other.m_IndexCount, 0)), m_Lods(std::move(other.m_Lods)), m_Surface(std::move(other.m_Surface))
	{
	}

	Mesh& Mesh::operator=(Mesh&& other) noexcept
	{
		if (this != &other)
		{
			Release();
			m_SkinVBO = std::exchange(other.m_SkinVBO, {});
			m_VAO = std::exchange(other.m_VAO, {});
			m_VBO = std::exchange(other.m_VBO, {});
			m_IBO = std::exchange(other.m_IBO, {});
			m_IndexCount = std::exchange(other.m_IndexCount, 0);
			m_Lods = std::move(other.m_Lods);
			m_Surface = std::move(other.m_Surface);
		}
		return *this;
	}

	void Mesh::Draw() const
	{
		RHI::CommandList& cmd = RHI::GetDevice().Commands();
		cmd.BindVertexLayout(m_VAO);
		cmd.DrawIndexed(0, m_IndexCount);
		DrawCounter::Add(m_IndexCount / 3);
	}

	void Mesh::DrawRange(uint32_t firstIndex, uint32_t indexCount) const
	{
		RHI::CommandList& cmd = RHI::GetDevice().Commands();
		cmd.BindVertexLayout(m_VAO);
		cmd.DrawIndexed(firstIndex, indexCount);
		DrawCounter::Add(indexCount / 3);
	}

	void Mesh::DrawInstanced(uint32_t count) const
	{
		RHI::CommandList& cmd = RHI::GetDevice().Commands();
		cmd.BindVertexLayout(m_VAO);
		cmd.DrawIndexedInstanced(m_IndexCount, count);
		DrawCounter::Add(static_cast<uint64_t>(m_IndexCount / 3) * count);
	}

	void Mesh::DrawRangeInstanced(uint32_t firstIndex, uint32_t indexCount, uint32_t count) const
	{
		RHI::CommandList& cmd = RHI::GetDevice().Commands();
		cmd.BindVertexLayout(m_VAO);
		cmd.DrawIndexedInstanced(RHI::IndexedDraw{ indexCount, count, firstIndex, 0, 0 });
		DrawCounter::Add(static_cast<uint64_t>(indexCount / 3) * count);
	}

	Mesh Mesh::CreateSphere(float radius, uint32_t segments, uint32_t rings)
	{
		constexpr float pi = 3.14159265358979f;
		std::vector<Vertex> vertices;
		std::vector<uint32_t> indices;

		for (uint32_t y = 0; y <= rings; ++y)
		{
			const float v = static_cast<float>(y) / static_cast<float>(rings);
			const float phi = v * pi;
			for (uint32_t x = 0; x <= segments; ++x)
			{
				const float u = static_cast<float>(x) / static_cast<float>(segments);
				const float theta = u * 2.0f * pi;
				const glm::vec3 n(std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta));
				const glm::vec4 t(-std::sin(theta), 0.0f, std::cos(theta), 1.0f);
				vertices.push_back({ n * radius, n, { u, 1.0f - v }, t });
			}
		}
		const uint32_t stride = segments + 1;
		for (uint32_t y = 0; y < rings; ++y)
		{
			for (uint32_t x = 0; x < segments; ++x)
			{
				const uint32_t i0 = y * stride + x, i1 = i0 + 1, i2 = i0 + stride, i3 = i2 + 1;
				indices.insert(indices.end(), { i0, i1, i2, i1, i3, i2 });
			}
		}
		return Mesh(vertices, indices);
	}

	Mesh Mesh::CreatePlane(float size, float uvScale)
	{
		const float h = size * 0.5f;
		const glm::vec3 n(0, 1, 0);
		std::vector<Vertex> vertices = {
			{ { -h, 0,  h }, n, { 0, 0 }, { 1, 0, 0, 1 } },
			{ {  h, 0,  h }, n, { uvScale, 0 }, { 1, 0, 0, 1 } },
			{ {  h, 0, -h }, n, { uvScale, uvScale }, { 1, 0, 0, 1 } },
			{ { -h, 0, -h }, n, { 0, uvScale }, { 1, 0, 0, 1 } },
		};
		return Mesh(vertices, { 0, 1, 2, 0, 2, 3 });
	}

	Mesh Mesh::CreateGrid(float size, uint32_t subdivisions, const std::vector<glm::vec4>* tangents, uint32_t tile)
	{
		subdivisions = std::max(subdivisions, 1u);
		const uint32_t stride = subdivisions + 1;
		std::vector<Vertex> vertices;
		std::vector<uint32_t> indices;
		vertices.reserve(static_cast<size_t>(stride) * stride);
		indices.reserve(static_cast<size_t>(subdivisions) * subdivisions * 6);

		// Same orientation as CreatePlane: u grows along +X, v grows along -Z.
		for (uint32_t j = 0; j <= subdivisions; ++j)
		{
			const float v = static_cast<float>(j) / static_cast<float>(subdivisions);
			for (uint32_t i = 0; i <= subdivisions; ++i)
			{
				const float u = static_cast<float>(i) / static_cast<float>(subdivisions);
				vertices.push_back({ { (u - 0.5f) * size, 0.0f, (0.5f - v) * size }, { 0, 1, 0 }, { u, v }, tangents ? (*tangents)[vertices.size()] : glm::vec4(1, 0, 0, 1) });
			}
		}
		if (tile == 0) tile = subdivisions;
		for (uint32_t tj = 0; tj < subdivisions; tj += tile)
			for (uint32_t ti = 0; ti < subdivisions; ti += tile)
				for (uint32_t j = tj; j < std::min(tj + tile, subdivisions); ++j)
					for (uint32_t i = ti; i < std::min(ti + tile, subdivisions); ++i)
					{
						const uint32_t i0 = j * stride + i, i1 = i0 + 1, i2 = i0 + stride, i3 = i2 + 1;
						indices.insert(indices.end(), { i0, i1, i3, i0, i3, i2 });
					}
		return Mesh(vertices, indices);
	}

	Mesh Mesh::CreateCube(float size)
	{
		const float h = size * 0.5f;
		struct Face { glm::vec3 N, U, V; };
		const Face faces[6] = {
			{ {  1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 } },
			{ { -1, 0, 0 }, { 0, 0,  1 }, { 0, 1, 0 } },
			{ { 0,  1, 0 }, { 1, 0, 0 }, { 0, 0, -1 } },
			{ { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0,  1 } },
			{ { 0, 0,  1 }, { 1, 0, 0 }, { 0, 1, 0 } },
			{ { 0, 0, -1 }, { -1, 0, 0 }, { 0, 1, 0 } },
		};
		std::vector<Vertex> vertices;
		std::vector<uint32_t> indices;
		for (const Face& f : faces)
		{
			const uint32_t base = static_cast<uint32_t>(vertices.size());
			vertices.push_back({ (f.N - f.U - f.V) * h, f.N, { 0, 0 }, glm::vec4(f.U, 1.0f) });
			vertices.push_back({ (f.N + f.U - f.V) * h, f.N, { 1, 0 }, glm::vec4(f.U, 1.0f) });
			vertices.push_back({ (f.N + f.U + f.V) * h, f.N, { 1, 1 }, glm::vec4(f.U, 1.0f) });
			vertices.push_back({ (f.N - f.U + f.V) * h, f.N, { 0, 1 }, glm::vec4(f.U, 1.0f) });
			indices.insert(indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
		}
		return Mesh(vertices, indices);
	}
}
