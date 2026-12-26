#include "../client/bot_ragdoll.hpp"
#include "finisher/finisher.hpp"

#include "av/assets/pack.hpp"
#include "av/core/skin_levels.hpp"

#include <doctest/doctest.h>
#include <d3d11.h>
#include <wrl/client.h>

#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace {

using av::finisher::Script;

// One moving node, one prop with two bones samples, a victim that rises and burns.
struct Sample {
    nlohmann::json json;
    std::vector<std::byte> bytes;

    void add(const std::string& name, const std::vector<float>& values)
    {
        json["offsets"][name] = {bytes.size(), values.size() * 4};
        const auto at = bytes.size();
        bytes.resize(at + values.size() * 4);
        std::memcpy(bytes.data() + at, values.data(), values.size() * 4);
    }
    Sample()
    {
        json = nlohmann::json::parse(R"({"id":"test","length":3,
            "nodes":[{"name":"n0","from":1,"to":2,"samples":2},
                     {"name":"n1","from":0,"to":3,"matrix":[1,0,0,5,0,1,0,6,0,0,1,7]}],
            "scene":[{"name":"s0","vertices":3,"indices":3,"bones":1,"samples":1,"from":0.5,"to":2.5,
                      "tint":[1,1,1],"glow":[0,0,0],"rim":[0,0,0],"mode":"add",
                      "in":[0.5,1],"spans":[[0.5,1.5],[2,2.5]]}],
            "sounds":[{"t":1,"files":["b.wav"]},{"t":0,"files":["a.wav"]}],
            "body":{"burn":[1,2],"color":[1,0,0],"move":[[0,0,0,0],[1,10,20,100]],"clip":null}})");
        add("n0.track", {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 10, 0, 1, 0, 0, 0, 0, 1, 0});
        add("s0.bones", {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0});
    }
};

av::agents::Instance bot(unsigned id)
{
    av::agents::Instance out;
    out.id = id;
    out.position = {1, 0, 1};
    return out;
}

}

TEST_CASE("a finisher's script reads its nodes, props and victim")
{
    Sample sample;
    const auto script = Script::parse(sample.json, sample.bytes);
    CHECK(av::finisher::sample(script.nodes[0], 1.025f)[3].x == doctest::Approx(5));
    CHECK(av::finisher::sample(script.nodes[0], 9)[3].x == doctest::Approx(10));
    CHECK(av::finisher::sample(script.nodes[1], 2)[3].z == doctest::Approx(7));
    const auto& prop = script.props.front();
    CHECK(av::finisher::presence(prop, .4f) == 0);
    CHECK(av::finisher::presence(prop, .75f) == doctest::Approx(.5));
    CHECK(av::finisher::presence(prop, 1.2f) == 1);
    CHECK(av::finisher::presence(prop, 1.7f) == 0);
    CHECK(av::finisher::presence(prop, 2.2f) == 1);
    CHECK(av::finisher::presence(prop, 2.6f) == 0);
    CHECK(script.sounds.front().files.front() == "a.wav");
    const auto half = script.body(.5f), burning = script.body(1.5f);
    CHECK(half.offset.y == doctest::Approx(.5)); // UE up is the world's up
    CHECK(half.offset.z == doctest::Approx(.05)); // UE forward is the agent's forward
    CHECK_FALSE(half.hidden);
    CHECK(burning.burn == doctest::Approx(.5));
    CHECK(script.body(2.1f).hidden);

    sample.bytes.resize(sample.bytes.size() - 4);
    CHECK_THROWS(Script::parse(sample.json, sample.bytes));
}

TEST_CASE("an effect with a loop repeats it for as long as it is shown")
{
    Sample sample;
    sample.json["loop"] = {1, 2.5};
    const auto script = Script::parse(sample.json, sample.bytes);
    CHECK(script.moment(.4f) == doctest::Approx(.4));
    CHECK(script.moment(2.4f) == doctest::Approx(2.4));
    CHECK(script.moment(2.5f) == doctest::Approx(1));
    CHECK(script.moment(6) == doctest::Approx(1.5));
    sample.json["loop"] = {1, 3.5};
    CHECK_THROWS(Script::parse(sample.json, sample.bytes));
}

TEST_CASE("an effect points along a throw, straight up too")
{
    const auto level = av::finisher::placement({1, 2, 3}, glm::vec3{2, 0, 0}), turned = av::finisher::placement({1, 2, 3}, 1.5707963f);
    for (int c = 0; c < 4; ++c) for (int r = 0; r < 3; ++r) CHECK(level[c][r] == doctest::Approx(turned[c][r]).epsilon(1e-4));
    const auto up = av::finisher::placement({0, 0, 0}, glm::vec3{0, 5, 0});
    CHECK(up[0].y == doctest::Approx(.01));
    CHECK(glm::determinant(glm::mat3(up)) == doctest::Approx(glm::determinant(glm::mat3(level))));
}

TEST_CASE("a finisher stands at the victim's feet and faces the killer")
{
    const auto place = av::finisher::placement({3, 1, 5}, 1.5707963f); // the killer is toward +X
    const auto front = place * glm::vec4{100, 0, 0, 1}, top = place * glm::vec4{0, 0, 200, 1};
    CHECK(front.x == doctest::Approx(4));
    CHECK(front.z == doctest::Approx(5));
    CHECK(top.y == doctest::Approx(3));
    CHECK(glm::determinant(glm::mat3(place)) > 0);
}

TEST_CASE("a skin level without the finisher plays none, and other skins are dropped")
{
    const auto root = std::filesystem::temp_directory_path() / "aimval-finisher-test";
    std::filesystem::create_directories(root / "data/skins");
    std::ofstream(root / "data/skins/finishers.json") << R"({"gun-a":"fire","gun-b":"ice","gun-c":"fire"})";
    const av::finisher::Catalog catalog(root);
    CHECK(catalog.size() == 3);
    CHECK(catalog.find("gun-a") == "fire");
    CHECK(catalog.find("gun-z").empty());

    // A level's own look pack plays the finisher of its skin, unless the level lacks it.
    av::skin_levels::load(nlohmann::json::parse(R"({"skins":[{"family":"a","weapon":"vandal","ids":["gun-a"],
        "base":["gun-a"],"levels":[{"off":["finisher"],"look":"gun-a-lv1","lookOff":["finisher"]},
                                   {"look":"gun-a-lv2"},{}]}]})"));
    CHECK(catalog.find("gun-a") == "fire");
    CHECK(catalog.find("gun-a-lv2") == "fire");
    CHECK(catalog.find("gun-a-lv1").empty());

    // The shipped levels: every skin with a finisher loses it at level 1.
    const auto native = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    av::skin_levels::mount(native);
    const av::finisher::Catalog shipped(native);
    unsigned gated = 0;
    if (shipped.size()) {
        const std::string skin = "rgx-11z-pro-vandal-all-standard";
        CHECK_FALSE(shipped.find(skin).empty());
        const auto levels = nlohmann::json::parse(std::ifstream(native / "data/skins/levels.json"));
        nlohmann::json lowest;
        for (const auto& row : levels.at("skins")) lowest[row.at("family").get<std::string>()] = 1;
        REQUIRE(av::skin_levels::choose(lowest.dump()));
        gated = shipped.find(skin).empty();
        CHECK(gated == 1);
        (void)av::skin_levels::choose("{}");
    }
    av::skin_levels::load(nlohmann::json{{"skins", nlohmann::json::array()}});

    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                                        &device, nullptr, &context)));
    av::finisher::Player player(device.Get(), root);
    using Skins = std::array<std::string_view, 3>;
    player.want(Skins{"gun-a", "gun-c", "plain"});
    CHECK(player.held() == 1); // both skins share one finisher
    while (player.held() != 1 || player.ready("gun-a")) {} // no pack here: stays empty, never throws
    player.want(Skins{"gun-b", "", ""});
    for (int i = 0; i < 200 && player.held() > 1; ++i) {
        Sleep(5);
        player.want(Skins{"gun-b", "", ""});
    }
    CHECK(player.held() == 1);
    CHECK_FALSE(player.playing(0));
    std::filesystem::remove_all(root);
}

TEST_CASE("the victim keeps its body for the whole finisher and turns to the killer")
{
    Sample sample;
    const auto script = std::make_shared<const Script>(Script::parse(sample.json, sample.bytes));
    BotRagdolls corpses;
    corpses.shown(bot(7), 1);
    REQUIRE(corpses.start(7, 0, 2, 0, false, 1, 1, 1, 9, "Normal", 999, 10.0,
        [](auto...) { return std::optional(av::agents::DeathClip{"death", .1, .2}); }));
    const auto at = corpses.finish(7, script, {}, 9, 1);
    REQUIRE(at);
    CHECK(at->yaw == doctest::Approx(1.5707963));
    corpses.update(11.5);
    std::vector<av::agents::Instance> out;
    corpses.emit(out);
    REQUIRE(out.size() == 1);
    CHECK(out[0].burn == doctest::Approx(.5));
    CHECK(out[0].position.y == doctest::Approx(1));
    CHECK(out[0].position.x == doctest::Approx(1.1)); // moved toward the killer
    corpses.update(12.5); // burnt, but the finisher still runs
    out.clear();
    corpses.emit(out);
    CHECK(out.empty());
    CHECK_FALSE(corpses.empty());
    corpses.update(13.1);
    CHECK(corpses.empty());
}

TEST_CASE("a finisher draws its props and particles in their own time and leaves the picture alone in between")
{
    using Microsoft::WRL::ComPtr;
    // Two moments: a sprite on a node that only exists from 1 s to 2 s, and a triangle from 2.5 s on.
    Sample sample;
    sample.json["nodes"] = nlohmann::json::parse(
        R"([{"name":"n0","from":1,"to":2,"matrix":[1,0,0,0,0,1,0,0,0,0,1,100]}])");
    sample.json["scene"] = nlohmann::json::parse(
        R"([{"name":"s0","vertices":3,"indices":3,"bones":1,"samples":1,"from":2.2,"to":2.45,
             "tint":[1,1,1],"glow":[0,0,0],"rim":[0,0,0]}])");
    struct Vertex { float position[3], normal[3], uv[2]; std::uint8_t joints[4], weights[4]; };
    const auto corner = [](float y, float z) { return Vertex{{0, y, z}, {1, 0, 0}, {0, 0}, {0, 0, 0, 0}, {255, 0, 0, 0}}; };
    const std::array triangle{corner(-60, 40), corner(60, 40), corner(0, 160)};
    const std::array<std::uint16_t, 3> order{0, 1, 2};
    const auto blob = [&](const char* name, const void* data, std::size_t size) {
        sample.json["offsets"][name] = {sample.bytes.size(), size};
        const auto at = sample.bytes.size();
        sample.bytes.resize(at + size);
        std::memcpy(sample.bytes.data() + at, data, size);
    };
    blob("s0.vertex", triangle.data(), sizeof(triangle));
    blob("s0.index", order.data(), sizeof(order));
    sample.json["meshes"] = nlohmann::json::object();
    sample.json["descriptor"] = nlohmann::json::parse(R"({"skin":"test","levels":{"base":[],"vfx":["e0"]},
        "bloom":{"threshold":1,"strength":0,"smoothness":0.1,"size":0.4},
        "effects":{"e0":{"type":"sprite","bone":"n0","extent":[80,80],"color":[1,1,1],"on":["inspect"],
            "particles":{"births":[1],"life":1}}}})");

    const auto file = std::filesystem::temp_directory_path() / "aimval-finisher-draw.pack";
    const auto packed = [&] {
        av::assets::Pack pack;
        const auto text = sample.json.dump();
        const auto* letters = reinterpret_cast<const std::byte*>(text.data());
        pack.blobs.push_back({"finisher.json", {letters, letters + text.size()}});
        pack.blobs.push_back({"finisher.bin", sample.bytes});
        av::assets::write_pack(file, pack);
        return file;
    };

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                                        &device, nullptr, &context)));
    av::finisher::Effect effect(device.Get(), packed());
    std::filesystem::remove(file);
    constexpr unsigned size = 128;
    ComPtr<ID3D11Texture2D> picture, copy, depth_picture;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11DepthStencilView> depth;
    D3D11_TEXTURE2D_DESC desc{size, size, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0},
                              D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0};
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &picture)));
    REQUIRE(SUCCEEDED(device->CreateRenderTargetView(picture.Get(), nullptr, &target)));
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &copy)));
    const D3D11_TEXTURE2D_DESC deep{size, size, 1, 1, DXGI_FORMAT_D32_FLOAT, {1, 0},
                                    D3D11_USAGE_DEFAULT, D3D11_BIND_DEPTH_STENCIL, 0, 0};
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&deep, nullptr, &depth_picture)));
    REQUIRE(SUCCEEDED(device->CreateDepthStencilView(depth_picture.Get(), nullptr, &depth)));

    // The victim stands at the origin and faces the camera, which looks along -Z.
    av::MapCamera camera{};
    camera.eye = {0, 1, 4};
    camera.fov_16_9 = 103;
    camera.yaw = camera.pitch = camera.roll = 0;
    if (av::map_forward(0, 0)[2] > 0) camera.yaw = 3.14159265f;
    const auto changed = [&](float seconds, av::finisher::Effect& effect, float clear = 1) {
        const float grey[4]{.2f, .2f, .2f, 1};
        context->ClearRenderTargetView(target.Get(), grey);
        context->ClearDepthStencilView(depth.Get(), D3D11_CLEAR_DEPTH, clear, 0);
        effect.draw(context.Get(), target.Get(), depth.Get(), size, size, camera,
                    av::finisher::placement({0, 0, 0}, 0), seconds);
        context->CopyResource(copy.Get(), picture.Get());
        D3D11_MAPPED_SUBRESOURCE map{};
        REQUIRE(SUCCEEDED(context->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &map)));
        unsigned count = 0;
        for (unsigned y = 0; y < size; ++y) {
            const auto* row = static_cast<const std::uint8_t*>(map.pData) + y * map.RowPitch;
            for (unsigned x = 0; x < size; ++x) count += std::abs(row[x * 4] - 51) > 1;
        }
        context->Unmap(copy.Get(), 0);
        return count;
    };
    const auto pixel = [&](unsigned x, unsigned y) { // of the last picture
        D3D11_MAPPED_SUBRESOURCE map{};
        REQUIRE(SUCCEEDED(context->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &map)));
        const auto* p = static_cast<const std::uint8_t*>(map.pData) + y * map.RowPitch + x * 4;
        const std::array<std::uint8_t, 3> out{p[0], p[1], p[2]};
        context->Unmap(copy.Get(), 0);
        return out;
    };
    // The first draw comes before the node exists; the effect must still show up later.
    CHECK(changed(.5f, effect) == 0);
    CHECK(effect.drawn() == 0);
    CHECK(changed(1.5f, effect) > 50);
    CHECK(effect.drawn() == 1);
    CHECK(changed(2.1f, effect) == 0);
    CHECK(changed(2.3f, effect) > 50);
    CHECK(changed(3.5f, effect) == 0);

    // A one-sided prop shows its front (counter clockwise), not its back.
    sample.json["scene"][0]["cull"] = true;
    av::finisher::Effect front(device.Get(), packed());
    CHECK(changed(2.3f, front) > 50);
    const std::array<std::uint16_t, 3> turned{2, 1, 0};
    blob("s0.index", turned.data(), sizeof(turned));
    av::finisher::Effect back(device.Get(), packed());
    std::filesystem::remove(file);
    CHECK(changed(2.3f, back) == 0);
    sample.json["scene"][0].erase("cull");

    // Bright red goes through the game's own film curve; Blender's made it salmon.
    sample.json["scene"][0]["tint"] = {0.1, 0, 0};
    sample.json["scene"][0]["glow"] = {6, 0.4, 0.2}; // no light picture: half of it, times the white base
    av::finisher::Effect red(device.Get(), packed());
    std::filesystem::remove(file);
    REQUIRE(changed(2.3f, red) > 50);
    const auto middle = pixel(size / 2, size / 2);
    MESSAGE("red prop: ", int(middle[0]), " ", int(middle[1]), " ", int(middle[2]));
    CHECK(middle[0] > 215);
    CHECK(middle[1] < middle[0] * 2 / 3); // the game's curve gives 155 for this light
    CHECK(middle[2] < middle[0] * 45 / 100);
    // An empty layer over the frame gives the frame back: the background's way through the curve and back is exact.
    sample.json["scene"][0]["mode"] = "add";
    sample.json["scene"][0]["tint"] = {0.002, 0.002, 0.002};
    sample.json["scene"][0]["glow"] = {0, 0, 0};
    av::finisher::Effect faint(device.Get(), packed());
    std::filesystem::remove(file);
    (void)changed(2.3f, faint);
    CHECK(faint.drawn() == 1);
    for (const int c : pixel(size / 2, size / 2)) CHECK(std::abs(c - 51) <= 1);
    CHECK(changed(2.3f, faint) == 0);
    sample.json["scene"][0].erase("mode");
    sample.json["scene"][0]["tint"] = {1, 1, 1};
    sample.json["scene"][0]["glow"] = {0, 0, 0};

    // Marked as sky, both show where the depth buffer is clear and hide behind any wall.
    CHECK(changed(1.5f, effect, .9999f) > 50);
    CHECK(changed(2.3f, effect, .9999f) > 50);
    sample.json["scene"][0]["sky"] = true;
    sample.json["descriptor"]["effects"]["e0"]["sky"] = true;
    av::finisher::Effect sky(device.Get(), packed());
    std::filesystem::remove(file);
    CHECK(changed(1.5f, sky) > 50);
    CHECK(changed(2.3f, sky) > 50);
    CHECK(changed(1.5f, sky, .9999f) == 0);
    CHECK(changed(2.3f, sky, .9999f) == 0);

    // A decal far wider than the view stays when it lies on the floor, and fades when it does not.
    auto& decal = sample.json["descriptor"]["effects"]["e0"];
    decal.erase("sky");
    decal["extent"] = {4000, 4000};
    av::finisher::Effect wall(device.Get(), packed());
    CHECK(changed(1.5f, wall) == 0);
    decal["ground"] = true;
    av::finisher::Effect floor(device.Get(), packed());
    std::filesystem::remove(file);
    CHECK(changed(1.5f, floor) > 50);
}
