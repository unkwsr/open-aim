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
target_include_directories(av_net PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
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
target_link_libraries(av_net PUBLIC av_sim PRIVATE OpenSSL::Crypto)
if(WIN32)
    target_link_libraries(av_net PRIVATE ws2_32)
endif()
