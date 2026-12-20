include(FetchContent)
set(nvapi_commit 51e5aae4bc40c3ccd3fb7d4dfd94256e7bfc496e)
FetchContent_Declare(nvapi
    URL "https://codeload.github.com/NVIDIA/nvapi/tar.gz/${nvapi_commit}"
    URL_HASH SHA256=8231f0c4ddd2473e34d891bc4a627f02cb7d01a43c5e69ed8670c85e00a89cdc
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(nvapi)

target_include_directories(av_latency PRIVATE "${nvapi_SOURCE_DIR}")
target_link_libraries(av_latency PRIVATE "${nvapi_SOURCE_DIR}/amd64/nvapi64.lib")
