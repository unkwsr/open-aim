#include "av/net/rewind.hpp"

#include <doctest/doctest.h>

using namespace av::net;

namespace {

Hitboxes box(std::uint64_t id, double x)
{
    Hitboxes frame{};
    frame[0].id = id;
    frame[0].count = 1;
    frame[0].bounds[0] = {{x, 0, 0}, {x + 4, 4, 4}};
    return frame;
}

} // namespace

TEST_CASE("hitbox history limits age, samples fractions and avoids a previous occupant")
{
    HitboxHistory history;
    constexpr Tick now = 100;
    for (Tick tick = now - rewindTicks - 1; tick < now; ++tick) {
        history.save(tick, box(1, double(tick)));
    }
    const auto current = box(1, 100);
    const auto x = [&](Tick tick, std::uint16_t fraction = 0) {
        const ViewSpan span{tick, tick + (fraction != 0)};
        return history.sample(now, {tick, fraction}, span, current)[0].bounds[0].min[0];
    };
    CHECK(x(now - rewindTicks) == 68);
    CHECK(x(now - rewindTicks - 1) == 100);
    CHECK(x(now + 1) == 100);
    CHECK(x(now - 2, 32768) == 98.5);
    CHECK(x(now - 1, 32768) == 99.5);
    CHECK(history.sample(now, {now - 1, 32768}, {now - 1, now}, box(2, 100))[0].count == 0);

    // The renderer received ticks 98 and 100, so its midpoint differs from tick 99.
    history.save(99, box(1, 90));
    const auto seen = history.sample(now, {99, 0}, {98, 100}, current);
    CHECK(seen[0].bounds[0].min[0] == 99);
}

TEST_CASE("shot view survives redundant encoding and cannot repeat with held input")
{
    MoveBatch batch;
    batch.count = 1;
    batch.moves[0].tick = 50;
    batch.moves[0].shotCount = 2;
    batch.moves[0].shots[0].fraction = 16000;
    batch.views[0][0] = ShotView{42, 32000, 70, 68};
    const auto encoded = encode_moves(batch);
    Reader reader(encoded);
    const auto decoded = decode_moves(reader);
    REQUIRE(decoded);
    CHECK(decoded->views == batch.views);
    MoveQueue queue;
    queue.insert(49, *decoded);
    ShotViews views;
    CHECK(queue.take(50, &views).shots[0].fraction == 16000);
    CHECK(views == batch.views[0]);
    CHECK(queue.take(51, &views).shotCount == 0);
    CHECK(views == ShotViews{});
    Reader truncated(std::string_view(encoded).substr(0, encoded.size() - 1));
    CHECK_FALSE(decode_moves(truncated));
}
