#include "av/audio/bank.hpp"
#include "av/core/custom_skins.hpp"

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <vector>

namespace {

namespace fs = std::filesystem;
const fs::path source_root = AV_TEST_SOURCE_ROOT;

constexpr auto registry = R"({
  "skins": [ {
    "family": "local-test", "weapon": "vandal", "media": "local-test-media",
    "audio": { "fire": "fire", "fireVariants": 3, "fireGain": 0.7, "killExtension": ".mp3",
               "killGain": 0.5 },
    "variants": [ { "id": "local-test-one", "label": "One", "chroma": "one" } ]
  } ]
})";

// Optional "actions" metadata: equip clips and reload rows with clip variants and millisecond
// offsets. A skin without it (the registry above) still loads.
constexpr auto action_registry = R"({
  "skins": [ {
    "family": "local-test", "weapon": "vandal", "media": "local-test-media",
    "audio": { "fire": "fire", "fireVariants": 2, "killExtension": ".mp3",
      "actions": {
        "equip": { "gain": 0.6, "clips": ["equip-a.wav", "equip-b.wav"] },
        "reload": [
          { "at": 0, "gain": 0.5, "clips": ["reload-a1.wav", "reload-a2.wav"] },
          { "at": 950, "gain": 0.7, "clips": ["reload-b1.wav"] },
          { "at": 2050, "gain": 0.8, "clips": ["reload-c1.wav"] }
        ]
      }
    },
    "variants": [ { "id": "local-test-one", "label": "One", "chroma": "one" } ]
  } ]
})";

constexpr std::array action_files{
    "equip-a.wav", "equip-b.wav", "reload-a1.wav", "reload-a2.wav", "reload-b1.wav",
    "reload-c1.wav"};

void touch(const fs::path& path)
{
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << "x";
}

// A short 16 bit mono WAV so the mixer can decode and start the action clips in a sandbox.
void tone(const fs::path& path)
{
    constexpr unsigned rate = 48000, frames = 4800;
    std::vector<short> samples(frames);
    for (unsigned i = 0; i < frames; ++i) {
        samples[i] = static_cast<short>(std::sin(2 * 3.14159265 * 440 * i / rate) * 12000);
    }
    const auto data_size = static_cast<unsigned>(samples.size() * sizeof(short));
    std::ofstream out(path, std::ios::binary);
    const auto u32 = [&](unsigned value) { out.write(reinterpret_cast<const char*>(&value), 4); };
    const auto u16 = [&](unsigned short value) {
        out.write(reinterpret_cast<const char*>(&value), 2);
    };
    out.write("RIFF", 4);
    u32(36 + data_size);
    out.write("WAVEfmt ", 8);
    u32(16);
    u16(1);
    u16(1);
    u32(rate);
    u32(rate * 2);
    u16(2);
    u16(16);
    out.write("data", 4);
    u32(data_size);
    out.write(reinterpret_cast<const char*>(samples.data()),
              static_cast<std::streamsize>(data_size));
}

struct Sandbox {
    fs::path root = source_root / "build" / "tmp" / "audio-local-skin-test";

    explicit Sandbox(const char* document = registry)
    {
        fs::remove_all(root);
        fs::create_directories(root / "data" / "skins");
        std::ofstream(root / "data" / "skins" / "registry.json") << document;
    }

    ~Sandbox()
    {
        std::error_code error;
        fs::remove_all(root, error);
    }

    void files(unsigned fires, unsigned kills) const
    {
        const auto media = media_dir();
        for (unsigned i = 1; i <= fires; ++i) {
            touch(media / ("fire" + std::to_string(i) + ".wav"));
        }
        for (unsigned i = 1; i <= kills; ++i) {
            touch(media / ("kill" + std::to_string(i) + ".mp3"));
        }
    }

    void actions(bool complete = true) const
    {
        unsigned index = 0;
        for (const auto* name : action_files) {
            if (!complete && ++index == std::size(action_files)) {
                continue;
            }
            tone(media_dir() / name);
        }
    }

    [[nodiscard]] fs::path media_dir() const
    {
        return root / "data" / "overrides" / "media" / "local-test-media";
    }
};

bool references(const av::audio::Bank& bank, const std::string& path)
{
    const auto all = bank.references();
    return std::ranges::find(all, path) != all.end();
}

float peak(const std::vector<float>& samples)
{
    float result = 0;
    for (float sample : samples) {
        result = std::max(result, std::abs(sample));
    }
    return result;
}

} // namespace

TEST_CASE("A registry skin with every declared file adds its sounds to the bank")
{
    const Sandbox sandbox;
    sandbox.files(3, 5);
    const av::audio::Bank bank(sandbox.root);
    REQUIRE(bank.local_skins().size() == 1);
    const auto& skin = bank.local_skins().front();
    CHECK(skin.id == "local-test-");
    CHECK(skin.directory == "local-test-media");
    CHECK(skin.variants == 3);
    CHECK(skin.fire_gain == doctest::Approx(0.7f));
    CHECK(skin.kill_gain == doctest::Approx(0.5f));
    CHECK(skin.equip.empty());
    CHECK(skin.reload.empty());
    CHECK(references(bank, "media/local-test-media/fire3.wav"));
    CHECK(references(bank, "media/local-test-media/kill5.mp3"));
}

TEST_CASE("A registry skin with a missing file is left out so shared installs still pass")
{
    const Sandbox sandbox;
    sandbox.files(3, 4);
    const av::audio::Bank bank(sandbox.root);
    CHECK(bank.local_skins().empty());
    CHECK_FALSE(references(bank, "media/local-test-media/fire1.wav"));
    for (const auto& reference : bank.references()) {
        CHECK(reference.find("local-test-media") == std::string::npos);
    }
}

TEST_CASE("Optional action metadata is parsed, resolved and referenced")
{
    const Sandbox sandbox(action_registry);
    sandbox.files(2, 5);
    sandbox.actions();
    const av::audio::Bank bank(sandbox.root);
    REQUIRE(bank.local_skins().size() == 1);
    const auto& skin = bank.local_skins().front();
    REQUIRE(skin.equip.size() == 2);
    CHECK(skin.equip.front().path == "media/local-test-media/equip-a.wav");
    CHECK(skin.equip.front().gain == doctest::Approx(0.6f));
    REQUIRE(skin.reload.size() == 3);
    constexpr unsigned offsets[]{0, 950, 2050};
    constexpr float gains[]{0.5f, 0.7f, 0.8f};
    for (unsigned i = 0; i < skin.reload.size(); ++i) {
        REQUIRE(!skin.reload[i].empty());
        CHECK(skin.reload[i].front().delay_ms == offsets[i]);
        CHECK(skin.reload[i].front().gain == doctest::Approx(gains[i]));
        for (const auto& clip : skin.reload[i]) {
            CHECK(clip.delay_ms == offsets[i]);
            CHECK(bank.resolve(clip.path));
            CHECK(references(bank, clip.path));
        }
    }
    for (const auto& clip : skin.equip) {
        CHECK(bank.resolve(clip.path));
        CHECK(references(bank, clip.path));
    }
}

TEST_CASE("A registry skin with a missing action file is left out")
{
    const Sandbox sandbox(action_registry);
    sandbox.files(2, 5);
    sandbox.actions(false);
    const av::audio::Bank bank(sandbox.root);
    CHECK(bank.local_skins().empty());
    for (const auto& reference : bank.references()) {
        CHECK(reference.find("local-test-media") == std::string::npos);
    }
}

TEST_CASE("Equip and reload cues dispatch to a registry skin's action metadata")
{
    const Sandbox sandbox(action_registry);
    sandbox.files(2, 5);
    sandbox.actions();
    av::audio::Bank bank(sandbox.root);
    REQUIRE(bank.local_skins().size() == 1);
    av::audio::Mixer mixer;
    REQUIRE_FALSE(mixer.playback_device_open());
    // Every cue fires from a real, decodable clip, so the bank reports the routing decision.
    CHECK(bank.play(mixer, av::audio::Cue::equip, "vandal", "local-test-one"));
    CHECK(bank.play(mixer, av::audio::Cue::reload, "vandal", "local-test-one"));

    // The default Vandal uses its own upstream action clips when they are available.
    CHECK(bank.play(mixer, av::audio::Cue::equip, "vandal") == bank.resolve("media/default-vandal/equip.wav").has_value());
    CHECK(bank.play(mixer, av::audio::Cue::reload, "vandal") == bank.resolve("media/default-vandal/reload.wav").has_value());
}

TEST_CASE("Custom pistol and rifle reloads replace the previous action even on early return")
{
    const Sandbox sandbox;
    fs::create_directories(sandbox.root / "audio");
    tone(sandbox.root / "audio/reload.wav");
    av::audio::Mixer mixer;
    for (const auto* weapon : {"sheriff", "vandal"}) {
        CAPTURE(weapon);
        const auto id = std::string("test-reload-") + weapon;
        auto& skin = av::custom_skins::catalog[id];
        skin.folder = sandbox.root;
        skin.weapon = weapon;
        skin.audio = true;
        av::audio::Bank bank(sandbox.root);
        CHECK(bank.play(mixer, av::audio::Cue::reload, weapon, id));
        const auto old = mixer.last_voice();
        CHECK(mixer.voice_active(old));
        CHECK(bank.play(mixer, av::audio::Cue::reload, weapon, id, 1, {}, {}, true));
        CHECK(mixer.voice_active(old));
        CHECK(bank.play(mixer, av::audio::Cue::reload, weapon, id));
        CHECK_FALSE(mixer.voice_active(old));
        const auto replacement = mixer.last_voice();
        CHECK(mixer.voice_active(replacement));
        // The menu pauses exactly this action. R must not leave the old voice
        // behind, and resuming must continue rather than replace the new voice.
        std::vector<float> slice((av::audio::Mixer::sample_rate / 50) * av::audio::Mixer::channels);
        REQUIRE(mixer.render(slice));
        CHECK(peak(slice) > 0);
        mixer.pause_reload();
        CHECK(mixer.voice_active(replacement));
        // A stopped graph may return no PCM frames rather than a full silent block.
        std::fill(slice.begin(), slice.end(), 0.f);
        (void)mixer.render(slice);
        CHECK(peak(slice) == 0);
        mixer.resume_reload();
        REQUIRE(mixer.render(slice));
        CHECK(peak(slice) > 0);
        CHECK(mixer.last_voice() == replacement);
        CHECK_FALSE(mixer.voice_active(old));
        av::custom_skins::catalog.erase(id);
    }
}

TEST_CASE("Pause preserves the reload cursor and the remaining time before each row")
{
    const Sandbox sandbox(action_registry);
    sandbox.files(2, 5);
    sandbox.actions();
    av::audio::Bank bank(sandbox.root);
    av::audio::Mixer mixer;
    const auto render = [&](unsigned ms) {
        std::vector<float> samples(ms * av::audio::Mixer::sample_rate / 1000 * av::audio::Mixer::channels);
        REQUIRE(mixer.render(samples));
        return peak(samples);
    };
    REQUIRE(bank.play(mixer, av::audio::Cue::reload, "vandal", "local-test-one"));
    const auto last = mixer.last_voice();
    CHECK(render(50) > 0);
    mixer.pause_reload();
    CHECK(render(3000) == 0);
    mixer.resume_reload();
    CHECK(render(65) > 0);
    CHECK(render(810) == 0); // A restarted 100 ms clip would still be audible here.
    CHECK(render(25) == 0);
    CHECK(render(75) > 0);

    REQUIRE(bank.play(mixer, av::audio::Cue::reload, "vandal", "local-test-one"));
    CHECK_FALSE(mixer.voice_active(last));

    const auto new_last = mixer.last_voice();
    REQUIRE(new_last == last + 3);

    mixer.pause_reload();
    mixer.stop();
    mixer.resume_reload();

    for (auto id = last + 1; id <= new_last; ++id) {
        CHECK_FALSE(mixer.voice_active(id));
    }
}

TEST_CASE("The Prelude to Chaos sounds resolve and decode when the assets layer is present")
{
    av::audio::Bank bank(source_root);
    const auto skin = std::ranges::find_if(bank.local_skins(), [](const auto& item) {
        return item.id == "prelude-chaos-vandal-";
    });
    if (skin == bank.local_skins().end()) {
        std::cout << "Skipping Prelude to Chaos sounds: assets layer not present\n";
        return;
    }
    CHECK(skin->variants == 5);
    for (unsigned i = 1; i <= 5; ++i) {
        for (const auto& name : {"fire" + std::to_string(i) + ".wav",
                                 "kill" + std::to_string(i) + ".mp3"}) {
            const auto path = bank.resolve("media/prelude-chaos-vandal/" + name);
            REQUIRE(path);
            CHECK(av::audio::decodes(*path));
        }
    }
    // The equip clip and every reload row resolve and decode, and the row offsets follow the Vandal
    // reload (mag out, mag in, charging handle) inside the 2.5 s weapon reload.
    REQUIRE(skin->equip.size() == 3);
    for (const auto& clip : skin->equip) {
        const auto path = bank.resolve(clip.path);
        REQUIRE(path);
        CHECK(av::audio::decodes(*path));
    }
    REQUIRE(skin->reload.size() == 11);
    unsigned previous = 0;
    for (const auto& variants : skin->reload) {
        REQUIRE(!variants.empty());
        CHECK(variants.front().delay_ms >= previous);
        previous = variants.front().delay_ms;
        for (const auto& clip : variants) {
            CAPTURE(clip.path);
            CHECK(clip.delay_ms == variants.front().delay_ms);
            const auto path = bank.resolve(clip.path);
            REQUIRE(path);
            CHECK(av::audio::decodes(*path));
        }
    }
    CHECK(previous <= 2500);
    REQUIRE(skin->inspect.size() == 5);
    for (const auto& variants : skin->inspect) {
        REQUIRE_FALSE(variants.empty());
        for (const auto& clip : variants) {
            const auto path = bank.resolve(clip.path);
            REQUIRE(path);
            CHECK(av::audio::decodes(*path));
        }
    }

    av::audio::Mixer mixer;
    REQUIRE_FALSE(mixer.playback_device_open());
    const std::string id = "prelude-chaos-vandal-green";
    CHECK(bank.play(mixer, av::audio::Cue::equip, "vandal", id));
    std::vector<float> samples(av::audio::Mixer::channels * av::audio::Mixer::sample_rate * 2);
    REQUIRE(mixer.render(samples));
    CHECK(peak(samples) > 0);
    mixer.stop();
    CHECK(bank.play(mixer, av::audio::Cue::reload, "vandal", id));
    std::fill(samples.begin(), samples.end(), 0.f);
    REQUIRE(mixer.render(samples));
    CHECK(peak(samples) > 0);
    mixer.stop();
    CHECK(bank.play(mixer, av::audio::Cue::inspect, "vandal", id));
    CHECK(bank.play(mixer, av::audio::Cue::equip, "vandal") == bank.resolve("media/default-vandal/equip.wav").has_value());
    CHECK(bank.play(mixer, av::audio::Cue::reload, "vandal") == bank.resolve("media/default-vandal/reload.wav").has_value());
    // A skin id that does not belong to the family is not routed to the Prelude actions.
    CHECK(bank.play(mixer, av::audio::Cue::equip, "vandal", "primordium-vandal") ==
          bank.resolve("media/primordium-vandal/equip.wav").has_value());
}
