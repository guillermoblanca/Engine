// Nomad to settled (GB/Game/Exploration.h, MigrationRules::Rooted): the player chooses where the clan settles for good. The radial of the ground
// offers "A home here..." (`colony settle <x> <z>`): the tab "settle" opens with what the clan KNOWS of that place as a home, measured as the AI
// measures a camp (Tribe::SurveySite: the food and the other things known within the home radius, the water, the danger, what the clan has by its
// camp now and the place lacks, the buildings it keeps or leaves), and the ground shows the circle of that home. It is only information: the
// clan settles there when the player presses "Settle here" (`game settle here <x> <z>`, Tribe::SettleAt). A settled clan never moves its camp.
// The UI decides nothing: the clicks queue `colony settle ...` and `game settle ...`, which the scripts use as well.
#include "EditorApp.h"
#include "GameTheme.h"
#include "SceneEditor.h"
#include "GB/Game/Tribe.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <imgui.h>

namespace GB::Editor
{
	namespace
	{
		// (as ColonyZones.cpp's) a coordinate in a command: two decimals at most, no trailing zeros
		std::string SettleCoord(float v)
		{
			char s[32];
			std::snprintf(s, sizeof s, "%.2f", static_cast<double>(v));
			std::string out = s;
			while (!out.empty() && out.back() == '0') out.pop_back();
			if (!out.empty() && out.back() == '.') out.pop_back();
			return out == "-0" ? "0" : out;
		}
	}

	// ------------------------------------------------------------------ on the ground: the circle of the home looked at
	void EditorApp::DrawSettleWorld(float ox, float oy, float w, float h)
	{
		const ColonyUiState::SettleTool& k = m_Colony.Settle;
		const Tribe* tp = ColonyTribe();
		if (!tp || !k.Picked || m_Colony.Tab != "settle") return;
		const Tribe& t = *tp;
		namespace T = GameTheme;
		const glm::vec2 size(w, h);
		const glm::mat4 viewProj = m_Camera.GetProjection(w / std::max(h, 1.0f)) * m_Camera.GetView();
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const bool built = m_World.IsBuilt();
		auto screen = [&](glm::vec2 g, ImVec2& s)
		{
			const float y = built ? m_World.GetTerrain().GetHeight(g.x, g.y) + 0.15f : 0.15f;
			glm::vec2 v;
			if (!ProjectToScreen(viewProj, glm::vec3(g.x, y, g.y), size, v)) return false;
			s = ImVec2(ox + v.x, oy + v.y);
			return true;
		};
		auto circle = [&](glm::vec2 centre, float radius, ImU32 colour, float thick)
		{
			constexpr int kSteps = 72;
			std::vector<ImVec2> line;
			auto flush = [&]() { if (line.size() >= 2) dl->AddPolyline(line.data(), static_cast<int>(line.size()), colour, 0, thick); line.clear(); };
			for (int i = 0; i <= kSteps; ++i)
			{
				const float a = 6.2831853f * static_cast<float>(i) / static_cast<float>(kSteps);
				ImVec2 s;
				if (screen(centre + radius * glm::vec2(std::cos(a), std::sin(a)), s)) line.push_back(s);
				else flush();   // (behind the camera: the circle breaks there)
			}
			flush();
		};
		const SiteSurvey s = t.SurveySite(k.At);
		const ImU32 colour = !s.Ok ? T::Bad : !s.Known ? T::BoneDim : s.Missing.empty() ? T::Good : T::Ochre;
		circle(k.At, s.Radius, colour, 2.5f);
		circle(k.At, t.Config.SettlementRadius, T::BoneDim, 1.0f);   // the buildings that stay the clan's
		circle(t.Config.Economy.Camp, s.Radius, T::Bone, 1.0f);       // the home it has now
		ImVec2 c;
		if (screen(k.At, c)) dl->AddCircleFilled(c, 5.0f, colour);
	}

	// ------------------------------------------------------------------ over the bar: what the place has and lacks
	void EditorApp::DrawSettleTab(const Tribe& t, float width)
	{
		namespace T = GameTheme;
		const Lang& L = m_Lang;
		const ColonyUiState::SettleTool& k = m_Colony.Settle;
		auto run = [&](const std::string& command) { m_UiCommands.push_back(command); };
		auto tip = [&](const std::string& text) { if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", text.c_str()); };
		auto coloured = [](ImU32 colour, const std::string& text) { ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour), "%s", text.c_str()); };
		ColonyTabTitle(L.Text("A home"), t.Settled() ? L.Text("The clan has settled: it does not move its camp any more")
			: L.Text("Where the clan settles for good: what it knows of the place, as its people judge a camp"));
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::max(width, 320.0f));
		if (!k.Picked)
		{
			ImGui::TextDisabled("%s", L.Text("Right click on the ground and choose A home here...").c_str());
			ImGui::PopTextWrapPos();
			return;
		}
		const SiteSurvey s = t.SurveySite(k.At);
		std::string head = s.Region.empty() ? L.Text("The place") : Lang::Cap(L.Line(s.Region));
		head += " \xC2\xB7 " + L.Text("{0} m round it", L.Num(s.Radius, 0));
		coloured(T::Bone, head);
		if (!s.Ok) coloured(T::Bad, Lang::Cap(L.Line(s.Why)));
		else if (!s.Known) coloured(T::Warn, L.Text("Nobody of the clan has seen this ground: explore it first"));
		else
		{
			// worth: as the AI scores a camp (Tribe::SiteScore), against the camp it has now
			const ImU32 worth = s.Score >= s.HomeScore ? T::Good : T::Warn;
			coloured(worth, L.Text("Worth {0} as a home (the camp now: {1})", L.Num(s.Score, 2), L.Num(s.HomeScore, 2)));
			if (s.Well) coloured(T::Good, L.Text("Water: a well"));
			else if (s.WaterDistance >= 0.0f) coloured(s.Water ? T::Good : T::Bad, L.Text("Water at {0} m", L.Num(s.WaterDistance, 0)));
			if (s.Danger > 0.0f) coloured(s.Danger > 0.3f ? T::Warn : T::BoneDim, L.Text("Danger {0} %", static_cast<int>(std::lround(100.0f * s.Danger))));
			auto items = [&](const std::string& title, const std::map<std::string, int>& list, ImU32 colour)
			{
				if (list.empty()) return;
				std::string line = title + ":";
				bool first = true;
				for (const auto& [item, n] : list) { line += (first ? " " : ", ") + L.Name("item", item) + " " + std::to_string(n); first = false; }
				coloured(colour, line);
			};
			items(L.Text("Food"), s.Food, T::Good);
			if (s.Food.empty()) coloured(T::Bad, L.Text("Food: nothing the clan knows of"));
			items(L.Text("Other resources"), s.Other, T::Bone);
			items(L.Text("Spent"), s.Spent, T::BoneDim);
			if (!s.Missing.empty())
			{
				std::string line = L.Text("It lacks") + ":";
				bool first = true;
				for (const std::string& m : s.Missing)
				{
					line += (first ? " " : ", ") + (m == "water" ? L.Text("water") : m == "food" ? L.Text("food") : L.Name("item", m));
					first = false;
				}
				coloured(T::Warn, line);
			}
			else coloured(T::Good, L.Text("It has all the clan has by its camp now"));
			if (s.Buildings > 0 || s.Left > 0)
				coloured(s.Left > 0 ? T::Warn : T::Bone, L.Text("Keeps {0} buildings of the clan, leaves {1}", s.Buildings, s.Left));
		}
		ImGui::Spacing();
		const bool can = !t.Settled() && s.Ok && s.Known;
		ImGui::BeginDisabled(!can);
		{
			const T::PrimaryScope primary;
			if (ImGui::Button((L.Text("Settle here") + "###settlehere").c_str()))
			{
				run("game settle here " + SettleCoord(k.At.x) + " " + SettleCoord(k.At.y));
				run("colony settle off");
			}
		}
		ImGui::EndDisabled();
		tip(t.Settled() ? L.Text("The clan has settled already") : can ? L.Text("The clan moves its camp here and stays for good") : L.Text("The clan cannot settle here"));
		ImGui::SameLine();
		if (ImGui::Button((L.Text("Close") + "###settleclose").c_str())) run("colony settle off");
		ImGui::PopTextWrapPos();
	}

	// ------------------------------------------------------------------ `colony settle ...`
	CommandResult EditorApp::SettleCommand(const std::vector<std::string>& a)
	{
		// a[0] is "settle": `colony settle` says the place looked at, `colony settle <x> <z>` looks at one (and opens the tab), `colony settle off`
		const Tribe* t = ColonyTribe();
		if (!t) return { false, "no colony: director colony on, and a world with clans" };
		ColonyUiState::SettleTool& k = m_Colony.Settle;
		if (a.size() == 1)
			return { true, std::string(t->Settled() ? "settled" : "nomad") + (k.Picked ? "; " + t->SurveySite(k.At).Text() : std::string("; no place looked at")) };
		if (a[1] == "off")
		{
			k = ColonyUiState::SettleTool{};
			if (m_Colony.Tab == "settle") m_Colony.Tab.clear();
			return { true, "no place looked at" };
		}
		if (a.size() < 3) return { false, "usage: colony settle [<x> <z> | off]" };
		char* end1 = nullptr;
		char* end2 = nullptr;
		const float x = std::strtof(a[1].c_str(), &end1), z = std::strtof(a[2].c_str(), &end2);
		if (end1 == a[1].c_str() || end2 == a[2].c_str()) return { false, "usage: colony settle [<x> <z> | off]" };
		k.Picked = true;
		k.At = { x, z };
		if (!m_Hand.Menu.empty() || !m_Hand.Building.empty()) Execute("director hand off");   // (one panel over the bar at a time)
		m_Colony.Tab = "settle";
		return { true, t->SurveySite(k.At).Text() };
	}
}
