#include "HudArt.h"
#include "GB/Renderer/Texture.h"
#include "GB/Scene/Image.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>

namespace GB::Incremental
{
	namespace
	{
		ImTextureID IdOf(const Texture2D& t) { return static_cast<ImTextureID>(static_cast<intptr_t>(t.GetID())); }
	}

	HudIcons::HudIcons() = default;
	HudIcons::~HudIcons() = default;

	bool HudIcons::Load(const std::string& directory)
	{
		std::ifstream in(directory + "/icons.json", std::ios::binary);
		if (!in) return false;
		const nlohmann::json d = nlohmann::json::parse(in, nullptr, false);
		if (d.is_discarded() || !d.contains("icons") || !d.contains("columns") || !d.contains("cell")) return false;
		const Image image = Image::Load(directory + "/icons.png", false);
		const uint32_t cell = d["cell"].get<uint32_t>();
		m_Columns = std::max(1, d["columns"].get<int>());
		if (!image.IsValid() || cell == 0 || image.Width != cell * static_cast<uint32_t>(m_Columns)) return false;
		m_Rows = static_cast<int>(image.Height / cell);
		int i = 0;
		for (const auto& name : d["icons"]) m_Index[name.get<std::string>()] = i++;
		m_Texture = std::make_unique<Texture2D>(image, TextureEncoding::Linear);
		return true;
	}

	void HudIcons::Draw(ImDrawList* dl, const std::string& id, ImVec2 at, float size, ImU32 edge, float alpha) const
	{
		const auto it = m_Index.find(id);
		if (!m_Texture || it == m_Index.end()) return;
		const float u = 1.0f / static_cast<float>(m_Columns), v = 1.0f / static_cast<float>(m_Rows), in = 0.03f;
		const float x = static_cast<float>(it->second % m_Columns), y = static_cast<float>(it->second / m_Columns);
		const ImVec2 b(at.x + size, at.y + size);
		dl->AddImageRounded(IdOf(*m_Texture), at, b, { (x + in) * u, (y + in) * v }, { (x + 1.0f - in) * u, (y + 1.0f - in) * v }, IM_COL32(255, 255, 255, static_cast<int>(255.0f * alpha)), 0.16f * size);
		dl->AddRect(at, b, edge, 0.16f * size, 0, std::max(1.0f, 0.04f * size));
	}

	IslandMap::IslandMap() = default;
	IslandMap::~IslandMap() = default;

	void IslandMap::Paint(const std::function<Ground(glm::vec2)>& ground)
	{
		m_Picture.assign(static_cast<size_t>(kPixels) * kPixels * 4, 0);
		const float metre = Explored::kCell / 3.0f, half = 0.5f * static_cast<float>(kPixels);
		std::vector<Ground> row(static_cast<size_t>(kPixels)), last(static_cast<size_t>(kPixels));
		for (int y = 0; y < kPixels; ++y)
		{
			for (int x = 0; x < kPixels; ++x)
			{
				const Ground g = ground((glm::vec2(static_cast<float>(x), static_cast<float>(y)) + 0.5f - half) * metre);
				row[static_cast<size_t>(x)] = g;
				glm::vec3 c;
				if (g.Height < 0.0f) c = glm::mix(glm::vec3(36, 142, 158), glm::vec3(12, 58, 88), std::clamp(-g.Height / 5.0f, 0.0f, 1.0f));
				else
				{
					// sand, then scrub, then bare rock; lit from the north west
					c = glm::mix(glm::vec3(214, 192, 142), glm::vec3(112, 132, 82), std::clamp((g.Height - 0.8f) / 1.6f, 0.0f, 1.0f));
					c = glm::mix(c, glm::vec3(168, 158, 128), std::clamp((g.Height - 8.0f) / 30.0f, 0.0f, 1.0f));
					c = glm::mix(c, glm::vec3(236, 210, 160), 0.85f * std::clamp(g.Path, 0.0f, 1.0f));
					const float west = x > 0 ? row[static_cast<size_t>(x) - 1].Height : g.Height, north = y > 0 ? last[static_cast<size_t>(x)].Height : g.Height;
					c *= std::clamp(1.0f + 0.28f * ((g.Height - west) + (g.Height - north)) / metre, 0.5f, 1.3f);
				}
				uint8_t* p = &m_Picture[(static_cast<size_t>(y) * kPixels + static_cast<size_t>(x)) * 4];
				for (int k = 0; k < 3; ++k) p[k] = static_cast<uint8_t>(std::clamp(c[k], 0.0f, 255.0f));
			}
			std::swap(row, last);
		}
		Image image;
		image.Width = image.Height = static_cast<uint32_t>(kPixels);
		image.Pixels = m_Picture;
		m_Texture = std::make_unique<Texture2D>(image, TextureEncoding::Linear);
	}

	void IslandMap::Reveal(const Explored& seen)
	{
		if (!m_Texture) return;
		const auto at = [&](int x, int y) { return seen.Seen(x, y) ? 1.0f : 0.0f; };
		bool any = false;
		for (int y = 0; y < kPixels; ++y)
			for (int x = 0; x < kPixels; ++x)
			{
				// soft at the edge of what was seen
				const float u = (static_cast<float>(x) + 0.5f) / 3.0f - 0.5f, v = (static_cast<float>(y) + 0.5f) / 3.0f - 0.5f;
				const int i = static_cast<int>(std::floor(u)), j = static_cast<int>(std::floor(v));
				const float s = u - static_cast<float>(i), t = v - static_cast<float>(j);
				const float k = (at(i, j) * (1.0f - s) + at(i + 1, j) * s) * (1.0f - t) + (at(i, j + 1) * (1.0f - s) + at(i + 1, j + 1) * s) * t;
				uint8_t& a = m_Picture[(static_cast<size_t>(y) * kPixels + static_cast<size_t>(x)) * 4 + 3];
				const uint8_t want = static_cast<uint8_t>(255.0f * k);
				any = any || a != want;
				a = want;
			}
		if (any) m_Texture->Update(0, 0, static_cast<uint32_t>(kPixels), static_cast<uint32_t>(kPixels), m_Picture.data());
	}

	void IslandMap::Draw(ImDrawList* dl, ImVec2 a, ImVec2 b, glm::vec2 centre, float metres) const
	{
		if (!m_Texture) return;
		const float side = static_cast<float>(Explored::kSide) * Explored::kCell;
		const glm::vec2 lo = (centre - 0.5f * metres) / side + 0.5f, hi = (centre + 0.5f * metres) / side + 0.5f;
		dl->AddImage(IdOf(*m_Texture), a, b, { lo.x, lo.y }, { hi.x, hi.y });
	}
}
