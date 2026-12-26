# La isla que se hace sola (branch `incremental`): the incremental first-person game, a program of its own on the engine's libraries.
# It links GB (the windowed layers) and compiles three files of the Editor from their sources (Lang, ImGuiLayer: no colony code, no change
# to the Editor); it never links GBEditor, the colony's game mode or its panels.

# What the shared game's line needs (src/Net.cpp), third-party and as it comes: ENet and miniupnpc's library.
find_package(Threads REQUIRED)
add_library(enet STATIC ${enet_SOURCE_DIR}/callbacks.c ${enet_SOURCE_DIR}/compress.c ${enet_SOURCE_DIR}/host.c ${enet_SOURCE_DIR}/list.c ${enet_SOURCE_DIR}/packet.c
    ${enet_SOURCE_DIR}/peer.c ${enet_SOURCE_DIR}/protocol.c ${enet_SOURCE_DIR}/unix.c ${enet_SOURCE_DIR}/win32.c)
target_include_directories(enet SYSTEM PUBLIC ${enet_SOURCE_DIR}/include)
set(gb_upnp ${miniupnpc_SOURCE_DIR}/miniupnpc)
set(PROJECT_VERSION_BEFORE "${PROJECT_VERSION}")
set(PROJECT_VERSION 2.3.3)   # (what its strings say)
configure_file(${gb_upnp}/miniupnpcstrings.h.cmake ${CMAKE_CURRENT_BINARY_DIR}/upnp/miniupnpcstrings.h)
set(PROJECT_VERSION "${PROJECT_VERSION_BEFORE}")
add_library(miniupnpc STATIC ${gb_upnp}/src/igd_desc_parse.c ${gb_upnp}/src/miniupnpc.c ${gb_upnp}/src/minixml.c ${gb_upnp}/src/minisoap.c ${gb_upnp}/src/minissdpc.c
    ${gb_upnp}/src/miniwget.c ${gb_upnp}/src/upnpcommands.c ${gb_upnp}/src/upnpdev.c ${gb_upnp}/src/upnpreplyparse.c ${gb_upnp}/src/upnperrors.c
    ${gb_upnp}/src/connecthostport.c ${gb_upnp}/src/portlistingparse.c ${gb_upnp}/src/receivedata.c ${gb_upnp}/src/addr_is_reserved.c)
target_include_directories(miniupnpc SYSTEM PUBLIC ${gb_upnp}/include)
target_include_directories(miniupnpc PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/upnp)
target_compile_definitions(miniupnpc PUBLIC MINIUPNP_STATICLIB)
if(WIN32)
    target_compile_definitions(miniupnpc PRIVATE _CRT_SECURE_NO_WARNINGS _WINSOCK_DEPRECATED_NO_WARNINGS _WIN32_WINNT=0x0601)
    target_compile_definitions(enet PRIVATE _WINSOCK_DEPRECATED_NO_WARNINGS)
    target_link_libraries(enet PUBLIC winmm ws2_32)
    target_link_libraries(miniupnpc PUBLIC ws2_32 iphlpapi)
else()
    target_compile_definitions(enet PRIVATE HAS_FCNTL=1 HAS_POLL=1 HAS_GETADDRINFO=1 HAS_GETNAMEINFO=1 HAS_INET_PTON=1 HAS_INET_NTOP=1 HAS_MSGHDR_FLAGS=1 HAS_SOCKLEN_T=1)
    target_compile_definitions(miniupnpc PRIVATE MINIUPNPC_SET_SOCKET_TIMEOUT MINIUPNPC_GET_SRC_ADDR _BSD_SOURCE _DEFAULT_SOURCE _XOPEN_SOURCE=600)
endif()

# IncrementalCore: the content and the island's ground, CPU only (GB::Sim, no GL): what the tests and a headless economy simulation link.
add_library(IncrementalCore STATIC
    src/IncrementalData.cpp
    src/IslandShape.cpp src/IslandGrass.cpp src/Elements.cpp src/Game.cpp src/Garden.cpp src/Hours.cpp src/Skills.cpp src/Elders.cpp src/Clay.cpp src/Works.cpp src/Village.cpp src/Carpentry.cpp src/Fishing.cpp src/Rides.cpp src/Rounds.cpp src/Players.cpp src/Orders.cpp src/Coop.cpp src/Net.cpp src/Party.cpp src/People.cpp src/MineData.cpp src/MineShape.cpp src/MineFloor.cpp
	src/MineLight.cpp src/Mine.cpp src/Nav.cpp src/Sfx.cpp src/Colliders.cpp src/Save.cpp src/Look.cpp src/Story.cpp src/Arrival.cpp src/Day.cpp src/HudData.cpp src/Controls.cpp src/Options.cpp src/Telemetry.cpp)
target_include_directories(IncrementalCore PUBLIC src)
target_link_libraries(IncrementalCore PUBLIC GB::Sim PRIVATE enet miniupnpc Threads::Threads)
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
