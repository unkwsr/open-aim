#include "av/audio/bank.hpp"

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <algorithm>
#include <fstream>
#include <iostream>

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

void touch(const fs::path& path)
{
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << "x";
}

struct Sandbox {
    fs::path root = source_root / "build" / "tmp" / "audio-local-skin-test";

    Sandbox()
    {
        fs::remove_all(root);
        fs::create_directories(root / "data" / "skins");
        std::ofstream(root / "data" / "skins" / "registry.json") << registry;
    }

    ~Sandbox()
    {
        std::error_code error;
        fs::remove_all(root, error);
    }

    void files(unsigned fires, unsigned kills) const
    {
        const auto media = root / "data" / "overrides" / "media" / "local-test-media";
        for (unsigned i = 1; i <= fires; ++i) {
            touch(media / ("fire" + std::to_string(i) + ".wav"));
        }
        for (unsigned i = 1; i <= kills; ++i) {
            touch(media / ("kill" + std::to_string(i) + ".mp3"));
        }
    }
};

bool references(const av::audio::Bank& bank, const std::string& path)
{
    const auto all = bank.references();
    return std::ranges::find(all, path) != all.end();
}

}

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

TEST_CASE("The Prelude to Chaos sounds resolve and decode when the assets layer is present")
{
    const av::audio::Bank bank(source_root);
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
    av::audio::Mixer mixer;
    REQUIRE_FALSE(mixer.playback_device_open());
    const std::string id = "prelude-chaos-vandal-green";
    CHECK(bank.local_skins().size() >= 1);
    av::audio::Bank playing(source_root);
    CHECK(playing.play(mixer, av::audio::Cue::fire, "vandal", id));
    CHECK(playing.play(mixer, av::audio::Cue::kill, "vandal", id, 1));
    CHECK(playing.play(mixer, av::audio::Cue::kill, "vandal", id, 5));
}
