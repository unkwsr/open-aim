#pragma once
// kill-feed-v1: timing and names of the kill feed (kill_feed.hpp draws it). No ImGui, so the tests can run it.

#include <algorithm>
#include <cstddef>
#include <string>

namespace aimval::kill_feed {

inline constexpr double lifetime = 5.0;
inline constexpr double enter_seconds = .16, leave_seconds = .25;
inline constexpr std::size_t max_rows = 5;

inline float ease_out(double t)
{
    const auto u = static_cast<float>(1. - std::clamp(t, 0., 1.));
    return 1.f - u * u * u;
}

// Names a drill's author typed can be long: at most `limit` letters, then "...".
inline std::string short_name(const std::string& name, std::size_t limit = 16)
{
    std::size_t letters = 0, cut = 0;
    for (std::size_t i = 0; i < name.size(); ++i) {
        if ((static_cast<unsigned char>(name[i]) & 0xC0) == 0x80) continue; // inside a UTF-8 letter
        if (++letters == limit) cut = i;
        if (letters > limit) return name.substr(0, cut) + "...";
    }
    return name;
}

// 0..1: how much of its row height a kill still takes (rows below glide up as it leaves).
inline float presence(double age)
{
    return 1.f - ease_out((age - (lifetime - leave_seconds)) / leave_seconds);
}

} // namespace aimval::kill_feed
