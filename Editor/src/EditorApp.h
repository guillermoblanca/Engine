#pragma once
#include "Animation/AnimBindingsUi.h"
#include "Commands.h"
#include "EditorSave.h"
#include "ImGuiLayer.h"
#include "LogBuffer.h"
#include "PlayerMode.h"
#include "GB/Telemetry/TelemetrySink.h"
#include "GameView.h"
#include "GameMode.h"
#include "GameShell.h"
#include "Lang.h"
#include "Properties.h"
#include "RadialMenu.h"
#include "ColonyInventory.h"
#include "SceneEditor.h"
#include "TestScenarios.h"
#include "WorldInstance.h"
#include "PlanWorldView.h"
#include "NomadSession.h"
#include "GB/Platform/Application.h"
#include "GB/Audio/FootstepSounds.h"
#include "GB/Assets/Model.h"
#include "GB/Assets/ModelInstance.h"
#include "GB/Effects/Sky.h"
#include "GB/Effects/Weather.h"
#include "GB/Effects/WorkEffects.h"
#include "GB/Visual/ActorRender.h"
#include "GB/Visual/EntityRender.h"
#include "GB/Visual/TribeVisuals.h"
#include "GB/Visual/VisualContent.h"
#include "GB/Visual/SceneVisuals.h"
#include "GB/Gameplay/Garden.h"
#include "GB/Game/BuildingProvisions.h"
#include "GB/Game/Clans.h"
#include "GB/Game/Values.h"
#include "GB/Gameplay/WorldResources.h"
#include "GB/Game/ClanHostility.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/TechStatus.h"
#include "GB/Game/Founding.h"
#include "GB/Game/SimQA.h"
#include "GB/Game/GameContent.h"
#include "GB/Gameplay/ShippedContent.h"
#include "GB/Gameplay/Ecology.h"
#include "GB/Gameplay/Interactives.h"
#include "GB/Gameplay/Resources.h"
#include "GB/Gameplay/WorldResources.h"
#include "ColonyGuide.h"
#include "Codex.h"
#include "ColonyNumbers.h"
#include "GB/Renderer/Camera.h"
#include "GB/Renderer/CameraController.h"
#include "GB/Renderer/Framebuffer.h"
#include "GB/Renderer/Texture.h"
#include "GB/Renderer/Renderer.h"
#include <chrono>
#include <deque>
#include <filesystem>
#include <future>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

struct ImDrawList;

struct ImDrawList;   // (imgui.h: the colony panels draw icons on a draw list, T336)

namespace GB::Editor
{
	// What the animation commands answer when there is no animated character to act on.
	inline constexpr const char* kNeedsFbxPlayer = "start the player with an FBX character first (player <character.fbx>)";

	// The editor: a dockable ImGui interface around a viewport that renders a scene with the engine's renderer.
	// Everything it shows is also reachable by text commands (EditorApp::Execute), so people, scripts and agents
	// drive the same thing: `set post.ssao 0.8`, `generate alpine 4`, `time 21.5`, `screenshot out.png`...
	struct PriorityGraphUi;   // EditorPriorityGraph.cpp
	class ShellPreview;       // D55: the new game's map (ShellPreview.h)
	// What a building ensemble gives (GB/Game/Ensembles.h), in the player's words ("calor +0,12 alrededor, ánimo x1,04"; GameSheets.cpp)
	std::string EnsembleGivesText(const EnsembleGives& g, const Lang& L);

	class EditorApp : public Application
	{
		friend class EditorSaveHost;
	public:
		explicit EditorApp(const LaunchOptions& launch);
		~EditorApp() override;

		CommandResult Execute(const std::string& line);
		void RunScript(const std::string& text);                 // queued: runs a line per frame, `wait N` pauses
		void RunScriptFirst(const std::string& text);            // same, but before what is already queued
		size_t PendingScriptLines() const { return m_Script.size(); }

		PropertyRegistry& Properties() { return m_Props; }
		CommandRunner& Commands() { return m_Commands; }
		Scene& GetScene() { return m_Scene; }
		WorldInstance& World() { return m_World; }
		SceneEditor& Scenes() { return m_SceneEditor; }
		Weather& GetWeather() { return *m_Weather; }
		Framebuffer* Viewport() { return m_ViewportFb.get(); }
		LogBuffer& Log() { return *m_Log; }
		OrbitController& Orbit() { return m_Orbit; }
		bool IsPanelOpen(const std::string& name) const;
		float GetFrameMs() const { return m_FrameMsSmooth; }

	protected:
		void OnUpdate(float dt) override;
		void OnRender() override;

	private:
		void RegisterCommands();
		void RegisterProperties();
		void RegisterWaterProperties();
		void BuildWorld(const WorldDesc& desc);
		void BuildWorld(GeneratedWorld&& world);
		bool RequestWorldBuild(const WorldDesc& desc);
		void PollWorldBuild();
		// Waits for the world being generated in the background and builds it (nothing when none is). Every command that puts things into the
		// world calls it first: what it made on the old world would be lost when the new one replaces it (the actors cleared under their clans).
		void FinishWorldBuild();
		void RebaseWeather();
		// T0: every system of the game takes its seed from the world's (the master seed, GB/Game/GameSeeds.h): after each world build and each
		// content load (a section puts back the seed of its data). Idempotent.
		void ApplyGameSeeds();
		// T88: the player's settings file (m_SettingsPath) over the controls the packs loaded, at start and after each content load (a load brings
		// player.json's values back). A broken file is a warning in the log and changes nothing (GameMode.cpp).
		void ApplyUserSettings();
		// The size of the procedural textures: the one chosen (`textures size`, `--textures=`, the settings file) or the graphics preset's.
		void ApplyTextureSize();
		uint32_t PresetTextureSize() const;
		void DrawTextureSizeChoice();   // (the pause menu's and the start menu's settings: GamePanels.cpp)
		void ApplyTimeOfDay();
		void SetQuality(const std::string& name);
		void FrameWorld();
		enum class CamMode { Free, TopDown, Follow };
		CommandResult SetCamMode(CamMode mode, const std::string& member = {});   // camera free | top | follow [member]
		bool GroundUnderCursor(glm::vec3& out);                           // the terrain point under the mouse (the orbit camera zooms towards it)
		void ResetWorld();                                       // File > New Scene: nothing generated, default sky
		CommandResult LaunchSandbox(const std::string& scene);

		void DrawUI();
		void DrawMenu();
		void DrawViewport();
		void DrawGameScreen();       // the game: its view and interface over the whole window (no dock, no menu)
		void DrawViewportBody();     // the 3D view and what is drawn over it, inside the Viewport panel or the game's screen
		void DrawProperties();
		void DrawWorldPanel();
		void DrawHierarchy();
		void DrawHierarchyNode(EntityId id);
		void DrawInspector();
		void DrawGizmo(float originX, float originY, float width, float height);
		void HandleSceneShortcuts();
		void DrawStats();
		void DrawConsole();
		void DrawConsoleBody();
		void DrawAssets();
		void DrawModelPanel();
		void DrawAnimationPanel();
		void DrawAnimBindingActionList(const std::vector<BindableAction>& actions, AnimBindings& bindings);
		int DrawAnimBindingLifecycle(const BindableAction& action, AnimBindings& bindings, const AnimManifest& manifest, const std::string& scope);
		void DrawAnimBindingContext(AnimBinding& binding, const BindableAction& action);
		void DrawAnimBindingClipSettings(const BindableAction& action, AnimBinding& binding, const AnimManifest& manifest,
			const BindingDefaults& defaults, const ClipExists& hasClip);
		void DrawAnimBindingTransitions(const std::vector<BindableAction>& actions, AnimBindings& bindings, const AnimManifest& manifest,
			const BindingDefaults& defaults, AnimInstance* anim, const std::string& skeleton, const ClipExists& hasClip);
		void DrawAbilitiesPanel();
		void DrawTribePanel();
		void DrawNpcInspector(const TribeMember& m);
		void DrawAiDebug(ImDrawList* dl, const glm::mat4& viewProj, const glm::vec2& size, float originX, float originY);
		void DrawClanOverlay(ImDrawList* dl, const glm::mat4& viewProj, const glm::vec2& size, float originX, float originY);
		void RestoreTribe(const std::string& json);   // after a load: the members of a saved tribe, with their actors
		void DrawWorldStatePanel();
		CommandResult EcologyCommand(const std::vector<std::string>& a);
		void StepWorld(double clock);
		void ApplySeasonLook(double clock);                      // weather, snow and foliage colour of the season                            // seasons, rain on the plots and the animals, once per simulation step
		void DrawBag(const std::string& actorName);                // the inventory of a character, as a table
		std::string PickNode(const struct Ray& ray, float* hitAt = nullptr) const;   // the resource node nearest to a viewport click ("" = none): the box of its look (T261); hitAt = how far along the ray
		std::string PickActor(const struct Ray& ray) const;       // the character under a viewport click ("" = none)
		void SelectActor(const std::string& name, bool focus);   // the character the Abilities and Tribe panels show
		// saved games and replays (EditorSave.cpp)
		void RegisterSaveCommands();
		void RegisterAnimationCommands();
		void StepSimulation(float dt);                           // gameplay and the garden in fixed ticks; also the autosave timer
		bool RecordIfSim(const std::string& line);               // false: an order a replay cannot keep (scene files), which is refused
		void DrawSaveMenu();
		CommandResult SaveSlot(const std::string& name);
		CommandResult LoadSlot(const std::string& name);
		CommandResult SaveFile(const std::string& path, const std::string& label);   // the same, to and from any path (the shell's sessions: G2)
		CommandResult LoadFile(const std::string& path, const std::string& label);
		CommandResult ReplayCommand(const std::vector<std::string>& a);
		void BindResources();                                    // resource nodes of the scene: what is gathered goes to the actor's bag
		void StepResources();                                    // tools as tags and depleted nodes, once per simulation step
		CommandResult ResourcesCommand(const std::vector<std::string>& a);
		CommandResult PlanWorldCommand(const std::vector<std::string>& a);   // `planworld` (PlanWorldCommand.cpp)
		CommandResult PlayPlanSite(glm::vec2 at, int chunks);
		void ReopenPlanView(uint32_t seed, float km, glm::vec2 site, float size);   // a loaded game on a plan's map: its chunks round it
		// a game on the plan's map (built): the wild resources, a clan of `members` (and clans - 1 more), the player in it (`play here`); a band
		// of the nomad phase brings what it knows, its food (days) and its village chosen for good (`settled`)
		// (`camp`: where the clan's camp goes on the map, editor coordinates; null: where the site choice says)
		CommandResult StartPlanGame(int members, int clans, const std::vector<std::string>& know, float foodDays, bool settled, const glm::vec2* camp = nullptr);
		// the ground a village played makes (its clearing, fields, yards and tracks): the next `generate plan` builds its map with it, once
		std::shared_ptr<const PlanVillageGround> m_PlayVillageGround;
		CommandResult NomadsCommand(const std::vector<std::string>& a);   // `nomads` (NomadsCommand.cpp): step 3 of docs/SIGUIENTES_PASOS.md
		void DrawNomadsWindow();
		void SyncPlanVillages();   // the nomad phase's villages round the map played, drawn by m_PlanView (NomadsCommand.cpp)
		std::unique_ptr<NomadSession> m_Nomads;
		bool m_ShowNomads = false;
		void DrawPlanWorldMap();      // the plan from above: where the camera and the map played are; a click takes the camera there
		bool m_ShowPlanMap = false;
		glm::vec2 m_PlanMapPick{ 0.0f };   // the last point clicked on it (world metres)
		bool m_PlanMapPicked = false;
		CommandResult TribeCommand(const std::vector<std::string>& a);
		CommandResult TelemetryCommand(const std::vector<std::string>& a);
		// H12 (EditorExplore.cpp): the regions of the generated world, kept in step with it and handed to the tribe; `region list|info`.
		void SyncRegions();
		CommandResult RegionCommand(const std::vector<std::string>& a);
		CommandResult AiCommand(const std::vector<std::string>& a);
		CommandResult KnowledgeCommand(const std::vector<std::string>& a);   // `knowledge status [name|clan]`, `knowledge grant <name|clan> <tech>` (H11)
		// H18 (EditorEconomy.cpp): `economy status|plan|give|stockpile|demand` and `field status|mark`: production chains, spoilage, stores and fields.
		CommandResult EconomyCommand(const std::vector<std::string>& a);
		CommandResult FieldCommand(const std::vector<std::string>& a);
		// H14 (EditorConflict.cpp): the fights of the world in the simulation step (a death in the scene is a ragdoll), `combat status|log|hurt|fight`,
		// `hostile [a b [value]]` and `raid <clan>|status`.
		void StepCombat();
		bool RestoreCombat(const std::string& json);             // the "combat" section of a save: {"fights": ..., "hostility": ...}
		CommandResult CombatCommand(const std::vector<std::string>& a);
		CommandResult HostileCommand(const std::vector<std::string>& a);
		CommandResult RaidCommand(const std::vector<std::string>& a);
		// Social life (EditorSocial.cpp, docs/VIDA_SOCIAL.md): `social status`, `rite list|start`, `belief status|omen`, `hunt status|wildlife`; the
		// game of the rules let loose around a new camp, and the "Social life" section of the Tribe panel.
		void RegisterSocialCommands();
		std::string SpawnWildlife(const Tribe& tribe);
		void DrawSocialSection();
		// T411 (EditorSocial.cpp, GB/Gameplay/FishingSites.h): the fishing spot of each school of the world's water (by school: its name, "" none),
		// its bank found once per world and the spots read again when the scene's systems change; `fish sites` counts them; each half second the
		// schools of a spot fished empty show fewer fish (WorldInstance::FishFullness).
		struct FishingLinks
		{
			const GeneratedWorld* World = nullptr;
			size_t Schools = 0;
			std::vector<glm::vec2> Banks;
			std::vector<char> HasBank;
			uint64_t Revision = 0;
			std::vector<std::string> Sites;
			float Timer = 0.0f;
		};
		mutable FishingLinks m_FishingLinks;
		const std::vector<std::string>& FishingSiteNames() const;
		void UpdateFishFullness(float dt);
		std::string FishingSitesReport() const;
		// The fishing spot of the school nearest `at` (on the water: within the school's circle and a few metres more), "" when none.
		std::string FishingSiteAt(const glm::vec3& at) const;
		// H15 (GameMode.cpp): `play` makes a game and puts the player in clan 0; `game <action>` is what its keys do; each frame the keys, the
		// quality, the body and camera of the player, the news; the interface over the viewport and the clan panel.
		void RegisterGameCommands();
		CommandResult PlayCommand(const std::vector<std::string>& a);
		CommandResult GameCommand(const std::vector<std::string>& a);
		CommandResult FoundingCommand(const std::vector<std::string>& a);   // T310: `game founding ...` (Gameplay/EditorFounding.cpp)
		CommandResult PriorityCommand(const std::vector<std::string>& a);   // T306: `game priority ...` (Gameplay/EditorColonyWork.cpp)
		CommandResult StockCommand(const std::vector<std::string>& a);      // T307: `game stock ...` (Gameplay/EditorColonyWork.cpp)
		CommandResult PostCommand(const std::string& sub, const std::vector<std::string>& a);   // T424: `game post <person|sel> <post|none>`, `game posts`
		CommandResult ModuleCommand(const std::string& sub, const std::vector<std::string>& a);   // prototype TALLERES 10 / TL4: `game module|recipe ...` (Gameplay/EditorModules.cpp)
		void DrawYardSheet(const std::string& name, const BuildingDef& def, float width);     // prototype: the "Yard" and "Recipes" sections of a building's sheet (ColonyYard.cpp)
		void DrawYardWorld(float ox, float oy, float w, float h, const std::string& name);
		// TL9 (TALLERES 5; ColonyWorkshop.cpp): the workshop's block of a building's sheet, a person's "Change post...", `colony workshop ...`
		void DrawWorkshopSheet(const std::string& name, const BuildingDef& def, float width);
		void DrawPostPicker(const Tribe& t, const TribeMember& m, float width);
		CommandResult WorkshopUiCommand(const std::vector<std::string>& a);
		// T412 (ColonyWorkshop.cpp): the seats of a research station in its sheet ("Working here", "Assign...", "Remove") and `colony seat ...`
		void DrawResearchSeats(const std::string& name, float width);
		CommandResult ResearchSeatUiCommand(const std::vector<std::string>& a);
		std::string ResearchDutyText(const Tribe& t, const TribeMember& m) const;   // what a posted person does about its seat, in the player's words
		std::string WorkshopWhy(const std::string& why) const;   // why an order is skipped (Workshops::Orders, English) in the player's words    // prototype: the slots and work points of the selected house on the ground (ColonyYard.cpp)
		// T370/T371 (D90 B1, B2; ColonyHomes.cpp): what a building gives as icons and numbers, where a person lives and works, who lives in a house
		CommandResult HomeCommand(const std::string& sub, const std::vector<std::string>& a);   // `game home <person>`, `game residents <house>`, `game gives <building>`
		struct GiveLine { std::string Icon, Text; };
		GiveLine GiveLineOf(const Provision& p, bool added) const;            // one provision in the player's words, with its atlas icon
		GiveLine GiveLineOf(const Provision& p, bool added, const Lang& lang) const;   // (T413: in a given language)
		Provisions HouseGives(const Tribe& t, const std::string& name, const BuildingDef& def, std::string* tip) const;   // a building with its size and standing modules
		bool DrawGives(const Provisions& list, bool added, float width, const std::string& tip);   // the lines of a "Gives" block; false (nothing drawn) when empty
		struct Post { std::string Building, Station; bool Research = false; };   // where a person works: a building of the clan, else a station of the camp (T412: Research, its seat at a research station)
		Post PostOf(const Tribe& t, const TribeMember& m) const;
		void DrawColonyFlash(float ox, float oy, float w, float h);           // the ring of `colony focus` round a building, a few seconds
		// P3-U2 (D90 B2; ColonyHomes.cpp): `colony route <person> on|off` and the last legs of that person drawn on the ground (Routes, T372)
		CommandResult RouteCommand(const std::vector<std::string>& a);
		void DrawColonyRoute(float ox, float oy, float w, float h);
		std::string RoutePlace(const std::string& place) const;              // a leg's place in the player's words ("the camp", a building, a node)
		// T381: the lines of a "Gives" or "Improves" block, flowing in rows inside `width` (DrawGives draws a building's with it)
		bool DrawGiveLines(const std::vector<GiveLine>& lines, unsigned int ink, float width, const std::string& tip);
		std::vector<GiveLine> TechImproves(const TechDef& def) const;          // T381: what a technology's `modifiers` change, one line per key
		std::vector<GiveLine> TechImproves(const std::map<std::string, float>& modifiers, const Lang& lang) const;   // (T413: in a given language)
		CommandResult ResearchCommand(const std::vector<std::string>& a);   // T324: `game research [add|remove|top <tech>|clear]` (Gameplay/EditorColonyWork.cpp)
		void StepGame(float dt);
		void GameKeys();
		void RefreshPrompt();
		std::vector<std::string> GameHud() const;
		void DrawGameHud(float ox, float oy, float w, float h);
		// the observer of the free mode (ObserverView.cpp): the clans one by one with the game's look, inside the editor's viewport
		CommandResult ObserverCommand(const std::vector<std::string>& a);
		CommandResult ObserverLookAt(const glm::vec2& where);   // [go]: the god's camera over a place, keeping its turn and tilt
		void DrawObserver(float ox, float oy, float w, float h);
		// the tree of knowledge (TechTreeView.cpp): t's technologies as a graph over the window; `playing`: its card may set the player's aim
		void DrawTechTree(const Tribe& t, bool playing, float ox, float oy, float w, float h, bool& open, std::string& pick);
		// T341: the one state of every technology for t (GB/Game/TechStatus.h, with the clans t has dealings with), and it in the player's words:
		// "being studied, 34 %", "no flint at hand", "after Tillage"... (TechTreeView.cpp; the tree, the Knowledge tab and the sheet read them)
		TechStatus TechStatusOf(const Tribe& t) const;
		std::string TechStateText(const TechStatus& s, const std::string& tech, bool queueOnly = false) const;   // T383: queueOnly, a clan that learns only what is queued
		std::string TechWhyText(const TechStatus& s, const std::string& tech) const;
		// T340 (TechTreeView.cpp): the goals that open `tier` in the player's words ("the longhouse or 14 buildings", with `numbers` "... 3/14"),
		// who studies (each living person and its number for the job "research" in the work table: 0 = never), the strip of the queue under the
		// tree (a1) and the card of the picked technology (a2)
		std::string TierGoalsText(const Tribe& t, int tier, bool numbers) const;
		std::vector<std::pair<std::string, int>> StudyPeople(const Tribe& t) const;
		void DrawStudyStrip(const Tribe& t, const TechStatus& status, float width);
		void DrawTechCard(const Tribe& t, const TechStatus& status, bool playing, bool ownQueue, std::string& pick);
		// T382 (D90 B8; ResearchProgress.cpp): what moves a technology on (GB/Game/ResearchSeats.h's Explain) in the player's words: who is on it
		// now and where (or nobody and why), the bar by origin (its parts add up to its percentage), no research seat (half pace, [Build ...]) and
		// the ways; drawn under the queue's current one in the Knowledge tab and in the tree's card; `colony research why <tech>` prints it
		struct ResearchProgressView
		{
			struct Part { int Kind = 0; std::string Icon, Label, Value; float Share = 0.0f; };   // Kind: tries, use, watching, lessons, other, before
			bool Shown = false;          // false: it is not being learnt (known, or no such technology)
			std::string Now;             // "Ana at lore stone 1" / "nobody on it now: ..."
			bool NowIdle = false;
			std::vector<Part> Parts;
			float Total = 0.0f;          // the bar, 0..1
			std::string TotalText;       // "46 %"
			std::string Whose;           // whose record it is, when not the one sitting at it ("" = theirs)
			std::string Seat;            // the warning of the research seat ("" = none)
			std::string BuildId, BuildLabel, BuildTip;   // the building that gives the seat ([Build ...]: `director hand place <id>`)
			bool BuildOk = false;
			std::string Ways;
			std::string Pace;                  // T432 (R5): "at this pace: ~6 h" / "no pace yet: nobody has tried it" (GB/Game/ResearchPace.h)
			std::vector<std::string> People;   // T432: each person's part, "Ana: 3 tries, +45 %", the furthest on first
		};
		ResearchProgressView ResearchProgressOf(const Tribe& t, const TechStatus& status, const std::string& tech) const;
		void DrawResearchProgress(const Tribe& t, const TechStatus& status, const std::string& tech, float width, bool act, const std::string& closeTree,
			const std::string& title = std::string());
		CommandResult ResearchUiCommand(const std::vector<std::string>& a);   // `colony research why <tech>`
		bool* BookFlag(const std::string& sheet);   // the flag of a sheet of the clan book (BookSheets(), GameMode.h); null when there is no such sheet
		void DrawKeysSheet();        // the clan book's Keys sheet
		// the sheets that look at the clan and the world (GameSheets.cpp)
		// the sheets that look at a clan (GameSheets.cpp): the player's in the game, any in the observer; `playing`: its buttons may queue `game` commands
		void DrawVillageSheet(const Tribe& t);              // the village at a glance: era, people, beds, food, water, fields, store and what the clan wants built
		std::vector<std::string> BuildingDoes(const BuildingDef& def) const;   // what a building does once it stands, a line per effect (Lang)
		std::string JobName(const Job& j) const;            // a job of the board in the player's words (Lang)
		void DrawBoardSheet(const Tribe& t, bool playing);  // the job board by kind: an icon, have/want, who holds it (and Take/Leave it when playing)
		void DrawHomesSheet(const Tribe& t, bool playing);  // each household: its house, its members and its pantry
		void DrawClansSheet(const Tribe& t);                // the other clans seen from t's: colour, people, era, stance, feeling, pacts and what passed between them
		void DrawTechSheet(const Tribe& t);                 // what is being worked out, the eras and every technology: known, being learnt, open or locked
		void DrawMapSheet();         // the map of areas: what is painted, its legend and the resource zones nearest the camp
		void DrawStorySheet();       // the story so far, by day
		void DrawGameConsole(float ox, float oy, float w, float h);   // the console inside the game (`game console`), with the frame rate and draw calls
		void DrawGamePanels(float ox, float oy, float w, float h);   // the action bar and the panels of the bag, the people and the buildings (GamePanels.cpp)
		// ---- the selection, in the free mode and in a game (SelectionView.cpp): the card of what a click picked (a character, a resource node, a
		// building or a site) and the bubble over a selected character (what it does, the thing it is after, how it feels), with the icons of
		// assets/ui/icons.png (tools/make_icon_atlas.py)
		void DrawSelection(float ox, float oy, float w, float h, std::string& selected);   // clears `selected` when it is gone or the card is closed
		void DrawBubble(float ox, float oy, float w, float h, const std::string& name);
		void DrawResearch(const ClanKnowledge& k);                  // U6: a bar for each technology the clan is working out, and who is on it
		std::string PickSelectable(const struct Ray& ray) const;
		// T410: a tree of the world's scenery ("Tree 12": no ability system, so PickSelectable passes it by) under the ray, "" = none. The radial
		// takes it when nothing selectable is there, so a right click on any tree offers "Fell" (GB/Game/Felling.h makes it a node then). D0: a rock
		// of the world ("Rock 3") too, which offers "Quarry" (GB/Game/Quarrying.h).
		std::string PickSceneryTree(const struct Ray& ray) const;
		// U1 (MapOverlay.cpp): the map of areas painted on the ground, with its filters
		struct MapAreas
		{
			bool On = false, Territory = true, Home = true, Zones = true, Productivity = false;
			std::string Item;                     // the item of the productivity map
			float Reach = 300.0f;                 // metres round what the camera looks at
			std::vector<ResourceZone> ZoneList;   // the world's resource zones (planned again when the world changes)
			uint64_t ZonesBuild = 0;
		};
		MapAreas m_MapAreas;
		std::vector<std::pair<const Tribe*, ClanId>> MapClans() const;
		ClanId FoundClan(ClanId parent, const glm::vec2& camp, const std::string& name);   // N7 (EditorClans.cpp)
		void PlaceWell(const std::string& name, const glm::vec2& at);                         // a well and its ability system (EditorClans.cpp)
		void DrawMapOverlay(float ox, float oy, float w, float h);
		void DrawMapPanel();
		CommandResult MapAreasCommand(const std::vector<std::string>& a);
		std::string PickArea(const struct Ray& ray, float* hitAt = nullptr) const;   // U2: a building by its footprint, an animal by its size ("" = none)
		// T261: a resource node's box: the bounds of the look it is drawn with now (its model, variant and how full it is), in the entity's frame, and
		// that frame (the renderer's). False when it is not a node. Without a look, a box the size of a person.
		bool NodeBox(EntityId id, glm::mat4& world, glm::vec3& lo, glm::vec3& hi) const;
		// Where a ray meets a node's look: the boxes of its pieces (a tree's trunk and its crown apart, not one box with the air under the crown),
		// with a hand's width of slack and a least size when `padded` (a click), as drawn when not (the probe's judge). tIn/tOut along the ray and
		// the volume of the piece it met first.
		bool NodeRay(EntityId id, const struct Ray& ray, bool padded, float& tIn, float& tOut, float& volume) const;
		bool KitBounds(const std::string& path, glm::vec3& lo, glm::vec3& hi) const;   // a kit piece's glTF bounds, loaded once
		void ClickSelect(const struct Ray& ray);                    // the free mode's left click in the viewport (the god's screen, the observer, the editor)
		CommandResult PickCommand(const std::vector<std::string>& a);   // `pick <name>|off|at <x> <y>|probe [metres]`
		mutable std::map<std::string, std::vector<std::pair<glm::vec3, glm::vec3>>> m_LookBoxes;   // T261: model#variant#mask -> local bounds: the whole, then each piece
		mutable std::map<std::string, std::pair<glm::vec3, glm::vec3>> m_KitBoxes;    // glTF path -> bounds (min > max: it could not be loaded)
		void DrawArea(float ox, float oy, float w, float h, const std::string& name);   // U2: the selection's area on the ground
		void DrawItems(const Inventory& items);                     // the grid of what a bag or a store holds    // a character, else a node, else a building or anything with abilities ("" = nothing)
		bool IconButton(const char* id, const std::string& icon, float size);   // an image button of the atlas; false (and nothing drawn) without that icon
		bool IconUv(const std::string& id, glm::vec2& uv0, glm::vec2& uv1);   // false when the atlas has no such icon
		bool Icon(const std::string& id, float size);                         // an ImGui item; false (nothing drawn) when there is no such icon
		const TribeMember* AnyMember(const std::string& name) const;          // of the first tribe or of any clan
		std::unique_ptr<Texture2D> m_IconTexture;
		std::map<std::string, glm::vec2> m_IconCells;   // id -> top-left pixel of its cell
		float m_IconCell = 128.0f;
		bool m_IconsTried = false;
		std::string m_FreeSelected;                      // what a click picked in the free mode
		void GameNote(const std::string& text);
		// V2: what a person says about something it remembers (intent "tell"): the one place that turns a fact and a feeling into words, in
		// English like the log (the interface translates it). A language model could take its place, given the same intent and facts.
		std::string Speak(const std::string& intent, const std::string& speaker, const HistoryEvent& e, const Recollection& r, float opinion) const;
		// V2: `speaker` tells `listener` the weightiest thing it remembers that the listener does not know (the listener remembers it); "" = nothing.
		std::string TellNews(const std::string& speaker, const std::string& listener);
		// V3: requests (GB/Game/Requests.h): what a request asks, in a sentence (English, the interface translates it); a request done (the bond,
		// the standing, the deed in the history); what a talk brings about (a new request, a reminder, one done).
		std::string AskLine(const Request& r) const;
		void RequestDone(int id);
		std::string TalkRequest(const std::string& who);
		int ClanIdOf(const std::string& member) const;
		// V3: who can carry on when the player's character dies: its descendants first (its lineage), then kin, its clan and the other clans.
		struct HeirOption { std::string Name, Clan, Tie; bool Lineage = false; };
		std::vector<HeirOption> Heirs(const std::string& dead) const;
		void DrawHeirChoice();
		GameModeState m_Game;
		ControlRules m_Controls = DefaultControls();             // the "controls" section: keys, interface, how `play` starts
		CommandResult NavCommand(const std::vector<std::string>& a);
		std::string AiStatsLine() const;   // H16: `stats ai` (Gameplay/EditorGameplay.cpp)
		void DrawNavDebug(float ox, float oy, float w, float h);   // blocked and costly cells and the paths walked, over the viewport
		CommandResult InteractivesCommand(const std::vector<std::string>& a);
		CommandResult SiteCommand(const std::vector<std::string>& a);         // H8: where a clan would settle
		CommandResult SettlementCommand(const std::vector<std::string>& a);   // H8: the buildings and sites of the tribe
		void SyncGameplay();                                     // ability systems from the scene's entities (after a scene is loaded or the garden built)
		void SyncNewGameplay();                                  // ... only for the entities that have none yet (the rest keep running: a patch added to a big world)
		CommandResult AbilityCommand(const std::vector<std::string>& a);
		CommandResult GardenCommand(const std::vector<std::string>& a);
		void DrawTimelinePanel();
		void DrawAnimBindingsPanel();      // EditorAnimBindings.cpp: which clip each action plays, and how
		void RegisterAnimBindingCommands();
		// Animation bindings: puts the controlled character in front of the nearest node of that type (giving it the tool the node asks for) and makes it
		// use the ability that works it, so the clip that plays is the real one, with its props. False and the reason in `report` when it cannot.
		bool TryOnNode(const std::string& nodeId, std::string& report);
		void DrawGraphPanel();
		void DrawTestsPanel();
		// simulation QA (EditorQA.cpp): `qa`, the live monitor of the invariants and the QA panel
		CommandResult QaCommand(const std::vector<std::string>& a);
		SimView QaView() const;
		void StepQa();
		void DrawQaPanel();
		// the Priority Graph window (EditorPriorityGraph.cpp): the graph of decision priorities of the characters (docs/GRAFO_PRIORIDADES.md)
		void DrawPriorityGraphPanel();
		void DrawTerrainGraphPanel();
		bool m_ShowPriorityGraph = false;
		bool m_Undergrowth = true;   // `visuals undergrowth on|off` (reference pictures: tools/tree_refs.py)
		bool m_ShowTerrainGraph = false;
		std::shared_ptr<PriorityGraphUi> m_PgUi;
		std::unique_ptr<class TerrainGraphUi> m_TgUi;
		void BuildDefaultLayout(unsigned int dockspaceId, float width, float height);

		// scene
		Scene m_Scene;
		Camera m_Camera;
		OrbitController m_Orbit;
		CamMode m_CamMode = CamMode::Free;
		std::string m_FollowMember;                              // whose tribe member the Follow camera orbits
		bool m_OrbitGlide = false;                               // T409: the orbit's look point sliding to m_OrbitGoal (a [go] of the colony)
		glm::vec3 m_OrbitGoal{ 0.0f };
		float m_OrbitGoalDistance = 40.0f;
		float m_ColonyPitch = 0.55f;                             // T409: the tilt the player chose on the colony's screen (a slope only raises the frame's own)
		bool m_ColonyPitchSet = false;                           // (false off the colony's screen: taken from the orbit on coming back)
		glm::vec2 m_CursorNorm{ 0.5f };                          // the mouse over the viewport, 0..1 (top-left origin), for the ground pick
		std::unique_ptr<Renderer> m_Renderer;
		std::unique_ptr<Framebuffer> m_ViewportFb;
		std::unique_ptr<Weather> m_Weather;
		WorldInstance m_World;
		PlanWorldView m_PlanView;   // step 2 of docs/SIGUIENTES_PASOS.md: a large world's plan round the map played (`planworld`)
		std::unique_ptr<PlaySite> m_PendingPlay;   // the site of the map being built for it (applied when the world is built)
		std::future<GeneratedWorld> m_WorldBuild;
		bool m_WorldBuildPending = false;
		WorldDesc m_WorldDesc;
		float m_WildResources = 0.0f;   // density of the last `resources world` on this world (0 = none): saved in WorldParams, the nodes go in the baseline
		NatureConfig m_Nature;          // the patches (forests, stony ground, flower beds) of assets/data/bosques.json; its abundance is the default density
		NatureConfig NatureFor(float density) const { NatureConfig c = m_Nature; c.Abundance = density; return c; }
		// T462: the wild nodes ShellNew planned for its start check, kept for the `resources world` that `village` runs next on the same world
		// (PlanWorldNature once, not twice); used once when the seed and the density match, then dropped
		struct PlannedNature { bool Ready = false; uint32_t Seed = 0; float Density = 0.0f; std::vector<ResourceSpot> Spots; };
		PlannedNature m_PlannedNature;
		std::unique_ptr<EnvironmentMap> m_EnvMap;
		std::shared_ptr<Model> m_Model;
		std::unique_ptr<ModelInstance> m_Instance;
		GameplayWorld m_Gameplay;                                // tags, attributes, effects and abilities of the entities and the player (see GB/Gameplay)
		GardenSystem m_Garden;
		ResourceSystem m_Resources;
		ForestSeeding m_Forest;                                  // T425: the forest sows itself (StepWorld, after m_Resources.Turn; as GBSim)
		ForestSeeding::Host ForestHost();                        // T425: what its seeds see of the scene (as SimRun's)
		bool m_SeasonVisuals = false;                            // the season drives weather, snow and foliage (`ecology visuals`)
		std::string m_AutoWeather;
		float m_AutoSnow = -1.0f;
		glm::vec3 m_AutoLeaf{ -1.0f };
		EcologySystem m_Ecology;                                 // rabbits that eat, breed and starve (`ecology spawn`)
		CombatSystem m_Combat;                                   // H14: the fights of the world (members, animals), wounds and morale (`combat`)
		HostilityTable m_Hostility;                              // H14: who is hostile to whom until the clans of H13 say it (`hostile`)
		struct Grave { std::string Name, Cause; glm::vec2 Pos{ 0.0f }; };
		std::map<std::string, Grave> m_Graves;                   // who died of any cause (hunger and thirst too): the body falls as a ragdoll and a cross marks the place
		uint64_t m_CombatSeq = 0;                                // the last combat event the editor looked at (deaths become ragdolls)
		double m_HostilityDay = 0.0;                             // the day of the needs' clock the grievances last faded on

		InteractiveSystem m_Interactives;                        // campfire, well and door with a state of their own (`interactives build`)
		BuildingSystem m_Buildings;                              // H8: the construction sites and buildings (their defs are the "buildings" of the content)
		std::string m_NoInteractiveTimers = "{\"timers\":[]}";   // what InteractiveSystem::ToJson says when nothing is burning or filling
		bool m_StrictScript = false;                             // --strict=1: scripted lines that fail make the editor exit with 1
		int m_FocusWorldState = 0, m_FocusAbilities = 0;         // the same for the World state and Abilities panels (panel <name> on)
		// T79: what the World state panel lists, made in one walk of the ability systems and kept until a system is created or removed (the
		// world's Revision) or a second has passed (food, fuel and units change without a new revision): a valley of 70 000 systems walked four
		// times a frame, copying every name, cost the panel ~18 ms of CPU a frame.
		struct WorldStateRows
		{
			uint64_t Revision = 0;
			std::chrono::steady_clock::time_point Made{};
			bool Valid = false;
			std::string Ecology;                                  // m_Ecology.Describe()
			struct Animal { std::string Label; float Food = 0.0f; };
			std::vector<Animal> Animals;
			std::vector<std::string> Interactives, Kinds, Garden;  // one line each, as drawn
		} m_WorldStateRows;
		int m_FocusTribe = 0;                                    // frames left in which the Tribe panel is brought to the front (after tribe build)
		bool m_AiDebug = false;                                  // `ai debug on`: cones, obstacles and memory drawn in the viewport
		bool m_NavDebug = false;                                 // `nav debug on`
		bool m_ClanOverlay = true;                               // `overlay on|off`: fields, stockpiles and a label (name, trade, task) over each member
		int m_TimeScale = 1;                                     // simulation steps per frame (`timescale`)
		RegionMap m_Regions;                                     // H12: the regions of the world (derived from the seed and the wild density, never saved)
		std::string m_RegionsKey;                                // what they were built from ("" = not built)
		int m_RegionTicks = 0;                                   // simulation steps to the next count of the predators
		Tribe m_Tribe;                                           // the first tribe (`tribe build`): workers that gather, carry, craft and light a fire alone
		std::vector<std::unique_ptr<ITribeBody>> m_TribeBodies;
		std::string m_TribeModel = "fox";                        // what the members were made from: the children of the tribe are spawned from it (H9)
		void SetTribeSpawner();                                  // gives the tribe the way to give a newborn an actor
		SimMonitor m_SimQA;                                      // the invariants of the simulation, checked live (`qa`, QA panel)
		bool m_QaWarned = false;
		int m_FocusQA = 0;
		std::string m_QaLastSim, m_QaLastFindings;               // what the last `qa sim` said
		// H13 (EditorClans.cpp): every clan of the world; clan 0 is m_Tribe (the first tribe, saved in the "ai" section as before), the others are
		// kept by the clan world (`clan new`) and saved in the "clans" section. `clan select` chooses the one the Tribe panel and `tribe` reports show.
		ClanWorld m_Clans;
		ColonyFounding m_Founding;                               // T310: the candidates of the player's clan (`game founding`; `tribe build ... party <n>` seats them)
		WorldDirector m_Director;                                // T195: the god of the world (GB/Game/WorldDirector.h): `director ...`, saved in the "director" section
		ValueRules m_Values = DefaultValueRules();               // V2: what people value (GB/Game/Values.h)
		TelemetrySink m_Telemetry;                               // the telemetry of the run (`telemetry start <file>`, --telemetry=<file>): see docs/DATOS_INDIVIDUO.md
		ClanHostility m_ClanHostility;                           // H14: the hostility of the fights from the clans' diplomacy (the table for the rest)
		// The visual layer (EditorVisuals.cpp, docs/VISUALES.md): node, building and creature looks from assets/data/visuals.json (the "visuals" section of
		// the packs) drawn by the EntityRenderer's hook, and the tribe director (props, activity montages, reach, fields and piles) for every clan.
		SceneVisuals m_Visuals;
		TribeVisuals m_TribeVisuals;
		bool m_WorkFxGround = false;
		WorkEffects m_WorkFx;   // A45: the field work's particles and the plants pushed by bodies (visuals.json "workFx"; `visuals workfx`)
		void BindVisuals();
		void UpdateVisuals(float dt);
		void AddVisualsToScene();
		void RegisterVisualCommands();
		// T254 (EditorVisuals.cpp): `thumbs build [id...] | status`, the picture of every building of the content, finished, seen from three
		// quarters above, rendered offscreen by a renderer of its own to assets/ui/thumbs/<id>.png (transparent background); the hand's grid
		// (ObserverView.cpp) loads them once, a colour and a grey copy, and falls back to the atlas's building icon when one is missing.
		CommandResult ThumbsCommand(const std::vector<std::string>& a);
		struct BuildingThumb
		{
			std::unique_ptr<Texture2D> Colour, Grey;   // (the grey one for what the clan cannot raise yet)
		};
		std::map<std::string, BuildingThumb> m_BuildingThumbs;   // loaded on first use; an entry without textures: no file
		const BuildingThumb* BuildingThumbOf(const std::string& id);
		// T5c (TrailsView.cpp): the clans' trails on the ground (the terrain's colour, the grass) and in the navigation, and `trails`
		struct TrailsView;
		std::shared_ptr<TrailsView> m_TrailsView;
		void RegisterTrailCommands();
		void UpdateTrailsView();
		ClanId m_ActiveClan = 0;
		struct ObserverState
		{
			bool On = false;                // `observer on|off`, the Clans button over the viewport, View > Observe the clans
			std::string Tab = "clan";       // the sheet of the observed clan's book shown ...
			std::string Ask;                // ... and one a command asked for (selected on the next frame)
			std::string HeldTip;            // `observer tip <bar button>|off`: its tooltip held open over it, as a hover would (the captures)
			bool Folded = false;
			bool Tree = false;              // the tree of knowledge of the observed clan (`observer tree`)
			std::string TreePick;            // the book shows only its tabs (`observer fold`, the card's button)
			float CardBottom = 0.0f, BookWidth = 0.0f;   // where the clan card ended and how wide the book was, last frame (the selection goes between)
			// U1: the god's screen (`observer screen on|off`): the observer over the whole window, like the game's screen, with no editor panel; the
			// god's bar on top (the clock, the season, the weather, the speed) and the observer's own pause (`observer pause`), which stops the
			// simulation of the free mode (never a game's: that one has `game pause`)
			bool Screen = false;
			bool Paused = false;
			float BarBottom = 0.0f;       // where the god's bar ended last frame (the card and the book go under it)
			// the boxes the god's screen drew last frame over the world (x0, y0, x1, y1; all 0 = not drawn), for `observer status`'s layout: line
			struct Box { float X0 = 0.0f, Y0 = 0.0f, X1 = 0.0f, Y1 = 0.0f; };
			Box BarBox, CardBox, BookBox, ViewBox;
			// U2: the clans' list of the god's screen (in the card's place) and the clan whose quality of life tooltip `observer tip <clan>` holds
			// open (a script has no mouse: -1 = none)
			Box ClansBox;
			int Tip = -1;
			bool StageTip = false;          // D48: `observer tip stage` holds the stage's tooltip of the god's bar open (for a capture)
			int WinterTip = -1;             // `observer tip winter <clan>`: holds the winter's tooltip of that clan's row open (for a capture)
			// U5/U6: the book's tabs in groups, so they fit without scrolling (MODO_DIOS_UX 3.0): Clan, Person (the members, and one person's
			// sheet), Chronicle, and More (the clan's other sheets, a wrapping row of buttons). Tab keeps the sheet shown (`observer status`);
			// More is the one More shows. TabsNeed/TabsRoom: the width the group tabs want and have, MoreRows the rows of More's buttons
			std::string More = "village";
			float TabsNeed = 0.0f, TabsRoom = 0.0f;
			int MoreRows = 0;
			// U5: the world chronicle's filters (`observer chronicle <clan|all> [kind...] [weight <n>]`): the clan (-1 all), the groups hidden
			// (StoryKinds.h) and the least weight; the event the camera was last sent to (`observer go <event>`, the [go] buttons)
			int ChronicleClan = -1, ChronicleWeight = 1;
			std::set<std::string> ChronicleHidden;
			int GoEvent = 0;
			// U5: the news of the god's screen: the weighty events of the world since the screen opened (the history's ids), with the real time
			// they came; NewsSeen is the newest id looked at (-1: not yet, set to the newest when the screen first draws: no flood of the past)
			struct News { int Event = 0; double At = 0.0; };
			std::deque<News> NewsList;
			int NewsSeen = -1;
			Box NewsBox, FollowBox, SelectionBox;
			Box AlertsBox;                  // T220: the alerts' stack (top right, left of the book) ...
			bool AlertsFolded = false;      // ... folded by the counter of the god's bar (`observer alerts fold`)
			// U6: the person the Person tab shows (`observer person <name>`; "" = the members' table) and the selection last turned into it
			std::string Person, SelectionSeen;
			// T336 (L6): the groups of the job board shown whole (the rest show their 3 most pressing and "... N more")
			std::set<std::string> BoardOpen;
		} m_Observer;
		// T201 (ObserverView.cpp): the god's hand under the observer: its bar (the influence, the faith and the pressure of the clan under the hand,
		// [Build], [Omen]), the palette or the omens' menu over it, and the building being placed as a ghost footprint that follows the mouse over the
		// ground (green where the sign can go, red with why not). A click queues `director sign ...` (the UI never calls PlaceSign: the replay has it).
		// `director hand ...` and `director ghost ...` drive the same without a mouse (HandCommand).
		struct HandState
		{
			std::string Menu;                    // "" | "build" | "omen" | "focus": what is open over the bar
			std::string Calling;                 // T239: the person whose sheet shows the menu of callings ("" = closed)
			std::string Building;                // the building being placed ("" = none)
			std::string Moving;                  // D111: `director hand move <building>`: the standing building the ghost moves ("" = a new one)
			float Yaw = 0.0f;                   // degrees, passed to the sign (T269: in the colony the site and its building turn with it)
			bool Pinned = false;                 // `director ghost`: the ghost stands at PinX, PinZ as if the cursor were there
			float PinX = 0.0f, PinZ = 0.0f;
			bool Has = false;                    // the ghost is on the ground this frame, at X, Z
			float X = 0.0f, Z = 0.0f;
			// PreviewSign touches the clan's caches: it is asked only when its key changes (the clan, the building, the metre cell, the open sign,
			// the whole influence), at most once a frame
			bool Cached = false;
			int KeyClan = -1, KeyX = 0, KeyZ = 0, KeyOpen = 0, KeyInfluence = 0, KeyYaw = 0;   // (T269: the turn changes the footprint)
			std::string KeyBuilding;
			DirectorSignPreview Preview;
			std::map<int, std::string> SignSeen;  // sign id -> the state last drawn (a toast when it changes)
			int Tip = 0;                         // `director hand tip <id>`: the sign whose marker's card is held open (0 none)
			std::string Tab = "all";             // T254: the grid's category ("all", "homes", "food", "crafts", "fire_water", "worship", "defense", "community")
			std::string Peek;                    // T254: `director hand peek <building>`: the grid cell whose card is held open (for captures)
			ObserverState::Box Box, MenuBox;
			glm::vec2 PressL{ 0.0f }, PressR{ 0.0f };
			bool DownL = false, DownR = false;
		} m_Hand;
		CommandResult HandCommand(const std::vector<std::string>& a);
		std::string HandStatus() const;
		void DrawHandBar(float ox, float oy, float w, float h);     // the bar and its menus (inside the observer's theme)
		void DrawHandGrid(const Clan& clan, float room, float maxH);   // T254: the [Build] menu's grid of buildings (inside the menu's window)
		void DrawHandWorld(float ox, float oy, float w, float h);   // the ghost, the signs' markers and the clicks on the ground
		const DirectorSignPreview& HandPreview(int clan, float x, float z);
		void HandToasts();
		// T269 (MODO_COLONIA C-1): the clan under the hand: the player's own in the colony (the clans' list only picks what the book shows), else the one picked
		int HandClan() const { return m_Director.Colony() && m_Director.ColonyClan() >= 0 ? m_Director.ColonyClan() : m_ActiveClan; }
		// T276 (MODO_COLONIA §4.4): a site of the player's clan as its sheet shows it (GameMode.cpp): what it raises, its state, what was brought for the
		// phase in course, who brings or builds for it now and its place among the clan's open sites (1-based, the order they were placed in)
		struct SiteInfo
		{
			Tribe* Clan = nullptr;
			const BuildingDef* Def = nullptr;
			SiteState State;
			std::map<std::string, int> Brought;
			std::vector<std::string> Workers;
			int Queue = 0, Queued = 0;
		};
		bool SiteInfoOf(const std::string& site, SiteInfo& out) const;
		std::string SiteText(const std::string& site) const;   // `game site <name>`: the sheet in a line (English: the tests read it)
		void DrawDefeat(float ox, float oy, float w, float h);      // §6.2 A: the end of the god's game ("Nobody believes in you any more")
		void DrawStageWon(float ox, float oy, float w, float h);    // D48: a stage of the legacy fulfilled ([Go on], [Main menu])
		void DrawStageGoals(const DirectorStageDef& stage, float width);   // D48: its goals with their marks and progress
		// U5/U6 (ObserverView.cpp): the world chronicle sheet and its text, a person's sheet and its text, the news and the follow chip of the
		// god's screen, and where a member of any clan is in the simulation (its actor stays behind while it is simulated without its body)
		bool ChronicleShows(const HistoryEvent& e) const;
		int EventDay(double at) const;                 // the day of a world time, from 1, as GameDay counts it
		std::string ObserverChronicleText();
		void DrawChronicleSheet();
		std::string ObserverPersonText(const std::string& name);
		void DrawPersonSheet(const Tribe& t, const TribeMember& m);
		void DrawObserverNews(float ox, float w);
		void DrawFollowChip(float ox, float w);
		const Tribe* ClanOfMember(const std::string& name) const;
		bool MemberWhere(const std::string& name, glm::vec3& at) const;
		// U2: the quality of life of every clan (MeasureSocieties, SocietyMetrics.h), measured by the editor (GB stores none of it). The list, the
		// clan's sheet and `observer clans` read the same measure, refreshed when the world's clock has moved a few seconds (or `force`), so a
		// frame never shows two. Once a day (TrackQol, every frame) each clan's qol is kept for its trend.
		const std::vector<SocietyMeasure>& Societies(bool force = false);
		void TrackQol();
		struct QolTrend { bool Known = false; float Delta = 0.0f; int Days = 0; float Ago1 = -1.0f, Ago3 = -1.0f; };
		QolTrend TrendOf(int clan, float qol) const;   // the change against 3 days ago (or the oldest day kept), and the qol 1 and 3 days ago
		const SocietyMeasure* MeasureOf(int clan);
		std::string ObserverClansText();               // `observer clans`: a line per clan with what its row shows, and its SocietyLine
		void DrawClanList(float ox, float top);        // the god's screen's list of clans (ObserverView.cpp)
		void DrawClanSheet(const Clan& clan);          // the clan's sheet of the book
		void DrawQolTip(const SocietyMeasure& m);      // the inside of the tooltip: the 7 parts and the losses
		std::vector<SocietyMeasure> m_Societies;
		double m_SocietiesAt = -1.0;
		size_t m_SocietiesClans = 0;
		int m_SocietiesFrame = -1;
		std::map<int, std::map<int, float>> m_QolDays;   // clan -> day -> its qol on the first frame of that day
		int m_QolDay = 0;
		// T220 (U4, ObserverView.cpp): the god's alerts (GB/Game/WorldAlerts.h): the thresholds of the data (the "alerts" section, as GBSim reads
		// them) and the board the editor keeps, looked at once a second of game while there are clans (never read by the simulation). A world made
		// anew or loaded starts an empty board after the history it brings. AlertShown: when each alert was first drawn (real seconds: an important
		// one goes after AlertSeconds); AlertPauseOff: `observer alert pause off` (a script's way round player.json's alertPause)
		AlertRules m_AlertRules;
		AlertBoard m_Alerts;
		std::map<std::string, std::pair<double, double>> m_AlertShown;   // key -> (real seconds it appeared, its Last then: a new discovery shows it again)
		uint64_t m_AlertTick = 0;
		bool m_AlertStarted = false;
		int m_AlertNewest = 0;
		bool m_AlertPauseOff = false;
		std::set<std::string> m_HungerPaused;   // T465: hunger alerts that already paused under a day of food (again only after they rise over it)
		static constexpr double AlertSeconds = 8.0;
		void TrackAlerts();
		bool ClanUnmet(int clan) const;   // T455: in the colony, a clan the player's has not met (its alerts and news are not shown)
		std::vector<const Alert*> VisibleAlerts() const;   // the board's shown ones the player chose to see (controls.hud.alerts), the important ones only for AlertSeconds
		std::string AlertText(const Alert& a) const;        // in the player's language, with the clans' names
		std::string ObserverAlertsText() const;             // `observer alerts`
		void DrawObserverAlerts(float ox, float w);
		void DrawGodBar(float ox, float oy, float w);   // the god's bar (ObserverView.cpp)
		std::string ObserverTimeLine() const;          // `observer status`'s "time: day N, HH:MM, <season>, <weather>; speed xN[, paused]" (GameMode.cpp)
		int GameDay() const;                           // the day of the world's clock, from 1, as the game's clock counts it (GameMode.cpp)
		void ObserverKeys();                           // the god's screen's keys (pause, faster, slower, Esc): they queue `observer ...` (GameMode.cpp)

		// T271 (MODO_COLONIA §4.2, RadialMenu.cpp): the colony's selection of several people and its right-click radial
		ColonyUiState m_Colony;
		bool ColonyScreen() const;                     // the god's screen of the colony (not the editor, not the player's game): where both live
		const Tribe* ColonyTribe() const;              // the player's clan in the colony (nullptr: none)
		void PruneColonySelection();                   // the dead, the gone and the strangers leave the selection
		void ColonyClicked(const std::string& before, bool shift);   // after a left click picked m_FreeSelected: a person of the clan joins, leaves or replaces the selection
		void ColonyBoxSelect(glm::vec2 a, glm::vec2 b, bool add);    // the people of the clan inside a box of the view (pixels of the viewport)
		RadialTarget RadialTargetOf(const std::string& name, const glm::vec3& ground) const;
		std::vector<RadialOption> RadialOptions(const RadialTarget& t) const;
		CommandResult RunRadial(const std::string& id);   // a bubble of the open radial, by its id: queues its commands and closes it
		void OpenRadial(const RadialTarget& t);
		void DrawColonyWorld(float ox, float oy, float w, float h);   // the rings of the selection, the badges of the orders, the box and the radial
		void ColonyKeys();                             // Esc closes the radial before anything else (the pause menu, the editor)
		std::string ColonyBarKey(const std::string& bar) const;   // QoL: the key of a button of the colony's bar ("build" -> "B"; "" none)
		// QoL 2026-12-18 (T453, ColonyTabs.cpp): the colony's panels dragged by their head. Each remembers its top left as a share of the screen
		// (the player's settings file, top-level "panels"); PanelPlace goes where SetNextWindowPos went, PanelGrip right after its Begin
		struct PanelSpot { float X = 0.0f, Y = 0.0f; bool Set = false; float W = 0.0f, H = 0.0f; };
		std::map<std::string, PanelSpot> m_PanelSpots;
		std::string m_PanelDrag;                      // the panel being dragged ("" none) and where the mouse took it, in its window
		float m_PanelGrabX = 0.0f, m_PanelGrabY = 0.0f, m_PanelDownX = 0.0f, m_PanelDownY = 0.0f;
		bool m_PanelsLoaded = false;
		int m_PanelDragFrame = 0;                     // the last frame its panel saw the drag
		void PanelPlace(const char* id, float x, float y, float pivotX, float pivotY);
		void PanelGrip(const char* id);
		void LoadPanelSpots();
		std::string SavePanelSpots();
		CommandResult PanelsCommand(const std::vector<std::string>& a);
		// QoL (T250): the card of a technology as a tooltip: what it gives, what it opens and what it needs, short (TechTreeView.cpp)
		void TechTooltip(const Tribe& t, const TechStatus& status, const std::string& id, const std::string& hint = std::string(), bool reveal = false);
		std::string m_TechHover;                      // `colony techtip <id>|off`: the card held open as a hover would (the captures)
		void ColonyNotices();                          // the orders of the clan that were cut, as news of the god's screen
		bool ColonyMasksLeft() const;                  // a box is being drawn: the camera does not take the left button
		const IInputSource& ColonyInput() const;      // the window's input without the left button (the camera's, while ColonyMasksLeft)
		// T409: the colony's one camera (ColonyCamera.cpp): the orbit with the same controls always, never a game camera
		const IInputSource& ColonyCameraInput() const;   // the orbit's input on the colony's screen: no middle button (the tilt's), no left while ColonyMasksLeft
		void ColonyCameraBefore(float dt);             // a game camera left on is turned off, walking/dragging lets the followed go, middle drag and R/F tilt
		void ColonyCameraAfter();                      // the tilt between 20 and 85 degrees, the camera never under a slope before what it looks at
		void OrbitTakeFromGameView();                  // the game camera off, the orbit looking where it looked from where it was
		void OrbitGlideTo(const glm::vec2& where, float distance);   // [go]: the orbit's look point slides there (OrbitGlide), heading and tilt kept
		void OrbitGlide(float dt);
		std::string CameraFollowing() const;           // whom the camera follows: the orbit's Follow or the game camera's
		std::string CameraStatus() const;              // `camera status`, `colony camera`
		CommandResult ColonyCameraCommand(const std::vector<std::string>& a);
		CommandResult ColonyCommand(const std::vector<std::string>& a);
		// T308 (ColonyTabs.cpp): the colony's tabs Work and Stock over the god's bar, and the person's priorities in its sheet
		CommandResult ColonyTabCommand(const std::vector<std::string>& a);   // `colony tab|work|stock ...`
		std::string WorkStep(const std::string& person, const std::string& what, bool up) const;   // the `game priority` a click on a cell queues ("" = no change)
		void DrawColonyTabs(float ox, float oy, float w, float h);
		// the title of a panel: its name, a "?" with the help, then (at `width` from its left, when given) what `extra` draws and the close
		void ColonyTabTitle(const std::string& title, const std::string& help, float width = 0.0f, const std::function<void()>& extra = {}, float extraW = 0.0f);
		static const char* WorkIconOf(const std::string& id);   // T336: the atlas icon of a work category or job
		static int WorkLevel(int number);              // T336: 1..10 as the 4 levels the Work table shows (1..4; 0 = "-")
		bool IconAt(ImDrawList* dl, const std::string& id, float x, float y, float size, unsigned tint = 0xFFFFFFFF);   // T336: an icon of the atlas on a draw list; false without it
		std::string PostName(const Tribe& t, const TribeMember& m, const std::string& post) const;   // T424: a post in the player's words ("leñadora")
		// T431: the bar of a person's post in the player's words ("Cestería 30%", "cuidado 40%, cosecha +10%"; the reason in grey when it waits:
		// `waiting`), its fill 0..1 (-1: none), "" with no post (GB/Game/PostDuty.h)
		std::string PostBarText(const Tribe& t, const TribeMember& m, float& fraction, bool& waiting) const;
		std::string RoleName(const Tribe& t, const TribeMember& m) const;   // T336: the trade in the player's words, agreeing with the person ("recolectora")
		std::string WorkShort(const std::string& id) const;                 // T336: the short label of a category or a job under its icon ("Alim.")
		// T336 (ColonyView.cpp, L7-L9): the colony's own screen: what is urgent (top left), the selection's sheet (right), the clan's big sheet
		static bool IsColonySheet(const std::string& tab);   // clan, chronicle, board, sites, homes, research, relations
		void DrawColonyScreen(float ox, float oy, float w, float h, const Clan& clan);
		void DrawColonyUrgent(float ox, float top, const Clan& clan);
		void DrawColonyPerson(const Tribe& t, const TribeMember& m, float width);
		void DrawColonySheet(const Tribe& t, float width, float height);
		void DrawColonyClanTab(const Clan& clan, float width);
		void DrawSitesSheet(const Tribe& t);
		// T342 (L10): the colony's own Chronicle, Homes and Clans sheets (the god's book keeps the shared ones) and the sheet of a node, a building
		// or a site on the right, as the person's (p1)
		void DrawColonyChronicle(const Clan& own, float width);
		void DrawColonyHomes(const Tribe& t, float width);
		void DrawColonyClans(const Tribe& t, float width);
		void DrawColonyThing(const std::string& name, float width);
		// D111: what the player may do with a standing building (its sheet's actions and the radial's), each "" or why not, in English (Lang at
		// the draw): Upgrade (`game upgrade`), Move (`director hand move`), Pull down (`colony demolish`, then `game demolish`)
		struct BuildingActions
		{
			bool Own = false;                          // a standing building of the player's clan
			const BuildingDef* Better = nullptr;      // the better building it can be rebuilt as (nullptr: none in the data)
			std::string UpgradeWhy, MoveWhy, DemolishWhy;
		};
		BuildingActions BuildingActionsOf(const std::string& name) const;
		// T413 (ColonyCodex.cpp): the encyclopedia: every thing of the game made from the data, what it is for and how it is got; [Encyclopedia] and F1
		CodexState m_Codex;
		void CodexBuild();                                                    // the index, once (from the pack's files and assets/ui/codex.json)
		const std::set<std::string>& CodexKnown(const Tribe& t, bool force = false);   // the keys the player's clan knows (made again every half second)
		// the keys whose name (either language) or id holds `text`, by section; with `known`, only those (the player's search never names the unknown)
		std::vector<std::string> CodexFind(const std::string& text, const std::set<std::string>* known = nullptr) const;
		std::string CodexResolve(const std::string& id) const;               // "berry" -> "item:berry" (a key as it is; "" = no such entry)
		std::string CodexName(const std::string& key, const Lang& lang) const;   // an entry's name in a language
		// T417: the page of an entry with its type's template; `t` gives the head (the store, the nearest source, what the aim lacks)
		CodexPage CodexPageOf(const std::string& key, const Lang& lang, const std::set<std::string>* known, const Tribe* t = nullptr) const;
		std::vector<std::string> CodexList(const Tribe& t, const std::set<std::string>& known) const;   // T417: the list as shown: search, filter or section, by relevance
		void CodexRelevance(const Tribe& t);                                 // T417: what matters now (m_Codex.Weight, Aims), from the tutorial, the works, the goals, the queue
		float CodexWeight(const std::string& key) const;                     // an entry's weight now (its own and the best of its uses)
		bool CodexGetNow(const Tribe& t, const std::string& key) const;      // the clan can get it now: a source it knows and can work, or a recipe it can make
		int CodexLacks(const std::string& key, std::string* aim = nullptr) const;   // units the most pressing aim lacks of it (0 = none)
		// T417: the icons of the concepts (assets/ui/icon_concepts.json): one table for every screen; drawn with their family's frame and a word
		const IconConcept& Concept(const std::string& id);
		float DrawConcept(ImDrawList* dl, const std::string& id, float x, float y, float size, const std::string& word = std::string(), unsigned tint = 0xFFFFFFFF);
		CommandResult CodexCommand(const std::vector<std::string>& a);       // `colony codex ...`
		void DrawCodexPanel(float left, float right, float top, float bottom);
		// a name drawn just before (the last ImGui item) opens its entry when clicked: the hand cursor, an ochre underline, a tooltip; returns
		// whether it was clicked. Every call is a link of `colony codex links` (`where` says in which sheet)
		bool CodexLinkItem(const std::string& key, const char* where, bool tip = true);
		void CodexBrief(const std::string& key, const Tribe* t);   // T451: an entry's short card, inside an open tooltip
		void CodexFrame();                                                    // a new frame's list of links (the colony's screen calls it every frame)
		// T421: running text with links. The words of a text (already in the player's language) that name an entry the clan knows are drawn in
		// ochre and open it when clicked (the hand cursor and an underline on hover); the rest as it was, with the same wrapping. The names are
		// found in the text (CodexSpans: the longest first, whole words, an entry once a text); the unknown are neither named nor linked.
		// `where` is the sheet (`colony codex links <where>`). Both return whether the mouse is on a link (the caller skips its own click then)
		bool CodexText(const std::string& text, const char* where, unsigned ink, bool wrapped = false);   // as ImGui::TextUnformatted (honours PushTextWrapPos); wrapped: as TextWrapped
		bool CodexTextAt(ImDrawList* dl, float x, float y, const std::string& text, float wrap, unsigned ink, const char* where);   // as ImDrawList::AddText(font, size, pos, ink, text, end, wrap)
		const std::vector<CodexSpan>& CodexSpans(const std::string& text);    // the names of entries in a text, known or not, by their place
		void CodexNames();                                                    // the table of names, made again when the language changes
		// T333 (UI): the Transplant tool: the radial's bubble or the node's button starts it (`colony transplant <node>`), a click on the ground ends it
		CommandResult TransplantCommand(const std::vector<std::string>& a);   // `colony transplant <node> | to <x> <z> | off`
		void DrawTransplantWorld(float ox, float oy, float w, float h);       // the hint and the ring where it would go; the click that places it
		std::string MemberTaskIcon(const TribeMember& m) const;   // the atlas icon of what a person is doing (SelectionView.cpp)
		struct Trouble { std::string Need, Icon; float Level = 0.0f; };   // T408: a need in danger ("Hunger"; "Mood", "fear"), its state icon and level 0..100
		std::vector<Trouble> MemberTroubles(const Tribe& t, const TribeMember& m) const;   // the worst first; empty: nothing wrong (SelectionView.cpp)
		// T408 (ColonyStrip.cpp): the strip of people on the right of the colony's screen, and the ring of the clan's work reach on the ground
		struct StripCard { std::string Name, Doing, Job, Detail, Order, Post, PostName, PostBar, PostLine; float PostFill = -1.0f; bool PostWaits = false; std::vector<Trouble> Troubles; bool Selected = false; std::string Origin, OriginWords; };   // Origin: TaskOrigin::Id (T465); Order: "use <node>" (T423); Post: its id (T424); PostBar/Fill/Waits: its bar, PostLine: the English of `game posts progress` (T431)
		std::vector<StripCard> StripCards(const Tribe& t) const;   // one per living member of the player's clan, as the strip draws them
		void DrawColonyStrip(float ox, float oy, float w, float h, float top, const Tribe& t);   // sets m_Colony.StripBox (empty when off)
		CommandResult StripCommand(const std::vector<std::string>& a);          // `colony strip [on|off|status] | click <person> | double <person>`
		// T427 (ColonyNumbers.cpp): the numbers of the tools and the genes, the same for the card, the bag, the encyclopedia and the requests
		NumbersData NumbersOf(const Tribe* t) const;                          // the data they read: the clan's when there is one
		std::vector<const Inventory*> TradeBags(const Tribe& t, const std::string& family) const;   // the bags of who would use a tool of `family`
		CommandResult NumbersCommand(const std::vector<std::string>& a);       // `colony genes <person>` | `colony toolinfo <item> [for <person>|clan]` | `colony card unfold|fold <part>`
		struct ReachGain { bool Settles = false, Counts = false; float Metres = 0.0f; std::string Why; };
		ReachGain HouseReachGain(const Tribe& t, const std::string& name, const BuildingDef& def) const;   // what a house adds (or would add) to the reach
		float ReachWith(const Tribe& t, const BuildingDef& def) const;          // the reach once one more such building stands with a family (the ghost)
		void DrawReachRing(ImDrawList* dl, float ox, float oy, float w, float h, const glm::vec2& centre, float radius, unsigned int colour, const std::string& label, bool dashed, bool upper);
		void DrawReachOfSelected(float ox, float oy, float w, float h);         // the ring while a house of the clan is the selection
		CommandResult ReachUiCommand(const std::vector<std::string>& a);        // `colony reach [<building>]`
		void DrawWorkTab(const Tribe& t, float width, float maxH);
		void DrawStockTab(const Tribe& t, float width, float maxH);
		// T448 (ColonyInventory.cpp): the clan's inventory, the second view of the Stock tab; the camp's pile and the stockpiles picked by a click
		ColonyInventoryState m_Inventory;
		CommandResult InventoryCommand(const std::vector<std::string>& a);   // `colony inventory ...`
		void DrawColonyInventory(const Tribe& t, float width, float maxH);
		void DrawInventoryToggle();                    // [What it has | Goals] in the Stock tab's title
		float InventoryToggleWidth() const;
		bool PickColonyStore(const struct Ray& ray, std::string& place, float* hitAt = nullptr);   // the camp's pile or a stockpile of the player's clan under a click
		void DrawInventoryWorld(float ox, float oy, float w, float h);   // the ring round the place the inventory is filtered to
		void DrawResearchTab(const Tribe& t, float width, float maxH);   // T324: the research queue
		// T281 (ColonyZones.cpp): the tool Field: a farm zone painted point by point on the ground, its crop and plan, and the zones of the clan
		bool ZoneTakesClicks() const;                  // the tab Field is open: a left click on the ground is the tool's (no selection, no box)
		bool ZonePainting() const;                     // ... and a perimeter is being drawn: the right click takes its last point away (no radial)
		void ZoneEvaluate(const Tribe& t, const std::vector<glm::vec2>& outline);   // the cache of m_Colony.Zone: area, plots, crossing, why not
		void DrawZoneWorld(float ox, float oy, float w, float h);   // the perimeter on the ground, its handles, its label and the zones' outlines
		void DrawFieldTab(const Tribe& t, float width);   // over the bar: what to do now, the crop and the plan, a zone's card
		void ZoneKeys();                               // Enter closes the perimeter, Backspace takes a point away, Esc cancels
		CommandResult ZoneCommand(const std::vector<std::string>& a);   // `colony zone ...`
		// the tool Works (ColonyWorks.cpp): the works on the ground the clan's people do (GB/Game/Earthworks.h), drawn as the tool Field
		void WorksEvaluate(const Tribe& t, const std::vector<glm::vec2>& outline);
		void DrawWorksWorld(float ox, float oy, float w, float h);
		void DrawWorksTab(const Tribe& t, float width);
		void WorksKeys();
		std::string WorksStatus();
		CommandResult WorksCommand(const std::vector<std::string>& a);   // `colony works ...`
		// nomad to settled (ColonySettle.cpp): a place looked at as the clan's home, its circle on the ground and the tab with what it has and lacks
		void DrawSettleWorld(float ox, float oy, float w, float h);
		void DrawSettleTab(const Tribe& t, float width);
		CommandResult SettleCommand(const std::vector<std::string>& a);   // `colony settle ...`
		// the colony's guide (ColonyGuide.cpp): the map at the bottom left, the markers of the resources the clan knows, the places worth
		// settling and the tutorial's card
		ColonyGuideState m_Guide;
		int GuideLayerOf(const std::string& kind, const Tribe& t) const;   // the layer of a node of the memory (-1: none)
		void GuideGround();                            // the ground's colours of the map, once per world
		void GuideSites(const Tribe& t, bool now);     // the places worth settling (every few seconds, or now)
		void DrawColonyMap(float ox, float oy, float w, float h, const Tribe& t);
		void DrawGuideWorld(float ox, float oy, float w, float h, const Tribe& t);
		void LoadTutorial();
		bool GuideStepDone(const std::string& done, const Tribe& t) const;
		GuideProgress GuideStepProgress(const std::string& done, const Tribe& t) const;   // T407: the mission's numbers (ColonyGuide.cpp)
		void DrawColonyTutorial(float ox, float oy, float w, float h, const Tribe& t);
		void GuideLatch(const Tribe& t) const;          // T465: what the missions remember (an order seen, the technologies at the start)
		bool GoalSuggested(const Tribe& t, const std::string& what, int n) const;   // T465 -> T464: a stock goal the game seeded, unchanged by the player
		std::vector<std::string> GuideGoCommands(const ColonyGuideState::TutorialStep& step, const Tribe& t) const;   // T465: the card's button, its placeholders filled
		std::string GuideStatus() const;
		CommandResult GuideCommand(const std::vector<std::string>& a);   // `colony map ...`, `colony tutorial ...`
		std::string ZoneStatus();                      // `colony zone status`
		std::string ZoneLabel(const std::string& zone) const;            // "zone 3" -> "Field 3" (in the player's language)
		std::string CropLabel(const Tribe& t, const std::string& crop) const;
		std::string FieldStallText(const FieldStall& stall) const;       // T369: why a zone is stopped, in the player's language
		bool IconLabelButton(const std::string& id, const std::string& icon, const std::string& label, bool lit, bool dim = false);   // an atlas icon and its word, lit ochre when chosen
		void DrawPersonWork(const Tribe& t, const TribeMember& m);
		std::string PersonWhy(const Tribe& t, const TribeMember& m) const;
		// T465 (AUTONOMIA_Y_PROGRESION 7, change 2): where a person's task comes from, for its card, the strip and `colony strip status`.
		// Id (English, the tests read it): order, post, goal, work, own, idle, or "" (its needs: nothing to tell)
		struct TaskOrigin { std::string Id, Words; };
		TaskOrigin TaskOriginOf(const Tribe& t, const TribeMember& m) const;
		std::string WorkLabel(const std::string& id) const;
		std::string GoalLabel(const Tribe& t, const std::string& what) const;
		std::pair<std::string, unsigned> StockStatusText(const std::string& status) const;   // (the text and its ImU32 colour)

		// G1/G2 (GameShell.cpp): GB.exe (`--shell`): the start menu, the god's game with its pause menu, the player mode for tests and the sessions
		ShellState m_Shell;
		std::unique_ptr<ShellPreview> m_ShellPreview;   // D55: the map of the new game's page (made in StartShell)
		// D55: the world a start builds, as ShellNew builds it (a preset's terrain graph at 3 km and 1025 samples, else the biome's generated world);
		// `graph` says which. False, with the reason, when the preset's graph does not read.
		bool ShellWorldDesc(const std::string& biome, int seed, const std::string& preset, WorldDesc& out, bool& graph, std::string& error) const;
		void DrawShellSeed();                          // D55: a new random seed in the form (remembered as drawn)
		void UpdateShellPreview();                     // D55: the preview given the form's start, and the seed its search chose taken
		void StartShell();                             // from the constructor: the menu, the full screen, the presets
		void RegisterShellCommands();
		CommandResult ShellCommand(const std::vector<std::string>& a);
		CommandResult ShellNew(const std::string& biome, int seed, int clans, int members, bool bare, int speed, const std::string& preset, int party = 0);
		void LoadUserPresets();                        // G5: <saves>/presets.json after the shipped ones (assets/data/presets.json)
		CommandResult ShellPresetSave(const std::string& id, const std::string& label);   // G5: the custom form as a preset of the player's
		void ChooseShellPreset(int index);             // G5: the new game's form takes a preset (-1: custom, the form as it is)
		CommandResult ShellPlayer(const std::vector<std::string>& a);
		CommandResult ShellSave(const std::string& path, const std::string& label);   // the game and its god's file (<path minus .gbsave>.god.json)
		CommandResult ShellLoad(const std::string& path);
		CommandResult ShellToMenu();
		bool ResetForNewGame(std::string& error);      // an empty game applied like a load: no clans, actors, history, buildings
		void BeginSession(const std::string& mode, const std::string& loadedFrom);
		void EndSession(const std::string& why);
		void WriteSessionJson(const std::string& state);
		CommandResult ShellNote(const std::string& text);
		CommandResult ShellShot();
		std::string ShellStatus();
		struct ShellCounts { int Day = 0, Clans = 0, Alive = 0; };
		ShellCounts Counts() const;
		void SetFullscreen(bool on);
		bool ShellHoldsTime() const;                   // a menu of the shell is open: the world waits
		void ShellTick();                              // each frame of a game: the session's autosave and its log's flush
		void ShellKeys();
		void ShellToast(const std::string& english);
		void ShellToastShown(const std::string& shown);   // T201: a toast already in the player's words (a sentence built from names)
		void DrawShell();
		void DrawShellMenu();
		void DrawShellNewPage();
		void DrawShellBiomes();                        // T463: the biomes' row of the new game's page (a picture and a name each; `shell biome <id>`)
		std::map<std::string, std::unique_ptr<Texture2D>> m_BiomeThumbs;   // T463: the biomes' pictures (assets/ui/biomes), loaded on first use; null: no file
		void DrawShellLoadPage(bool inGame);
		void DrawShellSettingsPage();
		void DrawShellPause();
		void DrawShellNote();
		void DrawShellOverlay();

		Tribe& ActiveTribe();
		// V0: the clan the player's character belongs to (any clan, not only the first); the first tribe when nobody plays
		Tribe& PlayTribe();
		const Tribe& PlayTribe() const;
		CommandResult ClanCommand(const std::vector<std::string>& a);
		CommandResult VillageCommand(const std::vector<std::string>& a);   // clans founded with their villages standing (EditorClans.cpp)
		std::string RaiseVillage(Tribe& t, const std::string& label);
		std::string VillageReport() const;   // `village report`: how each clan is developing (EditorClans.cpp)
		void StepVillageReport();            // `village report every <s>`: the report in the log every so many seconds of game
		double m_VillageReportEvery = 0.0, m_VillageReportNext = 0.0;
		std::vector<EntityId> m_FoliageParts;   // ApplySeasonLook: the crowns and bushes it recolours (kept while the systems and entities stay the same)
		uint64_t m_FoliageRevision = 0;
		size_t m_FoliageEntities = 0;
		// `stats sim`: the milliseconds of each part of the fixed tick (EditorSaveHost::Step), as means over the last 300 ticks
		static constexpr int kSimParts = 8;
		double m_SimPartMs[kSimParts] = {}, m_SimPartMean[kSimParts] = {};
		int m_SimPartTicks = 0;
		std::string SimStatsLine() const;
		std::vector<glm::vec2> PickVillageSites(int count, std::vector<glm::vec2> sites = {}) const;   // after the given ones
		void PrepareClanTribe(Tribe& tribe);                     // binds a kept clan's tribe to the scene, the content, the regions and a spawner
		void SyncTakenUndergrowth();                             // hides the undergrowth that is a resource node now (after a load: EditorClans.cpp)
		std::pair<uint64_t, size_t> m_UndergrowthSync{ 0, 0 };
		SceneryHost SceneScenery();                              // T343: the scene's trees and rocks "Tree N"/"Rock N" for the clans (walls as PlayerMode::MakeHost's)
		// The works on the ground (GB/Game/Earthworks.h, Gameplay/EditorEarthworks.cpp): the clans change the terrain through this host. Every sample
		// of the heightmap it changes keeps its height of before the first change (m_TerrainEdits), so a save writes the changed ones and a load puts
		// the world's ground back before it lays the saved ones.
		GroundHost SceneGround();
		struct TerrainEditLog { uint64_t Build = 0; std::map<uint32_t, float> Original; };
		TerrainEditLog m_TerrainEdits;
		std::string TerrainEditsJson();                          // "" when nothing changed: {"resolution": n, "samples": [[index, height], ...]}
		void RestoreTerrainEdits(const std::string& json);       // the world's ground back, then the samples of the save ("": only back)
		void ClearKeptClans();                                   // the clans `clan new` made go (their actors stay)
		void RestoreClans(const std::string& json);              // after a load: the kept clans with their members' actors, then the diplomacy
		void DrawClansSection();
		std::unique_ptr<ITribeBody> MakeTribeBody(const std::string& actor);   // a real actor as a member of a tribe (ActorBody)
		bool IsClanZeroBody(const ITribeBody* body) const;       // a body of a member of the first tribe
		std::string m_AbilityActor = "Gardener";                 // whose abilities the Abilities panel shows
		ActorWorld m_Actors;                                     // every character of the world: the player's and the NPCs' (`actor` command)
		ItemLibrary m_Items;                                      // era-1 items and recipes, filled on first use of `actor bag`
		RecipeBook m_Recipes;
		std::map<std::string, ResourceNodeDef> m_NodeDefs;
		TechTree m_Techs = DefaultTechs();                        // the technologies (H11, "techs" of the packs): what the tribe knows, finds and teaches (`knowledge`)
		ContentPacks m_Packs;                                    // the eras as data packs (`pack load`): sections over m_Items, m_Recipes, m_NodeDefs and m_Tribe.Config.Roles
		PlayerMode m_Player;                                     // `player` command / View > Play: walk the world in third person
		GameView m_GameView;                                     // `camera game ...`: follow, overview and cinematic cameras (H19)
		size_t m_StaticObjects = 0;
		std::unique_ptr<AudioEngine> m_Audio;
		std::unique_ptr<FootstepSounds> m_Steps;
		std::vector<float> m_AudioRecord;
		std::string m_AudioRecordPath;
		bool m_Recording = false;
		size_t m_WeatherLights = 0;
		SceneEditor m_SceneEditor;
		std::unique_ptr<EntityRenderer> m_EntityRenderer;
		ActorRenderer m_ActorRenderer;        // draws m_Actors (GB/Visual/ActorRender.h): the actors hold only data
		// viewport interaction: click to pick, drag a gizmo axis to move
		int m_GizmoAxis = -1;                 // -1 none, 0..2 = x, y, z while dragging
		float m_GizmoStart = 0.0f;
		glm::vec3 m_GizmoOrigin{ 0.0f };
		glm::vec2 m_PressPos{ 0.0f };
		bool m_PressedInViewport = false;
		std::vector<std::string> m_UiCommands;   // commands issued while drawing, run once the frame is built
		char m_NameBuffer[128] = {};
		EntityId m_NameFor = NullEntity;
		glm::vec3 m_ModelPosition{ 0.0f };
		float m_ModelYaw = 0.0f, m_ModelScale = 1.0f, m_ModelSpeed = 1.0f;

		// time of day
		struct TimeOfDay { bool Enabled = false; float Hours = 12.0f, Azimuth = 200.0f, Clouds = 0.3f, Haze = 0.0f; } m_Tod;
		bool m_TodByGame = false;   // the game turned the time of day on (its sky follows the clan's clock) and turns it off again when it ends
		Environment m_TodBaseEnv;
		DirectionalLight m_TodBaseSun;
		int m_WeatherPreset = 0;

		// saved games
		std::unique_ptr<EditorSaveHost> m_SaveHost;
		Save::AutoSaver m_AutoSaver;
		Save::ReplayRecorder m_Recorder;
		uint64_t m_SimTick = 0;                                  // fixed 1/60 s ticks of gameplay since the world began
		double m_SimAccum = 0.0;
		// The wall time the simulation may take in one frame (all its ticks, `timescale` included): past it the frame stops catching up and the
		// world runs slower than the clock, instead of the window freezing (a big world's ticks cost milliseconds each). 0 = no limit.
		float m_SimBudgetMs = 14.0f;
		bool m_SimBudgetSet = false;
		bool m_DrawActors = true;
		bool m_ShowRenderStats = true;   // `set ui.stats 0`: no draw-call / GPU / CPU lines over the viewport
		float m_CpuSimMs = 0.0f, m_CpuBuildMs = 0.0f, m_CpuRenderMs = 0.0f;
		// building the scene by part (smoothed like the rest): the models' animation, the tribe's looks (Update), the trails, the entities' data
		// looks, the walk of meshes, lights and props, the tribe's fields and piles, the actors, the grass following the camera
		enum BuildPart { kBuildAnim, kBuildVisuals, kBuildTrails, kBuildLooks, kBuildWalk, kBuildTribe, kBuildActors, kBuildWorld, kBuildParts };
		float m_CpuBuildPartMs[kBuildParts] = {};
		float m_CpuUpdateMs = 0.0f, m_CpuUiMs = 0.0f;   // all of OnUpdate (the simulation included), and the interface (DrawUI)   // this frame's CPU time of the simulation, of building the scene and of the renderer (smoothed)
		std::string RenderStatsLine() const;
		static constexpr size_t kHierarchyListed = 64;   // more children than this: the Hierarchy lists them clipped, one line each
		void DrawHierarchyList(const std::vector<EntityId>& ids);
		std::vector<EntityId> m_HierarchyRoots;
		size_t m_HierarchyCount = static_cast<size_t>(-1);
		double m_HierarchyAt = -1e9;
		std::vector<std::filesystem::path> m_AssetFiles;   // the Assets panel's listing (read again every two seconds)
		double m_AssetScanAt = -1e9;   // the draw calls, triangles and the GPU and CPU times of the last frame, in two lines   // `set render.actors 0`: the characters are not drawn (to measure what they cost)
		// > 0 while a command spawns a crew (tribe build, clan new, village, play): `actor spawn` then only makes the actor, without storing and
		// reloading every ability system of the scene or taking an undo snapshot for each one (seconds each in a big world).
		int m_SpawnBatch = 0;
		struct SpawnBatch { EditorApp& App; explicit SpawnBatch(EditorApp& app) : App(app) { ++App.m_SpawnBatch; } ~SpawnBatch() { if (--App.m_SpawnBatch == 0) App.m_SceneEditor.Commit(); } };
		std::chrono::steady_clock::time_point m_FrameStart;
		std::string m_SaveDir = "saves";                         // GB_SAVE_DIR overrides it

		// automation
		PropertyRegistry m_Props;
		CommandRunner m_Commands;
		std::deque<std::string> m_Script;
		int m_ScriptWait = 0;
		std::string m_PendingUiShot;

		// ui
		std::unique_ptr<ImGuiLayer> m_Ui;
		std::shared_ptr<LogBuffer> m_Log;
		int m_LogSink = 0;   // GB::Log::AddSink id that feeds m_Log
		struct Panels { bool Viewport = true, Hierarchy = true, Inspector = true, Properties = true, World = true, Stats = true, Console = true, Assets = true, Model = true, Animation = true, Abilities = true, Tribe = true, WorldState = true, Timeline = false, AnimBindings = false, Graph = false, Tests = true, QA = true, Demo = false; } m_Panels;
		bool m_ViewportHovered = false;
		uint32_t m_ViewportW = 960, m_ViewportH = 540;
		float m_RenderScale = 1.0f;          // the 3D view is rendered at this fraction of the viewport (`quality minimum`)
		bool m_MinimumQuality = false;       // the renderer was made without MSAA and with a small shadow map
		uint32_t m_TextureSize = 0;          // the size of the procedural textures chosen (0: the preset's)
		std::string m_LaunchQuality;         // `--quality=` as the editor was launched ("" = not given): `play` keeps it instead of the saved one (T60)
		std::string m_SettingsPath;          // T88: the player's settings file over player.json (UserSettings.h): <save dir>/settings.json or --settings=
		std::string m_SavedQuality;          // ... the preset it keeps ("" = none: player.json's, m_DefaultQuality, decides)
		std::string m_DefaultQuality;        // player.json's controls.game.quality, as the packs loaded it
		std::string m_QualityLevel;          // the level SetQuality applied last ("" = none yet): `game quality` and the pause menu show its preset
		bool m_LayoutBuilt = false;
		// T62: the interface's CPU time by part (smoothed 0.9/0.1 like the rest), printed by `uiprof`: ImGui's new frame, each panel of DrawUI,
		// ImGui::Render (the draw lists) and the OpenGL draw of the lists. With `uiprof finish on` the GPU's queue is drained (glFinish) before
		// the interface starts and that wait is timed apart, so the draw time left is the driver's own work, not a wait for the 3D frame.
		enum UiPart { kUiNewFrame, kUiGame, kUiMenu, kUiDock, kUiViewport, kUiHierarchy, kUiInspector, kUiProperties, kUiWorld, kUiStats, kUiModel, kUiAnimation,
			kUiAbilities, kUiTribe, kUiWorldState, kUiTimeline, kUiAnimBindings, kUiGraph, kUiTests, kUiQa, kUiPriorityGraph, kUiTerrainGraph, kUiConsole, kUiAssets,
			kUiCommands, kUiImGuiRender, kUiGlDraw, kUiFinish, kUiParts };
		float m_UiPartMs[kUiParts] = {};
		bool m_UiFinish = false;
		std::string UiProfileLine() const;
		// the Assets panel's rows, worked out when the folder is read (not every frame): the path relative to assets/, its extension and label
		struct AssetRow { std::filesystem::path File; std::string Rel, Ext, Label; };
		std::vector<AssetRow> m_AssetRows;
		std::string m_PropFilter;
		char m_ConsoleInput[256] = {};
		std::vector<std::string> m_History;
		int m_HistoryPos = -1;
		bool m_ScrollConsole = true, m_ShowInfo = true, m_ShowWarn = true, m_ShowErr = true;
		size_t m_ConsoleVersion = 0;
		std::vector<float> m_FrameTimes;
		float m_FrameMsSmooth = 16.0f;
		float m_NavSyncTimer = 0.0f;                             // real seconds to the next look at whether trees went or appeared
		float m_FrameDt = 1.0f / 60.0f;
		int m_WorldTypeIndex = 0;
		std::string m_AssetRoot;
		Lang m_Lang;                                     // the words of the game's interface (Lang.h, assets/ui/lang): only what is drawn
		std::string m_TimelineMontage, m_TimelineFile = "montages.json";
		int m_TimelineNotify = -1;
		bool m_TimelineDrag = false;
		std::string m_GraphState, m_GraphDragging, m_GraphFile = "animgraph.json";
		int m_GraphTransition = -1;
		float m_GraphPanX = 10.0f, m_GraphPanY = 10.0f;
		int m_GraphFocus = 0;
		AnimBindingsUi m_AnimBindingsUi;
		int m_TimelineFocus = 0;   // frames left to ask for focus (a docked tab needs a couple)
		std::vector<std::string> m_TimelineLog;   // the latest notifies and endings
		std::string m_AnimTabRequest;   // the Animation panel selects this tab on the next frame
	};
}
