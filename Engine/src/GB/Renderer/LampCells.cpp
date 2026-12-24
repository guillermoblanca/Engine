#include "LampCells.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	namespace
	{
		constexpr uint32_t kCells = LampCells::X * LampCells::Y * LampCells::Z;
		float SliceStart(uint32_t slice)
		{
			return slice == 0 ? 0.0f : LampCells::Near * std::pow(LampCells::Far / LampCells::Near, static_cast<float>(slice - 1) / static_cast<float>(LampCells::Z - 2));
		}
	}

	uint32_t LampCells::SliceOf(float depth)
	{
		if (depth <= Near) return 0;
		return std::min(1u + static_cast<uint32_t>(std::log(depth / Near) / std::log(Far / Near) * static_cast<float>(Z - 2)), Z - 1);
	}

	void LampCells::BuildWhole(size_t count)
	{
		m_Whole = true;
		m_Data.assign({ 2u, static_cast<uint32_t>(count) });
		for (uint32_t i = 0; i < count; ++i) m_Data.push_back(i);
	}

	void LampCells::Build(const std::vector<PointLight>& lights, size_t count, const glm::mat4& view, const glm::mat4& projection)
	{
		m_Whole = false;
		m_Entries.clear();
		count = std::min(count, lights.size());
		const glm::vec2 scale(projection[0][0], projection[1][1]);
		for (uint32_t i = 0; i < count; ++i)
		{
			const PointLight& light = lights[i];
			if (light.Radius <= 0.0f)
			{
				for (uint32_t c = 0; c < kCells; ++c) m_Entries.push_back({ c, i });
				continue;
			}
			glm::vec3 at = glm::vec3(view * glm::vec4(light.Position, 1.0f));
			at.z = -at.z;   // (metres in front of the eye)
			const float r = light.Radius * 1.01f + 0.01f;
			if (at.z + r <= 0.0f) continue;
			for (uint32_t z = SliceOf(std::max(at.z - r, 0.0f)); z < Z; ++z)
			{
				// (a hair wider than the slice: the shader's logarithm need not round as this one)
				const float from = SliceStart(z) * 0.999f, to = z + 1 < Z ? SliceStart(z + 1) * 1.001f : 1e9f;
				if (from > at.z + r) break;
				const float off = at.z < from ? from - at.z : at.z > to ? at.z - to : 0.0f;
				if (off >= r) continue;
				const float wide = std::sqrt(r * r - off * off), a = std::max(std::max(from, at.z - r), 0.01f), b = std::max(std::min(to, at.z + r), a);
				uint32_t lo[2], hi[2];
				bool out = false;
				for (int k = 0; k < 2; ++k)
				{
					const float l = at[k] - wide, h = at[k] + wide;
					const float left = scale[k] * l / (l < 0.0f ? a : b), right = scale[k] * h / (h > 0.0f ? a : b);
					if (left > 1.001f || right < -1.001f) { out = true; break; }
					const float n = static_cast<float>(k == 0 ? X : Y);
					lo[k] = static_cast<uint32_t>(std::clamp((left * 0.5f + 0.5f) * n - 0.01f, 0.0f, n - 1.0f));
					hi[k] = static_cast<uint32_t>(std::clamp((right * 0.5f + 0.5f) * n + 0.01f, 0.0f, n - 1.0f));
				}
				if (out) continue;
				for (uint32_t y = lo[1]; y <= hi[1]; ++y)
					for (uint32_t x = lo[0]; x <= hi[0]; ++x) m_Entries.push_back({ x + X * (y + Y * z), i });
			}
		}
		m_Data.assign(2 * kCells + m_Entries.size(), 0u);
		for (const Entry& e : m_Entries) ++m_Data[2 * e.Cell + 1];
		uint32_t next = 2 * kCells;
		for (uint32_t c = 0; c < kCells; ++c)
		{
			m_Data[2 * c] = next;
			next += m_Data[2 * c + 1];
			m_Data[2 * c + 1] = 0;
		}
		for (const Entry& e : m_Entries) m_Data[m_Data[2 * e.Cell] + m_Data[2 * e.Cell + 1]++] = e.Light;
	}

	std::vector<uint32_t> LampCells::At(const glm::vec3& place, const glm::mat4& viewProjection) const
	{
		uint32_t cell = 0;
		if (!m_Whole)
		{
			const glm::vec4 clip = viewProjection * glm::vec4(place, 1.0f);
			const glm::vec2 uv = glm::clamp(glm::vec2(clip) / clip.w * 0.5f + 0.5f, glm::vec2(0.0f), glm::vec2(0.99999f));
			cell = static_cast<uint32_t>(uv.x * X) + X * (static_cast<uint32_t>(uv.y * Y) + Y * SliceOf(clip.w));
		}
		const auto first = m_Data.begin() + m_Data[2 * cell];
		return { first, first + m_Data[2 * cell + 1] };
	}
}
