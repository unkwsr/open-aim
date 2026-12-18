add_executable(aimval_import main.cpp sources.cpp map_ao.cpp)
target_sources(aimval_import PRIVATE agent_sources.cpp skin_plan.cpp)
target_link_libraries(aimval_import PRIVATE av_assets av_core av_platform av_render)
# baked-map-ao-v1: map_ao.cpp decodes BC cutout alpha with basisu.
target_link_libraries(aimval_import PRIVATE basisu::basisu_encoder)
target_link_libraries(aimval_import PRIVATE av_audio)
