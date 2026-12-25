cmake_minimum_required(VERSION 3.25)
project(AimVal LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    # /fp:precise is the MSVC default and does not contract a * b + c into FMA.
    add_compile_options(/utf-8 /fp:precise)
    # hang-watch-v1: release builds keep symbols (aimval.pdb) so hang reports name functions.
    add_compile_options($<$<CONFIG:Release>:/Z7>)
    add_link_options($<$<CONFIG:Release>:/DEBUG:FULL> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>)
else()
    # Replays must match bit for bit between the Windows client and the Linux server.
    add_compile_options(-ffp-contract=off)
endif()

option(AIMVAL_HEADLESS "Build only core and simulation" OFF)

function(aimval_module name directory)
    add_library(av_${name} STATIC "${directory}/src/module.cpp")
    target_include_directories(av_${name} PUBLIC "${directory}/include")
    if(ARGN)
        target_link_libraries(av_${name} PRIVATE ${ARGN})
    endif()
endfunction()

find_package(fastgltf CONFIG REQUIRED)
find_package(meshoptimizer CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(simdjson CONFIG REQUIRED)
find_package(unofficial-sqlite3 CONFIG REQUIRED)

add_library(av_core STATIC
    engine/core/src/assert.cpp
    engine/core/src/clock.cpp
    engine/core/src/file_layers.cpp
    engine/core/src/glb.cpp
    engine/core/src/json.cpp
    engine/core/src/log.cpp
    engine/core/src/rng.cpp
    engine/core/src/skin_levels.cpp
)
target_include_directories(av_core PUBLIC engine/core/include)
target_link_libraries(av_core PUBLIC glm::glm nlohmann_json::nlohmann_json simdjson::simdjson)
aimval_module(sim engine/sim av_core)
target_sources(av_sim PRIVATE
    engine/sim/src/collision.cpp
    engine/sim/src/map_collision.cpp
    engine/sim/src/route_planner.cpp
)
target_sources(av_sim PRIVATE engine/sim/src/movement.cpp engine/sim/src/movement_rules.cpp)
target_sources(av_sim PRIVATE
    engine/sim/src/weapons.cpp engine/sim/src/weapon_rules.cpp engine/sim/src/weapon_spray.cpp)
target_sources(av_sim PRIVATE engine/sim/src/hitscan.cpp engine/sim/src/projectile_world.cpp)
target_sources(av_sim PRIVATE engine/sim/src/drill_body.cpp engine/sim/src/raze_anim.cpp)
target_sources(av_sim PRIVATE engine/sim/src/abilities.cpp engine/sim/src/hush.cpp)
target_sources(av_sim PRIVATE
    engine/sim/src/drill_behavior.cpp
    engine/sim/src/drill_bot_effects.cpp
    engine/sim/src/drill_blocks.cpp
    engine/sim/src/drill_flash.cpp
    engine/sim/src/drill_ground.cpp
    engine/sim/src/drill_history.cpp
    engine/sim/src/drill_hunter.cpp
    engine/sim/src/lobby_data.cpp
    engine/sim/src/playlist.cpp
    engine/sim/src/drill_rank.cpp
    engine/sim/src/drill_round.cpp
    engine/sim/src/drill_shuffle.cpp
    engine/sim/src/drill_shooter.cpp
    engine/sim/src/drill_spawn.cpp
)
target_sources(av_sim PRIVATE engine/sim/src/terrain_art.cpp engine/sim/src/terrain_load.cpp)
target_link_libraries(av_sim PUBLIC glm::glm PRIVATE fastgltf::fastgltf meshoptimizer::meshoptimizer)
target_link_libraries(av_sim PRIVATE unofficial::sqlite3::sqlite3)
target_sources(av_sim PRIVATE
    engine/sim/src/scene_doc.cpp
    engine/sim/src/scene_doc_json.cpp
)
target_sources(av_sim PRIVATE
    engine/sim/src/studio_model.cpp
    engine/sim/src/studio_compile.cpp
    engine/sim/src/studio_copycat.cpp
    engine/sim/src/studio_export.cpp
)

if(NOT AIMVAL_HEADLESS)
    aimval_module(platform engine/platform av_core)
    aimval_module(input engine/input av_core)
    target_link_libraries(av_input PUBLIC av_platform PRIVATE comctl32)
    aimval_module(assets engine/assets av_core fastgltf::fastgltf meshoptimizer::meshoptimizer)
    find_package(basisu CONFIG REQUIRED)
    find_package(libavif CONFIG REQUIRED)
    find_package(Stb REQUIRED)
    find_path(MINIAUDIO_INCLUDE_DIR miniaudio.h REQUIRED)
    aimval_module(audio engine/audio)
    target_sources(av_audio PRIVATE engine/audio/src/mixer.cpp)
    target_sources(av_audio PRIVATE engine/audio/src/bank.cpp)
    target_include_directories(av_audio SYSTEM PRIVATE ${MINIAUDIO_INCLUDE_DIR} ${Stb_INCLUDE_DIR})
    target_link_libraries(av_audio PUBLIC av_core)
    find_package(WebP CONFIG REQUIRED)
    find_package(xxHash CONFIG REQUIRED)
    find_package(zstd CONFIG REQUIRED)
    find_program(CARGO_EXECUTABLE cargo REQUIRED)
    if(DEFINED ENV{CARGO_TARGET_DIR} AND NOT "$ENV{CARGO_TARGET_DIR}" STREQUAL "")
        set(AV_RUST_TARGET_DIR "$ENV{CARGO_TARGET_DIR}")
    else()
        set(AV_RUST_TARGET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/rust/target")
    endif()
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(AV_RUST_PROFILE "debug")
        set(AV_RUST_CARGO_FLAGS "")
    else()
        set(AV_RUST_PROFILE "release")
        set(AV_RUST_CARGO_FLAGS "--release")
    endif()
    if(WIN32)
        set(AV_PACK_RUST_LIB "${AV_RUST_TARGET_DIR}/${AV_RUST_PROFILE}/av_pack.lib")
    else()
        set(AV_PACK_RUST_LIB "${AV_RUST_TARGET_DIR}/${AV_RUST_PROFILE}/libav_pack.a")
    endif()
    file(GLOB_RECURSE AV_PACK_RUST_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/rust/Cargo.toml"
        "${CMAKE_CURRENT_SOURCE_DIR}/rust/Cargo.lock"
        "${CMAKE_CURRENT_SOURCE_DIR}/rust/av_pack/Cargo.toml"
        "${CMAKE_CURRENT_SOURCE_DIR}/rust/av_pack/src/*.rs"
        "${CMAKE_CURRENT_SOURCE_DIR}/rust/av_pack/include/*.h"
    )
    add_custom_command(
        OUTPUT "${AV_PACK_RUST_LIB}"
        COMMAND "${CARGO_EXECUTABLE}" build --manifest-path "${CMAKE_CURRENT_SOURCE_DIR}/rust/Cargo.toml" -p av_pack ${AV_RUST_CARGO_FLAGS}
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/rust"
        DEPENDS ${AV_PACK_RUST_SOURCES}
        COMMENT "Building Rust static library av_pack (${AV_RUST_PROFILE})"
        VERBATIM
    )
    add_custom_target(av_pack_rs_build DEPENDS "${AV_PACK_RUST_LIB}")
    add_library(av_pack_rs STATIC IMPORTED GLOBAL)
    set_target_properties(av_pack_rs PROPERTIES IMPORTED_LOCATION "${AV_PACK_RUST_LIB}")
    add_dependencies(av_pack_rs av_pack_rs_build)
    target_sources(av_assets PRIVATE
        engine/assets/src/basis.cpp
        engine/assets/src/gltf.cpp
        engine/assets/src/image.cpp
        engine/assets/src/mips.cpp
        engine/assets/src/pack.cpp
        engine/assets/src/scene.cpp
        engine/assets/src/squeeze.cpp
    )
    target_include_directories(av_assets PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/rust/av_pack/include")
    target_include_directories(av_assets SYSTEM PRIVATE ${Stb_INCLUDE_DIR})
    target_link_libraries(av_assets PRIVATE basisu::basisu_encoder avif
        WebP::webpdecoder xxHash::xxhash zstd::libzstd av_pack_rs
    )
    if(WIN32)
        target_link_libraries(av_assets PRIVATE kernel32 ntdll userenv ws2_32 dbghelp synchronization)
    endif()
    aimval_module(render engine/render av_assets av_platform av_core)
    target_sources(av_render PRIVATE
        engine/render/agents/agent_data.cpp
        engine/render/agents/agent_motion.cpp
        engine/render/agents/agent_renderer.cpp
        engine/render/agents/kayo_face.cpp
        engine/render/agents/kayo_tints.cpp
        engine/render/src/map_data.cpp
        engine/render/src/map_pvs.cpp
        engine/render/src/map_samples.cpp
        engine/render/src/static_map.cpp
        engine/render/src/map_vfx.cpp
        engine/render/src/scene_target.cpp
        engine/render/src/shader_cache.cpp
        engine/render/viewmodel/rig.cpp
        engine/render/viewmodel/fpgraph.cpp
        engine/render/viewmodel/stock_clips.cpp
        engine/render/viewmodel/procedural.cpp
        engine/render/viewmodel/naru_kami_fx.cpp
        engine/render/viewmodel/vandal_fx.cpp
        engine/render/viewmodel/kogitsune_sim.cpp
        engine/render/viewmodel/reaver_fx.cpp
        engine/render/viewmodel/viewmodel.cpp
        engine/render/viewmodel/headhunter_sight.cpp
        engine/render/viewmodel/reflex_sight.cpp
        engine/render/viewmodel/muzzle.cpp
        engine/render/viewmodel/glow.cpp
        engine/render/viewmodel/game_shader.cpp
        engine/render/vfx/descriptor.cpp
        engine/render/vfx/particles.cpp
        engine/render/vfx/system.cpp
        engine/render/finisher/finisher.cpp
        engine/render/crosshair.cpp
    )
    target_include_directories(av_render PUBLIC engine/render)
    target_link_libraries(av_render PRIVATE d3d11 dxgi d3dcompiler xxHash::xxhash)
    aimval_module(latency engine/latency av_render av_core)
    add_subdirectory(engine/latency)
    aimval_module(ui engine/ui av_render av_input av_core)
    find_package(RmlUi CONFIG REQUIRED)
    target_sources(av_ui PRIVATE engine/ui/src/rml_context.cpp engine/ui/src/rml_d3d11.cpp)
    target_compile_definitions(av_ui PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(av_ui PUBLIC RmlUi::RmlUi PRIVATE av_assets d3d11 d3dcompiler)
    aimval_module(game game av_sim av_ui av_render av_audio av_input av_assets av_core)

    add_subdirectory(apps/installer_common)
    if(AIMVAL_KEEP_LAUNCHER)
        add_subdirectory(apps/launcher EXCLUDE_FROM_ALL)
    else()
        add_subdirectory(apps/launcher)
    endif()
    if(AIMVAL_KEEP_SETUP)
        add_subdirectory(apps/setup EXCLUDE_FROM_ALL)
    else()
        add_subdirectory(apps/setup)
    endif()
    add_subdirectory(apps/client)
    add_subdirectory(apps/import)
    add_subdirectory(apps/data_tool)
endif()

enable_testing()
add_subdirectory(apps/tests)
