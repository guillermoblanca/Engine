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
//        [--at=x,y,yawDeg[,pitchDeg]] (the player starts there: plan metres, plan degrees as island.json's spawn)
//        [--state=felling|bench|panel|graph|tools|slots] (a game state to start in, for the captures: pines in every state; the benches built, some coins;
//        the upgrades open; the perk graph further on; the tools tab; slots: the hand and the axe in the tool slots, the improved bench to buy;
//        hito1: the mill complete and hito 1's planks in the store; hito1work: paid, its work half done; forest: done, the forest open;
//        flume: the log flume built and logs floating down it)
//        [--focus=perk] (with a panel state: the upgrades card on that perk; perks: the Lenador tab on Piernas rapidas)
//        [--element=id[,id...]] (only these elements, in a row on the showroom spot of island.json, the camera framing them: the captures)
//        [--view=yawDeg,pitchDeg] (with --element: the side it is looked at from; default 35,-16)
//        [--time=seconds] (the moving parts start this far into their cycle: a capture's pose)
//        [--stress=N] (N more pines and log piles round the showroom spot, for the 500-instance measure)
//        [--mute] (no sound)
//        [--blockout] (only the ground and the sea: no elements, nodes, sites nor HUD; the captures that accept the relief, plan-isla-referencia phase 1)
//        [--nohud] (everything but the HUD: the overhead captures of the map)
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
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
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
		enum class Kind { None, Node, Site, Pile, Static, Hito } What = Kind::None;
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

	// A strike's damage, over what was struck (plan-bucle-base A1): white at the strike's normal damage, yellow above it.
	struct DamageNumber
	{
		glm::vec3 At{ 0.0f };
		float Value = 0.0f;
		bool Strong = false;
		float Age = 0.0f;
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
		m_Blockout = options.HasFlag("blockout");
		m_NoHud = options.HasFlag("nohud");
		m_TerrainObjects = m_Scene.Objects.size();
		m_Time = static_cast<float>(std::atof(options.GetValue("time", "0").c_str()));
		BuildElements(dir, options.GetValue("element"), std::atoi(options.GetValue("stress", "0").c_str()));
		BuildSky();
		BuildPlayer(options.GetValue("at"));
		ParseFixedCamera(options.GetValue("cam"));
		if (!m_Solo.empty()) FrameSolo(options.GetValue("view"));
		ApplyState(options.GetValue("state"));
		// --focus=perk: the upgrades card on that perk (the captures of a card)
		if (const std::string focus = options.GetValue("focus"); !focus.empty() && m_Content.Hand.FindPerk(focus)) m_PerkFocus = focus;
		m_SeenOpened = m_Game.HitosOpened;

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
			else if (m_CraftSite >= 0) m_CraftSite = -1;
			else if (m_Placing >= 0) m_Placing = -1;
			else m_Paused = !m_Paused;
			SetCursorCaptured(!m_Paused && !m_Panel && m_CraftSite < 0 && !m_FixedCamera);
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
		const bool carrying = m_Game.Carrying();   // the one load: logs, planks or stones
		const HandStats stats = m_Game.Stats();   // Paso ligero and Espalda firme
		m_Player.Config.WalkSpeed = carrying ? stats.Carry : stats.Walk;
		m_Player.Config.RunSpeed = carrying ? stats.Carry : stats.Run;
		GB::CharacterInput in = (m_FixedCamera || m_Panel || m_CraftSite >= 0) ? GB::CharacterInput{} : GB::ReadCharacterInput(input, m_Yaw);
		UpdateObstacles();
		m_Player.Step(in, m_World, dt);

		const int sitesBuilt = BuiltCount();
		m_Game.Tick(dt);
		UpdateLookAt();
		const bool e = input.IsKeyDown(Key::E);
		const bool b = input.IsKeyDown(Key::B);
		if (m_CraftSite >= 0)
		{
			// E again closes the menu
			if (e && !m_EWasDown) { m_CraftSite = -1; SetCursorCaptured(!m_FixedCamera); }
		}
		else if (m_Placing >= 0)
		{
			UpdatePlacing(input);
		}
		else if (!m_Panel && !m_FixedCamera && m_Solo.empty())
		{
			UpdateStrikes(input, dt);
			UpdateSlots(input);
			if (e && !m_EWasDown) Use();
			// B: buy and place the workbench, or move it
			if (b && !m_BWasDown)
				for (size_t i = 0; i < m_Game.Sites.size(); ++i)
					if (m_Game.CanPlace(static_cast<int>(i))) { m_Placing = static_cast<int>(i); m_LmbWasDown = true; break; }
		}
		m_EWasDown = e;
		m_BWasDown = b;
		if (BuiltCount() > sitesBuilt) OnBuilt();
		// a hito's work: stone thuds while it goes on; when it ends, what it opened
		bool working = false;
		for (const HitoInstance& h : m_Game.Hitos) working |= h.Paid && !h.Open;
		if (working && (m_WorkThud -= dt) <= 0.0f)
		{
			std::uniform_real_distribution<float> u(0.0f, 1.0f);
			PlaySound("step_stone", 0.45f + 0.2f * u(m_Rng), 0.7f);
			m_WorkThud = 0.7f + 0.5f * u(m_Rng);
		}
		if (m_Game.HitosOpened > m_SeenOpened)
		{
			// (the hitos open in their order: the n-th opening is the n-th hito)
			for (int i = m_SeenOpened; i < m_Game.HitosOpened && i < static_cast<int>(m_Game.Hitos.size()); ++i)
				AddFloater(m_Lang.Name("hitoOpens", m_Game.Hitos[static_cast<size_t>(i)].Def->Id, m_Lang.Text("The pass opens")), Rgba(255, 220, 140), true);
			m_SeenOpened = m_Game.HitosOpened;
			PlaySound("step_stone", 0.4f, 1.0f);
			PlaySound("step_wood", 0.5f, 1.0f);
		}
		if (m_Game.AutoHauled > m_SeenHauled)
		{
			const int n = m_Game.AutoHauled - m_SeenHauled;
			AddFloater(m_Lang.Text("+{0} rolled down to the pile", std::to_string(n) + " " + ResourceName(m_Content.Hand.CutResource, n)), Rgba(160, 210, 120), false);
			m_SeenHauled = m_Game.AutoHauled;
		}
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
		if (m_Solo.empty() && !m_Blockout && !m_NoHud)   // (the validation captures show the element alone; the blockout the ground alone)
		{
			DrawHud(static_cast<float>(w), static_cast<float>(h));
			if (m_Panel) DrawPerkPanel(static_cast<float>(w), static_cast<float>(h));
			if (m_CraftSite >= 0) DrawCraftMenu(static_cast<float>(w), static_cast<float>(h));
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
		// what the ground costs (map v3: 461 samples a side against the v2's 321): built on the CPU, then uploaded
		const auto t0 = std::chrono::steady_clock::now();
		m_Ground = BuildIslandGround(desc);
		const auto t1 = std::chrono::steady_clock::now();
		m_TerrainGpu = std::make_unique<GB::TerrainGpu>(*m_Ground.TerrainPtr);
		m_TerrainGpu->AddToScene(m_Scene);
		const auto t2 = std::chrono::steady_clock::now();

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
		GB_CLIENT_INFO("Incremental: island of {} zones and {} paths, {} m at {} samples, heights {:.1f} .. {:.1f} m; ground built in {:.0f} ms, uploaded in {:.0f} ms",
			desc.Zones.size(), desc.Paths.size(), desc.Size, desc.Resolution, hm.GetMinHeight(), hm.GetMaxHeight(), std::chrono::duration<double, std::milli>(t1 - t0).count(),
			std::chrono::duration<double, std::milli>(t2 - t1).count());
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
			{
				const std::vector<Placement> features = FeaturePlacements(m_Content, [&](float x, float z) { return GroundAt({ x, z }); });
				placements.insert(placements.end(), features.begin(), features.end());
			}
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
		std::map<std::string, int> stepCount;   // a pass's steps, in their order up the path
		for (const Placement& p : placements)
		{
			const Element* e = m_Content.FindElement(p.Element);
			if (!e) continue;
			const glm::vec3 pos(p.X, StandHeight(*e, { p.X, p.Z }, p.Yaw, p.Scale, [&](float x, float z) { return GroundAt({ x, z }); }), p.Z);
			if (m_Solo.empty() && !p.Hito.empty())
			{
				// a pass's pieces follow its hito's work; its pillar stands still and takes the hito's payment
				const int hito = m_Game.HitoIndex(p.Hito);
				if (p.Element == "hito_pillar") m_Pillars[hito] = pos;
				else
				{
					m_PassPieces.push_back({ e, pos, p.Yaw, hito, p.Element == "pass_step" ? stepCount[p.Hito]++ : -1, 0 });
					++placed;
					continue;
				}
			}
			if (m_Solo.empty() && e->Site && !IsInteractive(p.Element))
			{
				// a work of the map v3 no goal builds yet (Element::Site): only its stakes, as a goal's site before it is built. None where
				// another element already stands on the spot (the house's phases over the ruin of house_f0) or a site's stakes already stand
				bool spotTaken = false;
				bool earlier = true;
				for (const Placement& q : placements)
				{
					if (&q == &p) { earlier = false; continue; }
					const Element* qe = m_Content.FindElement(q.Element);
					if (qe && glm::length(glm::vec2(q.X - p.X, q.Z - p.Z)) < 1.0f && (!qe->Site || earlier)) spotTaken = true;
				}
				if (const Element* stakes = spotTaken ? nullptr : m_Content.FindElement("pile_marker"))
				{
					const glm::mat4 world = ElementMatrix(glm::vec3(p.X, GroundAt({ p.X, p.Z }), p.Z), p.Yaw, std::max(e->Footprint.x, e->Footprint.y) / 2.4f);
					for (const ElementPart& part : stakes->Parts) m_VisualCache->AddModel(part.Model, part.Fill, 0, PartMatrix(world, part), m_Scene);
				}
				++placed;
				continue;
			}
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
		for (PassPiece& piece : m_PassPieces)
			if (piece.Step >= 0 && piece.Hito >= 0) piece.Steps = stepCount[m_Game.Hitos[static_cast<size_t>(piece.Hito)].Def->Id];
		if (m_Solo.empty()) m_FlumeRun = BuildFlumeRun(m_Content, [&](float x, float z) { return GroundAt({ x, z }); });
		if (m_Blockout)
		{
			// --blockout: the ground and the sea alone
			m_Scene.Objects.resize(m_TerrainObjects);
			m_Moving.clear();
		}
		m_StaticObjects = m_Scene.Objects.size();
		GB_CLIENT_INFO("Incremental: {} elements placed, {} static scene objects, {} moving parts; the loop: {} nodes, {} sites, {} piles", placed, m_StaticObjects,
			m_Moving.size(), m_Game.Nodes.size(), m_Game.Sites.size(), m_Piles.size());
	}

	// The cave mouths and the hitos' passes stand where island.json puts them, closed (step 3 opens them when the hito is bought).
	// facing: plan degrees from +x toward +y; an element's front is its local +Z.
	// --state: a game state to start in, for the captures (the stretches of the loop without playing them)
	void ApplyState(const std::string& state)
	{
		if (state.empty() || !m_Solo.empty()) return;
		Game& g = m_Game;
		if (state == "felling" || state == "sawing")
		{
			// the shelf's pines in every state: struck, falling, fallen, stump, sprout, young; a log in the arms
			int k = 0;
			for (NodeInstance& n : g.Nodes)
			{
				if (n.Zone != "pinar" || n.Element != "pine") continue;
				switch (k++)
				{
				case 0:
					n.Health *= 0.4f;
					// two strikes' damage over it: a plain one (white) and a critical (yellow)
					m_Damage.push_back({ glm::vec3(n.At.x, GroundAt(n.At) + 1.6f, n.At.y), 1.0f, false, 0.35f });
					m_Damage.push_back({ glm::vec3(n.At.x + 0.5f, GroundAt(n.At) + 1.3f, n.At.y), 3.0f, true, 0.05f });
					std::printf("felling: the struck pine at plan %.1f %.1f\n", n.At.x, -n.At.y);
					break;
				case 1: n.State = NodeState::Falling; n.Timer = m_Content.Hand.FallSeconds * 0.45f; n.Lying = 1; break;
				case 2: n.State = NodeState::Fallen; n.Lying = 1; n.Health = 0.0f; if (state == "sawing") std::printf("sawing: the lying log at plan %.1f %.1f\n", n.At.x, -n.At.y); break;
				case 3: n.State = NodeState::Stump; break;
				case 4: n.State = NodeState::Sprout; break;
				case 5: n.State = NodeState::Young; n.Timer = m_Content.Hand.YoungSeconds * 0.5f; break;
				default: break;
				}
			}
			g.CarriedLogs = 1;
			if (state == "sawing") { g.Owned.insert("axe"); g.Owned.insert("hand_saw"); g.ToolId = "hand_saw"; g.CarriedLogs = 0; }
		}
		else if (state == "slots")
		{
			// the tool slots and "qué ganas" (the director 2026-12-22): the workbench built, the hand and the axe owned, the axe in hand;
			// the goal is the improved bench, its gain under the goal's bar
			if (!g.Sites.empty()) { g.Sites[0].Built = true; g.Sites[0].Delivered = g.Sites[0].Target->Amount; }
			g.Owned.insert("axe");
			g.ToolId = "axe";
			g.Stock["coin"] = 250;
			g.Stock[m_Content.Hand.CutResource] = 4;
			g.CoinsEarned = 300;
			m_SlotChanged = m_Time - 0.1f;
		}
		else if (state == "stone")
		{
			// the one load (propuesta-piedra-y-tala.md): a log and three stones fill the arms; the boulder says the load is full
			g.CarriedLogs = 1;
			g.Carried["stone"] = 3;
		}
		else if (state == "bench" || state == "panel" || state == "graph" || state == "tools" || state == "lumberjack" || state == "perks" || state == "sawtab" || state == "chainsawtab" || state == "botstab" || state == "lucktab")
		{
			for (size_t i = 0; i < g.Sites.size() && i < 2; ++i) { g.Sites[i].Built = true; g.Sites[i].Delivered = g.Sites[i].Target->Amount; }
			if (g.Sites.size() > 2) g.Sites[2].Delivered = 12;
			g.Stock[m_Content.Hand.CutResource] = 6;
			g.Stock[m_Content.Hand.CutOutput] = 18;
			g.Stock["coin"] = state == "panel" ? 40 : 14;
			g.CoinsEarned = 60;
			g.PerkLevel["strong_arm"] = 1;
			if (state != "bench") m_Panel = true;
			if (state == "bench")
			{
				// the planks at a click (Guille 2026-12-20): logs on the pile and in the arms, the workbench says what E cuts
				g.CarriedLogs = 2;
			}
			if (state == "perks") { m_PanelTab = 0; m_PerkFocus = "light_step"; g.PerkLevel["light_step"] = 2; g.Stock["coin"] = 30; }
			if (state == "lumberjack") { m_PanelTab = 0; m_PerkFocus = "woodcutter"; g.PerkLevel["light_step"] = 2; g.Stock["coin"] = 30; }
			if (state == "graph") { m_PanelTab = 1; m_GroupTree = "hands"; }
			if (state == "tools")
			{
				// the axe made and some of its tree bought
				g.Owned.insert("axe");
				g.ToolId = "axe";
				g.PerkLevel["sharp_edge"] = 2;
				g.PerkLevel["balanced_handle"] = 1;
				g.Stock["coin"] = 150;
				m_PanelTab = 1;
				m_GroupTree = "axe";
				m_PerkFocus = "deep_cut";
			}
			if (state == "sawtab") { g.Owned.insert("axe"); g.ToolId = "axe"; m_PanelTab = 1; m_GroupTree = "hand_saw"; m_PerkFocus = ""; }
			if (state == "lucktab") { m_PanelTab = 3; m_PerkFocus = "fortune_strike"; g.Stock["coin"] = 60; g.PerkLevel["clover"] = 2; }
			if (state == "botstab") { for (SiteInstance& st : g.Sites) st.Built = st.Target->Hito.empty(); m_PanelTab = 2; m_PerkFocus = ""; g.Stock["coin"] = 12500; g.GenOwned["automaton"] = 12; g.GenOwned["crew"] = 3; }
			if (state == "chainsawtab") { m_PanelTab = 1; m_GroupTree = "chainsaw"; m_PerkFocus = "row_felling"; }
			if (state == "graph")
			{
				g.PerkLevel["strong_arm"] = 3;
				g.PerkLevel["woodcutter"] = 1;
				g.PerkLevel["esparto_gloves"] = 1;
				g.Stock["coin"] = 25;
				m_PerkFocus = "keen_ear";
			}
		}
		else if (state == "chute")
		{
			// the chute built and two logs rolling down it
			for (size_t i = 0; i < g.Sites.size() && i < 3; ++i) { g.Sites[i].Built = true; g.Sites[i].Delivered = g.Sites[i].Target->Amount; }
			g.Rolling = { 1.5f, 3.5f, 5.5f };
			g.Stock["coin"] = 30;
			g.CoinsEarned = 60;
		}
		else if (state == "mill")
		{
			// the whole small sawmill built, with wood in its piles
			for (SiteInstance& st : g.Sites) { st.Built = true; st.Delivered = st.Target->Amount; }
			g.Stock["log"] = 6;
			g.Stock["plank"] = 14;
			g.Stock["planed"] = 4;
			g.Stock["coin"] = 80;
			g.Stock["stone"] = 3;
			g.GenOwned["automaton"] = 2;
			g.GenOwned["crew"] = 2;
			for (int i = 0; i < 300; ++i) g.Tick(0.1f);   // half a minute: they are out at work
			for (const Bot& b : g.Bots) std::printf("mill: %s at plan %.1f %.1f\n", b.Kind.c_str(), b.At.x, -b.At.y);
			g.CoinsEarned = 300;
		}
		else if (state == "place")
		{
			// the workbench bought and in the hands, over the terrace (plan-bucle-base A3)
			g.Stock["coin"] = 14;
			for (size_t i = 0; i < g.Sites.size(); ++i)
				if (g.CanPlace(static_cast<int>(i))) { m_Placing = static_cast<int>(i); break; }
		}
		else if (state == "hito1" || state == "hito1work" || state == "forest" || state == "flume")
		{
			// hito 1 (instrucciones 2026-12-18 section 9 step 3): the mill complete and the planks for the hito (hito1); paid, its work half
			// done (hito1work); done, the forest open (forest); the log flume built with logs floating down it (flume)
			for (SiteInstance& st : g.Sites)
				if (st.Target->Hito.empty()) { st.Built = true; st.Delivered = st.Target->Amount; }
			g.Stock["coin"] = 60;
			g.Stock["log"] = 3;
			g.CoinsEarned = 400;
			const int h1 = g.HitoIndex("hito1");
			if (h1 >= 0)
			{
				HitoInstance& h = g.Hitos[static_cast<size_t>(h1)];
				for (const auto& [res, n] : h.Def->Cost) g.Stock[res] += n;
				if (state != "hito1")
				{
					g.PayHito(h1);
					h.Work = state == "hito1work" ? 0.5f * h.Def->WorkSeconds : h.Def->WorkSeconds;
					if (state != "hito1work") { h.Open = true; g.HitosOpened = 1; }
				}
			}
			g.Stock["plank"] += 12;
			if (state == "flume")
			{
				for (SiteInstance& st : g.Sites)
					if (st.Def->Id == m_Content.Hand.Flume.Element) { st.Built = true; st.Delivered = st.Target->Amount; }
				g.Floating = { 1.0f, 3.2f, 5.4f, 7.6f, 9.4f };
				g.CarriedLogs = 1;
			}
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

	// A chute's line, once built: from its mouth down to the log pile (or to the mouth of the chute below), a point every 2 m over the ground.
	const SiteInstance* SiteOf(const std::string& element) const
	{
		for (const SiteInstance& st : m_Game.Sites) if (st.Def->Id == element) return &st;
		return nullptr;
	}
	static glm::vec2 Mouth(const SiteInstance& st)
	{
		const float yaw = glm::radians(st.Yaw);
		return st.At + glm::vec2(std::sin(yaw), std::cos(yaw)) * 1.2f;   // the element's local +Z in world X, Z
	}
	std::vector<glm::vec3> ChuteLine(const Hands::ChuteDef& c) const
	{
		std::vector<glm::vec3> line;
		const SiteInstance* chute = SiteOf(c.Element);
		if (!chute || !chute->Built) return line;
		const Pile* pile = nullptr;
		for (const Pile& p : m_Piles) if (!p.Sale && p.Resource == m_Content.Hand.CutResource) pile = &p;
		if (!pile) return line;
		const glm::vec2 end = glm::vec2(pile->Position.x, pile->Position.z) + glm::normalize(chute->At - glm::vec2(pile->Position.x, pile->Position.z)) * 1.2f;
		const float bottom = GroundAt(end) + 0.6f;
		// a straight ramp on trestles (plan-bucle-base B): from over the mouth down to over its end, never under the ground
		const glm::vec2 a = Mouth(*chute), b = end;
		const float top = GroundAt(a) + 0.9f;
		const int n = std::max(2, static_cast<int>(glm::length(b - a) / 2.0f));
		bool bent = false;
		for (int i = 0; i <= n; ++i)
		{
			const float t = static_cast<float>(i) / static_cast<float>(n);
			const glm::vec2 q = a + (b - a) * t;
			const float straight = top + (bottom - top) * t, lowest = GroundAt(q) + 0.45f;
			bent |= i > 0 && i < n && lowest > straight;
			line.push_back({ q.x, std::max(straight, lowest), q.y });
		}
		// a ramp the ground never lifts is one piece, stretched from end to end: no joints between pieces (plan-isla-referencia 1d)
		if (!bent) line = { line.front(), line.back() };
		return line;
	}

	// The passes' rubble and their hitos' work (instrucciones 2026-12-18 section 4): while it is paid for, the rubble stands; as the work goes on it
	// sinks and shrinks with a tremble and the log steps go in one by one up the path; once the work is done only the steps (and the pillar) remain.
	void AddPasses()
	{
		for (const PassPiece& piece : m_PassPieces)
		{
			const float work = piece.Hito >= 0 ? m_Game.HitoProgress(piece.Hito) : 0.0f;
			const bool open = piece.Hito >= 0 && m_Game.Hitos[static_cast<size_t>(piece.Hito)].Open;
			if (piece.Step < 0)
			{
				if (open) continue;
				const float shake = work > 0.0f ? 0.03f * std::sin(m_Time * 37.0f) : 0.0f;
				glm::mat4 m = ElementMatrix(piece.Position + glm::vec3(shake, -work * piece.Def->Height * 0.15f, 0.0f), piece.Yaw, 1.0f);
				m = glm::scale(m, glm::vec3(1.0f - 0.45f * work, 1.0f - 0.45f * work, 1.0f - 0.45f * work));
				AddElement(*piece.Def, m, -1.0f, true);
				continue;
			}
			// step k goes in at (k + 1) / (steps + 1) of the work, rising out of the ground over a short while
			const float at = static_cast<float>(piece.Step + 1) / static_cast<float>(piece.Steps + 1);
			const float rise = open ? 1.0f : std::clamp((work - at) * static_cast<float>(piece.Steps + 1) * 2.0f, 0.0f, 1.0f);
			if (rise <= 0.0f) continue;
			AddElement(*piece.Def, ElementMatrix(piece.Position - glm::vec3(0.0f, 0.3f * (1.0f - rise), 0.0f), piece.Yaw, 1.0f), -1.0f, true);
		}
	}

	// The log flume once built: its trough piece by piece on its trestles, the water in it, the logs floating down to the water saw.
	void AddFlume()
	{
		const Hands::FlumeDef& f = m_Content.Hand.Flume;
		const SiteInstance* mouth = f.Element.empty() ? nullptr : SiteOf(f.Element);
		const std::vector<glm::vec3>& line = m_FlumeRun.Line;
		if (!mouth || !mouth->Built || line.size() < 2) return;
		for (size_t i = 0; i + 1 < line.size(); ++i)
		{
			const glm::vec3 a = line[i], b = line[i + 1], d = b - a;
			glm::mat4 m = glm::translate(glm::mat4(1.0f), (a + b) * 0.5f);
			m = glm::rotate(m, std::atan2(d.x, d.z), glm::vec3(0, 1, 0));
			m = glm::rotate(m, -std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))), glm::vec3(1, 0, 0));
			m_VisualCache->AddModel("inc_flume_run", 1.0f, 0, glm::scale(m, glm::vec3(1.0f, 1.0f, (glm::length(d) + 0.08f) / 2.0f)), m_Scene);
		}
		for (const FlumeRun::Leg& leg : m_FlumeRun.Legs)
		{
			const glm::mat4 t = glm::rotate(glm::translate(glm::mat4(1.0f), leg.Base), leg.Yaw, glm::vec3(0, 1, 0));
			m_VisualCache->AddModel("inc_trestle", 1.0f, 0, glm::scale(t, glm::vec3(1.0f, leg.Height, 1.0f)), m_Scene);
		}
		const float total = m_FlumeRun.Length();
		for (float left : m_Game.Floating)
		{
			float at = std::clamp(1.0f - left / std::max(f.Seconds, 0.01f), 0.0f, 1.0f) * total;
			for (size_t i = 0; i + 1 < line.size(); ++i)
			{
				const float seg = glm::length(line[i + 1] - line[i]);
				if (at > seg && i + 2 < line.size()) { at -= seg; continue; }
				const glm::vec3 d = line[i + 1] - line[i];
				// afloat: on the water, bobbing a little
				const float bob = 0.03f * std::sin(m_Time * 5.0f + left * 3.0f);
				const glm::vec3 pos = line[i] + d * std::clamp(at / std::max(seg, 0.01f), 0.0f, 1.0f) + glm::vec3(0.0f, 0.22f + bob, 0.0f);
				glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), pos), std::atan2(d.x, d.z), glm::vec3(0, 1, 0));
				m = glm::rotate(m, -std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))), glm::vec3(1, 0, 0));
				AddElement("log_lying", glm::translate(m, glm::vec3(0.0f, 0.0f, 0.7f)));
				break;
			}
		}
	}

	// The wooden automatons where they are; a log on a carrier's back; a little bob while they walk or work.
	void AddBots()
	{
		for (size_t i = 0; i < m_Game.Bots.size(); ++i)
		{
			const Bot& b = m_Game.Bots[i];
			const float bob = 0.05f * std::abs(std::sin(m_Game.Clock * 7.0f + static_cast<float>(i)));
			glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(b.At.x, GroundAt(b.At) + bob, b.At.y));
			m = glm::rotate(m, b.Yaw, glm::vec3(0, 1, 0));
			if (b.Working) m = glm::rotate(m, 0.15f * std::sin(m_Game.Clock * 12.0f), glm::vec3(1, 0, 0));
			AddElement("helper_bot", m);
			if (b.Carry > 0) AddElement("log_lying", glm::rotate(glm::translate(m, glm::vec3(0.0f, 1.3f, 0.0f)), glm::half_pi<float>(), glm::vec3(0, 1, 0)));
		}
	}

	void AddChute()
	{
		for (const Hands::ChuteDef& c : m_Content.Hand.Chutes) AddChuteLine(ChuteLine(c), m_Game.Rolling, c.Seconds);
	}

	void AddChuteLine(const std::vector<glm::vec3>& line, const std::vector<float>& logs, float seconds)
	{
		if (line.size() < 2) return;
		for (size_t i = 0; i + 1 < line.size(); ++i)
		{
			const glm::vec3 a = line[i], b = line[i + 1], d = b - a;
			glm::mat4 m = glm::translate(glm::mat4(1.0f), (a + b) * 0.5f);
			m = glm::rotate(m, std::atan2(d.x, d.z), glm::vec3(0, 1, 0));
			m = glm::rotate(m, -std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))), glm::vec3(1, 0, 0));
			m_VisualCache->AddModel("inc_chute_run", 1.0f, 0, glm::scale(m, glm::vec3(1.0f, 1.0f, glm::length(d) / 2.0f)), m_Scene);
			// trestles about every 1.6 m along the piece, each from the ground up to the trough (the ends rest on the hoppers and the pile)
			const float length = glm::length(glm::vec2(d.x, d.z));
			const int legs = std::max(1, static_cast<int>(length / 1.6f));
			for (int k = 1; k <= legs; ++k)
			{
				const float f = static_cast<float>(k) / static_cast<float>(legs + 1);
				const glm::vec3 c = a + d * f;
				const glm::vec2 q(c.x, c.z);
				const float under = c.y - GroundAt(q) - 0.1f;
				if (under < 0.35f) continue;
				glm::mat4 t = glm::translate(glm::mat4(1.0f), glm::vec3(c.x, GroundAt(q), c.z));
				t = glm::rotate(t, std::atan2(d.x, d.z) + glm::half_pi<float>(), glm::vec3(0, 1, 0));
				m_VisualCache->AddModel("inc_trestle", 1.0f, 0, glm::scale(t, glm::vec3(1.0f, under, 1.0f)), m_Scene);
			}
		}
		// the logs rolling down it
		float total = 0.0f;
		for (size_t i = 0; i + 1 < line.size(); ++i) total += glm::length(line[i + 1] - line[i]);
		for (float left : logs)
		{
			float at = std::clamp(1.0f - left / seconds, 0.0f, 1.0f) * total;
			for (size_t i = 0; i + 1 < line.size(); ++i)
			{
				const float seg = glm::length(line[i + 1] - line[i]);
				if (at > seg && i + 2 < line.size()) { at -= seg; continue; }
				const glm::vec3 d = line[i + 1] - line[i];
				const glm::vec3 pos = line[i] + d * std::clamp(at / std::max(seg, 0.01f), 0.0f, 1.0f) + glm::vec3(0.0f, 0.1f, 0.0f);
				glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), pos), std::atan2(d.x, d.z), glm::vec3(0, 1, 0));
				m = glm::rotate(m, -std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))), glm::vec3(1, 0, 0));
				AddElement("log_lying", glm::translate(m, glm::vec3(0.0f, 0.0f, 0.7f)));
				break;
			}
		}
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
		if (m_Blockout) return;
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
					glm::vec3 at = LogPosition(n) + axis * (0.35f * static_cast<float>(i));
					at.y = GroundAt({ at.x, at.z });
					// the log (inc_log: 1.4 m back along its local Z from its base) lies along the slope, both ends on the ground (phase 2: nothing floats)
					const glm::vec3 far = at - fall * 1.4f;
					const float pitch = std::asin(std::clamp((GroundAt({ far.x, far.z }) - at.y) / 1.4f, -0.9f, 0.9f));
					AddElement("log_lying", glm::rotate(ElementMatrix(at, glm::degrees(std::atan2(fall.x, fall.z)), 1.0f), pitch, glm::vec3(1, 0, 0)));
				}
				break;
			case NodeState::Sprout:
			{
				// the new pine grows beside the stump, on the ground there (phase 2: nothing floats over a slope)
				const glm::vec3 beside{ base.x + 0.45f, GroundAt({ base.x + 0.45f, base.z + 0.2f }), base.z + 0.2f };
				AddElement("pine_stump", ElementMatrix(base, n.Yaw, std::max(n.Scale, 0.6f)));
				AddElement("pine_sprout", ElementMatrix(beside, n.Yaw, 0.6f + 0.4f * n.Timer / hands.SproutSeconds));
				break;
			}
			case NodeState::Young:
			{
				const glm::vec3 beside{ base.x + 0.45f, GroundAt({ base.x + 0.45f, base.z + 0.2f }), base.z + 0.2f };
				AddElement("pine_young", ElementMatrix(beside, n.Yaw, 0.55f + 0.45f * n.Timer / hands.YoungSeconds));
				break;
			}
			}
		}

		for (const Replaced& r : m_Replaced)
			if (!m_Game.Built(r.Goal)) AddElement(*r.Def, ElementMatrix(r.Position, r.Yaw, 1.0f), -1.0f, true);
		AddChute();
		AddPasses();
		AddFlume();
		AddBots();
		if (m_Placing >= 0)
		{
			// the workbench in the hands: where it would stand, and stakes in a ring when the spot is free
			const SiteInstance& s = m_Game.Sites[static_cast<size_t>(m_Placing)];
			const glm::vec3 base(m_PlaceAt.x, GroundAt(m_PlaceAt) + (m_PlaceOk ? 0.0f : 0.25f), m_PlaceAt.y);
			AddElement(*s.Def, ElementMatrix(base, glm::degrees(m_Yaw) + 180.0f, 1.0f), -1.0f, false);
			if (m_PlaceOk) AddElement("pile_marker", ElementMatrix(glm::vec3(m_PlaceAt.x, GroundAt(m_PlaceAt), m_PlaceAt.y), 0.0f, 1.0f));
		}

		for (const SiteInstance& s : m_Game.Sites)
		{
			const glm::vec3 base(s.At.x, GroundAt(s.At), s.At.y);
			if (s.Built)
			{
				AddElement(*s.Def, ElementMatrix(base, s.Yaw, 1.0f), -1.0f, true);
				continue;
			}
			if (!s.Target->Replaces.empty()) continue;   // the old building stands there until the new one is built
			if (s.Target->Placed) continue;              // bought and placed by the player: nothing stands there before
			if (!s.Target->Follows.empty() && !m_Game.Built(s.Target->Follows)) continue;   // it will stand beside that one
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
			if (p.Sale)
			{
				AddElement(*p.Def, ElementMatrix(p.Position, p.Yaw, 1.0f), -1.0f, true);
				continue;
			}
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
		const float bob = m_Game.Carrying() ? -0.08f : 0.0f;
		frame[3] = glm::vec4(EyePosition() + r * 0.24f + u * (-0.27f + bob) + f * 0.42f, 1.0f);

		// the swing: from raised (rest) down through the strike and back
		const float s = m_SwingTime;
		float angle = 18.0f;
		if (s < 0.07f) angle = 18.0f - 60.0f * (s / 0.07f);
		else if (s < 0.32f) angle = -42.0f + 60.0f * ((s - 0.07f) / 0.25f);
		const glm::mat4 hand = glm::scale(glm::rotate(frame, glm::radians(angle), glm::vec3(1, 0, 0)), glm::vec3(0.8f));
		m_VisualCache->AddModel("inc_hand", 1.0f, 0, hand, m_Scene);
		const Tool& tool = m_Game.HeldTool();   // the active slot (keys 1-9, the wheel)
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
		float pitch = -3.0f;
		if (const std::vector<float> v = ParseNumbers(at); v.size() >= 3) { spawn = { v[0], v[1] }; yaw = v[2]; if (v.size() >= 4) pitch = v[3]; }
		m_Yaw = glm::radians(yaw);
		m_Pitch = glm::radians(pitch);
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
		// a pass's rubble closes it until its hito's work is done
		for (const PassPiece& piece : m_PassPieces)
			if (piece.Step < 0 && piece.Def->Obstacle > 0.0f && (piece.Hito < 0 || !m_Game.Hitos[static_cast<size_t>(piece.Hito)].Open))
				m_World.Obstacles.push_back({ { piece.Position.x, piece.Position.z }, piece.Def->Obstacle });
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
			if (!e || !m_Game.ZoneOpen(n.Zone)) continue;   // beyond a closed pass: out of reach until its hito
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
		for (const auto& [hito, at] : m_Pillars)
			if (hito >= 0) consider(Target::Kind::Hito, hito, at + glm::vec3(0.0f, 1.0f, 0.0f), 0.5f);
		// the scenery is named only when nothing usable is in sight (the shed over the workbench took its E, 2026-12-20)
		const bool usable = m_Target.What != Target::Kind::None;
		for (size_t i = 0; i < m_Placed.size() && !usable; ++i)
		{
			const PlacedElement& n = m_Placed[i];
			if (n.Def->Height * n.Scale < 0.3f) continue;   // the ground's dressing (earth, cobbles, rails) is not looked at
			if (n.Def->Id == "hito_pillar" && !m_Pillars.empty()) continue;   // its hito's label instead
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
		// Golpe a tiempo (propuesta-mejoras-mano.md 3): a click within the window either side of the swing's end is on the beat
		const float window = m_Game.Stats().Window;
		const bool down = m_CursorCaptured && input.IsMouseDown(GB::MouseButton::Left);
		const float before = m_Cooldown;
		m_Cooldown = std::max(0.0f, m_Cooldown - dt);
		if (m_Cooldown <= 0.0f) m_ReadyTime += dt;
		if (before > window && m_Cooldown <= window && m_Cooldown > 0.0f) PlaySound("ui", 2.2f, 0.12f);   // the tick: now
		if (down && !m_LmbWasDown)
		{
			m_StrikeQueued = true;
			m_QueuedPerfect = m_Swinging && ((m_Cooldown > 0.0f && m_Cooldown <= window) || (m_Cooldown <= 0.0f && m_ReadyTime <= window));
		}
		m_LmbWasDown = down;
		if (m_ReadyTime > 0.6f) m_Swinging = false;
		if (m_Cooldown > 0.0f || !(down || m_StrikeQueued)) return;
		const bool perfect = m_StrikeQueued && m_QueuedPerfect;
		m_StrikeQueued = false;
		m_QueuedPerfect = false;

		std::uniform_real_distribution<float> roll(0.0f, 1.0f);
		const Target t = m_Target;
		StrikeResult r;
		float mult = 1.0f, normal = 0.0f;
		std::string material = "wood";
		if (t.What == Target::Kind::Node && m_Game.CanStrike(t.Index))
		{
			NodeInstance& n = m_Game.Nodes[static_cast<size_t>(t.Index)];
			// it falls away from the player
			const glm::vec2 away = n.At - glm::vec2(m_Player.GetPosition().x, m_Player.GetPosition().z);
			if (glm::length(away) > 0.01f) n.FallYaw = std::atan2(-away.x, -away.y);
			material = n.Rule->Material;
			const int chained = m_Game.ChainFelled;
			mult = m_Game.Timed(perfect);
			normal = m_Game.Stats().Damage;
			LuckRolls luck;
			luck.Fortune = roll(m_Rng);
			luck.Coin = roll(m_Rng);
			luck.Golden = roll(m_Rng);
			r = m_Game.Strike(t.Index, roll(m_Rng), roll(m_Rng), mult, roll(m_Rng), roll(m_Rng), luck);
			if (r.Fortune) AddFloater(m_Lang.Text("Fortune strike! x{0}", m_Lang.Num(m_Content.Hand.FortuneMultiplier, 0)), Rgba(240, 200, 90), true);
			if (r.Golden) { AddFloater(m_Lang.Text("Golden pine! +{0} coins", m_Content.Hand.GoldenCoins), Rgba(255, 215, 80), true); PlaySound("step_stone", 1.6f, 1.0f); }
			if (m_Game.ChainFelled > chained) AddFloater(m_Lang.Text("Chain fell!"), Rgba(255, 170, 90), true);
		}
		else if (t.What == Target::Kind::Node && m_Game.CanSaw(t.Index))
		{
			// the hand saw (the active tool) on the log where the pine fell
			mult = m_Game.Timed(perfect);
			normal = m_Game.Stats().Damage;
			r = m_Game.Saw(t.Index, roll(m_Rng), mult, roll(m_Rng));
		}
		if (!r.Struck) return;

		m_Swinging = true;
		m_ReadyTime = 0.0f;
		if (perfect) AddFloater(m_Lang.Text("On the beat! x{0}", m_Lang.Num(mult, 1)), Rgba(90, 210, 200), true);
		if (t.What != Target::Kind::Site)
			m_Damage.push_back({ t.Point + glm::vec3(0.0f, 0.4f, 0.0f), r.Damage, r.Damage > normal * 1.01f + 1e-4f, 0.0f });
		m_Cooldown = m_Game.Stats().Interval;
		m_SwingTime = 0.0f;
		m_ShakeTime = 0.15f;
		SpawnChips(t.Point, material, r.Crit ? 9 : 5);
		PlaySound(material == "stone" || material == "metal" ? "step_stone" : "step_wood", r.Crit ? 1.25f : 0.85f + 0.15f * roll(m_Rng), r.Crit ? 1.0f : 0.8f);
		if (r.Crit) AddFloater(m_Lang.Text("Critical! x{0}", m_Lang.Num(m_Game.Stats().CritPower, 0)), Rgba(255, 200, 90), true);
		if (r.Finished && t.What == Target::Kind::Node && m_Game.Nodes[static_cast<size_t>(t.Index)].Rule->Plant)
			PlaySound("step_wood", 0.45f, 1.0f);   // the creak and the fall
		for (const auto& [res, n] : r.Gained) AddFloater("+" + std::to_string(n) + " " + ResourceName(res, n), Rgba(247, 243, 232), false);
	}

	// The tool slots (the director 2026-12-22): keys 1-9 pick a slot, the wheel the next or the one before; the model in the hand follows.
	void UpdateSlots(const GB::IInputSource& input)
	{
		const std::string before = m_Game.ToolId;
		for (int i = 0; i < 9; ++i)
		{
			const bool down = input.IsKeyDown(static_cast<GB::Key>(static_cast<int>(GB::Key::D1) + i));
			if (down && !m_DigitWasDown[i]) m_Game.SelectSlot(i);
			m_DigitWasDown[i] = down;
		}
		if (const float wheel = m_CursorCaptured ? input.GetScrollDelta() : 0.0f; wheel != 0.0f) m_Game.CycleTool(wheel < 0.0f ? 1 : -1);
		if (m_Game.ToolId != before) OnToolChanged();
	}

	void OnToolChanged()
	{
		m_SlotChanged = m_Time;
		m_Game.Streak = 0;
		PlaySound("ui", 1.4f, 0.35f);
	}

	// E: the action of what is in sight (the label says which).
	void Use()
	{
		const Target t = m_Target;
		Game& g = m_Game;
		if (t.What == Target::Kind::Node)
		{
			if (const int n = g.PickUp(t.Index); n > 0) { PlaySound("step_wood", 1.3f, 0.6f); return; }
			return;
		}
		if (t.What == Target::Kind::Site)
		{
			if (g.CanDeliver(t.Index))
			{
				const SiteInstance& s = g.Sites[static_cast<size_t>(t.Index)];
				const int n = g.Deliver(t.Index);
				AddFloater("-" + Big(n) + " " + ResourceName(s.Target->Resource, n), Rgba(230, 180, 120), false);
				PlaySound("step_wood", 0.7f, 0.9f);
				return;
			}
			if (const int n = g.Flume(t.Index); n > 0)
			{
				AddFloater(m_Lang.Text("{0} floating down", std::to_string(n) + " " + ResourceName(m_Content.Hand.CutResource, n)), Rgba(120, 200, 210), false);
				PlaySound("step_wood", 0.5f, 0.8f);
				return;
			}
			if (const int n = g.Chute(t.Index); n > 0)
			{
				AddFloater(m_Lang.Text("{0} rolling down", std::to_string(n) + " " + ResourceName(m_Content.Hand.CutResource, n)), Rgba(160, 210, 120), false);
				PlaySound("step_wood", 0.6f, 0.9f);
				return;
			}
			if (const std::string tool = g.CraftableAt(t.Index); !tool.empty() && g.Craft(tool, t.Index))
			{
				AddFloater(m_Lang.Text("Made: {0}", m_Lang.Name("tool", tool, tool)), Rgba(255, 220, 140), true);
				AddFloater(m_Lang.Text("In your hand (slot {0}): keys 1-9 or the wheel change the tool", g.ActiveSlot() + 1), Rgba(47, 168, 160), false);
				OnToolChanged();
				PlaySound("step_stone", 0.7f, 1.0f);
				return;
			}
			if (const Hands::Recipe* rc = g.Sites[static_cast<size_t>(t.Index)].Built ? m_Content.Hand.FindRecipe(g.Sites[static_cast<size_t>(t.Index)].Def->Id) : nullptr)
			{
				// a recipe without seconds is done at a press (Guille 2026-12-20: the planks at a click); the others keep their menu
				if (rc->Seconds <= 0.0f)
				{
					const int before = g.Count(rc->Output);
					if (g.Queue(rc->Output, -1) > 0)
					{
						const int made = g.Count(rc->Output) - before;
						std::string what = "+" + std::to_string(made) + " " + ResourceName(rc->Output, made);
						if (const Hands::Recipe* best = g.ActiveRecipe(rc->Output); best && EarlierRecipe(*best))
							what += "  (" + m_Lang.Text("{0} a {1}", best->PerInput, ResourceName(best->Input, 1)) + ")";
						AddFloater(what, Rgba(160, 210, 120), true);
						PlaySound("step_wood", 0.7f, 1.0f);
					}
					return;
				}
				m_CraftSite = t.Index;
				SetCursorCaptured(false);
				return;
			}
			return;
		}
		if (t.What == Target::Kind::Hito)
		{
			// the hito's payment at its pillar, in parts (Game decides what is owed and what is taken)
			if (const int n = g.PayHito(t.Index); n > 0)
			{
				const HitoInstance& h = g.Hitos[static_cast<size_t>(t.Index)];
				AddFloater("-" + std::to_string(n) + (h.Def->Cost.size() == 1 ? " " + ResourceName(h.Def->Cost.begin()->first, n) : std::string()), Rgba(230, 180, 120), false);
				PlaySound("step_wood", 0.7f, 0.9f);
				if (h.Paid)
				{
					AddFloater(m_Lang.Text("{0}: the work begins", m_Lang.Name("hito", h.Def->Id, h.Def->Id)), Rgba(255, 220, 140), true);
					PlaySound("step_stone", 0.5f, 1.0f);
					m_WorkThud = 0.4f;
				}
			}
			return;
		}
		if (t.What == Target::Kind::Pile && m_Piles[static_cast<size_t>(t.Index)].Sale)
		{
			const int before = g.Count("coin");
			if (!g.Sell().empty())
			{
				const int coins = g.Count("coin") - before;
				AddFloater("+" + Big(coins) + " " + ResourceName("coin", coins), Rgba(240, 200, 90), true);
				PlaySound("step_stone", 1.6f, 0.7f);
				PlaySound("step_stone", 1.9f, 0.5f);
			}
			return;
		}
		if (t.What == Target::Kind::Pile && g.Carrying())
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
				if (const std::string gain = GoalGain(*it->Target); !gain.empty()) m_Floaters.push_back({ gain, Rgba(160, 210, 120), 5.0f, 0.0f, false });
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
		for (DamageNumber& d : m_Damage) d.Age += dt;
		m_Damage.erase(std::remove_if(m_Damage.begin(), m_Damage.end(), [](const DamageNumber& d) { return d.Age >= 1.1f; }), m_Damage.end());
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
			if (t.CraftAt == station && !m_Game.Owns(t.Id)) return &t;
		return nullptr;
	}

	std::string Strikes(int n) const { return n == 1 ? m_Lang.Text("1 strike") : m_Lang.Text("{0} strikes", n); }

	// ---- "Qué ganas" (the director 2026-12-22: no purchase said what it was for): one line with what a goal or a tool gives, with its
	// numbers, computed from the data (the recipes, the prices, the chutes, the flume, the auto recipes, the tools' damage), never written by hand.

	int SalePrice(const std::string& resource) const
	{
		const auto it = m_Content.Econ.SalePrices.find(resource);
		return it == m_Content.Econ.SalePrices.end() ? 0 : it->second;
	}

	int GoalOrder(const std::string& element) const
	{
		for (size_t i = 0; i < m_Content.Econ.Goals.size(); ++i) if (m_Content.Econ.Goals[i].Unlocks == element) return static_cast<int>(i);
		return -1;
	}

	// (ASCII first letters only: the names that start with an accent stay as they are)
	static std::string LowerFirst(std::string s)
	{
		if (!s.empty() && s[0] >= 'A' && s[0] <= 'Z') s[0] = static_cast<char>(s[0] - 'A' + 'a');
		return s;
	}

	static std::string UpperFirst(std::string s)
	{
		if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 'a' + 'A');
		return s;
	}

	// The goal that builds an element ("" none): a station's goal, for its name ("Banco mejorado").
	std::string GoalIdOf(const std::string& element) const
	{
		for (const Goal& g : m_Content.Econ.Goals) if (g.Unlocks == element) return g.Id;
		return "";
	}

	// The recipe of a station made before `r` that turns the same input into the same output (the workbench before the saw bench), nullptr none.
	const Hands::Recipe* EarlierRecipe(const Hands::Recipe& r) const
	{
		const Hands::Recipe* best = nullptr;
		for (const Hands::Recipe& o : m_Content.Hand.Recipes)
			if (&o != &r && o.Input == r.Input && o.Output == r.Output && GoalOrder(o.Station) < GoalOrder(r.Station) && (!best || o.PerInput > best->PerInput)) best = &o;
		return best;
	}

	// What a goal's building gives ("" nothing to say): its recipe, against the station before it; what it works alone; its chute or flume.
	std::string GoalGain(const Goal& goal) const
	{
		const Hands& h = m_Content.Hand;
		const std::string& el = goal.Unlocks;
		if (const Hands::Recipe* r = h.FindRecipe(el))
		{
			const std::string out = ResourceName(r->Output, r->PerInput), title = UpperFirst(ResourceName(r->Output, 2));
			if (const Hands::Recipe* before = EarlierRecipe(*r))
				return m_Lang.Text("{0}: 1 {1} -> {2} {3} (before {4}): +{5} coins a {1}", title, ResourceName(r->Input, 1), r->PerInput, out, before->PerInput,
					(r->PerInput - before->PerInput) * SalePrice(r->Output));
			if (SalePrice(r->Input) > 0)
				return m_Lang.Text("{0}: 1 {1} -> {2} {3}, {4} coins each (1 {1} sells for {5})", title, ResourceName(r->Input, 1), r->PerInput, out, SalePrice(r->Output), SalePrice(r->Input));
			return m_Lang.Text("{0}: 1 {1} -> {2} {3}, {4} coins each", title, ResourceName(r->Input, 1), r->PerInput, out, SalePrice(r->Output));
		}
		for (const Hands::Recipe& r : h.AutoRecipes)
			if (r.Goal == goal.Id)
				return m_Lang.Text("Works the pile alone: 1 {0} -> {1} {2} every {3} s ({4} {5} a minute)", ResourceName(r.Input, 1), r.PerInput, ResourceName(r.Output, r.PerInput),
					m_Lang.Num(r.Seconds, 0), static_cast<int>(std::lround(60.0f / std::max(r.Seconds, 0.01f) * static_cast<float>(r.PerInput))), ResourceName(r.Output, 2));
		if (const Hands::ChuteDef* c = h.FindChute(el))
			return m_Lang.Text("Logs dropped at its mouth roll down to the log pile in {0} s: no carrying them down", m_Lang.Num(c->Seconds, 0));
		if (!h.Flume.Element.empty() && el == h.Flume.Element)
			return m_Lang.Text("Logs dropped at its mouth float down to the {0} in {1} s", LowerFirst(m_Lang.Name("goal", h.Flume.To, h.Flume.To)), m_Lang.Num(h.Flume.Seconds, 0));
		return "";
	}

	// What a goal opens besides (the tools made after it, the automation): "Opens: Hacha, Autómata leñador" ("" nothing).
	std::string GoalOpens(const Goal& goal) const
	{
		std::string list;
		for (const Tool& tool : m_Content.Hand.Tools)
			if (tool.After == goal.Id) list += (list.empty() ? "" : ", ") + m_Lang.Name("tool", tool.Id, tool.Id);
		for (const Economy::Generator& gen : m_Content.Econ.Generators)
			if (gen.After == goal.Id) list += (list.empty() ? "" : ", ") + m_Lang.Name("generator", gen.Id, gen.Id);
		for (const Hito& hi : m_Content.Econ.Hitos)
			if (hi.After == goal.Id) list += (list.empty() ? "" : ", ") + m_Lang.Name("hito", hi.Id, hi.Id);
		return list.empty() ? "" : m_Lang.Text("Opens: {0}", list);
	}

	// What a tool gives, against the hand: its damage and the strikes a pine takes; a saw, the planks it saws where the pine falls.
	std::string ToolGain(const Tool& tool) const
	{
		const HandStats st = m_Game.StatsFor(tool.Id), hand = m_Game.StatsFor("hands");
		const float pine = m_Content.Hand.FindNode("pine") ? m_Content.Hand.FindNode("pine")->Health : 8.0f;
		std::string line = m_Lang.Text("Damage {0} a strike (hand {1}): a pine in {2} (by hand {3})", m_Lang.Num(st.Damage, 1), m_Lang.Num(hand.Damage, 1),
			Strikes(m_Game.StrikesFor(pine, st)), Strikes(m_Game.StrikesFor(pine, hand)));
		if (std::fabs(st.Interval - hand.Interval) > 1e-3f) line += ", " + m_Lang.Text("a strike every {0} s (hand {1} s)", m_Lang.Num(st.Interval, 2), m_Lang.Num(hand.Interval, 2));
		if (tool.Role == "saw")
			line = m_Lang.Text("Saws the log where the pine falls: {0} planks in {1}, into your arms (no carrying logs down)", st.SawPlanks,
				Strikes(m_Game.StrikesFor(m_Content.Hand.SawHealth, st))) + ". " + line;
		return line;
	}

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
				action = g.Full(t.Index) ? m_Lang.Text("Your load is full: sell at the box") : m_Lang.Text(n.Rule->Plant ? "[click] fell" : "[click] strike");
				break;
				case NodeState::Fallen:
				name = ElementName("log_lying");
				action = g.CanPickUp(t.Index) ? m_Lang.Text("[E] carry the log") : m_Lang.Text("Your arms are full: take it down first");
				if (!g.SawTool())
				{
					// a saw owned but not in hand: which key takes it
					const std::vector<std::string> slots = g.Slots();
					for (size_t k = 0; k < slots.size(); ++k)
						if (const Tool* tl = m_Content.Hand.FindTool(slots[k]); tl && tl->Role == "saw")
							action += "   " + m_Lang.Text("[{0}] {1}: saw it here", static_cast<int>(k) + 1, m_Lang.Name("tool", tl->Id, tl->Id));
				}
				else if (const Tool* saw = g.SawTool())
				{
					const HandStats st = g.StatsFor(saw->Id);
					action += "   " + (g.CanSaw(t.Index) ? m_Lang.Text("[click] saw: {0}", std::to_string(st.SawPlanks) + " " + ResourceName(m_Content.Hand.CutOutput, st.SawPlanks) + ", " +
						Strikes(g.StrikesFor(n.Health > 0.0f ? n.Health : m_Content.Hand.SawHealth, st))) : m_Lang.Text("Arms full of planks"));
					if (n.Health > 0.0f) health = n.Health / m_Content.Hand.SawHealth;
				}
				break;
			case NodeState::Stump:
				name = ElementName("pine_stump");
				action = m_Lang.Text("Grows back in {0} s", static_cast<int>(std::lround((m_Content.Hand.StumpSeconds - n.Timer + m_Content.Hand.SproutSeconds + m_Content.Hand.YoungSeconds) / g.Stats().Grow)));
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
				name += " - " + Big(s.Delivered) + "/" + Big(s.Target->Amount) + " " + ResourceName(s.Target->Resource);
				health = static_cast<float>(s.Delivered) / static_cast<float>(s.Target->Amount);
				if (s.Target->Placed) action = m_Lang.Text("[B] buy and place it");
				else if (!s.Target->Hito.empty() && !g.HitoOpen(s.Target->Hito)) action = m_Lang.Text("Site: after {0}", m_Lang.Name("hito", s.Target->Hito, s.Target->Hito));
				else if (t.Index != g.CurrentSiteIndex()) action = m_Lang.Text("Site: after {0}", m_Lang.Name("goal", g.CurrentSite() ? g.CurrentSite()->Target->Id : "", ""));
				else if (s.Target->Resource == "coin")
					action = g.CanDeliver(t.Index) ? m_Lang.Text("[E] pay {0} here", Big(s.Target->Amount - s.Delivered) + " " + ResourceName("coin", 2))
						: m_Lang.Text("You need {0} more", Big(s.Target->Amount - s.Delivered - g.Count("coin")) + " " + ResourceName("coin", 2));
				else if (g.CanDeliver(t.Index)) action = m_Lang.Text("[E] deliver");
				else action = m_Lang.Text("Bring {0}", ResourceName(s.Target->Resource));
				// what you gain (the director 2026-12-22) and what it opens
				if (const std::string gain = GoalGain(*s.Target); !gain.empty()) action += "\n" + gain;
				if (const std::string opens = GoalOpens(*s.Target); !opens.empty()) action += "\n" + opens;
				return;
			}
			std::vector<std::string> actions;
			if (const Hands::FlumeDef& fl = m_Content.Hand.Flume; !fl.Element.empty() && s.Def->Id == fl.Element)
			{
				// the flume's mouth: what dropping the logs does, and that without the water saw they wait on its pile
				const bool saw = g.Built(fl.To);
				action = g.CarriedLogs > 0 ? m_Lang.Text("[E] drop the logs in the flume") : saw ? m_Lang.Text("Logs dropped here float down to the water saw") : "";
				if (!saw) action += (action.empty() ? "" : "   ") + m_Lang.Text("Without the water saw the logs stay on its pile");
				if (!g.Floating.empty()) name += " - " + m_Lang.Text("{0} floating", g.Floating.size());
				return;
			}
			if (const Hands::ChuteDef* cd = m_Content.Hand.FindChute(s.Def->Id))
			{
				action = g.CarriedLogs > 0 ? m_Lang.Text("[E] drop the logs in the chute")
					: m_Lang.Text("Logs dropped here roll down to the log pile in {0} s", m_Lang.Num(cd->Seconds, 0));
				if (const size_t n = g.Rolling.size(); n > 0) name += " - " + m_Lang.Text("{0} rolling", n);
				return;
			}
			std::string toolGain;
			if (const std::string tool = g.CraftableAt(t.Index); !tool.empty())
			{
				actions.push_back(m_Lang.Text("[E] make: {0}", m_Lang.Name("tool", tool, tool)));
				if (const Tool* def = m_Content.Hand.FindTool(tool)) toolGain = m_Lang.Name("tool", tool, tool) + ": " + ToolGain(*def);
			}
			else if (const Tool* next = NextTool(s.Def->Id))
			{
				// the tool made here that is not yet affordable: its price, and what it waits for
				std::string cost;
				for (const auto& [res, n] : next->CraftCost) cost += (cost.empty() ? "" : " + ") + std::to_string(n) + " " + ResourceName(res, n);
				std::string line = m_Lang.Name("tool", next->Id, next->Id) + ": " + cost;
				if (!next->After.empty() && !g.Built(next->After)) line += " (" + m_Lang.Text("after {0}", m_Lang.Name("goal", next->After, next->After)) + ")";
				actions.push_back(line);
				toolGain = m_Lang.Name("tool", next->Id, next->Id) + ": " + ToolGain(*next);
			}
			if (const Hands::Recipe* rc = s.Built ? m_Content.Hand.FindRecipe(s.Def->Id) : nullptr)
			{
				if (rc->Seconds > 0.0f) actions.push_back(m_Lang.Text("[E] make (menu)"));
				else if (const Hands::Recipe* best = g.ActiveRecipe(rc->Output); best && g.Queueable(rc->Output) > 0)
				{
					const int n = g.Queueable(rc->Output);
					actions.push_back(m_Lang.Text("[E] cut {0} into {1}", std::to_string(n) + " " + ResourceName(best->Input, n),
						std::to_string(n * best->PerInput) + " " + ResourceName(rc->Output, n * best->PerInput)));
				}
				else actions.push_back(m_Lang.Text("Bring {0}", ResourceName(rc->Input)));
				// the better station's effect, where it is felt (the saw bench: 4 planks a log at the workbench too)
				if (const Hands::Recipe* best = g.ActiveRecipe(rc->Output); best)
				{
					if (const Hands::Recipe* before = EarlierRecipe(*best))
						toolGain = (toolGain.empty() ? "" : toolGain + "\n") + m_Lang.Text("{0} {1} a {2} with the {3} (before {4})", best->PerInput, ResourceName(rc->Output, best->PerInput),
							ResourceName(best->Input, 1), m_Lang.Name("goal", GoalIdOf(best->Station), best->Station), before->PerInput);
					else if (const Goal* own = m_Content.Econ.FindGoal(GoalIdOf(rc->Station)); own && best == rc)
						toolGain = (toolGain.empty() ? "" : toolGain + "\n") + GoalGain(*own);
				}
				if (const auto it = g.Lines.find(rc->Output); it != g.Lines.end() && it->second.Queued > 0)
					name += " - " + m_Lang.Text("{0} in the queue", std::to_string(it->second.Queued) + " " + ResourceName(rc->Input, it->second.Queued));
			}
			for (const Hands::Recipe& rc : m_Content.Hand.AutoRecipes)
				if (s.Built && rc.Goal == s.Target->Id)
					actions.push_back(m_Lang.Text("Saws the pile's logs alone: {0} planks every {1} s", rc.PerInput, m_Lang.Num(rc.Seconds, 0)));
			for (const std::string& a : actions) action += (action.empty() ? "" : "   ") + a;
			if (!toolGain.empty()) action += (action.empty() ? "" : "\n") + toolGain;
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
					const auto [res, n] = g.SaleLot();
					const std::string what = std::to_string(n) + " " + ResourceName(res, n);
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
		if (t.What == Target::Kind::Hito)
		{
			const HitoInstance& h = g.Hitos[static_cast<size_t>(t.Index)];
			name = HitoName(h);
			if (h.Open) { action = m_Lang.Text("Bought: the pass is open"); return; }
			if (h.Paid)
			{
				health = g.HitoProgress(t.Index);
				action = m_Lang.Text("The work is under way: {0} s", static_cast<int>(std::ceil((1.0f - health) * h.Def->WorkSeconds)));
				return;
			}
			name += ": " + HitoOwed(h);
			health = HitoPaidShare(h);
			if (!g.HitoOffered(t.Index)) action = h.Def->After.empty() ? m_Lang.Text("Comes later") : m_Lang.Text("First: {0}", m_Lang.Name("goal", h.Def->After, h.Def->After));
			else if (h.Def->Cost.count("coin") && h.Def->Cost.size() == 1)
			{
				const auto it = h.Delivered.find("coin");
				const int owe = h.Def->Cost.at("coin") - (it == h.Delivered.end() ? 0 : it->second);
				action = g.CanPayHito(t.Index) ? m_Lang.Text("[E] pay {0} here", Big(owe) + " " + ResourceName("coin", 2))
					: m_Lang.Text("You need {0} more", Big(owe - g.Count("coin")) + " " + ResourceName("coin", 2));
			}
			else if (g.CanPayHito(t.Index)) action = m_Lang.Text("[E] deliver");
			else
			{
				std::string what;
				for (const auto& [res, n] : h.Def->Cost) what += (what.empty() ? "" : ", ") + ResourceName(res);
				action = m_Lang.Text("Bring {0}", what);
			}
			return;
		}
		if (t.What == Target::Kind::Static) name = ElementName(m_Placed[static_cast<size_t>(t.Index)].Def->Id);
	}

	// A hito as the player reads it: "Hito 1 - paso al bosque", what was delivered of its cost ("30/90 tablones") and its share
	std::string HitoName(const HitoInstance& h) const { return m_Lang.Name("hito", h.Def->Id, h.Def->Id); }

	// A big number as the incremental games show it (the director 2026-12-21: abbreviations): 950, 12,3 K, 4,56 M, 7,8 B, 1,2 T.
	std::string Big(double v) const
	{
		static const char* units[] = { "", "K", "M", "B", "T" };
		if (v < 1000.0) return std::to_string(static_cast<long long>(std::floor(v + 1e-6)));
		int u = 0;
		while (v >= 1000.0 && u < 4) { v /= 1000.0; ++u; }
		return m_Lang.Num(static_cast<float>(v), v < 10.0 ? 2 : v < 100.0 ? 1 : 0) + " " + units[u];
	}
	// A rate: one decimal while it is small.
	std::string Rate(double v) const { return v < 10.0 ? m_Lang.Num(static_cast<float>(v), 1) : Big(v); }

	// A step's line in the list: its text (a goal or hito: its name) and, while it counts, "(have/need)".
	std::string StepText(const Economy::Step& st, bool counter) const
	{
		std::string line;
		if (st.Kind == "goal") line = m_Lang.Text("Build: {0}", m_Lang.Name("goal", st.Target, st.Target));
		else if (st.Kind == "hito")
		{
			for (const HitoInstance& hi : m_Game.Hitos) if (hi.Def->Id == st.Target) line = m_Lang.Text("Pay {0} at its pillar", HitoName(hi));
		}
		else line = m_Lang.Text(st.Text.c_str());
		if (!counter) return line;
		int have = 0, need = 0;
		m_Game.StepCount(st, have, need);
		if (need > 0) return line + "  (" + Big(std::min(have, need)) + "/" + Big(need) + ")";
		if (st.Kind == "goal")
			for (const SiteInstance& site : m_Game.Sites)
				if (site.Target->Id == st.Target)
				{
					const int got = site.Target->Placed ? std::min(m_Game.Count(site.Target->Resource), site.Target->Amount) : site.Delivered;
					return line + "  (" + Big(got) + "/" + Big(site.Target->Amount) + " " + ResourceName(site.Target->Resource) + ")";
				}
		return line;
	}

	// The steps list on the left, under the resources (propuesta-progresion 3, the director 2026-12-21): the last done, the current one with
	// its count and what it opens, the next two. The steps and their texts are data (economy.json steps).
	void DrawSteps(ImDrawList* dl, float y, float s)
	{
		const auto& steps = m_Content.Econ.Steps;
		if (steps.empty()) return;
		const ImU32 text = Rgba(247, 243, 232), dim = Rgba(160, 156, 148), sea = Rgba(47, 168, 160), gold = Rgba(240, 200, 90), terracotta = Rgba(192, 91, 46);
		const int done = m_Game.StepsDone, n = static_cast<int>(steps.size());
		struct Row { std::string Text; ImU32 Colour; int Mark; };   // mark: 0 done, 1 current, 2 next, 3 what it opens
		std::vector<Row> rows;
		for (int i = std::max(0, done - 1); i < std::min(n, done + 3); ++i)
		{
			const Economy::Step& st = steps[static_cast<size_t>(i)];
			rows.push_back({ StepText(st, i == done), i < done ? dim : i == done ? text : dim, i < done ? 0 : i == done ? 1 : 2 });
			if (i == done && !st.Opens.empty()) rows.push_back({ m_Lang.Text("Opens: {0}", m_Lang.Text(st.Opens.c_str())), gold, 3 });
		}
		if (done >= n) rows.push_back({ m_Lang.Text("All the steps of this version are done"), sea, 0 });
		const std::string title = m_Lang.Text("Steps");
		float width = ImGui::CalcTextSize(title.c_str()).x;
		for (const Row& r : rows) width = std::max(width, ImGui::CalcTextSize(r.Text.c_str()).x + (r.Mark == 3 ? 34.0f : 22.0f) * s);
		const float line = ImGui::GetTextLineHeight() + 8.0f * s, x = 24.0f * s;
		Box(dl, { 14.0f * s, y - 4.0f * s }, { x + width + 14.0f * s, y + line * static_cast<float>(rows.size() + 1) + 4.0f * s });
		dl->AddText({ x, y }, gold, title.c_str());
		y += line;
		for (const Row& r : rows)
		{
			const ImVec2 c(x + 6.0f * s, y + ImGui::GetTextLineHeight() * 0.5f);
			if (r.Mark == 0) dl->AddCircleFilled(c, 4.0f * s, sea, 12);
			else if (r.Mark == 1) dl->AddCircleFilled(c, 5.0f * s, terracotta, 12);
			else if (r.Mark == 2) dl->AddCircle(c, 4.0f * s, dim, 12, 1.5f * s);
			dl->AddText({ x + (r.Mark == 3 ? 34.0f : 22.0f) * s, y }, r.Colour, r.Text.c_str());
			y += line;
		}
	}

	// Where the current step's element is (economy.json steps at): the nearest one standing of a node, the sell box, or a built site.
	bool StepMark(glm::vec3& at, std::string& name) const
	{
		const Economy::Step* st = m_Game.CurrentStep();
		if (!st || st->At.empty()) return false;
		const glm::vec2 me(m_Player.GetPosition().x, m_Player.GetPosition().z);
		float best = 1e9f;
		for (const NodeInstance& n : m_Game.Nodes)
			if (n.Element == st->At && n.State == NodeState::Standing && m_Game.ZoneOpen(n.Zone) && glm::length(n.At - me) < best)
			{
				best = glm::length(n.At - me);
				const Element* e = m_Content.FindElement(n.Element);
				at = NodeBase(n) + glm::vec3(0.0f, (e ? e->Height * n.Scale : 1.5f) + 0.8f, 0.0f);
			}
		if (best > 1e8f)
			for (const Pile& p : m_Piles)
				if (p.Def && p.Def->Id == st->At) { at = p.Position + glm::vec3(0.0f, p.Def->Height + 0.8f, 0.0f); best = 0.0f; }
		if (best > 1e8f)
			for (const SiteInstance& site : m_Game.Sites)
				if (site.Built && site.Target->Unlocks == st->At) { at = { site.At.x, GroundAt(site.At) + site.Def->Height + 0.8f, site.At.y }; best = 0.0f; }
		if (best > 1e8f) return false;
		name = ElementName(st->At);
		return true;
	}
	std::string HitoOwed(const HitoInstance& h) const
	{
		std::string out;
		for (const auto& [res, n] : h.Def->Cost)
		{
			const auto it = h.Delivered.find(res);
			out += (out.empty() ? "" : ", ") + Big(it == h.Delivered.end() ? 0 : it->second) + "/" + Big(n) + " " + ResourceName(res);
		}
		return out;
	}
	float HitoPaidShare(const HitoInstance& h) const
	{
		int cost = 0, done = 0;
		for (const auto& [res, n] : h.Def->Cost)
		{
			const auto it = h.Delivered.find(res);
			cost += n;
			done += std::min(n, it == h.Delivered.end() ? 0 : it->second);
		}
		return cost > 0 ? static_cast<float>(done) / static_cast<float>(cost) : 0.0f;
	}

	void Box(ImDrawList* dl, ImVec2 a, ImVec2 b) const { dl->AddRectFilled(a, b, Rgba(20, 28, 36, 160), 5.0f * m_UiScale); }

	void DrawHud(float w, float h)
	{
		ImDrawList* dl = ImGui::GetForegroundDrawList();
		const float s = m_UiScale;
		const ImU32 text = Rgba(247, 243, 232), terracotta = Rgba(192, 91, 46), sea = Rgba(47, 168, 160), dim = Rgba(200, 196, 186);
		const Game& g = m_Game;

		if (m_Panel) return;   // the perk graph has the screen (its own coins line)
		// resources: the home piles, the pockets and the tool in hand
		std::vector<std::string> lines;
		lines.push_back(m_Lang.Text("Coins") + "   " + Big(g.Count("coin")) + (g.CoinsPerSecond() > 0.0 ? "   " + m_Lang.Text("{0}/s", "+" + Rate(g.CoinsPerSecond())) : std::string()));
		lines.push_back(m_Lang.Text("Logs") + "   " + std::to_string(g.Count(m_Content.Hand.CutResource)));
		lines.push_back(m_Lang.Text("Planks") + "   " + std::to_string(g.Count(m_Content.Hand.CutOutput)));
		if (g.Count("planed") > 0 || g.Built("planer")) lines.push_back(m_Lang.Text("Planed") + "   " + std::to_string(g.Count("planed")));
		lines.push_back(m_Lang.Text("Stone") + "   " + std::to_string(g.Count("stone")));
		float y = 14.0f * s;
		for (size_t i = 0; i < lines.size(); ++i)
		{
			const ImVec2 size = ImGui::CalcTextSize(lines[i].c_str());
			Box(dl, { 14.0f * s, y - 4.0f * s }, { 14.0f * s + size.x + 20.0f * s, y + size.y + 4.0f * s });
			dl->AddText({ 24.0f * s, y }, i == 0 ? Rgba(240, 200, 90) : text, lines[i].c_str());
			y += size.y + 12.0f * s;
		}

		// the goal: the current site's delivery, and its bar
		{
			std::string line, gain;   // gain: what the goal gives, under its bar (the director 2026-12-22)
			float frac = 0.0f;
			const Meta meta = g.CurrentMeta();
			if (meta.What == Meta::Kind::Hito)
			{
				// after the mill: the hito, paid at its pillar, then its work
				const HitoInstance& hi = g.Hitos[static_cast<size_t>(meta.Index)];
				if (hi.Paid)
				{
					frac = g.HitoProgress(meta.Index);
					line = HitoName(hi) + ": " + m_Lang.Text("the work, {0} s left", static_cast<int>(std::ceil((1.0f - frac) * hi.Def->WorkSeconds)));
				}
				else
				{
					line = HitoName(hi) + ": " + HitoOwed(hi) + (g.CanPayHito(meta.Index) ? "   " + m_Lang.Text("[E] at its pillar") : "");
					frac = HitoPaidShare(hi);
				}
			}
			else if (const SiteInstance* site = meta.What == Meta::Kind::Site ? &g.Sites[static_cast<size_t>(meta.Index)] : nullptr)
			{
				gain = GoalGain(*site->Target);
				line = m_Lang.Name("goal", site->Target->Id, site->Target->Id) + "  -  " + Big(site->Delivered) + "/" + Big(site->Target->Amount) +
					" " + ResourceName(site->Target->Resource);
				frac = static_cast<float>(site->Delivered) / static_cast<float>(site->Target->Amount);
				if (site->Target->Placed)
				{
					const int have = std::min(g.Count(site->Target->Resource), site->Target->Amount);
					line = m_Lang.Name("goal", site->Target->Id, site->Target->Id) + "  -  " + Big(have) + "/" + Big(site->Target->Amount) + " " +
						ResourceName(site->Target->Resource) + (have >= site->Target->Amount ? "   " + m_Lang.Text("[B] buy and place it") : "");
					frac = static_cast<float>(have) / static_cast<float>(site->Target->Amount);
				}
			}
			else
			{
				line = m_Lang.Text("The sawmill, hito 1 and the log flume are complete: this version ends here (the cave and the vega come next)");
				frac = 1.0f;
			}
			const ImVec2 size = ImGui::CalcTextSize(line.c_str());
			const ImVec2 gs = gain.empty() ? ImVec2(0.0f, 0.0f) : ImGui::CalcTextSize(gain.c_str());
			const float half = 0.5f * std::max(size.x, gs.x);
			const float x0 = w * 0.5f - half - 18.0f * s, x1 = w * 0.5f + half + 18.0f * s, y0 = 12.0f * s;
			const float extra = gain.empty() ? 0.0f : gs.y + 8.0f * s;
			Box(dl, { x0, y0 }, { x1, y0 + size.y + 18.0f * s + extra });
			dl->AddText({ (w - size.x) * 0.5f, y0 + 6.0f * s }, text, line.c_str());
			dl->AddRectFilled({ x0 + 10.0f * s, y0 + size.y + 11.0f * s }, { x1 - 10.0f * s, y0 + size.y + 13.0f * s }, Rgba(255, 255, 255, 50));
			dl->AddRectFilled({ x0 + 10.0f * s, y0 + size.y + 11.0f * s }, { x0 + 10.0f * s + (x1 - x0 - 20.0f * s) * frac, y0 + size.y + 13.0f * s }, terracotta);
			if (!gain.empty()) dl->AddText({ (w - gs.x) * 0.5f, y0 + size.y + 19.0f * s }, Rgba(160, 210, 120), gain.c_str());
		}

		DrawSteps(dl, y + 8.0f * s, s);

		// the current goal's site, marked over the world while it is far (a first player finds where the logs go)
		const Meta meta = g.CurrentMeta();
		const SiteInstance* site = meta.What == Meta::Kind::Site ? &g.Sites[static_cast<size_t>(meta.Index)] : nullptr;
		const auto pillar = meta.What == Meta::Kind::Hito ? m_Pillars.find(meta.Index) : m_Pillars.end();
		glm::vec3 stepAt;
		std::string stepName;
		const bool stepMark = StepMark(stepAt, stepName);
		if ((stepMark || (site && !site->Target->Placed) || pillar != m_Pillars.end()) && !m_Panel)
		{
			const GB::Camera cam = BuildCamera();
			const glm::mat4 vp = glm::perspective(glm::radians(m_FovY), w / std::max(h, 1.0f), cam.NearPlane, cam.FarPlane) * glm::lookAt(cam.Position, cam.Target, glm::vec3(0, 1, 0));
			const glm::vec3 at = stepMark ? stepAt : site ? glm::vec3(site->At.x, GroundAt(site->At) + site->Def->Height + 1.2f, site->At.y) : pillar->second + glm::vec3(0.0f, 2.9f, 0.0f);
			const glm::vec4 clip = vp * glm::vec4(at, 1.0f);
			const float distance = glm::length(at - cam.Position);
			if (clip.w > 0.1f && distance > 6.0f)
			{
				const ImVec2 p((clip.x / clip.w * 0.5f + 0.5f) * w, (0.5f - clip.y / clip.w * 0.5f) * h);
				if (p.x > 0.0f && p.x < w && p.y > 0.0f && p.y < h)
				{
					const float r = 7.0f * s;
					dl->AddQuadFilled({ p.x, p.y - r }, { p.x + r, p.y }, { p.x, p.y + r }, { p.x - r, p.y }, terracotta);
					const std::string label = (stepMark ? stepName : site ? m_Lang.Name("goal", site->Target->Id, site->Target->Id) : HitoName(g.Hitos[static_cast<size_t>(meta.Index)])) + "  " +
						std::to_string(static_cast<int>(distance)) + " m";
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
		// the swing: a ring closing round the crosshair, its last stretch gold (the window of Golpe a tiempo)
		if (!m_Panel && m_Swinging)
		{
			const HandStats st = g.Stats();
			const float progress = 1.0f - m_Cooldown / std::max(st.Interval, 0.01f), rr = 15.0f * s;
			const float a0 = -0.5f * kPi, winStart = 1.0f - st.Window / std::max(st.Interval, 0.01f);
			dl->PathArcTo(c, rr, a0 + 2.0f * kPi * winStart, a0 + 2.0f * kPi, 16);
			dl->PathStroke(Rgba(240, 200, 90, 120), 0, 3.0f * s);
			dl->PathArcTo(c, rr, a0, a0 + 2.0f * kPi * std::clamp(progress, 0.0f, 1.0f), 32);
			const bool inWindow = (m_Cooldown > 0.0f && m_Cooldown <= st.Window) || (m_Cooldown <= 0.0f && m_ReadyTime <= st.Window);
			dl->PathStroke(inWindow ? Rgba(255, 215, 100) : Rgba(247, 243, 232, 170), 0, (inWindow ? 3.5f : 2.0f) * s);
			if (g.Streak > 1)
			{
				const std::string streak = m_Lang.Text("Streak {0}", g.Streak);
				dl->AddText({ c.x + rr + 6.0f * s, c.y - rr }, Rgba(90, 210, 200), streak.c_str());
			}
		}

		// the damage of each strike, over the tree
		if (!m_Damage.empty())
		{
			const GB::Camera cam = BuildCamera();
			const glm::mat4 vp = glm::perspective(glm::radians(m_FovY), w / std::max(h, 1.0f), cam.NearPlane, cam.FarPlane) * glm::lookAt(cam.Position, cam.Target, glm::vec3(0, 1, 0));
			ImFont* font = m_FontBig ? m_FontBig : ImGui::GetFont();
			for (const DamageNumber& d : m_Damage)
			{
				const float t = d.Age / 1.1f;
				const glm::vec4 clip = vp * glm::vec4(d.At + glm::vec3(0.0f, 0.9f * t, 0.0f), 1.0f);
				if (clip.w < 0.1f) continue;
				const ImVec2 p((clip.x / clip.w * 0.5f + 0.5f) * w, (0.5f - clip.y / clip.w * 0.5f) * h);
				const int alpha = static_cast<int>(255.0f * std::clamp(1.6f - 1.6f * t, 0.0f, 1.0f));
				const float size = font->FontSize * (d.Strong ? 2.1f : 1.5f) * (1.0f + 0.25f * std::max(0.0f, 1.0f - t * 6.0f));
				const std::string number = m_Lang.Num(d.Value, d.Value < 10.0f && std::fabs(d.Value - std::round(d.Value)) > 0.05f ? 1 : 0);
				const ImVec2 sz = font->CalcTextSizeA(size, 1e9f, 0.0f, number.c_str());
				const ImVec2 at(p.x - sz.x * 0.5f, p.y - sz.y * 0.5f);
				dl->AddText(font, size, { at.x + 2.0f * s, at.y + 2.0f * s }, Rgba(0, 0, 0, alpha * 2 / 3), number.c_str());
				dl->AddText(font, size, at, d.Strong ? Rgba(255, 206, 60, alpha) : Rgba(250, 247, 238, alpha), number.c_str());
			}
		}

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
			// the one load: what is in the arms and its weight against the most
			std::string what;
			const auto add = [&](const std::string& res, int n) { if (n > 0) what += (what.empty() ? "" : ", ") + std::to_string(n) + " " + ResourceName(res, n); };
			add(m_Content.Hand.CutResource, g.CarriedLogs);
			add(m_Content.Hand.CutOutput, g.CarriedPlanks);
			for (const auto& [res, n] : g.Carried) add(res, n);
			std::string line = what.empty() ? "" : m_Lang.Text("Load {0}/{1}: {2}", g.LoadNow(), g.Stats().Load, what);
			// empty hands: no box (a lone "-" read as a bug)
			if (!line.empty())
			{
				const ImVec2 size = ImGui::CalcTextSize(line.c_str());
				Box(dl, { w - size.x - 40.0f * s, h - size.y - 30.0f * s }, { w - 14.0f * s, h - 14.0f * s });
				dl->AddText({ w - size.x - 27.0f * s, h - size.y - 22.0f * s }, sea, line.c_str());
			}
		}

		DrawSlots(dl, w, h);

		// the keys: bottom left, always (a first player reads them before trying)
		{
			const std::string keys = m_Lang.Text("WASD walk - Shift run - click strike - 1-9/wheel tool - E use - Tab upgrades - Esc pause");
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

	// The tool slots, bottom centre (the director 2026-12-22, as in other incremental games): a box per tool owned in hands.json's order,
	// its key and its name, the active one lit (and flashing for a moment when it changes), its damage under it.
	void DrawSlots(ImDrawList* dl, float w, float h)
	{
		const float s = m_UiScale;
		const std::vector<std::string> slots = m_Game.Slots();
		const int active = m_Game.ActiveSlot();
		const float box = 62.0f * s, gap = 8.0f * s;
		const float total = static_cast<float>(slots.size()) * box + static_cast<float>(slots.size() > 0 ? slots.size() - 1 : 0) * gap;
		float x = (w - total) * 0.5f;
		const float y = h - box - ImGui::GetTextLineHeight() - 44.0f * s;   // over the keys line
		const float flash = std::clamp(1.0f - (m_Time - m_SlotChanged) / 0.4f, 0.0f, 1.0f);
		for (size_t i = 0; i < slots.size() && i < 9; ++i)
		{
			const bool on = static_cast<int>(i) == active;
			const ImVec2 a(x, y), b(x + box, y + box);
			dl->AddRectFilled(a, b, on ? Rgba(36, 64, 70, 225) : Rgba(20, 28, 36, 170), 7.0f * s);
			dl->AddRect(a, b, on ? Rgba(47 + static_cast<int>(200 * flash), 168 + static_cast<int>(80 * flash), 160 + static_cast<int>(80 * flash)) : Rgba(120, 120, 112, 160),
				7.0f * s, 0, (on ? 3.0f : 1.5f) * s);
			const std::string key = std::to_string(i + 1);
			dl->AddText({ a.x + 6.0f * s, a.y + 4.0f * s }, on ? Rgba(255, 215, 100) : Rgba(200, 196, 186), key.c_str());
			// the name, in up to two lines that fit the box
			const std::string name = m_Lang.Name("tool", slots[i], slots[i]);
			const float wrap = box - 8.0f * s;
			const ImVec2 ns = ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), 1e9f, wrap, name.c_str());
			dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), { a.x + (box - std::min(ns.x, wrap)) * 0.5f, a.y + box * 0.5f - ns.y * 0.5f + 4.0f * s },
				on ? Rgba(255, 250, 240) : Rgba(200, 196, 186), name.c_str(), nullptr, wrap);
			x += box + gap;
		}
		if (!slots.empty())
		{
			// the active tool's damage, over the bar
			const std::string dmg = m_Lang.Name("tool", m_Game.ToolId, m_Game.ToolId) + ": " + m_Lang.Text("Damage {0} a strike", m_Lang.Num(m_Game.Stats().Damage, 1));
			const ImVec2 ds = ImGui::CalcTextSize(dmg.c_str());
			Box(dl, { (w - ds.x) * 0.5f - 10.0f * s, y - ds.y - 12.0f * s }, { (w + ds.x) * 0.5f + 10.0f * s, y - 4.0f * s });
			dl->AddText({ (w - ds.x) * 0.5f, y - ds.y - 8.0f * s }, Rgba(47, 168, 160), dmg.c_str());
		}
	}

	// The tool a perk's tree works with ("" Lenador's: whatever is in hand).
	std::string TreeTool(const Perk& p) const
	{
		const PerkTree* tree = m_Content.Hand.FindTree(p.Tree);
		return tree ? tree->Tool : "";
	}

	static std::string Pct(float v) { return std::to_string(static_cast<int>(std::lround(v * 100.0f))); }

	// An effect, short and with its proportion: "+30 % damage", "+1 log carried" (Guille 2026-12-19: always see how much a level is; the
	// director 2026-12-20: one plain line with its number, as in the other incremental games). The numbers come from hands.json, never the text.
	std::string EffectTag(const std::string& stat, float v) const
	{
		static const std::map<std::string, const char*> fraction{ { "damage", "damage" }, { "speed", "strike speed" }, { "walk", "walking speed" }, { "carry", "speed with a load" },
			{ "crit", "critical chance" }, { "seed", "extra seed chance" }, { "grow", "growing speed" }, { "sale", "sale price" }, { "plankSale", "plank price" },
				{ "chain", "chain felling chance" }, { "double", "double strike chance" },
			{ "logChance", "extra log chance" }, { "streakBonus", "per strike in a row" },
			{ "botSpeed", "automaton speed" }, { "botDamage", "automaton damage" }, { "luckyCoin", "coin chance per strike" }, { "fortune", "fortune strike chance" },
			{ "golden", "golden pine chance" } };
		static const std::map<std::string, const char*> count{ { "load", "load" },
			{ "streak", "strike in the streak" }, { "sawPlanks", "plank per sawn log" }, { "base", "base damage" },
			{ "fellers", "felling automaton" }, { "carriers", "carrying automaton" }, { "planters", "planting automaton" }, { "botCarry", "log per carrier" } };
		if (const auto f = fraction.find(stat); f != fraction.end()) return "+" + Pct(v) + " % " + m_Lang.Text(f->second);
		if (const auto c = count.find(stat); c != count.end()) return "+" + m_Lang.Num(v, v == std::floor(v) ? 0 : 1) + " " + m_Lang.Text(c->second);
		// the multipliers add to an x, never a percentage (Game.cpp: TimingMultiplier + BeatPower, CritMultiplier + critPower)
		if (stat == "beatPower") return "+" + m_Lang.Num(v, 2) + "x " + m_Lang.Text("beat strike");
		if (stat == "critPower") return "+" + m_Lang.Num(v, 0) + "x " + m_Lang.Text("critical damage");
		if (stat == "window") return "+" + m_Lang.Num(2.0f * v, 2) + " s " + m_Lang.Text("beat window");
		if (stat == "haul") return m_Lang.Text("Felled logs reach the pile alone");
		if (stat == "autoPlant") return m_Lang.Text("Stumps are replanted alone");
		if (stat == "carryFree") return m_Lang.Text("A load no longer slows you");
		if (stat == "critFell") return m_Lang.Text("A critical finishes it at once");
		return stat;
	}

	// The same, as short as a node's caption: "+8 %", "+1", "+0,04 s" (the card says of what).
	std::string ShortTag(const Perk& p) const
	{
		static const std::set<std::string> fraction{ "damage", "speed", "walk", "carry", "crit", "seed", "grow", "sale", "plankSale", "chain",
			"double", "logChance", "streakBonus", "botSpeed", "botDamage", "luckyCoin", "fortune", "golden" };
		std::string out;
		for (const auto& [stat, v] : p.Effects)
		{
			std::string one;
			if (fraction.count(stat)) one = "+" + Pct(v) + " %";
			else if (stat == "window") one = "+" + m_Lang.Num(2.0f * v, 2) + " s";
			else if (stat == "beatPower") one = "+" + m_Lang.Num(v, 2) + "x";
			else if (stat == "critPower") one = "+" + m_Lang.Num(v, 0) + "x";
			else if (stat == "load" || stat == "streak" || stat == "sawPlanks" || stat == "base" ||
				stat == "fellers" || stat == "carriers" || stat == "planters" || stat == "botCarry")
				one = "+" + m_Lang.Num(v, v == std::floor(v) ? 0 : 1);
			if (!one.empty()) out += (out.empty() ? "" : " ") + one;
		}
		return out;
	}

	std::string EffectTags(const Perk& p, int levels) const
	{
		std::string out;
		for (const auto& [stat, v] : p.Effects) out += (out.empty() ? "" : ", ") + EffectTag(stat, v * static_cast<float>(levels));
		return out;
	}

	// A row of a perk's card: what changes, its value now and with the next level (Next empty: a fact that does not change), and the unit after both.
	struct EffectRow { std::string Label, Now, Next, Unit; };

	// What a perk's next level changes, in the unit that matters (sistema-golpes.md 3: strikes per pine), with the real values the rules use
	// (Game::StatsWith with the perk one level up; the prices of economy.json). One row each, as the other incremental games show it.
	std::vector<EffectRow> PerkRows(const Perk& p) const
	{
		const std::string toolId = TreeTool(p);
		const HandStats now = m_Game.StatsWith("", 0, toolId), next = m_Game.StatsWith(p.Id, 1, toolId);
		const Hands& hand = m_Content.Hand;
		std::vector<EffectRow> rows;
		const auto num = [&](float a, float b, int decimals, const char* label, const std::string& unit = "")
			{ rows.push_back({ m_Lang.Text(label), m_Lang.Num(a, decimals), m_Lang.Num(b, decimals), unit }); };
		const auto whole = [&](int a, int b, const std::string& label, const std::string& unit = "")
			{ rows.push_back({ label, std::to_string(a), std::to_string(b), unit }); };
		const auto pct = [&](float a, float b, const std::string& label) { rows.push_back({ label, Pct(a), Pct(b), "%" }); };
		// a perk that turns something on: the effect line says what, the row whether it is on (no -> yes)
		const auto yesNo = [&](bool a, bool b) { rows.push_back({ m_Lang.Text("Active"), m_Lang.Text(a ? "yes" : "no"), m_Lang.Text(b ? "yes" : "no"), "" }); };
		const float pineHealth = hand.FindNode("pine") ? hand.FindNode("pine")->Health : 10.0f;
		const auto botSeconds = [&](const HandStats& s) { HandStats a = s; a.Damage = s.BotDamage; return static_cast<float>(m_Game.StrikesFor(pineHealth, a)) * hand.BotInterval; };
		const auto price = [&](const char* res) { const auto it = m_Content.Econ.SalePrices.find(res); return it == m_Content.Econ.SalePrices.end() ? 0.0f : static_cast<float>(it->second); };
		const std::string coins = ResourceName("coin", 2);
		if (p.Effects.count("damage") || p.Effects.count("base"))
		{
			// one number for every strike (the director 2026-12-21: a pine and a big pine take the same kind of strike): the damage, nothing per target
			num(now.Damage, next.Damage, 1, "Damage per strike");
		}
		if (p.Effects.count("speed")) num(now.Interval, next.Interval, 2, "Time per strike", "s");
		if (p.Effects.count("fellers") || p.Effects.count("carriers") || p.Effects.count("planters"))
			whole(now.Fellers + now.Carriers + now.Planters, next.Fellers + next.Carriers + next.Planters, m_Lang.Text("Automatons"));
		if (p.Effects.count("fellers")) rows.push_back({ m_Lang.Text("An automaton fells a pine in"), m_Lang.Num(botSeconds(now), 0), "", "s" });
		if (p.Effects.count("botDamage")) num(botSeconds(now), botSeconds(next), 0, "An automaton fells a pine in", "s");
		if (p.Effects.count("botSpeed")) num(now.BotSpeed, next.BotSpeed, 1, "Automaton speed", "m/s");
		if (p.Effects.count("botCarry")) whole(now.BotCarry, next.BotCarry, m_Lang.Text("Logs per carrier"));
		if (p.Effects.count("crit")) pct(now.Crit, next.Crit, m_Lang.Text("Critical chance (x{0})", m_Lang.Num(now.CritPower, 0)));
		if (p.Effects.count("critPower")) rows.push_back({ m_Lang.Text("Critical damage"), "x" + m_Lang.Num(now.CritPower, 0), "x" + m_Lang.Num(next.CritPower, 0), "" });
		if (p.Effects.count("critFell")) yesNo(now.CritFell, next.CritFell);
		if (p.Effects.count("luckyCoin")) pct(now.LuckyCoin, next.LuckyCoin, m_Lang.Text("Strikes with a coin (+{0})", hand.LuckyCoins));
		if (p.Effects.count("fortune")) pct(now.Fortune, next.Fortune, m_Lang.Text("Fortune strikes (x{0})", m_Lang.Num(hand.FortuneMultiplier, 0)));
		if (p.Effects.count("golden")) pct(now.Golden, next.Golden, m_Lang.Text("Golden pines (+{0} coins)", hand.GoldenCoins));
		if (p.Effects.count("double")) pct(now.Double, next.Double, m_Lang.Text("Double strikes"));
		if (p.Effects.count("logChance")) pct(now.LogChance, next.LogChance, m_Lang.Text("Extra log per pine"));
		if (p.Effects.count("sawPlanks")) whole(now.SawPlanks, next.SawPlanks, m_Lang.Text("Planks per sawn log"));
		if (p.Effects.count("walk"))
		{
			num(now.Walk, next.Walk, 1, "Walking speed", "m/s");
			num(now.Run, next.Run, 1, "Running speed", "m/s");
		}
		if (p.Effects.count("carry") || p.Effects.count("carryFree")) num(now.Carry, next.Carry, 1, "Speed with a load", "m/s");
		if (p.Effects.count("load"))
		{
			whole(now.Load, next.Load, m_Lang.Text("Load"));
			whole(now.CarryLog, next.CarryLog, m_Lang.Text("Logs carried"));
		}
		if (p.Effects.count("seed")) num(1.0f + now.Seed, 1.0f + next.Seed, 2, "Seeds per pine");
		if (p.Effects.count("grow"))
		{
			const float grow = hand.StumpSeconds + hand.SproutSeconds + hand.YoungSeconds;
			whole(static_cast<int>(std::lround(grow / now.Grow)), static_cast<int>(std::lround(grow / next.Grow)), m_Lang.Text("Stump to grown pine"), "s");
		}
		if (p.Effects.count("haul"))
			rows.push_back({ m_Lang.Text("Felled logs reach the pile in"), now.Haul > 0.0f ? m_Lang.Text("{0} s", static_cast<int>(std::lround(now.Haul))) : m_Lang.Text("never"),
				m_Lang.Text("{0} s", static_cast<int>(std::lround(next.Haul))), "" });
		if (p.Effects.count("autoPlant")) yesNo(now.AutoPlant, next.AutoPlant);
		if (p.Effects.count("window")) num(2.0f * now.Window, 2.0f * next.Window, 2, "Beat window", "s");
		if (p.Effects.count("streak")) whole(now.StreakCap, next.StreakCap, m_Lang.Text("Longest streak"));
		if (p.Effects.count("beatPower"))
			rows.push_back({ m_Lang.Text("Beat strike"), "x" + m_Lang.Num(hand.TimingMultiplier + now.BeatPower, 2), "x" + m_Lang.Num(hand.TimingMultiplier + next.BeatPower, 2), "" });
		if (p.Effects.count("streakBonus"))
			rows.push_back({ m_Lang.Text("Extra per strike in a row"), "+" + Pct(hand.StreakBonus + now.StreakBonus), "+" + Pct(hand.StreakBonus + next.StreakBonus), "%" });
		if (p.Effects.count("plankSale"))
		{
			num(price("plank") * now.Sale * now.PlankSale, price("plank") * next.Sale * next.PlankSale, 1, "Plank price", coins);
			num(price("planed") * now.Sale * now.PlankSale, price("planed") * next.Sale * next.PlankSale, 1, "Planed plank price", coins);
		}
		if (p.Effects.count("chain")) pct(now.Chain, next.Chain, m_Lang.Text("A falling pine fells its neighbour"));
		if (p.Effects.count("sale"))
		{
			num(price("log") * now.Sale, price("log") * next.Sale, 1, "Log price", coins);
			num(price("plank") * now.Sale * now.PlankSale, price("plank") * next.Sale * next.PlankSale, 1, "Plank price", coins);
		}
		return rows;
	}

	bool TreeOpen(const PerkTree& tree) const
	{
		return (tree.Tool.empty() || m_Game.Owns(tree.Tool)) && (tree.After.empty() || m_Game.Built(tree.After));
	}

	// The panel's tabs (Guille 2026-12-19): a tree without a group is its own tab; the trees of a group (the tools) share one.
	std::vector<std::string> PanelTabs() const
	{
		std::vector<std::string> tabs;
		for (const PerkTree& t : m_Content.Hand.Trees)
		{
			const std::string id = t.Group.empty() ? t.Id : t.Group;
			if (std::find(tabs.begin(), tabs.end(), id) == tabs.end()) tabs.push_back(id);
		}
		return tabs;
	}

	// The tree the panel shows: the tab's, or the chosen one of its group.
	const PerkTree* PanelTree() const
	{
		const std::vector<std::string> tabs = PanelTabs();
		if (tabs.empty()) return nullptr;
		const std::string& id = tabs[static_cast<size_t>(std::clamp(m_PanelTab, 0, static_cast<int>(tabs.size()) - 1))];
		if (const PerkTree* t = m_Content.Hand.FindTree(id); t && t->Group.empty()) return t;
		const PerkTree* first = nullptr;
		for (const PerkTree& t : m_Content.Hand.Trees)
			if (t.Group == id)
			{
				if (t.Id == m_GroupTree) return &t;
				if (!first) first = &t;
			}
		return first;
	}

	// The chips of a group's trees (the tools), over the graph: the chosen one lit, the closed ones dim. Returns the height used.
	float DrawGroupChips(ImDrawList* dl, const PerkTree& shown, ImVec2 at, float s)
	{
		if (shown.Group.empty()) return 0.0f;
		float x = at.x, hgt = 0.0f;
		for (const PerkTree& t : m_Content.Hand.Trees)
		{
			if (t.Group != shown.Group) continue;
			const bool open = TreeOpen(t), on = t.Id == shown.Id;
			const std::string label = m_Lang.Name("tree", t.Id, t.Id);
			const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
			const ImVec2 a(x, at.y), b(x + ts.x + 26.0f * s, at.y + ts.y + 10.0f * s);
			const ImVec2 m = ImGui::GetIO().MousePos;
			const bool hover = m.x >= a.x && m.x <= b.x && m.y >= a.y && m.y <= b.y;
			dl->AddRectFilled(a, b, on ? Rgba(47, 168, 160, 235) : hover ? Rgba(60, 72, 84, 235) : Rgba(30, 40, 50, open ? 235 : 150), 12.0f * s);
			dl->AddText({ a.x + 13.0f * s, a.y + 5.0f * s }, on ? Rgba(255, 250, 240) : open ? Rgba(210, 206, 196) : Rgba(120, 120, 112), label.c_str());
			if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !on)
			{
				m_GroupTree = t.Id;
				m_PerkFocus.clear();
			}
			x = b.x + 8.0f * s;
			hgt = b.y - a.y;
		}
		return hgt + 10.0f * s;
	}

	// The tabs over the upgrades panel: Lenador, the tools (together), the others; the closed ones dim.
	void DrawPanelTabs(ImDrawList* dl, ImVec2 at, float s)
	{
		float x = at.x;
		const std::vector<std::string> tabs = PanelTabs();
		for (int i = 0; i < static_cast<int>(tabs.size()); ++i)
		{
			bool open = false;
			for (const PerkTree& t : m_Content.Hand.Trees)
				if ((t.Group.empty() ? t.Id : t.Group) == tabs[static_cast<size_t>(i)]) open |= TreeOpen(t);
			const std::string label = m_Lang.Name("tree", tabs[static_cast<size_t>(i)], tabs[static_cast<size_t>(i)]);
			const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
			const ImVec2 a(x, at.y), b(x + ts.x + 32.0f * s, at.y + ts.y + 14.0f * s);
			const bool on = m_PanelTab == i;
			const ImVec2 m = ImGui::GetIO().MousePos;
			const bool hover = m.x >= a.x && m.x <= b.x && m.y >= a.y && m.y <= b.y;
			dl->AddRectFilled(a, b, on ? Rgba(192, 91, 46, 235) : hover ? Rgba(60, 72, 84, 235) : Rgba(36, 46, 56, open ? 235 : 160), 6.0f * s);
			dl->AddText({ a.x + 16.0f * s, a.y + 7.0f * s }, on ? Rgba(255, 250, 240) : open ? Rgba(200, 196, 186) : Rgba(120, 120, 112), label.c_str());
			if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && m_PanelTab != i)
			{
				m_PanelTab = i;
				m_PerkFocus.clear();   // the tool's card until a node is hovered
			}
			x = b.x + 8.0f * s;
		}
	}

	bool CanCraftSomewhere(const std::string& tool) const
	{
		for (size_t i = 0; i < m_Game.Sites.size(); ++i)
			if (m_Game.CanCraft(tool, static_cast<int>(i))) return true;
		return false;
	}

	// The colour of a branch: by its place in its tree (the art book's terracotta, sea, ochre and olive).
	static ImU32 BranchColour(const PerkTree* tree, const std::string& branch, int alpha = 255)
	{
		size_t i = 0;
		if (tree)
			for (; i < tree->Branches.size(); ++i)
				if (tree->Branches[i] == branch) break;
		switch (i % 5)
		{
		case 4: return Rgba(236, 196, 80, alpha);
		case 0: return Rgba(192, 91, 46, alpha);
		case 1: return Rgba(47, 168, 160, alpha);
		case 2: return Rgba(196, 164, 64, alpha);
		default: return Rgba(125, 150, 70, alpha);
		}
	}

	// What a perk asks before it can be bought ("" nothing): its tree's tool, the perk it hangs from at its level.
	std::string PerkRequirement(const Perk& p, const PerkOffer& o) const
	{
		if (o.NoTool)
		{
			const PerkTree* tree = m_Content.Hand.FindTree(p.Tree);
			if (tree && !tree->After.empty() && !m_Game.Built(tree->After)) return m_Lang.Text("Needs: {0}", m_Lang.Name("goal", tree->After, tree->After));
			return m_Lang.Text("Needs the tool: {0}", m_Lang.Name("tool", TreeTool(p), TreeTool(p)));
		}
		if (p.Requires.empty()) return "";
		return m_Lang.Text("Needs {0} level {1}", m_Lang.Name("perk", p.Requires, p.Requires), p.RequiresLevel);
	}

	// The card of a tree's tool: what it does, and where and for what it is made (Lenador's: what its tree is).
	void DrawToolCard(ImDrawList* dl, const PerkTree& tree, ImVec2 c0, float cardW, float s)
	{
		const ImU32 text = Rgba(247, 243, 232), dim = Rgba(150, 150, 140), gold = Rgba(240, 200, 90), sea = Rgba(47, 168, 160);
		const ImVec2 c1(c0.x + cardW, c0.y + 260.0f * s);
		dl->AddRectFilled(c0, c1, Rgba(28, 38, 48, 245), 8.0f * s);
		dl->AddRectFilled(c0, { c1.x, c0.y + 6.0f * s }, sea, 8.0f * s, ImDrawFlags_RoundCornersTop);
		float y = c0.y + 18.0f * s;
		const float x = c0.x + 16.0f * s, wrap = c1.x - 16.0f * s;
		auto line = [&](const std::string& str, ImU32 col, ImFont* font)
		{
			dl->AddText(font, font->FontSize, { x, y }, col, str.c_str(), nullptr, wrap - x);
			y += font->CalcTextSizeA(font->FontSize, 1e9f, wrap - x, str.c_str()).y + 8.0f * s;
		};
		ImFont* big = m_FontBig ? m_FontBig : ImGui::GetFont();
		line(m_Lang.Name("tree", tree.Id, tree.Id), text, big);
		const Tool* tool = m_Content.Hand.FindTool(tree.Tool);
		if (!tool)
		{
			line(m_Lang.Text("What you improve with any tool: walking, carrying, selling, the forest and the beat"), text, ImGui::GetFont());
			line(m_Lang.Text("Hover a node to see it; click it to buy"), sea, ImGui::GetFont());
			return;
		}
		line(ToolGain(*tool), text, ImGui::GetFont());
		if (m_Game.Owns(tool->Id)) { line(m_Lang.Text("You have it"), sea, ImGui::GetFont()); return; }
		if (tool->CraftAt.empty()) return;
		std::string cost;
		for (const auto& [res, k] : tool->CraftCost) cost += (cost.empty() ? "" : " + ") + std::to_string(k) + " " + ResourceName(res, k);
		line(m_Lang.Text("Made at: {0}", m_Lang.Name("goal", GoalIdOf(tool->CraftAt), ElementName(tool->CraftAt))), dim, ImGui::GetFont());
		line(m_Lang.Text("Cost: {0}", cost), gold, ImGui::GetFont());
		if (!tool->After.empty() && !m_Game.Built(tool->After))
			line(m_Lang.Text("Needs: {0}", m_Lang.Name("goal", tool->After, tool->After)), Rgba(230, 120, 90), ImGui::GetFont());
		if (CanCraftSomewhere(tool->Id)) line(m_Lang.Text("Go to the {0} and press E", m_Lang.Name("goal", GoalIdOf(tool->CraftAt), ElementName(tool->CraftAt))), sea, ImGui::GetFont());
	}

	// The upgrades: a tab per perk tree (Guille 2026-12-19: Lenador, then each tool's own graph, the incremental games' skill trees). The tree's root
	// in the middle, its perks hanging from it or from each other, lit when bought, glowing when they can be bought; hover a node for what each level
	// adds (its proportion and the real values), click it to buy. A tool's tree is greyed until the tool is made.
	// Placing the workbench (plan-bucle-base A3): it stands 3 m ahead on the ground; a free spot of the terrace takes it with a click.
	void UpdatePlacing(const GB::IInputSource& input)
	{
		const glm::vec3 p = m_Player.GetPosition();
		const glm::vec2 ahead(-std::sin(m_Yaw), -std::cos(m_Yaw));
		m_PlaceAt = glm::vec2(p.x, p.z) + ahead * 3.0f;
		// the zone the layout gives it (the terrace)
		std::string zone;
		for (const Placement& pl : m_Content.Layout) if (pl.Element == m_Game.Sites[static_cast<size_t>(m_Placing)].Def->Id) zone = pl.Zone;
		const Zone* terrace = m_Content.Island.FindZone(zone);
		m_PlaceOk = terrace && terrace->Outside(WorldToPlan(m_PlaceAt.x, m_PlaceAt.y)) <= 0.0f;
		for (size_t i = 0; i < m_Game.Sites.size() && m_PlaceOk; ++i)
		{
			const SiteInstance& o = m_Game.Sites[i];
			if (static_cast<int>(i) == m_Placing || !o.Target->Follows.empty()) continue;
			if (!o.Built && o.Target->Placed) continue;
			m_PlaceOk = glm::length(o.At - m_PlaceAt) > 0.5f * std::max(o.Def->Footprint.x, o.Def->Footprint.y) + 1.6f;
		}
		for (const Pile& pile : m_Piles) m_PlaceOk = m_PlaceOk && glm::length(glm::vec2(pile.Position.x, pile.Position.z) - m_PlaceAt) > 2.2f;
		const bool lmb = input.IsMouseDown(GB::MouseButton::Left);
		if (lmb && !m_LmbWasDown && m_PlaceOk && m_Game.Place(m_Placing, m_PlaceAt, glm::degrees(m_Yaw) + 180.0f))
		{
			AddFloater(m_Lang.Text("Workbench placed: [E] opens its menu, [B] moves it"), Rgba(255, 220, 140), true);
			PlaySound("step_wood", 0.7f, 1.0f);
			m_Placing = -1;
		}
		if (input.IsMouseDown(GB::MouseButton::Right)) m_Placing = -1;
		m_LmbWasDown = lmb;
	}

	// The mill's menu (plan-bucle-base A4): one row per thing the built stations make; +1, +5 and all go into its queue.
	void DrawCraftMenu(float w, float h)
	{
		Game& g = m_Game;
		const float s = m_UiScale;
		int rows = 0;
		for (const std::string& o : { m_Content.Hand.CutOutput, std::string("planed") }) rows += g.ActiveRecipe(o) != nullptr;
		const float pw = 620.0f * s, ph = 120.0f * s + 86.0f * s * static_cast<float>(std::max(rows, 1));
		ImGui::SetNextWindowPos({ (w - pw) * 0.5f, (h - ph) * 0.5f });
		ImGui::SetNextWindowSize({ pw, ph });
		ImGui::Begin("##craft", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings);
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const ImVec2 p0 = ImGui::GetWindowPos();
		dl->AddRectFilled(p0, { p0.x + pw, p0.y + ph }, Rgba(20, 28, 36, 235), 10.0f * s);
		ImFont* big = m_FontBig ? m_FontBig : ImGui::GetFont();
		const SiteInstance& site = g.Sites[static_cast<size_t>(m_CraftSite)];
		dl->AddText(big, big->FontSize, { p0.x + 20.0f * s, p0.y + 16.0f * s }, Rgba(247, 243, 232), m_Lang.Name("goal", site.Target->Id, site.Target->Id).c_str());
		float y = p0.y + 30.0f * s + big->FontSize;
		std::set<std::string> outputs;
		for (const Hands::Recipe& r : m_Content.Hand.Recipes) outputs.insert(r.Output);
		int row = 0;
		for (const std::string& output : { m_Content.Hand.CutOutput, std::string("planed") })
		{
			const Hands::Recipe* r = g.ActiveRecipe(output);
			if (!r) continue;
			const Game::CraftLine line = g.Lines.count(output) ? g.Lines.at(output) : Game::CraftLine{};
			const std::string what = m_Lang.Text("{0}: 1 {1} -> {2} {3}, {4} s", ResourceName(output, 2), ResourceName(r->Input, 1), r->PerInput, ResourceName(output, r->PerInput),
				m_Lang.Num(r->Seconds, 0));
			dl->AddText({ p0.x + 20.0f * s, y }, Rgba(247, 243, 232), what.c_str());
			const std::string queue = m_Lang.Text("In the queue: {0}   you have: {1}", line.Queued, g.Queueable(output));
			dl->AddText({ p0.x + 20.0f * s, y + 24.0f * s }, Rgba(190, 186, 176), queue.c_str());
			// the progress of the piece being made
			const float bx = p0.x + 20.0f * s, bw = 260.0f * s, by = y + 50.0f * s;
			dl->AddRectFilled({ bx, by }, { bx + bw, by + 6.0f * s }, Rgba(255, 255, 255, 40), 3.0f * s);
			dl->AddRectFilled({ bx, by }, { bx + bw * line.Progress, by + 6.0f * s }, Rgba(196, 164, 64), 3.0f * s);
			ImGui::SetCursorScreenPos({ p0.x + pw - 250.0f * s, y + 6.0f * s });
			ImGui::PushID(row++);
			const int have = g.Queueable(output);
			ImGui::BeginDisabled(have <= 0);
			if (ImGui::Button("+1", { 56.0f * s, 34.0f * s })) g.Queue(output, 1);
			ImGui::SameLine();
			if (ImGui::Button("+5", { 56.0f * s, 34.0f * s })) g.Queue(output, 5);
			ImGui::SameLine();
			if (ImGui::Button(m_Lang.Text("All").c_str(), { 90.0f * s, 34.0f * s })) g.Queue(output, -1);
			ImGui::EndDisabled();
			ImGui::PopID();
			y += 86.0f * s;
		}
		dl->AddText({ p0.x + 20.0f * s, p0.y + ph - 30.0f * s }, Rgba(190, 186, 176), m_Lang.Text("It makes them alone while you work. The logs down the chutes go into the queue. E or Esc: close").c_str());
		ImGui::End();
	}

	// The generators, as the incremental games list them (propuesta-economia-incremental.md): a row each with how many, what they make, the next x2
	// and the price of one more; a click buys it. The ones not open yet say what opens them.
	void DrawGenerators(ImDrawList* dl, ImVec2 a, ImVec2 b, float s)
	{
		const ImU32 text = Rgba(247, 243, 232), dim = Rgba(150, 150, 140), gold = Rgba(240, 200, 90), sea = Rgba(47, 168, 160);
		const Economy& ec = m_Content.Econ;
		const ImVec2 mouse = ImGui::GetIO().MousePos;
		dl->AddText({ a.x, a.y }, dim, m_Lang.Text("Automation makes coins while you work: each one costs more than the last").c_str());
		const std::string total = m_Lang.Text("Coins a second") + ": " + Rate(m_Game.CoinsPerSecond());
		const ImVec2 ts = ImGui::CalcTextSize(total.c_str());
		dl->AddText({ b.x - ts.x, a.y }, gold, total.c_str());
		const float line = ImGui::GetTextLineHeight(), rowH = line * 2.0f + 34.0f * s;
		float y = a.y + line + 18.0f * s;
		for (const Economy::Generator& gen : ec.Generators)
		{
			const bool open = m_Game.GenOpen(gen.Id), can = m_Game.CanBuyGen(gen.Id);
			const ImVec2 r0(a.x, y), r1(b.x, y + rowH - 8.0f * s);
			const bool hover = open && mouse.x >= r0.x && mouse.x <= r1.x && mouse.y >= r0.y && mouse.y <= r1.y;
			dl->AddRectFilled(r0, r1, hover ? Rgba(44, 56, 66, 240) : Rgba(30, 40, 50, open ? 235 : 150), 8.0f * s);
			const std::string name = open ? m_Lang.Name("generator", gen.Id, gen.Id) : "?";
			dl->AddText(m_FontBig ? m_FontBig : ImGui::GetFont(), (m_FontBig ? m_FontBig : ImGui::GetFont())->FontSize, { r0.x + 16.0f * s, r0.y + 8.0f * s }, open ? text : dim, name.c_str());
			if (!open)
			{
				const std::string after = ec.FindGoal(gen.After) ? m_Lang.Name("goal", gen.After, gen.After) : m_Lang.Name("hito", gen.After, gen.After);
				dl->AddText({ r0.x + 16.0f * s, r0.y + line + 16.0f * s }, dim, m_Lang.Text("Opens with: {0}", after).c_str());
				y += rowH;
				continue;
			}
			const int owned = m_Game.GenCount(gen.Id), next = m_Game.GenNextMilestone(gen.Id);
			std::string facts = m_Lang.Text("Owned: {0}", owned) + "   " + m_Lang.Text("{0} a second each", Rate(gen.PerSecond * m_Game.GenMultiplier(gen.Id)));
			if (owned > 0) facts += "   = " + m_Lang.Text("{0}/s", Rate(m_Game.GenRate(gen.Id)));
			if (next > 0) facts += "   " + m_Lang.Text("x{0} at {1}", m_Lang.Num(static_cast<float>(ec.GenMilestoneFactor), 0), next);
			dl->AddText({ r0.x + 16.0f * s, r0.y + line + 16.0f * s }, dim, facts.c_str());
			const std::string buy = m_Lang.Text("Buy for {0}", Big(m_Game.GenCost(gen.Id)) + " " + ResourceName("coin", 2));
			const ImVec2 bs = ImGui::CalcTextSize(buy.c_str());
			const ImVec2 b0(r1.x - bs.x - 36.0f * s, r0.y + (rowH - 8.0f * s - bs.y - 16.0f * s) * 0.5f), b1(r1.x - 12.0f * s, b0.y + bs.y + 16.0f * s);
			dl->AddRectFilled(b0, b1, can ? (hover ? Rgba(214, 110, 60) : Rgba(192, 91, 46)) : Rgba(60, 66, 72), 6.0f * s);
			dl->AddText({ b0.x + 12.0f * s, b0.y + 8.0f * s }, can ? Rgba(255, 250, 240) : dim, buy.c_str());
			if (hover && can && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && m_Game.BuyGen(gen.Id))
			{
				AddFloater(m_Lang.Name("generator", gen.Id, gen.Id) + " +1", sea, false);
				PlaySound("step_wood", 0.9f, 0.8f);
			}
			y += rowH;
		}
	}

	void DrawPerkPanel(float w, float h)
	{
		const float s = m_UiScale;
		const Hands& hands = m_Content.Hand;
		const ImU32 text = Rgba(247, 243, 232), dim = Rgba(150, 150, 140), gold = Rgba(240, 200, 90);
		ImGui::SetNextWindowPos({ 0.0f, 0.0f });
		ImGui::SetNextWindowSize({ w, h });
		ImGui::Begin("##perkgraph", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoBringToFrontOnFocus);
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const float t = static_cast<float>(ImGui::GetTime());

		// the panel
		const ImVec2 p0(w * 0.05f, h * 0.06f), p1(w * 0.95f, h * 0.94f);
		dl->AddRectFilled({ 0.0f, 0.0f }, { w, h }, Rgba(8, 14, 20, 110));
		dl->AddRectFilled(p0, p1, Rgba(18, 26, 34, 238), 10.0f * s);
		ImFont* big = m_FontBig ? m_FontBig : ImGui::GetFont();
		dl->AddText(big, big->FontSize, { p0.x + 22.0f * s, p0.y + 16.0f * s }, text, m_Lang.Text("Upgrades").c_str());
		{
			const ImVec2 ts = big->CalcTextSizeA(big->FontSize, 1e9f, 0.0f, m_Lang.Text("Upgrades").c_str());
			DrawPanelTabs(dl, { p0.x + 44.0f * s + ts.x, p0.y + 14.0f * s }, s);
		}
		const std::string coins = m_Lang.Text("Coins") + "  " + Big(m_Game.Count("coin")) + (m_Game.CoinsPerSecond() > 0.0 ? "   " + m_Lang.Text("{0}/s", "+" + Rate(m_Game.CoinsPerSecond())) : std::string());
		const ImVec2 cs = big->CalcTextSizeA(big->FontSize, 1e9f, 0.0f, coins.c_str());
		dl->AddText(big, big->FontSize, { p1.x - cs.x - 22.0f * s, p0.y + 16.0f * s }, gold, coins.c_str());
		const float cardW = std::min(320.0f * s, (p1.x - p0.x) * 0.28f);
		ImVec2 g0(p0.x + 20.0f * s, p0.y + 60.0f * s + big->FontSize);
		const ImVec2 g1(p1.x - cardW - 30.0f * s, p1.y - 40.0f * s);
		const std::string closeText = m_Lang.Text("Tab or Esc: close");
		const PerkTree* shown = PanelTree();
		if (!shown) { ImGui::End(); return; }
		m_PanelTab = std::clamp(m_PanelTab, 0, static_cast<int>(PanelTabs().size()) - 1);
		const PerkTree& tree = *shown;
		if (tree.Id == m_Content.Econ.GeneratorTab)
		{
			DrawGenerators(dl, g0, ImVec2(p1.x - 30.0f * s, p1.y - 40.0f * s), s);
			const ImVec2 cts = ImGui::CalcTextSize(closeText.c_str());
			dl->AddText({ p0.x + 22.0f * s, p1.y - cts.y - 14.0f * s }, dim, closeText.c_str());
			ImGui::End();
			return;
		}
		const bool open = TreeOpen(tree);
		g0.y += DrawGroupChips(dl, tree, g0, s);

		// the graph's frame: the tree fitted to the left part (its nodes, its branch names and the root, with room for the captions), the card on the right
		glm::vec2 lo(0.0f), hi(0.0f);
		for (const Perk& p : hands.Perks)
			if (p.Tree == tree.Id) { lo = glm::min(lo, p.Pos); hi = glm::max(hi, p.Pos); }
		for (const auto& [branch, pos] : tree.BranchLabels) { lo = glm::min(lo, pos); hi = glm::max(hi, pos); }
		lo -= glm::vec2(0.9f, 0.75f);
		hi += glm::vec2(0.9f, 0.85f);
		const float unit = std::min((g1.x - g0.x) / (hi.x - lo.x), (g1.y - g0.y) / (hi.y - lo.y));
		const glm::vec2 mid = (lo + hi) * 0.5f;
		const ImVec2 centre((g0.x + g1.x) * 0.5f - mid.x * unit, (g0.y + g1.y) * 0.5f - mid.y * unit);
		const float r = std::clamp(unit * 0.27f, 15.0f * s, 30.0f * s), rootR = r * 1.45f;
		auto at = [&](glm::vec2 pos) { return ImVec2(centre.x + pos.x * unit, centre.y + pos.y * unit); };
		auto parentAt = [&](const Perk& p) { const Perk* q = hands.FindPerk(p.Requires); return q ? at(q->Pos) : centre; };

		// the branch names
		for (const std::string& branch : tree.Branches)
		{
			const auto bl = tree.BranchLabels.find(branch);
			if (bl == tree.BranchLabels.end()) continue;
			const ImVec2 lp = at(bl->second);
			const std::string name = m_Lang.Name("branch", branch, branch);
			const ImVec2 ns = ImGui::CalcTextSize(name.c_str());
			dl->AddText({ lp.x - ns.x * 0.5f, lp.y - ns.y * 0.5f }, BranchColour(&tree, branch, open ? 200 : 110), name.c_str());
		}

		// the edges: lit when the child is bought, plain when it can be, dark when locked
		for (const Perk& p : hands.Perks)
		{
			if (p.Tree != tree.Id) continue;
			const PerkOffer o = m_Game.Offer(p.Id);
			const ImU32 c = o.Level > 0 ? BranchColour(&tree, p.Branch, 230) : o.Locked ? Rgba(70, 76, 82, 200) : Rgba(150, 150, 140, 190);
			dl->AddLine(parentAt(p), at(p.Pos), c, (o.Level > 0 ? 4.0f : 2.5f) * s);
		}

		// the root: the tree's name, and its tool's damage
		dl->AddCircleFilled(centre, rootR, !open ? Rgba(60, 66, 72) : tree.Tool.empty() ? Rgba(125, 150, 70) : Rgba(198, 142, 106), 40);
		dl->AddCircle(centre, rootR, Rgba(247, 243, 232, open ? 220 : 110), 40, 2.5f * s);
		{
			const std::string a = m_Lang.Name("tree", tree.Id, tree.Id);
			const ImVec2 sa = ImGui::CalcTextSize(a.c_str());
			float under = centre.y + rootR + 4.0f * s;
			if (sa.x <= 2.0f * rootR * 0.92f)
				dl->AddText({ centre.x - sa.x * 0.5f, centre.y - sa.y * 0.5f }, open ? Rgba(40, 26, 18) : dim, a.c_str());
			else
			{
				dl->AddText({ centre.x - sa.x * 0.5f, under }, open ? text : dim, a.c_str());
				under += sa.y + 2.0f * s;
			}
			if (const Tool* tool = hands.FindTool(tree.Tool))
			{
				const std::string b = m_Lang.Text("Damage {0} a strike", m_Lang.Num(m_Game.StatsFor(tool->Id).Damage, 1));
				const ImVec2 sb = ImGui::CalcTextSize(b.c_str());
				dl->AddText({ centre.x - sb.x * 0.5f, under }, open ? Rgba(200, 196, 186) : dim, b.c_str());
			}
		}

		// the perks
		const ImVec2 mouse = ImGui::GetIO().MousePos;
		std::string hovered;
		ImFont* small = ImGui::GetFont();
		const float smallSize = small->FontSize * 0.82f;
		for (const Perk& p : hands.Perks)
		{
			if (p.Tree != tree.Id) continue;
			const PerkOffer o = m_Game.Offer(p.Id);
			const ImVec2 c = at(p.Pos);
			const float dx = mouse.x - c.x, dy = mouse.y - c.y;
			if (dx * dx + dy * dy <= r * r) hovered = p.Id;
			const bool focus = (hovered.empty() ? m_PerkFocus : hovered) == p.Id;
			const auto fl = m_PerkFlash.find(p.Id);
			const float flash = fl == m_PerkFlash.end() ? 0.0f : std::max(0.0f, 1.0f - (t - fl->second) / 0.6f);
			const float rr = r * (p.Keystone ? 1.3f : 1.0f) * (1.0f + 0.25f * flash);
			if (p.Keystone) dl->AddCircle(c, rr + 4.0f * s, Rgba(240, 200, 90, o.NoTool ? 70 : 150), 40, 1.5f * s);
			if (o.Affordable) dl->AddCircle(c, rr + (5.0f + 2.0f * std::sin(t * 5.0f)) * s, gold, 40, 3.0f * s);
			const float frac = static_cast<float>(o.Level) / static_cast<float>(p.Levels);
			const ImU32 fill = o.Locked ? Rgba(44, 50, 56, 240) : o.Level == 0 ? Rgba(30, 38, 46, 240) : BranchColour(&tree, p.Branch, static_cast<int>(120 + 135 * frac));
			dl->AddCircleFilled(c, rr, fill, 36);
			dl->AddCircle(c, rr, o.Locked ? Rgba(80, 86, 92) : BranchColour(&tree, p.Branch), 36, (focus ? 4.0f : 2.5f) * s);
			if (focus) dl->AddCircle(c, rr + 2.5f * s, text, 36, 1.5f * s);
			const std::string lv = std::to_string(o.Level) + "/" + std::to_string(p.Levels);
			const ImVec2 ls = ImGui::CalcTextSize(lv.c_str());
			dl->AddText({ c.x - ls.x * 0.5f, c.y - ls.y * 0.5f }, o.Locked ? dim : text, lv.c_str());
			for (int k = 0; k < p.Levels; ++k)
			{
				const float spread = std::min(0.18f, 1.6f / static_cast<float>(std::max(p.Levels, 1)));
				const float a = kPi * (0.5f + spread * (static_cast<float>(k) - 0.5f * static_cast<float>(p.Levels - 1)));
				const ImVec2 q(c.x + (rr + 7.0f * s) * std::cos(a), c.y + (rr + 7.0f * s) * std::sin(a));
				if (k < o.Level) dl->AddCircleFilled(q, 3.0f * s, BranchColour(&tree, p.Branch), 10);
				else dl->AddCircle(q, 3.0f * s, Rgba(120, 120, 112), 10, 1.2f * s);
			}
			const std::string name = m_Lang.Name("perk", p.Id, p.Id);
			const ImVec2 ns = ImGui::CalcTextSize(name.c_str());
			dl->AddText({ c.x - ns.x * 0.5f, c.y - rr - ns.y - 4.0f * s }, o.Locked ? dim : text, name.c_str());
			// what a level adds, under the node: the proportion at a glance
			const std::string tag = ShortTag(p);
			const ImVec2 tg = small->CalcTextSizeA(smallSize, 1e9f, 0.0f, tag.c_str());
			dl->AddText(small, smallSize, { c.x - tg.x * 0.5f, c.y + rr + 13.0f * s }, o.Locked ? Rgba(110, 110, 104) : BranchColour(&tree, p.Branch, 230), tag.c_str());
		}
		if (!hovered.empty()) m_PerkFocus = hovered;

		// a click on a node buys it
		if (!hovered.empty() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && m_Game.Buy(hovered))
		{
			m_PerkFlash[hovered] = t;
			AddFloater(m_Lang.Name("perk", hovered, hovered) + " " + std::to_string(m_Game.PerkLevel[hovered]), Rgba(255, 220, 140), true);
			PlaySound("step_stone", 1.4f, 0.6f);
			PlaySound("step_wood", 1.8f, 0.5f);
		}

		// the card: the focused perk of this tree (its name, what a level adds, what changes now -> next with the real values, its cost), else the tree's tool
		const ImVec2 c0(p1.x - cardW - 20.0f * s, p0.y + 60.0f * s + big->FontSize);
		const Perk* fp = hands.FindPerk(m_PerkFocus);
		if (fp && fp->Tree == tree.Id)
		{
			const Perk* p = fp;
			const PerkOffer o = m_Game.Offer(p->Id);
			const ImU32 better = Rgba(140, 214, 110), label = Rgba(200, 196, 186);
			ImFont* font = ImGui::GetFont();
			// the text first (channel 1), the card's box behind it once its height is known (channel 0)
			dl->ChannelsSplit(2);
			dl->ChannelsSetCurrent(1);
			float y = c0.y + 18.0f * s;
			const float x = c0.x + 16.0f * s, right = p1.x - 36.0f * s;
			auto line = [&](const std::string& str, ImU32 col, ImFont* f)
			{
				dl->AddText(f, f->FontSize, { x, y }, col, str.c_str(), nullptr, right - x);
				y += f->CalcTextSizeA(f->FontSize, 1e9f, right - x, str.c_str()).y + 8.0f * s;
			};
			auto rule = [&]() { dl->AddLine({ x, y }, { right, y }, Rgba(255, 255, 255, 30), 1.0f * s); y += 10.0f * s; };
			line(m_Lang.Name("perk", p->Id, p->Id), text, big);
			line(m_Lang.Text("level {0}/{1}", o.Level, p->Levels) + "  -  " + m_Lang.Name("branch", p->Branch, p->Branch), BranchColour(&tree, p->Branch), font);
			// what a level adds, with its number from hands.json (Game.cpp applies the same number)
			const std::string tags = EffectTags(*p, 1);
			line(p->Levels > 1 && !tags.empty() && tags[0] == '+' ? m_Lang.Text("{0} per level", tags) : tags, text, font);   // a plain effect (haul) has no "per level"
			rule();
			// what changes: the value now -> with the next level, one row each (the value alone once maxed)
			for (const EffectRow& row : PerkRows(*p))
			{
				const bool change = !o.Maxed && !row.Next.empty();
				const std::string suffix = row.Unit.empty() ? "" : " " + row.Unit;
				const std::string a = change ? row.Now : row.Now + suffix, arrow = change ? "  ->  " : "", b = change ? row.Next + suffix : "";
				const float wa = font->CalcTextSizeA(font->FontSize, 1e9f, 0.0f, a.c_str()).x, wr = font->CalcTextSizeA(font->FontSize, 1e9f, 0.0f, arrow.c_str()).x;
				const float wb = font->CalcTextSizeA(font->FontSize, 1e9f, 0.0f, b.c_str()).x, wl = font->CalcTextSizeA(font->FontSize, 1e9f, 0.0f, row.Label.c_str()).x;
				const float values = wa + wr + wb;
				dl->AddText(font, font->FontSize, { x, y }, label, row.Label.c_str());
				if (wl + values + 14.0f * s > right - x) y += font->FontSize + 3.0f * s;   // no room: the values under the label
				float vx = right - values;
				dl->AddText(font, font->FontSize, { vx, y }, text, a.c_str());
				vx += wa;
				dl->AddText(font, font->FontSize, { vx, y }, dim, arrow.c_str());
				vx += wr;
				dl->AddText(font, font->FontSize, { vx, y }, better, b.c_str());
				y += font->FontSize + 8.0f * s;
			}
			rule();
			if (o.Maxed) line(m_Lang.Text("Maxed"), gold, font);
			else
			{
				if (o.Locked) line(PerkRequirement(*p, o), Rgba(230, 120, 90), font);
				line(m_Lang.Text("Cost: {0}", Big(o.Cost) + " " + ResourceName(p->Resource, o.Cost)), gold, font);
				if (o.Affordable) line(m_Lang.Text("Click the node to buy"), Rgba(47, 168, 160), font);
				else if (!o.Locked) line(m_Lang.Text("You need {0} more", Big(o.Cost - m_Game.Count(p->Resource)) + " " + ResourceName(p->Resource, 2)), dim, font);
			}
			dl->ChannelsSetCurrent(0);
			const ImVec2 c1(p1.x - 20.0f * s, y + 8.0f * s);
			dl->AddRectFilled(c0, c1, Rgba(28, 38, 48, 245), 8.0f * s);
			dl->AddRectFilled(c0, { c1.x, c0.y + 6.0f * s }, BranchColour(&tree, p->Branch), 8.0f * s, ImDrawFlags_RoundCornersTop);
			dl->ChannelsMerge();
		}
		else
			DrawToolCard(dl, tree, c0, cardW, s);
		dl->AddText({ p0.x + 22.0f * s, p1.y - 28.0f * s }, dim, closeText.c_str());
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
	// a pass's rubble and its hito's steps (FeaturePlacements with a hito): drawn from the hito's work, the rubble going down, the steps going in
	struct PassPiece { const Element* Def = nullptr; glm::vec3 Position{ 0.0f }; float Yaw = 0.0f; int Hito = -1; int Step = -1; int Steps = 0; };
	std::vector<PassPiece> m_PassPieces;
	std::map<int, glm::vec3> m_Pillars;   // hito -> its pillar (the label and the E of its payment)
	FlumeRun m_FlumeRun;                  // the log flume's trough on the ground (hands.json flume)
	int m_SeenOpened = 0;                 // the hitos' works whose opening was floated
	float m_WorkThud = 0.0f;              // seconds to the next stone thud of a work under way
	int m_SeenHauled = 0;
	float m_ReadyTime = 1.0f;     // seconds since the swing ended
	bool m_QueuedPerfect = false, m_Swinging = false;
	int m_PanelTab = 1;                       // the upgrades panel's tab (PanelTabs: 0 Lenador, 1 the tools)
	std::string m_GroupTree = "hands";        // the tree shown in a group's tab (the tools)
	std::string m_PerkFocus = "strong_arm";   // the perk graph's card: the last node hovered
	std::map<std::string, float> m_PerkFlash;  // perk -> the ImGui time it was bought (the node's flash)
	std::vector<const Element*> m_Solo;   // --element
	size_t m_StaticObjects = 0;
	size_t m_TerrainObjects = 0;   // the ground's scene objects (BuildIsland)
	bool m_Blockout = false;       // --blockout
	bool m_NoHud = false;          // --nohud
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
	std::vector<DamageNumber> m_Damage;
	std::mt19937 m_Rng{ 20261219u };
	float m_Cooldown = 0.0f, m_SwingTime = 1.0f, m_ShakeTime = 0.0f;
	bool m_DigitWasDown[9] = {};   // keys 1-9: the tool slots
	float m_SlotChanged = -10.0f;   // m_Time the active slot last changed (the bar lights it)
	bool m_StrikeQueued = false, m_LmbWasDown = false, m_EWasDown = false, m_TabWasDown = false, m_Panel = false, m_BWasDown = false;
	int m_CraftSite = -1;   // the station whose menu is open
	int m_Placing = -1;     // the placed goal being put down (the workbench)
	glm::vec2 m_PlaceAt{ 0.0f };
	bool m_PlaceOk = false;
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
