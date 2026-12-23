#pragma once

#include <algorithm>

namespace av::agents {

// Compact TP_Reload finishes within the simulated reload, but its final grip is
// not the TP_Idle grip. Only ease that terminal pose discrepancy; never stretch
// the gameplay clock or shift the authored magazine/slide events.
[[nodiscard]] inline float bandit_reload_exit_weight(double remaining_seconds)
{
    constexpr double duration = .085;
    const auto u = static_cast<float>(std::clamp(remaining_seconds / duration, 0., 1.));
    return u * u * (3.f - 2.f * u);
}

}
