#include "av/core/clock.hpp"
#include "av/latency/latency.hpp"

#include <doctest/doctest.h>

TEST_CASE("Frame trace rejects missing or reordered steps and unintended threads")
{
    av::FrameTrace trace;
    for (unsigned i = 0; i < av::FrameTrace::step_count; ++i) {
        const auto step = static_cast<av::FrameStep>(i);
        if (step != av::FrameStep::trigger_flash) {
            trace.record(step);
        }
    }
    CHECK(trace.valid(false));
    CHECK_FALSE(trace.valid(true));
    std::swap(trace.entries[1], trace.entries[2]);
    CHECK_FALSE(trace.valid(false));
}

TEST_CASE("Missing Reflex device leaves the waitable timer in control")
{
    av::Latency latency(nullptr);
    latency.configure(av::ReflexMode::boost, 500, 500);
    const auto before = av::monotonic_ns();
    latency.sleep();
    latency.sleep();
    CHECK(av::monotonic_ns() - before >= 2'000'000);
    CHECK_FALSE(latency.available());
    CHECK(latency.effective_mode() == av::ReflexMode::off);
    CHECK(latency.driver_interval_us() == 0);
    CHECK(latency.stats().frames == 0);
}
