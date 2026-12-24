#pragma once

#include <string_view>

namespace av::reload {
// Zero-based S0 gun keyframes. The game clock and the two animation tracks
// share one phase, even when FP and GN were exported at different frame rates.
// End is the later hand/gun settling time in gun frames (0.15 cm, 0.5 degrees).
// Leave the two Outlaw markers on their original clock: the empty tail is one frame.
struct Timing {
    int seat, active_end, last;
    int second{}; // second barrel of an empty Outlaw
};

// A shell cycle includes the hand returning for the next round. The last cycle
// uses that same time to close the action instead.
inline constexpr double shell_interval = .5;
inline constexpr double shell_seat = .3125; // Marshal starts the insertion before the loop boundary.
inline constexpr double first_shell(std::string_view id) { return id == "bucky" ? shell_interval : shell_seat; }

constexpr Timing timing(std::string_view id, bool empty = false)
{
    if (id == "outlaw") return empty ? Timing{170, 250, 250, 171} : Timing{86, 161, 161};
    if (id == "marshal") return {33, 140, 140};
    if (id == "bucky") return {30, 130, 130};
    if (id == "warden") return {80, 189, 228}; // Magazine_Extra becomes the seated magazine
    if (id == "vandal" || id == "default-vandal") return {81, 172, 176};
    if (id == "phantom") return {83, 172, 176};
    if (id == "bulldog") return {103, 174, 180};
    if (id == "guardian") return {79, 190, 190};
    if (id == "operator") return {118, 269, 270};
    if (id == "classic") return {56, 123, 127};
    if (id == "bandit") return {48, 146, 152};
    if (id == "ghost") return {48, 105, 152};
    if (id == "frenzy") return {65, 109, 110};
    if (id == "sheriff") return {61, 156, 156}; // speed loader
    if (id == "shorty") return {60, 160, 160};
    if (id == "spectre") return {66, 148, 150};
    if (id == "stinger") return {61, 149, 150};
    if (id == "judge") return {67, 155, 170};
    if (id == "ares") return {111, 245, 250};
    if (id == "odin") return {129, 356, 360}; // belt reaches the feed tray
    return {1, 1, 1};
}
}
