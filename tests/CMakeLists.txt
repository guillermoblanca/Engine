# The tests of the engine. Every test has LABELS, so a run can pick the kind of test it needs (T51):
#
#   rapido   under about ten seconds and no OpenGL: the pass for every change
#   lento    over about ten seconds (long simulations, the crowd of ai, the editor runs)
#   imagen   checks pixels: golden images and data, read back renders, image files. A change that does not touch the image skips them
#   gl       needs an OpenGL context (a hidden window); with no GPU they skip (exit code 77, or the editor's skip pattern)
#   sim      the simulation of the clans (Tribe, Clans, Society, the economy, the AI...)
#   editor   the scripted runs of the real editor (editor_*, Editor/CMakeLists.txt). The logic test `editor` (GBEditorTests, no window)
#            is not one of them: it is `rapido`, and the regex -E editor would drop it too, so pick by label (-LE editor), not by name
#
# A test can have several. Typical commands, from the build directory (or with --test-dir build), always with -C Release:
#   ctest -C Release -L rapido -j 8                     the fast pass (under two minutes)
#   ctest -C Release -L rapido -LE imagen -j 8          the fast pass for a change that does not touch the image
#   ctest -C Release -LE "imagen|editor" -j 8          everything but the images and the editor (a change that does not touch the image)
#   ctest -C Release -LE editor -j 8                    everything but the editor runs (bounded by ai_crowd_lod, a few minutes)
#   ctest -C Release -L sim -j 8                        the clan simulation
#   ctest -C Release -L imagen                          the image tests alone (after a change to the render)
#   ctest -C Release -L editor -j 4                     the editor runs, four at a time (Editor/CMakeLists.txt: no shared files)
#   ctest -C Release -R "^ai$" --output-on-failure      one test by name
#
# A new test is one gb_test() line:
#
#   gb_test(<name> <source> EXE <executable> | POOL <pool>  LINK <targets...>  LABELS <labels...>
#           [DEFS <definitions...>] [JSON] [SKIP77] [ARGS <arguments...>])
#
#   name     the ctest name
#   EXE      the test is an executable of its own and the source has its own int main() (the golden tests and image)
#   POOL     the test goes into a shared executable, one per layer of GB: GBSimTests (LINK GB::Sim), GBRenderTests (LINK GB::Render) and
#            GBGLTests (LINK GB::GB, OpenGL). Its source has no main(): its entry is int GBTest_<file>(int argc, char** argv), <file> being the
#            file name without .cpp and without _test (ai_test.cpp: GBTest_ai), and its file-local classes go in an anonymous namespace
#            (two FakeBody in one executable would break the one-definition rule without a word from the linker). ctest runs
#            `<pool> <file> [ARGS]`, one process per test as before; by hand, GBSimTests with no argument lists its tests
#   LINK     the lowest layer of GB it needs (GB::Core, GB::Sim, GB::Render; GB::GB for OpenGL), and any extra library (sqlite3)
#   LABELS   from the list above; every test has rapido, lento or gl
#   DEFS     its compile definitions (only its own source sees them), JSON if it includes nlohmann/json itself, SKIP77 if it can skip
#   ARGS     arguments after the test's name: several tests of one source (ai, ai_crowd_full, ai_crowd_lod)
#
# Why pools (T51): every executable links its whole layer of GB, so touching one .cpp of GB relinked ~90 executables; now it relinks five.
# A new golden test, for example, is a test of its own with OpenGL that compares images:
#   gb_test(golden_scene golden_scene_test.cpp EXE GBGoldenSceneTests LINK GB::GB LABELS "imagen;gl" SKIP77
#           DEFS GB_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden")
function(gb_test name source)
    cmake_parse_arguments(T "JSON;SKIP77" "EXE;POOL" "LINK;LABELS;DEFS;ARGS" ${ARGN})
    if((NOT T_EXE AND NOT T_POOL) OR (T_EXE AND T_POOL) OR NOT T_LINK OR NOT T_LABELS)
        message(FATAL_ERROR "gb_test(${name}): EXE or POOL, LINK and LABELS are required")
    endif()
    if(T_EXE)
        set(exe ${T_EXE})
        set(command ${exe} ${T_ARGS})
    else()
        set(exe ${T_POOL})
        get_filename_component(entry ${source} NAME_WE)
        string(REGEX REPLACE "_test$" "" entry ${entry})
        set(command ${exe} ${entry} ${T_ARGS})
    endif()
    if(NOT TARGET ${exe})
        add_executable(${exe})
        if(T_POOL)
            set_property(GLOBAL APPEND PROPERTY GB_TEST_POOLS ${exe})
        endif()
    endif()
    get_target_property(sources ${exe} SOURCES)
    if(NOT source IN_LIST sources)   # (several tests of one source add it once)
        target_sources(${exe} PRIVATE ${source})
        target_link_libraries(${exe} PRIVATE ${T_LINK})
        if(T_JSON)
            target_include_directories(${exe} SYSTEM PRIVATE ${json_SOURCE_DIR}/include)
        endif()
        if(T_DEFS)
            set_source_files_properties(${source} PROPERTIES COMPILE_DEFINITIONS "${T_DEFS}")
        endif()
        if(T_POOL)
            set_property(TARGET ${exe} APPEND PROPERTY GB_TEST_ENTRIES ${entry})
        endif()
    endif()
    add_test(NAME ${name} COMMAND ${command})
    set_tests_properties(${name} PROPERTIES LABELS "${T_LABELS}")
    if(T_SKIP77)
        set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endfunction()

# The main() of every pool: the first argument picks the entry, the rest are its arguments (argv[0] becomes the entry's name).
function(gb_test_write_pool_mains)
    get_property(pools GLOBAL PROPERTY GB_TEST_POOLS)
    foreach(pool IN LISTS pools)
        get_target_property(entries ${pool} GB_TEST_ENTRIES)
        set(declarations "")
        set(table "")
        foreach(entry IN LISTS entries)
            string(APPEND declarations "int GBTest_${entry}(int argc, char** argv);\n")
            string(APPEND table "\t{ \"${entry}\", &GBTest_${entry} },\n")
        endforeach()
        file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${pool}_main.cpp @ONLY CONTENT
"// The main() of the test pool ${pool}, written by tests/CMakeLists.txt (gb_test): `${pool} <test> [arguments]` runs one test.
#include <cstdio>
#include <cstring>

${declarations}
namespace
{
	struct Entry { const char* Name; int (*Run)(int, char**); };
	const Entry kEntries[] = {
${table}	};
}

int main(int argc, char** argv)
{
	if (argc >= 2)
		for (const Entry& e : kEntries)
			if (std::strcmp(argv[1], e.Name) == 0) return e.Run(argc - 1, argv + 1);
	std::fprintf(stderr, \"usage: ${pool} <test> [arguments]; tests:\");
	for (const Entry& e : kEntries) std::fprintf(stderr, \" %s\", e.Name);
	std::fprintf(stderr, \"\\n\");
	return 2;
}
")
        target_sources(${pool} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/${pool}_main.cpp)
    endforeach()
endfunction()

set(gb_data GB_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
set(gb_asset GB_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets")      # (two spellings in the tests: both point at assets/)
set(gb_assets GB_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets")
set(gb_golden GB_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden")

gb_test(smoke smoke.cpp POOL GBGLTests LINK GB::GB LABELS rapido)
gb_test(gl_render gl_render.cpp POOL GBGLTests LINK GB::GB LABELS "imagen;gl" SKIP77)
gb_test(gl_scene gl_scene.cpp POOL GBGLTests LINK GB::GB LABELS "imagen;gl" SKIP77)
gb_test(gl_lamps gl_lamps_test.cpp POOL GBGLTests LINK GB::GB LABELS gl SKIP77)
gb_test(gl_air gl_air_test.cpp POOL GBGLTests LINK GB::GB LABELS gl SKIP77)
gb_test(image image_test.cpp EXE GBImageTests LINK GB::Core LABELS "rapido;imagen" DEFS ${gb_asset})
gb_test(gltf gltf_test.cpp POOL GBGLTests LINK GB::GB LABELS gl DEFS ${gb_data} SKIP77)
gb_test(animation animation_test.cpp POOL GBGLTests LINK GB::GB LABELS "imagen;gl" DEFS ${gb_data} SKIP77)
gb_test(camera camera_test.cpp POOL GBRenderTests LINK GB::Render LABELS rapido)
# what a scene may save: occlusion by the ground, shadow casters, versions of a mesh, static objects (ScenePerformance)
gb_test(render_savings render_savings_test.cpp POOL GBRenderTests LINK GB::Render LABELS rapido)
gb_test(lamp_cells lamp_cells_test.cpp POOL GBRenderTests LINK GB::Render LABELS rapido)
# the BC7 and BC5 blocks of the pictures, their mips and the folder they are kept in (TextureCompression)
gb_test(texture_compression texture_compression_test.cpp POOL GBRenderTests LINK GB::Render LABELS rapido)
# the light that bounces and the sky under a roof, worked out on the CPU (LightField)
gb_test(light_field light_field_test.cpp POOL GBRenderTests LINK GB::Render LABELS rapido)
gb_test(game_camera game_camera_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})
gb_test(input_actions input_actions_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})
gb_test(particles particles_test.cpp POOL GBRenderTests LINK GB::Render LABELS rapido)
gb_test(weather weather_test.cpp POOL GBRenderTests LINK GB::Render LABELS rapido)
gb_test(terrain terrain_test.cpp POOL GBGLTests LINK GB::GB LABELS "imagen;gl" SKIP77)
gb_test(ground ground_test.cpp POOL GBGLTests LINK GB::GB LABELS "imagen;gl" SKIP77)
gb_test(grass grass_test.cpp POOL GBGLTests LINK GB::GB LABELS "imagen;gl" SKIP77)
gb_test(water water_test.cpp POOL GBGLTests LINK GB::GB LABELS "imagen;gl" SKIP77)
gb_test(sky sky_test.cpp POOL GBGLTests LINK GB::GB LABELS "imagen;gl" DEFS ${gb_asset} SKIP77)
gb_test(physics physics_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)
# The water module (GB/World/Water), headless: WaterField, carver, surfaces without GL, generated shader waves.
gb_test(water_module water_module_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)
gb_test(river river_test.cpp POOL GBGLTests LINK GB::GB LABELS "imagen;gl" SKIP77)
gb_test(world world_test.cpp POOL GBGLTests LINK GB::GB LABELS gl SKIP77)
# The world generator without a window (WorldGenerator::GenerateData): determinism, generator versions, the baked biome map and distance to the water.
gb_test(worldgen worldgen_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)
gb_test(fertility fertility_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)   # the soil's fertility mask and the grass on it
gb_test(climate_zones climate_zones_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)   # a continent's climate zones: partition, bands, trees
gb_test(fish_schools fish_schools_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)   # the schools of fish in the sea, the reef and the lakes
gb_test(reach_rules reach_rules_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)   # O5: the work reach (GB/Game/WorkReach.h)
gb_test(destruction destruction_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)
gb_test(post post_test.cpp POOL GBGLTests LINK GB::GB LABELS "imagen;gl" SKIP77)
gb_test(rhi_gl rhi_gl_test.cpp POOL GBGLTests LINK GB::GB LABELS gl SKIP77)   # T71: the RHI's API of M1 on GL (BC, arrays, ranges, ring)
gb_test(frame_block frame_block_test.cpp POOL GBGLTests LINK GB::GB LABELS gl SKIP77)   # T69: the per-frame block (lib/frame) laid out as FrameConstants
gb_test(material_block material_block_test.cpp POOL GBGLTests LINK GB::GB LABELS gl SKIP77)   # T36: the per-material block (lib/material) laid out as MaterialData; MaterialTable
gb_test(material_gallery material_gallery_test.cpp POOL GBGLTests LINK GB::GB LABELS "imagen;gl" DEFS ${gb_golden} ${gb_data} JSON SKIP77)   # T91: the material families (ice, glass, sand, wood, rock, brick) against a golden; --out <dir> writes the gallery
gb_test(qa qa_test.cpp POOL GBRenderTests LINK GB::Render LABELS "rapido;imagen")
gb_test(golden_images golden_test.cpp EXE GBGoldenTests LINK GB::GB LABELS "imagen;gl" DEFS ${gb_golden} SKIP77)
gb_test(golden_data golden_data_test.cpp EXE GBGoldenDataTests LINK GB::Render LABELS "rapido;imagen" DEFS ${gb_golden} SKIP77)
gb_test(sweep sweep_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido SKIP77)
# The seed sweep of the simulation (H20): tribes on generated worlds, checked at every step against the invariants of GB/Game/SimQA.h. GB_SIM_SWEEP=full for the big one.
gb_test(sim_sweep sim_sweep_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim")
# Scale and budgets (H16): the fair plan budget, the path cache, the abstract agent waiting its turn, several clans sharing one budget of
# thinking turns, a world of several tiles. GB_SCALE_BENCH=1 for the 100 and 300 member runs (asserted milliseconds) and the 2x2 and 3x3 worlds.
gb_test(sim_scale sim_scale_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim")
gb_test(entity entity_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)
gb_test(entity_render entity_render_test.cpp POOL GBGLTests LINK GB::GB LABELS gl SKIP77)
gb_test(audio audio_test.cpp POOL GBRenderTests LINK GB::Render LABELS rapido DEFS ${gb_golden})
gb_test(shader_assembly shader_assembly_test.cpp POOL GBRenderTests LINK GB::Render LABELS rapido DEFS ${gb_golden})
gb_test(audio_device audio_device_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido SKIP77)
gb_test(fbx fbx_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_data})
gb_test(character character_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)
gb_test(vegetation vegetation_test.cpp POOL GBGLTests LINK GB::GB LABELS gl SKIP77)
gb_test(terrain_layers terrain_layers_test.cpp POOL GBGLTests LINK GB::GB LABELS gl SKIP77)   # T115: a partition terrain drawn by its material layers, every other as before
gb_test(locomotion locomotion_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_data})
gb_test(turn_layer turn_layer_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_data})
gb_test(character_layer character_layer_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_data})
gb_test(anim_instance anim_instance_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_data})
gb_test(montage montage_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_data})
gb_test(props props_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_data})
gb_test(procedural procedural_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_data})
gb_test(interaction interaction_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_data})
gb_test(character_profile character_profile_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_data} JSON)
gb_test(actor actor_test.cpp POOL GBRenderTests LINK GB::Render LABELS rapido DEFS ${gb_data})
gb_test(box_clearance box_clearance_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)
gb_test(physics_joint physics_joint_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)
gb_test(ragdoll ragdoll_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_data})
gb_test(gameplay gameplay_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_data})
gb_test(retarget retarget_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_data})
gb_test(anim_graph anim_graph_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_data})
gb_test(anim_manifest anim_manifest_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_data} ${gb_asset})
gb_test(save save_test.cpp POOL GBRenderTests LINK GB::Render LABELS rapido DEFS GB_SAVES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden/saves")
gb_test(items items_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})
gb_test(packs packs_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})
gb_test(resources resources_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)
gb_test(world_resources world_resources_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)
gb_test(lake_consumers lake_consumers_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})   # T104: walkers, rain, grass, nodes and shore see every lake of a graph
# Forests, stony ground, flowers and wild food over a generated world (WorldResources patches, bosques.json), and the soft grass between zones
gb_test(forest forest_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})
# The trees of the world as data (GB/World/TreeLibrary.h, assets/data/trees.json): the recipes of before bit for bit, the species of each recipe,
# and a tree node of the species the world grows where it stands (ResourceGround::TreeVariantAt)
gb_test(tree_library tree_library_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})
gb_test(tribe tribe_test.cpp POOL GBSimTests LINK GB::Sim sqlite3 LABELS "lento;sim" DEFS ${gb_assets})
gb_test(settlement settlement_test.cpp POOL GBSimTests LINK GB::Sim LABELS "lento;sim" DEFS ${gb_assets})
# T255: the store buildings keep the clan's things (deposits walk to them, takes come from them, the ledger saves and loads)
gb_test(clan_stores clan_stores_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# TL1, TL2: the time of a batch and the workshops (a quern with a worker: its input, its batches, its output, the reserve, the save)
gb_test(workshops workshops_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# The settlement planner alone (needs and sites from plain facts, no Tribe)
gb_test(settlement_planner settlement_planner_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim")
# T260: no site, building or field on another's footprint (the query, StartSite, the planner, the fields, two clans)
gb_test(ground_footprint ground_footprint_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
gb_test(yards yards_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})   # T367: yards.json closures and sizes, the houses' saved state
gb_test(ensembles ensembles_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})   # building ensembles: data, which group stands, the planner, the bonuses in a clan
gb_test(village_layout village_layout_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})   # the layout of a village: grammars, the plaza, buildings facing it, the measure
gb_test(building_upgrades building_upgrades_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})   # buildings rebuilt better in place; the village and its reach grow with its people
gb_test(newcomers newcomers_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})   # a village that lives well draws people from outside
gb_test(childhood childhood_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})   # D18: children do not work (none below 4, errands until 14)
gb_test(world_lab world_lab_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})   # hundreds of abstract tribes on a large world's summary (GBSim --world-lab)
gb_test(nomads nomads_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})   # the nomad phase: bands, orders, camps, settling (GBSim --nomads)
gb_test(settle_bridge settle_bridge_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})   # the nomad phase to a local map and a full clan (GBSim --from-plan)
gb_test(housing housing_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)   # family homes, common houses, barracks; the homeless, beggars and the outskirts
# The timetable alone (parts of the day, shifts, agenda factors)
gb_test(schedule schedule_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim")
# The claims on nodes alone (first piece of the logistics)
gb_test(logistics logistics_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim")
# W1: the food laid by for the winter (Economy.h WinterStockDays and the "winterStock" part of the economy section)
gb_test(winter_stock winter_stock_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim")
# H7: aptitudes by practice, the job board and the trades of the clan (TribeWork, Skills, JobBoard)
gb_test(work work_test.cpp POOL GBSimTests LINK GB::Sim LABELS "lento;sim" DEFS ${gb_assets})
# H18: production chains, spoilage and preservation, fields, stockpiles and hauling (Production, Spoilage, Farming, Economy, TribeEconomy)
gb_test(economy economy_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
gb_test(soil soil_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)   # the fields' soil: fertility, draw, fallow, amendments
# H14: conflict, combat and violence (Combat, Conflict, TribeConflict)
gb_test(combat combat_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets} JSON)
# Social life: conversations, rites, beliefs, diet, more game and traps (Social, TribeSocial, ClansBeliefs; docs/VIDA_SOCIAL.md)
gb_test(social social_test.cpp POOL GBSimTests LINK GB::Sim LABELS "lento;sim" DEFS ${gb_assets})
gb_test(knowledge knowledge_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T380 (HOGARES_Y_SABER B8): the research station: the rule and the lore stone of the data, the planner's one per clan, the ledger by origin and its save
gb_test(research_station research_station_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T181: no eras; knowledge won by using materials, sped by curiosity, gated by what the world gives (UseLearning)
gb_test(use_learning use_learning_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# H9 + H10: demography, inheritance, relations, personality and culture (Society, TribeSociety)
gb_test(society society_test.cpp POOL GBSimTests LINK GB::Sim LABELS "lento;sim" DEFS ${gb_assets})
gb_test(perception perception_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim")
# The brain of an agent (H5 + H6). Its crowd of a hundred is most of its time, so it is a test of its own, one per run (with and without level of
# detail): `ai` runs every other case, `ai_crowd_full` and `ai_crowd_lod` the crowd. `GBSimTests ai` with no part runs all of it (the "why" checks now before the crowd).
gb_test(ai ai_test.cpp POOL GBSimTests LINK GB::Sim LABELS "lento;sim" ARGS main)
gb_test(ai_crowd_full ai_test.cpp POOL GBSimTests LINK GB::Sim LABELS "lento;sim" ARGS crowd_full)
gb_test(ai_crowd_lod ai_test.cpp POOL GBSimTests LINK GB::Sim LABELS "lento;sim" ARGS crowd_lod)
gb_test(interactives interactives_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
gb_test(ecology ecology_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T14: the weather of each day from the game's seed within the climate of each season ("climate", assets/data/world.json)
gb_test(climate climate_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
gb_test(scale scale_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim")
gb_test(navigation navigation_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)
# T6: the buildings are walls of the navigation, with their front (door) open; taking one away frees its cells
gb_test(building_nav building_nav_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)
# T214: walkers do not get stuck at the river of the editor's world (temperate seed 5)
gb_test(river_stuck river_stuck_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)
# H12: regions of the generated world, the clan's map, expeditions and migration (Regions, Exploration, TribeExplore)
gb_test(exploration exploration_test.cpp POOL GBSimTests LINK GB::Sim LABELS "lento;sim" DEFS ${gb_assets} JSON)
# H13: several clans in one world, territory, relations between clans, trade, knowledge exchange, marriages and pacts (Clans, Diplomacy, Territory)
gb_test(clans clans_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets} JSON)
gb_test(start_sites start_sites_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim")
gb_test(start_viability start_viability_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})   # D55: is a seed of the nomad valley playable (StartViability)
gb_test(anim_usage anim_usage_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_asset})
# Animation bindings (docs/EDITOR_ANIMACIONES.md): JSON, validation, resolution with fallbacks, trim / loop / blend on an animation clock, headless
gb_test(anim_bindings anim_bindings_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_asset} ${gb_data})
# The visual layer as data (GB/Visual): procedural meshes, textures, node looks by Amount, props by bag and job, buildings by phase
gb_test(visuals visuals_test.cpp POOL GBRenderTests LINK GB::Render LABELS rapido DEFS ${gb_asset})
# T347: the canonical dump of the content the game loads (GBRenderTests content_dump <out.json>): moving data between files must leave it identical
gb_test(content_dump content_dump_test.cpp POOL GBRenderTests LINK GB::Render LABELS rapido DEFS ${gb_assets} JSON)
# H15: the player inside the society (PlayerMember, TribePlayer, ClansPlayer)
gb_test(player player_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# The priority graph: editable decision priorities per role or character, JSON library, validation, subgraphs, and the tribe unchanged with the builtin graph
gb_test(priority_graph priority_graph_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
gb_test(anim_bindings_world anim_bindings_world_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_data})
gb_test(gbobject gbobject_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)
# The terrain graph (docs/GRAFO_TERRENO.md): nodes/edges, validation (cycles, unknown types), compiling,
# evaluating noise/erosion/biome nodes, determinism, and applying a result to both terrain targets.
gb_test(terrain_graph terrain_graph_test.cpp POOL GBRenderTests LINK GB::Render LABELS rapido)
# V1 (docs/VISION_MUNDO_VIVO.md): the world's history and each person's memory of it
gb_test(history history_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim")
# T195 (documentation/01_diseno/MODO_DIOS.md §3.4): the god's director: faith, influence, the hand, the omen, saving
gb_test(director director_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T238 + T239 (MODO_DIOS_DECISIONES.md §3.b): the focus of a clan and the calling of a person
gb_test(director_focus director_focus_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T268: direct orders to any member of a clan, the mandate and what cuts it (GB/Game/ColonyOrders.h)
gb_test(colony_orders colony_orders_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T269 + T276 (MODO_COLONIA C1-c): the colony mode: build turned with no vote nor cost, the defeat, the stages of the player's clan, plans called off
gb_test(colony_mode colony_mode_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T388 (RECORRIDO_JUGADOR P-1): in the colony the planner places nothing in the player's clan; spare beds; the stuck and split alerts
gb_test(player_planner player_planner_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T270 (MODO_COLONIA C1-d): the work the player designates to the clan (marked nodes, whole stands) and the real order of its sites
gb_test(colony_designations colony_designations_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T310 (ARRANQUE_Y_LLEGADAS §2): the founding: colony.json, the kit by people, the candidates (roll, lock, pick), a clan of one for two days, save and load
gb_test(founding founding_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# D114 + D112: the founding's wild grain by the nomads' camp (valley seed 5), looking for seed on the ground, and the needs of the data as before
gb_test(seed_start seed_start_test.cpp POOL GBSimTests LINK GB::Sim LABELS sim DEFS ${gb_assets})
# T306 + T307 (MODO_COLONIA C2): the table of work priorities of each person and the stock goals of the colony
gb_test(colony_priorities colony_priorities_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T280 (AGRICULTURA A1): the farm zones the player paints (crop, plan, auto, remove, save) and the zones the AI marks out by plotsPerMember
gb_test(farm_zones farm_zones_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
gb_test(earthworks earthworks_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T396 (ARRANQUE_NOMADA O2): drinking at the shore of a river or a lake with no well (tribe.shore), and the well when it is nearer
gb_test(shore_drink shore_drink_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
gb_test(farm_zones_scenery farm_zones_scenery_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
gb_test(felling felling_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
gb_test(quarrying quarrying_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
gb_test(stone_kinds stone_kinds_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
gb_test(scenery_yields scenery_yields_test.cpp POOL GBSimTests LINK GB::Sim LABELS "lento;sim" DEFS ${gb_assets})
gb_test(node_climate node_climate_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})
gb_test(plan_world plan_world_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})
gb_test(plan_fauna plan_fauna_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido DEFS ${gb_assets})
# T324 (ARBOL_TECNICO §11.2.4): the research queue of the player's clan: refusals, the order of the experiments, a learnt entry leaves, a run, save
gb_test(research_queue research_queue_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T341 (PROPUESTA_ARBOL K-b): one state per technology for the tree, the queue and the sheet; tiers shown and counted (T338, D6)
gb_test(tech_status tech_status_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T322 (ARBOL_TECNICO §11.7.1): technique -> verb: the board, the brain, the orders, the marks and the zones without the verb; KnowsVerb and its list
gb_test(tech_verbs tech_verbs_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T323 (ARBOL_TECNICO §11.4, §11.7.5): the steps of the tree: inventing needs the open step, the longhouse opens step 2, another clan skips it, saving
gb_test(tech_tiers tech_tiers_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
gb_test(material_ages material_ages_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T325 (ARBOL_TECNICO §11.5, §11.7.2): transplant: a node dug up, carried and planted; the verb gates it; it gives again there; saving
gb_test(transplant transplant_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T331 (ARBOL_TECNICO §11.7.7): the generic modifiers of the technologies; each one of the game measured with and without it
gb_test(tech_modifiers tech_modifiers_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T328 + T335: the AI with the wild plants: wild seed from afar when it may till and has none; a berry bush moved by the camp
gb_test(wild_plants wild_plants_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T277/T278/T279 (AGRICULTURA §5, ALIMENTACION §10.2): the farm tool asked for by what is at hand, the chance of a node's extra, the meals counted
gb_test(tool_recipe food_base_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets} ARGS tool_recipe)
gb_test(node_extra_chance food_base_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets} ARGS node_extra_chance)
gb_test(meal_log food_base_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets} ARGS meal_log)
# T358 (N1) and T300 (N3): what keeps food and what cooks it, and how much the clan of the AI asks for (GB/Game/ClanCooking.h)
gb_test(cooking cooking_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T359 (N2), T360 (N4) and the eating order of T300: the ceiling of food gathering, food days by what lasts, cooked meals first
gb_test(food_ceiling food_ceiling_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T240 (MODO_DIOS_DECISIONES.md §3.c): the vision: the dreamer, the clan's aim, the lapse, the material the clan lacks
gb_test(director_vision director_vision_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T204 (S1, VISION_MUNDO_VIVO section 13): the measure of a society: quality of life, lineages, the "metrics" section, a real clan with and without food
gb_test(society_metrics society_metrics_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# T219 + T220 (U3, U4 of MODO_DIOS_UX): the winter's outlook, the god's alerts (hunger, winter, war, extinct, inventor, split), grouped over time; the "alerts" section
gb_test(world_alerts world_alerts_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_assets})
# K0 of the refactor of Tribe (TRIBE_REFACTOR.md section 4): a clan's save after half a day is the golden tests/data/saves/tribe_k0.json and
# loads and saves again the same text. Regenerate after an intended change of the save: GB_UPDATE_GOLDEN=1 ctest -C Release -R "^tribe_roundtrip$"
gb_test(tribe_roundtrip tribe_roundtrip_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" DEFS ${gb_data} JSON)
# T10 K4: the contract of the tribe's components (TribeContext.h) works without a Tribe: NeedPacks on a fake of the services it asks (ITribeBase, INeedPackServices)
gb_test(need_packs need_packs_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim")
# T10 K10: what a clan wants made (ProductionWants, GB/Game/Production.h) from a hand-made input, without a Tribe
gb_test(production_wants production_wants_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim")
# T10 K5: the tribe calls the slots of an extension (TribeExtension.h): a counting extension on a clan of six for a minute, and its save key
gb_test(tribe_extension tribe_extension_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim" JSON)
# V5: eras as packs (needs and eras that a later pack adds, what a building provides)
gb_test(era_pack era_pack_test.cpp POOL GBSimTests LINK GB::Sim LABELS "rapido;sim")
# T0: the master seed of a game (GB/Core/Seed.h, GB/Game/GameSeeds.h): pinned derivation, and the same master mounts the same game.
gb_test(seed seed_test.cpp POOL GBRenderTests LINK GB::Render LABELS rapido)

# Terrain graphs as files (docs/GRAFO_TERRENO.md 10.5): JSON round trip of every preset (same graph, same evaluation, same world bit for bit),
# TerrainGraphLibrary, and the shipped assets/data/terrain_graphs/*.json equal to the presets of their id.
gb_test(terrain_graph_io terrain_graph_io_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido
        DEFS GB_TERRAIN_GRAPHS_DIR="${CMAKE_SOURCE_DIR}/assets/data/terrain_graphs")
# The per-node cache of the terrain graph (TerrainGraphCache): only what changed runs again, bit for bit the same result.
# GB_TGRAPH_BENCH=1 GBSimTests terrain_graph_cache times it on the 3 km highland_valley.
gb_test(terrain_graph_cache terrain_graph_cache_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)
# GB_WorldGen alone (docs/GRAFO_TERRENO.md 6): a pool that links only GB::WorldGen, so it linking proves the world generation needs nothing above it.
gb_test(worldgen_graph worldgen_graph_test.cpp POOL GBWorldGenTests LINK GB::WorldGen LABELS rapido)
# TERRENO_V5 E1: the drainage (Priority-Flood, receivers, order, area) and lake_fill on a map with known basins, and on noise; GB_WorldGen alone.
gb_test(drainage drainage_test.cpp POOL GBWorldGenTests LINK GB::WorldGen LABELS rapido)
# T105: the combined mesh of the lakes (World/Water/LakeMesh.h): triangles only on the lakes' cells and a skirt under the ground; GB_WorldGen alone.
gb_test(lake_mesh lake_mesh_test.cpp POOL GBWorldGenTests LINK GB::WorldGen LABELS rapido)
gb_test(backdrop backdrop_test.cpp POOL GBWorldGenTests LINK GB::WorldGen LABELS rapido)   # the land past the map's edge (ranges, hills, mesas)
gb_test(world_plan world_plan_test.cpp POOL GBWorldGenTests LINK GB::WorldGen LABELS rapido DEFS ${gb_assets})   # the plan of a large world and its regional summary
gb_test(world_chunks world_chunks_test.cpp POOL GBWorldGenTests LINK GB::WorldGen LABELS rapido DEFS ${gb_assets})   # H6: the plan brought down to the ground in chunks, streamed around foci
# TERRENO_V5 E2: the stream-power erosion (mass by the formula, valleys on a cone, lakes not incised, the cascade and the preview) and fluvial_erosion.
gb_test(fluvial_erosion fluvial_erosion_test.cpp POOL GBWorldGenTests LINK GB::WorldGen LABELS rapido)
# TERRENO_V5 E4: the talus with hardness (a step: the hard wall keeps a cliff, the soft one is cut to its angle, scree at the foot, the volume
# kept; lakes still, no new hollows, the same twice) and the node talus; GB_WorldGen alone.
gb_test(talus talus_test.cpp POOL GBWorldGenTests LINK GB::WorldGen LABELS rapido)
# TERRENO_V5 E3: the deposit (a sierra front: the gullies filled part of the way, the crests and the hard rock still, a fan at every mouth;
# the lake and the border still, no new hollows, the same twice) and the node deposit; GB_WorldGen alone.
gb_test(deposit deposit_test.cpp POOL GBWorldGenTests LINK GB::WorldGen LABELS rapido)
# The material layers and the trees of the new terrain (GRAFO_TERRENO.md): the layer nodes on a synthetic map (normalised, masks, Revision),
# tree_species keeping trees off the water, cliffs and paths, and a world from a graph keeping the species and the six layer kinds of before.
gb_test(surface_layers surface_layers_test.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)
# Settlement sites, trails and their levelling (GRAFO_TERRENO, "Asentamientos y sendas"): the obvious site first, separation, a route by the ford, the grade held, no pit.
gb_test(settle settle_test.cpp POOL GBWorldGenTests LINK GB::WorldGen LABELS rapido)
# La isla que se hace sola (branch incremental): its content and island template, CPU only plus the visuals reader of GB::Render.
if(TARGET IncrementalCore)
    gb_test(incremental_data incremental_data_test.cpp POOL GBRenderTests LINK GB::Render IncrementalCore LABELS rapido)
gb_test(incremental_loop incremental_loop_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
# the player's feet on the island: every path walked, the terraces' cliffs not climbed, the house, the station, the stall and the chutes solid
gb_test(incremental_rides incremental_rides_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
gb_test(incremental_fishing incremental_fishing_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
gb_test(incremental_boxes incremental_boxes_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
gb_test(incremental_rounds incremental_rounds_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
gb_test(incremental_players incremental_players_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
gb_test(incremental_coop incremental_coop_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
# the people of a shared game: the four of the pack, their skeleton and the clips that move them
gb_test(incremental_people incremental_people_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
gb_test(incremental_walk incremental_walk_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
# the saved game: a stretch played, saved, loaded and compared field by field; unknown and missing blocks, orphan ids, a corrupt file
gb_test(incremental_save incremental_save_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
# the mine (mine.json): its bore, the player's feet in it, the veins, the train ridden and alone, the miners, what it pays, its save and its meshes
gb_test(incremental_mine incremental_mine_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
# the ground's meadow and the 3D grass (22-12): partition, straw and green, no blade off the meadow, the qualities, the crisp maps
gb_test(incremental_grass incremental_grass_test.cpp POOL GBRenderTests LINK GB::Render IncrementalCore LABELS rapido)
# the look (look_real.json), its decor, the ragged coast, the ground's pictures; and the walk, the content and the loop on its ground
gb_test(incremental_look incremental_look_test.cpp POOL GBRenderTests LINK GB::Render IncrementalCore LABELS rapido)
gb_test(incremental_story incremental_story_test.cpp POOL GBRenderTests LINK GB::Render IncrementalCore LABELS rapido)
# the arrival by sea of a new game: its course, the dock's floor, the holograms' plane, the waves' sound
gb_test(incremental_arrival incremental_arrival_test.cpp POOL GBRenderTests LINK GB::Render IncrementalCore LABELS rapido)
# the day: its clock, the sun, the moon, the skies and the light by the hour
gb_test(incremental_day incremental_day_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
# the open order of the first stretch: works in any order, the pinned goal, the trade, the hito paid in wares, old saves
gb_test(incremental_paths incremental_paths_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
gb_test(incremental_hud incremental_hud_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
gb_test(incremental_telemetry incremental_telemetry_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
gb_test(incremental_hours incremental_hours_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
gb_test(incremental_skills incremental_skills_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
gb_test(incremental_elders incremental_elders_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
gb_test(incremental_clay incremental_clay_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
gb_test(incremental_village incremental_village_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
gb_test(incremental_carpentry incremental_carpentry_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido)
gb_test(incremental_walk_ragged incremental_walk_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido ARGS ragged)
gb_test(incremental_data_real incremental_data_test.cpp POOL GBRenderTests LINK GB::Render IncrementalCore LABELS rapido ARGS real)
gb_test(incremental_loop_real incremental_loop_test.cpp POOL GBRenderTests LINK IncrementalCore LABELS rapido ARGS real)
endif()
gb_test_write_pool_mains()   # (after the last gb_test of a pool)

# Build speed (T50). Every test executable is a few .cpp files, so instead of one precompiled header each (that would cost as much as it saves) they all
# reuse the one of GBTestPch: the standard library and glm, the same lists as the engine. GBTestPch only needs GB::Core (the glm include
# directory), so it builds while GB_Sim does, and it has no compile definitions: the tests may add theirs (GB_ASSETS_DIR...) on top.
get_property(gb_test_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/test_pch.cpp CONTENT "// The precompiled header of the tests (tests/CMakeLists.txt)\n")
add_library(GBTestPch OBJECT ${CMAKE_CURRENT_BINARY_DIR}/test_pch.cpp)
target_link_libraries(GBTestPch PRIVATE GB::Core)
target_precompile_headers(GBTestPch PRIVATE ${GB_PCH_STD} ${GB_PCH_GLM})
foreach(gb_test IN LISTS gb_test_targets)
    target_precompile_headers(${gb_test} REUSE_FROM GBTestPch)
endforeach()
gb_parallel_compile(GBTestPch ${gb_test_targets})   # /MP (MSVC only)
# (A test added after this point, as a block of its own, sets its own REUSE_FROM GBTestPch: the loop above only saw the targets before it.)

# T40: the reference scene of the render plan (PLAN_RENDER E1): a village at 7 h, 12 h, 18:30 and 22 h, in rain and in snow, compared with
# tests/golden/images/reference. GB_REFERENCE_BENCH=1 GBReferenceSceneTests measures its cost per pass at 1080p instead (not in ctest).
add_executable(GBReferenceSceneTests reference_scene_test.cpp)
target_link_libraries(GBReferenceSceneTests PRIVATE GB::GB)
target_compile_definitions(GBReferenceSceneTests PRIVATE GB_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden" GB_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
                           GB_PACKS_DIR="${CMAKE_SOURCE_DIR}/packs/full")
target_precompile_headers(GBReferenceSceneTests REUSE_FROM GBTestPch)
gb_parallel_compile(GBReferenceSceneTests)
add_test(NAME reference_scene COMMAND GBReferenceSceneTests)
set_tests_properties(reference_scene PROPERTIES SKIP_RETURN_CODE 77 LABELS "imagen;gl")

# T25: the render frontend on the null RHI backend (no window, no GL context): the passes, the culling, the instanced draws and the order
# of the translucent objects, read from the null device's command log. An executable of its own (this block is after the pools' main()).
gb_test(rhi rhi_test.cpp EXE GBRhiTests LINK GB::Render LABELS rapido)
target_precompile_headers(GBRhiTests REUSE_FROM GBTestPch)
gb_parallel_compile(GBRhiTests)
# T71/T65: the RHI's API of M1 on the null backend, linked with GB_RHI alone (no GL, no GB_Render): that it links is part of the test.
gb_test(rhi_api rhi_api_test.cpp EXE GBRhiApiTests LINK GB::RHI LABELS rapido)

# T84: a saved game keeps its world's terrain graph whole and reopens the same world after the library's graph changed (docs/GUARDADO.md,
# docs/GRAFO_TERRENO.md 12.7). An executable of its own (this block is after the pools' main()).
gb_test(world_graph_save world_graph_save_test.cpp EXE GBWorldGraphSaveTests LINK GB::Sim LABELS rapido)
target_precompile_headers(GBWorldGraphSaveTests REUSE_FROM GBTestPch)
gb_parallel_compile(GBWorldGraphSaveTests)
# T28: the rocks of the world from data (documentation/02_tecnico/motor/ROCAS.md): the placements of generators 1-4 unchanged (a hash measured
# before the refactor), the recipes, formations and kits of assets/data/rocks.json, and a terrain graph picking rocks by id. Headless.
gb_test(rocks rocks_test.cpp EXE GBRocksTests LINK GB::Sim LABELS rapido DEFS "GB_ROCKS_DATA=\"${CMAKE_SOURCE_DIR}/assets/data\"")
target_precompile_headers(GBRocksTests REUSE_FROM GBTestPch)
# T53, T66: EntityWorld::Clear starts the ids again at 1 and changes the structure stamp; a move restamps both sides. Headless; an executable of its own (this block is after the pools' main()).
gb_test(entity_world entity_world_test.cpp EXE GBEntityWorldTests LINK GB::Sim LABELS rapido)
