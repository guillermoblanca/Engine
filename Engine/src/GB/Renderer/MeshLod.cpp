#include "MeshLod.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstddef>
#include <meshoptimizer.h>

namespace GB
{
	namespace
	{
		constexpr size_t kFewest = 60 * 3;       // a mesh this light is not made lighter
		constexpr size_t kMostLevels = 7;
		constexpr float kWorth = 0.8f;           // a version is kept when it has at most this part of the one before

		const float* Positions(const std::vector<Vertex>& v) { return &v[0].Position.x; }

		float ToTriangle(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c)
		{
			// (Ericson, Real-Time Collision Detection, 5.1.5: the closest point of a triangle)
			const glm::vec3 ab = b - a, ac = c - a, ap = p - a;
			const float d1 = glm::dot(ab, ap), d2 = glm::dot(ac, ap);
			if (d1 <= 0.0f && d2 <= 0.0f) return glm::length(ap);
			const glm::vec3 bp = p - b;
			const float d3 = glm::dot(ab, bp), d4 = glm::dot(ac, bp);
			if (d3 >= 0.0f && d4 <= d3) return glm::length(bp);
			const float vc = d1 * d4 - d3 * d2;
			if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f && d1 > d3) return glm::length(ap - ab * (d1 / (d1 - d3)));
			const glm::vec3 cp = p - c;
			const float d5 = glm::dot(ab, cp), d6 = glm::dot(ac, cp);
			if (d6 >= 0.0f && d5 <= d6) return glm::length(cp);
			const float vb = d5 * d2 - d1 * d6;
			if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f && d2 > d6) return glm::length(ap - ac * (d2 / (d2 - d6)));
			const float va = d3 * d6 - d5 * d4;
			if (va <= 0.0f && d4 >= d3 && d5 >= d6 && (d4 - d3) + (d5 - d6) > 0.0f) return glm::length(bp - (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6))));
			const float sum = va + vb + vc;
			if (!(sum > 0.0f)) return std::min({ glm::length(ap), glm::length(bp), glm::length(cp) });   // (no area: a corner is never nearer than the truth)
			return glm::length(ap - ab * (vb / sum) - ac * (vc / sum));
		}

		// The triangles of a version in a grid of cells, to ask how far a point is from it.
		class Surface
		{
		public:
			Surface(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, size_t count) : m_V(vertices), m_I(indices)
			{
				glm::vec3 low(1e30f), high(-1e30f);
				for (size_t i = 0; i < count; ++i) { low = glm::min(low, P(i)); high = glm::max(high, P(i)); }
				const glm::vec3 size = high - low;
				m_Low = low;
				m_Cell = std::max(std::max({ size.x, size.y, size.z }) / std::clamp(1.5f * std::cbrt(static_cast<float>(count / 3)), 1.0f, 40.0f), 1e-5f);
				for (int a = 0; a < 3; ++a) m_N[a] = static_cast<int>(size[a] / m_Cell) + 1;
				m_Start.assign(static_cast<size_t>(m_N[0]) * static_cast<size_t>(m_N[1]) * static_cast<size_t>(m_N[2]) + 1, 0);
				for (const bool fill : { false, true })   // (counted, then written)
				{
					for (size_t t = 0; t < count; t += 3)
					{
						const glm::ivec3 from = CellOf(glm::min(P(t), glm::min(P(t + 1), P(t + 2)))), to = CellOf(glm::max(P(t), glm::max(P(t + 1), P(t + 2))));
						for (int z = from.z; z <= to.z; ++z)
							for (int y = from.y; y <= to.y; ++y)
								for (int x = from.x; x <= to.x; ++x)
									if (uint32_t& at = m_Start[At(x, y, z)]; fill) m_Of[--at] = static_cast<uint32_t>(t);
									else ++at;
					}
					if (fill) break;
					uint32_t sum = 0;
					for (uint32_t& s : m_Start) { sum += s; s = sum; }
					m_Of.resize(sum);
				}
			}

			// At most `cap`, the farthest that matters; a triangle nearer than `enough` ends the search.
			float Distance(const glm::vec3& p, float cap, float enough) const
			{
				const glm::ivec3 at = CellOf(p);
				const glm::vec3 inside = p - (m_Low + glm::vec3(at) * m_Cell), rest = glm::min(inside, m_Cell - inside);
				const float wall = std::max(std::min({ rest.x, rest.y, rest.z }), 0.0f);   // to its cell's nearest side
				float best = cap;
				for (int ring = 0; ring <= std::max({ m_N[0], m_N[1], m_N[2] }); ++ring)
				{
					if (ring > 0 && static_cast<float>(ring - 1) * m_Cell + wall >= best) break;   // (what is in this ring is farther)
					for (int z = std::max(at.z - ring, 0); z <= std::min(at.z + ring, m_N[2] - 1); ++z)
						for (int y = std::max(at.y - ring, 0); y <= std::min(at.y + ring, m_N[1] - 1); ++y)
						{
							const bool shell = std::abs(z - at.z) == ring || std::abs(y - at.y) == ring;
							for (int x = at.x - ring; x <= at.x + ring; x += shell || ring == 0 ? 1 : 2 * ring)
							{
								if (x < 0 || x >= m_N[0]) continue;
								const size_t c = At(x, y, z);
								for (uint32_t i = m_Start[c]; i < m_Start[c + 1]; ++i)
								{
									best = std::min(best, ToTriangle(p, P(m_Of[i]), P(m_Of[i] + 1), P(m_Of[i] + 2)));
									if (best <= enough) return best;
								}
							}
						}
				}
				return best;
			}

		private:
			const glm::vec3& P(size_t i) const { return m_V[m_I[i]].Position; }
			size_t At(int x, int y, int z) const { return (static_cast<size_t>(z) * static_cast<size_t>(m_N[1]) + static_cast<size_t>(y)) * static_cast<size_t>(m_N[0]) + static_cast<size_t>(x); }
			glm::ivec3 CellOf(const glm::vec3& p) const { return glm::clamp(glm::ivec3(glm::clamp((p - m_Low) / m_Cell, 0.0f, 1e6f)), glm::ivec3(0), glm::ivec3(m_N[0] - 1, m_N[1] - 1, m_N[2] - 1)); }
			const std::vector<Vertex>& m_V;
			const std::vector<uint32_t>& m_I;
			glm::vec3 m_Low{ 0.0f };
			float m_Cell = 1.0f;
			int m_N[3] = { 1, 1, 1 };
			std::vector<uint32_t> m_Start, m_Of;
		};

		// The farthest the full mesh is from a version of it (at least `least`, at most `cap`): by its triangles' corners and middles, all of them or some thousands evenly.
		float Farthest(const std::vector<Vertex>& vertices, const uint32_t* full, size_t fullCount, const std::vector<uint32_t>& version, size_t count, float least, float cap)
		{
			const Surface surface(vertices, version, count);
			const size_t every = std::max<size_t>(fullCount / 3 / 4000, 1);
			float most = least;
			for (size_t t = 0; t + 2 < fullCount && most < cap; t += 3 * every)
			{
				const glm::vec3 &a = vertices[full[t]].Position, &b = vertices[full[t + 1]].Position, &c = vertices[full[t + 2]].Position;
				for (const glm::vec3& p : { a, b, c, (a + b + c) / 3.0f }) most = std::max(most, surface.Distance(p, cap, most));
			}
			return most;
		}

		void BoxOf(const std::vector<Vertex>& vertices, MeshLods& lods)
		{
			lods.Low = lods.High = vertices[0].Position;
			for (const Vertex& v : vertices) { lods.Low = glm::min(lods.Low, v.Position); lods.High = glm::max(lods.High, v.Position); }
		}

		// Versions of indices[first, first + count), each from the one before, their errors added up.
		void Chain(const std::vector<Vertex>& vertices, const uint32_t* full, uint32_t first, uint32_t count, unsigned options, bool shape, uint32_t base, std::vector<uint32_t>& out, std::vector<MeshLod>& levels)
		{
			levels.assign(1, { first, count, 0.0f });
			std::vector<uint32_t> from(full, full + count), to(count);
			if (shape)
			{
				// (what differs only by its normal or texture is one vertex for a depth map: fewer to transform, and a version of its own to draw)
				meshopt_generateShadowIndexBuffer(from.data(), full, count, Positions(vertices), vertices.size(), sizeof(glm::vec3), sizeof(Vertex));
				meshopt_optimizeVertexCache(from.data(), from.data(), count, vertices.size());
				levels[0].First = base + static_cast<uint32_t>(out.size());
				out.insert(out.end(), from.begin(), from.end());
			}
			if (count <= kFewest) return;
			const float scale = meshopt_simplifyScale(Positions(vertices), vertices.size(), sizeof(Vertex));
			if (!(scale > 0.0f)) return;
			// a normal turned by one counts as the whole mesh's size (the folds of a cloth, lit); a texture coordinate, which is in metres in most of the pictures, as one metre of it
			const float weights[5] = { 1.0f, 1.0f, 1.0f, 1.0f / scale, 1.0f / scale };
			float error = 0.0f;
			while (levels.size() < kMostLevels && from.size() > kFewest)
			{
				const size_t target = from.size() / 6 * 3;
				float added = 0.0f;
				const size_t n = shape
					? meshopt_simplify(to.data(), from.data(), from.size(), Positions(vertices), vertices.size(), sizeof(Vertex), target, 0.2f, options, &added)
					: meshopt_simplifyWithAttributes(to.data(), from.data(), from.size(), Positions(vertices), vertices.size(), sizeof(Vertex), &vertices[0].Normal.x, sizeof(Vertex), weights, 5, nullptr, target, 0.2f, options, &added);
				if (n == 0 || static_cast<float>(n) > kWorth * static_cast<float>(from.size())) break;
				// What the simplifier says is not enough: a sheet with two faces, back to back, has no edge for it, and it eats metres of a wall at no
				// cost. So each version is measured against the full mesh, and one that goes too far ends the chain.
				const float cap = 0.05f * scale, far = Farthest(vertices, full, count, to, n, error + added * scale, cap);
				if (far >= cap) break;
				error = far;
				from.assign(to.begin(), to.begin() + static_cast<std::ptrdiff_t>(n));
				meshopt_optimizeVertexCache(to.data(), from.data(), n, vertices.size());
				levels.push_back({ base + static_cast<uint32_t>(out.size()), static_cast<uint32_t>(n), error });
				out.insert(out.end(), to.begin(), to.begin() + static_cast<std::ptrdiff_t>(n));
			}
		}
	}

	RefinedMesh RefineMesh(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices)
	{
		static_assert(offsetof(Vertex, UV) == offsetof(Vertex, Normal) + sizeof(glm::vec3) && offsetof(Vertex, Position) == 0);   // (the five attributes, in a row)
		RefinedMesh made;
		made.FullCount = static_cast<uint32_t>(indices.size());
		if (vertices.empty() || indices.empty()) return made;
		std::vector<uint32_t> remap(vertices.size());
		const size_t unique = meshopt_generateVertexRemap(remap.data(), indices.data(), indices.size(), vertices.data(), vertices.size(), sizeof(Vertex));
		made.Vertices.resize(unique);
		made.Indices.resize(indices.size());
		meshopt_remapVertexBuffer(made.Vertices.data(), vertices.data(), vertices.size(), sizeof(Vertex), remap.data());
		meshopt_remapIndexBuffer(made.Indices.data(), indices.data(), indices.size(), remap.data());
		meshopt_optimizeVertexCache(made.Indices.data(), made.Indices.data(), made.Indices.size(), unique);
		std::vector<uint32_t> ordered(made.Indices.size());
		meshopt_optimizeOverdraw(ordered.data(), made.Indices.data(), made.Indices.size(), Positions(made.Vertices), unique, sizeof(Vertex), 1.05f);
		made.Indices = std::move(ordered);
		std::vector<Vertex> read(unique);
		read.resize(meshopt_optimizeVertexFetch(read.data(), made.Indices.data(), made.Indices.size(), made.Vertices.data(), unique, sizeof(Vertex)));
		made.Vertices = std::move(read);
		const std::vector<uint32_t> full = made.Indices;
		std::vector<uint32_t> added;
		Chain(made.Vertices, full.data(), 0, made.FullCount, meshopt_SimplifyPrune, false, made.FullCount, added, made.Lods.View);
		Chain(made.Vertices, full.data(), 0, made.FullCount, meshopt_SimplifyPrune, true, made.FullCount, added, made.Lods.Shadow);
		BoxOf(made.Vertices, made.Lods);
		made.Indices.insert(made.Indices.end(), added.begin(), added.end());
		return made;
	}

	MeshLods TileLods(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, uint32_t first, uint32_t count, uint32_t base, std::vector<uint32_t>& added)
	{
		// (the tile's own vertices only: the simplifier's cost and its scale are then the tile's)
		std::vector<uint32_t> of(count), back;
		std::vector<Vertex> own;
		{
			std::vector<uint32_t> sorted(indices.begin() + first, indices.begin() + first + count);
			std::sort(sorted.begin(), sorted.end());
			sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
			for (const uint32_t v : sorted) own.push_back(vertices[v]);
			for (uint32_t i = 0; i < count; ++i) of[i] = static_cast<uint32_t>(std::lower_bound(sorted.begin(), sorted.end(), indices[first + i]) - sorted.begin());
			back = std::move(sorted);
		}
		MeshLods lods;
		const size_t from = added.size();
		Chain(own, of.data(), first, count, meshopt_SimplifyLockBorder, false, base, added, lods.View);
		Chain(own, of.data(), first, count, meshopt_SimplifyLockBorder, true, base, added, lods.Shadow);
		BoxOf(own, lods);
		for (size_t i = from; i < added.size(); ++i) added[i] = back[added[i]];
		return lods;
	}

	RefinedMesh ShadowLods(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices)
	{
		RefinedMesh out;
		out.Vertices = vertices;
		out.FullCount = static_cast<uint32_t>(indices.size());
		if (vertices.empty() || indices.empty()) return out;
		std::vector<uint32_t> added;
		Chain(vertices, indices.data(), 0, out.FullCount, meshopt_SimplifyPrune, true, out.FullCount, added, out.Lods.Shadow);
		out.Lods.View = { { 0, out.FullCount, 0.0f } };
		BoxOf(vertices, out.Lods);
		out.Indices = indices;
		out.Indices.insert(out.Indices.end(), added.begin(), added.end());
		return out;
	}
}
