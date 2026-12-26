// aim-telemetry-v1 (21 Dec 2026): the per-life aim fields of the round recorder (drill_record.hpp):
// spawn angle, reaction tick, attributed shots/hits, median miss error and tracking time on target.
// Drives record::Recorder directly with one synthetic bot; no drill, map or engine needed.
// aim-detail-v2 (21 Dec 2026): flick direction/peak, on target and settle times, corrections, signed
// misses, head hits, rushed shots, accuracy halves, and tracking lag / reacquire.
#include "drill_record.hpp"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <vector>

using namespace av::sim;

namespace {

constexpr double kDeg = 1.0 / record::kRad;

record::Recorder make_recorder(bool tracking)
{
    record::Recorder r;
    r.trackingDrill = tracking;
    r.head = [](const DrillBot& bot) { return record::Head{bot.position + Vec3{0, 1.6, 0}, 0.12}; };
    r.sightClear = [](Vec3, Vec3) { return true; };
    return r;
}

record::Tick tick_at(std::int64_t tick, double yawDeg, std::span<const DrillBot> bots, double pitchDeg = 0)
{
    record::Tick t;
    t.tick = tick;
    t.view = {yawDeg * kDeg, pitchDeg * kDeg};
    t.eye = {0, 1.6, 0};
    t.bots = bots;
    return t;
}

} // namespace

TEST_CASE("Recorder: spawn angle, reaction, attributed shots and median miss error")
{
    auto r = make_recorder(false);
    std::array<DrillBot, 1> bots{};
    bots[0].id = 1;
    bots[0].position = {0, 0, -10}; // straight ahead at yaw 0
    double yaw = 20;
    std::int64_t tick = 0;
    // Hold still 20 degrees off the head until tick 10, then turn 1 degree per tick (128 deg/s).
    for (; tick <= 10; ++tick) r.observe(tick_at(tick, yaw, bots));
    for (; yaw > 2; ++tick) {
        yaw -= 1;
        r.observe(tick_at(tick, yaw, bots));
    }
    auto shot = tick_at(tick++, 2, bots); // miss, 2 degrees off
    shot.shot = true;
    r.observe(shot);
    shot = tick_at(tick++, 4, bots); // miss, 4 degrees off
    shot.shot = true;
    r.observe(shot);
    shot = tick_at(tick++, 0, bots); // hit
    shot.shot = true;
    shot.hitActor = 1u;
    r.observe(shot);
    r.finish(tick_at(tick, 0, bots));

    REQUIRE(r.out.lives.size() == 1);
    const auto& life = r.out.lives[0];
    REQUIRE(life.seenTick);
    CHECK(*life.seenTick == 2); // sight pass: even ticks, bot 1 on every other pass
    REQUIRE(life.spawnAngleDeg);
    CHECK(*life.spawnAngleDeg == doctest::Approx(20).epsilon(0.01));
    REQUIRE(life.reactionTick);
    CHECK(*life.reactionTick == 11);
    CHECK(life.shots == 3);
    CHECK(life.hits == 1);
    REQUIRE(life.firstHitTick);
    CHECK(*life.firstHitTick == tick - 1);
    REQUIRE(life.missErrDeg);
    CHECK(*life.missErrDeg == doctest::Approx(3).epsilon(0.01));
    CHECK(life.aliveTicks == 0);
}

TEST_CASE("Recorder: no reaction while the crosshair stays still or only jitters")
{
    auto r = make_recorder(false);
    std::array<DrillBot, 1> bots{};
    bots[0].id = 1;
    bots[0].position = {0, 0, -10};
    for (std::int64_t tick = 0; tick < 64; ++tick) {
        r.observe(tick_at(tick, 15 + (tick % 2 ? 0.05 : -0.05), bots)); // 0.1 deg jitter = 12.8 deg/s
    }
    r.finish(tick_at(64, 15, bots));
    REQUIRE(r.out.lives.size() == 1);
    CHECK(r.out.lives[0].spawnAngleDeg);
    CHECK_FALSE(r.out.lives[0].reactionTick);
    CHECK(r.out.lives[0].shots == 0);
    CHECK_FALSE(r.out.lives[0].missErrDeg);
}

TEST_CASE("Recorder: tracking drills count ticks on target per life")
{
    auto r = make_recorder(true);
    std::array<DrillBot, 1> bots{};
    bots[0].id = 7;
    bots[0].position = {0, 0, -10};
    for (std::int64_t tick = 0; tick < 10; ++tick) {
        auto t = tick_at(tick, 0, bots);
        if (tick < 4) t.onActor = 7u;
        t.dead = tick >= 8;
        r.observe(t);
    }
    r.finish(tick_at(10, 0, bots));
    REQUIRE(r.out.lives.size() == 1);
    CHECK(r.out.lives[0].actorId == 7);
    CHECK(r.out.lives[0].aliveTicks == 8);
    CHECK(r.out.lives[0].onTargetTicks == 4);
    CHECK_FALSE(r.out.lives[0].seenTick);
}

TEST_CASE("Recorder aim-detail-v2: flick, on target, settle, corrections, signed misses, rushed shots")
{
    auto r = make_recorder(false);
    std::array<DrillBot, 1> bots{};
    bots[0].id = 1;
    bots[0].position = {0, 0, -10}; // head 10 m straight ahead, radius 0.12 m = 0.69 deg
    std::int64_t tick = 0;
    double yaw = 20; // yaw grows to the left: the head is 20 deg to the right
    const auto at = [&](double y, double p = 0) { r.observe(tick_at(tick++, y, bots, p)); };
    for (; tick <= 10; ) at(yaw);
    while (yaw > -2) at(yaw -= 1); // flick right at 128 deg/s, 2 deg past the head (tick 32)
    for (int i = 0; i < 4; ++i) at(yaw); // stop: 3-tick speed falls to 0 by tick 35
    while (yaw < 0) at(yaw += 0.5);      // correction back left at 64 deg/s, on target from yaw -0.5
    while (tick < 61) at(0);             // steady on the head
    while (tick < 70) at(2);             // 2 deg left of the head
    auto shot = tick_at(tick++, 2, bots);
    shot.shot = true;                    // miss: 2 deg left
    r.observe(shot);
    while (tick < 80) at(2, 1);
    shot = tick_at(tick++, 2, bots, 1);
    shot.shot = true;                    // miss: 2 deg left, 1 deg above
    r.observe(shot);
    shot = tick_at(tick++, 0, bots);
    shot.shot = true;                    // snap onto the head and fire: a rushed head kill
    shot.hitActor = 1u;
    shot.hitHead = true;
    const std::array<std::uint32_t, 1> kills{1};
    shot.kills = kills;
    r.observe(shot);
    r.finish(tick_at(tick, 0, bots));

    REQUIRE(r.out.lives.size() == 1);
    const auto& life = r.out.lives[0];
    REQUIRE(life.seenTick);
    CHECK(*life.seenTick == 2);
    REQUIRE(life.distanceM);
    CHECK(*life.distanceM == doctest::Approx(10));
    REQUIRE(life.movingWhenSeen);
    CHECK_FALSE(*life.movingWhenSeen);
    REQUIRE(life.flickDirDeg);
    CHECK(*life.flickDirDeg == doctest::Approx(0).epsilon(0.01));
    REQUIRE(life.peakSpeedDps);
    CHECK(*life.peakSpeedDps == doctest::Approx(128).epsilon(0.01));
    REQUIRE(life.onTargetTick);
    CHECK(*life.onTargetTick == 30);
    REQUIRE(life.settleTick);
    CHECK(*life.settleTick == 43);
    REQUIRE(life.corrections);
    CHECK(*life.corrections == 3); // back left at 37; the snap at 81 reverses along and across
    REQUIRE(life.missYawDeg);
    REQUIRE(life.missPitchDeg);
    CHECK(*life.missYawDeg == doctest::Approx(-2).epsilon(0.01));
    CHECK(*life.missPitchDeg == doctest::Approx(0.5).epsilon(0.01));
    CHECK(life.shots == 3);
    CHECK(life.hits == 1);
    CHECK(life.headHits == 1);
    CHECK(life.rushedShots == 1);
    CHECK_FALSE(r.out.accuracyHalves[0]);
    REQUIRE(r.out.accuracyHalves[1]);
    CHECK(*r.out.accuracyHalves[1] == doctest::Approx(1.0 / 3));
    CHECK_FALSE(r.out.trackingLagMs);
}

TEST_CASE("Recorder aim-detail-v2: a target moving when seen; no flick, no corrections")
{
    auto r = make_recorder(false);
    std::array<DrillBot, 1> bots{};
    bots[0].id = 1;
    for (std::int64_t tick = 0; tick < 20; ++tick) {
        bots[0].position = {-2 + 0.05 * static_cast<double>(tick), 0, -10}; // 6.4 m/s
        r.observe(tick_at(tick, 30, bots));
    }
    r.finish(tick_at(20, 30, bots));
    REQUIRE(r.out.lives.size() == 1);
    const auto& life = r.out.lives[0];
    REQUIRE(life.movingWhenSeen);
    CHECK(*life.movingWhenSeen);
    CHECK_FALSE(life.flickDirDeg);
    CHECK_FALSE(life.corrections);
    CHECK_FALSE(life.onTargetTick);
    CHECK_FALSE(r.out.accuracyHalves[0]);
    CHECK_FALSE(r.out.accuracyHalves[1]);
}

TEST_CASE("Recorder aim-detail-v2: tracking lag and reacquire after direction changes")
{
    auto r = make_recorder(true);
    std::array<DrillBot, 1> bots{};
    bots[0].id = 3;
    // Head x: triangle wave, 0.05 m per tick (about 37 deg/s at 10 m), turning every 64 ticks.
    const auto targetX = [](std::int64_t k) {
        const auto m = ((k % 128) + 128) % 128;
        return -1.6 + 0.05 * static_cast<double>(m < 64 ? m : 128 - m);
    };
    const auto yawOf = [](double x) { return std::atan2(-x, 10.0) * record::kRad; };
    std::int64_t turn = -1000;
    for (std::int64_t tick = 0; tick < 512; ++tick) {
        bots[0].position = {targetX(tick), 0, -10};
        if (tick > 0 && tick % 64 == 0) turn = tick;
        // Crosshair trails 2 ticks behind; after each turn it keeps going 6 ticks, then snaps back.
        double x = targetX(tick - 2);
        if (tick - turn < 6) {
            const double v = targetX(turn) - targetX(turn - 1);
            x = targetX(turn) + v * static_cast<double>(tick - turn);
        }
        auto t = tick_at(tick, yawOf(x), bots);
        t.fire = true;
        r.observe(t);
    }
    r.finish(tick_at(512, 0, bots));
    REQUIRE(r.out.trackingLagMs);
    CHECK(*r.out.trackingLagMs == doctest::Approx(2 * 1000.0 / 128).epsilon(0.3)); // trails ~2 ticks
    REQUIRE(r.out.trackingReacquireMs);
    CHECK(*r.out.trackingReacquireMs == doctest::Approx(5 * 1000.0 / 128)); // turn seen +1, back on +6
    CHECK_FALSE(r.out.accuracyHalves[0]);
}
