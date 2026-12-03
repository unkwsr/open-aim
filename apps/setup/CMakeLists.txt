add_executable(AimValSetup WIN32 main.cpp)
target_sources(AimValSetup PRIVATE ../common/aimval.rc)
target_link_libraries(AimValSetup PRIVATE av_distribution)
set_property(TARGET AimValSetup PROPERTY MSVC_RUNTIME_LIBRARY
    "MultiThreaded$<$<CONFIG:Debug>:Debug>")
