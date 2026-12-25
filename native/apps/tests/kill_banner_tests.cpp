#include "../client/kill_banner_fx.hpp"
#include "../client/kill_banner_looks.hpp"
#include "../client/kill_banner_umg.hpp"
#include "../client/kill_feed_rules.hpp"
#include "../client/kill_banner_wings.hpp"
#include "av/core/kill_stage.hpp"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <limits>

namespace wings = aimval::kill_banner_wings;

TEST_CASE("Kill banner and kill sound share the wrapped kill stage")
{
    static_assert(av::kill_stage(1) == 1);
    CHECK(av::kill_stage(0) == 1);
    for (unsigned kill = 1; kill <= 5; ++kill) {
        CHECK(av::kill_stage(kill) == kill);
    }
    // Kill 6 starts over with the first kill sound, so the banner shows stage 1 too.
    CHECK(av::kill_stage(6) == 1);
    // A banner with one look counts to five, one with six looks to six; the sound stops at five.
    for (unsigned kill = 1; kill <= 12; ++kill) CHECK(av::kill_look(kill, 1) == av::kill_stage(kill));
    CHECK(av::kill_look(0, 6) == 1);
    CHECK(av::kill_look(5, 6) == 5);
    CHECK(av::kill_look(6, 6) == 6);
    CHECK(av::kill_look(7, 6) == 1);
    CHECK(av::kill_look(7, 7) == 7);
    CHECK(av::kill_look_sound(6) == 5);
    CHECK(av::kill_look_sound(4) == 4);
    aimval::kill_banner_looks::Table table;
    aimval::kill_banner_looks::add_skins(table, {{"skins", {{"gun-a", "six"}, {"gun-b", "one"}}}});
    table.game = {{"Six", {{"perKill", nlohmann::json::array({1, 2, 3, 4, 5, 6})}}}, {"One", {{"emblem", "x"}}}};
    CHECK(table.look("gun-a", 6) == 6);
    CHECK(table.look("gun-b", 6) == 1);
    CHECK(table.look("other", 6) == 1);
    CHECK(av::kill_stage(9) == 4);
    CHECK(av::kill_stage(10) == 5);
    CHECK(av::kill_stage(11) == 1);
    CHECK(av::kill_stage(std::numeric_limits<std::uint64_t>::max()) >= 1);
    CHECK(av::kill_stage(std::numeric_limits<std::uint64_t>::max()) <= 5);
}

TEST_CASE("Kill banner wing curves hold their ends and ease between keys")
{
    const wings::Curve cubic{{0., 0.f, wings::Interp::cubic}, {1., 10.f, wings::Interp::cubic}};
    CHECK(wings::evaluate(cubic, -1., 7.f) == doctest::Approx(0.f));
    CHECK(wings::evaluate(cubic, .5, 7.f) == doctest::Approx(5.f));
    CHECK(wings::evaluate(cubic, .25, 7.f) == doctest::Approx(10.f * (.0625f * (3.f - .5f))));
    CHECK(wings::evaluate(cubic, 2., 7.f) == doctest::Approx(10.f));
    const wings::Curve linear{{0., 0.f, wings::Interp::linear}, {1., 10.f, wings::Interp::linear}};
    CHECK(wings::evaluate(linear, .25, 0.f) == doctest::Approx(2.5f));
    const wings::Curve step{{0., 1.f, wings::Interp::constant}, {1., 3.f, wings::Interp::constant}};
    CHECK(wings::evaluate(step, .99, 0.f) == doctest::Approx(1.f));
    CHECK(wings::evaluate(step, 1., 0.f) == doctest::Approx(3.f));
    CHECK(wings::evaluate({}, .5, 7.f) == doctest::Approx(7.f));
    CHECK(wings::evaluate(cubic, std::numeric_limits<double>::quiet_NaN(), 7.f) ==
          doctest::Approx(0.f));
}

namespace {

nlohmann::json sample_tier(unsigned tier)
{
    return nlohmann::json::parse(R"({
      "tier": )" + std::to_string(tier) + R"(,
      "layers": [
        {"name": "Image_126", "texture": "FantasySovereign_Wings", "parent": "HorizontalBox_0",
         "renderTransform": {"Scale": {"X": 0, "Y": 1}}},
        {"name": "Tail", "texture": "Yokai_Tails_1A", "slotType": "CanvasPanelSlot",
         "offsets": {"Left": 40, "Top": 10, "Right": 20, "Bottom": 40},
         "parent": "Canvas", "file": "yokai/tails_1a.png"},
        {"name": "Emblem", "texture": "Yokai_Emblem_Standard", "parent": "Canvas",
         "offsets": {"Left": 10, "Top": 10, "Right": 80, "Bottom": 80}},
        {"name": "Frame", "texture": "Yokai_Frame_BG", "parent": "Canvas",
         "offsets": {"Bottom": 100}},
        {"name": "Canvas", "container": "CanvasPanel", "parent": "Holder",
         "renderTransform": {"Scale": {"X": 3, "Y": 3}}},
        {"name": "HorizontalBox_0", "container": "HorizontalBox", "parent": "Holder"},
        {"name": "Holder", "container": "Overlay", "parent": null}
      ],
      "animations": {
        "Show": {"start": 0, "end": 5, "tracks": [{"target": "Holder", "kind": "Byte",
          "channels": {"ByteCurve": [[0, 3, "constant"]]}}]},
        "Yokai_Animation_Intro": {"displayFps": 20, "start": -0.15, "end": 0.25, "tracks": [
          {"target": "Tail", "kind": "Color", "property": "ColorAndOpacity",
           "channels": {"AlphaCurve": [[-0.15, 0, "cubic"], [0.25, 1, "cubic"]]}},
          {"target": "Tail", "kind": "2DTransform", "property": "RenderTransform",
           "channels": {"Translation": [[-0.15, 30, "cubic"], [0.1, 0, "cubic"]],
                        "Rotation": [[-0.15, 90, "cubic"], [0.1, 0, "cubic"]]}}]},
        "Yokai_Animation_Outro": {"start": -0.15, "end": 0.25, "tracks": [
          {"target": "Tail", "kind": "Color", "property": "ColorAndOpacity",
           "channels": {"AlphaCurve": [[-0.15, 0, "cubic"], [0.25, 1, "cubic"]]}}]}
      }
    })");
}

} // namespace

TEST_CASE("Kill banner wings place layers around the frame center")
{
    nlohmann::json doc{{"source", "test"}, {"tiers", nlohmann::json::array()}};
    for (unsigned tier = 1; tier <= 6; ++tier) {
        doc["tiers"].push_back(sample_tier(tier));
    }
    doc["tiers"][2] = nullptr; // an unexported widget
    const auto parsed = wings::parse(doc);
    REQUIRE(parsed);
    CHECK(parsed->tiers.size() == 5);
    CHECK(parsed->origin[0] == doctest::Approx(50.f));
    CHECK(parsed->origin[1] == doctest::Approx(50.f));
    CHECK(parsed->frame_extent == doctest::Approx(300.f)); // 100 canvas units at 3x
    const auto& first = parsed->tiers.front();
    // Only the tail draws: the template wings, emblem and frame are the banner's own layers.
    REQUIRE(first.layers.size() == 1);
    CHECK(first.layers[0].file == "yokai/tails_1a.png");
    CHECK(first.intro.tracks.size() == 2); // the Byte Show track is dropped

    // Kill stage to widget: 1-4 as is, look 5 is widget 5, past the last widget the last one, missing widget 3 -> none.
    CHECK(wings::tier_for_look(*parsed, 1)->tier == 1);
    CHECK(wings::tier_for_look(*parsed, 3) == nullptr);
    CHECK(wings::tier_for_look(*parsed, 4)->tier == 4);
    CHECK(wings::tier_for_look(*parsed, 5)->tier == 5);
    CHECK(wings::tier_for_look(*parsed, 6)->tier == 6);
    CHECK(wings::tier_for_look(*parsed, 7)->tier == 6);

    // Born: the tail is transparent, so nothing draws.
    auto time = wings::timeline(first, 0., 2.108);
    CHECK(time.intro_time == doctest::Approx(-.15));
    CHECK_FALSE(time.outro_time);
    CHECK(wings::place(*parsed, first, time).empty());

    // Intro done: tail at its slot. Slot center (50, 30) canvas units, 3x about (50, 50)
    // -> (0, -60) holder units = (0, -0.2) frames; 20 x 40 units -> 60 x 120 = 0.2 x 0.4.
    time = wings::timeline(first, 1., 2.108);
    CHECK(time.intro_time == doctest::Approx(.25));
    auto placed = wings::place(*parsed, first, time);
    REQUIRE(placed.size() == 1);
    CHECK(placed[0].center_x == doctest::Approx(0.f));
    CHECK(placed[0].center_y == doctest::Approx(-.2f));
    CHECK(placed[0].width == doctest::Approx(.2f));
    CHECK(placed[0].height == doctest::Approx(.4f));
    CHECK(placed[0].rotation == doctest::Approx(0.f));
    CHECK(placed[0].color[3] == doctest::Approx(1.f));

    // Mid intro the tail is still offset to the right and rotated.
    placed = wings::place(*parsed, first, wings::timeline(first, .05, 2.108));
    REQUIRE(placed.size() == 1);
    CHECK(placed[0].center_x > 0.f);
    CHECK(placed[0].rotation > 0.f);

    // The outro plays backwards and ends with the banner: fully faded at the end.
    const auto& ace = parsed->tiers.back();
    time = wings::timeline(ace, 2.108, 2.108);
    REQUIRE(time.outro_time);
    CHECK(*time.outro_time == doctest::Approx(-.15));
    CHECK(wings::place(*parsed, ace, time).empty());
    CHECK_FALSE(wings::timeline(ace, 1.5, 2.108).outro_time);
}

TEST_CASE("Kill banner wings hang from the alignment point of their slot")
{
    // Three slots at the same canvas position: by its corner, by its center, and outside of itself (Midas' ace shards).
    const auto parsed = wings::parse(nlohmann::json::parse(R"({"tiers": [{"tier": 6, "layers": [
        {"name": "Corner", "file": "a.png", "offsets": {"Left": 50, "Top": 50, "Right": 20, "Bottom": 20}},
        {"name": "Center", "file": "a.png", "offsets": {"Left": 50, "Top": 50, "Right": 20, "Bottom": 20},
         "alignment": {"X": 0.5, "Y": 0.5}},
        {"name": "Shard", "file": "a.png", "offsets": {"Right": 20, "Bottom": 20},
         "alignment": {"X": -1.75, "Y": -1.75}}]}]})"));
    REQUIRE(parsed);
    const auto placed = wings::place(*parsed, parsed->tiers[0], {});
    REQUIRE(placed.size() == 3);
    CHECK(placed[0].center_x * parsed->frame_extent == doctest::Approx(10));
    CHECK(placed[1].center_x == doctest::Approx(0));
    CHECK(placed[1].center_y == doctest::Approx(0));
    CHECK(placed[2].center_x * parsed->frame_extent == doctest::Approx(-5));
    CHECK(placed[2].center_y * parsed->frame_extent == doctest::Approx(-5));
}

TEST_CASE("Kill banner wings reject malformed documents")
{
    CHECK_FALSE(wings::parse(nlohmann::json{}));
    CHECK_FALSE(wings::parse(nlohmann::json::array()));
    CHECK_FALSE(wings::parse(nlohmann::json{{"tiers", 3}}));
    CHECK_FALSE(wings::parse(nlohmann::json{{"tiers", {nullptr, 1, "x"}}}));
    const auto loose = wings::parse(nlohmann::json::parse(
        R"({"tiers": [{"layers": [{"name": "T", "file": "a.png", "offsets": {"Left": "x"}},
                                  {"file": "nameless.png"}],
                       "animations": {"Yokai_Animation_Intro": {"tracks": [{"kind": "Color",
                         "target": "T", "channels": {"AlphaCurve": [[0, "bad"], 5]}}]}}}]})"));
    REQUIRE(loose);
    REQUIRE(loose->tiers.size() == 1);
    CHECK(loose->tiers[0].tier == 1);
    REQUIRE(loose->tiers[0].layers.size() == 1);
    CHECK(loose->tiers[0].layers[0].left == doctest::Approx(0.f));
    CHECK(loose->frame_extent == doctest::Approx(300.f));
    CHECK(wings::place(*loose, loose->tiers[0], wings::timeline(loose->tiers[0], 0., 2.)).size() == 1);
}

TEST_CASE("Kill banner Yokai wings data parses")
{
#ifdef AV_TEST_SOURCE_ROOT
    const std::filesystem::path root = AV_TEST_SOURCE_ROOT;
#else
    const std::filesystem::path root = ".";
#endif
    for (const char* family : {"yokai", "yokai-v1", "yokai-v2", "yokai-v3"}) {
        const auto path = root / "data/ui/killbanner-wings" / (std::string(family) + ".json");
        std::ifstream file(path);
        if (!file) {
            MESSAGE("skipped, missing " << path.string());
            continue;
        }
        const auto parsed = wings::parse(nlohmann::json::parse(file));
        REQUIRE(parsed);
        CHECK(parsed->tiers.size() == 6);
        CHECK(parsed->frame_extent == doctest::Approx(300.f));
        for (const auto& tier : parsed->tiers) {
            CHECK(!tier.layers.empty());
            CHECK(tier.intro.length() == doctest::Approx(.4).epsilon(.02));
            for (const auto& layer : tier.layers) {
                CHECK(layer.file.starts_with(std::string(family) + "/tails_"));
            }
            // Intro end: some tail is visible for every kill.
            CHECK(!wings::place(*parsed, tier, wings::timeline(tier, 1., 2.108)).empty());
        }
        CHECK(wings::tier_for_look(*parsed, 5)->tier == 5);
        CHECK(wings::tier_for_look(*parsed, 6)->tier == 6);
    }
}

namespace {

namespace umg = aimval::kill_banner_umg;
namespace curve = aimval::kill_banner_curve;

std::filesystem::path data_root()
{
#ifdef AV_TEST_SOURCE_ROOT
    return std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/ui";
#else
    return std::filesystem::path("data/ui");
#endif
}

std::optional<nlohmann::json> read_data(const char* name)
{
    std::ifstream file(data_root() / name);
    if (!file) {
        return std::nullopt;
    }
    return nlohmann::json::parse(file);
}

} // namespace

TEST_CASE("Kill banner curves use the exported Hermite tangents")
{
    const auto parsed = curve::parse(nlohmann::json::parse(
        R"({"c": [[1, 0, "cubic", [0, 4]], [0, 0, "linear"], [2, 0, "cubic", [-4, 0]], [3, 6]]})"),
        "c");
    REQUIRE(parsed);
    REQUIRE(parsed->size() == 4);
    CHECK((*parsed)[0].time == doctest::Approx(0.)); // sorted
    CHECK((*parsed)[1].leave == doctest::Approx(4.f));
    CHECK((*parsed)[2].arrive == doctest::Approx(-4.f));
    // Linear 0 -> 0, then a Hermite bump: h10 * span * leave + h11 * span * arrive at t = .5
    // = .125 * 4 + (-.125) * (-4) = 1.
    CHECK(curve::evaluate(*parsed, .5, 9.f) == doctest::Approx(0.f));
    CHECK(curve::evaluate(*parsed, 1.5, 9.f) == doctest::Approx(1.f));
    // A key without an interp string is cubic with zero tangents: smoothstep.
    CHECK(curve::evaluate(*parsed, 2.5, 9.f) == doctest::Approx(3.f));
    CHECK_FALSE(curve::parse(nlohmann::json::parse(R"({"c": [[0, "x"], 1]})"), "c"));
    CHECK_FALSE(curve::parse(nlohmann::json::array(), "c"));
}

TEST_CASE("Kill banner pips follow KillBanner_Wheel's slice rules")
{
    const umg::Spec spec;
    CHECK(umg::pip_count(spec, 0) == 1);
    CHECK(umg::pip_count(spec, 4) == 4);
    CHECK(umg::pip_count(spec, 9) == 7);
    CHECK(umg::pip_angle(spec, 0, 1) == doctest::Approx(0.f));
    CHECK(umg::pip_angle(spec, 0, 2) == doctest::Approx(90.f));
    CHECK(umg::pip_angle(spec, 1, 2) == doctest::Approx(-90.f));
    CHECK(umg::pip_angle(spec, 1, 3) == doctest::Approx(-120.f));
    CHECK(umg::pip_angle(spec, 3, 4) == doctest::Approx(-270.f));
    CHECK(umg::pip_angle(spec, 1, 5) == doctest::Approx(-72.f));
    CHECK(umg::pip_angle(spec, 6, 7) == doctest::Approx(-360.f)); // 7th slice wraps over the 1st

    // Spin: nothing for one kill; FInterpTo toward -360 / kills (speed 8) or 720 (ace, speed 5).
    CHECK(umg::spin_angle(spec, 1, 1.) == doctest::Approx(0.f));
    CHECK(umg::spin_angle(spec, 4, 0.) == doctest::Approx(0.f));
    const float early = umg::spin_angle(spec, 4, .1);
    CHECK(early < 0.f);
    CHECK(early > -90.f);
    CHECK(umg::spin_angle(spec, 4, .2) < early);
    CHECK(umg::spin_angle(spec, 4, 3.) == doctest::Approx(-90.f));
    CHECK(umg::spin_angle(spec, 5, .5) > 360.f);
    CHECK(umg::spin_angle(spec, 5, 5.) == doctest::Approx(720.f));
    CHECK(umg::spin_angle(spec, 3, std::numeric_limits<double>::quiet_NaN()) == 0.f);
}

TEST_CASE("Kill banner reuses one widget and restarts its intro per kill")
{
    umg::Spec spec;
    spec.intro.start = -.02;
    spec.intro.end = 2.26;
    umg::Banner banner;
    CHECK_FALSE(umg::alive(spec, banner, 0.));
    CHECK_FALSE(umg::trigger(spec, banner, 1, false, 10.));
    CHECK(umg::alive(spec, banner, 11.));
    // Second kill inside the banner's life: same widget, the frame keeps its first dissolve.
    CHECK(umg::trigger(spec, banner, 2, true, 11.));
    CHECK(banner.shown == doctest::Approx(10.));
    CHECK(banner.trigger == doctest::Approx(11.));
    CHECK(banner.kills == 2);
    CHECK(banner.headshot);
    CHECK(umg::lifetime(spec, 2) == doctest::Approx(2.28));
    CHECK_FALSE(umg::alive(spec, banner, 13.3));
    // The ace leaves as fast as every other kill (VALORANT holds it for 2.28 / 0.3 s).
    CHECK(umg::lifetime(spec, 5) == doctest::Approx(2.28));
    CHECK_FALSE(umg::trigger(spec, banner, 5, false, 20.));
    CHECK(umg::alive(spec, banner, 22.));
    CHECK_FALSE(umg::alive(spec, banner, 22.3));
    CHECK(banner.shown == doctest::Approx(20.));
    // A clock that went backwards (new drill) kills the banner.
    CHECK_FALSE(umg::alive(spec, banner, 1.));
}

TEST_CASE("Kill banner families come from KillBannerData")
{
    CHECK(umg::normalized("default") == "base");
    CHECK(umg::normalized("afterglow2-v1") == umg::normalized("Afterglow2_V1"));
    CHECK(umg::asset_name("UI/InGame/KillBanner/Base/Assets/Base_KillPip_Hover") ==
          "Base_KillPip_Hover");
    const auto families = read_data("killbanner-families.json");
    if (!families) {
        MESSAGE("skipped, missing killbanner-families.json");
        return;
    }
    const auto base = umg::family_from(*families, "default");
    REQUIRE(base);
    CHECK(base->slice_radius == doctest::Approx(138.f));
    CHECK(base->headshot_offset[1] == doctest::Approx(-20.f));
    CHECK(base->has_ring);
    CHECK(umg::asset_name(base->pip_glow) == "Base_KillPip_Hover");
    const auto rgx = umg::family_from(*families, "afterglow2-v1");
    REQUIRE(rgx);
    CHECK(rgx->slice_radius == doctest::Approx(147.f));
    CHECK(rgx->primary[0] == doctest::Approx(.6549f));
    CHECK_FALSE(umg::family_from(*families, "no-such-family"));
    // Every killbanner-game.json family that names game data resolves.
    if (const auto config = read_data("killbanner-game.json")) {
        for (const auto& [id, ignored] : config->at("families").items()) {
            if (!umg::family_from(*families, id)) {
                MESSAGE("no KillBannerData for " << id);
            }
        }
    }
}

TEST_CASE("Kill banner pose follows VALORANT's widget animations")
{
    const auto doc = read_data("killbanner-umg.json");
    if (!doc) {
        MESSAGE("skipped, missing killbanner-umg.json");
        return;
    }
    const auto spec = umg::parse(*doc);
    REQUIRE(spec);
    CHECK_FALSE(umg::parse(nlohmann::json::object()));
    CHECK(spec->holder_scale == doctest::Approx(.85f));
    CHECK(spec->anchor_y == doctest::Approx(.8f));
    CHECK(spec->frame_fade_in == doctest::Approx(.3));
    CHECK(spec->ring_fade_in == doctest::Approx(.5));
    CHECK(spec->emblem_fade_in == doctest::Approx(.02));
    CHECK(spec->emblem_fade_out == doctest::Approx(.3));
    CHECK(spec->ring_dissolve == "T_Mask_Ramp_TopDown");
    CHECK(spec->mark_box == doctest::Approx(128.f));
    CHECK(spec->mark_scale == doctest::Approx(.3f));
    CHECK(spec->intro.event("TriggerWheelSpin", 0.) == doctest::Approx(.75));
    CHECK(spec->intro.event("TriggerFX", 0.) == doctest::Approx(.15));
    CHECK_FALSE(spec->flicker.empty());
    CHECK_FALSE(spec->pip_lit.empty());

    umg::Family family;
    family.primary = {0.f, 0.f, 1.f};
    family.slice_radius = 138.f;
    umg::Banner banner;
    umg::trigger(*spec, banner, 1, false, 0.);

    auto pose = umg::evaluate(*spec, banner, family, 0.);
    REQUIRE(pose.visible);
    CHECK(pose.y == doctest::Approx(-30.f)); // drops in from 30 px above
    CHECK(pose.opacity == doctest::Approx(1.f));
    CHECK(pose.wheel_opacity == doctest::Approx(0.f));
    CHECK(pose.frame_dissolve == doctest::Approx(0.f));
    REQUIRE(pose.pips.size() == 1);
    CHECK(pose.pips[0].radius == doctest::Approx(69.f));
    CHECK(pose.glow_tint[0] == doctest::Approx(.75f));
    CHECK(pose.glow_tint[2] == doctest::Approx(1.f));
    CHECK_FALSE(pose.headshot);

    pose = umg::evaluate(*spec, banner, family, 1.);
    CHECK(pose.y == doctest::Approx(0.f));
    CHECK(pose.wheel_opacity == doctest::Approx(1.f));
    CHECK(pose.wheel_scale_x == doctest::Approx(1.f));
    CHECK(pose.frame_dissolve == doctest::Approx(1.f));
    CHECK(pose.badge_dissolve == doctest::Approx(1.f));
    CHECK(pose.pips[0].offset == doctest::Approx(0.f)); // settled on the slice radius
    CHECK(pose.pips[0].glow_opacity == doctest::Approx(.6f));
    CHECK(pose.reticle_opacity == doctest::Approx(0.f)); // body shot: no mark
    CHECK(pose.emblem_color[1] == doctest::Approx(1.f));

    // Fade out with the GlobalHolder, then gone.
    CHECK(umg::evaluate(*spec, banner, family, 2.2).opacity == doctest::Approx(0.f));
    CHECK_FALSE(umg::evaluate(*spec, banner, family, 2.4).visible);

    // Headshot: mark at 2x on the emblem at TriggerFX, 1x after 0.25 s, red after the flicker.
    umg::trigger(*spec, banner, 3, true, 10.);
    const double fx = 10. + umg::real_at(*spec, 3, .15);
    pose = umg::evaluate(*spec, banner, family, fx - .01);
    CHECK(pose.reticle_opacity == doctest::Approx(0.f));
    pose = umg::evaluate(*spec, banner, family, fx);
    CHECK(pose.reticle_opacity == doctest::Approx(1.f));
    CHECK(pose.reticle_scale_x == doctest::Approx(2.f));
    CHECK(pose.emblem_color[1] == doctest::Approx(0.f)); // emblem starts red
    CHECK(pose.badge_scale_x == doctest::Approx(1.155f));
    pose = umg::evaluate(*spec, banner, family, fx + .25);
    CHECK(pose.reticle_scale_x == doctest::Approx(1.f));
    pose = umg::evaluate(*spec, banner, family, fx + .6);
    CHECK(pose.mark_color[0] == doctest::Approx(1.f));
    CHECK(pose.mark_color[1] == doctest::Approx(0.f));
    CHECK(pose.emblem_color[1] == doctest::Approx(1.f)); // emblem back to white
    CHECK(pose.mark_size == doctest::Approx(128.f * .3f));
    CHECK(pose.mark_offset[1] == doctest::Approx(-20.f));
    REQUIRE(pose.pips.size() == 3);
    CHECK(pose.spin < 0.f); // spinning toward -120 after TriggerWheelSpin
    CHECK(pose.spin > -120.f);
}

TEST_CASE("Kill banner pips wrap with the kill sound")
{
    const auto doc = read_data("killbanner-umg.json");
    if (!doc) {
        MESSAGE("skipped, missing killbanner-umg.json");
        return;
    }
    const auto spec = umg::parse(*doc);
    REQUIRE(spec);
    umg::Banner banner;
    const umg::Family family;
    double now = 0.;
    const unsigned expected[] = {1, 2, 3, 4, 5, 1, 2, 3, 4, 5, 1};
    for (unsigned kill = 1; kill <= 11; ++kill, now += .5) {
        const auto stage = av::kill_stage(kill);
        const bool reused = umg::trigger(*spec, banner, stage, kill % 2 == 0, now);
        CHECK(reused == (kill != 1));
        const auto pose = umg::evaluate(*spec, banner, family, now + .2);
        CHECK(pose.pips.size() == expected[kill - 1]);
        CHECK(pose.headshot == (kill % 2 == 0));
    }
}

TEST_CASE("Kill banner flipbooks follow the kill stage")
{
    namespace fx = aimval::kill_banner_fx;
    const auto doc = read_data("killbanner-umg.json");
    const auto books = read_data("killbanner-fx.json");
    if (!doc || !books) {
        MESSAGE("skipped, missing kill banner data");
        return;
    }
    const auto spec = umg::parse(*doc);
    REQUIRE(spec);
    const auto library = fx::parse(*books);
    REQUIRE(library.books.contains("HeroFlame"));
    const auto& flame = library.books.at("HeroFlame");
    CHECK(flame.at(0.).empty());                   // starts blank for two ticks
    CHECK_FALSE(flame.at(2. / flame.fps).empty()); // then burns
    CHECK(flame.at(flame.seconds()).empty());      // once, no loop
    CHECK(flame.at(-1.).empty());

    const auto tiers = fx::tier_books(library, nullptr);
    CHECK(tiers[0] == "Tier0");
    const auto none = nlohmann::json::parse(R"({"flipbooks": []})");
    CHECK(fx::tier_books(library, &none)[2].empty());

    // Layers 0.25 s after TriggerFX: flame; flame and two sparks; the ace adds four cross
    // sparks and the large ones. Kill 6 is back to the flame.
    const std::size_t expected[] = {1, 3, 3, 3, 8, 1, 3, 3, 3, 8, 1, 3};
    umg::Banner banner;
    for (unsigned kill = 1; kill <= 12; ++kill) {
        CAPTURE(kill);
        const double now = kill * 10.;
        umg::trigger(*spec, banner, av::kill_stage(kill), false, now);
        CHECK(fx::evaluate(library, *spec, banner, tiers, now).empty());
        const double at = umg::real_at(*spec, banner.kills, spec->intro.event("TriggerFX", .15));
        const auto layers = fx::evaluate(library, *spec, banner, tiers, now + at + .25);
        CHECK(layers.size() == expected[kill - 1]);
    }
}

TEST_CASE("Twelve kills in a row never stay on the ace")
{
    const auto doc = read_data("killbanner-umg.json");
    if (!doc) {
        MESSAGE("skipped, missing killbanner-umg.json");
        return;
    }
    const auto spec = umg::parse(*doc);
    REQUIRE(spec);
    umg::Banner banner;
    const umg::Family family;
    const double spin[] = {0., -180., -120., -90., 720.};
    double now = 0.;
    for (unsigned kill = 1; kill <= 12; ++kill, now += 1.2) {
        const unsigned stage = (kill - 1) % 5 + 1;
        CAPTURE(kill);
        umg::trigger(*spec, banner, av::kill_stage(kill), false, now);
        CHECK(banner.kills == stage);
        CHECK(umg::pip_count(*spec, banner.kills) == stage);
        // Only kills 5 and 10 use the slow ace intro and the ace spin.
        CHECK(umg::play_rate(*spec, banner.kills) == doctest::Approx(1.));
        CHECK(umg::spin_angle(*spec, banner.kills, 6.) == doctest::Approx(spin[stage - 1]));
        const auto pose = umg::evaluate(*spec, banner, family, now + .5);
        REQUIRE(pose.visible);
        CHECK(pose.pips.size() == stage);
    }
}

TEST_CASE("Kill feed shortens long names on whole letters and lets rows leave")
{
    using namespace aimval::kill_feed;
    CHECK(short_name("Reyna") == "Reyna");
    CHECK(short_name("1234567890123456") == "1234567890123456");
    CHECK(short_name("12345678901234567") == "123456789012345...");
    CHECK(short_name("\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9", 3) == "\xc3\xa9\xc3\xa9...");
    CHECK(presence(0) == 1.f);
    CHECK(presence(lifetime - leave_seconds) == 1.f);
    CHECK(presence(lifetime) == 0.f);
}
