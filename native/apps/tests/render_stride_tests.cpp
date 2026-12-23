#include "viewmodel/fpgraph.hpp"

#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>

namespace {
using namespace av::vm;
namespace fs = std::filesystem;

nlohmann::json manifest(const fs::path& path)
{
    std::ifstream input(path);
    return nlohmann::json::parse(input);
}

std::vector<std::byte> bytes(const fs::path& path)
{
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    REQUIRE(input.good());
    std::vector<std::byte> result(static_cast<std::size_t>(input.tellg()));
    input.seekg(0);
    REQUIRE(input.read(reinterpret_cast<char*>(result.data()), result.size()).good());
    return result;
}

TEST_CASE("Fallback gaits keep one continuous phase and never overlay a blocked action")
{
    const auto sample = [](float speed, bool crouch) {
        FpGraphState state;
        StrideCycle cycle;
        for (int i = 0; i < 60; ++i) {
            state.update(1.f / 60, speed, 6.f, true, crouch ? 1.f : 0.f);
            cycle.advance(1.f / 60, state.move_blend, state.run_blend, state.crouch_blend,
                          1.33333f, .6f, true);
        }
        return std::pair{state, cycle};
    };
    auto [fast, run] = sample(6.f, false);
    auto [slow, walk] = sample(3.6f, false);
    auto [low, crouch] = sample(2.1f, true);
    CHECK(fast.run_blend == 1.f);
    CHECK(slow.run_blend == 0.f);
    CHECK(low.run_blend == 0.f);
    CHECK(crouch.weight < walk.weight);
    CHECK(walk.weight == run.weight);
    const float prev = run.phase;
    run.advance(.001f, 1.f, .5f, 0.f, 1.33f, .6f, true);
    CHECK(run.phase - prev == doctest::Approx(.001f * (.5f / 1.33f + .5f / .6f)));
    run.advance(.016f, 1, 1, 0, 1.33f, .6f, false);
    CHECK(run.weight == 0.f);
}

TEST_CASE("Holoflare moves the socket and the hand together in both idle forms")
{
    const auto root = fs::path(AV_TEST_SOURCE_ROOT).parent_path() / "app/site/aim-viewmodel";
    if (!fs::exists(root / "holoflare.json")) return; // Optional in a native-only checkout.
    const auto model = manifest(root / "holoflare.json");
    const auto data = bytes(root / "holoflare.bin");
    const auto motions = manifest(root / "holoflare.motions.json");
    const auto packed = bytes(root / "holoflare.motions.bin");
    const auto rig = read_rig(model.at("arms").at("skeleton"));
    // The old native path sampled this static idle placeholder as an absolute walk.
    const auto old_walk = read_clip(model.at("anims").at("armsWalk"), section(model, data, "armsWalk.anim"), rig);
    auto old_a = rig.bind, old_b = rig.bind;
    old_walk.sample(0.f, true, old_a);
    old_walk.sample(old_walk.duration * .5f, true, old_b);
    const int old_socket = rig.index("R_WeaponPoint");
    REQUIRE(old_socket >= 0);
    CHECK(glm::length(rig.world(old_a)[old_socket][3] - rig.world(old_b)[old_socket][3]) < .001f);
    MeleeStride strides(motions, packed, rig);
    REQUIRE(strides.seconds(true) < strides.seconds(false));
    const int hand = rig.index("R_Hand"), socket = rig.index(model.at("attach").at("bone").get<std::string>());
    REQUIRE(hand >= 0);
    REQUIRE(socket >= 0);
    for (auto idle : {"armsIdle", "armsAlienIdle"}) {
        auto base = rig.bind;
        read_clip(model.at("anims").at(idle), section(model, data, std::string(idle) + ".anim"), rig)
            .sample(0, false, base);
        const auto rest = rig.world(base);
        const auto grip = glm::inverse(rest[hand]) * rest[socket];
        for (float run : {0.f, .5f, 1.f}) {
            float travel = 0.f;
            auto origin = base;
            strides.apply(origin, rig, {0.f, 1.f}, run);
            const auto start = rig.world(origin)[socket][3];
            for (float phase : {.25f, .5f, .75f}) {
                auto sampled = base;
                strides.apply(sampled, rig, {phase, 1.f}, run);
                const auto world = rig.world(sampled);
                travel = std::max(travel, glm::length(world[socket][3] - start));
                const auto actual = glm::inverse(world[hand]) * world[socket];
                for (int col = 0; col < 4; ++col)
                    CHECK(glm::length(actual[col] - grip[col]) < .001f);
            }
            CHECK(travel > .1f); // cm; a static armsWalk or a cancelled root rotation fails.
        }
    }
    auto bad = motions;
    bad.at("offsets").at("walkAdd.anim") = {packed.size() + 1, 1};
    CHECK_THROWS(MeleeStride(bad, packed, rig));
}

TEST_CASE("Stock fallback blends the two gait deltas, not the authored grip")
{
    const auto clip = [](float duration, float middle) {
        Clip c;
        c.bones = {0};
        c.count = 3;
        c.duration = duration;
        for (auto x : {12.f, middle, 12.f})
            c.values.insert(c.values.end(), {x, 0, 0, 0, 0, 0, 1});
        return c;
    };
    const auto walk = clip(1.33f, 14.f), run = clip(.6f, 18.f);
    Pose rest(1);
    rest[0].position.x = 50.f;
    StockStride strides(walk, run, rest);
    const auto x = [&](float blend, float gain) {
        auto pose = rest;
        strides.apply(pose, {.5f, gain}, blend);
        return pose[0].position.x;
    };
    CHECK(x(0, 1) == 52.f);
    CHECK(x(1, 1) == 56.f);
    CHECK(x(.5f, 1) == 54.f);
    CHECK(x(0, .5f) == 51.f);
    CHECK(x(1, 0) == 50.f);
}

TEST_CASE("Shipped knife locomotion pairs decode on their own arm skeletons")
{
    const auto root = fs::path(AV_TEST_SOURCE_ROOT).parent_path();
    const auto profiles = root / "app/site/aim-viewmodel";
    if (!fs::exists(profiles)) return;
    const auto check = [](const fs::path& directory, const std::string& model, const std::string& motion) {
        CAPTURE(model);
        const auto m = manifest(directory / (model + ".json"));
        const auto rig = read_rig(m.at("arms").at("skeleton"));
        const auto md = manifest(directory / (motion + ".json"));
        const auto data = bytes(directory / (motion + ".bin"));
        MeleeStride strides(md, data, rig);
        const int socket = rig.index(m.at("attach").at("bone").get<std::string>());
        REQUIRE(socket >= 0);
        for (float run : {0.f, 1.f}) {
            std::array<glm::vec3, 5> socket_at{};
            for (std::size_t n = 0; n < socket_at.size(); ++n) {
                auto sampled = rig.bind;
                strides.apply(sampled, rig, {float(n) / 5.f, 1.f}, run);
                REQUIRE(std::ranges::all_of(sampled, [](const auto& bone) {
                    return std::abs(glm::length(bone.rotation) - 1.f) < .001f;
                }));
                socket_at[n] = rig.world(sampled)[socket][3];
            }
            CHECK(std::ranges::any_of(socket_at, [&](glm::vec3 p) {
                return glm::length(p - socket_at[0]) > .01f;
            }));
        }
    };
    for (const auto& entry : fs::directory_iterator(profiles)) {
        const std::string name = entry.path().filename().string();
        const std::string suffix = ".motions.json";
        if (!name.ends_with(suffix)) continue;
        const std::string stem = name.substr(0, name.size() - suffix.size());
        if (!manifest(entry.path()).contains("additives")) continue; // gun motion bundles
        auto model = stem;
        if (stem == "vct-2025-karambit" || stem == "vct-2026-sigil") model += "-americas";
        check(profiles, model, stem + ".motions");
    }
    check(root / "base/aim-viewmodel", "knife", "melee.knife.b996f03cc9");
}
}
