if(NOT WIN32)
    set(OPENSSL_USE_STATIC_LIBS TRUE)
endif()
find_package(OpenSSL REQUIRED COMPONENTS Crypto)
set(map_catalog_file "${PROJECT_SOURCE_DIR}/tools/server/map-catalog.json")
set(upstream_lock_file "${PROJECT_SOURCE_DIR}/upstream.lock.json")
set(movement_rules_file "${PROJECT_SOURCE_DIR}/data/rulesets/upstream.json")
set(movement_overrides_file "${PROJECT_SOURCE_DIR}/data/rulesets/valorant.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${map_catalog_file}" "${upstream_lock_file}" "${movement_rules_file}"
    "${movement_overrides_file}")
file(READ "${map_catalog_file}" map_catalog)
file(READ "${upstream_lock_file}" upstream_lock)
file(READ "${movement_rules_file}" movement_rules)
file(READ "${movement_overrides_file}" movement_overrides)
string(JSON map_commit GET "${map_catalog}" commit)
string(JSON upstream_commit GET "${upstream_lock}" commit)
if(NOT map_commit STREQUAL upstream_commit)
    message(FATAL_ERROR "Refresh the server map catalog using tools/server/generate-map-catalog.mjs")
endif()
string(REPLACE "\n" "\n)AimValJson\"\nR\"AimValJson(" map_catalog "${map_catalog}")
configure_file(map_data.hpp.in map_data.hpp @ONLY)
find_program(CARGO_EXECUTABLE cargo REQUIRED)
set(av_net_codec_manifest "${PROJECT_SOURCE_DIR}/rust/av_net_codec/Cargo.toml")
set(av_net_codec_target_dir "${PROJECT_SOURCE_DIR}/rust/av_net_codec/target")
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    set(av_net_codec_profile "release")
    set(av_net_codec_cargo_flags --release)
else()
    set(av_net_codec_profile "debug")
    set(av_net_codec_cargo_flags)
endif()
if(WIN32)
    set(av_net_codec_lib "${av_net_codec_target_dir}/${av_net_codec_profile}/av_net_codec.lib")
else()
    set(av_net_codec_lib "${av_net_codec_target_dir}/${av_net_codec_profile}/libav_net_codec.a")
endif()
file(GLOB_RECURSE av_net_codec_sources CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/rust/av_net_codec/src/*.rs"
    "${PROJECT_SOURCE_DIR}/rust/av_net_codec/Cargo.toml"
    "${PROJECT_SOURCE_DIR}/rust/av_net_codec/include/av_net_codec.h"
)
add_custom_command(
    OUTPUT "${av_net_codec_lib}"
    COMMAND "${CARGO_EXECUTABLE}" build --manifest-path "${av_net_codec_manifest}" ${av_net_codec_cargo_flags}
    DEPENDS ${av_net_codec_sources}
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/rust/av_net_codec"
    COMMENT "Building Rust av_net_codec (${av_net_codec_profile})"
)
add_custom_target(av_net_codec_build DEPENDS "${av_net_codec_lib}")
add_library(av_net_codec STATIC IMPORTED GLOBAL)
set_target_properties(av_net_codec PROPERTIES IMPORTED_LOCATION "${av_net_codec_lib}")
add_dependencies(av_net_codec av_net_codec_build)

target_include_directories(av_net PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}"
    "${PROJECT_SOURCE_DIR}/rust/av_net_codec/include"
)
target_sources(av_net PRIVATE
    src/client.cpp
    src/combat_loadout.cpp
    src/duel_bot.cpp
    src/duel_setup.cpp
    src/duels.cpp
    src/events.cpp
    src/map_assets.cpp
    src/moves.cpp
    src/rewind.cpp
    src/rooms.cpp
    src/simulation.cpp
    src/snapshots.cpp
    src/transport.cpp
    src/udp_socket.cpp
)
target_link_libraries(av_net PUBLIC av_sim PRIVATE OpenSSL::Crypto av_net_codec)
if(WIN32)
    target_link_libraries(av_net PRIVATE ws2_32 bcrypt userenv ntdll synchronization)
else()
    target_link_libraries(av_net PRIVATE pthread dl m)
endif()
