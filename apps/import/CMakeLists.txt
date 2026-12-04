add_executable(aimval_import main.cpp sources.cpp)
target_sources(aimval_import PRIVATE agent_sources.cpp skin_plan.cpp)
target_link_libraries(aimval_import PRIVATE av_assets av_core av_platform)
target_link_libraries(aimval_import PRIVATE av_audio)
