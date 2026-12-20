enable_language(C)
include(FetchContent)
FetchContent_Declare(monocypher
    GIT_REPOSITORY https://github.com/LoupVaillant/Monocypher.git
    GIT_TAG 0d85f98c9d9b0227e42cf795cb527dff372b40a4
    SOURCE_SUBDIR aimval-unused
)
FetchContent_MakeAvailable(monocypher)

set(AIMVAL_TEST_PUBLIC_KEY "" CACHE STRING "Test-only Ed25519 public key in hex")
if(AIMVAL_TEST_PUBLIC_KEY)
    string(LENGTH "${AIMVAL_TEST_PUBLIC_KEY}" key_length)
    if(NOT key_length EQUAL 64 OR NOT AIMVAL_TEST_PUBLIC_KEY MATCHES "^[0-9a-f]+$")
        message(FATAL_ERROR "AIMVAL_TEST_PUBLIC_KEY must be 64 lowercase hex digits")
    endif()
endif()

add_library(av_distribution STATIC distribution.cpp entry.cpp window.cpp)
set_property(TARGET av_distribution PROPERTY MSVC_RUNTIME_LIBRARY
    "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_compile_definitions(av_distribution PRIVATE UNICODE _UNICODE)
target_link_libraries(av_distribution PUBLIC av_installer_common
    PRIVATE av_platform nlohmann_json::nlohmann_json ole32 shell32 advapi32 uuid comctl32 dwmapi
    user32 gdi32)
if(AIMVAL_TEST_PUBLIC_KEY)
    set(AIMVAL_LOCAL_REVISION "0" CACHE STRING "Local distribution build revision")
    target_compile_definitions(av_distribution PRIVATE AIMVAL_DISTRIBUTION_TEST
        AIMVAL_LOCAL_REVISION="${AIMVAL_LOCAL_REVISION}"
        AIMVAL_TEST_INSTALL_ROOT=L"${PROJECT_SOURCE_DIR}/build/tmp/install-test")
endif()

add_library(av_installer_common STATIC
    download.cpp
    files.cpp
    manifest.cpp
    protocol.cpp
    "${monocypher_SOURCE_DIR}/src/monocypher.c"
    "${monocypher_SOURCE_DIR}/src/optional/monocypher-ed25519.c"
)
set_property(TARGET av_installer_common PROPERTY MSVC_RUNTIME_LIBRARY
    "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_include_directories(av_installer_common PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    PRIVATE "${monocypher_SOURCE_DIR}/src" "${monocypher_SOURCE_DIR}/src/optional")
target_link_libraries(av_installer_common PRIVATE bcrypt winhttp nlohmann_json::nlohmann_json)
if(AIMVAL_TEST_PUBLIC_KEY)
    target_compile_definitions(av_installer_common PRIVATE
        AIMVAL_TEST_PUBLIC_KEY="${AIMVAL_TEST_PUBLIC_KEY}")
endif()
