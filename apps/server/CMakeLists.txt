add_subdirectory(${PROJECT_SOURCE_DIR}/engine/net ${PROJECT_BINARY_DIR}/engine/net)

set(AIMVAL_GIT_COMMIT "" CACHE STRING "Commit embedded in archive builds")
set(server_commit "${AIMVAL_GIT_COMMIT}")
if(NOT server_commit)
    find_package(Git QUIET)
    if(Git_FOUND)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
            WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
            OUTPUT_VARIABLE server_commit
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
        # Reconfigure when HEAD moves, including from a linked worktree.
        foreach(ref HEAD --symbolic-full-name)
            if(ref STREQUAL "HEAD")
                set(git_ref HEAD)
            else()
                execute_process(
                    COMMAND "${GIT_EXECUTABLE}" symbolic-ref -q HEAD
                    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
                    OUTPUT_VARIABLE git_ref
                    OUTPUT_STRIP_TRAILING_WHITESPACE
                )
            endif()
            if(git_ref)
                execute_process(
                    COMMAND "${GIT_EXECUTABLE}" rev-parse --git-path "${git_ref}"
                    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
                    OUTPUT_VARIABLE git_path
                    OUTPUT_STRIP_TRAILING_WHITESPACE
                )
                if(NOT IS_ABSOLUTE "${git_path}")
                    set(git_path "${PROJECT_SOURCE_DIR}/${git_path}")
                endif()
                if(EXISTS "${git_path}")
                    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${git_path}")
                endif()
            endif()
        endforeach()
    endif()
endif()
if(NOT server_commit)
    set(server_commit "unknown")
endif()

file(READ "${PROJECT_SOURCE_DIR}/vcpkg.json" manifest)
string(JSON server_version GET "${manifest}" version-string)

find_package(Threads REQUIRED)
add_executable(aimval_server main.cpp console.cpp map_cache.cpp room_profile.cpp)
target_link_libraries(aimval_server PRIVATE av_core av_sim av_net Threads::Threads)
target_compile_definitions(aimval_server PRIVATE
    AV_SERVER_VERSION="${server_version}"
    AV_SERVER_COMMIT="${server_commit}"
)
