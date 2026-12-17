#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace av {

enum class LogLevel { debug, info, warning, error };

// Opens or replaces the log file in append mode. Returns false if it cannot be opened.
bool set_log_file(const std::filesystem::path& path);
void log(LogLevel level, std::string_view message);
void set_capture_log_errors(bool enabled);
std::vector<std::string> captured_log_errors();

}
