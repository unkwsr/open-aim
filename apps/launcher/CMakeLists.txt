add_executable(AimValLauncher WIN32 main.cpp)
target_sources(AimValLauncher PRIVATE ../common/aimval.rc)
target_link_libraries(AimValLauncher PRIVATE av_distribution)
set_property(TARGET AimValLauncher PROPERTY MSVC_RUNTIME_LIBRARY
    "MultiThreaded$<$<CONFIG:Debug>:Debug>")
