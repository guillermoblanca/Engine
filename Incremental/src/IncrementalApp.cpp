// La isla que se hace sola: the incremental game in first person, a program of its own over the engine's libraries (GB_Core .. GB_Platform).
// Nothing of the colony (clans, jobs, diplomacy, the nomad map) is called or needed here.
//
// Usage: Incremental [--hidden] [--size=WxH] [--quality=low|medium|high] [--lang=es|en] [--data=<dir>]
//                    ["--exec=goto 0 12; look 0 -10; wait 30; screenshot out.png; quit"]
// The --exec commands (also the headless QA): goto <x> <z>, look <yaw> <pitch> (degrees), camera <x> <y> <z> <tx> <ty> <tz> (a free view; `walk`
// returns to the body), rings <open> [emerge 0..1], hud on|off, wait <frames>, screenshot <file.png>, status, quit. Answers and logs are English.
#include "FirstPerson.h"
#include "IslandData.h"
#include "ImGuiLayer.h"
#include "Lang.h"
#include "GB/Platform/Application.h"
#include "GB/Platform/EntryPoint.h"
#include "GB/Input/KeyCodes.h"
#include "GB/Log.h"
#include "GB/Renderer/Framebuffer.h"
#include "GB/Renderer/Renderer.h"
#include "GB/Renderer/TerrainGpu.h"
#include "GB/World/Terrain.h"
#include "GB/World/Water.h"
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#ifndef GB_ASSET_DIR
#define GB_ASSET_DIR "assets"
#endif

namespace GB::Incremental
{
	namespace
	{
		// Linear colour of a hex sRGB value of the palette (diseno-elementos.md section 2).
		glm::vec3 Hex(uint32_t rgb)
		{
			auto lin = [](uint32_t c) { const float s = static_cast<float>(c) / 255.0f; return s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f); };
			return { lin((rgb >> 16) & 0xFF), lin((rgb >> 8) & 0xFF), lin(rgb & 0xFF) };
		}
		ImVec4 HexUi(uint32_t rgb, float a = 1.0f)
		{
			return ImVec4(static_cast<float>((rgb >> 16) & 0xFF) / 255.0f, static_cast<float>((rgb >> 8) & 0xFF) / 255.0f, static_cast<float>(rgb & 0xFF) / 255.0f, a);
		}
		std::vector<std::string> Split(const std::string& s, char sep)
		{
			std::vector<std::string> out;
			std::string cur;
			for (char c : s)
			{
				if (c == sep) { out.push_back(cur); cur.clear(); }
				else cur += c;
			}
			out.push_back(cur);
			return out;
		}
		std::string Trim(const std::string& s)
		{
			const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
			return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
		}
	}

	class IncrementalApp : public Application
	{
	public:
		explicit IncrementalApp(const LaunchOptions& launch) : Application(MakeConfig(launch))
		{
			if (!IsValid()) return;
			const LaunchOptions& options = Options();
			m_DataDir = options.GetValue("data", std::string(GB_ASSET_DIR) + "/data/incremental");
			m_Content = LoadContent(m_DataDir);
			for (const std::string& e : m_Content.Errors) GB_CLIENT_WARN("incremental data: {}", e);
			GB_CLIENT_INFO("incremental data: {} rings, {} ages, {} goals from {}", m_Content.Island.Rings.size(), m_Content.Ages.size(),
				m_Content.Economy.Goals.size(), m_DataDir);
			m_Lang.Load(m_DataDir + "/lang", options.GetValue("lang", "es"));

			const std::string quality = options.GetValue("quality", "medium");
			const uint32_t msaa = quality == "low" ? 2 : 4, shadows = quality == "high" ? 4096 : quality == "low" ? 1024 : 2048;
			m_Renderer = std::make_unique<Renderer>(GetWindow()->GetWidth(), GetWindow()->GetHeight(), msaa, shadows);
			if (!m_Renderer->IsValid()) { GB_CLIENT_ERROR("Renderer could not be created"); Close(); return; }
			if (quality == "high") { m_Post.SSAO = 0.5f; }
			m_Post.Saturation = 1.06f;
			m_Post.Contrast = 1.04f;

			m_Ui = std::make_unique<Editor::ImGuiLayer>(*GetWindow(), "");
			ImGui::GetIO().FontGlobalScale = 1.35f;

			m_OpenRings = m_Content.Island.StartRings();
			BuildIsland();
			SetupSky();

			m_Player.Def = m_Content.Player;
			m_Player.Feet = { m_Content.Island.Spawn.x, 0.0f, m_Content.Island.Spawn.y };
			m_Player.Yaw = glm::radians(m_Content.Island.SpawnYawDegrees);
			m_Player.Pitch = glm::radians(-6.0f);
			m_Player.PlaceOnGround(World());

			for (const std::string& line : Split(options.GetValue("exec"), ';'))
				if (!Trim(line).empty()) m_Script.push_back(Trim(line));
		}

	protected:
		void OnUpdate(float dt) override
		{
			m_Dt = dt;
			m_Time += dt;
			RunScript();
			const IInputSource& in = GetInput();

			// the mouse is the look while it is captured: a click captures it, Esc lets it go
			GLFWwindow* native = GetWindow()->GetNative();
			const bool click = in.IsMouseDown(MouseButton::Left);
			if (click && !m_Captured && !Options().Hidden && !ImGui::GetIO().WantCaptureMouse)
			{
				glfwSetInputMode(native, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
				m_Captured = true;
				m_SkipLook = true;   // (the first delta after capturing jumps)
			}
			const bool esc = in.IsKeyDown(Key::Escape);
			if (esc && !m_EscWasDown && m_Captured)
			{
				glfwSetInputMode(native, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
				m_Captured = false;
			}
			m_EscWasDown = esc;

			if (m_Captured)
			{
				const auto [dx, dy] = in.GetMouseDelta();
				if (!m_SkipLook) m_Player.Look(-static_cast<float>(dx) * m_Player.Def.MouseSensitivity, -static_cast<float>(dy) * m_Player.Def.MouseSensitivity);
				m_SkipLook = false;
			}
			float forward = 0.0f, right = 0.0f;
			if (in.IsKeyDown(Key::W) || in.IsKeyDown(Key::Up)) forward += 1.0f;
			if (in.IsKeyDown(Key::S) || in.IsKeyDown(Key::Down)) forward -= 1.0f;
			if (in.IsKeyDown(Key::D) || in.IsKeyDown(Key::Right)) right += 1.0f;
			if (in.IsKeyDown(Key::A) || in.IsKeyDown(Key::Left)) right -= 1.0f;
			const bool run = in.IsKeyDown(Key::LeftShift) || in.IsKeyDown(Key::RightShift);
			const bool jump = in.IsKeyDown(Key::Space);
			m_Player.Step(forward, right, run, jump && !m_JumpWasDown, dt, World());
			m_JumpWasDown = jump;
		}

		void OnRender() override
		{
			const uint32_t w = GetWindow()->GetWidth(), h = GetWindow()->GetHeight();
			m_Renderer->Resize(w, h);
			Camera camera;
			if (m_FreeCamera) camera = m_Camera;
			else m_Player.Apply(camera);
			camera.FarPlane = 1500.0f;
			m_Scene.Env.Time = m_Time;
			m_Scene.Env.ShadowCenter = m_FreeCamera ? glm::vec3(0.0f) : m_Player.Feet;
			m_Scene.Env.ShadowRadius = m_FreeCamera ? 110.0f : 45.0f;
			m_Scene.Post = m_Post;
			m_Scene.Post.DeltaTime = m_Dt > 0.0f ? m_Dt : 1.0f / 60.0f;
			const auto t0 = std::chrono::steady_clock::now();
			m_Renderer->Render(m_Scene, camera);
			m_FrameMs = 0.9f * m_FrameMs + 0.1f * static_cast<float>(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());

			m_Ui->BeginFrame(m_Dt, w, h);
			if (m_Hud) DrawHud(w, h);
			m_Ui->EndFrame();

			if (!m_PendingShot.empty())
			{
				if (SaveBackbufferPNG(m_PendingShot.c_str(), w, h)) GB_CLIENT_INFO("screenshot: {}", m_PendingShot);
				else GB_CLIENT_ERROR("screenshot failed: {}", m_PendingShot);
				m_PendingShot.clear();
			}
		}

	private:
		static ApplicationConfig MakeConfig(const LaunchOptions& launch)
		{
			ApplicationConfig config;
			config.Launch = launch;
			config.Title = "La isla que se hace sola";
			config.Width = 1600;
			config.Height = 900;
			unsigned w = 0, h = 0;
			if (std::sscanf(launch.GetValue("size").c_str(), "%ux%u", &w, &h) == 2 && w > 0 && h > 0) { config.Width = w; config.Height = h; }
			config.CreateWindow = true;
			return config;
		}

		FirstPerson::World World() const
		{
			FirstPerson::World world;
			const Terrain* terrain = m_Terrain.get();
			const IslandDef* island = &m_Content.Island;
			const int rings = m_OpenRings;
			world.Ground = [terrain](float x, float z) { return terrain->GetSmoothHeight(x, z); };
			world.Walkable = [island, rings](float x, float z) { return island->Walkable(x, z, rings); };
			world.Inland = [](float x, float z) { const glm::vec2 p(x, z); const float l = glm::length(p); return l > 1e-4f ? -p / l : glm::vec2(0.0f); };
			world.SeaLevel = m_Content.Island.SeaLevel;
			return world;
		}

		// The ground of the island for the open rings (and the next one `emerge` of the way up), its materials and the sea around it.
		void BuildIsland(float emerge = 0.0f)
		{
			const IslandDef& island = m_Content.Island;
			const Heightmap ground = island.BuildHeightmap(m_OpenRings, emerge);
			HillParams recipe;
			recipe.ShoreSubdivision = 1;
			recipe.DetailThreshold = 0.05f;
			m_Terrain = Terrain::CreateFromHeightmap(ground, recipe, TerrainStyle::Meadow);

			// the materials: white sand on the beach and the sea bed, limestone where it is steep or high, sun-dried grass the rest
			const uint32_t n = ground.GetResolution();
			std::vector<float> sand(static_cast<size_t>(n) * n), rock(sand.size()), dry(sand.size());
			const float beach = island.Profile.BeachHeight;
			for (uint32_t j = 0; j < n; ++j)
				for (uint32_t i = 0; i < n; ++i)
				{
					const glm::vec2 p = ground.SamplePosition(i, j);
					const float hgt = ground.At(i, j);
					const glm::vec3 nrm = ground.GetNormal(p.x, p.y);
					const size_t k = static_cast<size_t>(j) * n + i;
					const float slope = 1.0f - nrm.y;
					sand[k] = 1.0f - glm::smoothstep(beach + 0.05f, beach + 0.55f, hgt);
					rock[k] = std::max(glm::smoothstep(0.05f, 0.16f, slope), glm::smoothstep(island.Profile.BeachHeight + island.Profile.Plateau + 0.9f,
						island.Profile.BeachHeight + island.Profile.Plateau + 1.8f, hgt));
				}
			// a partition (the weights sum to 1; the engine paints it as a weighted sum and takes the tints below): sand over rock over dry grass
			for (size_t k = 0; k < sand.size(); ++k)
			{
				rock[k] = rock[k] * (1.0f - sand[k]);
				dry[k] = std::max(0.0f, 1.0f - sand[k] - rock[k]);
			}
			std::vector<float> none(sand.size(), 0.0f);   // (a kind after Forest marks the set as a partition)
			m_Terrain->SetSurfaceLayers({ { SurfaceLayerKind::Dry, dry }, { SurfaceLayerKind::Rock, rock }, { SurfaceLayerKind::Sand, sand }, { SurfaceLayerKind::GrassWet, none } });
			const glm::vec3 sandTint = island.SandTint, rockTint = island.RockTint, dryTint = island.DryTint;
			m_Terrain->SetGroundTint([sandTint, rockTint, dryTint](float, float, SurfaceLayerKind kind)
			{
				return kind == SurfaceLayerKind::Sand ? sandTint : kind == SurfaceLayerKind::Rock ? rockTint : kind == SurfaceLayerKind::Dry ? dryTint : glm::vec3(1.0f);
			});
			m_TerrainGpu = std::make_unique<TerrainGpu>(*m_Terrain);
			// drawn by its macro colours (where the tints are) and the grain map, not the layers' own materials: those read as tiles and joints
			// at the scale of a body standing on the islet
			m_TerrainGpu->GetMaterial() = m_TerrainGpu->GetPlainMaterial();

			m_Scene.Objects.clear();
			m_TerrainGpu->AddToScene(m_Scene);

			if (!m_Sea)
			{
				m_Sea = std::make_unique<WaterSurface>(1400.0f, 320);
				m_Sea->Position = { 0.0f, island.SeaLevel, 0.0f };
				WaterParams& wp = m_Sea->Params;
				wp.ShallowColor = Hex(0x2FA8A0) * 0.85f;   // turquesa cala
				wp.DeepColor = Hex(0x14608A) * 0.45f;      // azul mar profundo
				wp.Clarity = 4.5f;
				wp.WaveHeight = 0.10f;
				wp.WaveLength = 9.0f;
				wp.Choppiness = 0.7f;
				wp.Foam = 0.8f;
				wp.FoamWidth = 0.5f;
				wp.Direction = { 0.6f, 1.0f };
			}
			m_Scene.Water.clear();
			m_Scene.Water.push_back(m_Sea.get());
		}

		// Mediterranean noon: a high warm sun, short bluish shadows, a deep blue sky, almost no haze (libro-de-arte.md 3).
		void SetupSky()
		{
			const float elevation = glm::radians(58.0f), azimuth = glm::radians(215.0f);
			m_Scene.Sun.Direction = glm::normalize(glm::vec3(std::cos(azimuth) * std::cos(elevation), -std::sin(elevation), std::sin(azimuth) * std::cos(elevation)));
			m_Scene.Sun.Color = { 1.0f, 0.95f, 0.86f };
			m_Scene.Sun.Intensity = 6.0f;
			m_Scene.Env.SkyTop = { 0.07f, 0.22f, 0.66f };
			m_Scene.Env.SkyHorizon = { 0.60f, 0.74f, 0.90f };
			m_Scene.Env.SkyGround = { 0.36f, 0.33f, 0.28f };
			m_Scene.Env.Intensity = 1.0f;
			m_Scene.Env.FogColor = { 0.66f, 0.78f, 0.92f };
			m_Scene.Env.FogDensity = 0.0012f;
			m_Scene.Env.FogHeightFalloff = 0.03f;
			m_Scene.Env.Exposure = 1.0f;
			m_Scene.Env.BloomThreshold = 1.6f;
			m_Scene.Env.BloomIntensity = 0.25f;
			m_Scene.Env.Vignette = 0.18f;
		}

		// The near goal: the first goal of the economy (Fase 2a counts what was brought; here nothing is yet).
		const GoalDef* CurrentGoal() const { return m_Content.Economy.Goals.empty() ? nullptr : &m_Content.Economy.Goals.front(); }

		void DrawHud(uint32_t w, uint32_t h)
		{
			const float W = static_cast<float>(w), H = static_cast<float>(h);
			const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings
				| ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
			ImGui::PushStyleColor(ImGuiCol_WindowBg, HexUi(0x10202C, 0.55f));
			ImGui::PushStyleColor(ImGuiCol_Text, HexUi(0xF7F3E8));
			ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.0f);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 8.0f));

			// top centre: the near goal, one line and a thin terracotta bar
			if (const GoalDef* goal = CurrentGoal())
			{
				const int have = 0;
				const std::string line = m_Lang.Text("{0}/{1} {2} - {3}", have, goal->Amount, m_Lang.Name("item", goal->Item), m_Lang.Name("goal", goal->Id));
				ImGui::SetNextWindowPos(ImVec2(W * 0.5f, 18.0f), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
				ImGui::Begin("##goal", nullptr, flags);
				ImGui::TextUnformatted(line.c_str());
				const ImVec2 at = ImGui::GetCursorScreenPos();
				const float barW = std::max(220.0f, ImGui::GetItemRectSize().x), fill = goal->Amount > 0 ? static_cast<float>(have) / static_cast<float>(goal->Amount) : 0.0f;
				ImGui::Dummy(ImVec2(barW, 5.0f));
				ImDrawList* dl = ImGui::GetWindowDrawList();
				dl->AddRectFilled(at, ImVec2(at.x + barW, at.y + 4.0f), ImGui::GetColorU32(HexUi(0xF7F3E8, 0.25f)), 2.0f);
				dl->AddRectFilled(at, ImVec2(at.x + barW * fill, at.y + 4.0f), ImGui::GetColorU32(HexUi(0xC05B2E)), 2.0f);
				ImGui::End();
			}

			// top left: the resources of the age (none yet: the first one)
			if (!m_Content.Ages.empty())
			{
				const AgeDef& age = m_Content.Ages.front();
				ImGui::SetNextWindowPos(ImVec2(18.0f, 18.0f), ImGuiCond_Always);
				ImGui::Begin("##res", nullptr, flags);
				ImGui::TextColored(HexUi(0xD9A83C), "%s", m_Lang.Name("age", age.Id).c_str());
				ImGui::Text("%s: 0", m_Lang.Name("item", age.Resource).c_str());
				ImGui::Text("%s: 0", m_Lang.Name("item", age.Product).c_str());
				ImGui::End();
			}
			// bottom left: the hint to capture the mouse
			if (!m_Captured && !Options().Hidden)
			{
				ImGui::SetNextWindowPos(ImVec2(18.0f, H - 18.0f), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
				ImGui::Begin("##hint", nullptr, flags);
				ImGui::TextUnformatted(m_Lang.Text("Click to look around - Esc frees the mouse").c_str());
				ImGui::End();
			}
			ImGui::PopStyleVar(3);
			ImGui::PopStyleColor(2);

			// centre: the crosshair, a small dot with a ring
			if (!m_FreeCamera)
			{
				ImDrawList* fg = ImGui::GetForegroundDrawList();
				const ImVec2 c(W * 0.5f, H * 0.5f);
				fg->AddCircle(c, 6.0f, ImGui::GetColorU32(HexUi(0xF7F3E8, 0.7f)), 20, 1.5f);
				fg->AddCircleFilled(c, 1.8f, ImGui::GetColorU32(HexUi(0xF7F3E8, 0.9f)));
			}
		}

		// The --exec script: one command per frame until a `wait`.
		void RunScript()
		{
			if (m_WaitFrames > 0) { --m_WaitFrames; return; }
			while (!m_Script.empty() && m_WaitFrames == 0)
			{
				const std::string line = m_Script.front();
				m_Script.pop_front();
				if (!Command(line)) { GB_CLIENT_ERROR("command failed: {}", line); SetExitCode(1); }
				if (!m_PendingShot.empty()) break;   // (taken at the end of this frame's render)
			}
		}

		bool Command(const std::string& line)
		{
			std::istringstream s(line);
			std::string cmd;
			s >> cmd;
			if (cmd == "goto")
			{
				float x = 0, z = 0;
				if (!(s >> x >> z)) return false;
				m_FreeCamera = false;
				m_Player.Feet = { x, 0.0f, z };
				m_Player.PlaceOnGround(World());
				return true;
			}
			if (cmd == "look")
			{
				float yaw = 0, pitch = 0;
				if (!(s >> yaw >> pitch)) return false;
				m_Player.Yaw = glm::radians(yaw);
				m_Player.Pitch = glm::radians(pitch);
				return true;
			}
			if (cmd == "camera")
			{
				glm::vec3 p, t;
				if (!(s >> p.x >> p.y >> p.z >> t.x >> t.y >> t.z)) return false;
				m_Camera = Camera();
				m_Camera.Position = p;
				m_Camera.Target = t;
				m_Camera.FovYDegrees = m_Player.Def.FovY;
				m_FreeCamera = true;
				return true;
			}
			if (cmd == "walk") { m_FreeCamera = false; return true; }
			if (cmd == "rings")
			{
				int open = 1;
				float emerge = 0.0f;
				if (!(s >> open)) return false;
				s >> emerge;
				m_OpenRings = std::clamp(open, 1, static_cast<int>(m_Content.Island.Rings.size()));
				BuildIsland(std::clamp(emerge, 0.0f, 1.0f));
				m_Player.PlaceOnGround(World());
				return true;
			}
			if (cmd == "hud")
			{
				std::string v;
				s >> v;
				m_Hud = v != "off";
				return true;
			}
			if (cmd == "wait") { int n = 1; s >> n; m_WaitFrames = std::max(0, n); return true; }
			if (cmd == "screenshot") { s >> m_PendingShot; return !m_PendingShot.empty(); }
			if (cmd == "status")
			{
				const GoalDef* goal = CurrentGoal();
				std::printf("status: rings=%d/%zu ring=%s pos=%.2f,%.2f,%.2f wading=%d goal=%s %d/%d frame_ms=%.2f\n", m_OpenRings, m_Content.Island.Rings.size(),
					m_Content.Island.Rings[static_cast<size_t>(m_OpenRings - 1)].Id.c_str(), static_cast<double>(m_Player.Feet.x), static_cast<double>(m_Player.Feet.y),
					static_cast<double>(m_Player.Feet.z), m_Player.Wading(World()) ? 1 : 0, goal ? goal->Id.c_str() : "-", 0, goal ? goal->Amount : 0, static_cast<double>(m_FrameMs));
				std::fflush(stdout);
				return true;
			}
			if (cmd == "quit") { Close(); return true; }
			return false;
		}

		std::string m_DataDir;
		Content m_Content;
		Editor::Lang m_Lang;
		std::unique_ptr<Renderer> m_Renderer;
		std::unique_ptr<Editor::ImGuiLayer> m_Ui;
		Scene m_Scene;
		PostSettings m_Post;
		std::unique_ptr<Terrain> m_Terrain;
		std::unique_ptr<TerrainGpu> m_TerrainGpu;
		std::unique_ptr<WaterSurface> m_Sea;
		FirstPerson m_Player;
		Camera m_Camera;
		bool m_FreeCamera = false;
		int m_OpenRings = 1;
		bool m_Hud = true;
		bool m_Captured = false, m_SkipLook = false, m_EscWasDown = false, m_JumpWasDown = false;
		float m_Dt = 0.0f, m_Time = 0.0f, m_FrameMs = 0.0f;
		std::deque<std::string> m_Script;
		int m_WaitFrames = 0;
		std::string m_PendingShot;
	};
}

GB::Application* GB::CreateApplication(const GB::LaunchOptions& options)
{
	return new GB::Incremental::IncrementalApp(options);
}
