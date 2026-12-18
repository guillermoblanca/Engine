# Dear ImGui with the GLFW + OpenGL3 backends.
add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC glfw)

# The editor as a library (so tests can drive it headless) and as an executable.
add_library(GBEditor STATIC
    src/Properties.cpp
    src/Commands.cpp
    src/LogBuffer.cpp
    src/ImGuiLayer.cpp
    src/PlayerMode.cpp
    src/GameView.cpp
    src/GameMode.cpp
    src/GamePanels.cpp
    src/GameSheets.cpp
    src/SelectionView.cpp
    src/RadialMenu.cpp
    src/ColonyTabs.cpp
    src/ColonyZones.cpp
    src/ColonyWorks.cpp
    src/ColonySettle.cpp
    src/ColonyGuide.cpp
    src/ColonyCamera.cpp
    src/PlanWorldView.cpp
    src/PlanWorldCommand.cpp
    src/NomadsCommand.cpp
    src/ColonyView.cpp
    src/ColonyYard.cpp
    src/ColonyWorkshop.cpp
    src/ColonyHomes.cpp
    src/ColonyStrip.cpp
    src/ColonyCodex.cpp
    src/ColonyNumbers.cpp
    src/ColonyInventory.cpp
    src/MapOverlay.cpp
    src/ObserverView.cpp
    src/TechTreeView.cpp
    src/ResearchProgress.cpp
    src/Lang.cpp
    src/UserSettings.cpp
    src/TrailsView.cpp
    src/SceneEditor.cpp
    src/WorldInstance.cpp
    src/TestScenarios.cpp
    src/Gameplay/EditorGameplay.cpp
    src/Gameplay/EditorGameplayParsing.cpp
    src/Gameplay/EditorExplore.cpp
    src/Gameplay/EditorClans.cpp
    src/Gameplay/EditorFounding.cpp
    src/Gameplay/EditorColonyWork.cpp
    src/Gameplay/EditorModules.cpp
    src/Gameplay/EditorFarmZones.cpp
    src/Gameplay/EditorEarthworks.cpp
    src/EditorVisuals.cpp
    src/Gameplay/EditorEconomy.cpp
    src/Gameplay/EditorConflict.cpp
    src/Gameplay/EditorSocial.cpp
    src/Gameplay/EditorSave.cpp
    src/Gameplay/EditorQA.cpp
    src/Animation/EditorAnimCommands.cpp
    src/Animation/EditorAnimPanels.cpp
    src/Animation/EditorAnimBindings.cpp
    src/Animation/EditorAnimActionList.cpp
    src/Animation/EditorAnimBindingLifecycle.cpp
    src/Animation/EditorAnimClipSettings.cpp
    src/Animation/EditorAnimContext.cpp
    src/Animation/EditorAnimPreview.cpp
    src/Animation/EditorAnimTransitions.cpp
    src/Animation/EditorAnimInteraction.cpp
    src/EditorPriorityGraph.cpp
    src/TerrainGraphUi.cpp
    src/GameShell.cpp
    src/ShellPreview.cpp
    src/EditorApp.cpp)
# G2: the session.json of a game of GB.exe names the build it was played with (the commit at configure time; "-dirty" with local changes)
find_package(Git QUIET)
set(GB_GIT_HASH "unknown")
if(GIT_FOUND)
    execute_process(COMMAND ${GIT_EXECUTABLE} describe --always --dirty WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
                    OUTPUT_VARIABLE GB_GIT_HASH OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE GB_GIT_RESULT)
    if(NOT GB_GIT_RESULT EQUAL 0 OR GB_GIT_HASH STREQUAL "")
        set(GB_GIT_HASH "unknown")
    endif()
endif()
set_source_files_properties(src/GameShell.cpp PROPERTIES COMPILE_DEFINITIONS "GB_GIT_HASH=\"${GB_GIT_HASH}\"")
target_include_directories(GBEditor PUBLIC src)
target_link_libraries(GBEditor PUBLIC GB::GB imgui)
target_include_directories(GBEditor SYSTEM PRIVATE ${json_SOURCE_DIR}/include)   # (H14: EditorConflict.cpp reads the "combat" section of a save)
target_compile_definitions(GBEditor PUBLIC GB_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets")
# The Tests panel can open the original Sandbox scene in its own window.
if(TARGET Sandbox)
    target_compile_definitions(GBEditor PRIVATE GB_SANDBOX_EXE="$<TARGET_FILE:Sandbox>")
endif()
gb_parallel_compile(GBEditor)
# Precompiled headers (T50, PRIVATE): the standard library, glm and Dear ImGui, the same lists as the engine (Engine/CMakeLists.txt).
target_precompile_headers(GBEditor PRIVATE ${GB_PCH_STD} ${GB_PCH_GLM} <imgui.h>)
if(MSVC)
    target_compile_options(GBEditor PRIVATE /W4 /permissive-)
    if(GB_WARNINGS_AS_ERRORS)
        target_compile_options(GBEditor PRIVATE /WX)
    endif()
else()
    target_compile_options(GBEditor PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
    if(GB_WARNINGS_AS_ERRORS)
        target_compile_options(GBEditor PRIVATE -Werror)
    endif()
endif()

add_executable(Editor src/main.cpp)
target_link_libraries(Editor PRIVATE GBEditor)
gb_parallel_compile(Editor)
if(MSVC)
    target_link_options(Editor PRIVATE /MAP)   # Editor.map: what the crash trace in the log (main.cpp) points at
endif()

# G1: the game, GB.exe: the same library started as the game (GameMain.cpp, GameShell.cpp). The target is GBGame because GB is the engine's
# library; the file is GB.exe. A window program (no console behind it on a double click); run from a terminal or by ctest it still prints.
add_executable(GBGame src/GameMain.cpp)
set_target_properties(GBGame PROPERTIES OUTPUT_NAME GB)
target_link_libraries(GBGame PRIVATE GBEditor)
gb_parallel_compile(GBGame)
if(MSVC)
    target_compile_options(GBGame PRIVATE /W4 /permissive-)
    if(GB_WARNINGS_AS_ERRORS)
        target_compile_options(GBGame PRIVATE /WX)
    endif()
    target_link_options(GBGame PRIVATE /MAP /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)   # GB.map for the crash trace
else()
    target_compile_options(GBGame PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
    if(GB_WARNINGS_AS_ERRORS)
        target_compile_options(GBGame PRIVATE -Werror)
    endif()
endif()

# Logic tests (no window, no GL).
add_executable(GBEditorTests tests/editor_test.cpp)
target_link_libraries(GBEditorTests PRIVATE GBEditor)
gb_parallel_compile(GBEditorTests)
add_test(NAME editor COMMAND GBEditorTests)
set_tests_properties(editor PROPERTIES LABELS rapido)   # (a logic test, not one of the editor runs labelled "editor": tests/CMakeLists.txt)

# Scripted runs of the real editor (hidden window; they need OpenGL like the GL tests). A line that fails makes the exit code 1 (--strict=1), and the pass
# patterns check that the replay says it is identical (a replay that differs is an order that returns false, so the script line fails).
function(gb_editor_script_test name script pass)
    # (T88: each run reads and writes a settings file of its own, never the player's saves/settings.json nor another test's)
    add_test(NAME ${name} COMMAND Editor --hidden --quality=low --strict=1 --settings=${CMAKE_CURRENT_BINARY_DIR}/test_settings/${name}.json ${ARGN} --script=${CMAKE_CURRENT_SOURCE_DIR}/tests/${script}
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(${name} PROPERTIES LABELS "editor;gl;lento" PASS_REGULAR_EXPRESSION "${pass}" FAIL_REGULAR_EXPRESSION "REPLAY DIFFERS|script line failed|Could not read the script"
                          SKIP_REGULAR_EXPRESSION "GLFW error|does not appear to support OpenGL|Failed to create|Could not create")   # no OpenGL (a CI runner without a GPU): skipped, like the GL tests
endfunction()
gb_editor_script_test(editor_replay replay_world.txt "replay identical")
gb_editor_script_test(editor_replay_society replay_society.txt "replay identical")
gb_editor_script_test(editor_replay_midrun replay_midrun.txt "replay identical")
gb_editor_script_test(editor_game_camera game_camera.txt "game camera: observe Ana Biel")
gb_editor_script_test(editor_replay_wild replay_wild.txt "replay identical")
gb_editor_script_test(editor_replay_same_world replay_same_world.txt "replay identical")   # played in the world it was recorded in (H8)
# The demos of the milestones (principle 7 of the plan): a scripted run of the real editor per milestone that asserts what the milestone promises with
# `qa expect` and `qa check` (the invariants of the simulation, GB/Game/SimQA.h) and writes a `shot_ui` capture to the build directory (not versioned).
gb_editor_script_test(editor_demo_h2 h2_gather_craft.txt "qa sim 1 day.*: 0 violation")
configure_file(tests/h3_hungry_fox.json ${CMAKE_CURRENT_BINARY_DIR}/h3_hungry_fox.json COPYONLY)   # (read by the script from the working directory)
# (--step=60: the same game time per `wait` on any machine; without it a fast idle machine reached ~16 s of game before the fire is lit at ~45 s)
gb_editor_script_test(editor_demo_h3 h3_fire_fox.txt "qa expect: 'ecology status' says" --step=60)
gb_editor_script_test(editor_demo_h5_h6 h5_h6_agents.txt "says /.*live checks, 0 violation")
# T257: a save with a wounded member, loaded as the first thing of a fresh editor (two runs: the second needs the first's save)
gb_editor_script_test(editor_wound_save t257_wound_save.txt "saved 't257_wound'")
gb_editor_script_test(editor_wound_load t257_wound_load.txt "says /effects")
set_tests_properties(editor_wound_save PROPERTIES FIXTURES_SETUP t257_wound)
set_tests_properties(editor_wound_load PROPERTIES FIXTURES_REQUIRED t257_wound)
gb_editor_script_test(editor_clans clans.txt "the Tribe panel and the tribe reports show the Blue")   # H13: two clans saved and loaded
gb_editor_script_test(editor_demo_h8 h8_settlement.txt "says /.*live checks, 0 violation")   # H8: site choice, a construction site worked, saved and loaded, the invariants
# H15: the game mode headless: play, the player's actions, save and load, the HUD. In the game the characters follow the frame time (a player drives one),
# so the test fixes it (--step=60, extra arguments go to the editor): the same stretch of game per `wait` on a fast machine and on a slow one.
gb_editor_script_test(editor_play play.txt "says /.*live checks, 0 violation" --step=60)   # (the line qa expect writes when the live checks held)
# Step 2 of docs/SIGUIENTES_PASOS.md: a large world's plan in 3D, its chunks round a map played among them (PlanWorldView, `planworld`)
gb_editor_script_test(editor_plan_world plan_world.txt "planworld status' says" --step=60)
gb_editor_script_test(editor_plan_world_load plan_world_load.txt "planworld status' says" --step=60)   # (its save, loaded in a fresh editor)
set_tests_properties(editor_plan_world PROPERTIES FIXTURES_SETUP plan_world_save)
set_tests_properties(editor_plan_world_load PROPERTIES FIXTURES_REQUIRED plan_world_save)
# Step 3: the nomad phase, a band played in full on its village and back (NomadsCommand.cpp)
gb_editor_script_test(editor_nomads_play nomads_play.txt "nomads status' says /day 120" --step=60)
gb_editor_script_test(editor_nomads_villages nomads_villages.txt "planworld status' says /2 villages .0 people" --step=60)   # (the other villages drawn round it)
# V0 (docs/VISION_MUNDO_VIVO.md): the player takes over a member of another clan (`game become`), saves, loads and is still that member
gb_editor_script_test(editor_become v0_become.txt "says /.*live checks, 0 violation" --step=60)
# V1: the world's history and the members' memories are written while the clans live, shown in the story sheet and kept by save and load
gb_editor_script_test(editor_history v1_history.txt "says /.*live checks, 0 violation" --step=60)
# V5 + T181: a need of the data with its verb (faith, pray at the temple) that no code knows, counted once the society knows the rites (no eras)
configure_file(tests/v5_faith_fast.json ${CMAKE_CURRENT_BINARY_DIR}/v5_faith_fast.json COPYONLY)
gb_editor_script_test(editor_bronze v5_bronze.txt "prays at Temple 1" --step=60)
# V8 + T181: every content file is one pack and one tree (no eras), loaded strictly with no id twice
gb_editor_script_test(editor_eras v8_eras.txt "every invariant holds" --step=60)
# V6: the leap of years between two lives (aggregate society, history the heir remembers)
gb_editor_script_test(editor_leap v6_leap.txt "every invariant holds" --step=60)
# V7: ranks of settlements and polities of allied clans, both history
gb_editor_script_test(editor_polity v7_polity.txt "Clan 1 and Blue form the confederation" --step=60)
# V2: talking to a member brings a real fact of the game, with what it makes of it; the player remembers who told it
gb_editor_script_test(editor_talk v2_talk.txt "says /.*live checks, 0 violation" --step=60)
# V3: people ask the player for help with their real problems; a life ends and the player chooses who carries on; saved and loaded
gb_editor_script_test(editor_adventure v3_adventure.txt "says /.*live checks, 0 violation" --step=60)
# T271: the colony's selection and its right-click radial (RadialMenu.cpp): two people sent to the clay with a bubble
gb_editor_script_test(editor_colony_radial t271_radial.txt "colony radial: two people sent to the clay" --shell --step=60)
# T420/T422/T423: the clan obeys the player: a priority-1 mark taken within 10 s, the first queued site supplied, the radial's "do it now"
gb_editor_script_test(editor_colony_obey t420_obey.txt "t420: the clan obeys the player's marks, queue and orders" --shell --step=60)
# T308: the colony's tabs Work and Stock (ColonyTabs.cpp): a priority and a stock goal set the way their clicks set them
gb_editor_script_test(editor_colony_work t308_work.txt "colony work: a priority and a stock goal set through the tabs" --shell --step=60)
# T373: in the colony the player's clan learns only what its research queue holds; "Research this" queues it; using its material speeds it
gb_editor_script_test(editor_t373_off t373_research_off.txt "research off: the player's clan learns only what it queues" --shell --step=60)
gb_editor_script_test(editor_t373_use t373_research_use.txt "research use: using the material speeds the queued project" --shell --step=60)
gb_editor_script_test(editor_t380_lore t380_lore_stone.txt "lore stone: a try goes to its seat, at the camp half, research why" --shell --step=60)
# T382: what moves a technology on, as the Knowledge tab and the tree's card draw it (ResearchProgress.cpp): who and where, the share by origin, the seat
gb_editor_script_test(editor_t382_why t382_research_why.txt "research why: who and where, the share by origin and the seat, as the Knowledge tab draws it" --shell --step=60)
# T370/T371: what a building gives (its provisions, a module or a size added), where each person lives and works, the [see] of the sheets
gb_editor_script_test(editor_t370_homes t370_homes.txt "homes: what a building gives, where each one lives and works" --shell --step=60)
# T372: the kitchen hearth's pantry and eating at home, own beds, the homeless alert, `game route`
gb_editor_script_test(editor_t372_homes t372_homes.txt "homes: the pantry, eating at home, own beds, the homeless alert and the routes" --shell --step=60)
# T395: the season and the day are data (climate.seasonDays 8): spring day 1 of 8, the summer at 8 x 1200 s, the winter forecast
gb_editor_script_test(editor_t395_season t395_season.txt "season: winter, day 1 of 8" --shell --step=60)
# T388: in the colony the planner places nothing in the player's clan; it builds what the player places and gives it a household
gb_editor_script_test(editor_t388_planner t388_planner_off.txt "planner off: the player's clan places nothing, builds what the player places and gives it a household" --shell --step=60)
set_tests_properties(editor_t388_planner PROPERTIES TIMEOUT 3600)   # (three days of game: 10-40 min)
gb_editor_script_test(editor_p3u2_route p3u2_route.txt "route: a person's last legs on the ground, on and off" --shell --step=60)
# the colony's guide (ColonyGuide.cpp): the map, its layers of resources, the places worth settling and the tutorial
gb_editor_script_test(editor_colony_guide colony_guide.txt "guide: the map, its layers, the places and the tutorial" --shell --step=60)
gb_editor_script_test(editor_undergrowth undergrowth.txt "undergrowth: fallen trunks and shrubs give wood" --shell --step=60)
# T410: every tree of the world is wood: none without a node to become, and the radial's "Fell" on one (Felling.h)
gb_editor_script_test(editor_world_trees world_trees.txt "world trees: every tree is wood" --shell --step=60)
gb_editor_script_test(editor_world_rocks world_rocks.txt "world rocks: every rock is stone" --shell --step=60)
# T411: the fauna over the whole map, a fishing spot for every school, the radial's hunt and fishing, and a save that keeps them
gb_editor_script_test(editor_t411_fauna t411_fauna.txt "t411 fauna: game over the whole map" --shell --step=60)
# TL3/TL4: a worker assigned to the bench and an order kept there (Workshops.cpp)
gb_editor_script_test(editor_tl3_workshop tl3_workshop.txt "workshops: Cleo works at the bench" --shell --step=60)
# TL9: the workshop's sheet through the commands its clicks queue (ColonyWorkshop.cpp): a worker picked and an order added from the sheet
gb_editor_script_test(editor_tl9_workshop_ui tl9_workshop_ui.txt "workshop ui: Cleo picked and an order added through the sheet" --shell --step=60)
# T389: every station of a trade is a workshop; the idle one says why (no orders, the input it lacks); a new order keeps the stock goal
gb_editor_script_test(editor_t389_stations t389_stations.txt "stations: Cleo and Biel work their workshops" --shell --step=60)
# G1/G2: GB.exe (the game) headless: start menu, new god's game, pause menu, save, back to the menu, load (the same day, clans and living), the
# director's note and the session folder, every text translated. Its saves and sessions go to a folder of its own in the build directory.
add_test(NAME editor_game_shell COMMAND GBGame --hidden --quality=low --strict=1 --step=60 --settings=${CMAKE_CURRENT_BINARY_DIR}/test_settings/editor_game_shell.json
         --saves=${CMAKE_CURRENT_BINARY_DIR}/shell_test --script=${CMAKE_CURRENT_SOURCE_DIR}/tests/game_shell.txt WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(editor_game_shell PROPERTIES LABELS "editor;gl;lento" PASS_REGULAR_EXPRESSION "shell same: day" FAIL_REGULAR_EXPRESSION "REPLAY DIFFERS|script line failed|Could not read the script"
                     SKIP_REGULAR_EXPRESSION "GLFW error|does not appear to support OpenGL|Failed to create|Could not create")

# In parallel (T51): the runs write to this directory, but each with names of its own (saves/<script>, replays/<script>, <script>.png), so they
# can go several at a time: `ctest -C Release -L editor -j 4` (T51: 4 to 6 min instead of 14 at -j 1, the same failures). COST (the seconds one takes at -j 1) makes ctest start the longest first, even
# in a fresh build directory with no Testing/Temporary/CTestCostData.txt yet; otherwise the longest may start last and the run waits for it.
set_tests_properties(editor_polity PROPERTIES COST 500)
set_tests_properties(editor_bronze PROPERTIES COST 300)
set_tests_properties(editor_replay_midrun PROPERTIES COST 260)
set_tests_properties(editor_demo_h3 PROPERTIES COST 250)
set_tests_properties(editor_eras PROPERTIES COST 165)
set_tests_properties(editor_replay_society editor_demo_h5_h6 editor_history PROPERTIES COST 90)
