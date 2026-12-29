#include "av/audio/bank.hpp"
#include "av/core/json.hpp"
#include "av/core/skin_levels.hpp"
#include "drill_session.hpp"
#include "viewmodel/stock_clips.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <set>

namespace {

namespace fs = std::filesystem;
namespace levels = av::skin_levels;
using levels::Part;
using nlohmann::json;
const fs::path source = AV_TEST_SOURCE_ROOT;

// Every test puts the shipped data back.
struct Restore {
    ~Restore()
    {
        levels::load(json::parse(R"({"skins": []})"));
        levels::mount(source);
        levels::choose("{}");
    }
};

const char* sample = R"({
  "stock": {"vandal": {"inspectClip": ["some-vandal"]}},
  "skins": [{
    "family": "test-vandal", "weapon": "vandal", "ids": ["test-red", "test-blue"], "base": ["test-red"],
    "levels": [
      {"item": null, "label": "Base look", "off": ["reloadClip", "fireSound", "fireFx", "banner", "somethingNew"],
       "rows": {"reload": [0, 2]}},
      {"item": "VFX", "label": "VFX", "off": ["reloadClip", "banner"]},
      {"item": "Finisher", "label": "Finisher"}
    ]
  }]
})";

struct FakeEffect {
    bool on_idle{}, on_fire{}, on_ads{}, on_equip{}, on_reload{}, on_inspect{};
};

av::vm::Rig rig(std::vector<std::string> names)
{
    av::vm::Rig result;
    result.names = std::move(names);
    result.parents.assign(result.names.size(), 0);
    result.parents[0] = -1;
    result.bind.assign(result.names.size(), {});
    return result;
}

}

TEST_CASE("Skin levels: the highest level is the default and other colours need it")
{
    const Restore restore;
    levels::load(json::parse(sample));
    levels::choose("{}");
    CHECK(levels::level("test-red") == 3);
    CHECK(levels::level_count("test-red") == 3);
    CHECK_FALSE(levels::locked("test-red", Part::banner));
    CHECK(levels::rows("test-red", Part::reload_sound) == nullptr);
    CHECK(levels::level("unknown") == 0);
    CHECK_FALSE(levels::locked("unknown", Part::banner));

    CHECK(levels::choose(R"({"test-vandal": 1, "gone": 2})"));
    CHECK(levels::level("test-red") == 1);
    CHECK(levels::locked("test-red", Part::reload_clip));
    CHECK(levels::locked("test-red", Part::fire_fx));
    CHECK(levels::locked("test-red", Part::banner));
    CHECK_FALSE(levels::locked("test-red", Part::equip_clip));
    REQUIRE(levels::rows("test-red", Part::reload_sound));
    CHECK(*levels::rows("test-red", Part::reload_sound) == std::vector<unsigned>{0, 2});
    CHECK(levels::rows("test-red", Part::inspect_sound) == nullptr);
    CHECK(levels::level("test-blue") == 3);
    CHECK_FALSE(levels::locked("test-blue", Part::banner));

    CHECK(levels::choose(R"({"test-vandal": 2})"));
    CHECK_FALSE(levels::locked("test-red", Part::fire_fx));
    CHECK(levels::locked("test-red", Part::reload_clip));
    CHECK(levels::choose(R"({"test-vandal": 99})"));
    CHECK(levels::level("test-red") == 3);
    CHECK(levels::choose(R"({"test-vandal": 1})"));
    CHECK_FALSE(levels::choose("not json"));
    CHECK(levels::level("test-red") == 3);
    CHECK(levels::choose(R"({"test-vandal": 1})"));
    CHECK(levels::choose("{}"));
    CHECK(levels::level("test-red") == 3);
    CHECK(levels::stock_inspect("vandal") == std::vector<std::string>{"some-vandal"});
    CHECK(levels::weapon("test-blue") == "vandal");

    // A broken file leaves the loaded data alone.
    CHECK_THROWS(levels::load(json::parse(R"({"skins": [{"family": "x"}]})")));
    CHECK(levels::level("test-red") == 3);
}

TEST_CASE("Skin levels: a level with a look of its own answers for that pack")
{
    const Restore restore;
    levels::load(json::parse(R"({"skins": [{
        "family": "neo-vandal", "weapon": "vandal", "ids": ["neo-vandal-standard", "neo-vandal-gold"],
        "base": ["neo-vandal-standard"],
        "levels": [
          {"label": "Base look", "off": ["reloadClip", "reloadSound", "banner"], "look": "neo-vandal-lv2",
           "lookOff": ["reloadClip", "banner"]},
          {"label": "Animation", "off": ["banner"], "rows": {"reload": [1]}, "look": "neo-vandal-lv2",
           "lookOff": ["banner"]},
          {"label": "Transformation"}
        ]}]})"));
    levels::choose("{}");
    CHECK(levels::look("neo-vandal-standard").empty());
    CHECK(levels::level("neo-vandal-lv2") == 2); // on its own: the highest level it shows
    CHECK(levels::look("unknown").empty());
    CHECK(levels::owner("unknown") == "unknown");

    levels::choose(R"({"neo-vandal": 1})");
    CHECK(levels::look("neo-vandal-standard") == "neo-vandal-lv2");
    CHECK(levels::look("neo-vandal-gold").empty()); // other colours need the top level
    CHECK(levels::look("neo-vandal-lv2").empty());
    CHECK(levels::owner("neo-vandal-lv2") == "neo-vandal-standard");
    CHECK(levels::owner("neo-vandal-gold") == "neo-vandal-gold");
    CHECK(levels::level("neo-vandal-lv2") == 1);
    CHECK(levels::locked("neo-vandal-lv2", Part::reload_clip));
    CHECK_FALSE(levels::locked("neo-vandal-lv2", Part::reload_sound));
    CHECK(levels::locked("neo-vandal-standard", Part::reload_sound)); // still true without the pack
    CHECK(levels::weapon("neo-vandal-lv2") == "vandal");

    levels::choose(R"({"neo-vandal": 2})");
    CHECK_FALSE(levels::locked("neo-vandal-lv2", Part::reload_clip));
    CHECK(levels::locked("neo-vandal-lv2", Part::banner));
    CHECK(levels::rows("neo-vandal-lv2", Part::reload_sound) == nullptr);
    CHECK(levels::rows("neo-vandal-standard", Part::reload_sound) != nullptr);
    levels::choose(R"({"neo-vandal": 3})");
    CHECK(levels::look("neo-vandal-standard").empty());
}

TEST_CASE("Skin levels: locked effects do not start and empty ones are dropped")
{
    const Restore restore;
    levels::load(json::parse(sample));
    levels::choose(R"({"test-vandal": 1})");
    std::vector<FakeEffect> effects{{.on_fire = true}, {.on_idle = true, .on_fire = true},
                                    {.on_ads = true}, {}};
    auto untouched = effects;
    levels::gate_effects("test-blue", untouched);
    CHECK(untouched.size() == 4);
    levels::gate_effects("test-red", effects);
    REQUIRE(effects.size() == 2);
    CHECK(effects[0].on_idle);
    CHECK_FALSE(effects[0].on_fire);
    CHECK(effects[1].on_ads);
}

TEST_CASE("Skin levels: a level without the finisher drops finisher-only effects")
{
    struct FinisherEffect {
        bool on_idle{}, on_fire{}, on_ads{}, on_equip{}, on_reload{}, on_inspect{}, on_finisher{};
    };
    const Restore restore;
    levels::load(json::parse(R"({"skins": [{
        "family": "fin-vandal", "weapon": "vandal", "ids": ["fin-red"], "base": ["fin-red"],
        "levels": [{"item": null, "label": "Base look", "off": ["fireFx", "finisher"]},
                   {"item": "Animation", "label": "Animation", "off": ["finisher"]},
                   {"item": "Finisher", "label": "Finisher"}]}]})"));
    const std::vector<FinisherEffect> all{{.on_finisher = true}, {.on_idle = true, .on_finisher = true}, {}};
    levels::choose(R"({"fin-vandal": 3})");
    auto full = all;
    levels::gate_effects("fin-red", full);
    CHECK(full.size() == 3);
    CHECK(full[0].on_finisher);
    // Level 2 only lacks the finisher: its effects go, everything else (even untriggered
    // material effects) stays.
    levels::choose(R"({"fin-vandal": 2})");
    auto two = all;
    levels::gate_effects("fin-red", two);
    REQUIRE(two.size() == 2);
    CHECK(two[0].on_idle);
    CHECK_FALSE(two[0].on_finisher);
    levels::choose(R"({"fin-vandal": 1})");
    auto one = all;
    levels::gate_effects("fin-red", one);
    REQUIRE(one.size() == 1);
    CHECK(one[0].on_idle);
}

TEST_CASE("Skin levels: kill effects follow the killFx part")
{
    struct KillEffect {
        bool on_idle{}, on_fire{}, on_ads{}, on_equip{}, on_reload{}, on_inspect{}, on_finisher{}, on_kill{};
    };
    const Restore restore;
    levels::load(json::parse(R"({"skins": [{
        "family": "kill-vandal", "weapon": "vandal", "ids": ["kill-red"], "base": ["kill-red"],
        "levels": [{"item": null, "label": "Base look", "off": ["fireFx", "killFx"]},
                   {"item": "VFX", "label": "VFX"}]}]})"));
    const std::vector<KillEffect> all{{.on_kill = true}, {.on_idle = true, .on_kill = true}, {.on_finisher = true}};
    levels::choose(R"({"kill-vandal": 2})");
    auto full = all;
    levels::gate_effects("kill-red", full);
    REQUIRE(full.size() == 3);
    CHECK(full[0].on_kill);
    levels::choose(R"({"kill-vandal": 1})");
    auto one = all;
    levels::gate_effects("kill-red", one);
    REQUIRE(one.size() == 2);
    CHECK(one[0].on_idle);
    CHECK_FALSE(one[0].on_kill);
    CHECK(one[1].on_finisher);
    CHECK(levels::part("killFx") == levels::Part::kill_fx);
    CHECK(levels::part("topFrag") == levels::Part::top_frag);
    CHECK_FALSE(levels::part("nope"));
}

TEST_CASE("Skin levels: a plain clip lands on the skin's bones by name")
{
    av::vm::StockGun stock;
    stock.gun = rig({"Skeleton", "Root", "Bolt", "Reflex"});
    stock.manifest = json::parse(R"({"anims": {"gunReload": {"source": "plain", "bones": [0, 1, 2, 3],
        "frames": 1, "duration": 1.0}}, "offsets": {"gunReload.anim": [0, 112]}})");
    const auto fill = [&](float root) {
        std::vector<float> values;
        for (const float x : {5.f, root, 7.f, 8.f})
            values.insert(values.end(), {x, 0.f, 0.f, 0.f, 0.f, 0.f, 1.f});
        stock.bytes.resize(values.size() * sizeof(float));
        std::memcpy(stock.bytes.data(), values.data(), stock.bytes.size());
    };
    // Other order, one bone more, one the plain gun does not have.
    const auto target = rig({"Skeleton", "Extra", "Bolt", "Root", "Reflex"});
    const auto play = [&] {
        auto pose = target.bind;
        av::vm::borrow_clip(stock, "gunReload", target, false).sample(0, false, pose);
        return pose;
    };
    fill(2.f);
    const auto pose = play();
    CHECK(pose[0].position.x == 0.f); // base axis
    CHECK(pose[1].position.x == 0.f); // skin only
    CHECK(pose[2].position.x == 7.f);
    CHECK(pose[3].position.x == 2.f);
    CHECK(pose[4].position.x == 0.f); // sight mount
    fill(90.f); // recorded around another origin
    CHECK(play()[3].position.x == 0.f);
    CHECK(play()[2].position.x == 7.f);
    fill(2.f); // a bolt that sits elsewhere on the skin moves from there
    auto moved = target;
    moved.bind[2].position.x = 10.f;
    auto shifted = moved.bind;
    av::vm::borrow_clip(stock, "gunReload", moved, false).sample(0, false, shifted);
    CHECK(shifted[2].position.x == 17.f);
    CHECK(stock.has("gunReload"));
    CHECK_FALSE(stock.has("gunInspect"));
    CHECK(stock.source("gunReload") == "plain");
}

TEST_CASE("Skin levels: the shipped data is complete and only ever unlocks")
{
    const Restore restore;
    const auto document = av::read_json(source / "data/skins/levels.json");
    levels::load(document);
    levels::choose("{}");
    std::set<std::string> seen;
    for (const auto& skin : document.at("skins")) {
        const auto family = skin.at("family").get<std::string>();
        CAPTURE(family);
        const auto& list = skin.at("levels");
        CHECK(list.size() >= 1);
        CHECK(list.size() <= 5);
        CHECK_FALSE(list.back().contains("off"));
        CHECK_FALSE(list.back().contains("rows"));
        CHECK_FALSE(skin.at("base").empty());
        for (const auto& id : skin.at("base"))
            CHECK(std::ranges::find(skin.at("ids"), id) != skin.at("ids").end());
        for (const auto& id : skin.at("ids")) CHECK(seen.insert(id.get<std::string>()).second);
        std::set<std::string> before;
        for (std::size_t i = 0; i < list.size(); ++i) {
            CHECK_FALSE(list[i].at("label").get<std::string>().empty());
            std::set<std::string> off;
            for (const auto& name : list[i].value("off", json::array())) off.insert(name.get<std::string>());
            if (i) CHECK(std::ranges::includes(before, off));
            before = std::move(off);
        }
    }
    CHECK(seen.size() > 50);
    // Gaia's Vengeance Vandal: effects and banner come with the later levels.
    CHECK(levels::choose(R"({"gaias-vengeance-vandal-all": 1})"));
    CHECK(levels::locked("gaias-vengeance-vandal-all-standard", Part::fire_fx));
    CHECK(levels::locked("gaias-vengeance-vandal-all-standard", Part::banner));
}

TEST_CASE("Skin levels: every skin of the registry's imported guns has level data")
{
    const Restore restore;
    levels::mount(source);
    const auto registry = av::read_json(source / "data/skins/registry.json");
    std::size_t with = 0;
    for (const auto& skin : registry.at("skins"))
        for (const auto& variant : skin.at("variants"))
            with += levels::level(variant.at("id").get<std::string>()) > 0;
    MESSAGE("registry colours with levels: " << with);
    CHECK(with > 0);
}

// Needs the installed packs (never in the repository): AIMVAL_LEVEL_PACKS=<content/viewmodels>.
TEST_CASE("Skin levels: installed plain guns give every locked clip")
{
    const Restore restore;
    fs::path packs = source / "assets-local/content/viewmodels";
    if (const char* folder = std::getenv("AIMVAL_LEVEL_PACKS")) packs = folder;
    if (!fs::is_regular_file(packs / "default-vandal.pack")) {
        MESSAGE("installed packs not found; skipped");
        return;
    }
    levels::mount(source);
    std::size_t skins = 0, played = 0;
    for (const auto* weapon : {"vandal", "phantom", "operator", "guardian", "sheriff", "ghost"}) {
        CAPTURE(weapon);
        const auto plain = av::vm::stock_gun(
            packs / (std::string(weapon) == "vandal" ? "default-vandal.pack" : std::string(weapon) + ".pack"));
        REQUIRE(plain);
        CHECK(plain->has("armsReload"));
        CHECK(plain->has("gunReload"));
        CHECK(plain->has("gunFire"));
        CHECK(plain->equip.is_object());
        auto inspect = plain;
        for (const auto& id : levels::stock_inspect(weapon)) {
            if (inspect->has("armsInspect")) break;
            if (const auto other = av::vm::stock_gun(packs / (id + ".pack"))) inspect = other;
        }
        CHECK(inspect->has("armsInspect"));
        const auto document = av::read_json(source / "data/skins/levels.json");
        for (const auto& skin : document.at("skins")) {
            if (skin.at("weapon") != weapon) continue;
            // The skin itself, then the packs of its lower looks.
            std::set<std::string> ids{skin.at("base").at(0).get<std::string>()};
            for (const auto& item : skin.at("levels"))
                if (item.contains("look")) ids.insert(item.at("look").get<std::string>());
            for (const auto& id : ids) {
                const auto model = av::vm::stock_gun(packs / (id + ".pack"));
                if (!model) continue;
                CAPTURE(id);
                ++skins;
                const auto check = [&](const av::vm::StockGun& from, const std::string& key) {
                    if (!from.has(key)) return;
                    const bool on_arms = key.starts_with("arms");
                    const auto& target = on_arms ? model->arms : model->gun;
                    const auto& own = on_arms ? from.arms : from.gun;
                    const auto clip = av::vm::borrow_clip(from, key, target, on_arms);
                    const auto plain_clip = av::vm::borrow_clip(from, key, own, on_arms);
                    CHECK(std::ranges::count_if(clip.bones, [](int bone) { return bone >= 0; }) > 0);
                    for (const float at : {0.f, .5f, 1.f}) {
                        auto pose = target.bind;
                        clip.sample(clip.duration * at, false, pose);
                        auto expected = own.bind;
                        plain_clip.sample(clip.duration * at, false, expected);
                        for (std::size_t i = 0; i < pose.size(); ++i) {
                            CHECK(std::isfinite(pose[i].position.x));
                            // Each part of the skin moves as far as the same part of the plain gun.
                            const int same = own.index(target.names[i]);
                            if (on_arms || same < 0) continue;
                            const auto j = static_cast<std::size_t>(same);
                            const auto moved = pose[i].position - target.bind[i].position;
                            const auto plain_moved = expected[j].position - own.bind[j].position;
                            CAPTURE(target.names[i]);
                            CAPTURE(key);
                            CHECK(glm::length(moved - plain_moved) < 4.f);
                        }
                    }
                    ++played;
                };
                for (const char* key : {"armsReload", "gunReload", "armsFire", "gunFire", "gunIdle"})
                    check(*plain, key);
                check(*inspect, "armsInspect");
                for (const char* key : {"arms", "gun"}) {
                    const auto& target = std::string(key) == "arms" ? model->arms : model->gun;
                    const auto clip = av::vm::borrow_equip(*plain, key, target);
                    auto pose = target.bind;
                    clip.sample(clip.tracks.duration * .5f, pose);
                    for (const auto& bone : pose) CHECK(std::isfinite(bone.position.x));
                    ++played;
                }
            }
        }
    }
    MESSAGE("skins " << skins << ", clips " << played);
}
