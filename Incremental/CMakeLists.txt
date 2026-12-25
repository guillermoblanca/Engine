# La isla que se hace sola (branch `incremental`): the incremental first-person game, a program of its own on the engine's libraries.
# It links GB (the windowed layers) and compiles three files of the Editor from their sources (Lang, ImGuiLayer: no colony code, no change
# to the Editor); it never links GBEditor, the colony's game mode or its panels.

# IncrementalCore: the content and the island's ground, CPU only (GB::Sim, no GL): what the tests and a headless economy simulation link.
add_library(IncrementalCore STATIC
    src/IncrementalData.cpp
    src/IslandShape.cpp src/IslandGrass.cpp src/Elements.cpp src/Game.cpp src/Garden.cpp src/Hours.cpp src/Skills.cpp src/Elders.cpp src/Clay.cpp src/Carpentry.cpp src/Fishing.cpp src/Rides.cpp src/Rounds.cpp src/Players.cpp src/People.cpp src/MineData.cpp src/MineShape.cpp src/MineFloor.cpp
	src/MineLight.cpp src/Mine.cpp src/Nav.cpp src/Sfx.cpp src/Colliders.cpp src/Save.cpp src/Look.cpp src/Story.cpp src/Arrival.cpp src/Day.cpp src/HudData.cpp src/Controls.cpp src/Options.cpp)
target_include_directories(IncrementalCore PUBLIC src)
target_link_libraries(IncrementalCore PUBLIC GB::Sim)
target_include_directories(IncrementalCore SYSTEM PRIVATE ${json_SOURCE_DIR}/include)
target_compile_definitions(IncrementalCore PRIVATE GB_INCREMENTAL_CONTENT_DIR="${CMAKE_SOURCE_DIR}/assets/data/incremental")

add_executable(Incremental
    src/IncrementalApp.cpp src/JuiceFx.cpp src/RuinsView.cpp src/LighthouseView.cpp src/LifeView.cpp src/PeopleView.cpp src/MineView.cpp src/HoloUi.cpp src/HudArt.cpp src/MenuView.cpp
    ${CMAKE_SOURCE_DIR}/Editor/src/Lang.cpp
    ${CMAKE_SOURCE_DIR}/Editor/src/ImGuiLayer.cpp)
target_include_directories(Incremental PRIVATE ${CMAKE_SOURCE_DIR}/Editor/src)
target_include_directories(Incremental SYSTEM PRIVATE ${json_SOURCE_DIR}/include)
target_link_libraries(Incremental PRIVATE IncrementalCore GB::GB imgui)
target_compile_definitions(Incremental PRIVATE GB_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets")

foreach(t IncrementalCore Incremental)
    gb_parallel_compile(${t})
    if(MSVC)
        target_compile_options(${t} PRIVATE /W4 /permissive-)
        if(GB_WARNINGS_AS_ERRORS)
            target_compile_options(${t} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${t} PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
        if(GB_WARNINGS_AS_ERRORS)
            target_compile_options(${t} PRIVATE -Werror)
        endif()
    endif()
endforeach()
