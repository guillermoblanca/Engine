#include "Lawn.h"
#include "GB/Core/Jobs.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	LawnField::LawnField(const LawnParams& params) : Params(params)
	{
		Tiles = std::max(1, static_cast<int>(std::floor(Params.Size / kTile)));
		Side = static_cast<int>(std::ceil(Params.Size / Params.GroundCell)) + 1;
		Cells.resize(static_cast<size_t>(Side) * static_cast<size_t>(Side));
		const glm::vec2 corner = Params.Center - Params.Size * 0.5f;
		const auto byte = [](float v) { return static_cast<uint32_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
		Jobs::ForEach(static_cast<size_t>(Side), [&](size_t z)
		{
			for (int x = 0; x < Side; ++x)
			{
				const LawnParams::Ground g = Params.GroundFn ? Params.GroundFn(corner.x + static_cast<float>(x) * Params.GroundCell, corner.y + static_cast<float>(z) * Params.GroundCell) : LawnParams::Ground{};
				Cells[z * static_cast<size_t>(Side) + static_cast<size_t>(x)] = { g.Height, byte(g.Cover) | byte(g.Length) << 8 | byte(g.Dry) << 16 | byte(g.Lush) << 24 };
			}
		}, 16);
		Boxes.assign(static_cast<size_t>(Tiles) * static_cast<size_t>(Tiles), { 1e9f, -1e9f, false });
		for (int z = 0; z < Tiles; ++z)
			for (int x = 0; x < Tiles; ++x)
			{
				Tile& box = Boxes[static_cast<size_t>(z) * static_cast<size_t>(Tiles) + static_cast<size_t>(x)];
				const auto cell = [&](int tile) { return std::min(static_cast<int>(static_cast<float>(tile) * kTile / Params.GroundCell), Side - 1); };
				for (int j = cell(z); j <= std::min(cell(z + 1) + 1, Side - 1); ++j)
					for (int i = cell(x); i <= std::min(cell(x + 1) + 1, Side - 1); ++i)
					{
						const Cell& c = Cells[static_cast<size_t>(j) * static_cast<size_t>(Side) + static_cast<size_t>(i)];
						if ((c.Rest & 255u) == 0u) continue;
						box = { std::min(box.Low, c.Height), std::max(box.High, c.Height), true };
					}
			}
	}

	float LawnField::Keep(float distance) const
	{
		return distance <= Params.FullReach ? 1.0f : std::pow(Params.FullReach / distance, 1.6f);
	}

	uint32_t LawnField::BladesOf(uint32_t level) const
	{
		return std::max(1u, static_cast<uint32_t>(std::ceil(Params.Density * kTile * kTile * std::pow(2.0f, -0.5f * static_cast<float>(level)))));
	}

	uint32_t LawnField::SegmentsOf(uint32_t level)
	{
		return level < 2 ? 6u : level < 4 ? 4u : level < 7 ? 2u : 1u;
	}

	void LawnField::Pick(const glm::vec3& eye, float reach, const std::function<bool(const glm::vec3&, const glm::vec3&)>& seen, Picked& out) const
	{
		for (std::vector<glm::vec2>& tiles : out.Tiles) tiles.clear();
		out.Blades = 0;
		reach = std::min(reach, Params.Reach);
		const glm::vec2 corner = Params.Center - Params.Size * 0.5f;
		const glm::ivec2 at(glm::floor((glm::vec2(eye.x, eye.z) - corner) / kTile));
		const int far = static_cast<int>(std::ceil(reach / kTile)) + 1;
		const glm::ivec2 low = glm::max(at - far, glm::ivec2(0)), high = glm::min(at + far, glm::ivec2(Tiles - 1));
		const float tall = Params.Height.y * 2.0f;
		for (int z = low.y; z <= high.y; ++z)
			for (int x = low.x; x <= high.x; ++x)
			{
				const Tile& box = Boxes[static_cast<size_t>(z) * static_cast<size_t>(Tiles) + static_cast<size_t>(x)];
				if (!box.Grows) continue;
				const glm::vec2 from = corner + glm::vec2(x, z) * kTile;
				const glm::vec3 min(from.x - tall, box.Low, from.y - tall), max(from.x + kTile + tall, box.High + tall, from.y + kTile + tall);
				const float distance = glm::length(eye - glm::clamp(eye, min, max));
				if (distance > reach || (seen && !seen(min, max))) continue;
				// (the level that still has every blade the nearest corner keeps)
				const uint32_t level = std::min(static_cast<uint32_t>(-2.0f * std::log2(Keep(distance)) + 1e-4f), kLevels - 1);
				out.Tiles[level].push_back(from);
				out.Blades += BladesOf(level);
			}
	}
}
