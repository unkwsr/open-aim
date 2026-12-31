add_executable(aimval WIN32 main.cpp frame_loop.cpp host_link.cpp host_settings.cpp hang_watch.cpp)
# capture-mirror-v1: the round inside the menu window, for Discord and recorders.
target_sources(aimval PRIVATE capture_mirror.cpp)
# aimval-engine-rename (17 Dec 2026): the file is aimval-engine.exe; the build target stays "aimval".
set_target_properties(aimval PROPERTIES OUTPUT_NAME "aimval-engine")
# utf8-paths-v1: game folders with non-English letters.
target_sources(aimval PRIVATE ../common/utf8.manifest)
# Antigravity request (user OK 8 Dec night): the crosshair decoder is its own TU.
target_sources(aimval PRIVATE host_settings_crosshair.cpp)
target_compile_definitions(aimval PRIVATE AIMVAL_HOST_SETTINGS_CROSSHAIR_LINKED)
# Round-only mode inside the host game: its name and icon instead of AimVal's (Task Manager).
set(AIMVAL_BRAND_NAME "" CACHE STRING "Host game name for the exe description (empty = AimVal)")
set(AIMVAL_BRAND_ICON "" CACHE FILEPATH "Host game .ico used with AIMVAL_BRAND_NAME")
# openvaim-icon-v1 (31 Dec 2026): openVaim's name and icon unless another brand is given.
if(NOT AIMVAL_BRAND_NAME)
    set(AIMVAL_BRAND_NAME "openVaim")
    set(AIMVAL_BRAND_ICON "${CMAKE_CURRENT_SOURCE_DIR}/../common/openvaim.ico")
endif()
set(AIMVAL_BRAND_VERSION "1.0.0" CACHE STRING "Host game version (x.y.z) for the exe properties")
if(AIMVAL_BRAND_NAME)
    if(NOT AIMVAL_BRAND_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
        message(FATAL_ERROR "AIMVAL_BRAND_VERSION must look like 1.6.2")
    endif()
    string(REPLACE "." "," AIMVAL_BRAND_VERSION_COMMAS "${AIMVAL_BRAND_VERSION}")
    if(NOT EXISTS "${AIMVAL_BRAND_ICON}")
        message(FATAL_ERROR "AIMVAL_BRAND_NAME needs AIMVAL_BRAND_ICON (an existing .ico)")
    endif()
    file(TO_CMAKE_PATH "${AIMVAL_BRAND_ICON}" AIMVAL_BRAND_ICON)
    configure_file(brand.rc.in "${CMAKE_CURRENT_BINARY_DIR}/brand.rc" @ONLY)
    target_sources(aimval PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/brand.rc")
else()
    target_sources(aimval PRIVATE ../common/aimval.rc)
endif()
target_sources(aimval PRIVATE map_session.cpp map_offscreen.cpp drill_session.cpp run_replay.cpp impact_emitters.cpp death_camera.cpp scene_script.cpp)
target_link_libraries(aimval PRIVATE av_core av_platform av_input av_latency av_render av_sim av_assets shell32)
target_sources(aimval PRIVATE drill_draw.cpp ability_world_fx.cpp agent_smoke.cpp)
target_sources(aimval PRIVATE kill_banner.cpp)
target_sources(aimval PRIVATE ingame_hud.cpp)
# screen-fx-v1 (brief 7): 2D ability screen effects.
target_sources(aimval PRIVATE ability_screen_fx.cpp)
# agent-world-fx-v1 (brief 8): Iso shield orb / bot shield and Raze satchel / rocket world effects.
target_sources(aimval PRIVATE agent_world_fx.cpp flash_fx.cpp raze_vfx.cpp bladestorm_vfx.cpp tourdeforce_vfx.cpp contrail_vfx.cpp iso_arena_vfx.cpp)
# studio-sky-native-v1: Autumn Field panorama behind Studio arenas.
target_sources(aimval PRIVATE studio_sky.cpp)
target_link_libraries(aimval PRIVATE av_assets)
target_sources(aimval PRIVATE drill_audio.cpp)
target_link_libraries(aimval PRIVATE av_audio)
target_sources(aimval PRIVATE loadout_rules.cpp)
target_link_libraries(aimval PRIVATE windowscodecs ole32 d3dcompiler)

find_package(imgui CONFIG REQUIRED)
target_sources(aimval PRIVATE overlay.cpp)
target_compile_definitions(aimval PRIVATE "$<$<CONFIG:Debug>:AV_DEV_OVERLAY>")
# native-ui-removed-v1: menus.cpp is only session state now; the engine's own screens are gone.
target_sources(aimval PRIVATE menus.cpp)
target_sources(aimval PRIVATE
    ../../game/screens/creator_map.cpp
    ../../game/screens/i18n.cpp
    ../../game/screens/ui_preferences.cpp
    ../../game/screens/collection_catalog.cpp
)
target_include_directories(aimval PRIVATE ../../game/screens .)
add_library(av_player_settings STATIC
    ../../game/services/player_settings.cpp ../../game/services/valorant_import.cpp
    ../../game/services/player_data.cpp
    ../../game/services/migration.cpp
    ../../game/services/updates.cpp)
target_include_directories(av_player_settings PUBLIC ../../game/services)
target_link_libraries(av_player_settings PUBLIC av_core)
target_link_libraries(av_player_settings PRIVATE unofficial::sqlite3::sqlite3 bcrypt av_platform)
target_link_libraries(aimval PRIVATE imgui::imgui av_player_settings comctl32 comdlg32)

set(AIMVAL_WV2_SDK "${PROJECT_SOURCE_DIR}/.tools/webview2/build/native")

# web-host-v1: the menus inside this program (web_host.hpp), used with --web-app.
if(EXISTS "${AIMVAL_WV2_SDK}/include/WebView2.h")
    target_sources(aimval PRIVATE web_host.cpp)
    target_include_directories(aimval PRIVATE "${AIMVAL_WV2_SDK}/include")
    target_link_libraries(aimval PRIVATE "${AIMVAL_WV2_SDK}/x64/WebView2LoaderStatic.lib" version ole32 shell32 urlmon wintrust crypt32)
    target_compile_definitions(aimval PRIVATE AIMVAL_WEB_HOST)
endif()

add_custom_target(aimval_data
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_SOURCE_DIR}/data"
        "$<TARGET_FILE_DIR:aimval>/data"
    VERBATIM
)
add_dependencies(aimval aimval_data)
