#include "av/assets/pack.hpp"
#include "../import/skin_plan.hpp"
#include "../import/sources.hpp"
#include "collection_catalog.hpp"

#include <doctest/doctest.h>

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
