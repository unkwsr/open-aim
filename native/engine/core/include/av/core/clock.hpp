#pragma once

#include <cstdint>

namespace av {

// Nanoseconds from a process-local origin.
[[nodiscard]] std::uint64_t monotonic_ns() noexcept;

}
