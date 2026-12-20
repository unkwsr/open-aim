add_executable(aimval_data_tool main.cpp)
target_link_libraries(aimval_data_tool PRIVATE av_player_settings av_core)
target_include_directories(aimval_data_tool PRIVATE ../../game/services)
