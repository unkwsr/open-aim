#include "av/core/skin_state.hpp"

#include <doctest/doctest.h>

namespace ss = av::skin_state;
using nlohmann::json;

TEST_CASE("Skin state curves interpolate, step and clamp")
{
    ss::Curve c;
    c.points = {{0, 0}, {1, .25f}, {5, 1}};
    CHECK(c.sample(-3) == doctest::Approx(0));
    CHECK(c.sample(.5f) == doctest::Approx(.125f));
    CHECK(c.sample(3) == doctest::Approx(.625f));
    CHECK(c.sample(9) == doctest::Approx(1));
    c.interp = ss::Interp::step;
    CHECK(c.sample(.5f) == doctest::Approx(0));
    CHECK(c.sample(4.9f) == doctest::Approx(.25f));
    CHECK(c.sample(5) == doctest::Approx(1));
    c.interp = ss::Interp::smooth;
    CHECK(c.sample(3) == doctest::Approx(.625f));
    CHECK(ss::Curve{}.sample(7) == doctest::Approx(7));
}

TEST_CASE("Skin state inputs read the shared kill stage and ammo")
{
    ss::Inputs in;
    CHECK(in.value(ss::Source::kill_stage) == 0);
    in.round_kills = 6;
    CHECK(in.value(ss::Source::round_kills) == 6);
    CHECK(in.value(ss::Source::kill_stage) == 1); // av::kill_stage wraps 6 to 1
    in.round_kills = 5;
    CHECK(in.value(ss::Source::kill_stage) == 5);
    CHECK(in.value(ss::Source::ammo_fraction) == 1); // unknown magazine reads full
    in.ammo = 10;
    in.magazine_size = 25;
    CHECK(in.value(ss::Source::ammo_fraction) == doctest::Approx(.4f));
    CHECK(in.value(ss::Source::firing) == 0);
    in.fire_seconds = .05f;
    CHECK(in.value(ss::Source::firing) == 1);
    in.fire_seconds = .5f;
    CHECK(in.value(ss::Source::firing) == 0);
    CHECK(in.value(ss::Source::reloading) == 0);
    in.reload_seconds = 0;
    CHECK(in.value(ss::Source::reloading) == 1);
    in.seed = 1;
    const float a = in.value(ss::Source::seed);
    in.seed = 2;
    const float b = in.value(ss::Source::seed);
    CHECK(a >= 0);
    CHECK(a < 1);
    CHECK(b >= 0);
    CHECK(b < 1);
    CHECK(a != b);
}

TEST_CASE("Skin state conditions combine bounds, all and any")
{
    const auto c = ss::parse_condition(json::parse(R"({"source":"roundKills","gte":3,"lt":6})"));
    ss::Inputs in;
    in.round_kills = 2;
    CHECK_FALSE(c.test(in));
    in.round_kills = 3;
    CHECK(c.test(in));
    in.round_kills = 6;
    CHECK_FALSE(c.test(in));
    const auto any = ss::parse_condition(json::parse(
        R"({"any":[{"source":"ads","gt":0.5},{"source":"reloading","eq":1}]})"));
    in = {};
    CHECK_FALSE(any.test(in));
    in.ads = 1;
    CHECK(any.test(in));
    in.ads = 0;
    in.reload_seconds = .2f;
    CHECK(any.test(in));
    CHECK_THROWS((void)ss::parse_condition(json::parse(R"({"gte":1})")));
    CHECK_THROWS((void)ss::parse_condition(json::parse(R"({"source":"nope","gte":1})")));
}

TEST_CASE("Champions style glow grows with round kills")
{
    const auto program = ss::parse_program(json::parse(R"([
        {"param":"GlowAmount","source":"roundKills","map":[[0,0],[1,0.25],[5,1]],"interp":"linear"},
        {"param":"FlowColor","materials":["M_Blade*"],"source":"killStage","map":[[0,0],[3,1],[5,2]],
         "interp":"step","values":[[1,1,1],[0.2,1,0.4],[1,0.3,0.1]]}
    ])"));
    REQUIRE(program.rules.size() == 2);
    CHECK(program.rules[0].target == ss::Target::emissive);
    CHECK(program.rules[1].target == ss::Target::emissive_color);
    ss::Inputs in;
    auto out = ss::evaluate(program, in);
    auto rgb = out.emission("M_Body", {2, 2, 2});
    CHECK(rgb[0] == doctest::Approx(0));
    in.round_kills = 1;
    out = ss::evaluate(program, in);
    rgb = out.emission("M_Body", {2, 2, 2});
    CHECK(rgb[0] == doctest::Approx(.5f));
    in.round_kills = 3;
    out = ss::evaluate(program, in);
    rgb = out.emission("M_Blade_01", {2, 2, 2});
    CHECK(rgb[0] == doctest::Approx(2 * .625f * .2f));
    CHECK(rgb[1] == doctest::Approx(2 * .625f));
    rgb = out.emission("M_Body", {2, 2, 2});
    CHECK(rgb[0] == doctest::Approx(2 * .625f)); // the color rule only names blade materials
    in.round_kills = 5;
    out = ss::evaluate(program, in);
    rgb = out.emission("M_Blade_01", {1, 1, 1});
    CHECK(rgb[0] == doctest::Approx(1));
    CHECK(rgb[1] == doctest::Approx(.3f));
}

TEST_CASE("Look swap shows one part per kill tier and hides parts by condition")
{
    const auto program = ss::parse_program(json::parse(R"({"rules":[
        {"swap":["Lv1","Lv2","Lv3"],"source":"roundKills","map":[[0,0],[2,1],[4,2]]},
        {"part":"Blade2","visibleWhen":{"source":"roundKills","gte":3}},
        {"part":"Mag*","hiddenWhen":{"source":"reloading","eq":1}}
    ]})"));
    ss::Inputs in;
    auto out = ss::evaluate(program, in);
    CHECK(out.visible("Lv1", ""));
    CHECK_FALSE(out.visible("Lv2", ""));
    CHECK_FALSE(out.visible("", "Lv3"));
    CHECK_FALSE(out.visible("gun", "Blade2"));
    CHECK(out.visible("magazine", "MagBody") == true);
    in.round_kills = 3;
    out = ss::evaluate(program, in);
    CHECK_FALSE(out.visible("Lv1", ""));
    CHECK(out.visible("Lv2", ""));
    CHECK(out.visible("gun", "Blade2"));
    in.round_kills = 9;
    in.reload_seconds = .1f;
    out = ss::evaluate(program, in);
    CHECK(out.visible("Lv3", ""));
    CHECK_FALSE(out.visible("gun", "MagBody"));
}

TEST_CASE("A look sweeps in after a kill, stays through the next one and fades out")
{
    const auto program = ss::parse_program(json::parse(R"([
        {"swap":["Body","Gold"],"source":"sinceKill","map":[[-1,0],[0,1],[15,0]],
         "sweep":{"along":[0,0.01,0,0.5],"in":0.8,"out":0.6}}])"));
    ss::Inputs in;
    ss::Outputs out;
    const auto at = [&](float t) { in.since_kill = t; ss::evaluate(program, in, out); };
    at(-1.f);
    CHECK_FALSE(out.visible("", "Gold"));
    CHECK(out.blend("Gold") == nullptr);
    at(.4f);
    CHECK(out.visible("", "Body"));
    CHECK(out.visible("", "Gold"));
    REQUIRE(out.blend("Gold") != nullptr);
    CHECK(out.blend("Gold")->amount == doctest::Approx(.5f));
    CHECK_FALSE(out.blend("Gold")->fading);
    CHECK(out.blend("Body") == nullptr);
    at(1.f);
    CHECK_FALSE(out.visible("", "Body"));
    CHECK(out.blend("Gold") == nullptr);
    at(0.f); // the next kill: the gold stays
    CHECK_FALSE(out.visible("", "Body"));
    at(14.9f);
    at(15.3f);
    REQUIRE(out.blend("Gold") != nullptr);
    CHECK(out.blend("Gold")->fading);
    CHECK(out.blend("Gold")->amount == doctest::Approx(.5f));
    at(15.7f);
    CHECK_FALSE(out.visible("", "Gold"));
    CHECK_THROWS(ss::parse_program(json::parse(R"([{"swap":["A","B"],"source":"roundKills","sweep":{"along":[0,0,0,0],"in":1,"out":1}}])")));
}

TEST_CASE("Effect gains and ammo driven tint")
{
    const auto program = ss::parse_program(json::parse(R"([
        {"effect":"idle-arc","source":"roundKills","map":[[0,0],[3,1]]},
        {"effect":"screen","visibleWhen":{"source":"ads","lt":0.5}},
        {"param":"AmmoDisplay","target":"tint","materials":["M_Display"],"source":"ammoFraction",
         "map":[[0,0],[1,1]],"values":[[1,0,0,1],[0,1,0,1]]}
    ])"));
    ss::Inputs in;
    in.ammo = 0;
    in.magazine_size = 20;
    auto out = ss::evaluate(program, in);
    CHECK(out.gain("idle-arc") == doctest::Approx(0));
    CHECK(out.gain("screen") == doctest::Approx(1));
    CHECK(out.gain("unrelated") == doctest::Approx(1));
    auto tint = out.tint("M_Display", {1, 1, 1, 1});
    CHECK(tint[0] == doctest::Approx(1));
    CHECK(tint[1] == doctest::Approx(0));
    CHECK(out.tint("M_Body", {1, 1, 1, 1})[1] == doctest::Approx(1));
    in.round_kills = 2;
    in.ads = 1;
    in.ammo = 10;
    out = ss::evaluate(program, in);
    CHECK(out.gain("idle-arc") == doctest::Approx(2.f / 3));
    CHECK(out.gain("screen") == doctest::Approx(0));
    tint = out.tint("M_Display", {1, 1, 1, 1});
    CHECK(tint[0] == doctest::Approx(.5f));
    CHECK(tint[1] == doctest::Approx(.5f));
}

TEST_CASE("Sound rules pick a file per kill tier or leave the stock sound")
{
    const auto program = ss::parse_program(json::parse(R"([
        {"sound":"kill","files":["media/x/kill-a.wav","media/x/kill-b.wav"],
         "source":"roundKills","map":[[0,-1],[3,0],[5,1]],"gain":0.8},
        {"sound":"fire","files":["media/x/fire-ads.wav"],"when":{"source":"ads","gte":1}}
    ])"));
    ss::Inputs in;
    in.round_kills = 1;
    CHECK_FALSE(ss::pick_sound(program, in, "kill"));
    in.round_kills = 3;
    auto pick = ss::pick_sound(program, in, "kill");
    REQUIRE(pick);
    CHECK(pick->file == "media/x/kill-a.wav");
    CHECK(pick->gain == doctest::Approx(.8f));
    in.round_kills = 7;
    CHECK(ss::pick_sound(program, in, "kill")->file == "media/x/kill-b.wav");
    CHECK_FALSE(ss::pick_sound(program, in, "fire"));
    in.ads = 1;
    CHECK(ss::pick_sound(program, in, "fire")->file == "media/x/fire-ads.wav");
    CHECK_FALSE(ss::pick_sound(program, in, "reload"));
}

TEST_CASE("Skin state rejects malformed rules")
{
    CHECK_THROWS((void)ss::parse_program(json::parse(R"([{"source":"ads"}])")));
    CHECK_THROWS((void)ss::parse_program(json::parse(R"([{"part":"A"}])")));
    CHECK_THROWS((void)ss::parse_program(json::parse(R"([{"param":"A","target":"roughness"}])")));
    CHECK_THROWS((void)ss::parse_program(json::parse(R"([{"param":"A","map":[[2,0],[1,1]]}])")));
    CHECK_THROWS((void)ss::parse_program(json::parse(R"([{"param":"A","interp":"cubic"}])")));
    CHECK_THROWS((void)ss::parse_program(json::parse(R"([{"sound":"jump","files":["a.wav"]}])")));
    CHECK_THROWS((void)ss::parse_program(json::parse(R"([{"sound":"kill"}])")));
    CHECK(ss::parse_program(json{}).empty());
}

TEST_CASE("Finisher descriptor parses and merges its effects into the descriptor")
{
    auto doc = json::parse(R"({
        "skin":"example","levels":{"base":[],"vfx":["idle-arc"]},
        "effects":{"idle-arc":{"type":"sprite","bone":"Root","color":{"rgb":[1,1,1]},"on":["idle"]}},
        "finisher":{"duration":3,"sound":"media/x/finisher.wav","soundGain":0.9,"minKills":2,
            "overlay":{"color":[1,0.5,0.2,0.6],"fade":{"in":[0,0.2],"out":[1,2]},"blend":"alpha"},
            "effects":{"burst":{"type":"sprite","bone":"Root","color":{"rgb":[4,2,1]}}}}
    })");
    const auto finisher = ss::parse_finisher(doc.at("finisher"));
    REQUIRE(finisher);
    CHECK(finisher->duration == doctest::Approx(3));
    CHECK(finisher->min_kills == 2);
    CHECK(finisher->sound == "media/x/finisher.wav");
    CHECK(finisher->sound_gain == doctest::Approx(.9f));
    REQUIRE(finisher->overlay);
    CHECK_FALSE(finisher->overlay->additive);
    CHECK(finisher->overlay->alpha(-1) == 0);
    CHECK(finisher->overlay->alpha(0) == doctest::Approx(0));
    CHECK(finisher->overlay->alpha(.5f) == doctest::Approx(.6f));
    CHECK(finisher->overlay->alpha(2.5f) == doctest::Approx(0));
    CHECK(finisher->effects == std::vector<std::string>{"finisher:burst"});
    CHECK(finisher->active(1));
    CHECK_FALSE(finisher->active(3.5f));
    CHECK(ss::merge_finisher_effects(doc) == 1);
    const auto& merged = doc.at("effects").at("finisher:burst");
    CHECK(merged.at("on") == json::array({"finisher"}));
    CHECK(merged.at("lifetime").get<float>() == doctest::Approx(3));
    CHECK(doc.at("levels").at("vfx").back() == "finisher:burst");
    CHECK_FALSE(ss::parse_finisher(json{}));
    json bare = json::object();
    CHECK(ss::merge_finisher_effects(bare) == 0);
}

TEST_CASE("Finisher trigger fires once on the round's final kill and re-arms per round")
{
    ss::FinisherTrigger t;
    CHECK(t.age(0) < 0);
    CHECK_FALSE(t.update({1.0, 1, false, false}));
    CHECK_FALSE(t.update({2.0, 4, false, false}));
    CHECK(t.update({2.5, 5, true, false, true}));   // last kill clears the drill
    CHECK(t.events() == 1);
    CHECK(t.age(3.0) == doctest::Approx(.5));
    CHECK_FALSE(t.update({3.0, 5, true, false, true}));
    CHECK(t.events() == 1);
    // A new round restarts the count.
    CHECK_FALSE(t.update({0.1, 0, false, false}));
    CHECK(t.age(.2) < 0);
    CHECK_FALSE(t.update({4.0, 2, true, true}));    // player died: no finisher
    ss::FinisherTrigger u;
    CHECK(u.update({1.0, 3, true, false, true}));
    CHECK_FALSE(u.update({0.1, 0, false, false}));
    CHECK(u.update({5.0, 3, true, false, true}));
    CHECK(u.events() == 2);
}

TEST_CASE("Finisher trigger stays quiet when no kill ended the round")
{
    ss::FinisherTrigger timer;                       // endless spawns run into the time limit
    CHECK_FALSE(timer.update({59.0, 80, false, false}));
    CHECK_FALSE(timer.update({60.0, 80, true, false}));
    ss::FinisherTrigger late;                        // even with a kill on the very last tick
    CHECK_FALSE(late.update({59.0, 80, false, false}));
    CHECK_FALSE(late.update({60.0, 81, true, false}));
    ss::FinisherTrigger expired;                     // the last target went away on its own
    CHECK_FALSE(expired.update({9.0, 4, false, false}));
    CHECK_FALSE(expired.update({10.0, 4, true, false, true}));
    CHECK(expired.events() == 0);
}

TEST_CASE("Skin state rules keep their level part")
{
    const auto program = ss::parse_program(json::parse(R"([
        {"part": "Counter", "levelPart": "counter", "visibleWhen": {"source": "roundKills", "gte": 1}},
        {"part": "Body", "visibleWhen": {"source": "ads", "lt": 1}}])"));
    REQUIRE(program.rules.size() == 2);
    CHECK(program.rules[0].level_part == "counter");
    CHECK(program.rules[1].level_part.empty());
}

TEST_CASE("Skin state rules of a locked level show the plain look")
{
    auto program = ss::parse_program(json::parse(R"([
        {"swap": ["Look1", "Look2", "Look3"], "source": "roundKills", "map": [[0, 0], [2, 2]]},
        {"effect": "digit-*", "source": "roundKills"},
        {"effect": "ads-look0", "visibleWhen": {"source": "roundKills", "eq": 0}, "plain": true},
        {"part": "Counter", "visibleWhen": {"source": "roundKills", "gte": 1}},
        {"param": "Glow", "source": "roundKills"},
        {"sound": "kill", "files": ["a.wav"]}])"));
    ss::Inputs inputs;
    inputs.round_kills = 2;
    auto out = ss::evaluate(program, inputs);
    CHECK(out.visible("Look3", ""));
    CHECK(out.visible("Counter", ""));
    CHECK(out.gain("digit-1") == 2.f);
    CHECK(out.gain("ads-look0") == 0.f);
    CHECK(ss::pick_sound(program, inputs, "kill"));
    for (auto& rule : program.rules) rule.locked = true;
    out = ss::evaluate(program, inputs);
    CHECK(out.visible("Look1", ""));
    CHECK_FALSE(out.visible("Look2", ""));
    CHECK_FALSE(out.visible("Look3", ""));
    CHECK_FALSE(out.visible("Counter", ""));
    CHECK(out.gain("digit-1") == 0.f);
    CHECK(out.gain("ads-look0") == 1.f);
    CHECK(out.emission("M", {1, 1, 1})[0] == 1.f);
    CHECK_FALSE(ss::pick_sound(program, inputs, "kill"));
}

TEST_CASE("Skin state timelines loop, ease between kills and reveal glow")
{
    const auto program = ss::parse_program(json::parse(R"([
        {"param": "Pulse", "materials": ["Body"], "source": "time", "loop": 2, "map": [[0, 0], [1, 1], [2, 0]]},
        {"param": "Counter", "target": "reveal", "materials": ["Ring*"], "source": "roundKills",
         "map": [[0, 0], [10, 1]], "ease": 0.5, "rest": 0.2}])"));
    ss::Inputs in;
    in.time = 5; // the second half of a loop
    CHECK(ss::evaluate(program, in).emission("Body", {1, 1, 1})[0] == doctest::Approx(1));
    in.time = 4;
    CHECK(ss::evaluate(program, in).emission("Body", {1, 1, 1})[0] == doctest::Approx(0));

    CHECK(ss::evaluate(program, in).reveal("Body") == -1.f);
    CHECK(ss::evaluate(program, in).reveal("Ring_1") == 0.f); // dark before the first kill
    in.round_kills = 5;
    in.since_kill = 0;
    CHECK(ss::evaluate(program, in).reveal("Ring_1") == doctest::Approx(.4f));
    in.since_kill = .25f;
    CHECK(ss::evaluate(program, in).reveal("Ring_1") == doctest::Approx(.45f));
    in.since_kill = 2;
    CHECK(ss::evaluate(program, in).reveal("Ring_1") == doctest::Approx(.5f));

    auto locked = program;
    for (auto& rule : locked.rules) rule.locked = true;
    CHECK(ss::evaluate(locked, in).reveal("Ring_1") == 0.f);
    CHECK(ss::evaluate(locked, in).reveal_rest("Ring_1") == doctest::Approx(.2f));
    CHECK_THROWS(ss::parse_program(json::parse(R"([{"param": "x", "target": "reveal", "rest": 2}])")));
    CHECK_THROWS(ss::parse_program(json::parse(R"([{"param": "x", "loop": 2}])")));
    CHECK_THROWS(ss::parse_program(json::parse(R"([{"param": "x", "source": "time", "ease": 1}])")));
}

TEST_CASE("Skin meter grows while held, breaks with a shot and rests")
{
    const auto program = ss::parse_program(json::parse(R"({
        "meter": {"rate": 0.1, "shot": -0.1, "cap": [0.7, 0.6], "wait": 1.5},
        "rules": [{"part": "Icicles", "visibleWhen": {"source": "meter", "gt": 0.5}}]})"));
    REQUIRE(program.meter);
    ss::MeterState state;
    // now, seconds since the draw, seconds since the shot, shot tick
    CHECK(state.update(*program.meter, 10, 0, -1, -1) == doctest::Approx(0));
    CHECK(state.update(*program.meter, 14, 4, -1, -1) == doctest::Approx(.4f));
    CHECK(state.update(*program.meter, 30, 20, -1, -1) == doctest::Approx(1));
    CHECK(state.update(*program.meter, 30.1f, 20.1f, 0, 100) == doctest::Approx(.6f));
    CHECK(state.before() == doctest::Approx(1));
    CHECK(state.after() == doctest::Approx(.6f));
    CHECK(state.update(*program.meter, 31, 21, .9f, 100) == doctest::Approx(.6f));
    CHECK(state.update(*program.meter, 31.2f, 21.2f, 0, 110) == doctest::Approx(.5f));
    CHECK(state.update(*program.meter, 33.7f, 23.7f, 2.5f, 110) == doctest::Approx(.6f));
    // Drawn again: starts over, and the shot from before the draw does not count.
    CHECK(state.update(*program.meter, 34, 0, 2.8f, 110) == doctest::Approx(0));
    CHECK(state.before() == 0.f);
    CHECK(state.update(*program.meter, 36, 2, 4.8f, 110) == doctest::Approx(.2f));
    // A new round: the clock goes back.
    CHECK(state.update(*program.meter, 1, 1, -1, -1) == doctest::Approx(.1f));

    ss::Inputs in;
    in.meter = .4f;
    CHECK_FALSE(ss::evaluate(program, in).visible("Icicles", ""));
    in.meter = .6f;
    CHECK(ss::evaluate(program, in).visible("Icicles", ""));
}

TEST_CASE("Skin meter charges with shots and cools down, at any frame rate")
{
    const auto meter = ss::parse_meter(json::parse(R"({"rate": -0.1666667, "shot": 0.08, "wait": 1.5})"));
    const auto run = [&](float step) {
        ss::MeterState state;
        float value = 0;
        for (int i = 0; static_cast<float>(i) * step <= 4.f; ++i) {
            const float now = static_cast<float>(i) * step;
            const int shots = std::min(9, static_cast<int>(now / .1f + 1e-3f)); // one shot every .1 s, nine of them
            value = state.update(meter, now, now, shots ? now - static_cast<float>(shots) * .1f : -1.f, shots ? shots : -1);
        }
        return value;
    };
    const float expected = 9 * .08f - (4.f - .9f - 1.5f) / 6.f;
    CHECK(run(.01f) == doctest::Approx(expected).epsilon(.01));
    CHECK(run(.05f) == doctest::Approx(expected).epsilon(.01));
    CHECK_THROWS((void)ss::parse_program(json::parse(R"({"meter": {"min": 2}, "rules": []})")));
    CHECK_THROWS((void)ss::parse_program(json::parse(R"({"meter": 3})")));
}

TEST_CASE("Skin meter runs its draw and inspect curves and can pause while the weapon is away")
{
    const auto heat = ss::parse_meter(json::parse(R"({"rate": -0.1, "shot": 0.08, "wait": 1.5,
        "draw": [[0, 1], [1, 0.5]], "inspect": [[0, 0], [2, 1]]})"));
    CHECK(heat.rest() == .5f);
    ss::MeterState state;
    CHECK(state.update(heat, 5, 0, -1, -1) == doctest::Approx(1));
    CHECK(state.update(heat, 5.5f, .5f, -1, -1) == doctest::Approx(.75f));
    CHECK(state.update(heat, 7, 2, -1, -1) == doctest::Approx(.5f));
    CHECK(state.update(heat, 8.5f, 3.5f, -1, -1) == doctest::Approx(.4f)); // 1 s draw, 1.5 s wait, 1 s fade
    CHECK(state.update(heat, 9, 4, -1, -1, .5f) == doctest::Approx(.65f)); // .4 at its start
    CHECK(state.update(heat, 10.6f, 5.6f, -1, -1, 2.1f) == doctest::Approx(1)); // done, rests
    CHECK(state.update(heat, 13, 8, -1, -1, 4.5f) == doctest::Approx(.9f));
    CHECK(state.update(heat, 14, 9, 0, 50, 5.5f) == doctest::Approx(.88f)); // .8 and a shot
    // A shot ends the inspect.
    CHECK(state.update(heat, 20, 0, 6, 50) == doctest::Approx(1));
    CHECK(state.update(heat, 24, 4, 10, 50, 0) == doctest::Approx(.35f));
    CHECK(state.update(heat, 25, 5, 0, 60, 1) == doctest::Approx(.93f));
    CHECK(state.update(heat, 26, 6, 1, 60, 2) == doctest::Approx(.93f));

    const auto frost = ss::parse_meter(json::parse(R"({"rate": 0.1, "shot": -0.1, "min": -0.15, "keep": true})"));
    ss::MeterState cold;
    CHECK(cold.update(frost, 0, 0, -1, -1) == doctest::Approx(0));
    CHECK(cold.update(frost, 4, 4, -1, -1) == doctest::Approx(.4f));
    CHECK(cold.update(frost, 20, 0, -1, -1) == doctest::Approx(.4f)); // away for 16 s
    CHECK(cold.update(frost, 21, 1, -1, -1) == doctest::Approx(.5f));
    CHECK(cold.update(frost, 1, 1, -1, -1) == doctest::Approx(.1f)); // a new round
}

TEST_CASE("Skin meter: ice cracks at a frozen shot and what is shown melts slowly")
{
    const auto ice = ss::parse_meter(json::parse(R"({"start": 1, "rate": 0.1, "shot": -0.1, "min": -0.15, "wait": 1.5,
        "cap": [0.7, 0.6], "fall": 0.5, "crack": {"files": ["a.wav", "b.wav"], "gte": 0.42, "cooldown": 0.5}})"));
    ss::MeterState state;
    CHECK(state.update(ice, 0, 0, -1, -1) == doctest::Approx(1));
    CHECK(state.update(ice, 1, 1, 0, 1) == doctest::Approx(.6f + .4f * std::exp(-2.f)));
    CHECK(state.cracks() == 1);
    state.update(ice, 1.1f, 1.1f, 0, 2); // .5 left, too soon for a second crack
    CHECK(state.after() == doctest::Approx(.5f));
    CHECK(state.cracks() == 1);
    CHECK(state.update(ice, 2.5f, 2.5f, 1.4f, 2) == doctest::Approx(.5f).epsilon(.05)); // the wait
    state.update(ice, 2.6f, 2.6f, 0, 3);
    CHECK(state.cracks() == 2);
    state.update(ice, 3.2f, 3.2f, 0, 4); // below the limit
    CHECK(state.cracks() == 2);
    CHECK_THROWS((void)ss::parse_meter(json::parse(R"({"crack": {"files": []}})")));
    CHECK_THROWS((void)ss::parse_meter(json::parse(R"({"fall": -1})")));
}
