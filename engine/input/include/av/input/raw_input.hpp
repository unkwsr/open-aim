#pragma once

#include "av/platform/window.hpp"

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace av {

struct KeyEdge {
    unsigned key;
    bool down;
    std::int64_t qpc;
};

struct InputSample {
    std::int64_t dx{};
    std::int64_t dy{};
    std::vector<KeyEdge> edges;
};

class RawInput {
public:
    explicit RawInput(const Window* window) : window_(window) {}
    ~RawInput();
    RawInput(const RawInput&) = delete;
    RawInput& operator=(const RawInput&) = delete;

    const InputSample& drain(bool capture);
    void begin_sample();
    void consume(std::span<const std::byte> bytes, unsigned count, std::int64_t qpc);

    [[nodiscard]] const InputSample& sample() const noexcept { return sample_; }

private:
    void set_capture(bool capture);
    void edge(unsigned key, bool down, std::int64_t qpc);

    const Window* window_;
    std::bitset<256> held_;
    InputSample sample_;
    alignas(RAWINPUT) std::array<std::byte, 64 * 1024> buffer_{};
    RECT clip_{};
    unsigned hidden_{};
    bool captured_{};
};

class ViewAngles {
public:
    void apply_look(const InputSample& sample, double degrees_per_count, double pitch_limit,
                    double zoom = 1, bool invert = false);
    double yaw{};
    double pitch{};

private:
    double yaw_error_{};
    double pitch_error_{};
};

}
