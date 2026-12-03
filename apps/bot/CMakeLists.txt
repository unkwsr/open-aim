find_package(Threads REQUIRED)
add_executable(aimval_bot main.cpp)
target_link_libraries(aimval_bot PRIVATE av_core av_sim av_net Threads::Threads)
