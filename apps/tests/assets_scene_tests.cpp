#include "av/assets/scene.hpp"
#include "av/assets/map_visual.hpp"
#include "../import/sources.hpp"

#include <doctest/doctest.h>
#include <meshoptimizer.h>
#include <nlohmann/json.hpp>

#include <fstream>

namespace {

namespace assets = av::assets;
using nlohmann::json;

std::filesystem::path make_glb()
{
    const std::uint16_t positions[3][4]{{0, 0, 0, 0}, {4, 0, 0, 0}, {0, 4, 0, 0}};
    std::vector<unsigned char> bin(meshopt_encodeVertexBufferBound(3, 8));
    bin.resize(meshopt_encodeVertexBuffer(bin.data(), bin.size(), positions, 3, 8));
    const auto size = bin.size();
    bin.resize((size + 3) & ~std::size_t{3});
    const auto doc = R"({
        "asset":{"version":"2.0"},
        "extensionsUsed":["EXT_meshopt_compression","KHR_mesh_quantization"],
        "extensionsRequired":["EXT_meshopt_compression","KHR_mesh_quantization"],
        "buffers":[{"byteLength":0},{"byteLength":24,
            "extensions":{"EXT_meshopt_compression":{"fallback":true}}}],
        "bufferViews":[{"buffer":1,"byteLength":24,"byteStride":8,
            "extensions":{"EXT_meshopt_compression":{
                "buffer":0,"byteLength":0,"byteStride":8,"count":3,"mode":"ATTRIBUTES"
            }}}],
        "accessors":[{"bufferView":0,"componentType":5123,"count":3,"type":"VEC3",
            "min":[0,0,0],"max":[4,4,0]}],
        "materials":[{"name":"mat","extras":{"custom":true}}],
        "meshes":[{"name":"mesh","primitives":[{"attributes":{"POSITION":0},"material":0}]}],
        "nodes":[{"name":"parent","translation":[10,0,0],"children":[1,2]},
            {"name":"instance1","mesh":0,"scale":[0.25,0.25,0.25]},
            {"name":"instance2","mesh":0,"translation":[0,2,0],"extras":{"batch":"a"}}],
        "scenes":[{"nodes":[0]}],"scene":0
    })";
    auto gltf = json::parse(doc);
    gltf["buffers"][0]["byteLength"] = bin.size();
    gltf["bufferViews"][0]["extensions"]["EXT_meshopt_compression"]["byteLength"] = size;
    auto source = gltf.dump();
    source.resize((source.size() + 3) & ~std::size_t{3}, ' ');
    const std::uint32_t header[]{
        0x46546c67, 2, static_cast<std::uint32_t>(28 + source.size() + bin.size()),
        static_cast<std::uint32_t>(source.size()), 0x4e4f534a
    };
    const std::uint32_t bin_header[]{static_cast<std::uint32_t>(bin.size()), 0x004e4942};
    const auto path = std::filesystem::path(AV_TEST_SCRATCH) / "assets" / "quantized.glb";
    std::filesystem::create_directories(path.parent_path());
    std::ofstream stream(path, std::ios::binary);
    stream.write(reinterpret_cast<const char*>(header), sizeof(header));
    stream.write(source.data(), source.size());
    stream.write(reinterpret_cast<const char*>(bin_header), sizeof(bin_header));
    stream.write(reinterpret_cast<const char*>(bin.data()), bin.size());
    return path;
}

}

TEST_CASE("GLB keeps source indices, quantized meshopt geometry and instance transforms")
{
    const auto path = make_glb();
    const auto scene = assets::load_glb(path);
    REQUIRE(scene.counts() == assets::SceneCounts{1, 3, 1, 1});
    CHECK(scene.counts() == assets::read_glb_counts(path));
    CHECK(scene.roots == std::vector<std::uint32_t>{0});
    CHECK(scene.meshes[0].name == "mesh");
    const auto& primitive = scene.meshes[0].primitives[0];
    CHECK(primitive.indices == std::vector<std::uint32_t>{0, 1, 2});
    CHECK(primitive.vertices[1].position[0] == 4.0f);
    CHECK(primitive.material == 0);
    CHECK(scene.nodes[1].mesh == 0);
    CHECK(scene.nodes[1].parent == 0);
    CHECK(scene.nodes[1].world[0] == 0.25f);
    CHECK(scene.nodes[1].world[12] == 10.0f);
    CHECK(scene.nodes[2].mesh == 0);
    CHECK(scene.nodes[2].world[13] == 2.0f);
    CHECK(scene.nodes[2].extras == R"({"batch":"a"})");
    CHECK(scene.materials[0].extras == R"({"custom":true})");
}

TEST_CASE("Map visual sidecar material panner survives a pack round trip")
{
    namespace fs = std::filesystem;
    const auto glb = make_glb();
    const auto source = glb.parent_path() / "material.visual.json";
    const auto path = glb.parent_path() / "material.pack";
    av::import::Inputs inputs;
    inputs.glb = assets::SourceFile{"quantized.glb", glb};
    inputs.map_visual = assets::SourceFile{"material.visual.json", source};
    std::ofstream(source) << R"({"materials":[{"name":"mat","emissiveGain":2.5,
        "roughness":0.35,"panner":[{"map":"emissive","u":0.25,"v":-0.5}]}]})";
    const auto key = inputs.key();
    assets::write_pack(path, inputs.build(key));
    const auto pack = assets::read_pack(path);
    REQUIRE(pack.scene.counts() == assets::read_glb_counts(glb));
    const auto& original = pack.scene.materials.at(0);
    CHECK(original.roughness == 1);
    const auto extras = json::parse(original.extras);
    CHECK(extras.at("custom") == true);
    const auto variant = assets::visual_material(original, extras.at("aimvalVisual"));
    CHECK(variant.roughness == doctest::Approx(0.35f));
    const auto settings = json::parse(variant.extras);
    CHECK(settings.at("emissiveGain") == 2.5f);
    CHECK(settings.at("panner").at(0) ==
          json{{"map", "emissive"}, {"u", 0.25f}, {"v", -0.5f}});
    std::ofstream(source) << R"({"materials":[{"name":"mat","panner":[{"map":"missing"}]}]})";
    CHECK(inputs.key() != key);
    CHECK_THROWS_WITH((void)inputs.build(inputs.key()), doctest::Contains("panner channel"));
    std::ofstream(source) << R"({"materials":[{"name":"missing"}]})";
    CHECK_THROWS_WITH((void)inputs.build(inputs.key()), doctest::Contains("Unknown map visual"));
}
