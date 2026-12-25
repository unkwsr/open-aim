#include "../client/studio_shot.hpp"

#include <doctest/doctest.h>

#include <stdexcept>
#include <vector>

using namespace aimval::studio;

TEST_CASE("Collection still canvas keeps the small tile's proportions")
{
    const auto c = canvas(1600);
    CHECK(c.width == 1600);
    CHECK(c.height == 693);
    CHECK(c.fit_width == doctest::Approx(1600 * 1120 / 1200.0));
    CHECK(c.fit_height == doctest::Approx(693 * 460 / 520.0));
    const auto tile = canvas(1200);
    CHECK(tile.height == 520);
    CHECK(tile.fit_width == doctest::Approx(1120));
    CHECK(tile.fit_height == doctest::Approx(460));
    CHECK_THROWS_AS(canvas(100), std::runtime_error);
    CHECK_THROWS_AS(canvas(5000), std::runtime_error);
}

TEST_CASE("Collection still fit takes the tighter side")
{
    const auto c = canvas(1200);
    // A long rifle is held by its length, a short tall knife by its height.
    CHECK(fit_scale(c, 1.12f, .2f) == doctest::Approx(1000));
    CHECK(fit_scale(c, .2f, .46f) == doctest::Approx(1000));
    CHECK_THROWS_AS(fit_scale(c, 0, 1), std::runtime_error);
}

TEST_CASE("Collection still finds the gun's pixels")
{
    std::vector<unsigned char> rgba(8 * 4 * 4, 0);
    rgba[(1 * 8 + 2) * 4 + 3] = 255;
    rgba[(2 * 8 + 5) * 4 + 3] = 200;
    rgba[(3 * 8 + 7) * 4 + 3] = 10; // below the threshold, like the tile maker's
    const auto box = alpha_box(rgba, 8, 4);
    REQUIRE(box);
    CHECK(box->x0 == 2);
    CHECK(box->y0 == 1);
    CHECK(box->x1 == 6);
    CHECK(box->y1 == 3);
    CHECK_FALSE(alpha_box(std::vector<unsigned char>(8 * 4 * 4, 0), 8, 4));
}

TEST_CASE("Collection still matte reads coverage from the black and white frames")
{
    // 2x2 pixels into one: solid red, a grey covering about half, and two empty pixels.
    const std::vector<unsigned char> black{255, 0, 0, 0, 60, 60, 60, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    const std::vector<unsigned char> white{255, 0, 0, 0, 186, 186, 186, 0, 255, 255, 255, 0,
                                           255, 255, 255, 0};
    const auto out = matte(black, white, 2, 2, 2);
    REQUIRE(out.size() == 4);
    // Coverage (1 + 129/255 + 0 + 0) / 4; colour is the premultiplied mean over it.
    CHECK(out[3] == 96);
    CHECK(out[0] == 209); // (255 + 60) / 384 * 255
    CHECK(out[1] == 40);
    CHECK_THROWS_AS(matte(black, white, 2, 2, 3), std::runtime_error);
}
