#pragma once

#include <filesystem>

namespace aimval {

struct Options;
struct Settings;
void run_map_offscreen(const Options& options, const Settings& settings,
                       const std::filesystem::path& root);

}
