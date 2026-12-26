// La isla que se hace sola: the incremental first-person game on GB Engine (branch `incremental`). The island of level design v2 (a climb
// from a closed cove, island.json) with its elements (elements.json, placed by layout.json in its zones; the cave mouths and the hitos'
// passes where island.json puts them; their moving parts move) in first person, and the loop of economy v3 (Game.h, hands.json,
// economia-progresion-v3.md): strike the stones and the pines (any tool on any material, the right one multiplies), carry the load down, sell
// it at the box for coins, buy the 13 branches of the upgrade tree, build the workbench, make the axe, build the chute, the improved bench,
// the planer and the water saw, pay hito 1; the pines grow back alone. Everything costs coins. No clan, no colony: this program links the
// engine's libraries (GB::GB) and calls none of the colony's systems.
//
// Usage: Incremental [--hidden --frames=N --screenshot=file.png] [--size=WxH] [--lang=es|en] [--content=DIR] [--quality=low|medium|high]
//        [--cam=x,y,z,yawDeg,pitchDeg] (a fixed camera instead of the player's eyes, for captures)
//        [--views=file.png:x,y,z,yawDeg,pitchDeg;...] (several fixed cameras in one run, each saved after four frames)
//        [--at=x,y,yawDeg[,pitchDeg]] (the player starts there: plan metres, plan degrees as island.json's spawn)
//        [--state=felling|sawing|stone|bench|panel|tree|treebuy|botstab|slots|chute|mill|place|bots|charging|sleep] (a game state to start in, for
//        the captures: pines in every state; the benches built, some coins; tree: the upgrade tree a few minutes in; treebuy: further on, hito 1
//        open, much bought; botstab: the Automation tab; bots: the four trades at work; charging: the station's charger full and a queue;
//        sleep: the day's summary after the bed; slots: the hand and the axe in the tool slots, the improved bench to buy;
//        hito1: the mill complete and hito 1's planks in the store; hito1work: paid, its work half done; forest: done, the forest open;
//        flume: the log flume built and logs floating down it; faro: nothing left to buy, the choice at the lighthouse; faro_lit, faro_peace: made)
//        [--element=id[,id...]] (only these elements, in a row on the showroom spot of island.json, the camera framing them: the captures)
//        [--view=yawDeg,pitchDeg] (with --element: the side it is looked at from; default 35,-16)
//        [--time=seconds] (the moving parts start this far into their cycle: a capture's pose)
//        [--stress=N] (N more pines and log piles round the showroom spot, for the 500-instance measure)
//        [--savings=tight,occlusion,lods,shadows,textures] (what the renderer saves, all of it by default, but for the textures where the processor draws; "none" draws everything: to compare the two)
//        [--nomist] (no lit air: neither mist nor floating dust)
//        [--nolamps] (the lanterns throw no shadow and leave the grass dark, to compare)
//        [--telemetry[=folder]] (what each frame costs, written to files: Telemetry.h; F9 marks a moment)
//        [--bench[=folder]] (the measuring tour of bench.json, by itself, and out; --bench-seconds=<n>: of each view; --bench-only=<variant>,<view>...: only those)
//        [--perf] (with --views: the draw calls, triangles and CPU times of each view; --view-frames=<n>: how many frames each, 4: what comes to rest needs 30 to be kept in the shadows)
//        [--mute] (no sound)
//        [--blockout] (only the ground and the sea: no elements, nodes, sites nor HUD; the captures that accept the relief, plan-isla-referencia phase 1)
//        [--nohud] (everything but the HUD: the overhead captures of the map)
//        [--intro=seconds] (the arrival by sea at that moment: captures; a new game starts with it)
//        [--new] (a new game: the saved one is not read, and the next save replaces it)
//        [--save=file.json] (another save file; the default is %APPDATA%/GB/incremental/save.json, Save.h. The captures (--hidden, --state,
//        --element, --cam, --blockout, --nohud, --stress) neither read nor write a game unless --save is given; --state never)
// Keys: WASD move, Shift run, Space jump, mouse look, left button strike (hold to keep striking), E use (on the bed: sleep), Tab upgrades and
// automation, Esc pause; Controls.h moves them.
//        [--menu | --play] (the start menu, also in a capture; straight to the game without it)  [--options=sound|controls|graphics|interface] (that
//        page of the options open)  [--saves]  [--settings=file.json] (other remembered settings, also for a capture)
#include "GB.h"
#include "GB/Audio/AudioEngine.h"
#include "GB/Effects/Sky.h"
#include "GB/Game/CharacterController.h"
#include "GB/Visual/SceneVisuals.h"
#include "GB/Visual/VisualDefs.h"
#include "GB/World/Water/WaterPresets.h"
#include "GB/Effects/WaterfallMist.h"
#include "GB/Renderer/Occlusion.h"
#include "Colliders.h"
#include "Game.h"
#include "ImGuiLayer.h"
#include "Arrival.h"
#include "HoloUi.h"
#include "HudArt.h"
#include "HudData.h"
#include "IncrementalData.h"
#include "IslandGrass.h"
#include "IslandShape.h"
#include "JuiceFx.h"
#include "MineView.h"
#include "Lang.h"
#include "MenuView.h"
#include "Options.h"
#include "Look.h"
#include "RuinsView.h"
#include "LighthouseView.h"
#include "LifeView.h"
#include "Party.h"
#include "PeopleView.h"
#include "Story.h"
#include "Save.h"
#include "Sfx.h"
#include "Telemetry.h"
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <sstream>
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
		float Scale = 1.0f, Yaw = 0.0f;   // (degrees)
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
		std::string Stall;   // a stall (economy.json sale stalls): sells only what is carried, once its goal is built (stakes before)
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
		enum class Kind { None, Node, Site, Pile, Static, Hito, Furniture, Bed, Choice, Lantern, Order, Elder, ElderPart, Kiln, Village, Zip, Joinery, Water, Boat, MineGate, MineBox, Vein, Wagon, Heap, Tip, Lamp, Points, Bell } What = Kind::None;   // Furniture: Index into hands.json house furniture; Bed: into Game::Beds; Lantern: into HoursDef::Lanterns; Elder, ElderPart: into EldersDef::List; Lamp: the stretch it would light; Water: into fishing.json waters, Point where the float falls; Vein, Heap: into mine.json veins, stops
		int Index = -1;
		glm::vec3 Point{ 0.0f };   // where a strike lands (the chips)
		glm::vec3 Centre{ 0.0f };  // of the thing, and its size: the HUD's marks round it
		float Radius = 0.5f;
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
		int Level = 0;        // 0 plain, 1 on the beat (above its normal damage), 2 a critical, 3 a fortune or golden strike
		float Drift = 0.0f;   // sideways metres it drifts while it rises (the numbers of a quick series do not stack)
	};

	// A strike's feedback, held until the swing's impact keyframe (the rules resolved at the click): particles, number, sound, shake, hit-stop.
	struct PendingImpact
	{
		float Delay = 0.0f;
		Target What;
		std::string Material;
		int Level = 0;            // 0 plain, 1 critical, 2 fortune or golden
		bool Finished = false;    // it felled the pine or broke the rock
		bool Tree = false;
		float Damage = 0.0f;
		int NumberLevel = 0;      // DamageNumber::Level
	};

	// A struck node's kick: the pine sways away from the player, the rock jolts and squashes.
	struct Kick
	{
		float Age = 0.0f, Amp = 0.0f;
		bool Stone = false;
	};

	// A felled pine's fall as drawn (app-side, within the rules' fallSeconds): it leans, falls faster and faster, hits the ground and bounces,
	// raises dust and needles, and only then its logs appear.
	struct FallAnim
	{
		float Clock = 0.0f;
		bool Landed = false;
	};

	// A piece that entered the load: a small "+1" by the load's box.
	struct LoadPop
	{
		float Delay = 0.0f, Age = 0.0f;
		bool Sounded = false;
	};

	// The matrix turned about its own place so that its up points along `up`.
	void TiltTo(glm::mat4& world, const glm::vec3& up)
	{
		const glm::vec3 axis = glm::cross(glm::vec3(0, 1, 0), up);
		if (glm::length(axis) <= 1e-3f) return;
		const glm::vec4 at = world[3];
		world[3] = glm::vec4(0, 0, 0, 1);
		world = glm::rotate(glm::mat4(1.0f), std::acos(glm::clamp(up.y, -1.0f, 1.0f)), glm::normalize(axis)) * world;
		world[3] = at;
	}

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

// The game's words, with the keys they name told as they are now (Controls.h).
class GameLang : public GB::Editor::Lang
{
public:
	const KeyMap* Moved = nullptr;
	std::function<std::string(GB::Key)> Says;
	std::string Text(std::string_view english) const
	{
		std::string t = Lang::Text(english);
		return Moved && Moved->Moved() ? Moved->Retell(t, Says) : t;
	}
	std::string Plain(std::string_view english) const { return Lang::Text(english); }   // (the menus: their keys do not move)
	template <class... A> std::string Text(std::string_view english, const A&... args) const
	{
		const std::string values[] = { Arg(args)... };
		return Fill(Text(english), values, sizeof...(A));
	}
};

using Clock = std::chrono::steady_clock;

// What the interface costs the GPU: the renderer times its own passes and not what is drawn over them. As Renderer::ReadTimers, it never waits.
class HudClock
{
public:
	~HudClock()
	{
		if (m_Made) for (const auto& set : m_Marks) for (const GB::RHI::QueryHandle q : set) GB::RHI::GetDevice().DestroyTimestamp(q);
	}
	bool Begin(uint64_t frame)
	{
		if (m_Pending == kSets) return false;
		if (!m_Made) for (auto& set : m_Marks) for (GB::RHI::QueryHandle& q : set) q = GB::RHI::GetDevice().CreateTimestamp();
		m_Made = true;
		m_Frame[m_Head] = frame;
		GB::RHI::GetDevice().Commands().WriteTimestamp(m_Marks[m_Head][0]);
		return true;
	}
	void End()
	{
		GB::RHI::GetDevice().Commands().WriteTimestamp(m_Marks[m_Head][1]);
		m_Head = (m_Head + 1) % kSets;
		++m_Pending;
	}
	template <class Tell> void Read(Tell&& tell)
	{
		GB::RHI::Device& device = GB::RHI::GetDevice();
		for (; m_Pending > 0; --m_Pending)
		{
			const size_t set = (m_Head + kSets - m_Pending) % kSets;
			if (!device.TimestampReady(m_Marks[set][1])) return;
			tell(m_Frame[set], static_cast<float>(1e-6 * static_cast<double>(device.TimestampNs(m_Marks[set][1]) - device.TimestampNs(m_Marks[set][0]))));
		}
	}

private:
	static constexpr size_t kSets = 5;
	GB::RHI::QueryHandle m_Marks[kSets][2] = {};
	uint64_t m_Frame[kSets] = {};
	size_t m_Head = 0, m_Pending = 0;
	bool m_Made = false;
};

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
		m_ContentDir = dir;
		if (const std::string error = m_Content.Load(dir); !error.empty())
		{
			GB_CLIENT_ERROR("Incremental: the content of {} does not load: {}", dir, error);
			SetExitCode(2);
			Close();
			return;
		}
		m_Lang.Load(dir + "/lang", options.GetValue("lang", "es"));
		m_Lang.Moved = &m_Keys;
		m_Lang.Says = [this](GB::Key key) { return KeyLabel(key); };
		ReadSettings(options);
		if (!ReadTour(options)) { SetExitCode(4); Close(); return; }
		GB_CLIENT_INFO("Incremental: content {} ({} zones, {} ages, {} machines, {} stations, {} goals)", dir, m_Content.Island.Zones.size(),
			m_Content.Ages.size(), m_Content.Machines.size(), m_Content.Stations.size(), m_Content.Econ.Goals.size());

		// renderer
		ReadLook(dir, "real");
		if (const std::string quality = options.GetValue("quality"); !quality.empty())   // (for this run: until the options change the picture)
		{
			// (a look's shadows reach farther: the bigger map keeps their texel)
			m_Settings.Samples = quality == "low" ? 2 : 4;
			m_Settings.ShadowSize = quality == "high" || (m_HasLook && quality != "low") ? 4096 : quality == "low" ? 1024 : 2048;
		}
		m_Samples = SamplesWanted();
		m_ShadowSize = m_Settings.ShadowSize;
		m_Renderer = std::make_unique<GB::Renderer>(GetWindow()->GetWidth(), GetWindow()->GetHeight(), static_cast<uint32_t>(m_Samples), static_cast<uint32_t>(m_ShadowSize));
		if (!m_Renderer->IsValid())
		{
			GB_CLIENT_ERROR("Incremental: the renderer could not be created");
			SetExitCode(3);
			Close();
			return;
		}

		const std::string savings = options.GetValue("savings", GB::RHI::GetDevice().Limits().Software ? "tight,occlusion,lods,shadows" : "tight,occlusion,lods,shadows,textures");
		m_SaveLods = savings.find("lods") != std::string::npos;
		if (savings.find("textures") != std::string::npos) GB::TextureCompression::Enable((std::filesystem::path(UserDataDir()) / "textures").string());
		m_ReliefAsked = static_cast<float>(std::atof(options.GetValue("relief", "-1").c_str()));   // (to compare: metres, 0 = none)
		m_MistOn = !options.HasFlag("nomist");   // (to compare: the air takes no light)
		m_Lamps = !options.HasFlag("nolamps");   // (to compare: the lanterns throw no shadow and leave the grass dark)
		GB::Mesh::KeepSurfaces(!options.HasFlag("nobounce"));   // (what the light field is made of)
		BuildIsland();
		SetSavings(savings);
		m_Blockout = options.HasFlag("blockout");
		m_NoHud = options.HasFlag("nohud");
		m_TerrainObjects = m_Scene.Objects.size();
		m_Time = static_cast<float>(std::atof(options.GetValue("time", "0").c_str()));
		BuildElements(dir, options.GetValue("element"), std::atoi(options.GetValue("stress", "0").c_str()));
		BuildGrass(options.GetValue("grass", "medium"));
		BuildSky();
		BuildPlayer(options.GetValue("at"));
		ParseFixedCamera(options.GetValue("cam"));
		// --views=file.png:x,y,z,yawDeg,pitchDeg;...  several fixed cameras in one run, four frames each
		for (std::stringstream list(options.GetValue("views")); list.good();)
		{
			std::string one;
			std::getline(list, one, ';');
			if (const size_t colon = one.rfind(':'); colon != std::string::npos) m_Views.push_back({ one.substr(0, colon), one.substr(colon + 1) });
		}
		m_ViewFrames = std::max<uint64_t>(std::strtoull(options.GetValue("view-frames", "4").c_str(), nullptr, 10), 2);
		if (!m_Views.empty()) { ParseFixedCamera(m_Views.front().second); SetMaxFrames(m_ViewFrames * m_Views.size()); }
		if (const GB::TextureCompression::Stats t = GB::TextureCompression::GetStats(); t.Textures > 0)
		{
			GB_CLIENT_INFO("Incremental: {} textures compressed, {:.0f} MB instead of {:.0f}, in {:.1f} s ({} of them made now, the rest kept from before)", t.Textures,
				static_cast<double>(t.Bytes) / 1048576.0, static_cast<double>(t.Plain) / 1048576.0, t.Seconds, t.Made);
			GB::TextureCompression::Trim(768ull << 20);
		}
		if (!m_Solo.empty()) FrameSolo(options.GetValue("view"));
		m_Fx.Init([this](float x, float z) { return GroundAt({ x, z }); });
		m_Fx.Dress(m_Life.Bits());   // (null without a look)
		m_Fx.AddToScene(m_Scene);
		if (!m_Content.Mine.Empty() && m_Solo.empty()) { m_MineShape.Build(m_Content.Mine); m_Fx.AddToScene(m_Mine.Scene()); }
		m_ShakeSetting = options.GetValue("shake").empty() ? m_Settings.Shake : std::clamp(static_cast<float>(std::atof(options.GetValue("shake").c_str())), 0.0f, 1.0f);
		if (const std::string hour = options.GetValue("hour"); !hour.empty()) m_FixedHour = std::clamp(static_cast<float>(std::atof(hour.c_str())), 0.0f, 24.0f);
		else if (options.Hidden && options.GetValue("day-speed", "").empty()) m_FixedHour = kStillHour;
		ApplyState(m_Tour.Variants.empty() ? options.GetValue("state") : options.GetValue("state", m_Tour.State));
		m_PeopleShown = options.GetValue("people");
		if (const std::string far = options.GetValue("people-far"); !far.empty()) m_PeopleFar = static_cast<float>(std::atof(far.c_str()));
		// --tool=<id>[:<tier>]: that tool in the hand, remade of stone, copper, iron or steel (captures)
		if (const std::string asked = options.GetValue("tool"); !asked.empty())
		{
			const std::string id = asked.substr(0, asked.find(':')), tier = asked.find(':') == std::string::npos ? "" : asked.substr(asked.find(':') + 1);
			if (const Tool* t = m_Content.Hand.FindTool(id))
			{
				m_Game.Owned.insert(id);
				m_Game.Me().ToolId = id;
				m_Game.Tiers.erase(id);
				for (size_t i = 0; i < t->Tiers.size(); ++i) if (t->Tiers[i].Id == tier) m_Game.Tiers[id] = static_cast<int>(i) + 1;
			}
		}
		m_Paused = options.HasFlag("paused");   // (captures of the pause menu without a window)
		// the start menu: how the game opens for whoever plays; --play goes straight to the game, --menu shows it in a capture
		const bool title = m_Solo.empty() && !m_Blockout && (options.HasFlag("menu") || (!IsCapture(options) && !options.HasFlag("play") && !options.HasFlag("new") && options.GetValue("save").empty() &&
			options.GetValue("at").empty() && options.GetValue("intro").empty() && m_Views.empty()));
		m_Title = title;   // (no arrival starts under it)
		OpenSave(options);
		if (title) { m_FixedCamera = false; OpenTitle(); }
		if (const std::string tab = options.GetValue("options"); !tab.empty()) { m_Paused = true; OpenOptions(); m_Menu.Tab = ParseOptionTab(tab); }   // (a capture of them)
		if (options.HasFlag("saves")) { m_Paused = true; OpenSaves(); }
		// a shared game from the command line: --host[=home] (home: nothing is asked of the router nor outside), --join=<code>, --name=<who>; --friends shows the menu
		if (const std::string who = options.GetValue("name"); !who.empty()) m_Settings.Name = CleanName(who);
		m_WantsHost = options.GetValue("host", options.HasFlag("host") ? "yes" : "");
		m_WantsJoin = options.GetValue("join");
		m_WantsWait = options.GetValue("waits");
		if (options.Hidden) CoopNet::Patience = 240.0f;   // (a capture without a GPU takes that long over a frame)
		m_WantsFriends = options.HasFlag("friends");
		// --ui-scale, --hud=mixed|hologram|flat, --no-hud-lag: the pause's choices, for this run
		if (const std::string size = options.GetValue("ui-scale"); !size.empty()) m_Settings.UiScale = std::clamp(static_cast<float>(std::atof(size.c_str())), 0.7f, 1.4f);
		if (const std::string hud = options.GetValue("hud"); hud == "mixed" || hud == "hologram" || hud == "flat") m_Settings.Hud = hud;
		if (options.HasFlag("no-hud-lag")) m_Settings.HudLag = false;
		// --hour=<0..24>: the light stands still at that hour. A capture without it has the afternoon of the look's picture, wherever its state is.
		m_DaySpeed = std::clamp(static_cast<float>(std::atof(options.GetValue("day-speed", "1").c_str())), 0.0f, 600.0f);
		if (const std::string age = options.GetValue("focus"); !age.empty()) { LookRound(); m_FocusAt -= static_cast<float>(std::atof(age.c_str())); }   // (captures of F: so many seconds after)
		if (const std::string at = options.GetValue("intro"); !at.empty()) { if (!m_Leaving) StartArrival(); if (m_ArrivalClock >= 0.0f) { m_ArrivalClock = std::max(static_cast<float>(std::atof(at.c_str())), 0.0f); m_FixedCamera = false; SteerArrival(); } }
		ApplyControllerSettings();
		if (!m_Settings.GrassQuality.empty() && options.GetValue("grass").empty()) SetGrassQuality(ParseGrassQuality(m_Settings.GrassQuality));   // the remembered grass
		ResetTracking();
		SeedHud(options.GetValue("state"));
		m_FocusPinned = options.HasFlag("focus-pinned");   // (with --focus: F pressed twice)
		// --state-save=<file>: the state as a saved game (the same game before two builds of the HUD)
		if (const std::string file = options.GetValue("state-save"); !file.empty()) { SaveFile f; f.SavedAt = WallClockNow(); std::ofstream(file) << SaveToText(m_Game, f); }
		BuildLightField(options.HasFlag("nobounce"));
		ApplyPicture();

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
				m_BirdVoice = m_Audio->Play("birds", ambient);
				ambient.Volume = 0.0f;
				if (m_HasLook) m_CricketVoice = m_Audio->Play("crickets", ambient);
				ambient.Volume = 0.25f;
				if (const GB::RiverData* river = m_Ground.Water.River())   // the stream: a murmur along it, louder at its falls
				{
					GB::PlayParams water = ambient;
					water.Spatial = true;
					water.Rolloff = 1.6f;
					for (const GB::RiverFall& fall : river->Falls)
					{
						water.Position = fall.Lip - glm::vec3(0.0f, fall.Drop, 0.0f);
						water.Volume = std::min(0.2f + 0.16f * fall.Drop, 0.8f);
						water.Pitch = 1.1f - 0.05f * fall.Drop;
						water.MinDistance = 1.0f + fall.Drop;
						water.MaxDistance = 12.0f + 8.0f * fall.Drop;
						m_Audio->Play("river", water);
					}
					water.Volume = 0.16f;
					water.Pitch = 1.25f;
					water.MinDistance = 2.0f;
					water.MaxDistance = 16.0f;
					for (size_t i = 12; i < river->Points.size(); i += 14) { water.Position = river->Points[i]; m_Audio->Play("river", water); }
				}
				if (m_Sea && m_Sea->HasShore() && m_HasLook)   // the waves on the beaches, each stretch a little out of step with the next
				{
					const auto surf = Sfx::Surf();
					GB::PlayParams wave = ambient;
					wave.Spatial = true;
					wave.Volume = 0.55f;
					wave.MinDistance = 5.0f;
					wave.MaxDistance = 60.0f;
					for (const glm::vec2 at : m_Beaches)
					{
						wave.Position = { at.x, 0.3f, at.y };
						wave.Pitch = 0.92f + 0.16f * std::fabs(std::sin(7.3f * at.x));
						m_Audio->Mixer().Play(surf, wave, "surf");
					}
				}
				for (const std::string& id : Sfx::Ids()) m_Sfx[id] = Sfx::Make(id);
				ApplyVolumes();
			}
		}
		if (const std::string dump = options.GetValue("sfxdump"); !dump.empty())
		{
			// --sfxdump=DIR: every sound effect as a wav and its numbers (no device needed: the captures run without sound)
			for (const std::string& id : Sfx::Ids())
				if (const auto clip = Sfx::Make(id))
				{
					const bool saved = GB::SaveWav(dump + "/" + id + ".wav", clip->Samples(), clip->SampleRate(), 1);
					std::printf("sfx %-11s %.2f s  peak %.2f  rms %.3f%s\n", id.c_str(), clip->Duration(), clip->Peak(), clip->Rms(), saved ? "" : "  (not saved)");
				}
		}

		m_ImGui = std::make_unique<GB::Editor::ImGuiLayer>(*GetWindow(), "");
		ImGuiStyle& style = ImGui::GetStyle();
		style.WindowRounding = 6.0f;
		style.WindowBorderSize = 0.0f;
		// diseno-elementos.md 3.7: a clear type, big numbers (Roboto, Apache 2.0, from Dear ImGui's misc/fonts; Latin-1 in its default ranges)
		BuildFonts();
		if (!m_Icons.Load(std::string(GB_ASSET_DIR) + "/ui/incremental")) GB_CLIENT_WARN("Incremental: the HUD's icons (assets/ui/incremental) are not there: it goes without them");
		if (m_Solo.empty() && !m_Blockout && !m_NoHud)
		{
			m_MapArt.Paint([this](glm::vec2 xz)
			{
				IslandMap::Ground g;
				g.Height = std::max(std::fabs(xz.x), std::fabs(xz.y)) < 0.5f * m_Content.Island.Size - 1.0f ? m_Ground.TerrainPtr->GetHeight(xz.x, xz.y) : -5.0f;
				if (g.Height > 0.2f) g.Path = PathInfluence(m_Content.Island, WorldToPlan(xz.x, xz.y));
				return g;
			});
			m_MapArt.Reveal(m_Seen);
		}
		if (!m_Arrival.Title.empty()) glfwSetWindowTitle(GetWindow()->GetNative(), m_Arrival.Title.c_str());   // (story.json has the game's name)
		if (!options.Hidden)
		{
			GetWindow()->SetFullscreen(m_Settings.Fullscreen);
			GetWindow()->SetVSync(m_Settings.VSync && !options.NoVSync);
			if (!m_FixedCamera && !m_Panel && !m_Paused) SetCursorCaptured(true);
		}
		if (m_Settings.Telemetry || options.HasFlag("telemetry") || !options.GetValue("telemetry").empty() || !m_Tour.Variants.empty()) StartTelemetry();
	}

	~IncrementalApp() override { StopTelemetry(); if (m_Party.What() == Party::Kind::Host) m_Party.Close(); SaveNow(); FinishSave(true); StoreSettings(); }

	// The HUD's type at the size chosen in the pause (settings.json uiScale), sharp at any of them.
	void BuildFonts()
	{
		ImGuiIO& io = ImGui::GetIO();
		m_FontHeight = GetWindow()->GetHeight();
		m_UiScale = std::max(1.0f, static_cast<float>(GetWindow()->GetHeight()) / 620.0f) * m_Settings.UiScale;
		const std::string font = m_ContentDir + "/fonts/Roboto-Medium.ttf";
		io.Fonts->Clear();
		io.FontGlobalScale = 1.0f;
		m_FontBig = nullptr;
		if (io.Fonts->AddFontFromFileTTF(font.c_str(), std::round(15.0f * m_UiScale)) == nullptr)
		{
			GB_CLIENT_WARN("Incremental: font {} not found, the default one is used", font);
			io.Fonts->AddFontDefault();
			io.FontGlobalScale = m_UiScale;
		}
		else m_FontBig = io.Fonts->AddFontFromFileTTF(font.c_str(), std::round(24.0f * m_UiScale));
	}

protected:
	void OnUpdate(float dt) override
	{
		RecordFrame();
		if (!m_Tour.Variants.empty()) StepTour();
		if (!m_Views.empty())
		{
			const uint64_t frame = GetFrameCount();
			if (const size_t view = static_cast<size_t>(frame / m_ViewFrames); view < m_Views.size())
			{
				if (frame % m_ViewFrames == 0) { ParseFixedCamera(m_Views[view].second); m_ViewRedrawn = 0; m_ViewShadowTriangles = 0; }
				else { m_ViewRedrawn += m_Renderer->GetStats().ShadowsRedrawn; m_ViewShadowTriangles += m_Renderer->GetStats().ShadowTriangles; }
				if (frame % m_ViewFrames == m_ViewFrames - 1)
				{
					CaptureFrame(m_Views[view].first);
					if (Options().HasFlag("perf"))   // (what the frame before of this same view sent)
					{
						const GB::RenderStats& rs = m_Renderer->GetStats();
						std::printf("perf %s: calls %u (shadow %u, scene %u, grass %u, water %u), k triangles %llu (shadow %llu, scene %llu, grass %llu, water %llu), objects %u drawn %u culled (%u hidden) %u casters %u cascades redrawn since the first frame (%llu k shadow triangles a frame), cpu ms cull %.2f objects %.2f shadow %.2f\n",
							std::filesystem::path(m_Views[view].first).stem().string().c_str(), rs.DrawCalls, rs.ShadowCalls, rs.SceneCalls, rs.GrassCalls, rs.WaterCalls,
							static_cast<unsigned long long>(rs.Triangles / 1000), static_cast<unsigned long long>(rs.ShadowTriangles / 1000), static_cast<unsigned long long>(rs.SceneTriangles / 1000),
							static_cast<unsigned long long>(rs.GrassTriangles / 1000), static_cast<unsigned long long>(rs.WaterTriangles / 1000), rs.ObjectsDrawn, rs.ObjectsCulled, rs.ObjectsHidden, rs.ShadowCasters, m_ViewRedrawn, static_cast<unsigned long long>(m_ViewShadowTriangles / 1000 / (m_ViewFrames - 1)), rs.CpuCullMs, rs.CpuObjectsMs, rs.CpuShadowMs);
						std::fflush(stdout);
					}
				}
			}
		}
		using GB::Key;
		m_Time += dt;
		UpdateParty(dt);
		const bool esc = BoundInput(GetInput(), m_Keys).IsKeyDown(Key::Escape);
		if (esc && !m_EscWasDown)
		{
			if (!m_Menu.Waiting.empty()) m_Menu.Waiting.clear();
			else if (m_OptionsOpen || m_SavesOpen || m_ConfirmNew || m_FriendsOpen) CloseSubmenu();
			else if (m_Title) {}
			else if (m_Panel) m_Panel = false;
			else if (m_CraftSite >= 0) m_CraftSite = -1;
			else if (m_Placing >= 0) m_Placing = -1;
			else if (m_Paused = !m_Paused; m_Paused) { m_Menu.Open(); SaveNow(); }   // (whoever pauses may be about to leave)
			SetCursorCaptured(!m_Paused && !m_Panel && m_CraftSite < 0 && !m_FixedCamera);
		}
		m_EscWasDown = esc;
		FinishSave(false);
		if (m_Paused)
		{
			m_Menu.Keys.Read(GetInput(), dt);
			if (Key key; !m_Menu.Waiting.empty() && m_Menu.Keys.Any(key) && m_Keys.Bind(m_Menu.Waiting, key) != KeyMap::Bound::No)
			{
				m_Menu.Waiting.clear();
				m_Menu.Keys.Swallow();
				m_Settings.Keys = m_Keys.Written();
				m_SettingsDirty = true;
				PlaySfx("ui", 0.4f);
			}
			if (!m_Party.On() || m_Title) return;   // (an island with more people on it does not wait for one's menu)
		}
		const BoundInput input(GetInput(), m_Keys, m_Paused);   // (the keys where the player has put them; the menus read the window's own)
		if (m_ArrivalClock >= 0.0f) { if (m_Party.On()) m_Game.Tick(dt); UpdateArrival(input, dt); return; }
		if (Waiting()) { m_Game.Tick(dt); UpdateHudData(dt); UpdateWaiting(input); UpdateEffects(dt); return; }
		const bool tab = input.IsKeyDown(Key::Tab);
		if (tab && !m_TabWasDown && m_Solo.empty())
		{
			m_Panel = !m_Panel;
			// after a notice, the tree with its card marked
			m_PerkFocus = m_Panel && !m_Notice.empty() && m_Time - m_NoticeAt < kNoticeRecall ? m_Notice : "";
			if (!m_PerkFocus.empty()) { m_PanelTab = 0; m_OnlyBuyable = false; }
			else if (m_Panel && !m_WorksTold && m_Game.Choosing() && WorksOpen().size() > 1) { m_PanelTab = 5; m_WorksTold = true; }   // (the first time there is a choice, the board)
			m_NoticeAt = std::min(m_NoticeAt, m_Time - kNoticeLife);
			SetCursorCaptured(!m_Panel && !m_FixedCamera);
		}
		m_TabWasDown = tab;
		if (!m_Panel) m_AtBoat = false;
		else if (m_AtBoat && input.IsKeyDown(Key::E) && !m_EWasDown) { m_EWasDown = true; GoAboard(); return; }

		if (m_CursorCaptured)
		{
			const auto [dx, dy] = input.GetMouseDelta();
			TurnView(static_cast<float>(dx), static_cast<float>(dy));
		}

		// instrucciones 2026-12-18 section 1: walking 4.0, running 6.5, carrying 3.2 m/s (the load slows the run too)
		const bool carrying = m_Game.Carrying();   // the one load: logs, planks or stones
		const HandStats stats = m_Game.Stats();   // Paso ligero and Espalda firme
		m_Player.Config.WalkSpeed = carrying ? stats.Carry : stats.Walk;
		m_Player.Config.RunSpeed = carrying ? stats.Carry : stats.Run;
		GB::CharacterInput in = (m_FixedCamera || m_Panel || m_CraftSite >= 0) ? GB::CharacterInput{} : GB::ReadCharacterInput(input, m_Yaw);
		UpdateMine(in, dt);
		UpdateYard(dt);
		if (!InMine())
		{
			UpdateObstacles();
			if (m_Ride.On()) UpdateRide(dt);
			else { m_Player.Step(in, m_World, dt); UpdateStuck(in, dt); }
		}

		m_Game.Tick(dt);
		if (m_DaySpeed != 1.0f) m_Game.DayTime = std::fmod(m_Game.DayTime + (m_DaySpeed - 1.0f) * dt, m_Content.Hand.Day.Length());
		UpdateStory(dt);
		UpdateElders(dt);
		UpdateClay(dt);
		UpdateVillage(dt);
		UpdateZip();
		m_JoineryAge = std::min(9.0f, m_JoineryAge + dt);
		m_CastAge = std::min(9.0f, m_CastAge + dt);
		m_CatchAge = std::min(9.0f, m_CatchAge + dt);
		UpdateHudData(dt);
		AnnounceOrder();
		UpdateLookAt();
		if (!m_Script.empty() && m_Time >= m_ScriptAt) RunScript();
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
		else if (!m_Panel && !m_FixedCamera && m_Solo.empty() && !m_Ride.On())
		{
			const bool rod = m_Game.HeldTool().Role == "fish";
			if (m_Mending < 0 && rod) UpdateFishing(input, dt);
			else { m_Game.StopFishing(); if (m_Mending < 0) UpdateStrikes(input, dt); }
			const bool v = input.IsKeyDown(Key::V);
			if (v && !m_VWasDown && m_Game.ToggleLight()) PlaySfx("lamp", 0.5f, 0.03f);
			m_VWasDown = v;
			UpdateSlots(input);
			UpdateSkills(input);
			if (e && !m_EWasDown) Use();
			const bool f = input.IsKeyDown(Key::F);
			if (f && !m_FWasDown) PressFocus();
			m_FWasDown = f;
			// Q: eat a crop (hands.json garden); R: the crop a bed looked at sows next
			const bool q = input.IsKeyDown(Key::Q), r = input.IsKeyDown(Key::R);
			if (q && !m_QWasDown) EatNow();
			if (r && !m_RWasDown && m_Target.What == Target::Kind::Bed) { m_Game.CycleChoice(m_Target.Index); PlaySfx("ui", 0.35f); }
			if (r && !m_RWasDown && m_Target.What == Target::Kind::Choice) ChooseEnd(1);
			if (r && !m_RWasDown && m_Target.What == Target::Kind::Site) RemakeTool(m_Target.Index);
			if (r && !m_RWasDown && m_Target.What == Target::Kind::Kiln) BuildClayWork();
			if (r && !m_RWasDown && m_Target.What == Target::Kind::Village && VillageAt(m_Target).Id == "forge" && m_Game.VillageHere("forge")) { m_Game.CycleForge(); PlaySfx("ui", 0.35f); }
			if (r && !m_RWasDown && m_Target.What == Target::Kind::Joinery) { m_Game.CycleDesign(); PlaySfx("ui", 0.35f); }
			m_QWasDown = q;
			m_RWasDown = r;
			// B: buy and place the workbench, or move it
			if (b && !m_BWasDown)
				for (size_t i = 0; i < m_Game.Sites.size(); ++i)
					if (m_Game.CanPlace(static_cast<int>(i))) { m_Placing = static_cast<int>(i); m_LmbWasDown = true; break; }
		}
		m_EWasDown = e;
		m_BWasDown = b;
		if (const int built = BuiltCount(); built > m_BuiltBefore) { m_BuiltBefore = built; OnBuilt(); SaveNow(); }   // (by whoever it was)
		else m_BuiltBefore = built;
		if (!m_SavePath.empty() && (m_SaveTimer += dt) >= m_Content.Econ.AutosaveSeconds) SaveNow();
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
		// every piece into the arms: a small "+1" by the load (logs picked up, stones struck, planks sawn)
		if (const int pieces = CarriedPieces(); pieces != m_LoadPrev)
		{
			for (int k = 0; k < std::min(pieces - m_LoadPrev, 8); ++k) m_LoadPops.push_back({ 0.07f * static_cast<float>(k), 0.0f, false });
			m_LoadPrev = pieces;
		}
		UpdateEffects(dt);
		UpdateFrameStats(dt);
	}

	int CarriedPieces() const
	{
		int n = m_Game.Me().CarriedLogs + m_Game.Me().CarriedPlanks;
		for (const auto& [res, count] : m_Game.Me().Carried) n += count;
		return n;
	}

	void OnRender() override
	{
		const Clock::time_point begun = Clock::now();
		const uint32_t w = GetWindow()->GetWidth(), h = GetWindow()->GetHeight();
		if (h != m_FontHeight && h > 0) m_FontsStale = true;   // (another window size: the type goes with it)
		if (m_PictureStale) ApplyPicture();
		// the island at a share of the window (RenderScale), stretched over it; the interface always at the window's own
		const float share = std::clamp(m_Settings.RenderScale, 0.5f, 1.0f);
		const uint32_t rw = share > 0.995f ? w : std::max(static_cast<uint32_t>(std::lround(share * static_cast<float>(w))), 16u), rh = share > 0.995f ? h : std::max(static_cast<uint32_t>(std::lround(share * static_cast<float>(h))), 16u);
		if (rw == w && rh == h) m_Small.reset();
		else if (!m_Small || m_Small->GetWidth() != rw || m_Small->GetHeight() != rh)
		{
			GB::FramebufferSpec spec;
			spec.Width = rw;
			spec.Height = rh;
			spec.Depth = false;
			m_Small = std::make_unique<GB::Framebuffer>(spec);
		}
		m_Renderer->Resize(rw, rh);
		if (m_Title) SwayTitle();
		const GB::Camera camera = BuildCamera();
		UpdateSceneObjects();
		if (InMine())
		{
			m_Mine.Scene().Post.DeltaTime = 1.0f / 60.0f;
			RenderMeasured(m_Mine.Scene(), camera, begun);
			if (m_Small) GB::Framebuffer::BlitToWindow(*m_Small, w, h);
			DrawInterface(w, h);
			return;
		}
		m_Scene.Env.Time = m_Time;   // the sea, the falls, the wind in the grass
		m_Scene.Env.ShadowCenter = m_FixedCamera ? m_ShadowCenter : m_Title ? m_TitleEye + 0.6f * m_Scene.Env.ShadowRadius * LookDirection() : m_ArrivalClock >= 0.0f ? camera.Position + 0.7f * m_Scene.Env.ShadowRadius * glm::vec3(m_ArrivalBoat[2]) : m_Player.GetPosition();
		// the grass parts round the player's feet (Scene::GrassPush)
		m_Scene.Pushers.clear();
		if (!m_FixedCamera && !m_Title) m_Scene.Pushers.push_back({ m_Player.GetPosition().x, m_Player.GetPosition().z, 0.9f, 1.0f });
		m_Scene.GrassPush = 0.8f;
		if (m_HasLook)
		{
			ApplyHour();
			LightLamps(std::clamp(m_Time - m_RuinsTime, 0.0f, 0.1f));
			m_Ruins.Update(m_Scene, camera.Position, std::clamp(m_Time - m_RuinsTime, 0.0f, 0.1f), !m_FixedCamera, VillageGloom());
			m_Lighthouse.Update(m_Scene, m_Game.Told.count("lit") > 0, m_Game.Told.count("peace") > 0, std::clamp(m_Time - m_RuinsTime, 0.0f, 0.1f));
			m_Life.Update(m_Scene, camera.Position, m_Time, std::clamp(m_Time - m_RuinsTime, 0.0f, 0.1f), !m_FixedCamera, [this](const std::string& goal) { return There(goal); }, HourNow());
			m_RuinsTime = m_Time;
			if (m_Ruins.Startled()) PlaySound("step_grass", 1.7f, 0.8f);
		}
		m_Field.BounceAmount = m_Look.FieldBounce * glm::mix(1.0f, m_Look.Air.Sun, m_Ruins.Inside());   // (the haze over the village takes a part of the sun)
		UpdateLightField(std::clamp(m_Time - m_FieldTime, 0.0f, 0.1f));
		m_FieldTime = m_Time;
		m_Scene.Post.DeltaTime = 1.0f / 60.0f;
		RenderMeasured(m_Scene, camera, begun);
		if (m_Small) GB::Framebuffer::BlitToWindow(*m_Small, w, h);
		DrawInterface(w, h);
	}

	void DrawInterface(uint32_t w, uint32_t h)
	{
		const Clock::time_point begun = Clock::now();
		const bool timed = m_Telemetry.On() && m_HudClock.Begin(m_Renderer->GetStats().Frame);
		if (m_FontsStale)
		{
			BuildFonts();
			ImGui_ImplOpenGL3_DestroyFontsTexture();   // (made again as the frame begins)
			m_FontsStale = false;
		}
		m_ImGui->BeginFrame(1.0f / 60.0f, w, h);
		HoloFrame(static_cast<float>(w), static_cast<float>(h));
		if (m_Solo.empty() && !m_Blockout && !m_NoHud)   // (the validation captures show the element alone; the blockout the ground alone)
		{
			if (m_ArrivalClock >= 0.0f) DrawArrival(static_cast<float>(w), static_cast<float>(h));
			if (m_ArrivalClock < 0.0f || m_Paused) DrawHud(static_cast<float>(w), static_cast<float>(h));
			if (m_Panel) DrawPerkPanel(static_cast<float>(w), static_cast<float>(h));
			if (m_CraftSite >= 0) DrawCraftMenu(static_cast<float>(w), static_cast<float>(h));
			if (m_Paused && !m_Title && !m_SavesOpen && !m_OptionsOpen && !m_ConfirmNew && !m_FriendsOpen) DrawClimbTuning(static_cast<float>(w), static_cast<float>(h));
			DrawSleep(static_cast<float>(w), static_cast<float>(h));
			DrawStoryLine(static_cast<float>(w), static_cast<float>(h));
			DrawGate(static_cast<float>(w), static_cast<float>(h));
			DrawSaveUi(static_cast<float>(w), static_cast<float>(h));
			DrawMeasuring(static_cast<float>(w), static_cast<float>(h));
		}
		m_ImGui->EndFrame();
		if (timed) m_HudClock.End();
		m_CostInterface = Since(begun);
	}

private:
	static GB::ApplicationConfig MakeConfig(const GB::LaunchOptions& launch)
	{
		GB::ApplicationConfig config;
		config.Launch = launch;
		config.Title = "GB Incremental";   // (story.json gives it the game's name once it is read)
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

	// The game's look (Look.h): look_real.json with the pack assets/realistic. Without the pack the island is still played, with the plain shapes it was
	// blocked out with.
	void ReadLook(const std::string& dir, const std::string& name)
	{
		if (name.empty()) return;
		Look look;
		if (const std::string error = LoadLook(dir, name, look); !error.empty()) { GB_CLIENT_ERROR("Incremental: the look does not load: {}", error); return; }
		const std::string assets = std::string(GB_ASSET_DIR) + "/";
		if (!look.Pack.empty() && !std::filesystem::exists(assets + look.Pack))
		{
			GB_CLIENT_ERROR("Incremental: the look needs the pack assets/{} (Incremental/tools/realistic/README.md): the island is drawn with its plain shapes", look.Pack);
			return;
		}
		static const std::map<std::string, GB::SurfaceLayerKind> kinds{ { "sand", GB::SurfaceLayerKind::Sand }, { "rock", GB::SurfaceLayerKind::Rock },
			{ "path", GB::SurfaceLayerKind::Path }, { "gravel", GB::SurfaceLayerKind::Gravel }, { "litter", GB::SurfaceLayerKind::MudDry }, { "dry", GB::SurfaceLayerKind::Dry }, { "grass", GB::SurfaceLayerKind::Grass } };
		std::vector<GB::TerrainLayerTextures::PhotoLayer> layers;
		for (const LookLayer& l : look.Layers)
		{
			GB::TerrainLayerTextures::PhotoLayer p;
			p.Kind = static_cast<int>(kinds.at(l.Kind));
			p.Albedo = GB::Image::Load(assets + l.Albedo, false);
			p.Surface = GB::Image::Load(assets + l.Surface, false);
			p.TileMetres = l.TileMetres;
			p.Contrast = l.Contrast;
			p.Triplanar = l.Triplanar;
			p.BrokenTiles = l.BrokenTiles;
			layers.push_back(std::move(p));
		}
		if (!GB::TerrainLayerTextures::SetPhotoLayers(std::move(layers))) { GB_CLIENT_ERROR("Incremental: the look's pictures of the ground are missing or not 1024 x 1024"); return; }
		m_Look = std::move(look);
		m_HasLook = true;
		m_LookSet = GB::TerrainLayerTextures::LookSet::Photo;
		ApplyLookGround(m_Look, m_Content);
		if (!m_Look.Story.empty())
		{
			if (const std::string error = m_Story.Load(dir + "/" + m_Look.Story); !error.empty()) GB_CLIENT_ERROR("Incremental: {}", error);
			else if (const std::string wrong = m_Arrival.Read(dir + "/" + m_Look.Story); !wrong.empty()) GB_CLIENT_ERROR("Incremental: {}", wrong);
		}
	}

	// The look's visuals over the game's, and its models in the place of those with the same name.
	void ApplyLookVisuals(const std::string& dir)
	{
		if (!m_HasLook) return;
		if (const std::string error = m_Look.Visuals.empty() ? "" : GB::LoadVisualsFile(dir + "/" + m_Look.Visuals, m_Visuals); !error.empty())
			GB_CLIENT_ERROR("Incremental: {}: {}", m_Look.Visuals, error);
		if (m_Look.Models.empty()) return;
		for (auto& [id, model] : m_Visuals.Models)
			for (GB::VisualPart& part : model.Parts)
				if (part.Model.rfind("models/incremental/", 0) == 0)
				{
					const std::string other = m_Look.Models + "/" + std::filesystem::path(part.Model).stem().string() + ".gltf";
					if (std::filesystem::exists(std::string(GB_ASSET_DIR) + "/" + other)) part.Model = other;
				}
	}

	// Which of a model's variants stands at a place: the game's own models have one each.
	int VariantAt(const glm::mat4& world) const { return m_HasLook ? DecorVariant(world[3].x, world[3].z) : 0; }

	// Whether what the look waits for is so: a goal built, a part of the village back, the fire of the kiln or of the forge, a night of lights.
	bool There(const std::string& what) const
	{
		if (what == "kiln_fire") return m_Game.Clay.Burning > 0;
		if (what.rfind("village:", 0) != 0) return m_Game.Built(what);
		const std::string part = what.substr(8);
		return part == "fire" ? !m_Game.Village.Piece.empty() : part == "night" ? m_Game.VillageBack("feast") && InHours(HourNow(), m_Content.Village.FeastHours) : m_Game.VillageBack(part);
	}
	bool DecorThere(const DecorPiece& p) const { return (p.Needs.empty() || There(p.Needs)) && (p.Until.empty() || !There(p.Until)); }

	void AddDecor(const DecorPiece& p)
	{
		glm::mat4 world = ElementMatrix(glm::vec3(p.At.x, p.Height, p.At.y), p.Yaw, p.Scale);
		TiltTo(world, p.Up);
		auto add = [&](const std::string& model, float reach)
		{
			const bool added = m_VisualCache->AddModel(model, 1.0f, VariantAt(world), world, m_Scene, reach);
			if (!added && m_DecorMissing.insert(model).second) GB_CLIENT_WARN("Incremental: the look's model '{}' is not in its visuals", model);
			return added;
		};
		const auto distant = m_Look.Far.find(p.Model);
		const size_t first = m_Scene.Objects.size();
		if (!add(p.Model, p.Reach) || distant == m_Look.Far.end() || (p.Reach > 0.0f && p.Reach <= distant->second.From)) return;
		const size_t light = m_Scene.Objects.size();
		if (!add(distant->second.Model, p.Reach)) return;
		// (the two hand over at the same distance: the light one takes the bounds of the full one)
		for (size_t i = first; i < light; ++i) { m_Scene.Objects[i].MaxDistance = distant->second.From; m_Scene.Objects[i].CastsShadow = false; }
		for (size_t i = light; i < m_Scene.Objects.size(); ++i)
		{
			m_Scene.Objects[i].MinDistance = distant->second.From;
			m_Scene.Objects[i].BoundingCenter = m_Scene.Objects[first].BoundingCenter;
			m_Scene.Objects[i].BoundingRadius = m_Scene.Objects[first].BoundingRadius;
		}
	}

	// The lanterns that burn at this hour, among the scene's lights; `dt` for the moment one takes to catch (0: at once).
	void LightLamps(float dt)
	{
		std::vector<GB::PointLight> lit;
		const float hour = HourNow();
		const glm::vec3 eye = EyePosition();
		for (size_t i = 0; i < m_LampBurn.size(); ++i)
		{
			const LookLight& l = m_Look.Lights[i];
			const glm::vec3 at(l.At.x, l.Height + (l.OnGround ? GroundAt(l.At) : 0.0f), l.At.y);
			const int hand = m_FixedHour < 0.0f && i < m_LampHand.size() ? m_LampHand[i] : -1;   // (a view at a fixed hour has them all lit)
			// lit by hand: they burn until dawn, when they go out one after another as the others do
			bool on = hand >= 0 ? m_Game.Hours.Lit[static_cast<size_t>(hand)] && (hour > 12.0f || m_Look.Day.Lit(hour, l.Turn)) : l.Always || (l.Hours != glm::vec2(0.0f) ? HoursShare(hour, l.Hours) > 0.0f : m_Look.Day.Lit(hour, l.Turn, l.Early));
			if (l.Shy > 0.0f && glm::length(eye - at) < l.Shy) on = false;
			if ((!l.Needs.empty() && !There(l.Needs)) || (!l.Until.empty() && There(l.Until))) on = false;
			float& burn = m_LampBurn[i];
			const float want = on ? 1.0f : 0.0f;
			burn = burn < 0.0f || dt <= 0.0f ? want : burn + std::clamp(want - burn, -dt / 0.5f, dt / 1.2f);
			if (burn <= 0.0f) continue;
			const float flicker = l.Always ? 1.0f : 1.0f + 0.03f * std::sin(m_Time * 8.3f + 40.0f * l.Turn) + 0.03f * std::sin(m_Time * 3.1f + 17.0f * l.Turn);
			lit.push_back({ at, l.Color, l.Intensity * burn * flicker, l.Radius, 0.0f, true, l.Shadow && m_LampShadows });
		}
		if (m_Game.Clay.Burning > 0)
		{
			// the fire in the kiln's mouth
			const ClayDef& d = m_Content.Clay;
			const glm::vec2 at = glm::mix(d.KilnAt, d.Front, 0.62f);
			lit.push_back({ { at.x, GroundAt(d.KilnAt) + 0.55f, at.y }, { 1.0f, 0.42f, 0.12f }, 2.6f * Flame(), 6.0f, 0.0f, true, m_LampShadows });
		}
		if (m_HasLook && !m_Game.Village.Piece.empty() && m_Game.VillageBack("forge"))
		{
			const glm::vec2 at = PlanToWorld(m_Look.Hearth);
			lit.push_back({ { at.x, GroundAt(at) + 1.15f, at.y }, { 1.0f, 0.42f, 0.12f }, 5.0f * Flame(), 7.0f, 0.0f, true, m_LampShadows });
		}
		if (glm::mat4 boat; BoatLantern(boat)) lit.push_back({ glm::vec3(boat[3]), { 1.0f, 0.62f, 0.30f }, 5.0f * (1.0f + 0.05f * std::sin(m_Time * 7.3f)), 9.0f, 0.0f, false, false });
		if (LanternHeld() && !InMine())
			lit.push_back({ LanternAt(), { 1.0f, 0.60f, 0.27f }, 7.0f * (1.0f + 0.03f * std::sin(m_Time * 9.1f) + 0.02f * std::sin(m_Time * 23.0f)), 13.0f, 0.8f, false, false });
		if (m_Party.On() && !InMine())
			for (int i = 0; i < kPlayersMost; ++i)
				if (glm::mat4 lamp; OthersLantern(i, lamp) && glm::length(glm::vec3(lamp[3]) - EyePosition()) < 90.0f)
				{
					const float t = m_Time + 1.7f * static_cast<float>(i);
					lit.push_back({ glm::vec3(lamp[3]) + glm::vec3(0.0f, -0.14f, 0.0f), { 1.0f, 0.60f, 0.27f }, 7.0f * (1.0f + 0.03f * std::sin(t * 9.1f) + 0.02f * std::sin(t * 23.0f)), 13.0f, 0.8f, false, false });
				}
		std::vector<GB::PointLight>& all = m_Scene.PointLights;
		const auto first = all.begin() + static_cast<std::ptrdiff_t>(std::min(m_LampFirst, all.size()));
		all.insert(all.erase(first, first + static_cast<std::ptrdiff_t>(std::min(m_LampCount, all.size() - std::min(m_LampFirst, all.size())))), lit.begin(), lit.end());
		m_LampCount = lit.size();
	}

	void DrawLanterns()
	{
		for (const Lantern& l : m_Lanterns)
		{
			const DecorPiece& p = l.Piece;
			if (!DecorThere(p)) continue;
			glm::mat4 world = ElementMatrix(glm::vec3(p.At.x, p.Height, p.At.y), p.Yaw, p.Scale);
			if (!p.Move.Type.empty()) world = world * MotionMatrix(p.Move, m_Time, true);
			const size_t first = m_Scene.Objects.size();
			m_VisualCache->AddModel(p.Model, 1.0f, 0, world, m_Scene, p.Reach);
			const float burn = l.Light < 0 ? 1.0f : std::max(m_LampBurn[static_cast<size_t>(l.Light)], 0.0f);
			for (size_t i = first; i < m_Scene.Objects.size(); ++i) m_Scene.Objects[i].Mat.Emissive *= burn;
		}
	}

	// The hour the light is of; a look without a day stays at its own.
	float HourNow() const { return m_FixedHour >= 0.0f ? m_FixedHour : m_DaySkies.empty() ? kStillHour : m_Content.Hand.Day.Hour(m_Game.DayTime); }

	void ClearFloors(IslandGrassGround& ground) const   // no grass on the floors of the look's own pieces
	{
		if (!m_HasLook) return;
		for (const DecorPiece& p : m_Look.Pieces)
			if (const auto it = m_Look.Clears.find(p.Model); it != m_Look.Clears.end()) ground.Clear(p.At, it->second * p.Scale, p.Yaw);
		for (const DecorPiece& p : ZipPieces())
			if (const auto it = m_Look.Clears.find(p.Model); it != m_Look.Clears.end()) ground.Clear(p.At, it->second * p.Scale, p.Yaw);
		for (const DecorPiece& p : ClayPieces(true))
			if (const auto it = m_Look.Clears.find(p.Model); it != m_Look.Clears.end()) ground.Clear(p.At, it->second * p.Scale, p.Yaw);
	}

	void BuildDecor(const std::vector<Placement>& placements)
	{
		if (!m_HasLook || !m_Solo.empty() || m_Blockout) return;
		IslandGrassGround ground(m_Content, *m_Ground.TerrainPtr, placements);
		ClearFloors(ground);
		size_t count = 0;
		for (const DecorPiece& p : PlaceDecor(m_Look, *m_Ground.TerrainPtr, m_Content.Island, [&](float x, float z) { return ground.InFootprint(x, z); }))
		{
			++count;
			if (!p.Ride.empty()) { m_YardWagon = p; m_YardLine.Set(p.Ride); continue; }
			if (m_Look.Solids.count(p.Model)) m_DecorSolid.push_back(p);
			if (m_Look.Lanterns.count(p.Model)) { m_Lanterns.push_back({ p }); continue; }   // (drawn every frame: its glass goes out)
			if (!p.Move.Type.empty()) m_Moving.push_back({ p.Model, ElementMatrix(glm::vec3(p.At.x, p.Height, p.At.y), p.Yaw, p.Scale), p.Move, 1.0f, true });
			else if (p.Spin != 0.0f)
			{
				Motion turn;
				turn.Type = "spin";
				turn.Axis = { 0.0f, 0.0f, 1.0f };
				turn.Rate = p.Spin;
				m_Moving.push_back({ p.Model, ElementMatrix(glm::vec3(p.At.x, p.Height, p.At.y), p.Yaw, p.Scale), turn, 1.0f, true });
			}
			else if (p.Needs.empty() && p.Until.empty()) AddDecor(p);
			else m_DecorWaiting.push_back(p);
		}
		for (const StoryProp& p : m_Story.Props)
			if (!p.Mine && p.From.empty() && m_Look.Solids.count(p.Model) && ElderOf(p.Id) < 0)   // (an old automaton gets up: ElderSolids)
			{
				DecorPiece solid;
				solid.Model = p.Model;
				solid.At = p.At;
				solid.Height = GroundAt(p.At) + p.Lift;
				solid.Yaw = p.Yaw;
				solid.Scale = p.Scale;
				m_DecorSolid.push_back(solid);
			}
		m_LampFirst = m_Scene.PointLights.size();
		m_LampBurn.assign(m_Look.Lights.size(), -1.0f);
		for (Lantern& lantern : m_Lanterns)   // the light that is its own
			for (size_t i = 0; i < m_Look.Lights.size(); ++i)
				if (glm::length(m_Look.Lights[i].At - lantern.Piece.At) < 1.0f) lantern.Light = static_cast<int>(i);
		m_LampHand.assign(m_Look.Lights.size(), -1);
		for (size_t k = 0; k < m_Content.Hours.Lanterns.size(); ++k)
			for (size_t i = 0; i < m_Look.Lights.size(); ++i)
				if (glm::length(m_Look.Lights[i].At - m_Content.Hours.Lanterns[k]) < 1.0f) m_LampHand[i] = static_cast<int>(k);
		LightLamps(0.0f);
		m_Scene.GrassLamps = m_Lamps;
		GB_CLIENT_INFO("Incremental: the look scatters {} pieces", count);
	}

	void BuildIsland()
	{
		const IslandDesc& desc = m_Content.Island;
		// what the ground costs (map v3: 461 samples a side against the v2's 321): built on the CPU, then uploaded
		const auto t0 = std::chrono::steady_clock::now();
		// (22-12: the meadow's crisp blade strokes, CrispMeadow, made in the background while the ground is built)
		GB::TerrainLayerTextures::Prefetch(GB::TerrainLayerTextures::Size(false, m_LookSet), m_LookSet);
		m_Ground = BuildIslandGround(desc);
		const auto t1 = std::chrono::steady_clock::now();
		m_TerrainGpu = std::make_unique<GB::TerrainGpu>(*m_Ground.TerrainPtr, m_LookSet, m_SaveLods);
		m_TerrainGpu->AddToScene(m_Scene);
		const auto t2 = std::chrono::steady_clock::now();

		// the sea: the engine's sea look (a longer swell, bluer) on the body BuildSea found, and the horizon beyond the map
		GB::WaterLook look = GB::DefaultWaterLook();
		look.Sea.ShallowColor = { desc.SeaShallow[0], desc.SeaShallow[1], desc.SeaShallow[2] };   // island.json "sea": turquoise cove
		look.Sea.DeepColor = { desc.SeaDeep[0], desc.SeaDeep[1], desc.SeaDeep[2] };               // deep sea blue
		look.Sea.Clarity = desc.SeaClarity;
		if (m_HasLook)
		{
			look.Sea.ShallowColor = m_Look.SeaShallow;
			look.Sea.DeepColor = m_Look.SeaDeep;
			look.Sea.Clarity = m_Look.SeaClarity;
			look.Sea.Foam = m_Look.SeaFoam;
			look.Sea.FoamWidth = m_Look.SeaFoamWidth;
			look.Sea.WaveHeight *= m_Look.SeaWaves;
			look.Sea.WindSea = m_Look.SeaWindSea;
			look.Sea.Lace = m_Look.SeaLace;
			look.Sea.Surf = m_Look.SeaSurf;
		}
		// the sea near the island on a fine grid (its waves move the vertices up to 120 m from the camera, which never leaves the map), the
		// horizon's coarse one from there on
		const GB::Heightmap& hm = m_Ground.TerrainPtr->GetHeightmap();
		const float margin = 125.0f;
		const glm::vec2 middle = 0.5f * (hm.GetMin() + hm.GetMax());
		const float seaSize = hm.GetMax().x - hm.GetMin().x + 2.0f * margin;
		if (look.Sea.Surf > 0.0f)   // (its waves come in to the shore: a finer grid, that knows how far the shore is)
		{
			const GB::ShoreField shore([this](float x, float z) { return m_Ground.TerrainPtr->GetHeight(x, z); }, desc.SeaLevel, hm.GetMin(), hm.GetMax());
			m_Sea = std::make_unique<GB::WaterSurface>(seaSize, 720u, shore, middle);
			for (float z = hm.GetMin().y; z < hm.GetMax().y; z += 2.0f)   // where the waves are heard: a place every 18 m of beach
				for (float x = hm.GetMin().x; x < hm.GetMax().x; x += 2.0f)
					if (const GB::ShoreSample at = shore.At(x, z); std::fabs(at.Distance) < 1.5f && at.Beach > 0.5f && m_Beaches.size() < 16 &&
						std::none_of(m_Beaches.begin(), m_Beaches.end(), [&](glm::vec2 b) { return glm::length(b - glm::vec2(x, z)) < 18.0f; })) m_Beaches.push_back({ x, z });
		}
		else
			m_Sea = std::make_unique<GB::WaterSurface>(seaSize, 400u);
		m_Sea->Position = { middle.x, desc.SeaLevel, middle.y };
		m_Sea->Params = look.Sea;
		m_Scene.Water.push_back(m_Sea.get());
		m_Horizon = GB::MakeSeaHorizonSurface(m_Ground.Water, hm.GetMin() - margin, hm.GetMax() + margin, 6000.0f, look);
		if (m_Horizon) m_Scene.Water.push_back(m_Horizon.get());
		if (m_Ground.Water.River())   // the stream (a look's) and the white water at the foot of its falls
		{
			look.River.ShallowColor = m_Look.StreamShallow;
			look.River.DeepColor = m_Look.StreamDeep;
			look.River.Clarity = m_Look.StreamClarity;
			look.River.Strands = 1.0f;
			m_Stream = GB::MakeRiverSurface(m_Ground.Water, look);
			m_Scene.Water.push_back(m_Stream.get());
			m_FallMist = std::make_unique<GB::WaterfallMist>(m_Ground.Water.River()->Falls, desc.Seed);
			m_FallMist->SetWind(m_Scene.Env.Wind);
			m_FallMist->AddToScene(m_Scene);
		}
		GB_CLIENT_INFO("Incremental: island of {} zones and {} paths, {} m at {} samples, heights {:.1f} .. {:.1f} m; ground built in {:.0f} ms, uploaded in {:.0f} ms",
			desc.Zones.size(), desc.Paths.size(), desc.Size, desc.Resolution, hm.GetMinHeight(), hm.GetMaxHeight(), std::chrono::duration<double, std::milli>(t1 - t0).count(),
			std::chrono::duration<double, std::milli>(t2 - t1).count());
	}

	// What the renderer leaves out because nobody would see it (GB::ScenePerformance): the same picture with a part of the work.
	// The light that bounces (GB::LightField): made here for the island as it stands, and again beside the game when something is built or a tree
	// falls. `none`: --nobounce, to compare.
	void BuildLightField(bool none)
	{
		if (none || !m_HasLook || !m_Solo.empty() || (m_Look.FieldSky <= 0.0f && m_Look.FieldBounce <= 0.0f)) return;
		const auto t0 = std::chrono::steady_clock::now();
		const bool mine = InMine();
		if (!mine) UpdateSceneObjects();
		m_FieldGround = std::make_shared<const GB::LightVolume>(FieldGround());
		KeepFieldObjects();
		const auto t1 = std::chrono::steady_clock::now();
		const GB::LightFieldSettings still = FieldSettings(true);
		m_Field.Light(-still.SunWay, still.Sun, still.Sky);   // (the look's own, if it has no day)
		ApplyHour();
		m_Field.SkyAmount = m_Look.FieldSky;
		m_Field.BounceAmount = m_Look.FieldBounce;
		m_Field.Show(GB::BakeLightFieldDay(FieldVolume(*m_FieldGround, m_FieldObjects), FieldSettings(true), FieldWays()));
		m_FieldObjects.clear();
		m_Scene.Field = &m_Field;
		m_FieldStamp = FieldStamp();
		const auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
		GB_CLIENT_INFO("Incremental: the bounced light at {} x {} places in {:.0f} ms (and {:.0f} for the ground)", m_Field.Data().Width, m_Field.Data().Depth, ms(t1, std::chrono::steady_clock::now()), ms(t0, t1));
	}

	GB::LightFieldSettings FieldSettings(bool parallel) const
	{
		GB::LightFieldSettings s;
		const float az = glm::radians(m_Look.SunAzimuth), el = glm::radians(m_Look.SunElevation);   // (the look's: the ruins change the scene's)
		s.SunWay = -glm::vec3(std::sin(az) * std::cos(el), std::sin(el), std::cos(az) * std::cos(el));
		s.Sun = m_Look.SunColor * m_Look.SunIntensity;
		s.Sky = (m_SkyMap ? m_SkyMap->GetSkyMean() * m_SkyMap->Exposure : glm::mix(m_Look.SkyHorizon, m_Look.SkyTop, 0.5f)) * m_Look.Ambient;
		s.Parallel = parallel;
		return s;
	}

	// The suns it is worked out for: those of the day's hours (the look's own alone, if it has no day).
	std::vector<glm::vec3> FieldWays() const
	{
		std::vector<glm::vec3> ways;
		if (!m_DaySkies.empty()) for (const float h : m_Look.Day.Bounce) ways.push_back(-m_Look.Day.At(m_Content.Hand.Day, m_Content.Hand.Day.Seconds(h)).SunWay);
		if (ways.empty()) ways.push_back(FieldSettings(true).SunWay);
		return ways;
	}

	// The ground alone, in cubes: it does not change.
	GB::LightVolume FieldGround() const
	{
		GB::LightVolume::Desc d;
		const GB::Heightmap& hm = m_Ground.TerrainPtr->GetHeightmap();
		glm::vec2 lo(1e9f), hi(-1e9f);
		for (const glm::vec2& c : m_Content.Island.Coast) { lo = glm::min(lo, PlanToWorld(c)); hi = glm::max(hi, PlanToWorld(c)); }
		d.Min = glm::max(lo - 16.0f, hm.GetMin());
		d.Max = glm::min(hi + 16.0f, hm.GetMax());
		d.SeaLevel = m_Content.Island.SeaLevel;
		const GB::Terrain* ground = m_Ground.TerrainPtr.get();   // (it lives longer than m_FieldNext)
		d.Height = [ground](float x, float z) { return ground->GetHeight(x, z); };
		d.Colour = [](float, float) { return glm::vec3(0.34f, 0.25f, 0.16f); };   // (dry earth, sand and straw: near enough one another for a bounce)
		return GB::LightVolume(d);
	}

	// What is drawn now, kept until the light is made: another thread reads it, and only this one may let go of a mesh.
	void KeepFieldObjects()
	{
		m_FieldObjects.assign(m_Scene.Objects.begin() + static_cast<std::ptrdiff_t>(std::min(m_TerrainObjects, m_Scene.Objects.size())), m_Scene.Objects.end());
		std::erase_if(m_FieldObjects, [](const GB::RenderObject& o) { return o.JointMatrices != nullptr; });   // (people walk: no light is baked round them)
	}
	static GB::LightVolume FieldVolume(const GB::LightVolume& ground, const std::vector<GB::RenderObject>& objects)
	{
		GB::LightVolume volume = ground;
		for (const GB::RenderObject& o : objects) volume.Add(o);
		return volume;
	}

	// What changes the light: what is built and the trees that stand.
	size_t FieldStamp() const
	{
		size_t h = 1469598103u;
		const auto add = [&](size_t v) { h = (h ^ v) * 1099511628211ull; };
		for (const SiteInstance& s : m_Game.Sites) add(s.Built ? 1u : 0u);
		for (const NodeInstance& n : m_Game.Nodes) if (n.Rule && n.Rule->Plant) add(n.State == NodeState::Standing ? 1u : 0u);
		return h;
	}

	void UpdateLightField(float dt)
	{
		if (!m_Scene.Field) return;
		m_Field.Step(dt);
		if (m_FieldNext.valid())
		{
			if (m_FieldNext.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
			m_Field.Show(m_FieldNext.get(), 2.0f);
			m_FieldObjects.clear();
			m_FieldRest = 12.0f;
			m_Telemetry.Event("light_field");
			GB_CLIENT_INFO("Incremental: the bounced light again, for what was built or felled");
			return;
		}
		if ((m_FieldRest -= dt) > 0.0f) return;
		if (const size_t now = FieldStamp(); now != m_FieldStamp)
		{
			m_FieldStamp = now;
			m_Telemetry.Event("light_field_begins");
			KeepFieldObjects();
			m_FieldNext = std::async(std::launch::async, [ground = m_FieldGround, objects = &m_FieldObjects, settings = FieldSettings(false), ways = FieldWays()] { return GB::BakeLightFieldDay(FieldVolume(*ground, *objects), settings, ways); });
		}
	}

	void SetSavings(const std::string& which)
	{
		GB::ScenePerformance save;
		save.Tight = which.find("tight") != std::string::npos;
		save.KeepShadows = which.find("shadows") != std::string::npos;
		if (m_SaveLods) { save.LodPixels = 0.3f; save.LodTexels = 0.4f; }
		m_Mine.Scene().Performance = save;   // (the gallery has no hills: its walls are its own meshes)
		if (which.find("occlusion") != std::string::npos)
		{
			const auto t0 = std::chrono::steady_clock::now();
			const GB::Heightmap& hm = m_Ground.TerrainPtr->GetHeightmap();
			m_Occluder = GB::GroundOccluder::Under([this](float x, float z) { return m_Ground.TerrainPtr->GetHeight(x, z) - 0.02f; }, hm.GetMin(), hm.GetMax(), 1.5f, 0.5f * hm.GetSpacing());
			save.Occluder = &m_Occluder;
			GB_CLIENT_INFO("Incremental: the ground hides what is behind it ({} points a side) in {:.0f} ms", m_Occluder.Points, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
		}
		m_Scene.Performance = save;
	}

	float GroundAt(glm::vec2 xz) const { if (m_MineShape.Contains(xz)) return m_MineShape.Floor(m_MineShape.Plan(xz)); return m_Ground.TerrainPtr->GetHeight(xz.x, xz.y); }

	// 22-12: the 3D grass over the meadow (IslandGrass.h), one field for the whole island; its quality from --grass= and the pause menu's G
	void BuildGrass(const std::string& quality)
	{
		m_GrassQuality = ParseGrassQuality(quality);
		if (!m_Solo.empty() || m_Blockout) return;   // (the validation captures: the element alone, the ground alone)
		const auto t0 = std::chrono::steady_clock::now();
		const auto grassGround = std::make_shared<IslandGrassGround>(m_Content, *m_Ground.TerrainPtr, m_Placements);
		ClearFloors(*grassGround);
		m_GrassGround = grassGround;
		m_Grass = std::make_unique<GB::GrassField>(GrassParamsOf(m_GrassQuality));
		m_GrassGpu = std::make_unique<GB::GrassGpu>(*m_Grass);
		m_Scene.Grass.push_back(m_GrassGpu.get());
		GrowLawn();
		GB_CLIENT_INFO("Incremental: grass {} ({} blades in {} chunks) in {:.0f} ms", GrassQualityName(m_GrassQuality), m_Grass->GetBladeCount(),
			m_Grass->GetChunks().size(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
	}

	void GrowLawn()   // the dense lawn is there only while it is chosen
	{
		m_Scene.Lawns.clear();
		if (m_GrassQuality != GrassQuality::Ultra) { m_Lawn.reset(); return; }
		if (!m_Lawn) m_Lawn = std::make_unique<GB::LawnGpu>(MakeIslandLawnParams(m_GrassGround));
		m_Scene.Lawns.push_back(m_Lawn.get());
	}

	GB::GrassParams GrassParamsOf(GrassQuality quality) const
	{
		GB::GrassParams params = MakeIslandGrassParams(m_GrassGround, quality);
		if (m_HasLook)
		{
			params.BaseColor = m_Look.GrassBase;
			params.TipColor = m_Look.GrassTip;
			params.DryColor = m_Look.GrassDry;
			params.Height *= m_Look.GrassHeight;
		}
		return params;
	}

	void SetGrassQuality(GrassQuality quality)
	{
		m_GrassQuality = quality;
		m_Telemetry.Event("grass", GrassQualityName(quality));
		if (!m_Grass) return;
		m_Grass->Params = GrassParamsOf(quality);
		m_Grass->Regrow();
		GrowLawn();
	}

	// The stakes of a site: pile_marker scaled to the footprint's longer side, but never more than kMaxStakes (the house's 12 m plot gave a ring of
	// rocks five times their size). The data test measures them the same way.
	static constexpr float kMaxStakes = 2.0f;
	static float StakesScale(const Element& e) { return std::min(std::max(e.Footprint.x, e.Footprint.y) / 2.4f, kMaxStakes); }

	// A built element that a later goal's building, also built, has replaced on its spot (the house's F1 once F2 is built): not drawn.
	bool ReplacedNow(const std::string& element) const
	{
		for (const Goal& g : m_Content.Econ.Goals)
			if (g.Replaces == element && m_Game.Built(g.Id)) return true;
		return false;
	}

	// Whether the loop owns this element (a node, a goal's site or a home pile): drawn every frame from the game's state.
	bool IsInteractive(const std::string& element) const
	{
		if (m_Content.Hand.FindNode(element) || element == "log_pile" || element == "plank_pile" || element == m_Content.Econ.SaleElement) return true;
		if (m_Content.Econ.FindStall(element)) return true;
		if (element == m_Content.Econ.PostElement) return true;   // the small chargers: drawn from the game's state
		if (m_Content.Hand.FindFurniture(element)) return true;   // the house's furniture: at its spot once bought (UpdateSceneObjects)
		if (element == m_Content.Hand.Garden.Element) return true;   // the garden's beds: the frame once taken, stakes before (AddGarden)
		for (const Goal& g : m_Content.Econ.Goals) if (g.Unlocks == element || g.Replaces == element) return true;
		return false;
	}

	void BuildElements(const std::string& dir, const std::string& solo, int stress)
	{
		const std::string error = GB::LoadVisualsFile(dir + "/visuals_incremental.json", m_Visuals);
		if (!error.empty())
			GB_CLIENT_ERROR("Incremental: visuals_incremental.json: {}", error);
		ApplyLookVisuals(dir);
		m_VisualCache = std::make_unique<GB::VisualCache>(m_Visuals);
		m_VisualCache->AssetDir = std::string(GB_ASSET_DIR);
		m_VisualCache->Refine = m_SaveLods;
		if (m_SaveLods)
		{
			const auto t0 = std::chrono::steady_clock::now();
			m_VisualCache->PrepareKits();
			GB_CLIENT_INFO("Incremental: the lighter versions of the models in {:.0f} ms", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
		}
		if (const std::string cerr = LoadColliders(dir + "/colliders.json", m_Colliders); !cerr.empty())
			GB_CLIENT_ERROR("Incremental: colliders.json: {}", cerr);
		if (m_HasLook) ApplyLookSolids(m_Look, m_Colliders);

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
					m_PassPieces.push_back({ e, pos, p.Yaw, hito, p.Element == "pass_step" ? stepCount[p.Hito]++ : -1, 0, hito < 0 ? p.Hito : std::string() });
					++placed;
					continue;
				}
			}
			// the automatons' station and the bed stand whole: the bots come out of it and charge in it, the bed is slept in (block 3), though
			// no goal builds them
			if (m_Solo.empty() && e->Site && !IsInteractive(p.Element) && p.Element != m_Content.Hand.BotHome && p.Element != m_Content.Hand.BedElement)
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
					const glm::mat4 world = ElementMatrix(glm::vec3(p.X, GroundAt({ p.X, p.Z }), p.Z), p.Yaw, StakesScale(*e));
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
				if (m_Content.Econ.FindStall(p.Element)) m_Piles.push_back({ e, pos, p.Yaw, "", 1, true, p.Element });
				// an element a goal replaces stands until that goal is built, unless it is itself a goal's building (the house's F1: its site
				// draws it once built, until F2 replaces it)
				bool built = false;
				for (const Goal& g : m_Content.Econ.Goals) built |= g.Unlocks == p.Element;
				for (const Goal& g : m_Content.Econ.Goals)
					if (g.Replaces == p.Element && !built) m_Replaced.push_back({ e, pos, p.Yaw, g.Id });
				++placed;
				continue;
			}
			if (m_Solo.empty() && p.Element == m_Content.Hand.BedElement && !m_Content.Hand.FurnitureList.empty())
			{
				// the bed's placement: aimed at and slept in; what stands there is the house's furniture at its spot (the pallet, the straw bed)
				m_Placed.push_back({ e, pos, p.Scale, p.Yaw });
				++placed;
				continue;
			}
			glm::mat4 world = ElementMatrix(pos, p.Yaw, p.Scale);
			if (m_HasLook && m_Look.Tilts.count(p.Element)) TiltTo(world, m_Ground.TerrainPtr->GetHeightmap().GetNormal(p.X, p.Z));
			for (const ElementPart& part : e->Parts)
			{
				const glm::mat4 at = PartMatrix(world, part);
				const float fill = p.Fill >= 0.0f ? p.Fill : part.Fill;
				if (!part.Move.Type.empty())
				{
					m_Moving.push_back({ part.Model, at, part.Move, fill, true });
					continue;
				}
				if (!m_VisualCache->AddModel(part.Model, fill, VariantAt(at), at, m_Scene))
					GB_CLIENT_WARN("Incremental: model '{}' of {} is not in visuals_incremental.json", part.Model, e->Id);
			}
			m_Placed.push_back({ e, pos, p.Scale, p.Yaw });
			if (p.Element == m_Content.Hand.BotHome) m_StationBase = pos.y;
			++placed;
		}
		for (PassPiece& piece : m_PassPieces)
			if (piece.Step >= 0 && piece.Hito >= 0) piece.Steps = stepCount[m_Game.Hitos[static_cast<size_t>(piece.Hito)].Def->Id];
		if (m_Solo.empty()) m_FlumeRun = BuildFlumeRun(m_Content, [&](float x, float z) { return GroundAt({ x, z }); });
		if (m_Solo.empty())
		{
			m_FlumeWay = FlumeRideLine(m_FlumeRun);
			m_ZipWay = m_HasLook ? ZipRideLine(m_Content.Rides, [&](float x, float z) { return GroundAt({ x, z }); }) : RideLine{};
		}
		if (!m_Solo.empty()) m_Game.Data = &m_Content;   // (an element alone: no loop is started, but its rules are read)
		if (m_Solo.empty()) m_Placements = placements;   // what the player bumps into follows them (UpdateObstacles)
		BuildDecor(placements);
		if (m_Solo.empty() && m_Game.Nav)   // the automatons walk round what stands in their way for good
		{
			std::vector<GB::SolidObstacle> solids;
			if (m_HasLook) AddDecorSolids(m_Look, m_DecorSolid, [](const std::string&) { return true; }, solids);
			if (m_HasLook) AddDecorSolids(m_Look, ElderSolids(true), [](const std::string&) { return true; }, solids);
			if (m_HasLook) AddDecorSolids(m_Look, ClayPieces(true), [](const std::string&) { return true; }, solids);
			if (m_HasLook) AddDecorSolids(m_Look, ZipPieces(), [](const std::string&) { return true; }, solids);
			AddScenerySolids(m_Content, placements, m_Colliders, [this](float x, float z) { return GroundAt({ x, z }); }, solids);
			m_Game.Nav->SetSolids(solids);
		}
		if (m_Blockout)
		{
			// --blockout: the ground and the sea alone
			m_Scene.Objects.resize(m_TerrainObjects);
			m_Moving.clear();
		}
		m_StaticObjects = m_Scene.Objects.size();
		m_Scene.Performance.StaticObjects = m_StaticObjects;   // (UpdateSceneObjects keeps them as they are)
		m_Scene.Performance.StaticStamp = 1;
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
		if (state.rfind("mine", 0) == 0 && ApplyMineState(state)) return;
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
				case 5: n.State = NodeState::Young; n.Timer = n.Rule->YoungSeconds * 0.5f; break;
				default: break;
				}
			}
			g.Me().CarriedLogs = 1;
			if (state == "sawing") { g.Owned.insert("axe"); g.Owned.insert("hand_saw"); g.Me().ToolId = "hand_saw"; g.Me().CarriedLogs = 0; }
		}
		else if (state.rfind("fish", 0) == 0 || state.rfind("lantern_hand", 0) == 0 || state.rfind("esparto", 0) == 0)
		{
			// the sickle, the lantern and the rod: the house's third phase stands and the forest's pass is open
			for (SiteInstance& st : g.Sites)
			{
				st.Built = true;
				st.Delivered = st.Target->Amount;
				for (const auto& [res, n] : st.Target->Materials) st.Given[res] = n;
				if (st.Target->Id == "house3") break;
			}
			if (const int h1 = g.HitoIndex("hito1"); h1 >= 0) { g.Hitos[static_cast<size_t>(h1)].Paid = g.Hitos[static_cast<size_t>(h1)].Open = true; g.HitosOpened = 1; }
			for (const char* tool : { "axe", "hand_saw", "sickle", "lantern", "rod" }) g.Owned.insert(tool);
			if (state == "esparto_bench") g.Owned.erase("lantern"), g.Owned.erase("rod");
			g.StepsDone = 20;
			g.Stock["coin"] = 52000;
			g.Stock["esparto"] = state == "esparto_bench" ? 7 : 0;
			const bool esparto = state.rfind("esparto", 0) == 0;
			g.Me().LightOn = !esparto && state.find("day") == std::string::npos;
			g.Me().ToolId = esparto ? "sickle" : state.rfind("fish", 0) == 0 ? "rod" : "axe";
			glm::vec2 eye = PlanToWorld({ 6.6f, -5.4f }), to = PlanToWorld({ 6.4f, -11.0f });
			float pitch = -17.0f;
			if (state.find("pool") != std::string::npos) { eye = PlanToWorld({ -26.6f, 61.6f }); to = m_Content.Fishing.Waters[1].At; pitch = -24.0f; }
			if (esparto)
			{
				glm::vec2 at(0.0f);
				if (state == "esparto_bench") { for (const SiteInstance& st : g.Sites) if (st.Target->Id == "workbench") at = st.At; }
				else for (const NodeInstance& n : g.Nodes) if (n.Element == "esparto") { at = n.At; break; }
				to = at;
				eye = at + glm::vec2(0.3f, 2.0f);
				pitch = -30.0f;
				if (state == "esparto_cut") for (NodeInstance& n : g.Nodes) if (n.Element == "esparto" && glm::length(n.At - at) < 1.2f) { n.State = glm::length(n.At - at) < 0.1f ? NodeState::Stump : NodeState::Young; }
			}
			FishingCast& fs = g.Me().Rod;
			if (state.find("fight") != std::string::npos || state.find("bite") != std::string::npos || state.find("wait") != std::string::npos)
			{
				fs.Water = state.find("pool") != std::string::npos ? 1 : 0;
				fs.At = to;
				fs.Fish = m_Content.Fishing.Fish.front().Id;
				fs.Phase = state.find("fight") != std::string::npos ? FishingPhase::Fighting : state.find("bite") != std::string::npos ? FishingPhase::Biting : FishingPhase::Waiting;
				fs.Until = fs.PullUntil = 1e6f;
				fs.Line = 0.7f;
				fs.Tension = 0.6f;
				fs.Pulling = true;
			}
			if (const size_t cut = state.find("fish_caught_"); cut == 0)
			{
				const std::string kind = "fish_" + state.substr(12, state.find('_', 12) - 12);
				if (const FishDef* f = m_Content.Fishing.Find(kind)) { m_CatchModel = f->Model; m_CatchAge = -1000.0f; }
			}
			if (!m_FixedCamera)
			{
				const glm::vec2 d = to - eye;
				m_Yaw = std::atan2(-d.x, -d.y);
				m_Pitch = glm::radians(pitch);
				m_Player.SetPosition(m_World, eye.x, eye.y, m_Yaw);
			}
		}
		else if (state == "skills" || state == "skills_charge" || state == "skills_weak" || state == "copper" || state == "tiers")
		{
			// the gestures, the skills and the tiers: the house's third phase stands and the forest's pass is open
			for (SiteInstance& st : g.Sites)
			{
				st.Built = true;
				st.Delivered = st.Target->Amount;
				for (const auto& [res, n] : st.Target->Materials) st.Given[res] = n;
				if (st.Target->Id == "house3") break;
			}
			if (const int h1 = g.HitoIndex("hito1"); h1 >= 0) { g.Hitos[static_cast<size_t>(h1)].Paid = g.Hitos[static_cast<size_t>(h1)].Open = true; g.HitosOpened = 1; }
			for (const char* tool : { "axe", "hand_saw" }) g.Owned.insert(tool);
			g.Me().ToolId = "axe";
			g.StepsDone = 20;
			g.Tiers["axe"] = 1;
			g.Stock["coin"] = 52000;
			g.Stock["native_copper"] = state == "tiers" ? 24 : 6;
			g.Me().SkillClock = { { "whistle", 8.0f }, { "eye", state == "skills_weak" ? 2.0f : 40.0f } };
			if (state == "skills_charge") { m_Charge = 0.7f; m_HoldRight = true; }
			const std::string near = state == "skills_weak" ? "stone_rock" : state == "copper" ? "copper_vein" : "pine";
			if (!m_FixedCamera)
			{
				glm::vec2 at(0.0f), from(0.0f, 2.2f);
				if (state == "tiers") { for (const SiteInstance& st : g.Sites) if (st.Target->Id == "workbench") at = st.At; }
				else for (const NodeInstance& n : g.Nodes)
					if (n.Element == near && n.State == NodeState::Standing && n.Zone == (near == "pine" ? "pinar" : "cantera"))
					{
						at = n.At;
						from = 1.7f * glm::normalize(PlanToWorld({ m_Content.Island.SpawnX, m_Content.Island.SpawnY }) - n.At);
						if (near != "pine") from = 2.7f * glm::normalize(PlanToWorld({ 41.0f, 24.0f }) - n.At);
						break;
					}
				const glm::vec2 eye = at + from;
				m_Yaw = std::atan2(from.x, from.y);
				m_Pitch = std::atan2(GroundAt(at) + (near == "pine" ? 1.3f : 0.6f) - GroundAt(eye) - 1.7f, glm::length(from));
				UpdateObstacles();
				m_Player.SetPosition(m_World, eye.x, eye.y, m_Yaw);
			}
		}
		else if (state.rfind("clay", 0) == 0)
		{
			// the clay of the vega (clay.json): clay_ruin, the kiln as it was found; clay_load, rebuilt and half full; clay_fire, burning; clay_ready, to be
			// opened; clay_works, with all its tiles build and the potter; clay_pit, the pit; claytab, the tab of the automation
			for (SiteInstance& st : g.Sites)
			{
				st.Built = true;
				st.Delivered = st.Target->Amount;
				for (const auto& [res, n] : st.Target->Materials) st.Given[res] = n;
				if (st.Target->Id == "log_flume") break;
			}
			for (HitoInstance& h : g.Hitos) if (h.Def->Id == "hito1") { h.Paid = h.Open = true; g.HitosOpened = 1; }
			for (const char* tool : { "axe", "hand_saw" }) g.Owned.insert(tool);
			g.Me().ToolId = "hands";
			g.StepsDone = 24;
			g.Stock["coin"] = 420000;
			g.Stock["stone"] = 160;
			g.Stock["log"] = 12;
			ClayState& k = g.Clay;
			k.Built = state != "clay_ruin";
			if (state == "clay_load") { k.Loaded = 8; g.Stock["tile"] = 10; g.Me().Carried["clay"] = 3; }
			if (state == "clay_fire") { k.Burning = 12; k.Left = 30.0f; k.Loaded = 6; }
			if (state == "clay_ready") { k.Ready = 12; k.Cooling = 18.0f; }
			if (state == "clay_works" || state == "claytab")
			{
				for (const ClayWork& w : m_Content.Clay.Works) k.Works.insert(w.Id);
				k.Burning = 24;
				k.Left = 30.0f;
				g.Stock["tile"] = 40;
				for (BedInstance& b : g.Beds) { b.Owned = true; b.Crop = "veg_tomato"; b.Grown = 60.0f; }
				g.BuyBot("potter");
				if (!g.Bots.empty()) g.Bots.back().At = m_Content.Clay.Front + glm::vec2(0.6f, -2.6f);
			}
			if (state == "claytab") { m_Panel = true; m_PanelTab = 1; g.Stock["coin"] = 420000; }
			if (!m_FixedCamera)
			{
				glm::vec2 at = m_Content.Clay.KilnAt, from = m_Content.Clay.Front - at;
				from = 3.1f * glm::normalize(from + glm::vec2(0.35f, 0.0f));
				if (state == "clay_pit") for (const NodeInstance& n : g.Nodes) if (n.Element == m_Content.Clay.Node) { at = n.At; from = glm::vec2(0.4f, 2.4f); }
				const glm::vec2 stand = at + from;
				m_Yaw = std::atan2(from.x, from.y);
				m_Pitch = std::atan2(GroundAt(at) + (state == "clay_pit" ? 0.2f : 1.0f) - GroundAt(stand) - 1.7f, glm::length(from));
				UpdateObstacles();
				m_Player.SetPosition(m_World, stand.x, stand.y, m_Yaw);
			}
		}
		else if (state.rfind("zip", 0) == 0 || state.rfind("ride", 0) == 0)
		{
			// the ways down (rides.json): zip_old, the tower before its cable is bought; zip, with it; zip_go:<share>, ride:<share>, on the zip line or on a log
			// in the flume, that share of the way done (0 .. 1)
			for (SiteInstance& st : g.Sites)
			{
				st.Built = true;
				st.Delivered = st.Target->Amount;
				for (const auto& [res, n] : st.Target->Materials) st.Given[res] = n;
				if (st.Target->Id == "house4") break;
			}
			for (HitoInstance& h : g.Hitos) if (h.Def->Id == "hito1") { h.Paid = h.Open = true; g.HitosOpened = 1; }
			for (const char* tool : { "axe", "hand_saw", "pick" }) g.Owned.insert(tool);
			g.Me().ToolId = "hands";
			g.StepsDone = 24;
			g.Stock["coin"] = 520000;
			g.Stock["iron_ore"] = 46;
			g.ZipBuilt = state != "zip_old";
			const size_t cut = state.find(':');
			if (cut != std::string::npos)
			{
				const bool zip = state[0] == 'z';
				g.Me().Carried[zip ? "iron_ore" : "stone"] = 6;
				if (!zip) g.Floating = { 2.0f, 5.0f };
				StartRide(zip ? Ride::Kind::Zip : Ride::Kind::Flume);
				const float share = std::clamp(static_cast<float>(std::atof(state.c_str() + cut + 1)), 0.0f, 0.99f);
				for (int k = 0; k < 4000 && m_Ride.On() && m_Ride.Now != Ride::Phase::Leave && (m_Ride.Now == Ride::Phase::Board || m_Ride.Share() < share); ++k) m_Ride.Step(0.01f);
				m_Yaw = m_Ride.Yaw();
				m_Pitch = zip ? 0.02f : -0.22f;
				m_RideStaged = true;
			}
			else if (!m_FixedCamera)
			{
				const glm::vec2 at = m_Content.Rides.Posts.front().At, stand = at + glm::vec2(1.4f, -3.4f), look = at - stand;
				m_Yaw = std::atan2(-look.x, -look.y);
				m_Pitch = 0.12f;
				UpdateObstacles();
				m_Player.SetPosition(m_World, stand.x, stand.y, m_Yaw);
			}
		}
		else if (state == "box_old" || state == "box")
		{
			// the forest's small sale box: box_old, its stakes with the coins to set it up; box, set up, six logs in the arms
			for (SiteInstance& st : g.Sites)
			{
				st.Built = true;
				st.Delivered = st.Target->Amount;
				for (const auto& [res, n] : st.Target->Materials) st.Given[res] = n;
				if (st.Target->Id == "house3") break;
			}
			for (HitoInstance& h : g.Hitos) if (h.Def->Id == "hito1") { h.Paid = h.Open = true; g.HitosOpened = 1; }
			for (const char* tool : { "axe", "hand_saw", "pick" }) g.Owned.insert(tool);
			g.Me().ToolId = "axe";
			g.StepsDone = 24;
			g.Stock["coin"] = 64000;
			g.Stock["plank"] = 85;
			if (state == "box") { g.Boxes.insert("forest_box"); g.Me().Carried["log"] = 6; }
			UpdateObstacles();
			for (const Placement& p : m_Content.Layout)
				if (p.Element == "forest_box" && !m_FixedCamera)
				{
					const glm::vec2 front(std::sin(glm::radians(p.Yaw)), std::cos(glm::radians(p.Yaw)));
					m_Yaw = std::atan2(front.x, front.y);
					m_Pitch = -0.22f;
					m_Player.SetPosition(m_World, p.X + front.x * 2.1f, p.Z + front.y * 2.1f, m_Yaw);
				}
		}
		else if (state.rfind("joinery", 0) == 0 || state == "gardener")
		{
			// joinery, the carpenter's bench of the house, to begin a piece; joinery_chair, joinery_table, joinery_chest, one half made; joinery_done, with the
			// furniture kept beside it; gardener, the automaton of the vega at its beds
			for (SiteInstance& st : g.Sites)
			{
				st.Built = true;
				st.Delivered = st.Target->Amount;
				for (const auto& [res, n] : st.Target->Materials) st.Given[res] = n;
				if (st.Target->Id == (state == "gardener" ? "log_flume" : "house4")) break;
			}
			for (HitoInstance& h : g.Hitos) if (h.Def->Id == "hito1") { h.Paid = h.Open = true; g.HitosOpened = 1; }
			for (const char* tool : { "axe", "hand_saw", "pick" }) g.Owned.insert(tool);
			g.Me().ToolId = "hands";
			g.StepsDone = 25;
			g.Stock["coin"] = 640000;
			g.Stock["planed"] = 64;
			g.Stock["tile"] = 18;
			g.Stock["native_copper"] = 9;
			glm::vec2 at(0.0f), from(0.3f, 2.0f);
			float yaw = 0.0f;
			g.CarpenterBench(at, yaw);
			const size_t cut = state.find('_');
			if (cut != std::string::npos && state != "joinery_done")
			{
				g.Carpentry.Choice = state.substr(cut + 1);
				g.Carve();
				g.Carpentry.Joined = g.DesignNow()->Joints / 2;
				g.Carpentry.Used = true;
				g.Carpentry.Wait = 0.0f;
			}
			if (state == "joinery_done")
			{
				for (const FurnitureDesign& f : m_Content.Carpentry.Designs) g.Stock[f.Id] = 2;
				at += glm::vec2(0.1f, 3.4f);
				from = glm::vec2(0.5f, -2.5f);
			}
			if (state == "gardener")
			{
				int k = 0;
				for (BedInstance& b : g.Beds) { b.Owned = true; b.Crop = b.Choice = m_Content.Hand.Garden.Crops[static_cast<size_t>(k++ % 3)].Id; b.Grown = 60.0f; }
				g.Beds[1].Ready = 3;
				g.BuyBot("gardener");
				const glm::vec2 bed = g.Beds[1].At;
				if (!g.Bots.empty())
				{
					Bot& b = g.Bots.back();
					b.At = b.Last = bed + glm::vec2(1.15f, 0.0f);
					b.Yaw = -glm::half_pi<float>();
					b.Task = BotTask::Work;
					b.Target = 1;
					b.Timer = -1000.0f;   // (it stays at it for the capture)
				}
				at = bed + glm::vec2(1.0f, 0.0f);
				from = glm::vec2(1.9f, 1.7f);
			}
			if (!m_FixedCamera)
			{
				const glm::vec2 stand = at + from;
				m_Yaw = std::atan2(from.x, from.y);
				m_Pitch = std::atan2(GroundAt(at) + 0.9f - GroundAt(stand) - 1.7f, glm::length(from));
				UpdateObstacles();
				m_Player.SetPosition(m_World, stand.x, stand.y, m_Yaw);
			}
		}
		else if (state.rfind("elder", 0) == 0)
		{
			// the old automatons (elders.json): elder_<id>, at its post; eldersit_<id>, as it was found; eldereyes_<id>, just mended; elderpart_<id>, what it lacks
			for (SiteInstance& st : g.Sites)
			{
				st.Built = true;
				st.Delivered = st.Target->Amount;
				for (const auto& [res, n] : st.Target->Materials) st.Given[res] = n;
				if (st.Target->Id == "house4") break;
			}
			for (HitoInstance& h : g.Hitos) if (h.Def->Id == "hito1") { h.Paid = h.Open = true; g.HitosOpened = 1; }
			for (const char* tool : { "axe", "hand_saw", "pick" }) g.Owned.insert(tool);
			g.Me().ToolId = "hands";
			g.StepsDone = 24;
			g.Elders.Wrench = true;
			if (state == "eldertab") { m_Panel = true; m_PanelTab = 1; g.Elders.Awake = { "tomeu", "xisca" }; }
			g.Stock["coin"] = 420000;
			g.Stock["native_copper"] = 30;
			const std::string kind = state.substr(0, state.find('_')), id = state.find('_') == std::string::npos ? "tomeu" : state.substr(state.find('_') + 1);
			const int k = m_Content.Elders.Find(id);
			if (k >= 0)
			{
				const ElderDef& d = m_Content.Elders.List[static_cast<size_t>(k)];
				const StoryProp* p = m_Story.FindProp(d.Prop);
				if (kind != "elderpart") g.Elders.Parts.insert(id);
				if (kind == "elder" || kind == "eldereyes" || kind == "eldermend") g.Elders.Awake.insert(id);
				if (kind == "eldertell") { m_StagedTell = k; g.Elders.Awake.insert(id); }
				if (kind == "eldereyes" || kind == "eldermend") { m_ElderStaged = k; m_StagedMending = kind == "eldermend"; }
				if (!m_FixedCamera && p)
				{
					const bool atPost = kind == "elder" || kind == "eldertell";
					const glm::vec2 at = atPost ? d.PostAt : kind == "elderpart" ? d.PartAt : p->At;
					const float yaw = glm::radians(atPost ? d.PostYaw + (d.Does == "hammer" ? 70.0f : 18.0f) : kind == "elderpart" ? d.PartYaw : p->Yaw + 14.0f);
					glm::vec2 from{ 0.0f };
					for (const float round : { 0.0f, 0.9f, -0.9f, 1.7f, -1.7f, 2.5f })   // (the keeper looks out over the cliff: from its side then)
					{
						from = (kind == "elderpart" ? 1.5f : 2.3f) * glm::vec2(std::sin(yaw + round), std::cos(yaw + round));
						if (std::fabs(GroundAt(at + from) - GroundAt(at)) < 0.8f) break;
					}
					const glm::vec2 stand = at + from;
					m_Yaw = std::atan2(from.x, from.y);
					m_Pitch = std::atan2(GroundAt(at) + (atPost ? 1.25f : kind == "elderpart" ? 0.1f : 0.8f) - GroundAt(stand) - 1.7f, glm::length(from));
					GB_CLIENT_INFO("Incremental: {}: at plan {:.2f} {:.2f}, ground {:.2f}; seen from {:.2f} {:.2f}, ground {:.2f}", state, at.x, -at.y, GroundAt(at), stand.x, -stand.y, GroundAt(stand));
					UpdateObstacles();
					m_Player.SetPosition(m_World, stand.x, stand.y, m_Yaw);
				}
			}
		}
		else if (state == "slots")
		{
			// the tool slots and "qué ganas" (the director 2026-12-22): the workbench built, the hand and the axe owned, the axe in hand;
			// the goal is the improved bench, its gain under the goal's bar
			if (!g.Sites.empty()) { g.Sites[0].Built = true; g.Sites[0].Delivered = g.Sites[0].Target->Amount; }
			g.Owned.insert("axe");
			g.Me().ToolId = "axe";
			g.Stock["coin"] = 250;
			g.Stock[m_Content.Hand.CutResource] = 4;
			g.CoinsEarned = 300;
			m_SlotChanged = m_Time - 0.1f;
		}
		else if (state == "stone")
		{
			// the one load (propuesta-piedra-y-tala.md): a log and three stones fill the arms; the boulder says the load is full
			g.Me().CarriedLogs = 1;
			g.Me().Carried["stone"] = 3;
		}
		else if (state == "hud" || state == "hud_tool" || state == "hud_notice" || state == "hud_ghost")
		{
			// the HUD some time in: the house's second phase (coins and stone) is next, some of both at hand, a load in the arms
			for (SiteInstance& st : g.Sites) { if (st.Target->Id == "house2") break; st.Built = true; st.Delivered = st.Target->Amount; }
			g.Owned.insert("axe");
			g.Owned.insert("hand_saw");
			g.Me().ToolId = "axe";
			g.PerkLevel = { { "dmg_arm", 8 }, { "spd_swing", 6 }, { "crit_eye", 5 }, { "luck_clover", 4 }, { "move_step", 7 }, { "carry_back", 5 }, { "inv_strap", 3 }, { "sale_haggle", 5 } };
			g.StepsDone = 13;
			g.Day = 3;
			g.Stock["coin"] = 1240;
			g.Stock["stone"] = 21;
			g.Stock[m_Content.Hand.CutOutput] = 12;
			g.Me().CarriedLogs = 1;
			if (state == "hud_notice") { g.PerkLevel["carry_back"] = 9; g.PerkLevel["dmg_arm"] = 10; g.PerkLevel["sale_haggle"] = 9; g.Stock["coin"] = 40; }
			if (state == "hud_ghost" && !m_FixedCamera)
				for (const SiteInstance& st : g.Sites)
					if (st.Target->Id == "house2")
					{
						const glm::vec2 eye = st.At + glm::vec2(-2.0f, 11.0f);
						m_Yaw = std::atan2(eye.x - st.At.x, eye.y - st.At.y);
						m_Pitch = 0.12f;
						UpdateObstacles();
						m_Player.SetPosition(m_World, eye.x, eye.y, m_Yaw);
					}
		}
		else if (state == "bench" || state == "panel" || state == "tree" || state == "treebuy" || state == "treeonly" || state == "treefocus" || state == "botstab")
		{
			// the workbench and the improved bench built (by id: the goals' order is v3's)
			for (SiteInstance& st : g.Sites)
				if (st.Target->Id == "workbench" || st.Target->Id == "better_saw_bench" || (state != "bench" && st.Target->Id == "log_chute")) { st.Built = true; st.Delivered = st.Target->Amount; }
			g.Stock[m_Content.Hand.CutResource] = 6;
			g.Stock[m_Content.Hand.CutOutput] = 18;
			g.Stock["coin"] = state == "bench" ? 14 : 40;
			g.CoinsEarned = 60;
			if (state != "bench") m_Panel = true;
			if (state == "bench") g.Me().CarriedLogs = 2;   // the planks at a click: logs on the pile and in the arms, the workbench says what E cuts
			if (state == "panel" || state == "tree")
			{
				// the tree a few minutes in: the first nodes bought, the rest showing their price or what they wait for
				g.PerkLevel["dmg_arm"] = 3;
				g.PerkLevel["move_step"] = 2;
				g.PerkLevel["inv_strap"] = 1;
				g.Stock["coin"] = 60;
			}
			m_OnlyBuyable = state == "treeonly";
			if (state == "treefocus") m_PerkFocus = "move_step";   // (Tab after the notice of that one)
			if (state == "treebuy" || state == "treeonly" || state == "treefocus")
			{
				// further on: the mill and hito 1 done (the level II nodes open), a good part of the tree bought, coins for some more
				for (SiteInstance& st : g.Sites) if (st.Target->Hito.empty()) { st.Built = true; st.Delivered = st.Target->Amount; }
				if (const int h1 = g.HitoIndex("hito1"); h1 >= 0) { g.Hitos[static_cast<size_t>(h1)].Paid = g.Hitos[static_cast<size_t>(h1)].Open = true; g.HitosOpened = 1; }
				for (const auto& [id, level] : std::vector<std::pair<const char*, int>>{ { "dmg_arm", 14 }, { "dmg_edge", 2 }, { "spd_swing", 11 }, { "crit_eye", 8 }, { "luck_clover", 6 },
					{ "luck_golden", 1 }, { "move_step", 12 }, { "carry_back", 10 }, { "carry_free", 1 }, { "inv_strap", 6 }, { "sale_haggle", 12 }, { "sale_brand", 1 },
					{ "sale_lucky", 5 }, { "bot_gather", 2 }, { "cap_mason", 1 }, { "bot_move", 3 }, { "bot_load", 1 } })
					g.PerkLevel[id] = level;
				g.Owned.insert("axe");
				g.Owned.insert("hand_saw");
				g.Me().ToolId = "axe";
				g.Stock["coin"] = 100000;
				for (const char* k : { "porter", "porter", "mason", "sawyer", "feller", "feller" }) g.BuyBot(k);
				g.Stock["coin"] = state == "treebuy" ? 9000 : 170;
				g.CoinsEarned = 150000;
			}
			if (state == "botstab")
			{
				for (SiteInstance& st : g.Sites) if (st.Target->Hito.empty()) { st.Built = true; st.Delivered = st.Target->Amount; }
				for (const char* gate : { "house1", "house2" })
					for (SiteInstance& st : g.Sites) if (st.Target->Id == gate) { st.Built = true; st.Delivered = st.Target->Amount; }
				m_PanelTab = 1;
				g.PerkLevel["cap_porter"] = 1;
				g.Stock["coin"] = 100000;
				for (const char* k : { "porter", "porter", "porter", "mason", "sawyer", "feller" }) g.BuyBot(k);
				g.Stock["coin"] = 12500;
				g.CoinsEarned = 40000;
			}
		}
		else if (state.rfind("works", 0) == 0)
		{
			// the open order: right after the first minutes; "works2" the house's first phase up and a goal chosen; "works3" at the hito, with wares; "works4" after the hito, "works5" after F4; without the board, workshud, worksnear, workshito, works4hud and works5hud
			const int far = state.rfind("works4", 0) == 0 || state.rfind("works5", 0) == 0 ? 4 : state == "works3" || state == "workshito" ? 3 : state == "works2" || state == "worksnear" ? 2 : 1;
			const auto built = [&](std::initializer_list<const char*> ids) { for (const char* id : ids) for (SiteInstance& st : g.Sites) if (st.Target->Id == id) { st.Built = true; st.Delivered = st.Target->Amount; } };
			built({ "workbench" });
			if (far >= 2) built({ "stone_bench", "bot_workshop", "house1" });
			if (far >= 3) built({ "log_chute", "stone_chute", "house2", "plank_chute", "better_saw_bench", "house3" });
			g.StepsDone = kGuideSteps;
			g.Owned.insert("axe");
			g.Me().ToolId = "axe";
			g.Stock["coin"] = far == 1 ? 430 : far == 2 ? 2600 : 41000;
			g.CoinsEarned = far == 3 ? 300000 : 4000;
			if (far >= 2) { g.ChooseTrade("stone"); if (far == 2) g.Pin("stone_chute"); }
			if (state == "workshito") g.Pin("hito1");
			if (far == 3) { g.Stock["cut_stone"] = 850; g.Stock["plank"] = 400; }
			if (far == 4)
			{
				HitoInstance& h = g.Hitos[static_cast<size_t>(g.HitoIndex("hito1"))];
				h.Paid = h.Open = true;
				g.HitosOpened = 1;
				g.Owned.insert("hand_saw");
				g.Stock = { { "coin", 212000 }, { "plank", 12 }, { "stone", 64 } };
				g.CoinsEarned = 900000;
				if (state.rfind("works4", 0) == 0) g.Pin("kiln");
				else
				{
					built({ "log_flume", "house4" });
					g.Clay.Built = true;
					g.Boxes.insert("forest_box");
					g.Owned.insert("pick");
					g.Stock["coin"] = 380000;
					g.Mine.Restored.insert("entrada");
				}
			}
			if (state == "worksnear") g.Me().Carried["stone"] = 6;
			else if (state != "workshud" && state != "workshito" && state != "works4hud" && state != "works5hud") { m_Panel = true; m_PanelTab = 5; }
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
			g.Stock["coin"] = 100000;
			for (const char* k : { "porter", "mason", "sawyer", "feller" }) g.BuyBot(k);
			g.Stock["coin"] = 80;
			for (int i = 0; i < 300; ++i) g.Tick(0.1f);   // half a minute: they are out at work
			for (const Bot& b : g.Bots) std::printf("mill: %s at plan %.1f %.1f\n", b.Kind.c_str(), b.At.x, -b.At.y);
			g.CoinsEarned = 300;
		}
		else if (state == "lanterns" || state == "order" || state == "lamplighter")
		{
			// the hours (hours.json): lanterns, an evening with five of them lit; lamplighter, its automaton at work on the others; order, the
			// boat's slate in the morning with part of it brought
			for (SiteInstance& st : g.Sites)
			{
				st.Built = true;
				st.Delivered = st.Target->Amount;
				for (const auto& [res, n] : st.Target->Materials) st.Given[res] = n;
				if (st.Target->Id == "house2") break;
			}
			g.Owned.insert("axe");
			g.Me().ToolId = "axe";
			g.NightBase = 6000.0;
			g.Stock["coin"] = 9000;
			if (state == "lamplighter") g.BuyBot("lamplighter");
			m_FixedHour = -1.0f;   // the game's own hour lights it
			g.DayTime = m_Content.Hand.Day.Seconds(state == "order" ? 8.0f : 19.6f);
			g.Tick(0.1f);
			if (state == "lanterns")
				for (int i = 0; i < 6; ++i) if (i != 1) g.LightLantern(i);
			if (state == "lamplighter")
			{
				for (int i = 0; i < 1500 && g.LanternsLit() < 3; ++i) g.Tick(0.1f);
				for (int i = 0; i < 600; ++i)   // until it stands at the next one
				{
					g.Tick(0.1f);
					if (g.Bots.back().Task == BotTask::Work) { g.Bots.back().Timer = -60.0f; break; }   // (and stays there to be looked at)
				}
			}
			if (state == "order")
			{
				g.Stock["plank"] = g.Stock["log"] = g.Stock["stone"] = 4;
				g.GiveOrder();
				g.Me().CarriedPlanks = 0;
				g.Stock["plank"] = g.Stock["log"] = g.Stock["stone"] = 1;
			}
			for (const Bot& b : g.Bots) std::printf("%s: %s at plan %.1f %.1f, task %d, lantern %d, %d of %d lit\n", state.c_str(), b.Kind.c_str(), b.At.x, -b.At.y, static_cast<int>(b.Task), b.Target, g.LanternsLit(), g.LanternsOpen());
			if (!m_FixedCamera && !m_Content.Hours.Lanterns.empty())
			{
				// before the slate; before the next lantern to light; or beside the lamplighter
				const glm::vec2 at = state == "order" ? m_Content.Hours.Board : state == "lamplighter" ? g.Bots.back().At : m_Content.Hours.Lanterns[1];
				const glm::vec2 eye = at + (state == "order" ? glm::vec2(0.3f, -2.2f) : state == "lamplighter" ? glm::vec2(2.3f, 1.2f) : glm::vec2(1.2f, -2.3f));
				m_FixedCamera = true;
				m_FixedPos = { eye.x, GroundAt(eye) + kEyeHeight, eye.y };
				m_Yaw = std::atan2(eye.x - at.x, eye.y - at.y);
				m_Pitch = std::atan2(GroundAt(at) + (state == "order" ? 0.8f : state == "lamplighter" ? 1.1f : 1.5f) - m_FixedPos.y, glm::length(at - eye));
			}
			std::printf("%s: order %d %s, %d given\n", state.c_str(), g.Hours.Count, g.Hours.Resource.c_str(), g.Hours.Given);
		}
		else if (state == "bots" || state == "charging" || state == "sleep" || state == "posts")
		{
			// the trades (economia-progresion-v3.md 5): bots, the four at work in their colours; charging, their batteries out and the
			// station's three places full with a queue; sleep, the bed used after a day's work: the fade over and the day's summary
			for (SiteInstance& st : g.Sites)
			{
				if (st.Target->Id == "water_saw") break;
				st.Built = true;
				st.Delivered = st.Target->Amount;
				for (const auto& [res, n] : st.Target->Materials) st.Given[res] = n;
			}
			g.Owned.insert("axe");
			g.Me().ToolId = "axe";
			g.Stock["coin"] = 1000000;
			g.Stock["log"] = 30;
			// posts: the pinar's small charger bought, its porters and fellers charging there (the director 2026-12-22)
			if (state == "posts") g.BuyPost(g.PostIndex("post_pinar"));
			for (const char* k : { "porter", "porter", "mason", "mason", "sawyer", "feller", "feller" }) g.BuyBot(k);
			g.Stock["coin"] = 4200;
			if (state == "charging")
				for (Bot& bt : g.Bots) bt.Battery = 1.0f + 0.5f * static_cast<float>(&bt - g.Bots.data());
			if (state == "posts")
				for (Bot& bt : g.Bots) if (bt.Kind == "porter" || bt.Kind == "feller") bt.Battery = 40.0f + 1.5f * static_cast<float>(&bt - g.Bots.data());
			const int seconds = state == "bots" ? 70 : state == "charging" ? 16 : state == "posts" ? 200 : 300;
			for (int i = 0; i < seconds * 10; ++i)
			{
				g.Tick(0.1f);
				// posts: until three of them stand at the pinar's post (charging or in its queue)
				if (state == "posts" && i > 300 && g.ChargerBusy(g.PostIndex("post_pinar") + 1) + static_cast<int>(g.Posts[static_cast<size_t>(g.PostIndex("post_pinar"))].Queue.size()) >= 3) break;
			}
			for (const Bot& bt : g.Bots) std::printf("%s: %s at plan %.1f %.1f, task %d, battery %.0f\n", state.c_str(), bt.Kind.c_str(), bt.At.x, -bt.At.y, static_cast<int>(bt.Task), bt.Battery);
			std::printf("%s: chargers %d busy, queue %zu\n", state.c_str(), g.ChargersBusy(), g.ChargeQueue.size());
			for (size_t pi = 0; pi < g.Posts.size(); ++pi)
				if (g.Posts[pi].Built) std::printf("%s: post %s at plan %.1f %.1f, %d busy\n", state.c_str(), g.Posts[pi].Def->Id.c_str(), g.Posts[pi].At.x, -g.Posts[pi].At.y, g.ChargerBusy(static_cast<int>(pi) + 1));
			if (state == "sleep")
			{
				// (some of it sold by you at the box: the summary says who sold what; the night pays its share of it all)
				g.Stock["plank"] += 40;
				for (int k = 0; k < 4; ++k) g.Sell();
				m_SleepSummary = g.Sleep();
				m_SleepAt = m_Time - m_Content.Hand.SleepFade - 0.5f;
			}
		}
		else if (state == "house_spots" || state == "house_furn" || state == "house_buy" || state == "house_shed" || state == "house_tab")
		{
			// the house that fills up (propuesta-casa-y-dormir.md 4.1): house_spots, F1 just built, the bedroom's spots empty (the straw bed free);
			// house_furn, the bedroom complete; house_buy, the shutters just bought and the chest's spot looked at with its price and gain;
			// house_shed, F3 with the workshop's pieces bought; house_tab, F3 built and the bedroom full, the panel's House tab open. A fixed camera inside the house (its frame: world yaw 0, the door at local z 3)
			const std::string upTo = state == "house_shed" || state == "house_tab" ? "house3" : "house1";
			for (SiteInstance& st : g.Sites)
			{
				st.Built = true;
				st.Delivered = st.Target->Amount;
				for (const auto& [res, n] : st.Target->Materials) st.Given[res] = n;
				if (st.Target->Id == upTo) break;
			}
			g.Owned.insert("axe");
			g.Me().ToolId = "axe";
			g.CoinsEarned = 5000;
			g.Stock["coin"] = state == "house_buy" ? 2600 : 900;
			if (state == "house_furn" || state == "house_shed" || state == "house_tab")
				for (const char* id : { "furn_chest", "furn_shutters", "furn_rug" }) g.Furniture.insert(id);
			if (state == "house_shed") { g.Furniture.insert("furn_springs"); g.Furniture.insert("furn_oilcan"); }
			if (state == "house_buy") BuyPiece("furn_shutters");
			if (state == "house_tab") { g.Stock["coin"] = 31000; m_Panel = true; m_PanelTab = 2; }
			// five minutes since the last sleep, 6 K coins earned in them: the night's line on the HUD has its coins and its bar
			g.Clock = 300.0f;
			g.NightBase = 6000.0;
			const SiteInstance* house = SiteOf("house_f1");
			const glm::vec2 h = house ? house->At : glm::vec2(-11.0f, -35.0f);
			// the camera: from by the door toward the bed (spots, furniture), at the chest's spot (buy), before the shed (F3)
			glm::vec2 eye = h + glm::vec2(-0.4f, 1.9f), look = h + glm::vec2(-2.4f, 0.3f);   // (on the rug's spot, within reach: its label)
			float lookY = 0.0f;
			if (state == "house_buy") { eye = h + glm::vec2(-0.1f, -0.7f); look = h + glm::vec2(-1.9f, -2.4f); lookY = 0.33f; }
			if (state == "house_shed") { eye = h + glm::vec2(4.9f, 3.4f); look = h + glm::vec2(3.8f, 1.3f); lookY = 0.7f; }
			m_ShadowCenter = glm::vec3(h.x, GroundAt(h), h.y);
			// (a --cam given wins: other views of the interior; the house's ground is logged to aim it)
			GB_CLIENT_INFO("Incremental: {}: the house's centre at world {:.2f}, {:.2f}, its ground {:.2f}", state, h.x, h.y, GroundAt(h));
			if (!m_FixedCamera)
			{
				m_FixedCamera = true;
				m_FixedPos = { eye.x, GroundAt(eye) + kEyeHeight, eye.y };
				const glm::vec2 view = look - eye;
				m_Yaw = std::atan2(-view.x, -view.y);
				m_Pitch = std::atan2(GroundAt(look) + lookY - m_FixedPos.y, glm::length(view));
			}
		}
		else if (state == "garden" || state == "garden_harvest" || state == "garden_buff" || state == "kitchen")
		{
			// the garden of the vega and the kitchen (hands.json garden): the house up to F2 built. garden, the four beds: a sprout, a bush, a
			// ripe one looked at with its label, and one not yet bought; garden_harvest, the ripe bed just harvested (the tomatoes in the arms, what
			// they give); garden_buff, a tomato eaten and a dish of potato and bean working (the HUD's foods with their countdown); kitchen, the
			// kitchen with its table and jars, the hearth looked at with a tomato and a bean in the arms
			for (SiteInstance& st : g.Sites)
			{
				st.Built = true;
				st.Delivered = st.Target->Amount;
				for (const auto& [res, n] : st.Target->Materials) st.Given[res] = n;
				if (st.Target->Id == "house2") break;
			}
			g.Owned.insert("axe");
			g.Me().ToolId = "axe";
			g.CoinsEarned = 20000;
			g.Stock["coin"] = 3200;
			if (g.Beds.size() >= 4)
			{
				g.UseBed(0);
				g.Stock["coin"] = 6000;
				g.BuyBed(1);
				g.BuyBed(2);
				g.UseBed(1);
				g.UseBed(2);
				g.Beds[0].Grown = 12.0f;                            // the tomato: a sprout
				g.Beds[1].Grown = 55.0f;                            // the potato: the bush
				g.Beds[2].Crop = "veg_bean";
				g.Beds[2].Grown = 90.0f;                            // the bean: ripe
				g.Beds[2].Ready = 3;
				if (state != "garden")
				{
					// (the tomato ripe too, for the harvest and the foods)
					g.Beds[0].Grown = 90.0f;
					g.Beds[0].Ready = 3;
				}
			}
			const int lookAt = state == "garden" ? 2 : 0;
			if (state == "garden_harvest") UseBedNow(0);
			if (state == "garden_buff")
			{
				g.Me().Carried["veg_tomato"] = 1;
				g.Stock["veg_potato"] = 1;
				g.Stock["veg_bean"] = 2;
				g.Eat("veg_tomato");
				g.Furniture.insert("furn_table");
				g.Cook();   // the potato and a bean: +60 % load and damage for 300 s
				g.Tick(37.0f);
			}
			if (state == "kitchen")
			{
				g.Furniture.insert("furn_table");
				g.Furniture.insert("furn_jars");
				g.Me().Carried["veg_tomato"] = 2;
				g.Me().Carried["veg_bean"] = 1;
			}
			glm::vec2 eye, look;
			float lookY = 0.3f;
			if (state == "kitchen")
			{
				float yaw = 0.0f;
				glm::vec2 hearth(0.0f);
				g.FurnitureSpot(m_Content.Hand.Garden.KitchenElement, hearth, yaw);
				const SiteInstance* house = SiteOf("house_f1");
				const glm::vec2 h = house ? house->At : hearth;
				eye = hearth + glm::normalize(h - hearth + glm::vec2(0.0f, 0.8f)) * 2.0f;
				look = hearth;
				lookY = 1.05f;   // (over the rug's spot on the floor before it: the hearth is aimed at)
				m_ShadowCenter = glm::vec3(h.x, GroundAt(h), h.y);
			}
			else
			{
				// the beds stand in a line along the world's Z at the vega's east side: seen from the west (the ridge behind), the one looked at (a --cam sees all four)
				glm::vec2 bed = g.Beds.size() > static_cast<size_t>(lookAt) ? g.Beds[static_cast<size_t>(lookAt)].At : glm::vec2(-46.0f, -36.0f);
				eye = bed + glm::vec2(-2.8f, 0.6f);
				look = bed;
				m_ShadowCenter = glm::vec3(bed.x, GroundAt(bed), bed.y);
			}
			if (!m_FixedCamera)
			{
				m_FixedCamera = true;
				m_FixedPos = { eye.x, GroundAt(eye) + kEyeHeight, eye.y };
				const glm::vec2 view = look - eye;
				m_Yaw = std::atan2(-view.x, -view.y);
				m_Pitch = std::atan2(GroundAt(look) + lookY - m_FixedPos.y, glm::length(view));
			}
		}
		else if (state == "house3")
		{
			// the house's F3 as the goal (the director 2026-12-22: past F2 there was no spot to build it): every work up to the water saw built,
			// the coins for F3 and part of its stone in hand; its stakes round the F2 house and its label say what to bring
			for (SiteInstance& st : g.Sites)
			{
				st.Built = true;
				st.Delivered = st.Target->Amount;
				for (const auto& [res, n] : st.Target->Materials) st.Given[res] = n;
				if (st.Target->Id == "water_saw") break;
			}
			g.Owned.insert("axe");
			g.Owned.insert("hand_saw");
			g.Me().ToolId = "axe";
			g.Stock["coin"] = 52000;
			g.Stock["stone"] = 120;
			g.CoinsEarned = 90000;
		}
		else if (state == "house1")
		{
			// the house's F1 just bought: its purchase notice (what it gives, what it opens, what comes later)
			for (SiteInstance& st : g.Sites)
			{
				st.Built = true;
				st.Delivered = st.Target->Amount;
				if (st.Target->Id == "house1") break;
			}
			g.Owned.insert("axe");
			g.Me().ToolId = "axe";
			g.CoinsEarned = 3000;
			OnBuilt();
		}
		else if (state == "house" || state == "house2" || state == "t2")
		{
			// the house (economia-progresion-v3.md 7): "house", the ruin F0 with the coins for F1 (its purchase notice, the T1 and T2 built);
			// "house2", F1 and F2 built (the stone walls, the vega open); "t2", the plank chute built with planks sliding down to the box
			const std::string upTo = state == "house" ? "house1" : state == "house2" ? "better_saw_bench" : "house1";
			for (SiteInstance& st : g.Sites)
			{
				if (st.Target->Id == upTo && state == "house") break;
				st.Built = true;
				st.Delivered = st.Target->Amount;
				for (const auto& [res, n] : st.Target->Materials) st.Given[res] = n;
				if (st.Target->Id == upTo) break;
			}
			if (state == "house2")
				for (SiteInstance& st : g.Sites)
					if (st.Target->Id == "house2") { st.Built = true; st.Delivered = st.Target->Amount; for (const auto& [res, n] : st.Target->Materials) st.Given[res] = n; }
			g.Owned.insert("axe");
			g.Me().ToolId = "axe";
			g.Stock["coin"] = state == "house" ? 1650 : 400;
			g.CoinsEarned = 3000;
			if (state == "t2")
			{
				for (size_t i = 0; i < g.Sites.size(); ++i)
					if (g.Sites[i].Def->Id == "plank_chute")
						for (int k = 0; k < 14; ++k) g.Sliding.push_back({ 0.6f + 0.85f * static_cast<float>(k), k % 4 == 0 ? "planed" : "plank", static_cast<int>(i) });
				g.Stock["plank"] = 9;
			}
		}
		else if (state == "place")
		{
			// the workbench bought and in the hands, over the terrace (plan-bucle-base A3)
			g.Stock["coin"] = 14;
			for (size_t i = 0; i < g.Sites.size(); ++i)
				if (g.CanPlace(static_cast<int>(i))) { m_Placing = static_cast<int>(i); break; }
		}
		else if (state == "again")   // the sixth round just begun: the marks on the wall; with --intro, how one comes back
		{
			g.Rounds.Done = 5;
			g.Told = { "arrival", "ruins", "mural" };
		}
		else if (state == "hito1" || state == "hito1work" || state == "forest" || state == "flume" || state == "ruins" || state == "faro" || state == "faro_lit" || state == "faro_peace" || state == "boat" || state == "leave" || state == "lights" || state.rfind("village", 0) == 0)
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
			// the village come back (village.json): village0, all of it to repair in the sixth round; village1..5, so many parts of it back; a letter
			// more: f, the forge's fire lit; h, its bars on the anvil; r, the next part repaired just now
			if (state.rfind("village", 0) == 0)
			{
				const size_t parts = state.size() > 7 && state[7] >= '0' && state[7] <= '9' ? static_cast<size_t>(state[7] - '0') : m_Content.Village.Parts.size();
				g.Rounds.Done = std::max(5, static_cast<int>(parts));
				g.Told.insert({ "arrival", "ruins", "mural" });
				for (size_t i = 0; i < std::min(parts, m_Content.Village.Parts.size()); ++i) g.Village.Back.insert(m_Content.Village.Parts[i].Id);
				for (const VillagePart& p : m_Content.Village.Parts) for (const auto& [res, n] : p.Cost) g.Stock[res] += n;
				g.Stock["native_copper"] += 9;
				g.Stock["iron_ore"] += 9;
				if (state.size() > 8 && state[8] == 'r' && parts < m_Content.Village.Parts.size()) { Target t; t.What = Target::Kind::Village; t.Index = static_cast<int>(parts); UseVillage(t); }
				else if (state.size() > 8) { g.Forge(); if (state[8] == 'h') { g.Village.Heat = 0.0f; g.Village.Blows = 2; } }
			}
			// the end of the story: the choice at the lighthouse open (faro), and each of its two ends
			if (state.rfind("faro", 0) == 0) g.Told.insert("done");
			if (state == "faro_lit" || state == "boat" || state == "leave" || state == "lights") g.Told.insert({ "done", "lit", "watching", "new_mark" });
			if (state == "boat" || state == "leave" || state == "lights")
			{
				for (SiteInstance& site : g.Sites) site.Built = true;
				g.CoinsEarned = 13400000;
				g.GatherLights();
				if (state == "lights") { g.BuyLamp("lamp_axe"); g.Rounds.Done = 1; g.Rounds.Lights = 4; OpenLights(true); }
				if (state == "leave") { m_FixedHour = 22.0f; GoAboard(); }
				if (state == "boat")   // on the dock, before it, by night
				{
					m_FixedHour = 22.0f;
					const glm::vec2 at = PlanToWorld({ 6.0f, -5.0f }), d = PlanToWorld({ 6.4f, -7.35f }) - at;
					m_Yaw = std::atan2(-d.x, -d.y);
					m_Pitch = -0.30f;
					m_Player.SetPosition(m_World, at.x, at.y, m_Yaw);
				}
			}
			if (state == "faro_peace") g.Told.insert("peace");
			if (state == "flume")
			{
				for (SiteInstance& st : g.Sites)
					if (st.Def->Id == m_Content.Hand.Flume.Element) { st.Built = true; st.Delivered = st.Target->Amount; }
				g.Floating = { 1.0f, 3.2f, 5.4f, 7.6f, 9.4f };
				g.Me().CarriedLogs = 1;
			}
		}
		else if (state.rfind("jugo_", 0) == 0)
			SetupJuice(state);
		else
			GB_CLIENT_WARN("Incremental: unknown --state '{}' (felling, bench, panel, house, house1, house2, house3, t2, bots, charging, posts, sleep...)", state);
	}

	// --state=jugo_*: the captures of "un día de jugo". The player (or a fixed camera) is put before what is struck and, half a second in, a
	// scripted strike, sale or work happens (RunScript); run with --step=60 and pick the moment with --frames=N.
	//   jugo_hit, jugo_crit: a pine struck with the axe, plainly or critically (it does not fall); jugo_fall: a pine felled, seen from the side
	//   (fixed camera), falling across the view; jugo_rock: the rock by the box broken; jugo_sell: logs sold at the box; jugo_built: the
	//   house's F1 built; jugo_stress: a critical strike every 0.1 s on a pine (the particles' cost); jugo_idle: the same place, no strikes.
	void SetupJuice(const std::string& state)
	{
		Game& g = m_Game;
		g.Owned.insert("axe");
		g.Me().ToolId = "axe";
		g.Stock["coin"] = 1234;
		g.CoinsEarned = 2000;
		g.PerkLevel["crit_eye"] = 5;   // a critical can happen (the scripted one forces its roll)
		m_Script = state;
		m_ScriptAt = m_Time + 0.5f;
		const glm::vec2 spawn = PlanToWorld({ m_Content.Island.SpawnX, m_Content.Island.SpawnY });
		// the player `dist` metres from `target`, on the side toward the spawn (the open way up), looking at `aimY`
		const auto face = [&](glm::vec2 target, float dist, float aimY)
		{
			glm::vec2 away = spawn - target;
			away = glm::length(away) > 0.01f ? glm::normalize(away) : glm::vec2(1.0f, 0.0f);
			const glm::vec2 at = target + away * dist;
			const glm::vec2 d = target - at;
			m_Yaw = std::atan2(-d.x, -d.y);
			m_Player.SetPosition(m_World, at.x, at.y, m_Yaw);
			const glm::vec3 eye = EyePosition();
			m_Pitch = std::atan2(aimY - eye.y, glm::length(glm::vec2(target.x - eye.x, target.y - eye.z)));
		};
		if (state == "jugo_sell")
		{
			for (size_t i = 0; i < m_Piles.size(); ++i)
				if (m_Piles[i].Sale && m_Piles[i].Stall.empty()) { m_ScriptNode = static_cast<int>(i); break; }
			if (m_ScriptNode < 0) return;
			const Pile& p = m_Piles[static_cast<size_t>(m_ScriptNode)];
			face({ p.Position.x, p.Position.z }, 2.6f, p.Position.y + 0.7f);
			g.Me().CarriedLogs = 3;
			return;
		}
		if (state == "jugo_built")
		{
			// the house's F1 about to be built (its stone in), the camera on it from the way up
			for (SiteInstance& st : g.Sites)
			{
				if (st.Target->Id == "house1") break;
				st.Built = true;
				st.Delivered = st.Target->Amount;
				for (const auto& [res, n] : st.Target->Materials) st.Given[res] = n;
			}
			for (size_t i = 0; i < g.Sites.size(); ++i)
				if (g.Sites[i].Target->Id == "house1") m_ScriptNode = static_cast<int>(i);
			if (m_ScriptNode < 0) return;
			const SiteInstance& st = g.Sites[static_cast<size_t>(m_ScriptNode)];
			glm::vec2 away = spawn - st.At;
			away = glm::length(away) > 0.01f ? glm::normalize(away) : glm::vec2(1.0f, 0.0f);
			const float dist = 9.0f + 0.8f * std::max(st.Def->Footprint.x, st.Def->Footprint.y);
			const glm::vec2 cam = st.At + away * dist;
			m_FixedCamera = true;
			m_FixedPos = { cam.x, std::max(GroundAt(cam), GroundAt(st.At)) + 3.5f, cam.y };
			m_ShadowCenter = { st.At.x, GroundAt(st.At), st.At.y };
			m_Yaw = std::atan2(away.x, away.y);
			m_Pitch = std::atan2(GroundAt(st.At) + 0.4f * st.Def->Height - m_FixedPos.y, dist);
			return;
		}
		const bool rock = state == "jugo_rock";
		for (size_t i = 0; i < g.Nodes.size(); ++i)
		{
			const NodeInstance& n = g.Nodes[i];
			if (n.State != NodeState::Standing || !g.ZoneOpen(n.Zone)) continue;
			if (rock ? n.Rule->Material == "stone" : (n.Zone == "pinar" && n.Element == "pine")) { m_ScriptNode = static_cast<int>(i); break; }
		}
		if (m_ScriptNode < 0) return;
		NodeInstance& n = g.Nodes[static_cast<size_t>(m_ScriptNode)];
		const glm::vec3 base = NodeBase(n);
		if (state == "jugo_fall")
		{
			// from the side, 10 m off: the pine falls to the right across the view
			glm::vec2 view = n.At - spawn;
			view = glm::length(view) > 0.01f ? glm::normalize(view) : glm::vec2(0.0f, 1.0f);
			const glm::vec2 cam = n.At - view * 10.0f;
			m_FixedCamera = true;
			m_FixedPos = { cam.x, std::max(GroundAt(cam), base.y) + 1.8f, cam.y };
			m_ShadowCenter = base;
			m_Yaw = std::atan2(-view.x, -view.y);
			m_Pitch = std::atan2(base.y + 2.4f - m_FixedPos.y, 10.0f);
			n.Health = 0.01f;
			return;
		}
		if (rock)
		{
			face(n.At, 1.5f, base.y + 0.45f);
			n.Health = 0.01f;
			return;
		}
		face(n.At, 1.55f, base.y + 1.15f);
		// struck, not felled: the capture shows the strike (a critical of the axe does x3: the pine gets a little more health)
		n.Health = state == "jugo_crit" ? 1.7f * n.Rule->Health : state == "jugo_fortune" ? 6.0f * n.Rule->Health : state == "jugo_stress" ? 1e6f : n.Rule->Health;
		if (state == "jugo_fortune") g.PerkLevel["luck_clover"] = 1;   // a fortune strike can happen (the scripted one forces its roll)
	}

	void RunScript()
	{
		Game& g = m_Game;
		const std::string st = m_Script;
		if (st == "jugo_idle" || m_ScriptNode < 0) { m_Script.clear(); return; }
		if (st == "jugo_sell")
		{
			const Pile& p = m_Piles[static_cast<size_t>(m_ScriptNode)];
			m_Target = { Target::Kind::Pile, m_ScriptNode, p.Position + glm::vec3(0.0f, 0.5f, 0.0f) };
			Use();
			m_Script.clear();
			return;
		}
		if (st == "jugo_built")
		{
			SiteInstance& s = g.Sites[static_cast<size_t>(m_ScriptNode)];
			s.Built = true;
			s.Delivered = s.Target->Amount;
			m_Script.clear();
			return;
		}
		NodeInstance& n = g.Nodes[static_cast<size_t>(m_ScriptNode)];
		const glm::vec3 base = NodeBase(n), eye = EyePosition();
		glm::vec3 point = base + glm::vec3(0.0f, st == "jugo_rock" ? 0.45f : 1.15f, 0.0f);
		const glm::vec3 toEye = eye - point;
		point += glm::normalize(glm::vec3(toEye.x, 0.0f, toEye.z)) * (st == "jugo_rock" ? 0.5f : 0.22f);   // on the bark, the rock's face
		const Target t{ Target::Kind::Node, m_ScriptNode, point };
		if (st == "jugo_stress")
		{
			n.Health = 1e6f;
			DoStrike(t, false, (m_ScriptSerial++ % 2 == 0) ? 0.0f : 1.0f);
			m_ScriptAt += 0.1f;
			return;
		}
		DoStrike(t, false, st == "jugo_crit" ? 0.0f : 1.0f, st == "jugo_fortune");
		if (st == "jugo_fall")
		{
			// across the view, to the right of the camera
			const glm::vec3 f = LookDirection(), right = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0)));
			n.FallYaw = std::atan2(-right.x, -right.z);
		}
		m_Script.clear();
	}

	// ---- the scene every frame: the static objects, then the moving parts, the loop's things, the chips and the hand

	// A hull on the sea's waves: lifted and pitched with the water under it (`half`: half its length, along its z). On land, as it is.
	glm::mat4 Afloat(const glm::mat4& at, float half) const
	{
		const glm::vec3 p(at[3]), along = glm::normalize(glm::vec3(at[2].x, 0.0f, at[2].z)) * half;
		if (!m_Sea || InMine() || GroundAt({ p.x, p.z }) > m_Sea->Position.y + 0.1f) return at;
		const float bow = m_Sea->HeightAt(p.x + along.x, p.z + along.z, m_Time), stern = m_Sea->HeightAt(p.x - along.x, p.z - along.z, m_Time), mid = m_Sea->HeightAt(p.x, p.z, m_Time);
		glm::mat4 out = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.25f * (bow + stern) + 0.5f * mid, 0.0f)) * at;
		return glm::rotate(out, -0.7f * std::atan((bow - stern) / (2.0f * half)), glm::vec3(1.0f, 0.0f, 0.0f));
	}

	void AddElement(const Element& e, const glm::mat4& world, float fill, bool running)
	{
		for (const ElementPart& part : e.Parts)
		{
			glm::mat4 at = PartMatrix(world, part);
			if (!part.Move.Type.empty()) at = at * MotionMatrix(part.Move, m_Time, running);
			if (part.Model == "inc_boat") at = Afloat(at, 2.0f);
			m_VisualCache->AddModel(part.Model, fill >= 0.0f ? fill : part.Fill, VariantAt(at), at, *m_Draw);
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
	std::vector<glm::vec3> ChuteLine(const Hands::ChuteDef& c) const
	{
		const SiteInstance* chute = SiteOf(c.Element);
		if (!chute || !chute->Built) return {};
		const Pile* pile = nullptr;
		for (const Pile& p : m_Piles) if (!p.Sale && p.Resource == m_Content.Hand.CutResource) pile = &p;
		const glm::vec2 pileAt = pile ? glm::vec2(pile->Position.x, pile->Position.z) : glm::vec2(0.0f);
		// (Colliders.cpp: the player bumps into the same trestles)
		return ChuteLinePoints(m_Content, c, chute->At, chute->Yaw, pile ? &pileAt : nullptr, [this](float x, float z) { return GroundAt({ x, z }); });
	}

	// The passes' rubble and their hitos' work (instrucciones 2026-12-18 section 4): while it is paid for, the rubble stands; as the work goes on it
	// sinks and shrinks with a tremble and the log steps go in one by one up the path; once the work is done only the steps (and the pillar) remain.
	void AddPasses()
	{
		for (const PassPiece& piece : m_PassPieces)
		{
			// a pass a goal opens: its rubble goes when the goal is built
			const bool byGoal = piece.Hito < 0 && !piece.Goal.empty();
			const float work = piece.Hito >= 0 ? m_Game.HitoProgress(piece.Hito) : byGoal && m_Game.Built(piece.Goal) ? 1.0f : 0.0f;
			const bool open = piece.Hito >= 0 ? m_Game.Hitos[static_cast<size_t>(piece.Hito)].Open : byGoal && m_Game.Built(piece.Goal);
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

	// The automatons by trade where they are, each in its trade's colours (economy.json bots: their element); what they carry on their back
	// (a log, a stone, planks); a little bob while they walk, a sway while they work; still while they wait at the charger.
	// Where an automaton's feet are: the ground, or on the station's floor and its charging stands (hands.json helpers stands: they were drawn
	// sunk into them), over the station's own base (StandHeight), not the ground at the bot
	float BotFloor(const Bot& b) const
	{
		const float ground = GroundAt(b.At);
		const Hands& h = m_Content.Hand;
		if (!m_StationBase) return ground;
		const glm::vec2 d = b.At - m_Game.StationAt;
		const float c = std::cos(m_Game.StationYaw), s = std::sin(m_Game.StationYaw);
		const glm::vec2 local(c * d.x - s * d.y, s * d.x + c * d.y);   // (the inverse of the station's yaw about +Y)
		const Element* st = m_Content.FindElement(h.BotHome);
		if (!st || std::abs(local.x) > 0.5f * st->Footprint.x || std::abs(local.y) > 0.5f * st->Footprint.y) return ground;
		float top = h.StationFloor;
		for (size_t k = 0; k < h.ChargerSpots.size() && k < h.StandSpots; ++k)
			if (std::abs(local.x - h.ChargerSpots[k].x) <= 0.5f * h.StandSize && std::abs(local.y - h.ChargerSpots[k].y) <= 0.5f * h.StandSize) top = h.StandTop;
		return std::max(ground, *m_StationBase + top);
	}

	// The automatons that sit on the station's stands in a look (Look::Seated): asleep where none is bought yet for the stand (the first bought
	// is the first to get up; the chargers fill from the first place, so no more places than automatons are ever taken).
	void AddSleepers()
	{
		const auto it = m_Look.Seated.find("");
		if (!m_HasLook || it == m_Look.Seated.end() || !m_StationBase) return;
		const Hands& h = m_Content.Hand;
		for (size_t k = m_Game.Bots.size(); k < h.ChargerSpots.size() && k < h.StandSpots; ++k)
			m_VisualCache->AddModel(it->second, 1.0f, 0, SeatAt(k), m_Scene);
	}

	glm::mat4 SeatAt(size_t spot) const
	{
		const Hands& h = m_Content.Hand;
		glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(m_Game.StationAt.x, *m_StationBase + h.StandTop, m_Game.StationAt.y));
		m = glm::rotate(m, m_Game.StationYaw, glm::vec3(0, 1, 0));
		return glm::translate(m, glm::vec3(h.ChargerSpots[spot].x, 0.0f, h.ChargerSpots[spot].y));
	}

	// The wagon of the yard outside the mine (a look's decor with a `ride`): still at its first place until the mine is open; then out of the gallery
	// full, tipped at the line's end, and home empty; it waits for who is in its way.
	void UpdateYard(float dt)
	{
		if (m_YardLine.Length() <= 0.0f) return;
		if (!m_Game.MineOpen()) { m_YardS = m_YardLine.Nearest(m_YardWagon.At); m_YardWait = 0.0f; return; }
		const glm::vec2 me(m_Player.GetPosition().x, m_Player.GetPosition().z);
		const bool near = !InMine() && glm::length(me - m_YardLine.At(m_YardS + (m_YardHome ? -1.0f : 1.0f))) < 2.3f;
		const float end = m_YardLine.Length() - 1.0f;
		float want = 0.0f;
		if (m_YardWait > 0.0f) m_YardWait -= dt;
		else if (!near) want = m_YardHome ? -std::min(1.9f, 0.15f + std::sqrt(1.2f * m_YardS)) : std::min(1.5f, 0.15f + std::sqrt(1.2f * std::max(end - m_YardS, 0.0f)));
		m_YardV += std::clamp(want - m_YardV, -(near ? 6.0f : 1.2f) * dt, (near ? 6.0f : 1.2f) * dt);
		m_YardS += m_YardV * dt;
		if (m_YardS >= end && !m_YardHome) { m_YardS = end; m_YardV = 0.0f; m_YardHome = true; m_YardWait = 5.0f; }
		if (m_YardS <= 0.0f && m_YardHome) { m_YardS = 0.0f; m_YardV = 0.0f; m_YardHome = false; m_YardWait = 14.0f; }
		if (m_YardSolid >= 0 && static_cast<size_t>(m_YardSolid) < m_World.Solids.size()) m_World.Solids[static_cast<size_t>(m_YardSolid)] = YardSolid();
	}

	GB::SolidObstacle YardSolid() const
	{
		const glm::vec2 way = m_YardLine.Dir(m_YardS);
		GB::SolidObstacle o;
		o.Center = m_YardLine.At(m_YardS);
		o.HalfSize = { 0.52f, 0.75f };
		o.Yaw = std::atan2(way.x, way.y);
		o.Bottom = m_YardWagon.Height - 0.2f;
		o.Top = m_YardWagon.Height + 1.15f;
		return o;
	}

	void AddYard()
	{
		if (m_YardLine.Length() <= 0.0f) return;
		const glm::vec2 at = m_YardLine.At(m_YardS), way = m_YardLine.Dir(m_YardS);
		glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(at.x, m_YardWagon.Height, at.y)), std::atan2(way.x, way.y), glm::vec3(0, 1, 0));
		for (const float z : { -0.4f, 0.4f })
			m_VisualCache->AddModel(m_YardWagon.Wheels, 1.0f, 0, glm::rotate(glm::translate(m, glm::vec3(0.0f, 0.29f, z)), m_YardS / 0.135f, glm::vec3(1, 0, 0)), m_Scene);
		// (tipped over its side at the end, and up again)
		const bool pouring = m_YardHome && m_YardWait > 0.0f;
		const float tip = pouring ? 0.62f * std::sin(kPi * std::clamp((5.0f - m_YardWait) / 4.0f, 0.0f, 1.0f)) : 0.0f;
		m = glm::rotate(glm::translate(m, glm::vec3(0.3f, 0.4f, 0.0f)), -tip, glm::vec3(0, 0, 1));
		m = glm::rotate(glm::translate(m, glm::vec3(-0.3f, -0.4f, 0.0f)), 0.009f * std::min(std::abs(m_YardV), 1.0f) * std::sin(3.0f * m_YardS), glm::vec3(0, 0, 1));
		m_VisualCache->AddModel(m_YardHome && !(pouring && m_YardWait > 3.0f) ? m_YardWagon.Back : m_YardWagon.Model, 1.0f, 0, m, m_Scene);
	}

	void AddBots()
	{
		AddYard();
		AddSleepers();
		for (size_t i = 0; i < m_Game.Bots.size(); ++i)
		{
			const Bot& b = m_Game.Bots[i];
			if (const auto seat = m_Look.Seated.find(b.Kind); m_HasLook && seat != m_Look.Seated.end() && m_StationBase && b.Task == BotTask::Charge && b.Charger == 0
				&& b.Route.empty() && b.Slot >= 0 && static_cast<size_t>(b.Slot) < std::min(m_Content.Hand.StandSpots, m_Content.Hand.ChargerSpots.size()))
			{
				m_VisualCache->AddModel(seat->second, 1.0f, 0, SeatAt(static_cast<size_t>(b.Slot)), m_Scene);
				continue;
			}
			const bool still = b.Task == BotTask::Queue || b.Task == BotTask::Charge || (b.Task == BotTask::Wait && b.Route.empty());
			const float bob = still ? 0.0f : 0.05f * std::abs(std::sin(m_Game.Clock * 7.0f + static_cast<float>(i)));
			glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(b.At.x, BotFloor(b) + bob, b.At.y));
			m = glm::rotate(m, b.Yaw, glm::vec3(0, 1, 0));
			if (b.Working && !still) m = glm::rotate(m, 0.15f * std::sin(m_Game.Clock * 12.0f), glm::vec3(1, 0, 0));
			const Economy::BotKind* kind = m_Content.Econ.FindBotKind(b.Kind);
			AddElement(kind ? kind->Element : "helper_bot", m);
			// the load behind the head, resting on the shoulders (the porter's: in its basket's mouth; incbot.py: head top 1.13 m, back
			// -0.18 m, the basket's rim 1.12 m centred at -0.44 m)
			const glm::mat4 back = glm::translate(m, glm::vec3(0.0f, 0.98f, -0.32f));
			for (const auto& [res, n] : b.Cargo)
			{
				if (n <= 0) continue;
				if (m_HasLook && m_Game.IsCrop(res)) m_VisualCache->AddModel("real_harvest", 1.0f, 0, glm::scale(back, glm::vec3(0.4f)), m_Scene, 60.0f);
				else if (m_HasLook && (res == m_Content.Clay.Output || res == m_Content.Clay.Input))
					m_VisualCache->AddModel(res == m_Content.Clay.Output ? "real_tile_stack_0" : "real_clay_heap", 1.0f, 0, glm::scale(back, glm::vec3(res == m_Content.Clay.Output ? 0.7f : 0.5f)), m_Scene, 60.0f);
				else if (res == m_Content.Hand.CutResource) AddElement("log_lying", glm::rotate(back, glm::half_pi<float>(), glm::vec3(0, 1, 0)));
				else if (res == "stone") AddElement("stone_rock", glm::scale(back, glm::vec3(0.28f)));
				else AddElement("plank_pile", glm::scale(back, glm::vec3(0.35f)));
				break;
			}
		}
	}

	// The house's furniture (propuesta-casa-y-dormir.md 4.1): each piece owned at its spot (it pops in when bought), and an open room's empty
	// spots as a chalk outline at the piece's footprint (the closed kitchen's too once F2 stands: it comes with the garden).
	void AddFurniture()
	{
		const Hands& h = m_Content.Hand;
		// from F1 on the house has a floor of its own (and the F3 shed its boards), 3 cm over the house's base (the walls' models,
		// inchouse.py floor): the pieces stand on it, not on the ground under each one's centre; the ruin's pallet lies on the ground
		constexpr float kHouseFloor = 0.03f;
		const SiteInstance* floorPhase = SiteOf("house_f1");
		const bool floored = floorPhase && floorPhase->Built;
		const float floorY = floored ? GroundAt(floorPhase->At) + kHouseFloor : 0.0f;
		for (const Hands::Furniture& f : h.FurnitureList)
		{
			glm::vec2 at;
			float yaw = 0.0f;
			const Element* e = m_Content.FindElement(f.Id);
			const Hands::Room* room = h.FindRoom(f.Room);
			if (!e || !room || !m_Game.FurnitureSpot(f.Id, at, yaw)) continue;
			const glm::vec3 base(at.x, floored ? floorY : GroundAt(at), at.y);
			if (m_Game.FurnitureShown(f.Id))
			{
				glm::vec3 pulse(1.0f);
				if (const auto it = m_FurnPulse.find(f.Id); it != m_FurnPulse.end() && it->second < 1.2f)
				{
					const float a = it->second, k = std::exp(-a * 5.0f) * std::sin(a * 2.0f * kPi * 2.4f);
					pulse = { 1.0f + 0.08f * k, 1.0f + 0.16f * k, 1.0f + 0.08f * k };
				}
				AddElement(*e, glm::scale(ElementMatrix(base, yaw, 1.0f), pulse), -1.0f, true);
				continue;
			}
			if (m_Game.HasFurniture(f.Id) || !m_Game.GateOpen(room->After) || !f.At.empty()) continue;   // (the bed's spot always has its bed)
			AddElement("furn_spot", glm::scale(ElementMatrix(base + glm::vec3(0.0f, 0.01f, 0.0f), yaw, 1.0f), glm::vec3(e->Footprint.x, 1.0f, e->Footprint.y)));
		}
	}

	// The garden (hands.json garden): a bed's base where its element stands (as the static placement), and its crop on it: the model of its
	// stage (sprout, bush, ripe) in the bed's frame; the pieces still waiting on a ripe bed are the ripe look.
	glm::vec3 BedBase(int bed) const
	{
		const BedInstance& b = m_Game.Beds[static_cast<size_t>(bed)];
		const Element* e = m_Content.FindElement(m_Content.Hand.Garden.Element);
		const float y = e ? StandHeight(*e, b.At, b.Yaw, 1.0f, [&](float x, float z) { return GroundAt({ x, z }); }) : GroundAt(b.At);
		return { b.At.x, y, b.At.y };
	}

	void AddGarden()
	{
		const Element* frame = m_Content.FindElement(m_Content.Hand.Garden.Element);
		for (size_t i = 0; i < m_Game.Beds.size(); ++i)
		{
			// the bed: its frame once taken; before, the stakes of a site (the price on its label)
			if (frame)
			{
				const glm::mat4 bm = ElementMatrix(BedBase(static_cast<int>(i)), m_Game.Beds[i].Yaw, 1.0f);
				if (m_Game.Beds[i].Owned) AddElement(*frame, bm, -1.0f, true);
				else AddElement("pile_marker", ElementMatrix(glm::vec3(m_Game.Beds[i].At.x, GroundAt(m_Game.Beds[i].At), m_Game.Beds[i].At.y), m_Game.Beds[i].Yaw, StakesScale(*frame)));
			}
			const int stage = m_Game.StageOf(static_cast<int>(i));
			const Hands::Crop* c = m_Content.Hand.Garden.Find(m_Game.Beds[i].Crop);
			if (stage < 0 || !c || stage >= static_cast<int>(c->Models.size())) continue;
			glm::mat4 m = ElementMatrix(BedBase(static_cast<int>(i)), m_Game.Beds[i].Yaw, 1.0f);
			if (stage == 1)
			{
				// the bush grows toward the ripe look over its time (from 70 % of its height)
				const float share = std::clamp((m_Game.Beds[i].Grown / c->GrowSeconds - c->Stages[1]) / (1.0f - c->Stages[1]), 0.0f, 1.0f);
				m = glm::scale(m, glm::vec3(1.0f, 0.7f + 0.3f * share, 1.0f));
			}
			m_VisualCache->AddModel(c->Models[static_cast<size_t>(stage)], 1.0f, 0, m, m_Scene);
		}
	}

	// A food's effect in words: "+30 % walking for 120 s".
	std::string FoodText(const std::string& stat, float power, float seconds) const
	{
		const std::string pct = PctFine(power);
		const std::string what = stat == "walk" ? m_Lang.Text("+{0} % walking and carrying", pct) : stat == "load" ? m_Lang.Text("+{0} % load", pct) : m_Lang.Text("+{0} % damage a strike", pct);
		return m_Lang.Text("{0} for {1} s", what, m_Lang.Num(seconds, 0));
	}

	// What a crop gives eaten, in numbers against now ("walking 3.4 -> 4.4 m/s"; "load 6 -> 8: 2 -> 2 logs, 6 -> 8 stones"; "a pine 2 -> 2 strikes").
	std::string CropGain(const std::string& crop, float power) const
	{
		const Hands::Crop* c = m_Content.Hand.Garden.Find(crop);
		if (!c) return "";
		const HandStats now = m_Game.Stats();
		const float base = 1.0f + m_Game.BuffOn(c->Stat);
		const float k = (1.0f + std::max(power, m_Game.BuffOn(c->Stat))) / base;
		if (c->Stat == "walk")
			return m_Lang.Text("walking {0} -> {1} m/s, carrying {2} -> {3} m/s", m_Lang.Num(now.Walk, 1), m_Lang.Num(now.Walk * k, 1), m_Lang.Num(now.Carry, 1), m_Lang.Num(now.Carry * k, 1));
		if (c->Stat == "load")
		{
			const int baseLoad = static_cast<int>(std::lround(static_cast<float>(now.Load) / base)), load = static_cast<int>(std::lround(static_cast<float>(baseLoad) * (1.0f + std::max(power, m_Game.BuffOn("load")))));
			const int log = std::max(1, m_Game.Weight(m_Content.Hand.CutResource)), stone = std::max(1, m_Game.Weight("stone"));
			return m_Lang.Text("load {0} -> {1}: {2} -> {3} logs, {4} -> {5} stones", now.Load, load, now.Load / log, load / log, now.Load / stone, load / stone);
		}
		const NodeRule* pine = m_Content.Hand.FindNode("pine");
		HandStats more = now;
		more.Damage = now.Damage * k;
		return m_Lang.Text("damage {0} -> {1} a strike", m_Lang.Num(now.On("wood"), 1), m_Lang.Num(more.On("wood"), 1)) +
			(pine ? ", " + m_Lang.Text("a pine {0} -> {1}", Strikes(m_Game.StrikesFor(pine->Health, now, "wood")), Strikes(m_Game.StrikesFor(pine->Health, more, "wood"))) : std::string());
	}

	// A dish of these crops: each stat at the dish's power for its seconds.
	std::string DishGain(const std::vector<std::string>& crops) const
	{
		const HandStats st = m_Game.Stats();
		const float power = m_Content.Hand.Garden.DishPower + st.BuffPower;
		std::string out;
		for (const std::string& c : crops)
			if (const Hands::Crop* def = m_Content.Hand.Garden.Find(c))
			{
				const std::string stat = def->Stat == "walk" ? m_Lang.Text("walking") : def->Stat == "load" ? m_Lang.Text("load") : m_Lang.Text("of damage");
				out += (out.empty() ? "" : ", ") + m_Lang.Text("+{0} % {1}", PctFine(power), stat);
			}
		return m_Lang.Text("{0} for {1} s", out, m_Lang.Num(st.DishSeconds, 0));
	}

	// The boat is in with another order: said once.
	void AnnounceOrder()
	{
		const HoursState& o = m_Game.Hours;
		if (m_OrderSeen >= 0 && o.Orders > m_OrderSeen && o.InPort)
		{
			AddFloater(m_Lang.Text("The boat is in: it wants {0}", std::to_string(o.Count) + " " + ResourceName(o.Resource, o.Count)), Rgba(120, 200, 210), true);
			PlaySfx("bell", 0.35f, 0.02f);
		}
		m_OrderSeen = o.Orders;
	}

	// E on a bed: take it (and sow the free one), sow, harvest; what it did floats up.
	void UseBedNow(int bed)
	{
		Game& g = m_Game;
		const BedInstance before = g.Beds[static_cast<size_t>(bed)];
		const double cost = g.BedCost();
		const int carried = g.Me().Carried.count(before.Crop) ? g.Me().Carried.at(before.Crop) : 0;
		if (!g.UseBed(bed)) return;
		DoAct(before.Crop.empty() ? "plant" : "pick");
		const BedInstance& b = g.Beds[static_cast<size_t>(bed)];
		if (!before.Owned)
		{
			if (cost > 0.0) { AddFloater("-" + Big(cost) + " " + ResourceName("coin", 2), Rgba(230, 180, 120), false); OnBought(); }
			AddFloater(m_Lang.Text("A bed of the garden is yours"), Rgba(255, 220, 140), true);
		}
		if (before.Crop.empty() && !b.Crop.empty())
		{
			const Hands::Crop* c = m_Content.Hand.Garden.Find(b.Crop);
			AddFloater(m_Lang.Text("Sown: {0}, ripe in {1} s", ResourceName(b.Crop, 2), m_Lang.Num(c ? m_Game.GrowSeconds(*c) : 0.0f, 0)), Rgba(160, 210, 120), false);
			PlaySound("step_stone", 0.9f, 0.5f);
		}
		else if (const int now = g.Me().Carried.count(before.Crop) ? g.Me().Carried.at(before.Crop) : 0; now > carried)
		{
			const int n = now - carried;
			std::string line = "+" + std::to_string(n) + " " + ResourceName(before.Crop, n) + "  (" + m_Lang.Text("{0} coins at the box", Big(g.UnitPrice(before.Crop, g.Stats()) * n)) + ")";
			if (b.Ready > 0) line += "  " + m_Lang.Text("{0} wait on the bed: your load is full", b.Ready);
			AddFloater(line, Rgba(160, 210, 120), true);
			PlaySound("step_wood", 1.2f, 0.6f);
		}
	}

	// Q: eat the crop whose stat has the fewest seconds left (the arms first, then the stock).
	void EatNow()
	{
		const std::string crop = m_Game.EatChoice();
		if (crop.empty())
		{
			if (m_Game.GardenOpen()) AddFloater(m_Lang.Text("Nothing to eat that would help now"), Rgba(200, 196, 186), false);
			return;
		}
		const Hands::Crop* c = m_Content.Hand.Garden.Find(crop);
		const BuffState f = m_Game.FoodBuff(crop);
		const std::string gain = CropGain(crop, f.Power);
		if (!m_Game.Eat(crop) || !c) return;
		AddFloater(m_Lang.Text("You eat {0}: {1}", ResourceName(crop, 1), FoodText(c->Stat, f.Power, f.Left)) + (gain.empty() ? "" : " - " + gain), Rgba(160, 210, 120), true);
		PlaySfx("buy", 0.3f, 0.02f);
	}

	void AddChute()
	{
		for (const Hands::ChuteDef& c : m_Content.Hand.Chutes)
		{
			if (c.Logs()) { AddChuteLine(ChuteLine(c), m_Game.Rolling, c.Seconds); continue; }
			// T2, T3: the planks and the stones sliding down it
			const SiteInstance* site = SiteOf(c.Element);
			std::vector<float> left;
			std::vector<std::string> what;
			for (const Slide& sl : m_Game.Sliding)
				if (site && sl.Site == static_cast<int>(site - m_Game.Sites.data()) && sl.Left <= c.Seconds) { left.push_back(sl.Left); what.push_back(sl.Resource); }
			AddChuteLine(ChuteLine(c), left, c.Seconds, &what);
		}
	}

	void AddChuteLine(const std::vector<glm::vec3>& line, const std::vector<float>& logs, float seconds, const std::vector<std::string>* resources = nullptr)
	{
		if (line.size() < 2) return;
		for (size_t i = 0; i + 1 < line.size(); ++i)
		{
			const glm::vec3 a = line[i], b = line[i + 1], d = b - a;
			// at a bend each piece goes on until its outer side meets the next one's
			const auto mitre = [&](size_t joint)
			{
				if (joint == 0) return 0.45f;   // into its mouth
				if (joint + 1 >= line.size()) return 0.0f;
				const glm::vec3 u = glm::normalize(line[joint] - line[joint - 1]), v = glm::normalize(line[joint + 1] - line[joint]);
				return 0.54f * std::tan(0.5f * std::acos(std::clamp(glm::dot(u, v), 0.0f, 1.0f)));
			};
			const glm::vec3 way = glm::normalize(d), from = a - way * mitre(i), to = b + way * mitre(i + 1);
			glm::mat4 m = glm::translate(glm::mat4(1.0f), (from + to) * 0.5f);
			m = glm::rotate(m, std::atan2(d.x, d.z), glm::vec3(0, 1, 0));
			m = glm::rotate(m, -std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))), glm::vec3(1, 0, 0));
			m_VisualCache->AddModel("inc_chute_run", 1.0f, 0, glm::scale(m, glm::vec3(1.0f, 1.0f, glm::length(to - from) / 2.0f)), m_Scene);
			// trestles about every 1.6 m along the piece, each from the ground up to the trough (the ends rest on the hoppers and the pile)
			const float length = glm::length(glm::vec2(d.x, d.z));
			const int legs = std::max(1, static_cast<int>(length / 1.6f));
			for (int k = 1; k <= legs; ++k)
			{
				const float f = static_cast<float>(k) / static_cast<float>(legs + 1);
				const glm::vec3 c = a + d * f;
				const glm::vec2 q(c.x, c.z);
				const float under = c.y - GroundAt(q) - kTrestleUnder;
				if (under < 0.35f) continue;
				glm::mat4 t = glm::translate(glm::mat4(1.0f), glm::vec3(c.x, GroundAt(q), c.z));
				t = glm::rotate(t, std::atan2(d.x, d.z) + glm::half_pi<float>(), glm::vec3(0, 1, 0));
				m_VisualCache->AddModel("inc_trestle", 1.0f, 0, glm::scale(t, glm::vec3(1.0f, under, 1.0f)), m_Scene);
			}
		}
		// the logs rolling down it
		float total = 0.0f;
		for (size_t i = 0; i + 1 < line.size(); ++i) total += glm::length(line[i + 1] - line[i]);
		for (size_t li = 0; li < logs.size(); ++li)
		{
			const float left = logs[li];
			float at = std::clamp(1.0f - left / seconds, 0.0f, 1.0f) * total;
			for (size_t i = 0; i + 1 < line.size(); ++i)
			{
				const float seg = glm::length(line[i + 1] - line[i]);
				if (at > seg && i + 2 < line.size()) { at -= seg; continue; }
				const glm::vec3 d = line[i + 1] - line[i];
				const glm::vec3 pos = line[i] + d * std::clamp(at / std::max(seg, 0.01f), 0.0f, 1.0f) + glm::vec3(0.0f, 0.1f, 0.0f);
				glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), pos), std::atan2(d.x, d.z), glm::vec3(0, 1, 0));
				m = glm::rotate(m, -std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))), glm::vec3(1, 0, 0));
				// a plank (a short stack's board) or a stone (a small boulder) on T2 and T3; a log on T1
				const std::string res = resources && li < resources->size() ? (*resources)[li] : std::string();
				if (res == "stone") m_VisualCache->AddModel("inc_stone_rock", 1.0f, 0, glm::scale(m, glm::vec3(0.22f)), m_Scene);
				else if (!res.empty()) m_VisualCache->AddModel("inc_plank_stack", 1.0f, 0, glm::scale(glm::rotate(m, glm::half_pi<float>(), glm::vec3(0, 1, 0)), glm::vec3(0.34f, 0.5f, 0.6f)), m_Scene);
				else AddElement("log_lying", glm::translate(m, glm::vec3(0.0f, 0.0f, 0.7f)));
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

	// What somebody carries, on their forearms: what the resource is, by its element or its picture's model.
	void DrawLoad(const std::string& resource, const glm::mat4& at)
	{
		if (resource == "plank") { m_VisualCache->AddModel("inc_plank_stack", 1.0f, 0, glm::scale(glm::rotate(at, glm::radians(90.0f), glm::vec3(0, 1, 0)), glm::vec3(0.45f)), *m_Draw); return; }
		if (resource != "log") { m_VisualCache->AddModel(m_Content.Mine.Ores.count(resource) ? "real_mine_basket" : "real_quarry_basket", 1.0f, 0, glm::scale(glm::translate(at, glm::vec3(0.0f, -0.06f, 0.0f)), glm::vec3(0.55f)), *m_Draw); return; }   // (stones, ore, what the garden gives: in a basket)
		if (resource == "log") AddElement("log_lying", glm::scale(glm::rotate(glm::translate(at, glm::vec3(0.0f, 0.02f, 0.0f)), glm::radians(94.0f), glm::vec3(0, 1, 0)), glm::vec3(0.6f)));
	}

	// The others of a shared game; with --people=<what each does>,... that many of them in a row before the camera, for the captures ("walk", "run",
	// "back", "left", "load", "load:<resource>", "load_walk", "barrow", or an act of people.json with @<its second>).
	void DrawPeople()
	{
		if (!m_PeopleShown.empty() && m_People.Load(m_ContentDir, GB_ASSET_DIR))
		{
			const glm::vec3 look = LookDirection(), ahead = glm::normalize(glm::vec3(look.x, 0.0f, look.z)), side{ -ahead.z, 0.0f, ahead.x };
			std::stringstream list(m_PeopleShown);
			std::vector<std::string> what;
			for (std::string w; std::getline(list, w, ',');) what.push_back(w);
			for (size_t i = 0; i < what.size(); ++i)
			{
				PersonState s;
				s.At = EyePosition() + ahead * m_PeopleFar + side * (std::min(1.15f, 0.42f * m_PeopleFar) * (static_cast<float>(i) - 0.5f * static_cast<float>(what.size() - 1)));
				s.At.y = GroundAt({ s.At.x, s.At.z });
				s.Yaw = std::atan2(-ahead.x, -ahead.z) + 0.6f;
				const glm::vec3 front{ std::sin(s.Yaw), 0.0f, std::cos(s.Yaw) }, left{ front.z, 0.0f, -front.x };
				std::string act = what[i];
				float seconds = 1.37f;
				m_PeopleLit.push_back(act.size() > 4 && act.ends_with(":lit"));
				if (m_PeopleLit.back()) act.resize(act.size() - 4);
				if (const size_t at = act.find('@'); at != std::string::npos) { seconds = static_cast<float>(std::atof(act.c_str() + at + 1)); act.resize(at); }
				if (act == "walk" || act == "load_walk" || act == "barrow") s.Velocity = front * 1.6f;
				else if (act == "run") s.Velocity = front * 4.6f;
				else if (act == "back") s.Velocity = front * -1.3f;
				else if (act == "left") s.Velocity = left * 1.7f;
				else if (act != "idle" && act != "load") s.Act = act;
				static const std::map<std::string, std::string> tools{ { "chop", "tool_axe_iron" }, { "mine", "tool_pick" }, { "saw", "tool_hand_saw" }, { "reap", "tool_sickle" }, { "cast", "tool_rod" }, { "fish", "tool_rod" }, { "haul", "tool_rod" } };
				m_PeopleTools.resize(what.size());
				if (const auto tool = tools.find(act); tool != tools.end()) { m_PeopleTools[i] = tool->second; s.Grips = true; }
				if (act == "idle" && i % 2) { m_PeopleTools[i] = "tool_axe_iron"; s.Grips = true; }
				m_PeopleLoads.resize(what.size());
				// (":lit" after it: with the lantern; "lie", "aboard": on the bed, in the boat at the dock)
				if (glm::mat4 boat; act == "aboard" && (m_ArrivalClock >= 0.0f || MooredBoat(boat))) s = Seated(m_ArrivalClock >= 0.0f ? m_ArrivalBoat : boat, static_cast<int>(i));
				if (glm::vec3 at; act == "lie" && BedSpot(at, s.Yaw)) s.At = at + glm::vec3(std::cos(s.Yaw), 0.0f, -std::sin(s.Yaw)) * (0.95f * static_cast<float>(i));
				m_PeopleActs.resize(what.size());
				m_PeopleActs[i] = s.Act;
				if (act.rfind("load", 0) == 0) { s.Hold = Holding::Load; m_PeopleLoads[i] = act.find(':') == std::string::npos ? "log" : act.substr(act.find(':') + 1); }
				if (act == "barrow") s.Hold = Holding::Barrow;
				for (float t = 0.0f; t < 1.0f; t += 0.02f) { PersonState before = s; before.Act.clear(); m_People.Update(i, before, 0.02f); }
				for (float t = 0.0f; t < seconds; t += 0.02f) { s.ActCount = 1; m_People.Update(i, s, 0.02f); }
			}
			m_PeopleShown.clear();
		}
		m_People.Draw(*m_Draw);
		for (size_t i = 0; i < m_PeopleTools.size(); ++i) if (const Person* p = m_People.At(i); p && !m_PeopleTools[i].empty()) AddElement(m_PeopleTools[i], p->Tool());
		for (size_t i = 0; i < m_PeopleLoads.size(); ++i) if (const Person* p = m_People.At(i); p && !m_PeopleLoads[i].empty()) DrawLoad(m_PeopleLoads[i], p->Load());
		for (int i = 0; i < kPlayersMost; ++i) if (glm::mat4 lamp; OthersLantern(i, lamp)) m_VisualCache->AddModel("real_hand_lantern", 1.0f, 0, glm::scale(lamp, glm::vec3(0.8f)), *m_Draw);
	}
	// Where the lantern of somebody else hangs: from the left hand, or at the hip while both are at something. It is put out sitting or lying.
	bool OthersLantern(int i, glm::mat4& at) const
	{
		const size_t k = static_cast<size_t>(i);
		const Person* p = m_People.At(k);
		if (!p || k >= m_PeopleActs.size() || (m_PeopleLit.empty() ? !m_Party.On() || i == m_Game.Acting || !m_Game.HandLight(i) : k >= m_PeopleLit.size() || !m_PeopleLit[k])) return false;
		const std::string& act = m_PeopleActs[k];
		if (act == "sit" || act == "lie" || act == "hang") return false;
		const bool busy = !act.empty() || (k < m_PeopleLoads.size() && !m_PeopleLoads[k].empty());
		at = p->Root();
		const glm::vec3 from = busy ? glm::vec3(at * glm::vec4(0.31f, 0.94f, 0.05f, 1.0f)) : glm::vec3(p->Hand(false)[3]);
		at[3] = glm::vec4(from, 1.0f);
		at = glm::rotate(at, 0.05f * std::sin(m_Time * 2.1f + static_cast<float>(i)), glm::vec3(0, 0, 1));
		return true;
	}
	// One of the others aboard, on the seat `n` of the boat.
	PersonState Seated(const glm::mat4& boat, int n) const
	{
		PersonState s;
		s.Act = "sit";
		const glm::vec4 seat = m_Arrival.Seats.empty() ? glm::vec4(0.0f) : m_Arrival.Seats[static_cast<size_t>(n) % m_Arrival.Seats.size()];
		s.At = glm::vec3(boat * glm::vec4(seat.x, seat.y, seat.z, 1.0f));
		s.Yaw = std::remainder(std::atan2(boat[2].x, boat[2].z) + glm::radians(seat.w), 2.0f * kPi);
		return s;
	}

	void UpdateSceneObjects()
	{
		if (InMine())
		{
			m_Mine.Prepare(m_MineShape, m_HasLook, m_Game.MineOpenNow());
			ApplyHour();
			m_Mine.Others.clear();
			if (m_Party.On())
				for (int i = 0; i < kPlayersMost; ++i)
					if (const Person* p = m_People.At(static_cast<size_t>(i)); p && m_MineShape.Contains({ p->Root()[3].x, p->Root()[3].z }))
						m_Mine.Others.push_back({ glm::vec3(p->Root() * glm::vec4(0.0f, 1.6f, 0.0f, 1.0f)), glm::vec3(p->Root()[2]), m_Game.HandLight(i) });
			m_Mine.Update(m_Game, *m_VisualCache, 1.0f / 60.0f, m_Time, EyePosition(), LookDirection());
			m_Draw = &m_Mine.Scene();
			DrawStoryProps(m_Mine.Scene(), true);
			DrawPeople();
			AddChips();
			if (!m_FixedCamera && !m_Title && !Waiting()) AddHand();
			m_Draw = &m_Scene;
			return;
		}
		m_Scene.Objects.resize(m_StaticObjects);
		if (m_Blockout) return;
		for (const MovingPart& m : m_Moving)
			if (m_ArrivalClock < 0.0f || m.Model != "real_llaut")   // (it is the boat one arrives in: moored once it has come)
				m_VisualCache->AddModel(m.Model == "real_llaut" && BoatWaits() ? "real_llaut_sail" : m.Model, m.Fill, 0, m.Move.Type == "bob" ? Afloat(m.Base * MotionMatrix(m.Move, m_Time, m.Running), 2.4f) : m.Base * MotionMatrix(m.Move, m_Time, m.Running), m_Scene);
		if (!m_Solo.empty()) return;
		for (const DecorPiece& p : m_DecorWaiting) if (DecorThere(p)) AddDecor(p);
		if (m_ArrivalClock >= 0.0f) m_VisualCache->AddModel("real_llaut_sail", 1.0f, 0, m_ArrivalBoat, m_Scene);
		if (m_ArrivalClock >= 0.0f && m_Leaving) DrawSitting();
		if (glm::mat4 lamp; BoatLantern(lamp)) m_VisualCache->AddModel("real_hand_lantern", 1.0f, 0, lamp, m_Scene, 120.0f);
		DrawLanterns();
		if (m_HasLook) { DrawStoryProps(m_Scene, false); DrawElders(); DrawClay(); DrawForge(); DrawZip(); DrawJoinery(); m_Ruins.Draw(*m_VisualCache, m_Scene, m_Time); m_Life.Draw(*m_VisualCache, m_Scene); DrawPeople(); }

		const Hands& hands = m_Content.Hand;
		for (size_t ni = 0; ni < m_Game.Nodes.size(); ++ni)
		{
			const NodeInstance& n = m_Game.Nodes[ni];
			const glm::vec3 base = NodeBase(n);
			const glm::vec3 fall = FallDirection(n), axis = glm::normalize(glm::cross(glm::vec3(0, 1, 0), fall));
			const auto falling = m_Falls.find(static_cast<int>(ni));
			if ((n.State == NodeState::Falling || n.State == NodeState::Fallen) && falling != m_Falls.end())
			{
				// it leans, falls whole faster and faster about its base, hits the ground and bounces (sistema-golpes.md 1; the director
				// 2026-12-22: "un árbol que cae con fuerza"); its logs appear when it has settled
				const glm::mat4 world = glm::rotate(glm::translate(glm::mat4(1.0f), base), FallAngle(n, falling->second.Clock), axis);
				AddElement(n.Element, glm::scale(glm::rotate(world, glm::radians(n.Yaw), glm::vec3(0, 1, 0)), glm::vec3(n.Scale)));
				continue;
			}
			if (n.Rule->Tuft() && n.State != NodeState::Standing)
			{
				// the grass cut: its stubble, and the new blades that come up through it
				const float grown = n.State == NodeState::Stump ? 0.0f : n.State == NodeState::Sprout ? 0.45f * n.Timer / n.Rule->SproutSeconds : 0.45f + 0.55f * n.Timer / n.Rule->YoungSeconds;
				if (m_HasLook) m_VisualCache->AddModel("real_esparto_cut", 1.0f, 0, ElementMatrix(base, n.Yaw, n.Scale), m_Scene, 60.0f);
				if (grown > 0.12f || !m_HasLook) AddElement(n.Element, glm::scale(ElementMatrix(base, n.Yaw, n.Scale), glm::vec3(0.5f + 0.5f * grown, std::max(grown, 0.15f), 0.5f + 0.5f * grown)));
				continue;
			}
			switch (n.State)
			{
			case NodeState::Standing:
			{
				const auto kick = m_Kicks.find(static_cast<int>(ni));
				if (kick != m_Kicks.end() && kick->second.Stone)
				{
					// the rock jolts away from the player and squashes for a moment
					const float a = kick->second.Age, e = kick->second.Amp * std::exp(-a * 14.0f);
					const glm::vec3 at = base + fall * (0.05f * e * std::sin(a * 70.0f));
					const glm::mat4 world = glm::scale(glm::translate(glm::mat4(1.0f), at), glm::vec3(1.0f + 0.04f * e, 1.0f - 0.06f * e, 1.0f + 0.04f * e));
					AddElement(n.Element, glm::scale(glm::rotate(world, glm::radians(n.Yaw), glm::vec3(0, 1, 0)), glm::vec3(n.Scale)));
					break;
				}
				// the strike's sway: a damped swing about the base, away from the player (a critical swings it further); the automatons' strikes
				// keep the rules' short wobble
				float wobble = n.Shake > 0.0f ? std::sin(n.Shake * 45.0f) * 0.05f * (n.Shake / 0.25f) : 0.0f;
				if (kick != m_Kicks.end())
				{
					const float a = kick->second.Age;
					wobble = kick->second.Amp * std::exp(-a * 6.0f) * std::sin(a * 2.0f * kPi * 4.2f + 0.35f);
				}
				const glm::mat4 world = glm::rotate(glm::translate(glm::mat4(1.0f), base), wobble, axis);
				AddElement(n.Element, glm::scale(glm::rotate(world, glm::radians(n.Yaw), glm::vec3(0, 1, 0)), glm::vec3(n.Scale)));
				break;
			}
			case NodeState::Falling:
			{
				// a fall the app did not see start (a capture's state): it falls whole, faster and faster, about its base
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
				AddElement("pine_sprout", ElementMatrix(beside, n.Yaw, 0.6f + 0.4f * n.Timer / n.Rule->SproutSeconds));
				break;
			}
			case NodeState::Young:
			{
				const glm::vec3 beside{ base.x + 0.45f, GroundAt({ base.x + 0.45f, base.z + 0.2f }), base.z + 0.2f };
				AddElement("pine_young", ElementMatrix(beside, n.Yaw, 0.55f + 0.45f * n.Timer / n.Rule->YoungSeconds));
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
		AddFurniture();
		AddGarden();
		for (const PostInstance& p : m_Game.Posts)
		{
			// the small chargers by the works: built once bought, their stakes while they can be bought
			const glm::vec3 base(p.At.x, GroundAt(p.At), p.At.y);
			if (p.Built) AddElement(m_Content.Econ.PostElement, ElementMatrix(base, glm::degrees(p.Yaw), 1.0f));
			else if (m_Game.PostOpen(static_cast<int>(&p - m_Game.Posts.data())))
				if (const Element* e = m_Content.FindElement(m_Content.Econ.PostElement)) AddElement("pile_marker", ElementMatrix(base, glm::degrees(p.Yaw), StakesScale(*e)));
		}
		if (m_Placing >= 0)
		{
			// the workbench in the hands: where it would stand, and stakes in a ring when the spot is free
			const SiteInstance& s = m_Game.Sites[static_cast<size_t>(m_Placing)];
			const glm::vec3 base(m_PlaceAt.x, GroundAt(m_PlaceAt) + (m_PlaceOk ? 0.0f : 0.25f), m_PlaceAt.y);
			AddElement(*s.Def, ElementMatrix(base, glm::degrees(m_Yaw) + 180.0f, 1.0f), -1.0f, false);
			if (m_PlaceOk) AddElement("pile_marker", ElementMatrix(glm::vec3(m_PlaceAt.x, GroundAt(m_PlaceAt), m_PlaceAt.y), 0.0f, 1.0f));
		}

		for (size_t si = 0; si < m_Game.Sites.size(); ++si)
		{
			const SiteInstance& s = m_Game.Sites[si];
			const glm::vec3 base(s.At.x, GroundAt(s.At), s.At.y);
			if (s.Built)
			{
				// just built: it pops up out of the ground and settles (a squash and stretch of under a second)
				glm::vec3 pulse(1.0f);
				if (const auto it = m_BuiltPulse.find(static_cast<int>(si)); it != m_BuiltPulse.end())
				{
					const float a = it->second, k = std::exp(-a * 4.5f) * std::sin(a * 2.0f * kPi * 2.2f);
					pulse = { 1.0f - 0.05f * k, 1.0f + 0.1f * k, 1.0f - 0.05f * k };
				}
				if (!ReplacedNow(s.Def->Id)) AddElement(*s.Def, glm::scale(ElementMatrix(base, s.Yaw, 1.0f), pulse), -1.0f, true);
				continue;
			}
			if (!s.Target->Replaces.empty()) continue;   // the old building stands there until the new one is built (aimed at, it says what to bring)
			if (s.Target->Placed) continue;              // bought and placed by the player: nothing stands there before
			if (!s.Target->Follows.empty() && !m_Game.Built(s.Target->Follows)) continue;   // it will stand beside that one
			// a site: the stakes, and the building rising as it is delivered (instrucciones 4: the work grows by phases)
			AddElement("pile_marker", ElementMatrix(base, s.Yaw, StakesScale(*s.Def)));
			if (s.Delivered > 0)
			{
				const float phase = std::ceil(4.0f * static_cast<float>(s.Delivered) / static_cast<float>(s.Target->Amount)) / 4.0f;
				const glm::mat4 world = glm::scale(ElementMatrix(base, s.Yaw, 1.0f), glm::vec3(1.0f, std::max(0.12f, phase * 0.85f), 1.0f));
				AddElement(*s.Def, world, -1.0f, false);
			}
		}

		AddGoalGhost();

		for (const Pile& p : m_Piles)
		{
			if (p.Sale)
			{
				// a stall before its goal: only its stakes
				if (!p.Stall.empty() && !m_Game.StallOpen(p.Stall)) AddElement("pile_marker", ElementMatrix(p.Position, p.Yaw, StakesScale(*p.Def)));
				else AddElement(*p.Def, ElementMatrix(p.Position, p.Yaw, 1.0f), -1.0f, true);
				continue;
			}
			const float fill = std::clamp(static_cast<float>(m_Game.Count(p.Resource)) / static_cast<float>(p.Full), 0.0f, 1.0f);
			AddElement(*p.Def, ElementMatrix(p.Position, p.Yaw, 1.0f), fill, true);
		}

		AddChips();
		if (!m_FixedCamera && !m_Title && m_ArrivalClock < 0.0f && !Waiting()) AddHand();
	}

	// The goal's work as it will stand, a building of light over its stakes.
	void AddGoalGhost()
	{
		const Meta meta = m_Game.CurrentMeta();
		if (m_ArrivalClock >= 0.0f || m_NoHud || meta.What != Meta::Kind::Site) return;
		const SiteInstance& s = m_Game.Sites[static_cast<size_t>(meta.Index)];
		if (s.Built || !s.Target->Replaces.empty() || s.Target->Placed || (!s.Target->Follows.empty() && !m_Game.Built(s.Target->Follows))) return;
		const glm::vec3 base(s.At.x, GroundAt(s.At) + 0.02f, s.At.y);
		if (glm::length(base - EyePosition()) > 60.0f) return;
		const size_t from = m_Scene.Objects.size();
		AddElement(*s.Def, ElementMatrix(base, s.Yaw, 1.002f), -1.0f, false);
		for (size_t i = from; i < m_Scene.Objects.size(); ++i)
		{
			GB::RenderObject& o = m_Scene.Objects[i];
			GB::Material light;
			light.Albedo = { 0.10f, 0.42f, 0.50f };
			light.Emissive = glm::vec3(0.05f, 0.34f, 0.42f) * (1.0f + 0.12f * std::sin(3.1f * m_Time) + 0.06f * std::sin(17.0f * m_Time));
			light.Roughness = 0.25f;
			light.NormalMap = o.Mat.NormalMap;
			light.UVScale = o.Mat.UVScale;
			light.Alpha = GB::AlphaMode::Blend;
			light.Opacity = 0.26f;
			o.Mat = light;
			o.CastsShadow = false;
			o.Instanced = false;
		}
	}

	void AddChips()
	{
		for (const Chip& c : m_Chips)
		{
			glm::mat4 m = glm::translate(glm::mat4(1.0f), c.Position);
			m = glm::rotate(m, c.Angles.x, glm::vec3(1, 0, 0));
			m = glm::rotate(m, c.Angles.y, glm::vec3(0, 1, 0));
			m_VisualCache->AddModel(c.Model, 1.0f, 0, m, *m_Draw);
		}
	}

	// The hand in first person (instrucciones 6: a rigid piece animated by curves): the fist, or the tool in it, swinging with each strike.
	void AddHand()
	{
		if (m_Ride.On()) { AddRide(); return; }
		const glm::vec3 f = ViewDirection();   // (the hand rides the camera's shake)
		const glm::vec3 r = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0)));
		const glm::vec3 u = glm::cross(r, f);
		glm::mat4 frame(1.0f);
		frame[0] = glm::vec4(r, 0.0f);
		frame[1] = glm::vec4(u, 0.0f);
		frame[2] = glm::vec4(-f, 0.0f);
		const float bob = m_Game.Carrying() ? -0.08f : 0.0f;

		// the swing (un día de jugo): anticipation (raised back and out), a fast strike down and in to the impact (where the hit-stop holds
		// it), and a slower recovery to rest; the three phases scale with the active tool's interval (Swing)
		const SwingPhases ph = Swing(m_SwingLength);
		const float s = m_SwingTime;
		// keyframes: rest (18 deg pitched back, upright), raised (back and tilted out), impact (forward and tilted in: the head on the
		// crosshair), with the fist pushed toward the centre at the impact
		constexpr float kRestPitch = 18.0f, kUpPitch = 40.0f, kUpRoll = -14.0f, kHitPitch = -10.0f, kHitRoll = 46.0f;
		float angle = kRestPitch, roll = 0.0f, lunge = 0.0f;
		const auto smooth = [](float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
		if (s < ph.Windup)
		{
			const float e = 1.0f - (1.0f - s / ph.Windup) * (1.0f - s / ph.Windup);   // ease out: up quick, slowing at the top
			angle = kRestPitch + (kUpPitch - kRestPitch) * e;
			roll = kUpRoll * e;
			lunge = -0.4f * e;
		}
		else if (s < ph.Windup + ph.Strike)
		{
			const float e = (s - ph.Windup) / ph.Strike, e2 = e * e;   // ease in: faster and faster into the target
			angle = kUpPitch + (kHitPitch - kUpPitch) * e2;
			roll = kUpRoll + (kHitRoll - kUpRoll) * e2;
			lunge = -0.4f + 1.4f * e2;
		}
		else if (s < ph.Windup + ph.Strike + ph.Recover)
		{
			const float e = smooth((s - ph.Windup - ph.Strike) / ph.Recover);
			angle = kHitPitch + (kRestPitch - kHitPitch) * e;
			roll = kHitRoll * (1.0f - e);
			lunge = 1.0f - e;
		}
		// the axe gathering its blow: up and back over the shoulder, trembling once it is whole
		if (m_Charge >= 0.0f)
		{
			const float e = smooth(m_Charge / 0.6f), shake = m_Charge >= 1.0f ? 0.8f * std::sin(m_Time * 47.0f) : 0.0f;
			angle = kRestPitch + (kUpPitch + 14.0f - kRestPitch) * e + shake;
			roll = (kUpRoll - 8.0f) * e;
			lunge = -0.9f * e;
		}
		// the saw in its cut: laid over, pushed and pulled along its blade
		if (m_SawPose > 0.001f && m_Game.HeldTool().Role == "saw")
		{
			angle += (kHitPitch - angle) * m_SawPose;
			roll += (kHitRoll + 12.0f - roll) * m_SawPose;
			lunge += (1.1f * m_SawSlide - lunge) * m_SawPose;
		}
		if (m_Game.HeldTool().Role == "fish")
		{
			// the rod: back over the shoulder and out with the cast; up when the float goes under; bowed and trembling with what pulls
			const FishingCast& fs = m_Game.Me().Rod;
			angle = 24.0f;
			roll = -4.0f;
			if (m_CastAge < 0.7f) angle += m_CastAge < 0.22f ? 46.0f * smooth(m_CastAge / 0.22f) : m_CastAge < 0.36f ? 46.0f - 74.0f * smooth((m_CastAge - 0.22f) / 0.14f) : -28.0f * (1.0f - smooth((m_CastAge - 0.36f) / 0.34f));
			if (fs.Phase == FishingPhase::Fighting) { angle += 8.0f - 26.0f * fs.Tension + (fs.Pulling ? 2.2f * std::sin(m_Time * 31.0f) : 0.0f); roll += 5.0f * std::sin(m_Time * 2.3f); }
			if (m_CatchAge < 1.8f) angle += 30.0f * smooth(m_CatchAge / 0.3f) * (1.0f - smooth((m_CatchAge - 1.3f) / 0.5f));
		}
		if (m_Mending >= 0)   // the wrench on a nut: turned, and back for another bite
		{
			const float bite = std::sin(5.2f * m_MendClock);
			angle = 2.0f;
			roll = 34.0f + 26.0f * bite;
			lunge = 0.75f;
		}
		// lunge: 1 at the impact (forward, in and up), negative while raised (pulled back)
		frame[3] = glm::vec4(EyePosition() + r * (0.24f - 0.12f * std::max(lunge, 0.0f)) + u * (-0.27f + bob + 0.1f * std::max(lunge, 0.0f)) + f * (0.42f + 0.08f * lunge), 1.0f);
		const glm::mat4 hand = glm::scale(glm::rotate(glm::rotate(frame, glm::radians(roll), glm::vec3(0, 0, 1)), glm::radians(angle), glm::vec3(1, 0, 0)), glm::vec3(0.8f));
		m_VisualCache->AddModel("inc_hand", 1.0f, 0, hand, *m_Draw);
		if (LanternHeld()) AddLantern(frame);
		const Tool& tool = m_Game.HeldTool();   // the active slot (keys 1-9, the wheel)
		if (const std::string element = m_Mending >= 0 ? "tool_wrench" : m_Game.ElementOf(tool); !element.empty())
		{
			// the handle in the fist, the head up and a little forward
			glm::mat4 held = glm::translate(hand, glm::vec3(0.0f, 0.01f, -0.06f));
			held = glm::rotate(held, glm::radians(-50.0f), glm::vec3(1, 0, 0));
			held = glm::scale(held, glm::vec3(0.45f));
			held = glm::translate(held, glm::vec3(0.0f, -0.22f, 0.0f));
			AddElement(element, held);
			if (tool.Role == "fish" && m_Mending < 0) AddLine(glm::vec3(held * glm::vec4(-0.05f, 2.75f, 0.0f, 1.0f)));
		}
		if (m_Game.Me().CarriedLogs > 0)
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
		if (m_HasLook && m_Solo.empty()) AddDecks(m_Look, m_World);
		if (m_Solo.empty()) CloseCliffCoasts(m_World, m_Content.Island);   // the sea is the edge where the coast is a cliff (Colliders.h)
		for (const PlacedElement& p : m_Placed)
			if (p.Def->Obstacle > 0.0f) m_World.Obstacles.push_back({ { p.Position.x, p.Position.z }, p.Def->Obstacle * p.Scale });
		m_StaticObstacles = m_World.Obstacles;
		const GB::Heightmap& hm = m_Ground.TerrainPtr->GetHeightmap();
		m_World.BoundsMin = hm.GetMin() + glm::vec2(2.0f);
		m_World.BoundsMax = hm.GetMax() - glm::vec2(2.0f);
		// first person: walking pace of a person, not of the colony's characters; wading only knee-deep (the sea is the edge)
		m_Player.Config.WalkSpeed = 3.4f;
		m_Player.Config.RunSpeed = 6.2f;
		// the body, the wading and the stable-ground rules (Colliders.h PlayerBody: the test incremental_walk walks the same one)
		PlayerBody(m_Player.Config, m_Content.Hand.Controller, m_Solo.empty());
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
		if (m_Solo.empty())
		{
			// the solids with their shapes and heights as the loop stands now (Colliders.h): the phase of the house that stands, the
			// station, the stalls once open, the chutes with their trestles, the rubble until its pass opens
			m_World.Obstacles.clear();
			m_World.Solids.clear();
			WorldSolidsInput in;
			in.Data = &m_Content;
			in.Loop = &m_Game;
			in.Colliders = &m_Colliders;
			in.Placements = &m_Placements;
			in.Flume = &m_FlumeRun;
			in.Ground = [this](float x, float z) { return GroundAt({ x, z }); };
			in.PileFill = [this](const std::string& element)
			{
				for (const Pile& p : m_Piles)
					if (!p.Sale && p.Def && p.Def->Id == element) return static_cast<float>(m_Game.Count(p.Resource)) / static_cast<float>(p.Full);
				return 1.0f;
			};
			CollectWorldSolids(in, m_World.Solids);
			if (m_HasLook) AddDecorSolids(m_Look, m_DecorSolid, [this](const std::string& goal) { return There(goal); }, m_World.Solids);
			if (m_HasLook) AddDecorSolids(m_Look, VillagerSolids(), [](const std::string&) { return true; }, m_World.Solids);
			if (m_HasLook) AddDecorSolids(m_Look, ElderSolids(false), [](const std::string&) { return true; }, m_World.Solids);
			if (m_HasLook) AddDecorSolids(m_Look, ClayPieces(false), [](const std::string&) { return true; }, m_World.Solids);
			if (m_HasLook) AddDecorSolids(m_Look, ZipPieces(), [](const std::string&) { return true; }, m_World.Solids);
			m_YardSolid = -1;
			if (m_YardLine.Length() > 0.0f) { m_YardSolid = static_cast<int>(m_World.Solids.size()); m_World.Solids.push_back(YardSolid()); }
			return;
		}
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

	// --cam=x,y,z,yawDeg,pitchDeg[,hour]: a fixed camera (captures, the art comparison shots)
	void ParseFixedCamera(const std::string& value)
	{
		if (value.empty()) return;
		const std::vector<float> v = ParseNumbers(value);
		if (v.size() == 6) m_FixedHour = std::clamp(v[5], 0.0f, 24.0f);   // (a view at another hour)
		if (v.size() != 5 && v.size() != 6)
		{
			GB_CLIENT_WARN("Incremental: --cam wants x,y,z,yawDeg,pitchDeg[,hour] (got '{}')", value);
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
		if (m_HasLook) ApplyLookLight();
		if (m_HasLook) m_Ruins.Init(m_Look, [this](float x, float z) { return GroundAt({ x, z }); });
		if (m_HasLook) m_Lighthouse.Init(m_Look.Lamp, { m_Sea.get(), m_Horizon.get() });
		if (m_HasLook)
			m_Life.Init(m_Look.Life, std::string(GB_ASSET_DIR) + "/realistic/tex/", m_Scene.Env.Wind, [this](float x, float z) { return GroundAt({ x, z }); });
	}

	// The hidden story (Story.h): what has come of it since the last frame; a line of it is said low on the screen, once.
	void UpdateStory(float dt)
	{
		m_StoryAge += std::min(dt, 0.25f);   // (a slow frame does not swallow a line)
		if (m_Story.Empty() || !m_Solo.empty() || m_GateClock >= 0.0f) return;
		if (m_Game.Told.count("lit"))
			if (const int more = m_Game.GatherLights(); more > 0) AddFloater(m_Lang.Text(more == 1 ? "+1 light" : "+{0} lights", more), Rgba(255, 220, 140), true);
		StoryView view{ EyePosition(), LookDirection(), InMine() };
		if (view.Mine && !m_Mine.Started()) return;
		const StoryBeat* told = m_Story.Update(m_Game, view, dt, [this](const StoryProp& p) { return glm::vec3(StoryMatrix(p) * glm::vec4(p.Eye, 1.0f)); });
		if (!told) return;
		m_StoryLine = m_Lang.Text(told->Line);
		m_StoryAge = 0.0f;
	}

	// ---- the arrival (Arrival.h): how a new game starts
	void StartArrival()
	{
		if (m_Arrival.Empty() || !m_HasLook || !m_Solo.empty() || m_Blockout) return;
		m_ArrivalClock = 0.0f;
		m_ArrivalLooked = m_Leaving = false;
		m_ArrivalYaw = m_Arrival.At(0.0f).Yaw;
		m_Yaw = m_ArrivalYaw + kPi;
		m_Pitch = -0.02f;
		SteerArrival();
	}

	// The boat on the waves at the clock's moment, and the eyes on its thwart: they turn with it.
	void SteerArrival()
	{
		const Arrival::Pose pose = m_Leaving ? m_Arrival.Leaving(m_ArrivalClock) : m_Arrival.At(m_ArrivalClock);
		m_Yaw += std::remainder(pose.Yaw - m_ArrivalYaw, 2.0f * kPi);
		m_ArrivalYaw = pose.Yaw;
		if (!m_ArrivalLooked)
		{
			// toward the house, as far as one turns on a thwart; leaving, back at the dock
			const glm::vec2 to = PlanToWorld(m_Leaving ? m_Arrival.LeaveLook : m_Arrival.Look) - pose.At;
			m_Yaw = m_Leaving ? std::atan2(to.x, to.y) + kPi : pose.Yaw + kPi + std::clamp(std::remainder(std::atan2(to.x, to.y) - pose.Yaw, 2.0f * kPi), -1.5f, 1.5f) * std::clamp(0.35f + m_ArrivalClock / 30.0f, 0.0f, 1.0f);
		}
		const float wind = std::clamp(pose.Speed / 3.0f, 0.0f, 1.0f), t = m_ArrivalClock;
		glm::mat4 boat = ElementMatrix({ pose.At.x, 0.0f, pose.At.y }, glm::degrees(pose.Yaw), 1.0f);
		boat = Afloat(boat, 2.6f);
		boat = glm::rotate(boat, 0.022f * std::sin(1.15f * t) - 0.012f * wind, glm::vec3(1.0f, 0.0f, 0.0f));
		m_ArrivalBoat = glm::rotate(boat, 0.075f * wind + 0.03f * std::sin(0.83f * t), glm::vec3(0.0f, 0.0f, 1.0f));
		m_ArrivalEye = glm::vec3(m_ArrivalBoat * glm::vec4(m_Leaving ? m_Arrival.LeaveSeat : m_Arrival.Seat, 1.0f));
	}

	void UpdateArrival(const GB::IInputSource& input, float dt)
	{
		if (m_CursorCaptured)
		{
			const auto [dx, dy] = input.GetMouseDelta();
			if (std::fabs(dx) + std::fabs(dy) > 2.0 && m_ArrivalClock > 0.3f) m_ArrivalLooked = true;
			TurnView(static_cast<float>(dx), static_cast<float>(dy));
		}
		if (m_Audio && m_HullVoice == 0)   // the water along the hull
		{
			GB::PlayParams hull;
			hull.BusId = GB::Bus::Ambient;
			hull.Loop = true;
			hull.Volume = 0.22f;
			hull.Pitch = 0.8f;
			hull.FadeIn = 2.0f;
			m_HullVoice = m_Audio->Play("river", hull);
		}
		m_ArrivalClock += std::min(dt, 0.1f);   // (a frame that takes long does not eat the way)
		// skipped with Space: straight to the black at its end
		// (a round ends for all at once: a guest goes as far as the one whose island it is)
		if (input.IsKeyDown(GB::Key::Space) && m_ArrivalClock > 1.0f && !(m_Leaving && m_Party.Guest())) m_ArrivalClock = std::max(m_ArrivalClock, VoyageSeconds() - Arrival::kFade);
		SteerArrival();
		UpdateEffects(dt);
		if (m_ArrivalClock < VoyageSeconds()) return;
		if (!m_Leaving) Land();
		else if (!m_Party.Guest()) NextRound();
		else if (m_ArrivalClock > VoyageSeconds() + 15.0f) { m_ArrivalClock = -1.0f; m_Leaving = false; }   // (in the dark until the new round comes: UpdateParty. It never did)
	}
	float VoyageSeconds() const { return m_Leaving ? m_Arrival.LeaveSeconds : m_Arrival.Seconds; }

	// ---- the rounds (rounds.json; Rounds.cpp): the lights, the boat that waits by night, and the island left
	// The lighthouse burns and there is nothing left to buy: the boat comes at nightfall.
	bool LitForTheBoat() const { return m_HasLook && m_Arrival.LeaveSeconds > 0.0f && m_Game.CanLeave() && m_Game.Told.count("lit") > 0; }
	bool BoatWaits() const { return LitForTheBoat() && InHours(HourNow(), m_Content.Rounds.Leave); }
	bool BoatAt(glm::vec3& at) const
	{
		for (const MovingPart& m : m_Moving) if (m.Model == "real_llaut") { at = glm::vec3(m.Base[3]) + glm::vec3(0.0f, 0.7f, 0.0f); return true; }
		return false;
	}
	// The lights are looked at from the lighthouse's door: once lit, and in every round after the first.
	bool LightsAtTheDoor() const { return !m_Content.Rounds.Lamps.empty() && (LitForTheBoat() || (m_Game.Rounds.Done > 0 && !m_Story.CanChoose(m_Game))); }
	bool MooredBoat(glm::mat4& boat) const
	{
		for (const MovingPart& m : m_Moving) if (m.Model == "real_llaut") { boat = Afloat(m.Base * MotionMatrix(m.Move, m_Time, m.Running), 2.4f); return true; }
		return false;
	}
	// The lantern on its yard while it waits, and all the way out.
	bool BoatLantern(glm::mat4& at) const
	{
		if (m_ArrivalClock >= 0.0f ? !m_Leaving : !BoatWaits()) return false;
		glm::mat4 boat = m_ArrivalBoat;
		if (m_ArrivalClock < 0.0f && !MooredBoat(boat)) return false;
		at = glm::translate(boat, glm::vec3(0.10f, 2.12f, 1.89f));
		return true;
	}
	void OpenLights(bool boat)
	{
		m_Panel = true;
		m_PanelTab = 4;
		m_AtBoat = boat;
		SetCursorCaptured(false);
		PlaySfx("ui", 0.35f);
	}
	void GoAboard()
	{
		if (!BoatWaits()) return;
		if (m_Party.On()) { WaitAboard(); return; }
		m_Game.GatherLights();
		SaveNow();
		BeginLeaving();
	}
	// The way out, for everybody who is on the island.
	void BeginLeaving()
	{
		m_Panel = m_AtBoat = false;
		SetCursorCaptured(!m_FixedCamera);
		m_StoryLine.clear();
		m_Leaving = true;
		if (m_Party.On()) GB_CLIENT_INFO("Incremental: the boat goes with everybody aboard");
		m_ArrivalLooked = false;
		m_ArrivalClock = 0.0f;
		m_ArrivalYaw = m_Arrival.Leaving(0.0f).Yaw;
		m_Pitch = 0.03f;
		SteerArrival();
	}
	// The round is over: the island as at the start, with what stays; the finished game is set aside at the new one's first save.
	void NextRound()
	{
		Game next = m_Game;
		if (!next.NewRound(m_Placements, m_Story.Forget)) { m_ArrivalClock = -1.0f; m_Leaving = false; return; }
		const std::string map = m_Seen.Count() > 0 ? m_Seen.Text() : "";
		ClearGame();
		m_Game = std::move(next);
		if (!map.empty() && m_Seen.Read(map)) m_MapArt.Reveal(m_Seen);
		UpdateObstacles();
		ResetTracking();
		m_SetAside = true;
		m_Party.SyncNow();   // (the others wake on it)
		GB_CLIENT_INFO("Incremental: round {} begins: {} lights to spend, {} lamps", m_Game.Rounds.Done + 1, m_Game.Rounds.Lights, m_Game.Rounds.Lamps.size());
		StartArrival();
	}
	// The automatons that sat down on the dock.
	void DrawSitting()
	{
		for (size_t i = 0; i < m_Arrival.Sit.size(); ++i)
		{
			const glm::vec4& p = m_Arrival.Sit[i];
			const glm::vec2 at = PlanToWorld({ p.x, p.y });
			m_VisualCache->AddModel("real_old_bot_seated", 1.0f, 0, ElementMatrix({ at.x, m_World.GroundHeight(at.x, at.y) + p.w, at.y }, p.z, 1.0f), m_Scene);
		}
	}

	void Land()
	{
		m_ArrivalClock = -1.0f;
		if (m_Audio && m_HullVoice != 0) m_Audio->Mixer().Stop(m_HullVoice, 1.5f);
		m_HullVoice = 0;
		m_Yaw = glm::radians(m_Arrival.LandYaw);
		m_Pitch = glm::radians(-2.0f);
		UpdateObstacles();
		const glm::vec2 at = PlanToWorld(m_Arrival.Land);
		m_Player.SetPosition(m_World, at.x, at.y, m_Yaw);
		m_Game.Tell(m_Arrival.Beat);
		m_LandedAt = m_Time;
		m_StoryLine = m_Lang.Text(m_Game.Rounds.Done > 0 && !m_Arrival.AgainLanded.empty() ? m_Arrival.AgainLanded : m_Arrival.Landed);
		m_StoryAge = -1.2f;
		m_Holo.Boot(m_HoloTime + 2.4f);   // the lens they left there: the holograms open for the first time
		SaveNow();
	}

	// The black it opens and ends with, its lines and the title: nothing else is on the screen.
	void DrawArrival(float w, float h)
	{
		const float s = m_UiScale, t = m_ArrivalClock;
		ImDrawList* dl = ImGui::GetForegroundDrawList();
		const std::vector<Arrival::Said>& lines = m_Leaving ? m_Arrival.LeaveLines : m_Game.Rounds.Done > 0 && !m_Arrival.AgainLines.empty() ? m_Arrival.AgainLines : m_Arrival.Lines;
		if (const float black = Arrival::Black(t, VoyageSeconds()); black > 0.0f) dl->AddRectFilled({ 0.0f, 0.0f }, { w, h }, Rgba(0, 0, 0, static_cast<int>(255.0f * black)));
		const auto words = [&](const std::string& text, float size, float y, float alpha, ImU32 colour)
		{
			ImFont* font = m_FontBig ? m_FontBig : ImGui::GetFont();
			const ImVec2 sz = font->CalcTextSizeA(size, 0.8f * w, 0.8f * w, text.c_str());
			const ImVec2 at(0.5f * (w - sz.x), y - 0.5f * sz.y);
			for (const ImVec2 o : { ImVec2(1.5f, 1.5f), ImVec2(-1.0f, 1.0f), ImVec2(0.0f, 2.5f) })
				dl->AddText(font, size, { at.x + o.x * s, at.y + o.y * s }, Rgba(8, 10, 16, static_cast<int>(150.0f * alpha)), text.c_str(), nullptr, 0.8f * w);
			dl->AddText(font, size, at, Holo::Fade(colour, alpha), text.c_str(), nullptr, 0.8f * w);
		};
		const float big = m_FontBig ? m_FontBig->FontSize : ImGui::GetFontSize();
		float strength = 0.0f;
		if (const std::string* line = Arrival::Line(lines, t, strength)) words(m_Lang.Text(*line), 0.86f * big, 0.78f * h, strength, Rgba(236, 230, 216, 245));
		if (const float age = t - m_Arrival.TitleAt; !m_Leaving && age > 0.0f && age < m_Arrival.TitleFor && !m_Arrival.Title.empty())
			words(m_Arrival.Title, 1.9f * big, 0.24f * h, std::clamp(std::min(age / 1.2f, (m_Arrival.TitleFor - age) / 1.4f), 0.0f, 1.0f), Rgba(250, 244, 230));
		if (t > 2.0f && t < 9.0f && Arrival::Black(t, VoyageSeconds()) < 0.5f) words(m_Lang.Text("Space: skip"), 0.5f * big, h - 22.0f * s, 0.6f, Holo::Dim);
	}

	void ChooseEnd(int option)
	{
		const StoryChoice::Option* taken = m_Story.Choose(m_Game, option);
		if (!taken) return;
		m_StoryLine = m_Lang.Text(taken->Line);
		m_StoryAge = 0.0f;
		PlaySound(option == 0 ? "step_stone" : "step_wood", 0.5f, 0.8f);
	}

	// ---- the old automatons (elders.json; Elders.cpp)

	int ElderOf(const std::string& prop) const
	{
		if (!m_Content.Elders.There) return -1;
		for (size_t i = 0; i < m_Content.Elders.List.size(); ++i) if (m_Content.Elders.List[i].Prop == prop) return static_cast<int>(i);
		return -1;
	}

	bool ElderHome(int elder) const { return m_EldersHome.count(elder) > 0; }

	glm::vec3 ElderPlace(int elder) const
	{
		const glm::vec2 at = m_Content.Elders.List[static_cast<size_t>(elder)].PostAt;
		return { at.x, GroundAt(at), at.y };
	}

	// What stands in the way: each one where it sits, or at its post; `posts`: all the posts besides (the automatons' ways go round them).
	std::vector<DecorPiece> ElderSolids(bool posts) const
	{
		std::vector<DecorPiece> list;
		if (!m_Content.Elders.There) return list;
		for (size_t i = 0; i < m_Content.Elders.List.size(); ++i)
		{
			const ElderDef& d = m_Content.Elders.List[i];
			const StoryProp* p = m_Story.FindProp(d.Prop);
			const bool home = ElderHome(static_cast<int>(i));
			DecorPiece piece;
			if (p && (posts || !home)) { piece.Model = p->Model; piece.At = p->At; piece.Yaw = p->Yaw; piece.Height = GroundAt(p->At) + p->Lift; list.push_back(piece); }
			if (posts || home) { piece.Model = "real_elder_" + d.Id; piece.At = d.PostAt; piece.Yaw = d.PostYaw; piece.Height = GroundAt(d.PostAt); list.push_back(piece); }
		}
		return list;
	}

	// Mending one; those mended go to their posts once nobody looks; the smith's hammer; the porter's orders.
	void UpdateElders(float dt)
	{
		if (!m_HasLook || !m_Content.Elders.There) return;
		m_FrameDt = dt;
		const Game& g = m_Game;
		if (m_Mending >= 0)
		{
			const float before = m_MendClock;
			m_MendClock += dt;
			if (static_cast<int>(m_MendClock * 1.655f) != static_cast<int>(before * 1.655f)) PlaySfx("points", 0.35f, 0.08f, &m_MendAt);
			if (m_MendClock >= m_Content.Elders.Seconds) WakeElder(m_Mending);
		}
		constexpr float kUnseen = 22.0f;
		const glm::vec3 eye = EyePosition();
		for (size_t i = 0; i < m_Content.Elders.List.size(); ++i)
		{
			const int k = static_cast<int>(i);
			const ElderDef& d = m_Content.Elders.List[i];
			if (!g.ElderAwake(k) || k == m_Mending) continue;
			const glm::vec2 me(eye.x, eye.z);
			if (!ElderHome(k))
			{
				const StoryProp* p = m_Story.FindProp(d.Prop);
				if (InMine() || !p || (glm::length(p->At - me) > kUnseen && glm::length(d.PostAt - me) > kUnseen)) m_EldersHome.insert(k);
			}
			else if (d.Does == "hammer" && !InMine() && !Listens(k))
				if (const float now = std::fmod(m_Time, kHammer), was = std::fmod(m_Time - dt, kHammer); was < 0.62f * kHammer && now >= 0.62f * kHammer && glm::length(d.PostAt - me) < 30.0f)
				{
					const glm::vec3 at = ElderPlace(k) + glm::vec3(0.0f, 0.9f, 0.0f);
					PlaySfx("points", 0.5f, 0.05f, &at);
				}
		}
		if (g.Elders.Filled > m_OrdersAlone)
		{
			AddFloater(m_Lang.Text("Xisca has loaded the boat's whole order for you"), Rgba(255, 220, 140), true);
			PlaySfx("coins", 0.5f);
		}
		m_OrdersAlone = g.Elders.Filled;
	}

	static constexpr float kHammer = 1.5f;   // seconds from a blow to the next
	bool Listens(int elder) const { const glm::vec3 to = EyePosition() - ElderPlace(elder); return glm::length(glm::vec2(to.x, to.z)) < 3.2f; }

	void WakeElder(int elder)
	{
		m_Mending = -1;
		const ElderDef& d = m_Content.Elders.List[static_cast<size_t>(elder)];
		m_StoryLine = m_Lang.Text(d.Wake);
		m_StoryAge = -0.8f;
		PlaySfx("built", 0.6f);
		AddFloater(m_Lang.Text("{0} works again", m_Lang.Text(d.Title)), Rgba(255, 220, 140), true);
		AddFloater(ElderGift(d), Rgba(160, 230, 170), false);
	}

	void UseElder(const Target& t)
	{
		Game& g = m_Game;
		const ElderDef& d = m_Content.Elders.List[static_cast<size_t>(t.Index)];
		if (t.What == Target::Kind::ElderPart)
		{
			if (!g.TakePart(t.Index)) return;
			PlaySfx("pickup", 0.6f);
			AddFloater(m_Lang.Text("You keep it: {0}", m_Lang.Name("elderPart", d.Part, d.Part)), Rgba(255, 220, 140), true);
			SaveNow();
			return;
		}
		if (m_Mending >= 0) return;
		if (g.ElderAwake(t.Index))
		{
			if (m_StoryAge < 2.0f) return;
			size_t& next = m_ElderTells[t.Index];
			m_StoryLine = m_Lang.Text(d.Tells[next++ % d.Tells.size()]);
			m_StoryAge = 0.0f;
			return;
		}
		if (!g.Mend(t.Index)) { PlaySfx("tick", 0.4f); return; }
		for (const auto& [res, n] : d.Cost) AddFloater("-" + Big(n) + " " + ResourceName(res, n), Rgba(230, 180, 120), false);
		m_Mending = t.Index;
		m_MendClock = 0.0f;
		m_MendAt = t.Point;
		OnBought();
		SaveNow();
	}

	// What it does from then on, in numbers.
	std::string ElderGift(const ElderDef& d) const
	{
		if (d.Gift == "forge") return m_Lang.Text("Remaking a tool costs {0} % fewer coins", Pct(1.0f - d.Power));
		if (d.Gift == "woods") return m_Lang.Text("What you fell grows back {0} % sooner", Pct(1.0f - 1.0f / d.Power));
		if (d.Gift == "boat") return m_Lang.Text("Loads the boat's order alone with what is on your piles");
		if (d.Gift == "echo") return m_Lang.Text("Your whistle lasts {0} s", m_Lang.Num(m_Content.Hand.FindSkill("whistle") ? m_Content.Hand.FindSkill("whistle")->Seconds * d.Power : 0.0f, 0));
		return m_Lang.Text("While you are away the island works up to {0} h, at {1} % of its pace", m_Lang.Num(d.Power, 0), Pct(d.Rate));
	}

	// ---- the clay of the vega (clay.json; Clay.cpp): its kiln, the fire in it, what lies beside it and what its tiles have built
	std::vector<DecorPiece> ClayPieces(bool all) const
	{
		std::vector<DecorPiece> list;
		const ClayDef& d = m_Content.Clay;
		if (!d.There) return list;
		const auto add = [&](const std::string& model, glm::vec2 at, float yaw, float scale, float lift)
		{
			DecorPiece p;
			p.Model = model;
			p.At = at;
			p.Yaw = yaw;
			p.Scale = scale;
			p.Height = GroundAt(at) + lift;
			p.Hand = true;
			list.push_back(p);
		};
		add(all || m_Game.Clay.Built ? "real_kiln" : "real_kiln_ruin", d.KilnAt, d.KilnYaw, 1.0f, 0.0f);
		for (const ClayWork& w : d.Works)
			if (all || m_Game.Clay.Works.count(w.Id)) for (const ClayPiece& c : w.Pieces) add(c.Model, c.At, c.Yaw, c.Scale, c.Lift);
		return list;
	}

	// ---- the ways down (rides.json; Rides.h): the zip line's posts, cable and trolley, and who rides it or a log in the flume
	std::vector<DecorPiece> ZipPieces() const
	{
		std::vector<DecorPiece> list;
		const RidesDef& d = m_Content.Rides;
		if (!d.There) return list;
		for (size_t i = 0; i < d.Posts.size(); ++i)
		{
			DecorPiece p;
			p.Model = d.Posts[i].Model;
			p.At = d.Posts[i].At;
			p.Yaw = PostYaw(d, i);
			p.Height = GroundAt(p.At);
			p.Hand = true;
			list.push_back(p);
		}
		return list;
	}

	// A thing on a line: at `s` metres of it, its +z down the line.
	static glm::mat4 OnLine(const RideLine& line, float s)
	{
		const glm::vec3 at = line.At(s), d = line.Dir(s);
		const glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), at), std::atan2(d.x, d.z), glm::vec3(0, 1, 0));
		return glm::rotate(m, -std::asin(std::clamp(d.y, -1.0f, 1.0f)), glm::vec3(1, 0, 0));
	}

	void DrawZip()
	{
		if (!m_Content.Rides.There || m_ZipWay.Points.size() < 2) return;
		const std::vector<DecorPiece> posts = ZipPieces();
		for (const DecorPiece& p : posts) m_VisualCache->AddModel(p.Model, 1.0f, 0, ElementMatrix(glm::vec3(p.At.x, p.Height, p.At.y), p.Yaw, 1.0f), m_Scene, 220.0f);
		if (!m_Game.ZipBuilt)
		{
			const DecorPiece& p = posts.front();
			m_VisualCache->AddModel("real_zip_fallen", 1.0f, 0, ElementMatrix(glm::vec3(p.At.x, p.Height, p.At.y), p.Yaw, 1.0f), m_Scene, 60.0f);
			return;
		}
		for (size_t i = 1; i < m_ZipWay.Points.size(); ++i)
		{
			const glm::vec3 a = m_ZipWay.Points[i - 1], d = m_ZipWay.Points[i] - a;
			glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), a), std::atan2(d.x, d.z), glm::vec3(0, 1, 0));
			m = glm::rotate(m, -std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))), glm::vec3(1, 0, 0));
			m_VisualCache->AddModel("real_zip_cable", 1.0f, 0, glm::scale(m, glm::vec3(1.0f, 1.0f, glm::length(d) * 1.01f)), m_Scene, 120.0f);
		}
		if (m_Ride.What != Ride::Kind::Zip) m_VisualCache->AddModel("real_zip_trolley", 1.0f, 0, OnLine(m_ZipWay, m_Content.Rides.Zip.From + m_Content.Rides.Zip.Ahead), m_Scene, 60.0f);
	}

	// What the rider sees of the ride: both hands on the trolley's bar, or the log under them.
	void AddRide()
	{
		const RideDef& d = m_Ride.What == Ride::Kind::Zip ? m_Content.Rides.Zip : m_Content.Rides.Flume;
		if (m_Ride.What == Ride::Kind::Flume)
		{
			const glm::mat4 log = glm::translate(OnLine(m_FlumeWay, m_Ride.S()), glm::vec3(0.0f, 0.22f + m_RideShake, 1.0f));
			AddElement("log_lying", log);
			return;
		}
		if (m_Ride.Now == Ride::Phase::Leave) { m_VisualCache->AddModel("real_zip_trolley", 1.0f, 0, OnLine(m_ZipWay, m_Ride.S() + d.Ahead), *m_Draw); return; }
		const glm::mat4 trolley = OnLine(m_ZipWay, m_Ride.S() + d.Ahead);
		m_VisualCache->AddModel("real_zip_trolley", 1.0f, 0, trolley, *m_Draw);
		if (m_Ride.Now != Ride::Phase::Go) return;
		for (const float x : { -0.2f, 0.2f })
		{
			glm::mat4 hand = glm::translate(trolley, glm::vec3(x, -0.45f, 0.0f));
			hand = glm::rotate(hand, kPi, glm::vec3(0, 1, 0));   // (the fist is made for a hand that looks to -z)
			m_VisualCache->AddModel("inc_hand", 1.0f, 0, glm::scale(hand, glm::vec3(x > 0.0f ? -0.8f : 0.8f, 0.8f, 0.8f)), *m_Draw);
		}
	}

	void StartRide(Ride::Kind kind)
	{
		const bool zip = kind == Ride::Kind::Zip;
		const RideLine& line = zip ? m_ZipWay : m_FlumeWay;
		const RideDef& d = zip ? m_Content.Rides.Zip : m_Content.Rides.Flume;
		if (m_Ride.On() || line.Points.size() < 2) return;
		m_Ride.Begin(kind, d, line, m_Player.GetPosition(), GroundAt(d.Land));
		m_RideTurn = 100.0f;
		m_RideShake = 0.0f;
		m_RideClock = 0.0f;
		m_Charge = -1.0f;
		m_SwingTime = 1e9f;
		PlaySound("step_wood", zip ? 0.8f : 0.6f, 0.7f);
	}

	void StopRide()
	{
		m_Ride.Cancel();
		m_RideShake = 0.0f;
		if (m_Audio && m_RideVoice != 0) m_Audio->Mixer().Stop(m_RideVoice, 0.35f);
		m_RideVoice = 0;
	}

	// Down the line instead of on foot: the player goes with it, the view turns as it turns, the load stays in the arms.
	void UpdateRide(float dt)
	{
		const Ride::Phase before = m_Ride.Now;
		const bool zip = m_Ride.What == Ride::Kind::Zip, on = m_Ride.Step(std::min(dt, 0.25f));
		const glm::vec3 feet = m_Ride.Feet();
		if (!on)
		{
			StopRide();
			m_Player.SetPosition(m_World, feet.x, feet.z, m_Yaw);
			PlaySound(zip ? "step_stone" : "step_wood", 0.7f, 0.9f);
			m_Trauma = std::min(1.0f, m_Trauma + 0.15f);
			return;
		}
		const float yaw = m_Ride.Yaw();
		if (m_Ride.Now == Ride::Phase::Board) m_Yaw += std::remainder(yaw - m_Yaw, 2.0f * kPi) * std::min(1.0f, 4.0f * dt);   // (turned to where it goes)
		else if (m_RideTurn < 10.0f) m_Yaw += std::remainder(yaw - m_RideTurn, 2.0f * kPi);
		m_RideTurn = yaw;
		m_RideWorld.GroundHeight = [y = feet.y](float, float) { return y; };
		m_Player.SetPosition(m_RideWorld, feet.x, feet.z, m_Yaw);
		const float pace = m_Ride.Now == Ride::Phase::Board ? 0.0f : m_Ride.V / 10.0f;
		m_RideShake = zip ? 0.012f * pace * std::sin(m_Time * 31.0f) : 0.045f * pace * std::sin(m_Time * 9.0f) + 0.012f * pace * std::sin(m_Time * 23.0f);
		if (!zip && m_Ride.Now == Ride::Phase::Go) m_Game.PushFloating(m_Ride.Share(), 2.4f / std::max(m_FlumeWay.Length(), 1.0f));
		if (m_Ride.Now == Ride::Phase::Go && before == Ride::Phase::Board && m_Audio && m_Audio->HasDevice())
		{
			GB::PlayParams rush;
			rush.BusId = GB::Bus::Ambient;
			rush.Loop = true;
			rush.Volume = zip ? 0.5f : 0.4f;
			rush.Pitch = zip ? 1.5f : 1.15f;
			rush.FadeIn = 0.8f;
			m_RideVoice = m_Audio->Play(zip ? "wind" : "river", rush);
		}
		if (m_Ride.Now == Ride::Phase::Go && (m_RideClock -= dt) <= 0.0f)
		{
			// the wheels on the cable; the log against the boards
			m_RideClock = zip ? 0.28f : 0.55f;
			if (zip) PlaySfx("squeal", 0.03f + 0.05f * pace, 0.05f);
			else PlaySound("step_wood", 0.55f + 0.2f * pace, 0.35f);
		}
	}

	// E at the tower's foot: its cable, once; then down.
	void UseZip()
	{
		Game& g = m_Game;
		const RidesDef& d = m_Content.Rides;
		if (g.ZipBuilt) { StartRide(Ride::Kind::Zip); return; }
		if (!g.BuyZip()) { PlaySfx("tick", 0.4f); return; }
		for (const auto& [res, n] : d.Cost) AddFloater("-" + Big(n) + " " + ResourceName(res, n), Rgba(230, 180, 120), false);
		AddFloater(m_Lang.Text("The zip line has its cable again"), Rgba(255, 220, 140), true);
		PlaySfx("built", 0.7f);
		m_StoryLine = m_Lang.Text(d.Opened);
		m_StoryAge = -1.5f;
		OnBought();
		SaveNow();
	}

	void ZipLabel(std::string& name, std::string& action) const
	{
		const RidesDef& d = m_Content.Rides;
		name = m_Lang.Text(m_Game.ZipBuilt ? "The zip line to the cove" : "An old zip line without its cable");
		if (m_Game.ZipBuilt) { action = m_Lang.Text("[E] down to the sale box, with all you carry"); return; }
		action = (m_Game.CanAfford(d.Cost) ? m_Lang.Text("[E] put the cable up: {0}", CostText(d.Cost)) : m_Lang.Text("To put the cable up: {0}", CostText(d.Cost))) + "\n" + m_Lang.Text("Bought once: from the mine to the sale box, with all you carry");
	}

	void UpdateZip()
	{
		const bool open = m_Game.ZipOpen();
		if (open && !m_ZipWasOpen && !m_Game.ZipBuilt) AddFloater(m_Lang.Text("In the mine's yard there is an old zip line down to the cove: it only lacks its cable"), Rgba(255, 220, 140), true);
		m_ZipWasOpen = open;
	}

	float Flame() const { return 0.86f + 0.09f * std::sin(m_Time * 11.3f) + 0.07f * std::sin(m_Time * 17.9f + 1.3f); }

	void DrawClay()
	{
		const ClayDef& d = m_Content.Clay;
		if (!d.There) return;
		const ClayState& k = m_Game.Clay;
		const std::vector<DecorPiece> pieces = ClayPieces(false);
		for (const DecorPiece& p : pieces)
		{
			glm::mat4 m = ElementMatrix(glm::vec3(p.At.x, p.Height, p.At.y), p.Yaw, p.Scale);
			for (const ClayWork& w : d.Works) for (const ClayPiece& c : w.Pieces)
				if (c.Spin != 0.0f && c.Model == p.Model) m = glm::rotate(m, glm::radians(c.Spin) * m_Time, glm::vec3(0, 0, 1));
			m_VisualCache->AddModel(p.Model, 1.0f, 0, m, m_Scene, 140.0f);
		}
		if (!k.Built) return;
		const float ground = GroundAt(d.KilnAt);
		if (k.Burning > 0)
		{
			for (const DecorPiece& p : pieces)
			{
				if (p.Model != "real_kiln" && p.Model != "real_kiln_small") continue;
				const size_t first = m_Scene.Objects.size();
				const glm::mat4 m = ElementMatrix(glm::vec3(p.At.x, p.Height, p.At.y), p.Yaw, p.Model == "real_kiln_small" ? 0.72f : 1.0f);
				m_VisualCache->AddModel("real_kiln_fire", 1.0f, 0, glm::scale(m, glm::vec3(1.0f, 0.75f + 0.35f * Flame(), 1.0f)), m_Scene, 70.0f);
				for (size_t i = first; i < m_Scene.Objects.size(); ++i) m_Scene.Objects[i].Mat.Emissive *= Flame();
			}
		}
		// beside it: the clay that waits to go in, the tiles that came out
		const auto beside = [&](const std::string& model, glm::vec2 local, float turn)
		{
			const float yaw = glm::radians(d.KilnYaw);
			const glm::vec2 at = d.KilnAt + glm::vec2(std::cos(yaw) * local.x + std::sin(yaw) * local.y, -std::sin(yaw) * local.x + std::cos(yaw) * local.y);
			if (std::fabs(GroundAt(at) - ground) < 0.6f) m_VisualCache->AddModel(model, 1.0f, 0, ElementMatrix(glm::vec3(at.x, GroundAt(at), at.y), d.KilnYaw + turn, 1.0f), m_Scene, 60.0f);
		};
		if (k.Loaded > 0) beside("real_clay_heap", { -1.15f, 1.85f }, 100.0f);
		if (const int tiles = k.Ready + m_Game.Count(d.Output); tiles > 0) beside("real_tile_stack_" + std::to_string(tiles <= 12 ? 0 : tiles <= 36 ? 1 : 2), { 1.15f, 2.15f }, 84.0f);
	}

	void UpdateClay(float dt)
	{
		(void)dt;
		const Game& g = m_Game;
		const bool open = g.ClayOpen();
		if (open && !m_ClayWasOpen && !g.Clay.Built)
		{
			AddFloater(m_Lang.Text("There is an old kiln in the vega, by the bridge: it can be rebuilt"), Rgba(255, 220, 140), true);
			PlaySfx("points", 0.4f);
		}
		m_ClayWasOpen = open;
		if (m_ClayBurned > 0 && g.Clay.Burning == 0 && !g.Clay.ByBot)
		{
			AddFloater(m_Lang.Text("The kiln is done: open it now and more tiles come out whole"), Rgba(255, 190, 90), true);
			PlaySfx("bell", 0.4f, 0.02f);
		}
		m_ClayBurned = g.Clay.Burning;
	}

	// E at the kiln: rebuilt, opened and emptied, loaded or lit, whichever comes next.
	void UseKiln()
	{
		Game& g = m_Game;
		const ClayDef& d = m_Content.Clay;
		switch (g.KilnNow())
		{
		case KilnUse::Rebuild:
			if (!g.RebuildKiln()) { PlaySfx("tick", 0.4f); return; }
			for (const auto& [res, n] : d.Cost) AddFloater("-" + Big(n) + " " + ResourceName(res, n), Rgba(230, 180, 120), false);
			AddFloater(m_Lang.Text("The kiln stands again"), Rgba(255, 220, 140), true);
			PlaySfx("built", 0.7f);
			m_StoryLine = m_Lang.Text(d.Opened);
			m_StoryAge = -1.5f;
			OnBought();
			SaveNow();
			return;
		case KilnUse::Take:
		{
			const int more = g.OpenKiln(), n = g.TakeTiles();
			if (more > 0) { AddFloater(m_Lang.Text("Opened on time: {0} tiles more", more), Rgba(255, 190, 90), true); PlaySfx("crit", 0.4f); }
			if (n > 0) { AddFloater("+" + std::to_string(n) + " " + ResourceName(d.Output, n), Rgba(235, 150, 100), false); PlaySfx("pickup", 0.6f); }
			else if (more == 0) PlaySfx("tick", 0.4f);
			return;
		}
		case KilnUse::Load:
			if (const int n = g.LoadKiln(); n > 0) { AddFloater("-" + std::to_string(n) + " " + ResourceName(d.Input, n), Rgba(230, 180, 120), false); PlaySfx("hit_stone", 0.4f); }
			return;
		case KilnUse::Light:
			if (!g.LightKiln()) return;
			AddFloater(m_Lang.Text("Lit: {0} tiles in {1} s", g.Clay.Burning, m_Lang.Num(d.Seconds, 0)), Rgba(255, 190, 90), true);
			PlaySfx("lamp", 0.8f);
			return;
		case KilnUse::None: PlaySfx("tick", 0.4f); return;
		}
	}

	void BuildClayWork()
	{
		Game& g = m_Game;
		const ClayWork* w = g.NextClayWork();
		if (!w) return;
		if (!g.BuildClayWork()) { PlaySfx("tick", 0.4f); return; }
		for (const auto& [res, n] : w->Cost) AddFloater("-" + Big(n) + " " + ResourceName(res, n), Rgba(230, 180, 120), false);
		AddFloater(m_Lang.Text("{0}: built", m_Lang.Name("clayWork", w->Id, w->Id)), Rgba(255, 220, 140), true);
		AddFloater(ClayGain(*w), Rgba(160, 230, 170), false);
		PlaySfx("built", 0.6f);
		OnBought();
		SaveNow();
	}

	std::string ClayGain(const ClayWork& w) const
	{
		if (w.Gift == "dig") return m_Lang.Text("Each block dug gives x{0} clay", m_Lang.Num(w.Power, 0));
		if (w.Gift == "grow") return m_Lang.Text("The garden ripens x{0} as fast", m_Lang.Num(w.Power, 1));
		return m_Lang.Text("Each firing takes x{0} clay", m_Lang.Num(w.Power, 0));
	}

	std::map<std::string, int> NodeGives(const NodeInstance& n) const
	{
		std::map<std::string, int> gives = n.Rule->Yield;
		for (auto& [res, count] : gives) count = m_Game.YieldOf(n, count);
		return gives;
	}

	void KilnLabel(std::string& name, std::string& action) const
	{
		const Game& g = m_Game;
		const ClayDef& d = m_Content.Clay;
		const ClayState& k = g.Clay;
		name = m_Lang.Text(k.Built ? "The kiln of the vega" : "An old kiln in ruins");
		if (!k.Built)
		{
			action = (g.CanAfford(d.Cost) ? m_Lang.Text("[E] rebuild it: {0}", CostText(d.Cost)) : m_Lang.Text("To rebuild it: {0}", CostText(d.Cost))) + "\n"
				+ m_Lang.Text("It fires the clay of the pit: tiles at {0} coins", Big(g.UnitPrice(d.Output, g.Stats())));
			return;
		}
		const auto line = [&](const std::string& text) { action += (action.empty() ? "" : "\n") + text; };
		if (k.Burning > 0) line(m_Lang.Text("Firing {0} tiles: {1} s left", k.Burning, static_cast<int>(std::ceil(k.Left))));
		const std::string in = std::to_string(k.Loaded) + "/" + std::to_string(g.KilnMost()) + " " + ResourceName(d.Input, 2);
		switch (g.KilnNow())
		{
		case KilnUse::Take:
			line(g.Room(d.Output) <= 0 ? m_Lang.Text("Your load is full: sell at the box")
				: k.Cooling > 0.0f ? m_Lang.Text("[E] open it now: {0} tiles and +{1} % more ({2} s)", k.Ready, Pct(d.DrawBonus), static_cast<int>(std::ceil(k.Cooling))) : m_Lang.Text("[E] take the tiles: {0}", k.Ready));
			break;
		case KilnUse::Load: line(m_Lang.Text("[E] put the clay in: {0}", in)); break;
		case KilnUse::Light: line(m_Lang.Text("[E] light it with {0} logs: {1}", g.KilnFuel(k.Loaded), in)); break;
		default:
			if (k.Loaded < d.Least) line(m_Lang.Text("Bring clay from the pit: {0}", in));
			else if (k.Burning == 0) line(m_Lang.Text("To light it: {0}/{1} logs. {2}", g.Available(d.Fuel), g.KilnFuel(k.Loaded), in));
			else line(in);
		}
		if (const ClayWork* w = g.NextClayWork())
			line((g.CanAfford(w->Cost) ? "[R] " : "") + m_Lang.Name("clayWork", w->Id, w->Id) + ": " + CostText(w->Cost) + "\n" + ClayGain(*w));
	}

	// ---- the village that comes back (village.json; Village.cpp)
	const VillagePart& VillageAt(const Target& t) const { return m_Content.Village.Parts[static_cast<size_t>(t.Index)]; }

	std::string VillageName(const std::string& part) const { return m_Lang.Name("village", part, part); }

	// The part that can be repaired now ("" none).
	std::string VillageNews() const
	{
		for (const VillagePart& p : m_Content.Village.Parts) if (m_Game.VillageOpen(p.Id)) return p.Id;
		return "";
	}

	// How much of the ruins' cold air is left: less with each part back.
	float VillageGloom() const
	{
		const size_t all = m_Content.Village.Parts.size();
		return all == 0 ? 1.0f : 1.0f - 0.85f * static_cast<float>(m_Game.Village.Back.size()) / static_cast<float>(all);
	}

	bool VillagerHere(const LookPerson& p) const { return (p.Needs.empty() || There(p.Needs)) && (p.Hours == glm::vec2(0.0f) || InHours(HourNow(), p.Hours)); }

	std::vector<DecorPiece> VillagerSolids() const
	{
		std::vector<DecorPiece> list;
		for (const LookPerson& p : m_Look.Villagers)
		{
			if (!VillagerHere(p)) continue;
			DecorPiece d;
			d.Model = "villager";   // (a round of its own in the look's solids)
			d.At = p.At;
			d.Height = GroundAt(p.At);
			d.Hand = true;
			list.push_back(d);
		}
		return list;
	}

	void UpdateVillage(float dt)
	{
		const Game& g = m_Game;
		m_ForgeAge = std::min(9.0f, m_ForgeAge + dt);
		if (!m_HasLook || !m_Content.Village.There) return;
		if (const std::string part = VillageNews(); part != m_VillageTold)
		{
			if (!part.empty())
			{
				AddFloater(m_Lang.Text("The village: {0} can be repaired", VillageName(part)), Rgba(255, 220, 140), true);
				PlaySfx("points", 0.4f);
			}
			m_VillageTold = part;
		}
		// its people, near enough to be seen
		int here = 0;
		for (size_t i = 0; i < m_Look.Villagers.size(); ++i)
		{
			const LookPerson& p = m_Look.Villagers[i];
			const size_t place = static_cast<size_t>(kPlayersMost) + i;
			const bool on = VillagerHere(p);
			here = 31 * here + on;
			const glm::vec3 at(p.At.x, GroundAt(p.At) + p.Lift, p.At.y), eye = EyePosition();
			if (!on || InMine() || glm::length(at - eye) > 90.0f || !m_People.Load(m_ContentDir, GB_ASSET_DIR)) { m_People.Remove(place); continue; }
			PersonState s;
			s.At = at;
			s.Yaw = glm::radians(p.Yaw);
			// (who only stands turns to whoever comes close)
			if (const glm::vec2 to(eye.x - at.x, eye.z - at.z); p.Act != "sit" && glm::length(to) < 3.5f) s.Yaw = std::atan2(to.x, to.y);
			s.Act = p.Act;
			if (p.Every > 0.0f)
			{
				const float turn = m_Time / p.Every + 0.37f * static_cast<float>(i);
				s.ActCount = static_cast<int>(turn) % 256;
				if (glm::fract(turn) * p.Every > p.Lasts) s.Act.clear();
			}
			m_People.Update(place, s, dt, p.Body);
		}
		if (here != m_VillagersSeen) { m_VillagersSeen = here; UpdateObstacles(); }
		// the last line, in the square, on a night of lights
		if (const VillagePart* f = m_Content.Village.Find("feast"); f && !g.Village.Feast && g.FeastTime() && m_ArrivalClock < 0.0f && glm::length(glm::vec2(EyePosition().x, EyePosition().z) - f->At) < 7.0f)
		{
			m_Game.FirstUse("feast");
			m_StoryLine = m_Lang.Text(m_Content.Village.FeastLine);
			m_StoryAge = -1.0f;
			PlaySfx("bell", 0.35f, 0.02f);
			SaveNow();
		}
	}

	void UseVillage(const Target& t)
	{
		Game& g = m_Game;
		const VillageDef& d = m_Content.Village;
		const VillagePart& p = VillageAt(t);
		if (!g.VillageHere(p.Id))
		{
			if (!g.RestoreVillage(p.Id)) { PlaySfx("tick", 0.4f); return; }
			for (const auto& [res, n] : p.Cost) AddFloater("-" + Big(n) + " " + ResourceName(res, n), Rgba(230, 180, 120), false);
			AddFloater(m_Lang.Text("{0}: repaired", VillageName(p.Id)), Rgba(255, 220, 140), true);
			AddFloater(m_Lang.Text("+1 light"), Rgba(255, 206, 60), false);
			PlaySfx("built", 0.7f);
			m_StoryLine = m_Lang.Text(p.Opened);
			m_StoryAge = -1.5f;
			OnBought();
			UpdateObstacles();
			SaveNow();
			return;
		}
		if (p.Id == "fountain")
		{
			if (!g.Drink()) { PlaySfx("tick", 0.4f); return; }
			AddFloater(VillageGain(p.Id), Rgba(140, 210, 240), true);
			PlaySfx("splash", 0.5f, 0.05f);
			DoAct("stoop");
			return;
		}
		if (p.Id == "forge")
		{
			const ForgeDesign* f = g.ForgeNow();
			const int batch = g.Village.Piece.empty() ? g.ForgeBatch() : g.Village.Batch;
			const CarveResult r = g.Forge();
			if (r != CarveResult::None && r != CarveResult::Started) { m_ForgeAge = 0.0f; DoAct("work"); m_Fx.Strike(AnvilAt(), glm::vec3(0, 1, 0), "stone", r == CarveResult::Joint ? 0 : 1); PlaySfx("hit_stone", r == CarveResult::Joint ? 0.5f : 0.8f); }
			if (r == CarveResult::None && g.Village.Piece.empty()) PlaySfx("tick", 0.4f);
			if (r == CarveResult::Started)
			{
				for (const auto& [res, n] : f->Cost) AddFloater("-" + Big(n * batch) + " " + ResourceName(res, n * batch), Rgba(230, 180, 120), false);
				PlaySfx("lamp", 0.8f);
			}
			if (r == CarveResult::Good) AddFloater(m_Lang.Text("A clean blow: x{0}", d.Good), Rgba(255, 206, 60), false);
			if (r == CarveResult::Done)
			{
				AddFloater("+" + std::to_string(batch) + " " + ResourceName(f->Id, batch), Rgba(160, 230, 170), true);
				PlaySfx("built", 0.5f);
				SaveNow();
			}
			return;
		}
		if (p.Id != "market" && p.Id != "neighbour") return;
		const std::string res = (p.Id == "market" ? g.Village.Market : g.Village.Errand).Resource;
		const AskResult r = p.Id == "market" ? g.SellMarket() : g.GiveErrand();
		if (r.Count <= 0) { PlaySfx("tick", 0.4f); return; }
		AddFloater("-" + std::to_string(r.Count) + " " + ResourceName(res, r.Count) + "  +" + Big(static_cast<double>(r.Coins)) + " " + ResourceName("coin", 2), Rgba(160, 210, 120), r.Done);
		m_Fx.Coins(t.Point, static_cast<int>(std::min<long long>(r.Coins, 1000000)));
		PlaySfx("coins", 0.6f);
		m_CoinPulse = 1.0f;
		if (!r.Line.empty()) { m_StoryLine = m_Lang.Text(r.Line); m_StoryAge = -0.6f; }
		if (r.Done) SaveNow();
	}

	glm::vec3 AnvilAt() const
	{
		const glm::vec2 at = PlanToWorld(m_Look.Anvil);
		return { at.x, GroundAt(at) + 0.82f, at.y };
	}

	// What a part gives, for good.
	std::string VillageGain(const std::string& part) const
	{
		const VillageDef& d = m_Content.Village;
		if (part == "fountain") return m_Lang.Text("+{0} % walking and load for {1} s", PctFine(d.DrinkPower), m_Lang.Num(d.DrinkSeconds, 0));
		if (part == "forge") return m_Lang.Text("Ore becomes pieces worth much more");
		if (part == "market") return m_Lang.Text("One product a day at +{0} %", Pct(static_cast<float>(d.Market.Bonus)));
		if (part == "neighbour") return m_Lang.Text("One errand a day at +{0} %", Pct(static_cast<float>(d.Errand.Bonus)));
		return m_Lang.Text("The square lights up every night");
	}

	void VillageLabel(const Target& t, std::string& name, std::string& action, float& health) const
	{
		const Game& g = m_Game;
		const VillageDef& d = m_Content.Village;
		const VillagePart& p = VillageAt(t);
		name = UpperFirst(VillageName(p.Id));
		if (!g.VillageBack(p.Id))
		{
			const std::string gives = m_Lang.Text("Reward: {0}", VillageGain(p.Id)) + "\n" + m_Lang.Text("+1 light");
			if (g.Rounds.Done + 1 < p.Round) action = m_Lang.Text("Locked: round {0}", p.Round);
			else if (!g.VillageOpen(p.Id)) action = m_Lang.Text("Locked: repair the rest of the village");
			else action = g.CanAfford(p.Cost) ? m_Lang.Text("[E] repair: {0}", CostText(p.Cost)) : m_Lang.Text("Cost: {0}", CostText(p.Cost));
			action += "\n" + gives;
			return;
		}
		if (p.Id == "fountain") { action = g.CanDrink() ? m_Lang.Text("[E] drink: {0}", VillageGain(p.Id)) : m_Lang.Text("You are not thirsty"); return; }
		if (p.Id == "forge")
		{
			const ForgeDesign* f = g.ForgeNow();
			const VillageState& v = g.Village;
			if (!v.Piece.empty())
			{
				name += " \xC2\xB7 " + std::to_string(v.Batch) + " " + ResourceName(f->Id, v.Batch);
				health = v.Heat > 0.0f ? 1.0f - v.Heat / std::max(d.Heat, 0.1f) : static_cast<float>(v.Blows) / static_cast<float>(f->Blows);
				action = v.Heat > 0.0f ? m_Lang.Text("Heating: {0} s", static_cast<int>(std::ceil(v.Heat))) : m_Lang.Text("[E] strike, with the mark in the gold: x{0}", d.Good);
				return;
			}
			const int n = g.ForgeBatch();
			std::map<std::string, int> cost;
			for (const auto& [res, k] : f->Cost) cost[res] = k * std::max(n, 1);
			cost[d.Fuel] += 1;
			action = (n > 0 ? m_Lang.Text("[E] forge: {0}", std::to_string(n) + " " + ResourceName(f->Id, n)) : UpperFirst(ResourceName(f->Id, 1))) + "\n" + CostText(cost) + "\n"
				+ m_Lang.Text("{0} coins at the box", Big(g.UnitPrice(f->Id, g.Stats()))) + "\n" + m_Lang.Text("[R] another design");
			return;
		}
		if (p.Id == "feast") return;
		const bool market = p.Id == "market";
		const AskDef& ask = market ? d.Market : d.Errand;
		const AskState& a = market ? g.Village.Market : g.Village.Errand;
		if (a.Count == 0) { action = InHours(g.Hour(), ask.Hours) ? m_Lang.Text("Nothing for now") : m_Lang.Text("Opens in the morning"); return; }
		name += "  -  " + std::to_string(a.Given) + "/" + std::to_string(a.Count) + " " + ResourceName(a.Resource, a.Count);
		health = static_cast<float>(a.Given) / static_cast<float>(a.Count);
		if (a.Done()) { action = m_Lang.Text("Done for today"); return; }
		const int take = g.AskTakes(a);
		action = take > 0 ? m_Lang.Text("[E] hand over {0}: +{1} coins", std::to_string(take) + " " + ResourceName(a.Resource, take), Big(std::round(g.AskPrice(a, ask) * take))) : m_Lang.Text("Bring {0}", ResourceName(a.Resource));
		action += "\n" + m_Lang.Text("Pays +{0} %", Pct(static_cast<float>(ask.Bonus)));
	}

	void DrawForge()
	{
		if (!m_HasLook || m_Game.Village.Piece.empty() || !m_Game.VillageBack("forge")) return;
		// what is in the fire, then on the anvil, red
		const glm::vec2 hearth = PlanToWorld(m_Look.Hearth);
		const bool hot = m_Game.Village.Heat <= 0.0f;
		const glm::vec3 at = hot ? AnvilAt() + glm::vec3(0.0f, m_ForgeAge < 0.15f ? 0.01f : 0.0f, 0.0f) : glm::vec3(hearth.x, GroundAt(hearth) + 0.92f, hearth.y);
		const size_t first = m_Scene.Objects.size();
		m_VisualCache->AddModel("real_village_billet", 1.0f, 0, glm::rotate(glm::translate(glm::mat4(1.0f), at), 0.5f, glm::vec3(0, 1, 0)), m_Scene, 50.0f);
		const float glow = hot ? 0.8f + 0.2f * Flame() : 1.0f - m_Game.Village.Heat / std::max(m_Content.Village.Heat, 0.1f);
		for (size_t i = first; i < m_Scene.Objects.size(); ++i) m_Scene.Objects[i].Mat.Emissive *= glow;
	}

	// ---- the hand lantern (hands.json tools, role light): lit it hangs from the left hand; put out, it hangs from the belt and is not seen
	bool LanternHeld() const { return m_Game.HandLight() && !Waiting() && !m_FixedCamera && !m_Title && m_ArrivalClock < 0.0f && !m_Ride.On(); }
	glm::vec3 LanternAt() const
	{
		const glm::vec3 f = LookDirection(), r = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0)));
		return EyePosition() + 0.55f * f - 0.30f * r - glm::vec3(0.0f, 0.22f, 0.0f);
	}
	void AddLantern(const glm::mat4& frame)
	{
		glm::mat4 at = frame;
		const float step = 0.008f * std::sin(m_Time * 1.7f);
		at[3] = glm::vec4(EyePosition() - 0.40f * glm::vec3(frame[0]) + (-0.10f + step) * glm::vec3(frame[1]) - 0.66f * glm::vec3(frame[2]), 1.0f);
		const glm::mat4 hand = glm::scale(glm::rotate(glm::rotate(at, glm::radians(14.0f), glm::vec3(0, 1, 0)), glm::radians(34.0f), glm::vec3(1, 0, 0)), glm::vec3(0.8f)) * glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(0, 0, 1));
		m_VisualCache->AddModel("real_hand_left", 1.0f, 0, hand, *m_Draw);
		// upright from the fist, swinging a little behind what one does
		glm::mat4 hung = glm::translate(glm::mat4(1.0f), glm::vec3(hand * glm::vec4(0.0f, 0.0f, -0.02f, 1.0f)));
		hung = glm::rotate(hung, m_Yaw, glm::vec3(0, 1, 0));
		hung = glm::rotate(hung, 0.05f * std::sin(m_Time * 2.1f), glm::vec3(0, 0, 1));
		m_VisualCache->AddModel("real_hand_lantern", 1.0f, 0, glm::scale(hung, glm::vec3(0.62f)), *m_Draw);
	}

	// ---- the rod (fishing.json; Fishing.cpp)
	// Where the line of sight meets a water the rod reaches, clear of the ground and of the dock; -1: none.
	int WaterLookedAt(const glm::vec3& eye, const glm::vec3& dir, glm::vec3& point) const
	{
		if (dir.y > -0.03f) return -1;
		const std::vector<FishingWater>& waters = m_Content.Fishing.Waters;
		for (size_t i = 0; i < waters.size(); ++i)
		{
			const FishingWater& w = waters[i];
			const float t = (w.Level - eye.y) / dir.y;
			const glm::vec3 p = eye + dir * t;
			const glm::vec2 q(p.x, p.z);
			if (t <= 0.0f || !m_Game.WaterOpen(static_cast<int>(i)) || glm::length(q - w.At) > w.Radius || glm::length(q - glm::vec2(eye.x, eye.z)) > m_Content.Fishing.Reach || GroundAt(q) > w.Level - 0.08f) continue;
			bool clear = std::none_of(m_Look.Decks.begin(), m_Look.Decks.end(), [&](const Look::Deck& d) { return q.x > d.Min.x - 0.2f && q.x < d.Max.x + 0.2f && q.y > d.Min.y - 0.2f && q.y < d.Max.y + 0.2f; });
			for (const GB::SolidObstacle& o : m_World.Solids)   // (not into the moored boat, nor onto a stone)
			{
				if (!clear) break;
				if (o.Top < w.Level + 0.1f) continue;
				const glm::vec2 d = q - o.Center;
				const float co = std::cos(o.Yaw), si = std::sin(o.Yaw);
				const glm::vec2 l{ std::fabs(co * d.x - si * d.y), std::fabs(si * d.x + co * d.y) };
				clear = o.Round ? glm::length(d) > o.HalfSize.x + 0.1f : l.x > o.HalfSize.x + 0.1f || l.y > o.HalfSize.y + 0.1f;
			}
			for (int k = 1; k < 12 && clear; ++k) { const glm::vec3 a = eye + dir * (t * static_cast<float>(k) / 12.0f); clear = GroundAt({ a.x, a.z }) < a.y; }
			if (!clear) continue;
			point = p;
			return static_cast<int>(i);
		}
		return -1;
	}

	void UpdateFishing(const GB::IInputSource& input, float dt)
	{
		Game& g = m_Game;
		FishingCast& s = g.Me().Rod;
		const bool down = m_HoldLeft || (m_CursorCaptured && input.IsMouseDown(GB::MouseButton::Left)), right = m_CursorCaptured && input.IsMouseDown(GB::MouseButton::Right);
		const bool pressed = down && !m_LmbWasDown;
		m_LmbWasDown = down;
		m_RmbWasDown = right;
		m_StrikeQueued = false;
		m_Charge = -1.0f;
		if (s.Phase == FishingPhase::None)
		{
			if (!pressed || m_Target.What != Target::Kind::Water) return;
			if (!g.CanCast(m_Target.Index)) { AddFloater(m_Lang.Text("Your load is full: sell at the box"), Rgba(230, 180, 120), false); return; }
			g.Cast(m_Target.Index, { m_Target.Point.x, m_Target.Point.z });
			m_CastAge = 0.0f;
			m_CatchAge = 9.0f;
			DoAct("cast");
			PlaySfx("sweep", 0.5f);
			return;
		}
		const glm::vec3 me = m_Player.GetPosition();
		if (glm::length(s.At - glm::vec2(me.x, me.z)) > m_Content.Fishing.Reach + 2.5f || right) { g.StopFishing(); return; }
		const glm::vec3 there(s.At.x, m_Content.Fishing.Waters[static_cast<size_t>(s.Water)].Level, s.At.y);
		if (pressed && s.Phase == FishingPhase::Waiting && s.Clock > 0.4f) { g.StopFishing(); PlaySfx("tick", 0.4f); return; }   // (brought in with nothing)
		if (pressed && g.HookFish()) { PlaySfx("pry", 0.5f); m_Trauma = std::min(1.0f, m_Trauma + 0.15f); }
		const std::string fish = s.Fish;
		switch (g.TickFishing(std::min(dt, 0.1f), down))
		{
		case FishingEvent::Splash: PlaySfx("splash", 0.55f, 0.07f, &there); break;
		case FishingEvent::Bite: PlaySfx("splash", 0.9f, 0.05f, &there); PlaySfx("bell", 0.25f, 0.0f); break;
		case FishingEvent::Missed: AddFloater(m_Lang.Text("It let go. The float is still out"), Rgba(200, 205, 208), false); break;
		case FishingEvent::Snapped: AddFloater(m_Lang.Text("The line snapped: let go while it pulls"), Rgba(255, 150, 90), true); PlaySfx("tick", 0.9f, 0.0f); m_CastAge = 9.0f; break;
		case FishingEvent::Landed:
		{
			m_CatchAge = 0.0f;
			m_CatchModel = m_Content.Fishing.Find(fish) ? m_Content.Fishing.Find(fish)->Model : "";
			PlaySfx("splash", 0.8f, 0.05f, &there);
			PlaySfx("pickup", 0.6f);
			AddFloater("+1 " + ResourceName(fish, 1) + "  (" + m_Lang.Text("{0} coins at the box", Big(g.UnitPrice(fish, g.Stats()))) + ")", Rgba(160, 210, 120), true);
			if (m_Game.Fishing.Caught[fish] == 1) AddFloater(m_Lang.Text("The first one: {0} of {1} kinds", m_Game.Fishing.Caught.size(), m_Content.Fishing.Fish.size()), Rgba(255, 220, 140), false);
			if (!m_Game.Fishing.Used) { m_Game.FirstUse("fishing"); m_StoryLine = m_Lang.Text(m_Content.Fishing.Opened); m_StoryAge = -1.6f; }
			SaveNow();
			break;
		}
		default: break;
		}
	}

	// The line from the rod's tip, slack or taut, to the float or to what hangs from it.
	void AddLine(const glm::vec3& tip)
	{
		const FishingCast& s = m_Game.Me().Rod;
		const auto draw = [&](const glm::vec3& to, float sag)
		{
			glm::vec3 from = tip;
			for (int k = 1; k <= 10; ++k)
			{
				const float t = static_cast<float>(k) / 10.0f;
				const glm::vec3 at = glm::mix(tip, to, t) - glm::vec3(0.0f, 4.0f * sag * t * (1.0f - t), 0.0f), d = at - from;
				const float long_ = std::max(glm::length(d), 1e-4f), away = glm::length(from - EyePosition());
				glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), from), std::atan2(d.x, d.z), glm::vec3(0, 1, 0));
				m = glm::rotate(m, -std::asin(std::clamp(d.y / long_, -1.0f, 1.0f)), glm::vec3(1, 0, 0));
				const float thick = 0.45f + 0.55f * away;   // (as thin as the picture can show at any distance)
				m_VisualCache->AddModel("real_fish_line", 1.0f, 0, glm::scale(m, glm::vec3(thick, thick, long_)), *m_Draw);
				from = at;
			}
		};
		if (s.Phase == FishingPhase::None)
		{
			if (m_CatchAge >= 1.8f || m_CatchModel.empty()) return;
			// it hangs from the line, turning and flapping less and less
			const float calm = std::exp(-1.6f * std::max(m_CatchAge, 0.0f)), t = std::clamp(m_CatchAge < 0.0f ? 1.0f : m_CatchAge / 0.35f, 0.0f, 1.0f);
			const glm::vec3 f = ViewDirection(), r = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0)));
			const glm::vec3 to = EyePosition() + (2.6f - 1.5f * t) * f + 0.16f * r + glm::vec3(0.0f, 0.18f - 0.9f * (1.0f - t) * (1.0f - t), 0.0f);
			draw(to, 0.0f);
			glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), to), m_Yaw + 0.5f + 1.1f * std::sin(m_Time * 2.4f), glm::vec3(0, 1, 0));
			m = glm::rotate(m, 0.5f * calm * std::sin(m_Time * 26.0f), glm::vec3(0, 0, 1));
			m_VisualCache->AddModel(m_CatchModel, 1.0f, 0, m, *m_Draw);
			return;
		}
		const FishingWater& w = m_Content.Fishing.Waters[static_cast<size_t>(s.Water)];
		glm::vec3 to(s.At.x, w.Level, s.At.y);
		if (w.Place == "sea" && m_Sea) to.y += m_Sea->HeightAt(to.x, to.z, m_Time);
		float sag = 0.45f, lean = 0.10f * std::sin(m_Time * 1.9f);
		if (s.Phase == FishingPhase::Flying)
		{
			const float t = std::clamp(s.Clock / std::max(s.Until, 0.01f), 0.0f, 1.0f);
			to = glm::mix(tip, to, t) + glm::vec3(0.0f, 5.0f * t * (1.0f - t), 0.0f);
			sag = 0.1f;
		}
		else if (s.Phase == FishingPhase::Biting) { to.y -= 0.10f + 0.05f * std::sin(m_Time * 34.0f); sag = 0.25f; }
		else if (s.Phase == FishingPhase::Fighting)
		{
			// it comes in as the line does, from side to side
			const glm::vec3 me = m_Player.GetPosition();
			const glm::vec2 shore = glm::vec2(me.x, me.z), out = s.At - shore, side(-out.y, out.x);
			const glm::vec2 q = shore + out * (0.35f + 0.65f * std::max(s.Line, 0.0f)) + side * 0.10f * std::sin(m_Time * 2.7f);
			to = { q.x, to.y - 0.04f - (s.Pulling ? 0.08f : 0.0f), q.y };
			lean = 0.7f;
			sag = 0.25f * (1.0f - s.Tension);
		}
		else to.y += 0.012f * std::sin(m_Time * 2.6f);
		draw(to + glm::vec3(0.0f, 0.03f, 0.0f), sag);
		if (GroundAt({ to.x, to.z }) < to.y) m_VisualCache->AddModel("real_fish_float", 1.0f, 0, glm::scale(glm::rotate(glm::rotate(glm::translate(glm::mat4(1.0f), to), m_Yaw, glm::vec3(0, 1, 0)), lean, glm::vec3(1, 0, 0)), glm::vec3(1.9f)), *m_Draw);
	}

	void WaterLabel(int water, std::string& name, std::string& action, float& health) const
	{
		const Game& g = m_Game;
		const FishingCast& s = g.Me().Rod;
		name = m_Lang.Name("water", m_Content.Fishing.Waters[static_cast<size_t>(water)].Id, "Water");
		switch (s.Phase)
		{
		case FishingPhase::None:
		{
			std::string bites;
			for (const std::string& f : g.FishNow(water)) bites += (bites.empty() ? "" : ", ") + ResourceName(f, 1) + " (" + Big(g.UnitPrice(f, g.Stats())) + ")";
			name += " - " + (bites.empty() ? m_Lang.Text("nothing bites now") : m_Lang.Text("now bites: {0}", bites));
			action = bites.empty() || g.CanCast(water) ? bites.empty() ? "" : m_Lang.Text("[click] cast the line") : m_Lang.Text("Your load is full: sell at the box");
			break;
		}
		case FishingPhase::Flying:
		case FishingPhase::Waiting: action = m_Lang.Text("Wait for the float to go under"); break;
		case FishingPhase::Biting: action = m_Lang.Text("Now! [click]"); break;
		case FishingPhase::Fighting:
			name += " - " + m_Lang.Text("something pulls");
			action = s.Pulling ? m_Lang.Text("It pulls: let go of the line") : m_Lang.Text("[click] hold it: bring it in");
			health = 1.0f - s.Line;
			break;
		}
	}

	// ---- the carpenter's bench of the house (carpentry.json; Carpentry.cpp)
	void DrawJoinery()
	{
		glm::vec2 at;
		float yaw = 0.0f;
		if (!m_HasLook || !m_Game.CarpentryOpen() || !m_Game.CarpenterBench(at, yaw)) return;
		const CarpentryDef& d = m_Content.Carpentry;
		const glm::mat4 bench = ElementMatrix(glm::vec3(at.x, GroundAt(at), at.y), yaw, 1.0f);
		m_VisualCache->AddModel("real_joinery", 1.0f, 0, glm::translate(bench, glm::vec3(0.0f, d.Top, 0.0f)), m_Scene, 60.0f);
		if (const FurnitureDesign* f = d.Find(m_Game.Carpentry.Piece); f && !f->Model.empty())
		{
			const float share = static_cast<float>(m_Game.Carpentry.Joined) / static_cast<float>(f->Joints);
			const float knock = m_JoineryAge < 0.18f ? 0.012f * std::sin(m_JoineryAge * 70.0f) : 0.0f;
			m_VisualCache->AddModel(f->Model + (share < 0.34f ? "_0" : share < 0.8f ? "_1" : ""), 1.0f, 0, glm::translate(bench, glm::vec3(0.0f, d.Top + std::fabs(knock), 0.0f)), m_Scene, 60.0f);
		}
		// what is kept at home stands beside the bench, one of each
		float x = -0.75f;
		for (const FurnitureDesign& f : d.Designs)
		{
			if (m_Game.Count(f.Id) > 0 && !f.Model.empty()) m_VisualCache->AddModel(f.Model, 1.0f, 0, glm::rotate(glm::translate(bench, glm::vec3(x, 0.06f, 3.82f)), glm::radians(94.0f), glm::vec3(0, 1, 0)), m_Scene, 60.0f);
			x += 0.85f;
		}
	}

	void UseJoinery()
	{
		Game& g = m_Game;
		const CarpentryDef& d = m_Content.Carpentry;
		const FurnitureDesign* f = g.DesignNow();
		const CarveResult r = g.Carve();
		if (r != CarveResult::None) m_JoineryAge = 0.0f;
		switch (r)
		{
		case CarveResult::None: if (g.Carpentry.Piece.empty()) PlaySfx("tick", 0.4f); return;
		case CarveResult::Started:
			for (const auto& [res, n] : f->Cost) AddFloater("-" + Big(n) + " " + ResourceName(res, n), Rgba(230, 180, 120), false);
			PlaySfx("hit_wood", 0.4f);
			if (!g.Carpentry.Used) { g.FirstUse("carpentry"); m_StoryLine = m_Lang.Text(d.Opened); m_StoryAge = -0.8f; }
			return;
		case CarveResult::Joint: PlaySfx("hit_wood", 0.45f); return;
		case CarveResult::Good:
			AddFloater(m_Lang.Text("A clean joint: x{0}", d.Good), Rgba(255, 206, 60), false);
			PlaySfx("hit_wood", 0.7f);
			return;
		case CarveResult::Done:
			AddFloater("+1 " + ResourceName(f->Id, 1), Rgba(160, 230, 170), true);
			AddFloater(m_Lang.Text("{0} coins at the box", Big(g.UnitPrice(f->Id, g.Stats()))), Rgba(255, 220, 140), false);
			PlaySfx("built", 0.5f);
			SaveNow();
			return;
		}
	}

	void JoineryLabel(std::string& name, std::string& action, float& health) const
	{
		const Game& g = m_Game;
		const FurnitureDesign* f = g.DesignNow();
		name = m_Lang.Text("The carpenter's bench");
		if (!f) return;
		const std::string what = ResourceName(f->Id, 1), pays = m_Lang.Text("{0} coins at the box", Big(g.UnitPrice(f->Id, g.Stats())));
		if (!g.Carpentry.Piece.empty())
		{
			name += " \xC2\xB7 " + what;
			health = static_cast<float>(g.Carpentry.Joined) / static_cast<float>(f->Joints);
			action = m_Lang.Text("[E] join, with the mark in the gold: x{0}", m_Content.Carpentry.Good);
			return;
		}
		action = (g.CanAfford(f->Cost) ? m_Lang.Text("[E] begin: {0}", what) : what) + "\n" + CostText(f->Cost) + "\n" + pays + "\n" + m_Lang.Text("[R] another design");
	}

	void ElderLabel(const Target& t, std::string& name, std::string& action) const
	{
		const Game& g = m_Game;
		const ElderDef& d = m_Content.Elders.List[static_cast<size_t>(t.Index)];
		if (t.What == Target::Kind::ElderPart)
		{
			name = UpperFirst(m_Lang.Name("elderPart", d.Part, d.Part));
			action = m_Lang.Text("[E] keep it: an old automaton lacks it");
			return;
		}
		const bool awake = g.ElderAwake(t.Index) && m_Mending != t.Index;
		name = awake ? m_Lang.Text(d.Title) : m_Lang.Text("An old automaton");
		if (awake) { action = m_Lang.Text("[E] listen") + "\n" + ElderGift(d); return; }
		if (m_Mending == t.Index) { action = m_Lang.Text("Mending it..."); return; }
		if (!g.Elders.Wrench) { action = m_Lang.Text("It could be mended with a wrench: it is made at the workbench"); return; }
		action = g.ElderHasPart(t.Index) ? (g.CanMend(t.Index) ? m_Lang.Text("[E] mend it: {0}", CostText(d.Cost)) : m_Lang.Text("To mend it: {0}", CostText(d.Cost))) : m_Lang.Text(d.Hint);
		action += "\n" + ElderGift(d);
	}

	void DrawElders()
	{
		if (!m_Content.Elders.There) return;
		const glm::vec3 eye = EyePosition();
		for (size_t i = 0; i < m_Content.Elders.List.size(); ++i)
		{
			const int k = static_cast<int>(i);
			const ElderDef& d = m_Content.Elders.List[i];
			if (m_Game.PartLies(k))
				m_VisualCache->AddModel(d.PartModel, 1.0f, 0, ElementMatrix({ d.PartAt.x, GroundAt(d.PartAt) + d.PartLift, d.PartAt.y }, d.PartYaw, 1.0f), m_Scene, 60.0f);
			if (!ElderHome(k))
			{
				// (awake where it sits: its eyes have lit)
				if (const StoryProp* p = m_Story.FindProp(d.Prop); p && m_Game.ElderAwake(k) && (m_Mending != k || m_MendClock > 0.7f * m_Content.Elders.Seconds + 0.25f * std::sin(23.0f * m_MendClock)))
					m_VisualCache->AddModel(p->Model + "_eyes", 1.0f, 0, StoryMatrix(*p), m_Scene, 60.0f);
				continue;
			}
			const glm::vec3 at = ElderPlace(k), to = eye - at;
			if (glm::length(to) > 90.0f) continue;
			const float t = m_Time + 2.7f * static_cast<float>(i);
			const bool listens = Listens(k);
			glm::mat4 m = ElementMatrix(at, d.PostYaw, 1.0f);
			m = glm::rotate(m, 0.012f * std::sin(0.8f * t), glm::vec3(0, 0, 1));
			m_VisualCache->AddModel("real_elder_" + d.Id, 1.0f, 0, m, m_Scene, 90.0f);
			// the head follows who comes near, as far as a neck turns; alone it looks about
			const glm::vec3 near = glm::vec3(glm::inverse(m) * glm::vec4(eye, 1.0f)) - kElderHead;
			const bool sees = glm::length(near) < 7.0f && near.z > -0.35f * glm::length(near);
			float& turn = m_ElderTurn[k].x;
			float& nod = m_ElderTurn[k].y;
			const float ease = 1.0f - std::exp(-4.0f * m_FrameDt);
			turn += ((sees ? std::clamp(std::atan2(near.x, near.z), -1.15f, 1.15f) : 0.35f * std::sin(0.31f * t)) - turn) * ease;
			nod += ((sees ? std::clamp(-std::atan2(near.y, glm::length(glm::vec2(near.x, near.z))), -0.4f, 0.4f) : d.Does == "hammer" ? 0.35f : 0.06f) - nod) * ease;
			m_VisualCache->AddModel("real_elder_head", 1.0f, 0, glm::rotate(glm::rotate(glm::translate(m, kElderHead), turn, glm::vec3(0, 1, 0)), nod, glm::vec3(1, 0, 0)), m_Scene, 90.0f);
			// the arm: up slowly and down at once on the anvil, or at rest with what it holds
			float lift = 0.04f * std::sin(0.9f * t);
			if (d.Does == "hammer" && !listens)
			{
				const float p = std::fmod(m_Time, kHammer) / kHammer;
				lift = -1.15f * (p < 0.5f ? 0.5f - 0.5f * std::cos(2.0f * kPi * p) : p < 0.62f ? 1.0f - (p - 0.5f) / 0.12f * (p - 0.5f) / 0.12f : 0.06f * std::exp(-(p - 0.62f) * 22.0f));
			}
			m_VisualCache->AddModel("real_elder_arm_" + d.Id, 1.0f, 0, glm::rotate(glm::translate(m, kElderShoulder), lift, glm::vec3(1, 0, 0)), m_Scene, 90.0f);
		}
	}

	// (as Incremental/tools/realistic/elders.py makes them: where the head and the right arm turn)
	inline static const glm::vec3 kElderHead{ 0.0f, 1.51f, 0.04f }, kElderShoulder{ -0.225f, 1.385f, 0.02f };

	glm::mat4 StoryMatrix(const StoryProp& p)
	{
		const glm::vec2 xz = p.Mine ? glm::vec2(m_MineShape.World(p.At).x, m_MineShape.World(p.At).z) : p.At;
		return ElementMatrix(glm::vec3(xz.x, GroundAt(xz) + p.Lift, xz.y), Story::YawOf(p, m_Game), p.Scale);
	}

	void DrawStoryProps(GB::Scene& scene, bool mine)
	{
		for (const StoryProp& p : m_Story.Props)
			if (const int elder = ElderOf(p.Id); elder >= 0 && ElderHome(elder)) continue;
			else if (!p.Model.empty() && p.Mine == mine && Story::Shown(p, m_Game) && !m_VisualCache->AddModel(p.Model, 1.0f, 0, StoryMatrix(p), scene, p.Seen) && m_DecorMissing.insert(p.Model).second)
				GB_CLIENT_WARN("Incremental: the story's model '{}' is not in the look's visuals", p.Model);
	}

	// A line of the story: no box, no title; it comes and goes by itself.
	void DrawStoryLine(float w, float h) const
	{
		constexpr float kLife = 6.5f;
		if (const float since = m_Time - m_LandedAt; since < 1.6f)   // (the black the arrival ended with opens)
			ImGui::GetForegroundDrawList()->AddRectFilled({ 0.0f, 0.0f }, { w, h }, Rgba(0, 0, 0, static_cast<int>(255.0f * std::clamp(1.0f - since / 1.6f, 0.0f, 1.0f))));
		if (m_StoryLine.empty() || m_StoryAge >= kLife || m_ArrivalClock >= 0.0f || m_StoryAge < 0.0f) return;
		const float s = m_UiScale, alpha = std::clamp(std::min(m_StoryAge / 0.8f, (kLife - m_StoryAge) / 1.4f), 0.0f, 1.0f);
		ImFont* font = m_FontBig ? m_FontBig : ImGui::GetFont();
		const float size = font->FontSize * 0.86f;
		const float wrap = 0.7f * w;
		const ImVec2 sz = font->CalcTextSizeA(size, wrap, wrap, m_StoryLine.c_str());
		const ImVec2 at(0.5f * (w - sz.x), 0.70f * h - 0.5f * sz.y);
		ImDrawList* dl = ImGui::GetForegroundDrawList();
		for (const ImVec2 o : { ImVec2(1.5f, 1.5f), ImVec2(-1.0f, 1.0f), ImVec2(0.0f, 2.5f) })
			dl->AddText(font, size, { at.x + o.x * s, at.y + o.y * s }, Rgba(8, 10, 16, static_cast<int>(150.0f * alpha)), m_StoryLine.c_str(), nullptr, wrap);
		dl->AddText(font, size, at, Rgba(236, 230, 216, static_cast<int>(245.0f * alpha)), m_StoryLine.c_str(), nullptr, wrap);
	}

	void ApplyLookLight()
	{
		const Look& k = m_Look;
		const float az = glm::radians(k.SunAzimuth), el = glm::radians(k.SunElevation);
		m_Scene.Sun.Direction = -glm::vec3(std::sin(az) * std::cos(el), std::sin(el), std::cos(az) * std::cos(el));
		m_Scene.Sun.Color = k.SunColor;
		m_Scene.Sun.Intensity = k.SunIntensity;
		GB::Environment& env = m_Scene.Env;
		env.SkyTop = k.SkyTop;
		env.SkyHorizon = k.SkyHorizon;
		env.SkyGround = k.SkyGround;
		env.Intensity = k.Ambient;
		env.FogColor = k.FogColor;
		env.FogDensity = k.FogDensity;
		env.ShadowRadius = k.ShadowRadius;
		env.ShadowNear = k.ShadowNear;
		env.ShadowFar = k.ShadowFar;
		if (!k.SkyMap.empty())
		{
			m_SkyMap = GB::EnvironmentMap::Load(std::string(GB_ASSET_DIR) + "/" + k.SkyMap);
			if (m_SkyMap)
			{
				m_SkyMap->Rotation = k.SkyTurn * glm::two_pi<float>();
				m_SkyMap->Exposure = k.SkyExposure;
				m_StillLevel = glm::dot(m_SkyMap->GetSkyMean(), kSeen) * k.SkyExposure;
				env.EnvMap = m_SkyMap.get();
				env.CloudCover = 0.0f;   // (the map has its own)
			}
			else GB_CLIENT_WARN("Incremental: the look's sky {} could not be read", k.SkyMap);
		}
		m_Scene.Post.SunShafts = k.SunShafts;
		m_Scene.Post.AutoExposure = k.EyeKey > 0.0f;
		if (m_Scene.Post.AutoExposure)
		{
			m_Scene.Post.ExposureKey = k.EyeKey;
			m_Scene.Post.MinExposure = 1.0f;   // (never less than the look's own light)
			m_Scene.Post.MaxExposure = std::max(k.EyeMost, 1.0f);
		}
		m_Scene.Post.SSAO = k.SSAO && m_Settings.SkyShade;
		m_Scene.Post.SSAORadius = k.SSAORadius;
		m_Scene.Post.Contrast = k.Contrast;
		m_Scene.Post.Saturation = k.Saturation;
		m_Scene.Post.SplitTone = k.SplitTone;
		if (!k.Day.Has()) return;
		for (const DayLook::Sky& sky : k.Day.Skies)
		{
			m_DaySkies.push_back(GB::EnvironmentMap::Load(std::string(GB_ASSET_DIR) + "/" + sky.Map));
			if (!m_DaySkies.back()) { GB_CLIENT_WARN("Incremental: the day's sky {} could not be read: the light stays as it is", sky.Map); m_DaySkies.clear(); return; }
		}
	}

	// The lit air of the look, as thick as the hour and the place the eye is in have it.
	void SetMist(float hour)
	{
		GB::AirSettings& air = m_Scene.Air;
		air = m_Look.Mist.Air;
		if (!m_Settings.SunShafts || !m_MistOn) air.Density = 0.0f;
		if (air.Density <= 0.0f) return;
		m_Scene.Post.SunShafts *= 0.4f;   // (what those of the screen drew is now in the air: only the glow round the sun is left to them)
		const glm::vec2 at = WorldToPlan(m_Scene.Env.ShadowCenter.x, m_Scene.Env.ShadowCenter.z);
		air.Density *= hour;
		for (const LookMist::Place& p : m_Look.Mist.Places)
		{
			const glm::vec2 out = glm::max(glm::vec2(p.Box) - at, at - glm::vec2(p.Box.z, p.Box.w));
			const float in = 1.0f - glm::smoothstep(0.0f, p.Edge, std::max(std::max(out.x, out.y), 0.0f));
			air.Density *= glm::mix(1.0f, p.More, in);
			air.Sun *= glm::mix(1.0f, p.Sun, in);
			air.Dust *= glm::mix(1.0f, p.Dust, in);
		}
	}

	// The light of the hour (DayLook): set whole every frame, before what changes it for a place (RuinsView).
	void ApplyHour()
	{
		if (m_DaySkies.empty()) return;
		const DayClock& clock = m_Content.Hand.Day;
		const DayLook::State s = m_Look.Day.At(clock, m_FixedHour >= 0.0f ? clock.Seconds(m_FixedHour) : m_Game.DayTime);
		const DayLook::Key& k = s.Light;
		GB::Environment& env = m_Scene.Env;
		const auto map = [&](int i)
		{
			GB::EnvironmentMap* sky = m_DaySkies[static_cast<size_t>(i)].get();
			sky->Rotation = DayLook::Turn(m_Look.Day.Skies[static_cast<size_t>(i)], s) * glm::two_pi<float>();
			sky->Exposure = k.Level / std::max(glm::dot(sky->GetSkyMean(), kSeen), 1e-4f);
			return sky;
		};
		const bool one = s.From == s.To || s.Blend >= 1.0f;
		env.EnvMap = map(one ? s.To : s.From);
		env.EnvNext = one ? nullptr : map(s.To);
		env.EnvBlend = one ? 0.0f : s.Blend;
		env.EnvTint = env.EnvNextTint = k.Tint;
		const auto light = [](const GB::EnvironmentMap& sky) { return sky.GetSkyMean() * sky.Exposure; };
		m_Field.Light(s.Way, s.Colour, (env.EnvNext ? glm::mix(light(*env.EnvMap), light(*env.EnvNext), env.EnvBlend) : light(*env.EnvMap)) * k.Tint * m_Look.Ambient);
		m_HourLight = k.Level / std::max(m_StillLevel, 1e-4f);
		m_Mine.Daylight = s.Colour * (s.Night ? 1.6f : 1.0f) / glm::max(m_Look.SunColor * m_Look.SunIntensity, glm::vec3(1e-3f));   // (the eye is used to the dark in there)
		env.SkyTop = m_Look.SkyTop * k.Tint * m_HourLight;
		env.SkyHorizon = m_Look.SkyHorizon * k.Tint * m_HourLight;
		env.SkyGround = m_Look.SkyGround * m_HourLight;
		env.FogColor = k.FogColor;
		env.FogDensity = k.Fog;
		env.Stars = k.Stars;
		env.Bodies.On = true;
		env.Bodies.SunWay = s.SunWay;
		env.Bodies.MoonWay = s.MoonWay;
		env.Bodies.SunLight = k.Sun * std::max(k.SunLight, 0.8f);
		env.Bodies.MoonLight = m_Look.Day.MoonColor * glm::vec3(1.15f, 1.0f, 0.86f) * (1.1f * k.Moon);
		m_Scene.ParticleLight = k.Tint * m_HourLight;
		m_Scene.Sun.Direction = -s.Way;
		m_Scene.Sun.Color = s.Colour;
		m_Scene.Sun.Intensity = 1.0f;
		m_Scene.Performance.ShadowTurn = 0.0015f;
		m_Scene.Post.SunShafts = s.Night || !m_Settings.SunShafts ? 0.0f : k.Shafts;
		SetMist(k.Mist);
		m_Scene.Post.Saturation = k.Saturation;
		m_Scene.Post.Contrast = k.Contrast;
		m_Scene.Post.SplitTone = k.SplitTone;
		m_Scene.Post.MaxExposure = std::max(k.EyeMost, 1.0f);
		m_Scene.Post.MinExposure = std::clamp(k.EyeLeast, 0.1f, 1.0f);   // (by day the eye closes a little against the sand and the sea)
		m_Scene.Post.ExposureKey = k.EyeKey;
		for (GB::WaterSurface* sea : { m_Sea.get(), m_Horizon.get() })
			if (sea) { sea->Params.ShallowColor = k.SeaShallow; sea->Params.DeepColor = k.SeaDeep; }
	}
	static constexpr glm::vec3 kSeen{ 0.21f, 0.72f, 0.07f };

	glm::vec3 LookDirection() const
	{
		if (m_Title) return m_TitleWay;
		// yaw 0 looks toward -Z (the OrbitController convention ReadCharacterInput expects)
		return { -std::sin(m_Yaw) * std::cos(m_Pitch), std::sin(m_Pitch), -std::cos(m_Yaw) * std::cos(m_Pitch) };
	}

	// What the camera shows: the look with the shake on it (trauma squared, smooth noise; the pause menu scales it down or off). Aiming and
	// the crosshair's target keep LookDirection, so the shake never moves what a strike lands on.
	glm::vec3 ViewDirection() const
	{
		if (m_Title) return m_TitleWay;
		const float k = m_ShakeSetting * m_Trauma * m_Trauma, t = m_Time;
		const float nx = 0.5f * (std::sin(t * 41.0f) + std::sin(t * 67.0f + 1.3f)), ny = 0.5f * (std::sin(t * 37.0f + 2.1f) + std::sin(t * 59.0f + 0.4f));
		const float pitch = m_Pitch + 0.03f * k * nx, yaw = m_Yaw + 0.022f * k * ny;
		return { -std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch) };
	}

	// The swing's phases (seconds): it fits in the active tool's interval (the crosscut saw strikes every 0.25 s) and is never slower than
	// kSwingMax, so holding the button never stutters.
	struct SwingPhases { float Windup = 0.0f, Strike = 0.0f, Recover = 0.0f; float Impact() const { return Windup + Strike; } };
	static constexpr float kSwingMax = 0.42f;
	static SwingPhases Swing(float interval)
	{
		const float t = std::min(std::max(interval, 0.12f), kSwingMax);
		SwingPhases p;
		p.Windup = std::clamp(0.3f * t, 0.03f, 0.085f);
		p.Strike = std::clamp(0.13f * t, 0.022f, 0.045f);
		p.Recover = std::max(t - p.Windup - p.Strike - HitStopFor(2, interval), 0.04f);   // the hit-stop sits inside the interval too
		return p;
	}

	// The hit-stop at the impact (level 0 plain, 1 critical, 2 fortune or golden): 45, 55 and 60 ms at the base rhythm, shorter with a faster
	// tool so a held button never stutters.
	static float HitStopFor(int level, float interval)
	{
		const float base = level == 0 ? 0.045f : level == 1 ? 0.055f : 0.06f;
		return base * std::clamp(interval / 0.45f, 0.3f, 1.0f);
	}

	// A felled pine's angle from upright (radians) `clock` seconds into its fall: the fall lasts the rules' fallSeconds (at most 1.45 s); it
	// leans and falls faster and faster for 72 % of it, lands lying along the ground (its slope there), and bounces twice, smaller.
	float FallTotal() const { return std::clamp(m_Content.Hand.FallSeconds, 0.6f, 1.45f); }
	float FallLand() const { return 0.72f * FallTotal(); }
	float FallAngle(const NodeInstance& n, float clock) const
	{
		const Element* e = m_Content.FindElement(n.Element);
		const float length = std::max(1.0f, 0.8f * (e ? e->Height : 5.0f) * n.Scale);
		const glm::vec3 base = NodeBase(n), tip = base + FallDirection(n) * length;
		const float lying = 0.5f * kPi - std::atan2(GroundAt({ tip.x, tip.z }) + 0.25f - base.y, length);
		const float land = FallLand();
		if (clock < land) return lying * std::pow(clock / land, 2.3f);
		const float d = clock - land;
		return lying - 0.1f * std::exp(-d * 6.5f) * std::fabs(std::sin(d * kPi / 0.17f));
	}

	glm::vec3 EyePosition() const
	{
		return m_FixedCamera ? m_FixedPos : m_Title ? m_TitleEye : m_ArrivalClock >= 0.0f ? m_ArrivalEye : Waiting() ? m_WaitEye : m_Player.GetPosition() + glm::vec3(0.0f, (m_Ride.On() ? m_Ride.EyeHeight(kEyeHeight) + m_RideShake : kEyeHeight - (m_Game.Riding() ? 0.2f : 0.0f)), 0.0f);
	}

	GB::Camera BuildCamera() const
	{
		GB::Camera camera;
		camera.Position = EyePosition();
		camera.Target = camera.Position + ViewDirection();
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
			m_Target = { kind, index, eye + dir * std::max(0.2f, along - radius * 0.5f), centre, radius };
		};
		if (m_Ride.On()) return;   // (the hands are busy)
		if (InMine()) { LookAtMine(consider); return; }
		if (m_Game.HeldTool().Role == "fish")
		{
			// the line that is out holds the look; or else the water one looks at
			glm::vec3 p{ 0.0f };
			if (const FishingCast& s = m_Game.Me().Rod; s.Phase != FishingPhase::None)
			{
				p = { s.At.x, m_Content.Fishing.Waters[static_cast<size_t>(s.Water)].Level, s.At.y };
				m_Target = { Target::Kind::Water, s.Water, p, p, 0.5f };
				return;
			}
			if (const int w = m_CatchAge < 1.8f ? -1 : WaterLookedAt(eye, dir, p); w >= 0) { m_Target = { Target::Kind::Water, w, p, p, 0.5f }; return; }
		}
		if (glm::vec3 boat; LitForTheBoat() && BoatAt(boat)) consider(Target::Kind::Boat, 0, boat, 1.6f);
		if (const StoryProp* p = m_HasLook ? m_Story.FindProp(m_Story.Choice.At) : nullptr) consider(Target::Kind::Choice, 0, glm::vec3(StoryMatrix(*p) * glm::vec4(p->Eye, 1.0f)), 0.9f);
		if (m_HasLook && m_Content.Elders.There)
			for (size_t i = 0; i < m_Content.Elders.List.size(); ++i)
			{
				const ElderDef& d = m_Content.Elders.List[i];
				const int k = static_cast<int>(i);
				if (ElderHome(k)) consider(Target::Kind::Elder, k, ElderPlace(k) + glm::vec3(0.0f, 1.35f, 0.0f), 0.5f);
				else if (const StoryProp* p = m_Story.FindProp(d.Prop); p && m_Game.GateOpen(d.After)) consider(Target::Kind::Elder, k, glm::vec3(StoryMatrix(*p) * glm::vec4(p->Eye, 1.0f)), 0.55f);
				if (m_Game.PartLies(k)) consider(Target::Kind::ElderPart, k, glm::vec3(d.PartAt.x, GroundAt(d.PartAt) + d.PartLift + 0.1f, d.PartAt.y), 0.4f);
			}
		float benchYaw = 0.0f;
		if (glm::vec2 bench; m_Game.CarpentryOpen() && m_Game.CarpenterBench(bench, benchYaw)) consider(Target::Kind::Joinery, 0, glm::vec3(bench.x, GroundAt(bench) + m_Content.Carpentry.Top, bench.y), 0.32f * m_Content.Carpentry.Width);
		if (m_HasLook && m_Game.ZipOpen())
		{
			const RidesDef::Post& foot = m_Content.Rides.Posts.front();
			consider(Target::Kind::Zip, 0, glm::vec3(foot.At.x, GroundAt(foot.At) + 1.4f, foot.At.y), 1.2f);
		}
		if (m_HasLook && m_Content.Village.There && m_Game.GateOpen(m_Content.Village.After) && m_Game.Rounds.Done > 0)   // (in the first round the ruins are only ruins)
			for (size_t i = 0; i < m_Content.Village.Parts.size(); ++i)
			{
				const VillagePart& p = m_Content.Village.Parts[i];
				if (p.Id == "feast" && m_Game.VillageBack(p.Id)) continue;
				consider(Target::Kind::Village, static_cast<int>(i), glm::vec3(p.At.x, GroundAt(p.At) + p.Height, p.At.y), p.Size);
			}
		if (m_Game.ClayOpen()) consider(Target::Kind::Kiln, 0, glm::vec3(m_Content.Clay.KilnAt.x, GroundAt(m_Content.Clay.KilnAt) + 1.0f, m_Content.Clay.KilnAt.y), 1.15f);
		if (glm::vec3 mouth; m_Game.MineOpen() && MineMouth(mouth)) consider(Target::Kind::MineGate, 0, mouth, 1.7f);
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
			if (!m_Game.SiteShown(static_cast<int>(i))) continue;   // the house's phases share a plot: only the one to build (or the last) is aimed at
			if (m_Target.What == Target::Kind::Joinery) break;   // the bench under its shed stands inside the house's plot
			consider(Target::Kind::Site, static_cast<int>(i), glm::vec3(s.At.x, GroundAt(s.At) + 0.8f, s.At.y), 0.5f * std::max(s.Def->Footprint.x, s.Def->Footprint.y));
		}
		for (size_t i = 0; i < m_Piles.size(); ++i)
			consider(Target::Kind::Pile, static_cast<int>(i), m_Piles[i].Position + glm::vec3(0.0f, 0.5f, 0.0f), 0.8f);
		// the garden's beds (hands.json garden), once the vega is open
		for (size_t i = 0; i < m_Game.Beds.size(); ++i)
			if (m_Game.BedUsable(static_cast<int>(i))) consider(Target::Kind::Bed, static_cast<int>(i), BedBase(static_cast<int>(i)) + glm::vec3(0.0f, 0.45f, 0.0f), 1.0f);
		// the hours of the day: a lantern to light, the boat's slate
		if (m_Game.LanternTime())
			for (size_t i = 0; i < m_Content.Hours.Lanterns.size(); ++i)
				if (const glm::vec2 l = m_Content.Hours.Lanterns[i]; m_Game.CanLight(static_cast<int>(i))) consider(Target::Kind::Lantern, static_cast<int>(i), glm::vec3(l.x, GroundAt(l) + 1.5f, l.y), 0.6f);
		if (m_Game.OrdersOpen()) consider(Target::Kind::Order, 0, glm::vec3(m_Content.Hours.Board.x, GroundAt(m_Content.Hours.Board) + 0.8f, m_Content.Hours.Board.y), 0.55f);
		for (const auto& [hito, at] : m_Pillars)
			if (hito >= 0) consider(Target::Kind::Hito, hito, at + glm::vec3(0.0f, 1.0f, 0.0f), 0.5f);
		// the scenery is named only when nothing usable is in sight (the shed over the workbench took its E, 2026-12-20)
		const bool usable = m_Target.What != Target::Kind::None;
		for (size_t i = 0; i < m_Placed.size(); ++i)
		{
			const PlacedElement& n = m_Placed[i];
			if (usable && n.Def->Id != m_Content.Hand.BedElement) continue;   // the bed is used (sleep), not only named
			if (n.Def->Height * n.Scale < 0.3f) continue;   // the ground's dressing (earth, cobbles, rails) is not looked at
			if (n.Def->Id == "hito_pillar" && !m_Pillars.empty()) continue;   // its hito's label instead
			if (n.Def->Id == m_Content.Hand.BedElement) best = 1e9f;   // the bed in the house's site: aimed at, it wins over the house
			consider(Target::Kind::Static, static_cast<int>(i), n.Position + glm::vec3(0.0f, std::min(n.Def->Height * n.Scale * 0.4f, 1.2f), 0.0f),
				0.5f * std::max(n.Def->Footprint.x, n.Def->Footprint.y) * n.Scale);
		}
		// the house's furniture spots (bought or empty) of the rooms whose phase stands: inside the house they win over its site (whose E would
		// deliver to the next phase), like the bed; the pallet and the straw bed are the bed's
		const Hands& hands = m_Content.Hand;
		for (size_t i = 0; i < hands.FurnitureList.size(); ++i)
		{
			const Hands::Furniture& f = hands.FurnitureList[i];
			const Hands::Room* room = hands.FindRoom(f.Room);
			const Element* e = m_Content.FindElement(f.Id);
			glm::vec2 at;
			float yaw = 0.0f;
			if (!f.At.empty() || !room || !e || !m_Game.GateOpen(room->After) || !m_Game.FurnitureSpot(f.Id, at, yaw)) continue;
			if (m_Target.What == Target::Kind::Site) best = 1e9f;
			consider(Target::Kind::Furniture, static_cast<int>(i), glm::vec3(at.x, GroundAt(at) + std::clamp(e->Height * 0.6f, 0.3f, 1.5f), at.y),
				std::max(0.35f, 0.5f * std::max(e->Footprint.x, e->Footprint.y)));
		}
	}

	bool OnBuiltSite(Target t, const char* element) const
	{
		return t.What == Target::Kind::Site && m_Game.Sites[static_cast<size_t>(t.Index)].Built && m_Game.Sites[static_cast<size_t>(t.Index)].Def->Id == element;
	}

	// Whether the active tool would strike (or saw) what `t` is.
	bool Strikable(const Target& t) const
	{
		if (t.What == Target::Kind::Vein) return m_Game.VeinOpen(t.Index) && !m_Game.VeinFull(t.Index);
		return t.What == Target::Kind::Node && (m_Game.CanStrike(t.Index) || m_Game.CanSaw(t.Index));
	}

	// The left button: a strike when the swing allows (sistema-golpes.md 1: holding strikes at the fixed rhythm; a click during the swing is
	// kept and comes out as soon as it ends; clicking faster never strikes faster). The right one: the tool's gesture (hands.json gesture): the
	// axe's blow is gathered while it is held, the pick pries the crack open, the saw is pulled back.
	void UpdateStrikes(const GB::IInputSource& input, float dt)
	{
		using Gesture = ToolGesture::Kind;
		const ToolGesture* gesture = m_Game.Gesture();
		const Gesture kind = gesture ? gesture->What : Gesture::None;
		// Golpe a tiempo (propuesta-mejoras-mano.md 3): a click within the window either side of the swing's end is on the beat
		const float window = m_Game.Stats().Window;
		const bool down = m_CursorCaptured && input.IsMouseDown(GB::MouseButton::Left), right = m_HoldRight || (m_CursorCaptured && input.IsMouseDown(GB::MouseButton::Right));
		const bool pressed = right && !m_RmbWasDown;
		const float before = m_Cooldown;
		m_Cooldown = std::max(0.0f, m_Cooldown - dt);
		if (m_Cooldown <= 0.0f) m_ReadyTime += dt;
		if (before > window && m_Cooldown <= window && m_Cooldown > 0.0f) PlaySfx("tick", 0.2f, 0.0f);   // the tick: now
		const bool pull = kind == Gesture::Sway && pressed;
		if ((down && !m_LmbWasDown) || pull)
		{
			m_StrikeQueued = true;
			m_QueuedPull = pull;
			m_QueuedPerfect = m_Swinging && ((m_Cooldown > 0.0f && m_Cooldown <= window) || (m_Cooldown <= 0.0f && m_ReadyTime <= window));
		}
		m_LmbWasDown = down;
		m_RmbWasDown = right;
		if (m_ReadyTime > 0.6f) m_Swinging = false;

		// the blow gathered: held on something it can strike, let go it falls (under a quarter it is only lowered)
		if (kind != Gesture::Charge) m_Charge = -1.0f;
		else if (m_Charge >= 0.0f)
		{
			const float full = m_Charge;
			if (m_Cooldown <= 0.0f) m_Charge = std::min(1.0f, m_Charge + dt / m_Game.ChargeSeconds());
			if (full < 1.0f && m_Charge >= 1.0f) PlaySfx("tick", 0.45f, 0.0f);
			m_StrikeQueued = false;
			if (right) return;
			const float charge = m_Charge;
			m_Charge = -1.0f;
			if (charge >= 0.25f) DoStrike(m_Target, false, -1.0f, false, m_Game.ChargeMult(charge));
			return;
		}
		else if (pressed && Strikable(m_Target)) { m_Charge = 0.0f; return; }
		if (kind == Gesture::Pry && pressed && m_Cooldown <= 0.0f && m_Game.CanPry(m_Target.What == Target::Kind::Vein, m_Target.Index) && Strikable(m_Target))
		{
			m_StrikeQueued = false;
			DoStrike(m_Target, false, -1.0f, false, 1.0f, true);
			return;
		}

		const bool pulling = kind == Gesture::Sway && right && !down;
		if (m_Cooldown > 0.0f || !(down || pulling || m_StrikeQueued)) return;
		const bool perfect = m_StrikeQueued && m_QueuedPerfect, back = m_StrikeQueued ? m_QueuedPull : pulling;
		m_StrikeQueued = false;
		m_QueuedPerfect = false;
		const bool saws = kind == Gesture::Sway && m_Target.What == Target::Kind::Node && m_Game.CanSaw(m_Target.Index);
		if (back && !saws) return;   // (the right button only pulls a saw that is in its cut)
		m_SwayMult = saws ? m_Game.Sway(back) : 1.0f;
		if (saws) m_SawSide = back ? -1.0f : 1.0f;
		DoStrike(m_Target, perfect, -1.0f, false, m_SwayMult);
	}

	// A strike on what `t` is: the rules resolve now; what the player sees and hears waits for the swing's impact (PendingImpact).
	// critRoll >= 0 forces the critical's roll (the captures' scripted strikes). gesture: what the right button's gesture multiplies it by; pry: the
	// pick in the open crack.
	bool DoStrike(const Target& t, bool perfect, float critRoll = -1.0f, bool fortune = false, float gesture = 1.0f, bool pry = false)
	{
		std::uniform_real_distribution<float> roll(0.0f, 1.0f);
		const auto crit = [&]() { const float x = roll(m_Rng); return critRoll >= 0.0f ? critRoll : x; };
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
			mult = m_Game.Timed(perfect) * gesture;
			normal = m_Game.Stats().On(material) * (pry ? m_Game.GesturePower() : mult);
			LuckRolls luck;
			luck.Weak = OnWeakSpot(t);
			luck.Fortune = fortune ? 0.0f : roll(m_Rng);
			luck.Golden = roll(m_Rng);
			const float critAt = crit();
			r = pry ? m_Game.Pry(false, t.Index, critAt, luck) : m_Game.Strike(t.Index, critAt, mult, roll(m_Rng), luck);
			if (r.Fortune) AddFloater(m_Lang.Text("Fortune strike! x{0}", m_Lang.Num(m_Content.Hand.FortuneMultiplier, 0)), Rgba(240, 200, 90), true);
			if (r.Golden)
			{
				const int coins = r.Gained.count("coin") ? r.Gained.at("coin") : 0;
				AddFloater(m_Lang.Text("Golden! +{0} coins", Big(coins)), Rgba(255, 215, 80), true);
			}
			if (r.Overflow > 0)
				AddFloater(m_Lang.Text("+{0} more from the strike", std::to_string(r.Overflow)), Rgba(160, 210, 120), false);
			if (m_Game.ChainFelled > chained) AddFloater(m_Lang.Text("Chain fell!"), Rgba(255, 170, 90), true);
		}
		else if (t.What == Target::Kind::Node && m_Game.CanSaw(t.Index))
		{
			// the hand saw (the active tool) on the log where the pine fell
			mult = m_Game.Timed(perfect) * gesture;
			normal = m_Game.Stats().On(m_Game.Nodes[static_cast<size_t>(t.Index)].Rule->Material) * mult;
			r = m_Game.Saw(t.Index, crit(), mult);
		}
		else if (t.What == Target::Kind::Vein)
		{
			material = "metal";
			mult = m_Game.Timed(perfect) * gesture;
			normal = m_Game.Stats().On(material) * (pry ? m_Game.GesturePower() : mult);
			LuckRolls luck;
			luck.Weak = OnWeakSpot(t);
			luck.Fortune = fortune ? 0.0f : roll(m_Rng);
			luck.Golden = roll(m_Rng);
			r = pry ? m_Game.Pry(true, t.Index, crit(), luck) : m_Game.StrikeVein(t.Index, crit(), mult, luck);
			if (r.Fortune) AddFloater(m_Lang.Text("Fortune strike! x{0}", m_Lang.Num(m_Content.Hand.FortuneMultiplier, 0)), Rgba(240, 200, 90), true);
			if (r.Golden) AddFloater(m_Lang.Text("Golden! +{0} coins", Big(r.Gained.count("coin") ? r.Gained.at("coin") : 0)), Rgba(255, 215, 80), true);
			if (r.Overflow > 0) AddFloater(m_Lang.Text("+{0} more from the strike", std::to_string(r.Overflow)), Rgba(160, 210, 120), false);
		}
		if (!r.Struck) return false;

		const bool gathered = gesture > 1.01f && m_Game.HeldTool().Gesture.What == ToolGesture::Kind::Charge;   // (the axe is up already)
		const std::string& role = m_Game.HeldTool().Role;
		DoAct(role == "saw" ? "saw" : m_Game.HeldTool().Id == "hands" ? "pull" : material == "grass" ? "reap" : material == "wood" ? "chop" : "mine", std::max(m_Game.Stats().Interval, 0.35f));
		m_Swinging = true;
		m_ReadyTime = 0.0f;
		if (perfect) AddFloater(m_Lang.Text("On the beat! x{0}", m_Lang.Num(mult / gesture, 1)), Rgba(90, 210, 200), true);
		if (pry) { AddFloater(m_Lang.Text("Pried! x{0}", m_Lang.Num(m_Game.GesturePower(), 1)), Rgba(255, 220, 140), true); PlaySfx("pry", 0.8f); }
		else if (gathered) AddFloater(m_Lang.Text("Gathered blow x{0}", m_Lang.Num(gesture, 1)), Rgba(255, 220, 140), gesture > 2.0f);
		m_WeakAt = {};   // (the weak spot is another after each strike)
		m_Cooldown = m_Game.Stats().Interval;
		m_SwingLength = m_Cooldown;
		m_SwingTime = gathered ? Swing(m_SwingLength).Windup : 0.0f;
		m_SawAge = 0.0f;
		// the feedback at the impact keyframe
		PendingImpact p;
		p.Delay = Swing(m_SwingLength).Impact() - m_SwingTime;
		p.What = t;
		p.Material = material;
		p.Level = r.Fortune || r.Golden ? 2 : r.Crit ? 1 : 0;
		p.Finished = r.Finished;
		p.Tree = t.What == Target::Kind::Node && m_Game.Nodes[static_cast<size_t>(t.Index)].Rule->Plant;
		p.Damage = r.Damage;
		p.NumberLevel = p.Level == 2 ? 3 : p.Level == 1 ? 2 : r.Damage > normal * 1.01f + 1e-4f ? 1 : 0;
		m_Pending.push_back(p);
		if (r.Crit) AddFloater(m_Lang.Text("Critical! x{0}", m_Lang.Num(m_Game.Stats().CritPower, 0)), Rgba(255, 138, 60), true);
		// what goes into the arms gets its "+1" by the load (OnUpdate); the rest (golden coins, planks to the stock) rises here
		for (const auto& [res, n] : r.Gained)
			if (m_Game.Weight(res) <= 0) AddFloater("+" + std::to_string(n) + " " + ResourceName(res, n), Rgba(247, 243, 232), false);
		return true;
	}

	// The swing reached its target: what flies off, the number, the sound, the shake, the hit-stop, the node's kick.
	void Impact(const PendingImpact& p)
	{
		const glm::vec3 at = p.What.Point;
		const glm::vec3 eye = EyePosition();
		const glm::vec3 toward = glm::length(eye - at) > 0.01f ? glm::normalize(eye - at) : glm::vec3(0, 1, 0);
		const bool stone = p.Material == "stone" || p.Material == "metal";
		if (p.Material == "grass")
		{
			// blades in the air, no chips and no jolt
			m_Fx.Needles(at + glm::vec3(0.0f, 0.35f, 0.0f), 0.55f, p.Finished ? 14 : 5);
			PlaySound("step_grass", p.Finished ? 1.3f : 0.9f, 0.9f);
			if (p.Finished) PlaySfx("sweep", 0.3f, 0.1f);
			m_Kicks[p.What.Index] = { 0.0f, 0.12f, false };
			return;
		}
		m_Fx.Strike(at, toward, stone ? "stone" : "wood", p.Level);
		SpawnChips(at, p.Material, p.Level == 0 ? 3 : 6);
		std::uniform_real_distribution<float> u(-1.0f, 1.0f);
		m_Damage.push_back({ at + glm::vec3(0.0f, 0.15f, 0.0f), p.Damage, p.NumberLevel == 1, 0.0f, p.NumberLevel, 0.25f * u(m_Rng) });
		PlaySfx(stone ? "hit_stone" : "hit_wood", p.Level == 0 ? 0.75f : 0.95f);
		if (p.Level >= 1) PlaySfx("crit", 0.55f);
		if (p.Level >= 2) PlaySfx("fortune", 0.6f, 0.02f);
		m_HitStop = HitStopFor(p.Level, m_SwingLength);
		m_Trauma = std::min(1.0f, m_Trauma + (p.Level == 0 ? 0.3f : p.Level == 1 ? 0.5f : 0.62f));
		if (p.What.What == Target::Kind::Vein && p.Finished) { m_Fx.RockBreak(at); PlaySfx("rock_break", 0.8f); m_Trauma = std::min(1.0f, m_Trauma + 0.2f); }
		if (p.What.What != Target::Kind::Node || p.What.Index < 0 || p.What.Index >= static_cast<int>(m_Game.Nodes.size())) return;
		const NodeInstance& n = m_Game.Nodes[static_cast<size_t>(p.What.Index)];
		if (p.Tree && n.State == NodeState::Standing)
		{
			// the crown shakes needles down; the pine sways
			const Element* e = m_Content.FindElement(n.Element);
			const float h = (e ? e->Height : 5.0f) * n.Scale;
			m_Fx.Needles(NodeBase(n) + glm::vec3(0.0f, 0.75f * h, 0.0f), 0.9f * n.Scale, p.Level == 0 ? 4 : 12);
			m_Kicks[p.What.Index] = { 0.0f, p.Level == 0 ? 0.04f : p.Level == 1 ? 0.075f : 0.09f, false };
		}
		else if (!p.Tree)
		{
			m_Kicks[p.What.Index] = { 0.0f, p.Finished ? 2.6f : p.Level == 0 ? 1.0f : 1.8f, true };
			if (p.Finished)
			{
				// the rock bursts into shards (a vein: it gives its yield and is whole again)
				m_Fx.RockBreak(NodeBase(n) + glm::vec3(0.0f, 0.5f, 0.0f));
				PlaySfx("rock_break", 0.8f);
				m_Trauma = std::min(1.0f, m_Trauma + 0.2f);
			}
		}
	}

	// ---- the player's skills (hands.json skills; Skills.cpp)

	void UpdateSkills(const GB::IInputSource& input)
	{
		constexpr GB::Key keys[] = { GB::Key::Z, GB::Key::X, GB::Key::C };
		static const char* const ids[] = { "sweep", "whistle", "eye" };
		for (size_t i = 0; i < 3; ++i)
		{
			const bool down = input.IsKeyDown(keys[i]);
			if (down && !m_SkillWasDown[i]) DoSkill(ids[i]);
			m_SkillWasDown[i] = down;
		}
		// the weak spot of the rock looked at, while the eye lasts
		const bool rock = m_Target.What == Target::Kind::Vein || (m_Target.What == Target::Kind::Node && !m_Game.Nodes[static_cast<size_t>(m_Target.Index)].Rule->Plant);
		if (m_Game.SkillLeft("eye") <= 0.0f || !rock || !Strikable(m_Target)) { if (m_Game.SkillLeft("eye") <= 0.0f) m_WeakAt = {}; return; }
		if (m_WeakAt.What == m_Target.What && m_WeakAt.Index == m_Target.Index) return;
		std::uniform_real_distribution<float> u(-1.0f, 1.0f);
		const glm::vec3 to = EyePosition() - m_Target.Centre;
		const float yaw = std::atan2(to.x, to.z) + 1.0f * u(m_Rng), up = 0.15f + 0.45f * u(m_Rng), r = 0.75f * std::clamp(m_Target.Radius, 0.35f, 0.65f);
		m_WeakAt = m_Target;
		m_WeakAt.Point = m_Target.Centre + r * glm::vec3(std::sin(yaw) * std::cos(up), std::sin(up), std::cos(yaw) * std::cos(up));
		m_WeakSeen = m_Time;
	}

	// The strike goes to the marked spot: the line of sight passes within the skill's radius of it.
	bool OnWeakSpot(const Target& t) const
	{
		if (m_WeakAt.What == Target::Kind::None || m_WeakAt.What != t.What || m_WeakAt.Index != t.Index || m_Game.SkillLeft("eye") <= 0.0f) return false;
		const glm::vec3 to = m_WeakAt.Point - EyePosition(), dir = LookDirection();
		return glm::length(to - dir * glm::dot(to, dir)) <= m_Content.Hand.FindSkill("eye")->Radius;
	}

	void DoSkill(const std::string& id)
	{
		Game& g = m_Game;
		if (!g.SkillOpen(id) || g.Riding() || m_Ride.On()) return;
		if (g.SkillWait(id) > 0.0f) { PlaySfx("tick", 0.3f); return; }
		const std::string name = m_Lang.Name("skill", id, id);
		if (id == "sweep")
		{
			if (m_Cooldown > 0.0f) return;
			const bool mine = InMine();
			const glm::vec3 at = m_Player.GetPosition(), look = LookDirection();
			const auto plan = [&](glm::vec2 xz) { return mine ? m_MineShape.Plan(xz) : xz; };
			const glm::vec2 from = plan({ at.x, at.z }), ahead = plan(glm::vec2(at.x, at.z) + glm::normalize(glm::vec2(look.x, look.z) + 1e-5f)) - from;
			const auto hits = g.Sweep(mine, from, ahead);
			if (hits.empty()) { AddFloater(m_Lang.Text("{0}: nothing to strike within reach", name), Rgba(200, 205, 208), false); return; }
			m_Charge = -1.0f;
			m_Cooldown = std::max(g.Stats().Interval, 0.6f);
			m_SwingLength = m_Cooldown;
			m_SwingTime = 0.0f;
			std::map<std::string, int> gained;
			int felled = 0;
			for (const auto& [k, r] : hits)
			{
				PendingImpact p;
				p.What.What = mine ? Target::Kind::Vein : Target::Kind::Node;
				p.What.Index = k;
				p.What.Centre = mine ? m_MineShape.Veins()[static_cast<size_t>(k)].At : NodeBase(g.Nodes[static_cast<size_t>(k)]) + glm::vec3(0.0f, 0.9f, 0.0f);
				p.What.Point = p.What.Centre + 0.3f * glm::normalize(EyePosition() - p.What.Centre);
				p.Material = mine ? "metal" : g.Nodes[static_cast<size_t>(k)].Rule->Material;
				p.Tree = !mine && g.Nodes[static_cast<size_t>(k)].Rule->Plant;
				p.Delay = Swing(m_SwingLength).Impact() + 0.012f * glm::length(p.What.Centre - at);
				p.Finished = r.Finished;
				p.Damage = r.Damage;
				p.NumberLevel = 1;
				felled += r.Finished;
				for (const auto& [res, n] : r.Gained) gained[res] += n;
				m_Pending.push_back(p);
			}
			for (const auto& [res, n] : gained)
				if (g.Weight(res) <= 0) AddFloater("+" + std::to_string(n) + " " + ResourceName(res, n), Rgba(247, 243, 232), false);
			AddFloater(name + ": " + m_Lang.Text("{0} struck, {1} down", hits.size(), felled), Rgba(255, 220, 140), true);
			PlaySfx("sweep", 0.8f);
			return;
		}
		if (id == "whistle" && g.Bots.empty()) { AddFloater(m_Lang.Text("No automaton to hear it yet"), Rgba(200, 205, 208), false); return; }
		if (!g.UseSkill(id)) return;
		const SkillDef& s = *m_Content.Hand.FindSkill(id);
		const std::string seconds = m_Lang.Num(s.Seconds, 0);
		if (id == "whistle") { PlaySfx("whistle", 0.75f, 0.02f); AddFloater(m_Lang.Text("The automatons hurry: x{0} for {1} s", m_Lang.Num(s.Power, 1), seconds), Rgba(120, 220, 215), true); }
		else { PlaySfx("crit", 0.4f); AddFloater(m_Lang.Text("Strike rocks and veins at the mark: a sure critical, {0} s", seconds), Rgba(255, 190, 90), true); }
	}

	// The wrench is what R makes at this bench: once, and not before a tool that can be remade now.
	bool WrenchHere(int site) const
	{
		const std::string tool = m_Game.RemakeAt(site);
		return m_Game.WrenchAt(site) && (tool.empty() || !m_Game.CanRemake(tool, site));
	}

	// R at a bench: the tool in the hand (or the first that can be) remade of what comes next.
	void RemakeTool(int site)
	{
		Game& g = m_Game;
		if (WrenchHere(site))
		{
			if (!g.MakeWrench(site)) { PlaySfx("tick", 0.4f); return; }
			for (const auto& [res, n] : m_Content.Elders.WrenchCost) AddFloater("-" + Big(n) + " " + ResourceName(res, n), Rgba(230, 180, 120), false);
			AddFloater(m_Lang.Text("Made: {0}", m_Lang.Text("a wrench")), Rgba(255, 220, 140), true);
			AddFloater(m_Lang.Text("The old automatons of the island can be mended with it"), Rgba(200, 235, 235), false);
			OnBought();
			PlaySfx("hit_stone", 0.7f);
			SaveNow();
			return;
		}
		const std::string tool = g.RemakeAt(site);
		if (tool.empty()) return;
		const auto cost = g.TierCost(*g.NextTier(tool));
		if (!g.Remake(tool, site)) { PlaySfx("tick", 0.4f); return; }
		for (const auto& [res, n] : cost) AddFloater("-" + Big(n) + " " + ResourceName(res, n), Rgba(230, 180, 120), false);
		AddFloater(m_Lang.Text("Made: {0}", ToolName(tool)), Rgba(255, 220, 140), true);
		OnToolChanged();
		OnBought();
		PlaySfx("hit_stone", 0.7f);
		SaveNow();
	}

	// The tool slots (the director 2026-12-22): keys 1-9 pick a slot, the wheel the next or the one before; the model in the hand follows.
	void UpdateSlots(const GB::IInputSource& input)
	{
		const std::string before = m_Game.Me().ToolId;
		for (int i = 0; i < 9; ++i)
		{
			const bool down = input.IsKeyDown(static_cast<GB::Key>(static_cast<int>(GB::Key::D1) + i));
			if (down && !m_DigitWasDown[i]) m_Game.SelectSlot(i);
			m_DigitWasDown[i] = down;
		}
		if (const float wheel = m_CursorCaptured ? input.GetScrollDelta() : 0.0f; wheel != 0.0f) m_Game.CycleTool(wheel < 0.0f ? 1 : -1);
		if (m_Game.Me().ToolId != before) OnToolChanged();
	}

	void OnToolChanged()
	{
		m_SlotChanged = m_Time;
		m_Game.Me().Streak = 0;
		PlaySfx("ui", 0.35f);
	}

	// E: the action of what is in sight (the label says which).
	void Use()
	{
		const Target t = m_Target;
		Game& g = m_Game;
		if (UseMine(t)) return;
		if (t.What == Target::Kind::Choice) { if (LightsAtTheDoor()) OpenLights(false); else ChooseEnd(0); return; }
		if (t.What == Target::Kind::Boat) { if (BoatWaits()) OpenLights(true); return; }
		if (t.What == Target::Kind::Elder || t.What == Target::Kind::ElderPart) { UseElder(t); return; }
		if (t.What == Target::Kind::Kiln) { UseKiln(); return; }
		if (t.What == Target::Kind::Village) { UseVillage(t); return; }
		if (t.What == Target::Kind::Zip) { UseZip(); return; }
		if (t.What == Target::Kind::Joinery) { UseJoinery(); return; }
		if (t.What == Target::Kind::Lantern)
		{
			if (!g.LightLantern(t.Index)) return;
			PlaySfx("lamp", 0.7f, 0.04f, &t.Point);
			DoAct("light");
			const int lit = g.LanternsLit(), all = g.LanternsOpen();
			const std::string share = PctFine(m_Content.Hours.LanternShare * static_cast<float>(lit));
			if (lit >= all) AddFloater(m_Lang.Text("Every lantern burns: the night pays +{0} % of the earnings", share), Rgba(255, 220, 140), true);
			else AddFloater(m_Lang.Text("Lanterns {0}: the night pays +{1} %", std::to_string(lit) + "/" + std::to_string(all), share), Rgba(255, 200, 120), false);
			return;
		}
		if (t.What == Target::Kind::Order)
		{
			const std::string res = g.Hours.Resource;
			const OrderResult r = g.GiveOrder();
			if (r.Count <= 0) return;
			AddFloater("-" + std::to_string(r.Count) + " " + ResourceName(res, r.Count) + "  +" + Big(static_cast<double>(r.Coins)) + " " + ResourceName("coin", 2), Rgba(160, 210, 120), false);
			if (r.Bonus > 0) AddFloater(m_Lang.Text("The order is whole: +{0} coins more", Big(static_cast<double>(r.Bonus))), Rgba(255, 220, 140), true);
			m_Fx.Coins(t.Point, static_cast<int>(std::min<long long>(r.Coins + r.Bonus, 1000000)));
			PlaySfx("coins", 0.6f);
			m_CoinPulse = 1.0f;
			return;
		}
		if (t.What == Target::Kind::Node)
		{
			if (const int n = g.PickUp(t.Index); n > 0) { DoAct("stoop"); PlaySound("step_wood", 1.3f, 0.6f); return; }
			return;
		}
		if (t.What == Target::Kind::Site)
		{
			if (g.CanDeliver(t.Index))
			{
				g.Deliver(t.Index);
				DoAct("stoop");
				for (const auto& [res, n] : g.Me().LastGiven) AddFloater("-" + Big(n) + " " + ResourceName(res, n), Rgba(230, 180, 120), false);
				PlaySound("step_wood", 0.7f, 0.9f);
				return;
			}
			if (const int n = g.Flume(t.Index); n > 0)
			{
				AddFloater(m_Lang.Text("{0} floating down", std::to_string(n) + " " + ResourceName(m_Content.Hand.CutResource, n)), Rgba(120, 200, 210), false);
				PlaySound("step_wood", 0.5f, 0.8f);
				return;
			}
			if (g.CanRideFlume() && g.Sites[static_cast<size_t>(t.Index)].Def->Id == m_Content.Hand.Flume.Element) { StartRide(Ride::Kind::Flume); return; }
			if (const Hands::ChuteDef* cd = g.ChuteOf(t.Index); cd && !cd->Logs())
			{
				// T2, T3: what went in, and what it will make at the box
				std::map<std::string, int> went;
				const size_t before = g.Sliding.size();
				if (g.Chute(t.Index) > 0)
				{
					double coins = 0.0;
					for (size_t i = before; i < g.Sliding.size(); ++i) { ++went[g.Sliding[i].Resource]; coins += g.ArrivalValue(g.Sliding[i].Resource); }
					std::string what;
					for (const auto& [res, n] : went) what += (what.empty() ? "" : ", ") + std::to_string(n) + " " + ResourceName(res, n);
					AddFloater(m_Lang.Text("{0} sliding down to the box: about {1}", what, Big(std::floor(coins)) + " " + ResourceName("coin", 2)), Rgba(160, 210, 120), false);
					PlaySound("step_wood", 0.6f, 0.9f);
				}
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
				AddFloater(m_Lang.Text("Made: {0}", ToolName(tool)), Rgba(255, 220, 140), true);
				if (m_Content.Hand.FindTool(tool)->Role == "light") AddFloater(m_Lang.Text("In your left hand: [V] lights it and puts it out"), Rgba(47, 168, 160), false);
				else AddFloater(m_Lang.Text("In your hand (slot {0}): keys 1-9 or the wheel change the tool", g.ActiveSlot() + 1), Rgba(47, 168, 160), false);
				OnToolChanged();
				OnBought();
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
						PlaySound(rc->Input == "stone" ? "step_stone" : "step_wood", 0.7f, 1.0f);
					}
					return;
				}
				m_CraftSite = t.Index;
				SetCursorCaptured(false);
				return;
			}
			// the water saw's big wheel (economia-progresion-v3.md 6): a level more, a log more every 3 s
			if (const std::string& id = g.Sites[static_cast<size_t>(t.Index)].Target->Id; g.UpgradeAuto(id))
			{
				AddFloater(m_Lang.Text("Big wheel level {0}: {1} logs a minute", g.AutoLevelOf(id), m_Lang.Num(g.AutoPerMinute(id), 0)), Rgba(255, 220, 140), true);
				OnBought();
				return;
			}
			return;
		}
		if (t.What == Target::Kind::Furniture)
		{
			const std::string& id = m_Content.Hand.FurnitureList[static_cast<size_t>(t.Index)].Id;
			if (id == m_Content.Hand.Garden.KitchenElement && g.HasFurniture(id))
			{
				// the hearth: a dish of one of each crop at hand (two different at least)
				const std::vector<std::string> crops = g.DishCrops();
				if (g.Cook())
				{
					std::string what;
					for (const std::string& c : crops) what += (what.empty() ? "" : ", ") + ResourceName(c, 1);
					AddFloater(m_Lang.Text("A dish of {0}: {1}", what, DishGain(crops)), Rgba(255, 220, 140), true);
					PlaySfx("buy", 0.4f, 0.03f);
				}
				return;
			}
			BuyPiece(id);
			return;
		}
		if (t.What == Target::Kind::Water) return;
		if (t.What == Target::Kind::Bed)
		{
			UseBedNow(t.Index);
			return;
		}
		if (t.What == Target::Kind::Static && m_Placed[static_cast<size_t>(t.Index)].Def->Id == m_Content.Hand.BedElement)
		{
			// sleeping (propuesta-casa-y-dormir.md 4.2): a fade, the day's summary and the night paid, the coins jumping off the bed; the world
			// goes on (no pause, no wait); the automatons are not recharged (decisiones 2026-12-22 23)
			if (!g.CanSleep() || m_Time - m_SleepAt < m_Content.Hand.SleepFade) return;
			if (m_Party.On()) LieDown();
			else ShowNight(g.Sleep());
			return;
		}
		if (t.What == Target::Kind::Hito)
		{
			// the hito's payment at its pillar, in parts (Game decides what is owed and what is taken)
			if (const int n = g.PayHito(t.Index); n > 0)
			{
				const HitoInstance& h = g.Hitos[static_cast<size_t>(t.Index)];
				if (!g.Me().LastGiven.empty())
				{
					std::string what;
					for (const auto& [res, k] : g.Me().LastGiven) what += (what.empty() ? "" : ", ") + Big(k) + " " + ResourceName(res, k);
					AddFloater(m_Lang.Text("{0}: worth {1}", what, Whole(n) + " " + ResourceName("coin", n)), Rgba(160, 210, 120), true);
				}
				else AddFloater("-" + std::to_string(n) + (h.Def->Cost.size() == 1 ? " " + ResourceName(h.Def->Cost.begin()->first, n) : std::string()), Rgba(230, 180, 120), false);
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
			const std::string& stall = m_Piles[static_cast<size_t>(t.Index)].Stall;
			SellAt(stall, m_Piles[static_cast<size_t>(t.Index)].Position);
			return;
		}
		if (t.What == Target::Kind::Pile && g.Carrying())
		{
			g.Drop();
			DoAct("stoop");
			PlaySound("step_wood", 0.9f, 0.8f);
		}
	}

	// E at the sell box ("") or at a stall that stands at `at`: sells; or sets up the small box that is still to be.
	void SellAt(const std::string& stall, const glm::vec3& at)
	{
		Game& g = m_Game;
		const Economy::Stall* st = stall.empty() ? nullptr : m_Content.Econ.FindStall(stall);
		if (st && g.StallOffered(stall))
		{
			if (!g.BuyStall(stall)) { PlaySfx("tick", 0.4f); return; }
			AddFloater(m_Lang.Text("Set up: {0}", ElementName(stall)), Rgba(255, 220, 140), true);
			m_Fx.Built(at, 0.5f, 1.0f);
			PlaySfx("built", 0.7f);
			if (!st->Opened.empty()) { m_StoryLine = m_Lang.Text(st->Opened); m_StoryAge = -1.6f; }
			OnBought();
			if (InMine()) BuildMineWorld();
			else UpdateObstacles();
			SaveNow();
			return;
		}
		if (st && !g.StallOpen(stall)) return;
		{
			std::uniform_real_distribution<float> roll(0.0f, 1.0f);
			const float luckyRoll = roll(m_Rng), jackpotRoll = roll(m_Rng);
			if (!g.Sell(luckyRoll, jackpotRoll, st != nullptr, st).empty())
			{
				const int coins = g.Me().LastSale.Coins;
				DoAct("stoop");
				AddFloater("+" + Big(coins) + " " + ResourceName("coin", coins), Rgba(240, 200, 90), true);
				// Buena racha, Comprador generoso: the units that sold lucky
				if (g.Me().LastSale.Jackpot > 0) AddFloater(m_Lang.Text("x{0}! {1} sold at ten times", m_Lang.Num(m_Content.Hand.SaleJackpotMultiplier, 0), g.Me().LastSale.Jackpot), Rgba(255, 215, 80), true);
				if (g.Me().LastSale.Lucky > 0) AddFloater(m_Lang.Text("x{0}! {1} sold with luck", m_Lang.Num(m_Content.Hand.SaleLuckyMultiplier, 0), g.Me().LastSale.Lucky), Rgba(255, 200, 90), true);
				// the coins jump out of the box, and ring
				m_Fx.Coins(at + glm::vec3(0.0f, 0.9f, 0.0f), coins);
				PlaySfx("coins", 0.6f);
				if (g.Me().LastSale.Jackpot > 0 || g.Me().LastSale.Lucky > 0) PlaySfx("fortune", 0.5f, 0.02f);
			}
		}
	}

	void StallLabel(const std::string& stall, std::string& name, std::string& action) const
	{
		const Game& g = m_Game;
		const Economy::Stall* st = m_Content.Econ.FindStall(stall);
		if (!st) return;
		name = ElementName(stall);
		// what it pays, said while it is still to be bought and as one sells
		std::string pays;
		if (st->Pays < 1.0f)
		{
			pays = m_Lang.Text("Pays {0}% of the box in the cove", static_cast<int>(std::lround(100.0f * st->Pays)));
			for (const auto& [res, n] : st->Prices) pays += "\n" + m_Lang.Text("Whole {0}, {1} coins each", ResourceName(res, 2), Big(g.StallPrice(res, st)));
		}
		if (g.StallOffered(stall))
		{
			const std::string cost = CostText(st->Cost);
			action = (g.CanAfford(st->Cost) ? m_Lang.Text("[E] set it up: {0}", cost) : m_Lang.Text("To set it up: {0}", cost)) + "\n" + pays;
		}
		else if (!g.StallOpen(stall))
			action = m_Lang.Text("Comes with {0}", g.HitoIndex(st->After) >= 0 ? m_Lang.Name("hito", st->After, st->After) : m_Lang.Name("goal", st->After, st->After));
		else if (g.CanSell(true))
		{
			const auto [res, n] = g.SaleLot(true);
			const int coins = g.SaleCoins(true, st);
			action = m_Lang.Text("[E] sell {0}: +{1}", std::to_string(n) + " " + ResourceName(res, n), std::to_string(coins) + " " + ResourceName("coin", coins));
			if (!pays.empty()) action += "\n" + pays;
		}
		else action = m_Lang.Text("Sells what you carry, right here") + (pays.empty() ? "" : "\n" + pays);
	}

	int BuiltCount() const
	{
		int n = 0;
		for (const SiteInstance& s : m_Game.Sites) n += s.Built;
		return n;
	}

	void OnBuilt()
	{
		// the sites just built (the ones not yet pulsed since they were built): their pulse and gold motes; the last one names the banner
		std::vector<int> fresh;
		for (size_t i = 0; i < m_Game.Sites.size(); ++i)
			if (m_Game.Sites[i].Built && !m_SeenBuilt.count(static_cast<int>(i))) fresh.push_back(static_cast<int>(i));
		if (fresh.empty())
			for (int i = static_cast<int>(m_Game.Sites.size()) - 1; i >= 0; --i)
				if (m_Game.Sites[static_cast<size_t>(i)].Built) { fresh.push_back(i); break; }
		for (const int i : fresh)
		{
			m_SeenBuilt.insert(i);
			const SiteInstance& st = m_Game.Sites[static_cast<size_t>(i)];
			m_BuiltPulse[i] = 0.0f;
			m_Fx.Built(glm::vec3(st.At.x, GroundAt(st.At), st.At.y), 0.5f * std::max(st.Def->Footprint.x, st.Def->Footprint.y), std::max(st.Def->Height, 1.0f));
		}
		if (!fresh.empty())
		{
			const SiteInstance& st = m_Game.Sites[static_cast<size_t>(fresh.back())];
			m_Banner = m_Lang.Text("Built: {0}!", m_Lang.Name("goal", st.Target->Id, st.Target->Id));
			m_BannerAge = 0.0f;
			if (const std::string gain = GoalGain(*st.Target); !gain.empty()) m_Floaters.push_back({ gain, Rgba(160, 210, 120), 5.0f, 0.0f, false });
			if (const std::string opens = GoalOpens(*st.Target); !opens.empty()) m_Floaters.push_back({ opens, Rgba(240, 200, 90), 6.0f, 0.0f, false });
		}
		PlaySfx("built", 0.7f, 0.0f);
	}

	// A piece of the house's furniture bought (at its spot or in the House tab): it pops in at its spot, and what it gives floats up.
	bool BuyPiece(const std::string& id)
	{
		const std::string gain = FurnitureGain(id);
		const std::string room = m_Content.Hand.FindFurniture(id) ? m_Content.Hand.FindFurniture(id)->Room : std::string();
		const bool wasComplete = m_Game.RoomComplete(room);
		if (!m_Game.BuyFurniture(id)) return false;
		m_FurnPulse[id] = 0.0f;
		AddFloater(UpperFirst(FurnitureName(id)) + (gain.empty() ? "" : ": " + gain), Rgba(255, 220, 140), true);
		if (!wasComplete && m_Game.RoomComplete(room))
			AddFloater(m_Lang.Text("{0} complete: {1}", UpperFirst(m_Lang.Name("room", room, room)), EffectsText(m_Content.Hand.FindRoom(room)->Complete)), Rgba(240, 200, 90), true);
		OnBought();
		return true;
	}

	std::string FurnitureName(const std::string& id) const { return m_Lang.Name("furniture", id, id); }

	// A piece's or a room's effects as words ("+2 load, +3 pp of the night's share"; the comfort apart).
	std::string EffectsText(const std::map<std::string, float>& effects, int comfort = 0) const
	{
		std::string out;
		const auto add = [&](const std::string& s) { out += (out.empty() ? "" : ", ") + s; };
		for (const auto& [k, v] : effects)
		{
			if (k == "load") add(m_Lang.Text("+{0} load", m_Lang.Num(v, 0)));
			else if (k == "walk") add(m_Lang.Text("+{0} % walking and running", PctFine(v)));
			else if (k == "botSpeed") add(m_Lang.Text("+{0} % the automatons' speed", PctFine(v)));
			else if (k == "restShare") add(m_Lang.Text("+{0} pp of the night's share", PctFine(v)));
			else if (k == "restCap") add(m_Lang.Text("+{0} min of the night's cap", m_Lang.Num(v / 60.0f, 0)));
			else if (k == "botRecharge") add(m_Lang.Text("the automatons charge in {0} s", m_Lang.Num(v, 0)));
			else if (k == "battery") add(m_Lang.Text("+{0} s of battery", m_Lang.Num(v, 0)));
			else if (k == "dishes") add(m_Lang.Text("cooks dishes of the garden: +{0} % for {1} s", PctFine(m_Content.Hand.Garden.DishPower), m_Lang.Num(m_Content.Hand.Garden.DishSeconds, 0)));
			else if (k == "buffPower") add(m_Lang.Text("+{0} points to every food", PctFine(v)));
			else if (k == "cropSale") add(m_Lang.Text("+{0} coins a crop sold", m_Lang.Num(v, 0)));
			else if (k == "dishSeconds") add(m_Lang.Text("+{0} s a dish", m_Lang.Num(v, 0)));
		}
		if (comfort > 0) add(m_Lang.Text("+{0} comfort", comfort));
		return out;
	}

	// What buying a piece changes, in numbers ("load 6 -> 8; the night's share 10 % -> 13 %"): Game::StatsWithFurniture against now.
	std::string FurnitureGain(const std::string& id) const
	{
		const HandStats now = m_Game.Stats(), next = m_Game.StatsWithFurniture(id);
		std::string out;
		const auto add = [&](const std::string& s) { out += (out.empty() ? "" : "; ") + s; };
		if (next.Load != now.Load) add(m_Lang.Text("load {0} -> {1}", now.Load, next.Load));
		if (std::fabs(next.Walk - now.Walk) > 1e-3f) add(m_Lang.Text("walking {0} -> {1} m/s", m_Lang.Num(now.Walk, 2), m_Lang.Num(next.Walk, 2)));
		if (std::fabs(next.NightShare - now.NightShare) > 1e-4f) add(m_Lang.Text("the night's share {0} % -> {1} %", PctFine(now.NightShare), PctFine(next.NightShare)));
		if (std::fabs(next.NightCap - now.NightCap) > 0.5f) add(m_Lang.Text("the night's cap {0} -> {1} min", m_Lang.Num(now.NightCap / 60.0f, 0), m_Lang.Num(next.NightCap / 60.0f, 0)));
		if (std::fabs(next.BotRecharge - now.BotRecharge) > 0.05f) add(m_Lang.Text("the automatons' charge {0} -> {1} s", m_Lang.Num(now.BotRecharge, 1), m_Lang.Num(next.BotRecharge, 1)));
		if (std::fabs(next.BotSpeed - now.BotSpeed) > 1e-3f) add(m_Lang.Text("the automatons {0} -> {1} m/s", m_Lang.Num(now.BotSpeed, 2), m_Lang.Num(next.BotSpeed, 2)));
		if (std::fabs(next.BotBattery - now.BotBattery) > 0.5f) add(m_Lang.Text("battery {0} -> {1} s", m_Lang.Num(now.BotBattery, 0), m_Lang.Num(next.BotBattery, 0)));
		if (std::fabs(next.CropSale - now.CropSale) > 0.5) add(m_Lang.Text("a crop sold {0} -> {1} coins", Big(m_Game.UnitPrice(GardenCrop(), now)), Big(m_Game.UnitPrice(GardenCrop(), next))));
		if (std::fabs(next.BuffPower - now.BuffPower) > 1e-4f)
			add(m_Lang.Text("a food +{0} % -> +{1} %, a dish +{2} % -> +{3} %", PctFine(GardenPower() + now.BuffPower), PctFine(GardenPower() + next.BuffPower),
				PctFine(m_Content.Hand.Garden.DishPower + now.BuffPower), PctFine(m_Content.Hand.Garden.DishPower + next.BuffPower)));
		if (std::fabs(next.DishSeconds - now.DishSeconds) > 0.5f) add(m_Lang.Text("a dish {0} -> {1} s", m_Lang.Num(now.DishSeconds, 0), m_Lang.Num(next.DishSeconds, 0)));
		if (next.Comfort != now.Comfort) add(m_Lang.Text("comfort {0} -> {1}", now.Comfort, next.Comfort));
		return out;
	}

	std::string GardenCrop() const { return m_Content.Hand.Garden.Crops.empty() ? std::string() : m_Content.Hand.Garden.Crops[0].Id; }
	float GardenPower() const { return m_Content.Hand.Garden.Crops.empty() ? 0.0f : m_Content.Hand.Garden.Crops[0].Power; }

	// A piece's state as its spot and the House tab say it: what it gives once yours, its price and gain, or what it waits for.
	std::string FurnitureAction(const std::string& id) const
	{
		const FurnitureOffer o = m_Game.OfferFurniture(id);
		if (!o.Def) return "";
		if (o.Owned) return EffectsText(o.Def->Effects, o.Def->Comfort);
		if (o.Room && o.Room->Closed) return m_Lang.Text(o.Room->Later.c_str());
		if (!o.Gate.empty()) return m_Lang.Text("Comes with {0}", m_Lang.Name("goal", o.Gate, o.Gate));
		const std::string price = Big(o.Cost) + " " + ResourceName("coin", 2), gain = FurnitureGain(id);
		if (o.Affordable) return m_Lang.Text("[E] buy: {0}", price) + (gain.empty() ? "" : " - " + gain);
		return m_Lang.Text("Cost: {0}", price) + (gain.empty() ? "" : " - " + gain);
	}

	// The piece standing at the bed's spot (the pallet, then the straw bed) for the bed's label.
	std::string BedName() const
	{
		for (const Hands::Furniture& f : m_Content.Hand.FurnitureList)
			if (f.At == m_Content.Hand.BedElement && m_Game.FurnitureShown(f.Id)) return UpperFirst(FurnitureName(f.Id));
		return ElementName(m_Content.Hand.BedElement);
	}

	// A purchase (a node of the tree, an automaton, a tool made, a level of the wheel): its chime and the coins line's pulse.
	void OnBought()
	{
		PlaySfx("buy", 0.55f, 0.03f);
		m_CoinPulse = 1.0f;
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
		// the hit-stop: the swing, the pieces flying, the particles and the shake hold still for a few hundredths at the impact (the rules, the
		// cooldown and the beat's window go on: a mechanic is never frozen)
		const float vdt = m_HitStop > 0.0f ? 0.0f : dt;
		m_HitStop = std::max(0.0f, m_HitStop - dt);
		for (PendingImpact& p : m_Pending) p.Delay -= dt;
		for (size_t i = 0; i < m_Pending.size();)
		{
			if (m_Pending[i].Delay > 0.0f) { ++i; continue; }
			const PendingImpact p = m_Pending[i];
			m_Pending.erase(m_Pending.begin() + static_cast<std::ptrdiff_t>(i));
			Impact(p);
		}
		m_SwingTime += vdt;
		m_SawAge += vdt;
		m_SawPose += ((m_SawAge < m_SwingLength + 0.45f ? 1.0f : 0.0f) - m_SawPose) * std::min(1.0f, 14.0f * vdt);
		m_SawSlide += (m_SawSide - m_SawSlide) * std::min(1.0f, 3.2f * vdt / std::max(m_SwingLength, 0.1f));
		m_Trauma = std::max(0.0f, m_Trauma - 1.8f * vdt);
		m_Fx.Update(vdt);
		if (m_Audio && m_CricketVoice != 0)   // the birds by day, the crickets by night; neither in the mine
		{
			const float hour = HourNow(), out = InMine() ? 0.0f : 1.0f;
			m_Audio->Mixer().SetVolume(m_BirdVoice, out * 0.25f * HoursShare(hour, { 5.2f, 20.4f }, 1.0f));
			m_Audio->Mixer().SetVolume(m_CricketVoice, out * 0.16f * HoursShare(hour, { 19.8f, 5.4f }, 1.0f));
		}
		if (m_Audio && m_Ground.Water.River())
		{
			GB::Listener ear;
			ear.Position = EyePosition();
			ear.Forward = { -std::cos(m_Pitch) * std::sin(m_Yaw), std::sin(m_Pitch), -std::cos(m_Pitch) * std::cos(m_Yaw) };
			m_Audio->Mixer().SetListener(ear);
		}
		if (m_FallMist) m_FallMist->Update(vdt, EyePosition());
		for (auto it = m_Kicks.begin(); it != m_Kicks.end();)
		{
			it->second.Age += vdt;
			it = it->second.Age > 1.0f ? m_Kicks.erase(it) : std::next(it);
		}
		UpdateFalls(dt);
		for (auto it = m_BuiltPulse.begin(); it != m_BuiltPulse.end();)
		{
			it->second += dt;
			it = it->second > 1.2f ? m_BuiltPulse.erase(it) : std::next(it);
		}
		for (auto it = m_FurnPulse.begin(); it != m_FurnPulse.end();)
		{
			it->second += dt;
			it = it->second > 1.2f ? m_FurnPulse.erase(it) : std::next(it);
		}
		m_BannerAge += dt;
		// the coins line rolls toward the count (a sale counts up, a purchase down) and shows the change beside it
		const int coins = m_Game.Count("coin");
		if (coins != m_CoinsSeen)
		{
			m_CoinDelta = (m_CoinDeltaAge < 1.2f ? m_CoinDelta : 0) + (coins - m_CoinsSeen);
			m_CoinDeltaAge = 0.0f;
			if (coins > m_CoinsSeen) m_CoinPulse = 1.0f;
			m_CoinsSeen = coins;
		}
		m_CoinDeltaAge += dt;
		m_CoinPulse = std::max(0.0f, m_CoinPulse - 2.0f * dt);
		{
			const double gap = static_cast<double>(coins) - m_CoinsShown;
			const double step = gap * (1.0 - std::exp(-7.0 * dt));
			m_CoinsShown += std::fabs(step) < 1.0 && std::fabs(gap) >= 1.0 ? (gap > 0.0 ? 1.0 : -1.0) : step;
			if (std::fabs(static_cast<double>(coins) - m_CoinsShown) < 0.5) m_CoinsShown = coins;
		}
		for (LoadPop& lp : m_LoadPops)
		{
			if ((lp.Delay -= dt) > 0.0f) continue;
			lp.Age += dt;
			if (!lp.Sounded) { lp.Sounded = true; PlaySfx("pickup", 0.35f, 0.1f); }
		}
		m_LoadPops.erase(std::remove_if(m_LoadPops.begin(), m_LoadPops.end(), [](const LoadPop& lp) { return lp.Age >= 0.8f; }), m_LoadPops.end());
		for (Chip& c : m_Chips)
		{
			c.Velocity.y -= 9.0f * vdt;
			c.Position += c.Velocity * vdt;
			const float ground = GroundAt({ c.Position.x, c.Position.z });
			if (c.Position.y < ground) { c.Position.y = ground; c.Velocity = glm::vec3(0.0f); c.Spin = glm::vec3(0.0f); }
			c.Angles += c.Spin * vdt;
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

	// The game's own sounds (Sfx.h), with a little random pitch (jitter: the fraction either side) so a series of strikes never sounds the
	// same twice; a sound far from the eyes plays quieter (at: where it happens; none: beside the player).
	void PlaySfx(const char* id, float volume, float jitter = 0.07f, const glm::vec3* at = nullptr)
	{
		if (!m_Audio || !m_Audio->HasDevice()) return;
		const auto it = m_Sfx.find(id);
		if (it == m_Sfx.end() || !it->second) return;
		std::uniform_real_distribution<float> u(-1.0f, 1.0f);
		GB::PlayParams p;
		p.Pitch = 1.0f + jitter * u(m_Rng);
		p.Volume = volume;
		if (at) p.Volume *= std::clamp(1.0f - glm::length(*at - EyePosition()) / 45.0f, 0.12f, 1.0f);
		if (std::strcmp(id, "ui") == 0) p.BusId = GB::Bus::Ui;
		m_Audio->Mixer().Play(it->second, p, id);
	}

	// A fall starts whoever felled the pine (the player, the chain, a feller): its creak; it lands (dust, needles, a thud that shakes the
	// view when it is near); it settles and its logs appear with a puff.
	static constexpr float kFxRange = 50.0f;   // metres from the eyes beyond which a fall makes no sound nor particles
	void UpdateFalls(float dt)
	{
		for (size_t i = 0; i < m_Game.Nodes.size(); ++i)
		{
			const NodeInstance& n = m_Game.Nodes[i];
			const NodeState before = i < m_PrevStates.size() ? m_PrevStates[i] : n.State;
			if (before == NodeState::Standing && n.State == NodeState::Falling && n.Rule->Plant)
			{
				m_Falls[static_cast<int>(i)] = {};
				m_Kicks.erase(static_cast<int>(i));
				const glm::vec3 base = NodeBase(n);
				if (glm::length(base - EyePosition()) < kFxRange) PlaySfx("tree_creak", 0.6f, 0.06f, &base);
			}
			if (i < m_PrevStates.size()) m_PrevStates[i] = n.State;
		}
		for (auto it = m_Falls.begin(); it != m_Falls.end();)
		{
			const NodeInstance& n = m_Game.Nodes[static_cast<size_t>(it->first)];
			FallAnim& f = it->second;
			f.Clock += dt;
			const glm::vec3 base = NodeBase(n);
			const bool near = glm::length(base - EyePosition()) < kFxRange;   // the automatons' far trees fall silently, without particles
			if (!f.Landed && f.Clock >= FallLand())
			{
				f.Landed = true;
				if (!near) { ++it; continue; }
				const Element* e = m_Content.FindElement(n.Element);
				const float length = (e ? e->Height : 5.0f) * n.Scale;
				m_Fx.TreeLands(base, FallDirection(n), length);
				PlaySfx("tree_thud", 0.9f, 0.06f, &base);
				const float close = 1.0f - glm::length(base - EyePosition()) / 25.0f;
				if (close > 0.0f) m_Trauma = std::min(1.0f, m_Trauma + 0.45f * close);
			}
			const bool gone = n.State != NodeState::Falling && n.State != NodeState::Fallen;
			if (gone || (f.Clock >= FallTotal() && n.State == NodeState::Fallen))
			{
				if (!gone && near)
					for (int k = 0; k < n.Lying; ++k) m_Fx.LogsAppear(LogPosition(n) - FallDirection(n) * (0.7f * static_cast<float>(k)));
				it = m_Falls.erase(it);
			}
			else
				++it;
		}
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
			GB_CLIENT_INFO("Incremental: {:.1f} fps ({:.2f} ms/frame), {} scene objects, GPU {:.2f} ms, {} draw calls ({} instanced), {} k triangles, {} particles, {} chips",
				static_cast<float>(m_StatFrames) / m_StatTime, 1000.0f * m_StatTime / static_cast<float>(m_StatFrames), m_Scene.Objects.size(), rs.GpuTotalMs,
				rs.DrawCalls, rs.InstancedDraws, rs.Triangles / 1000, m_Fx.Live(), m_Chips.size());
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
			if (t.CraftAt == station && !m_Game.Owns(t.Id) && (t.Role == "fell" || t.Role == "saw" || m_Game.GateOpen(t.After))) return &t;   // (the branch of the sickle and the rod: once it is open)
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

	// "Pine · 3 strikes with the axe · gives 2 logs": what there is to say of a thing, in one line.
	static std::string Dotted(const std::vector<std::string>& parts)
	{
		std::string out;
		for (const std::string& p : parts) if (!p.empty()) out += (out.empty() ? "" : "  \xC2\xB7  ") + p;
		return out;
	}
	// A tool by its name, with what it is made of once it is remade ("Hacha de cobre").
	std::string ToolName(const std::string& tool, const ToolTier* tier) const { return tier ? m_Lang.Name("tier", tool + "_" + tier->Id, tool + " of " + tier->Id) : m_Lang.Name("tool", tool, tool); }
	std::string ToolName(const std::string& tool) const { return ToolName(tool, m_Game.TierNow(tool)); }
	std::string ToolWord(const std::string& tool) const { return LowerFirst(ToolName(tool)); }
	std::string MouseHint(const std::string& text) const { return "\n" + text; }

	// What the right button does on what is looked at with the tool in the hand ("" nothing).
	std::string GestureHint(bool vein, int index, bool tree = false) const
	{
		const ToolGesture* k = m_Game.Gesture();
		if (!k) return "";
		const std::string power = m_Lang.Num(m_Game.GesturePower(), 1);
		if (k->What == ToolGesture::Kind::Charge) return MouseHint(m_Lang.Text("[right click] hold it and let go: up to x{0}", power));
		if (k->What == ToolGesture::Kind::Pry && !tree)
			return MouseHint(m_Game.CanPry(vein, index) ? m_Lang.Text("Crack open - [right click] pry: x{0}", power)
				: m_Lang.Text("Crack {0}/{1}", m_Game.CracksOn(vein, index), k->Count));
		return "";
	}

	// "40 000 monedas + 12/20 cobre nativo": what is short says how much of it one has.
	std::string CostText(const std::map<std::string, int>& cost) const
	{
		std::string text;
		for (const auto& [res, n] : cost)
			text += (text.empty() ? "" : " + ") + (res == "coin" || m_Game.Available(res) >= n ? Big(n) : Big(m_Game.Available(res)) + "/" + Big(n)) + " " + ResourceName(res, n);
		return text;
	}

	// The bench's line for the tool it would remake: "[R] Hacha de cobre: 40 000 monedas + 12/20 cobre nativo", and what it gains.
	void RemakeLabel(int site, std::vector<std::string>& actions, std::string& gain) const
	{
		const Game& g = m_Game;
		if (WrenchHere(site))
		{
			const auto& price = m_Content.Elders.WrenchCost;
			actions.push_back((g.CanAfford(price) ? "[R] " : "") + UpperFirst(m_Lang.Text("a wrench")) + ": " + CostText(price));
			gain = (gain.empty() ? "" : gain + "\n") + m_Lang.Text("It mends the old automatons that sit about the island");
			return;
		}
		std::string tool = g.RemakeAt(site);
		if (tool.empty()) tool = g.RemakeAt(site, true);
		if (tool.empty()) return;
		const ToolTier& next = *g.NextTier(tool);
		const std::string line = ToolName(tool, &next) + ": " + CostText(g.TierCost(next));
		if (!g.GateOpen(next.After))
			actions.push_back(line + " (" + m_Lang.Text("after {0}", m_Lang.Name("goal", next.After, m_Lang.Name("hito", next.After, next.After))) + ")");
		else actions.push_back(g.CanRemake(tool, site) ? "[R] " + line : line);
		const float now = g.DamageOf(*m_Content.Hand.FindTool(tool)), then = m_Content.Hand.FindTool(tool)->Damage * next.Damage;
		gain = (gain.empty() ? "" : gain + "\n") + ToolName(tool, &next) + ": " + m_Lang.Text("+{0} % damage, and a stronger right click", Pct(then / now - 1.0f));
	}
	std::string YieldText(const std::map<std::string, int>& yield) const
	{
		std::string what;
		for (const auto& [res, n] : yield) what += (what.empty() ? "" : ", ") + std::to_string(n) + " " + ResourceName(res, n);
		return what.empty() ? "" : m_Lang.Text("gives {0}", what);
	}

	// What a goal's building gives ("" nothing to say): its recipe, against the station before it; what it works alone; its chute or flume.
	std::string GoalGain(const Goal& goal) const
	{
		const Hands& h = m_Content.Hand;
		const std::string& el = goal.Unlocks;
		if (!goal.Replaces.empty() || !goal.Gives.empty())
		{
			// a phase of the house: the tools it gives (their stone a strike, against the axe's), the tree's nodes it opens, the caps' levels
			std::string line;
			const Tool* axe = h.FindTool("axe");
			for (const std::string& id : goal.Gives)
				if (const Tool* t = h.FindTool(id))
					line += (line.empty() ? "" : ". ") + m_Lang.Text("{0}: {1} stone a strike (the axe {2})", UpperFirst(m_Lang.Name("tool", id, id)),
						m_Lang.Num(t->Damage * t->MultOn("stone"), 1), m_Lang.Num(axe ? axe->Damage * axe->MultOn("stone") : 1.0f, 1));
			int nodes = 0, caps = 0;
			for (const Perk& p : h.Perks)
			{
				nodes += p.After == goal.Id;
				for (const auto& [level, gate] : p.AfterLevels) caps += gate == goal.Id;
			}
			if (nodes > 0) line += (line.empty() ? "" : ". ") + m_Lang.Text("{0} more upgrades to buy in the tree (Tab)", nodes);
			if (caps > 0) line += (line.empty() ? "" : ". ") + m_Lang.Text("{0} trades: up to 6 automatons each (4 before)", caps);
			if (!line.empty()) return line;
		}
		if (const Hands::Recipe* r = h.FindRecipe(el))
		{
			const std::string out = ResourceName(r->Output, r->PerInput), title = UpperFirst(ResourceName(r->Output, 2));
			if (const Hands::Recipe* before = EarlierRecipe(*r))
				return m_Lang.Text("{0}: 1 {1} -> {2} {3} (before {4}): +{5} coins a {1}", title, ResourceName(r->Input, 1), r->PerInput, out, before->PerInput,
					(r->PerInput - before->PerInput) * SalePrice(r->Output));
			if (r->PerInput == 1 && SalePrice(r->Input) > 0) return m_Lang.Text("{0}: {1} coins each ({2} before)", title, SalePrice(r->Output), SalePrice(r->Input));
			if (SalePrice(r->Input) > 0)
				return m_Lang.Text("{0}: 1 {1} -> {2} {3}, {4} coins each (1 {1} sells for {5})", title, ResourceName(r->Input, 1), r->PerInput, out, SalePrice(r->Output), SalePrice(r->Input));
			return m_Lang.Text("{0}: 1 {1} -> {2} {3}, {4} coins each", title, ResourceName(r->Input, 1), r->PerInput, out, SalePrice(r->Output));
		}
		for (const Hands::Recipe& r : h.AutoRecipes)
			if (r.Goal == goal.Id)
				return m_Lang.Text("Works the pile alone: 1 {0} -> {1} {2} every {3} s ({4} {5} a minute)", ResourceName(r.Input, 1), r.PerInput, ResourceName(r.Output, r.PerInput),
					m_Lang.Num(r.Seconds, 0), static_cast<int>(std::lround(60.0f / std::max(r.Seconds, 0.01f) * static_cast<float>(r.PerInput))), ResourceName(r.Output, 2));
		if (const Hands::ChuteDef* c = h.FindChute(el); c && !c->Logs())
		{
			// T2, T3: the walk to the box it saves (straight from its mouth to the box x1.2, as the bot's trips), and what a piece sells for
			glm::vec2 mouth{ 0.0f }, box{ 0.0f };
			for (const Placement& p : m_Content.Layout)
			{
				if (p.Element == el) mouth = { p.X, p.Z };
				if (p.Element == m_Content.Econ.SaleElement) box = { p.X, p.Z };
			}
			const int metres = static_cast<int>(std::lround(glm::length(box - mouth) * 1.2f));
			const std::string last = m_Game.Dressed(c->Resources.back());
			std::string line = m_Lang.Text("{0} dropped at its mouth slide down to the box in {1} s and sell there ({2} coins each): no walking {3} m to sell",
				UpperFirst(ResourceName(last, 2)), m_Lang.Num(c->Seconds, 0), SalePrice(last), metres);
			if (c->Feeds) line += ". " + m_Lang.Text("While the house's phase needs {0}, they go to its pile", ResourceName(c->Resources.back(), 2));
			for (const Economy::Stall& st : m_Content.Econ.Stalls)
				if (st.After == goal.Id) line += ". " + m_Lang.Text("Opens the {0}: sell what you carry there", LowerFirst(ElementName(st.Element)));
			return line;
		}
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
		{
			if (tool.After == goal.Id) list += (list.empty() ? "" : ", ") + m_Lang.Name("tool", tool.Id, tool.Id);
			for (const ToolTier& k : tool.Tiers)
				if (k.After == goal.Id) list += (list.empty() ? "" : ", ") + ToolName(tool.Id, &k);
		}
		for (const SkillDef& k : m_Content.Hand.Skills)
			if (k.After == goal.Id) list += (list.empty() ? "" : ", ") + m_Lang.Text("the skill {0} [{1}]", m_Lang.Name("skill", k.Id, k.Id), KeyOf(k.Id.c_str()));
		for (const Economy::BotKind& k : m_Content.Econ.BotKinds)
			if (k.After == goal.Id) list += (list.empty() ? "" : ", ") + m_Lang.Name("bot", k.Id, k.Id);
		if (m_Content.Clay.There && m_Content.Clay.After == goal.Id) list += (list.empty() ? "" : ", ") + m_Lang.Text("the old kiln of the vega");
		if (m_Content.Rides.There && m_Content.Rides.After == goal.Id) list += (list.empty() ? "" : ", ") + m_Lang.Text("the zip line of the mine");
		if (const auto it = goal.Provides.find("battery"); it != goal.Provides.end())
			list += (list.empty() ? "" : ", ") + m_Lang.Text("batteries of {0} s", m_Lang.Num(it->second, 0));
		if (const auto it = goal.Provides.find("chargerSlots"); it != goal.Provides.end())
			list += (list.empty() ? "" : ", ") + m_Lang.Text("{0} places at the charger", m_Lang.Num(it->second, 0));
		if (const auto it = goal.Provides.find("botAxe"); it != goal.Provides.end())
			list += (list.empty() ? "" : ", ") + m_Lang.Text("axes x{0} for the fellers", m_Lang.Num(it->second, 0));
		for (const Hito& hi : m_Content.Econ.Hitos)
			if (hi.After == goal.Id) list += (list.empty() ? "" : ", ") + m_Lang.Name("hito", hi.Id, hi.Id);
		// the house's phases: the zones they open, the tools they give, the nodes of the tree they open (and the caps' levels)
		for (const Zone& z : m_Content.Island.Zones)
			if (z.Opens == goal.Id) list += (list.empty() ? "" : ", ") + m_Lang.Name("zone", z.Id, z.Id);
		for (const std::string& tool : goal.Gives) list += (list.empty() ? "" : ", ") + m_Lang.Text("{0} (free)", m_Lang.Name("tool", tool, tool));
		int nodes = 0, levels = 0;
		for (const Perk& p : m_Content.Hand.Perks)
		{
			nodes += p.After == goal.Id;
			for (const auto& [level, gate] : p.AfterLevels) levels += gate == goal.Id;
		}
		const bool gain = !goal.Replaces.empty() || !goal.Gives.empty();   // (then GoalGain says them)
		if (nodes > 0 && !gain) list += (list.empty() ? "" : ", ") + m_Lang.Text("{0} nodes of the tree", nodes);
		if (levels > 0 && !gain) list += (list.empty() ? "" : ", ") + m_Lang.Text("levels 3 and 4 of {0} caps", levels);
		for (const Hands::Room& room : m_Content.Hand.Rooms)
			if (room.After == goal.Id && !room.Closed)
				list += (list.empty() ? "" : ", ") + m_Lang.Text("the {0}: {1} spots for furniture", LowerFirst(m_Lang.Name("room", room.Id, room.Id)), static_cast<int>(room.Pieces.size()));
		std::string out = list.empty() ? "" : m_Lang.Text("Opens: {0}", list);
		// what it opens that is not in the game yet
		std::string later;
		for (const std::string& l : goal.Later) later += (later.empty() ? "" : ", ") + m_Lang.Text(l.c_str());
		if (!later.empty()) out += (out.empty() ? "" : "\n") + m_Lang.Text("Comes later: {0}", later);
		return out;
	}

	// A site's price as the player reads it: the coins it has of them, and each material delivered ("1.200/1.500 monedas, 20/60 piedras").
	std::string SiteOwed(int site) const
	{
		const SiteInstance& s = m_Game.Sites[static_cast<size_t>(site)];
		const int coins = s.Built ? s.Target->Amount : s.Target->Placed || s.Target->Resource == "coin" ? std::min(m_Game.Count(s.Target->Resource), s.Target->Amount) : s.Delivered;
		std::string out = Big(coins) + "/" + Big(s.Target->Amount) + " " + ResourceName(s.Target->Resource);
		for (const auto& [res, n] : s.Target->Materials)
		{
			const auto it = s.Given.find(res);
			out += ", " + Big(it == s.Given.end() ? 0 : it->second) + "/" + Big(n) + " " + ResourceName(res);
		}
		return out;
	}
	float SiteShare(int site) const
	{
		const SiteInstance& s = m_Game.Sites[static_cast<size_t>(site)];
		if (s.Built) return 1.0f;
		const int coins = s.Target->Placed || s.Target->Resource == "coin" ? std::min(m_Game.Count(s.Target->Resource), s.Target->Amount) : s.Delivered;
		float share = static_cast<float>(coins) / static_cast<float>(std::max(1, s.Target->Amount));
		for (const auto& [res, n] : s.Target->Materials)
		{
			const auto it = s.Given.find(res);
			share += static_cast<float>(it == s.Given.end() ? 0 : it->second) / static_cast<float>(n);
		}
		return share / static_cast<float>(1 + s.Target->Materials.size());
	}

	// What a tool gives, against the hand: its damage and the strikes a pine takes; a saw, the planks it saws where the pine falls.
	std::string ToolGain(const Tool& tool) const
	{
		if (tool.Role == "reap")
			return m_Lang.Text("Cuts esparto by clumps ({0} each); ripe beds, all at once and +{1}", PriceOf("esparto"), tool.ReapExtra);
		if (tool.Role == "light") return m_Lang.Text("It lights the night and the mine; squid come to it");
		if (tool.Role == "fish")
		{
			double least = 1e9, most = 0.0;
			for (const FishDef& f : m_Content.Fishing.Fish) { const double c = m_Game.UnitPrice(f.Id, m_Game.Stats()); least = std::min(least, c); most = std::max(most, c); }
			return m_Lang.Text("Fish the cove and the pools: {0} kinds, {1} to {2} coins", m_Content.Fishing.Fish.size(), Big(least), Big(most));
		}
		const HandStats st = m_Game.StatsFor(tool.Id), hand = m_Game.StatsFor("hands");
		const float pine = m_Content.Hand.FindNode("pine") ? m_Content.Hand.FindNode("pine")->Health : 8.0f;
		std::string line = m_Lang.Text("Damage {0} a strike (hand {1}): a pine in {2} (by hand {3})", m_Lang.Num(st.On("wood"), 1), m_Lang.Num(hand.On("wood"), 1),
			Strikes(m_Game.StrikesFor(pine, st, "wood")), Strikes(m_Game.StrikesFor(pine, hand, "wood")));
		if (std::fabs(st.On("stone") - hand.On("stone")) > 1e-3f)
			line += ", " + m_Lang.Text("stone x{0}", m_Lang.Num(tool.MultOn("stone"), 1));
		if (std::fabs(st.Interval - hand.Interval) > 1e-3f) line += ", " + m_Lang.Text("a strike every {0} s (hand {1} s)", m_Lang.Num(st.Interval, 2), m_Lang.Num(hand.Interval, 2));
		if (tool.Role == "saw")
			line = m_Lang.Text("Saws the log where the pine falls: {0} planks in {1}, into your arms (no carrying logs down)", st.SawPlanks,
				Strikes(m_Game.StrikesFor(m_Content.Hand.SawHealth, st, "wood"))) + ". " + line;
		return line;
	}

	// The label of what is in sight: its name and state, and what the button and E do with it.
	void TargetLabel(std::string& name, std::string& action, float& health) const
	{
		const Target t = m_Target;
		const Game& g = m_Game;
		health = -1.0f;
		if (t.What == Target::Kind::Water) { WaterLabel(t.Index, name, action, health); return; }
		if (t.What == Target::Kind::Node)
		{
			const NodeInstance& n = g.Nodes[static_cast<size_t>(t.Index)];
			if (n.Rule->Tuft() && n.State != NodeState::Standing)
			{
				const float all[3] = { n.Rule->StumpSeconds, n.Rule->SproutSeconds, n.Rule->YoungSeconds };
				float left = -n.Timer;
				for (int k = n.State == NodeState::Stump ? 0 : n.State == NodeState::Sprout ? 1 : 2; k < 3; ++k) left += all[k];
				name = ElementName(n.Element) + " - " + m_Lang.Text("cut");
				action = m_Lang.Text("Grows back in {0} s", static_cast<int>(std::ceil(left)));
				return;
			}
			switch (n.State)
			{
			case NodeState::Standing:
				name = Dotted({ ElementName(n.Element), m_Lang.Text("{0} with {1}", Strikes(g.StrikesLeft(n)), ToolWord(g.Me().ToolId)), YieldText(NodeGives(n)) });
				action = g.Full(t.Index) ? m_Lang.Text("Your load is full: sell at the box") : m_Lang.Text(n.Rule->Plant ? "[click] fell" : "[click] strike");
				{
					// the best tool owned for it, when it is not the one in hand (economia-progresion-v3.md 3: "pine: 8 strikes by hand, 2 with the axe (2)")
					const std::string best = g.BestTool(n.Rule->Material);
					if (best != g.Me().ToolId)
					{
						const std::vector<std::string> slots = g.Slots();
						const int key = static_cast<int>(std::find(slots.begin(), slots.end(), best) - slots.begin()) + 1;
						action += "   " + m_Lang.Text("Better: {0} with {1} [{2}]", Strikes(g.StrikesFor(n.Health, g.StatsFor(best), n.Rule->Material)), ToolWord(best), key);
					}
				}
				if (!g.Full(t.Index)) action += GestureHint(false, t.Index, n.Rule->Plant);
				health = n.Health / n.Rule->Health;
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
						Strikes(g.StrikesFor(n.Health > 0.0f ? n.Health : m_Content.Hand.SawHealth, st, n.Rule->Material))) : m_Lang.Text("Arms full of planks"));
					if (g.CanSaw(t.Index) && g.Gesture()) action += MouseHint(m_Lang.Text("[click] and [right click] in turn: up to x{0}", m_Lang.Num(g.GesturePower(), 1)));
					if (n.Health > 0.0f) health = n.Health / m_Content.Hand.SawHealth;
				}
				break;
			case NodeState::Stump:
				name = ElementName("pine_stump");
				action = m_Lang.Text("Grows back in {0} s", static_cast<int>(std::lround(n.Rule->StumpSeconds - n.Timer + n.Rule->SproutSeconds + n.Rule->YoungSeconds)));
				break;
			case NodeState::Sprout:
			case NodeState::Young:
			{
				const NodeRule& h = *n.Rule;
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
				if (t.Index != g.CurrentSiteIndex())   // (the goal's own cost floats over it: DrawGoalCost)
				{
					name += " - " + SiteOwed(t.Index);
					health = SiteShare(t.Index);
				}
				std::string material;   // the first material still owed (the house's stone)
				for (const auto& [res, n] : s.Target->Materials) if (material.empty() && g.MaterialNeeded(t.Index, res) > 0) material = res;
				if (const std::string shut = SiteWaits(t.Index); !shut.empty()) action = shut;
				else if (s.Target->Placed) action = m_Lang.Text("[B] buy and place it");
				else if (!material.empty())
				{
					const int owe = g.MaterialNeeded(t.Index, material), have = g.Available(material);
					action = have > 0 ? m_Lang.Text("[E] deliver {0} here", Big(std::min(owe, have)) + " " + ResourceName(material, std::min(owe, have)))
						: m_Lang.Text("Bring {0}", ResourceName(material));
				}
				else if (s.Target->Resource == "coin")
					action = g.CanDeliver(t.Index) ? m_Lang.Text("[E] pay")
						: m_Lang.Text("Not enough coins");
				else if (g.CanDeliver(t.Index)) action = m_Lang.Text("[E] deliver");
				else action = m_Lang.Text("Bring {0}", ResourceName(s.Target->Resource));
				// what you gain (the director 2026-12-22) and what it opens
				if (const std::string gain = GoalGain(*s.Target); !gain.empty() && t.Index != g.CurrentSiteIndex()) action += "\n" + gain;   // (the goal's is in its pane)
				if (const std::string opens = GoalOpens(*s.Target); !opens.empty()) action += "\n" + opens;
				return;
			}
			std::vector<std::string> actions;
			if (const Hands::FlumeDef& fl = m_Content.Hand.Flume; !fl.Element.empty() && s.Def->Id == fl.Element)
			{
				// the flume's mouth: what dropping the logs does, and that without the water saw they wait on its pile
				const bool saw = g.Built(fl.To);
				action = g.Me().CarriedLogs > 0 ? m_Lang.Text("[E] drop the logs in the flume") : m_Lang.Text("[E] ride a log down to the sawmill");
				if (g.Me().CarriedLogs == 0 && saw) action += "\n" + m_Lang.Text("Logs dropped here float down to the water saw");
				if (!saw) action += (action.empty() ? "" : "   ") + m_Lang.Text("Without the water saw the logs stay on its pile");
				if (!g.Floating.empty()) name += " - " + m_Lang.Text("{0} floating", g.Floating.size());
				return;
			}
			if (const Hands::ChuteDef* cd = m_Content.Hand.FindChute(s.Def->Id); cd && !cd->Logs())
			{
				// T2, T3: what E sends down now, and the pieces on their way
				const int n = g.ChuteTakes(t.Index);
				std::string what;
				for (const std::string& r : cd->Resources) if (const int k = r == "stone" && g.Dressed(r) != r ? std::min(g.Available(r), g.NeededNow(r)) : g.Available(r); k > 0) what += (what.empty() ? "" : ", ") + Big(k) + " " + ResourceName(r, k);
				const bool rough = n == 0 && g.Available("stone") > 0 && g.Dressed("stone") != "stone" && std::find(cd->Resources.begin(), cd->Resources.end(), "stone") != cd->Resources.end();
				action = n > 0 ? m_Lang.Text("[E] send {0} down to the box", what) : rough ? m_Lang.Text("Dress the stone first: {0}", m_Lang.Name("goal", "stone_bench", "stone_bench"))
					: m_Lang.Text("{0} dropped here slide down to the box in {1} s and are sold there", UpperFirst(ResourceName(cd->Resources.back(), 2)), m_Lang.Num(cd->Seconds, 0));
				size_t sliding = 0;
				for (const Slide& sl : g.Sliding) sliding += sl.Site == t.Index;
				if (sliding > 0) name += " - " + m_Lang.Text("{0} sliding", sliding);
				if (g.SlideSold > 0) name += " - " + m_Lang.Text("{0} earned", Big(static_cast<double>(g.SlideCoins)) + " " + ResourceName("coin", 2));
				return;
			}
			if (const Hands::ChuteDef* cd = m_Content.Hand.FindChute(s.Def->Id))
			{
				action = g.Me().CarriedLogs > 0 ? m_Lang.Text("[E] drop the logs in the chute")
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
				if (!g.GateOpen(next->After)) line += " (" + m_Lang.Text("after {0}", m_Lang.Name("goal", next->After, m_Lang.Name("hito", next->After, next->After))) + ")";
				actions.push_back(line);
				toolGain = m_Lang.Name("tool", next->Id, next->Id) + ": " + ToolGain(*next);
			}
			if (s.Built) RemakeLabel(t.Index, actions, toolGain);
			if (const Hands::Recipe* rc = s.Built ? m_Content.Hand.FindRecipe(s.Def->Id) : nullptr)
			{
				if (rc->Seconds > 0.0f) actions.push_back(m_Lang.Text("[E] make (menu)"));
				else if (const Hands::Recipe* best = g.ActiveRecipe(rc->Output); best && g.Queueable(rc->Output) > 0)
				{
					const int n = g.Queueable(rc->Output);
					actions.push_back(m_Lang.Text(best->Input == "stone" ? "[E] dress {0} into {1}" : "[E] cut {0} into {1}", std::to_string(n) + " " + ResourceName(best->Input, n),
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
				{
					actions.push_back(m_Lang.Text("Saws the pile's logs alone: {0} logs a minute into {1} planks each", m_Lang.Num(g.AutoPerMinute(rc.Goal), 0), rc.PerInput));
					if (const double cost = g.AutoLevelCost(rc.Goal); cost > 0.0)
					{
						const std::string next = m_Lang.Text("big wheel level {0}: {1} logs a minute", g.AutoLevelOf(rc.Goal) + 1, m_Lang.Num(g.AutoPerMinute(rc.Goal, 1), 0));
						actions.push_back(g.Count("coin") >= cost ? m_Lang.Text("[E] {0} for {1}", next, Big(cost) + " " + ResourceName("coin", 2))
							: m_Lang.Text("{0}: {1}", next, Big(cost) + " " + ResourceName("coin", 2)));
					}
				}
			for (const std::string& a : actions) action += (action.empty() ? "" : "   ") + a;
			if (!toolGain.empty()) action += (action.empty() ? "" : "\n") + toolGain;
			return;
		}
		if (t.What == Target::Kind::Pile)
		{
			const Pile& p = m_Piles[static_cast<size_t>(t.Index)];
			if (p.Sale && !p.Stall.empty())
			{
				StallLabel(p.Stall, name, action);   // the sawmill's, the small boxes: what is carried, sold here
				return;
			}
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
			if (g.Me().CarriedLogs > 0 && p.Resource == m_Content.Hand.CutResource) action = m_Lang.Text("[E] drop the logs");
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
			if (const Meta goal = g.CurrentMeta(); goal.What != Meta::Kind::Hito || goal.Index != t.Index)
			{
				name += ": " + HitoOwed(h);
				health = HitoPaidShare(h);
			}
			if (!g.HitoOffered(t.Index)) action = h.Def->After.empty() ? m_Lang.Text("Comes later") : m_Lang.Text("First: {0}", m_Lang.Name("goal", h.Def->After, h.Def->After));
			else if (h.Def->Cost.count("coin") && h.Def->Cost.size() == 1)
			{
				// the coins, whole; or the wares it takes, worth a little more here than at the box
				const std::map<std::string, int> wares = g.HitoWares(t.Index);
				if (g.Count("coin") >= g.HitoNeeded(t.Index)) action = m_Lang.Text("[E] pay");
				else if (!wares.empty())
				{
					std::string what;
					double worth = 0.0;
					for (const auto& [res, n] : wares) { what += (what.empty() ? "" : ", ") + Big(n) + " " + ResourceName(res, n); worth += n * g.HitoWorth(t.Index, res); }
					action = m_Lang.Text("[E] deliver {0}: worth {1}", what, Big(std::min(worth, static_cast<double>(g.HitoNeeded(t.Index)))) + " " + ResourceName("coin", 2));
				}
				else action = m_Lang.Text("Not enough coins");
				if (!h.Def->Takes.empty()) action += "\n" + HitoTakes(h);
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
		if (t.What == Target::Kind::Furniture)
		{
			const std::string& id = m_Content.Hand.FurnitureList[static_cast<size_t>(t.Index)].Id;
			name = UpperFirst(FurnitureName(id));
			if (!g.HasFurniture(id)) name += " - " + m_Lang.Text("empty spot");
			action = FurnitureAction(id);
			if (id == m_Content.Hand.Garden.KitchenElement && g.HasFurniture(id))
			{
				// the hearth: what a dish of what you have would give, or what it needs
				const std::vector<std::string> crops = g.DishCrops();
				if (g.CanCook())
				{
					std::string what;
					for (const std::string& c : crops) what += (what.empty() ? "" : ", ") + ResourceName(c, 1);
					action = m_Lang.Text("[E] cook a dish of {0}: {1}", what, DishGain(crops));
				}
				else if (crops.size() >= 2) action = m_Lang.Text("Your dish is still working: eat it out first");
				else action = m_Lang.Text("Bring two different crops of the garden: a dish gives each of them +{0} % for {1} s (raw: +{2} % for {3} s)",
					PctFine(m_Content.Hand.Garden.DishPower + g.Stats().BuffPower), m_Lang.Num(g.Stats().DishSeconds, 0),
					PctFine((m_Content.Hand.Garden.Crops.empty() ? 0.0f : m_Content.Hand.Garden.Crops[0].Power) + g.Stats().BuffPower),
					m_Lang.Num(m_Content.Hand.Garden.Crops.empty() ? 0.0f : m_Content.Hand.Garden.Crops[0].Seconds, 0));
			}
			return;
		}
		if (t.What == Target::Kind::Elder || t.What == Target::Kind::ElderPart) { ElderLabel(t, name, action); return; }
		if (t.What == Target::Kind::Kiln) { KilnLabel(name, action); return; }
		if (t.What == Target::Kind::Village) { VillageLabel(t, name, action, health); return; }
		if (t.What == Target::Kind::Zip) { ZipLabel(name, action); return; }
		if (t.What == Target::Kind::Joinery) { JoineryLabel(name, action, health); return; }
		if (t.What == Target::Kind::Choice)
		{
			const StoryChoice& c = m_Story.Choice;
			name = m_Lang.Text(c.Name);
			if (LightsAtTheDoor()) action = m_Lang.Text("[E] the lights ({0} to spend)", g.Rounds.Lights);
			if (!m_Story.CanChoose(g)) action += (action.empty() ? "" : "\n") + m_Lang.Text(c.Before);
			else
				for (size_t i = 0; i < c.Options.size(); ++i)
					if (!g.Told.count(c.Options[i].Beat)) action += (action.empty() ? "" : "     ") + std::string(i == 0 ? "[E] " : "[R] ") + m_Lang.Text(c.Options[i].Label);
			return;
		}
		if (t.What == Target::Kind::Boat)
		{
			name = m_Lang.Text("The boat");
			action = m_Lang.Text(BoatWaits() ? "[E] go aboard" : "Its sail is still down. Perhaps when night falls");
			return;
		}
		if (t.What == Target::Kind::Lantern)
		{
			name = m_Lang.Text("Lantern") + "  " + std::to_string(g.LanternsLit()) + "/" + std::to_string(g.LanternsOpen());
			action = m_Lang.Text("[E] light it: +{0} % of the earnings if you sleep tonight", PctFine(m_Content.Hours.LanternShare));
			return;
		}
		if (t.What == Target::Kind::Order)
		{
			const HoursState& o = g.Hours;
			name = m_Lang.Text("The boat's order");
			if (!o.InPort)
			{
				action = InHours(g.Hour(), m_Content.Hours.OrderHours) ? m_Lang.Text("The boat is on its way back") : m_Lang.Text("The boat comes back in the morning");
				return;
			}
			name += "  -  " + std::to_string(o.Given) + "/" + std::to_string(o.Count) + " " + ResourceName(o.Resource, o.Count);
			health = static_cast<float>(o.Given) / static_cast<float>(std::max(1, o.Count));
			if (o.Done()) { action = m_Lang.Text("Everything is aboard: it sails at dusk"); return; }
			const int take = g.OrderTakes();
			const double each = g.UnitPrice(o.Resource, g.Stats());
			action = take > 0 ? m_Lang.Text("[E] load {0}: +{1} coins", std::to_string(take) + " " + ResourceName(o.Resource, take), Big(std::round(each * take)))
				: m_Lang.Text("Bring {0}", ResourceName(o.Resource));
			action += "\n" + m_Lang.Text("Whole before dusk: +{0} coins more", Big(g.OrderBonus()));
			return;
		}
		if (t.What >= Target::Kind::MineGate) { MineLabel(t, name, action, health); return; }
		if (t.What == Target::Kind::Bed)
		{
			BedLabel(t.Index, name, action, health);
			return;
		}
		if (t.What == Target::Kind::Static)
		{
			name = ElementName(m_Placed[static_cast<size_t>(t.Index)].Def->Id);
			if (m_Placed[static_cast<size_t>(t.Index)].Def->Id == m_Content.Hand.BedElement)
			{
				// the night (propuesta-casa-y-dormir.md 4.2): what sleeping pays now, how full its time is and its cap
				name = BedName();
				const HandStats s = g.Stats();
				const long long night = g.NightValue();
				if (!g.CanSleep()) action = m_Lang.Text("Comes with {0}", m_Lang.Name("goal", m_Content.Hand.BedAfter, m_Content.Hand.BedAfter));
				else if (night <= 0) action = m_Lang.Text("[E] sleep: the night is empty (earn coins and come back)");
				else action = m_Lang.Text("[E] sleep: the night leaves you +{0}", Big(static_cast<double>(night))) + "  " +
					m_Lang.Text("({0} % of the earnings, {1} of its {2} min)", PctFine(s.NightShare), g.NightFull() ? m_Lang.Text("full") : PctFine(g.NightFill()) + " %",
						m_Lang.Num(s.NightCap / 60.0f, 0));
			}
		}
	}

	// A bed of the garden as the player reads it: its crop and stage with the time left, what E does, and what you gain in numbers.
	void BedLabel(int bed, std::string& name, std::string& action, float& health) const
	{
		const Game& g = m_Game;
		const BedInstance& b = g.Beds[static_cast<size_t>(bed)];
		const Hands::GardenDef& gd = m_Content.Hand.Garden;
		const HandStats st = g.Stats();
		name = ElementName(gd.Element);
		const auto yield = [&](const Hands::Crop& c)
		{
			// "3 tomatoes (360 coins), every 90 s: 240 coins a minute; eaten +30 % walking for 120 s"
			const double coins = g.UnitPrice(c.Id, st) * c.Yield;
			return m_Lang.Text("{0} ({1} coins) every {2} s: {3} coins a minute", std::to_string(c.Yield) + " " + ResourceName(c.Id, c.Yield), Big(coins),
				m_Lang.Num(g.GrowSeconds(c), 0), Big(coins * 60.0 / g.GrowSeconds(c))) + "; " + m_Lang.Text("eaten {0}", FoodText(c.Stat, c.Power + st.BuffPower, c.Seconds));
		};
		const Hands::Crop* choice = gd.Find(b.Choice);
		if (!b.Owned)
		{
			const double cost = g.BedCost();
			name += " - " + m_Lang.Text("not yours");
			if (cost < 0.0) { action = m_Lang.Text("No beds left to take"); return; }
			const std::string price = cost <= 0.0 ? m_Lang.Text("free") : Big(cost) + " " + ResourceName("coin", 2);
			action = g.CanBuyBed(bed) ? (cost <= 0.0 ? m_Lang.Text("[E] take it and sow {0} ({1})", ResourceName(b.Choice, 2), price) : m_Lang.Text("[E] buy it: {0}", price))
				: m_Lang.Text("Cost: {0}", price);
			if (choice)
			{
				action += "\n" + yield(*choice);
				if (cost > 0.0) action += "\n" + m_Lang.Text("It pays for itself in {0} min of harvests", m_Lang.Num(static_cast<float>(cost / (g.UnitPrice(choice->Id, st) * choice->Yield * 60.0 / g.GrowSeconds(*choice))), 1));
			}
			return;
		}
		const Hands::Crop* c = gd.Find(b.Crop);
		switch (g.StateOf(bed))
		{
		case BedState::Empty:
			name += " - " + m_Lang.Text("bare");
			action = m_Lang.Text("[E] sow {0}   [R] another crop", ResourceName(b.Choice, 2));
			if (choice) action += "\n" + yield(*choice);
			break;
		case BedState::Growing:
		{
			const int stage = g.StageOf(bed);
			name += " - " + ResourceName(b.Crop, 2) + ", " + (stage == 0 ? m_Lang.Text("sprouted") : m_Lang.Text("growing"));
			health = c ? b.Grown / c->GrowSeconds : 0.0f;
			action = m_Lang.Text("Ripe in {0} s: go on with your work, it grows alone", static_cast<int>(std::ceil(g.BedLeft(bed))));
			if (c) action += "\n" + yield(*c);
			break;
		}
		case BedState::Ripe:
			name += " - " + ResourceName(b.Crop, 2) + ", " + m_Lang.Text("ripe") + " (" + std::to_string(b.Ready) + ")";
			health = 1.0f;
			action = g.CanHarvest(bed) ? m_Lang.Text("[E] harvest {0}: {1} coins at the box, or eat them (Q)", std::to_string(std::min(b.Ready, g.Room(b.Crop))) + " " + ResourceName(b.Crop, b.Ready),
				Big(g.UnitPrice(b.Crop, st) * std::min(b.Ready, g.Room(b.Crop))))
				: m_Lang.Text("Your load is full: sell or drop it first");
			break;
		}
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
	// Every digit with its thousands apart ("1.240") while it is short enough to read at a glance; then as Big.
	std::string Whole(double v) const
	{
		if (v >= 1e6) return Big(v);
		std::string n = std::to_string(std::llround(v));
		for (int i = static_cast<int>(n.size()) - 3; i > 0; i -= 3) n.insert(static_cast<size_t>(i), m_Lang.Code() == "es" ? "." : ",");
		return n;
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
		else if (st.Kind == "tool" && st.Text.empty()) line = m_Lang.Text("Make: {0}", m_Lang.Name("tool", st.Target, st.Target));
		else line = m_Lang.Text(st.Text.c_str());
		if (!counter) return line;
		int have = 0, need = 0;
		m_Game.StepCount(st, have, need);
		if (need > 0) return line + "  (" + Big(std::min(have, need)) + "/" + Big(need) + ")";
		if (st.Kind == "goal")
			for (const SiteInstance& site : m_Game.Sites)
				if (site.Target->Id == st.Target)
				{
					return line + "  (" + SiteOwed(static_cast<int>(&site - m_Game.Sites.data())) + ")";
				}
		return line;
	}

	// The next minutes, under the goal (propuesta-progresion 3, the director 2026-12-21 and 2026-12-24): what to do now with its count and what it
	// opens, then the next two. The steps and their texts are data (economy.json steps). Returns the y under it.
	float DrawSteps(ImDrawList* dl, float y, const GoalView& goal, float s)
	{
		const auto& steps = m_Content.Econ.Steps;
		if (steps.empty()) return y;
		const int n = static_cast<int>(steps.size());
		int done = m_Game.StepsDone;
		if (done >= kGuideSteps) { const Economy::Step* now = m_Game.CurrentStep(); done = now ? static_cast<int>(now - steps.data()) : n; }
		if (done >= n && m_Game.CanLeave()) return y;   // (the goal says it all)
		struct Row { std::string Text; ImU32 Colour; int Mark; };   // mark: 1 now, 2 next, 3 what it opens
		std::vector<Row> rows;
		// while there is something to choose: the works open besides the goal, how far the next house is, and where to choose
		const bool choice = m_Game.Choosing();
		if (choice)
		{
			for (const ToolOffer& o : ToolsOffered(m_Game))
				if (goal.Tool != o.What->Id) rows.push_back({ m_Lang.Text("Make: {0}", m_Lang.Name("tool", o.What->Id, o.What->Id)) + "  \xC2\xB7  " + Big(o.Coins), m_Game.Count("coin") >= o.Coins ? Holo::Green : Holo::Text, 2 });
			// (the houses first; of the works, the cheapest: all of them are in the board)
			struct Open { std::string Name; int Coins; };
			std::vector<Open> works;
			for (size_t i = 0; i < m_Content.Econ.Works.size(); ++i)
				if (const int k = static_cast<int>(i); m_Game.WorkOpen(k) && m_Content.Econ.Works[i].Kind != "tool" && !(goal.What.What == Meta::Kind::Work && goal.What.Index == k)) works.push_back({ WorkName(k), m_Game.WorkCost(k).at("coin") });
			for (size_t i = 0; i < m_Game.Sites.size(); ++i)
			{
				const SiteInstance& site = m_Game.Sites[i];
				const Goal& t = *site.Target;
				if (site.Built || (goal.What.What == Meta::Kind::Site && goal.What.Index == static_cast<int>(i) && goal.Tool.empty())) continue;
				if (t.Work && m_Game.SiteOpen(static_cast<int>(i))) works.push_back({ m_Lang.Name("goal", t.Id, t.Id), t.Amount });
				else if (m_Game.SiteOpen(static_cast<int>(i))) rows.push_back({ m_Lang.Name("goal", t.Id, t.Id) + "  \xC2\xB7  " + Big(t.Amount), m_Game.Count("coin") >= t.Amount ? Holo::Green : Holo::Text, 2 });
				else if (t.Works > 0 && (t.After.empty() || m_Game.Built(t.After))) rows.push_back({ m_Lang.Text("{0}: {1}/{2} works", m_Lang.Name("goal", t.Id, t.Id), m_Game.WorksBuilt(), t.Works), Holo::Dim, 2 });
			}
			for (size_t i = 0; i < m_Game.Hitos.size(); ++i)
				if (const HitoInstance& hito = m_Game.Hitos[i]; m_Game.HitoOffered(static_cast<int>(i)) && !hito.Paid && !(goal.What.What == Meta::Kind::Hito && goal.What.Index == static_cast<int>(i)))
					rows.push_back({ HitoName(hito) + "  \xC2\xB7  " + Big(m_Game.HitoNeeded(static_cast<int>(i))), m_Game.Count("coin") >= m_Game.HitoNeeded(static_cast<int>(i)) ? Holo::Green : Holo::Text, 2 });
			std::stable_sort(works.begin(), works.end(), [](const Open& a, const Open& b) { return a.Coins < b.Coins; });
			const size_t most = works.size() > 5 ? 4 : works.size();
			for (size_t i = 0; i < most; ++i) rows.push_back({ works[i].Name + "  \xC2\xB7  " + Big(works[i].Coins), m_Game.Count("coin") >= works[i].Coins ? Holo::Green : Holo::Text, 2 });
			if (works.size() > most) rows.push_back({ m_Lang.Text("and {0} works more", static_cast<int>(works.size() - most)), Holo::Dim, 2 });
			// (what the steps ask that is no work: the first porter, the garden)
			for (size_t i = static_cast<size_t>(kGuideSteps); i < steps.size(); ++i)
				if (const Economy::Step& st = steps[i]; st.Kind != "goal" && st.Kind != "hito" && st.Kind != "tool" && m_Game.StepOpen(st) && !m_Game.StepMet(st)) { rows.push_back({ StepText(st, false), Holo::Dim, 2 }); break; }
			rows.push_back({ m_Lang.Text("[{0}] Works: choose your goal", KeyOf("upgrades")), Holo::Amber, 3 });
		}
		for (int i = done, shown = 0; i < n && shown < 3 && !choice; ++i)
		{
			const Economy::Step& st = steps[static_cast<size_t>(i)];
			if (i > done && m_Game.StepsDone >= kGuideSteps && m_Game.StepMet(st)) continue;
			if (i > done && goal.What.What == Meta::Kind::Site && st.Kind == "goal" && m_Game.Sites[static_cast<size_t>(goal.What.Index)].Target->Id == st.Target) continue;   // (it is the goal, just above)
			if (i > done && !goal.Tool.empty() && st.Kind == "tool" && st.Target == goal.Tool) continue;
			++shown;
			// (the goal's own step says how to come by what is missing: the goal and its count are just above)
			const bool own = i == done && !goal.Ready && goal.What.What != Meta::Kind::End && (!goal.Tool.empty() ? st.Kind == "tool" && st.Target == goal.Tool : goal.What.What == Meta::Kind::Site ? st.Kind == "goal" && m_Game.Sites[static_cast<size_t>(goal.What.Index)].Target->Id == st.Target
				: st.Kind == "hito");
			rows.push_back({ own ? EarnText(goal) : StepText(st, i == done && st.Kind != "goal"), i == done ? Holo::Text : Holo::Dim, i == done ? 1 : 2 });
			if (i == done && !own && !st.Opens.empty()) rows.push_back({ m_Lang.Text("Opens: {0}", m_Lang.Text(st.Opens.c_str())), Holo::Amber, 3 });
		}
		if (done >= n && !choice) rows.push_back({ m_Lang.Text("All the steps of this version are done"), Holo::Cyan, 2 });
		const float x = 36.0f * s, wide = kGoalWide * s, line = ImGui::GetTextLineHeight(), size = ImGui::GetFontSize();
		std::vector<std::vector<std::string>> texts;
		float tall = line + 16.0f * s;
		for (const Row& r : rows) { texts.push_back(Wrapped(r.Text, wide - 20.0f * s, size)); tall += line * static_cast<float>(texts.back().size()) + 6.0f * s; }
		m_Holo.Begin(dl, LeftPane({ 22.0f * s, y }), 3);
		m_Holo.Glass(dl, { 22.0f * s, y }, { x + wide + 14.0f * s, y + tall });
		const float foot = y + tall;
		y += 8.0f * s;
		m_Holo.Label(dl, { x, y }, Holo::Amber, m_Lang.Text(choice ? "Open works" : done < n ? "Next steps" : "Steps").c_str());
		y += line + 6.0f * s;
		for (size_t i = 0; i < rows.size(); ++i)
		{
			// (the one to do now stands out of the glass)
			const Row& r = rows[i];
			m_Holo.Lift(r.Mark == 1 ? 30.0f : r.Mark == 3 ? 24.0f : 12.0f);
			const ImVec2 c(x + 6.0f * s, y + line * 0.5f);
			const float k = r.Mark == 1 ? 5.5f * s : 4.0f * s;
			const ImVec2 mark[4] = { { c.x, c.y - k }, { c.x + k, c.y }, { c.x, c.y + k }, { c.x - k, c.y } };
			if (r.Mark == 1) { dl->AddConvexPolyFilled(mark, 4, Holo::Amber); HoloUi::Glow(dl, mark, 4, Holo::Amber, 1.4f * s, true); }
			else if (r.Mark == 2) dl->AddPolyline(mark, 4, Holo::Dim, ImDrawFlags_Closed, 1.4f * s);
			for (const std::string& l : texts[i]) { m_Holo.Label(dl, { x + 20.0f * s, y }, r.Colour, l.c_str()); y += line; }
			y += 6.0f * s;
		}
		m_Holo.End();
		return foot + 10.0f * s;
	}

	// The first minutes (the director 2026-12-26: on landing nobody knew the rock was to be struck): until the first planks, one card in the
	// middle says the one thing to do now, with its key, what it is for and how much of it is done.
	static constexpr int kGuideSteps = Game::kGuideSteps;
	bool Guided() const { return m_Solo.empty() && !InMine() && m_Game.Rounds.Done == 0 && (m_Game.StepsDone < kGuideSteps || m_Time - m_GuideDoneAt < 2.0f) && m_Content.Econ.Steps.size() > static_cast<size_t>(kGuideSteps); }
	struct GuideCard { std::string Title, Why; std::vector<std::pair<std::string, std::string>> Keys; float Share = -1.0f; std::string Count; };
	GuideCard Guide(const GoalView& goal) const
	{
		GuideCard c;
		const Game& g = m_Game;
		const Economy::Step* st = g.CurrentStep();
		if (!st) return c;
		glm::vec3 at{ 0.0f };
		std::string name;
		bool placed = StepMark(at, name);
		if (!placed && st->Kind == "goal")
			for (const SiteInstance& site : g.Sites)
				if (site.Target->Id == st->Target) { at = { site.At.x, 0.0f, site.At.y }; placed = true; }
		const glm::vec3 p = m_Player.GetPosition();
		const float away = placed ? glm::length(glm::vec2(at.x - p.x, at.z - p.z)) : 0.0f;
		const bool there = away < 4.5f;
		int have = 0, need = 0;
		g.StepCount(*st, have, need);
		const std::string f = KeyOf("forward") + " " + KeyOf("left") + " " + KeyOf("back") + " " + KeyOf("right"), click = m_Lang.Text("Left click");
		const auto walk = [&](const char* title) { c.Title = m_Lang.Text(title); c.Keys = { { f, m_Lang.Text("walk") }, { KeyOf("run"), m_Lang.Text("run") } }; c.Count = std::to_string(static_cast<int>(away)) + " m"; };
		const auto act = [&](const char* title, const std::string& key, const char* what) { c.Title = m_Lang.Text(title); c.Keys = { { key, m_Lang.Text(what) } }; };
		const auto count = [&](int n, int of) { c.Share = std::clamp(static_cast<float>(n) / std::max(static_cast<float>(of), 1.0f), 0.0f, 1.0f); c.Count = std::to_string(std::min(n, of)) + "/" + std::to_string(of); };
		const auto coins = [&](int of) { c.Title = m_Lang.Text("Get {0} coins", of); c.Why = m_Lang.Text("Strike rocks and sell the stone at the box"); count(g.Count("coin"), of); };
		const int load = [&] { int n = 0; for (const auto& [res, k] : g.Me().Carried) n += k; return n; }();
		if (st->Kind == "carry")
		{
			if (there) { act("Strike the rock", click, "hold it down"); count(have, need); }
			else walk("Go to the rock");
			c.Why = m_Lang.Text("Stone is sold for coins: with them you buy tools");
		}
		else if (st->Kind == "earned")
		{
			if (load == 0) { act("Strike another rock", click, "hold it down"); count(have, need); }
			else if (there) act("Sell the stone at the box", KeyOf("use"), "sell");
			else walk("Take the stone to the box");
			if (c.Why.empty()) c.Why = m_Lang.Text("The box by the pier buys all you make");
		}
		else if (st->Kind == "perks")
		{
			int least = 1 << 30;
			for (const Perk& perk : m_Content.Hand.Perks) if (const PerkOffer o = g.Offer(perk.Id); !o.Locked) least = std::min(least, o.Cost);
			if (least < (1 << 30) && g.Count("coin") < least) coins(least);
			else { act("Buy your first upgrade", KeyOf("upgrades"), "upgrades"); c.Why = m_Lang.Text("You strike harder, walk faster or carry more"); }
		}
		else if (st->Kind == "goal")
		{
			const GoalView::Row* missing = nullptr;
			for (const GoalView::Row& r : goal.Rows) if (r.Resource == "coin" && r.Missing() > 0) missing = &r;
			if (missing) coins(static_cast<int>(missing->Need));
			else if (there) act("Build the workbench", KeyOf("use"), "build");
			else walk("Go up to the sawmill's yard");
			if (!missing) c.Why = m_Lang.Text("The workbench turns logs into planks, worth much more");
		}
		else if (st->Kind == "tool")
		{
			const Tool* tool = m_Content.Hand.FindTool(st->Target);
			const auto cost = tool ? tool->CraftCost.find("coin") : std::map<std::string, int>::const_iterator{};
			if (tool && cost != tool->CraftCost.end() && g.Count("coin") < cost->second) coins(cost->second);
			else { if (there) act("Make the axe", KeyOf("use"), "make"); else walk("Go to the workbench"); c.Why = m_Lang.Text("Fells pines four times faster"); }
		}
		else if (st->Kind == "felled")
		{
			if (there) act("Fell the pine", click, "hold it down"); else walk("Go to a pine");
			c.Why = m_Lang.Text("Its logs are your first wood");
		}
		else if (st->Kind == "crafted")
		{
			if (g.Me().CarriedLogs == 0) act("Pick up a log", KeyOf("use"), "carry");
			else if (there) act("Cut the logs", KeyOf("use"), "cut them");
			else walk("Take the logs to the workbench");
			c.Why = m_Lang.Text("The workbench turns logs into planks, worth much more");
		}
		return c;
	}
	void DrawGuide(ImDrawList* dl, float w, float h, float s, const GoalView& goal)
	{
		const int step = m_Game.StepsDone;
		if (m_GuideStep >= 0 && step > m_GuideStep) { m_GuideDoneAt = m_Time; PlaySfx("points", 0.6f); }
		m_GuideStep = step;
		const bool done = m_Time - m_GuideDoneAt < 2.0f;
		GuideCard c;
		if (done) c.Title = m_Lang.Text(step >= kGuideSteps ? "You know the trade: the island is yours" : "Well done!");
		else c = Guide(goal);
		if (c.Title.empty()) return;
		ImFont* big = m_FontBig ? m_FontBig : ImGui::GetFont();
		const float line = ImGui::GetTextLineHeight(), size = 1.0f * big->FontSize, pad = 20.0f * s, cap = line + 10.0f * s;
		const ImVec2 title = big->CalcTextSizeA(size, 1e9f, 0.0f, c.Title.c_str());
		const std::string head = m_Lang.Text("First steps") + "  " + std::to_string(std::min(step + 1, kGuideSteps)) + "/" + std::to_string(kGuideSteps);
		float keys = 0.0f;
		for (const auto& [k, what] : c.Keys) keys += ImGui::CalcTextSize(k.c_str()).x + 18.0f * s + 8.0f * s + ImGui::CalcTextSize(what.c_str()).x + 22.0f * s;
		const float wide = std::max({ title.x, keys + (c.Count.empty() ? 0.0f : ImGui::CalcTextSize(c.Count.c_str()).x + 10.0f * s), ImGui::CalcTextSize(c.Why.c_str()).x, 360.0f * s }) + 2.0f * pad;
		const float tall = done ? title.y + 24.0f * s : line + 6.0f * s + title.y + (c.Keys.empty() ? 0.0f : cap + 10.0f * s) + (c.Share >= 0.0f ? 16.0f * s : 0.0f) + (c.Why.empty() ? 0.0f : line + 8.0f * s) + 24.0f * s;
		const ImVec2 a(0.5f * (w - wide), std::max(0.80f * h - tall, 0.56f * h));
		m_Holo.Begin(dl, MiddlePane(w, a.y), 2);
		m_Holo.Glass(dl, a, { a.x + wide, a.y + tall }, done ? Holo::Green : Holo::Amber, 1.25f);
		float y = a.y + 12.0f * s;
		if (!done) { m_Holo.Label(dl, { a.x + pad, y }, Holo::Amber, head.c_str()); y += line + 6.0f * s; }
		m_Holo.Label(dl, { done ? 0.5f * (w - title.x) : a.x + pad, y }, done ? Holo::Green : Holo::Text, c.Title.c_str(), big, size);
		y += title.y + 8.0f * s;
		float x = a.x + pad;
		for (const auto& [k, what] : c.Keys)
		{
			const float kw = ImGui::CalcTextSize(k.c_str()).x + 18.0f * s;
			dl->AddRectFilled({ x, y }, { x + kw, y + cap - 4.0f * s }, Rgba(244, 238, 222), 5.0f * s);
			dl->AddText({ x + 9.0f * s, y + 3.0f * s }, Rgba(28, 34, 40), k.c_str());
			x += kw + 8.0f * s;
			m_Holo.Label(dl, { x, y + 3.0f * s }, Holo::Text, what.c_str());
			x += ImGui::CalcTextSize(what.c_str()).x + 22.0f * s;
		}
		if (!c.Count.empty()) m_Holo.Label(dl, { a.x + wide - pad - ImGui::CalcTextSize(c.Count.c_str()).x, y + 3.0f * s }, Holo::Amber, c.Count.c_str());
		if (!c.Keys.empty() || !c.Count.empty()) y += cap + 2.0f * s;
		if (c.Share >= 0.0f) { m_Holo.Bar(dl, { a.x + pad, y }, { a.x + wide - pad, y + 7.0f * s }, c.Share, Holo::Amber); y += 15.0f * s; }
		if (!c.Why.empty()) m_Holo.Label(dl, { a.x + pad, y }, Holo::Dim, c.Why.c_str());
		m_Holo.End();
	}

	// Where the current step's element is (economy.json steps at): the nearest one standing of a node, the sell box, or a built site.
	bool StepMark(glm::vec3& at, std::string& name) const
	{
		const Economy::Step* st = m_Game.Choosing() ? nullptr : m_Game.CurrentStep();   // (while there is something to choose, the mark is the goal's)
		if ((!st || st->At.empty()) && m_Game.MineOpen() && m_Game.Mine.Mined == 0 && m_Game.Pinned.empty() && MineMouth(at)) { at.y += 2.4f; name = m_Lang.Text("The mine"); return true; }   // open and never picked in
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
		if (best > 1e8f && st->At == m_Content.Hand.Garden.Element)
			for (size_t i = 0; i < m_Game.Beds.size(); ++i)
				if (m_Game.BedUsable(static_cast<int>(i)) && glm::length(m_Game.Beds[i].At - me) < best)
				{
					best = glm::length(m_Game.Beds[i].At - me);
					at = BedBase(static_cast<int>(i)) + glm::vec3(0.0f, 1.4f, 0.0f);
				}
		if (best > 1e8f) return false;
		name = ElementName(st->At);
		return true;
	}
	// ---- the works that are no goal of their own (Economy::Works): their name, where they stand and how they are had
	std::string WorkName(int work) const
	{
		const Economy::Linked& w = m_Content.Econ.Works[static_cast<size_t>(work)];
		const char* section = w.Kind == "tool" ? "tool" : w.Kind == "bots" ? "bot" : w.Kind == "post" ? "post" : w.Kind == "stall" ? "element" : w.Kind == "claywork" ? "clayWork" : w.Kind == "mine" ? "mineWork" : "goal";
		return m_Lang.Name(section, std::string(section) == "goal" ? w.Id : w.Target, w.Id);
	}
	// false: it is bought in the panel, nowhere in the island
	bool WorkPlace(int work, glm::vec3& at) const
	{
		const Economy::Linked& w = m_Content.Econ.Works[static_cast<size_t>(work)];
		if (w.Kind == "mine" || w.Target == m_Content.Mine.Box.Element) { if (!MineMouth(at)) return false; at.y += 2.4f; return true; }
		glm::vec2 p;
		if (w.Kind == "kiln" || w.Kind == "claywork") p = m_Content.Clay.KilnAt;
		else if (w.Kind == "zip") p = m_Content.Rides.Posts.front().At;
		else if (w.Kind == "stall")
		{
			const auto it = std::find_if(m_Piles.begin(), m_Piles.end(), [&](const Pile& o) { return o.Def && o.Def->Id == w.Target; });
			if (it == m_Piles.end()) return false;
			p = { it->Position.x, it->Position.z };
		}
		else return false;
		at = { p.x, GroundAt(p) + 3.0f, p.y };
		return true;
	}
	std::string WorkHow(int work) const
	{
		const Economy::Linked& w = m_Content.Econ.Works[static_cast<size_t>(work)];
		if (w.Kind == "claywork") return m_Lang.Text("Press {0} at the kiln", "R");
		if (w.Kind == "mine") return m_Lang.Text("Buy it: {0}, Mine", KeyOf("upgrades"));
		if (w.Kind == "bots" || w.Kind == "post" || w.Kind == "wheel") return m_Lang.Text("Buy it: {0}, Automation", KeyOf("upgrades"));
		return m_Lang.Text("Press {0} at its place", KeyOf("use"));
	}
	// "Also takes planks, dressed stone: 10 % more than at the box"
	std::string HitoTakes(const HitoInstance& h) const
	{
		std::string what;
		for (const std::string& r : h.Def->Takes) what += (what.empty() ? "" : ", ") + ResourceName(r, 2);
		return m_Lang.Text("Also takes {0}: {1} % more than at the box", what, static_cast<int>(std::lround((h.Def->Pays - 1.0f) * 100.0f)));
	}
	// Why a site cannot be paid yet ("" it can): the works still to build, whichever, or what comes before.
	std::string SiteWaits(int site) const
	{
		const Game& g = m_Game;
		const Goal& t = *g.Sites[static_cast<size_t>(site)].Target;
		if (g.Sites[static_cast<size_t>(site)].Built || g.SiteOpen(site)) return "";
		if (!t.Hito.empty() && !g.HitoOpen(t.Hito)) return m_Lang.Text("Site: after {0}", m_Lang.Name("hito", t.Hito, t.Hito));
		if (!t.After.empty() && !g.Built(t.After)) return m_Lang.Text("Site: after {0}", m_Lang.Name("goal", t.After, t.After));
		return m_Lang.Text("Works built: {0}/{1}. Any will do", g.WorksBuilt(), t.Works);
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

	// The foods working (hands.json garden): an icon each, in its crop's colour (a dish: gold), with a ring of its time left and the countdown,
	// and what it gives; under the resources. Returns the y under it.
	float DrawFoods(ImDrawList* dl, float y, float s)
	{
		const Game& g = m_Game;
		if (g.Me().Buffs.empty()) return y;
		const float r = 11.0f * s, line = std::max(2.0f * r + 6.0f * s, ImGui::GetTextLineHeight() + 8.0f * s);
		std::vector<std::pair<std::string, const BuffState*>> rows;
		for (const char* stat : { "walk", "load", "damage" })
			if (const auto it = g.Me().Buffs.find(stat); it != g.Me().Buffs.end()) rows.push_back({ stat, &it->second });
		float width = 0.0f;
		std::vector<std::string> texts;
		for (const auto& [stat, b] : rows)
		{
			const int left = static_cast<int>(std::ceil(b->Left));
			const std::string clock = std::to_string(left / 60) + ":" + (left % 60 < 10 ? "0" : "") + std::to_string(left % 60);
			const std::string what = stat == "walk" ? m_Lang.Text("walking") : stat == "load" ? m_Lang.Text("load") : m_Lang.Text("of damage");
			texts.push_back(m_Lang.Text("+{0} % {1}", PctFine(b->Power), what) + "   " + clock);
			width = std::max(width, ImGui::CalcTextSize(texts.back().c_str()).x);
		}
		m_Holo.Begin(dl, LeftPane({ 22.0f * s, y }), 2);
		m_Holo.Glass(dl, { 22.0f * s, y - 6.0f * s }, { 22.0f * s + 2.0f * r + 38.0f * s + width, y + line * static_cast<float>(rows.size()) + 2.0f * s });
		for (size_t i = 0; i < rows.size(); ++i)
		{
			const auto& [stat, b] = rows[i];
			const ImVec2 c(33.0f * s + r, y + r + 2.0f * s);
			const Hands::Crop* crop = nullptr;
			for (const Hands::Crop& cr : m_Content.Hand.Garden.Crops) if (cr.Stat == stat) crop = &cr;
			const bool dish = b->From == "dish", water = b->From == "water";
			const ImU32 colour = water ? Rgba(70, 150, 190) : dish ? Holo::Amber : crop && crop->Id == "veg_tomato" ? Rgba(181, 64, 43) : crop && crop->Id == "veg_potato" ? Rgba(169, 113, 75) : Rgba(157, 176, 78);
			// the full time of the food it came from: a dish's, or its crop's
			const float full = water ? m_Content.Village.DrinkSeconds : dish ? std::max(g.Stats().DishSeconds, 1.0f) : crop ? crop->Seconds : 120.0f;
			const float share = std::clamp(b->Left / full, 0.0f, 1.0f);
			const bool ending = b->Left < 10.0f;
			dl->AddCircleFilled(c, r, colour, 20);
			if (stat == "walk") dl->AddTriangleFilled({ c.x - 0.45f * r, c.y - 0.5f * r }, { c.x + 0.55f * r, c.y }, { c.x - 0.45f * r, c.y + 0.5f * r }, Rgba(255, 250, 235));
			else if (stat == "load") dl->AddRectFilled({ c.x - 0.5f * r, c.y - 0.35f * r }, { c.x + 0.5f * r, c.y + 0.45f * r }, Rgba(255, 250, 235), 2.0f * s);
			else dl->AddQuadFilled({ c.x, c.y - 0.6f * r }, { c.x + 0.45f * r, c.y }, { c.x, c.y + 0.6f * r }, { c.x - 0.45f * r, c.y }, Rgba(255, 250, 235));
			dl->PathArcTo(c, r + 2.5f * s, -kPi * 0.5f, -kPi * 0.5f + 2.0f * kPi * share, 24);
			dl->PathStroke(ending ? Rgba(255, 150, 110, static_cast<int>(150.0f + 100.0f * std::sin(m_Time * 8.0f))) : Rgba(255, 255, 255, 210), 0, 2.5f * s);
			dl->AddText({ c.x + r + 12.0f * s, y + r + 2.0f * s - ImGui::GetTextLineHeight() * 0.5f }, ending ? Rgba(255, 170, 130) : Holo::Text, texts[i].c_str());
			y += line;
		}
		m_Holo.End();
		return y + 14.0f * s;
	}

	// The panes at the sides turn toward the eye, as if they stood round it.
	HoloPlane LeftPane(ImVec2 at) const { HoloPlane p; p.Pivot = { at.x, at.y }; p.Yaw = 0.30f; return p; }
	HoloPlane RightPane(ImVec2 at) const { HoloPlane p; p.Pivot = { at.x, at.y }; p.Yaw = -0.30f; return p; }
	// A pane in the middle that a hand (the mouse) tips a little.
	HoloPlane HandPane(float w, float h) const
	{
		HoloPlane p;
		p.Pivot = { 0.5f * w, 0.5f * h };
		p.Yaw = -0.11f * m_Tip.x;
		p.Pitch = 0.08f * m_Tip.y;
		return p;
	}

	HoloPlane MiddlePane(float w, float y) const { HoloPlane p; p.Pivot = { 0.5f * w, y }; p.Pitch = -0.3f; p.Near = 30.0f * m_UiScale; return p; }

	// The capture states of the HUD: a minute of sales behind them; and, for the notice, the sale that brings an upgrade within reach.
	void SeedHud(const std::string& state)
	{
		if (state.rfind("hud", 0) != 0) return;
		for (int k = 0; k < 30; ++k)
		{
			m_Game.Clock += 2.0f;
			if (k > 2) (k % 3 ? m_Game.SoldAlone : m_Game.SoldByYou) += k % 5 == 0 ? 6 : 3;
			m_Pace.Update(m_Game);
		}
		if (state == "hud_notice") { m_Game.Stock["coin"] += 60; m_Game.SoldByYou += 60; }
		if (state == "hud_tool") { m_Game.Me().ToolId = "axe"; m_SlotChanged = m_Time + 1.0f; }   // (just taken, a moment into the capture)
		if (state == "hud_notice" || m_FixedCamera) return;
		// (it has walked from the dock to the yard)
		for (float y = -4.0f; y < 34.0f; y += 3.0f) m_Seen.Visit(PlanToWorld({ 2.0f, y }));
	}

	// F: the lens; pressed again at once its names stay, until it is pressed once more.
	void PressFocus()
	{
		if (m_FocusPinned) { m_FocusPinned = false; m_FocusAt = -100.0f; PlaySfx("ui", 0.3f); }
		else if (m_Time - m_FocusAt < 2.0f) { m_FocusPinned = true; PlaySfx("ui", 0.5f); }
		else LookRound();
	}

	// What the HUD follows of the game (HudData.h): the coins a minute, the upgrades that have become payable, the ground walked by.
	void UpdateHudData(float dt)
	{
		m_Pace.Update(m_Game);
		// the first night says what one is for
		if (const float hour = HourNow(); hour >= 20.0f && m_Solo.empty() && !m_FixedCamera && m_Game.CanSleep() && !m_Game.Told.count("first_dusk"))
		{
			m_Game.Tell("first_dusk");
			m_StoryLine = m_Lang.Text("Night falls. Sleep in the bed of the house: you are paid for the day and a new one begins");
			m_StoryAge = 0.0f;
		}
		if ((m_HudTick -= dt) > 0.0f) return;
		m_HudTick = 0.25f;
		const glm::vec3 p = m_Player.GetPosition();
		if (!InMine() && m_Seen.Visit({ p.x, p.z })) m_MapArt.Reveal(m_Seen);
		const std::vector<std::string> fresh = m_Offers.Update(m_Game);
		if (m_Panel) { m_NoticeNext.clear(); return; }   // (it is seen there)
		m_NoticeNext.insert(m_NoticeNext.end(), fresh.begin(), fresh.end());
		if (m_Time - m_NoticeAt < kNoticeLife + 10.0f) return;   // one, and some peace after it
		m_NoticeNext.erase(std::remove_if(m_NoticeNext.begin(), m_NoticeNext.end(), [&](const std::string& id) { return !m_Game.Offer(id).Affordable; }), m_NoticeNext.end());
		if (m_NoticeNext.empty()) return;
		std::sort(m_NoticeNext.begin(), m_NoticeNext.end(), [&](const std::string& a, const std::string& b) { const int x = m_Game.Offer(a).Cost, y = m_Game.Offer(b).Cost; return x != y ? x < y : a < b; });
		ShowNotice(m_NoticeNext.front());
		m_NoticeNext.clear();
	}
	void ShowNotice(const std::string& perk)
	{
		m_Notice = perk;
		m_NoticeAt = m_Time;
		PlaySfx("ui", 0.45f);
	}

	void LookRound()   // F (DrawFocus)
	{
		m_FocusAt = m_Time;
		m_FocusFrom = m_Player.GetPosition();
		PlaySfx("ui", 0.4f);
	}

	void HoloFrame(float w, float h)
	{
		const GB::Camera cam = BuildCamera();
		const glm::mat4 vp = glm::perspective(glm::radians(m_FovY), w / std::max(h, 1.0f), cam.NearPlane, cam.FarPlane) * glm::lookAt(cam.Position, cam.Target, glm::vec3(0, 1, 0));
		const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.1f);
		if (m_Paused || m_Panel || m_CraftSite >= 0) m_HoloTime += dt;   // (the panes unfold and shine in a pause too)
		else m_HoloTime += std::clamp(m_Time - m_HoloSeen, 0.0f, 0.1f);
		m_HoloSeen = m_Time;
		m_Holo.Frame(w, h, m_FovY, m_UiScale, m_HoloTime, vp, cam.Position, m_Yaw, m_Pitch, m_FixedCamera || m_Title || !m_Settings.HudLag ? 0.0f : m_ShakeSetting);
		m_Holo.Style(m_Settings.Hud == "hologram" ? HoloUi::Look::Hologram : m_Settings.Hud == "flat" ? HoloUi::Look::Flat : HoloUi::Look::Mixed, !m_Settings.HudLag);
		const ImVec2 mouse = ImGui::GetIO().MousePos;
		const glm::vec2 want = ImGui::IsMousePosValid(&mouse) ? glm::clamp(glm::vec2(mouse.x / w, mouse.y / h) * 2.0f - 1.0f, glm::vec2(-1.0f), glm::vec2(1.0f)) : glm::vec2(-0.55f, 0.3f);
		m_Tip += (want - m_Tip) * (1.0f - std::exp(-5.0f * dt));
	}

	// A pane that stands in the island over `at` (on the screen at p) and faces the way it does (radians, as the camera's yaw): seen from the
	// side it is seen turned, up to where it could still be read.
	HoloPlane FacingPane(const glm::vec3& at, ImVec2 p, float facing) const
	{
		HoloPlane pane;   // (turned only in the hologram look: a price or what a key does is read flat, the director 2026-12-26)
		pane.Pivot = { p.x, p.y };
		const glm::vec3 to = at - EyePosition();
		const float seen = std::atan2(-to.x, -to.z);
		pane.Yaw = 0.62f * std::sin(seen - facing);
		pane.Pitch = std::clamp(0.7f * std::atan2(to.y, std::max(glm::length(glm::vec2(to.x, to.z)), 0.5f)), -0.5f, 0.5f);
		return pane;
	}

	// The goal in the island: a stone of light that turns over its place, a beam down to a ring on the ground, its name and how far it is.
	// (named: the goal's cost is not there to say it)
	void DrawGoalMark(ImDrawList* dl, glm::vec3 at, const std::string& name, bool named)
	{
		const float s = m_UiScale, distance = glm::length(at - EyePosition()), k = std::clamp((distance - 4.0f) / 3.0f, 0.0f, 1.0f);
		if (k <= 0.0f) return;
		const ImU32 light = Holo::Fade(Holo::Amber, k);
		const float size = std::clamp(0.016f * distance, 0.22f, 2.2f), ground = GroundAt({ at.x, at.z });
		at.y += 0.12f * size * std::sin(2.0f * m_Time);
		const glm::vec3 foot(at.x, ground + 0.06f, at.z);
		m_Holo.Column(dl, foot, at.y - ground - size, 0.9f * size, Holo::Fade(light, 0.8f));
		m_Holo.Ring(dl, foot, 1.5f * size + 0.5f, Holo::Fade(light, 0.8f), 1.6f * s, 0);
		m_Holo.Ring(dl, foot, 2.1f * size + 0.7f, Holo::Fade(light, 0.6f), 2.4f * s, 6, 0.6f * m_Time);
		const float wave = std::fmod(0.5f * m_Time, 1.0f);
		m_Holo.Ring(dl, foot, (1.5f + 3.0f * wave) * size + 0.5f, Holo::Fade(light, 0.5f * (1.0f - wave)), 1.2f * s);
		m_Holo.Diamond(dl, at, size, 1.4f * m_Time, light);
		ImVec2 p;
		if (!named || !m_Holo.World(at + glm::vec3(0.0f, 1.5f * size, 0.0f), p)) return;
		const std::string far = std::to_string(static_cast<int>(distance)) + " m";
		const ImVec2 sz = ImGui::CalcTextSize(name.c_str()), fs = ImGui::CalcTextSize(far.c_str());
		if (p.x < -sz.x || p.x > ImGui::GetIO().DisplaySize.x + sz.x || p.y < 0.0f || p.y > ImGui::GetIO().DisplaySize.y) return;
		m_Holo.Label(dl, { p.x - 0.5f * sz.x, p.y - sz.y - fs.y - 2.0f * s }, Holo::Fade(Holo::Text, k), name.c_str());
		m_Holo.Label(dl, { p.x - 0.5f * fs.x, p.y - fs.y }, light, far.c_str());
	}

	// What is aimed at: marks round it in the island, and beside it, at the end of a line of light, a pane with its name, its health and what can
	// be done. The pane stands in the island: it faces where the player was when it was first looked at.
	void DrawTarget(ImDrawList* dl, float w, float h)
	{
		const float s = m_UiScale;
		std::string name, action;
		float health = -1.0f;
		TargetLabel(name, action, health);
		const int seen = static_cast<int>(m_Target.What) * 100000 + m_Target.Index;
		if (seen != m_TargetSeen) { m_TargetSeen = seen; m_TargetAt = m_HoloTime; m_TargetFacing = m_Yaw; }
		const float in = std::clamp((m_HoloTime - m_TargetAt) / 0.22f, 0.0f, 1.0f), ease = in * in * (3.0f - 2.0f * in);
		const bool usable = !action.empty();
		const ImU32 light = usable ? Holo::Cyan : Rgba(150, 200, 212);
		const float radius = std::clamp(m_Target.Radius, 0.3f, 1.4f) * (1.35f - 0.25f * ease);
		m_Holo.Brackets(dl, m_Target.Centre, radius, Holo::Fade(light, 0.9f * ease), 1.8f * s);
		const ImVec2 c(0.5f * w, 0.5f * h);
		if (usable)
		{
			const float r = 9.0f * s, turn = 0.4f * m_Time;
			for (int i = 0; i < 3; ++i) { dl->PathArcTo(c, r, turn + 2.094f * static_cast<float>(i), turn + 2.094f * static_cast<float>(i) + 1.25f, 10); dl->PathStroke(light, 0, 1.8f * s); }
		}
		ImVec2 from, p;
		const glm::vec3 right(std::cos(m_Yaw), 0.0f, -std::sin(m_Yaw));
		if (!m_Holo.World(m_Target.Centre + 0.72f * radius * right + glm::vec3(0.0f, 0.72f * radius, 0.0f), from)) return;
		// (what is long goes on under itself: it never covers the crosshair)
		if (usable)
		{
			std::string folded;
			for (const std::string& l : Wrapped(action, std::min(c.x - 84.0f * s - 62.0f * s, 460.0f * s), ImGui::GetFontSize())) folded += (folded.empty() ? "" : "\n") + l;
			action = folded;
		}
		const ImVec2 sn = ImGui::CalcTextSize(name.c_str()), sa = usable ? ImGui::CalcTextSize(action.c_str()) : ImVec2(0.0f, 0.0f);
		const float width = std::max({ sn.x, sa.x, 110.0f * s }) + 40.0f * s, tall = sn.y + 16.0f * s + (health >= 0.0f ? 12.0f * s : 0.0f) + (usable ? sa.y + 8.0f * s : 0.0f);
		// beside it, but never over the crosshair nor out of the screen
		p.x = std::clamp(from.x + 46.0f * s, c.x + 84.0f * s, std::max(w - 0.86f * width - 20.0f * s, c.x + 84.0f * s));
		p.y = std::clamp(from.y - 40.0f * s, 0.26f * h, 0.62f * h);
		// where what is kept comes down that far (the mine's list), it stands on the other side, under the goal's column
		ImVec2 other;
		const bool left = p.x + width > m_KeptLeft && p.y < m_KeptFoot + 14.0f * s && m_ColumnFoot + 14.0f * s + tall < 0.74f * h && m_Holo.World(m_Target.Centre - 0.72f * radius * right + glm::vec3(0.0f, 0.72f * radius, 0.0f), other);
		if (left)
		{
			from = other;
			p.x = std::max(std::min(from.x - 46.0f * s, c.x - 84.0f * s) - width, 20.0f * s);
			p.y = std::max(p.y, m_ColumnFoot + 14.0f * s);
		}
		const ImVec2 lead[3] = { { std::clamp(from.x, 0.0f, w), std::clamp(from.y, 0.0f, h) }, { left ? p.x + width + 22.0f * s : p.x - 22.0f * s, p.y + 0.5f * tall }, { left ? p.x + width : p.x, p.y + 0.5f * tall } };
		HoloUi::Glow(dl, lead, 3, Holo::Fade(light, 0.85f * ease), 1.3f * s, false);
		dl->AddCircleFilled(lead[0], 3.0f * s, Holo::Fade(light, ease), 10);
		HoloPlane pane = FacingPane(m_Target.Centre, { left ? p.x + width : p.x, p.y + 0.5f * tall }, m_TargetFacing);
		pane.Yaw += left ? -0.26f : 0.26f;
		pane.Near = 34.0f * s * ease;
		m_Holo.Begin(dl, pane, 0);
		const ImVec2 b(p.x + width * (0.35f + 0.65f * ease), p.y + tall);
		m_Holo.Glass(dl, p, b, light, ease);
		dl->PushClipRect(p, b, true);
		float y = p.y + 8.0f * s;
		m_Holo.Label(dl, { p.x + 14.0f * s, y }, Holo::Fade(Holo::Text, ease), name.c_str());
		y += sn.y + 5.0f * s;
		if (health >= 0.0f)
		{
			m_Holo.Bar(dl, { p.x + 14.0f * s, y + 1.0f * s }, { p.x + width - 14.0f * s, y + 6.0f * s }, health, Holo::Amber);
			y += 12.0f * s;
		}
		m_Holo.Lift(left ? 12.0f : 28.0f);
		if (usable) m_Holo.Label(dl, { p.x + 14.0f * s, y + 3.0f * s }, Holo::Fade(Holo::Cyan, ease), action.c_str());
		dl->PopClipRect();
		m_Holo.End();
	}

	// F: the lens looks round. A wave of light runs over the ground and what it passes says its name for a while: what can be cut, struck,
	// sold at, paid or picked, the nearest of each first.
	void DrawFocus(ImDrawList* dl)
	{
		constexpr float kLife = 9.0f, kSpeed = 22.0f, kReach = 46.0f;
		const float age = m_Time - m_FocusAt, s = m_UiScale;
		if (age < 0.0f || (age > kLife && !m_FocusPinned)) return;
		const glm::vec3 from = m_FocusPinned && kSpeed * age > kReach ? m_Player.GetPosition() : m_FocusFrom;   // (pinned, it goes with one)
		if (const float r = kSpeed * age; r < kReach)
		{
			constexpr int kSides = 72;
			const float fade = 1.0f - r / kReach;
			for (int ring = 0; ring < 3; ++ring)
			{
				const float rr = r - 0.9f * static_cast<float>(ring);
				if (rr <= 0.3f) continue;
				glm::vec3 last(0.0f);
				for (int i = 0; i <= kSides; ++i)
				{
					const float t = 2.0f * kPi * static_cast<float>(i) / kSides;
					const glm::vec2 xz = glm::vec2(m_FocusFrom.x, m_FocusFrom.z) + rr * glm::vec2(std::cos(t), std::sin(t));
					const glm::vec3 at(xz.x, std::max(GroundAt(xz), 0.0f) + 0.08f, xz.y);
					if (i > 0) m_Holo.Line(dl, last, at, Holo::Fade(Holo::Cyan, fade * (ring == 0 ? 0.9f : 0.35f)), (ring == 0 ? 2.2f : 1.2f) * s);
					last = at;
				}
			}
		}
		struct Tag { glm::vec3 At; std::string Name; ImU32 Colour; float Far; };
		std::vector<Tag> tags;
		const auto add = [&](const glm::vec3& at, const std::string& what, ImU32 colour) { if (const float d = glm::length(at - from); d < kReach && !what.empty()) tags.push_back({ at, what, colour, d }); };
		for (const NodeInstance& n : m_Game.Nodes)
			if (n.State == NodeState::Standing && m_Game.ZoneOpen(n.Zone))
				if (const Element* e = m_Content.FindElement(n.Element)) add(NodeBase(n) + glm::vec3(0.0f, std::min(e->Height * n.Scale, 2.4f) + 0.3f, 0.0f), ElementName(n.Element), Holo::Cyan);
		for (const Pile& p : m_Piles) if (p.Def) add(p.Position + glm::vec3(0.0f, p.Def->Height + 0.5f, 0.0f), p.Sale ? ElementName(p.Def->Id) : UpperFirst(ResourceName(p.Resource, 2)), p.Sale ? Holo::Amber : Holo::Cyan);
		const Meta goal = m_Game.CurrentMeta();   // (its own mark says it)
		for (size_t i = 0; i < m_Game.Sites.size(); ++i)
			if (const SiteInstance& site = m_Game.Sites[i]; !(goal.What == Meta::Kind::Site && goal.Index == static_cast<int>(i)) && m_Game.SiteShown(static_cast<int>(i)) && (site.Built || !site.Target->Placed))
				add({ site.At.x, GroundAt(site.At) + std::min(site.Def->Height, 4.0f) + 0.5f, site.At.y }, m_Lang.Name("goal", site.Target->Id, site.Target->Id), site.Built ? Holo::Cyan : Holo::Amber);
		for (const auto& [hito, at] : m_Pillars) if (hito >= 0) add(at + glm::vec3(0.0f, 2.4f, 0.0f), HitoName(m_Game.Hitos[static_cast<size_t>(hito)]), Holo::Amber);
		std::sort(tags.begin(), tags.end(), [](const Tag& a, const Tag& b) { return a.Far < b.Far; });
		std::map<std::string, int> said;
		int shown = 0;
		std::vector<ImVec4> taken;
		for (const Tag& t : tags)
		{
			const float since = age - t.Far / kSpeed;
			if (++said[t.Name] > 2 || since < 0.0f) continue;
			ImVec2 p;
			if (!m_Holo.World(t.At, p) || shown >= 16) continue;
			const std::string label = t.Name + "  " + std::to_string(static_cast<int>(glm::length(t.At - EyePosition()))) + " m";
			const ImVec2 sz = ImGui::CalcTextSize(label.c_str());
			const float k = std::clamp(m_FocusPinned ? since / 0.25f : std::min(since / 0.25f, (kLife - age) / 1.2f), 0.0f, 1.0f), rise = 30.0f * s;
			float y = p.y - rise - sz.y;
			for (const ImVec4& b : taken) if (p.x < b.z && p.x + sz.x + 26.0f * s > b.x && y < b.w && y + sz.y > b.y) y = b.y - sz.y - 6.0f * s;   // (one over another)
			if (p.x > m_PurseLeft - sz.x - 26.0f * s && y < 270.0f * s) continue;   // (under the purse's panes)
			if (p.x < (kGoalWide + 50.0f) * s && y < m_ColumnFoot) continue;        // (under the goal's)
			taken.push_back({ p.x, y - 4.0f * s, p.x + sz.x + 26.0f * s, y + sz.y + 4.0f * s });
			++shown;
			const ImVec2 stem[2] = { p, { p.x, y + sz.y } };
			HoloUi::Glow(dl, stem, 2, Holo::Fade(t.Colour, 0.8f * k), 1.2f * s, false);
			m_Holo.Diamond(dl, t.At, 0.16f, 1.3f * m_Time + t.Far, Holo::Fade(t.Colour, k));
			m_Holo.Begin(dl, FacingPane(t.At, { p.x, y + sz.y }, std::atan2(from.x - t.At.x, from.z - t.At.z)), 0, false);
			dl->AddRectFilledMultiColor({ p.x, y - 3.0f * s }, { p.x + sz.x + 26.0f * s, y + sz.y + 3.0f * s }, Holo::Fade(Rgba(6, 30, 44, 200), k), Rgba(6, 30, 44, 0), Rgba(6, 30, 44, 0), Holo::Fade(Rgba(6, 30, 44, 200), k));
			m_Holo.Lift(8.0f);
			m_Holo.Label(dl, { p.x + 8.0f * s, y }, Holo::Fade(t.Colour == Holo::Amber ? Holo::Amber : Holo::Text, k), label.c_str());
			m_Holo.End();
		}
	}

	// A line of keys at the foot of the screen: in the pause, and driving the wagon (the director 2026-12-24: not while one plays).
	void DrawKeys(ImDrawList* dl, float w, float h, const std::string& keys)
	{
		const float small = 0.84f * ImGui::GetFontSize();
		HoloPlane pane;
		pane.Pivot = { 0.5f * w, h - 8.0f * m_UiScale };
		m_Holo.Begin(dl, pane, 6);
		m_Holo.Label(dl, { 0.5f * (w - 0.84f * ImGui::CalcTextSize(keys.c_str()).x), h - small - 8.0f * m_UiScale }, Holo::Text, keys.c_str(), nullptr, small);
		m_Holo.End();
	}

	// The pause's lines: Paused, its keys, and a setting a line.

	// A text cut in the lines that fit in `width`.
	static std::vector<std::string> Wrapped(const std::string& text, float width, float size)
	{
		std::vector<std::string> out;
		ImFont* font = ImGui::GetFont();
		const char *at = text.c_str(), *end = at + text.size();
		while (at < end)
		{
			const char* stop = std::find(at, font->CalcWordWrapPositionA(size / font->FontSize, at, end, width), '\n');
			if (stop == at && *at != '\n') ++stop;
			out.emplace_back(at, stop);
			at = stop;
			while (at < end && (*at == ' ' || *at == '\n')) ++at;
		}
		return out;
	}

	// "63/90 planks": the count says what is missing (the user 2026-12-25: no figure twice)
	std::string GoalRowText(const GoalView::Row& r) const
	{
		return Whole(r.Have) + "/" + Whole(r.Need) + " " + ResourceName(r.Resource, r.Need) + (r.There >= r.Need ? "  \xC2\xB7  " + m_Lang.Text("delivered") : "");
	}
	std::string GoalName(const GoalView& goal) const
	{
		if (!goal.Tool.empty()) return m_Lang.Text("Make: {0}", m_Lang.Name("tool", goal.Tool, goal.Tool));
		if (goal.What.What == Meta::Kind::Hito) return HitoName(m_Game.Hitos[static_cast<size_t>(goal.What.Index)]);
		if (goal.What.What == Meta::Kind::Site) { const std::string& id = m_Game.Sites[static_cast<size_t>(goal.What.Index)].Target->Id; return m_Lang.Name("goal", id, id); }
		if (goal.What.What == Meta::Kind::Work) return WorkName(goal.What.Index);
		if (m_HasLook && m_Arrival.LeaveSeconds > 0.0f && m_Game.CanLeave())
			return m_Lang.Text(m_Game.Told.count("peace") ? "There is nothing left to do. The island is fine as it is" : !m_Game.Told.count("lit") ? "Everything stands again but the lighthouse: go up to its door"
				: BoatWaits() ? "There is a boat at the dock, with a light" : "The lighthouse burns. When night falls, look at the dock");
		return m_Lang.Text("The sawmill, hito 1, the log flume and the house's five phases are complete: this version ends here");
	}
	std::string MinutesText(double minutes) const
	{
		if (minutes < 1.0) return m_Lang.Text("less than a minute");
		if (minutes < 90.0) return m_Lang.Text("{0} min", static_cast<int>(std::ceil(minutes)));
		return m_Lang.Text("{0} h", Rate(minutes / 60.0));
	}
	// How what is missing comes in: the coins, by what one can already sell; a material, by its name.
	std::string EarnText(const GoalView& goal) const
	{
		for (const GoalView::Row& r : goal.Rows)
		{
			if (r.Missing() <= 0) continue;
			if (r.Resource != "coin") return m_Lang.Text("Deliver {0}", ResourceName(r.Resource));
			return m_Game.Owns("axe") ? m_Lang.Text("Get the coins: fell, saw and sell") : m_Lang.Text("Get the coins: sell stone at the box");
		}
		return m_Lang.Text("Follow the marker");
	}

	// The goal, top left, always there: its name, how much of it one has, and a line for each thing it takes with what is missing; the time it
	// is away at the present pace (or how to pay it), and what it gives. Returns the y under it.
	float DrawGoalPane(ImDrawList* dl, const GoalView& goal, float s)
	{
		const Game& g = m_Game;
		const bool end = goal.What.What == Meta::Kind::End, over = GoalAimed(goal);   // (looked at, its count floats over it: DrawGoalCost)
		const float x = 36.0f * s, y0 = 18.0f * s, wide = kGoalWide * s, line = ImGui::GetTextLineHeight(), size = ImGui::GetFontSize(), small = 0.9f * size;
		const float side = 34.0f * s, title = 1.12f * size;
		std::string how, gain;
		if (goal.Work >= 0.0f) how = m_Lang.Text("the work, {0} s left", static_cast<int>(std::ceil(goal.Work)));
		else if (goal.Ready)
			how = !goal.Tool.empty() ? m_Lang.Text("Ready: make it at the {0}", LowerFirst(ElementName(g.Sites[static_cast<size_t>(goal.What.Index)].Def->Id))) : goal.What.What == Meta::Kind::Hito ? m_Lang.Text("Ready: press {0} at the pillar", KeyOf("use")) : goal.What.What == Meta::Kind::Work ? WorkHow(goal.What.Index) : g.Sites[static_cast<size_t>(goal.What.Index)].Target->Placed ? m_Lang.Text("[B] buy and place it") : m_Lang.Text("Ready: press {0} to deliver", KeyOf("use"));
		else
			for (const GoalView::Row& r : goal.Rows)
				if (const long long pace = m_Pace.CoinsPerMinute(); r.Resource == "coin" && r.Missing() > 0 && pace > 0)
					how = m_Lang.Text("Estimated time: {0}", MinutesText(static_cast<double>(r.Missing()) / static_cast<double>(pace)));
		if (const Tool* tool = goal.Tool.empty() ? nullptr : m_Content.Hand.FindTool(goal.Tool))
		{
			for (const Economy::Step& st : m_Content.Econ.Steps) if (st.Kind == "tool" && st.Target == goal.Tool && !st.Opens.empty()) gain = m_Lang.Text(st.Opens.c_str());
			if (gain.empty()) gain = ToolGain(*tool);
		}
		else if (goal.What.What == Meta::Kind::Hito && goal.Work < 0.0f && !g.Hitos[static_cast<size_t>(goal.What.Index)].Def->Takes.empty()) gain = HitoTakes(g.Hitos[static_cast<size_t>(goal.What.Index)]);
		else if (goal.What.What == Meta::Kind::Work) gain = m_Lang.Text(m_Content.Econ.Works[static_cast<size_t>(goal.What.Index)].Opens.c_str());
		else if (goal.What.What == Meta::Kind::Site) gain = GoalGain(*g.Sites[static_cast<size_t>(goal.What.Index)].Target);
		const std::vector<std::string> name = Wrapped(GoalName(goal), wide - side - 10.0f * s, title), gains = Wrapped(gain, wide, small);
		const float head = std::max(side, line + 2.0f * s + title * static_cast<float>(name.size()));
		const float tall = 9.0f * s + head + (end || over ? 0.0f : 16.0f * s) + (line + 5.0f * s) * static_cast<float>((over ? 0 : goal.Rows.size()) + !how.empty()) + (gains.empty() ? 0.0f : 4.0f * s + (small + 2.0f * s) * static_cast<float>(gains.size())) + 8.0f * s;
		m_Holo.Begin(dl, LeftPane({ 22.0f * s, y0 }), 0);
		m_Holo.Glass(dl, { 22.0f * s, y0 }, { x + wide + 14.0f * s, y0 + tall }, Holo::Amber);
		float y = y0 + 9.0f * s;
		m_Icons.Draw(dl, "goal", { x, y }, side, Holo::Fade(Holo::Amber, 0.8f));
		m_Holo.Lift(20.0f);
		m_Holo.Label(dl, { x + side + 10.0f * s, y - 2.0f * s }, Holo::Amber, m_Lang.Text(g.Pinned.empty() || !g.CanPin(g.Pinned) ? "Goal" : "Your goal").c_str(), nullptr, small);
		for (size_t i = 0; i < name.size(); ++i) m_Holo.Label(dl, { x + side + 10.0f * s, y + line + title * static_cast<float>(i) }, Holo::Text, name[i].c_str(), nullptr, title);
		y += head + 7.0f * s;
		if (!end && !over) { m_Holo.Bar(dl, { x, y }, { x + wide, y + 5.0f * s }, goal.Work >= 0.0f ? g.HitoProgress(goal.What.Index) : goal.Share, Holo::Amber); y += 9.0f * s; }
		if (!over) for (const GoalView::Row& r : goal.Rows)
		{
			m_Holo.Label(dl, { x, y + 2.0f * s }, r.Missing() > 0 ? Holo::Text : Holo::Green, GoalRowText(r).c_str());
			y += line + 5.0f * s;
		}
		if (!how.empty()) { m_Holo.Label(dl, { x, y + 2.0f * s }, goal.Ready && goal.Work < 0.0f ? Holo::Amber : Holo::Cyan, how.c_str()); y += line + 5.0f * s; }
		if (!gains.empty()) y += 4.0f * s;
		for (const std::string& l : gains) { m_Holo.Label(dl, { x, y }, Holo::Green, l.c_str(), nullptr, small); y += small + 2.0f * s; }
		m_Holo.End();
		return y0 + tall + 10.0f * s;
	}

	// The energy of the one who plays, when there is such a thing: today the day does not wear anyone out, and nothing is shown. A mechanic that
	// tires them fills this in and its line appears beside the hour (DrawPurse).
	struct EnergyView { float Now = 0.0f, Most = 1.0f; };
	std::optional<EnergyView> Energy() const { return std::nullopt; }

	// Top right: the coins and how fast they come in, the day with its hour, the night's pot; under them, what is kept.
	void DrawPurse(ImDrawList* dl, float w, float s)
	{
		const Game& g = m_Game;
		const float line = ImGui::GetTextLineHeight(), size = ImGui::GetFontSize(), side = 34.0f * s, bar = 4.0f * s;
		ImFont* big = m_FontBig ? m_FontBig : ImGui::GetFont();
		const float bigSize = big->FontSize * 0.8f;
		const std::string coins = Whole(m_CoinsShown), pace = ResourceName("coin", 2) + "  \xC2\xB7  +" + Whole(static_cast<double>(m_Pace.CoinsPerMinute())) + "/min";
		const float hour = HourNow();
		const int minutes = static_cast<int>(hour * 60.0f) % (24 * 60) / 5 * 5;
		char clock[8];
		std::snprintf(clock, sizeof clock, "%02d:%02d", minutes / 60, minutes % 60);
		const std::string day = m_Lang.Text("Day {0}", g.Day) + "  \xC2\xB7  " + clock + "  \xC2\xB7  " + m_Lang.Text(hour < 6.0f || hour >= 20.0f ? "Night" : hour < 12.0f ? "Morning" : "Afternoon");
		const bool nightFull = g.NightFull() && g.NightValue() > 0;
		const std::string night = m_Lang.Text("On sleeping") + "  +" + Whole(static_cast<double>(g.NightValue())) + (nightFull ? "  \xC2\xB7  " + m_Lang.Text("full: sleep at home") : "");
		const std::optional<EnergyView> energy = Energy();
		const float coinsWide = big->CalcTextSizeA(bigSize, 1e9f, 0.0f, coins.c_str()).x, gap = 6.0f * s;
		const float wide = std::max({ side + 10.0f * s + coinsWide + gap + ImGui::CalcTextSize(pace.c_str()).x, ImGui::CalcTextSize(night.c_str()).x, 206.0f * s });
		const float right = w - 36.0f * s, x = right - wide, y0 = 18.0f * s, row = line + bar + 11.0f * s;
		const float tall = 9.0f * s + side + 8.0f * s + row * (energy ? 3.0f : 2.0f) + 3.0f * s;
		m_PurseLeft = x - 14.0f * s;
		m_KeptLeft = 1e9f;
		m_Holo.Begin(dl, RightPane({ w - 22.0f * s, y0 }), 1);
		m_Holo.Glass(dl, { x - 14.0f * s, y0 }, { w - 22.0f * s, y0 + tall });
		float y = y0 + 9.0f * s;
		if (m_CoinPulse > 0.0f)   // the coins glow for a moment when some come in or go out
			dl->AddRectFilled({ x - 10.0f * s, y - 3.0f * s }, { right + 10.0f * s, y + side + 3.0f * s }, Holo::Fade(Holo::Amber, 0.30f * m_CoinPulse));
		m_Icons.Draw(dl, "coins", { x, y }, side, Holo::Fade(Holo::Amber, 0.8f));
		m_Holo.Lift(26.0f);
		const float base = y + 0.5f * (side + bigSize) - 3.0f * s;
		m_Holo.Label(dl, { x + side + 10.0f * s, base - bigSize }, m_CoinPulse > 0.0f ? Rgba(255, 226, 150) : Holo::Amber, coins.c_str(), big, bigSize);
		m_Holo.Label(dl, { x + side + 10.0f * s + coinsWide + gap, base - size - 2.0f * s }, m_Pace.CoinsPerMinute() > 0 ? Holo::Green : Holo::Dim, pace.c_str());
		if (m_CoinDelta != 0 && m_CoinDeltaAge < 1.6f)
		{
			// the change beside the count: "+N" (a sale), "-N" (a purchase), sliding out and fading
			const float t = m_CoinDeltaAge / 1.6f, alpha = std::clamp(1.8f - 1.8f * t, 0.0f, 1.0f);
			const std::string delta = (m_CoinDelta > 0 ? "+" : "-") + Whole(std::abs(m_CoinDelta));
			m_Holo.Label(dl, { x - ImGui::CalcTextSize(delta.c_str()).x - (24.0f + 14.0f * t) * s, base - size - 2.0f * s }, Holo::Fade(m_CoinDelta > 0 ? Holo::Amber : Holo::Red, alpha), delta.c_str());
		}
		y += side + 8.0f * s;
		m_Holo.Lift(16.0f);
		const auto gauge = [&](const char* icon, const std::string& what, float share, ImU32 colour, ImU32 light)
		{
			const float k = line + bar + 3.0f * s, in = m_Icons.Has(icon) ? k + 8.0f * s : 0.0f;
			m_Icons.Draw(dl, icon, { x, y }, k, Holo::Fade(light, 0.7f));
			m_Holo.Label(dl, { x + in, y - 1.0f * s }, colour, what.c_str());
			m_Holo.Bar(dl, { x + in, y + line + 2.0f * s }, { right, y + line + 2.0f * s + bar }, share, light);
			y += row;
		};
		// the day from midnight to midnight; its light turns with it
		const bool dark = hour < 6.5f || hour >= 20.0f;
		gauge("sun", day, hour / 24.0f, Holo::Text, dark ? Rgba(150, 176, 250) : Rgba(255, 214, 120));
		if (energy) gauge("energy", m_Lang.Text("Energy") + "  " + Whole(energy->Now) + "/" + Whole(energy->Most), energy->Now / std::max(energy->Most, 0.01f), Holo::Text, Holo::Cyan);
		// the night's pot (propuesta-casa-y-dormir.md 4.2): its coins and its time since the last sleep, up to its cap; full, it glows and says so
		gauge("moon", night, g.NightFill(), Rgba(190, 206, 255), nightFull ? Holo::Fade(Rgba(190, 206, 255), 0.65f + 0.35f * std::sin(m_Time * 4.0f)) : Rgba(150, 176, 250, 230));
		m_Holo.End();

		// what is kept: only what there is, and not what the goal's pane counts already
		std::vector<std::string> lines;
		const GoalView goal = CurrentGoal(g);
		const auto keep = [&](const char* name, const std::string& res)
		{
			if (const int n = g.Count(res); n > 0 && std::none_of(goal.Rows.begin(), goal.Rows.end(), [&](const GoalView::Row& one) { return one.Resource == res; })) lines.push_back(m_Lang.Text(name) + "   " + Whole(n));
		};
		keep("Logs", m_Content.Hand.CutResource);
		keep("Planks", m_Content.Hand.CutOutput);
		keep("Planed", "planed");
		keep("Stone", "stone");
		keep("Dressed stone", "cut_stone");
		{
			// the crops of the pantry (for eating, and the neighbours' orders later)
			std::string kept;
			for (const Hands::Crop& c : m_Content.Hand.Garden.Crops)
				if (const int n = g.Count(c.Id); n > 0) kept += (kept.empty() ? "" : ", ") + std::to_string(n) + " " + ResourceName(c.Id, n);
			if (!kept.empty()) lines.push_back(m_Lang.Text("Pantry") + "   " + kept);
		}
		// the hour's: by day the boat's order, from dusk the lanterns
		if (g.Hours.InPort && !g.Hours.Done())
			lines.push_back(m_Lang.Text("Boat") + "   " + std::to_string(g.Hours.Given) + "/" + std::to_string(g.Hours.Count) + " " + ResourceName(g.Hours.Resource, g.Hours.Count));
		if (g.LanternTime() && g.LanternsOpen() > 0)
			lines.push_back(m_Lang.Text("Lanterns") + "   " + std::to_string(g.LanternsLit()) + "/" + std::to_string(g.LanternsOpen()));
		if (InMine()) MineLines(lines);
		if (lines.empty()) return;
		std::vector<std::pair<std::string, std::string>> rows;
		float names = 0.0f, values = 0.0f;
		for (const std::string& l : lines)
		{
			const size_t at = l.find("   ");
			rows.push_back({ l.substr(0, at), at == std::string::npos ? "" : l.substr(at + 3) });
			names = std::max(names, ImGui::CalcTextSize(rows.back().first.c_str()).x);
			values = std::max(values, ImGui::CalcTextSize(rows.back().second.c_str()).x);
		}
		const float step = line + 6.0f * s, left = right - std::max(names + 20.0f * s + values, 116.0f * s);
		y = y0 + tall + 12.0f * s;
		m_Holo.Begin(dl, RightPane({ w - 22.0f * s, y }), 2);
		m_KeptLeft = left - 14.0f * s;
		m_KeptFoot = y + step * static_cast<float>(rows.size()) + 12.0f * s;
		m_Holo.Glass(dl, { m_KeptLeft, y }, { w - 22.0f * s, m_KeptFoot });
		y += 8.0f * s;
		for (const auto& [name, value] : rows)
		{
			m_Holo.Label(dl, { left, y }, Holo::Dim, name.c_str());
			m_Holo.Label(dl, { right - ImGui::CalcTextSize(value.c_str()).x, y }, Holo::Text, value.c_str());
			y += step;
		}
		m_Holo.End();
	}

	// Beside the tools: what is in the arms against what fits, always ("1/2 logs"; of several kinds, by weight, and what they are).
	void DrawLoad(ImDrawList* dl, float x, float foot, float s)
	{
		const LoadView l = LoadOf(m_Game);
		const float line = ImGui::GetTextLineHeight(), small = 0.86f * ImGui::GetFontSize(), side = 40.0f * s;
		std::string count = std::to_string(l.Now) + "/" + std::to_string(l.Most), what;
		if (l.Pieces.size() == 1) count = std::to_string(l.Pieces[0].second) + "/" + std::to_string(l.Fits) + " " + ResourceName(l.Pieces[0].first, l.Fits);
		else for (const auto& [res, n] : l.Pieces) what += (what.empty() ? "" : ", ") + std::to_string(n) + " " + ResourceName(res, n);
		const bool full = l.Now > 0 && (l.Pieces.size() == 1 ? l.Pieces[0].second >= l.Fits : l.Now >= l.Most);
		if (l.Now == 0) what = m_Lang.Text("No load");
		const float wide = std::max({ ImGui::CalcTextSize(count.c_str()).x, 0.86f * ImGui::CalcTextSize(what.c_str()).x, 84.0f * s });
		const float tall = side + 12.0f * s;
		const ImVec2 a(x, foot - tall), b(x + side + wide + 26.0f * s, foot);
		HoloPlane pane;   // laid back as the tools' keys are
		pane.Pivot = { x, foot };
		pane.Pitch = 0.45f;
		pane.Yaw = -0.18f;
		pane.Near = 14.0f * s;
		m_Holo.Begin(dl, pane, 5);
		m_Holo.Glass(dl, a, b, full ? Holo::Amber : Holo::Cyan);
		m_Icons.Draw(dl, "pack", { a.x + 6.0f * s, a.y + 6.0f * s }, side, Holo::Fade(full ? Holo::Amber : Holo::Cyan, 0.7f), l.Now > 0 ? 1.0f : 0.6f);
		const float tx = a.x + side + 14.0f * s;
		m_Holo.Label(dl, { tx, a.y + 4.0f * s }, full ? Holo::Amber : l.Now > 0 ? Holo::Text : Holo::Dim, count.c_str());
		m_Holo.Bar(dl, { tx, a.y + line + 9.0f * s }, { tx + wide, a.y + line + 13.0f * s }, l.Pieces.size() == 1 ? static_cast<float>(l.Pieces[0].second) / static_cast<float>(std::max(l.Fits, 1)) : static_cast<float>(l.Now) / static_cast<float>(std::max(l.Most, 1)), full ? Holo::Amber : Holo::Cyan);
		if (!what.empty()) m_Holo.Label(dl, { tx, b.y - small - 4.0f * s }, full ? Holo::Amber : Holo::Dim, what.c_str(), nullptr, small);
		// each piece that came in: a small "+1" rising from the box's top edge, a little apart
		int k = 0;
		for (const LoadPop& lp : m_LoadPops)
		{
			if (lp.Delay > 0.0f) continue;
			const float t = lp.Age / 0.8f;
			const float alpha = std::clamp(1.6f - 1.6f * t, 0.0f, 1.0f);
			m_Holo.Label(dl, { tx + 16.0f * s * static_cast<float>(k++ % 4), a.y - line - 34.0f * s * (1.0f - (1.0f - t) * (1.0f - t)) }, Holo::Fade(Rgba(160, 230, 220), alpha), "+1");
		}
		m_Holo.End();
	}

	// "axe x4 wood": the tool in hand on what is looked at, or on what it is best at.
	std::string ToolMultiplier() const
	{
		const Tool* tool = m_Content.Hand.FindTool(m_Game.Me().ToolId);
		if (!tool) return "";
		std::string material;
		if (m_Target.What == Target::Kind::Node) material = m_Game.Nodes[static_cast<size_t>(m_Target.Index)].Rule->Material;
		else if (m_Target.What == Target::Kind::Vein) material = "metal";
		else for (const auto& [m, k] : tool->Mult) if (material.empty() || k > tool->MultOn(material)) material = m;
		if (material.empty()) material = "wood";
		const float k = m_Game.DamageOf(*tool) * tool->MultOn(material);
		return ToolWord(tool->Id) + " \xC3\x97" + m_Lang.Num(k, std::fabs(k - std::round(k)) < 0.05f ? 0 : 1) + " " + m_Lang.Name("material", material, material);
	}

	// Over the goal's place, when one looks its way: what it still takes, a line for each thing. False: not shown.
	bool GoalAimed(const GoalView& goal) const
	{
		if (InMine() || goal.Work >= 0.0f || !goal.Tool.empty()) return false;
		return goal.What.What == Meta::Kind::Site ? m_Game.SiteShown(goal.What.Index) && m_Target.What == Target::Kind::Site && m_Target.Index == goal.What.Index
			: goal.What.What == Meta::Kind::Hito && m_Pillars.count(goal.What.Index) > 0 && m_Target.What == Target::Kind::Hito && m_Target.Index == goal.What.Index;
	}
	bool DrawGoalCost(ImDrawList* dl, const GoalView& goal, float h)
	{
		const Game& g = m_Game;
		const float s = m_UiScale;
		if (!GoalAimed(goal)) return false;
		glm::vec3 at(0.0f);
		if (goal.What.What == Meta::Kind::Site)
		{
			const SiteInstance& site = g.Sites[static_cast<size_t>(goal.What.Index)];
			at = { site.At.x, GroundAt(site.At) + std::min(site.Def->Height, 5.0f) + 1.0f, site.At.y };
		}
		else at = m_Pillars.find(goal.What.Index)->second + glm::vec3(0.0f, 2.7f, 0.0f);
		const float far = glm::length(glm::vec2(at.x, at.z) - glm::vec2(EyePosition().x, EyePosition().z));
		ImVec2 p;
		if (!m_Holo.World(at, p)) return false;
		std::vector<std::string> rows;
		float wide = 120.0f * s;
		for (const GoalView::Row& r : goal.Rows) { rows.push_back(GoalRowText(r)); wide = std::max(wide, ImGui::CalcTextSize(rows.back().c_str()).x); }
		const float line = ImGui::GetTextLineHeight() + 5.0f * s, tall = line * static_cast<float>(rows.size()) + 24.0f * s;
		// over it (and over the mark while it is lit), never under the brow nor on the crosshair
		if (far > 5.0f) p.y -= 40.0f * s;
		p.x = std::clamp(p.x, 0.5f * wide + 320.0f * s, std::max(m_PurseLeft - 0.5f * wide - 24.0f * s, 0.5f * wide + 320.0f * s));   // (between the two corners' panes)
		const float brow = (m_Time - m_NoticeAt < kNoticeLife ? 96.0f : 12.0f) * s;   // (under a notice)
		p.y = std::clamp(p.y, tall + brow, std::max(0.44f * h, tall + brow));
		const ImVec2 a(p.x - 0.5f * wide - 14.0f * s, p.y - tall), b(p.x + 0.5f * wide + 14.0f * s, p.y);
		HoloPlane pane = FacingPane(at, { p.x, 0.5f * (a.y + b.y) }, m_Yaw);
		pane.Pitch *= 0.35f;
		m_Holo.Begin(dl, pane, 0);
		m_Holo.Glass(dl, a, b, Holo::Amber);
		m_Holo.Bar(dl, { a.x + 14.0f * s, a.y + 9.0f * s }, { b.x - 14.0f * s, a.y + 13.0f * s }, goal.Share, Holo::Amber);
		m_Holo.Lift(14.0f);
		for (size_t i = 0; i < rows.size(); ++i) m_Holo.Label(dl, { a.x + 14.0f * s, a.y + 17.0f * s + line * static_cast<float>(i) }, goal.Rows[i].Missing() > 0 ? Holo::Text : Holo::Green, rows[i].c_str());
		m_Holo.End();
		return true;
	}

	// An upgrade that has just come within reach: its name and level, what it changes in numbers and its price, for a few seconds.
	void DrawNotice(ImDrawList* dl, float w, float s)
	{
		const float age = m_Time - m_NoticeAt;
		if (m_Notice.empty() || age < 0.0f || age >= kNoticeLife) return;
		const Perk* p = m_Content.Hand.FindPerk(m_Notice);
		const PerkOffer o = m_Game.Offer(m_Notice);
		if (!p || !o.Affordable) return;
		const float k = std::clamp(std::min(age / 0.3f, (kNoticeLife - age) / 0.6f), 0.0f, 1.0f), side = 44.0f * s, line = ImGui::GetTextLineHeight(), small = 0.86f * ImGui::GetFontSize();
		const std::string head = m_Lang.Text("Available!"), name = m_Lang.Name("perk", p->Id, p->Id) + " " + std::to_string(o.Level + 1),
			what = Dotted({ name, LowerFirst(NodeEffect(*p, false)) }), price = Whole(o.Cost) + " " + ResourceName("coin", o.Cost) + "  \xC2\xB7  " + m_Lang.Text("Press {0}", KeyOf("upgrades"));
		const float wide = std::max({ ImGui::CalcTextSize(what.c_str()).x, ImGui::CalcTextSize(price.c_str()).x });
		const float x0 = 0.5f * w - 0.5f * (wide + side + 38.0f * s), y0 = 14.0f * s - 24.0f * s * (1.0f - k);
		const ImVec2 b(x0 + wide + side + 38.0f * s, y0 + side + 20.0f * s);
		m_Holo.Begin(dl, MiddlePane(w, y0), 0);
		m_Holo.Glass(dl, { x0, y0 }, b, Holo::Green, k);
		m_Icons.Draw(dl, BranchIcon(p->Branch), { x0 + 12.0f * s, y0 + 10.0f * s }, side, Holo::Fade(Holo::Green, k), k);
		m_Holo.Lift(22.0f);
		const float x = x0 + side + 24.0f * s;
		m_Holo.Label(dl, { x, y0 + 7.0f * s }, Holo::Fade(Holo::Green, k), head.c_str(), nullptr, small);
		m_Holo.Label(dl, { x, y0 + 8.0f * s + small + 2.0f * s }, Holo::Fade(Holo::Text, k), what.c_str());
		m_Holo.Label(dl, { x, y0 + 8.0f * s + small + line + 6.0f * s }, Holo::Fade(Holo::Amber, k), price.c_str());
		m_Holo.End();
	}

	// The map one draws walking, bottom left, north up: only the ground walked by, with the goal marked (at its rim while it is farther).
	void DrawMap(ImDrawList* dl, float h, float below, const glm::vec3* goal)
	{
		if (InMine() || m_Seen.Count() == 0) return;
		const float s = m_UiScale, side = std::min(128.0f * s, h - below - 28.0f * s), metres = 96.0f * side / (128.0f * s);   // (smaller under a tall list)
		const ImVec2 a(22.0f * s, h - side - 24.0f * s), b(a.x + side, a.y + side);
		if (side < 76.0f * s) return;   // (what is to be done goes first)
		const glm::vec3 me = m_Player.GetPosition();
		const ImVec2 c(0.5f * (a.x + b.x), 0.5f * (a.y + b.y));
		const float scale = (side - 10.0f * s) / metres;
		m_Holo.Begin(dl, LeftPane({ a.x, b.y }), 5);
		m_Holo.Glass(dl, a, b);
		m_MapArt.Draw(dl, { a.x + 5.0f * s, a.y + 5.0f * s }, { b.x - 5.0f * s, b.y - 5.0f * s }, { me.x, me.z }, metres);
		m_Holo.Lift(18.0f);
		const auto put = [&](glm::vec2 xz, float rim, bool& inside)
		{
			const glm::vec2 d = (xz - glm::vec2(me.x, me.z)) * scale, e = glm::clamp(d, glm::vec2(-rim), glm::vec2(rim));
			inside = d == e;
			return ImVec2(c.x + e.x, c.y + e.y);
		};
		for (const Pile& p : m_Piles)   // the box: where things are sold
			if (p.Sale && p.Stall.empty())
			{
				bool in = false;
				const ImVec2 at = put({ p.Position.x, p.Position.z }, 0.5f * side - 10.0f * s, in);
				const glm::ivec2 cell = Explored::CellOf({ p.Position.x, p.Position.z });
				if (!in || !m_Seen.Seen(cell.x, cell.y)) continue;
				dl->AddCircleFilled(at, 4.2f * s, Rgba(40, 26, 6), 12);
				dl->AddCircleFilled(at, 3.0f * s, Rgba(255, 214, 90), 12);
			}
		if (goal)
		{
			bool in = false;
			const ImVec2 at = put({ goal->x, goal->z }, 0.5f * side - 11.0f * s, in);
			const float k = (in ? 6.0f : 4.6f) * s;
			const ImVec2 mark[4] = { { at.x, at.y - k }, { at.x + 0.75f * k, at.y }, { at.x, at.y + k }, { at.x - 0.75f * k, at.y } };
			dl->AddConvexPolyFilled(mark, 4, Holo::Amber);
			HoloUi::Glow(dl, mark, 4, Rgba(255, 236, 190), 1.2f * s, true);
		}
		for (int i = 0; m_Party.On() && i < kPlayersMost; ++i)   // the others, each of their colour; whoever is in the mine, at its mouth
			if (const Person* p = m_People.At(static_cast<size_t>(i)))
			{
				glm::vec3 where(p->Root()[3]), mouth;
				if (m_MineShape.Contains({ where.x, where.z }) && MineMouth(mouth)) where = mouth;
				bool in = false;
				const ImVec2 at = put({ where.x, where.z }, 0.5f * side - 10.0f * s, in);
				const float r = (in ? 4.6f : 3.4f) * s, small = 0.78f * ImGui::GetFontSize();
				dl->AddCircleFilled(at, r + 1.6f * s, Rgba(4, 20, 30), 16);
				dl->AddCircleFilled(at, r, PlayerColour(i), 16);
				const std::string name = PlayerName(i);
				const size_t letter = static_cast<unsigned char>(name[0]) >= 0xC0 ? 2 : 1;   // (Latin-1 in UTF-8)
				const float to = at.x + r + 3.0f * s + small > b.x - 5.0f * s ? -r - 3.0f * s - 0.62f * small : r + 3.0f * s;
				m_Holo.Label(dl, { at.x + to, at.y - 0.5f * small }, PlayerColour(i), name.substr(0, letter).c_str(), nullptr, small);
			}
		// who walks, and the way they look
		const ImVec2 f(-std::sin(m_Yaw), -std::cos(m_Yaw)), r(-f.y, f.x);
		const auto at = [&](float u, float v) { return ImVec2(c.x + (f.x * u + r.x * v) * s, c.y + (f.y * u + r.y * v) * s); };
		dl->AddTriangleFilled(at(9.0f, 0.0f), at(-6.5f, 6.0f), at(-6.5f, -6.0f), Rgba(4, 20, 30));
		dl->AddTriangleFilled(at(7.0f, 0.0f), at(-5.0f, 4.4f), at(-5.0f, -4.4f), Holo::Text);
		m_Holo.Label(dl, { c.x - 4.0f * s, a.y + 5.0f * s }, Holo::Cyan, "N", nullptr, 0.8f * ImGui::GetFontSize());
		m_Holo.End();
	}

	// The pictures of the tree's branches and of the trades (HudArt).
	static const char* BranchIcon(const std::string& branch)
	{
		static const std::map<std::string, const char*> icons = { { "damage", "fist" }, { "swing", "rhythm" }, { "crit", "target" }, { "luck", "crit" }, { "move", "boot" }, { "carry", "strike" }, { "load", "pack" },
			{ "sale", "scales" }, { "saleLuck", "coins" }, { "botGather", "mason" }, { "botFell", "feller" }, { "botMove", "battery" }, { "botLoad", "porter" } };
		const auto it = icons.find(branch);
		return it == icons.end() ? "" : it->second;
	}
	static const char* TradeIcon(const std::string& kind)
	{
		return kind == "porter" ? "porter" : kind == "feller" ? "feller" : kind == "mason" ? "mason" : kind == "sawyer" ? "sawmill" : kind == "lamplighter" ? "lantern" : kind == "potter" ? "hearth" : kind == "gardener" ? "sun" : "";
	}
	// "12 stones a minute · 36 coins a minute" (before it is measured: what its work alone would make)
	std::string PaceText(const IncomeView::Trade& t) const
	{
		if (t.Resource.empty()) return "";
		if (t.Pieces < 0.0) return m_Lang.Text("Measuring its production...");
		const std::string pieces = Rate(t.Pieces) + " " + ResourceName(t.Resource) + "/min";
		return Dotted({ t.Measured ? pieces : m_Lang.Text("up to {0}", pieces), Rate(t.Coins) + " " + ResourceName("coin", 2) + "/min" });
	}

	void DrawHud(float w, float h)
	{
		ImDrawList* dl = ImGui::GetForegroundDrawList();
		const float s = m_UiScale;
		const ImU32 text = Holo::Text;
		const Game& g = m_Game;

		if (m_Panel) return;   // the perk graph has the screen (its own coins line)
		if (m_Paused) return;   // (DrawMenus)
		const GoalView goal = CurrentGoal(g);
		DrawPurse(dl, w, s);
		const bool guided = Guided();
		float y = guided && g.StepsDone < 3 ? 18.0f * s : DrawGoalPane(dl, goal, s);   // (one thing at a time in the first minutes: DrawGuide)
		const bool asleep = m_Time - m_SleepAt >= 0.0f && m_Time - m_SleepAt < std::max(m_Content.Hand.SleepFade, 0.1f) + 9.0f;   // (the day's summary has the middle)
		if (!asleep) { if (guided) DrawGuide(dl, w, h, s, goal); else y = DrawSteps(dl, y, goal, s); }
		y = DrawFoods(dl, y + 4.0f * s, s);
		m_ColumnFoot = y;
		if (!InMine() && !asleep) DrawBotMarks(dl, w, h, s);
		const bool together = m_Party.On() && !asleep && DrawTogether(dl, w, s);
		if (g.PortersBehind())
		{
			// the fellers fell more than the porters take (economia-progresion-v3.md 5)
			const std::string warn = m_Lang.Text("Your fellers fell more than your porters pick up ({0} logs lying)", g.LyingLogs(true));
			const ImVec2 ws = ImGui::CalcTextSize(warn.c_str());
			m_Holo.Begin(dl, MiddlePane(w, 96.0f * s), 2);
			const ImVec2 a((w - ws.x) * 0.5f - 14.0f * s, 96.0f * s), b2((w + ws.x) * 0.5f + 14.0f * s, 108.0f * s + ws.y);   // under the notices
			m_Holo.Glass(dl, a, b2, Holo::Red);
			dl->AddText({ a.x + 14.0f * s, a.y + 6.0f * s }, Holo::Red, warn.c_str());
			m_Holo.End();
		}

		// the current goal's site, marked over the world while it is far (a first player finds where the logs go)
		const Meta meta = g.CurrentMeta();
		const bool making = !goal.Tool.empty();   // (then its bench)
		const SiteInstance* site = making || meta.What == Meta::Kind::Site ? &g.Sites[static_cast<size_t>(making ? goal.What.Index : meta.Index)] : nullptr;
		glm::vec3 workAt(0.0f);
		const bool work = !making && meta.What == Meta::Kind::Work && WorkPlace(meta.Index, workAt);
		const auto pillar = !making && meta.What == Meta::Kind::Hito ? m_Pillars.find(meta.Index) : m_Pillars.end();
		glm::vec3 stepAt;
		std::string stepName;
		const bool stepMark = StepMark(stepAt, stepName), costShown = !asleep && !InMine() && DrawGoalCost(dl, ViewOf(g, meta), h);   // (the site's own, though a tool be the goal)
		if ((stepMark || (site && (making || !site->Target->Placed)) || work || pillar != m_Pillars.end()) && !m_Panel && !asleep && !InMine())
		{
			const glm::vec3 at = stepMark ? stepAt : site ? glm::vec3(site->At.x, GroundAt(site->At) + site->Def->Height + 1.2f, site->At.y) : work ? workAt : pillar->second + glm::vec3(0.0f, 2.9f, 0.0f);
			const std::string label = stepMark ? stepName : "";   // (the goal's name is in its pane)
			if (!together) DrawGoalMark(dl, at, label, !costShown || stepMark);   // (it would fall over who is waited for)
			DrawMap(dl, h, y, &at);
		}
		else if (!asleep) DrawMap(dl, h, y, nullptr);
		if (!InMine()) DrawFocus(dl);

		// the crosshair: a dot; on something, a ring, its name, a thin health bar and its action
		const ImVec2 c(w * 0.5f, h * 0.5f);
		if (m_Target.What != Target::Kind::None && !m_Panel) DrawTarget(dl, w, h);
		else m_TargetSeen = -1;
		if (!m_Panel) dl->AddCircleFilled(c, 2.5f * s, text, 12);
		// the swing: a ring closing round the crosshair, its last stretch gold (the window of Golpe a tiempo)
		if (!m_Panel && m_Swinging)
		{
			const HandStats st = g.Stats();
			const float progress = 1.0f - m_Cooldown / std::max(st.Interval, 0.01f), rr = 15.0f * s;
			const float a0 = -0.5f * kPi, winStart = 1.0f - st.Window / std::max(st.Interval, 0.01f);
			dl->PathArcTo(c, rr, a0 + 2.0f * kPi * winStart, a0 + 2.0f * kPi, 16);
			dl->PathStroke(Rgba(255, 190, 92, 120), 0, 3.0f * s);
			dl->PathArcTo(c, rr, a0, a0 + 2.0f * kPi * std::clamp(progress, 0.0f, 1.0f), 32);
			const bool inWindow = (m_Cooldown > 0.0f && m_Cooldown <= st.Window) || (m_Cooldown <= 0.0f && m_ReadyTime <= st.Window);
			dl->PathStroke(inWindow ? Rgba(255, 215, 100) : Rgba(228, 248, 252, 170), 0, (inWindow ? 3.5f : 2.0f) * s);
			if (g.Me().Streak > 1)
			{
				const std::string streak = m_Lang.Text("Streak {0}", g.Me().Streak);
				dl->AddText({ c.x + rr + 6.0f * s, c.y - rr }, Rgba(90, 210, 200), streak.c_str());
			}
		}

		if (!m_Panel) DrawGesture(dl, c, w, h);

		DrawNames(ImGui::GetBackgroundDrawList(), w, h);

		// the damage of each strike, over the tree
		if (!m_Damage.empty())
		{
			const GB::Camera cam = BuildCamera();
			const glm::mat4 vp = glm::perspective(glm::radians(m_FovY), w / std::max(h, 1.0f), cam.NearPlane, cam.FarPlane) * glm::lookAt(cam.Position, cam.Target, glm::vec3(0, 1, 0));
			ImFont* font = m_FontBig ? m_FontBig : ImGui::GetFont();
			for (const DamageNumber& d : m_Damage)
			{
				// from the impact point: it pops (overshoots its size), rises decelerating and drifts a little sideways, then fades. A critical is
				// bigger, in fire orange with "!"; a fortune or golden strike bigger still, in gold; on the beat, yellow
				const float t = d.Age / 1.1f, rise = 1.0f - (1.0f - t) * (1.0f - t);
				const glm::vec3 right = glm::normalize(glm::cross(cam.Target - cam.Position, glm::vec3(0, 1, 0)));
				const glm::vec4 clip = vp * glm::vec4(d.At + glm::vec3(0.0f, (d.Level >= 2 ? 1.2f : 0.9f) * rise, 0.0f) + right * (d.Drift * rise), 1.0f);
				if (clip.w < 0.1f) continue;
				ImVec2 p((clip.x / clip.w * 0.5f + 0.5f) * w, (0.5f - clip.y / clip.w * 0.5f) * h);
				// never over the crosshair's label (what is struck and its strikes): at least a little above the crosshair
				if (std::fabs(p.x - w * 0.5f) < 160.0f * s) p.y = std::min(p.y, h * 0.5f - (34.0f + 40.0f * rise) * s);
				const int alpha = static_cast<int>(255.0f * std::clamp(1.8f - 1.8f * t, 0.0f, 1.0f));
				const float base = d.Level == 3 ? 2.7f : d.Level == 2 ? 2.4f : d.Level == 1 ? 1.8f : 1.45f;
				const float pop = t < 0.08f ? 0.6f + 0.9f * (t / 0.08f) : 1.0f + 0.5f * std::max(0.0f, 1.0f - (t - 0.08f) * 8.0f);   // 0.6 -> 1.5 -> 1
				const float size = font->FontSize * base * pop;
				std::string number = m_Lang.Num(d.Value, d.Value < 10.0f && std::fabs(d.Value - std::round(d.Value)) > 0.05f ? 1 : 0);
				if (d.Level >= 2) number += "!";
				const ImVec2 sz = font->CalcTextSizeA(size, 1e9f, 0.0f, number.c_str());
				const ImVec2 at(p.x - sz.x * 0.5f, p.y - sz.y * 0.5f);
				const ImU32 colour = d.Level == 3 ? Rgba(255, 215, 80, alpha) : d.Level == 2 ? Rgba(255, 138, 60, alpha) : d.Level == 1 ? Rgba(255, 206, 60, alpha) : Rgba(250, 247, 238, alpha);
				const float o = (d.Level >= 2 ? 2.5f : 2.0f) * s;
				if (d.Level >= 2)
					for (const ImVec2 off : { ImVec2(-o * 0.6f, 0.0f), ImVec2(o * 0.6f, 0.0f), ImVec2(0.0f, -o * 0.6f), ImVec2(0.0f, o * 0.6f) })   // a dark outline
						dl->AddText(font, size, { at.x + off.x, at.y + off.y }, Rgba(60, 20, 8, alpha * 3 / 4), number.c_str());
				dl->AddText(font, size, { at.x + o, at.y + o }, Rgba(0, 0, 0, alpha * 2 / 3), number.c_str());
				dl->AddText(font, size, at, colour, number.c_str());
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

		DrawBanner(dl, w, s);
		if (!asleep) DrawNotice(dl, w, s);

		DrawSlots(dl, w, h);

		if (g.Riding()) DrawKeys(dl, w, h, m_Lang.Text("{0}/{1} drive the wagon - {2} points - {3} get off - {4} upgrades - Esc pause", KeyOf("forward"), KeyOf("back"), KeyOf("jump"), KeyOf("use"), KeyOf("upgrades")));   // (nothing else tells how to get off)
	}

	// A work built (un día de jugo): a gold banner under the goal's panel that pops in, with sparkles round it, for 2.6 s.
	void DrawBanner(ImDrawList* dl, float w, float s)
	{
		constexpr float kLife = 2.6f;
		if (m_Banner.empty() || m_BannerAge >= kLife) return;
		const float t = m_BannerAge;
		ImFont* font = m_FontBig ? m_FontBig : ImGui::GetFont();
		const float pop = t < 0.12f ? 0.5f + 0.8f * (t / 0.12f) : 1.0f + 0.3f * std::max(0.0f, 1.0f - (t - 0.12f) * 6.0f);   // 0.5 -> 1.3 -> 1
		const float alphaK = std::clamp((kLife - t) / 0.5f, 0.0f, 1.0f);
		const int alpha = static_cast<int>(255.0f * alphaK);
		const float size = font->FontSize * 1.25f * pop;
		const ImVec2 sz = font->CalcTextSizeA(size, 1e9f, 0.0f, m_Banner.c_str());
		const float cy = 150.0f * s;
		const ImVec2 a(w * 0.5f - sz.x * 0.5f - 22.0f * s, cy - sz.y * 0.5f - 10.0f * s), b(w * 0.5f + sz.x * 0.5f + 22.0f * s, cy + sz.y * 0.5f + 10.0f * s);
		m_Holo.Begin(dl, MiddlePane(w, cy), 0);
		m_Holo.Glass(dl, a, b, Holo::Amber, alphaK);
		m_Holo.Lift(34.0f);
		// sparkles: small four-point stars round the banner, twinkling
		for (int i = 0; i < 10; ++i)
		{
			const float u = static_cast<float>(i) / 10.0f, phase = t * 7.0f + 2.3f * static_cast<float>(i);
			const float x = a.x + (b.x - a.x) * (0.05f + 0.9f * std::fmod(u * 1.618f + 0.07f * static_cast<float>(i), 1.0f));
			const float y = i % 2 == 0 ? a.y - 6.0f * s - 4.0f * s * std::sin(phase) : b.y + 6.0f * s + 4.0f * s * std::sin(phase);
			const float r = (2.0f + 3.0f * (0.5f + 0.5f * std::sin(phase))) * s;
			const ImU32 c = Rgba(255, 226, 130, alpha);
			dl->AddLine({ x - r, y }, { x + r, y }, c, 1.5f * s);
			dl->AddLine({ x, y - r }, { x, y + r }, c, 1.5f * s);
		}
		const ImVec2 at(w * 0.5f - sz.x * 0.5f, cy - sz.y * 0.5f);
		dl->AddText(font, size, { at.x + 2.0f * s, at.y + 2.0f * s }, Rgba(0, 0, 0, alpha / 2), m_Banner.c_str());
		dl->AddText(font, size, at, Rgba(255, 220, 140, alpha), m_Banner.c_str());
		m_Holo.End();
	}

	// The gathered blow round the crosshair, the strokes of the saw, and the mark of the rock's weak spot.
	void DrawGesture(ImDrawList* dl, const ImVec2& c, float w, float h)
	{
		const float s = m_UiScale, a0 = -0.5f * kPi;
		if (m_Charge >= 0.0f)
		{
			const float r = 23.0f * s;
			dl->PathArcTo(c, r, 0.0f, 2.0f * kPi, 40);
			dl->PathStroke(Rgba(20, 30, 34, 130), 0, 5.0f * s);
			dl->PathArcTo(c, r, a0, a0 + 2.0f * kPi * m_Charge, 40);
			dl->PathStroke(m_Charge >= 1.0f ? Rgba(255, 226, 130) : Holo::Amber, 0, (m_Charge >= 1.0f ? 5.5f : 4.0f) * s);
			const std::string mult = "x" + m_Lang.Num(m_Game.ChargeMult(m_Charge), 1);
			dl->AddText({ c.x + r + 7.0f * s, c.y - 8.0f * s }, Rgba(255, 226, 130), mult.c_str());
		}
		else if (m_SwayMult > 1.01f && m_SawAge < 0.9f && m_Game.HeldTool().Role == "saw")
			dl->AddText({ c.x + 24.0f * s, c.y - 8.0f * s }, Rgba(255, 226, 130), ("x" + m_Lang.Num(m_SwayMult, 2)).c_str());
		if (m_Game.Me().Rod.Phase == FishingPhase::Fighting)
		{
			// what the line bears: past the red it snaps
			const FishingCast& fs = m_Game.Me().Rod;
			const float wide = 190.0f * s, y0 = c.y + 30.0f * s, tall = 12.0f * s, x0 = c.x - 0.5f * wide, x = x0 + wide * std::clamp(fs.Tension, 0.0f, 1.0f);
			dl->AddRectFilled({ x0 - 3.0f * s, y0 - 3.0f * s }, { x0 + wide + 3.0f * s, y0 + tall + 3.0f * s }, Rgba(8, 26, 34, 190), 4.0f * s);
			dl->AddRectFilled({ x0 + 0.75f * wide, y0 }, { x0 + wide, y0 + tall }, Rgba(170, 52, 34, 150), 2.0f * s);
			dl->AddRectFilled({ x0, y0 }, { x, y0 + tall }, fs.Tension > 0.75f ? Rgba(255, 110, 70) : fs.Pulling ? Holo::Amber : Holo::Cyan, 2.0f * s);
		}
		else if (m_Game.Me().Rod.Phase == FishingPhase::Biting)
			dl->AddCircle({ c.x, c.y }, (20.0f + 5.0f * std::sin(m_Time * 24.0f)) * s, Rgba(255, 226, 130), 32, 3.5f * s);
		const bool atBench = m_Target.What == Target::Kind::Joinery && !m_Game.Carpentry.Piece.empty();
		if (atBench || (m_Target.What == Target::Kind::Village && VillageAt(m_Target).Id == "forge" && !m_Game.Village.Piece.empty() && m_Game.Village.Heat <= 0.0f))
		{
			// the swing of the bench, or of the hammer: the mark goes to and fro, gold in the middle is the moment for E
			const float mark = atBench ? m_Game.CarveMark() : m_Game.ForgeMark(), window = atBench ? m_Content.Carpentry.Window : m_Content.Village.Window;
			const float wide = 170.0f * s, y0 = c.y + 30.0f * s, tall = 12.0f * s, x0 = c.x - 0.5f * wide, x = x0 + wide * mark;
			const bool on = std::fabs(mark - 0.5f) <= window, rest = (atBench ? m_Game.Carpentry.Wait : m_Game.Village.Wait) > 0.0f;
			dl->AddRectFilled({ x0 - 3.0f * s, y0 - 3.0f * s }, { x0 + wide + 3.0f * s, y0 + tall + 3.0f * s }, Rgba(8, 26, 34, 190), 4.0f * s);
			dl->AddRectFilled({ c.x - wide * window, y0 }, { c.x + wide * window, y0 + tall }, rest ? Rgba(150, 120, 60, 150) : on ? Rgba(255, 226, 130) : Holo::Amber, 2.0f * s);
			dl->AddRectFilled({ x - 2.0f * s, y0 - 4.0f * s }, { x + 2.0f * s, y0 + tall + 4.0f * s }, rest ? Rgba(150, 190, 200, 160) : Rgba(240, 252, 255), 1.0f * s);
		}
		if (m_WeakAt.What == Target::Kind::None || m_WeakAt.What != m_Target.What || m_WeakAt.Index != m_Target.Index) return;
		ImVec2 at;
		if (!m_Holo.World(m_WeakAt.Point, at) || at.x < 0.0f || at.y < 0.0f || at.x > w || at.y > h) return;
		const bool on = OnWeakSpot(m_Target);
		const float born = std::clamp((m_Time - m_WeakSeen) / 0.2f, 0.0f, 1.0f), r = (11.0f + 2.0f * std::sin(m_Time * 7.0f) + 16.0f * (1.0f - born)) * s;
		const ImU32 colour = on ? Rgba(255, 236, 150) : Rgba(255, 150, 60);
		const ImVec2 d[4] = { { at.x, at.y - r }, { at.x + r, at.y }, { at.x, at.y + r }, { at.x - r, at.y } };
		dl->AddPolyline(d, 4, Rgba(30, 14, 4, 170), ImDrawFlags_Closed, 5.0f * s);
		dl->AddPolyline(d, 4, colour, ImDrawFlags_Closed, 2.4f * s);
		dl->AddCircleFilled(at, (on ? 4.0f : 2.8f) * s, colour, 12);
	}

	// The skills open so far, left of the tools: the key, the name, the wait emptying the box and its seconds; at work, lit with what is left.
	void DrawSkills(ImDrawList* dl, float right, float bottom)
	{
		const Game& g = m_Game;
		int open = 0;
		for (const SkillDef& k : m_Content.Hand.Skills) open += g.SkillOpen(k.Id);
		if (open == 0) return;
		// (a narrow window: smaller, so they never lie on the map)
		const float s = m_UiScale, gap = 8.0f * s, box = std::clamp((right - 160.0f * s) / static_cast<float>(open) - gap, 40.0f * s, 54.0f * s);
		float x = right - static_cast<float>(open) * (box + gap) + gap;
		const float y = bottom - box;
		HoloPlane pane;
		pane.Pivot = { right, bottom };
		pane.Pitch = 0.62f;
		pane.Yaw = 0.3f;
		pane.Near = 14.0f * s;
		m_Holo.Begin(dl, pane, 4);
		for (const SkillDef& k : m_Content.Hand.Skills)
		{
			if (!g.SkillOpen(k.Id)) continue;
			const float wait = g.SkillWait(k.Id), left = g.SkillLeft(k.Id);
			const ImVec2 a(x, y), b(x + box, y + box);
			const bool ready = wait <= 0.0f;
			m_Holo.Glass(dl, a, b, left > 0.0f || ready ? Holo::Amber : Rgba(110, 176, 190), ready || left > 0.0f ? 0.95f : 0.65f);
			const float full = left > 0.0f ? left / k.Seconds : ready ? 0.0f : 1.0f - (k.Cooldown - k.Seconds > 0.0f ? wait / (k.Cooldown - k.Seconds) : 0.0f);
			if (full > 0.0f) dl->AddRectFilled({ a.x, b.y - box * std::clamp(full, 0.0f, 1.0f) }, b, Holo::Fade(left > 0.0f ? Holo::Amber : Holo::Cyan, left > 0.0f ? 0.3f : 0.13f));
			const std::string name = m_Lang.Name("skill", k.Id, k.Id), number = m_Lang.Num(std::ceil(left > 0.0f ? left : wait), 0);
			m_Holo.Label(dl, { a.x + 6.0f * s, a.y + 3.0f * s }, ready || left > 0.0f ? Holo::Amber : Holo::Dim, KeyOf(k.Id.c_str()).c_str());
			if (!ready) m_Holo.Label(dl, { b.x - 6.0f * s - ImGui::CalcTextSize(number.c_str()).x, a.y + 3.0f * s }, left > 0.0f ? Holo::Text : Holo::Dim, number.c_str());
			const float size = ImGui::GetFontSize() * 0.9f * std::min(1.0f, 1.08f * box / (54.0f * s)), wrap = box - 5.0f * s;
			const ImVec2 ns = ImGui::GetFont()->CalcTextSizeA(size, 1e9f, wrap, name.c_str());
			dl->AddText(ImGui::GetFont(), size, { a.x + 0.5f * (box - std::min(ns.x, wrap)), b.y - ns.y - 5.0f * s }, ready || left > 0.0f ? Holo::Text : Holo::Dim, name.c_str(), nullptr, wrap);
			x += box + gap;
		}
		m_Holo.End();
	}

	// The tool slots, bottom centre (the director 2026-12-22, as in other incremental games): a box per tool owned in hands.json's order,
	// its key and its name, the active one lit (and flashing for a moment when it changes), its damage under it.
	void DrawSlots(ImDrawList* dl, float w, float h)
	{
		const float s = m_UiScale;
		const std::vector<std::string> slots = m_Game.Slots();
		const int active = m_Game.ActiveSlot();
		const float box = 62.0f * s, gap = 10.0f * s;
		const float total = static_cast<float>(slots.size()) * box + static_cast<float>(slots.size() > 0 ? slots.size() - 1 : 0) * gap;
		float x = (w - total) * 0.5f;
		const float y = h - box - (m_Game.Riding() ? 40.0f : 24.0f) * s;   // (over the wagon's keys)
		const float flash = std::clamp(1.0f - (m_Time - m_SlotChanged) / 0.4f, 0.0f, 1.0f);
		DrawLoad(dl, x + total + 18.0f * s, y + box, s);
		DrawSkills(dl, x - 26.0f * s, y + box);
		for (size_t i = 0; i < slots.size() && i < 9; ++i)
		{
			// a console's keys: each a pane of its own, leaning back, round the hand; the one in the hand comes forward
			const bool on = static_cast<int>(i) == active;
			const float k = static_cast<float>(i) - 0.5f * static_cast<float>(std::min<size_t>(slots.size(), 9) - 1);
			const ImVec2 a(x, y), b(x + box, y + box);
			HoloPlane pane;
			pane.Pivot = { x + 0.5f * box, y + box };
			pane.Pitch = 0.62f;
			pane.Yaw = -0.11f * k;
			pane.Near = (on ? 62.0f + 30.0f * flash : 14.0f + 5.0f * std::fabs(k)) * s;
			m_Holo.Begin(dl, pane, 4 + static_cast<int>(i) / 3);
			m_Holo.Glass(dl, a, b, on ? Holo::Cyan : Rgba(110, 176, 190), on ? 1.0f : 0.72f);
			if (on) dl->AddRectFilled(a, b, Holo::Fade(Holo::Cyan, 0.14f + 0.4f * flash));
			// the name, in up to two lines that fit the box
			const std::string name = ToolName(slots[i]);
			const float wrap = box - 8.0f * s;
			const ImVec2 ns = ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), 1e9f, wrap, name.c_str());
			dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), { a.x + (box - std::min(ns.x, wrap)) * 0.5f, a.y + box * 0.5f - ns.y * 0.5f + 5.0f * s },
				on ? Holo::Text : Holo::Dim, name.c_str(), nullptr, wrap);
			m_Holo.Lift(26.0f);
			m_Holo.Label(dl, { a.x + 7.0f * s, a.y + 3.0f * s }, on ? Holo::Amber : Holo::Dim, std::to_string(i + 1).c_str());
			m_Holo.End();
			x += box + gap;
		}
		if (!slots.empty())
		{
			// the active tool's damage, over the bar
			std::string dmg = ToolName(m_Game.Me().ToolId) + ": " + m_Lang.Text("wood {0}, stone {1} a strike", m_Lang.Num(m_Game.Stats().On("wood"), 1), m_Lang.Num(m_Game.Stats().On("stone"), 1));
			const float changed = m_Time - m_SlotChanged;
			const bool told = changed >= 0.0f && changed < kToolTold;   // just taken: how much it multiplies on what one looks at
			if (told) dmg = ToolMultiplier();
			if (m_Game.HeldTool().Role == "reap") dmg = m_Lang.Text("{0}: esparto and ripe beds", ToolName(m_Game.Me().ToolId));
			if (m_Game.HeldTool().Role == "fish") dmg = m_Game.Me().Rod.Phase != FishingPhase::None || m_Target.What == Target::Kind::Water ? "" : m_Lang.Text("{0}: look at the water and click", ToolName(m_Game.Me().ToolId));
			ImFont* font = told && m_FontBig ? m_FontBig : ImGui::GetFont();
			const float size = font->FontSize * (told ? 1.0f + 0.25f * flash : 1.0f);
			const ImVec2 ds = font->CalcTextSizeA(size, 1e9f, 0.0f, dmg.c_str());
			HoloPlane pane;
			pane.Pivot = { 0.5f * w, y };
			pane.Pitch = 0.4f;
			pane.Near = 20.0f * s;
			m_Holo.Begin(dl, pane, 5);
			m_Holo.Label(dl, { (w - ds.x) * 0.5f, y - ds.y - 16.0f * s }, told ? Holo::Fade(Holo::Amber, (kToolTold - changed) / 0.4f) : Holo::Cyan, dmg.c_str(), font, size);
			m_Holo.End();
		}
	}

	static std::string Pct(float v) { return std::to_string(static_cast<int>(std::lround(v * 100.0f))); }

	// A percentage with up to one decimal ("0,5"), for the small chances (Comprador generoso).
	std::string PctFine(float v) const
	{
		const float p = v * 100.0f;
		return m_Lang.Num(p, std::fabs(p - std::round(p)) < 0.05f ? 0 : 1);
	}

	// What a node's next level changes, in the unit that matters, as "label now -> next" (economia-progresion-v3.md 4: "pine: 2 -> 1
	// strike", "running: 6.2 -> 6.4 m/s", "plank: 30 -> 31.5 coins"). The values are Game::StatsWith's, now and with one level more;
	// once maxed, the value alone.
	std::string NodeEffect(const Perk& p, bool maxed) const
	{
		const HandStats now = m_Game.Stats(), next = m_Game.StatsWith(p.Id, 1);
		const Hands& hand = m_Content.Hand;
		const std::string arrow = " -> ";
		const auto pair = [&](const std::string& a, const std::string& b, const std::string& unit = "")
		{
			const std::string u = unit.empty() ? "" : " " + unit;
			return maxed ? a + u : a + arrow + b + u;
		};
		const auto num = [&](float a, float b, int d, const std::string& unit = "") { return pair(m_Lang.Num(a, d), m_Lang.Num(b, d), unit); };
		const auto pct = [&](float a, float b) { return pair(PctFine(a), PctFine(b), "%"); };
		const auto price = [&](const char* res) { const auto it = m_Content.Econ.SalePrices.find(res); return it == m_Content.Econ.SalePrices.end() ? 0.0f : static_cast<float>(it->second); };
		const auto& e = p.Effects;
		if (e.count("damage"))
		{
			// the damage of every strike, and what it means on a pine with the tool in hand
			std::string out = m_Lang.Text("Damage") + " " + num(now.On("wood"), next.On("wood"), 1);
			const int a = m_Game.StrikesToFell("pine", now), b = m_Game.StrikesToFell("pine", next);
			if (a != b && !maxed) out += "  " + m_Lang.Text("pine {0} strikes", std::to_string(a) + arrow + std::to_string(b));
			return out;
		}
		if (e.count("speed")) return m_Lang.Text("A strike every") + " " + num(now.Interval, next.Interval, 2, "s");
		if (e.count("crit")) return m_Lang.Text("Critical (x{0})", m_Lang.Num(now.CritPower, 1)) + " " + pct(now.Crit, next.Crit);
		if (e.count("critPower")) return m_Lang.Text("Critical") + " " + pair("x" + m_Lang.Num(now.CritPower, 1), "x" + m_Lang.Num(next.CritPower, 1));
		if (e.count("fortune")) return m_Lang.Text("Fortune strike (x{0})", m_Lang.Num(hand.FortuneMultiplier, 0)) + " " + pct(now.Fortune, next.Fortune);
		if (e.count("golden")) return m_Lang.Text("Golden (x{0})", m_Lang.Num(hand.GoldenMultiplier, 0)) + " " + pct(now.Golden, next.Golden);
		if (e.count("walk")) return m_Lang.Text("Running") + " " + num(now.Run, next.Run, 1, "m/s");
		if (e.count("carry") || e.count("carryFree")) return m_Lang.Text("With a load") + " " + num(now.Carry, next.Carry, 1, "m/s");
		if (e.count("load")) return m_Lang.Text("Load") + " " + pair(std::to_string(now.Load), std::to_string(next.Load)) + "  (" +
			m_Lang.Text("{0} logs", maxed ? std::to_string(now.CarryLog) : std::to_string(now.CarryLog) + arrow + std::to_string(next.CarryLog)) + ")";
		if (e.count("sale")) return m_Lang.Text("Plank") + " " + num(price("plank") * now.Sale, price("plank") * next.Sale, 1, ResourceName("coin", 2));
		if (e.count("saleLucky")) return m_Lang.Text("Sold x{0}", m_Lang.Num(hand.SaleLuckyMultiplier, 0)) + " " + pct(now.SaleLucky, next.SaleLucky);
		if (e.count("saleJackpot")) return m_Lang.Text("Sold x{0}", m_Lang.Num(hand.SaleJackpotMultiplier, 0)) + " " + pct(now.SaleJackpot, next.SaleJackpot);
		if (e.count("botGather")) return m_Lang.Text("Pace") + " " + pair("+" + Pct(now.BotGather - 1.0f) + " %", "+" + Pct(next.BotGather - 1.0f) + " %") + "  " +
			m_Lang.Text("a log picked in {0} s", maxed ? m_Lang.Num(hand.PickSeconds / now.BotGather, 2) : m_Lang.Num(hand.PickSeconds / now.BotGather, 2) + arrow + m_Lang.Num(hand.PickSeconds / next.BotGather, 2));
		if (e.count("botDamage")) return m_Lang.Text("Feller damage") + " " + num(now.BotDamage, next.BotDamage, 2);
		if (e.count("botSpeed")) return m_Lang.Text("Speed") + " " + num(now.BotSpeed, next.BotSpeed, 1, "m/s");
		if (e.count("botCarry")) return m_Lang.Text("Logs a trip") + " " + pair(std::to_string(now.BotCarry), std::to_string(next.BotCarry));
		if (e.count("botCharge")) return m_Lang.Text("A charge") + " " + num(now.BotRecharge, next.BotRecharge, 1, "s");
		if (e.count("botSaw"))
		{
			const float a = hand.SawSeconds / (now.BotGather * now.BotSaw), b = hand.SawSeconds / (next.BotGather * next.BotSaw);
			return m_Lang.Text("A log sawn in") + " " + num(a, b, 1, "s");
		}
		const auto cap = [&](int a, int b) { return m_Lang.Text("Cap") + " " + pair(std::to_string(a), std::to_string(b)); };
		if (e.count("capPorter")) return cap(now.CapPorter, next.CapPorter);
		if (e.count("capMason")) return cap(now.CapMason, next.CapMason);
		if (e.count("capFeller")) return cap(now.CapFeller, next.CapFeller);
		return "";
	}

	// What a node waits for, in the player's words ("" nothing): the node of its branch at its level, then the goal or hito.
	std::string NodeNeeds(const Perk& p, const PerkOffer& o) const
	{
		if (o.NeedsParent) return m_Lang.Text("Needs: {0} {1}", m_Lang.Name("perk", p.Requires, p.Requires), p.RequiresLevel);
		if (!o.Gate.empty())
			return m_Lang.Text("Needs: {0}", m_Content.Econ.FindGoal(o.Gate) ? m_Lang.Name("goal", o.Gate, o.Gate) : m_Lang.Name("hito", o.Gate, o.Gate));
		return "";
	}

	// The colour of a group of the tree (the art book's terracotta, sea and ochre).
	static ImU32 GroupColour(const std::string& group, int alpha = 255)
	{
		if (group == "trade") return Rgba(255, 190, 92, alpha);
		if (group == "bots") return Rgba(104, 228, 242, alpha);
		return Rgba(150, 236, 170, alpha);
	}

	bool CanCraftSomewhere(const std::string& tool) const
	{
		for (size_t i = 0; i < m_Game.Sites.size(); ++i)
			if (m_Game.CanCraft(tool, static_cast<int>(i))) return true;
		return false;
	}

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
			AddFloater(m_Lang.Text("Workbench placed: [E] opens its menu, [B] moves it"), Holo::Amber, true);
			PlaySound("step_wood", 0.7f, 1.0f);
			m_Placing = -1;
		}
		if (input.IsMouseDown(GB::MouseButton::Right)) m_Placing = -1;
		m_LmbWasDown = lmb;
	}

	// The pause menu's climbing tuning (the director 2026-12-22: "ajustar la altura de verticalidad para las cuestas"): hands.json controller's
	// step, jump step, slope and jump speed, live on the player's body; Save rewrites that line of hands.json (the rest of the file as it is),
	// and the line is shown to copy by hand.
	// ---- what the game costs, to files (Telemetry.h; README "Medir el rendimiento")

	bool ReadTour(const GB::LaunchOptions& options)
	{
		m_TourFolder = options.GetValue("bench");
		if (m_TourFolder.empty() && !options.HasFlag("bench")) return true;
		if (const std::string error = m_Tour.Load(m_ContentDir + "/bench.json"); !error.empty()) { GB_CLIENT_ERROR("Incremental: {}", error); return false; }
		if (const std::string seconds = options.GetValue("bench-seconds"); !seconds.empty()) m_Tour.Measure = std::max(static_cast<float>(std::atof(seconds.c_str())), 0.0f);
		if (const std::string only = "," + options.GetValue("bench-only") + ","; only.size() > 2)
		{
			const auto keep = [&](auto& all)
			{
				const auto named = [&](const auto& one) { return only.find("," + one.Id + ",") != std::string::npos; };
				if (std::any_of(all.begin(), all.end(), named)) all.erase(std::remove_if(all.begin(), all.end(), [&](const auto& one) { return !named(one); }), all.end());
			};
			keep(m_Tour.Views);
			keep(m_Tour.Variants);
		}
		m_Settings = m_Tour.Variants.front().Picture;
		return true;
	}

	void StartTelemetry()
	{
		if (m_Telemetry.On()) return;
		const bool tour = !m_Tour.Variants.empty();
		std::string folder = tour ? m_TourFolder : Options().GetValue("telemetry");
		if (folder.empty()) folder = TelemetryFolder(tour);
		const Computer pc = ThisComputer();
		const GB::RHI::DeviceInfo gpu = GB::RHI::GetDevice().Info();
		const GB::RHI::DeviceMemory video = GB::RHI::GetDevice().Memory();
		const GLFWvidmode* screen = glfwGetPrimaryMonitor() ? glfwGetVideoMode(glfwGetPrimaryMonitor()) : nullptr;
		std::string flags;
		for (const char* flag : { "savings", "relief", "hour", "state", "day-speed", "quality", "grass" })
			if (const std::string value = Options().GetValue(flag); !value.empty()) flags += std::string(flag) + "=" + value + " ";
		for (const char* flag : { "nomist", "nolamps", "nobounce", "nohud" }) if (Options().HasFlag(flag)) flags += std::string(flag) + " ";
#ifdef NDEBUG
		const bool optimised = true;
#else
		const bool optimised = false;
#endif
		// (the picture is written as JSON by its own function: the rest is put round it)
		const auto text = [](std::string s) { for (char& c : s) if (c == '"' || c == '\\' || static_cast<unsigned char>(c) < 32) c = ' '; return '"' + s + '"'; };
		std::string about = "{\n\"format\": 1,\n\"kind\": " + text(tour ? "tour" : "play") + ",\n\"built\": " + text(__DATE__) + ",\n\"optimised\": " + (optimised ? "true" : "false") +
			",\n\"gpu\": " + text(gpu.Renderer) + ",\n\"gpu_vendor\": " + text(gpu.Vendor) + ",\n\"driver\": " + text(gpu.Version) + ",\n\"vram_mb\": " + std::to_string(video.TotalMB) +
			",\n\"cpu\": " + text(pc.Cpu) + ",\n\"threads\": " + std::to_string(pc.Threads) + ",\n\"ram_mb\": " + std::to_string(pc.MemoryMB) + ",\n\"system\": " + text(pc.System) +
			",\n\"window\": [" + std::to_string(GetWindow()->GetWidth()) + ", " + std::to_string(GetWindow()->GetHeight()) + "],\n\"screen_hz\": " + std::to_string(screen ? screen->refreshRate : 0) +
			",\n\"flags\": " + text(flags) + ",\n\"settings\": " + PictureJson(m_Settings) + "\n}";
		std::string error;
		if (!m_Telemetry.Start(folder, about, &error)) { GB_CLIENT_ERROR("Incremental: {} ({})", error, folder); return; }
		m_TelemetryBegan = Clock::now();
		m_MemoryNext = 0.0;
		m_Marks = 0;
		m_PlaceWas.clear();
		m_TexturesMade = GB::TextureCompression::GetStats().Made;
		m_LogSink = GB::Log::AddSink([this](GB::Log::Channel, GB::Log::Level level, std::string_view line)
		{
			if (level >= GB::Log::Level::Info) m_Telemetry.Line((level >= GB::Log::Level::Error ? "ERROR " : level == GB::Log::Level::Warn ? "WARN " : "") + std::string(line));
		});
		GB_CLIENT_INFO("Incremental: measuring, into {}", folder);
	}

	void StopTelemetry()
	{
		if (!m_Telemetry.On()) return;
		GB::Log::RemoveSink(m_LogSink);
		m_Telemetry.Stop();
		GB_CLIENT_INFO("Incremental: measured {} frames ({} slow ones): {}", m_Telemetry.Last().Frames, m_Telemetry.Last().Slow, m_Telemetry.Folder());
	}

	// Where on the island something is: the deepest of the zones it is in, or the nearest (the small shelves of the paths do not count).
	std::string PlaceAt(glm::vec2 plan) const
	{
		const Zone* best = nullptr;
		float most = -1e9f;
		for (const Zone& z : m_Content.Island.Zones)
		{
			if (z.Id.rfind("rellano", 0) == 0 || z.Id.rfind("pretil", 0) == 0) continue;
			const float in = z.Inside(plan);
			if (in > most) { most = in; best = &z; }
		}
		return best ? best->Id : "";
	}

	static float Since(Clock::time_point then) { return std::chrono::duration<float, std::milli>(Clock::now() - then).count(); }

	void RenderMeasured(const GB::Scene& scene, const GB::Camera& camera, Clock::time_point begun)
	{
		m_CostPrepare = Since(begun);
		const Clock::time_point then = Clock::now();
		m_Renderer->Render(scene, camera, m_Small.get());
		m_CostRender = Since(then);
	}

	// The frame that has just ended, to the files. Called as the next begins.
	void RecordFrame()
	{
		if (!m_Telemetry.On()) return;
		const bool f9 = BoundInput(GetInput(), m_Keys).IsKeyDown(GB::Key::F9);
		if (f9 && !m_F9WasDown)
		{
			const std::string name = "mark_" + std::to_string(++m_Marks) + ".png";
			m_Telemetry.Event("mark", name);
			CaptureFrame((std::filesystem::path(m_Telemetry.Folder()) / name).string());
			PlaySfx("ui", 0.4f);
		}
		m_F9WasDown = f9;
		const FrameTimes& took = LastFrame();
		const GB::RenderStats& rs = m_Renderer->GetStats();
		if (took.Whole <= 0.0f || rs.Frame == 0) return;
		const double now = std::chrono::duration<double>(Clock::now() - m_TelemetryBegan).count();
		if (now >= m_MemoryNext)
		{
			m_MemoryNext = now + 2.0;
			m_MemorySeen = ProcessMemoryMB();
			m_VideoSeen = GB::RHI::GetDevice().Memory();
		}
		if (const int made = GB::TextureCompression::GetStats().Made; made != m_TexturesMade) { m_Telemetry.Event("textures", std::to_string(made - m_TexturesMade)); m_TexturesMade = made; }

		TelemetryFrame f;
		f.Id = rs.Frame;
		f.Time = now;
		const glm::vec3 eye = EyePosition();
		const glm::vec2 plan = WorldToPlan(eye.x, eye.z);
		if (!m_Tour.Variants.empty()) { f.Place = TourView().Id; f.Variant = m_Tour.Variants[m_TourAt / m_Tour.Views.size()].Id; }
		else f.Place = m_Title ? "menu" : m_ArrivalClock >= 0.0f ? "arrival" : InMine() ? "mine" : PlaceAt(plan);
		if (f.Place != m_PlaceWas) { m_Telemetry.Event("place", f.Place); m_PlaceWas = f.Place; }
		if (m_Paused || m_Panel) m_Telemetry.Event(m_Paused ? "paused" : "panel");
		using S = Stat;
		f[S::Whole] = took.Whole; f[S::Events] = took.Events; f[S::Update] = took.Update; f[S::Swap] = took.Swap;
		f[S::Prepare] = m_CostPrepare; f[S::Render] = m_CostRender; f[S::Interface] = m_CostInterface;
		f[S::Cull] = rs.CpuCullMs; f[S::ShadowSend] = rs.CpuShadowMs; f[S::ObjectSend] = rs.CpuObjectsMs - rs.CpuCullMs;
		const auto count = [](auto n) { return static_cast<float>(n); };
		f[S::Calls] = count(rs.DrawCalls); f[S::ShadowCalls] = count(rs.ShadowCalls); f[S::SceneCalls] = count(rs.SceneCalls); f[S::GrassCalls] = count(rs.GrassCalls);
		f[S::Triangles] = 0.001f * count(rs.Triangles); f[S::ShadowTriangles] = 0.001f * count(rs.ShadowTriangles); f[S::SceneTriangles] = 0.001f * count(rs.SceneTriangles);
		f[S::GrassTriangles] = 0.001f * count(rs.GrassTriangles); f[S::WaterTriangles] = 0.001f * count(rs.WaterTriangles);
		const GB::Scene& scene = InMine() ? m_Mine.Scene() : m_Scene;
		f[S::Objects] = count(scene.Objects.size()); f[S::Drawn] = count(rs.ObjectsDrawn); f[S::Casters] = count(rs.ShadowCasters); f[S::Redrawn] = count(rs.ShadowsRedrawn);
		f[S::Lamps] = count(scene.PointLights.size()); f[S::Uploaded] = count((rs.Submit.UploadBytes + rs.Submit.RingBytes + rs.Submit.CompressedBytes) / 1024); f[S::Particles] = count(m_Fx.Live());
		const float share = std::clamp(m_Settings.RenderScale, 0.5f, 1.0f);
		f[S::Pixels] = 1e-6f * share * share * count(GetWindow()->GetWidth()) * count(GetWindow()->GetHeight());
		f[S::Hour] = HourNow(); f[S::PlanX] = plan.x; f[S::PlanY] = plan.y; f[S::High] = eye.y; f[S::Yaw] = glm::degrees(m_Yaw);
		f[S::Memory] = m_MemorySeen;
		if (m_VideoSeen.UsedMB > 0) { f[S::VideoMemory] = count(m_VideoSeen.UsedMB); f[S::Evicted] = count(m_VideoSeen.Evicted); }
		m_Telemetry.Push(f);
		for (const GB::GpuTimes& g : m_Renderer->GpuTimesRead())
			m_Telemetry.Gpu(g.GpuFrame, { { S::Gpu, g.GpuTotalMs }, { S::GpuSun, g.GpuShadowMs - g.GpuLampShadowMs }, { S::GpuLamps, g.GpuLampShadowMs }, { S::GpuAirFill, g.GpuAirFillMs }, { S::GpuSky, g.GpuSkyMs },
				{ S::GpuPlain, g.GpuPlainMs }, { S::GpuFoliage, g.GpuFoliageMs }, { S::GpuGround, g.GpuGroundMs }, { S::GpuCrystal, g.GpuCrystalMs }, { S::GpuGrass, g.GpuGrassMs }, { S::GpuWater, g.GpuWaterMs }, { S::GpuGlass, g.GpuTranslucentMs }, { S::GpuParticles, g.GpuParticlesMs },
				{ S::GpuResolve, g.GpuResolveMs }, { S::GpuAir, g.GpuAirMs }, { S::GpuShafts, g.GpuShaftsMs }, { S::GpuBloom, g.GpuBloomMs }, { S::GpuCorners, g.GpuSsaoMs }, { S::GpuComposite, g.GpuCompositeMs } });
		m_HudClock.Read([&](uint64_t frame, float ms) { m_Telemetry.Gpu(frame, { { S::GpuInterface, ms } }); });
	}

	const Tour::View& TourView() const { return m_Tour.Views[m_TourAt % m_Tour.Views.size()]; }

	// The tour, a frame on: each view of each variant is let settle, then counted while the camera sways as somebody's who looks round.
	void StepTour()
	{
		const size_t views = m_Tour.Views.size();
		if (m_TourFrames >= 0)
		{
			const float first = m_TourAt % views == 0 ? 1.5f : 0.0f;   // (another picture: its maps are made)
			const float t = 0.001f * Since(m_TourSince) - m_Tour.Settle - first;
			if (t < 0.0f || m_TourFrames < 4) m_Telemetry.Drop();
			++m_TourFrames;
			const Tour::View& view = TourView();
			const float sway = std::sin(1.6f * t);
			m_Yaw = glm::radians(view.Camera[3] + 14.0f * sway);
			m_FixedPos = glm::vec3(view.Camera[0], view.Camera[1], view.Camera[2]) + 0.6f * sway * glm::vec3(std::cos(glm::radians(view.Camera[3])), 0.0f, -std::sin(glm::radians(view.Camera[3])));
			m_ShadowCenter = m_FixedPos;
			if (t < m_Tour.Measure || m_TourFrames < 12) return;
			m_Telemetry.Flush();
			++m_TourAt;
			m_TourFrames = -1;
			if (m_TourAt >= views * m_Tour.Variants.size()) { m_Telemetry.Event("end"); std::printf("tour: %s\n", m_Telemetry.Folder().c_str()); StopTelemetry(); Close(); return; }
		}
		m_Telemetry.Drop();
		if (m_TourAt % views == 0)
		{
			const Settings was = m_Settings;
			m_Settings = m_Tour.Variants[m_TourAt / views].Picture;
			SettingsChanged(was);
			GB_CLIENT_INFO("Incremental: tour {}/{}: {}", m_TourAt / views + 1, m_Tour.Variants.size(), m_Tour.Variants[m_TourAt / views].Id);
		}
		const Tour::View& view = TourView();
		m_FixedCamera = true;
		m_FixedPos = { view.Camera[0], view.Camera[1], view.Camera[2] };
		m_ShadowCenter = m_FixedPos;
		m_Yaw = glm::radians(view.Camera[3]);
		m_Pitch = glm::radians(view.Camera[4]);
		m_FixedHour = view.Hour;
		m_TourFrames = 0;
		m_TourSince = Clock::now();
	}

	// That it is being measured, small in a corner, with the last second's numbers.
	void DrawMeasuring(float w, float h)
	{
		(void)w;
		if (!m_Telemetry.On() || !m_Tour.Variants.empty()) return;
		const Telemetry::Summary& now = m_Telemetry.Last();
		char text[96];
		std::snprintf(text, sizeof(text), "%s  %.0f fps  GPU %.1f  CPU %.1f ms  F9", m_Lang.Text("Measuring").c_str(), static_cast<double>(now.Fps), static_cast<double>(now.Gpu), static_cast<double>(now.Cpu));
		const float s = m_UiScale;
		ImDrawList* dl = ImGui::GetForegroundDrawList();
		dl->AddCircleFilled({ 12.0f * s, h - 10.0f * s }, 3.0f * s, Holo::Amber);
		m_Holo.Label(dl, { 20.0f * s, h - 17.0f * s }, Holo::Dim, text, nullptr, 11.0f * s);
	}

	void DrawClimbTuning(float w, float h)
	{
		(void)h;
		const float s = m_UiScale;
		const float pw = 280.0f * s, ph = 350.0f * s, pad = 14.0f * s;
		ImGui::SetNextWindowPos({ w - pw - pad, pad });   // the right edge: clear of "Paused", the goal, the steps and the tool bar
		ImGui::SetNextWindowSize({ pw, ph });
		ImGui::Begin("##climb", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings);
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const ImVec2 p0 = ImGui::GetWindowPos();
		dl->AddRectFilled(p0, { p0.x + pw, p0.y + ph }, Rgba(6, 26, 38, 205), 4.0f * s);
		dl->AddRect(p0, { p0.x + pw, p0.y + ph }, Holo::Fade(Holo::Cyan, 0.5f), 4.0f * s);
		const std::pair<ImGuiCol, ImU32> light[] = { { ImGuiCol_FrameBg, Rgba(12, 52, 68, 200) }, { ImGuiCol_FrameBgHovered, Rgba(20, 76, 96, 220) }, { ImGuiCol_FrameBgActive, Rgba(20, 76, 96, 240) },
			{ ImGuiCol_SliderGrab, Holo::Cyan }, { ImGuiCol_SliderGrabActive, Holo::Amber }, { ImGuiCol_Button, Rgba(16, 72, 92, 230) }, { ImGuiCol_ButtonHovered, Rgba(28, 104, 128, 240) },
			{ ImGuiCol_ButtonActive, Rgba(40, 132, 156, 250) }, { ImGuiCol_Text, Holo::Text }, { ImGuiCol_TextDisabled, Holo::Dim } };
		for (const auto& [slot, colour] : light) ImGui::PushStyleColor(slot, colour);
		ImGui::PushTextWrapPos(pw - pad);
		ImGui::SetCursorPos({ pad, pad });
		ImGui::TextUnformatted(m_Lang.Text("Climbing (hands.json controller)").c_str());
		Hands::ControllerDef& c = m_Content.Hand.Controller;
		bool changed = false, released = false;
		auto slider = [&](const char* label, const char* id, float* v, float lo, float hi, const char* format)
		{
			ImGui::SetCursorPosX(pad);
			ImGui::TextDisabled("%s", m_Lang.Text(label).c_str());
			ImGui::SetCursorPosX(pad);
			ImGui::PushItemWidth(pw - 2.0f * pad);
			changed |= ImGui::SliderFloat(id, v, lo, hi, format);
			released |= ImGui::IsItemDeactivatedAfterEdit();
			ImGui::PopItemWidth();
		};
		slider("Step (m)", "##step", &c.StepHeight, 0.1f, 1.0f, "%.2f");
		slider("Jump step (m)", "##jumpstep", &c.JumpStepHeight, 0.1f, 2.0f, "%.2f");
		const std::string slopeFormat = "%.2f (" + std::to_string(static_cast<int>(std::lround(glm::degrees(std::atan(c.MaxSlope))))) + m_Lang.Text(" degrees") + ")";
		slider("Slope (rise / run)", "##slope", &c.MaxSlope, 0.3f, 2.0f, slopeFormat.c_str());
		slider("Jump speed (m/s)", "##jumpspeed", &c.JumpSpeed, 3.0f, Hands::kMaxJumpSpeed, "%.2f");
		c.JumpStepHeight = std::max(c.JumpStepHeight, c.StepHeight);
		if (changed)
		{
			PlayerBody(m_Player.Config, c, m_Solo.empty());
			m_ClimbSaved.clear();
		}
		if (released && !m_SettingsPath.empty())   // remembered in settings.json (Settings.Controller) when a slider is let go
		{
			m_Settings.Controller["stepHeight"] = c.StepHeight;
			m_Settings.Controller["jumpStepHeight"] = c.JumpStepHeight;
			m_Settings.Controller["maxSlope"] = c.MaxSlope;
			m_Settings.Controller["jumpSpeed"] = c.JumpSpeed;
			StoreSettings();
		}
		// what the jump reaches: the feet's rise and 0.3 m more (CharacterController), capped by the jump step
		const float rise = c.JumpSpeed * c.JumpSpeed / (2.0f * m_Player.Config.Gravity);
		ImGui::SetCursorPosX(pad);
		// (two short lines, not wrapped: the wrap splits a number at its decimal comma)
		ImGui::TextUnformatted(m_Lang.Text("The jump lifts the feet {0} m", m_Lang.Num(rise, 2)).c_str());
		ImGui::SetCursorPosX(pad);
		ImGui::TextUnformatted(m_Lang.Text("and gets onto {0} m", m_Lang.Num(std::min(rise + 0.3f, c.JumpStepHeight), 2)).c_str());
		ImGui::SetCursorPosX(pad);
		ImGui::TextWrapped("%s", ControllerLine(c).c_str());
		ImGui::SetCursorPosX(pad);
		if (ImGui::Button(m_Lang.Text("Save to hands.json").c_str(), { pw - 2.0f * pad, 30.0f * s }))
		{
			const std::string error = SaveControllerLine(m_ContentDir + "/hands.json", c);
			m_ClimbSaved = error.empty() ? m_Lang.Text("Saved") : error;
			if (error.empty()) GB_CLIENT_INFO("Incremental: saved {} in {}/hands.json", ControllerLine(c), m_ContentDir);
			else GB_CLIENT_ERROR("Incremental: {}", error);
		}
		if (!m_ClimbSaved.empty())
		{
			ImGui::SetCursorPosX(pad);
			ImGui::TextWrapped("%s", m_ClimbSaved.c_str());
		}
		ImGui::PopStyleColor(static_cast<int>(std::size(light)));
		ImGui::PopTextWrapPos();
		ImGui::End();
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
		m_Holo.Begin(dl, HandPane(w, h), 0, false);
		m_Holo.TakeMouse();
		m_Holo.Glass(dl, p0, { p0.x + pw, p0.y + ph }, Holo::Cyan, 1.2f);
		ImFont* big = m_FontBig ? m_FontBig : ImGui::GetFont();
		const SiteInstance& site = g.Sites[static_cast<size_t>(m_CraftSite)];
		dl->AddText(big, big->FontSize, { p0.x + 20.0f * s, p0.y + 16.0f * s }, Holo::Text, m_Lang.Name("goal", site.Target->Id, site.Target->Id).c_str());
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
			dl->AddText({ p0.x + 20.0f * s, y }, Holo::Text, what.c_str());
			const std::string queue = m_Lang.Text("In the queue: {0}   you have: {1}", line.Queued, g.Queueable(output));
			dl->AddText({ p0.x + 20.0f * s, y + 24.0f * s }, Holo::Dim, queue.c_str());
			// the progress of the piece being made
			const float bx = p0.x + 20.0f * s, bw = 260.0f * s, by = y + 50.0f * s;
			dl->AddRectFilled({ bx, by }, { bx + bw, by + 6.0f * s }, Rgba(255, 255, 255, 40), 3.0f * s);
			dl->AddRectFilled({ bx, by }, { bx + bw * line.Progress, by + 6.0f * s }, Holo::Amber, 3.0f * s);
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
		dl->AddText({ p0.x + 20.0f * s, p0.y + ph - 30.0f * s }, Holo::Dim, m_Lang.Text("It makes them alone while you work. The logs down the chutes go into the queue. E or Esc: close").c_str());
		m_Holo.End();
		ImGui::End();
	}

	// What a trade gives, in numbers (the director 2026-12-22: "qué ganas"): its pace from the stats now, the tree's levels included.
	std::string TradeGain(const std::string& kind) const
	{
		const Game& g = m_Game;
		const Hands& hand = m_Content.Hand;
		const HandStats st = g.Stats();
		if (kind == "porter")
			return m_Lang.Text("Takes the logs lying on the ground to the chute, the flume or the pile: {0} a trip at {1} m/s, a log picked up in {2} s",
				st.BotCarry, m_Lang.Num(st.BotSpeed, 1), m_Lang.Num(hand.PickSeconds / st.BotGather, 1));
		if (kind == "feller")
		{
			const NodeRule* pine = m_Content.Hand.FindNode("pine");
			const float strike = st.BotDamage * st.BotAxe * hand.BotWood;
			const float secs = pine && strike > 0.0f ? std::ceil(pine->Health / strike) * hand.BotInterval : 0.0f;
			return m_Lang.Text("Fells the pines alone: a pine in {0} s ({1} damage every {2} s); with no porter it carries its own logs, slowly",
				m_Lang.Num(secs, 0), m_Lang.Num(strike, 1), m_Lang.Num(hand.BotInterval, 1));
		}
		if (kind == "mason")
		{
			const NodeRule* rock = m_Content.Hand.FindNode("stone_rock");
			const float per = st.BotGather * hand.BotDamage;
			const float secs = rock && per > 0.0f ? rock->Health / per * hand.BotInterval : 0.0f;
			const int load = hand.BotCarry + hand.StonesPerLoad * (st.BotCarry - hand.BotCarry);
			return m_Lang.Text("Strikes the quarry's rock: a stone every {0} s, {1} a trip; to the house when a phase needs stone, else sold",
				m_Lang.Num(secs, 0), load);
		}
		if (kind == m_Content.Clay.Bot)
			return m_Lang.Text("Digs the clay of the vega, fires the kiln with prunings and sells the tiles: {0} clay a trip, {1} tiles a batch", g.PotterLoad(st), g.KilnMost());
		if (kind == hand.Garden.Gardener)
			return m_Lang.Text("Harvests the beds of the vega and sows them again with what you chose: {0} crops a trip to the box, and {1} of each kept at home for the kitchen", g.GardenerLoad(st), hand.Garden.GardenerKeep);
		if (kind == m_Content.Hours.LanternBot)
			return m_Lang.Text("Lights the {0} lanterns of the paths at dusk: with all of them the night pays +{1} % of the earnings",
				g.LanternsOpen(), PctFine(m_Content.Hours.LanternShare * static_cast<float>(g.LanternsOpen())));
		if (kind == "sawyer")
		{
			const Hands::Recipe* rc = g.ActiveRecipe(hand.CutOutput);
			const float secs = hand.SawSeconds / (st.BotGather * st.BotSaw);
			const int k = rc ? rc->PerInput : 0;
			const double coins = secs > 0.0f ? 60.0 / secs * k * g.ArrivalValue(hand.CutOutput) : 0.0;
			return m_Lang.Text("Saws the pile's logs at the bench: a log into {0} planks every {1} s, about {2} a minute at the box",
				k, m_Lang.Num(secs, 1), Big(coins) + " " + ResourceName("coin", 2));
		}
		return "";
	}

	// The Automation tab (economia-progresion-v3.md 5; decisiones 2026-12-22 5-8): a row per trade with how many of its cap, what one gives in
	// numbers, and the price of one more (x1.9 each), what opens it or which node of the tree raises its cap; the battery and the charger; and
	// the water saw's big wheel (section 6). A click on a row that can be bought buys it.
	// The works one can go for now (the open order of the first stretch).
	std::vector<int> WorksOpen() const
	{
		std::vector<int> out;
		for (size_t i = 0; i < m_Game.Sites.size(); ++i) if (m_Game.Sites[i].Target->Work && m_Game.SiteOpen(static_cast<int>(i))) out.push_back(static_cast<int>(i));
		for (size_t i = 0; i < m_Content.Econ.Works.size(); ++i) if (m_Game.WorkOpen(static_cast<int>(i))) out.push_back(static_cast<int>(m_Game.Sites.size() + i));
		return out;
	}
	static const char* PathIcon(const std::string& trade) { return trade == "wood" ? "strike" : trade == "stone" ? "mason" : trade == "bots" ? "porter" : "goal"; }
	static ImU32 PathColour(const std::string& trade, int alpha = 255) { return trade == "wood" ? Rgba(236, 172, 92, alpha) : trade == "stone" ? Rgba(198, 206, 214, alpha) : trade == "bots" ? Rgba(104, 214, 226, alpha) : Rgba(255, 214, 120, alpha); }

	// The board (the director 2026-12-26: "it feels scripted"): the player's trade, and every work open with its price and what it gives. A click
	// on one makes it the goal; it is paid at its place, and any other can be paid too.
	void DrawWorks(ImDrawList* dl, ImVec2 a, ImVec2 b, float s)
	{
		const Game& g = m_Game;
		const Economy& ec = m_Content.Econ;
		const ImVec2 mouse = ImGui::GetIO().MousePos;
		const bool click = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
		const float line = ImGui::GetTextLineHeight(), size = ImGui::GetFontSize(), small = 0.9f * size, gap = 12.0f * s;
		ImFont* big = m_FontBig ? m_FontBig : ImGui::GetFont();
		const auto inside = [&](ImVec2 p, ImVec2 q) { return mouse.x >= p.x && mouse.x <= q.x && mouse.y >= p.y && mouse.y <= q.y; };
		const auto lines = [&](const std::string& t, ImVec2 at, float wide, float font, ImU32 colour, int most) { int n = 0; for (const std::string& l : Wrapped(t, wide, font)) { if (n++ >= most) break; dl->AddText(ImGui::GetFont(), font, at, colour, l.c_str()); at.y += font + 2.0f * s; } return at.y; };
		float y = a.y;
		std::string pin, trade;
		if (g.TradeOpen())
		{
			const std::string head = m_Lang.Text("Your trade: its upgrades cost {0} % less", static_cast<int>(std::lround(ec.TradeDiscount * 100.0f))) + "  \xC2\xB7  " +
				m_Lang.Text(g.TradeId.empty() ? "choose one" : g.TradeChanged ? "sleep to change it again" : "it can be changed once a day");
			dl->AddText({ a.x, y }, Holo::Amber, head.c_str());
			y += line + 6.0f * s;
			const float n = static_cast<float>(ec.Trades.size()), wide = (b.x - a.x - gap * (n - 1.0f)) / n, tall = 2.0f * line + 2.0f * small + 24.0f * s;
			for (size_t i = 0; i < ec.Trades.size(); ++i)
			{
				const Economy::Trade& t = ec.Trades[i];
				const ImVec2 p(a.x + static_cast<float>(i) * (wide + gap), y), q(p.x + wide, y + tall);
				const bool on = t.Id == g.TradeId, can = g.CanChooseTrade(t.Id), hover = can && inside(p, q);
				dl->AddRectFilled(p, q, on ? Rgba(24, 96, 108, 245) : hover ? Rgba(22, 88, 112, 240) : Rgba(10, 48, 66, 235), 8.0f * s);
				dl->AddRect(p, q, PathColour(t.Id, on ? 255 : 90), 8.0f * s, 0, (on ? 2.5f : 1.0f) * s);
				const float side = tall - 20.0f * s;
				m_Icons.Draw(dl, PathIcon(t.Id), { p.x + 10.0f * s, p.y + 10.0f * s }, side, PathColour(t.Id, 150), on || can ? 1.0f : 0.5f);
				const float x = p.x + side + 22.0f * s;
				const std::string name = m_Lang.Name("trade", t.Id, t.Id) + (on ? "  \xC2\xB7  " + m_Lang.Text("yours") : "");
				dl->AddText({ x, p.y + 8.0f * s }, on ? Holo::Text : PathColour(t.Id), name.c_str());
				std::string what;
				for (const std::string& br : t.Branches) what += (what.empty() ? "" : ", ") + m_Lang.Name("branch", br, br);
				if (t.Bots) what = m_Lang.Text("Automatons, chargers and miners") + (t.BotSpeed > 1.0f ? ". " + m_Lang.Text("They all work {0} % faster", static_cast<int>(std::lround((t.BotSpeed - 1.0f) * 100.0f))) : "");
				lines(what, { x, p.y + 12.0f * s + line }, q.x - x - 8.0f * s, small, Holo::Dim, 3);
				if (hover && click) trade = t.Id;
			}
			y += tall + 14.0f * s;
		}
		// the works, the houses and the hito that can be paid now; then the next house, with what it waits for
		struct Card { int Site = -1, Hito = -1; std::string Waits; int Work = -1; };
		std::vector<Card> cards;
		for (size_t i = 0; i < g.Sites.size(); ++i) if (g.SiteOpen(static_cast<int>(i))) cards.push_back({ static_cast<int>(i), -1, "" });
		for (size_t i = 0; i < g.Hitos.size(); ++i) if (g.HitoOffered(static_cast<int>(i)) && !g.Hitos[i].Paid) cards.push_back({ -1, static_cast<int>(i), "" });
		for (size_t i = 0; i < ec.Works.size(); ++i) if (g.WorkOpen(static_cast<int>(i))) { cards.push_back({}); cards.back().Work = static_cast<int>(i); }
		std::stable_sort(cards.begin(), cards.end(), [&](const Card& p, const Card& q) { const auto work = [&](const Card& c) { return c.Work >= 0 || (c.Site >= 0 && g.Sites[static_cast<size_t>(c.Site)].Target->Work); }; return !work(p) && work(q); });
		for (size_t i = 0; i < g.Sites.size(); ++i)
			if (const Goal& t = *g.Sites[i].Target; !g.Sites[i].Built && !g.SiteOpen(static_cast<int>(i)) && t.Works > 0 && (t.After.empty() || g.Built(t.After))) cards.push_back({ static_cast<int>(i), -1, SiteWaits(static_cast<int>(i)) });
		const int columns = cards.size() > 9 ? 4 : 3, rows = std::max(2, (static_cast<int>(cards.size()) + columns - 1) / columns);
		const std::string head = m_Lang.Text("Open works, in the order you like");
		dl->AddText({ a.x, y }, Holo::Amber, head.c_str());
		y += line + 6.0f * s;
		const float wide = (b.x - a.x - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns), tall = std::min((b.y - y - gap * static_cast<float>(rows - 1)) / static_cast<float>(rows), 128.0f * s);
		const Meta now = g.CurrentMeta();
		for (size_t i = 0; i < cards.size(); ++i)
		{
			const Card& c = cards[i];
			const ImVec2 p(a.x + static_cast<float>(i % columns) * (wide + gap), y + static_cast<float>(i / columns) * (tall + gap)), q(p.x + wide, p.y + tall);
			const Goal* t = c.Site >= 0 ? g.Sites[static_cast<size_t>(c.Site)].Target : nullptr;
			const std::string id = t ? t->Id : c.Work >= 0 ? ec.Works[static_cast<size_t>(c.Work)].Id : g.Hitos[static_cast<size_t>(c.Hito)].Def->Id, path = t && t->Work ? t->Trade : c.Work >= 0 ? ec.Works[static_cast<size_t>(c.Work)].Trade : "";
			const Meta what = c.Site >= 0 ? Meta{ Meta::Kind::Site, c.Site } : c.Work >= 0 ? Meta{ Meta::Kind::Work, c.Work } : Meta{ Meta::Kind::Hito, c.Hito };
			const bool open = c.Waits.empty(), pinned = open && g.Pinned == id, goal = !pinned && now.What == what.What && now.Index == what.Index, hover = open && inside(p, q);
			const GoalView v = ViewOf(g, what);
			dl->AddRectFilled(p, q, hover ? Rgba(22, 88, 112, 245) : Rgba(10, 48, 66, open ? 240 : 150), 8.0f * s);
			dl->AddRect(p, q, pinned ? Holo::Amber : PathColour(path, open ? 110 : 50), 8.0f * s, 0, (pinned ? 3.0f : 1.0f) * s);
			dl->PushClipRect(p, q, true);
			const float side = 34.0f * s, x = p.x + 12.0f * s;
			m_Icons.Draw(dl, open ? PathIcon(path) : "lock", { x, p.y + 10.0f * s }, side, PathColour(path, 150), open ? 1.0f : 0.5f);
			dl->AddText({ x + side + 10.0f * s, p.y + 8.0f * s }, open ? Holo::Text : Holo::Dim, (t ? m_Lang.Name("goal", id, id) : c.Work >= 0 ? WorkName(c.Work) : HitoName(g.Hitos[static_cast<size_t>(c.Hito)])).c_str());
			const std::string tag = !open ? c.Waits : pinned ? m_Lang.Text("Your goal") : goal ? m_Lang.Text("Suggested") : !path.empty() ? m_Lang.Name("path", path, path) : m_Lang.Text("Goes up a chapter");
			const auto fits = [&](const std::string& of, float size, float room) { return size * std::clamp(room / std::max(ImGui::GetFont()->CalcTextSizeA(size, 1e9f, 0.0f, of.c_str()).x, 1.0f), 0.7f, 1.0f); };
			dl->AddText(ImGui::GetFont(), fits(tag, small, q.x - x - side - 20.0f * s), { x + side + 10.0f * s, p.y + 10.0f * s + line }, pinned ? Holo::Amber : PathColour(path, open ? 255 : 150), tag.c_str());
			float ty = p.y + side + 18.0f * s;
			std::string price;
			for (const GoalView::Row& r : v.Rows) price += (price.empty() ? "" : "  +  ") + Big(r.Have) + "/" + Big(r.Need) + " " + ResourceName(r.Resource, r.Need);
			dl->AddText(ImGui::GetFont(), fits(price, ImGui::GetFontSize(), q.x - x - 12.0f * s), { x, ty }, v.Ready ? Holo::Green : Holo::Amber, price.c_str());
			ty += line + 3.0f * s;
			dl->AddRectFilled({ x, ty }, { q.x - 12.0f * s, ty + 5.0f * s }, Rgba(6, 28, 40), 2.0f * s);
			dl->AddRectFilled({ x, ty }, { x + (q.x - 12.0f * s - x) * std::clamp(v.Share, 0.0f, 1.0f), ty + 5.0f * s }, v.Ready ? Holo::Green : Holo::Amber, 2.0f * s);
			ty += 11.0f * s;
			std::string gain;
			for (const Economy::Step& st : ec.Steps) if ((st.Kind == "goal" || st.Kind == "hito") && st.Target == id && !st.Opens.empty()) gain = m_Lang.Text(st.Opens.c_str());
			if (c.Work >= 0) gain = m_Lang.Text(ec.Works[static_cast<size_t>(c.Work)].Opens.c_str());
			ty = lines(UpperFirst(gain), { x, ty }, q.x - x - 12.0f * s, small, open ? Holo::Green : Holo::Dim, 2);
			if (c.Work >= 0) lines(ec.Works[static_cast<size_t>(c.Work)].Kind == "tool" ? m_Lang.Text("Make it at the {0}", LowerFirst(ElementName(m_Content.Hand.FindTool(id)->CraftAt))) : WorkHow(c.Work), { x, ty }, q.x - x - 12.0f * s, small, Holo::Dim, 1);
			if (c.Hito >= 0) lines(HitoTakes(g.Hitos[static_cast<size_t>(c.Hito)]), { x, ty }, q.x - x - 12.0f * s, small, Holo::Dim, 2);
			dl->PopClipRect();
			if (hover && click) pin = id;
		}
		(void)big;
		if (!trade.empty() && m_Game.ChooseTrade(trade)) { AddFloater(m_Lang.Text("Your trade: {0}", m_Lang.Name("trade", trade, trade)), Holo::Amber, true); OnBought(); }
		if (!pin.empty() && m_Game.Pin(pin)) PlaySfx("ui", 0.5f);
	}

	void DrawAutomation(ImDrawList* dl, ImVec2 a, ImVec2 b, float s)
	{
		const ImU32 text = Holo::Text, dim = Holo::Dim, gold = Holo::Amber, sea = Holo::Cyan, green = Holo::Green, red = Holo::Red;
		const Economy& ec = m_Content.Econ;
		const Game& g = m_Game;
		const HandStats st = g.Stats();
		const ImVec2 mouse = ImGui::GetIO().MousePos;
		ImFont* big = m_FontBig ? m_FontBig : ImGui::GetFont();
		const std::string head = m_Lang.Text("Automatons that walk the island and work for you: each one costs more than the last, up to its cap");
		dl->AddText({ a.x, a.y }, dim, head.c_str());
		const std::string battery = m_Lang.Text("Battery {0} s, then {1} s at the station's charger: {2}/{3} places busy, {4} in the queue", m_Lang.Num(st.BotBattery, 0),
			m_Lang.Num(st.BotRecharge, 1), g.ChargersBusy(), st.ChargerSlots, static_cast<int>(g.ChargeQueue.size()));
		const float line = ImGui::GetTextLineHeight();
		dl->AddText({ a.x, a.y + line + 4.0f * s }, sea, battery.c_str());
		// the tree's node that shortens the charge (Carga rapida, 2026-12-22): its level and what the next one gives
		for (const Perk& p : m_Content.Hand.Perks)
			if (p.Effects.count("botCharge"))
			{
				const PerkOffer o = g.Offer(p.Id);
				const std::string node = m_Lang.Text("{0} (in the tree) {1}/{2}: a charge", m_Lang.Name("perk", p.Id, p.Id), o.Level, p.Levels) + " " +
					(o.Maxed ? m_Lang.Num(st.BotRecharge, 1) : m_Lang.Num(st.BotRecharge, 1) + " -> " + m_Lang.Num(g.StatsWith(p.Id, 1).BotRecharge, 1)) + " s";
				dl->AddText({ a.x + ImGui::CalcTextSize(battery.c_str()).x + 24.0f * s, a.y + line + 4.0f * s }, gold, node.c_str());
				break;
			}
		int rows = static_cast<int>(ec.BotKinds.size() + g.Posts.size());
		const bool elders = m_Content.Elders.There && !m_Content.Elders.List.empty() && g.GateOpen(m_Content.Elders.WrenchAfter);
		rows += elders;
		for (const Hands::Recipe& rc : m_Content.Hand.AutoRecipes) rows += rc.Levels > 0;
		const float roomy = line * 2.0f + big->FontSize + 30.0f * s;
		const float space = b.y - a.y - 2.0f * line - 16.0f * s, foot = 2.0f * line + 14.0f * s;
		// too many rows for three lines each: one line a row, and the other two of the row under the mouse at the foot, in the text's size
		const bool thin = space / static_cast<float>(std::max(rows, 5)) < 3.0f * line + 8.0f * s;
		const float rowH = std::min(roomy, (thin ? space - foot : space) / static_cast<float>(std::max(rows, 5)));
		std::string footName, footGain, footStatus;
		ImU32 footColour = dim;
		bool footHover = false;
		// many rows (the posts, 2026-12-22): the names in the text's font so the two lines under them still fit
		ImFont* nameFont = rowH < roomy - 1.0f ? ImGui::GetFont() : big;
		const float nameSize = rowH < roomy - 1.0f ? ImGui::GetFontSize() : big->FontSize;
		const float apart = rowH < roomy - 1.0f ? 4.0f * s : 6.0f * s;
		const float pad = thin ? std::max(0.0f, 0.5f * (rowH - apart - nameSize)) : rowH < roomy - 1.0f ? 1.5f * s : 8.0f * s;
		float y = a.y + 2.0f * line + 16.0f * s;
		std::string buy;
		bool wheel = false;
		std::string icon, pace;   // of the next row: its picture, and what it makes a minute (beside its count)
		const auto row = [&](const std::string& name, const std::string& count, const std::string& gain, const std::string& price, bool open, bool can, const std::string& status, ImU32 statusColour)
		{
			const ImVec2 r0(a.x, y), r1(b.x, y + rowH - apart);
			const bool hover = open && mouse.x >= r0.x && mouse.x <= r1.x && mouse.y >= r0.y && mouse.y <= r1.y;
			dl->AddRectFilled(r0, r1, hover ? Rgba(22, 88, 112, 240) : Rgba(10, 48, 66, open ? 235 : 150), 8.0f * s);
			if (can) dl->AddRect(r0, r1, Rgba(255, 190, 92, 200), 8.0f * s, 0, 2.0f * s);
			const float side = rowH - 14.0f * s, tx = r0.x + (m_Icons.Has(icon) ? side + 20.0f * s : 16.0f * s);
			m_Icons.Draw(dl, icon, { r0.x + 8.0f * s, r0.y + 4.0f * s }, side, Holo::Fade(Holo::Cyan, 0.5f), open ? 1.0f : 0.35f);
			dl->AddText(nameFont, nameSize, { tx, r0.y + pad }, open ? text : dim, name.c_str());
			const float after = tx + 14.0f * s + nameFont->CalcTextSizeA(nameSize, 1e9f, 0.0f, name.c_str()).x;
			if (!count.empty()) dl->AddText({ after, r0.y + pad + nameSize - line }, gold, count.c_str());
			if (!pace.empty()) dl->AddText({ after + ImGui::CalcTextSize(count.c_str()).x + 16.0f * s, r0.y + pad + nameSize - line }, sea, pace.c_str());
			icon.clear();
			pace.clear();
			if (thin)
			{
				const bool over = mouse.x >= r0.x && mouse.x <= r1.x && mouse.y >= r0.y && mouse.y < r0.y + rowH;
				if (!open) dl->AddText({ after, r0.y + pad + nameSize - line }, dim, gain.c_str());
				if (open && (over || (!footHover && footName.empty() && can))) { footName = name; footGain = gain; footStatus = status; footColour = statusColour; footHover = over; }
			}
			else
			{
				dl->PushClipRect(r0, { r1.x - 260.0f * s, r1.y }, true);
				const float gap = rowH < roomy - 1.0f ? 1.0f * s : 4.0f * s;
				// (many rows: the two lines under the name a little smaller, so all three fit)
				const float under = rowH < roomy - 1.0f ? std::min(line, 0.5f * (rowH - apart - 5.0f * s - pad - nameSize)) : line;
				ImFont* font = ImGui::GetFont();
				dl->AddText(font, under, { tx, r0.y + nameSize + pad + gap }, open ? green : dim, gain.c_str());
				if (!status.empty()) dl->AddText(font, under, { tx, r0.y + nameSize + under + pad + 2.0f * gap }, statusColour, status.c_str());
				dl->PopClipRect();
			}
			if (!price.empty())
			{
				const ImVec2 bs = ImGui::CalcTextSize(price.c_str());
				const float by = thin ? std::clamp(0.5f * (rowH - apart - bs.y) - 2.0f * s, 0.0f, 8.0f * s) : 8.0f * s;
				const ImVec2 b0(r1.x - bs.x - 36.0f * s, r0.y + (rowH - apart - bs.y) * 0.5f - by), b1(r1.x - 12.0f * s, b0.y + bs.y + 2.0f * by);
				dl->AddRectFilled(b0, b1, can ? (hover ? Rgba(255, 206, 120) : Holo::Amber) : Rgba(16, 54, 68, 200), 6.0f * s);
				dl->AddText({ b0.x + 12.0f * s, b0.y + by }, can ? Rgba(10, 30, 40) : dim, price.c_str());
			}
			y += rowH;
			return hover && can && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
		};
		for (const Economy::BotKind& k : ec.BotKinds)
		{
			const bool open = g.BotOpen(k.Id), can = g.CanBuyBot(k.Id);
			const int owned = g.BotCount(k.Id), cap = g.BotCap(k.Id);
			const std::string name = open ? m_Lang.Name("bot", k.Id, k.Id) : "?";
			icon = open ? TradeIcon(k.Id) : "lock";
			if (!open)
			{
				row(name, "", m_Lang.Text("Opens with: {0}", k.Id == m_Content.Clay.Bot && g.ClayOpen() ? m_Lang.Text("the old kiln of the vega") : m_Lang.Name("goal", k.After, k.After)), "", false, false, "", dim);
				continue;
			}
			std::string status;
			ImU32 colour = dim;
			std::string price;
			if (owned >= cap)
			{
				// which node of the tree raises the cap
				std::string node;
				for (const Perk& p : m_Content.Hand.Perks)
					if (p.Effects.count(k.CapStat)) node = m_Lang.Name("perk", p.Id, p.Id);
				status = k.Id == m_Content.Hours.LanternBot || k.Id == m_Content.Clay.Bot || k.Id == m_Content.Hand.Garden.Gardener ? m_Lang.Text("Cap reached: one is enough") : k.Cap > 0 ? m_Lang.Text("Cap reached: one bench, one {0}", LowerFirst(m_Lang.Name("bot", k.Id, k.Id)))
					: node.empty() ? m_Lang.Text("Cap reached") : m_Lang.Text("Cap reached: {0} (in the tree) raises it", node);
				colour = red;
			}
			else
			{
				const double cost = g.BotCost(k.Id);
				price = m_Lang.Text("Buy for {0}", Big(cost) + " " + ResourceName("coin", 2));
				if (!can) { status = m_Lang.Text("Not enough coins"); colour = red; }
				else { status = m_Lang.Text("The next one: {0}", Big(cost * ec.BotGrowth) + " " + ResourceName("coin", 2)); colour = dim; }
				// at the pace of one of them, how long this one takes to pay for itself
				if (const double back = m_Pace.PaybackMinutes(g, k.Id); back >= 0.0) status = Dotted({ m_Pace.Of(g, k.Id).Measured ? m_Lang.Text("Pays for itself in {0}", MinutesText(back)) : m_Lang.Text("Pays for itself in {0} at best", MinutesText(back)), status });
			}
			pace = PaceText(m_Pace.Of(g, k.Id));
			if (row(name, std::to_string(owned) + "/" + std::to_string(cap), TradeGain(k.Id), price, true, can, status, colour)) buy = k.Id;
		}
		// the small chargers by the works (the director 2026-12-22): where, for whom, how many places, how far it saves
		int post = -1;
		for (size_t pi = 0; pi < g.Posts.size(); ++pi)
		{
			const PostInstance& p = g.Posts[pi];
			const std::string name = m_Lang.Name("post", p.Def->Id, p.Def->Id);
			icon = "charger";
			std::string kinds;
			for (const std::string& k : p.Def->Kinds) kinds += (kinds.empty() ? "" : ", ") + m_Lang.Name("bots", k, k + "s");
			const float far = glm::length(p.At - g.StationAt);
			const std::string gain = m_Lang.Text("{0} places for the {1}, {2} m from the station: they charge by their work", p.Def->Slots, kinds, m_Lang.Num(far, 0));
			if (!g.PostOpen(static_cast<int>(pi)))
			{
				const std::string& after = p.Def->After;
				row(name, "", m_Lang.Text("Opens with: {0}", m_Content.Econ.FindGoal(after) ? m_Lang.Name("goal", after, after) : m_Lang.Name("hito", after, after)), "", false, false, "", dim);
				continue;
			}
			if (p.Built)
			{
				row(name, std::to_string(g.ChargerBusy(static_cast<int>(pi) + 1)) + "/" + std::to_string(p.Def->Slots), gain, "", true, false, m_Lang.Text("Built"), gold);
				continue;
			}
			const bool can = g.CanBuyPost(static_cast<int>(pi));
			const std::string status = can ? "" : m_Lang.Text("Not enough coins");
			if (row(name, "", gain, m_Lang.Text("Buy for {0}", Big(g.PostCost(static_cast<int>(pi))) + " " + ResourceName("coin", 2)), true, can, status, red)) post = static_cast<int>(pi);
		}
		if (post >= 0)
		{
			if (m_Game.BuyPost(post))
			{
				AddFloater(m_Lang.Text("{0}: built", m_Lang.Name("post", m_Game.Posts[static_cast<size_t>(post)].Def->Id, "")), sea, true);
				OnBought();
			}
			return;
		}
		// the old automatons: how many work again, and what the next one lacks
		if (elders)
		{
			const EldersDef& all = m_Content.Elders;
			int next = -1;
			for (size_t i = 0; i < all.List.size() && next < 0; ++i) if (!g.ElderAwake(static_cast<int>(i)) && g.GateOpen(all.List[i].After)) next = static_cast<int>(i);
			std::string gain, status;
			for (const ElderDef& d : all.List)
				if (g.Elders.Awake.count(d.Id)) { const std::string who = m_Lang.Text(d.Title); gain += (gain.empty() ? "" : ", ") + who.substr(0, who.find(',')); }
			if (gain.empty()) gain = m_Lang.Text("They sit about the island since before you came: mended, each one helps in its own way");
			if (!g.Elders.Wrench) status = m_Lang.Text("First a wrench, at the workbench: {0}", CostText(all.WrenchCost));
			else if (next >= 0) status = m_Lang.Text("The next one") + ": " + (g.ElderHasPart(next) ? CostText(all.List[static_cast<size_t>(next)].Cost) : m_Lang.Text(all.List[static_cast<size_t>(next)].Hint));
			else if (g.Elders.Awake.size() < all.List.size()) status = m_Lang.Text("The last one waits by the lighthouse, beyond the mine");
			icon = "gear";
			row(m_Lang.Text("The old automatons"), std::to_string(g.Elders.Awake.size()) + "/" + std::to_string(all.List.size()), gain, "", true, false, status, dim);
		}
		// the water saw's big wheel
		for (const Hands::Recipe& rc : m_Content.Hand.AutoRecipes)
		{
			if (rc.Levels <= 0) continue;
			const bool open = g.Built(rc.Goal);
			const std::string name = m_Lang.Text("Big wheel of the {0}", LowerFirst(m_Lang.Name("goal", rc.Goal, rc.Goal)));
			if (!open) { row(name, "", m_Lang.Text("Opens with: {0}", m_Lang.Name("goal", rc.Goal, rc.Goal)), "", false, false, "", dim); continue; }
			const int lv = g.AutoLevelOf(rc.Goal);
			const double cost = g.AutoLevelCost(rc.Goal);
			const std::string gain = cost > 0.0 ? m_Lang.Text("Saws the pile's logs alone: {0} -> {1} logs a minute", m_Lang.Num(g.AutoPerMinute(rc.Goal), 0), m_Lang.Num(g.AutoPerMinute(rc.Goal, 1), 0))
				: m_Lang.Text("Saws the pile's logs alone: {0} logs a minute", m_Lang.Num(g.AutoPerMinute(rc.Goal), 0));
			const bool can = g.CanUpgradeAuto(rc.Goal);
			const std::string status = cost <= 0.0 ? m_Lang.Text("Maxed") : can ? "" : m_Lang.Text("Not enough coins");
			if (row(name, std::to_string(lv) + "/" + std::to_string(rc.Levels), gain, cost > 0.0 ? m_Lang.Text("Buy for {0}", Big(cost) + " " + ResourceName("coin", 2)) : "", true, can, status, cost <= 0.0 ? gold : red))
			{
				buy = rc.Goal;
				wheel = true;
			}
		}
		if (thin && !footName.empty())
		{
			const float fy = b.y - foot + 6.0f * s, x = a.x + 16.0f * s;
			dl->AddText({ x, fy }, text, (footName + ":").c_str());
			dl->AddText({ x + ImGui::CalcTextSize((footName + ": ").c_str()).x, fy }, green, footGain.c_str());
			dl->AddText({ x, fy + line + 2.0f * s }, footColour, footStatus.c_str());
		}
		if (buy.empty()) return;
		if (wheel)
		{
			if (m_Game.UpgradeAuto(buy))
			{
				AddFloater(m_Lang.Text("Big wheel level {0}: {1} logs a minute", m_Game.AutoLevelOf(buy), m_Lang.Num(m_Game.AutoPerMinute(buy), 0)), Holo::Amber, true);
				OnBought();
			}
		}
		else if (m_Game.BuyBot(buy))
		{
			AddFloater(m_Lang.Text("{0}: it comes out of the station", m_Lang.Name("bot", buy, buy)), sea, true);
			OnBought();
		}
	}

	// Over each automaton near: its battery (green, amber, red; blue and a spark while it charges); over the station: its busy places and the
	// queue (economia-progresion-v3.md 5: "visible").
	void DrawBotMarks(ImDrawList* dl, float w, float h, float s)
	{
		const Game& g = m_Game;
		if (g.Bots.empty() || m_Panel) return;
		const GB::Camera cam = BuildCamera();
		const glm::mat4 vp = glm::perspective(glm::radians(m_FovY), w / std::max(h, 1.0f), cam.NearPlane, cam.FarPlane) * glm::lookAt(cam.Position, cam.Target, glm::vec3(0, 1, 0));
		const auto project = [&](glm::vec3 at, ImVec2& out)
		{
			const glm::vec4 clip = vp * glm::vec4(at, 1.0f);
			if (clip.w < 0.1f) return false;
			out = ImVec2((clip.x / clip.w * 0.5f + 0.5f) * w, (0.5f - clip.y / clip.w * 0.5f) * h);
			return out.x > 0.0f && out.x < w && out.y > 0.0f && out.y < h;
		};
		const float full = std::max(g.Stats().BotBattery, 1.0f);
		const float t = static_cast<float>(ImGui::GetTime());
		for (const Bot& b : g.Bots)
		{
			const glm::vec3 at(b.At.x, GroundAt(b.At) + 1.75f, b.At.y);
			const float d = glm::length(at - cam.Position);
			ImVec2 p;
			if (d > 55.0f || !project(at, p)) continue;
			const float k = std::clamp(1.0f - (d - 10.0f) / 60.0f, 0.45f, 1.0f);
			const float bw = 30.0f * s * k, bh = 5.0f * s * k;
			const bool charging = b.Task == BotTask::Charge;
			const float frac = charging ? std::clamp(b.Timer / std::max(m_Content.Hand.BotRecharge, 0.1f), 0.0f, 1.0f) : std::clamp(b.Battery / full, 0.0f, 1.0f);
			const ImU32 fill = charging ? Rgba(90, 190, 240) : frac > 0.5f ? Rgba(120, 210, 100) : frac > 0.2f ? Rgba(240, 190, 70) : Rgba(230, 90, 70);
			dl->AddRectFilled({ p.x - bw * 0.5f - 1.5f, p.y - 1.5f }, { p.x + bw * 0.5f + 1.5f, p.y + bh + 1.5f }, Rgba(10, 14, 18, 200), 2.0f);
			dl->AddRectFilled({ p.x - bw * 0.5f, p.y }, { p.x - bw * 0.5f + bw * frac, p.y + bh }, fill, 2.0f);
			if (charging || b.Task == BotTask::Queue)
			{
				// the spark: a small zigzag over the bar (blinking in the queue)
				if (charging || std::fmod(t, 1.0f) < 0.6f)
				{
					const float z = 6.0f * s * k;
					const ImVec2 c(p.x, p.y - z - 3.0f * s);
					const ImVec2 pts[6] = { { c.x + 0.2f * z, c.y - z }, { c.x - 0.5f * z, c.y + 0.1f * z }, { c.x, c.y + 0.1f * z },
						{ c.x - 0.2f * z, c.y + z }, { c.x + 0.5f * z, c.y - 0.1f * z }, { c.x, c.y - 0.1f * z } };
					dl->AddPolyline(pts, 6, charging ? Rgba(120, 210, 255) : Rgba(240, 190, 70), ImDrawFlags_Closed, 2.0f * s * k);
				}
			}
		}
		// the station: its places and its queue
		const glm::vec3 st(g.StationAt.x, GroundAt(g.StationAt) + 3.2f, g.StationAt.y);
		ImVec2 p;
		if (glm::length(st - cam.Position) < 70.0f && project(st, p))
		{
			std::string label = m_Lang.Text("Charger {0}/{1}", g.ChargersBusy(), g.Stats().ChargerSlots);
			if (!g.ChargeQueue.empty()) label += "  " + m_Lang.Text("queue {0}", static_cast<int>(g.ChargeQueue.size()));
			const ImVec2 sz = ImGui::CalcTextSize(label.c_str());
			m_Holo.Begin(dl, FacingPane(st, p, 0.0f), 2, false);
			m_Holo.Glass(dl, { p.x - sz.x * 0.5f - 12.0f * s, p.y - 6.0f * s }, { p.x + sz.x * 0.5f + 12.0f * s, p.y + sz.y + 24.0f * s });
			dl->AddText({ p.x - sz.x * 0.5f, p.y }, Rgba(120, 210, 255), label.c_str());
			// a dot a place: lit while busy
			const int slots = g.Stats().ChargerSlots;
			for (int i = 0; i < slots; ++i)
			{
				const bool busy = i < static_cast<int>(g.SlotBot.size()) && g.SlotBot[static_cast<size_t>(i)] >= 0;
				const ImVec2 c(p.x + (static_cast<float>(i) - 0.5f * static_cast<float>(slots - 1)) * 14.0f * s, p.y + sz.y + 14.0f * s);
				dl->AddCircleFilled(c, 4.5f * s, busy ? Rgba(120, 210, 255) : Rgba(60, 90, 104, 220));
			}
			m_Holo.End();
		}
	}

	// The House tab (propuesta-casa-y-dormir.md 4.1): the night's pot on top, then a column per room (its phase, its complete bonus) with a row
	// per piece: its name, what it gives in numbers and its price; a click on a row that can be bought buys it (it stands at its spot).
	void DrawHouse(ImDrawList* dl, ImVec2 a, ImVec2 b, float s)
	{
		const Hands& hands = m_Content.Hand;
		const Game& g = m_Game;
		const ImU32 text = Holo::Text, dim = Holo::Dim, gold = Holo::Amber, green = Holo::Green, red = Holo::Red, night = Rgba(180, 196, 245);
		ImFont* font = ImGui::GetFont();
		const float small = font->FontSize * 0.86f;
		const ImVec2 mouse = ImGui::GetIO().MousePos;
		const auto inside = [&](ImVec2 p, ImVec2 q) { return mouse.x >= p.x && mouse.x <= q.x && mouse.y >= p.y && mouse.y <= q.y; };
		// the night
		const HandStats st = g.Stats();
		const std::string line = m_Lang.Text("The night: +{0} now - {1} % of what you earn in the {2} min after you sleep - comfort {3}", Big(static_cast<double>(g.NightValue())),
			PctFine(st.NightShare), m_Lang.Num(st.NightCap / 60.0f, 0), st.Comfort);
		dl->AddText({ a.x, a.y + 4.0f * s }, night, line.c_str());
		const float barY = a.y + 8.0f * s + font->FontSize;
		dl->AddRectFilled({ a.x, barY }, { b.x, barY + 4.0f * s }, Rgba(255, 255, 255, 40), 2.0f * s);
		dl->AddRectFilled({ a.x, barY }, { a.x + (b.x - a.x) * g.NightFill(), barY + 4.0f * s }, Rgba(150, 170, 235, 220), 2.0f * s);
		// the rooms, side by side
		const float top = barY + 16.0f * s, gap = 16.0f * s;
		const float colW = (b.x - a.x - gap * static_cast<float>(hands.Rooms.size() - 1)) / static_cast<float>(std::max<size_t>(hands.Rooms.size(), 1));
		std::string bought;
		for (size_t r = 0; r < hands.Rooms.size(); ++r)
		{
			const Hands::Room& room = hands.Rooms[r];
			const float x0 = a.x + static_cast<float>(r) * (colW + gap), x1 = x0 + colW;
			float y = top;
			const bool open = g.RoomOpen(room.Id), complete = g.RoomComplete(room.Id);
			std::string phase = room.After.empty() ? m_Lang.Text("from the start") : m_Lang.Name("goal", room.After, room.After);
			dl->AddText({ x0, y }, open ? text : dim, UpperFirst(m_Lang.Name("room", room.Id, room.Id)).c_str());
			y += font->FontSize + 2.0f * s;
			dl->AddText(font, small, { x0, y }, dim, phase.c_str());
			y += small + 2.0f * s;
			std::string state;
			ImU32 stateColour = dim;
			if (room.Closed) { state = m_Lang.Text(room.Later.c_str()); stateColour = red; }
			else if (!open) { state = m_Lang.Text("Comes with {0}", m_Lang.Name("goal", room.After, room.After)); stateColour = red; }
			else if (!room.Complete.empty()) { state = m_Lang.Text(complete ? "Complete: {0}" : "All its pieces: {0}", EffectsText(room.Complete)); stateColour = complete ? gold : dim; }
			if (!state.empty())
			{
				dl->PushClipRect({ x0, y }, { x1, y + small + 2.0f * s }, true);
				dl->AddText(font, small, { x0, y }, stateColour, state.c_str());
				dl->PopClipRect();
			}
			y += small + 8.0f * s;
			for (const std::string& id : room.Pieces)
			{
				const FurnitureOffer o = g.OfferFurniture(id);
				const float rowH = font->FontSize + 2.0f * small + 14.0f * s;
				const ImVec2 p(x0, y), q(x1, y + rowH);
				const bool hover = inside(p, q);
				dl->AddRectFilled(p, q, o.Owned ? Rgba(16, 72, 66, 240) : hover && o.Affordable ? Rgba(22, 88, 112, 245) : Rgba(10, 48, 66, 240), 6.0f * s);
				if (o.Affordable) dl->AddRect(p, q, Rgba(255, 190, 92, 170 + static_cast<int>(70.0f * std::sin(static_cast<float>(ImGui::GetTime()) * 5.0f))), 6.0f * s, 0, 2.0f * s);
				if (const auto it = m_FurnPulse.find(id); it != m_FurnPulse.end())
					dl->AddRect(p, q, Rgba(255, 250, 240, static_cast<int>(255.0f * std::max(0.0f, 1.0f - it->second / 0.6f))), 6.0f * s, 0, 3.0f * s);
				dl->PushClipRect(p, q, true);
				float ty = y + 4.0f * s;
				dl->AddText({ x0 + 8.0f * s, ty }, o.Open || o.Owned ? text : dim, (UpperFirst(FurnitureName(id)) + (o.Owned ? "  " + m_Lang.Text("(yours)") : "")).c_str());
				ty += font->FontSize + 1.0f * s;
				const std::string gives = EffectsText(o.Def->Effects, o.Def->Comfort);
				dl->AddText(font, small, { x0 + 8.0f * s, ty }, o.Owned || o.Open ? green : dim, (gives.empty() ? m_Lang.Text("for the eye") : gives).c_str());
				ty += small + 1.0f * s;
				std::string price;
				ImU32 pc = dim;
				if (o.Owned) price = o.Def->Cost <= 0.0 ? m_Lang.Text("free with its room") : "";
				else if (room.Closed) { price = m_Lang.Text(room.Later.c_str()); pc = red; }
				else if (!o.Gate.empty()) { price = m_Lang.Text("Comes with {0}", m_Lang.Name("goal", o.Gate, o.Gate)); pc = red; }
				else if (o.Affordable) { price = m_Lang.Text("Buy: {0}", Big(o.Cost) + " " + ResourceName("coin", 2)); pc = gold; }
				else price = Big(o.Cost) + " " + ResourceName("coin", 2);
				if (!price.empty()) dl->AddText(font, small, { x0 + 8.0f * s, ty }, pc, price.c_str());
				dl->PopClipRect();
				if (hover && o.Affordable && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) bought = id;
				y += rowH + 6.0f * s;
			}
		}
		if (!bought.empty()) BuyPiece(bought);
	}

	// The night (decisiones 2026-12-22 9): a fade of hands.json's sleep seconds, then the day's summary for a while; the world goes on under it.
	// ---- the saved game (Save.h): read at the start, written every autosaveSeconds, when a work is built, after sleeping and on quitting
	// The captures (hidden, a --state, --element, a fixed camera, the blockout, no HUD, the stress) neither read nor write the player's game
	// nor settings unless --save names a file; a --state never does.
	void OpenSave(const GB::LaunchOptions& options)
	{
		const std::string saveArg = options.GetValue("save");
		if (!options.GetValue("state").empty() || (IsCapture(options) && saveArg.empty())) return;
		m_SaveBase = saveArg.empty() ? DefaultSavePath() : saveArg;
		m_Slot = saveArg.empty() ? m_Settings.Slot : 1;   // (--save names the file itself, and is not remembered)
		m_SavePath = SlotPath(m_SaveBase, m_Slot);
		m_SaveTimer = 0.0f;
		m_SetAside = options.HasFlag("new");
		m_HasGame = !m_SetAside && LoadGame(options.GetValue("at").empty());
		if (!m_HasGame && !m_Title) StartArrival();
	}

	// The game of m_SavePath onto a game just started. False: there is none, or it was left before the boat came in.
	bool LoadGame(bool place)
	{
		LoadResult r = LoadFromFile(m_SavePath, m_Game);
		if (r.What == LoadResult::Status::Corrupt)
		{
			GB_CLIENT_ERROR("Incremental: the saved game {} {}: a new game", m_SavePath, r.Error);
			Notice(m_Lang.Text("The saved game was damaged: a copy is kept as save.json.bad, and a new game starts"), true);
		}
		if (r.What != LoadResult::Status::Loaded) return false;
		for (const std::string& wmsg : r.Warnings) GB_CLIENT_WARN("Incremental: save: {}", wmsg);
		if (!r.Copy.empty()) GB_CLIENT_ERROR("Incremental: the saved game {} {}: continued from {}", m_SavePath, r.Error, r.Copy);
		const double now = WallClockNow();
		const AwaySummary away = ApplyAway(m_Game, r.File, now);   // (the marks move up by what was earned away)
		m_Income = r.File.Income;
		m_SaveUnknown = r.File.Unknown;
		if (!r.File.Map.empty() && !m_Seen.Read(r.File.Map)) GB_CLIENT_WARN("Incremental: save: the map does not read, it is drawn again walking");
		GB_CLIENT_INFO("Incremental: game {} continued (day {}, {} coins); away {:.0f} s, {:.0f} s counted: +{} coins", m_SavePath, m_Game.Day,
			m_Game.Count("coin"), away.AwaySeconds, away.CountedSeconds, away.Coins);
		if (!r.Copy.empty()) Notice(m_Lang.Text("The saved game was damaged: you go on from its copy of {0} ago", AwayText(std::max(now - r.File.SavedAt, 0.0))), true);
		else if (away.Coins > 0)
			Notice(m_Lang.Text("While you were away ({0}): +{1} coins from your automatons", AwayText(away.AwaySeconds), Big(static_cast<double>(away.Coins))));
		UpdateObstacles();
		if (r.File.Player.Valid && place)
		{
			m_Yaw = r.File.Player.Yaw;
			m_Pitch = std::clamp(r.File.Player.Pitch, -1.45f, 1.45f);
			const glm::vec3 at = r.File.Player.Position;
			if (m_MineShape.Contains({ at.x, at.z }) && m_Game.MineOpen()) PlaceInMine({ at.x, at.z }, at.y);
			else if (!m_MineShape.Contains({ at.x, at.z })) m_Player.SetPosition(m_World, at.x, at.z, m_Yaw);
		}
		return m_Game.Clock >= 1.0 || m_Game.Told.count(m_Arrival.Beat) > 0;
	}

	// A line under the top for 8 s; red for what went wrong.
	void Notice(const std::string& text, bool wrong = false)
	{
		m_SaveNotice = text;
		m_SaveNoticeWrong = wrong;
		m_SaveNoticeAt = m_Time;
	}

	std::string AwayText(double seconds) const
	{
		const int minutes = static_cast<int>(seconds / 60.0);
		if (minutes < 60) return m_Lang.Text("{0} min", std::max(minutes, 1));
		return m_Lang.Text("{0} h {1} min", minutes / 60, minutes % 60);
	}

	// What the app follows of the game frame to frame (the celebrations, the counters, the falls), set to the game as it stands: after the
	// start, a load or a new game, so nothing already there is celebrated again.
	void ResetTracking()
	{
		m_Story.Begin(m_Game);
		m_EldersHome.clear();
		m_Mending = -1;
		m_OrdersAlone = m_Game.Elders.Filled;
		m_ClayWasOpen = m_Game.ClayOpen();
		m_VillageTold = VillageNews();
		m_ZipWasOpen = m_Game.ZipOpen();
		if (!m_RideStaged) StopRide();
		m_RideStaged = false;
		m_ClayBurned = m_Game.Clay.Burning;
		for (size_t i = 0; i < m_Content.Elders.List.size(); ++i) if (m_Game.ElderAwake(static_cast<int>(i))) m_EldersHome.insert(static_cast<int>(i));
		if (m_ElderStaged >= 0) { m_EldersHome.erase(m_ElderStaged); if (m_StagedMending) { m_Mending = m_ElderStaged; m_MendClock = 1.4f; } m_ElderStaged = -1; }
		m_StoryLine.clear();
		if (m_StagedTell >= 0) { Target t; t.What = Target::Kind::Elder; t.Index = m_StagedTell; UseElder(t); m_StoryAge = 1.0f; m_StagedTell = -1; }
		m_Pace.Reset(m_Game);
		m_Offers.Reset(m_Game);
		m_Notice.clear();
		m_NoticeNext.clear();
		m_NoticeAt = -100.0f;
		m_FocusPinned = false;
		m_SeenOpened = m_Game.HitosOpened;
		m_CoinsSeen = m_Game.Count("coin");
		m_CoinsShown = m_CoinsSeen;
		m_CoinDelta = 0;
		m_LoadPrev = CarriedPieces();
		m_BuiltBefore = BuiltCount();
		m_PrevStates.clear();
		for (const NodeInstance& n : m_Game.Nodes) m_PrevStates.push_back(n.State);
		m_SeenBuilt.clear();
		for (size_t i = 0; i < m_Game.Sites.size(); ++i)
			if (m_Game.Sites[i].Built) m_SeenBuilt.insert(static_cast<int>(i));
	}

	void SaveNow()
	{
		if (m_SavePath.empty() || m_Game.Nodes.empty() || m_ArrivalClock >= 0.0f || m_Title || m_Party.Guest()) return;   // (somebody else's island is saved in theirs)   // (there is no game yet while one arrives, nor is one played in the start menu)
		m_Telemetry.Event("save");
		FinishSave(true);   // (one at a time)
		m_SaveTimer = 0.0f;
		if (m_SetAside) { SetAside(m_SavePath); m_SetAside = false; }   // a new game's first save
		m_Income.Mark(m_Game.Clock, m_Game.BotEarned);
		SaveFile f;
		f.SavedAt = WallClockNow();
		f.Player = { true, m_Player.GetPosition(), m_Yaw, m_Pitch };
		if (m_Ride.On())   // (on the way: found at its end)
		{
			const glm::vec2 land = (m_Ride.What == Ride::Kind::Zip ? m_Content.Rides.Zip : m_Content.Rides.Flume).Land;
			f.Player.Position = { land.x, GroundAt(land), land.y };
		}
		f.Income = m_Income;
		if (m_Seen.Count() > 0) f.Map = m_Seen.Text();
		f.Unknown = m_SaveUnknown;
		// written by another thread: forcing it to the disk takes a while, and the frame does not wait for it
		m_Saving = std::async(std::launch::async, [path = m_SavePath, text = SaveToText(m_Game, f)]
		{
			std::string error;
			return WriteSave(path, text, &error) ? std::string() : error.empty() ? std::string("unknown") : error;
		});
	}

	// How the save under way went, if it is done (or `wait` for it): "Saved", or a notice that it could not be.
	void FinishSave(bool wait)
	{
		if (!m_Saving.valid() || (!wait && m_Saving.wait_for(std::chrono::seconds(0)) != std::future_status::ready)) return;
		const std::string error = m_Saving.get();
		if (error.empty()) { m_SavedAt = m_Time; return; }
		GB_CLIENT_ERROR("Incremental: the game could not be saved: {}", error);
		Notice(m_Lang.Text("The game could not be saved: is the disk full? It is tried again in a moment"), true);
	}

	// The climbing the player tuned in the pause (settings.json "controller"), over hands.json's, in the sliders' ranges.
	void ApplyControllerSettings()
	{
		if (m_Settings.Controller.empty()) return;
		Hands::ControllerDef& c = m_Content.Hand.Controller;
		const auto take = [&](const char* key, float& v, float lo, float hi)
		{
			if (const auto it = m_Settings.Controller.find(key); it != m_Settings.Controller.end() && std::isfinite(it->second)) v = std::clamp(it->second, lo, hi);
		};
		take("stepHeight", c.StepHeight, 0.1f, 1.0f);
		take("jumpStepHeight", c.JumpStepHeight, 0.1f, 2.0f);
		take("maxSlope", c.MaxSlope, 0.3f, 2.0f);
		take("jumpSpeed", c.JumpSpeed, 3.0f, Hands::kMaxJumpSpeed);
		c.JumpStepHeight = std::max(c.JumpStepHeight, c.StepHeight);
		PlayerBody(m_Player.Config, c, m_Solo.empty());
		GB_CLIENT_INFO("Incremental: the climbing of settings.json: {}", ControllerLine(c));
	}

	void StoreSettings()
	{
		m_SettingsDirty = false;
		if (m_SettingsPath.empty()) return;
		std::string error;
		if (!SaveSettings(m_SettingsPath, m_Settings, &error)) GB_CLIENT_WARN("Incremental: the settings could not be saved: {}", error);
	}

	// A run that shows something and is not played: it neither reads nor writes what is the player's.
	static bool IsCapture(const GB::LaunchOptions& o)
	{
		return o.Hidden || o.HasFlag("bench") || !o.GetValue("bench").empty() || !o.GetValue("state").empty() || !o.GetValue("element").empty() || !o.GetValue("cam").empty() || !o.GetValue("views").empty() || o.HasFlag("blockout") || o.HasFlag("nohud") ||
			std::atoi(o.GetValue("stress", "0").c_str()) > 0;
	}

	// settings.json, before anything is made with it. --settings=<file>: another one, also for a capture.
	void ReadSettings(const GB::LaunchOptions& options)
	{
		m_SettingsPath = options.GetValue("settings", IsCapture(options) ? "" : DefaultSettingsPath());
		if (m_SettingsPath.empty()) return;
		std::vector<std::string> warnings;
		m_Settings = LoadSettings(m_SettingsPath, &warnings);
		for (const std::string& wmsg : warnings) GB_CLIENT_WARN("Incremental: {}", wmsg);
		m_Keys.Read(m_Settings.Keys);
		m_FovY = m_Settings.Fov;
	}

	// What the options changed, at work now; written when they close (StoreSettings).
	void SettingsChanged(const Settings& was)
	{
		m_SettingsDirty = true;
		m_ShakeSetting = m_Settings.Shake;
		m_FovY = m_Settings.Fov;
		m_FontsStale |= m_Settings.UiScale != was.UiScale;
		if (m_Settings.Keys != was.Keys) m_Keys.Read(m_Settings.Keys);
		if (m_Settings.GrassQuality != was.GrassQuality) SetGrassQuality(ParseGrassQuality(m_Settings.GrassQuality));
		ApplyVolumes();
		m_Telemetry.Event("settings", PictureJson(m_Settings));
		if (m_Settings.Telemetry != was.Telemetry) { if (m_Settings.Telemetry) StartTelemetry(); else StopTelemetry(); }
		m_PictureStale = true;   // (as the next frame begins: not in the middle of this one)
		if (Options().Hidden) return;
		if (m_Settings.VSync != was.VSync) GetWindow()->SetVSync(m_Settings.VSync);
		if (m_Settings.Fullscreen != was.Fullscreen) { GetWindow()->SetFullscreen(m_Settings.Fullscreen); GetWindow()->SetVSync(m_Settings.VSync); }
	}

	void ApplyVolumes()
	{
		if (!m_Audio) return;
		GB::AudioMixer& mixer = m_Audio->Mixer();
		mixer.SetMasterVolume(m_Settings.Volume);
		mixer.SetBusVolume(GB::Bus::Sfx, m_Settings.Effects);
		mixer.SetBusVolume(GB::Bus::Ambient, m_Settings.Ambience);
		mixer.SetBusVolume(GB::Bus::Ui, m_Settings.Interface);
	}

	int SamplesWanted() const { return std::clamp(m_Settings.Samples, 1, std::max(static_cast<int>(GB::RHI::GetDevice().Limits().MaxSamples), 1)); }

	// The picture's own settings. The samples and the shadow map's size are the renderer's from its birth: other ones are another renderer, and
	// the one there is stays if it cannot be made.
	void ApplyPicture()
	{
		m_PictureStale = false;
		m_LampShadows = m_Lamps && m_Settings.LanternShadows;
		m_Mine.LampShadows = m_LampShadows;
		m_Scene.ReliefReach = m_Mine.Scene().ReliefReach = m_ReliefAsked >= 0.0f ? m_ReliefAsked : m_Settings.Relief ? kReliefReach : 0.0f;
		m_Mine.Scene().Post.SSAO = m_Settings.SkyShade;
		m_Mine.SetMist(m_Settings.SunShafts && m_MistOn);
		if (m_HasLook && m_DaySkies.empty()) SetMist(1.0f);
		if (m_HasLook) m_Scene.Post.SSAO = m_Look.SSAO && m_Settings.SkyShade;
		if (m_HasLook && m_DaySkies.empty()) m_Scene.Post.SunShafts = m_Settings.SunShafts ? m_Look.SunShafts : 0.0f;
		const int samples = SamplesWanted();
		if (samples == m_Samples && m_Settings.ShadowSize == m_ShadowSize) return;
		m_Telemetry.Event("renderer");
		auto next = std::make_unique<GB::Renderer>(GetWindow()->GetWidth(), GetWindow()->GetHeight(), static_cast<uint32_t>(samples), static_cast<uint32_t>(m_Settings.ShadowSize));
		if (!next->IsValid()) { GB_CLIENT_ERROR("Incremental: no renderer with {} samples and shadows of {}: the picture stays as it was", samples, m_Settings.ShadowSize); return; }
		m_Samples = samples;
		m_ShadowSize = m_Settings.ShadowSize;
		m_Renderer = std::move(next);
	}

	void TurnView(float dx, float dy)
	{
		const float turn = kMouseTurn * m_Settings.Mouse;
		m_Yaw -= dx * turn;
		m_Pitch = std::clamp(m_Pitch - (m_Settings.InvertY ? -dy : dy) * turn, -1.45f, 1.45f);
	}

	// A key as the player reads it: what is printed on it in the keyboard's own layout when it is known, else its name.
	std::string KeyLabel(GB::Key key) const
	{
		if (!Options().Hidden && key != GB::Key::Space && key < GB::Key::Escape)
			if (const char* own = glfwGetKeyName(static_cast<int>(key), 0); own && *own) return GB::Editor::Lang::Cap(own);
		return m_Lang.Key(GB::KeyName(key));
	}
	std::string KeyOf(const char* action) const { return KeyLabel(m_Keys.Of(std::string(action))); }

	// A new game from the pause (asked again in the pause itself): the island as at the start, the player at the spawn. The one there is
	// saved a last time and set aside (SetAside), so it can come back from the list of games.
	void NewGame()
	{
		CloseParty();
		SaveNow();
		m_SetAside = true;
		ClearGame();
		ResetTracking();
		SaveNow();
		StartArrival();
		if (m_ArrivalClock < 0.0f) Notice(m_Lang.Text("A new game: the island is as it was at the start"));
	}

	// Another of the games: the one being played is saved first. An empty slot is a new game.
	void PlaySlot(int slot)
	{
		CloseParty();
		SaveNow();
		FinishSave(true);
		m_Slot = std::clamp(slot, 1, kSaveSlots);
		m_SavePath = SlotPath(m_SaveBase, m_Slot);
		if (m_SaveBase == DefaultSavePath()) { m_Settings.Slot = m_Slot; StoreSettings(); }
		OpenGame();
	}

	// The game set aside by the last new one, back; the one being played is set aside in its place.
	void BringBack()
	{
		CloseParty();
		SaveNow();
		FinishSave(true);
		if (SwapBefore(m_SavePath)) OpenGame();
	}

	void OpenGame()
	{
		m_SetAside = false;
		ClearGame();
		const bool loaded = LoadGame(true);
		ResetTracking();
		if (!loaded) StartArrival();
		m_SaveTimer = 0.0f;
	}

	// The island as at the start and nothing of the game before it: neither in the hands, nor in the air, nor on the screen.
	void ClearGame()
	{
		if (m_Audio && m_HullVoice != 0) m_Audio->Mixer().Stop(m_HullVoice, 0.5f);
		m_HullVoice = 0;
		m_ArrivalClock = -1.0f;
		m_Leaving = m_AtBoat = false;
		m_SaveNotice.clear();
		m_SaveUnknown.clear();
		m_Game.Start(m_Content, m_Placements);
		ClearView();
	}
	// What is seen of it, and the player at the spawn.
	void ClearView()
	{
		m_Income = {};
		m_Seen.Clear();
		m_MapArt.Reveal(m_Seen);
		m_Kicks.clear();
		m_Falls.clear();
		m_Pending.clear();
		m_LoadPops.clear();
		m_BuiltPulse.clear();
		m_Floaters.clear();
		m_Damage.clear();
		m_PerkFlash.clear();
		m_FurnPulse.clear();
		m_Banner.clear();
		m_SleepAt = -100.0f;
		m_CraftSite = m_Placing = -1;
		m_Panel = false;
		const IslandDesc& is = m_Content.Island;
		m_Yaw = glm::radians(is.SpawnYaw);
		m_Pitch = glm::radians(-3.0f);
		const glm::vec2 w = PlanToWorld({ is.SpawnX, is.SpawnY });
		UpdateObstacles();
		m_Player.SetPosition(m_World, w.x, w.y, m_Yaw);
	}

	// ---- a shared game (Party.h; README «Multijugador»)

	// ---- together (Game::Wait): the night and the boat are for all who are on the island. One lies down or goes aboard and waits; moving, or E
	// again, gets one up. The host's game says when it is time (UpdateParty).
	bool Waiting() const { return m_Party.On() && m_ArrivalClock < 0.0f && m_Game.Me().Waits != Together::Nothing; }
	// Under the heels of whoever lies on the bed, and the way their feet point.
	bool BedSpot(glm::vec3& at, float& yaw) const
	{
		for (const auto& n : m_Placed)
			if (n.Def->Id == m_Content.Hand.BedElement)
			{
				const glm::mat4 bed = ElementMatrix(n.Position, n.Yaw, 1.0f);
				const bool pallet = m_Game.FurnitureShown("furn_pallet");
				at = glm::vec3(bed * glm::vec4(0.0f, (pallet ? 0.18f : 0.50f) + 0.08f, 0.80f, 1.0f));
				yaw = std::atan2(bed[2].x, bed[2].z);
				return true;
			}
		return false;
	}
	void LieDown()
	{
		if (!BedSpot(m_BedAt, m_BedYaw)) return;
		// (there is one bed: whoever comes after lies on the floor beside it)
		const glm::vec3 feet{ std::sin(m_BedYaw), 0.0f, std::cos(m_BedYaw) };
		for (int i = 0; i < static_cast<int>(m_Game.Players.size()); ++i)
			if (const PlayerState& p = m_Game.Players[static_cast<size_t>(i)]; i != m_Game.Acting && p.Here && p.Waits == Together::Bed) { m_BedAt = m_Player.GetPosition() + 0.8f * feet + glm::vec3(0.0f, 0.12f, 0.0f); break; }
		if (!m_Game.Wait(Together::Bed)) return;
		m_WaitEye = m_BedAt - 1.5f * feet + glm::vec3(0.0f, 0.22f, 0.0f);
		m_Yaw = std::atan2(-feet.x, -feet.z);
		m_Pitch = 0.45f;
		PlaySfx("ui", 0.5f, 0.0f);
	}
	void WaitAboard()
	{
		glm::mat4 boat;
		if (!MooredBoat(boat) || !m_Game.Wait(Together::Boat)) return;
		m_Panel = m_AtBoat = false;
		SetCursorCaptured(!m_FixedCamera);
		const glm::vec2 to = PlanToWorld(m_Arrival.LeaveLook) - glm::vec2(boat[3].x, boat[3].z);
		m_Yaw = std::atan2(to.x, to.y) + kPi;
		m_Pitch = 0.03f;
		m_WaitEye = glm::vec3(boat * glm::vec4(m_Arrival.Seat, 1.0f));
		PlaySfx("ui", 0.5f, 0.0f);
	}
	void UpdateWaiting(const GB::IInputSource& input)
	{
		m_Target = Target{};
		if (m_CursorCaptured)
		{
			const auto [dx, dy] = input.GetMouseDelta();
			TurnView(static_cast<float>(dx), static_cast<float>(dy));
		}
		const bool boat = m_Game.Me().Waits == Together::Boat, e = input.IsKeyDown(GB::Key::E);
		if (glm::mat4 at; boat && MooredBoat(at)) m_WaitEye = glm::vec3(at * glm::vec4(m_Arrival.Seat, 1.0f));
		const GB::CharacterInput in = GB::ReadCharacterInput(input, m_Yaw);
		const bool up = !m_Paused && (glm::length(in.Move) > 0.3f || in.Jump || (e && !m_EWasDown));
		m_EWasDown = e;
		if (boat && !BoatWaits()) Notice(m_Lang.Text("The boat goes with the night: it will be back when it falls"));
		else if (!up) return;
		m_Game.Wait(Together::Nothing);
	}
	// The night went by: a fade, the day's summary and the coins jumping off the bed.
	void ShowNight(const DaySummary& night)
	{
		m_SleepSummary = night;
		m_SleepAt = m_Time;
		if (m_Party.On()) GB_CLIENT_INFO("Incremental: the night went by for all: day {} begins", night.Day + 1);
		PlaySfx("ui", 0.5f, 0.0f);
		if (night.Night > 0)
		{
			glm::vec3 bed;
			float yaw = 0.0f;
			if (BedSpot(bed, yaw)) m_Fx.Coins(bed + glm::vec3(0.0f, 0.4f, 0.0f), static_cast<int>(std::min<long long>(night.Night, 1000000)));
			PlaySfx("coins", 0.6f);
			m_CoinPulse = 1.0f;
		}
		SaveNow();
	}
	// Who waits for whom, and for how long: under the notices.
	bool DrawTogether(ImDrawList* dl, float w, float s)   // true if there is something to say
	{
		const Together mine = m_Game.Me().Waits;
		const auto who = [&](Together where, bool there)
		{
			std::vector<std::string> names;
			for (int i = 0; i < static_cast<int>(m_Game.Players.size()); ++i)
				if (const PlayerState& p = m_Game.Players[static_cast<size_t>(i)]; i != m_Game.Acting && p.Here && (p.Waits == where) == there) names.push_back(PlayerName(i));
			return Joined(names);
		};
		const auto left = [&](Together where) { return static_cast<int>(std::ceil(m_Game.WaitLeft(where))); };
		std::string head, foot;
		if (mine == Together::Bed)
		{
			head = m_Lang.Text("Waiting for {0} to lie down: {1} s", who(mine, false), left(mine));
			foot = m_Lang.Text("Move to get up");
		}
		else if (mine == Together::Boat)
		{
			head = left(mine) >= 0 ? m_Lang.Text("Waiting for {0} to come aboard: {1} s", who(mine, false), left(mine)) : m_Lang.Text("The boat goes when {0} comes aboard", HostName());
			foot = m_Lang.Text("Move to go back ashore");
		}
		else if (left(Together::Boat) >= 0)
		{
			head = m_Lang.Text("{0} leaves the island in {1} s", HostName(), left(Together::Boat));
			foot = m_Lang.Text("The boat is at the dock, and it takes everybody");
		}
		else if (left(Together::Bed) >= 0)
		{
			head = m_Lang.Text("Gone to bed: {0}", who(Together::Bed, true));
			foot = m_Lang.Text("Lie down too, or the night comes in {0} s", left(Together::Bed));
		}
		else if (const std::string names = who(Together::Boat, true); !names.empty()) head = m_Lang.Text("Waiting in the boat: {0}", names);
		if (head.empty()) return false;
		const ImVec2 a = ImGui::CalcTextSize(head.c_str()), b = foot.empty() ? ImVec2(0.0f, -4.0f * s) : ImGui::CalcTextSize(foot.c_str());
		const float wide = std::max(a.x, b.x), y0 = 132.0f * s;
		const ImVec2 p((w - wide) * 0.5f - 18.0f * s, y0), q((w + wide) * 0.5f + 18.0f * s, y0 + a.y + b.y + 22.0f * s);
		m_Holo.Begin(dl, MiddlePane(w, y0), 0);
		m_Holo.Glass(dl, p, q, Holo::Amber);
		dl->AddText({ (w - a.x) * 0.5f, y0 + 9.0f * s }, Holo::Text, head.c_str());
		if (!foot.empty()) dl->AddText({ (w - b.x) * 0.5f, y0 + 13.0f * s + a.y }, Holo::Amber, foot.c_str());
		m_Holo.End();
		return true;
	}
	// Each one's, in the map and over their heads.
	static ImU32 PlayerColour(int player)
	{
		static const ImU32 all[kPlayersMost] = { Rgba(255, 206, 120), Rgba(120, 226, 255), Rgba(255, 150, 130), Rgba(170, 236, 130) };
		return all[static_cast<size_t>(std::clamp(player, 0, kPlayersMost - 1))];
	}

	// A blow of somebody else on its way to what it strikes.
	struct OthersBlow { float Delay = 0.0f; glm::vec3 At{ 0.0f }, Toward{ 0.0f, 1.0f, 0.0f }; std::string Material; int Node = -1; };
	std::string PlayerName(int player) const
	{
		const auto& all = m_Game.Players;
		return player >= 0 && player < static_cast<int>(all.size()) && !all[static_cast<size_t>(player)].Name.empty() ? all[static_cast<size_t>(player)].Name : m_Lang.Text("the owner of the island");
	}
	std::string HostName() const { return PlayerName(0); }
	std::string MyName() const { const std::string name = CleanName(m_Settings.Name); return name.empty() ? m_Lang.Text("Friend") : name; }
	std::string PartyLine() const
	{
		std::vector<std::string> who;
		for (int i = 0; i < static_cast<int>(m_Game.Players.size()); ++i) if (i != m_Game.Acting && m_Game.Players[static_cast<size_t>(i)].Here) who.push_back(PlayerName(i));
		return who.empty() ? m_Lang.Text("Nobody has come yet") : m_Lang.Text("With you: {0}", Joined(who));
	}
	static std::string Joined(const std::vector<std::string>& words)
	{
		std::string out;
		for (const std::string& w : words) out += (out.empty() ? "" : ", ") + w;
		return out;
	}

	// The body does something once, for the others to see.
	void DoAct(const std::string& act, float seconds = 0.0f)
	{
		m_Act = act;
		m_ActCount = (m_ActCount + 1) % 256;
		m_ActSeconds = seconds;
		m_ActUntil = m_Time + (seconds > 0.0f ? seconds + 0.25f : 1.6f);
	}

	// How one is seen now.
	CoopPose MyPose() const
	{
		CoopPose p;
		PersonState& s = p.State;
		const FishingPhase rod = m_Game.HeldTool().Role == "fish" ? m_Game.Me().Rod.Phase : FishingPhase::None;
		s.At = m_Player.GetPosition();
		s.Yaw = std::remainder(m_Yaw + kPi, 2.0f * kPi);
		s.ActCount = m_ActCount;
		if (m_ArrivalClock >= 0.0f) { s.At = m_ArrivalEye - glm::vec3(0.0f, 1.15f, 0.0f); s.Act = "sail"; return p; }   // (seen only by who is aboard too: UpdateParty)
		if (m_Game.Me().Waits == Together::Bed) { s.At = m_BedAt; s.Yaw = m_BedYaw; s.Act = "lie"; return p; }
		if (m_Game.Me().Waits == Together::Boat) { s.At = m_WaitEye - glm::vec3(0.0f, 1.15f, 0.0f); s.Act = "sit"; return p; }
		if (m_Ride.On()) { s.Act = m_Ride.What == Ride::Kind::Zip ? "hang" : "sit"; return p; }
		if (m_Game.Riding()) { s.Act = "sit"; return p; }
		s.Velocity = m_Player.GetVelocity();
		s.Air = m_Player.IsAirborne();
		if (m_Mending >= 0) { s.Act = "work"; p.Tool = "tool_wrench"; }
		else if (m_Time < m_ActUntil) { s.Act = m_Act; s.ActSeconds = m_ActSeconds; }
		else if (rod == FishingPhase::Fighting) s.Act = "haul";
		else if (rod != FishingPhase::None) s.Act = "fish";
		if (m_Mending < 0) p.Tool = m_Game.ElementOf(m_Game.HeldTool());
		s.Grips = !p.Tool.empty();
		const PlayerState& me = m_Game.Me();
		if (me.CarriedLogs > 0) p.Load = m_Content.Hand.CutResource;
		else if (me.CarriedPlanks > 0) p.Load = m_Content.Hand.CutOutput;
		else for (const auto& [res, n] : me.Carried) if (n > 0) { p.Load = res; break; }
		if (!p.Load.empty() && s.Act.empty()) { s.Hold = Holding::Load; s.Grips = false; p.Tool.clear(); }   // (both arms full; to strike, the load is put down)
		else p.Load.clear();
		return p;
	}

	// Every frame, before anything else goes on: what comes from the others and what goes to them, and their bodies.
	void UpdateParty(float dt)
	{
		if (!m_WantsHost.empty() || !m_WantsJoin.empty() || m_WantsFriends)   // (the command line's, at the first frame)
		{
			const std::string host = std::exchange(m_WantsHost, ""), join = std::exchange(m_WantsJoin, "");
			if (!host.empty()) OpenIsland(host != "home");
			else if (!join.empty()) { m_JoinCode = join; KnockAt(); }
			if (std::exchange(m_WantsFriends, false)) { m_Paused = true; OpenFriends(); }
		}
		if (m_Party.What() == Party::Kind::Alone) return;
		m_Party.Update(dt, MyPose());
		if (!m_CodeSaid && m_Party.What() == Party::Kind::Host && m_Party.Way().Done) { m_CodeSaid = true; GB_CLIENT_INFO("Incremental: the island is open at UDP port {}: {}", m_Party.Port(), m_Party.Code()); }
		const std::vector<CoopEvent> events = m_Party.Events;   // (closing it empties them)
		for (const CoopEvent& e : events)
		{
			using Kind = CoopEvent::Kind;
			if (e.What == Kind::Welcome) Welcome();
			else if (e.What == Kind::Joined) { SeePeople(); Notice(m_Lang.Text("{0} has come to the island", e.Name)); PlaySfx("bell", 0.4f, 0.0f); GB_CLIENT_INFO("Incremental: somebody came to the island ({} here)", m_Party.Others()); }
			else if (e.What == Kind::Left) { m_People.Remove(static_cast<size_t>(e.Player)); Notice(m_Lang.Text("{0} has left the island", e.Name)); }
			else if (e.What == Kind::Did) ShowDeed(e);
			else if (e.What == Kind::Refused)
			{
				m_Party.Close();
				m_FriendsSaid = m_Lang.Text(e.Name == "full" ? "There are four on that island already" : e.Name == "version" ? "Their game is of another version: both have to have the same" :
					e.Name == "key" ? "That code is of an island that is no longer open: ask for the new one" : e.Name == "name" ? "Write a name first" :
					"Nobody answers there. Is their island open? Their router may not let anybody in: try the other way round, with them coming to yours");
				GB_CLIENT_WARN("Incremental: not let onto the island: {}", e.Name);
				return;
			}
			else if (e.What == Kind::Closed)
			{
				const std::string host = HostName();
				GoHome();
				Notice(m_Lang.Text("The island of {0} has closed. Yours is as you left it", host));
				return;
			}
		}
		if (!m_WantsWait.empty() && (m_Party.Guest() || m_Party.Others() > 0))   // (--waits=bed|boat: for the tests, once somebody else is here)
		{
			if (std::exchange(m_WantsWait, "") == "bed") LieDown();
			else WaitAboard();
		}
		// it is the one whose island it is who says that the night comes, and that the boat goes
		if (m_Party.What() == Party::Kind::Host && m_ArrivalClock < 0.0f)
		{
			if (m_Game.Ready(Together::Bed)) ShowNight(m_Game.Sleep());
			else if (m_Game.Ready(Together::Boat) && m_Game.SetSail()) { SaveNow(); BeginLeaving(); }
		}
		glm::mat4 boat = m_ArrivalBoat;
		const bool sailing = m_ArrivalClock >= 0.0f, afloat = sailing || MooredBoat(boat);
		int seat = 0;
		for (int i = 0; i < kPlayersMost; ++i)
		{
			const size_t k = static_cast<size_t>(i);
			const CoopPose* p = m_Party.PoseOf(i);
			m_PeopleTools.resize(kPlayersMost);
			m_PeopleLoads.resize(kPlayersMost);
			m_PeopleActs.resize(kPlayersMost);
			PersonState s = p ? p->State : PersonState{};
			// (whoever is aboard sits in the boat as it is seen from here; out at sea without one, they are not seen)
			const bool aboard = p && afloat && (sailing ? s.Act == "sail" : i < static_cast<int>(m_Game.Players.size()) && m_Game.Players[k].Waits == Together::Boat);
			if (aboard) s = Seated(boat, seat++);
			const bool seen = p && s.Act != "sail";
			m_PeopleTools[k] = seen ? p->Tool : "";
			m_PeopleLoads[k] = seen ? p->Load : "";
			m_PeopleActs[k] = s.Act;
			if (seen) m_People.Update(k, s, dt);
			else m_People.Remove(k);
		}
		for (OthersBlow& b : m_OthersBlows) if ((b.Delay -= dt) <= 0.0f) OthersBlowLands(b);
		std::erase_if(m_OthersBlows, [](const OthersBlow& b) { return b.Delay <= 0.0f; });
		// the host went away in the boat and came back: the island is another
		if (m_Party.Guest() && m_Game.Rounds.Done != m_RoundSeen)
		{
			StandOnDock(true);
			StartArrival();
			GB_CLIENT_INFO("Incremental: round {} begins on the island of the other", m_Game.Rounds.Done + 1);
			if (m_ArrivalClock < 0.0f) Notice(m_Lang.Text("Another round begins on the island"));
		}
	}

	void SeePeople() { if (!m_People.Load(m_ContentDir, GB_ASSET_DIR)) GB_CLIENT_ERROR("Incremental: the people of the shared game are not there"); }

	// The island is somebody else's now.
	void Welcome()
	{
		SeePeople();
		if (m_SettingsDirty) StoreSettings();
		StandOnDock();
		m_Title = m_Paused = m_OptionsOpen = m_SavesOpen = m_ConfirmNew = m_FriendsOpen = false;
		m_FriendsSaid.clear();
		m_EWasDown = m_LmbWasDown = true;
		SetCursorCaptured(!m_FixedCamera);
		m_Holo.Boot(m_HoloTime);
		Notice(m_Lang.Text("You are on the island of {0}. What you do here stays here", HostName()));
		GB_CLIENT_INFO("Incremental: let onto the island (place {})", m_Game.Acting);
	}
	// What was seen of another island is forgotten, and one stands where the boat leaves people.
	void StandOnDock(bool same = false)   // same: it is the same island, its map is kept
	{
		const float yaw = m_Yaw, pitch = m_Pitch;
		const std::string map = same && m_Seen.Count() > 0 ? m_Seen.Text() : "";
		m_ArrivalClock = -1.0f;
		m_Leaving = false;
		ClearView();
		if (!map.empty() && m_Seen.Read(map)) m_MapArt.Reveal(m_Seen);
		m_RoundSeen = m_Game.Rounds.Done;
		if (!m_Arrival.Empty())
		{
			const glm::vec2 at = PlanToWorld(m_Arrival.Land);
			m_Yaw = glm::radians(m_Arrival.LandYaw);
			m_Player.SetPosition(m_World, at.x, at.y, m_Yaw);
		}
		if (m_FixedCamera) { m_Yaw = yaw; m_Pitch = pitch; }   // (a capture looks where it was told)
		ResetTracking();
	}

	// A host's island closes, or a guest leaves the one they were at: their own is not on the screen yet (GoHome).
	void CloseParty()
	{
		if (m_Party.What() == Party::Kind::Alone) return;
		const bool host = m_Party.What() == Party::Kind::Host;
		m_Party.Close();
		if (host) { m_Game.Me().Name.clear(); m_Game.Me().Waits = Together::Nothing; }
		for (size_t k = 0; k < static_cast<size_t>(kPlayersMost); ++k) m_People.Remove(k);
		m_PeopleTools.clear();
		m_PeopleLoads.clear();
		m_PeopleActs.clear();
		m_OthersBlows.clear();
	}
	// From somebody else's island to the start menu over one's own.
	void GoHome()
	{
		CloseParty();
		ClearGame();
		m_HasGame = !m_SavePath.empty() && LoadGame(true);
		ResetTracking();
		OpenTitle();
	}

	void OpenIsland(bool outside)
	{
		m_FriendsSaid.clear();
		if (m_Title)
		{
			const bool begin = !m_HasGame;
			Continue();
			if (!begin) { m_Paused = m_FriendsOpen = true; m_Menu.Open(); SetCursorCaptured(false); }
		}
		SaveNow();
		m_CodeSaid = false;
		if (!m_Party.Open(m_Game, ContentMark(m_ContentDir), static_cast<uint16_t>(kCoopPort), outside)) { m_FriendsSaid = m_Lang.Text("The island could not be opened: there is no network, or its ports are taken"); return; }
		m_Game.Me().Name = MyName();
		if (m_ArrivalClock >= 0.0f) Notice(m_Lang.Text("The island is open: the code is in the pause menu"));
	}

	void KnockAt()
	{
		m_FriendsSaid.clear();
		Invite to;
		if (!Invite::Read(m_JoinCode, to)) { m_FriendsSaid = m_Lang.Text("That code is not right: it has 24 letters and numbers"); return; }
		SaveNow();
		FinishSave(true);
		Game blank;
		blank.Start(m_Content, m_Placements);
		if (!m_Party.Join(m_Game, std::move(blank), ContentMark(m_ContentDir), to, MyName())) m_FriendsSaid = m_Lang.Text("There is no network");
	}

	void OpenFriends()
	{
		m_FriendsOpen = true;
		m_OptionsOpen = m_SavesOpen = m_ConfirmNew = false;
		m_Menu.Open();
	}

	void DrawFriends(float w, float h)
	{
		const float s = m_UiScale, line = ImGui::GetTextLineHeight(), size = ImGui::GetFontSize(), big = 1.25f * size;
		ImDrawList* dl = ImGui::GetForegroundDrawList();
		std::vector<MenuItem> items;
		std::string said, code;
		const Party::Kind what = m_Party.What();
		if (what == Party::Kind::Alone)
		{
			said = m_Lang.Text("One opens their island and gives its code; the others write it here, each in their own game. Up to four; the island is kept in the game of whoever opens it.");
			items.push_back({ "name", m_Lang.Text("Your name:"), "", &m_Settings.Name, 20 });
			items.push_back({ "open", m_Lang.Text("Open my island"), m_Lang.Text(m_Title && !m_HasGame ? "a new game" : "and get the code to give") });
			items.push_back({ "code", m_Lang.Text("Their code:"), m_Lang.Text("Ctrl+V or a click pastes it"), &m_JoinCode, 32, true });
			items.push_back({ "join", m_Lang.Text("Go to their island"), "" });
		}
		else if (what == Party::Kind::Host)
		{
			const WayIn way = m_Party.Way();
			code = m_Party.Code();
			if (!way.Done) said = m_Lang.Text("Opening the way to your island...");
			else if (code.empty()) said = m_Lang.Text("This computer has no network");
			else if (way.Opened && !way.Shared) said = m_Lang.Text("The island is open. Give this code to your friends:");
			else if (way.Shared) said = m_Lang.Text("Your internet company shares one address among many houses, so nobody can come from outside: let your friend open theirs and go there. In this same house the code works:");
			else if (!way.Address) said = m_Lang.Text("Only those in this same house can come: the address from outside could not be found out. The code:");
			else said = m_Lang.Text("Your router does not open the way by itself. In this house the code works; for those outside, open UDP port {0} in the router towards {1}:", static_cast<int>(m_Party.Port()), AddressText(way.Home));
			if (!code.empty()) items.push_back({ "copy", m_Lang.Text(m_Time - m_CopiedAt < 2.0f ? "Copied" : "Copy the code"), "" });
			items.push_back({ "close", m_Lang.Text("Close the island"), PartyLine() });
		}
		else if (m_Party.Knocking())
		{
			said = m_Lang.Text("Calling at their island...");
			items.push_back({ "cancel", m_Lang.Text("Leave it"), "" });
		}
		else
		{
			said = m_Lang.Text("You are on the island of {0}. What you do here stays here", HostName());
			items.push_back({ "leave", m_Lang.Text("Go back to my island"), PartyLine() });
		}
		items.push_back({ "back", m_Lang.Text("Back"), "" });

		const float wide = std::min(480.0f * s, w - 80.0f * s), x = 0.5f * (w - wide);
		const auto tallOf = [&](const std::string& t) { return t.empty() ? 0.0f : ImGui::CalcTextSize(t.c_str(), nullptr, false, wide).y + 12.0f * s; };
		const float tall = line + 12.0f * s + tallOf(said) + (code.empty() ? 0.0f : big + 16.0f * s) + tallOf(m_FriendsSaid) + MenuView::Height(items, s);
		float y = std::max(0.5f * (h - tall), 24.0f * s);
		m_Holo.Begin(dl, HandPane(w, h), 0, false);
		m_Holo.TakeMouse();
		m_Holo.Glass(dl, { x - 24.0f * s, y - 18.0f * s }, { x + wide + 24.0f * s, y + tall + 10.0f * s });
		m_Holo.Lift(18.0f);
		const auto words = [&](const std::string& t, ImU32 colour)
		{
			if (t.empty()) return;
			dl->AddText(ImGui::GetFont(), size, { x, y }, colour, t.c_str(), nullptr, wide);
			y += tallOf(t);
		};
		words(m_Lang.Text("Multiplayer"), Holo::Text);
		words(said, Holo::Dim);
		if (!code.empty())
		{
			const float cw = ImGui::GetFont()->CalcTextSizeA(big, 1e9f, 0.0f, code.c_str()).x, fit = std::min(big, big * wide / std::max(cw, 1.0f));
			dl->AddText(ImGui::GetFont(), fit, { x + 0.5f * (wide - cw * fit / big), y }, Holo::Amber, code.c_str());
			y += big + 16.0f * s;
		}
		words(m_FriendsSaid, Holo::Red);
		const std::string id = m_Menu.Column(dl, { x, y }, wide, s, items);
		m_Holo.End();
		if (id.empty()) return;
		PlaySfx("ui", 0.4f);
		if (id == "name") m_SettingsDirty = true;
		else if (id == "code") { if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) MenuView::Paste(items[static_cast<size_t>(m_Menu.At())]); else KnockAt(); }
		else if (id == "open") { m_SettingsDirty = true; OpenIsland(true); m_Menu.Open(); }
		else if (id == "join") { m_SettingsDirty = true; KnockAt(); m_Menu.Open(); }
		else if (id == "copy") { ImGui::SetClipboardText(code.c_str()); m_CopiedAt = m_Time; }
		else if (id == "close" || id == "cancel") { CloseParty(); m_Menu.Open(); }
		else if (id == "leave") GoHome();
		else if (id == "back") CloseSubmenu();
	}

	// The names over the heads of the others, fainter with the distance.
	void DrawNames(ImDrawList* dl, float w, float h)
	{
		if (!m_Party.On()) return;
		const GB::Camera cam = BuildCamera();
		const glm::mat4 vp = glm::perspective(glm::radians(m_FovY), w / std::max(h, 1.0f), cam.NearPlane, cam.FarPlane) * glm::lookAt(cam.Position, cam.Target, glm::vec3(0, 1, 0));
		for (int i = 0; i < kPlayersMost; ++i)
		{
			const Person* p = m_People.At(static_cast<size_t>(i));
			if (!p || static_cast<size_t>(i) >= m_PeopleActs.size()) continue;
			const std::string& act = m_PeopleActs[static_cast<size_t>(i)];
			const glm::vec3 at = act == "lie" ? glm::vec3(p->Root() * glm::vec4(0.0f, 1.3f, 0.0f, 1.0f)) + glm::vec3(0.0f, 0.5f, 0.0f) : glm::vec3(p->Root()[3]) + glm::vec3(0.0f, act == "sit" ? 1.6f : 2.05f, 0.0f);
			const float far = glm::length(at - EyePosition());
			const glm::vec4 clip = vp * glm::vec4(at, 1.0f);
			if (clip.w < 0.1f || far > 60.0f) continue;
			const std::string name = PlayerName(i);
			const float size = ImGui::GetFontSize() * std::clamp(1.25f - 0.02f * far, 0.8f, 1.2f), alpha = std::clamp((60.0f - far) / 20.0f, 0.0f, 1.0f);
			const float wide = ImGui::GetFont()->CalcTextSizeA(size, 1e9f, 0.0f, name.c_str()).x;
			const ImVec2 to((clip.x / clip.w * 0.5f + 0.5f) * w - 0.5f * wide, (0.5f - clip.y / clip.w * 0.5f) * h - size);
			dl->AddText(ImGui::GetFont(), size, { to.x + 1.5f, to.y + 1.5f }, Rgba(6, 14, 20, static_cast<int>(190.0f * alpha)), name.c_str());
			dl->AddText(ImGui::GetFont(), size, to, Holo::Fade(PlayerColour(i), alpha), name.c_str());
		}
	}

	// What somebody else did, as it is seen and heard from here.
	void ShowDeed(const CoopEvent& e)
	{
		const Order& o = e.Done;
		const CoopPose* p = m_Party.PoseOf(e.Player);
		const glm::vec3 body = p ? p->State.At + glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(0.0f, -100.0f, 0.0f);
		const auto blow = [&](glm::vec3 at, const std::string& material, int node)
		{
			OthersBlow b;
			b.Toward = glm::length(body - at) > 0.01f ? glm::normalize(body - at) : glm::vec3(0, 1, 0);
			b.At = at + 0.3f * b.Toward;
			b.Delay = 0.12f + 0.5f * (p && p->State.ActSeconds > 0.0f ? p->State.ActSeconds : 0.6f);   // (their body is seen a moment late)
			b.Material = material;
			b.Node = node;
			m_OthersBlows.push_back(b);
		};
		const auto news = [&](const std::string& what) { AddFloater(PlayerName(e.Player) + ": " + what, Rgba(255, 220, 140), false); };
		const std::string& what = o.What;
		const std::string word = o.Word(0);
		const int at = o.Int(0);
		if (what == "strike" || what == "saw" || what == "pry")
		{
			const bool vein = what == "pry" && o.Int(0) == 1;
			const int i = what == "pry" ? o.Int(1) : at;
			if (vein) { if (i >= 0 && i < static_cast<int>(m_MineShape.Veins().size())) blow(m_MineShape.World(m_Content.Mine.Veins[static_cast<size_t>(i)].At, 1.2f), "metal", -1); }
			else if (i >= 0 && i < static_cast<int>(m_Game.Nodes.size()))
			{
				const NodeInstance& n = m_Game.Nodes[static_cast<size_t>(i)];
				blow((what == "saw" ? LogPosition(n) : NodeBase(n)) + glm::vec3(0.0f, what == "saw" ? 0.4f : n.Rule->Material == "grass" ? 0.1f : 1.0f, 0.0f), n.Rule->Material, i);
			}
		}
		else if (what == "strikeVein") { if (at >= 0 && at < static_cast<int>(m_Content.Mine.Veins.size())) blow(m_MineShape.World(m_Content.Mine.Veins[static_cast<size_t>(at)].At, 1.2f), "metal", -1); }
		else if (what == "sell" || what == "giveOrder") { m_Fx.Coins(body, 60); PlaySfx("coins", 0.6f, 0.03f, &body); }
		else if (what == "deliver" || what == "pickUp" || what == "drop") PlaySfx("pickup", 0.4f, 0.1f, &body);
		else if (what == "sellMarket" || what == "giveErrand") { m_Fx.Coins(body, 60); PlaySfx("coins", 0.6f, 0.03f, &body); }
		else if (what == "forge") { PlaySfx("hit_stone", 0.6f, 0.05f, &body); }
		else if (what == "drink") PlaySfx("splash", 0.4f, 0.05f, &body);
		else if (what == "restoreVillage") news(m_Lang.Text("{0}: repaired", m_Lang.Name("village", word, word)));
		else if (what == "lightLantern" || what == "lightKiln") PlaySfx("lamp", 0.7f, 0.04f, &body);
		else if (what == "ringBell") PlaySfx("bell", 0.8f, 0.02f, &body);
		else if (what == "buy") news(m_Lang.Name("perk", word, word));
		else if (what == "buyBot") news(m_Lang.Name("bot", word, word));
		else if (what == "buyFurniture") news(FurnitureName(word));
		else if (what == "buyMineWork") news(m_Lang.Name("mineWork", word, word));
		else if (what == "buyStall") news(ElementName(word));
		else if (what == "craft" || what == "remake") news(m_Lang.Text("Made: {0}", ToolName(o.Word(1))));
		else if (what == "wait") { if (at > 0) PlaySfx("ui", 0.45f, 0.0f); }   // (DrawTogether says it)
		else if (what == "sleep") ShowNight(m_Game.LastNight);
		else if (what == "setSail")
		{
			if (m_Game.Riding()) m_Game.Board(false);
			StandOnDock(true);
			BeginLeaving();
		}
		else if (what == "tell")
			for (const StoryBeat& b : m_Story.Beats) if (b.Id == word && !b.Line.empty() && o.Int(1) != 0) { m_StoryLine = m_Lang.Text(b.Line); m_StoryAge = 0.0f; }
	}

	void OthersBlowLands(const OthersBlow& b)
	{
		if (glm::length(b.At - EyePosition()) > 60.0f) return;
		if (b.Material == "grass") { m_Fx.Needles(b.At + glm::vec3(0.0f, 0.3f, 0.0f), 0.5f, 5); return; }
		const bool stone = b.Material == "stone" || b.Material == "metal";
		m_Fx.Strike(b.At, b.Toward, stone ? "stone" : "wood", 0);
		SpawnChips(b.At, b.Material, 3);
		PlaySfx(stone ? "hit_stone" : "hit_wood", 0.75f, 0.07f, &b.At);
		if (b.Node >= 0 && b.Node < static_cast<int>(m_Game.Nodes.size()))
		{
			const NodeInstance& n = m_Game.Nodes[static_cast<size_t>(b.Node)];
			if (n.State == NodeState::Standing) m_Kicks[b.Node] = { 0.0f, n.Rule->Plant ? 0.04f : 1.0f, !n.Rule->Plant };
		}
	}

	// ---- the menus: the start menu, the pause, the saved games and the options
	void ReadSaves()
	{
		if (m_SavePath.empty()) return;
		FinishSave(true);
		for (int i = 0; i < kSaveSlots; ++i) m_SaveList[static_cast<size_t>(i)] = PeekSave(SlotPath(m_SaveBase, i + 1));
		m_SaveBefore = PeekSave(BeforePath(m_SavePath));
	}

	void OpenSaves()
	{
		if (m_SavePath.empty()) return;
		ReadSaves();
		m_SavesOpen = true;
		m_OptionsOpen = m_ConfirmNew = m_FriendsOpen = false;
		m_Menu.Open();
		m_Menu.Choose(m_Slot - 1);
	}

	void OpenOptions()
	{
		m_OptionsOpen = true;
		m_SavesOpen = m_ConfirmNew = m_FriendsOpen = false;
		m_Menu.Open();
	}

	// Back to the menu it came from.
	void CloseSubmenu()
	{
		if (m_SettingsDirty) StoreSettings();
		m_OptionsOpen = m_SavesOpen = m_ConfirmNew = m_FriendsOpen = false;
		m_Menu.Open();
	}

	// The start menu over the island of the slot's game, that lies still meanwhile (its sea and its birds do not).
	void OpenTitle()
	{
		m_Title = m_Paused = true;
		m_OptionsOpen = m_SavesOpen = m_ConfirmNew = m_FriendsOpen = false;
		ReadSaves();
		SwayTitle();
		m_Menu.Open();
		SetCursorCaptured(false);
	}

	// From the pause: what is played is saved, and stays there to go on with.
	void LeaveToTitle()
	{
		CloseParty();
		SaveNow();
		m_HasGame = m_ArrivalClock < 0.0f || m_Leaving;   // (left halfway: still the round one was leaving)
		m_Leaving = false;
		if (m_Audio && m_HullVoice != 0) m_Audio->Mixer().Stop(m_HullVoice, 0.5f);
		m_HullVoice = 0;
		m_ArrivalClock = -1.0f;
		m_SaveNotice.clear();
		OpenTitle();
	}

	// The start menu's view (story.json, arrival.menu): somebody who looks at it breathing.
	void SwayTitle()
	{
		const Arrival::View& v = m_Arrival.Menu;
		const float yaw = glm::radians(v.Yaw + 1.6f * std::sin(0.07f * m_Time)), pitch = glm::radians(v.Pitch + 0.35f * std::sin(0.11f * m_Time));
		m_TitleWay = { -std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch) };
		m_TitleEye = v.Eye + glm::vec3(std::cos(yaw), 0.0f, -std::sin(yaw)) * (0.6f * std::sin(0.05f * m_Time)) + glm::vec3(0.0f, 0.08f * std::sin(0.4f * m_Time), 0.0f);
	}

	// Out of every menu and into the game.
	void Play()
	{
		if (m_SettingsDirty) StoreSettings();
		if (m_Title)
		{
			m_SaveNoticeAt = m_Time;   // (what was earned while away is said now)
			m_Holo.Boot(m_HoloTime);
		}
		m_Title = m_Paused = m_OptionsOpen = m_SavesOpen = m_ConfirmNew = m_FriendsOpen = false;
		m_EWasDown = m_LmbWasDown = true;   // (what closed the menu is not a deed of the hands)
		SetCursorCaptured(!m_FixedCamera && !m_Panel && m_CraftSite < 0);
	}

	void Continue()
	{
		const bool begin = m_Title && !m_HasGame;
		Play();
		if (begin) StartArrival();
	}

	// "New game" in the start menu: in the first empty slot; with none, over the one played last, that is asked first and kept aside.
	void NewFromTitle()
	{
		if (!m_HasGame) { Continue(); return; }
		for (int i = 0; i < kSaveSlots; ++i)
			if (!m_SaveList[static_cast<size_t>(i)].Exists) { PlaySlot(i + 1); Play(); return; }
		AskNew();
	}
	void AskNew() { m_ConfirmNew = true; m_Menu.Open(); m_Menu.Choose(1); }

	// 0-2 a game, 3 the one set aside, 4 back.
	void PickSave(int pick)
	{
		if (pick == 4) { CloseSubmenu(); return; }
		if (pick == 3 && !m_SaveBefore.Reads) return;
		if (pick == m_Slot - 1) { Continue(); return; }
		if (pick == 3) BringBack();
		else PlaySlot(pick + 1);
		Play();
	}

	std::string SaveLine(const SaveInfo& i) const
	{
		if (!i.Exists) return m_Lang.Text("empty: a new game");
		if (!i.Reads) return m_Lang.Text("damaged: its last copy is used");
		return Dotted({ m_Lang.Text("Day {0}", i.Day), i.Works == 1 ? m_Lang.Text("one work built") : m_Lang.Text("{0} works built", i.Works), Big(static_cast<double>(i.Coins)) + " " + ResourceName("coin", 2) });
	}
	std::string SaveTimes(const SaveInfo& i) const
	{
		if (!i.Reads) return "";
		const double ago = std::max(WallClockNow() - i.SavedAt, 0.0);
		return Dotted({ m_Lang.Text("{0} played", AwayText(i.Played)), ago < 90.0 ? m_Lang.Text("saved just now") :
			m_Lang.Text("saved {0} ago", ago < 172800.0 ? AwayText(ago) : m_Lang.Text("{0} days", static_cast<int>(ago / 86400.0))) });
	}

	void DrawMenus(float w, float h)
	{
		const float s = m_UiScale, line = ImGui::GetTextLineHeight();
		ImDrawList* dl = ImGui::GetForegroundDrawList();
		ImDrawList* behind = ImGui::GetBackgroundDrawList();
		const bool over = m_OptionsOpen || m_SavesOpen || m_ConfirmNew || m_FriendsOpen;
		const ImU32 dark = Rgba(4, 18, 28, 190), none = Rgba(4, 18, 28, 0);
		if (!m_Title || over) behind->AddRectFilled({ 0.0f, 0.0f }, { w, h }, Rgba(4, 18, 28, 150));   // the island behind a veil
		else behind->AddRectFilledMultiColor({ 0.0f, 0.0f }, { 0.62f * w, h }, dark, none, none, dark);

		if (m_SavesOpen) { DrawSaves(w, h); return; }
		if (m_FriendsOpen) { DrawFriends(w, h); return; }
		m_Holo.Begin(dl, HandPane(w, h), 0, false);
		m_Holo.TakeMouse();
		if (m_OptionsOpen)
		{
			const Settings was = m_Settings;
			bool back = false;
			const bool changed = m_Menu.Options(m_Holo, dl, w, h, s, m_Settings, m_Keys, [this](const std::string& t) { return m_Lang.Plain(t); }, [this](GB::Key k) { return KeyLabel(k); }, back);
			m_Holo.End();
			if (changed)
			{
				SettingsChanged(was);
				PlaySfx("ui", 0.3f, 0.0f);
			}
			if (back) CloseSubmenu();
			return;
		}
		if (m_ConfirmNew)
		{
			const std::string ask = m_Title ? m_Lang.Text("Overwrite game {0}? A copy is kept.", m_Slot) :
				m_Lang.Text("Start a new game? A copy of this one is kept.");
			const std::vector<MenuItem> items = { { "yes", m_Lang.Text("Yes, start again"), "" }, { "no", m_Lang.Text(m_Title ? "No" : "No, keep playing"), "" } };
			const float wide = std::min(420.0f * s, w - 80.0f * s), x = 0.5f * (w - wide);
			const float words = ImGui::CalcTextSize(ask.c_str(), nullptr, false, wide).y, tall = words + 18.0f * s + MenuView::Height(items, s), y = 0.5f * (h - tall);
			m_Holo.Glass(dl, { x - 24.0f * s, y - 20.0f * s }, { x + wide + 24.0f * s, y + tall + 14.0f * s }, Holo::Amber);
			m_Holo.Lift(18.0f);
			dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), { x, y }, Holo::Text, ask.c_str(), nullptr, wide);
			const std::string id = m_Menu.Column(dl, { x, y + words + 18.0f * s }, wide, s, items);
			m_Holo.End();
			if (id == "yes") { Play(); NewGame(); }
			else if (id == "no") CloseSubmenu();
			return;
		}

		std::vector<MenuItem> items;
		if (m_Title)
		{
			if (m_HasGame) items.push_back({ "continue", m_Lang.Text("Continue"), Dotted({ m_Lang.Text("Game {0}", m_Slot), SaveLine(m_SaveList[static_cast<size_t>(m_Slot - 1)]) }) });
			items.push_back({ "new", m_Lang.Text("New game"), "" });
			items.push_back({ "friends", m_Lang.Text("Multiplayer"), "" });
			if (!m_SavePath.empty()) items.push_back({ "saves", m_Lang.Text("Saved games"), "" });
			items.push_back({ "options", m_Lang.Text("Options"), "" });
			items.push_back({ "quit", m_Lang.Text("Quit"), "" });
		}
		else
		{
			items.push_back({ "continue", m_Lang.Text("Go on"), "" });
			if (!InMine() && !m_Ride.On() && m_ArrivalClock < 0.0f && !Waiting()) items.push_back({ "beach", m_Lang.Text("Back to the beach"), "" });
			items.push_back({ "friends", m_Lang.Text("Multiplayer"), m_Party.On() ? PartyLine() : "" });
			if (!m_SavePath.empty() && !m_Party.Guest())
			{
				items.push_back({ "saves", m_Lang.Text("Saved games"), "" });
				items.push_back({ "new", m_Lang.Text("New game"), "" });
			}
			items.push_back({ "options", m_Lang.Text("Options"), "" });
			if (!m_Party.Guest()) items.push_back({ "title", m_Lang.Text("Start menu"), "" });
			items.push_back({ "quit", m_Lang.Text(m_Party.Guest() ? "Quit" : "Save and quit"), "" });
		}
		const float wide = 300.0f * s, tall = MenuView::Height(items, s);
		std::string id;
		if (m_Title)
		{
			const float x = std::max(0.07f * w, 24.0f * s), size = 1.9f * (m_FontBig ? m_FontBig->FontSize : ImGui::GetFontSize());
			ImFont* font = m_FontBig ? m_FontBig : ImGui::GetFont();
			const std::string& name = m_Arrival.Title.empty() ? m_Lang.Text("The island") : m_Arrival.Title;
			const float words = font->CalcTextSizeA(size, 0.5f * w, 0.5f * w, name.c_str()).y, y = std::max(0.5f * (h - tall - words - 34.0f * s), 14.0f * s);
			dl->AddText(font, size, { x + 1.5f * s, y + 2.0f * s }, Rgba(4, 12, 20, 170), name.c_str(), nullptr, 0.5f * w);
			dl->AddText(font, size, { x, y }, Rgba(250, 244, 230), name.c_str(), nullptr, 0.5f * w);
			id = m_Menu.Column(dl, { x, y + words + 26.0f * s }, wide, s, items);
		}
		else
		{
			const float x = 0.5f * (w - wide), y = 0.5f * (h - tall - line - 14.0f * s);
			m_Holo.Glass(dl, { x - 24.0f * s, y - 16.0f * s }, { x + wide + 24.0f * s, y + line + 14.0f * s + tall + 10.0f * s });
			m_Holo.Lift(18.0f);
			const std::string paused = m_Lang.Text("Paused");
			dl->AddText({ 0.5f * (w - ImGui::CalcTextSize(paused.c_str()).x), y }, Holo::Text, paused.c_str());
			id = m_Menu.Column(dl, { x, y + line + 14.0f * s }, wide, s, items);
		}
		m_Holo.End();
		if (!m_Title) DrawKeys(dl, w, h, KeyLine());
		if (!id.empty()) PlaySfx("ui", 0.4f);
		if (id == "continue") Continue();
		else if (id == "beach") { Continue(); ToBeach(); }
		else if (id == "new") { if (m_Title) NewFromTitle(); else AskNew(); }
		else if (id == "saves") OpenSaves();
		else if (id == "options") OpenOptions();
		else if (id == "friends") OpenFriends();
		else if (id == "title") LeaveToTitle();
		else if (id == "quit") { SaveNow(); Close(); }
	}

	// Back on the sand where the game begins, with all one carries.
	void ToBeach()
	{
		const glm::vec2 w = PlanToWorld({ m_Content.Island.SpawnX, m_Content.Island.SpawnY });
		PutPlayer(w);
		m_StoryLine = m_Lang.Text("Back on the beach");
		m_StoryAge = 0.0f;
	}
	void PutPlayer(glm::vec2 w)
	{
		UpdateObstacles();
		m_Player.SetPosition(m_World, w.x, w.y, m_Yaw);
		m_Trail.clear();
		m_StuckPush = 0.0f;
		m_Fell = false;
	}
	// Who has fallen where there is no way out of (Colliders.h WayOut: a ledge at the foot of the cliffs) goes back to the last place that had one
	// (the director 2026-12-26: a hard block). Looked at while they try to move: soon after a fall, or when they get nowhere.
	void UpdateStuck(const GB::CharacterInput& in, float dt)
	{
		if (m_FixedCamera || !m_Solo.empty() || m_Player.IsAirborne()) return;
		const glm::vec2 me(m_Player.GetPosition().x, m_Player.GetPosition().z);
		if (m_Player.JustLanded() && m_Player.GetLandingSpeed() > 6.0f) { m_Fell = true; m_StuckPush = 1.5f; }
		if (m_Trail.empty() || glm::distance(m_Trail.back(), me) > 2.0f)
		{
			m_Trail.push_back(me);
			if (m_Trail.size() > 60) m_Trail.erase(m_Trail.begin());
		}
		if (!m_Fell && glm::distance(m_StuckFrom, me) > 6.0f) { m_StuckFrom = me; m_StuckPush = 0.0f; }
		if (glm::length(in.Move) > 0.3f || in.Jump) m_StuckPush += dt;
		if (m_StuckPush < 3.0f) return;
		m_StuckPush = 0.0f;
		m_StuckFrom = me;
		const auto out = [&](glm::vec2 p) { return WayOut(m_World, m_Player.Config, m_Content.Island, p, [this](const std::string& gate) { return m_Game.GateOpen(gate); }); };
		if (out(me)) { m_Fell = false; return; }
		for (size_t i = m_Trail.size(); i-- > 0;)
			if (out(m_Trail[i]))
			{
				PutPlayer(m_Trail[i]);
				m_StoryLine = m_Lang.Text("You climb back up");
				m_StoryAge = 0.0f;
				return;
			}
		ToBeach();
	}

	// The keys, all in a line, as they are now.
	std::string KeyLine() const
	{
		const std::string f = KeyOf("forward"), l = KeyOf("left"), b = KeyOf("back"), r = KeyOf("right");
		const bool letters = f.size() == 1 && l.size() == 1 && b.size() == 1 && r.size() == 1;
		const std::string walk = letters ? f + l + b + r : f + "/" + l + "/" + b + "/" + r;
		std::string line = m_Lang.Text("{0} walk - {1} run - {2} jump - click strike - 1-9/wheel tool - {3} use", walk, KeyOf("run"), KeyOf("jump"), KeyOf("use"));
		if (m_Game.GardenOpen()) line += " - " + m_Lang.Text("{0} eat", KeyOf("eat"));
		return line + " - " + m_Lang.Text("{0} upgrades - {1} explore (x2: keep it)", KeyOf("upgrades"), KeyOf("look"));
	}

	void DrawSaves(float w, float h)
	{
		const float s = m_UiScale, line = ImGui::GetTextLineHeight(), wide = std::min(560.0f * s, w - 40.0f * s), tall = 2.0f * line + 22.0f * s, gap = 10.0f * s;
		const float small = 0.9f * ImGui::GetFontSize();
		const float full = 2.0f * line + 40.0f * s + 4.0f * (tall + gap) + line + 22.0f * s;
		const float x = 0.5f * (w - wide), top = std::max(10.0f * s, 0.5f * (h - full));
		ImDrawList* dl = ImGui::GetForegroundDrawList();
		m_Holo.Begin(dl, HandPane(w, h), 0, false);
		m_Holo.TakeMouse();
		m_Holo.Glass(dl, { x - 20.0f * s, top - 14.0f * s }, { x + wide + 20.0f * s, top + full });
		m_Holo.Lift(18.0f);
		const ImVec2 mouse = ImGui::GetIO().MousePos, moved = ImGui::GetIO().MouseDelta;
		const bool click = ImGui::IsMouseClicked(ImGuiMouseButton_Left), moves = moved.x != 0.0f || moved.y != 0.0f || click;
		dl->AddText({ x, top }, Holo::Text, m_Lang.Text("Saved games").c_str());
		dl->AddText(ImGui::GetFont(), small, { x, top + line + 4.0f * s }, Holo::Dim, m_Lang.Text(m_Title ? "Autosave" : "Autosave: your game is saved before you change").c_str());
		float y = top + 2.0f * line + 20.0f * s;
		// the arrows go over what can be taken: the three games, the one set aside when there is one, and back
		const std::vector<int> open = m_SaveBefore.Reads ? std::vector<int>{ 0, 1, 2, 3, 4 } : std::vector<int>{ 0, 1, 2, 4 };
		bool taken = false;
		int on = open[static_cast<size_t>(m_Menu.Walk(static_cast<int>(open.size()), taken))];
		int pick = taken ? on : -1;
		const auto point = [&](int index, ImVec2 a, ImVec2 b)
		{
			if (mouse.x < a.x || mouse.x > b.x || mouse.y < a.y || mouse.y > b.y) return;
			if (moves) { on = index; m_Menu.Choose(static_cast<int>(std::find(open.begin(), open.end(), index) - open.begin())); }
			if (click) pick = index;
		};
		const auto row = [&](int index, const std::string& name, const std::string& what, const std::string& times, bool here, bool can)
		{
			const ImVec2 a(x, y), b(x + wide, y + tall);
			if (can) point(index, a, b);
			const bool lit = can && on == index;
			dl->AddRectFilled(a, b, lit ? Rgba(24, 92, 116, 240) : Rgba(10, 48, 66, 230), 6.0f * s);
			dl->AddRect(a, b, lit ? Holo::Amber : Rgba(120, 220, 240, 90), 6.0f * s, 0, (lit ? 2.0f : 1.2f) * s);
			dl->AddText({ a.x + 14.0f * s, a.y + 8.0f * s }, here ? Holo::Amber : can ? Holo::Text : Holo::Dim, name.c_str());
			const float tw = small / ImGui::GetFontSize() * ImGui::CalcTextSize(times.c_str()).x;
			dl->AddText(ImGui::GetFont(), small, { b.x - tw - 14.0f * s, a.y + 9.0f * s }, Holo::Dim, times.c_str());
			dl->AddText({ a.x + 14.0f * s, a.y + 12.0f * s + line }, can ? Holo::Text : Holo::Dim, what.c_str());
			y += tall + gap;
		};
		for (int i = 0; i < kSaveSlots; ++i)
		{
			const SaveInfo& info = m_SaveList[static_cast<size_t>(i)];
			const bool here = i + 1 == m_Slot && (info.Exists || !m_Title);
			row(i, here ? m_Lang.Text(m_Title ? "Game {0}, the last you played" : "Game {0}, the one you play", i + 1) : m_Lang.Text("Game {0}", i + 1), SaveLine(info), SaveTimes(info), here, true);
		}
		if (m_SaveBefore.Reads) row(3, m_Lang.Text("Bring back the one before the last new game of game {0}", m_Slot), SaveLine(m_SaveBefore), SaveTimes(m_SaveBefore), false, true);
		else row(3, m_Lang.Text("No game set aside"), m_Lang.Text("A new game keeps the one before it here"), "", false, false);
		const std::string back = m_Lang.Text("Back");
		const ImVec2 ba(x, y), bb(x + ImGui::CalcTextSize(back.c_str()).x + 28.0f * s, y + line + 10.0f * s);
		point(4, ba, bb);
		dl->AddRectFilled(ba, bb, on == 4 ? Rgba(24, 92, 116, 240) : Rgba(10, 48, 66, 230), 6.0f * s);
		dl->AddRect(ba, bb, on == 4 ? Holo::Amber : Rgba(120, 220, 240, 90), 6.0f * s, 0, (on == 4 ? 2.0f : 1.2f) * s);
		dl->AddText({ x + 14.0f * s, y + 5.0f * s }, Holo::Text, back.c_str());
		m_Holo.End();
		if (pick >= 0) PickSave(pick);
	}

	// The save's HUD: a quiet "Saved" by the bottom right for a moment after each save; a notice (what was earned while away, a damaged
	// save, a new game) under the top for 8 s; and, paused or in the start menu, the menus.
	void DrawSaveUi(float w, float h)
	{
		const float s = m_UiScale;
		ImDrawList* dl = ImGui::GetForegroundDrawList();
		if (const float since = m_Time - m_SavedAt; since >= 0.0f && since < 2.0f && !m_SavePath.empty())
		{
			const int alpha = static_cast<int>(200.0f * std::clamp(std::min(since / 0.2f, (2.0f - since) / 0.6f), 0.0f, 1.0f));
			const std::string t = m_Lang.Text("Saved");
			const ImVec2 sz = ImGui::CalcTextSize(t.c_str());
			dl->AddText({ w - sz.x - 18.0f * s, h - sz.y - 64.0f * s }, Rgba(228, 248, 252, alpha), t.c_str());
		}
		if (!m_SaveNotice.empty() && m_SaveNoticeAt >= 0.0f)
		{
			const float since = m_Time - m_SaveNoticeAt;
			if (since > 8.0f) m_SaveNotice.clear();
			else
			{
				const float alpha = std::clamp(std::min(since / 0.3f, (8.0f - since) / 0.8f), 0.0f, 1.0f);
				const ImVec2 sz = ImGui::CalcTextSize(m_SaveNotice.c_str());
				const ImVec2 p0((w - sz.x) * 0.5f - 18.0f * s, h * 0.2f), p1((w + sz.x) * 0.5f + 18.0f * s, h * 0.2f + sz.y + 20.0f * s);
				m_Holo.Begin(dl, MiddlePane(w, p0.y), 0);
				m_Holo.Glass(dl, p0, p1, m_SaveNoticeWrong ? Holo::Red : Holo::Amber, alpha);
				dl->AddText({ (w - sz.x) * 0.5f, p0.y + 10.0f * s }, Rgba(228, 248, 252, static_cast<int>(240.0f * alpha)), m_SaveNotice.c_str());
				m_Holo.End();
			}
		}
		if (m_Paused) DrawMenus(w, h);
	}

	void DrawSleep(float w, float h)
	{
		const float since = m_Time - m_SleepAt, fade = std::max(m_Content.Hand.SleepFade, 0.1f);
		if (since < 0.0f || since > fade + 9.0f) return;
		ImDrawList* dl = ImGui::GetForegroundDrawList();
		const float s = m_UiScale;
		if (since < fade) dl->AddRectFilled({ 0.0f, 0.0f }, { w, h }, Rgba(4, 6, 12, static_cast<int>(255.0f * std::sin(glm::pi<float>() * since / fade))));
		if (since < 0.5f * fade) return;
		const DaySummary& d = m_SleepSummary;
		const float alpha = std::clamp(std::min((since - 0.5f * fade) / 0.4f, (fade + 9.0f - since) / 0.8f), 0.0f, 1.0f);
		const int al = static_cast<int>(240.0f * alpha);
		std::vector<std::pair<std::string, ImU32>> lines;
		lines.push_back({ m_Lang.Text("Day {0} ends", d.Day), Rgba(255, 190, 92, al) });
		// who sold what (the director 2026-12-22: the automatons got the coins of the logs they felled, and it confused): what you sold, and
		// what the chutes and the automatons sold on their own; what they produced is counted in trees and stones below
		lines.push_back({ m_Lang.Text("Coins earned: {0}", Big(static_cast<double>(d.Coins))), Rgba(228, 248, 252, al) });
		lines.push_back({ m_Lang.Text("Sold by you: {0} - sold on their own (chutes and automatons): {1}", Big(static_cast<double>(d.SoldByYou)), Big(static_cast<double>(d.SoldAlone))),
			Rgba(146, 190, 202, al) });
		lines.push_back({ m_Lang.Text("Trees felled: {0} (the automatons: {1})", d.Felled, d.BotFelled), Rgba(228, 248, 252, al) });
		if (d.Stones > 0) lines.push_back({ m_Lang.Text("Stones the masons brought: {0}", d.Stones), Rgba(228, 248, 252, al) });
		std::string built;
		for (size_t i = 0; i < d.Built.size() && i < 3; ++i) built += (built.empty() ? "" : ", ") + m_Lang.Name("goal", d.Built[i], d.Built[i]);
		if (d.Built.size() > 3) built += " " + m_Lang.Text("and {0} more", static_cast<int>(d.Built.size()) - 3);
		lines.push_back({ m_Lang.Text("Built: {0}", built.empty() ? m_Lang.Text("nothing new") : built), Rgba(228, 248, 252, al) });
		if (d.Recharged > 0) lines.push_back({ m_Lang.Text("Automatons recharged: {0}", d.Recharged), Rgba(120, 210, 255, al) });
		lines.push_back({ d.Night > 0 ? m_Lang.Text("The night leaves you +{0}", Big(static_cast<double>(d.Night))) : m_Lang.Text("The night was empty: earn coins and sleep again"),
			d.Night > 0 ? Rgba(255, 215, 100, al) : Rgba(146, 190, 202, al) });
		lines.push_back({ m_Lang.Text("Day {0} begins", d.Day + 1), Rgba(146, 190, 202, al) });
		float bw = 0.0f, bh = 0.0f;
		for (const auto& [l, c] : lines) { const ImVec2 sz = ImGui::CalcTextSize(l.c_str()); bw = std::max(bw, sz.x); bh += sz.y + 8.0f * s; }
		const ImVec2 p0((w - bw) * 0.5f - 24.0f * s, h * 0.28f), p1((w + bw) * 0.5f + 24.0f * s, h * 0.28f + bh + 28.0f * s);
		m_Holo.Begin(dl, MiddlePane(w, 0.5f * (p0.y + p1.y)), 0);
		m_Holo.Glass(dl, p0, p1, Holo::Amber, alpha);
		float y = p0.y + 14.0f * s;
		for (const auto& [l, c] : lines)
		{
			const ImVec2 sz = ImGui::CalcTextSize(l.c_str());
			dl->AddText({ (w - sz.x) * 0.5f, y }, c, l.c_str());
			y += sz.y + 8.0f * s;
		}
		m_Holo.End();
	}

	// ---- the mine (mine.json, Mine.cpp, MineShape.h, MineView.h): a place of its own, far from the island in the same coordinates

	bool InMine() const
	{
		const glm::vec3 p = m_FixedCamera ? m_FixedPos : m_Title ? m_TitleEye : m_Player.GetPosition();
		return m_Solo.empty() && m_MineShape.Contains({ p.x, p.z });
	}

	// The cave's mouth on the island: where E goes in.
	bool MineMouth(glm::vec3& at) const
	{
		for (const auto& c : m_Content.Island.Caves)
			if (c.Id == m_Content.Mine.Cave)
			{
				const glm::vec2 w = PlanToWorld({ c.At.x, c.At.y - 0.6f });
				at = { w.x, GroundAt(w) + 1.4f, w.y };
				return true;
			}
		return false;
	}

	void PlaceInMine(glm::vec2 xz, float height)
	{
		m_MineWorld.GroundHeight = [this](float x, float z) { return m_MineShape.Floor(m_MineShape.Plan({ x, z })); };
		m_Player.SetPosition(m_MineWorld, xz.x, xz.y, m_Yaw);
		// (up on the walkway: SetPosition put the feet on the floor under it)
		if (height > 2.0f && m_MineShape.DeckGround(m_MineShape.Plan(xz)) < height + 0.5f)
		{
			m_MineWorld.GroundHeight = [this](float x, float z) { return m_MineShape.DeckGround(m_MineShape.Plan({ x, z })); };
			m_Player.SetPosition(m_MineWorld, xz.x, xz.y, m_Yaw);
		}
		BuildMineWorld();
	}

	void BuildMineWorld()
	{
		m_MineWorld.GroundHeight = [this](float x, float z) { return m_MineShape.Ground({ x, z }, m_Player.GetStableGround(), m_MineNow); };
		m_MineNow = m_Game.MineOpenNow();
		m_MineWorld.Solids.clear();
		m_MineShape.Solids(m_MineWorld.Solids, m_MineNow);
		// (a thing come back where one stands lets one step out of it)
		const glm::vec3 p = m_Player.GetPosition();
		std::erase_if(m_MineWorld.Solids, [&](const GB::SolidObstacle& o)
		{
			const glm::vec2 q = glm::vec2(p.x, p.z) - o.Center;
			const float c = std::cos(o.Yaw), s = std::sin(o.Yaw);
			return p.y < o.Top && std::abs(c * q.x - s * q.y) < o.HalfSize.x && std::abs(s * q.x + c * q.y) < o.HalfSize.y;
		});
		for (size_t i = 0; i <= m_Content.Mine.Bells.size(); ++i)   // the bells' posts and the points' lever
		{
			if (i < m_Content.Mine.Bells.size() ? !m_Game.BellOpen(static_cast<int>(i)) : m_Content.Mine.Way.empty()) continue;
			const glm::vec3 w = m_MineShape.World(i < m_Content.Mine.Bells.size() ? m_Content.Mine.Bells[i].At : m_Content.Mine.Switch.At);
			GB::SolidObstacle o;
			o.Round = true;
			o.Center = { w.x, w.z };
			o.HalfSize = glm::vec2(0.14f);
			o.Bottom = 0.0f;
			o.Top = 1.4f;
			m_MineWorld.Solids.push_back(o);
		}
		// the wagons: solid for who walks
		if (m_Game.Riding()) return;
		for (int k = 0; k < m_Game.TrainWagons(); ++k)
		{
			const glm::mat4 m = m_Mine.Started() ? m_Mine.WagonMatrix(m_Game, k) : glm::mat4(1.0f);
			GB::SolidObstacle o;
			o.Center = { m[3].x, m[3].z };
			o.HalfSize = { 0.52f, 0.78f };
			o.Yaw = std::atan2(m[2].x, m[2].z);
			o.Bottom = 0.0f;
			o.Top = 1.15f;
			m_MineWorld.Solids.push_back(o);
		}
	}

	// Each frame before the player's step: the way in and out, riding, and walking inside.
	void UpdateMine(GB::CharacterInput& in, float dt)
	{
		if (!m_MineShape.Ready() || !m_Game.MineOpen()) return;
		m_Mine.Prepare(m_MineShape, m_HasLook, m_Game.MineOpenNow());   // (its meshes, on a thread, before anybody comes)
		MineState& mine = m_Game.Mine;
		if (m_GateClock >= 0.0f)
		{
			const float before = m_GateClock;
			m_GateClock += dt;
			in = {};
			if (before < 0.35f && m_GateClock >= 0.35f)
			{
				if (m_GateIn)
				{
					m_Yaw = 0.0f;
					m_Pitch = 0.0f;
					const glm::vec3 w = m_MineShape.World(m_Content.Mine.Inside);
					PlaceInMine({ w.x, w.z }, 0.0f);
				}
				else if (glm::vec3 mouth; MineMouth(mouth))
				{
					m_Yaw = kPi;
					m_Pitch = 0.0f;
					UpdateObstacles();
					m_Player.SetPosition(m_World, mouth.x, mouth.z + 2.6f, m_Yaw);
				}
			}
			if (m_GateClock > 0.9f) m_GateClock = -1.0f;
		}
		if (mine.Tips != m_TipsSeen)
		{
			// a load sold at the tip: said to who is in the mine (the coins line shows it outside)
			if (InMine() && mine.Tips > m_TipsSeen)
			{
				AddFloater(m_Lang.Text("Tipped: +{0}", Big(mine.LastTip.Coins) + " " + ResourceName("coin", 2)), Rgba(255, 215, 100), true);
				const glm::vec3 at = m_MineShape.World(m_Content.Mine.TipAt, 0.9f);
				m_Fx.Coins(at, mine.LastTip.Coins);
				PlaySfx("coins", 0.7f, 0.03f, &at);
			}
			m_TipsSeen = mine.Tips;
		}
		mine.InWay = OthersInWay();
		if (!InMine()) return;

		// the wheels over the joints of the rails
		if (std::abs(mine.Train.V) > 0.4f && (m_RailClock += std::abs(mine.Train.V) * dt) > 2.2f)
		{
			m_RailClock = 0.0f;
			const glm::vec3 at = m_MineShape.World(m_MineShape.Line(mine.Train.Route).At(mine.Train.S), 0.3f);
			PlaySfx("hit_stone", 0.12f + 0.02f * std::abs(mine.Train.V), 0.1f, &at);
		}
		if (mine.Train.Braking && m_Mine.Started())
		{
			// the shoes on the wheels: sparks behind them, and their squeal
			const float back = mine.Train.V > 0.0f ? -1.0f : 1.0f;
			for (int k = 0; k < m_Game.TrainWagons(); ++k)
			{
				const glm::mat4 w = m_Mine.WagonMatrix(m_Game, k);
				for (const float x : { -0.42f, 0.42f })
					if ((m_SparkTurn = (m_SparkTurn + 1) % 3) == 0) m_Fx.Sparks(glm::vec3(w * glm::vec4(x, 0.17f, 0.4f * back, 1.0f)), glm::vec3(w[2]) * back, 2);
			}
			if ((m_SquealClock -= dt) <= 0.0f)
			{
				m_SquealClock = 0.3f;
				const glm::vec3 at = glm::vec3(m_Mine.WagonMatrix(m_Game, 0)[3]);
				PlaySfx("squeal", 0.06f + 0.03f * std::abs(mine.Train.V), 0.08f, &at);
			}
		}
		else m_SquealClock = 0.0f;
		if (mine.Train.Bump) { m_Trauma = std::min(1.0f, m_Trauma + 0.45f); PlaySound("step_wood", 0.6f, 1.0f); }

		if (m_Game.Riding())
		{
			if (in.Jump && !m_PointsWasDown && !m_Content.Mine.Way.empty()) ThrowPoints();   // (from the wagon, before it is on them)
			m_PointsWasDown = in.Jump;
			const MineLine& line = m_MineShape.Line(mine.Train.Route);
			const glm::vec2 way = line.Dir(mine.Train.S);
			const glm::vec3 look = LookDirection();
			// W goes where one looks: in or out along the line
			const float along = look.x * way.x - look.z * way.y;
			if (!m_FixedCamera) m_Game.Drive(std::clamp(in.Move.y, -1.0f, 1.0f) * (along >= 0.0f ? 1.0f : -1.0f));
			const float heading = std::atan2(-way.x, way.y);   // (as a yaw: 0 inwards, to the left positive)
			if (m_RideHeading < 10.0f) m_Yaw += std::remainder(heading - m_RideHeading, 2.0f * kPi);   // the view turns with the wagon
			m_RideHeading = heading;
			const glm::vec3 w = m_MineShape.World(line.At(mine.Train.S));
			m_MineWorld.GroundHeight = [](float, float) { return 0.0f; };
			m_Player.SetPosition(m_MineWorld, w.x, w.z, m_Yaw);
			return;
		}
		m_RideHeading = 100.0f;
		BuildMineWorld();
		m_Player.Step(in, m_MineWorld, dt);
		{
			const glm::vec2 p = m_MineShape.Plan({ m_Player.GetPosition().x, m_Player.GetPosition().z });
			mine.InWay |= BeforeTrain(p, m_Player.GetPosition().y);
		}
	}

	// Somebody at `p` (the mine's plan) stands on the rails by the train.
	bool BeforeTrain(glm::vec2 p, float height) const
	{
		const MineState::TrainState& train = m_Game.Mine.Train;
		float off = 9.0f;
		const float s = m_MineShape.Line(train.Route).Nearest(p, &off), back = train.S + m_Content.Mine.WagonLength * static_cast<float>(m_Game.TrainWagons() - 1);
		return off < 1.15f && height < 1.5f && s > train.S - 4.0f && s < back + 4.0f;
	}
	bool OthersInWay() const
	{
		if (!m_Party.On() || m_Content.Mine.Empty()) return false;
		for (int i = 0; i < kPlayersMost; ++i)
			if (const CoopPose* p = m_Party.PoseOf(i); p && !(m_Game.Mine.Train.Aboard && m_Game.Mine.Train.Rider == i) && m_MineShape.Contains({ p->State.At.x, p->State.At.z }) && BeforeTrain(m_MineShape.Plan({ p->State.At.x, p->State.At.z }), p->State.At.y)) return true;
		return false;
	}

	template <class Consider>
	void LookAtMine(const Consider& consider)
	{
		if (m_Game.Riding()) return;
		const MineDef& d = m_Content.Mine;
		for (size_t i = 0; i < d.Veins.size(); ++i)
			if (m_Game.VeinOpen(static_cast<int>(i)))
			{
				// the point of the vein nearest to where one looks: it is wide
				const MineShape::VeinSpot& v = m_MineShape.Veins()[i];
				const glm::vec3 eye = EyePosition(), dir = LookDirection();
				const float t = std::clamp(glm::dot(v.At - eye, dir), 0.0f, 6.0f);
				glm::vec3 off = eye + dir * t - v.At;
				const float across = std::max(d.Veins[i].Size.x, d.Veins[i].Size.y);
				if (glm::length(off) > 0.75f * across) off *= 0.75f * across / glm::length(off);
				consider(Target::Kind::Vein, static_cast<int>(i), v.At + off, 0.6f);
			}
		for (size_t i = 0; i < d.Stops.size(); ++i)
			if (m_Game.PileCount(static_cast<int>(i)) > 0) consider(Target::Kind::Heap, static_cast<int>(i), m_MineShape.World(d.Stops[i].At, 0.5f), 0.9f);
		if (m_Mine.Started())
			for (int k = 0; k < m_Game.TrainWagons(); ++k)
				consider(Target::Kind::Wagon, k, glm::vec3(m_Mine.WagonMatrix(m_Game, k)[3]) + glm::vec3(0.0f, 0.8f, 0.0f), 0.8f);
		for (size_t i = 0; i < m_MineShape.Lamps().size(); ++i)
			if (const int s = d.LampSection[i]; !m_Game.MineLit(s)) { const glm::vec3& l = m_MineShape.Lamps()[i]; consider(Target::Kind::Lamp, s, m_MineShape.World({ l.x, l.y }, l.z), 0.5f); }
		if (!d.Way.empty()) consider(Target::Kind::Points, 0, m_MineShape.World(d.Switch.At, 0.8f), 0.45f);
		for (size_t i = 0; i < d.Bells.size(); ++i)
			if (m_Game.BellOpen(static_cast<int>(i))) consider(Target::Kind::Bell, static_cast<int>(i), m_MineShape.World(d.Bells[i].At, 1.5f), 0.45f);
		if (const MineDef::SaleBox& b = d.Box; !b.Element.empty() && (m_Game.StallOpen(b.Element) || m_Game.StallOffered(b.Element))) consider(Target::Kind::MineBox, 0, m_MineShape.World(b.At, 0.8f), 0.6f);
		if (m_Game.OreCarried() > 0) consider(Target::Kind::Tip, 0, m_MineShape.World(d.TipAt, 0.8f), 0.8f);
		consider(Target::Kind::MineGate, 1, m_MineShape.World({ d.Inside.x, d.Inside.y - 2.6f }, 1.4f), 1.0f);
	}

	// The points thrown, by their lever or from the wagon; said when they cannot be.
	void ThrowPoints()
	{
		const int to = 1 - m_Game.Mine.Train.Route;
		if (m_Game.SetRoute(to))
		{
			PlaySfx("points", 0.7f);
			AddFloater(to == 1 ? m_Lang.Text("Points: to the side gallery") : m_Lang.Text("Points: along the main line"), Rgba(255, 215, 100), false);
			return;
		}
		AddFloater(to == 1 && !m_Game.WayOpen() ? m_Lang.Text("The side gallery is in ruins: restore it first") : m_Lang.Text("The train stands on the points: take it back to the entrance"), Holo::Red, false);
		PlaySound("step_stone", 0.8f, 0.5f);
	}

	// E in the mine (and at its mouth). true: done.
	bool UseMine(const Target& t)
	{
		Game& g = m_Game;
		if (g.Riding())
		{
			g.Board(false);
			// off to the side with room
			const float s = g.Mine.Train.S;
			const glm::vec2 at = m_MineShape.Line(g.Mine.Train.Route).At(s), way = m_MineShape.Line(g.Mine.Train.Route).Dir(s), side(way.y, -way.x);
			glm::vec2 to = at + side * 1.1f;
			if (m_MineShape.Rock({ to.x, 1.0f, to.y }) > -0.45f) to = at - side * 1.1f;
			const glm::vec3 w = m_MineShape.World(to);
			m_Player.SetPosition(m_MineWorld, w.x, w.z, m_Yaw);
			BuildMineWorld();
			PlaySound("step_wood", 0.9f, 0.6f);
			return true;
		}
		switch (t.What)
		{
		case Target::Kind::MineGate:
			if (m_GateClock < 0.0f) { m_GateIn = t.Index == 0; m_GateClock = 0.0f; PlaySound("step_stone", 0.8f, 0.8f); }
			return true;
		case Target::Kind::Wagon:
			if (g.OreCarried() > 0)
			{
				if (const int n = g.LoadTrain(); n > 0)
				{
					AddFloater(m_Lang.Text("{0} into the wagon", std::to_string(n)), Holo::Green, false);
					PlaySfx("rock_break", 0.4f);
				}
				return true;
			}
			g.Board(true);
			PlaySound("step_wood", 0.8f, 0.8f);
			return true;
		case Target::Kind::Heap:
			if (g.TakeFromPile(t.Index) > 0) PlaySfx("pickup", 0.5f);
			return true;
		case Target::Kind::Points:
			ThrowPoints();
			return true;
		case Target::Kind::Bell:
			PlaySfx("bell", 0.6f, 0.02f, &t.Point);
			if (g.RingBell(t.Index)) AddFloater(m_Lang.Text("The train is coming"), Holo::Green, false);
			return true;
		case Target::Kind::MineBox:
			SellAt(m_Content.Mine.Box.Element, m_MineShape.World(m_Content.Mine.Box.At, 0.0f));
			return true;
		case Target::Kind::Tip:
			g.TipArms();
			return true;
		case Target::Kind::Lamp:
			RestoreMine(t.Index);
			return true;
		case Target::Kind::Vein:
			return true;
		default:
			return false;
		}
	}

	// A stretch of the mine restored: its ruins go in a cloud of dust, its lanterns are lit one after another (MineView).
	void RestoreMine(int section)
	{
		if (!m_Game.Restore(section)) { PlaySound("step_stone", 0.8f, 0.5f); return; }
		const MineDef& d = m_Content.Mine;
		int near = 0;
		for (const MineDef::Ruin& u : d.Ruins)
			if (u.Section == section && near < 6) { ++near; m_Fx.RockBreak(m_MineShape.World(u.At, 0.4f)); }
		PlaySfx("rock_break", 0.7f);
		m_Trauma = std::min(1.0f, m_Trauma + 0.15f);
		const MineDef::Section& s = d.Sections[static_cast<size_t>(section)];
		AddFloater(m_Lang.Text("Restored: {0}", m_Lang.Name("mineSection", s.Id, s.Id)), Rgba(255, 215, 100), true);
		OnBought();
		SaveNow();
	}

	std::string OreList(const std::map<std::string, int>& load) const
	{
		std::string what;
		for (const auto& [res, n] : load) if (n > 0 && m_Content.Mine.Ores.count(res)) what += (what.empty() ? "" : ", ") + std::to_string(n) + " " + ResourceName(res, n);
		return what;
	}

	void MineLabel(const Target& t, std::string& name, std::string& action, float& health) const
	{
		const Game& g = m_Game;
		const MineDef& d = m_Content.Mine;
		if (t.What == Target::Kind::MineGate)
		{
			name = m_Lang.Text("The mine");
			action = t.Index == 0 ? m_Lang.Text("[E] go in") : m_Lang.Text("[E] go out");
		}
		else if (t.What == Target::Kind::Vein)
		{
			const MineDef::Vein& v = d.Veins[static_cast<size_t>(t.Index)];
			const MineDef::Ore& ore = d.Ores.at(v.Resource);
			name = Dotted({ m_Lang.Text("Vein: {0}", ResourceName(v.Resource, 2)), m_Lang.Text("{0} with {1}", Strikes(VeinStrikes(g, t.Index)), ToolWord(g.Me().ToolId)),
				YieldText({ { v.Resource, ore.Yield } }), m_Lang.Text("{0} coins each", Big(g.ArrivalValue(v.Resource))) });
			health = g.Mine.Health[static_cast<size_t>(t.Index)] / ore.Health;
			action = g.VeinFull(t.Index) ? m_Lang.Text("Your arms are full: load the wagon") : m_Lang.Text("Click: strike it (+{0})", ore.Yield) + GestureHint(true, t.Index);
		}
		else if (t.What == Target::Kind::Wagon)
		{
			name = m_Lang.Text("Wagon") + "  -  " + std::to_string(g.TrainLoad()) + "/" + std::to_string(g.TrainCapacity());
			health = static_cast<float>(g.TrainLoad()) / static_cast<float>(g.TrainCapacity());
			action = g.OreCarried() > 0 ? (g.TrainLoad() < g.TrainCapacity() ? m_Lang.Text("[E] load your ore") : m_Lang.Text("Full: take it to the entrance"))
				: m_Lang.Text("[E] get in: {0} and {1} drive it", KeyOf("forward"), KeyOf("back"));
		}
		else if (t.What == Target::Kind::Heap)
		{
			name = OreList(g.Mine.Piles[static_cast<size_t>(t.Index)]);
			action = m_Lang.Text("A wagon stopped here loads itself - [E] take some");
		}
		else if (t.What == Target::Kind::Lamp)
		{
			const MineDef::Section& s = d.Sections[static_cast<size_t>(t.Index)];
			const std::string price = Big(s.Cost) + " " + ResourceName("coin", 2);
			name = m_Lang.Text("In ruins: {0}", m_Lang.Name("mineSection", s.Id, s.Id));
			action = !g.SectionOpen(t.Index) ? m_Lang.Text("Opens with: {0}", m_Lang.Name("mineWork", s.After, s.After))
				: g.CanRestore(t.Index) ? m_Lang.Text("[E] clear it and light its lanterns: {0}", price) : m_Lang.Text("To clear it and light its lanterns: {0}", price);
		}
		else if (t.What == Target::Kind::Points)
		{
			name = m_Lang.Text("Points") + "  -  " + (g.Mine.Train.Route == 1 ? m_Lang.Text("to the side gallery") : m_Lang.Text("along the main line"));
			action = g.Mine.Train.Route == 0 && !g.WayOpen() ? m_Lang.Text("The side gallery is in ruins: restore it first") : g.CanSwitch() ? m_Lang.Text("[E] throw them") : m_Lang.Text("The train stands on the points: take it back to the entrance");
		}
		else if (t.What == Target::Kind::Bell)
		{
			name = m_Lang.Text("Bell");
			action = m_Lang.Text("[E] call the train here");
		}
		else if (t.What == Target::Kind::MineBox) StallLabel(d.Box.Element, name, action);
		else if (t.What == Target::Kind::Tip)
		{
			double coins = 0.0;
			for (const auto& [res, n] : g.Me().Carried) if (d.Ores.count(res)) coins += g.ArrivalValue(res) * n;
			name = m_Lang.Text("The tip: ore is sold here");
			action = m_Lang.Text("[E] sell {0}: +{1}", OreList(g.Me().Carried), Big(std::floor(coins)) + " " + ResourceName("coin", 2));
		}
	}

	void MineLines(std::vector<std::string>& lines) const
	{
		const Game& g = m_Game;
		const std::string load = OreList(g.Mine.Train.Load);
		lines.push_back(m_Lang.Text("Wagon") + "   " + std::to_string(g.TrainLoad()) + "/" + std::to_string(g.TrainCapacity()));
		for (size_t at = 0; at < load.size();)   // what it carries, a row for each ("12 iron ore" -> iron ore, 12)
		{
			const size_t end = std::min(load.find(", ", at), load.size());
			const std::string one = load.substr(at, end - at);
			const size_t gap = one.find(' ');
			lines.push_back(gap == std::string::npos ? one : "  " + one.substr(gap + 1) + "   " + one.substr(0, gap));
			at = end + 2;
		}
		if (g.Mine.Restored.size() < m_Content.Mine.Sections.size()) lines.push_back(m_Lang.Text("Stretches lit") + "   " + std::to_string(g.Mine.Restored.size()) + "/" + std::to_string(m_Content.Mine.Sections.size()));
		if (!g.Mine.Miners.empty())
			for (size_t i = 0; i < m_Content.Mine.Stops.size(); ++i)
			{
				const MineDef::Stop& stop = m_Content.Mine.Stops[i];
				if (i > 0 && g.MineLevel("shoring") == 0) continue;
				lines.push_back(m_Lang.Name("mineStop", stop.Id, stop.Id) + "   " + std::to_string(g.PileCount(static_cast<int>(i))) + "/" + std::to_string(stop.Capacity));
			}
	}

	void DrawGate(float w, float h)
	{
		if (m_GateClock < 0.0f) return;
		const float a = m_GateClock < 0.35f ? m_GateClock / 0.35f : 1.0f - (m_GateClock - 0.35f) / 0.55f;
		ImGui::GetForegroundDrawList()->AddRectFilled({ 0.0f, 0.0f }, { w, h }, Rgba(4, 5, 9, static_cast<int>(255.0f * std::clamp(a, 0.0f, 1.0f))));
	}

	// The Mine tab: what is bought for it, a row each (mine.json works).
	// The tree of lights: four branches side by side, each lamp under the one it waits for; at the boat, what stays, what goes and the way out.
	void DrawLights(ImDrawList* dl, ImVec2 a, ImVec2 b, float s)
	{
		const RoundsDef& d = m_Content.Rounds;
		const Game& g = m_Game;
		ImFont *font = ImGui::GetFont(), *big = m_FontBig ? m_FontBig : font;
		const ImVec2 mouse = ImGui::GetIO().MousePos;
		const auto inside = [&](ImVec2 p, ImVec2 q) { return mouse.x >= p.x && mouse.x <= q.x && mouse.y >= p.y && mouse.y <= q.y; };
		const float line = font->FontSize, small = 0.9f * line;
		const std::string head = m_Lang.Text(g.Rounds.Lights == 1 ? "1 light to spend" : "{0} lights to spend", g.Rounds.Lights);
		dl->AddText(big, big->FontSize, { a.x, a.y }, Holo::Amber, head.c_str());
		std::string more = m_Lang.Text("Round {0}", g.Rounds.Done + 1);
		if (g.Rounds.Done > 0) more += "   -   " + m_Lang.Text("What you sell pays +{0} % for the rounds done", Pct(d.Remembers * static_cast<float>(g.Rounds.Done)));
		if (const VillagePart* v = g.NextVillagePart(); v && g.Rounds.Done > 0)
			more += "   -   " + m_Lang.Text("Village {0}/{1}", g.Village.Back.size(), m_Content.Village.Parts.size()) + (g.Rounds.Done + 1 < v->Round ? ": " + m_Lang.Text("{0}, round {1}", VillageName(v->Id), v->Round) : ": " + VillageName(v->Id));
		if (LitForTheBoat()) more += "   -   " + m_Lang.Text("{0} coins to the next light", Big(g.NextLight()));
		dl->AddText({ a.x + big->CalcTextSizeA(big->FontSize, 1e9f, 0.0f, head.c_str()).x + 26.0f * s, a.y + 0.5f * (big->FontSize - line) }, Holo::Dim, more.c_str());
		const float top = a.y + big->FontSize + 14.0f * s, foot = m_AtBoat ? 3.4f * line + 30.0f * s : 0.0f;
		const float gap = 14.0f * s, colW = (b.x - a.x - gap * static_cast<float>(d.Branches.size() - 1)) / static_cast<float>(std::max<size_t>(d.Branches.size(), 1));
		const float cardH = std::min((b.y - foot - top - line - 8.0f * s) / 3.0f - gap, 6.6f * line);
		std::string bought;
		for (size_t c = 0; c < d.Branches.size(); ++c)
		{
			const float x0 = a.x + static_cast<float>(c) * (colW + gap), x1 = x0 + colW;
			dl->AddText({ x0, top }, Holo::Cyan, m_Lang.Name("lampBranch", d.Branches[c], d.Branches[c]).c_str());
			float y = top + line + 8.0f * s;
			bool first = true;
			for (const LampDef& l : d.Lamps)
			{
				if (l.Branch != d.Branches[c]) continue;
				const bool has = g.HasLamp(l.Id), open = has || g.LampOpen(l.Id), can = g.CanBuyLamp(l.Id);
				const ImVec2 p(x0, y), q(x1, y + cardH);
				const bool hover = inside(p, q);
				if (!first) dl->AddLine({ x0 + 0.5f * colW, y - gap }, { x0 + 0.5f * colW, y }, Holo::Fade(has ? Holo::Amber : Holo::Cyan, has ? 0.9f : 0.35f), 2.0f * s);
				first = false;
				dl->AddRectFilled(p, q, has ? Rgba(74, 56, 22, 240) : hover && can ? Rgba(22, 88, 112, 245) : Rgba(10, 48, 66, open ? 240 : 150), 8.0f * s);
				if (can) dl->AddRect(p, q, Rgba(255, 190, 92, 170 + static_cast<int>(70.0f * std::sin(static_cast<float>(ImGui::GetTime()) * 5.0f))), 8.0f * s, 0, 2.0f * s);
				dl->PushClipRect(p, q, true);
				dl->AddText({ x0 + 12.0f * s, y + 8.0f * s }, has ? Holo::Amber : open ? Holo::Text : Holo::Dim, m_Lang.Name("lamp", l.Id, l.Id).c_str());
				dl->AddText(font, small, { x0 + 12.0f * s, y + 12.0f * s + line }, open ? Holo::Green : Holo::Dim, m_Lang.Text(l.Does).c_str(), nullptr, colW - 24.0f * s);
				const std::string state = has ? m_Lang.Text("it burns") : !open ? m_Lang.Text("after: {0}", m_Lang.Name("lamp", l.Requires, l.Requires)) : m_Lang.Text(l.Cost == 1 ? "1 light" : "{0} lights", l.Cost);
				dl->AddText(font, small, { x0 + 12.0f * s, y + cardH - small - 8.0f * s }, has || can ? Holo::Amber : Holo::Dim, state.c_str());
				dl->PopClipRect();
				if (hover && can && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) bought = l.Id;
				y += cardH + gap;
			}
		}
		if (m_AtBoat)
		{
			const auto list = [&](const std::vector<std::string>& of) { std::string all; for (const std::string& w : of) all += (all.empty() ? "" : ", ") + m_Lang.Text(w); return all; };
			const float y = b.y - foot + 14.0f * s;
			dl->AddLine({ a.x, y - 8.0f * s }, { b.x, y - 8.0f * s }, Holo::Fade(Holo::Cyan, 0.4f), 1.0f * s);
			dl->AddText({ a.x, y }, Holo::Green, m_Lang.Text("Stay: {0}", list(d.Stays)).c_str());
			dl->AddText({ a.x, y + line + 4.0f * s }, Holo::Amber, m_Lang.Text("Begin again: {0}", list(d.Goes)).c_str());
			dl->AddText({ a.x, y + 2.0f * line + 8.0f * s }, Holo::Dim, m_Lang.Text("The game as it is now is kept in Saved games").c_str());
			const std::string go = m_Lang.Text("[E] leave the island");
			const ImVec2 ts = big->CalcTextSizeA(big->FontSize, 1e9f, 0.0f, go.c_str()), q(b.x, y + ts.y + 24.0f * s), p(b.x - ts.x - 44.0f * s, y);
			const bool hover = inside(p, q);
			dl->AddRectFilled(p, q, hover ? Rgba(255, 206, 120) : Holo::Amber, 8.0f * s);
			dl->AddText(big, big->FontSize, { p.x + 22.0f * s, p.y + 12.0f * s }, Rgba(10, 30, 40), go.c_str());
			if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) { GoAboard(); return; }
		}
		if (!bought.empty() && m_Game.BuyLamp(bought)) { PlaySfx("lamp", 0.7f, 0.04f); UpdateObstacles(); }
	}

	void DrawMine(ImDrawList* dl, ImVec2 a, ImVec2 b, float s)
	{
		const ImU32 text = Holo::Text, dim = Holo::Dim, gold = Holo::Amber, sea = Holo::Cyan, green = Holo::Green, red = Holo::Red;
		const Game& g = m_Game;
		const MineDef& d = m_Content.Mine;
		ImFont* big = m_FontBig ? m_FontBig : ImGui::GetFont();
		const float line = ImGui::GetTextLineHeight();
		const ImVec2 mouse = ImGui::GetIO().MousePos;
		dl->AddText({ a.x, a.y }, dim, m_Lang.Text("Pick the veins, load the wagon and drive it to the entrance: there it is tipped and sold").c_str());
		dl->AddText({ a.x, a.y + line + 4.0f * s }, sea, m_Lang.Text("Ore sold: {0}, for {1} coins ({2} picked by you, {3} by the miners)", Big(g.Mine.Sold), Big(static_cast<double>(g.Mine.Coins)), Big(g.Mine.Mined), Big(g.Mine.ByMiners)).c_str());
		const float rowH = std::min(line * 2.0f + big->FontSize + 30.0f * s, (b.y - a.y - 2.0f * line - 16.0f * s) / static_cast<float>(d.Works.size() + 1));
		float y = a.y + 2.0f * line + 16.0f * s;
		std::string buy;
		const float drill = d.MinerSeconds / (1.0f + d.MinerDrill * static_cast<float>(g.MineLevel("drill")));
		const float next = d.MinerSeconds / (1.0f + d.MinerDrill * static_cast<float>(g.MineLevel("drill") + 1));
		{
			// the stretches in ruins: the cheapest one can restore now
			int which = -1;
			for (int i = 0; i < static_cast<int>(d.Sections.size()); ++i)
				if (!g.MineLit(i) && (which < 0 || std::pair(!g.SectionOpen(i), d.Sections[static_cast<size_t>(i)].Cost) < std::pair(!g.SectionOpen(which), d.Sections[static_cast<size_t>(which)].Cost))) which = i;
			const bool done = which < 0, open = !done && g.SectionOpen(which), can = !done && g.CanRestore(which);
			const ImVec2 r0(a.x, y), r1(b.x, y + rowH - 6.0f * s);
			const bool hover = mouse.x >= r0.x && mouse.x <= r1.x && mouse.y >= r0.y && mouse.y <= r1.y;
			dl->AddRectFilled(r0, r1, hover && open ? Rgba(22, 88, 112, 240) : Rgba(10, 48, 66, open || done ? 235 : 150), 8.0f * s);
			if (can) dl->AddRect(r0, r1, Rgba(255, 190, 92, 200), 8.0f * s, 0, 2.0f * s);
			const std::string name = m_Lang.Text("Restore the mine");
			dl->AddText(big, big->FontSize, { r0.x + 16.0f * s, r0.y + 8.0f * s }, text, name.c_str());
			dl->AddText({ r0.x + 30.0f * s + big->CalcTextSizeA(big->FontSize, 1e9f, 0.0f, name.c_str()).x, r0.y + 8.0f * s + big->FontSize - line }, gold, (std::to_string(g.Mine.Restored.size()) + "/" + std::to_string(d.Sections.size())).c_str());
			const std::string gain = done ? m_Lang.Text("Every stretch is clear and lit") : m_Lang.Text("Next: {0}. Cleared and lit, a miner can work there", m_Lang.Name("mineSection", d.Sections[static_cast<size_t>(which)].Id, d.Sections[static_cast<size_t>(which)].Id));
			dl->AddText({ r0.x + 16.0f * s, r0.y + big->FontSize + 12.0f * s }, open || done ? green : dim, gain.c_str());
			std::string status;
			if (!done && !open) status = m_Lang.Text("Opens with: {0}", m_Lang.Name("mineWork", d.Sections[static_cast<size_t>(which)].After, ""));
			else if (!done && !can) status = m_Lang.Text("Not enough coins");
			if (!status.empty()) dl->AddText({ r0.x + 16.0f * s, r0.y + big->FontSize + line + 16.0f * s }, open ? red : dim, status.c_str());
			if (open || done)
			{
				const std::string price = done ? m_Lang.Text("Complete") : m_Lang.Text("Buy for {0}", Big(d.Sections[static_cast<size_t>(which)].Cost) + " " + ResourceName("coin", 2));
				const ImVec2 bs = ImGui::CalcTextSize(price.c_str());
				const ImVec2 b0(r1.x - bs.x - 36.0f * s, r0.y + (rowH - 6.0f * s - bs.y - 16.0f * s) * 0.5f), b1(r1.x - 12.0f * s, b0.y + bs.y + 16.0f * s);
				dl->AddRectFilled(b0, b1, can ? (hover ? Rgba(255, 206, 120) : Holo::Amber) : Rgba(16, 54, 68, 200), 6.0f * s);
				dl->AddText({ b0.x + 12.0f * s, b0.y + 8.0f * s }, can ? Rgba(10, 30, 40) : done ? gold : dim, price.c_str());
			}
			if (hover && can && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) RestoreMine(which);
			y += rowH;
		}
		for (const MineDef::Work& k : d.Works)
		{
			const int level = g.MineLevel(k.Id), most = g.MineWorkMost(k.Id);
			const bool open = g.MineWorkOpen(k.Id), can = g.CanBuyMineWork(k.Id), done = level >= k.Levels;
			const ImVec2 r0(a.x, y), r1(b.x, y + rowH - 6.0f * s);
			const bool hover = mouse.x >= r0.x && mouse.x <= r1.x && mouse.y >= r0.y && mouse.y <= r1.y;
			dl->AddRectFilled(r0, r1, hover && open ? Rgba(22, 88, 112, 240) : Rgba(10, 48, 66, open ? 235 : 150), 8.0f * s);
			if (can) dl->AddRect(r0, r1, Rgba(255, 190, 92, 200), 8.0f * s, 0, 2.0f * s);
			const std::string name = m_Lang.Name("mineWork", k.Id, k.Id);
			dl->AddText(big, big->FontSize, { r0.x + 16.0f * s, r0.y + 8.0f * s }, open ? text : dim, name.c_str());
			dl->AddText({ r0.x + 30.0f * s + big->CalcTextSizeA(big->FontSize, 1e9f, 0.0f, name.c_str()).x, r0.y + 8.0f * s + big->FontSize - line }, gold, (std::to_string(level) + "/" + std::to_string(k.Levels)).c_str());
			std::string gain;
			if (k.Id == "shoring") gain = m_Lang.Text("Opens the gallery to the great chamber: malachite, hematite, silver and quartz");
			else if (k.Id == "wagon") gain = m_Lang.Text("One more wagon behind: the train carries {0} -> {1}", g.TrainCapacity(), g.TrainCapacity() + d.WagonCapacity);
			else if (k.Id == "miner") gain = m_Lang.Text("An automaton picks the next vein, alone: its ore waits at the wagon's stop");
			else if (k.Id == "drill") gain = done ? m_Lang.Text("Each miner finishes a vein every {0} s", m_Lang.Num(drill, 1)) : m_Lang.Text("Each miner finishes a vein every {0} -> {1} s", m_Lang.Num(drill, 1), m_Lang.Num(next, 1));
			else if (k.Id == "haul") gain = m_Lang.Text("The train goes alone from the stops to the tip and sells; it waits for you if you get in");
			dl->AddText({ r0.x + 16.0f * s, r0.y + big->FontSize + 12.0f * s }, open ? green : dim, gain.c_str());
			std::string status;
			if (!open) status = m_Lang.Text("Opens with: {0}", m_Lang.Name("mineWork", k.After, k.After));
			else if (!done && level >= most) status = m_Lang.Text(g.MineLevel("shoring") > 0 ? "No lit vein left without a miner: restore another stretch" : "No lit vein left without a miner: restore another stretch or shore the gallery");
			else if (!done && !can) status = m_Lang.Text("Not enough coins");
			if (!status.empty()) dl->AddText({ r0.x + 16.0f * s, r0.y + big->FontSize + line + 16.0f * s }, open ? red : dim, status.c_str());
			if (open)
			{
				const std::string price = done ? m_Lang.Text("Complete") : m_Lang.Text("Buy for {0}", Big(g.MineWorkCost(k.Id)) + " " + ResourceName("coin", 2));
				const ImVec2 bs = ImGui::CalcTextSize(price.c_str());
				const ImVec2 b0(r1.x - bs.x - 36.0f * s, r0.y + (rowH - 6.0f * s - bs.y - 16.0f * s) * 0.5f), b1(r1.x - 12.0f * s, b0.y + bs.y + 16.0f * s);
				dl->AddRectFilled(b0, b1, can ? (hover ? Rgba(255, 206, 120) : Holo::Amber) : Rgba(16, 54, 68, 200), 6.0f * s);
				dl->AddText({ b0.x + 12.0f * s, b0.y + 8.0f * s }, can ? Rgba(10, 30, 40) : done ? gold : dim, price.c_str());
			}
			if (hover && can && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) buy = k.Id;
			y += rowH;
		}
		if (!buy.empty() && m_Game.BuyMineWork(buy)) { OnBought(); SaveNow(); }
	}

	// --state=mine, mine_chamber, mine_ride, mine_branch, mine_auto, mine_panel, mine_gate: the mine for the captures, everything before it built.
	bool ApplyMineState(const std::string& state)
	{
		if (!m_MineShape.Ready()) return false;
		Game& g = m_Game;
		for (SiteInstance& site : g.Sites) if (site.Target->Id != "house5") { site.Built = true; site.Delivered = site.Target->Amount; }
		for (const char* tool : { "axe", "pick" }) g.Owned.insert(tool);
		g.Me().ToolId = "pick";
		g.Stock["coin"] = 640000;
		glm::vec2 at = m_Content.Mine.Inside;
		float yaw = 0.0f, pitch = -4.0f, height = 0.0f;
		g.Mine.Train.Load = { { "ore", 34 }, { "iron_ore", 12 } };
		// mine_dark: as one finds it; mine_first: its first stretch restored; mine_cave: the chamber just open, in ruins
		const bool ruins = state == "mine_dark" || state == "mine_lantern" || state == "mine_first" || state == "mine_cave";   // (mine_lantern: with the hand lantern)
		if (state == "mine_lantern") g.Owned.insert("lantern");
		if (state == "mine" || ruins) g.Mine.Train.S = 4.8f;
		if (ruins) g.Mine.Train.Load.clear();
		if (state == "mine_first") g.Mine.Restored = { "entrada" };
		if (state == "mine_cave") { g.Mine.Works = { { "shoring", 1 } }; g.Mine.Restored = { "entrada", "ramal", "galeria" }; at = { 1.8f, 41.4f }; }
		if (!ruins) for (const MineDef::Section& k : m_Content.Mine.Sections) if (k.After.empty() || (state != "mine" && state != "mine_gate")) g.Mine.Restored.insert(k.Id);
		if (state != "mine" && state != "mine_gate" && !ruins)
		{
			g.Mine.Works = { { "shoring", 1 }, { "miner", state == "mine_auto" ? 8 : 5 }, { "drill", 2 }, { "wagon", state == "mine_ride" ? 0 : 2 }, { "haul", state == "mine_auto" ? 1 : 0 } };
			g.HireMiners();
			g.Mine.Train.Load = { { "malachite", 40 }, { "hematite", 38 }, { "quartz", 12 } };
			g.Mine.Train.S = 47.0f;
			for (int k = 0; k < 90 * 20; ++k) g.Tick(0.05f);
			at = { 1.8f, 41.4f };
		}
		m_Mine.Prepare(m_MineShape, m_HasLook, g.MineOpenNow());
		if (state == "mine_deck") { at = { -9.9f, 61.2f }; yaw = 200.0f; pitch = -14.0f; height = 4.0f; }
		if (state == "mine_ride") { g.Board(true); g.Mine.Train.S = 33.0f; g.Mine.Train.Load = { { "malachite", 22 } }; }
		if (state == "mine_branch")
		{
			g.Mine.Works["wagon"] = 1;
			g.Mine.Train.S = m_Content.Mine.TipS;
			g.SetRoute(1);
			g.Mine.Train.S = 10.5f;
			at = m_Content.Mine.Inside;
		}
		if (state == "mine_box_old" || state == "mine_box")
		{
			// the chamber's small sale box: its stakes, and set up with malachite in the arms
			const MineDef::SaleBox& b = m_Content.Mine.Box;
			const float turn = glm::radians(b.Yaw);
			g.Stock["plank"] = 85;
			g.Me().Carried.clear();
			if (state == "mine_box") { g.Boxes.insert(b.Element); g.Me().Carried["malachite"] = 5; }
			at = b.At + 2.1f * glm::vec2(std::sin(turn), -std::cos(turn));
			yaw = b.Yaw;
			pitch = -12.0f;
		}
		if (state == "mine_panel") { m_Panel = true; m_PanelTab = 3; }
		if (state == "mine_gate")
		{
			glm::vec3 mouth;
			if (!MineMouth(mouth)) return false;
			m_Yaw = 0.0f;
			UpdateObstacles();
			m_Player.SetPosition(m_World, mouth.x, mouth.z + 4.0f, 0.0f);
			return true;
		}
		if (!m_FixedCamera)
		{
			m_Yaw = glm::radians(yaw);
			m_Pitch = glm::radians(pitch);
		}
		BuildMineWorld();
		const glm::vec3 w = m_MineShape.World(at);
		PlaceInMine({ w.x, w.z }, height);
		m_TipsSeen = g.Mine.Tips;
		return true;
	}

	// The upgrades (economia-progresion-v3.md 4; the director 2026-12-22: the old graph was confusing). One tree of 13 branches in two
	// columns: You (1-7) on the left, Trade (8-9) and Automatons (10-13) on the right, a row per branch with its name, and in it a card per
	// node: its name and level n/m, what the next level changes in numbers (now -> next), and its price, or what it waits for, or what you
	// lack. A click on a card that can be bought buys a level. The automatons by trade have their own tab (DrawAutomation).
	void DrawPerkPanel(float w, float h)
	{
		const float s = m_UiScale;
		const Hands& hands = m_Content.Hand;
		const ImU32 text = Holo::Text, dim = Holo::Dim, gold = Holo::Amber, sea = Holo::Cyan, red = Holo::Red;
		ImGui::SetNextWindowPos({ 0.0f, 0.0f });
		ImGui::SetNextWindowSize({ w, h });
		ImGui::Begin("##perkgraph", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoBringToFrontOnFocus);
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const float t = static_cast<float>(ImGui::GetTime());
		const ImVec2& mouse = ImGui::GetIO().MousePos;   // (the pane's own once it is taken)
		const auto inside = [&](ImVec2 a, ImVec2 b) { return mouse.x >= a.x && mouse.x <= b.x && mouse.y >= a.y && mouse.y <= b.y; };

		// the panel, its title, its two tabs and the coins
		// the panel takes almost the whole screen: thirteen rows of cards with three lines each must fit at 1280x720
		const ImVec2 p0(w * 0.03f, h * 0.025f), p1(w * 0.97f, h * 0.975f);
		dl->AddRectFilled({ 0.0f, 0.0f }, { w, h }, Rgba(4, 18, 28, 120));
		m_Holo.Begin(dl, HandPane(w, h), 0, false);
		m_Holo.TakeMouse();
		m_Holo.Glass(dl, p0, p1, Holo::Cyan, 1.25f);
		ImFont* big = m_FontBig ? m_FontBig : ImGui::GetFont();
		ImFont* font = ImGui::GetFont();
		const float small = font->FontSize * 0.86f;
		const std::string title = m_Lang.Text("Upgrades");
		dl->AddText(big, big->FontSize, { p0.x + 22.0f * s, p0.y + 14.0f * s }, text, title.c_str());
		{
			float x = p0.x + 44.0f * s + big->CalcTextSizeA(big->FontSize, 1e9f, 0.0f, title.c_str()).x;
			const bool gensOpen = [&] { for (const Economy::BotKind& k : m_Content.Econ.BotKinds) if (m_Game.BotOpen(k.Id)) return true; return false; }();
			// (the works first: what to go for; then what makes one better at it)
			const bool works = m_Game.StepsDone >= kGuideSteps && !m_Game.CanLeave();
			const std::string labels[6] = { m_Lang.Text("Tree"), m_Lang.Name("tree", "bots", "Automation"), m_Lang.Text("House"), m_Lang.Text("Mine"), m_Lang.Text("Lights"), m_Lang.Text("Works") };
			const bool rounds = m_Game.Rounds.Done > 0 || m_Game.Rounds.Gathered > 0;
			for (const int i : { 5, 0, 1, 2, 3, 4 })
			{
				if ((i == 3 && !m_Game.MineOpen()) || (i == 4 && !rounds) || (i == 5 && !works)) continue;
				const bool open = i != 1 || gensOpen, on = m_PanelTab == i;
				const ImVec2 ts = ImGui::CalcTextSize(labels[i].c_str());
				const ImVec2 a(x, p0.y + 12.0f * s), b(x + ts.x + 32.0f * s, p0.y + 26.0f * s + ts.y);
				const bool hover = inside(a, b);
				dl->AddRectFilled(a, b, on ? Rgba(34, 140, 164, 235) : hover && open ? Rgba(24, 92, 116, 235) : Rgba(12, 50, 68, open ? 235 : 150), 6.0f * s);
				dl->AddText({ a.x + 16.0f * s, a.y + 7.0f * s }, on ? Holo::Text : open ? Holo::Dim : Rgba(90, 130, 142), labels[i].c_str());
				if (hover && open && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) { m_PanelTab = i; m_AtBoat = false; }
				x = b.x + 8.0f * s;
			}
			if ((!gensOpen && m_PanelTab == 1) || (!rounds && m_PanelTab == 4) || (!works && m_PanelTab == 5)) m_PanelTab = 0;
			if (m_PanelTab == 0)
			{
				// only what can be bought now
				int can = 0;
				for (const Perk& p : hands.Perks) can += m_Game.Offer(p.Id).Affordable;
				const std::string label = m_Lang.Text("Available ({0})", can);
				const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
				const ImVec2 a(x + 20.0f * s, p0.y + 12.0f * s), b(a.x + ts.x + 50.0f * s, p0.y + 26.0f * s + ts.y);
				const bool hover = inside(a, b);
				dl->AddRectFilled(a, b, m_OnlyBuyable ? Rgba(122, 84, 24, 240) : hover ? Rgba(24, 92, 116, 235) : Rgba(12, 50, 68, 235), 6.0f * s);
				dl->AddRect(a, b, Holo::Fade(Holo::Amber, m_OnlyBuyable ? 0.95f : 0.45f), 6.0f * s, 0, 1.4f * s);
				const ImVec2 k0(a.x + 12.0f * s, 0.5f * (a.y + b.y) - 7.0f * s), k1(k0.x + 14.0f * s, k0.y + 14.0f * s);
				dl->AddRect(k0, k1, Holo::Amber, 2.0f * s, 0, 1.4f * s);
				if (m_OnlyBuyable) dl->AddRectFilled({ k0.x + 3.5f * s, k0.y + 3.5f * s }, { k1.x - 3.5f * s, k1.y - 3.5f * s }, Holo::Amber, 1.0f * s);
				dl->AddText({ a.x + 34.0f * s, a.y + 7.0f * s }, Holo::Text, label.c_str());
				if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) { m_OnlyBuyable = !m_OnlyBuyable; PlaySfx("ui", 0.3f); }
			}
		}
		const std::string coins = m_Lang.Text("Coins") + "  " + Big(m_Game.Count("coin"));
		const ImVec2 cs = big->CalcTextSizeA(big->FontSize, 1e9f, 0.0f, coins.c_str());
		dl->AddText(big, big->FontSize, { p1.x - cs.x - 22.0f * s, p0.y + 14.0f * s }, gold, coins.c_str());
		const std::string closeText = (m_PanelTab == 5 ? m_Lang.Text("Click a work to make it your goal: it is paid at its place") : m_PanelTab == 1 || m_PanelTab == 3 ? m_Lang.Text("Click a row to buy") : m_PanelTab == 4 ? m_Lang.Text("Click a lamp to light it: it burns in every round from then on") : m_PanelTab == 2 ? m_Lang.Text("Click a piece to buy it: it stands at its spot in the house") :
			m_Lang.Text("Click a card to buy a level")) + "   -   " + m_Lang.Text("Tab or Esc: close");
		const float top = p0.y + 26.0f * s + big->FontSize, bottom = p1.y - font->FontSize - 16.0f * s;
		dl->AddText({ p0.x + 22.0f * s, p1.y - font->FontSize - 9.0f * s }, dim, closeText.c_str());
		if (m_PanelTab == 1)
		{
			DrawAutomation(dl, { p0.x + 22.0f * s, top }, { p1.x - 22.0f * s, bottom }, s);
			m_Holo.End();
		ImGui::End();
			return;
		}
		if (m_PanelTab == 5)
		{
			DrawWorks(dl, { p0.x + 22.0f * s, top }, { p1.x - 22.0f * s, bottom }, s);
			m_Holo.End();
			ImGui::End();
			return;
		}
		if (m_PanelTab == 4)
		{
			DrawLights(dl, { p0.x + 22.0f * s, top }, { p1.x - 22.0f * s, bottom }, s);
			m_Holo.End();
			ImGui::End();
			return;
		}
		if (m_PanelTab == 3)
		{
			DrawMine(dl, { p0.x + 22.0f * s, top }, { p1.x - 22.0f * s, bottom }, s);
			m_Holo.End();
		ImGui::End();
			return;
		}
		if (m_PanelTab == 2)
		{
			DrawHouse(dl, { p0.x + 22.0f * s, top }, { p1.x - 22.0f * s, bottom }, s);
			m_Holo.End();
		ImGui::End();
			return;
		}

		// two columns: the group "you" on the left, the others on the right; each column's rows share its height
		const float gap = 22.0f * s, colW = (p1.x - p0.x - 3.0f * gap) * 0.5f;
		const float headH = font->FontSize + 4.0f * s, branchH = small + 3.0f * s;
		std::string bought;
		// a node's card; `indent`: pixels its texts leave at the left
		const auto card = [&](const Perk& p, const std::string& group, ImVec2 a, ImVec2 b, float indent)
		{
			const PerkOffer o = m_Game.Offer(p.Id);
			const bool focus = p.Id == m_PerkFocus;
			const bool distant = o.Locked || (!o.Affordable && !o.Maxed && o.Cost > 5 * std::max(m_Game.Count("coin"), 20));   // what is far steps back
			const bool hover = inside(a, b);
			const auto fl = m_PerkFlash.find(p.Id);
			const float flash = fl == m_PerkFlash.end() ? 0.0f : std::max(0.0f, 1.0f - (t - fl->second) / 0.6f);
			const ImU32 fill = o.Locked ? Rgba(8, 30, 42, 235) : hover ? Rgba(22, 88, 112, 245) : Rgba(10, 48, 66, 240);
			dl->AddRectFilled(a, b, fill, 7.0f * s);
			// the level bar along the bottom: how much of the node is bought
			const float frac = static_cast<float>(o.Level) / static_cast<float>(std::max(p.Levels, 1));
			dl->AddRectFilled({ a.x, b.y - 4.0f * s }, { a.x + (b.x - a.x) * frac, b.y }, GroupColour(group, o.Locked ? 90 : 230), 7.0f * s, ImDrawFlags_RoundCornersBottom);
			if (o.Affordable) dl->AddRect(a, b, Rgba(255, 190, 92, 170 + static_cast<int>(70.0f * std::sin(t * 5.0f))), 7.0f * s, 0, 2.5f * s);
			else dl->AddRect(a, b, o.Locked ? Rgba(70, 130, 146, 90) : Rgba(104, 228, 242, 120), 7.0f * s, 0, 1.0f * s);
			if (flash > 0.0f) dl->AddRect(a, b, Rgba(255, 250, 240, static_cast<int>(255 * flash)), 7.0f * s, 0, 3.0f * s);
			dl->PushClipRect(a, b, true);
			const float tx = a.x + 9.0f * s + indent;
			float ty = a.y + 3.0f * s;
			// name and level n/m
			const std::string lv = o.Maxed ? m_Lang.Text("Maxed") : std::to_string(o.Level) + "/" + std::to_string(p.Levels);
			const float lw = font->CalcTextSizeA(small, 1e9f, 0.0f, lv.c_str()).x;
			dl->AddText(font, font->FontSize, { tx, ty }, o.Locked ? dim : text, m_Lang.Name("perk", p.Id, p.Id).c_str());
			dl->AddText(font, small, { b.x - lw - 9.0f * s, ty + 1.0f * s }, o.Maxed ? gold : dim, lv.c_str());
			ty += font->FontSize + 1.0f * s;
			// what the next level changes, in numbers
			const std::string effect = NodeEffect(p, o.Maxed);
			dl->AddText(font, small, { tx, ty }, o.Locked ? dim : Holo::Green, effect.c_str());
			ty += small + 1.0f * s;
			const float lastY = b.y - small - 6.0f * s;
			// its price, what it waits for, or what you lack
			std::string state;
			ImU32 stateColour = dim;
			if (o.Maxed) state.clear();
			else if (o.Locked) { state = NodeNeeds(p, o); stateColour = red; }
			else if (o.Affordable) { state = m_Lang.Text("Buy: {0}", Big(o.Cost) + " " + ResourceName("coin", o.Cost)); stateColour = gold; }
			else state = Big(o.Cost) + " " + ResourceName("coin", o.Cost);
			// (a card too low for a third line has it at the end of the second)
			if (!state.empty() && lastY < ty - 3.0f * s) dl->AddText(font, small, { b.x - font->CalcTextSizeA(small, 1e9f, 0.0f, state.c_str()).x - 9.0f * s, ty - small - 1.0f * s }, stateColour, state.c_str());
			else if (!state.empty()) dl->AddText(font, small, { tx, std::max(ty, lastY) }, stateColour, state.c_str());
			dl->PopClipRect();
			if (distant && !hover && !focus) dl->AddRectFilled(a, b, Rgba(7, 28, 40, 130), 7.0f * s);
			if (focus)
			{
				// the one the notice spoke of
				const float beat = 0.5f + 0.5f * std::sin(t * 4.0f), out = (3.0f + 4.0f * beat) * s;
				dl->AddRect({ a.x - out, a.y - out }, { b.x + out, b.y + out }, Holo::Fade(Holo::Amber, 0.9f - 0.5f * beat), 9.0f * s, 0, 2.0f * s);
				dl->AddRect(a, b, Holo::Amber, 7.0f * s, 0, 3.5f * s);
			}
			if (hover && o.Affordable && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) bought = p.Id;
		};
		if (m_OnlyBuyable)
		{
			// what can be bought now, the cheapest first, in big cards; with nothing, what is nearest
			std::vector<std::pair<int, const Perk*>> can;
			const Perk* near = nullptr;
			int nearest = 0;
			for (const Perk& p : hands.Perks)
			{
				const PerkOffer o = m_Game.Offer(p.Id);
				if (o.Affordable) can.push_back({ o.Cost, &p });
				else if (!o.Locked && !o.Maxed && (!near || o.Cost < nearest)) { near = &p; nearest = o.Cost; }
			}
			std::sort(can.begin(), can.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
			if (can.empty())
			{
				const std::string none = m_Lang.Text("No upgrades available") + (near ? ". " + m_Lang.Text("Next: {0} ({1} coins)", m_Lang.Name("perk", near->Id, near->Id), Whole(nearest)) : "");
				dl->AddText({ p0.x + 26.0f * s, top + 16.0f * s }, text, none.c_str());
			}
			const int lines = std::max(1, (static_cast<int>(can.size()) + 1) / 2);
			const float cardH = std::min((bottom - top) / static_cast<float>(lines) - 8.0f * s, 5.0f * font->FontSize);
			for (size_t i = 0; i < can.size(); ++i)
			{
				const Perk& p = *can[i].second;
				std::string group;
				for (const PerkBranch& b : hands.Branches) if (b.Id == p.Branch) group = b.Group;
				const ImVec2 a(p0.x + gap + static_cast<float>(i % 2) * (colW + gap), top + static_cast<float>(i / 2) * (cardH + 8.0f * s));
				const float side = cardH - 14.0f * s;
				card(p, group, a, { a.x + colW, a.y + cardH }, side + 8.0f * s);
				m_Icons.Draw(dl, BranchIcon(p.Branch), { a.x + 7.0f * s, a.y + 5.0f * s }, side, GroupColour(group, 160));
			}
		}
		for (int col = 0; col < 2 && !m_OnlyBuyable; ++col)
		{
			std::vector<std::string> groups;
			for (const std::string& g : hands.PerkGroups) if ((g == hands.PerkGroups.front()) == (col == 0)) groups.push_back(g);
			int rows = 0;
			for (const PerkBranch& b : hands.Branches) rows += std::find(groups.begin(), groups.end(), b.Group) != groups.end();
			if (rows == 0) continue;
			const float x0 = p0.x + gap + static_cast<float>(col) * (colW + gap);
			const float rowH = std::min((bottom - top - headH * static_cast<float>(groups.size())) / static_cast<float>(rows), 6.0f * font->FontSize);
			float y = top;
			for (const std::string& group : groups)
			{
				// the group's name, with its colour bar
				dl->AddRectFilled({ x0, y + 2.0f * s }, { x0 + 5.0f * s, y + font->FontSize + 2.0f * s }, GroupColour(group));
				dl->AddText({ x0 + 12.0f * s, y }, GroupColour(group), m_Lang.Name("group", group, group).c_str());
				y += headH;
				for (const PerkBranch& branch : hands.Branches)
				{
					if (branch.Group != group) continue;
					std::vector<const Perk*> nodes;
					for (const Perk& p : hands.Perks) if (p.Branch == branch.Id) nodes.push_back(&p);
					const int index = static_cast<int>(&branch - hands.Branches.data()) + 1;
					const std::string name = std::to_string(index) + ". " + m_Lang.Name("branch", branch.Id, branch.Id);
					dl->AddText(font, small, { x0 + 2.0f * s, y }, Holo::Dim, name.c_str());
					if (const double off = 1.0 - m_Game.TradeFactor(branch.Id); off > 0.0)   // (the player's trade: its branches cost less)
						dl->AddText(font, small, { x0 + 14.0f * s + font->CalcTextSizeA(small, 1e9f, 0.0f, name.c_str()).x, y }, Holo::Green, m_Lang.Text("{0}: -{1} %", m_Lang.Name("trade", m_Game.TradeId, m_Game.TradeId), static_cast<int>(std::lround(off * 100.0))).c_str());
					const float cardTop = y + branchH, cardH = rowH - branchH - 4.0f * s;
					const float aside = nodes.size() > 2 ? 0.0f : cardH + 6.0f * s;   // the branch's picture, before its cards (three need the whole row)
					if (aside > 0.0f) m_Icons.Draw(dl, BranchIcon(branch.Id), { x0, cardTop }, cardH, GroupColour(group, 130));
					const float cardW = (colW - aside - 8.0f * s * static_cast<float>(std::max<size_t>(nodes.size(), 1) - 1)) / static_cast<float>(std::max<size_t>(nodes.size(), 1));
					for (size_t k = 0; k < nodes.size(); ++k)
					{
						const Perk& p = *nodes[k];
						card(p, group, { x0 + aside + static_cast<float>(k) * (cardW + 8.0f * s), cardTop }, { x0 + aside + static_cast<float>(k) * (cardW + 8.0f * s) + cardW, cardTop + cardH }, 0.0f);
					}
					y += rowH;
				}
			}
		}
		if (!bought.empty() && m_Game.Buy(bought))
		{
			m_PerkFlash[bought] = t;
			AddFloater(m_Lang.Name("perk", bought, bought) + " " + std::to_string(m_Game.PerkLevel[bought]), Holo::Amber, true);
			OnBought();
		}
		(void)sea;
		m_Holo.End();
		ImGui::End();
	}

	HoloUi m_Holo;                         // the HUD's holograms
	glm::vec2 m_Tip{ 0.0f };               // how the mouse tips the panes in the middle
	float m_HoloTime = 0.0f, m_HoloSeen = 0.0f;   // seconds the holograms have shone (a pause does not stop them)
	int m_TargetSeen = -1;                 // what the target's pane is of, since when, and the way it faces
	float m_TargetAt = 0.0f, m_TargetFacing = 0.0f;
	float m_FocusAt = -100.0f;             // F
	bool m_FocusPinned = false;            // F twice: its names stay
	// what the HUD says of the game (HudData.h), and its pictures (HudArt.h)
	static constexpr float kNoticeLife = 7.0f, kNoticeRecall = 30.0f;   // seconds a notice is there, and Tab still goes to its card
	static constexpr float kToolTold = 1.8f, kGoalWide = 268.0f;        // seconds; pixels at scale 1
	IncomeView m_Pace;
	OfferWatch m_Offers;
	Explored m_Seen;
	HudIcons m_Icons;
	IslandMap m_MapArt;
	std::string m_Notice, m_PerkFocus;     // the upgrade told of; the card marked in the tree
	std::vector<std::string> m_NoticeNext;
	float m_NoticeAt = -100.0f, m_HudTick = 0.0f;
	float m_PurseLeft = 1e9f, m_ColumnFoot = 0.0f;   // pixels: the left edge of the purse's pane, the foot of the goal's column
	float m_KeptLeft = 1e9f, m_KeptFoot = 0.0f;       // the left edge and the foot of what is kept, under the purse
	bool m_OnlyBuyable = false, m_FontsStale = false;
	glm::vec3 m_FocusFrom{ 0.0f };
	bool m_FWasDown = false;
	Content m_Content;
	std::string m_ContentDir;              // where the content was read (the pause menu saves the controller line there)
	std::string m_ClimbSaved;              // the pause menu's last save: "Saved" or what went wrong
	GameLang m_Lang;
	std::unique_ptr<GB::Renderer> m_Renderer;
	GB::Scene m_Scene;
	IslandGround m_Ground;
	std::unique_ptr<GB::TerrainGpu> m_TerrainGpu;   // after m_Ground: destroyed before its terrain
	std::shared_ptr<IslandGrassGround> m_GrassGround;   // after m_Ground and m_Content: the 3D grass reads them
	std::unique_ptr<GB::GrassField> m_Grass;
	std::unique_ptr<GB::GrassGpu> m_GrassGpu;       // after m_Grass: destroyed before it
	std::unique_ptr<GB::LawnGpu> m_Lawn;            // of the ultra quality
	GrassQuality m_GrassQuality = GrassQuality::Medium;
	std::unique_ptr<GB::WaterSurface> m_Sea, m_Horizon, m_Stream;
	std::unique_ptr<GB::WaterfallMist> m_FallMist;
	GB::VisualLibrary m_Visuals;
	std::unique_ptr<GB::VisualCache> m_VisualCache;   // after m_Visuals: destroyed before it
	std::vector<PlacedElement> m_Placed;
	std::vector<MovingPart> m_Moving;
	struct Lantern { DecorPiece Piece; int Light = -1; };   // of the look's decor; its light, of m_Look.Lights
	std::vector<Lantern> m_Lanterns;
	std::vector<int> m_LampHand;            // by light: the lantern of HoursDef it is (-1: not one lit by hand)
	int m_OrderSeen = -1;                   // the boat's order announced last (-1: none yet, a save just loaded)
	std::vector<float> m_LampBurn;                  // by m_Look.Lights: 0 out .. 1 lit (-1: not looked at yet)
	size_t m_LampFirst = 0, m_LampCount = 0;        // where those that burn are among the scene's lights
	GB::VoiceId m_BirdVoice = 0, m_CricketVoice = 0;
	DecorPiece m_YardWagon;          // the look's wagon outside the mine (UpdateYard): its line, where it is on it, going home or out, what it waits
	MineLine m_YardLine;
	float m_YardS = 0.0f, m_YardV = 0.0f, m_YardWait = 0.0f, m_SquealClock = 0.0f;
	bool m_YardHome = false, m_PointsWasDown = false;
	int m_YardSolid = -1, m_SparkTurn = 0;
	std::vector<Pile> m_Piles;
	std::vector<Replaced> m_Replaced;
	// a pass's rubble and its hito's steps (FeaturePlacements with a hito): drawn from the hito's work, the rubble going down, the steps going in
	struct PassPiece { const Element* Def = nullptr; glm::vec3 Position{ 0.0f }; float Yaw = 0.0f; int Hito = -1; int Step = -1; int Steps = 0; std::string Goal; };   // Goal: a pass a goal opens (the house's F2: the vega's)
	std::vector<PassPiece> m_PassPieces;
	std::map<int, glm::vec3> m_Pillars;   // hito -> its pillar (the label and the E of its payment)
	FlumeRun m_FlumeRun;                  // the log flume's trough on the ground (hands.json flume)
	int m_SeenOpened = 0;                 // the hitos' works whose opening was floated
	float m_WorkThud = 0.0f;              // seconds to the next stone thud of a work under way
	float m_ReadyTime = 1.0f;     // seconds since the swing ended
	bool m_QueuedPerfect = false, m_Swinging = false;
	bool m_WorksTold = false;                 // the works' board has been opened by itself once
	int m_PanelTab = 0;                       // the upgrades panel's tab: 0 the tree, 1 the automation (the trades)
	DaySummary m_SleepSummary;                // the last night's summary (the bed)
	float m_SleepAt = -100.0f;                // m_Time the bed was used
	std::map<std::string, float> m_PerkFlash;  // perk -> the ImGui time it was bought (the node's flash)
	std::vector<const Element*> m_Solo;   // --element
	size_t m_StaticObjects = 0;
	bool m_SaveLods = false;
	GB::GroundOccluder m_Occluder;   // under the island's ground
	GB::LightField m_Field;          // the light that bounces, for the island as m_FieldStamp says it is; the next one, being made
	std::shared_ptr<const GB::LightVolume> m_FieldGround;
	std::vector<GB::RenderObject> m_FieldObjects;
	std::future<GB::LightFieldDay> m_FieldNext;   // (after what it reads, to be done with before it)
	size_t m_FieldStamp = 0;
	float m_FieldRest = 1.0f, m_FieldTime = 0.0f;
	Look m_Look;                 // ReadLook; m_HasLook: its pack is there
	bool m_HasLook = false;
	GB::TerrainLayerTextures::LookSet m_LookSet = GB::TerrainLayerTextures::LookSet::CrispMeadow;
	std::unique_ptr<GB::EnvironmentMap> m_SkyMap;
	std::vector<std::unique_ptr<GB::EnvironmentMap>> m_DaySkies;   // of Look::Day, in its order (none: the look's light stands still)
	static constexpr float kStillHour = 18.0f;
	float m_DaySpeed = 1.0f;                  // --day-speed: the hours go so many times faster (to look at them)
	float m_FixedHour = -1.0f;                // --hour: the light of this hour, whatever the game's
	float m_HourLight = 1.0f, m_StillLevel = 1.0f;   // the sky's light by that of the look's own sky; which is this
	LighthouseView m_Lighthouse;              // its lamp lit, or the sea in peace: how the story ended
	float m_PeopleFar = 3.2f;
	std::vector<std::string> m_PeopleTools;   // what each one holds (an element)
	std::vector<std::string> m_PeopleLoads;   // and carries (a resource)
	std::vector<std::string> m_PeopleActs;    // what they are at
	std::vector<bool> m_PeopleLit;            // --people: with the lantern
	glm::vec3 m_WaitEye{ 0.0f }, m_BedAt{ 0.0f };   // the eyes of whoever waits for the others, and where they lie
	float m_BedYaw = 0.0f;
	std::string m_PeopleShown;                // --people: who to stand before the camera (DrawPeople)
	PeopleView m_People;                      // the others of a shared game
	LifeView m_Life;                          // its animals, its boats under sail and the particles of its places
	RuinsView m_Ruins;                        // the ruined village: its light, mist and crows
	float m_RuinsTime = 0.0f;                 // m_Time at its last update
	Story m_Story;                            // the hidden story (the look's)
	std::string m_StoryLine;
	// the old automatons (Elders.cpp): those at their posts, the one being mended, the next thing each one tells, how their heads are turned
	std::set<int> m_EldersHome;
	Ride m_Ride;                              // down the flume or the zip line (Rides.h)
	RideLine m_FlumeWay, m_ZipWay;
	GB::CharacterWorld m_RideWorld;           // its ground is the ride's feet
	float m_RideTurn = 100.0f, m_RideShake = 0.0f, m_RideClock = 0.0f;   // its heading at the last frame (100: none), the eyes' tremble, the sounds' pace
	GB::VoiceId m_RideVoice = 0;
	bool m_ZipWasOpen = false, m_RideStaged = false;
	float m_CastAge = 9.0f, m_CatchAge = 9.0f;   // seconds since the line went out, since a fish came in
	std::string m_CatchModel;
	bool m_VWasDown = false, m_HoldLeft = false;   // (HoldLeft: a capture that reels)
	bool m_ClayWasOpen = false;               // the kiln of the vega: told once it can be rebuilt, and when a firing ends
	int m_ClayBurned = 0, m_VillagersSeen = 0;
	std::string m_VillageTold;                // the part of the village last said to be ready for repair
	float m_ForgeAge = 9.0f;                  // seconds since the last blow at its anvil
	float m_JoineryAge = 9.0f;                // seconds since the last stroke at the carpenter's bench
	int m_Mending = -1, m_OrdersAlone = 0;
	int m_StagedTell = -1;                    // a capture's: listened to
	int m_ElderStaged = -1;                   // a capture's: awake, or being mended, where it sat
	bool m_StagedMending = false;
	float m_MendClock = 0.0f, m_FrameDt = 0.016f;
	glm::vec3 m_MendAt{ 0.0f };
	std::map<int, size_t> m_ElderTells;
	std::map<int, glm::vec2> m_ElderTurn;
	float m_StoryAge = 100.0f;                // seconds since the line was said
	std::vector<DecorPiece> m_DecorSolid;     // the pieces that stand in the way (Look::Solids), waiting ones too
	std::vector<DecorPiece> m_DecorWaiting;   // the pieces that need a goal built: drawn from the game's state
	std::set<std::string> m_DecorMissing;
	size_t m_TerrainObjects = 0;   // the ground's scene objects (BuildIsland)
	bool m_Blockout = false;       // --blockout
	bool m_NoHud = false;          // --nohud
	glm::vec3 m_ShadowCenter{ 0.0f };
	GB::CharacterController m_Player;
	std::vector<glm::vec2> m_Trail;           // where they have been, every 2 m (UpdateStuck)
	glm::vec2 m_StuckFrom{ 0.0f };
	float m_StuckPush = 0.0f;                 // seconds they have tried to move since the last look
	bool m_Fell = true;                       // from high, and it is not known yet whether there is a way out (nor of a saved place)
	int m_GuideStep = -1;                     // the first minutes (DrawGuide): the step shown, and when the last one was done
	float m_GuideDoneAt = -100.0f;
	std::string m_GuideDone;
	GB::CharacterWorld m_World;
	MineShape m_MineShape;                    // the mine under the monte: its rock and floor (built at the start), its scene (made when it opens)
	MineView m_Mine;
	static constexpr float kReliefReach = 16.0f;   // m: how far the joints and the cracks of a wall have depth (Scene::ReliefReach)
	float m_ReliefAsked = -1.0f;
	bool m_MistOn = true;
	// what the game costs, to files (Telemetry.h)
	Telemetry m_Telemetry;
	Clock::time_point m_TelemetryBegan;
	int m_LogSink = 0, m_Marks = 0;
	bool m_F9WasDown = false;
	float m_CostPrepare = 0.0f, m_CostRender = 0.0f, m_CostInterface = 0.0f;
	float m_MemorySeen = 0.0f;
	GB::RHI::DeviceMemory m_VideoSeen;
	double m_MemoryNext = 0.0;
	std::string m_PlaceWas;
	int m_TexturesMade = 0;
	HudClock m_HudClock;
	Tour m_Tour;
	size_t m_TourAt = 0;                      // of its variants x views
	int m_TourFrames = -1;                    // counted of this view; -1: about to begin
	Clock::time_point m_TourSince;
	std::string m_TourFolder;
	bool m_LampShadows = true;   // the lanterns throw shadows and light the grass (--nolamps: not)
	GB::CharacterWorld m_MineWorld;
	MineOpenings m_MineNow;                   // what is open of it (for the ground under the player)
	GB::Scene* m_Draw = &m_Scene;             // where AddElement, the chips and the hand are drawn: the island or the mine
	float m_GateClock = -1.0f, m_RailClock = 0.0f;   // the fade through the mine's mouth (seconds in; < 0: none)
	int m_TipsSeen = 0;
	float m_RideHeading = 100.0f;             // the wagon's way at the last frame, riding (100: not yet)
	bool m_GateIn = false;
	std::vector<GB::CircleObstacle> m_StaticObstacles;   // --element: the circles of the elements shown (the game itself: m_Colliders)
	ColliderSet m_Colliders;                              // colliders.json
	std::vector<Placement> m_Placements;                  // layout and features, as placed (what collides follows them)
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
	float m_Cooldown = 0.0f, m_SwingTime = 1.0f;
	// "un día de jugo" (the director 2026-12-22): the strike's feedback, the fall, the counters, the sounds
	JuiceFx m_Fx;
	std::map<std::string, std::shared_ptr<const GB::AudioClip>> m_Sfx;   // Sfx.h: synthesized in code
	std::vector<PendingImpact> m_Pending;
	std::map<int, Kick> m_Kicks;          // node -> its kick
	std::map<int, FallAnim> m_Falls;      // node -> its fall as drawn
	std::vector<NodeState> m_PrevStates;  // the nodes' states last frame (a fall starts whoever felled it: the player, the chain, a feller)
	std::vector<LoadPop> m_LoadPops;
	int m_LoadPrev = 0;                   // pieces in the arms last frame
	std::map<int, float> m_BuiltPulse;    // site -> seconds since it was built (its pulse)
	std::map<std::string, float> m_FurnPulse;   // a piece of furniture -> seconds since it was bought (it pops in at its spot)
	std::optional<float> m_StationBase;   // the automatons' station's base height (its floor and stands, BotFloor)
	std::set<int> m_SeenBuilt;            // the sites already celebrated
	std::string m_Banner;                 // the HUD's celebration of a work built
	float m_BannerAge = 10.0f;
	double m_CoinsShown = 0.0;            // the coins line rolls toward the real count
	int m_CoinsSeen = 0;                  // the count last frame
	int m_CoinDelta = 0;                  // the change shown beside the line (+ a sale, - a purchase)
	float m_CoinDeltaAge = 10.0f, m_CoinPulse = 0.0f;
	float m_SwingLength = 0.45f;          // this swing's length (the active tool's interval, at most kSwingMax)
	float m_HitStop = 0.0f;               // seconds the visuals stay frozen at the impact
	float m_Trauma = 0.0f;                // the camera shake's energy, 0..1 (squared on the view)
	float m_ShakeSetting = 1.0f;          // the pause menu's camera shake: 1, 0.5 or 0 (--shake=)
	// the saved game (Save.h)
	std::string m_SavePath;               // the game played's; "" it is not saved (the captures)
	std::string m_SaveBase;               // the first slot's
	int m_Slot = 1;
	std::future<std::string> m_Saving;    // the save being written: "" done, or why not
	bool m_SetAside = false;              // the next save is a new game's: the one there is set aside first
	std::map<std::string, std::string> m_SaveUnknown;   // a newer build's blocks, written back
	bool m_SavesOpen = false, m_SaveNoticeWrong = false;   // the list of games, over the pause
	std::array<SaveInfo, kSaveSlots> m_SaveList;
	SaveInfo m_SaveBefore;                // the one set aside
	std::string m_SettingsPath;           // "" the settings are not remembered (the captures)
	Settings m_Settings;
	IncomeMeter m_Income;                 // the automatons' income while playing (the progress while away)
	float m_SaveTimer = 0.0f;             // seconds since the last save
	float m_SavedAt = -100.0f;            // m_Time of the last save (the HUD's "Saved")
	std::string m_SaveNotice;             // the notice under the top: while away, a damaged save, a new game
	float m_SaveNoticeAt = -1.0f;
	bool m_ConfirmNew = false;   // a new game was asked for over this one
	// the menus (MenuView.h) and the options (Options.h)
	MenuView m_Menu;
	KeyMap m_Keys;
	// a shared game (Party.h)
	Party m_Party;
	bool m_FriendsOpen = false;
	std::string m_JoinCode, m_FriendsSaid;     // what is being written, and what went wrong
	std::string m_WantsHost, m_WantsJoin;      // the command line's
	std::string m_WantsWait;
	bool m_WantsFriends = false, m_CodeSaid = false;
	std::string m_Act;                         // what one does with the body, for the others (people.json acts)
	int m_ActCount = 0, m_RoundSeen = 0, m_BuiltBefore = 0;
	float m_ActSeconds = 0.0f, m_ActUntil = 0.0f, m_CopiedAt = -10.0f;
	std::vector<OthersBlow> m_OthersBlows;
	bool m_Title = false, m_HasGame = false, m_OptionsOpen = false;   // the start menu (it is a pause too); whether the slot has a game under way
	bool m_SettingsDirty = false, m_PictureStale = false, m_Lamps = true;
	glm::vec3 m_TitleEye{ 0.0f, 3.0f, 0.0f }, m_TitleWay{ 0.0f, 0.0f, -1.0f };
	int m_Samples = 4, m_ShadowSize = 4096;      // the renderer's
	uint32_t m_FontHeight = 0;                   // the window's when the type was made
	std::unique_ptr<GB::Framebuffer> m_Small;    // the island at a share of the window (null: at its own size)
	static constexpr float kMouseTurn = 0.0025f; // radians a pixel
	std::string m_Script;                 // --state=jugo_*: a strike, a sale or a work built at m_ScriptAt (the captures)
	float m_ScriptAt = 1e9f;
	int m_ScriptNode = -1, m_ScriptSerial = 0;
	bool m_DigitWasDown[9] = {};   // keys 1-9: the tool slots
	float m_SlotChanged = -10.0f;   // m_Time the active slot last changed (the bar lights it)
	// the gestures and the skills (Skills.cpp): how far the axe's blow is gathered (under 0: not), the saw's stroke, the rock's marked spot
	float m_Charge = -1.0f, m_SwayMult = 1.0f, m_SawSide = 1.0f, m_SawSlide = 0.0f, m_SawPose = 0.0f, m_SawAge = 100.0f, m_WeakSeen = 0.0f;
	bool m_RmbWasDown = false, m_QueuedPull = false, m_HoldRight = false;   // m_HoldRight: the captures hold the button
	std::array<bool, 3> m_SkillWasDown{};
	Target m_WeakAt;
	bool m_StrikeQueued = false, m_LmbWasDown = false, m_EWasDown = false, m_TabWasDown = false, m_Panel = false, m_BWasDown = false;
	bool m_QWasDown = false, m_RWasDown = false;
	int m_CraftSite = -1;   // the station whose menu is open
	int m_Placing = -1;     // the placed goal being put down (the workbench)
	glm::vec2 m_PlaceAt{ 0.0f };
	bool m_PlaceOk = false;
	float m_Yaw = 0.0f, m_Pitch = 0.0f, m_FovY = 60.0f;
	bool m_FixedCamera = false;
	uint32_t m_ViewRedrawn = 0;
	uint64_t m_ViewShadowTriangles = 0;
	uint64_t m_ViewFrames = 4;   // of each of --views (--view-frames)
	std::vector<std::pair<std::string, std::string>> m_Views;   // --views: file and camera
	glm::vec3 m_FixedPos{ 0.0f };
	Arrival m_Arrival;
	bool m_Leaving = false, m_AtBoat = false;   // the clock is of the way out; the panel was opened at the boat
	float m_ArrivalClock = -1.0f, m_ArrivalYaw = 0.0f, m_LandedAt = -100.0f;   // the clock: < 0 when nobody is arriving
	bool m_ArrivalLooked = false;            // the mouse has moved the eyes
	glm::mat4 m_ArrivalBoat{ 1.0f };
	glm::vec3 m_ArrivalEye{ 0.0f };
	GB::VoiceId m_HullVoice = 0;
	std::vector<glm::vec2> m_Beaches;        // where the waves are heard (world x, z)
	bool m_CursorCaptured = false, m_Paused = false, m_EscWasDown = false;
	float m_Time = 0.0f, m_StatTime = 0.0f;
	int m_StatFrames = 0;
};

GB::Application* GB::CreateApplication(const GB::LaunchOptions& options)
{
	return new IncrementalApp(options);
}
