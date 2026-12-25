#include "av/core/custom_skins.hpp"
#include "av/audio/bank.hpp"
#include "av/core/skin_levels.hpp"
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
constexpr auto level_inspect_registry = R"({
  "skins": [ {
    "family": "local-test", "weapon": "vandal", "media": "local-test-media",
    "audio": { "fire": "fire", "fireVariants": 2, "killExtension": ".mp3",
      "actions": {
        "inspect": [ { "at": 0, "gain": 0.5, "clips": ["reload-a1.wav"] } ],
        "inspectLevels": { "1": [ { "at": 0, "gain": 0.5, "clips": ["reload-b1.wav"] } ] }
      }
    }
  } ]
})";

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
void tone(const fs::path& path, unsigned frames = 4800)
{
    constexpr unsigned rate = 48000;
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

TEST_CASE("A registry melee skin plays its own attack, heavy and inspect rows without shot files")
{
    constexpr auto melee_registry = R"({
  "skins": [ {
    "family": "melee-local", "weapon": "melee", "media": "local-test-media",
    "audio": { "actions": {
        "equip": { "gain": 0.6, "clips": ["equip-a.wav", "equip-b.wav"] },
        "attacks": [ [ { "at": 0, "clips": ["reload-a1.wav"] } ], [ { "at": 40, "clips": ["reload-a2.wav"] } ] ],
        "heavy": [ { "at": 0, "clips": ["reload-b1.wav"] } ],
        "inspect": [ { "at": 100, "clips": ["reload-c1.wav"] } ]
    } },
    "variants": [ { "id": "melee-local-standard", "label": "Standard", "chroma": "standard" } ]
  } ]
})";
    const Sandbox sandbox(melee_registry);
    fs::create_directories(sandbox.media_dir());
    sandbox.actions();
    av::audio::Bank bank(sandbox.root);
    REQUIRE(bank.local_skins().size() == 1);
    CHECK(bank.local_skins().front().attacks.size() == 2);
    CHECK(references(bank, "media/local-test-media/reload-b1.wav"));
    av::audio::Mixer mixer;
    REQUIRE_FALSE(mixer.playback_device_open());
    const auto clip = [&](bool inspect, bool heavy, unsigned combo) {
        std::string name;
        CHECK(bank.play_melee(mixer, "melee-local-standard", false, inspect, heavy, combo,
                              av::melee::NaruForm::katana, false, &name));
        return name;
    };
    CHECK(clip(false, false, 0) == "media/local-test-media/reload-a1.wav");
    CHECK(clip(false, false, 1) == "media/local-test-media/reload-a2.wav");
    CHECK(clip(false, false, 2) == "media/local-test-media/reload-a1.wav");
    CHECK(clip(false, true, 0) == "media/local-test-media/reload-b1.wav");
    CHECK(clip(true, false, 0) == "media/local-test-media/reload-c1.wav");
    CHECK(bank.play(mixer, av::audio::Cue::equip, "melee", "melee-local-standard"));
    // A melee has no shot of its own, so nothing may be routed to a missing fire file.
    CHECK_FALSE(bank.play(mixer, av::audio::Cue::fire, "melee", "melee-local-standard"));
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

TEST_CASE("A skin below its sound levels plays the plain gun's sounds or only its first rows")
{
    namespace levels = av::skin_levels;
    const Sandbox sandbox(action_registry);
    sandbox.files(2, 5);
    sandbox.actions();
    av::audio::Bank bank(sandbox.root);
    REQUIRE(bank.local_skins().size() == 1);
    av::audio::Mixer mixer;
    REQUIRE_FALSE(mixer.playback_device_open());
    levels::load(nlohmann::json::parse(R"({"skins": [{"family": "local-test", "weapon": "vandal",
        "ids": ["local-test-one"], "base": ["local-test-one"], "levels": [
          {"label": "Base look", "off": ["equipSound", "reloadSound"]},
          {"label": "Sound effects", "off": ["equipSound"], "rows": {"reload": [2]}},
          {"label": "Animation"}]}]})"));
    // Loudness of the first half second: only the first reload row (at 0 ms) starts in it.
    const auto start_of = [&](av::audio::Cue cue) {
        const bool played = bank.play(mixer, cue, "vandal", "local-test-one");
        std::vector<float> samples(av::audio::Mixer::channels * av::audio::Mixer::sample_rate / 2);
        if (played) REQUIRE(mixer.render(samples));
        mixer.stop();
        return std::pair{played, peak(samples)};
    };
    REQUIRE(levels::choose("{}"));
    CHECK(start_of(av::audio::Cue::reload).second > 0);
    CHECK(start_of(av::audio::Cue::equip).second > 0);

    REQUIRE(levels::choose(R"({"local-test": 2})"));
    const auto partial = start_of(av::audio::Cue::reload);
    CHECK(partial.first);
    CHECK(partial.second == 0);
    CHECK(start_of(av::audio::Cue::equip).first ==
          bank.resolve("media/default-vandal/equip.wav").has_value());

    REQUIRE(levels::choose(R"({"local-test": 1})"));
    CHECK(start_of(av::audio::Cue::equip).first ==
          bank.resolve("media/default-vandal/equip.wav").has_value());
    CHECK(start_of(av::audio::Cue::reload).first ==
          bank.play(mixer, av::audio::Cue::reload, "vandal"));
    levels::load(nlohmann::json::parse(R"({"skins": []})"));
}

TEST_CASE("A level whose inspect sound is locked plays that level's own inspect rows")
{
    namespace levels = av::skin_levels;
    const Sandbox sandbox(level_inspect_registry);
    sandbox.files(2, 5);
    sandbox.actions();
    av::audio::Bank bank(sandbox.root);
    REQUIRE(bank.local_skins().size() == 1);
    const auto& skin = bank.local_skins().front();
    REQUIRE(skin.inspect_levels.contains(1));
    CHECK(skin.inspect_levels.at(1).front().front().path == "media/local-test-media/reload-b1.wav");
    CHECK(references(bank, "media/local-test-media/reload-b1.wav"));
    av::audio::Mixer mixer;
    levels::load(nlohmann::json::parse(R"({"skins": [{"family": "local-test", "weapon": "vandal",
        "ids": ["local-test-one"], "base": ["local-test-one"], "levels": [
          {"label": "Base look", "off": ["inspectSound"]},
          {"label": "Sound effects", "off": ["inspectSound"]},
          {"label": "Animation"}]}]})"));
    REQUIRE(levels::choose(R"({"local-test": 1})"));
    CHECK(bank.play(mixer, av::audio::Cue::inspect, "vandal", "local-test-one"));
    mixer.stop();
    // Level 2 has no rows of its own in the import: silent, as before.
    REQUIRE(levels::choose(R"({"local-test": 2})"));
    CHECK_FALSE(bank.play(mixer, av::audio::Cue::inspect, "vandal", "local-test-one"));
    REQUIRE(levels::choose("{}"));
    CHECK(bank.play(mixer, av::audio::Cue::inspect, "vandal", "local-test-one"));
    mixer.stop();
    levels::load(nlohmann::json::parse(R"({"skins": []})"));
}

TEST_CASE("Inspect pressed again at once keeps its music going and restarts the short sounds")
{
    const Sandbox sandbox(R"({
      "skins": [ {
        "family": "local-test", "weapon": "vandal", "media": "local-test-media",
        "audio": { "fire": "fire", "fireVariants": 2, "killExtension": ".mp3",
          "actions": {
            "equip": { "gain": 0.5, "clips": ["equip-a.wav"] },
            "inspect": [ { "at": 0, "gain": 0.5, "clips": ["reload-a1.wav"] },
                         { "at": 0, "gain": 0.5, "clips": ["music.wav"] } ]
          } }
      } ]
    })");
    sandbox.files(2, 5);
    sandbox.actions();
    tone(sandbox.media_dir() / "music.wav", 48000 * 5);
    av::audio::Bank bank(sandbox.root);
    REQUIRE(bank.local_skins().size() == 1);
    av::audio::Mixer mixer;
    const auto listen = [&](float seconds) {
        std::vector<float> samples(av::audio::Mixer::channels *
            static_cast<std::size_t>(av::audio::Mixer::sample_rate * seconds));
        REQUIRE(mixer.render(samples));
    };
    const auto inspect = [&] { return bank.play(mixer, av::audio::Cue::inspect, "vandal", "local-test-one"); };
    REQUIRE(inspect());
    const auto music = mixer.last_voice(), knock = music - 1;
    listen(.05f);
    REQUIRE(inspect());
    CHECK(mixer.voice_active(music));
    CHECK_FALSE(mixer.voice_active(knock));
    CHECK(mixer.last_voice() == music + 1); // only the short sound started again
    listen(.4f);
    REQUIRE(inspect()); // a third press still belongs to the same start
    CHECK(mixer.voice_active(music));
    // Later in the inspect everything starts over, and only one music plays.
    listen(1);
    REQUIRE(inspect());
    CHECK_FALSE(mixer.voice_active(music));
    const auto again = mixer.last_voice();
    CHECK(mixer.voice_time(again).length == doctest::Approx(5));
    // A draw ends the inspect, music too; the next inspect has music again.
    REQUIRE(bank.play(mixer, av::audio::Cue::equip, "vandal", "local-test-one"));
    CHECK_FALSE(mixer.voice_active(again));
    REQUIRE(inspect());
    CHECK(mixer.voice_time(mixer.last_voice()).length == doctest::Approx(5));
}

TEST_CASE("A move that takes over ends the sounds of the one before, also those still to come")
{
    const Sandbox sandbox(R"({ "skins": [ {
        "family": "melee-local", "weapon": "melee", "media": "local-test-media",
        "audio": { "actions": {
            "equip": { "gain": 0.5, "clips": ["long.wav"] },
            "attacks": [ [ { "at": 0, "clips": ["long.wav"] }, { "at": 300, "clips": ["late.wav"] } ] ],
            "heavy": [ { "at": 0, "clips": ["short.wav"] } ],
            "inspect": [ { "at": 0, "clips": ["short.wav"] }, { "at": 0, "clips": ["music.wav"] } ]
        } },
        "variants": [ { "id": "melee-local-standard", "label": "Standard", "chroma": "standard" } ]
      } ] })");
    fs::create_directories(sandbox.media_dir());
    constexpr std::size_t rate = av::audio::Mixer::sample_rate;
    tone(sandbox.media_dir() / "long.wav", rate * 2);
    tone(sandbox.media_dir() / "late.wav", rate * 2);
    tone(sandbox.media_dir() / "short.wav", rate / 20);
    tone(sandbox.media_dir() / "music.wav", rate * 5);
    av::audio::Bank bank(sandbox.root);
    REQUIRE(bank.local_skins().size() == 1);
    av::audio::Mixer mixer;
    const auto loudest = [&](float seconds) {
        // In steps of 10 ms like a sound card: a stop time inside one long call already silences its start.
        std::vector<float> samples(av::audio::Mixer::channels * static_cast<std::size_t>(rate / 100));
        float peak = 0;
        for (int step = 0; step < std::lround(seconds * 100); ++step) {
            REQUIRE(mixer.render(samples));
            for (const float sample : samples) peak = std::max(peak, std::abs(sample));
        }
        return peak;
    };
    const auto move = [&](std::string_view skin, bool inspect, bool heavy) {
        return bank.play_melee(mixer, skin, false, inspect, heavy, 0, av::melee::NaruForm::katana);
    };
    const auto swing = [&] { return move("melee-local-standard", false, false); };
    // A swing cut by a short move: silence once that one is over, and the swing's late row never starts.
    REQUIRE(swing());
    CHECK(loudest(.1f) > 0);
    REQUIRE(move("melee-local-standard", false, true));
    CHECK(loudest(.1f) > 0);
    CHECK(loudest(1) == 0);
    // A move without a sound of its own ends it too.
    REQUIRE(swing());
    CHECK(loudest(.1f) > 0);
    CHECK_FALSE(move("no-such-knife", true, false));
    CHECK(loudest(.1f) > 0); // the way out
    CHECK(loudest(1) == 0);
    // A gun without a draw sound, too.
    REQUIRE(swing());
    (void)loudest(.1f);
    (void)bank.play(mixer, av::audio::Cue::equip, "vandal", "");
    (void)loudest(.1f);
    CHECK(loudest(1) == 0);
    // Inspect pressed twice at once: the knife's music goes on as a gun's does.
    REQUIRE(move("melee-local-standard", true, false));
    const auto music = mixer.last_voice();
    (void)loudest(.1f);
    REQUIRE(move("melee-local-standard", true, false));
    CHECK(mixer.voice_active(music));
    CHECK(mixer.last_voice() == music + 1);
    // A swing ends the music, a shot's sound is not a move and rings out.
    REQUIRE(mixer.play(sandbox.media_dir() / "long.wav", 1, 1, {}, av::audio::VoiceGroup::local_player));
    const auto shot = mixer.last_voice();
    REQUIRE(move("melee-local-standard", false, true));
    CHECK_FALSE(mixer.voice_active(music));
    CHECK(mixer.voice_active(shot));
}

TEST_CASE("Drawing a gun from the skins folder ends the sounds of what was held before")
{
    const Sandbox sandbox(registry);
    const auto folder = sandbox.root / "folder-gun";
    fs::create_directories(folder / "audio");
    tone(folder / "audio/equip.wav", 48000 / 20);
    tone(folder / "audio/inspect.wav", 48000 * 2);
    av::custom_skins::catalog.emplace("folder-gun", av::custom_skins::Skin{folder, "vandal", true, false, "a", "folder-gun", {}});
    av::audio::Bank bank(sandbox.root);
    av::audio::Mixer mixer;
    std::vector<float> samples(av::audio::Mixer::channels * 4800);
    REQUIRE(bank.play(mixer, av::audio::Cue::inspect, "vandal", "folder-gun"));
    const auto inspect = mixer.last_voice();
    REQUIRE(mixer.render(samples));
    CHECK(mixer.voice_active(inspect));
    REQUIRE(bank.play(mixer, av::audio::Cue::equip, "vandal", "folder-gun"));
    CHECK_FALSE(mixer.voice_active(inspect));
    REQUIRE(mixer.render(samples));
    REQUIRE(mixer.render(samples));
    CHECK(std::ranges::all_of(samples, [](float sample) { return sample == 0; }));
    av::custom_skins::catalog.erase("folder-gun");
}

TEST_CASE("A lower look plays its own sounds, and its skin's where it has none")
{
    namespace levels = av::skin_levels;
    constexpr auto skins = R"({"skins": [
      {"family": "melee-local", "weapon": "melee", "media": "local-test-media", "audio": {"actions": {
        "equip": {"clips": ["equip-a.wav"]}, "attacks": [[{"at": 0, "clips": ["reload-a1.wav"]}]]}},
       "variants": [{"id": "melee-local-standard", "label": "Standard", "chroma": "standard"}]}]})";
    constexpr auto looks = R"({"skins": [
      {"family": "melee-local-lv1", "weapon": "melee", "media": "local-test-media", "audio": {"actions": {
        "equip": {"clips": ["equip-b.wav"]}, "attacks": [[{"at": 0, "clips": ["reload-b1.wav"]}]]}}}]})";
    const Sandbox sandbox(skins);
    fs::create_directories(sandbox.media_dir());
    sandbox.actions();
    std::ofstream(sandbox.root / "data/skins/looks.json") << looks;
    levels::load(nlohmann::json::parse(R"({"skins": [{"family": "melee-local", "weapon": "melee",
        "ids": ["melee-local-standard"], "base": ["melee-local-standard"], "levels": [
          {"label": "Base look", "look": "melee-local-lv1"},
          {"label": "Animation", "look": "melee-local-lv2"}, {"label": "Finisher"}]}]})"));
    av::audio::Bank bank(sandbox.root);
    REQUIRE(bank.local_skins().size() == 1); // a look is no skin of its own
    av::audio::Mixer mixer;
    const auto swing = [&](std::string_view id) {
        std::string name;
        CHECK(bank.play_melee(mixer, id, false, false, false, 0, av::melee::NaruForm::katana,
                              false, &name));
        return name;
    };
    CHECK(swing("melee-local-standard") == "media/local-test-media/reload-a1.wav");
    CHECK(swing("melee-local-lv1") == "media/local-test-media/reload-b1.wav");
    CHECK(swing("melee-local-lv2") == "media/local-test-media/reload-a1.wav");
    CHECK(bank.play(mixer, av::audio::Cue::equip, "melee", "melee-local-lv1"));
    CHECK(bank.play(mixer, av::audio::Cue::equip, "melee", "melee-local-lv2"));
    levels::load(nlohmann::json::parse(R"({"skins": []})"));
}

TEST_CASE("A level with its own equip and reload clip plays that clip's rows, not the top level's")
{
    namespace levels = av::skin_levels;
    const Sandbox sandbox(R"({
      "skins": [ {
        "family": "local-test", "weapon": "vandal", "media": "local-test-media",
        "audio": { "fire": "fire", "fireVariants": 2, "killExtension": ".mp3",
          "actions": {
            "equip": { "gain": 0.5, "clips": ["equip-a.wav"] },
            "reload": [ { "at": 0, "gain": 0.5, "clips": ["reload-a1.wav"] } ],
            "equipLevels": { "1": [ { "at": 2000, "gain": 0.5, "clips": ["equip-b.wav"] } ] },
            "reloadLevels": { "1": [ { "at": 2000, "gain": 0.5, "clips": ["reload-b1.wav"] } ] }
          }
        }
      } ]
    })");
    sandbox.files(2, 5);
    sandbox.actions();
    av::audio::Bank bank(sandbox.root);
    REQUIRE(bank.local_skins().size() == 1);
    CHECK(references(bank, "media/local-test-media/equip-b.wav"));
    CHECK(references(bank, "media/local-test-media/reload-b1.wav"));
    levels::load(nlohmann::json::parse(R"({"skins": [{"family": "local-test", "weapon": "vandal",
        "ids": ["local-test-one"], "base": ["local-test-one"], "levels": [
          {"label": "Base look", "off": ["equipSound"], "rows": {"reload": [0]}},
          {"label": "Animation"}]}]})"));
    av::audio::Mixer mixer;
    // The rows of level 1 start after 2 s, so its first half second is silent.
    const auto start_of = [&](av::audio::Cue cue) {
        CHECK(bank.play(mixer, cue, "vandal", "local-test-one"));
        std::vector<float> samples(av::audio::Mixer::channels * av::audio::Mixer::sample_rate / 2);
        REQUIRE(mixer.render(samples));
        mixer.stop();
        return peak(samples);
    };
    for (const auto cue : {av::audio::Cue::equip, av::audio::Cue::reload}) {
        REQUIRE(levels::choose("{}"));
        CHECK(start_of(cue) > 0);
        REQUIRE(levels::choose(R"({"local-test": 1})"));
        CHECK(start_of(cue) == 0);
    }
    levels::load(nlohmann::json::parse(R"({"skins": []})"));
}

TEST_CASE("A color with sounds of its own plays them, the other colors the skin's")
{
    const Sandbox sandbox(R"({
      "skins": [ {
        "family": "local-test", "weapon": "vandal", "media": "local-test-media",
        "audio": { "fire": "fire", "killExtension": ".mp3",
          "actions": { "equip": { "gain": 0.5, "clips": ["equip-a.wav"] } } },
        "colorSounds": [ { "ids": ["local-test-two"], "media": "local-test-media",
          "audio": { "fire": "fire", "killExtension": ".mp3",
            "actions": { "equip": { "gain": 0.25, "clips": ["equip-b.wav"] } } } } ]
      } ]
    })");
    sandbox.files(1, 5);
    touch(sandbox.media_dir() / "fire.wav");
    sandbox.actions();
    av::audio::Bank bank(sandbox.root);
    REQUIRE(bank.local_skins().size() == 2);
    av::audio::Mixer mixer;
    const auto level = [&](std::string_view id) {
        CHECK(bank.play(mixer, av::audio::Cue::equip, "vandal", id));
        std::vector<float> samples(av::audio::Mixer::channels * av::audio::Mixer::sample_rate / 10);
        REQUIRE(mixer.render(samples));
        mixer.stop();
        return peak(samples);
    };
    CHECK(level("local-test-two") == doctest::Approx(level("local-test-one") / 2).epsilon(.02));
}

TEST_CASE("A skin whose shots are FLAC files plays them")
{
    // 4096 mono frames at 8000 / 32768
    constexpr unsigned char flac[]{
        0x66, 0x4c, 0x61, 0x43, 0x80, 0x00, 0x00, 0x22, 0x10, 0x00, 0x10, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0b, 0xb8, 0x00, 0xf0, 0x00, 0x00,
        0x10, 0x00, 0xd2, 0x42, 0xc7, 0xd8, 0xcc, 0xa9, 0xaf, 0x58, 0x91, 0xa4,
        0xc2, 0x7b, 0x8f, 0x14, 0xaa, 0x37, 0xff, 0xf8, 0xc0, 0x08, 0x00, 0xaf,
        0x00, 0x1f, 0x40, 0x23, 0xa7};
    const Sandbox sandbox(R"({
  "skins": [ {
    "family": "local-test", "weapon": "vandal", "media": "local-test-media",
    "audio": { "fire": "fire", "fireVariants": 2, "fireExtension": ".flac", "fireGain": 1.0,
               "killExtension": ".flac" }
  } ]
})");
    fs::create_directories(sandbox.media_dir());
    for (const auto* name : {"fire1", "fire2", "kill1", "kill2", "kill3", "kill4", "kill5"})
        std::ofstream(sandbox.media_dir() / (std::string(name) + ".flac"), std::ios::binary)
            .write(reinterpret_cast<const char*>(flac), sizeof flac);
    av::audio::Bank bank(sandbox.root);
    REQUIRE(bank.local_skins().size() == 1);
    CHECK(references(bank, "media/local-test-media/fire2.flac"));
    av::audio::Mixer mixer;
    for (const auto cue : {av::audio::Cue::fire, av::audio::Cue::kill}) {
        CHECK(bank.play(mixer, cue, "vandal", "local-test-one"));
        std::vector<float> samples(av::audio::Mixer::channels * av::audio::Mixer::sample_rate / 10);
        REQUIRE(mixer.render(samples));
        CHECK(peak(samples) > .1f);
        mixer.stop();
    }
}
