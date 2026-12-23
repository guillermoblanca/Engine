#include "MineParts.h"
#include "GB/Core/Jobs.h"

// The lanterns' shadows, worked out once with the meshes: the renderer's point lights go through the rock. For each place the share of the
// light it would get that does reach it (past the rock, the timbers and the posts), kept in the tangents' w (Material::BakedLight).
namespace GB::Incremental
{
	using namespace MineParts;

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
		for (const glm::vec3& l : m_Lamps)
		{
			// (a little into the hall: against its post it would burn the wood white)
			const glm::vec3 in = Inward({ l.x, l.z, l.y });
			m_Lights.push_back({ World({ l.x, l.y }, l.z) + 0.55f * glm::normalize(glm::vec3(in.x, 0.0f, -in.z) + glm::vec3(1e-4f)) + glm::vec3(0.0f, 0.1f, 0.0f), d.LampColor, d.LampIntensity, d.LampRadius });
		}
		for (const MineDef::Fill& f : d.Fills) m_Lights.push_back({ World({ f.At.x, f.At.y }, f.At.z), f.Color, f.Intensity, f.Radius });
	}

	void MineShape::BakeLight(const Field& field, std::vector<Part>& parts) const
	{
		// what stands in the way besides the rock: the timbers and the planks, whose meshes are boxes of 24 vertices, two faces an axis
		struct Bar { glm::vec3 C, X, Y, Z, H; float R; };
		std::vector<Bar> bars;
		for (const Part& p : parts)
		{
			if (p.Barrier || (p.Material != "mine_timber" && p.Material != "mine_plank")) continue;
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
		const auto sees = [&](const glm::vec3& from, size_t light, const glm::vec3& to)
		{
			const glm::vec3 way = to - from;
			const float l = glm::length(way);
			const glm::vec3 dir = way / std::max(l, 1e-4f);
			for (float s = 0.3f; s < l - 0.2f; s += 0.21f) if (field.At(local(from + dir * s)) > 0.04f) return false;
			for (const Bar* b : near[light])
			{
				const glm::vec3 m = from - b->C;
				const float along = -glm::dot(m, dir);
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
		// the share of the light that arrives at a point, over `rays` places of each flame
		const auto share = [&](const glm::vec3& at, int rays)
		{
			float all = 1e-4f, got = 1e-4f;
			for (size_t i = 0; i < m_Lights.size(); ++i)
			{
				const Light& g = m_Lights[i];
				const float d2 = glm::dot(g.At - at, g.At - at), r = d2 / (g.Radius * g.Radius);
				if (r >= 1.0f) continue;
				const float w = g.Intensity * glm::dot(g.Color, glm::vec3(0.3f, 0.6f, 0.1f)) * (1.0f - r * r) * (1.0f - r * r) / (d2 + 0.01f);
				all += w;
				for (int k = 0; k < rays; ++k)
				{
					const float a = 2.1f * static_cast<float>(k) + 0.4f, off = rays > 1 ? 0.10f : 0.0f;
					if (sees(at, i, g.At + off * glm::vec3(std::cos(a), 0.6f * std::sin(1.7f * a), std::sin(a)))) got += w / static_cast<float>(rays);
				}
			}
			return got / all;
		};

		// near the walls, from the open cells of the rock's own grid; on the floor, finer, so a post throws its shadow
		std::vector<float> wall(field.V.size(), -1.0f);
		const size_t row = static_cast<size_t>(field.N.x), layer = row * static_cast<size_t>(field.N.y);
		Jobs::ForEach(static_cast<size_t>(field.N.z), [&](size_t z)
		{
			for (int y = 0; y < field.N.y; ++y)
				for (int x = 0; x < field.N.x; ++x)
				{
					const size_t i = z * layer + static_cast<size_t>(y) * row + static_cast<size_t>(x);
					if (field.V[i] > -0.02f || field.V[i] < -0.8f) continue;
					const glm::vec3 p = field.Lo + field.Cell * glm::vec3(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z));
					wall[i] = share(World({ p.x, p.z }, p.y), 1);
				}
		}, 1);
		constexpr float kFine = 0.11f;
		const int w = static_cast<int>((m_Max.x - m_Min.x) / kFine) + 1, l = static_cast<int>((m_Max.y - m_Min.y) / kFine) + 1;
		std::vector<float> floor(static_cast<size_t>(w) * static_cast<size_t>(l), -1.0f);
		Jobs::ForEach(static_cast<size_t>(l), [&](size_t y)
		{
			for (int x = 0; x < w; ++x)
			{
				const glm::vec2 q(m_Min.x + kFine * static_cast<float>(x), m_Min.y + kFine * static_cast<float>(y));
				const float h = Floor(q) + 0.12f;
				if (field.At({ q.x, h + 0.2f, q.y }) > 0.0f) continue;
				floor[y * static_cast<size_t>(w) + static_cast<size_t>(x)] = share(World(q, h), 3);
			}
		}, 2);
		// (of the corners round a point, those that were worked out)
		const auto blend = [](float a, float b, float t, float& weight, float& sum, float k) { if (a >= 0.0f) { sum += k * (1.0f - t) * a; weight += k * (1.0f - t); } if (b >= 0.0f) { sum += k * t * b; weight += k * t; } };
		const auto at = [&](const glm::vec3& p, bool low)
		{
			float sum = 0.0f, weight = 0.0f;
			if (low)
			{
				const glm::vec2 q = glm::clamp((glm::vec2(p.x, p.z) - m_Min) / kFine, glm::vec2(0.0f), glm::vec2(static_cast<float>(w) - 1.01f, static_cast<float>(l) - 1.01f)), f = glm::floor(q), t = q - f;
				const size_t i = static_cast<size_t>(f.y) * static_cast<size_t>(w) + static_cast<size_t>(f.x);
				for (size_t k = 0; k < 2; ++k) blend(floor[i + k * static_cast<size_t>(w)], floor[i + k * static_cast<size_t>(w) + 1], t.x, weight, sum, k ? t.y : 1.0f - t.y);
				if (weight > 1e-3f) return sum / weight;
			}
			const glm::vec3 q = glm::clamp((p - field.Lo) / field.Cell, glm::vec3(0.0f), glm::vec3(field.N) - 1.001f), f = glm::floor(q), t = q - f;
			const size_t i = static_cast<size_t>(f.z) * layer + static_cast<size_t>(f.y) * row + static_cast<size_t>(f.x);
			for (size_t k = 0; k < 4; ++k) blend(wall[i + (k & 1) * row + (k >> 1) * layer], wall[i + (k & 1) * row + (k >> 1) * layer + 1], t.x, weight, sum, (k & 1 ? t.y : 1.0f - t.y) * (k >> 1 ? t.z : 1.0f - t.z));
			return weight > 1e-3f ? sum / weight : 0.3f;
		};
		Jobs::ForEach(parts.size(), [&](size_t i)
		{
			Part& part = parts[i];
			part.Baked = part.Material != "mine_timber" && part.Material != "mine_plank" && part.Material != "mine_iron_work";   // (the wood stands at the lamps: from the walls' grid it would be blotched)
			if (!part.Baked) return;
			const bool rock = part.Material.rfind("mine_rock", 0) == 0 || part.Material.rfind("mine_clay", 0) == 0;
			for (Vertex& v : part.Mesh.Vertices)
			{
				const glm::vec3 p = local(v.Position), n(v.Normal.x, v.Normal.y, -v.Normal.z);
				float s = at(p + 0.1f * n, !rock && p.y < Floor({ p.x, p.z }) + 0.35f);
				// (hollows of the rock: what light comes back from the other side does not get in)
				if (rock) s *= 0.45f + 0.55f * std::clamp(-field.At(p + 0.45f * n) / 0.36f, 0.0f, 1.0f);
				v.Tangent.w *= std::max(0.10f + 0.90f * s, 0.02f);
			}
		}, 1);
	}
}
