#include "av/core/json.hpp"
#include "av/render/static_map.hpp"
#include "map_fixture.hpp"
#include "src/map_pvs.hpp"

#include <doctest/doctest.h>

#include <d3d11.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <ranges>
#include <set>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;

constexpr unsigned sampled_eyes = 24;

struct Offscreen {
    unsigned width = 960;
    unsigned height = 540;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Texture2D> color;
    ComPtr<ID3D11RenderTargetView> target;

    bool create(D3D_DRIVER_TYPE driver = D3D_DRIVER_TYPE_HARDWARE)
    {
        if (FAILED(D3D11CreateDevice(nullptr, driver, nullptr, 0, nullptr, 0,
                                     D3D11_SDK_VERSION, &device, nullptr, &context))) {
            return false;
        }
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        return SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &color)) &&
               SUCCEEDED(device->CreateRenderTargetView(color.Get(), nullptr, &target));
    }

    std::vector<unsigned char> pixels()
    {
        D3D11_TEXTURE2D_DESC desc;
        color->GetDesc(&desc);
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> staging;
        REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &staging)));
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->CopyResource(staging.Get(), color.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        REQUIRE(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
        std::vector<unsigned char> bytes(static_cast<std::size_t>(width) * height * 4);
        for (unsigned row = 0; row < height; ++row) {
            std::copy_n(static_cast<const unsigned char*>(mapped.pData) +
                            static_cast<std::size_t>(row) * mapped.RowPitch,
                        width * 4, bytes.data() + static_cast<std::size_t>(row) * width * 4);
        }
        context->Unmap(staging.Get(), 0);
        return bytes;
    }
};

fs::path source_root() { return fs::path(AV_TEST_SOURCE_ROOT); }

fs::path content_root()
{
    if (const auto configured = std::getenv("AIMVAL_CONTENT")) {
        return configured;
    }
    return source_root() / "content";
}

std::vector<av::MapCamera> probes(const nlohmann::json& poses, const std::string& map,
                                  const std::vector<std::array<float, 3>>& eyes)
{
    constexpr float quarter = 1.5707964f;
    std::vector<av::MapCamera> result;
    for (const auto& pose : poses.at("maps").at(map)) {
        av::MapCamera camera;
        camera.eye = pose.at("eye").get<std::array<float, 3>>();
        camera.yaw = pose.at("yaw").get<float>();
        camera.pitch = pose.at("pitch").get<float>();
        result.push_back(camera);
    }
    for (const auto& eye : eyes) {
        for (unsigned heading = 0; heading < 4; ++heading) {
            av::MapCamera camera;
            camera.eye = eye;
            camera.yaw = quarter * static_cast<float>(heading);
            camera.pitch = heading % 2 ? -.2f : .1f;
            result.push_back(camera);
        }
    }
    return result;
}

}

// The baked PVS must never remove a batch that reaches the picture. Every probe renders with
// PVS on and off and the pixels must match exactly. Probes are the authored poses plus
// standing eyes sampled on the floor of interior PVS cells, four headings each.
TEST_CASE("map PVS never culls a visible batch at sampled positions" * doctest::timeout(1800))
{
    const auto maps = av::read_json(source_root() / "data" / "maps.json").at("maps");
    const auto poses = av::read_json(source_root() / "data" / "render" / "poses.json");
    const auto content = content_root() / "maps";
    if (!fs::is_directory(content)) {
        std::cout << "Skipped map PVS test: no content folder at " << content.string() << '\n';
        return;
    }
    Offscreen output;
    if (!output.create()) {
        std::cout << "Skipped map PVS test: no hardware D3D11 adapter\n";
        return;
    }
    // openVaim 1.5.0 ships these maps with a null PVS bake, so there is nothing to compare.
    const std::set<std::string> unbaked{"aimrush1", "aimrush2", "fastreflex"};
    unsigned hidden_total = 0;
    for (const auto& [id, info] : maps.items()) {
        CAPTURE(id);
        const auto pack = content / (id + ".pack");
        REQUIRE_MESSAGE(fs::is_regular_file(pack), "missing map pack " << pack.string());
        const auto eyes = av::sample_pvs_eyes(pack, sampled_eyes);
        if (eyes.empty() && unbaked.contains(id)) {
            continue;
        }
        CHECK(eyes.size() >= sampled_eyes / 2);
        av::StaticMap map(output.device.Get(), pack);
        const av::MapEnvironment environment;
        const auto video = av::pvs_validation_video({});
        unsigned compared = 0;
        for (const auto& camera : probes(poses, id, eyes)) {
            const auto draw = [&](bool pvs) {
                return map.draw(output.context.Get(), output.target.Get(), output.width,
                                output.height, camera, environment, video, pvs);
            };
            const auto stats = draw(true);
            const auto with_pvs = output.pixels();
            (void)draw(false);
            const auto without_pvs = output.pixels();
            hidden_total += stats.pvs_hidden;
            ++compared;
            if (with_pvs != without_pvs) {
                const auto changed = std::ranges::count_if(
                    std::views::iota(std::size_t{0}, with_pvs.size() / 4), [&](std::size_t i) {
                        return !std::equal(with_pvs.begin() + i * 4, with_pvs.begin() + i * 4 + 4,
                                           without_pvs.begin() + i * 4);
                    });
                FAIL_CHECK("PVS changed " << changed << " pixels at eye " << camera.eye[0] << ' '
                           << camera.eye[1] << ' ' << camera.eye[2] << " yaw " << camera.yaw);
            }
        }
        CHECK(compared >= 10 + sampled_eyes / 2 * 4);
    }
    CHECK_MESSAGE(hidden_total > 0, "PVS culled nothing, so the comparison proves nothing");
}

TEST_CASE("Map glass blends over distant actors, respects foreground depth and precedes overlays")
{
    Offscreen output{64, 64};
    REQUIRE(output.create(D3D_DRIVER_TYPE_WARP));
    auto pack = map_test::map_fixture("glass");
    auto& glass = pack.scene.materials.front();
    glass.base_color = {1, 0, 0, .5f};
    glass.emissive = {1, 0, 0};
    glass.alpha_mode = av::assets::AlphaMode::blend;
    const auto path = fs::path(AV_TEST_SCRATCH) / "glass.pack";
    fs::create_directories(path.parent_path());
    av::assets::write_pack(path, pack);
    av::StaticMap map(output.device.Get(), path);
    auto* context = output.context.Get();
    av::MapVideo video;
    float actor_depth = .998f;
    const auto actor = [&](auto* target, auto* depth, unsigned, unsigned) {
        // A solid blue surface covering the viewport. Invalidate all cached map bindings.
        constexpr float blue[]{0, 0, 1, 1};
        context->ClearRenderTargetView(target, blue);
        context->ClearDepthStencilView(depth, D3D11_CLEAR_DEPTH, actor_depth, 0);
        context->ClearState();
    };
    const auto center = [&](const av::MapScenePass& overlay = {}) {
        const auto stats = map.draw(context, output.target.Get(), output.width, output.height,
                                    {}, {}, video, true, -1, actor, nullptr, overlay);
        CHECK(stats.drawn == 1);
        const auto bytes = output.pixels();
        const auto i = (output.height / 2 * output.width + output.width / 2) * 4;
        return std::array{bytes[i], bytes[i + 1], bytes[i + 2]};
    };
    for (unsigned samples : {1u, 4u}) {
        CAPTURE(samples);
        video.samples = samples;
        video.valorant_lighting = samples > 1;
        video.ssao = samples == 1;
        actor_depth = .998f;
        const auto behind = center();
        CHECK(behind[0] > 100);
        CHECK(behind[2] > 100);
        CHECK(behind[2] < 200);
        actor_depth = .5f;
        const auto front = center();
        CHECK(front[0] == 0);
        CHECK(front[2] == 255);
        actor_depth = .998f;
        const auto overlay = center([&](auto* target, auto*, unsigned, unsigned) {
            constexpr float green[]{0, 1, 0, 1};
            context->ClearRenderTargetView(target, green);
            context->ClearState();
        });
        CHECK(overlay[0] == 0);
        CHECK(overlay[1] == 255);
    }
}

TEST_CASE("Map PVS validation isolates baked visibility from time and tiny culling")
{
    Offscreen output{64, 64};
    REQUIRE(output.create(D3D_DRIVER_TYPE_WARP));
    const auto root = fs::path(AV_TEST_SCRATCH);
    fs::create_directories(root);
    const auto make_map = [&](const char* id, const av::assets::Pack& pack) {
        const auto path = root / (std::string(id) + ".pack");
        av::assets::write_pack(path, pack);
        return av::StaticMap(output.device.Get(), path);
    };
    auto video = av::pvs_validation_video({});
    REQUIRE(video.map_vfx);
    REQUIRE(video.vfx_seconds >= 0);
    const auto draw = [&](av::StaticMap& map, bool pvs, int force = -1) {
        return map.draw(output.context.Get(), output.target.Get(), output.width, output.height,
                        {}, {}, video, pvs, force);
    };

    auto particle = map_test::map_fixture("moving");
    map_test::fixture_blob(particle, "moving", "visual.json", R"({"vfx":[
        {"kind":"particle","mesh":"panel","position":[-1,0,-2.5],"color":[0,1,0,1],
         "size":[0.05,0.05,0.05],"velocity":[2,0,0],"rate":1,"lifetime":1,
         "layers":[{"texture":"mask.png"}]}]})");
    auto moving = make_map("moving", particle);
    (void)draw(moving, true);
    const auto frozen = output.pixels();
    (void)draw(moving, false);
    CHECK(output.pixels() == frozen);
    video.vfx_seconds = .5f;
    video = av::pvs_validation_video(video);
    CHECK(video.vfx_seconds == .5f);
    (void)draw(moving, false);
    CHECK(output.pixels() != frozen);

    auto tiny_pack = map_test::map_fixture("tiny");
    for (auto& vertex : tiny_pack.scene.meshes.front().primitives.front().vertices) {
        vertex.position[0] *= .02f;
        vertex.position[1] *= .02f;
    }
    auto tiny = make_map("tiny", tiny_pack);
    video.tiny_culling = true;
    CHECK(draw(tiny, true).tiny_hidden == 1);
    const auto culled = output.pixels();
    video = av::pvs_validation_video(video);
    CHECK(draw(tiny, true).drawn == 1);
    const auto visible = output.pixels();
    CHECK(visible != culled);
    (void)draw(tiny, false);
    CHECK(output.pixels() == visible);

    // Both bakes deliberately hide a visible panel. Forcing it must bypass BOTH masks.
    auto bad = map_test::map_fixture("wrong", R"({"cell":1,"layer":1,
        "batches":["panel||1|2"],"cells":{"0,0,0":"AA=="}})");
    std::ofstream(root / "wrong.pvsobj.json") << R"({"cell":1,"layer":1,
        "objects":["panel"],"cells":{"0,0,0":"AA=="}})";
    auto wrong = make_map("wrong", bad);
    CHECK(draw(wrong, true).pvs_hidden == 1);
    const auto missing = output.pixels();
    CHECK(draw(wrong, false).drawn == 1);
    const auto baseline = output.pixels();
    CHECK(missing != baseline);
    video.batch_pvs = false;
    CHECK(draw(wrong, true).object_hidden == 1);
    const auto candidates = wrong.pvs_hidden_batches(output.context.Get(), {}, video);
    REQUIRE(candidates.size() == 1);
    video.batch_pvs = true;
    CHECK(draw(wrong, true, static_cast<int>(candidates.front())).drawn == 1);
    CHECK(output.pixels() == baseline);
    video.object_pvs = false;
    CHECK(draw(wrong, true).pvs_hidden == 1);
}

TEST_CASE("Map PVS cannot infer a corrupt eye cell from a hidden neighbour")
{
    const av::map_detail::Pvs pvs({{"cell", 1}, {"layer", 1}, {"batches", {"panel"}},
                                    {"cells", {{"0,0,0", "?"}, {"1,0,0", "AA=="}}}});
    CHECK(pvs.mask({0, 0, 0}).empty());
    CHECK_FALSE(pvs.mask({1, 0, 0}).empty());
    CHECK(pvs.mask({0, 0, 0}).empty());
}

TEST_CASE("Map PVS probes require eight valid horizontal neighbours")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "floor.pack";
    fs::create_directories(path.parent_path());
    nlohmann::json bake{{"cell", 1}, {"layer", 2}, {"batches", {"floor"}}};
    auto& cells = bake["cells"];
    for (int x = -1; x <= 1; ++x) {
        for (int z = -1; z <= 1; ++z) {
            cells[std::to_string(x) + ",0," + std::to_string(z)] = "AQ==";
        }
    }
    const auto sample = [&] {
        auto floor = map_test::map_fixture("floor", bake.dump());
        for (auto& vertex : floor.scene.meshes.front().primitives.front().vertices) {
            vertex.position = {vertex.position[0], 0, vertex.position[1]};
        }
        av::assets::write_pack(path, floor);
        return av::sample_pvs_eyes(path, 2);
    };
    CHECK(sample().size() == 2);
    cells["0,0,-1"] = "?";
    CHECK(sample().empty());
}
