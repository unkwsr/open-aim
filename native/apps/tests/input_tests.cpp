#include "av/input/raw_input.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <random>
#include <span>
#include <thread>
#include <vector>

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

TEST_CASE("The shop consumes the first Escape even when taps finish between frames")
{
    av::WindowKeyPresses escape{VK_ESCAPE};
    escape.observe(WM_KEYDOWN, VK_ESCAPE, 1);
    escape.observe(WM_KEYDOWN, VK_ESCAPE, (LPARAM{1} << 30) | 2); // held, auto-repeat
    escape.observe(WM_KEYUP, VK_ESCAPE, 0);
    CHECK(escape.take()); // close shop
    CHECK_FALSE(escape.take()); // same press cannot open pause
    escape.observe(WM_KEYDOWN, 'B', 1);
    escape.observe(WM_SYSKEYDOWN, VK_ESCAPE, 1); // Alt+Esc belongs to Windows
    CHECK_FALSE(escape.take());
    escape.observe(WM_KEYDOWN, VK_ESCAPE, 1);
    escape.observe(WM_KEYUP, VK_ESCAPE, 0);
    escape.observe(WM_KEYDOWN, VK_ESCAPE, 1);
    CHECK(escape.take());
    CHECK(escape.take()); // two independent presses, even in one pump
    CHECK_FALSE(escape.take());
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

TEST_CASE("Opening the shop preserves an up edge already drained this frame")
{
    av::RawInput input(nullptr); // No window or physical mouse input.
    RAWINPUT mouse{};
    mouse.header = {RIM_TYPEMOUSE, sizeof(RAWINPUT)};
    const auto report = [&](USHORT flags) {
        mouse.data.mouse.usButtonFlags = flags;
        input.consume(std::as_bytes(std::span{&mouse, 1}), 1, 0);
    };
    report(RI_MOUSE_LEFT_BUTTON_DOWN);
    input.begin_sample();
    report(RI_MOUSE_LEFT_BUTTON_UP);
    input.release_capture();
    REQUIRE(input.sample().edges.size() == 1);
    CHECK(input.sample().edges.front().key == VK_LBUTTON);
    CHECK_FALSE(input.sample().edges.front().down);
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

TEST_CASE("Keys are read by position, whatever the keyboard layout")
{
    // physical-keys-v1: what Windows reports on an AZERTY keyboard (scan code, key code) -> the position code binds use.
    struct Key { USHORT scan, flags, vk; unsigned want; };
    constexpr Key keys[]{{0x11, 0, 'Z', 'W'}, {0x1E, 0, 'Q', 'A'}, {0x10, 0, 'A', 'Q'}, {0x2C, 0, 'W', 'Z'},
        {0x27, 0, 'M', VK_OEM_1}, {0x32, 0, VK_OEM_COMMA, 'M'}, {0x1F, 0, 'S', 'S'}, {0x02, 0, '1', '1'},
        {0x56, 0, VK_OEM_102, VK_OEM_102}, {0x35, RI_KEY_E0, VK_DIVIDE, VK_DIVIDE}, {0x39, 0, VK_SPACE, VK_SPACE},
        {0x2A, 0, VK_SHIFT, VK_LSHIFT}, {0x48, RI_KEY_E0, VK_UP, VK_UP}};
    av::RawInput input(nullptr);
    for (const auto& key : keys) {
        for (const bool up : {false, true}) {
            RAWINPUT record{};
            record.header = {RIM_TYPEKEYBOARD, sizeof(RAWINPUT)};
            record.data.keyboard.MakeCode = key.scan;
            record.data.keyboard.VKey = key.vk;
            record.data.keyboard.Flags = static_cast<USHORT>(key.flags | (up ? RI_KEY_BREAK : 0));
            input.begin_sample();
            input.consume(std::as_bytes(std::span{&record, 1}), 1, 1);
            REQUIRE(input.sample().edges.size() == 1);
            CHECK(input.sample().edges[0].key == key.want);
            CHECK(input.sample().edges[0].down == !up);
        }
    }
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

TEST_CASE("Counts turn into the same degrees as VALORANT at the same sensitivity")
{
    // VALORANT turns 0.07 degrees per count at sensitivity 1 and scales linearly with sens.
    // Each row is worked out by hand: counts * 0.07 * sens.
    struct Row {
        double sens;
        std::int64_t counts;
        double degrees;
    };
    constexpr std::array<Row, 6> rows{{
        {0.4, 1000, 28.0},
        {0.25, 800, 14.0},
        {0.15, 1600, 16.8},
        {2.0, 100, 14.0},
        {1.0, 1, 0.07},
        {0.314, 3180, 69.8964},
    }};
    for (const auto& row : rows) {
        av::ViewAngles view;
        av::InputSample sample;
        sample.dx = row.counts;
        view.apply_look(sample, 0.07 * row.sens, 89.9);
        // Moving the mouse right turns right, which lowers yaw.
        CHECK(view.yaw == doctest::Approx(-row.degrees).epsilon(1e-12));
        CHECK(view.pitch == 0.0);
    }

    // 0.4 sens at 800 DPI is 40.82 cm per 360, the figure sensitivity calculators give.
    constexpr double counts_360 = 360.0 / (0.07 * 0.4);
    CHECK(counts_360 / 800.0 * 2.54 == doctest::Approx(40.8214).epsilon(1e-5));
    av::ViewAngles turn;
    av::InputSample full;
    full.dx = static_cast<std::int64_t>(std::llround(counts_360));
    turn.apply_look(full, 0.07 * 0.4, 89.9);
    CHECK(std::abs(turn.yaw + 360.0) < 0.07 * 0.4);

    // The ADS or scope multiplier scales the same counts, and invert flips only pitch.
    av::ViewAngles zoomed;
    av::InputSample both;
    both.dx = 100;
    both.dy = 100;
    zoomed.apply_look(both, 0.07 * 0.4, 89.9, 0.5, true);
    CHECK(zoomed.yaw == doctest::Approx(-1.4).epsilon(1e-12));
    CHECK(zoomed.pitch == doctest::Approx(1.4).epsilon(1e-12));
}

TEST_CASE("Pitch clamps at 89.9 degrees without winding up")
{
    av::ViewAngles view;
    av::InputSample up;
    up.dy = -1'000'000;
    view.apply_look(up, 0.07 * 0.3, 89.9);
    CHECK(view.pitch == 89.9);
    // One count back moves off the limit at once, so no clamped movement is banked.
    av::InputSample back;
    back.dy = 1;
    view.apply_look(back, 0.07 * 0.3, 89.9);
    CHECK(view.pitch == doctest::Approx(89.9 - 0.07 * 0.3).epsilon(1e-12));
}

namespace {

RAWINPUT mouse_report(LONG dx, LONG dy, USHORT flags = MOUSE_MOVE_RELATIVE)
{
    RAWINPUT record{};
    record.header = {RIM_TYPEMOUSE, sizeof(RAWINPUT)};
    record.data.mouse.usFlags = flags;
    record.data.mouse.lLastX = dx;
    record.data.mouse.lLastY = dy;
    return record;
}

// An 8 kHz mouse for `seconds`, one report every 125 us, with the report time in microseconds.
struct Stream {
    std::vector<RAWINPUT> reports;
    std::vector<std::int64_t> at_us;
    std::int64_t dx{};
    std::int64_t dy{};
};

Stream make_stream(unsigned seed, int seconds, int rate_hz)
{
    std::mt19937 random{seed};
    std::uniform_int_distribution<int> counts{-40, 40};
    Stream stream;
    const std::int64_t gap_us = 1'000'000 / rate_hz;
    for (std::int64_t t = 0; t < std::int64_t{seconds} * 1'000'000; t += gap_us) {
        const int dx = counts(random);
        const int dy = counts(random);
        stream.reports.push_back(mouse_report(dx, dy));
        stream.at_us.push_back(t);
        stream.dx += dx;
        stream.dy += dy;
    }
    return stream;
}

struct Delivered {
    std::int64_t dx{};
    std::int64_t dy{};
    double yaw{};
    double pitch{};
    unsigned frames{};
};

// Plays the stream into RawInput with frame times that jump between 1 and 16 ms. Each frame
// reads the reports that arrived before it, either as GetRawInputBuffer batches of random
// size up to what fits in the 64 KB buffer, or one WM_INPUT report at a time.
Delivered play(const Stream& stream, bool buffered, unsigned seed, double degrees_per_count)
{
    std::mt19937 random{seed};
    std::mt19937 batch_random{seed + 1};
    std::uniform_int_distribution<int> frame_us{1000, 16000};
    std::uniform_int_distribution<std::size_t> batch{1, 64 * 1024 / sizeof(RAWINPUT)};
    av::RawInput input(nullptr);
    av::ViewAngles view;
    Delivered out;
    std::size_t next = 0;
    std::int64_t frame_end = frame_us(random);
    while (next < stream.reports.size()) {
        input.begin_sample();
        while (next < stream.reports.size() && stream.at_us[next] < frame_end) {
            const std::size_t ready = [&] {
                std::size_t n = 0;
                while (next + n < stream.reports.size() && stream.at_us[next + n] < frame_end) ++n;
                return n;
            }();
            const std::size_t take = buffered ? std::min(batch(batch_random), ready) : 1;
            const auto records = std::span<const RAWINPUT>(stream.reports).subspan(next, take);
            input.consume(std::as_bytes(records), static_cast<unsigned>(take), 0);
            next += take;
        }
        const auto& sample = input.sample();
        out.dx += sample.dx;
        out.dy += sample.dy;
        view.apply_look(sample, degrees_per_count, 89.9);
        out.pitch = view.pitch;
        out.yaw = view.yaw;
        ++out.frames;
        frame_end += frame_us(random);
    }
    return out;
}

}

TEST_CASE("A high rate mouse stream loses and repeats no counts")
{
    // 8 kHz for 20 s: 160000 reports. Counts are compared before any pitch clamp.
    const auto stream = make_stream(7, 20, 8000);
    REQUIRE(stream.reports.size() == 160'000);
    constexpr double degrees_per_count = 0.07 * 0.3;
    for (const bool buffered : {true, false}) {
        CAPTURE(buffered);
        const auto played = play(stream, buffered, 99, degrees_per_count);
        CHECK(played.frames > 1000);
        CHECK(played.dx == stream.dx);
        CHECK(played.dy == stream.dy);
        CHECK(std::abs(played.yaw + static_cast<double>(stream.dx) * degrees_per_count) < 1e-9);
    }
}

TEST_CASE("Buffered and per message reads give the same view angles")
{
    // The Raw Input Buffer setting changes how reports are read, never what they add up to.
    for (const int rate : {125, 1000, 4000, 8000}) {
        CAPTURE(rate);
        const auto stream = make_stream(static_cast<unsigned>(rate), 5, rate);
        constexpr double degrees_per_count = 0.07 * 0.4;
        const auto buffered = play(stream, true, 5, degrees_per_count);
        const auto single = play(stream, false, 5, degrees_per_count);
        CHECK(buffered.dx == single.dx);
        CHECK(buffered.dy == single.dy);
        CHECK(buffered.frames == single.frames);
        CHECK(buffered.yaw == single.yaw);
        CHECK(buffered.dx == stream.dx);
    }
}

TEST_CASE("Absolute pointer reports add no look counts")
{
    av::RawInput input(nullptr);
    input.begin_sample();
    std::array<RAWINPUT, 3> reports{
        mouse_report(30000, 20000, MOUSE_MOVE_ABSOLUTE | MOUSE_VIRTUAL_DESKTOP),
        mouse_report(5, -6),
        mouse_report(1, 1, MOUSE_MOVE_ABSOLUTE),
    };
    input.consume(std::as_bytes(std::span{reports}), 3, 0);
    CHECK(input.sample().dx == 5);
    CHECK(input.sample().dy == -6);
}

namespace {
RECT reported_clip{};
unsigned apply_calls{};
BOOL WINAPI report_clip(RECT* out)
{
    *out = reported_clip;
    return TRUE;
}
bool trim_clip{};
BOOL WINAPI take_clip(const RECT* bounds)
{
    ++apply_calls;
    if (bounds) {
        reported_clip = *bounds;
        if (trim_clip) reported_clip.bottom -= 70;
    }
    return TRUE;
}
}

TEST_CASE("Mouse clip is put back when another program lifts it")
{
    av::detail::MouseClip clip;
    const RECT bounds{100, 50, 1380, 770};
    apply_calls = 0;
    clip.update(&bounds, take_clip, report_clip);
    CHECK(apply_calls == 1);
    // Unchanged clip costs no ClipCursor call.
    clip.update(&bounds, take_clip, report_clip);
    CHECK(apply_calls == 1);
    // Another program clears it to the whole desktop.
    reported_clip = {-1920, 0, 3840, 1440};
    clip.update(&bounds, take_clip, report_clip);
    CHECK(apply_calls == 2);
    CHECK(EqualRect(&reported_clip, &bounds));
    // A system that trims the rectangle it was given does not trigger a call every frame.
    trim_clip = true;
    const RECT moved{200, 60, 1480, 780};
    clip.update(&moved, take_clip, report_clip);
    CHECK(apply_calls == 3);
    clip.update(&moved, take_clip, report_clip);
    CHECK(apply_calls == 3);
    trim_clip = false;
}

TEST_CASE("Smooth aim passes movement straight through while disabled")
{
    av::MouseRetimer retimer;
    CHECK_FALSE(retimer.enabled());
    retimer.feed(10, 5, 100.0);
    auto delta = retimer.take(100.0);
    CHECK(delta.dx == 10);
    CHECK(delta.dy == 5);
    delta = retimer.take(200.0);
    CHECK(delta.dx == 0);
    CHECK(delta.dy == 0);
}

TEST_CASE("Smooth aim spreads a report over its span and holds back the delay")
{
    av::MouseRetimer retimer;
    retimer.set_enabled(true);
    // The first report gets a 1 ms span ([999, 1000]), so nothing before it.
    retimer.feed(100, 0, 1000.0);
    CHECK(retimer.take(998.0).dx == 0);
    CHECK(retimer.take(1000.0).dx == 100);
}

TEST_CASE("Smooth aim spreads consecutive reports over the gap between them")
{
    av::MouseRetimer retimer;
    retimer.set_enabled(true);
    retimer.feed(100, 0, 1000.0); // span [999, 1000]
    retimer.feed(40, 0, 1004.0);  // gap 4 ms, span [1000, 1004]
    // Up to 1002: the first report fully (100) plus half the second (20).
    auto delta = retimer.take(1002.0);
    CHECK(delta.dx == 120);
    // The remaining 20 apply after the second report's end.
    CHECK(retimer.take(1006.0).dx == 20);
}

TEST_CASE("Smooth aim gives a report after a pause a short span")
{
    av::MouseRetimer retimer;
    retimer.set_enabled(true);
    retimer.feed(100, 0, 1000.0); // span [999, 1000]
    retimer.feed(50, 0, 1020.0);  // 20 ms pause, span [1019, 1020]
    auto delta = retimer.take(1019.5);
    CHECK(delta.dx == 125); // 100 + 50 * (1019.5 - 1019) / 1
}

TEST_CASE("Smooth aim flush applies everything received so far")
{
    av::MouseRetimer retimer;
    retimer.set_enabled(true);
    retimer.feed(100, 20, 1000.0);
    retimer.feed(40, 5, 1003.0);
    const auto delta = retimer.take(0.0, true);
    CHECK(delta.dx == 140);
    CHECK(delta.dy == 25);
    CHECK(retimer.take(2000.0).dx == 0);
}

TEST_CASE("Disabling smooth aim flushes pending movement without dropping counts")
{
    av::MouseRetimer retimer;
    retimer.set_enabled(true);
    retimer.feed(100, 0, 1000.0);
    retimer.set_enabled(false);
    CHECK_FALSE(retimer.enabled());
    const auto delta = retimer.take(0.0);
    CHECK(delta.dx == 100);
}

TEST_CASE("Smooth aim preserves total movement across many reports")
{
    av::MouseRetimer retimer;
    retimer.set_enabled(true);
    std::int64_t fed = 0;
    std::int64_t applied = 0;
    for (int i = 0; i < 100; ++i) {
        const double t = 1000.0 + i * 4.0; // 4 ms apart, inside the 8 ms gap
        const std::int64_t dx = (i * 37) % 200 - 100;
        retimer.feed(dx, 0, t);
        fed += dx;
        applied += retimer.take(t + 4.0).dx;
    }
    applied += retimer.take(1e9, true).dx;
    CHECK(applied == fed);
}


TEST_CASE("Smooth aim times buffered reports across both short and long frames")
{
    for (const int ms : {4, 7, 8, 9, 16, 17, 33}) {
        CAPTURE(ms);
        av::MouseRetimer r;
        r.set_enabled(true);
        r.feed_batch({}, 100.);
        const std::vector<av::MouseRetimer::Delta> batch(ms, {10, -5});
        r.feed_batch(batch, 100. + ms);
        auto d = r.take(100. + ms - r.delay_ms);
        CHECK(d.dx == 10 * (ms - 2));
        CHECK(d.dy == -5 * (ms - 2));
        CHECK(r.take(0., true).dx == 20);
        CHECK(r.take(1000.).dx == 0);
    }
}

TEST_CASE("Smooth aim preserves direction changes, flushes on disable and clears on focus loss")
{
    av::MouseRetimer r;
    r.set_enabled(true);
    r.feed_batch({}, 100.);
    const std::array<av::MouseRetimer::Delta, 4> batch{{{10,0},{10,0},{-10,0},{-10,0}}};
    r.feed_batch(batch, 104.);
    CHECK(r.take(102.).dx == 20);
    r.set_enabled(false);
    CHECK(r.take(104.).dx == -20);
    CHECK(r.take(105.).dx == 0);
    r.set_enabled(true);
    r.feed_batch(batch, 110.);
    r.clear();
    CHECK(r.take(1000.).dx == 0);
}

TEST_CASE("Raw smooth aim drains a low FPS frame in order and flushes once on click or disable")
{
    av::RawInput input(nullptr);
    input.set_smooth_aim(true);
    input.begin_sample();
    input.finish_sample(100.);
    std::array<RAWINPUT, 16> records{};
    for (auto& r : records) {
        r.header = {RIM_TYPEMOUSE, sizeof(RAWINPUT)};
        r.data.mouse.lLastX = 10;
    }
    input.begin_sample();
    input.consume(std::as_bytes(std::span(records)), 16, 1);
    input.finish_sample(116.);
    CHECK(input.sample().dx == 140);
    input.begin_sample();
    SUBCASE("click") {
        records[0].data.mouse.usButtonFlags = RI_MOUSE_LEFT_BUTTON_DOWN;
    }
    SUBCASE("disable") { input.set_smooth_aim(false); }
    input.consume(std::as_bytes(std::span(records).first<1>()), 1, 2);
    input.finish_sample(117.);
    CHECK(input.sample().dx == 30);
    input.begin_sample();
    input.finish_sample(120.);
    CHECK(input.sample().dx == 0);
}

TEST_CASE("Raw smooth aim applies pending motion once for a bound fire key or wheel notch")
{
    av::RawInput input(nullptr);
    input.set_smooth_aim(true);
    input.begin_sample();
    input.finish_sample(100.);
    std::array<RAWINPUT, 2> events{};
    events[0].header = {RIM_TYPEMOUSE, sizeof(RAWINPUT)};
    events[0].data.mouse.lLastX = 12;
    events[0].data.mouse.lLastY = -7;
    unsigned fire = 'F';
    SUBCASE("keyboard") {
        events[1].header = {RIM_TYPEKEYBOARD, sizeof(RAWINPUT)};
        events[1].data.keyboard.VKey = 'F';
    }
    SUBCASE("opposite wheel notches still trigger either binding") {
        events[0].data.mouse.usButtonFlags = RI_MOUSE_WHEEL;
        events[0].data.mouse.usButtonData = WHEEL_DELTA;
        events[1].header = {RIM_TYPEMOUSE, sizeof(RAWINPUT)};
        events[1].data.mouse.usButtonFlags = RI_MOUSE_WHEEL;
        events[1].data.mouse.usButtonData = static_cast<USHORT>(-WHEEL_DELTA);
        SUBCASE("up") { fire = 255; }
        SUBCASE("down") { fire = 256; }
    }
    input.begin_sample();
    input.consume(std::as_bytes(std::span(events)), 2, 1);
    input.finish_sample(101.);
    CHECK(input.sample().wheel == 0);
    input.flush_on_fire('G');
    CHECK(input.sample().dx == 0);
    input.flush_on_fire(fire);
    input.flush_on_fire(fire);
    CHECK(input.sample().dx == 12);
    CHECK(input.sample().dy == -7);
    input.begin_sample();
    input.finish_sample(120.);
    CHECK(input.sample().dx == 0);
    CHECK(input.sample().dy == 0);
}
