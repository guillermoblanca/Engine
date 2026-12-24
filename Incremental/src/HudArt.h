#pragma once
#include "HudData.h"
#include <functional>
#include <imgui.h>
#include <map>
#include <memory>
#include <string>

namespace GB { class Texture2D; }

// The HUD's pictures: the painted icons (assets/ui/incremental, cut by Incremental/tools/ui/build_icons.py) and the map one draws walking.
namespace GB::Incremental
{
	class HudIcons
	{
	public:
		HudIcons();
		~HudIcons();
		bool Load(const std::string& directory);   // icons.json and icons.png; false: none (Draw then draws nothing)
		bool Has(const std::string& id) const { return m_Texture && m_Index.count(id); }
		// The icon with a thin line of `edge` round it, `size` pixels a side.
		void Draw(ImDrawList* dl, const std::string& id, ImVec2 at, float size, ImU32 edge, float alpha = 1.0f) const;
	private:
		std::unique_ptr<Texture2D> m_Texture;
		std::map<std::string, int> m_Index;
		int m_Columns = 1, m_Rows = 1;
	};

	class IslandMap
	{
	public:
		IslandMap();
		~IslandMap();
		// The ground at a world point: its height, and how much of it is path (0..1). Painted once; nothing of it shows until it is seen.
		struct Ground { float Height = -5.0f, Path = 0.0f; };
		void Paint(const std::function<Ground(glm::vec2)>& ground);
		void Reveal(const Explored& seen);
		// The map round a world point, north up: `metres` from side to side in the square from a to b.
		void Draw(ImDrawList* dl, ImVec2 a, ImVec2 b, glm::vec2 centre, float metres) const;
	private:
		static constexpr int kPixels = 3 * Explored::kSide;   // one a metre
		std::vector<uint8_t> m_Picture;
		std::unique_ptr<Texture2D> m_Texture;
	};
}
