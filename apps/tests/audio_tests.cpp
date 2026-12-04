#include "../client/drill_audio.hpp"
#include "sim_drill_fixture.hpp"

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <set>

namespace {

using namespace av::sim;
using av::audio::Mixer;
namespace fs = std::filesystem;

bool have_upstream()
{
    if (fs::is_directory(test::upstream() / "app/site/aim-audio")) {
        return true;
    }
    std::cout << "Skipping audio asset checks: upstream audio clone unavailable\n";
    return false;
}

}

TEST_CASE("Audio bank references decode fully without a playback device")
{
    if (!have_upstream()) {
        return;
    }
    const av::audio::Bank bank(test::root);
    unsigned decoded = 0;
    for (const auto& reference : bank.references()) {
        CAPTURE(reference);
        const auto path = bank.resolve(reference);
        REQUIRE(path);
        CHECK(av::audio::decodes(*path));
        ++decoded;
    }
    CHECK(decoded >= 100);
    std::cout << "Decoded " << decoded << " referenced samples offline\n";
}

TEST_CASE("Audio scripted drill renders an offline WAV")
{
    if (!have_upstream()) {
        return;
    }
    const test::DrillResources resources;
    DrillFile file;
    file.doc.rules.duration = 7;
    file.doc.rules.weapon = "sheriff";
    file.doc.rules.fireMode = "single";
    file.doc.rules.scoring = "clicking";
    file.doc.rules.playerMovable = true;
    SceneBlock floor;
    floor.id = "floor";
    floor.position = {0, -.5, 0};
    floor.size = {40, 1, 40};
    floor.collidable = true;
    file.doc.blocks.push_back(floor);
    SceneActor actor;
    actor.id = "shooter";
    actor.health = 250;
    actor.body.weapon = "vandal";
    ShooterBehavior shooter;
    shooter.difficulty = "easy";
    shooter.reaction = {.1, .1};
    shooter.aimErrorDeg = 45;
    shooter.maxRangeM = 60;
    actor.behaviors.push_back({BehaviorKind::shooter, shooter});
    file.doc.actors.push_back(actor);
    SceneSpawner spawn;
    spawn.id = "spawn";
    spawn.actorTemplateId = actor.id;
    spawn.kind = SpawnerKind::fixed;
    spawn.maxAlive = 1;
    spawn.position = {0, 0, -8};
    spawn.faceTarget = true;
    file.doc.spawners.push_back(spawn);
    const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(file, test::rules, resources.bodies, resources.movement, resources.weapons,
                     world.collision, world.projectiles, {.seed = 7});
    aimval::DrillAudio audio(test::root, false, "arcane-sheriff");
    REQUIRE_FALSE(audio.mixer.playback_device_open());
    audio.mixer.volume(.65f);
    std::vector<float> mix;
    constexpr auto samples_per_tick = Mixer::channels * Mixer::sample_rate / 128;
    while (!round.result().complete && round.tick() < 128 * 8) {
        DrillInput input;
        const auto tick = round.tick();
        input.fire = tick == 160 || tick == 545 || tick == 625 || tick == 705;
        input.reload = tick == 256;
        input.movement.strafe = tick > 730 ? 1 : 0;
        round.step(input);
        audio.step(round, false);
        const auto start = mix.size();
        mix.resize(start + samples_per_tick);
        REQUIRE(audio.mixer.render(std::span(mix).subspan(start)));
    }
    REQUIRE(round.result().complete);
    const auto out = test::root / "build/validation/m4-audio";
    fs::create_directories(out);
    REQUIRE(av::audio::write_wave(out / "round.wav", mix));
    REQUIRE(av::audio::decodes(out / "round.wav"));
    nlohmann::json report{{"playback_device_open", audio.mixer.playback_device_open()},
                          {"device_peak", 0}, {"sim_hits", round.result().hits},
                          {"sim_headshots", round.result().headshots}};
    float peak = 0;
    for (float sample : mix) {
        peak = std::max(peak, std::abs(sample));
    }
    report["offline_peak"] = peak;
    constexpr std::array names{"fire", "alternate", "enemy", "equip", "reload", "body",
                               "head", "kill", "step", "land", "grid"};
    for (unsigned i = 0; i < names.size(); ++i) {
        report["events"][names[i]] = audio.played[i];
    }
    std::ofstream log(out / "round.json");
    log << report.dump(2) << '\n';
    REQUIRE(log.good());
    CHECK(audio.played[0] > 0);
    CHECK(audio.played[2] > 0);
    CHECK(audio.played[3] > 0);
    CHECK(audio.played[4] > 0);
    CHECK(audio.played[5] > 0);
    CHECK(audio.played[6] > 0);
    CHECK(audio.played[7] > 0);
    CHECK(audio.played[8] > 0);
    CHECK(peak > 0);
    std::cout << report.dump() << '\n';
}

TEST_CASE("Audio preloaded PCM survives stopped voices and a removed source file")
{
    const auto path = test::root / "build/validation/preload.wav";
    fs::create_directories(path.parent_path());
    std::vector<float> tone(Mixer::sample_rate * Mixer::channels / 10, .25f);
    REQUIRE(av::audio::write_wave(path, tone));
    Mixer mixer;
    REQUIRE(mixer.preload(path));
    REQUIRE(mixer.preload(path));
    fs::remove(path);
    for (int i = 0; i < 3; ++i) {
        REQUIRE(mixer.play(path));
        std::array<float, 1024> samples{};
        REQUIRE(mixer.render(samples));
        CHECK(std::ranges::any_of(samples, [](float value) { return std::abs(value) > .01f; }));
        mixer.stop();
    }
}

TEST_CASE("Audio mixer pans positions and applies master volume offline")
{
    if (!have_upstream()) {
        return;
    }
    const av::audio::Bank bank(test::root);
    const auto sound = bank.resolve("aim-audio/default-weapons/vandal.ogg");
    REQUIRE(sound);
    const auto energy = [&](float position, float volume) {
        Mixer mixer;
        REQUIRE_FALSE(mixer.playback_device_open());
        mixer.volume(volume);
        mixer.listener({}, {0, 0, -1});
        REQUIRE(mixer.play(*sound, 1, 1, glm::vec3(position, 0, 0)));
        std::vector<float> samples(Mixer::sample_rate * Mixer::channels);
        REQUIRE(mixer.render(samples));
        std::array<double, 2> channels{};
        for (std::size_t i = 0; i < samples.size(); ++i) {
            channels[i % 2] += std::abs(samples[i]);
        }
        return channels;
    };
    const auto left = energy(-6, 1);
    const auto right = energy(6, 1);
    CHECK(left[0] > left[1]);
    CHECK(right[1] > right[0]);
    const auto muted = energy(6, 0);
    CHECK(muted[0] == 0);
    CHECK(muted[1] == 0);
}

TEST_CASE("Audio session applies both sliders before ambience and during playback")
{
    const auto path = test::root / "build/validation/session-volume.wav";
    fs::create_directories(path.parent_path());
    const std::vector<float> tone(Mixer::sample_rate * Mixer::channels / 2, .25f);
    REQUIRE(av::audio::write_wave(path, tone));
    aimval::DrillAudio audio(test::root, false);
    audio.set_volume(.5f, .5f);
    REQUIRE(audio.mixer.play(path, 1, 1, {}, av::audio::VoiceGroup::ambience));
    const auto peak = [&] {
        std::array<float, 2048> samples{};
        REQUIRE(audio.mixer.render(samples));
        return *std::ranges::max_element(samples);
    };
    CHECK(peak() == doctest::Approx(.0625f));
    audio.set_volume(1, .5f);
    CHECK(peak() == doctest::Approx(.125f));
    audio.set_volume(1, .25f);
    CHECK(peak() == doctest::Approx(.0625f));
    audio.mixer.stop();
    fs::remove(path);
}

TEST_CASE("Positioned footstep mixer pans and fades to silence at the configured range")
{
    if (!have_upstream()) return;
    using av::audio::Cue;
    const auto energy = [&](glm::vec3 position) {
        aimval::DrillAudio audio(test::root, false);
        audio.listen({});
        const auto bed = audio.bank().resolve("aim-audio/default-weapons/vandal.ogg");
        REQUIRE(bed);
        REQUIRE(audio.mixer.play(*bed, 0, 1, {}, av::audio::VoiceGroup::ambience, 0, true));
        audio.positioned(Cue::step, "", Vec3(position.x, position.y, position.z));
        std::vector<float> samples(Mixer::sample_rate * Mixer::channels);
        REQUIRE(audio.mixer.render(samples));
        std::array<double, 2> channels{};
        for (std::size_t i = 0; i < samples.size(); ++i) channels[i % 2] += std::abs(samples[i]);
        return channels;
    };
    const auto config = av::read_json(test::root / "data/audio/duel-cues.json");
    const auto range = config.at("spatial").at("range_m").at("step").get<float>();
    const auto left = energy({-range / 4, 0, 0});
    const auto right = energy({range / 4, 0, 0});
    const auto farther = energy({range / 2, 0, 0});
    CHECK(left[0] > left[1]);
    CHECK(right[1] > right[0]);
    CHECK(farther[1] == doctest::Approx(right[1] * 2 / 3));
    CHECK(energy({range, 0, 0}) == std::array<double, 2>{});

    const av::audio::Bank bank(test::root);
    CHECK(bank.spatial_mix(Cue::step, {}, {0, 3, -6}, false).pitch > 1);
    CHECK(bank.spatial_mix(Cue::step, {}, {0, -3, -6}, false).pitch < 1);
    CHECK(bank.spatial_mix(Cue::equip, {}, {0, 0, -1}, false).gain == 0);
    CHECK(bank.spatial_mix(Cue::enemy, {}, {0, 0, -60}, false, "phantom").gain == 0);
    CHECK(bank.spatial_mix(Cue::enemy, {}, {0, 0, -60}, false, "vandal").gain > 0);
    const auto drill = bank.spatial_mix(Cue::enemy, {}, {0, 0, -112}, false, "phantom", true);
    CHECK(drill.gain == doctest::Approx(1.f / 9.f));
    CHECK(drill.pitch == 1.f);
}

TEST_CASE("Map ambience matches extracted clips and stays outside gameplay voices")
{
    namespace fs = std::filesystem;
    struct AssetsOverride {
        std::wstring previous;
        bool existed{};

        explicit AssetsOverride(const fs::path& path)
        {
            if (const auto* value = _wgetenv(L"AIMVAL_ASSETS")) {
                previous = value;
                existed = true;
            }
            _wputenv_s(L"AIMVAL_ASSETS", path.c_str());
        }
        ~AssetsOverride()
        {
            _wputenv_s(L"AIMVAL_ASSETS", existed ? previous.c_str() : L"");
        }
    };
    const auto root = fs::temp_directory_path() /
        ("aimval-map-ambience-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto wave = root / "assets-local/media/ambience/test-map/0001_Test_Bed_Loop (SFX).wav";
    fs::create_directories(wave.parent_path());
    fs::create_directories(root / "data");
    std::vector<float> tone(Mixer::sample_rate * Mixer::channels / 20, .2f);
    REQUIRE(av::audio::write_wave(wave, tone));
    {
        std::ofstream manifest(root / "data/map-ambience.json");
        manifest << R"({"maps":{"test-map":{"clips":[{"path":"media/ambience/test-map/0001_Test_Bed_Loop (SFX).wav"}],"emitters":[{"event":"Play_Test_Bed_Loop","mode":"2d","loop":true,"kind":"unknown"},{"event":"Play_Test_Bed_Loop","mode":"2d","loop":true,"kind":"unknown"},{"event":"Play_Test_Bed_Loop","mode":"3d","loop":true,"kind":"positional_loop","position":{"x":0,"y":0,"z":0}}]}}})";
    }

    {
        AssetsOverride override(root / "assets-local");
        av::audio::Bank bank(root);
        Mixer mixer;
        mixer.listener({}, {0, 0, -1});
        CHECK(bank.play_ambience(mixer, "missing-map") == 0);
        CHECK(bank.play_ambience(mixer, "test-map") == 2);
        for (int i = 0; i < 80; ++i) {
            REQUIRE(mixer.play(wave));
        }
        std::vector<float> samples(Mixer::sample_rate * Mixer::channels / 5);
        REQUIRE(mixer.render(samples));
        CHECK(std::ranges::any_of(samples, [](float sample) { return std::abs(sample) > .001f; }));
        mixer.stop(av::audio::VoiceGroup::ambience);
        samples.assign(Mixer::sample_rate * Mixer::channels / 5, 0);
        REQUIRE(mixer.render(samples));
        CHECK(std::ranges::none_of(samples, [](float sample) { return std::abs(sample) > .001f; }));
    }
    fs::remove_all(root);
}

TEST_CASE("Map ambience manifest starts extracted clips for every map")
{
    auto root = test::root;
    auto manifest_path = root / "data/map-ambience.json";
    if (!fs::is_regular_file(manifest_path)) {
        root /= "build/dev/apps/client";
        manifest_path = root / "data/map-ambience.json";
    }
    if (!fs::is_regular_file(manifest_path)) {
        MESSAGE("Skipping map ambience check: manifest unavailable");
        return;
    }

    const auto manifest = av::read_json(manifest_path);
    av::audio::Bank bank(root);
    bool have_assets = false;
    for (const auto& [map, entry] : manifest.at("maps").items()) {
        for (const auto& clip : entry.at("clips")) {
            if (bank.resolve(clip.at("path").get<std::string>())) {
                have_assets = true;
                break;
            }
        }
        if (have_assets) break;
    }
    if (!have_assets) {
        MESSAGE("Skipping map ambience check: local WAVs unavailable");
        return;
    }

    Mixer mixer;
    for (auto item = manifest.at("maps").begin(); item != manifest.at("maps").end(); ++item) {
        CAPTURE(item.key());
        std::set<std::string> global_events;
        std::set<std::string> spatial_emitters;
        for (const auto& emitter : item.value().at("emitters")) {
            const auto event = emitter.at("event").get<std::string>();
            if (emitter.value("mode", std::string{}) == "3d") {
                spatial_emitters.insert(event + emitter.at("position").dump());
            } else {
                global_events.insert(event);
            }
        }
        CHECK(bank.play_ambience(mixer, item.key()) ==
              spatial_emitters.size() + global_events.size());
    }
}
