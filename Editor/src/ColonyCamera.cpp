// T409: the colony's one camera. On the colony's screen the view is always the editor's orbit (EditorApp::m_Orbit, KeyScheme::Walk) with the
// same controls: right drag pans, WASD walks, Q/E turn, the wheel zooms to the cursor, the middle drag (or Alt + left drag) turns and tilts,
// R/F tilt with the keyboard. No button of the colony switches to a game camera (`camera game ...`, GameView): [Go to], the map's click and
// `colony map look` glide the orbit's look point there keeping its heading, tilt and zoom, and [Follow] is the orbit's own Follow mode, let go
// by walking or dragging. A game camera left on (an old save, a console line) is turned off where it looks. The tilt stays between 20 and
// 85 degrees and the camera never sinks under a slope between it and what it looks at.
//   colony camera [status] | pitch <deg> | yaw <deg> | look <x> <z> | follow <name>|off
#include "EditorApp.h"
#include "GB/Game/Tribe.h"
#include "GB/Input/InputSource.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <imgui.h>

namespace GB::Editor
{
	namespace
	{
		constexpr float kColonyMinPitch = 0.3490659f;   // 20 degrees over the horizon
		constexpr float kColonyMaxPitch = 1.4835299f;   // 85 degrees
		constexpr float kGlideSharpness = 10.0f;        // the [go] glide: ~98 % of the way in 0.4 s, whatever the frame rate
		constexpr float kTiltKeySpeed = 1.0f;           // R/F: radians per second

		// The window's input as the colony's orbit takes it: only the right button (the pan). The middle drag and Alt + left drag turn and tilt in
		// ColonyCameraBefore, over the tilt the player chose (m_ColonyPitch), and the left button alone is the selection box's.
		class ColonyOrbitInput : public IInputSource
		{
		public:
			explicit ColonyOrbitInput(const IInputSource& in) : m_In(in) {}
			bool IsKeyDown(Key key) const override { return m_In.IsKeyDown(key); }
			bool IsMouseDown(MouseButton b) const override { return b == MouseButton::Right && m_In.IsMouseDown(b); }
			std::pair<double, double> GetMousePosition() const override { return m_In.GetMousePosition(); }
			std::pair<double, double> GetMouseDelta() const override { return m_In.GetMouseDelta(); }
			float GetScrollDelta() const override { return m_In.GetScrollDelta(); }
			bool IsGamepadConnected(int pad) const override { return m_In.IsGamepadConnected(pad); }
			bool IsGamepadButtonDown(GamepadButton b, int pad) const override { return m_In.IsGamepadButtonDown(b, pad); }
			float GetGamepadAxis(GamepadAxis a, int pad, float deadzone) const override { return m_In.GetGamepadAxis(a, pad, deadzone); }
		private:
			const IInputSource& m_In;
		};

		std::string Deg(float radians)
		{
			char b[32];
			std::snprintf(b, sizeof b, "%.1f", static_cast<double>(radians * 57.2957795f));
			return b;
		}
	}

	const IInputSource& EditorApp::ColonyCameraInput() const
	{
		static ColonyOrbitInput input(GetInput());   // (the window's input lives as long as the editor)
		return input;
	}

	std::string EditorApp::CameraFollowing() const
	{
		if (m_GameView.Active()) return m_GameView.Following();
		return m_CamMode == CamMode::Follow ? m_FollowMember : std::string();
	}

	void EditorApp::OrbitGlideTo(const glm::vec2& where, float distance)
	{
		m_OrbitGlide = true;
		m_OrbitGoal = { where.x, 0.0f, where.y };
		m_OrbitGoalDistance = distance;
	}

	void EditorApp::OrbitTakeFromGameView()
	{
		if (!m_GameView.Active()) return;
		// the orbit looks where the game camera looked, from where it was (the same picture, now with the orbit's controls)
		const glm::vec3 focus = m_GameView.Focus();
		const glm::vec3 eye = m_Camera.Position;
		m_GameView.Command({ "off" }, m_Actors, m_Player, m_World, m_Camera);
		const glm::vec3 d = eye - focus;
		const float length = glm::length(d);
		m_Orbit.Target = focus;
		if (length > 1.0f)
		{
			m_Orbit.Distance = std::clamp(length, m_Orbit.MinDistance, m_Orbit.MaxDistance);
			m_Orbit.Yaw = std::atan2(d.x, d.z);
			m_Orbit.Pitch = std::asin(std::clamp(d.y / length, -1.0f, 1.0f));
		}
		m_ColonyPitch = std::clamp(m_Orbit.Pitch, kColonyMinPitch, kColonyMaxPitch);
		m_ColonyPitchSet = true;
		m_OrbitGlide = false;
		m_Orbit.KeepAboveGround();
	}

	void EditorApp::ColonyCameraBefore(float dt)
	{
		OrbitTakeFromGameView();
		// one camera, one set of controls: the editor's top-down view (T) does not live here
		if (m_CamMode == CamMode::TopDown) SetCamMode(CamMode::Free);
		if (m_Orbit.TopDown) m_Orbit.SetTopDown(false);
		// the tilt the player chose comes back each frame: ColonyCameraAfter only raises the frame's own when a slope hides the view, so passing by
		// a hill does not leave the camera looking down for good
		if (!m_ColonyPitchSet) { m_ColonyPitch = std::clamp(m_Orbit.Pitch, kColonyMinPitch, kColonyMaxPitch); m_ColonyPitchSet = true; }
		m_Orbit.Pitch = m_ColonyPitch;
		struct Keep { EditorApp& App; ~Keep() { App.m_ColonyPitch = std::clamp(App.m_Orbit.Pitch, kColonyMinPitch, kColonyMaxPitch); } } keep{ *this };
		ImGuiIO& io = ImGui::GetIO();
		if (!m_ViewportHovered || io.WantTextInput || m_GizmoAxis >= 0) return;
		// walking or dragging the view lets the followed person go (a right click without a drag is the radial's, not a pan)
		if (m_CamMode == CamMode::Follow)
		{
			const bool walk = ImGui::IsKeyDown(ImGuiKey_W) || ImGui::IsKeyDown(ImGuiKey_A) || ImGui::IsKeyDown(ImGuiKey_S) || ImGui::IsKeyDown(ImGuiKey_D)
				|| ImGui::IsKeyDown(ImGuiKey_UpArrow) || ImGui::IsKeyDown(ImGuiKey_DownArrow) || ImGui::IsKeyDown(ImGuiKey_LeftArrow) || ImGui::IsKeyDown(ImGuiKey_RightArrow);
			if (walk || ImGui::IsMouseDragging(ImGuiMouseButton_Right, 5.0f)) SetCamMode(CamMode::Free);
		}
		// the middle drag (or Alt + left drag) turns and tilts: the editor's left drag; here the left button alone draws the selection's box
		if (ImGui::IsMouseDown(ImGuiMouseButton_Middle) || (io.KeyAlt && ImGui::IsMouseDown(ImGuiMouseButton_Left)))
		{
			const auto [dx, dy] = GetInput().GetMouseDelta();
			m_Orbit.Rotate(-static_cast<float>(dx) * m_Orbit.MouseSensitivity, static_cast<float>(dy) * m_Orbit.MouseSensitivity);
		}
		// R/F tilt with the keyboard (R is the building's turn while one is being placed)
		if (m_Hand.Building.empty() && !io.KeyCtrl)
		{
			float tilt = 0.0f;
			if (ImGui::IsKeyDown(ImGuiKey_R)) tilt += 1.0f;
			if (ImGui::IsKeyDown(ImGuiKey_F)) tilt -= 1.0f;
			if (tilt != 0.0f) m_Orbit.Rotate(0.0f, tilt * kTiltKeySpeed * dt);
		}
	}

	void EditorApp::OrbitGlide(float dt)
	{
		if (!m_OrbitGlide) return;
		const float k = 1.0f - std::exp(-kGlideSharpness * dt);
		const glm::vec2 at(m_Orbit.Target.x, m_Orbit.Target.z), goal(m_OrbitGoal.x, m_OrbitGoal.z);
		const glm::vec2 next = glm::mix(at, goal, k);
		m_Orbit.Target.x = next.x;
		m_Orbit.Target.z = next.y;
		m_Orbit.Distance = glm::mix(m_Orbit.Distance, m_OrbitGoalDistance, k);
		const bool there = glm::distance(next, goal) < 0.05f && std::abs(m_Orbit.Distance - m_OrbitGoalDistance) < 0.05f;
		if (there) { m_Orbit.Target.x = goal.x; m_Orbit.Target.z = goal.y; m_Orbit.Distance = m_OrbitGoalDistance; m_OrbitGlide = false; }
		m_Orbit.KeepAboveGround();
	}

	void EditorApp::ColonyCameraAfter()
	{
		// the colony's tilt: never flat on the ground nor straight down
		m_Orbit.Pitch = std::clamp(m_Orbit.Pitch, kColonyMinPitch, kColonyMaxPitch);
		if (!m_World.IsBuilt() || !m_Orbit.Ground) return;
		// the camera never under a slope between it and what it looks at: the view is raised (up to 85 degrees), then brought nearer
		auto blocked = [&]()
		{
			const glm::vec3 eye = m_Orbit.GetPosition();
			for (int i = 2; i <= 16; ++i)
			{
				const float f = static_cast<float>(i) / 16.0f;
				const glm::vec3 p = glm::mix(m_Orbit.Target, eye, f);
				if (p.y < m_Orbit.Ground(p.x, p.z) + (i == 16 ? m_Orbit.CameraClearance : 0.3f)) return true;
			}
			return false;
		};
		for (int pass = 0; pass < 40 && blocked(); ++pass)
		{
			if (m_Orbit.Pitch < kColonyMaxPitch) m_Orbit.Pitch = std::min(m_Orbit.Pitch + 0.035f, kColonyMaxPitch);
			else m_Orbit.Distance = std::max(m_Orbit.Distance * 0.92f, m_Orbit.MinDistance);
		}
	}

	std::string EditorApp::CameraStatus() const
	{
		char where[160];
		std::snprintf(where, sizeof where, "; target %.1f %.1f %.1f; yaw %s pitch %s distance %.1f", static_cast<double>(m_Orbit.Target.x), static_cast<double>(m_Orbit.Target.y),
			static_cast<double>(m_Orbit.Target.z), Deg(m_Orbit.Yaw).c_str(), Deg(m_Orbit.Pitch).c_str(), static_cast<double>(m_Orbit.Distance));
		std::string mode = m_CamMode == CamMode::Follow ? "follow " + m_FollowMember : m_CamMode == CamMode::TopDown ? std::string("top") : std::string("free");
		if (m_OrbitGlide) mode += ", gliding";
		if (ColonyScreen() && m_ColonyPitchSet) mode += ", tilt chosen " + Deg(m_ColonyPitch);
		const std::string game = m_GameView.Active() ? "game camera on (" + m_GameView.Following() + ")" : std::string("game camera off");
		return (m_Player.IsActive() ? std::string("player camera") : "orbit camera " + mode) + "; " + game + where;
	}

	CommandResult EditorApp::ColonyCameraCommand(const std::vector<std::string>& a)
	{
		const std::string sub = a.size() > 1 ? a[1] : "status";
		if (sub == "status") return { true, CameraStatus() };
		if ((sub == "pitch" || sub == "yaw") && a.size() > 2)
		{
			OrbitTakeFromGameView();
			const float deg = static_cast<float>(std::atof(a[2].c_str()));
			if (sub == "yaw") m_Orbit.Yaw = glm::radians(deg);
			else m_Orbit.Pitch = ColonyScreen() ? std::clamp(glm::radians(deg), kColonyMinPitch, kColonyMaxPitch) : glm::radians(deg);
			if (ColonyScreen()) { m_ColonyPitch = m_Orbit.Pitch; m_ColonyPitchSet = true; ColonyCameraAfter(); }
			return { true, CameraStatus() };
		}
		if (sub == "look" && a.size() > 3) return ObserverLookAt({ static_cast<float>(std::atof(a[2].c_str())), static_cast<float>(std::atof(a[3].c_str())) });
		if (sub == "follow" && a.size() > 2)
		{
			if (a[2] == "off") { if (m_CamMode == CamMode::Follow) SetCamMode(CamMode::Free); return { true, "nobody followed" }; }
			std::string name;
			for (size_t i = 2; i < a.size(); ++i) name += (name.empty() ? "" : " ") + a[i];
			for (char& c : name) if (c == '_') c = ' ';
			return SetCamMode(CamMode::Follow, name);
		}
		return { false, "usage: colony camera [status] | pitch <deg> | yaw <deg> | look <x> <z> | follow <name>|off" };
	}
}
