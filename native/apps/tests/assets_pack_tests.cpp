#include "av/assets/pack.hpp"
#include "../import/skin_plan.hpp"
#include "../import/sources.hpp"
#include "collection_catalog.hpp"

#include <doctest/doctest.h>
#include <zstd.h>

#include <cstdlib>
#include <fstream>

TEST_CASE("asset pack round-trips data and detects stale, corrupt and truncated content")
{
    namespace assets = av::assets;
    namespace fs = std::filesystem;
    const auto root = fs::path(AV_TEST_SCRATCH) / "assets";
    fs::create_directories(root);
    const auto source = root / "source.json";
    const auto path = root / "asset.pack";
    std::ofstream(source, std::ios::binary) << "first";
    const std::array inputs{assets::SourceFile{"test/source.json", source}};

    assets::Pack pack;
    pack.source_key = assets::hash_sources(inputs);
    auto& mesh = pack.scene.meshes.emplace_back();
    mesh.name = "mesh";
    auto& primitive = mesh.primitives.emplace_back();
    primitive.vertices.emplace_back().position = {1, 2, 3};
    primitive.indices = {0};
    pack.scene.nodes.emplace_back().mesh = 0;
    pack.scene.roots = {0};
    pack.scene.materials.emplace_back().normal_texture.texture = 1;
    pack.blobs.push_back({"test/source.json", assets::read_asset_bytes(source)});
    pack.images.push_back({"test/atlas.png",
                           {assets::TextureFormat::rgba8, false, {{1, 1, {8, 9, 1, 0}}}}});
    assets::write_pack(path, pack);
    CHECK(assets::pack_is_current(path, pack.source_key));

    const auto result = assets::read_pack(path);
    REQUIRE(result.scene.counts() == pack.scene.counts());
    CHECK(result.scene.meshes[0].name == "mesh");
    CHECK(result.scene.meshes[0].primitives[0].vertices[0].position ==
          std::array<float, 3>{1, 2, 3});
    CHECK(result.scene.nodes[0].mesh == 0);
    CHECK(result.scene.roots == std::vector<std::uint32_t>{0});
    CHECK(result.scene.materials[0].normal_texture.texture == 1);
    REQUIRE(result.blobs.size() == 1);
    CHECK(result.blobs[0].name == "test/source.json");
    CHECK(result.blobs[0].bytes == pack.blobs[0].bytes);
    REQUIRE(result.images.size() == 1);
    CHECK(result.images[0].texture.mips[0].bytes == std::vector<std::uint8_t>{8, 9, 1, 0});

    // small-packs-v1: the same pack, compressed (scripts/compress-packs.mjs), opens the same way.
    {
        const auto raw = assets::read_asset_bytes(path);
        std::vector<char> frame(ZSTD_compressBound(raw.size()));
        frame.resize(ZSTD_compress(frame.data(), frame.size(), raw.data(), raw.size(), 3));
        const auto small = root / "small.pack";
        const auto write = [&](std::size_t bytes) {
            const std::uint32_t head[]{static_cast<std::uint32_t>(raw.size()), 2};
            std::ofstream out(small, std::ios::binary);
            out.write("AIMVALZ1", 8).write(reinterpret_cast<const char*>(head), 8).write("[]", 2);
            out.write(frame.data(), static_cast<std::streamsize>(bytes));
        };
        write(frame.size());
        const auto opened = assets::read_pack(small);
        CHECK(opened.source_key == pack.source_key);
        CHECK(opened.scene.counts() == pack.scene.counts());
        CHECK(opened.blobs[0].bytes == pack.blobs[0].bytes);
        CHECK(opened.images[0].texture.mips[0].bytes == result.images[0].texture.mips[0].bytes);
        write(frame.size() - 1);
        CHECK_THROWS_WITH((void)assets::read_pack(small), doctest::Contains("invalid Zstandard frame"));
    }

    std::ofstream(source, std::ios::binary) << "other";
    CHECK_FALSE(assets::pack_is_current(path, assets::hash_sources(inputs)));

    {
        std::fstream stream(path, std::ios::binary | std::ios::in | std::ios::out);
        stream.seekp(-1, std::ios::end);
        stream.put('x');
    }
    CHECK_THROWS_WITH((void)assets::read_pack(path), doctest::Contains("pack checksum mismatch"));
    CHECK_FALSE(assets::pack_is_current(path, pack.source_key));

    assets::write_pack(path, pack);
    CHECK(assets::pack_is_current(path, pack.source_key));
    fs::resize_file(path, fs::file_size(path) - 1);
    CHECK_THROWS_WITH((void)assets::read_pack(path), doctest::Contains("pack payload length mismatch"));
}

TEST_CASE("a shrunk pack gives back every byte, alone and with a base")
{
    namespace assets = av::assets;
    namespace fs = std::filesystem;
    const auto root = fs::path(AV_TEST_SCRATCH) / "shrink";
    fs::remove_all(root);
    fs::create_directories(root / "small");
    std::uint32_t seed = 1;
    const auto random = [&](unsigned below) { return ((seed = seed * 1664525u + 1013904223u) >> 16) % below; };
    constexpr unsigned size = 64;
    // 0: color blocks as BC1 unpacks them, 1: a normal map as BC5 unpacks it, 2: noise, 3: four free colors per block
    const auto picture = [&](int kind) {
        std::vector<std::uint8_t> out(size * size * 4);
        for (unsigned block = 0; block < size * size / 16; ++block) {
            int ends[2][3], free[4][3];
            for (auto& end : ends) for (int c = 0; c < 3; ++c) {
                const int v = static_cast<int>(random(c == 1 ? 64 : 32));
                end[c] = kind ? static_cast<int>(random(256)) : c == 1 ? v << 2 | v >> 4 : v << 3 | v >> 2;
            }
            for (auto& color : free) for (int& c : color) c = static_cast<int>(random(256));
            const unsigned levels = block % 5 ? 4 : 2; // some blocks use only the colors in between
            for (unsigned i = 0; i < 16; ++i) {
                auto* p = &out[((block / (size / 4) * 4 + i / 4) * size + block % (size / 4) * 4 + i % 4) * 4];
                p[3] = 255;
                const int at = static_cast<int>(random(levels)) + (levels == 2 ? 1 : 0);
                for (int c = 0; c < 3; ++c) {
                    const int step = kind == 1 ? static_cast<int>(random(8)) : at;
                    const int whole = kind == 1 ? 7 : 3;
                    p[c] = static_cast<std::uint8_t>(kind == 2 ? random(256) : kind == 3 ? free[at][c]
                        : ((whole - step) * ends[0][c] + step * ends[1][c] + (kind == 1 ? 3 : 0)) / whole);
                }
            }
        }
        return assets::Texture{assets::TextureFormat::rgba8, true, {{size, size, std::move(out)}}};
    };
    assets::Pack first;
    first.source_key = 7;
    first.scene.meshes.emplace_back().primitives.emplace_back().vertices.resize(3);
    first.scene.nodes.emplace_back().name = "node";
    first.scene.materials.emplace_back().name = "material";
    first.blobs.push_back({"aim-viewmodel/a.json", std::vector<std::byte>(500, std::byte{'a'})});
    for (int kind = 0; kind < 4; ++kind) first.images.push_back({"picture-" + std::to_string(kind), picture(kind)});
    auto second = first;
    second.source_key = 8;
    second.images[0].texture = picture(0);
    assets::write_pack(root / "a.pack", first);
    assets::write_pack(root / "b.pack", second);

    const auto a = root / "small/a.pack", b = root / "small/b.pack";
    const auto a_size = assets::shrink_pack(root / "a.pack", a);
    CHECK(a_size < 40'000); // four pictures of 16 KB, one of them noise
    CHECK(assets::shrink_pack(root / "b.pack", b, a) < a_size / 3);
    const auto same = [](const assets::Pack& x, const assets::Pack& y) {
        REQUIRE(x.images.size() == y.images.size());
        CHECK(x.source_key == y.source_key);
        CHECK(x.scene.counts() == y.scene.counts());
        CHECK(x.blobs[0].bytes == y.blobs[0].bytes);
        for (std::size_t i = 0; i < x.images.size(); ++i)
            CHECK(x.images[i].texture.mips[0].bytes == y.images[i].texture.mips[0].bytes);
    };
    same(assets::read_pack(a), first);
    same(assets::read_skin_pack(b), second);
    {   // one cache for a whole skin: the same files
        assets::ShrinkCache cache;
        fs::create_directories(root / "cached");
        const auto a2 = root / "cached/a.pack", b2 = root / "cached/b.pack";
        CHECK(assets::shrink_pack(root / "a.pack", a2, {}, 19, &cache) == a_size);
        (void)assets::shrink_pack(root / "b.pack", b2, a2, 19, &cache);
        CHECK(assets::read_asset_bytes(a2) == assets::read_asset_bytes(a));
        CHECK(assets::read_asset_bytes(b2) == assets::read_asset_bytes(b));
    }
    CHECK(assets::shrink_pack(b, root / "small/c.pack") > 0); // a shrunk pack can be shrunk again, here without a base
    same(assets::read_pack(root / "small/c.pack"), second);

    CHECK_THROWS_WITH((void)assets::shrink_pack(root / "a.pack", root / "small/d.pack", b), doctest::Contains("base"));
    CHECK_THROWS((void)assets::shrink_pack(root / "a.pack", root / "small/d.pack", root / "a.pack"));
    CHECK_FALSE(fs::exists(root / "small/d.pack"));
    fs::copy_file(root / "small/c.pack", a, fs::copy_options::overwrite_existing);
    CHECK_THROWS_WITH((void)assets::read_pack(b), doctest::Contains("base pack changed"));
    fs::remove(a);
    CHECK_THROWS_WITH((void)assets::read_pack(b), doctest::Contains("base pack missing"));
}

namespace {

struct ScopedEnv {
    const char* name;
    std::string previous;
    bool had_value = false;

    ScopedEnv(const char* key, const std::string& value) : name(key)
    {
        if (const char* current = std::getenv(key)) {
            had_value = true;
            previous = current;
        }
        _putenv_s(key, value.c_str());
    }

    ~ScopedEnv()
    {
        _putenv_s(name, had_value ? previous.c_str() : "");
    }
};

} // namespace

TEST_CASE("registry skin import plan tracks sources and Collection unlocks once pack is built")
{
    namespace fs = std::filesystem;
    const auto root = fs::path(AV_TEST_SCRATCH) / "skin-import-plan";
    std::error_code ignored;
    fs::remove_all(root, ignored);

    const auto data_dir = root / "data";
    const auto packs_dir = root / "content";
    const auto assets_dir = root / "assets-local";
    fs::create_directories(data_dir / "skins");
    fs::create_directories(packs_dir / "viewmodels");
    fs::create_directories(assets_dir / "aim-viewmodel");

    std::ofstream(data_dir / "skins" / "registry.json") << R"({
        "skins": [{
            "family": "test-skin",
            "weapon": "vandal",
            "name": "Test Skin Vandal",
            "variants": [
                {"id": "test-skin-standard", "label": "Standard", "swatch": "#ffffff"},
                {"id": "test-skin-blue", "label": "Blue", "swatch": "#2f7bff"}
            ]
        }]
    })";

    const ScopedEnv guard_assets("AIMVAL_ASSETS", assets_dir.string());
    const ScopedEnv guard_pack_root("AIMVAL_PACK_ROOT", packs_dir.string());

    const auto empty_plan = av::import::plan_registry_skins(root, packs_dir);
    REQUIRE(empty_plan.families.size() == 1);
    CHECK(empty_plan.families[0].family == "test-skin");
    CHECK(empty_plan.ready_variants == 0);
    CHECK(empty_plan.buildable_variants == 0);
    CHECK(empty_plan.missing_source_variants == 2);

    {
        const auto catalog = aimval::CollectionCatalog::load(data_dir);
        const auto* vandal = catalog.find_weapon("vandal");
        REQUIRE(vandal);
        CHECK_FALSE(std::ranges::any_of(
            vandal->skins, [](const aimval::SkinItem& s) { return s.id == "test-skin-standard"; }));
        CHECK_FALSE(std::ranges::any_of(
            vandal->skins, [](const aimval::SkinItem& s) { return s.id == "test-skin-blue"; }));
    }

    std::ofstream(assets_dir / "aim-viewmodel" / "test-skin-standard.json") << R"({"id":"test-skin-standard"})";
    std::ofstream(assets_dir / "aim-viewmodel" / "test-skin-standard.bin", std::ios::binary) << "stub";

    const auto staged_plan = av::import::plan_registry_skins(root, packs_dir);
    CHECK(staged_plan.ready_variants == 0);
    CHECK(staged_plan.buildable_variants == 1);
    CHECK(staged_plan.missing_source_variants == 1);

    const av::import::Sources sources(root);
    const auto inputs = sources.viewmodel("test-skin-standard");
    const auto pack_path = packs_dir / "viewmodels" / "test-skin-standard.pack";
    av::assets::write_pack(pack_path, inputs.build(inputs.key()));

    const auto built_plan = av::import::plan_registry_skins(root, packs_dir);
    CHECK(built_plan.ready_variants == 1);
    CHECK(built_plan.buildable_variants == 0);
    CHECK(built_plan.missing_source_variants == 1);

    {
        const auto catalog = aimval::CollectionCatalog::load(data_dir);
        const auto* vandal = catalog.find_weapon("vandal");
        REQUIRE(vandal);
        CHECK(std::ranges::any_of(
            vandal->skins, [](const aimval::SkinItem& s) { return s.id == "test-skin-standard"; }));
        CHECK_FALSE(std::ranges::any_of(
            vandal->skins, [](const aimval::SkinItem& s) { return s.id == "test-skin-blue"; }));
    }

    fs::remove_all(root, ignored);
}

TEST_CASE("Collection detects stock equipment packs without changing the catalog IDs")
{
    namespace fs = std::filesystem;
    const auto root = fs::path(AV_TEST_SCRATCH) / "stock-collection-packs";
    const auto assets = root / "assets-local";
    const auto packs = root / "content";
    fs::create_directories(assets / "content/aim-viewmodel");
    fs::create_directories(packs / "viewmodels");
    fs::create_directories(root / "data");
    const ScopedEnv guard_assets("AIMVAL_ASSETS", assets.string());
    const ScopedEnv guard_pack_root("AIMVAL_PACK_ROOT", packs.string());
    std::ofstream(assets / "content/aim-viewmodel/default-vandal.pack") << "stock";
    std::ofstream(assets / "content/aim-viewmodel/phantom.pack") << "stock";
    std::ofstream(packs / "viewmodels/knife.pack") << "stock";
    const auto catalog = aimval::CollectionCatalog::load(root / "data");
    for (const auto* id : {"vandal", "phantom", "melee"}) {
        const auto* weapon = catalog.find_weapon(id);
        REQUIRE(weapon);
        const auto item = std::ranges::find(weapon->skins, weapon->fallback_skin, &aimval::SkinItem::id);
        REQUIRE(item != weapon->skins.end());
        CHECK(item->has_pack);
    }
}

namespace {

struct SkinPlanDir {
    std::filesystem::path root;
    std::filesystem::path data_dir;
    std::filesystem::path packs_dir;
    std::filesystem::path assets_dir;
    ScopedEnv guard_assets;

    explicit SkinPlanDir(const char* name)
        : root(std::filesystem::path(AV_TEST_SCRATCH) / name),
          data_dir(root / "data"),
          packs_dir(root / "content"),
          assets_dir(root / "assets-local"),
          guard_assets("AIMVAL_ASSETS", assets_dir.string())
    {
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
        std::filesystem::create_directories(data_dir / "skins");
        std::filesystem::create_directories(packs_dir / "viewmodels");
        std::filesystem::create_directories(assets_dir / "aim-viewmodel");
    }

    ~SkinPlanDir()
    {
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
    }

    void write_registry(const std::string& text) const
    {
        std::ofstream(data_dir / "skins" / "registry.json") << text;
    }
};

} // namespace

TEST_CASE("registry skin import plan ignores malformed registry JSON")
{
    const SkinPlanDir dir("skin-import-malformed");
    dir.write_registry(R"({"skins": [)");

    const auto plan = av::import::plan_registry_skins(dir.root, dir.packs_dir);
    CHECK(plan.families.empty());
    CHECK(plan.ready_variants == 0);
    CHECK(plan.buildable_variants == 0);
    CHECK(plan.missing_source_variants == 0);
}

TEST_CASE("registry skin import plan skips entries with non-string fields")
{
    const SkinPlanDir dir("skin-import-non-string");
    dir.write_registry(R"({
        "skins": [
            {
                "family": 7,
                "weapon": "vandal",
                "name": "Bad family",
                "variants": [{"id": "bad-family-standard"}]
            },
            {
                "family": "bad-name",
                "weapon": "vandal",
                "name": ["Bad name"],
                "variants": [{"id": "bad-name-standard"}]
            },
            {
                "family": "bad-id",
                "weapon": "vandal",
                "name": "Bad id",
                "variants": [{"id": 5}]
            },
            {
                "family": "good",
                "weapon": "vandal",
                "name": "Good",
                "variants": [{"id": "good-standard"}]
            }
        ]
    })");

    const auto plan = av::import::plan_registry_skins(dir.root, dir.packs_dir);
    REQUIRE(plan.families.size() == 1);
    CHECK(plan.families[0].family == "good");
    REQUIRE(plan.families[0].variants.size() == 1);
    CHECK(plan.families[0].variants[0].id == "good-standard");
    CHECK(plan.ready_variants == 0);
    CHECK(plan.buildable_variants == 0);
    CHECK(plan.missing_source_variants == 1);
}

TEST_CASE("registry skin import plan skips ids that escape the pack root")
{
    const SkinPlanDir dir("skin-import-escape");
    std::ofstream(dir.packs_dir / "x.pack") << "outside";
    dir.write_registry(R"({
        "skins": [{
            "family": "escape",
            "weapon": "vandal",
            "name": "Escape",
            "variants": [
                {"id": "../x"},
                {"id": "safe-standard"}
            ]
        }]
    })");

    const auto plan = av::import::plan_registry_skins(dir.root, dir.packs_dir);
    REQUIRE(plan.families.size() == 1);
    REQUIRE(plan.families[0].variants.size() == 1);
    CHECK(plan.families[0].variants[0].id == "safe-standard");
    CHECK(plan.ready_variants == 0);
    CHECK(plan.buildable_variants == 0);
    CHECK(plan.missing_source_variants == 1);
}

TEST_CASE("registry skin import plan reports existing packs without staged sources")
{
    const SkinPlanDir dir("skin-import-pack-only");
    std::ofstream(dir.packs_dir / "viewmodels" / "ready-standard.pack") << "pack";
    dir.write_registry(R"({
        "skins": [{
            "family": "pack-only",
            "weapon": "vandal",
            "name": "Pack Only",
            "variants": [
                {"id": "ready-standard"},
                {"id": "missing-standard"}
            ]
        }]
    })");

    const auto plan = av::import::plan_registry_skins(dir.root, dir.packs_dir);
    REQUIRE(plan.families.size() == 1);
    REQUIRE(plan.families[0].variants.size() == 2);
    CHECK(plan.ready_variants == 1);
    CHECK(plan.buildable_variants == 0);
    CHECK(plan.missing_source_variants == 1);
    CHECK(plan.families[0].variants[0].pack_exists);
    CHECK_FALSE(plan.families[0].variants[0].sources_available);
    CHECK_FALSE(plan.families[0].variants[1].pack_exists);
    CHECK_FALSE(plan.families[0].variants[1].sources_available);
}
