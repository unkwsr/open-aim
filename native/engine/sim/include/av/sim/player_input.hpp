#pragma once

#include <array>
#include <cstdint>

namespace av::sim {

struct ShotInput {
    std::uint16_t fraction = 0; // Fraction of this input tick in units of 1/65536.
};

struct PlayerInput {
    std::uint64_t tick = 0;
    std::uint32_t buttons = 0;
    std::array<std::int8_t, 2> moveAxes{}; // Forward, strafe, each from -127 to 127.
    std::uint16_t yaw = 0; // One full turn per 65536 units.
    std::int16_t pitch = 0; // Same angular units, signed.
    std::array<ShotInput, 4> shots{};
    std::uint8_t shotCount = 0;
};

} // namespace av::sim
