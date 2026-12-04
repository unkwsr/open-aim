#include "av/input/raw_input.hpp"

#include <doctest/doctest.h>

#include <array>
#include <random>

namespace {
unsigned clip_calls{};
bool mouse_clipped{};

BOOL WINAPI record_clip(const RECT* bounds)
{
    ++clip_calls;
    mouse_clipped = bounds != nullptr;
    return TRUE;
}
}

TEST_CASE("Raw input releases mouse clipping on focus loss and minimize")
{
    av::detail::MouseClip clip;
    const RECT bounds{0, 0, 128, 128};
    clip_calls = 0;
    clip.update(&bounds, record_clip);
    REQUIRE(mouse_clipped);
    clip.on_window_message(WM_ACTIVATE, WA_INACTIVE, record_clip);
    CHECK_FALSE(mouse_clipped);
    clip.update(&bounds, record_clip);
    REQUIRE(mouse_clipped);
    clip.on_window_message(WM_SIZE, SIZE_MINIMIZED, record_clip);
    CHECK_FALSE(mouse_clipped);
    CHECK(clip_calls == 4);
}

TEST_CASE("Buffered raw input preserves 64-bit counts and timestamped edges")
{
    // consume() needs no HWND. The lifetime here exercises only the decoder.
    const auto run = [](av::RawInput& input) {
        std::array<RAWINPUT, 4> records{};
        records[0].header = {RIM_TYPEMOUSE, sizeof(RAWINPUT)};
        records[0].data.mouse.lLastX = 2'000'000'000;
        records[0].data.mouse.lLastY = -1;
        records[0].data.mouse.usButtonFlags = RI_MOUSE_LEFT_BUTTON_DOWN;
        records[1] = records[0];
        records[2].header = {RIM_TYPEKEYBOARD, sizeof(RAWINPUT)};
        records[2].data.keyboard.VKey = 'W';
        records[3] = records[2];
        records[3].data.keyboard.Flags = RI_KEY_BREAK;

        input.begin_sample();
        const auto span = std::span{records};
        input.consume(std::as_bytes(span.first<3>()), 3, 100);
        input.consume(std::as_bytes(span.last<1>()), 1, 110);
        CHECK(input.sample().dx == 4'000'000'000LL);
        CHECK(input.sample().dy == -2);
        const auto& edges = input.sample().edges;
        REQUIRE(edges.size() == 3);
        CHECK(edges[0].key == VK_LBUTTON);
        CHECK(edges[0].down);
        CHECK(edges[0].qpc == 100);
        CHECK(edges[1].key == 'W');
        CHECK(edges[1].down);
        CHECK(edges[1].qpc == 100);
        CHECK(edges[2].key == 'W');
        CHECK_FALSE(edges[2].down);
        CHECK(edges[2].qpc == 110);
    };

    av::RawInput input(nullptr);
    run(input);
}

TEST_CASE("Valorant yaw retains fractional counts across sample batches")
{
    constexpr double sens = 0.15;
    constexpr double dpi = 1600;
    constexpr double degrees_per_count = 0.07 * sens;
    std::mt19937 random{42};
    std::uniform_int_distribution<int> counts{-1600, 1600};
    std::int64_t total = 0;
    av::ViewAngles view;
    for (int i = 0; i < 10'000; ++i) {
        av::InputSample sample;
        sample.dx = counts(random);
        total += sample.dx;
        view.apply_look(sample, degrees_per_count, 89.9);
    }
    const double inches = static_cast<double>(total) / dpi;
    CHECK(std::abs(view.yaw + inches * dpi * degrees_per_count) < 1e-9);
}
