#pragma once
#include "MineShape.h"
#include <algorithm>
#include <array>
#include <cmath>

// What the mine's files share (MineShape.cpp, MineFloor.cpp): its noise, its random numbers, boxes, timbers and balls.
namespace GB::Incremental
{
	namespace MineParts
	{
		constexpr float kPi = 3.14159265f;
		constexpr float kCell = 0.25f;   // the wall grid's
		inline float Smooth(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
		inline float SmoothMin(float a, float b, float k)
		{
			const float h = std::clamp(0.5f + 0.5f * (b - a) / k, 0.0f, 1.0f);
			return b + (a - b) * h - k * h * (1.0f - h);
		}
		inline float Hash(int x, int y, int z, uint32_t seed)
		{
			uint32_t h = seed ^ (static_cast<uint32_t>(x) * 0x8DA6B343u) ^ (static_cast<uint32_t>(y) * 0xD8163841u) ^ (static_cast<uint32_t>(z) * 0xCB1AB31Fu);
			h ^= h >> 13; h *= 0x5BD1E995u; h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12;
			return static_cast<float>(h >> 8) * (1.0f / 8388608.0f) - 1.0f;
		}
		// Smooth value noise, -1..1
		inline float Noise(const glm::vec3& p, uint32_t seed)
		{
			const glm::vec3 f = glm::floor(p), t = p - f, u = t * t * (3.0f - 2.0f * t);
			const int x = static_cast<int>(f.x), y = static_cast<int>(f.y), z = static_cast<int>(f.z);
			const auto row = [&](int j, int k) { return glm::mix(Hash(x, y + j, z + k, seed), Hash(x + 1, y + j, z + k, seed), u.x); };
			return glm::mix(glm::mix(row(0, 0), row(1, 0), u.y), glm::mix(row(0, 1), row(1, 1), u.y), u.z);
		}
		// Blocks of broken rock: 0 at a joint, up to 1 at the middle of a block
		inline float Blocks(const glm::vec3& p, uint32_t seed)
		{
			const glm::vec3 f = glm::floor(p);
			float a = 9.0f, b = 9.0f;
			for (int k = -1; k <= 1; ++k) for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i)
			{
				const int x = static_cast<int>(f.x) + i, y = static_cast<int>(f.y) + j, z = static_cast<int>(f.z) + k;
				const glm::vec3 c = glm::vec3(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)) + 0.5f +
					0.42f * glm::vec3(Hash(x, y, z, seed), Hash(x, y, z, seed + 11u), Hash(x, y, z, seed + 23u));
				const float d = glm::length(p - c);
				if (d < a) { b = a; a = d; } else b = std::min(b, d);
			}
			return std::min((b - a) * 1.6f, 1.0f);
		}
		struct Rng
		{
			uint32_t S;
			float U() { S = S * 1664525u + 1013904223u; uint32_t h = S; h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 13; return static_cast<float>(h >> 8) * (1.0f / 16777216.0f); }
			float In(float a, float b) { return a + (b - a) * U(); }
			float N() { return (U() + U() + U() + U() - 2.0f) * 0.9f; }   // about a normal's
			glm::vec3 Dir() { for (;;) { const glm::vec3 v(In(-1, 1), In(-1, 1), In(-1, 1)); const float l = glm::length(v); if (l > 0.1f && l < 1.0f) return v / l; } }
		};
		inline float SegmentDistance(glm::vec2 p, glm::vec2 a, glm::vec2 b, float& t)
		{
			const glm::vec2 d = b - a;
			t = std::clamp(glm::dot(p - a, d) / std::max(glm::dot(d, d), 1e-6f), 0.0f, 1.0f);
			return glm::length(p - a - d * t);
		}

		// A box centred on the origin, each face mapped in metres (CPU, of its own: the shapes of GB/Visual are a layer above this library)
		inline MeshData Box(const glm::vec3& size)
		{
			MeshData m;
			const glm::vec3 h = size * 0.5f;
			for (int axis = 0; axis < 3; ++axis)
				for (const float s : { -1.0f, 1.0f })
				{
					glm::vec3 n(0.0f), u(0.0f), v(0.0f);
					n[axis] = s;
					u[(axis + 1) % 3] = 1.0f;
					v[(axis + 2) % 3] = s;   // (u x v = n)
					const uint32_t base = static_cast<uint32_t>(m.Vertices.size());
					for (const glm::vec2& c : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) })
					{
						const glm::vec3 p = (n + u * c.x + v * c.y) * h;
						const glm::vec2 uv = axis == 0 ? glm::vec2(p.z, p.y) : axis == 1 ? glm::vec2(p.x, p.z) : glm::vec2(p.x, p.y);
						m.Vertices.push_back({ p, n, uv, glm::vec4(1, 0, 0, 1) });
					}
					for (const uint32_t i : { 0u, 1u, 2u, 0u, 2u, 3u }) m.Indices.push_back(base + i);
				}
			return m;
		}
		// A ball's directions and triangles: an octahedron cut twice in four
		inline const MeshData& Ball()
		{
			static const MeshData ball = []
			{
				std::vector<std::array<glm::vec3, 3>> t;
				for (const float x : { -1.0f, 1.0f }) for (const float y : { -1.0f, 1.0f }) for (const float z : { -1.0f, 1.0f })
				{
					const glm::vec3 a(x, 0, 0), b(0, y, 0), c(0, 0, z);
					if (x * y * z > 0.0f) t.push_back({ a, b, c }); else t.push_back({ a, c, b });
				}
				for (int k = 0; k < 2; ++k)
				{
					std::vector<std::array<glm::vec3, 3>> next;
					for (const auto& q : t)
					{
						const glm::vec3 ab = glm::normalize(q[0] + q[1]), bc = glm::normalize(q[1] + q[2]), ca = glm::normalize(q[2] + q[0]);
						next.push_back({ q[0], ab, ca }); next.push_back({ ab, q[1], bc }); next.push_back({ ca, bc, q[2] }); next.push_back({ ab, bc, ca });
					}
					t = next;
				}
				MeshData m;
				for (const auto& q : t) for (const glm::vec3& p : q) { m.Indices.push_back(static_cast<uint32_t>(m.Vertices.size())); m.Vertices.push_back({ p, p, glm::vec2(0.0f), glm::vec4(1, 0, 0, 1) }); }
				return m;
			}();
			return ball;
		}

		using Part = MineShape::Part;
		// (a deque: the references it gave stay good while it grows)
		inline MeshData& Of(std::deque<Part>& out, const std::string& material, int vein = -1, int barrier = -1, int until = -1)
		{
			for (Part& p : out) if (p.Material == material && p.Vein == vein && p.Barrier == barrier && p.Until == until) return p.Mesh;
		out.push_back({ material, {}, vein, barrier, true, until, {}, {} });
			return out.back().Mesh;
		}
		// A box from a to b (its long axis), `wide` along `side` and `high` across; the UVs run along it.
		inline void Beam(MeshData& m, const glm::vec3& a, const glm::vec3& b, float wide, float high, const glm::vec3& side, Rng& rng)
		{
			const float l = glm::length(b - a);
			if (l < 1e-3f) return;
			const glm::vec3 d = (b - a) / l, s = glm::normalize(side - d * glm::dot(side, d)), u = glm::cross(s, d);
			MeshData box = Box({ wide, l, high });
			const glm::vec2 shift(rng.U(), rng.U());
			for (Vertex& v : box.Vertices) v.UV = (std::abs(v.Normal.y) < 0.5f ? glm::vec2(v.UV.y, v.UV.x) : v.UV) + shift;   // the grain along the beam
			box.ComputeTangents();
			m.Append(box, glm::mat4(glm::vec4(s, 0), glm::vec4(d, 0), glm::vec4(u, 0), glm::vec4((a + b) * 0.5f, 1)));
		}
		// A hewn timber: three boxes let into one another, a little out of true, so its corners are worn.
		inline void Timber(MeshData& m, const glm::vec3& a, const glm::vec3& b, float wide, float high, const glm::vec3& side, Rng& rng)
		{
			const std::array<glm::vec2, 3> cut{ glm::vec2(1.0f, 0.74f), glm::vec2(0.74f, 1.0f), glm::vec2(0.9f, 0.9f) };
			for (const glm::vec2& c : cut)
				Beam(m, a + glm::vec3(rng.In(-0.012f, 0.012f), 0, rng.In(-0.012f, 0.012f)), b + glm::vec3(rng.In(-0.012f, 0.012f), 0, rng.In(-0.012f, 0.012f)), wide * c.x, high * c.y, side, rng);
		}
	}
}
