cmake_minimum_required(VERSION 3.20)
project(GBEngine VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(GB_BUILD_SANDBOX "Build the Sandbox application" ON)
option(GB_BUILD_TESTS "Build the tests" ON)
option(GB_BUILD_EDITOR "Build the Editor (Dear ImGui)" ON)
option(GB_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)

include(FetchContent)
FetchContent_Declare(spdlog
    GIT_REPOSITORY https://github.com/gabime/spdlog.git
    GIT_TAG v1.14.1
    GIT_SHALLOW TRUE)
FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
    GIT_SHALLOW TRUE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)

# stb: header-only, pinned commit. Only the headers are used (no add_subdirectory).
FetchContent_Declare(stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG 003501f6d7a8668ce8b6d875e34dd97ad0d5d5b5)

FetchContent_Declare(glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.1
    GIT_SHALLOW TRUE)

# cgltf: single-header glTF 2.0 parser, pinned.
FetchContent_Declare(cgltf
    GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git
    GIT_TAG v1.14)

# nlohmann/json (pinned, header-only): scene files.
FetchContent_Declare(json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
    GIT_SHALLOW TRUE)

# ufbx (pinned, MIT, one .c/.h): FBX import (Mixamo characters and animations).
FetchContent_Declare(ufbx
    GIT_REPOSITORY https://github.com/ufbx/ufbx.git
    GIT_TAG v0.9.0
    GIT_SHALLOW TRUE)

# miniaudio (pinned, single header): audio output and file decoding.
FetchContent_Declare(miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG 0.11.22
    GIT_SHALLOW TRUE)

# SQLite (amalgamation, pinned by hash): the telemetry of a run is written to one .db file (docs/DATOS_INDIVIDUO.md).
FetchContent_Declare(sqlite3
    URL https://www.sqlite.org/2024/sqlite-amalgamation-3450100.zip
    URL_HASH SHA256=5592243caf28b2cdef41e6ab58d25d653dfc53deded8450eb66072c929f030c4)

# Dear ImGui (docking branch, pinned): only the sources are used, the Editor builds them itself.
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.9b-docking
    GIT_SHALLOW TRUE)

# meshoptimizer (pinned): the order of a mesh's triangles and its lighter versions (GB/Renderer/MeshLod.h). Only its sources are used.
FetchContent_Declare(meshoptimizer
    GIT_REPOSITORY https://github.com/zeux/meshoptimizer.git
    GIT_TAG v1.1.1
    GIT_SHALLOW TRUE)

# bc7enc (pinned, MIT): the BC7 blocks of GB/Renderer/TextureCompression.h. Only two files of bc7enc_rdo, whose repository weighs 50 MB.
set(GB_BC7ENC_URL https://raw.githubusercontent.com/richgel999/bc7enc_rdo/b9438627eef73a1157e84201b6fa6eb2ffd6d9f0)
FetchContent_Declare(bc7enc
    URL ${GB_BC7ENC_URL}/bc7enc.cpp
    URL_HASH SHA256=b90444a091530a13c61fa6375583fcc9bc9ca47e474fd71f818876de68c1b581
    DOWNLOAD_NO_EXTRACT TRUE)
FetchContent_Declare(bc7ench
    URL ${GB_BC7ENC_URL}/bc7enc.h
    URL_HASH SHA256=f40f4a956ed6a8845b7909e83831de09512424408b32ca29551bf49aee2fecf6
    DOWNLOAD_NO_EXTRACT TRUE)

# ENet (pinned, MIT): UDP with order and without loss where it matters, for the shared game (Incremental/src/Net.h). Only its sources are used.
FetchContent_Declare(enet
    GIT_REPOSITORY https://github.com/lsalzman/enet.git
    GIT_TAG v1.3.18
    GIT_SHALLOW TRUE)

# miniupnpc (pinned, BSD-3): asks the router to open the port of the shared game. Only its library is built.
FetchContent_Declare(miniupnpc
    GIT_REPOSITORY https://github.com/miniupnp/miniupnp.git
    GIT_TAG miniupnpc_2_3_3
    GIT_SHALLOW TRUE)

FetchContent_MakeAvailable(spdlog glfw glm)
if(GB_BUILD_EDITOR)
    FetchContent_GetProperties(imgui)
    if(NOT imgui_POPULATED)
        FetchContent_Populate(imgui)
    endif()
endif()
FetchContent_GetProperties(sqlite3)
if(NOT sqlite3_POPULATED)
    FetchContent_Populate(sqlite3)
endif()
FetchContent_GetProperties(ufbx)
if(NOT ufbx_POPULATED)
    FetchContent_Populate(ufbx)
endif()
FetchContent_GetProperties(miniaudio)
if(NOT miniaudio_POPULATED)
    FetchContent_Populate(miniaudio)
endif()
FetchContent_GetProperties(json)
if(NOT json_POPULATED)
    FetchContent_Populate(json)
endif()
FetchContent_GetProperties(cgltf)
if(NOT cgltf_POPULATED)
    FetchContent_Populate(cgltf)
endif()
FetchContent_GetProperties(stb)
if(NOT stb_POPULATED)
    FetchContent_Populate(stb)
endif()

FetchContent_GetProperties(meshoptimizer)
if(NOT meshoptimizer_POPULATED)
    FetchContent_Populate(meshoptimizer)
endif()

foreach(gb_file enet miniupnpc)
    FetchContent_GetProperties(${gb_file})
    if(NOT ${gb_file}_POPULATED)
        FetchContent_Populate(${gb_file})
    endif()
endforeach()

foreach(gb_file bc7enc bc7ench)
    FetchContent_GetProperties(${gb_file})
    if(NOT ${gb_file}_POPULATED)
        FetchContent_Populate(${gb_file})
    endif()
endforeach()

# Build speed (T50). The Visual Studio generator builds projects in parallel but the .cpp files of one project one after another; /MP makes
# cl.exe compile them in parallel too. MSVC only (a generator expression, so GCC and Clang never see it); our own C++ targets only.
function(gb_parallel_compile)
    foreach(gb_target IN LISTS ARGN)
        target_compile_options(${gb_target} PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/MP>)
    endforeach()
endfunction()

add_subdirectory(Engine)

if(GB_BUILD_SANDBOX)
    add_subdirectory(Sandbox)
endif()

add_subdirectory(Sim)   # GBSim: the simulation with no window (CPU only)

if(GB_BUILD_TESTS)
    enable_testing()   # before the Editor, whose tests would otherwise not be registered
endif()

if(GB_BUILD_EDITOR)
    add_subdirectory(Editor)
endif()

# La isla que se hace sola (branch `incremental`): its own program on the engine's libraries. It reuses the imgui target the Editor
# defines and two of the Editor's source files, so it needs the Editor's folder configured.
option(GB_BUILD_INCREMENTAL "Build the incremental game (La isla que se hace sola)" ON)
if(GB_BUILD_INCREMENTAL AND GB_BUILD_EDITOR)
    add_subdirectory(Incremental)
endif()

if(GB_BUILD_TESTS)
    add_subdirectory(tests)
endif()
