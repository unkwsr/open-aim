#pragma once

#include <cstdint>

namespace av {

// Kill sounds and most kill banners share one stage: the round's kill count wrapped to 1..5, so
// kill 5 plays the ace sound and banner, kill 6 starts over at stage 1 and kill 10 is the
// ace again. 0 (no count) reads as the first kill.
inline constexpr unsigned kill_stage_count = 5;

[[nodiscard]] constexpr unsigned kill_stage(std::uint64_t kill_count) noexcept
{
    return kill_count == 0 ? 1u
                           : static_cast<unsigned>((kill_count - 1) % kill_stage_count) + 1u;
}

// The banner look of a kill. VALORANT's banner widget shows look n for the n-th kill of a round;
// most banners have one look and count to five here, some have a sixth or seventh. A round there
// ends, a drill does not, so the count starts over after the last look. This is the one place
// that decides which look a kill gets.
[[nodiscard]] constexpr unsigned kill_look(std::uint64_t kill_count, unsigned looks) noexcept
{
    return looks <= kill_stage_count ? kill_stage(kill_count)
        : kill_count == 0 ? 1u : static_cast<unsigned>((kill_count - 1) % looks) + 1u;
}

// Kill sounds end at the fifth: later looks keep the ace sound.
[[nodiscard]] constexpr unsigned kill_look_sound(unsigned look) noexcept
{
    return look > kill_stage_count ? kill_stage_count : look ? look : 1u;
}

} // namespace av
