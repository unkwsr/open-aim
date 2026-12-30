#include <tuple>
#include <doctest/doctest.h>
#include "../client/throw_review.hpp"

TEST_CASE("Throw review preserves the original flight and stops at landing")
{
    aimval::ThrowReview<int> review;
    CHECK_FALSE(review.ready());
    review.record(10, 7, 1, false);
    review.record(10, 7, 2, false);
    review.record(10, 7, 3, true);
    review.record(10, 7, 4, true);
    REQUIRE(review.ready());
    CHECK(review.sample(0) == 1);
    CHECK(review.sample(1) == 2);
    CHECK(review.sample(200) == 3);
    review.record(20, 8, 9, false);
    CHECK_FALSE(review.ready());
    review.record(10, 7, 4, true);
    review.record(20, 8, 10, true);
    CHECK(review.sample(0) == 9);
    CHECK(review.sample(1) == 10);
}

TEST_CASE("Throw review forgets expired and incomplete paths on reset")
{
    aimval::ThrowReview<int> review;
    for (int i = 0; i < 5000; ++i) review.record(1, 0, i, i == 4999);
    CHECK_FALSE(review.ready());
    review.record(5001, 1, 20, true);
    REQUIRE(review.ready());
    review.clear();
    CHECK_FALSE(review.ready());
}
