# La isla que se hace sola: the incremental game in first person (rama incremental/isla), a program of its own over the engine's libraries.
# None of the colony is compiled into it: GBIncrementalCore sees only GB::WorldGen (the heightmap) and the json reader; the window program adds
# the render and the platform (GB::GB), and from the Editor only two files with no colony in them (Lang.cpp: the texts; ImGuiLayer.cpp: Dear ImGui).

# The content and the rules as plain CPU (no window): what the tests link.
add_library(GBIncrementalCore STATIC
    src/IslandData.cpp
    src/FirstPerson.cpp)
target_include_directories(GBIncrementalCore PUBLIC src)
target_include_directories(GBIncrementalCore SYSTEM PRIVATE ${json_SOURCE_DIR}/include)
target_link_libraries(GBIncrementalCore PUBLIC GB::WorldGen)
gb_parallel_compile(GBIncrementalCore)

if(TARGET imgui)
    add_executable(Incremental
        src/IncrementalApp.cpp
        ${CMAKE_SOURCE_DIR}/Editor/src/Lang.cpp
        ${CMAKE_SOURCE_DIR}/Editor/src/ImGuiLayer.cpp)
    target_include_directories(Incremental PRIVATE src ${CMAKE_SOURCE_DIR}/Editor/src)
    target_include_directories(Incremental SYSTEM PRIVATE ${json_SOURCE_DIR}/include)
    target_link_libraries(Incremental PRIVATE GBIncrementalCore GB::GB imgui glfw)
    target_compile_definitions(Incremental PRIVATE GB_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets")
    gb_parallel_compile(Incremental)
    set(gb_incremental_targets GBIncrementalCore Incremental)
else()
    message(STATUS "Incremental: Dear ImGui comes with the Editor (GB_BUILD_EDITOR=ON); only GBIncrementalCore is built")
    set(gb_incremental_targets GBIncrementalCore)
endif()

foreach(gb_target IN LISTS gb_incremental_targets)
    if(MSVC)
        target_compile_options(${gb_target} PRIVATE /W4 /permissive-)
        if(GB_WARNINGS_AS_ERRORS)
            target_compile_options(${gb_target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${gb_target} PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
        if(GB_WARNINGS_AS_ERRORS)
            target_compile_options(${gb_target} PRIVATE -Werror)
        endif()
    endif()
endforeach()
