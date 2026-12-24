#pragma once
#include "HoloPlane.h"
#include <glm/glm.hpp>
#include <imgui.h>
#include <vector>

// The HUD drawn as holograms (HoloPlane.h): the app lays a panel out as it always did, between Begin and End, and End hangs what was drawn in
// space. Its light is one: cyan glass and lines, amber for what is wanted now. World(): lines drawn in the island itself.
namespace GB::Incremental
{
	namespace Holo
	{
		constexpr ImU32 Colour(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
		constexpr ImU32 Text = Colour(228, 248, 252), Dim = Colour(146, 190, 202), Cyan = Colour(104, 228, 242), Amber = Colour(255, 190, 92), Green = Colour(150, 236, 170), Red = Colour(255, 138, 112);
		inline ImU32 Fade(ImU32 c, float k) { return (c & 0x00FFFFFFu) | (static_cast<ImU32>(static_cast<float>(c >> 24) * (k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k)) << 24); }
	}

	class HoloUi
	{
	public:
		// Once a frame, before anything else: the screen, the camera, and how the head turned (the panes lag behind it; `sway` 0: they do not).
		void Frame(float w, float h, float fovDegrees, float scale, float time, const glm::mat4& viewProjection, const glm::vec3& eye, float yaw, float pitch, float sway);
		// Mixed: what is read at a glance (the goal, the coins, the tools, the map, the tree) lies flat and quiet on the screen; what is said of
		// a place of the island (HoloPlane::InWorld) stands there, turned. Hologram: every pane in space. Flat: none. `still`: they do not breathe.
		enum class Look { Mixed, Hologram, Flat };
		void Style(Look look, bool still) { m_Look = look; m_Still = still; }
		const HoloEye& Eye() const { return m_Eye; }
		void Boot(float at) { m_BootAt = at; }   // the panes unfold one after another from that moment

		// A panel. `order`: its turn when they unfold.
		void Begin(ImDrawList* dl, HoloPlane plane, int order = 0, bool lag = true);
		void Lift(float pixels);                 // what is drawn from here on floats so far before the glass
		void End();
		// The panel under the mouse: its own mouse position while it is laid out (ImGui's), the screen's again after End.
		void TakeMouse();

		// The pane itself: smoked glass with its pattern, a line of light round it with its corners marked. Leaves Lift where the text goes.
		void Glass(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 light = Holo::Cyan, float strength = 1.0f);
		void Bar(ImDrawList* dl, ImVec2 a, ImVec2 b, float share, ImU32 light) const;
		static void Glow(ImDrawList* dl, const ImVec2* points, int count, ImU32 colour, float width, bool closed);
		void Label(ImDrawList* dl, ImVec2 at, ImU32 colour, const char* text, ImFont* font = nullptr, float size = 0.0f) const;   // text with its own light round it

		// In the world: false when it is behind the eye.
		bool World(const glm::vec3& at, ImVec2& out) const;
		void Line(ImDrawList* dl, glm::vec3 a, glm::vec3 b, ImU32 colour, float width) const;
		void Ring(ImDrawList* dl, const glm::vec3& centre, float radius, ImU32 colour, float width, int dashes = 0, float turn = 0.0f) const;
		void Diamond(ImDrawList* dl, const glm::vec3& centre, float size, float turn, ImU32 colour) const;
		void Column(ImDrawList* dl, const glm::vec3& foot, float height, float width, ImU32 colour) const;
		void Corners(ImDrawList* dl, const glm::mat4& frame, const glm::vec3& size, ImU32 colour, float width) const;   // of a box that stands on the frame's floor
		void Brackets(ImDrawList* dl, const glm::vec3& centre, float radius, ImU32 colour, float width) const;          // round a thing, facing the eye

	private:
		struct Layer { int Vertex; float Lift; };
		HoloEye m_Eye;
		HoloPlane m_Plane;
		ImDrawList* m_List = nullptr;
		std::vector<Layer> m_Layers;
		int m_Vertex = 0, m_Command = 0;
		float m_Reveal = 1.0f;
		glm::mat4 m_ViewProjection{ 1.0f };
		glm::vec3 m_Eyes{ 0.0f }, m_Right{ 1.0f, 0.0f, 0.0f }, m_Up{ 0.0f, 1.0f, 0.0f };
		glm::vec2 m_Size{ 1.0f }, m_Lag{ 0.0f };
		float m_Scale = 1.0f, m_Time = 0.0f, m_BootAt = -1000.0f, m_Yaw = 0.0f, m_Pitch = 0.0f;
		Look m_Look = Look::Mixed;
		bool m_First = true, m_Mouse = false, m_Still = false;
		bool m_Flat = true;                      // the pane being drawn lies on the screen
		ImVec2 m_MouseWas{ 0.0f, 0.0f };
	};
}
