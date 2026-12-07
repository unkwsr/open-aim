#include "creator_map.hpp"
#include "creator_detailed.hpp"
#include "av/sim/collision.hpp"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <objbase.h>
#include <d3d11.h>
#include <wrl/client.h>

TEST_CASE("Creator detailed view loads the map and agent packs" * doctest::timeout(120))
{
    namespace fs = std::filesystem;
    const fs::path root = AV_TEST_SOURCE_ROOT;
    const auto map = root / "content/maps/aimrush1.pack";
    if (!fs::is_regular_file(map) || !fs::is_regular_file(root / "content/agents/rig.pack")) {
        MESSAGE("Creator detailed test requires map and agent packs");
        return;
    }
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    auto result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context);
    if (FAILED(result)) {
        result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
            nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context);
    }
    REQUIRE(SUCCEEDED(result));
    aimval::CreatorDetailed view(device.Get(), root, map, "aimrush1");
    REQUIRE(view.agents_available());
    av::MapCamera camera;
    camera.eye = {0, 8, 8};
    camera.pitch = -0.7f;
    av::agents::Instance agent;
    agent.look = "phoenix";
    agent.motion = "stand";
    agent.outline = false;
    const auto pixels = [&](ID3D11ShaderResourceView* source) {
        Microsoft::WRL::ComPtr<ID3D11Resource> resource;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture, staging;
        source->GetResource(&resource);
        REQUIRE(SUCCEEDED(resource.As(&texture)));
        D3D11_TEXTURE2D_DESC desc{};
        texture->GetDesc(&desc);
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &staging)));
        context->CopyResource(staging.Get(), texture.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        REQUIRE(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
        std::vector<std::uint8_t> result;
        for (unsigned y = 0; y < desc.Height; ++y) {
            const auto* row = static_cast<const std::uint8_t*>(mapped.pData) + y * mapped.RowPitch;
            result.insert(result.end(), row, row + desc.Width * 4);
        }
        context->Unmap(staging.Get(), 0);
        return result;
    };
    const auto without_agent = pixels(view.render(context.Get(), 96, 64, camera, {}));
    const auto with_agent = pixels(view.render(context.Get(), 96, 64, camera, {&agent, 1}));
    CHECK(with_agent != without_agent);
    CHECK(view.pick(context.Get(), 96, 0) == std::nullopt);
    const auto picked = view.pick(context.Get(), 48, 32);
    REQUIRE(picked.has_value());
    const auto forward = av::map_forward(camera.yaw, camera.pitch);
    CHECK((picked->position[1] - camera.eye[1]) / (picked->position[2] - camera.eye[2]) ==
        doctest::Approx(forward[1] / forward[2]).epsilon(.08));
    CHECK(std::hypot(picked->normal[0], picked->normal[1], picked->normal[2]) == doctest::Approx(1));
    CHECK(view.render(context.Get(), 64, 96, camera, {&agent, 1}) != nullptr);
}

TEST_CASE("Creator detailed agents face the start unless their move has fixed facing")
{
    const auto bot = av::sim::new_bot("still", {0, 0, 0});
    const nlohmann::json start{{"x", 1}, {"z", 0}};
    CHECK(aimval::creator_agent_yaw(bot, start) == doctest::Approx(-1.5707963));
    auto fixed = bot;
    fixed["facing"] = 90;
    CHECK(aimval::creator_agent_yaw(fixed, start) == doctest::Approx(1.5707963));
    fixed["move"] = "peek";
    CHECK(aimval::creator_agent_yaw(fixed, start) == doctest::Approx(-1.5707963));
    fixed["peekFacing"] = 180;
    CHECK(aimval::creator_agent_yaw(fixed, start) == doctest::Approx(3.1415926));
}

TEST_CASE("Creator detailed camera moves in camera space at upstream speed")
{
    std::array<double, 3> target{};
    aimval::creator_fly(target, 0, 1, 0, 1, false, .05);
    CHECK(target[0] == doctest::Approx(0));
    CHECK(target[1] == doctest::Approx(.39));
    CHECK(target[2] == doctest::Approx(-.45));
    aimval::creator_fly(target, 0, 1, 1, 0, true, 1);
    CHECK(target[0] == doctest::Approx(1.35 / std::sqrt(2.0)));
    CHECK(target[2] == doctest::Approx(-.45 - 1.35 / std::sqrt(2.0)));
}

TEST_CASE("Creator detailed placement stands on visible map tops and beside walls")
{
    aimval::CreatorSurface surface{{1.123f, 2.126f, 3.126f}, {0, 1, 0}};
    av::sim::StudioLevels levels;
    auto top = aimval::creator_stand_on(surface, levels, false, {});
    REQUIRE(top);
    CHECK((*top)[0] == doctest::Approx(1.12));
    CHECK((*top)[1] == doctest::Approx(2.13));
    surface.normal = {1, 0, 0};
    CHECK_FALSE(aimval::creator_stand_on(surface, levels, false, {}));
    levels.at = [](double, double) { return std::vector<double>{-2, 1, 4}; };
    auto wall = aimval::creator_stand_on(surface, levels, false, [](const auto&) { return true; });
    REQUIRE(wall);
    CHECK((*wall)[0] == doctest::Approx(1.5));
    CHECK((*wall)[1] == doctest::Approx(1));
    CHECK_FALSE(aimval::creator_stand_on(surface, levels, false, [](const auto&) { return false; }));
}

TEST_CASE("Creator minimap fits its world aspect at different stage sizes")
{
    for (const auto [width, height] : {std::pair{1200.0, 600.0}, std::pair{600.0, 1200.0},
             std::pair{800.0, 800.0}}) {
        const auto fit = aimval::creator_map_fit(width, height, 80, 40);
        CHECK(fit[2] / fit[3] == doctest::Approx(2.0));
        CHECK(fit[0] * 2 + fit[2] == doctest::Approx(width));
        CHECK(fit[1] * 2 + fit[3] == doctest::Approx(height));
        CHECK(fit[2] <= width);
        CHECK(fit[3] <= height);
    }
    CHECK(aimval::creator_map_fit(0, 1, 1, 1)[2] == 0);
}

TEST_CASE("Creator map pack rejects paths outside the maps folder")
{
    const auto root = std::filesystem::path(AV_TEST_SCRATCH) / "creator-map-path";
    std::filesystem::create_directories(root / "content/maps");
    std::ofstream(root / "content/escape.pack").put('x');
    CHECK(aimval::creator_map_pack(root / "data", "../escape").empty());
    std::filesystem::remove_all(root);
}

TEST_CASE("Creator map backdrop is a PNG and refreshes when stale")
{
    const auto com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const auto folder = std::filesystem::path(AV_TEST_SCRATCH) / "creator-map";
    std::error_code error;
    std::filesystem::remove_all(folder, error);
    std::filesystem::create_directories(folder, error);

    av::assets::Texture texture;
    texture.format = av::assets::TextureFormat::rgba8;
    av::assets::TextureMip mip;
    mip.width = 2;
    mip.height = 2;
    mip.bytes = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255};
    texture.mips.push_back(mip);

    const auto png = folder / "ascent.png";
    REQUIRE(aimval::write_creator_map_png(png, texture));
    const auto signature = [&] {
        std::ifstream file(png, std::ios::binary);
        std::array<std::uint8_t, 8> read{};
        file.read(reinterpret_cast<char*>(read.data()), read.size());
        return read;
    }();
    const std::array<std::uint8_t, 8> expected{0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    CHECK(signature == expected);

    const auto pack = folder / "ascent.pack";
    {
        std::ofstream file(pack, std::ios::binary);
        file << "pack";
    }
    // The pack is newer than the picture, so the backdrop must be regenerated.
    // Set the time explicitly: a fast write can land in the same clock tick as
    // the PNG, which is a current picture too.
    std::filesystem::last_write_time(pack,
        std::filesystem::last_write_time(png) + std::chrono::minutes(1));
    CHECK_FALSE(aimval::creator_map_png_current(png, pack));
    std::filesystem::last_write_time(png,
        std::filesystem::last_write_time(pack) + std::chrono::minutes(1));
    CHECK(aimval::creator_map_png_current(png, pack));
    // Old builds wrote BMP bytes under the .png name; that is not current either.
    {
        std::ofstream file(png, std::ios::binary | std::ios::trunc);
        file << "BM";
    }
    CHECK_FALSE(aimval::creator_map_png_current(png, pack));
    std::filesystem::remove_all(folder, error);
    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
}

TEST_CASE("Creator play and export pack a collision-backed Hunter grid")
{
    namespace fs = std::filesystem;
    using nlohmann::json;
    using namespace av::sim;
    const auto root = fs::path(AV_TEST_SCRATCH) / "creator-hunter";
    const auto folder = root / "aim-maps";
    const auto collision = folder / "pitt.collision.json";
    const av::FileLayers layers({root});
    fs::create_directories(folder);
    fs::remove(collision);

    auto drill = new_drill("pitt");
    drill["start"] = {{"x", -4}, {"y", 0}, {"z", 3}, {"facing", 0}};
    drill["items"].push_back(new_bot("hunter", {-4, 0, -3}));
    const auto replay = [&](const json& exported) {
        const auto parsed = parse_drill(exported, "creator-hunter-test.json");
        const auto& behaviors = parsed.doc.actors.at(0).behaviors;
        for (const auto& behavior : behaviors) {
            if (const auto* hunter = behavior.as<ReplayBehavior>()) {
                return *hunter;
            }
        }
        FAIL("Expected a Hunter replay behavior");
        return ReplayBehavior{};
    };
    CHECK_FALSE(replay(aimval::export_creator_scenario(layers, drill)).walk.has_value());

    json vertices = json::array();
    const auto quad = [&](const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d) {
        for (const auto& p : {a, b, c, a, c, d}) {
            for (double component : {p.x, p.y, p.z}) {
                vertices.push_back(component);
            }
        }
    };
    quad({-10, 0, -10}, {10, 0, -10}, {10, 0, 10}, {-10, 0, 10});
    quad({-7, 3, -5}, {-2, 3, -5}, {-2, 3, 5}, {-7, 3, 5});
    quad({0, 0.5, -10}, {0, 0.5, 10}, {0, 0.7, 10}, {0, 0.7, -10});
    quad({-8, 1.2, -10}, {-8, 1.2, 10}, {-8, 1.4, 10}, {-8, 1.4, -10});
    std::vector<int> indices;
    for (std::size_t i = 0; i < vertices.size() / 3; ++i) {
        indices.push_back(static_cast<int>(i));
    }
    const json doc{{"space", "studio-m"},
        {"prims", json::array({{{"name", "Test"}, {"pos", vertices},
            {"idx", indices}, {"tris", 8}}})},
        {"sets", {{"pawn", {{"prim", {0}}, {"m", {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}},
            {"count", 1}, {"tris", 8}}}}}};
    std::ofstream(collision) << doc.dump();

    const auto levels = CollisionWorld::load_studio_levels(collision);
    const std::vector<double> stacked{0, 3};
    CHECK(levels.at(-4, 0) == stacked);
    CHECK(levels.wall(-0.25, 0.6, 0, 0.25, 0.6, 0));
    CHECK_FALSE(levels.wall(-0.25, 1.3, 0, 0.25, 1.3, 0));
    CHECK(levels.wall(-7.75, 1.3, 0, -8.25, 1.3, 0));
    CHECK_FALSE(levels.wall(-7.75, 0.6, 0, -8.25, 0.6, 0));
    const auto hunter = replay(aimval::export_creator_scenario(layers, drill));
    REQUIRE(hunter.walk);
    REQUIRE(hunter.gridKey);
    CHECK(hunter.gridKey->find(":w") != std::string::npos);
    const auto grid = unpack_walk(*hunter.walk);
    CHECK(grid.cells > 20);
    CHECK(walk_floor(grid, -4, 0) == 0.0);
    CHECK_FALSE(walk_floor(grid, 1, 0));
    CHECK_FALSE(walk_floor(grid, -9, 0));
    fs::remove(collision);
}
