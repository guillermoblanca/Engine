// La isla que se hace sola: the incremental first-person game on GB Engine (branch `incremental`). The island of level design v2 (a climb
// from a closed cove, island.json) with its elements (elements.json, placed by layout.json in its zones; the cave mouths and the hitos'
// passes where island.json puts them; their moving parts move) in first person, and the manual loop of step 2 (Game.h, hands.json,
// propuesta-bucle-monedas.md): strike the pines until they fall, carry the logs down, sell them at the box for coins, buy hand perks with the
// coins, build the workbench, cut planks (worth more), build the improved bench, repair the house, make the axe, build the shed, plant the
// seeds on the stumps. No clan, no colony: this program links the engine's libraries (GB::GB) and calls none
// of the colony's systems.
//
// Usage: Incremental [--hidden --frames=N --screenshot=file.png] [--size=WxH] [--lang=es|en] [--content=DIR] [--quality=low|medium|high]
//        [--cam=x,y,z,yawDeg,pitchDeg] (a fixed camera instead of the player's eyes, for captures)
//        [--at=x,y,yawDeg] (the player starts there: plan metres, plan degrees as island.json's spawn)
//        [--state=felling|bench|panel] (a game state to start in, for the captures: pines in every state; the benches built, some coins; the perk panel)
//        [--element=id[,id...]] (only these elements, in a row on the showroom spot of island.json, the camera framing them: the captures)
//        [--view=yawDeg,pitchDeg] (with --element: the side it is looked at from; default 35,-16)
//        [--time=seconds] (the moving parts start this far into their cycle: a capture's pose)
//        [--stress=N] (N more pines and log piles round the showroom spot, for the 500-instance measure)
//        [--mute] (no sound)
// Keys: WASD move, Shift run, Space jump, mouse look, left button strike (hold to keep striking), E use, Tab upgrades, Esc pause (Q quits).
#include "GB.h"
#include "GB/Audio/AudioEngine.h"
#include "GB/Effects/Sky.h"
#include "GB/Game/CharacterController.h"
#include "GB/Visual/SceneVisuals.h"
#include "GB/Visual/VisualDefs.h"
#include "GB/World/Water/WaterPresets.h"
#include "Game.h"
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
#include <random>
#include <set>
#include <string>
#include <vector>

namespace
{
	using namespace GB::Incremental;

	constexpr float kEyeHeight = 1.7f;   // diseno-elementos.md 1.4: the player's eye
	constexpr float kPi = 3.14159265f;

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

	// An element standing on the island that the loop does not change: its label and its obstacle.
	struct PlacedElement
	{
		const Element* Def = nullptr;
		glm::vec3 Position{ 0.0f };
		float Scale = 1.0f;
	};

	// A part with a motion: added again every frame at Base * its motion.
	struct MovingPart
	{
		std::string Model;
		glm::mat4 Base{ 1.0f };
		Motion Move;
		float Fill = 1.0f;
		bool Running = true;   // false when jammed or without input (rule 7: still reads as stopped)
	};

	// A home pile (layout.json log_pile, plank_pile): its height follows the stock.
	struct Pile
	{
		const Element* Def = nullptr;
		glm::vec3 Position{ 0.0f };
		float Yaw = 0.0f;
		std::string Resource;
		int Full = 10;   // the stock at which it is drawn full
		bool Sale = false;   // the sell box (economy.json sale): drawn as it is
	};

	// An element that a goal's building replaces on its spot (the house of branches, until its repair is built).
	struct Replaced
	{
		const Element* Def = nullptr;
		glm::vec3 Position{ 0.0f };
		float Yaw = 0.0f;
		std::string Goal;
	};

	// What the crosshair is on.
	struct Target
	{
		enum class Kind { None, Node, Site, Pile, Static } What = Kind::None;
		int Index = -1;
		glm::vec3 Point{ 0.0f };   // where a strike lands (the chips)
	};

	// A chip flying off a strike.
	struct Chip
	{
		std::string Model;
		glm::vec3 Position{ 0.0f }, Velocity{ 0.0f }, Spin{ 0.0f }, Angles{ 0.0f };
		float Life = 0.0f;
	};

	// A short text rising from the crosshair ("+1 tablón", "¡x3!").
	struct Floater
	{
		std::string Text;
		ImU32 Colour = 0;
		float Life = 0.0f, Age = 0.0f;
		bool Big = false;
	};

	glm::mat4 ElementMatrix(const glm::vec3& pos, float yawDegrees, float scale)
	{
		return glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), pos), glm::radians(yawDegrees), glm::vec3(0, 1, 0)), glm::vec3(scale));
	}

	glm::mat4 PartMatrix(const glm::mat4& world, const ElementPart& part)
	{
		glm::mat4 at = glm::translate(world, part.Position);
		at = glm::rotate(at, glm::radians(part.Rotation.y), glm::vec3(0, 1, 0));
		at = glm::rotate(at, glm::radians(part.Rotation.x), glm::vec3(1, 0, 0));
		return glm::rotate(at, glm::radians(part.Rotation.z), glm::vec3(0, 0, 1));
	}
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
		const std::string dir = options.GetValue("content", DefaultContentDir());
		if (const std::string error = m_Content.Load(dir); !error.empty())
		{
			GB_CLIENT_ERROR("Incremental: the content of {} does not load: {}", dir, error);
			SetExitCode(2);
			Close();
			return;
		}
		m_Lang.Load(dir + "/lang", options.GetValue("lang", "es"));
		GB_CLIENT_INFO("Incremental: content {} ({} zones, {} ages, {} machines, {} stations, {} goals)", dir, m_Content.Island.Zones.size(),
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

		BuildIsland();
		m_Time = static_cast<float>(std::atof(options.GetValue("time", "0").c_str()));
		BuildElements(dir, options.GetValue("element"), std::atoi(options.GetValue("stress", "0").c_str()));
		BuildSky();
		BuildPlayer(options.GetValue("at"));
		ParseFixedCamera(options.GetValue("cam"));
		if (!m_Solo.empty()) FrameSolo(options.GetValue("view"));
		ApplyState(options.GetValue("state"));

		// sound: the engine's synthesized presets (no sound files yet): wind and birds, the strikes by material
		if (!options.Hidden && !options.HasFlag("mute"))
		{
			m_Audio = std::make_unique<GB::AudioEngine>();
			if (m_Audio->HasDevice())
			{
				GB::PlayParams ambient;
				ambient.BusId = GB::Bus::Ambient;
				ambient.Loop = true;
				ambient.Volume = 0.18f;
				ambient.FadeIn = 2.0f;
				m_Audio->Play("wind", ambient);
				ambient.Volume = 0.25f;
				m_Audio->Play("birds", ambient);
			}
		}

		m_ImGui = std::make_unique<GB::Editor::ImGuiLayer>(*GetWindow(), "");
		ImGuiStyle& style = ImGui::GetStyle();
		style.WindowRounding = 6.0f;
		style.WindowBorderSize = 0.0f;
		// diseno-elementos.md 3.7: a clear type, big numbers (Roboto, Apache 2.0, from Dear ImGui's misc/fonts; Latin-1 in its default ranges)
		const float uiScale = std::max(1.0f, static_cast<float>(GetWindow()->GetHeight()) / 620.0f);
		const std::string font = dir + "/fonts/Roboto-Medium.ttf";
		m_FontBig = nullptr;
		if (ImGui::GetIO().Fonts->AddFontFromFileTTF(font.c_str(), std::round(15.0f * uiScale)) == nullptr)
		{
			GB_CLIENT_WARN("Incremental: font {} not found, the default one is used", font);
			ImGui::GetIO().FontGlobalScale = uiScale;
		}
		else
			m_FontBig = ImGui::GetIO().Fonts->AddFontFromFileTTF(font.c_str(), std::round(24.0f * uiScale));
		m_UiScale = uiScale;
		if (!options.Hidden && !m_FixedCamera && !m_Panel)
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
			if (m_Panel) m_Panel = false;
			else m_Paused = !m_Paused;
			SetCursorCaptured(!m_Paused && !m_Panel && !m_FixedCamera);
		}
		m_EscWasDown = esc;
		if (m_Paused)
		{
			if (input.IsKeyDown(Key::Q)) Close();
			return;
		}
		const bool tab = input.IsKeyDown(Key::Tab);
		if (tab && !m_TabWasDown && m_Solo.empty())
		{
			m_Panel = !m_Panel;
			SetCursorCaptured(!m_Panel && !m_FixedCamera);
		}
		m_TabWasDown = tab;

		if (m_CursorCaptured)
		{
			const auto [dx, dy] = input.GetMouseDelta();
			m_Yaw -= static_cast<float>(dx) * m_MouseSensitivity;
			m_Pitch = std::clamp(m_Pitch - static_cast<float>(dy) * m_MouseSensitivity, -1.45f, 1.45f);
		}

		// instrucciones 2026-12-18 section 1: walking 4.0, running 6.5, carrying 3.2 m/s (the load slows the run too)
		const bool carrying = m_Game.CarriedLogs > 0;
		const HandStats stats = m_Game.Stats();   // Paso ligero and Espalda firme
		m_Player.Config.WalkSpeed = carrying ? stats.Carry : stats.Walk;
		m_Player.Config.RunSpeed = carrying ? stats.Carry : stats.Run;
		GB::CharacterInput in = (m_FixedCamera || m_Panel) ? GB::CharacterInput{} : GB::ReadCharacterInput(input, m_Yaw);
		UpdateObstacles();
		m_Player.Step(in, m_World, dt);

		const int sitesBuilt = BuiltCount();
		m_Game.Tick(dt);
		UpdateLookAt();
		if (!m_Panel && !m_FixedCamera && m_Solo.empty())
		{
			UpdateStrikes(input, dt);
			const bool e = input.IsKeyDown(Key::E);
			if (e && !m_EWasDown) Use();
			m_EWasDown = e;
		}
		if (BuiltCount() > sitesBuilt) OnBuilt();
		UpdateEffects(dt);
		UpdateFrameStats(dt);
	}

	void OnRender() override
	{
		const uint32_t w = GetWindow()->GetWidth(), h = GetWindow()->GetHeight();
		m_Renderer->Resize(w, h);
		const GB::Camera camera = BuildCamera();
		UpdateSceneObjects();
		m_Scene.Env.ShadowCenter = m_FixedCamera ? m_ShadowCenter : m_Player.GetPosition();
		m_Scene.Post.DeltaTime = 1.0f / 60.0f;
		m_Renderer->Render(m_Scene, camera);

		m_ImGui->BeginFrame(1.0f / 60.0f, w, h);
		if (m_Solo.empty())   // (the validation captures show the element alone)
		{
			DrawHud(static_cast<float>(w), static_cast<float>(h));
			if (m_Panel) DrawPerkPanel(static_cast<float>(w), static_cast<float>(h));
		}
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

	void BuildIsland()
	{
		const IslandDesc& desc = m_Content.Island;
		m_Ground = BuildIslandGround(desc);
		m_TerrainGpu = std::make_unique<GB::TerrainGpu>(*m_Ground.TerrainPtr);
		m_TerrainGpu->AddToScene(m_Scene);

		// the sea: the engine's sea look (a longer swell, bluer) on the body BuildSea found, and the horizon beyond the map
		GB::WaterLook look = GB::DefaultWaterLook();
		look.Sea.ShallowColor = { desc.SeaShallow[0], desc.SeaShallow[1], desc.SeaShallow[2] };   // island.json "sea": turquoise cove
		look.Sea.DeepColor = { desc.SeaDeep[0], desc.SeaDeep[1], desc.SeaDeep[2] };               // deep sea blue
		look.Sea.Clarity = desc.SeaClarity;
		m_Sea = GB::MakeLakeSurface(m_Ground.Water, look);
		if (m_Sea) m_Scene.Water.push_back(m_Sea.get());
		const GB::Heightmap& hm = m_Ground.TerrainPtr->GetHeightmap();
		m_Horizon = GB::MakeSeaHorizonSurface(m_Ground.Water, hm.GetMin(), hm.GetMax(), 6000.0f, look);
		if (m_Horizon) m_Scene.Water.push_back(m_Horizon.get());
		GB_CLIENT_INFO("Incremental: island v2 of {} zones and {} paths, {} m at {} samples, heights {:.1f} .. {:.1f} m", desc.Zones.size(), desc.Paths.size(),
			desc.Size, desc.Resolution, hm.GetMinHeight(), hm.GetMaxHeight());
	}

	float GroundAt(glm::vec2 xz) const { return m_Ground.TerrainPtr->GetHeight(xz.x, xz.y); }

	// Whether the loop owns this element (a node, a goal's site or a home pile): drawn every frame from the game's state.
	bool IsInteractive(const std::string& element) const
	{
		if (m_Content.Hand.FindNode(element) || element == "log_pile" || element == "plank_pile" || element == m_Content.Econ.SaleElement) return true;
		for (const Goal& g : m_Content.Econ.Goals) if (g.Unlocks == element || g.Replaces == element) return true;
		return false;
	}

	void BuildElements(const std::string& dir, const std::string& solo, int stress)
	{
		const std::string error = GB::LoadVisualsFile(dir + "/visuals_incremental.json", m_Visuals);
		if (!error.empty())
			GB_CLIENT_ERROR("Incremental: visuals_incremental.json: {}", error);
		m_VisualCache = std::make_unique<GB::VisualCache>(m_Visuals);
		m_VisualCache->AssetDir = std::string(GB_ASSET_DIR);

		std::vector<Placement> placements;
		if (!solo.empty())
		{
			// --element: the elements asked for, side by side along X on the showroom spot, nothing else
			const glm::vec2 room = PlanToWorld(m_Content.Island.Showroom);
			float width = 0.0f;
			for (size_t a = 0, b; a <= solo.size(); a = b + 1)
			{
				b = std::min(solo.find(',', a), solo.size());
				const std::string id = solo.substr(a, b - a);
				const Element* e = m_Content.FindElement(id);
				if (!e) { GB_CLIENT_WARN("Incremental: --element {} is not in elements.json", id); continue; }
				m_Solo.push_back(e);
				width += e->Footprint.x + 1.5f;
			}
			float x = -width * 0.5f;
			for (const Element* e : m_Solo)
			{
				x += (e->Footprint.x + 1.5f) * 0.5f;
				placements.push_back({ e->Id, "", room.x + x, room.y, 0.0f, 1.0f, -1.0f });
				x += (e->Footprint.x + 1.5f) * 0.5f;
			}
		}
		else
		{
			placements = m_Content.Layout;
			AddFeatures(placements);
			// the loop: the nodes and the goals' sites become the game's, the home piles follow its stock
			m_Game.Start(m_Content, placements);
		}
		for (int i = 0; i < stress; ++i)
		{
			// golden-angle scatter round the showroom spot (the flat forest)
			const glm::vec2 room = PlanToWorld(m_Content.Island.Showroom);
			const float r = 2.0f + 12.0f * std::sqrt((static_cast<float>(i) + 0.5f) / static_cast<float>(stress)), a = 2.3999632f * static_cast<float>(i);
			placements.push_back({ i % 2 == 0 ? "pine" : "log_pile", "stress", room.x + r * std::cos(a), room.y + r * std::sin(a), glm::degrees(a), 1.0f, 1.0f });
		}

		size_t placed = 0;
		for (const Placement& p : placements)
		{
			const Element* e = m_Content.FindElement(p.Element);
			if (!e) continue;
			const glm::vec3 pos(p.X, GroundAt({ p.X, p.Z }), p.Z);
			if (m_Solo.empty() && p.Zone != "stress" && IsInteractive(p.Element))
			{
				if (p.Element == "log_pile") m_Piles.push_back({ e, pos, p.Yaw, m_Content.Hand.CutResource, 10, false });
				if (p.Element == "plank_pile") m_Piles.push_back({ e, pos, p.Yaw, m_Content.Hand.CutOutput, 60, false });
				if (p.Element == m_Content.Econ.SaleElement) m_Piles.push_back({ e, pos, p.Yaw, "", 1, true });
				for (const Goal& g : m_Content.Econ.Goals)
					if (g.Replaces == p.Element) m_Replaced.push_back({ e, pos, p.Yaw, g.Id });
				++placed;
				continue;
			}
			const glm::mat4 world = ElementMatrix(pos, p.Yaw, p.Scale);
			for (const ElementPart& part : e->Parts)
			{
				const glm::mat4 at = PartMatrix(world, part);
				const float fill = p.Fill >= 0.0f ? p.Fill : part.Fill;
				if (!part.Move.Type.empty())
				{
					m_Moving.push_back({ part.Model, at, part.Move, fill, true });
					continue;
				}
				if (!m_VisualCache->AddModel(part.Model, fill, 0, at, m_Scene))
					GB_CLIENT_WARN("Incremental: model '{}' of {} is not in visuals_incremental.json", part.Model, e->Id);
			}
			m_Placed.push_back({ e, pos, p.Scale });
			++placed;
		}
		m_StaticObjects = m_Scene.Objects.size();
		GB_CLIENT_INFO("Incremental: {} elements placed, {} static scene objects, {} moving parts; the loop: {} nodes, {} sites, {} piles", placed, m_StaticObjects,
			m_Moving.size(), m_Game.Nodes.size(), m_Game.Sites.size(), m_Piles.size());
	}

	// The cave mouths and the hitos' passes stand where island.json puts them, closed (step 3 opens them when the hito is bought).
	// facing: plan degrees from +x toward +y; an element's front is its local +Z.
	void AddFeatures(std::vector<Placement>& out) const
	{
		auto yawOf = [](float facing) { const float f = glm::radians(facing); return glm::degrees(std::atan2(std::cos(f), -std::sin(f))); };
		auto add = [&](const char* element, const Feature& f, glm::vec2 offset)
		{
			if (!m_Content.FindElement(element)) return;
			const float f0 = glm::radians(f.Facing);
			const glm::vec2 dir{ std::cos(f0), std::sin(f0) }, side{ -dir.y, dir.x };
			const glm::vec2 w = PlanToWorld(f.At + dir * offset.y + side * offset.x);
			out.push_back({ element, "", w.x, w.y, yawOf(f.Facing), 1.0f, -1.0f });
		};
		for (const Feature& c : m_Content.Island.Caves) add("cave_mouth", c, { 0.0f, 0.0f });
		// a hito may close more than one pass (hito 2: the cave and the vega path); its pillar stands at the first
		std::set<std::string> pillars;
		for (const Feature& p : m_Content.Island.Passes)
		{
			add("rubble_pass", p, { 0.0f, 0.0f });
			if (pillars.insert(p.Id).second) add("hito_pillar", p, { 2.6f, 1.2f });
		}
	}

	// --state: a game state to start in, for the captures (the stretches of the loop without playing them)
	void ApplyState(const std::string& state)
	{
		if (state.empty() || !m_Solo.empty()) return;
		Game& g = m_Game;
		if (state == "felling")
		{
			// the shelf's pines in every state: struck, falling, fallen, stump, sprout, young; a log in the arms
			int k = 0;
			for (NodeInstance& n : g.Nodes)
			{
				if (n.Zone != "arbolitos" || n.Element != "pine") continue;
				switch (k++)
				{
				case 0: n.Health *= 0.4f; break;
				case 1: n.State = NodeState::Falling; n.Timer = m_Content.Hand.FallSeconds * 0.45f; n.Lying = 1; break;
				case 2: n.State = NodeState::Fallen; n.Lying = 1; break;
				case 3: n.State = NodeState::Stump; break;
				case 4: n.State = NodeState::Sprout; break;
				case 5: n.State = NodeState::Young; n.Timer = m_Content.Hand.YoungSeconds * 0.5f; break;
				default: break;
				}
			}
			g.CarriedLogs = 1;
			g.Stock["seed"] = 2;
		}
		else if (state == "bench" || state == "panel")
		{
			for (size_t i = 0; i < g.Sites.size() && i < 2; ++i) { g.Sites[i].Built = true; g.Sites[i].Delivered = g.Sites[i].Target->Amount; }
			if (g.Sites.size() > 2) g.Sites[2].Delivered = 12;
			g.Stock[m_Content.Hand.CutResource] = 6;
			g.Stock[m_Content.Hand.CutOutput] = 18;
			g.Stock["coin"] = state == "panel" ? 40 : 14;
			g.CoinsEarned = 60;
			g.Stock["seed"] = 4;
			g.PerkLevel["strong_arm"] = 1;
			g.Trade = "strength";
			if (state == "panel") m_Panel = true;
		}
		else
			GB_CLIENT_WARN("Incremental: unknown --state '{}' (felling, bench, panel)", state);
	}

	// ---- the scene every frame: the static objects, then the moving parts, the loop's things, the chips and the hand

	void AddElement(const Element& e, const glm::mat4& world, float fill, bool running)
	{
		for (const ElementPart& part : e.Parts)
		{
			glm::mat4 at = PartMatrix(world, part);
			if (!part.Move.Type.empty()) at = at * MotionMatrix(part.Move, m_Time, running);
			m_VisualCache->AddModel(part.Model, fill >= 0.0f ? fill : part.Fill, 0, at, m_Scene);
		}
	}

	void AddElement(const std::string& id, const glm::mat4& world, float fill = -1.0f, bool running = true)
	{
		if (const Element* e = m_Content.FindElement(id)) AddElement(*e, world, fill, running);
	}

	glm::vec3 NodeBase(const NodeInstance& n) const { return { n.At.x, GroundAt(n.At), n.At.y }; }
	glm::vec3 FallDirection(const NodeInstance& n) const { return { -std::sin(n.FallYaw), 0.0f, -std::cos(n.FallYaw) }; }
	// where the felled pine's log lies: along its fall, a little beyond its trunk's middle
	glm::vec3 LogPosition(const NodeInstance& n) const
	{
		const glm::vec3 p = NodeBase(n) + FallDirection(n) * (2.2f * n.Scale);
		return { p.x, GroundAt({ p.x, p.z }), p.z };
	}

	void UpdateSceneObjects()
	{
		m_Scene.Objects.resize(m_StaticObjects);
		for (const MovingPart& m : m_Moving)
			m_VisualCache->AddModel(m.Model, m.Fill, 0, m.Base * MotionMatrix(m.Move, m_Time, m.Running), m_Scene);
		if (!m_Solo.empty()) return;

		const Hands& hands = m_Content.Hand;
		for (const NodeInstance& n : m_Game.Nodes)
		{
			const glm::vec3 base = NodeBase(n);
			const glm::vec3 fall = FallDirection(n), axis = glm::normalize(glm::cross(glm::vec3(0, 1, 0), fall));
			switch (n.State)
			{
			case NodeState::Standing:
			{
				// the strike's shake: a short wobble about the base, away from the player
				const float wobble = n.Shake > 0.0f ? std::sin(n.Shake * 45.0f) * 0.05f * (n.Shake / 0.25f) : 0.0f;
				const glm::mat4 world = glm::rotate(glm::translate(glm::mat4(1.0f), base), wobble, axis);
				AddElement(n.Element, glm::scale(glm::rotate(world, glm::radians(n.Yaw), glm::vec3(0, 1, 0)), glm::vec3(n.Scale)));
				break;
			}
			case NodeState::Falling:
			{
				// it falls whole, faster and faster, about its base (sistema-golpes.md 1: the tree creaks and falls whole)
				const float t = std::clamp(1.0f - n.Timer / std::max(hands.FallSeconds, 0.01f), 0.0f, 1.0f);
				const glm::mat4 world = glm::rotate(glm::translate(glm::mat4(1.0f), base), 0.5f * kPi * t * t, axis);
				AddElement(n.Element, glm::scale(glm::rotate(world, glm::radians(n.Yaw), glm::vec3(0, 1, 0)), glm::vec3(n.Scale)));
				break;
			}
			case NodeState::Fallen:
			case NodeState::Stump:
				AddElement("pine_stump", ElementMatrix(base, n.Yaw, std::max(n.Scale, 0.6f)));
				for (int i = 0; i < n.Lying; ++i)
				{
					const glm::vec3 at = LogPosition(n) + axis * (0.35f * static_cast<float>(i));
					AddElement("log_lying", ElementMatrix(at, glm::degrees(std::atan2(fall.x, fall.z)), 1.0f));
				}
				break;
			case NodeState::Sprout:
				AddElement("pine_stump", ElementMatrix(base, n.Yaw, std::max(n.Scale, 0.6f)));
				AddElement("pine_sprout", ElementMatrix(base + glm::vec3(0.45f, 0.0f, 0.2f), n.Yaw, 0.6f + 0.4f * n.Timer / hands.SproutSeconds));
				break;
			case NodeState::Young:
				AddElement("pine_young", ElementMatrix(base + glm::vec3(0.45f, 0.0f, 0.2f), n.Yaw, 0.55f + 0.45f * n.Timer / hands.YoungSeconds));
				break;
			}
		}

		for (const Replaced& r : m_Replaced)
			if (!m_Game.Built(r.Goal)) AddElement(*r.Def, ElementMatrix(r.Position, r.Yaw, 1.0f), -1.0f, true);

		for (const SiteInstance& s : m_Game.Sites)
		{
			const glm::vec3 base(s.At.x, GroundAt(s.At), s.At.y);
			if (s.Built)
			{
				AddElement(*s.Def, ElementMatrix(base, s.Yaw, 1.0f), -1.0f, true);
				continue;
			}
			if (!s.Target->Replaces.empty()) continue;   // the old building stands there until the new one is built
			// a site: the stakes, and the building rising as it is delivered (instrucciones 4: the work grows by phases)
			const float stakes = std::max(s.Def->Footprint.x, s.Def->Footprint.y) / 2.4f;
			AddElement("pile_marker", ElementMatrix(base, s.Yaw, stakes));
			if (s.Delivered > 0)
			{
				const float phase = std::ceil(4.0f * static_cast<float>(s.Delivered) / static_cast<float>(s.Target->Amount)) / 4.0f;
				const glm::mat4 world = glm::scale(ElementMatrix(base, s.Yaw, 1.0f), glm::vec3(1.0f, std::max(0.12f, phase * 0.85f), 1.0f));
				AddElement(*s.Def, world, -1.0f, false);
			}
		}

		for (const Pile& p : m_Piles)
		{
			if (p.Sale) { AddElement(*p.Def, ElementMatrix(p.Position, p.Yaw, 1.0f), -1.0f, true); continue; }
			const float fill = std::clamp(static_cast<float>(m_Game.Count(p.Resource)) / static_cast<float>(p.Full), 0.0f, 1.0f);
			AddElement(*p.Def, ElementMatrix(p.Position, p.Yaw, 1.0f), fill, true);
		}

		for (const Chip& c : m_Chips)
		{
			glm::mat4 m = glm::translate(glm::mat4(1.0f), c.Position);
			m = glm::rotate(m, c.Angles.x, glm::vec3(1, 0, 0));
			m = glm::rotate(m, c.Angles.y, glm::vec3(0, 1, 0));
			m_VisualCache->AddModel(c.Model, 1.0f, 0, m, m_Scene);
		}

		if (!m_FixedCamera) AddHand();
	}

	// The hand in first person (instrucciones 6: a rigid piece animated by curves): the fist, or the tool in it, swinging with each strike.
	void AddHand()
	{
		const glm::vec3 f = LookDirection();
		const glm::vec3 r = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0)));
		const glm::vec3 u = glm::cross(r, f);
		glm::mat4 frame(1.0f);
		frame[0] = glm::vec4(r, 0.0f);
		frame[1] = glm::vec4(u, 0.0f);
		frame[2] = glm::vec4(-f, 0.0f);
		const float bob = m_Game.CarriedLogs > 0 ? -0.08f : 0.0f;
		frame[3] = glm::vec4(EyePosition() + r * 0.24f + u * (-0.27f + bob) + f * 0.42f, 1.0f);

		// the swing: from raised (rest) down through the strike and back
		const float s = m_SwingTime;
		float angle = 18.0f;
		if (s < 0.07f) angle = 18.0f - 60.0f * (s / 0.07f);
		else if (s < 0.32f) angle = -42.0f + 60.0f * ((s - 0.07f) / 0.25f);
		const glm::mat4 hand = glm::scale(glm::rotate(frame, glm::radians(angle), glm::vec3(1, 0, 0)), glm::vec3(0.8f));
		m_VisualCache->AddModel("inc_hand", 1.0f, 0, hand, m_Scene);
		const Tool& tool = m_Game.HeldTool();
		if (!tool.Element.empty())
		{
			// the handle in the fist, the head up and a little forward
			glm::mat4 held = glm::translate(hand, glm::vec3(0.0f, 0.01f, -0.06f));
			held = glm::rotate(held, glm::radians(-50.0f), glm::vec3(1, 0, 0));
			held = glm::scale(held, glm::vec3(0.45f));
			held = glm::translate(held, glm::vec3(0.0f, -0.22f, 0.0f));
			AddElement(tool.Element, held);
		}
		if (m_Game.CarriedLogs > 0)
		{
			// the log on the shoulder, across the view's lower edge
			// the log on the shoulder: along the view, in the lower right corner
			glm::mat4 log = glm::translate(frame, glm::vec3(0.1f, -0.02f, 0.3f));
			log = glm::rotate(log, glm::radians(-6.0f), glm::vec3(0, 1, 0));
			AddElement("log_lying", glm::scale(log, glm::vec3(0.6f)));
		}
	}

	// ---- the player

	void BuildPlayer(const std::string& at)
	{
		m_World = GB::MakeTerrainCharacterWorld(*m_Ground.TerrainPtr);
		for (const PlacedElement& p : m_Placed)
			if (p.Def->Obstacle > 0.0f) m_World.Obstacles.push_back({ { p.Position.x, p.Position.z }, p.Def->Obstacle * p.Scale });
		m_StaticObstacles = m_World.Obstacles;
		const GB::Heightmap& hm = m_Ground.TerrainPtr->GetHeightmap();
		m_World.BoundsMin = hm.GetMin() + glm::vec2(2.0f);
		m_World.BoundsMax = hm.GetMax() - glm::vec2(2.0f);
		// first person: walking pace of a person, not of the colony's characters; wading only knee-deep (the sea is the edge)
		m_Player.Config.WalkSpeed = 3.4f;
		m_Player.Config.RunSpeed = 6.2f;
		m_Player.Config.Radius = 0.3f;
		m_Player.Config.MaxWadeDepth = 0.6f;
		m_Player.Config.TurnSharpness = 30.0f;
		m_Player.Config.MaxTurnRate = 40.0f;
		const IslandDesc& is = m_Content.Island;
		glm::vec2 spawn{ is.SpawnX, is.SpawnY };
		float yaw = is.SpawnYaw;
		if (const std::vector<float> v = ParseNumbers(at); v.size() == 3) { spawn = { v[0], v[1] }; yaw = v[2]; }
		m_Yaw = glm::radians(yaw);
		m_Pitch = -0.05f;
		const glm::vec2 w = PlanToWorld(spawn);
		UpdateObstacles();
		m_Player.SetPosition(m_World, w.x, w.y, m_Yaw);
	}

	// the static obstacles and the loop's: standing and young pines, the veins, the built sites
	void UpdateObstacles()
	{
		m_World.Obstacles = m_StaticObstacles;
		for (const NodeInstance& n : m_Game.Nodes)
		{
			const Element* e = m_Content.FindElement(n.Element);
			if (!e || e->Obstacle <= 0.0f) continue;
			if (n.State == NodeState::Standing || n.State == NodeState::Young) m_World.Obstacles.push_back({ n.At, e->Obstacle * n.Scale });
		}
		for (const SiteInstance& s : m_Game.Sites)
			if (s.Built && s.Def->Obstacle > 0.0f) m_World.Obstacles.push_back({ s.At, s.Def->Obstacle });
		for (const Replaced& r : m_Replaced)
			if (!m_Game.Built(r.Goal) && r.Def->Obstacle > 0.0f) m_World.Obstacles.push_back({ { r.Position.x, r.Position.z }, r.Def->Obstacle });
		for (const Pile& p : m_Piles)
			if (p.Sale && p.Def->Obstacle > 0.0f) m_World.Obstacles.push_back({ { p.Position.x, p.Position.z }, p.Def->Obstacle });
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
		m_ShadowCenter = m_FixedPos;
		m_Yaw = glm::radians(v[3]);
		m_Pitch = glm::radians(v[4]);
	}

	// --element: a three-quarter view of the row, far enough to hold it whole
	void FrameSolo(const std::string& view)
	{
		float width = 0.0f, height = 0.0f, depth = 0.0f;
		for (const Element* e : m_Solo)
		{
			width += e->Footprint.x + 1.5f;
			height = std::max(height, e->Height);
			depth = std::max(depth, e->Footprint.y);
		}
		const std::vector<float> v = ParseNumbers(view);
		const float yaw = glm::radians(v.size() == 2 ? v[0] : 35.0f), pitch = glm::radians(v.size() == 2 ? v[1] : -16.0f);
		const float size = std::max({ width, height * 1.3f, depth });
		const float distance = size * 0.5f / std::tan(glm::radians(m_FovY * 0.5f)) * 1.15f + depth * 0.5f;
		const glm::vec2 room = PlanToWorld(m_Content.Island.Showroom);
		const glm::vec3 centre(room.x, GroundAt(room) + height * 0.45f, room.y);
		m_FixedCamera = true;
		m_Yaw = yaw;
		m_Pitch = pitch;
		m_FixedPos = centre - LookDirection() * distance;
		m_ShadowCenter = centre;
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

	glm::vec3 LookDirection() const
	{
		// yaw 0 looks toward -Z (the OrbitController convention ReadCharacterInput expects); the strike's shake nods the view
		const float pitch = m_Pitch + 0.012f * std::sin(m_ShakeTime * 60.0f) * (m_ShakeTime / 0.15f);
		return { -std::sin(m_Yaw) * std::cos(pitch), std::sin(pitch), -std::cos(m_Yaw) * std::cos(pitch) };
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

	// ---- what the crosshair is on, and what the hands do with it

	// The nearest thing within reach close to the line of sight: the loop's nodes, sites and piles, and the static elements (their labels).
	void UpdateLookAt()
	{
		m_Target = {};
		const glm::vec3 eye = EyePosition(), dir = LookDirection();
		const float reach = m_Content.Hand.Reach;
		float best = 1e9f;
		auto consider = [&](Target::Kind kind, int index, const glm::vec3& centre, float radius)
		{
			const glm::vec3 to = centre - eye;
			const float along = glm::dot(to, dir);
			if (along <= 0.0f || along > reach + radius) return;
			const float off = glm::length(to - dir * along);
			if (off > std::max(radius, 0.5f) + 0.25f || along >= best) return;
			best = along;
			m_Target = { kind, index, eye + dir * std::max(0.2f, along - radius * 0.5f) };
		};
		for (size_t i = 0; i < m_Game.Nodes.size(); ++i)
		{
			const NodeInstance& n = m_Game.Nodes[i];
			const Element* e = m_Content.FindElement(n.Element);
			if (!e) continue;
			const glm::vec3 base = NodeBase(n);
			switch (n.State)
			{
			case NodeState::Standing:
				consider(Target::Kind::Node, static_cast<int>(i), base + glm::vec3(0.0f, std::min(e->Height * n.Scale * 0.4f, 1.3f), 0.0f),
					0.5f * std::max(e->Footprint.x, e->Footprint.y) * std::min(n.Scale, 1.0f));
				break;
			case NodeState::Fallen:
				consider(Target::Kind::Node, static_cast<int>(i), LogPosition(n) + glm::vec3(0.0f, 0.2f, 0.0f), 0.7f);
				break;
			case NodeState::Stump:
			case NodeState::Sprout:
			case NodeState::Young:
				consider(Target::Kind::Node, static_cast<int>(i), base + glm::vec3(0.0f, 0.4f, 0.0f), 0.55f);
				break;
			default:
				break;
			}
		}
		for (size_t i = 0; i < m_Game.Sites.size(); ++i)
		{
			const SiteInstance& s = m_Game.Sites[i];
			consider(Target::Kind::Site, static_cast<int>(i), glm::vec3(s.At.x, GroundAt(s.At) + 0.8f, s.At.y), 0.5f * std::max(s.Def->Footprint.x, s.Def->Footprint.y));
		}
		for (size_t i = 0; i < m_Piles.size(); ++i)
			consider(Target::Kind::Pile, static_cast<int>(i), m_Piles[i].Position + glm::vec3(0.0f, 0.5f, 0.0f), 0.8f);
		for (size_t i = 0; i < m_Placed.size(); ++i)
		{
			const PlacedElement& n = m_Placed[i];
			consider(Target::Kind::Static, static_cast<int>(i), n.Position + glm::vec3(0.0f, std::min(n.Def->Height * n.Scale * 0.4f, 1.2f), 0.0f),
				0.5f * std::max(n.Def->Footprint.x, n.Def->Footprint.y) * n.Scale);
		}
	}

	bool OnBuiltSite(Target t, const char* element) const
	{
		return t.What == Target::Kind::Site && m_Game.Sites[static_cast<size_t>(t.Index)].Built && m_Game.Sites[static_cast<size_t>(t.Index)].Def->Id == element;
	}

	// The left button: a strike when the swing allows (sistema-golpes.md 1: holding strikes at the fixed rhythm; a click during the swing is
	// kept and comes out as soon as it ends; clicking faster never strikes faster).
	void UpdateStrikes(const GB::IInputSource& input, float dt)
	{
		const bool down = m_CursorCaptured && input.IsMouseDown(GB::MouseButton::Left);
		if (down && !m_LmbWasDown) m_StrikeQueued = true;
		m_LmbWasDown = down;
		m_Cooldown = std::max(0.0f, m_Cooldown - dt);
		if (m_Cooldown > 0.0f || !(down || m_StrikeQueued)) return;
		m_StrikeQueued = false;

		std::uniform_real_distribution<float> roll(0.0f, 1.0f);
		const Target t = m_Target;
		StrikeResult r;
		std::string material = "wood";
		if (t.What == Target::Kind::Node && m_Game.CanStrike(t.Index))
		{
			NodeInstance& n = m_Game.Nodes[static_cast<size_t>(t.Index)];
			// it falls away from the player
			const glm::vec2 away = n.At - glm::vec2(m_Player.GetPosition().x, m_Player.GetPosition().z);
			if (glm::length(away) > 0.01f) n.FallYaw = std::atan2(-away.x, -away.y);
			material = n.Rule->Material;
			r = m_Game.Strike(t.Index, roll(m_Rng), roll(m_Rng));
		}
		else if (t.What == Target::Kind::Site && m_Game.CanCut(t.Index))
			r = m_Game.Cut(t.Index, roll(m_Rng));
		if (!r.Struck) return;

		m_Cooldown = m_Game.Stats().Interval;
		m_SwingTime = 0.0f;
		m_ShakeTime = 0.15f;
		SpawnChips(t.Point, material, r.Crit ? 9 : 5);
		PlaySound(material == "stone" || material == "metal" ? "step_stone" : "step_wood", r.Crit ? 1.25f : 0.85f + 0.15f * roll(m_Rng), r.Crit ? 1.0f : 0.8f);
		if (r.Crit) AddFloater(m_Lang.Text("!x3!"), Rgba(255, 200, 90), true);
		if (r.Finished && t.What == Target::Kind::Node && m_Game.Nodes[static_cast<size_t>(t.Index)].Rule->Plant)
			PlaySound("step_wood", 0.45f, 1.0f);   // the creak and the fall
		for (const auto& [res, n] : r.Gained) AddFloater("+" + std::to_string(n) + " " + ResourceName(res, n), Rgba(247, 243, 232), false);
	}

	// E: the action of what is in sight (the label says which).
	void Use()
	{
		const Target t = m_Target;
		Game& g = m_Game;
		if (t.What == Target::Kind::Node)
		{
			if (const int n = g.PickUp(t.Index); n > 0) { PlaySound("step_wood", 1.3f, 0.6f); return; }
			if (g.Plant(t.Index)) { PlaySound("step_dirt", 1.0f, 0.8f); AddFloater(m_Lang.Text("Planted"), Rgba(160, 210, 120), false); return; }
			return;
		}
		if (t.What == Target::Kind::Site)
		{
			if (g.CanDeliver(t.Index))
			{
				const SiteInstance& s = g.Sites[static_cast<size_t>(t.Index)];
				const int n = g.Deliver(t.Index);
				AddFloater("-" + std::to_string(n) + " " + ResourceName(s.Target->Resource, n), Rgba(230, 180, 120), false);
				PlaySound("step_wood", 0.7f, 0.9f);
				return;
			}
			if (const std::string tool = g.CraftableAt(t.Index); !tool.empty() && g.Craft(tool, t.Index))
			{
				AddFloater(m_Lang.Text("Made: {0}", m_Lang.Name("tool", tool, tool)), Rgba(255, 220, 140), true);
				PlaySound("step_stone", 0.7f, 1.0f);
				return;
			}
			if (g.CarriedLogs > 0 && g.Sites[static_cast<size_t>(t.Index)].Built && m_Content.Hand.PlanksPerHit.count(g.Sites[static_cast<size_t>(t.Index)].Def->Id))
			{
				g.Drop();
				PlaySound("step_wood", 0.9f, 0.8f);
			}
			return;
		}
		if (t.What == Target::Kind::Pile && m_Piles[static_cast<size_t>(t.Index)].Sale)
		{
			const int before = g.Count("coin");
			if (!g.Sell().empty())
			{
				const int coins = g.Count("coin") - before;
				AddFloater("+" + std::to_string(coins) + " " + ResourceName("coin", coins), Rgba(240, 200, 90), true);
				PlaySound("step_stone", 1.6f, 0.7f);
				PlaySound("step_stone", 1.9f, 0.5f);
			}
			return;
		}
		if (t.What == Target::Kind::Pile && g.CarriedLogs > 0)
		{
			g.Drop();
			PlaySound("step_wood", 0.9f, 0.8f);
		}
	}

	int BuiltCount() const
	{
		int n = 0;
		for (const SiteInstance& s : m_Game.Sites) n += s.Built;
		return n;
	}

	void OnBuilt()
	{
		for (auto it = m_Game.Sites.rbegin(); it != m_Game.Sites.rend(); ++it)
			if (it->Built)
			{
				AddFloater(m_Lang.Text("Built: {0}!", m_Lang.Name("goal", it->Target->Id, it->Target->Id)), Rgba(255, 220, 140), true);
				break;
			}
		PlaySound("step_wood", 0.6f, 1.0f);
		PlaySound("step_stone", 0.5f, 0.7f);
	}

	void SpawnChips(const glm::vec3& at, const std::string& material, int count)
	{
		std::uniform_real_distribution<float> u(-1.0f, 1.0f);
		const glm::vec3 back = -LookDirection();
		for (int i = 0; i < count; ++i)
		{
			Chip c;
			c.Model = material == "wood" ? "inc_chip_wood" : "inc_chip_stone";
			c.Position = at;
			c.Velocity = back * (1.2f + 0.6f * u(m_Rng)) + glm::vec3(1.4f * u(m_Rng), 2.2f + 0.8f * u(m_Rng), 1.4f * u(m_Rng));
			c.Spin = { 9.0f * u(m_Rng), 9.0f * u(m_Rng), 0.0f };
			c.Life = 0.9f;
			m_Chips.push_back(c);
		}
	}

	void UpdateEffects(float dt)
	{
		m_SwingTime += dt;
		m_ShakeTime = std::max(0.0f, m_ShakeTime - dt);
		for (Chip& c : m_Chips)
		{
			c.Velocity.y -= 9.0f * dt;
			c.Position += c.Velocity * dt;
			const float ground = GroundAt({ c.Position.x, c.Position.z });
			if (c.Position.y < ground) { c.Position.y = ground; c.Velocity = glm::vec3(0.0f); c.Spin = glm::vec3(0.0f); }
			c.Angles += c.Spin * dt;
			c.Life -= dt;
		}
		m_Chips.erase(std::remove_if(m_Chips.begin(), m_Chips.end(), [](const Chip& c) { return c.Life <= 0.0f; }), m_Chips.end());
		for (Floater& f : m_Floaters) f.Age += dt;
		m_Floaters.erase(std::remove_if(m_Floaters.begin(), m_Floaters.end(), [](const Floater& f) { return f.Age >= f.Life; }), m_Floaters.end());
	}

	void AddFloater(const std::string& text, ImU32 colour, bool big)
	{
		m_Floaters.push_back({ text, colour, big ? 2.2f : 1.1f, 0.0f, big });
	}

	void PlaySound(const char* clip, float pitch, float volume)
	{
		if (!m_Audio || !m_Audio->HasDevice()) return;
		GB::PlayParams p;
		p.Pitch = pitch;
		p.Volume = volume;
		m_Audio->Play(clip, p);
	}

	void UpdateFrameStats(float dt)
	{
		m_StatTime += dt;
		++m_StatFrames;
		if (m_StatTime >= 5.0f)
		{
			// (the frame rate is capped by the swap interval: the GPU time and the draw calls say how much room is left)
			const GB::RenderStats& rs = m_Renderer->GetStats();
			GB_CLIENT_INFO("Incremental: {:.1f} fps ({:.2f} ms/frame), {} scene objects, GPU {:.2f} ms, {} draw calls ({} instanced), {} k triangles",
				static_cast<float>(m_StatFrames) / m_StatTime, 1000.0f * m_StatTime / static_cast<float>(m_StatFrames), m_Scene.Objects.size(), rs.GpuTotalMs,
				rs.DrawCalls, rs.InstancedDraws, rs.Triangles / 1000);
			m_StatTime = 0.0f;
			m_StatFrames = 0;
		}
	}

	// ---- the HUD (GDD 10: top left the resources, top centre the goal, the crosshair with what it is on and its action, bottom right the load)

	std::string ResourceName(const std::string& id, int count = 2) const
	{
		const std::string many = m_Lang.Name("resource", id, id + "s");
		return count == 1 ? m_Lang.Name("resource1", id, many) : many;
	}

	std::string ElementName(const std::string& id) const { return m_Lang.Name("element", id, id); }

	std::string PriceOf(const std::string& resource) const
	{
		const auto it = m_Content.Econ.SalePrices.find(resource);
		const int n = it == m_Content.Econ.SalePrices.end() ? 0 : it->second;
		return std::to_string(n) + " " + ResourceName("coin", n);
	}

	// The next tool made at a station, better than the one in hand (nullptr none).
	const Tool* NextTool(const std::string& station) const
	{
		for (const Tool& t : m_Content.Hand.Tools)
			if (t.CraftAt == station && t.Damage > m_Game.HeldTool().Damage) return &t;
		return nullptr;
	}

	std::string Strikes(int n) const { return n == 1 ? m_Lang.Text("1 strike") : m_Lang.Text("{0} strikes", n); }

	// The label of what is in sight: its name and state, and what the button and E do with it.
	void TargetLabel(std::string& name, std::string& action, float& health) const
	{
		const Target t = m_Target;
		const Game& g = m_Game;
		health = -1.0f;
		if (t.What == Target::Kind::Node)
		{
			const NodeInstance& n = g.Nodes[static_cast<size_t>(t.Index)];
			switch (n.State)
			{
			case NodeState::Standing:
				name = ElementName(n.Element) + " - " + Strikes(g.StrikesLeft(n));
				health = n.Health / n.Rule->Health;
				action = m_Lang.Text(n.Rule->Plant ? "[click] fell" : "[click] strike");
				break;
			case NodeState::Fallen:
				name = ElementName("log_lying");
				action = g.CanPickUp(t.Index) ? m_Lang.Text("[E] carry the log") : m_Lang.Text("Your arms are full: take it down first");
				break;
			case NodeState::Stump:
				name = ElementName("pine_stump");
				action = g.CanPlant(t.Index) ? m_Lang.Text("[E] plant a seed ({0} left)", g.Count("seed")) : m_Lang.Text("No seeds: fell a pine");
				break;
			case NodeState::Sprout:
			case NodeState::Young:
			{
				const Hands& h = m_Content.Hand;
				const float left = n.State == NodeState::Sprout ? h.SproutSeconds - n.Timer + h.YoungSeconds : h.YoungSeconds - n.Timer;
				name = ElementName(n.State == NodeState::Sprout ? "pine_sprout" : "pine_young");
				action = m_Lang.Text("Grown in {0} s", static_cast<int>(std::ceil(left)));
				break;
			}
			default:
				break;
			}
			return;
		}
		if (t.What == Target::Kind::Site)
		{
			const SiteInstance& s = g.Sites[static_cast<size_t>(t.Index)];
			name = m_Lang.Name("goal", s.Target->Id, ElementName(s.Def->Id));
			if (!s.Built)
			{
				name += " - " + std::to_string(s.Delivered) + "/" + std::to_string(s.Target->Amount) + " " + ResourceName(s.Target->Resource);
				health = static_cast<float>(s.Delivered) / static_cast<float>(s.Target->Amount);
				if (t.Index != g.CurrentSiteIndex()) action = m_Lang.Text("Site: after {0}", m_Lang.Name("goal", g.CurrentSite() ? g.CurrentSite()->Target->Id : "", ""));
				else if (g.CanDeliver(t.Index)) action = m_Lang.Text("[E] deliver");
				else action = m_Lang.Text("Bring {0}", ResourceName(s.Target->Resource));
				// what it opens (the house's repair: the axe)
				for (const Tool& tool : m_Content.Hand.Tools)
					if (tool.After == s.Target->Id) action += "   " + m_Lang.Text("opens: {0}", m_Lang.Name("tool", tool.Id, tool.Id));
				return;
			}
			std::vector<std::string> actions;
			if (const std::string tool = g.CraftableAt(t.Index); !tool.empty()) actions.push_back(m_Lang.Text("[E] make: {0}", m_Lang.Name("tool", tool, tool)));
			else if (const Tool* next = NextTool(s.Def->Id))
			{
				// the tool made here that is not yet affordable: its price, and what it waits for
				std::string cost;
				for (const auto& [res, n] : next->CraftCost) cost += (cost.empty() ? "" : " + ") + std::to_string(n) + " " + ResourceName(res, n);
				std::string line = m_Lang.Name("tool", next->Id, next->Id) + ": " + cost;
				if (!next->After.empty() && !g.Built(next->After)) line += " (" + m_Lang.Text("after {0}", m_Lang.Name("goal", next->After, next->After)) + ")";
				actions.push_back(line);
			}
			if (const auto it = m_Content.Hand.PlanksPerHit.find(s.Def->Id); it != m_Content.Hand.PlanksPerHit.end())
			{
				if (g.CanCut(t.Index)) actions.push_back(m_Lang.Text("[click] cut: {0} a strike", std::to_string(it->second) + " " + ResourceName(m_Content.Hand.CutOutput, it->second)));
				else actions.push_back(m_Lang.Text("No logs to cut: bring one"));
				if (g.CarriedLogs > 0 && actions.size() < 3) actions.push_back(m_Lang.Text("[E] drop the logs"));
				if (g.OnBench > 0) name += " - " + m_Lang.Text("{0} on the bench", std::to_string(g.OnBench) + " " + ResourceName(m_Content.Hand.CutOutput, g.OnBench));
			}
			for (const std::string& a : actions) action += (action.empty() ? "" : "   ") + a;
			return;
		}
		if (t.What == Target::Kind::Pile)
		{
			const Pile& p = m_Piles[static_cast<size_t>(t.Index)];
			if (p.Sale)
			{
				name = ElementName(p.Def->Id);
				if (g.CanSell())
				{
					const bool logs = g.CarriedLogs > 0;
					const int n = logs ? g.CarriedLogs : std::min(m_Content.Econ.SalePlanks, g.Count(m_Content.Hand.CutOutput));
					const std::string what = std::to_string(n) + " " + ResourceName(logs ? m_Content.Hand.CutResource : m_Content.Hand.CutOutput, n);
					action = m_Lang.Text("[E] sell {0}: +{1}", what, std::to_string(g.SaleCoins()) + " " + ResourceName("coin", g.SaleCoins()));
				}
				else
					action = m_Lang.Text("Bring wood to sell: a log {0}, a plank {1}", PriceOf(m_Content.Hand.CutResource), PriceOf(m_Content.Hand.CutOutput));
				return;
			}
			name = ElementName(p.Def->Id) + " - " + std::to_string(g.Count(p.Resource));
			if (g.CarriedLogs > 0 && p.Resource == m_Content.Hand.CutResource) action = m_Lang.Text("[E] drop the logs");
			return;
		}
		if (t.What == Target::Kind::Static) name = ElementName(m_Placed[static_cast<size_t>(t.Index)].Def->Id);
	}

	void Box(ImDrawList* dl, ImVec2 a, ImVec2 b) const { dl->AddRectFilled(a, b, Rgba(20, 28, 36, 160), 5.0f * m_UiScale); }

	void DrawHud(float w, float h)
	{
		ImDrawList* dl = ImGui::GetForegroundDrawList();
		const float s = m_UiScale;
		const ImU32 text = Rgba(247, 243, 232), terracotta = Rgba(192, 91, 46), sea = Rgba(47, 168, 160), dim = Rgba(200, 196, 186);
		const Game& g = m_Game;

		// resources: the home piles, the pockets and the tool in hand
		std::vector<std::string> lines;
		lines.push_back(m_Lang.Text("Coins") + "   " + std::to_string(g.Count("coin")));
		lines.push_back(m_Lang.Text("Logs") + "   " + std::to_string(g.Count(m_Content.Hand.CutResource)));
		lines.push_back(m_Lang.Text("Planks") + "   " + std::to_string(g.Count(m_Content.Hand.CutOutput)));
		lines.push_back(m_Lang.Text("Seeds") + "   " + std::to_string(g.Count("seed")));
		lines.push_back(m_Lang.Name("tool", g.ToolId, g.ToolId));
		float y = 14.0f * s;
		for (size_t i = 0; i < lines.size(); ++i)
		{
			const ImVec2 size = ImGui::CalcTextSize(lines[i].c_str());
			Box(dl, { 14.0f * s, y - 4.0f * s }, { 14.0f * s + size.x + 20.0f * s, y + size.y + 4.0f * s });
			dl->AddText({ 24.0f * s, y }, i + 1 == lines.size() ? sea : i == 0 ? Rgba(240, 200, 90) : text, lines[i].c_str());
			y += size.y + 12.0f * s;
		}

		// the goal: the current site's delivery, and its bar
		{
			std::string line;
			float frac = 0.0f;
			if (const SiteInstance* site = g.CurrentSite(); site && !g.Built("shed"))
			{
				line = m_Lang.Name("goal", site->Target->Id, site->Target->Id) + "  -  " + std::to_string(site->Delivered) + "/" + std::to_string(site->Target->Amount) +
					" " + ResourceName(site->Target->Resource);
				frac = static_cast<float>(site->Delivered) / static_cast<float>(site->Target->Amount);
			}
			else
			{
				line = m_Lang.Text("The shed is built: hito 1 and the forest come next");
				frac = 1.0f;
			}
			const ImVec2 size = ImGui::CalcTextSize(line.c_str());
			const float x0 = (w - size.x) * 0.5f - 18.0f * s, x1 = (w + size.x) * 0.5f + 18.0f * s, y0 = 12.0f * s;
			Box(dl, { x0, y0 }, { x1, y0 + size.y + 18.0f * s });
			dl->AddText({ (w - size.x) * 0.5f, y0 + 6.0f * s }, text, line.c_str());
			dl->AddRectFilled({ x0 + 10.0f * s, y0 + size.y + 11.0f * s }, { x1 - 10.0f * s, y0 + size.y + 13.0f * s }, Rgba(255, 255, 255, 50));
			dl->AddRectFilled({ x0 + 10.0f * s, y0 + size.y + 11.0f * s }, { x0 + 10.0f * s + (x1 - x0 - 20.0f * s) * frac, y0 + size.y + 13.0f * s }, terracotta);
			// until the first coin: where the coins come from and what they buy
			if (g.CoinsEarned == 0 && !m_Panel)
			{
				const std::string hint = m_Lang.Text("Sell wood at the box by the house: coins buy upgrades (Tab)");
				const ImVec2 hs = ImGui::CalcTextSize(hint.c_str());
				const float hy = y0 + size.y + 26.0f * s;
				Box(dl, { (w - hs.x) * 0.5f - 12.0f * s, hy - 3.0f * s }, { (w + hs.x) * 0.5f + 12.0f * s, hy + hs.y + 3.0f * s });
				dl->AddText({ (w - hs.x) * 0.5f, hy }, Rgba(240, 200, 90), hint.c_str());
			}
		}

		// the current goal's site, marked over the world while it is far (a first player finds where the logs go)
		if (const SiteInstance* site = g.CurrentSite(); site && !m_Panel && !g.Built("shed"))
		{
			const GB::Camera cam = BuildCamera();
			const glm::mat4 vp = glm::perspective(glm::radians(m_FovY), w / std::max(h, 1.0f), cam.NearPlane, cam.FarPlane) * glm::lookAt(cam.Position, cam.Target, glm::vec3(0, 1, 0));
			const glm::vec3 at(site->At.x, GroundAt(site->At) + site->Def->Height + 1.2f, site->At.y);
			const glm::vec4 clip = vp * glm::vec4(at, 1.0f);
			const float distance = glm::length(at - cam.Position);
			if (clip.w > 0.1f && distance > 6.0f)
			{
				const ImVec2 p((clip.x / clip.w * 0.5f + 0.5f) * w, (0.5f - clip.y / clip.w * 0.5f) * h);
				if (p.x > 0.0f && p.x < w && p.y > 0.0f && p.y < h)
				{
					const float r = 7.0f * s;
					dl->AddQuadFilled({ p.x, p.y - r }, { p.x + r, p.y }, { p.x, p.y + r }, { p.x - r, p.y }, terracotta);
					const std::string label = m_Lang.Name("goal", site->Target->Id, site->Target->Id) + "  " + std::to_string(static_cast<int>(distance)) + " m";
					const ImVec2 sz = ImGui::CalcTextSize(label.c_str());
					dl->AddText({ p.x - sz.x * 0.5f + 1.0f, p.y - r - sz.y - 2.0f * s + 1.0f }, Rgba(0, 0, 0, 140), label.c_str());
					dl->AddText({ p.x - sz.x * 0.5f, p.y - r - sz.y - 2.0f * s }, text, label.c_str());
				}
			}
		}

		// the crosshair: a dot; on something, a ring, its name, a thin health bar and its action
		const ImVec2 c(w * 0.5f, h * 0.5f);
		if (m_Target.What != Target::Kind::None && !m_Panel)
		{
			std::string name, action;
			float health = -1.0f;
			TargetLabel(name, action, health);
			dl->AddCircle(c, 9.0f * s, terracotta, 24, 2.0f * s);
			float ly = c.y + 20.0f * s;
			const ImVec2 sn = ImGui::CalcTextSize(name.c_str());
			Box(dl, { c.x - sn.x * 0.5f - 10.0f * s, ly - 3.0f * s }, { c.x + sn.x * 0.5f + 10.0f * s, ly + sn.y + (health >= 0.0f ? 9.0f : 3.0f) * s });
			dl->AddText({ c.x - sn.x * 0.5f, ly }, text, name.c_str());
			if (health >= 0.0f)
			{
				const float x0 = c.x - sn.x * 0.5f, x1 = c.x + sn.x * 0.5f, by = ly + sn.y + 3.0f * s;
				dl->AddRectFilled({ x0, by }, { x1, by + 3.0f * s }, Rgba(255, 255, 255, 50));
				dl->AddRectFilled({ x0, by }, { x0 + (x1 - x0) * std::clamp(health, 0.0f, 1.0f), by + 3.0f * s }, terracotta);
			}
			ly += sn.y + 16.0f * s;
			if (!action.empty())
			{
				const ImVec2 sa = ImGui::CalcTextSize(action.c_str());
				Box(dl, { c.x - sa.x * 0.5f - 10.0f * s, ly - 3.0f * s }, { c.x + sa.x * 0.5f + 10.0f * s, ly + sa.y + 3.0f * s });
				dl->AddText({ c.x - sa.x * 0.5f, ly }, sea, action.c_str());
			}
		}
		if (!m_Panel) dl->AddCircleFilled(c, 2.5f * s, text, 12);

		// what rises from the strikes
		float fy = c.y - 34.0f * s;
		for (auto it = m_Floaters.rbegin(); it != m_Floaters.rend(); ++it)
		{
			const Floater& f = *it;
			const float t = f.Age / f.Life;
			const int alpha = static_cast<int>(255.0f * std::clamp(1.5f - 1.5f * t, 0.0f, 1.0f));
			ImFont* font = f.Big && m_FontBig ? m_FontBig : ImGui::GetFont();
			const float size = font->FontSize;
			const ImVec2 sz = font->CalcTextSizeA(size, 1e9f, 0.0f, f.Text.c_str());
			const ImVec2 at(c.x - sz.x * 0.5f + (f.Big ? 0.0f : 40.0f * s), fy - 26.0f * s * t);
			dl->AddText(font, size, { at.x + 1.5f * s, at.y + 1.5f * s }, Rgba(0, 0, 0, alpha / 2), f.Text.c_str());
			dl->AddText(font, size, at, (f.Colour & 0x00FFFFFFu) | (static_cast<ImU32>(alpha) << 24), f.Text.c_str());
			fy -= sz.y + 4.0f * s;
		}

		// the load
		{
			const int most = g.Stats().CarryLog;
			const std::string line = g.CarriedLogs > 0 ? m_Lang.Text("Carrying {0}/{1} {2}", g.CarriedLogs, most, ResourceName(m_Content.Hand.CutResource, most)) : "-";
			const ImVec2 size = ImGui::CalcTextSize(line.c_str());
			Box(dl, { w - size.x - 40.0f * s, h - size.y - 30.0f * s }, { w - 14.0f * s, h - 14.0f * s });
			dl->AddText({ w - size.x - 27.0f * s, h - size.y - 22.0f * s }, sea, line.c_str());
		}

		// the keys: bottom left, always (a first player reads them before trying)
		{
			const std::string keys = m_Lang.Text("WASD walk - Shift run - click strike - E use - Tab upgrades - Esc pause");
			const ImVec2 size = ImGui::CalcTextSize(keys.c_str());
			Box(dl, { 14.0f * s, h - size.y - 30.0f * s }, { 14.0f * s + size.x + 20.0f * s, h - 14.0f * s });
			dl->AddText({ 24.0f * s, h - size.y - 22.0f * s }, dim, keys.c_str());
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

	// What a perk's next level changes, in the unit that matters (sistema-golpes.md 3: strikes per pine, not empty percentages).
	std::string PerkEffect(const Perk& p) const
	{
		const HandStats now = m_Game.Stats(), next = m_Game.StatsWith(p.Id, 1);
		std::vector<std::string> parts;
		if (p.Effects.count("damage"))
		{
			const int a = m_Game.StrikesToFell("pine", now), b = m_Game.StrikesToFell("pine", next);
			std::string line = m_Lang.Text("Strikes per pine: {0} -> {1}", a, b);
			if (m_Content.Hand.FindNode("pine_big"))
				line += "; " + m_Lang.Text("big pine: {0} -> {1}", m_Game.StrikesToFell("pine_big", now), m_Game.StrikesToFell("pine_big", next));
			if (a == b) line += " (" + m_Lang.Text("damage {0} -> {1}", m_Lang.Num(now.Damage, 1), m_Lang.Num(next.Damage, 1)) + ")";
			parts.push_back(line);
		}
		if (p.Effects.count("speed"))
			parts.push_back(m_Lang.Text("Time per strike: {0} s -> {1} s", m_Lang.Num(now.Interval, 2), m_Lang.Num(next.Interval, 2)));
		if (p.Effects.count("crit"))
			parts.push_back(m_Lang.Text("x3 strike: {0} % -> {1} %", static_cast<int>(std::lround(now.Crit * 100.0f)), static_cast<int>(std::lround(next.Crit * 100.0f))));
		if (p.Effects.count("walk"))
			parts.push_back(m_Lang.Text("Walking: {0} -> {1} m/s", m_Lang.Num(now.Walk, 1), m_Lang.Num(next.Walk, 1)));
		if (p.Effects.count("carry"))
			parts.push_back(m_Lang.Text("Carrying: {0} -> {1} m/s", m_Lang.Num(now.Carry, 1), m_Lang.Num(next.Carry, 1)));
		if (p.Effects.count("carryLog"))
			parts.push_back(m_Lang.Text("Logs on the shoulder: {0} -> {1}", now.CarryLog, next.CarryLog));
		if (p.Effects.count("seed"))
			parts.push_back(m_Lang.Text("Seeds per pine: {0} -> {1}", m_Lang.Num(1.0f + now.Seed, 1), m_Lang.Num(1.0f + next.Seed, 1)));
		std::string out;
		for (const std::string& s : parts) out += (out.empty() ? "" : "; ") + s;
		return out;
	}

	// Tab: the hand perks, by branch, each row with its effect in strikes before buying (sistema-golpes.md 3).
	void DrawPerkPanel(float w, float h)
	{
		const float s = m_UiScale;
		const Hands& hands = m_Content.Hand;
		ImGui::SetNextWindowPos({ w * 0.5f, h * 0.5f }, ImGuiCond_Always, { 0.5f, 0.5f });
		ImGui::SetNextWindowSize({ std::min(w - 40.0f * s, 900.0f * s), 0.0f });
		ImGui::SetNextWindowBgAlpha(0.92f);
		ImGui::Begin("##perks", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse);
		if (m_FontBig) ImGui::PushFont(m_FontBig);
		ImGui::TextUnformatted(m_Lang.Text("Hand upgrades").c_str());
		if (m_FontBig) ImGui::PopFont();
		const int own = static_cast<int>(std::lround((1.0f - hands.TradeOwn) * 100.0f)), other = static_cast<int>(std::lround((hands.TradeOther - 1.0f) * 100.0f));
		if (m_Game.Trade.empty())
			ImGui::TextWrapped("%s", m_Lang.Text("The first branch you buy becomes your trade: -{0} % in it, +{1} % in the others.", own, other).c_str());
		else
			ImGui::TextWrapped("%s", m_Lang.Text("Your trade: {0} (this branch -{1} %, the others +{2} %).", m_Lang.Name("branch", m_Game.Trade, m_Game.Trade), own, other).c_str());
		ImGui::TextColored({ 0.94f, 0.78f, 0.35f, 1.0f }, "%s", (m_Lang.Text("Coins") + ": " + std::to_string(m_Game.Count("coin"))).c_str());
		ImGui::Separator();
		for (const std::string& branch : hands.Branches)
		{
			ImGui::Spacing();
			ImGui::TextColored({ 0.75f, 0.36f, 0.18f, 1.0f }, "%s", m_Lang.Name("branch", branch, branch).c_str());
			for (const Perk& p : hands.Perks)
			{
				if (p.Branch != branch) continue;
				const PerkOffer o = m_Game.Offer(p.Id);
				ImGui::PushID(p.Id.c_str());
				ImGui::Text("%s  %s", m_Lang.Name("perk", p.Id, p.Id).c_str(), m_Lang.Text("level {0}/{1}", o.Level, hands.PerkLevels).c_str());
				ImGui::SameLine(w * 0.5f > 400.0f * s ? 330.0f * s : 0.0f);
				ImGui::TextUnformatted(o.Maxed ? "" : PerkEffect(p).c_str());
				ImGui::SameLine(std::min(w - 40.0f * s, 900.0f * s) - 190.0f * s);
				if (o.Maxed) ImGui::TextDisabled("%s", m_Lang.Text("Maxed").c_str());
				else
				{
					ImGui::BeginDisabled(!o.Affordable);
					const std::string label = m_Lang.Text("Buy ({0} {1})", o.Cost, ResourceName(p.Resource, o.Cost));
					if (ImGui::Button(label.c_str(), { 175.0f * s, 0.0f }) && m_Game.Buy(p.Id))
					{
						AddFloater(m_Lang.Name("perk", p.Id, p.Id) + " " + std::to_string(m_Game.PerkLevel[p.Id]), Rgba(255, 220, 140), true);
						PlaySound("step_stone", 1.4f, 0.6f);
					}
					ImGui::EndDisabled();
				}
				ImGui::PopID();
			}
		}
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::TextDisabled("%s", m_Lang.Text("Tab or Esc: close").c_str());
		ImGui::End();
	}

	Content m_Content;
	GB::Editor::Lang m_Lang;
	std::unique_ptr<GB::Renderer> m_Renderer;
	GB::Scene m_Scene;
	IslandGround m_Ground;
	std::unique_ptr<GB::TerrainGpu> m_TerrainGpu;   // after m_Ground: destroyed before its terrain
	std::unique_ptr<GB::WaterSurface> m_Sea, m_Horizon;
	GB::VisualLibrary m_Visuals;
	std::unique_ptr<GB::VisualCache> m_VisualCache;   // after m_Visuals: destroyed before it
	std::vector<PlacedElement> m_Placed;
	std::vector<MovingPart> m_Moving;
	std::vector<Pile> m_Piles;
	std::vector<Replaced> m_Replaced;
	std::vector<const Element*> m_Solo;   // --element
	size_t m_StaticObjects = 0;
	glm::vec3 m_ShadowCenter{ 0.0f };
	GB::CharacterController m_Player;
	GB::CharacterWorld m_World;
	std::vector<GB::CircleObstacle> m_StaticObstacles;
	std::unique_ptr<GB::Editor::ImGuiLayer> m_ImGui;
	ImFont* m_FontBig = nullptr;
	float m_UiScale = 1.0f;
	std::unique_ptr<GB::AudioEngine> m_Audio;
	Game m_Game;
	Target m_Target;
	std::vector<Chip> m_Chips;
	std::vector<Floater> m_Floaters;
	std::mt19937 m_Rng{ 20261219u };
	float m_Cooldown = 0.0f, m_SwingTime = 1.0f, m_ShakeTime = 0.0f;
	bool m_StrikeQueued = false, m_LmbWasDown = false, m_EWasDown = false, m_TabWasDown = false, m_Panel = false;
	float m_Yaw = 0.0f, m_Pitch = 0.0f, m_FovY = 60.0f, m_MouseSensitivity = 0.0025f;
	bool m_FixedCamera = false;
	glm::vec3 m_FixedPos{ 0.0f };
	bool m_CursorCaptured = false, m_Paused = false, m_EscWasDown = false;
	float m_Time = 0.0f, m_StatTime = 0.0f;
	int m_StatFrames = 0;
};

GB::Application* GB::CreateApplication(const GB::LaunchOptions& options)
{
	return new IncrementalApp(options);
}
