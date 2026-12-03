#include "av/net/snapshots.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <limits>

using namespace av::net;

TEST_CASE("movement snapshots preserve replay fields and one-bit position changes")
{
    Snapshot before{510};
    auto& state = before.players[0];
    state.id = 17;
    state.movement = {
        {12.75, 4.001, -31.27}, {1.125, -3.5, 0.75}, {1.25, -0.625}, 0.5,
        false, 41, 4.001, 5.0, 0.75, 0.25, true
    };
    before.players[1] = {29, -4.2, 2.0};
    Snapshot after = before;
    ++after.tick;
    auto& movement = after.players[0].movement;
    movement.position.z = std::nextafter(movement.position.z, 0.0);
    movement.grounded = true;
    movement.inKillVolume = false;
    after.players[1] = {};

    SnapshotHistory history;
    const auto full = encode_snapshot(before, 0, history);
    Reader baseline(full);
    REQUIRE(decode_snapshot(baseline, history) == before);
    history.save(42, before);
    const auto delta = encode_snapshot(after, 42, history);
    Reader updated(delta);
    REQUIRE(decode_snapshot(updated, history) == after);
    Reader truncated(std::string_view(delta).substr(0, delta.size() - 1));
    CHECK_FALSE(decode_snapshot(truncated, history));

    movement.velocity.y = std::numeric_limits<double>::infinity();
    const auto invalid = encode_snapshot(after, 42, history);
    Reader nonfinite(invalid);
    CHECK_FALSE(decode_snapshot(nonfinite, history));
}
