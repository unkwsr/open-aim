#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "av/core/assert.hpp"
#include "av/core/asset_flight.hpp"
#include "av/core/clock.hpp"
#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"
#include "av/core/log.hpp"
#include "av/core/melee_motion.hpp"
#include "av/core/rng.hpp"
#include "../client/overlay.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace {

namespace fs = std::filesystem;
const fs::path scratch = AV_TEST_SCRATCH;

void write_fixture(const fs::path& path, std::string_view text)
{
    fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file << text;
    file.close();
    REQUIRE(file.good());
}

}

TEST_CASE("Holoflare keeps the attack's starting grip and swaps its rest pose on the hit marker")
{
    av::melee::HoloflarePose form;
    form.begin(1., false);
    CHECK_FALSE(form.start_alien);
    CHECK_FALSE(form.at(1.179));
    CHECK(form.at(1.181));
    CHECK_FALSE(form.start_alien); // still playing the standard attack
    form.begin(1.5, true);
    CHECK(form.start_alien);
    CHECK(form.at(8.)); // inspecting doesn't flip, even after its clip ends
    form.begin(9., false);
    CHECK(form.start_alien);
    CHECK_FALSE(form.at(9.181));
    form.holster(9.2);
    CHECK_FALSE(form.at(20.));

    form.begin(21., false);
    form.holster(21.1); // interrupted before impact: no late flip while put away
    CHECK_FALSE(form.at(23.));
    form.begin(24., false);
    form.holster(24.2);
    CHECK(form.at(26.)); // the alien draw starts in the grip that was put away
}

TEST_CASE("Asset cache shares live values, releases unused values and retries failed factories")
{
    av::AssetFlight<int, int> cache;
    int calls{};
    const auto make = [&] { return std::make_shared<int>(++calls); };
    auto held = cache.get(1, make, "test");
    CHECK(cache.get(1, make, "test") == held);
    CHECK(calls == 1);
    held.reset();
    CHECK(*cache.get(1, make, "test") == 2);
    const auto fail = []() -> std::shared_ptr<int> { throw std::runtime_error("bad"); };
    CHECK_THROWS_AS(cache.get(2, fail, "test"), std::runtime_error);
    CHECK(*cache.get(2, make, "test") == 3);
}

TEST_CASE("Loading one asset does not block unrelated keys or duplicate the original")
{
    av::AssetFlight<int, int> cache;
    std::promise<void> entered, resume;
    auto gate = resume.get_future().share();
    auto first = std::async(std::launch::async, [&] {
        return cache.get(1, [&] { entered.set_value(); gate.wait(); return std::make_shared<int>(1); }, "test");
    });
    entered.get_future().wait();
    auto duplicate = std::async(std::launch::async, [&] {
        return cache.get(1, [] { return std::make_shared<int>(9); }, "test");
    });
    auto other = std::async(std::launch::async, [&] {
        return cache.get(2, [] { return std::make_shared<int>(2); }, "test");
    });
    const auto unrelated = other.wait_for(std::chrono::seconds(3));
    resume.set_value(); // Always release the worker, even if the independence check failed.
    CHECK(unrelated == std::future_status::ready);
    CHECK(duplicate.get() == first.get());
    CHECK(*other.get() == 2);
}

// port: app/site/aim-ui/frame-metrics.mjs:13-31 @91eb5be.
TEST_CASE("Frame metrics take FPS and frame time from the last second")
{
    aimval::FrameMetrics metrics;
    metrics.frame(0);
    for (int i = 1; i <= 100; ++i) metrics.frame(i * 8.0);
    const auto snapshot = metrics.snapshot(800);
    REQUIRE(snapshot.has_value());
    CHECK(snapshot->fps == doctest::Approx(125));
    CHECK(snapshot->frame_ms == doctest::Approx(8));
    CHECK(snapshot->one_percent_low == doctest::Approx(125));
    CHECK(snapshot->p99_ms == doctest::Approx(8));
    CHECK(snapshot->worst_ms == doctest::Approx(8));
    CHECK(snapshot->frames == 100);
    CHECK(snapshot->ready);
    CHECK_FALSE(snapshot->low_ready);
}

TEST_CASE("Frame metrics take the 1% low and worst frame over five seconds")
{
    aimval::FrameMetrics metrics;
    metrics.frame(0);
    metrics.frame(100);                                      // one 100 ms spike
    for (int i = 1; i <= 100; ++i) metrics.frame(100 + i * 10.0);
    const auto snapshot = metrics.snapshot(1100);
    REQUIRE(snapshot.has_value());
    // The last second is 100 frames of 10 ms; the spike only touches the window.
    CHECK(snapshot->fps == doctest::Approx(100));
    CHECK(snapshot->frame_ms == doctest::Approx(10));
    CHECK(snapshot->worst_ms == doctest::Approx(100));
    // Slowest 1% of 101 intervals is the 100 ms spike plus one 10 ms frame.
    CHECK(snapshot->one_percent_low == doctest::Approx(1000.0 / 55.0));
    CHECK(snapshot->frames == 101);
    CHECK(snapshot->ready);
    CHECK_FALSE(snapshot->low_ready);
}

TEST_CASE("Frame metrics mark the 1% low ready after five seconds")
{
    aimval::FrameMetrics metrics;
    metrics.frame(0);
    for (int i = 1; i <= 300; ++i) metrics.frame(i * 20.0);  // 6 s at 50 FPS
    const auto snapshot = metrics.snapshot(6000);
    REQUIRE(snapshot.has_value());
    CHECK(snapshot->low_ready);
    CHECK(snapshot->fps == doctest::Approx(50));
    CHECK(snapshot->frame_ms == doctest::Approx(20));
    CHECK(snapshot->one_percent_low == doctest::Approx(50));
    CHECK(snapshot->worst_ms == doctest::Approx(20));
    CHECK(snapshot->frames == 250);   // only the five second window is retained
}

TEST_CASE("Frame metrics ignore invalid samples and empty out after a pause")
{
    aimval::FrameMetrics metrics;
    CHECK_FALSE(metrics.snapshot(0).has_value());
    metrics.frame(0);
    CHECK_FALSE(metrics.snapshot(0).has_value());   // one frame has no interval yet
    metrics.frame(10);
    metrics.frame(10);                              // repeated timestamp
    metrics.frame(-5);
    metrics.frame(std::numeric_limits<double>::quiet_NaN());
    metrics.frame(std::numeric_limits<double>::infinity());
    const auto snapshot = metrics.snapshot(10);
    REQUIRE(snapshot.has_value());
    CHECK(snapshot->frames == 1);
    CHECK(snapshot->fps == doctest::Approx(100));
    CHECK(snapshot->frame_ms == doctest::Approx(10));
    CHECK_FALSE(metrics.snapshot(5000).has_value());  // no frames in the last second
    metrics.reset();
    CHECK_FALSE(metrics.snapshot(10).has_value());
}

TEST_CASE("FPS stat averages the frames of each update")
{
    aimval::FrameTickAverage tick;
    for (int i = 0; i < 24; ++i) CHECK_FALSE(tick.frame(10));
    CHECK(tick.size() == 0);
    CHECK(tick.frame(10)); // 250 ms
    CHECK(tick.value(0) == doctest::Approx(100));
    for (int i = 0; i < 50; ++i) tick.frame(5);
    CHECK(tick.size() == 2);
    CHECK(tick.value(0) == doctest::Approx(200));
    CHECK(tick.value(1) == doctest::Approx(100));
    tick.frame(200);
    tick.restart();                       // a pause: the unfinished update is dropped
    CHECK_FALSE(tick.frame(100));
    CHECK_FALSE(tick.frame(std::numeric_limits<double>::quiet_NaN()));
    CHECK_FALSE(tick.frame(-5));
    CHECK(tick.value(0) == doctest::Approx(200));
    for (int i = 0; i < 100; ++i) tick.frame(250);
    CHECK(tick.size() == aimval::FrameTickAverage::capacity);
    CHECK(tick.value(aimval::FrameTickAverage::capacity - 1) == doctest::Approx(4));
}

TEST_CASE("Clock is monotonic and advances")
{
    const auto start = av::monotonic_ns();
    auto previous = start;
    for (int i = 0; i < 1000; ++i) {
        const auto now = av::monotonic_ns();
        REQUIRE(now >= previous);
        previous = now;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    CHECK(av::monotonic_ns() > start);
}

TEST_CASE("PCG32 reproduces the reference sequence and varies with seed")
{
    constexpr std::array reference{
        0xa15c02b7u, 0x7b47f409u, 0xba1d3330u, 0x83d2f293u, 0xbfa4784bu, 0xcbed606eu};
    av::Rng first(42, 54);
    av::Rng same(42, 54);
    av::Rng different(43, 54);
    bool differs = false;
    for (const auto expected : reference) {
        CHECK(first.next_u32() == expected);
        CHECK(same.next_u32() == expected);
        differs |= different.next_u32() != expected;
    }
    CHECK(differs);
}

TEST_CASE("Splits are distinct and reproducible")
{
    av::Rng parent(42);
    av::Rng repeat(42);
    auto first = parent.split();
    auto second = parent.split();
    auto same_first = repeat.split();
    auto same_second = repeat.split();
    bool differs = false;
    for (int i = 0; i < 16; ++i) {
        const auto a = first.next_u32();
        const auto b = second.next_u32();
        CHECK(a == same_first.next_u32());
        CHECK(b == same_second.next_u32());
        differs |= a != b;
    }
    CHECK(differs);
}

TEST_CASE("Uniform helpers honor bounds, including the full integer range")
{
    av::Rng rng(42);
    av::Rng raw(42);
    constexpr auto lowest = std::numeric_limits<std::int32_t>::min();
    constexpr auto highest = std::numeric_limits<std::int32_t>::max();
    CHECK(rng.uniform_int(lowest, highest) == static_cast<std::int64_t>(lowest) + raw.next_u32());
    CHECK(rng.uniform_int(4, 4) == 4);
    CHECK(rng.uniform_float(4.0f, 4.0f) == 4.0f);
    const auto next_float = std::nextafter(1.0f, 2.0f);
    for (int i = 0; i < 32; ++i) {
        const auto value = rng.uniform_int(-3, 7);
        CHECK(value >= -3);
        CHECK(value <= 7);
        CHECK(rng.uniform_float(1.0f, next_float) == 1.0f);
        const auto unit = rng.uniform_float();
        CHECK(unit >= 0.0f);
        CHECK(unit < 1.0f);
    }
    CHECK_THROWS_AS(rng.uniform_int(7, -3), std::invalid_argument);
    CHECK_THROWS_AS(rng.uniform_float(2.0f, 1.0f), std::invalid_argument);
}

TEST_CASE("File layers prefer the first file and fall back when it is absent")
{
    const auto overrides = scratch / "layers" / "overrides";
    const auto base = scratch / "layers" / "base";
    write_fixture(overrides / "maps" / "shared.json", "{}");
    write_fixture(base / "maps" / "shared.json", "[]");
    write_fixture(base / "maps" / "base.json", "[]");
    av::FileLayers layers({overrides, {}, base});

    CHECK(layers.resolve("maps/shared.json") == overrides / "maps" / "shared.json");
    CHECK(layers.resolve("maps/base.json") == base / "maps" / "base.json");
    CHECK_FALSE(layers.resolve("maps/missing.json"));
    CHECK_FALSE(layers.resolve("../base/maps/base.json"));
    CHECK_FALSE(layers.resolve(fs::absolute(base / "maps" / "base.json")));
}

TEST_CASE("Both JSON readers parse a fixture")
{
    const auto fixture = scratch / "json" / "fixture.json";
    write_fixture(fixture, R"({"map":"range","bots":3})");

    const auto small = av::read_json(fixture);
    CHECK(small.at("map") == "range");
    CHECK(small.at("bots") == 3);

    simdjson::dom::parser parser;
    simdjson::dom::element large;
    REQUIRE(av::read_large_json(fixture, parser).get(large) == simdjson::SUCCESS);
    std::string_view map;
    std::int64_t bots = 0;
    REQUIRE(large["map"].get(map) == simdjson::SUCCESS);
    REQUIRE(large["bots"].get(bots) == simdjson::SUCCESS);
    CHECK(map == "range");
    CHECK(bots == 3);
}

TEST_CASE("Concurrent logging writes complete leveled lines")
{
    const auto path = scratch / "log" / "run.log";
    write_fixture(path, "");
    REQUIRE(av::set_log_file(path));
    {
        std::jthread first([] { av::log(av::LogLevel::info, "first"); });
        std::jthread second([] { av::log(av::LogLevel::warning, "second"); });
    }
    std::ifstream file(path);
    std::string first;
    std::string second;
    REQUIRE(static_cast<bool>(std::getline(file, first)));
    REQUIRE(static_cast<bool>(std::getline(file, second)));
    if (first == "[warning] second") {
        first.swap(second);
    }
    CHECK(first == "[info] first");
    CHECK(second == "[warning] second");
    CHECK_FALSE(static_cast<bool>(std::getline(file, first)));
}

TEST_CASE("Debug assertions evaluate a passing condition once")
{
    int evaluations = 0;
    AV_ASSERT(++evaluations == 1, "passing condition");
#ifdef NDEBUG
    CHECK(evaluations == 0);
#else
    CHECK(evaluations == 1);
#endif
}
