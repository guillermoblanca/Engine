#pragma once
#include "GB/Platform/Window.h"
#include <string>

namespace GB::Editor
{
	// Owns the Dear ImGui context for a window (GLFW + OpenGL 3 backends, docking enabled).
	class ImGuiLayer
	{
	public:
		// iniPath: where the window layout is stored ("" = do not store it).
		ImGuiLayer(Window& window, const std::string& iniPath);
		~ImGuiLayer();
		ImGuiLayer(const ImGuiLayer&) = delete;
		ImGuiLayer& operator=(const ImGuiLayer&) = delete;

		void BeginFrame(float dt, uint32_t width, uint32_t height);
		void EndFrame();      // draws into the framebuffer that is bound (the window's)
		// the last EndFrame's two halves, in ms: ImGui::Render (the CPU builds the draw lists) and the OpenGL backend's draw of them
		float LastRenderMs() const { return m_RenderMs; }
		float LastDrawMs() const { return m_DrawMs; }
		// T461: a mouse placed by a script (`ui_mouse <x> <y>`), so a headless capture shows a tooltip; FakeMouse false = the real mouse
		void SetFakeMouse(bool on, float x = 0.0f, float y = 0.0f) { m_ReleaseMouse = m_FakeMouse && !on; m_FakeMouse = on; m_FakeX = x; m_FakeY = y; }

	private:
		bool m_FakeMouse = false, m_ReleaseMouse = false;   // (released: the mouse leaves the window once, so no tooltip stays)
		float m_FakeX = 0.0f, m_FakeY = 0.0f;
		std::string m_IniPath;
		float m_RenderMs = 0.0f, m_DrawMs = 0.0f;
	};
}
