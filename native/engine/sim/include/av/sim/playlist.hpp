#pragma once

#include "av/sim/drill_history.hpp"
#include <algorithm>
#include <filesystem>
#include <format>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace av::sim {

[[nodiscard]] inline double playlist_countdown_progress(double remaining_seconds)
{
    return std::clamp(remaining_seconds / 5.0, 0.0, 1.0);
}

[[nodiscard]] inline std::string playlist_plural(int count, std::string_view word)
{
    return std::format("{} {}{}", count, word, count == 1 ? "" : "s");
}

struct PlaylistItem {
    std::string code;
    int rounds = 1;
    bool operator==(const PlaylistItem&) const = default;
};

struct Playlist {
    std::string id;
    std::string name;
    std::vector<PlaylistItem> items;
    bool autoNext = true;
    bool shuffle = false;
    bool operator==(const Playlist&) const = default;
};

[[nodiscard]] std::vector<Playlist> load_playlists(const std::filesystem::path& file);
void save_playlists(const std::filesystem::path& file, const std::vector<Playlist>& playlists);
[[nodiscard]] std::string playlist_share_code(const Playlist& playlist);
[[nodiscard]] std::optional<Playlist> decode_playlist_share_code(std::string_view code);
[[nodiscard]] int playlist_minutes(const Playlist& playlist);
[[nodiscard]] std::optional<double> playlist_best(const std::vector<DrillHistory::RunSummary>& runs,
                                                  const std::vector<std::string>& codes, bool timed);
[[nodiscard]] std::vector<PlaylistItem> playlist_queue(const Playlist& playlist, std::mt19937& random);
[[nodiscard]] bool playlist_advance(const std::vector<PlaylistItem>& queue, std::size_t& index, int& round);

} // namespace av::sim
