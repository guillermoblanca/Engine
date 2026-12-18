// La isla que se hace sola: the incremental first-person game on GB Engine (branch `incremental`). Phase 0: the islet (ring 0) in first
// person with a minimal HUD and the content read from assets/data/incremental. No clan, no colony: this program links the engine's
// libraries (GB::GB) and calls none of the colony's systems.
//
// Usage: Incremental [--hidden --frames=N --screenshot=file.png] [--size=WxH] [--lang=es|en] [--content=DIR] [--quality=low|medium|high]
//        [--emerged=N] (rings above the sea, 1-6: for looking at the template)
//        [--cam=x,y,z,yawDeg,pitchDeg] (a fixed camera instead of the player's eyes, for captures)
// Keys: WASD move, Shift run, Space jump, mouse look, Esc pause (and Q to quit from the pause).
#include "GB.h"
#include "GB/Effects/Sky.h"
#include "GB/Game/CharacterController.h"
#include "GB/Visual/SceneVisuals.h"
#include "GB/Visual/VisualDefs.h"
#include "GB/World/Water/WaterPresets.h"
#include "ImGuiLayer.h"
#include "IncrementalData.h"
#include "IslandShape.h"
#include "Lang.h"
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace
{
	constexpr float kEyeHeight = 1.7f;   // diseno-elementos.md 1.4: the player's eye

	ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

	// "1600x900" or "1,2,3": the numbers between the separators (no sscanf: MSVC deprecates it)
	std::vector<float> ParseNumbers(const std::string& text)
	{
		std::vector<float> out;
		const char* p = text.c_str();
		while (*p)
		{
			char* end = nullptr;
			const float v = std::strtof(p, &end);
			if (end == p) { ++p; continue; }
			out.push_back(v);
			p = end;
		}
		return out;
	}

	struct NodeInstance
	{
		std::string Model;
		glm::vec3 Position{ 0.0f };
		float Radius = 0.5f;   // what the player cannot walk through
	};
}

class IncrementalApp : public GB::Application
{
public:
	explicit IncrementalApp(const GB::LaunchOptions& launch) : GB::Application(MakeConfig(launch))
	{
		if (!IsValid())
			return;
		const GB::LaunchOptions& options = Options();

		// content
		const std::string dir = options.GetValue("content", GB::Incremental::DefaultContentDir());
		if (const std::string error = m_Content.Load(dir); !error.empty())
		{
			GB_CLIENT_ERROR("Incremental: the content of {} does not load: {}", dir, error);
			SetExitCode(2);
			Close();
			return;
		}
		m_Lang.Load(dir + "/lang", options.GetValue("lang", "es"));
		GB_CLIENT_INFO("Incremental: content {} ({} rings, {} ages, {} machines, {} stations, {} goals)", dir, m_Content.Island.Rings.size(),
			m_Content.Ages.size(), m_Content.Machines.size(), m_Content.Stations.size(), m_Content.Econ.Goals.size());

		// renderer
		const std::string quality = options.GetValue("quality", "medium");
		const uint32_t msaa = quality == "low" ? 2u : 4u, shadows = quality == "high" ? 4096u : quality == "low" ? 1024u : 2048u;
		m_Renderer = std::make_unique<GB::Renderer>(GetWindow()->GetWidth(), GetWindow()->GetHeight(), msaa, shadows);
		if (!m_Renderer->IsValid())
		{
			GB_CLIENT_ERROR("Incremental: the renderer could not be created");
			SetExitCode(3);
			Close();
			return;
		}

		BuildIsland(std::atoi(options.GetValue("emerged", "1").c_str()));
		BuildNodes(dir);
		BuildSky();
		BuildPlayer();
		ParseFixedCamera(options.GetValue("cam"));

		m_ImGui = std::make_unique<GB::Editor::ImGuiLayer>(*GetWindow(), "");
		ImGuiStyle& style = ImGui::GetStyle();
		style.WindowRounding = 6.0f;
		style.WindowBorderSize = 0.0f;
		ImGui::GetIO().FontGlobalScale = std::max(1.0f, static_cast<float>(GetWindow()->GetHeight()) / 620.0f);
		if (!options.Hidden && !m_FixedCamera)
			SetCursorCaptured(true);
	}

protected:
	void OnUpdate(float dt) override
	{
		using GB::Key;
		m_Time += dt;
		const GB::IInputSource& input = GetInput();

		const bool esc = input.IsKeyDown(Key::Escape);
		if (esc && !m_EscWasDown)
		{
			m_Paused = !m_Paused;
			SetCursorCaptured(!m_Paused && !m_FixedCamera);
		}
		m_EscWasDown = esc;
		if (m_Paused)
		{
			if (input.IsKeyDown(Key::Q)) Close();
			return;
		}

		if (m_CursorCaptured)
		{
			const auto [dx, dy] = input.GetMouseDelta();
			m_Yaw -= static_cast<float>(dx) * m_MouseSensitivity;
			m_Pitch = std::clamp(m_Pitch - static_cast<float>(dy) * m_MouseSensitivity, -1.45f, 1.45f);
		}

		GB::CharacterInput in = m_FixedCamera ? GB::CharacterInput{} : GB::ReadCharacterInput(input, m_Yaw);
		m_Player.Step(in, m_World, dt);
		UpdateLookAt();
		UpdateFrameStats(dt);
	}

	void OnRender() override
	{
		const uint32_t w = GetWindow()->GetWidth(), h = GetWindow()->GetHeight();
		m_Renderer->Resize(w, h);
		const GB::Camera camera = BuildCamera();
		m_Scene.Env.ShadowCenter = m_Player.GetPosition();
		m_Scene.Post.DeltaTime = 1.0f / 60.0f;
		m_Renderer->Render(m_Scene, camera);

		m_ImGui->BeginFrame(1.0f / 60.0f, w, h);
		DrawHud(static_cast<float>(w), static_cast<float>(h));
		m_ImGui->EndFrame();
	}

private:
	static GB::ApplicationConfig MakeConfig(const GB::LaunchOptions& launch)
	{
		GB::ApplicationConfig config;
		config.Launch = launch;
		config.Title = "La isla que se hace sola";
		config.Width = 1600;
		config.Height = 900;
		const std::vector<float> size = ParseNumbers(launch.GetValue("size"));
		if (size.size() == 2 && size[0] >= 1.0f && size[1] >= 1.0f)
		{
			config.Width = static_cast<uint32_t>(size[0]);
			config.Height = static_cast<uint32_t>(size[1]);
		}
		config.CreateWindow = true;
		return config;
	}

	void BuildIsland(int emerged)
	{
		const GB::Incremental::IslandDesc& desc = m_Content.Island;
		m_Emerged = std::clamp(emerged, 1, static_cast<int>(desc.Rings.size()));
		m_Ground = GB::Incremental::BuildIslandGround(desc, m_Emerged);
		m_TerrainGpu = std::make_unique<GB::TerrainGpu>(*m_Ground.TerrainPtr);
		m_TerrainGpu->AddToScene(m_Scene);

		// the sea: the engine's sea look (a longer swell, bluer) on the body BuildSea found, and the horizon beyond the map
		GB::WaterLook look = GB::DefaultWaterLook();
		look.Sea.ShallowColor = { desc.SeaShallow[0], desc.SeaShallow[1], desc.SeaShallow[2] };   // island.json "sea": turquoise cove
		look.Sea.DeepColor = { desc.SeaDeep[0], desc.SeaDeep[1], desc.SeaDeep[2] };               // deep sea blue
		look.Sea.Clarity = desc.SeaClarity;
		m_Sea = GB::MakeLakeSurface(m_Ground.Water, look);
		if (m_Sea) m_Scene.Water.push_back(m_Sea.get());
		const float half = desc.Size * 0.5f;
		m_Horizon = GB::MakeSeaHorizonSurface(m_Ground.Water, { -half, -half }, { half, half }, 6000.0f, look);
		if (m_Horizon) m_Scene.Water.push_back(m_Horizon.get());
		GB_CLIENT_INFO("Incremental: island of {} rings emerged (coast at {:.0f} m), heights {:.1f} .. {:.1f} m", m_Emerged, m_Ground.LandRadius,
			m_Ground.TerrainPtr->GetHeightmap().GetMinHeight(), m_Ground.TerrainPtr->GetHeightmap().GetMaxHeight());
	}

	void BuildNodes(const std::string& dir)
	{
		const std::string error = GB::LoadVisualsFile(dir + "/visuals_incremental.json", m_Visuals);
		if (!error.empty())
			GB_CLIENT_ERROR("Incremental: visuals_incremental.json: {}", error);
		m_VisualCache = std::make_unique<GB::VisualCache>(m_Visuals);
		m_VisualCache->AssetDir = std::string(GB_ASSET_DIR);
		size_t placed = 0;
		for (const GB::Incremental::NodePlacement& n : m_Content.Island.Nodes)
		{
			const glm::vec3 pos(n.X, m_Ground.TerrainPtr->GetHeight(n.X, n.Z), n.Z);
			const glm::mat4 world = glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), pos), glm::radians(n.Yaw), glm::vec3(0, 1, 0)), glm::vec3(n.Scale));
			if (!m_VisualCache->AddModel(n.Model, 1.0f, 0, world, m_Scene))
			{
				GB_CLIENT_WARN("Incremental: node model '{}' is not in visuals_incremental.json", n.Model);
				continue;
			}
			++placed;
			const float radius = n.Model == "inc_pine" ? 0.35f * n.Scale : n.Model == "inc_rock" ? 1.0f * n.Scale : 0.0f;
			m_Nodes.push_back({ n.Model, pos, radius });
		}
		GB_CLIENT_INFO("Incremental: {} of {} nodes placed, {} scene objects", placed, m_Content.Island.Nodes.size(), m_Scene.Objects.size());
	}

	void BuildSky()
	{
		// libro-de-arte.md 3: high warm midday sun, short bluish shadows, deep blue sky; no northern haze
		GB::SkyDesc sky;
		sky.Hours = 11.5f;
		sky.SunAzimuthDegrees = 160.0f;
		sky.MaxElevationDegrees = 70.0f;
		sky.CloudCover = 0.1f;
		sky.Haze = 0.0f;
		const GB::SkyState st = GB::Sky::Compute(sky, m_Scene.Env, m_Scene.Sun);
		m_Scene.Env = st.Env;
		m_Scene.Sun = st.Sun;
		m_Scene.Env.FogDensity = 0.0008f;
		m_Scene.Env.ShadowRadius = 40.0f;
	}

	void BuildPlayer()
	{
		m_World = GB::MakeTerrainCharacterWorld(*m_Ground.TerrainPtr);
		for (const NodeInstance& n : m_Nodes)
			if (n.Radius > 0.0f) m_World.Obstacles.push_back({ { n.Position.x, n.Position.z }, n.Radius });
		const float half = m_Content.Island.Size * 0.5f - 2.0f;
		m_World.BoundsMin = { -half, -half };
		m_World.BoundsMax = { half, half };
		// first person: walking pace of a person, not of the colony's characters; wading only knee-deep (the sea is the edge)
		m_Player.Config.WalkSpeed = 3.4f;
		m_Player.Config.RunSpeed = 6.2f;
		m_Player.Config.Radius = 0.3f;
		m_Player.Config.MaxWadeDepth = 0.6f;
		m_Player.Config.TurnSharpness = 30.0f;
		m_Player.Config.MaxTurnRate = 40.0f;
		const GB::Incremental::IslandDesc& is = m_Content.Island;
		m_Yaw = glm::radians(is.SpawnYaw);
		m_Pitch = -0.05f;
		m_Player.SetPosition(m_World, is.SpawnX, is.SpawnZ, m_Yaw);
	}

	// --cam=x,y,z,yawDeg,pitchDeg: a fixed camera (captures, the art comparison shots)
	void ParseFixedCamera(const std::string& value)
	{
		if (value.empty()) return;
		const std::vector<float> v = ParseNumbers(value);
		if (v.size() != 5)
		{
			GB_CLIENT_WARN("Incremental: --cam wants x,y,z,yawDeg,pitchDeg (got '{}')", value);
			return;
		}
		m_FixedCamera = true;
		m_FixedPos = { v[0], v[1], v[2] };
		m_Yaw = glm::radians(v[3]);
		m_Pitch = glm::radians(v[4]);
	}

	glm::vec3 LookDirection() const
	{
		// yaw 0 looks toward -Z (the OrbitController convention ReadCharacterInput expects)
		return { -std::sin(m_Yaw) * std::cos(m_Pitch), std::sin(m_Pitch), -std::cos(m_Yaw) * std::cos(m_Pitch) };
	}

	glm::vec3 EyePosition() const
	{
		return m_FixedCamera ? m_FixedPos : m_Player.GetPosition() + glm::vec3(0.0f, kEyeHeight, 0.0f);
	}

	GB::Camera BuildCamera() const
	{
		GB::Camera camera;
		camera.Position = EyePosition();
		camera.Target = camera.Position + LookDirection();
		camera.FovYDegrees = m_FovY;
		camera.NearPlane = 0.05f;
		camera.FarPlane = 3000.0f;
		return camera;
	}

	void SetCursorCaptured(bool on)
	{
		m_CursorCaptured = on;
		if (GetWindow() && GetWindow()->GetNative())
			glfwSetInputMode(GetWindow()->GetNative(), GLFW_CURSOR, on ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
	}

	// What the crosshair is on: the nearest node within reach and close to the line of sight.
	void UpdateLookAt()
	{
		m_LookAt = -1;
		const glm::vec3 eye = EyePosition(), dir = LookDirection();
		float best = 1e9f;
		for (size_t i = 0; i < m_Nodes.size(); ++i)
		{
			const NodeInstance& n = m_Nodes[i];
			const glm::vec3 centre = n.Position + glm::vec3(0.0f, n.Model == "inc_pine" ? 1.2f : 0.5f, 0.0f);
			const glm::vec3 to = centre - eye;
			const float along = glm::dot(to, dir);
			if (along <= 0.0f || along > 4.0f) continue;
			const float off = glm::length(to - dir * along);
			if (off > std::max(n.Radius, 0.6f) + 0.4f) continue;
			if (along < best) { best = along; m_LookAt = static_cast<int>(i); }
		}
	}

	void UpdateFrameStats(float dt)
	{
		m_StatTime += dt;
		++m_StatFrames;
		if (m_StatTime >= 5.0f)
		{
			GB_CLIENT_INFO("Incremental: {:.1f} fps ({:.2f} ms/frame), {} scene objects", static_cast<float>(m_StatFrames) / m_StatTime,
				1000.0f * m_StatTime / static_cast<float>(m_StatFrames), m_Scene.Objects.size());
			m_StatTime = 0.0f;
			m_StatFrames = 0;
		}
	}

	std::string ResourceName(const std::string& id) const { return m_Lang.Name("resource", id, id == "log" ? "logs" : id + "s"); }

	// GDD 10: top left the age's resources (at most 4), top centre the near goal, the crosshair with what it is on, bottom right the load.
	void DrawHud(float w, float h)
	{
		ImDrawList* dl = ImGui::GetForegroundDrawList();
		const float s = ImGui::GetIO().FontGlobalScale;
		const ImU32 panel = Rgba(20, 28, 36, 150), text = Rgba(247, 243, 232), terracotta = Rgba(192, 91, 46), sea = Rgba(47, 168, 160);

		// resources (phase 0: the first age's, at zero)
		const char* resources[] = { "log", "plank" };
		float y = 14.0f * s;
		for (const char* r : resources)
		{
			const std::string line = m_Lang.Text(std::string(r) == "log" ? "Logs" : "Planks") + "   0";
			const ImVec2 size = ImGui::CalcTextSize(line.c_str());
			dl->AddRectFilled({ 14.0f * s, y - 4.0f * s }, { 14.0f * s + size.x + 20.0f * s, y + size.y + 4.0f * s }, panel, 5.0f * s);
			dl->AddText({ 24.0f * s, y }, text, line.c_str());
			y += size.y + 14.0f * s;
		}

		// the near goal: one line and a thin bar
		if (!m_Content.Econ.Goals.empty())
		{
			const GB::Incremental::Goal& g = m_Content.Econ.Goals.front();
			const std::string line = "0/" + std::to_string(g.Amount) + " " + ResourceName(g.Resource) + "  -  " + m_Lang.Name("goal", g.Id, g.Id);
			const ImVec2 size = ImGui::CalcTextSize(line.c_str());
			const float x0 = (w - size.x) * 0.5f - 18.0f * s, x1 = (w + size.x) * 0.5f + 18.0f * s, y0 = 12.0f * s;
			dl->AddRectFilled({ x0, y0 }, { x1, y0 + size.y + 18.0f * s }, panel, 6.0f * s);
			dl->AddText({ (w - size.x) * 0.5f, y0 + 6.0f * s }, text, line.c_str());
			dl->AddRectFilled({ x0 + 10.0f * s, y0 + size.y + 11.0f * s }, { x1 - 10.0f * s, y0 + size.y + 13.0f * s }, Rgba(255, 255, 255, 60));
		}

		// crosshair: a dot, a ring when it is on something, and the thing's name and action
		const ImVec2 c(w * 0.5f, h * 0.5f);
		if (m_LookAt >= 0)
		{
			dl->AddCircle(c, 9.0f * s, terracotta, 24, 2.0f * s);
			const NodeInstance& n = m_Nodes[static_cast<size_t>(m_LookAt)];
			const std::string label = n.Model == "inc_pine" ? m_Lang.Text("Pine") + "  -  " + m_Lang.Text("Chop")
				: n.Model == "inc_rock" ? m_Lang.Text("Limestone") : m_Lang.Text("Clearing") + "  -  " + m_Lang.Text("Drop here");
			const ImVec2 size = ImGui::CalcTextSize(label.c_str());
			dl->AddRectFilled({ c.x - size.x * 0.5f - 10.0f * s, c.y + 18.0f * s }, { c.x + size.x * 0.5f + 10.0f * s, c.y + 24.0f * s + size.y }, panel, 5.0f * s);
			dl->AddText({ c.x - size.x * 0.5f, c.y + 21.0f * s }, text, label.c_str());
		}
		dl->AddCircleFilled(c, 2.5f * s, text, 12);

		// the load (empty in phase 0)
		{
			const std::string line = "-";
			const ImVec2 size = ImGui::CalcTextSize(line.c_str());
			dl->AddRectFilled({ w - size.x - 40.0f * s, h - size.y - 30.0f * s }, { w - 14.0f * s, h - 14.0f * s }, panel, 5.0f * s);
			dl->AddText({ w - size.x - 27.0f * s, h - size.y - 22.0f * s }, sea, line.c_str());
		}

		if (m_Paused)
		{
			dl->AddRectFilled({ 0.0f, 0.0f }, { w, h }, Rgba(10, 20, 30, 120));
			const std::string a = m_Lang.Text("Paused"), b = m_Lang.Text("Esc: resume  -  Q: quit");
			const ImVec2 sa = ImGui::CalcTextSize(a.c_str()), sb = ImGui::CalcTextSize(b.c_str());
			dl->AddText({ (w - sa.x) * 0.5f, h * 0.45f }, text, a.c_str());
			dl->AddText({ (w - sb.x) * 0.5f, h * 0.45f + sa.y + 10.0f * s }, text, b.c_str());
		}
	}

	GB::Incremental::Content m_Content;
	GB::Editor::Lang m_Lang;
	std::unique_ptr<GB::Renderer> m_Renderer;
	GB::Scene m_Scene;
	GB::Incremental::IslandGround m_Ground;
	std::unique_ptr<GB::TerrainGpu> m_TerrainGpu;   // after m_Ground: destroyed before its terrain
	std::unique_ptr<GB::WaterSurface> m_Sea, m_Horizon;
	GB::VisualLibrary m_Visuals;
	std::unique_ptr<GB::VisualCache> m_VisualCache;   // after m_Visuals: destroyed before it
	std::vector<NodeInstance> m_Nodes;
	GB::CharacterController m_Player;
	GB::CharacterWorld m_World;
	std::unique_ptr<GB::Editor::ImGuiLayer> m_ImGui;
	int m_Emerged = 1;
	float m_Yaw = 0.0f, m_Pitch = 0.0f, m_FovY = 60.0f, m_MouseSensitivity = 0.0025f;
	bool m_FixedCamera = false;
	glm::vec3 m_FixedPos{ 0.0f };
	bool m_CursorCaptured = false, m_Paused = false, m_EscWasDown = false;
	int m_LookAt = -1;
	float m_Time = 0.0f, m_StatTime = 0.0f;
	int m_StatFrames = 0;
};

GB::Application* GB::CreateApplication(const GB::LaunchOptions& options)
{
	return new IncrementalApp(options);
}
