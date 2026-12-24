#include "MineParts.h"
#include "GB/Core/Jobs.h"

// The lanterns' shadows, worked out once with the meshes: the renderer's point lights go through the rock. For each place the share of the
// light it would get that does reach it (past the rock, the timbers and the posts), kept in the tangents' w (Material::BakedLight). What is
// worked out once is which lights each place sees; the shares follow from it in a moment when one more is lit (Relight).
namespace GB::Incremental
{
	using namespace MineParts;
	namespace { constexpr float kFine = 0.11f; }   // the floor's grid (m)

	float MineShape::Field::At(const glm::vec3& p) const
	{
		const glm::vec3 q = glm::clamp((p - Lo) / Cell, glm::vec3(0.0f), glm::vec3(N) - 1.001f), f = glm::floor(q), t = q - f;
		const size_t row = static_cast<size_t>(N.x), layer = row * static_cast<size_t>(N.y);
		const size_t i = static_cast<size_t>(f.z) * layer + static_cast<size_t>(f.y) * row + static_cast<size_t>(f.x);
		const auto line = [&](size_t k) { return V[k] + (V[k + 1] - V[k]) * t.x; };
		return glm::mix(glm::mix(line(i), line(i + row), t.y), glm::mix(line(i + layer), line(i + layer + row), t.y), t.z);
	}

	void MineShape::PlaceLights()
	{
		const MineDef& d = *m_Def;
		m_Lights.clear();
		for (size_t i = 0; i < m_Lamps.size(); ++i)
		{
			// (a little into the hall: against its post it would burn the wood white)
			const glm::vec3& l = m_Lamps[i];
			const glm::vec3 in = Inward({ l.x, l.z, l.y });
			m_Lights.push_back({ World({ l.x, l.y }, l.z) + 0.35f * glm::normalize(glm::vec3(in.x, 0.0f, -in.z) + glm::vec3(1e-4f)) + glm::vec3(0.0f, 0.1f, 0.0f), d.LampColor, d.LampIntensity * (d.LampSection[i] >= 0 ? d.Sections[static_cast<size_t>(d.LampSection[i])].Power : 1.0f), d.LampRadius, d.LampSize, d.LampSection[i], 0.0f });
		}
		for (const MineDef::Fill& f : d.Fills) m_Lights.push_back({ World({ f.At.x, f.At.y }, f.At.z), f.Color, f.Intensity, f.Radius, 0.0f, f.Section, f.Dim, f.Day });
	}

	std::vector<float> MineShape::Burning(const MineOpenings& open) const
	{
		std::vector<float> out;
		for (const Light& l : m_Lights) out.push_back(open.Restored(l.Section) ? 1.0f : l.Dim);
		return out;
	}

	namespace
	{
		// The wood and the iron read their own rays, not the grid's (they stand at the lamps, and the grid's nodes there are in their shadow).
		bool Bars(const std::string& material) { return material == "mine_timber" || material == "mine_plank" || material == "mine_iron_work"; }

		// The faces of the boxes (four vertices each, in pairs of triangles) cut across their long side, so a shadow can fall along a beam.
		void CutLong(MeshData& m, float step)
		{
			MeshData out;
			for (size_t q = 0; q + 4 <= m.Vertices.size(); q += 4)
			{
				std::array<Vertex, 4> v{ m.Vertices[q], m.Vertices[q + 1], m.Vertices[q + 2], m.Vertices[q + 3] };
				float along = glm::length(v[1].Position - v[0].Position);
				if (const float other = glm::length(v[3].Position - v[0].Position); other > along) { v = { v[1], v[2], v[3], v[0] }; along = other; }
				const int n = std::clamp(static_cast<int>(along / step + 0.5f), 1, 9);
				const uint32_t base = static_cast<uint32_t>(out.Vertices.size());
				for (int k = 0; k <= n; ++k)
				{
					const float t = static_cast<float>(k) / static_cast<float>(n);
					for (const auto& [a, b] : { std::pair(0, 1), std::pair(3, 2) })
					{
						Vertex w = v[static_cast<size_t>(a)];
						const Vertex& e = v[static_cast<size_t>(b)];
						w.Position = glm::mix(w.Position, e.Position, t);
						w.UV = glm::mix(w.UV, e.UV, t);
						out.Vertices.push_back(w);
					}
				}
				for (int k = 0; k < n; ++k)
				{
					const uint32_t i = base + 2u * static_cast<uint32_t>(k);
					for (const uint32_t x : { 0u, 2u, 3u, 0u, 3u, 1u }) out.Indices.push_back(i + x);
				}
			}
			m = std::move(out);
		}

		float Falls(const MineShape::Light& g, const glm::vec3& at)
		{
			const float d2 = glm::dot(g.At - at, g.At - at), r = d2 / (g.Radius * g.Radius);
			return r >= 1.0f ? 0.0f : g.Intensity * glm::dot(g.Color, glm::vec3(0.3f, 0.6f, 0.1f)) * (1.0f - r * r) * (1.0f - r * r) / (d2 + 0.01f + g.Size * g.Size);
		}
	}

	MineShape::LightGrid MineShape::BakeLight(const Field& field, std::vector<Part>& parts) const
	{
		// what stands in the way besides the rock: the timbers and the planks, whose meshes are boxes of 24 vertices, two faces an axis
		struct Bar { glm::vec3 C, X, Y, Z, H; float R; };
		std::vector<Bar> bars;
		for (const Part& p : parts)
		{
			if (p.Barrier >= 0 || p.Until >= 0 || (p.Material != "mine_timber" && p.Material != "mine_plank")) continue;
			for (size_t b = 0; b + 24 <= p.Mesh.Vertices.size(); b += 24)
			{
				std::array<glm::vec3, 3> half;
				glm::vec3 c(0.0f);
				for (size_t axis = 0; axis < 3; ++axis)
				{
					glm::vec3 lo(0.0f), hi(0.0f);
					for (size_t k = 0; k < 4; ++k) { lo += 0.25f * p.Mesh.Vertices[b + axis * 8 + k].Position; hi += 0.25f * p.Mesh.Vertices[b + axis * 8 + 4 + k].Position; }
					half[axis] = 0.5f * (hi - lo);
					c = 0.5f * (hi + lo);
				}
				const glm::vec3 h(glm::length(half[0]), glm::length(half[1]), glm::length(half[2]));
				if (std::min({ h.x, h.y, h.z }) < 1e-4f) continue;
				bars.push_back({ c, half[0] / h.x, half[1] / h.y, half[2] / h.z, h, glm::length(h) });
			}
		}
		std::vector<std::vector<const Bar*>> near(m_Lights.size());
		for (size_t i = 0; i < m_Lights.size(); ++i)
			for (const Bar& b : bars)
				if (const float l = glm::length(b.C - m_Lights[i].At); l < m_Lights[i].Radius + b.R && l > 0.3f) near[i].push_back(&b);
		const auto local = [&](const glm::vec3& w) { const glm::vec2 p = Plan({ w.x, w.z }); return glm::vec3(p.x, w.y, p.y); };
		for (Part& p : parts) if (Bars(p.Material)) CutLong(p.Mesh, 0.5f);
		const auto sees = [&](const glm::vec3& from, size_t light, const glm::vec3& to, bool wood)
		{
			const glm::vec3 way = to - from;
			const float l = glm::length(way);
			const glm::vec3 dir = way / std::max(l, 1e-4f);
			for (float s = 0.3f; s < l - 0.2f; s += 0.21f) if (field.At(local(from + dir * s)) > 0.04f) return false;
			for (const Bar* b : near[light])
			{
				const glm::vec3 m = from - b->C;
				const float along = -glm::dot(m, dir);
				if (wood && std::abs(glm::dot(m, b->X)) < b->H.x + 0.1f && std::abs(glm::dot(m, b->Y)) < b->H.y + 0.1f && std::abs(glm::dot(m, b->Z)) < b->H.z + 0.1f) continue;   // (its own beam, and those it is let into)
				if (along < -b->R || along > l + b->R || glm::dot(m, m) - along * along > b->R * b->R) continue;
				float in = 0.03f, out = l;
				const std::array<const glm::vec3*, 3> axes{ &b->X, &b->Y, &b->Z };
				for (int k = 0; k < 3 && in < out; ++k)
				{
					const float o = glm::dot(m, *axes[static_cast<size_t>(k)]), v = glm::dot(dir, *axes[static_cast<size_t>(k)]), h = b->H[k];
					if (std::abs(v) < 1e-5f) { if (std::abs(o) > h) in = out; continue; }
					const float a = (-h - o) / v, c = (h - o) / v;
					in = std::max(in, std::min(a, c));
					out = std::min(out, std::max(a, c));
				}
				if (in < out) return false;
			}
			return true;
		};
		// the lights a point sees, a bit each, at one of the places of their flames
		const auto look = [&](const glm::vec3& at, int k, bool wood)
		{
			uint64_t mask = 0;
			const float a = 2.1f * static_cast<float>(k) + 0.4f, off = k >= 0 ? 0.10f : 0.0f;
			for (size_t i = 0; i < m_Lights.size(); ++i)
				if (Falls(m_Lights[i], at) > 0.0f && sees(at, i, m_Lights[i].At + off * glm::vec3(std::cos(a), 0.6f * std::sin(1.7f * a), std::sin(a)), wood)) mask |= uint64_t(1) << i;
			return mask;
		};

		// near the walls, from the open cells of the rock's own grid; on the floor, finer, so a post throws its shadow
		LightGrid g;
		g.Lo = field.Lo;
		g.N = field.N;
		g.Cell = field.Cell;
		g.WallAt.assign(field.V.size(), -1);
		const size_t row = static_cast<size_t>(field.N.x), layer = row * static_cast<size_t>(field.N.y);
		for (size_t i = 0; i < field.V.size(); ++i)
		{
			if (field.V[i] > -0.02f || field.V[i] < -0.8f) continue;
			const glm::vec3 p = field.Lo + field.Cell * glm::vec3(static_cast<float>(i % row), static_cast<float>(i % layer / row), static_cast<float>(i / layer));
			g.WallAt[i] = static_cast<int>(g.Wall.size());
			g.Wall.push_back({ World({ p.x, p.z }, p.y), {} });
		}
		Jobs::ForEach(g.Wall.size(), [&](size_t i) { g.Wall[i].Sees[0] = look(g.Wall[i].At, -1, false); }, 256);
		g.W = static_cast<int>((m_Max.x - m_Min.x) / kFine) + 1;
		g.L = static_cast<int>((m_Max.y - m_Min.y) / kFine) + 1;
		g.FloorAt.assign(static_cast<size_t>(g.W) * static_cast<size_t>(g.L), -1);
		for (int y = 0; y < g.L; ++y)
			for (int x = 0; x < g.W; ++x)
			{
				const glm::vec2 q(m_Min.x + kFine * static_cast<float>(x), m_Min.y + kFine * static_cast<float>(y));
				if (WallAt(q) > 0.6f) continue;
				const float h = Floor(q) + 0.12f;
				if (field.At({ q.x, h + 0.2f, q.y }) > 0.0f) continue;
				g.FloorAt[static_cast<size_t>(y) * static_cast<size_t>(g.W) + static_cast<size_t>(x)] = static_cast<int>(g.Floor.size());
				g.Floor.push_back({ World(q, h), {} });
			}
		Jobs::ForEach(g.Floor.size(), [&](size_t i) { for (int k = 0; k < 3; ++k) g.Floor[i].Sees[static_cast<size_t>(k)] = look(g.Floor[i].At, k, false); }, 128);

		Jobs::ForEach(parts.size(), [&](size_t i)
		{
			Part& part = parts[i];
			const bool rock = part.Material.rfind("mine_rock", 0) == 0 || part.Material.rfind("mine_clay", 0) == 0;
			part.Base.reserve(part.Mesh.Vertices.size());
			for (const Vertex& v : part.Mesh.Vertices)
			{
				float s = v.Tangent.w;
				// (hollows of the rock: what light comes back from the other side does not get in)
				if (rock) s *= 0.45f + 0.55f * std::clamp(-field.At(local(v.Position) + 0.45f * glm::vec3(v.Normal.x, v.Normal.y, -v.Normal.z)) / 0.36f, 0.0f, 1.0f);
				part.Base.push_back(s);
			}
			if (!Bars(part.Material)) return;
			part.Sees.resize(part.Mesh.Vertices.size());
		}, 1);
		for (Part& part : parts)
			Jobs::ForEach(part.Sees.size(), [&](size_t k) { const Vertex& v = part.Mesh.Vertices[k]; part.Sees[k] = look(v.Position + 0.05f * v.Normal, -1, true); }, 256);
		return g;
	}

	std::vector<char> MineShape::Relight(const LightGrid& g, std::vector<Part>& parts, const std::vector<float>& burning) const
	{
		const auto share = [&](const glm::vec3& at, const uint64_t* masks, int rays)
		{
			float all = 1e-4f, got = 1e-4f;
			for (size_t i = 0; i < m_Lights.size(); ++i)
			{
				const float w = burning[i] > 0.0f ? burning[i] * Falls(m_Lights[i], at) : 0.0f;
				if (w <= 0.0f) continue;
				all += w;
				for (int k = 0; k < rays; ++k) if (masks[k] >> i & 1u) got += w / static_cast<float>(rays);
			}
			return got / all;
		};
		std::vector<float> wall(g.Wall.size()), floor(g.Floor.size());
		Jobs::ForEach(wall.size(), [&](size_t i) { wall[i] = share(g.Wall[i].At, g.Wall[i].Sees.data(), 1); }, 1024);
		Jobs::ForEach(floor.size(), [&](size_t i) { floor[i] = share(g.Floor[i].At, g.Floor[i].Sees.data(), 3); }, 1024);
		const size_t row = static_cast<size_t>(g.N.x), layer = row * static_cast<size_t>(g.N.y);
		// (of the corners round a point, those that were worked out)
		const auto add = [](const std::vector<int>& index, const std::vector<float>& of, size_t i, float k, float& sum, float& weight) { if (const int n = index[i]; n >= 0) { sum += k * of[static_cast<size_t>(n)]; weight += k; } };
		const auto at = [&](const glm::vec3& p, bool low)
		{
			float sum = 0.0f, weight = 0.0f;
			if (low)
			{
				const glm::vec2 q = glm::clamp((glm::vec2(p.x, p.z) - m_Min) / kFine, glm::vec2(0.0f), glm::vec2(static_cast<float>(g.W) - 1.01f, static_cast<float>(g.L) - 1.01f)), f = glm::floor(q), t = q - f;
				const size_t i = static_cast<size_t>(f.y) * static_cast<size_t>(g.W) + static_cast<size_t>(f.x);
				for (size_t k = 0; k < 4; ++k) add(g.FloorAt, floor, i + (k & 1) + (k >> 1) * static_cast<size_t>(g.W), (k & 1 ? t.x : 1.0f - t.x) * (k >> 1 ? t.y : 1.0f - t.y), sum, weight);
				if (weight > 1e-3f) return sum / weight;
			}
			const glm::vec3 q = glm::clamp((p - g.Lo) / g.Cell, glm::vec3(0.0f), glm::vec3(g.N) - 1.001f), f = glm::floor(q), t = q - f;
			const size_t i = static_cast<size_t>(f.z) * layer + static_cast<size_t>(f.y) * row + static_cast<size_t>(f.x);
			for (size_t k = 0; k < 8; ++k) add(g.WallAt, wall, i + (k & 1) + (k >> 1 & 1) * row + (k >> 2) * layer, (k & 1 ? t.x : 1.0f - t.x) * (k >> 1 & 1 ? t.y : 1.0f - t.y) * (k >> 2 ? t.z : 1.0f - t.z), sum, weight);
			return weight > 1e-3f ? sum / weight : 0.3f;
		};
		std::vector<char> changed(parts.size(), 0);
		Jobs::ForEach(parts.size(), [&](size_t i)
		{
			Part& part = parts[i];
			const bool rock = part.Material.rfind("mine_rock", 0) == 0 || part.Material.rfind("mine_clay", 0) == 0;
			for (size_t k = 0; k < part.Mesh.Vertices.size(); ++k)
			{
				Vertex& v = part.Mesh.Vertices[k];
				float s;
				if (!part.Sees.empty()) s = share(v.Position, &part.Sees[k], 1);
				else
				{
					const glm::vec2 plan = Plan({ v.Position.x, v.Position.z });
					const glm::vec3 p(plan.x, v.Position.y, plan.y), n(v.Normal.x, v.Normal.y, -v.Normal.z);
					s = at(p + 0.1f * n, !rock && p.y < Floor({ p.x, p.z }) + 0.35f);
				}
				const float w = part.Base[k] * std::max(0.10f + 0.90f * s, 0.02f);
				if (std::abs(w - v.Tangent.w) > 0.01f) changed[i] = 1;
				v.Tangent.w = w;
			}
		}, 1);
		return changed;
	}
}
