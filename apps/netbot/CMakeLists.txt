find_package(Threads REQUIRED)
add_executable(aimval_netbot main.cpp network_simulator.cpp)
target_link_libraries(aimval_netbot PRIVATE av_net av_core Threads::Threads)
