#include "av/core/log.hpp"

#include <cstdio>
#include <fstream>
#include <mutex>
#include <string>
#include <utility>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace av {
namespace {

std::mutex log_mutex;
std::ofstream log_file;

std::string_view level_name(LogLevel level)
{
    switch (level) {
    case LogLevel::debug: return "debug";
    case LogLevel::info: return "info";
    case LogLevel::warning: return "warning";
    case LogLevel::error: return "error";
    }
    return "unknown";
}

}

bool set_log_file(const std::filesystem::path& path)
{
    std::scoped_lock lock(log_mutex);
    std::ofstream file(path, std::ios::binary | std::ios::app);
    if (!file) {
        return false;
    }
    log_file = std::move(file);
    return true;
}

void log(LogLevel level, std::string_view message)
{
    std::string line("[");
    line += level_name(level);
    line += "] ";
    line += message;
    line += '\n';

    std::scoped_lock lock(log_mutex);
    if (log_file.is_open()) {
        log_file << line << std::flush;
    }
#ifdef _WIN32
    OutputDebugStringA(line.c_str());
#else
    std::fwrite(line.data(), 1, line.size(), stderr);
#endif
}

}
