#include "../../engine/render/viewmodel/glow_math.hpp"

#include <doctest/doctest.h>

#include <cmath>

namespace glow = av::glow;
using nlohmann::json;

TEST_CASE("Weapon glow levels map to bloom strength with medium as authored")
{
    CHECK(glow::level_strength(glow::level_off) == 0.f);
    CHECK(glow::level_strength(glow::level_default) == 1.f);
    CHECK(glow::level_strength(1) > 0.f);
    CHECK(glow::level_strength(1) < 1.f);
    CHECK(glow::level_strength(3) > 1.f);
    // Out of range values clamp instead of reading past the table.
    CHECK(glow::level_strength(-5) == 0.f);
    CHECK(glow::level_strength(42) == glow::level_strength(glow::level_max));
    CHECK(std::string(glow::level_name(2)) == "medium");
}

TEST_CASE("Weapon glow level parsing accepts numbers, booleans and names only")
{
    CHECK(glow::parse_level(json(0)) == 0);
    CHECK(glow::parse_level(json(3)) == 3);
    CHECK_FALSE(glow::parse_level(json(4)).has_value());
    CHECK_FALSE(glow::parse_level(json(-1)).has_value());
    CHECK(glow::parse_level(json(true)) == glow::level_default);
    CHECK(glow::parse_level(json(false)) == glow::level_off);
    CHECK(glow::parse_level(json("low")) == 1);
    CHECK(glow::parse_level(json("high")) == 3);
    CHECK_FALSE(glow::parse_level(json("ultra")).has_value());
    CHECK_FALSE(glow::parse_level(json(1.5)).has_value());
    CHECK_FALSE(glow::parse_level(json()).has_value());
}

TEST_CASE("Bloom mip chain starts at half size and halves down to six levels")
{
    const auto chain = glow::mip_chain(1920, 1080);
    REQUIRE(chain.size() == 6);
    CHECK(chain[0] == glow::Size{960, 540});
    CHECK(chain[1] == glow::Size{480, 270});
    CHECK(chain[2] == glow::Size{240, 135});
    CHECK(chain[3] == glow::Size{120, 68});
    CHECK(chain[4] == glow::Size{60, 34});
    CHECK(chain[5] == glow::Size{30, 17});

    // 4:3 stretched frames are just another size.
    const auto stretched = glow::mip_chain(1440, 1080);
    REQUIRE(stretched.size() == 6);
    CHECK(stretched[0] == glow::Size{720, 540});

    // Odd sizes round up so the last texel is never dropped.
    CHECK(glow::mip_chain(5, 3)[0] == glow::Size{3, 2});
    // Tiny frames stop at 1x1.
    const auto tiny = glow::mip_chain(4, 2);
    REQUIRE(tiny.size() == 2);
    CHECK(tiny.back() == glow::Size{1, 1});
    CHECK(glow::mip_chain(0, 1080).empty());
    CHECK(glow::mip_chain(64, 64, 3).size() == 3);
}

TEST_CASE("Bloom threshold has a soft knee and passes bright emission")
{
    const float threshold = .5f, knee = .25f;
    CHECK(glow::threshold_weight(0.f, threshold, knee) == 0.f);
    CHECK(glow::threshold_weight(.2f, threshold, knee) == 0.f);
    // Inside the knee: a small, growing share.
    const float low = glow::threshold_weight(.4f, threshold, knee);
    const float mid = glow::threshold_weight(.5f, threshold, knee);
    CHECK(low > 0.f);
    CHECK(mid > low);
    // At the threshold the knee passes knee / 4 of light: 0.0625 of a 0.5 peak.
    CHECK(mid == doctest::Approx(.125f));
    // Well above: (peak - threshold) / peak.
    CHECK(glow::threshold_weight(4.f, threshold, knee) == doctest::Approx(3.5f / 4.f));
    // Monotonic in the peak.
    float last = 0.f;
    for (float peak = 0.f; peak < 6.f; peak += .05f) {
        const float light = glow::threshold_weight(peak, threshold, knee) * peak;
        CHECK(light >= last - 1e-5f);
        last = light;
    }
    CHECK(glow::threshold_weight(NAN, threshold, knee) == 0.f);
}

TEST_CASE("Glow look reads manifest overrides and clamps them")
{
    const glow::Look defaults;
    const auto same = glow::parse_look(json());
    CHECK(same.threshold == defaults.threshold);
    CHECK(same.strength == defaults.strength);

    const auto look = glow::parse_look(json{{"threshold", .8}, {"strength", 9},
                                            {"radius", -1}, {"fx", "lots"}, {"knee", .1}});
    CHECK(look.threshold == doctest::Approx(.8f));
    CHECK(look.strength == 4.f);
    CHECK(look.radius == 0.f);
    CHECK(look.fx == defaults.fx);
    CHECK(look.knee == doctest::Approx(.1f));
}

TEST_CASE("Emissive pulse and pan come from the material entry")
{
    const auto still = glow::parse_emissive_motion(json{{"name", "body"}});
    CHECK_FALSE(still.pulses());
    CHECK_FALSE(still.pans());
    CHECK(glow::emissive_pulse(still, 12.f) == 1.f);
    CHECK(glow::emissive_pan(still, 12.f) == std::array<float, 2>{0.f, 0.f});

    const auto motion = glow::parse_emissive_motion(json::parse(R"({
        "emissivePulse": {"hz": 0.5, "min": 0.25, "max": 1.0},
        "emissivePan": [0.25, -0.5]
    })"));
    REQUIRE(motion.pulses());
    REQUIRE(motion.pans());
    CHECK(glow::emissive_pulse(motion, 0.f) == doctest::Approx(.25f));
    CHECK(glow::emissive_pulse(motion, 1.f) == doctest::Approx(1.f));
    CHECK(glow::emissive_pulse(motion, 2.f) == doctest::Approx(.25f));
    CHECK(glow::emissive_pulse(motion, .5f) == doctest::Approx(.625f));
    for (float t = 0.f; t < 30.f; t += .37f) {
        const float pulse = glow::emissive_pulse(motion, t);
        CHECK(pulse >= .25f - 1e-5f);
        CHECK(pulse <= 1.f + 1e-5f);
    }
    // Long sessions keep the cycle (wrapped, not drifting).
    CHECK(glow::emissive_pulse(motion, 200000.f) == doctest::Approx(.25f).epsilon(1e-3));

    const auto pan = glow::emissive_pan(motion, 3.f);
    CHECK(pan[0] == doctest::Approx(.75f));
    CHECK(pan[1] == doctest::Approx(.5f));
    CHECK(glow::emissive_pan(motion, 1000.f)[0] >= 0.f);
    CHECK(glow::emissive_pan(motion, 1000.f)[0] < 1.f);

    // Bad data keeps the old constant look.
    const auto bad = glow::parse_emissive_motion(json{{"emissivePulse", 3},
                                                      {"emissivePan", {"a", 1}}});
    CHECK_FALSE(bad.pulses());
    CHECK_FALSE(bad.pans());
}

TEST_CASE("A manifest glow look lifts a vfx layer's bloom and never weakens it")
{
    const glow::Look look = glow::parse_look(json{{"threshold", .35}, {"knee", .3}, {"strength", 1.1}});
    const auto lifted = glow::effects_bloom(look, {1.f, .4f, .1f, .4f});
    CHECK(lifted[0] == doctest::Approx(.35f));
    CHECK(lifted[1] == doctest::Approx(1.1f));
    CHECK(lifted[2] == doctest::Approx(.3f));
    CHECK(lifted[3] == doctest::Approx(.4f)); // the authored blur size stays
    // An effect layer that already blooms more keeps its own threshold and strength.
    const auto kept = glow::effects_bloom(look, {.2f, 1.5f, .1f, .6f});
    CHECK(kept[0] == doctest::Approx(.2f));
    CHECK(kept[1] == doctest::Approx(1.5f));
}

TEST_CASE("Additive light parts bloom only while the weapon glow is on")
{
    CHECK_FALSE(glow::blooms_additive(-1)); // captures and tests keep their old pixels
    CHECK_FALSE(glow::blooms_additive(glow::level_off));
    for (int level = 1; level <= glow::level_max; ++level) CHECK(glow::blooms_additive(level));
}

TEST_CASE("Fresnel glow and glass environment come from the material entry, off by default")
{
    CHECK_FALSE(glow::parse_fresnel_glow(json{{"name", "body"}}).on);
    CHECK_FALSE(glow::parse_fresnel_glow(json{{"fresnelGlow", {{"color", {1, "a", 0}}}}}).on);
    CHECK_FALSE(glow::parse_fresnel_glow(json{{"fresnelGlow", {{"color", {0, 0, 0}}, {"intensity", 2}}}}).on);
    const auto f = glow::parse_fresnel_glow(json::parse(R"({"fresnelGlow": {"color": [3, 2.58, 0], "intensity": 0.25, "exponent": 10}})"));
    REQUIRE(f.on);
    CHECK(f.rgb[0] == doctest::Approx(.75f));
    CHECK(f.rgb[1] == doctest::Approx(.645f));
    CHECK(f.rgb[2] == doctest::Approx(0.f));
    CHECK(f.exponent == doctest::Approx(10.f));
    CHECK_FALSE(f.ramp);
    CHECK(glow::parse_fresnel_glow(json::parse(R"({"fresnelGlow": {"color": [1, 1, 1], "ramp": true}})")).ramp);

    CHECK_FALSE(glow::parse_glass_env(json{{"mode", "glass"}, {"rim", .35}}));
    const auto env = glow::parse_glass_env(json::parse(R"({"mode": "glass", "env": {"tint": [0.35, 0.52, 1.75]}})"));
    REQUIRE(env);
    CHECK((*env)[2] == doctest::Approx(1.75f));
    CHECK(glow::parse_glass_env(json::parse(R"({"env": {}})")) == std::array<float, 3>{1.f, 1.f, 1.f});
}

TEST_CASE("glow: glass with a logo inside")
{
    const auto live = json::parse(R"({"mode": "logo", "at": [3, 0, 14], "step": [0.5, 0, 0], "across": [0, 1, 0],
        "down": [0, 0, -1], "normal": [-1, 0, 0], "inner": [1, 0.9, 0], "outer": [1, 0.1, -1], "center": [1, 0.25],
        "radius": 0.5, "hardness": 2, "strength": 3, "killStrength": 15, "killSeconds": 1, "outline": 0.2,
        "reflection": [0.1, 0.1, 0.2]})");
    const auto g = glow::parse_logo_glass(live);
    REQUIRE(g);
    CHECK(g->data[0] == std::array<float, 4>{3.f, 0.f, 14.f, 3.f});
    CHECK(g->data[1][3] == doctest::Approx(15.f));
    CHECK(g->data[2][3] == doctest::Approx(1.f));
    CHECK(g->data[3][3] == doctest::Approx(.25f));
    CHECK(g->data[4][3] == doctest::Approx(2.f));
    CHECK(g->data[6][2] == 0.f); // no negative light
    CHECK(g->reflection);
    CHECK(g->flash == doctest::Approx(1.f));
    CHECK(g->data[7][3] == 0.f);
    CHECK(g->shards < 0.f); // the Vandal has none
    auto broken = live;
    broken["normal"] = "x";
    CHECK_FALSE(glow::parse_logo_glass(broken));
    auto bare = live;
    bare.erase("killStrength");
    bare.erase("reflection");
    bare["bothSides"] = true;
    bare["shards"] = .125;
    CHECK(glow::parse_logo_glass(bare)->shards == doctest::Approx(.125f));
    CHECK(glow::parse_logo_glass(bare)->data[7][3] == 1.f);
    CHECK(glow::parse_logo_glass(bare)->data[1][3] == doctest::Approx(3.f)); // a kill changes nothing
    CHECK_FALSE(glow::parse_logo_glass(bare)->reflection);
}

TEST_CASE("liquid core: a ring after every kill, gold from the 24th on") {
    const auto none = glow::liquid_core(0, 0.f, 7.f);
    CHECK(none.steps == 0.f);
    CHECK(none.gold == 0.f);
    CHECK(none.flow == 7.f);
    const auto half = glow::liquid_core(13, 1.05f, 7.f);
    CHECK(half.steps == 4.f);
    CHECK(half.pulse == doctest::Approx(.46f));
    CHECK(half.gold == 0.f);
    CHECK(glow::liquid_core(23, 9.f, 7.f).gold == 0.f);
    CHECK(glow::liquid_core(24, .05f, 7.f).gold == 0.f);
    CHECK(glow::liquid_core(24, .2f, 7.f).gold == doctest::Approx(.5f));
    CHECK(glow::liquid_core(24, 5.f, 7.f).gold == 2.f);
    CHECK(glow::liquid_core(24, 5.f, 7.f).flow == 0.f);
    CHECK(glow::liquid_core(40, .1f, 7.f).gold == 2.f);
    CHECK(glow::liquid_core(40, .1f, 7.f).steps == 8.f);
}
