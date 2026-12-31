# one-window-setup-v1: openVaim.exe, the small start file of the version without Electron. Static runtime: it sits
# outside resources\native, where the C++ runtime DLLs are.
add_executable(openvaim_launcher WIN32 main.cpp ../common/utf8.manifest)
set_target_properties(openvaim_launcher PROPERTIES OUTPUT_NAME "openVaim")
set_property(TARGET openvaim_launcher PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_link_libraries(openvaim_launcher PRIVATE shell32 user32)
if(AIMVAL_BRAND_NAME)
    configure_file(../client/brand.rc.in "${CMAKE_CURRENT_BINARY_DIR}/brand.rc" @ONLY)
    target_sources(openvaim_launcher PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/brand.rc")
endif()
