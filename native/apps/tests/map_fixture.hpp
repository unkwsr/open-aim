#pragma once

#include "av/assets/pack.hpp"

#include <array>
#include <span>
#include <string>
#include <string_view>

namespace map_test {
namespace assets = av::assets;

inline void fixture_blob(assets::Pack& pack, std::string_view id, std::string_view name,
                         std::string_view data)
{
    const auto bytes = std::as_bytes(std::span(data));
    pack.blobs.push_back({"aim-maps/" + std::string(id) + "." + std::string(name),
                          {bytes.begin(), bytes.end()}});
}

inline assets::Pack map_fixture(std::string_view id,
    std::string_view pvs = R"({"cell":1,"layer":1,"batches":[],"cells":{}})")
{
    assets::Pack pack;
    auto& material = pack.scene.materials.emplace_back();
    material.base_color = {0.1f, 0.1f, 0.1f, 1};
    auto& mesh = pack.scene.meshes.emplace_back();
    mesh.name = "panel";
    auto& primitive = mesh.primitives.emplace_back();
    primitive.material = 0;
    for (const auto vertex : std::array{
            std::array{-5.0f, -5.0f, -4.0f}, std::array{5.0f, -5.0f, -4.0f},
            std::array{5.0f, 5.0f, -4.0f}, std::array{-5.0f, 5.0f, -4.0f}}) {
        auto& v = primitive.vertices.emplace_back();
        v.position = vertex;
        v.normal = {0, 0, 1};
    }
    primitive.indices = {0, 1, 2, 0, 2, 3};
    auto& node = pack.scene.nodes.emplace_back();
    node.name = "panel";
    node.mesh = 0;
    node.local = node.world = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    pack.scene.roots = {0};
    auto& image = pack.images.emplace_back();
    image.name = "aim-maps/mask.png";
    image.texture.mips.push_back({1, 1, {255, 255, 255, 255}});
    fixture_blob(pack, id, "lightmaps.json", R"({"inst":{},"atlases":{}})");
    fixture_blob(pack, id, "pvs.json", pvs);
    fixture_blob(pack, id, "lights.json", R"({"lights":[],"fogs":[]})");
    return pack;
}
}
