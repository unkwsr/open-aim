#pragma once

#include "av/sim/drill_history.hpp"
#include "av/sim/lobby_data.hpp"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace aimval {

// Returns %APPDATA%/AimVal/lobby-cache (or AIMVAL_LOBBY_CACHE override for isolated tests).
[[nodiscard]] std::filesystem::path lobby_cache_dir();

// Renders the flat drill plan (desaturated minimap or arena blocks, patrol lines, bot dots, player chevron).
// Returns virtual RmlUi path under "lobby-cache/...".
[[nodiscard]] std::string ensure_drill_plan_png(
    const std::filesystem::path& cache_dir,
    const std::filesystem::path& data_root,
    const av::sim::DrillPlan& plan,
    std::string_view code,
    bool whole_map);

// Renders the last-N runs polyline chart to PNG (520x320 @ 2x -> 1040x640).
[[nodiscard]] std::string ensure_stats_chart_png(
    const std::filesystem::path& cache_dir,
    std::string_view code,
    const std::vector<av::sim::DrillHistory::RunSummary>& runs,
    bool timed,
    double best_value);

// Renders left-sidebar banner art (480x168) with left dark fade, bottom diagonal cut and accent underline.
[[nodiscard]] std::string ensure_banner_png(
    const std::filesystem::path& cache_dir,
    const std::filesystem::path& data_root,
    std::string_view map_id);

// Renders a 72x72 map icon (minimap alpha tint or drawn diamond/bars/bolt/swords/target/plus/list).
[[nodiscard]] std::string ensure_map_icon_png(
    const std::filesystem::path& cache_dir,
    const std::filesystem::path& data_root,
    std::string_view map_id,
    bool red_tint = false);

// Renders one slanted map-picker strip backdrop (480x64) clipped on the right along the picker slant.
[[nodiscard]] std::string ensure_picker_strip_png(
    const std::filesystem::path& cache_dir,
    const std::filesystem::path& data_root,
    std::string_view map_id,
    int row_index,
    int total_rows,
    bool active);

// Renders the full-stage picker scene backdrop (1440x1016): map cover + agent portrait + bottom gradient.
[[nodiscard]] std::string ensure_picker_scene_png(
    const std::filesystem::path& cache_dir,
    const std::filesystem::path& data_root,
    std::string_view map_id);

// Renders the 240x1016 diagonal red slash overlay separating the slanted picker from the scene.
[[nodiscard]] std::string ensure_picker_slash_png(const std::filesystem::path& cache_dir);

// Renders the 480x58 slanted header strip for "Pick a map".
[[nodiscard]] std::string ensure_picker_head_png(const std::filesystem::path& cache_dir);

// Renders crisp 32x32 UI tool icons (full, fav, stats, rename, search, close, go, chev-down, chev-up).
[[nodiscard]] std::string ensure_tool_icon_png(
    const std::filesystem::path& cache_dir,
    std::string_view name,
    bool active = false);

} // namespace aimval
