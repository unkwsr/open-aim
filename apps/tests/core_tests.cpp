#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "av/core/assert.hpp"
#include "av/core/clock.hpp"
#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"
#include "av/core/log.hpp"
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

TEST_CASE("Client FPS averages frame duration and holds its value between samples")
{
    aimval::FpsCounter fps;
    CHECK(fps.update(0) == 0);
    CHECK(fps.update(-1) == 0);
    CHECK(fps.update(std::numeric_limits<double>::quiet_NaN()) == 0);
    CHECK(fps.update(std::numeric_limits<double>::infinity()) == 0);
    for (int i = 0; i < 24; ++i) CHECK(fps.update(10) == 0);
    CHECK(fps.update(10) == 100);
    CHECK(fps.update(0) == 100);
    CHECK(fps.update(50) == 100);
    for (int i = 0; i < 19; ++i) CHECK(fps.update(10) == 100);
    CHECK(fps.update(10) == 84);
    CHECK(fps.update(1000) == 1);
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
