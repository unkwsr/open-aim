#include "agents/skin_geometry.hpp"

#include <doctest/doctest.h>
#include <limits>

namespace {

using namespace av::agents::cosmetic;
using json = nlohmann::json;

json entry(std::string id = "half-life-crowbar")
{
    return {{"id", std::move(id)}, {"weapon", "melee"}, {"grip", "Aggressive"},
        {"asset", "abc.mesh"}, {"source", {{"type", "viewmodels"}, {"stem", "prime-axe-crowbar"}}},
        {"sourceKey", std::uint64_t{42}}, {"joints", {{"118", "gun/Root"}}},
        {"parts", json::array({{{"first", 0}, {"count", 3}, {"socket", "right"},
            {"map", {{"albedo", "aim-viewmodel/crowbar.png"}}}}})}};
}

json catalog(std::initializer_list<json> entries)
{
    auto rows = json::array();
    for (const auto& e : entries) rows.push_back(e);
    return {{"version", 1}, {"entries", std::move(rows)}};
}

std::vector<std::byte> triangle()
{
    std::vector<std::byte> bytes(16 + 3 * 40 + 3 * 2);
    std::memcpy(bytes.data(), "AIM3PSK1", 8);
    const std::uint32_t count = 3;
    std::memcpy(bytes.data() + 8, &count, 4);
    std::memcpy(bytes.data() + 12, &count, 4);
    for (unsigned i = 0; i < count; ++i) {
        const std::array<float, 8> values{float(i), float(i == 2), 0, 0, 0, 1, 0, 0};
        auto* p = bytes.data() + 16 + i * 40;
        std::memcpy(p, values.data(), 32);
        p[32] = std::byte{118};
        p[36] = std::byte{255};
    }
    const std::array<std::uint16_t, 3> indices{0, 1, 2};
    std::memcpy(bytes.data() + 16 + 3 * 40, indices.data(), 6);
    return bytes;
}

} // namespace

TEST_CASE("A preview catalog cannot replace a qualified skin or select an arbitrary mesh directory")
{
    const auto trusted = entry("built-in");
    auto duplicate = trusted;
    duplicate["sourceKey"] = std::uint64_t{13};
    auto extra = entry("preview-only");
    extra["preview"] = false; // Entry data cannot switch the source directory.
    Catalog active = parse_catalog(catalog({trusted}));
    append_preview(active, catalog({duplicate, extra}));
    CHECK(active.size() == 2);
    CHECK(active.at("built-in").source_key == 42);
    CHECK_FALSE(active.at("built-in").preview);
    CHECK(active.at("preview-only").preview);
    CHECK_THROWS(append_preview(active, json::array()));
    CHECK(active.size() == 2);
}

TEST_CASE("Crouch sword clearance is opt-in and limited to Aggressive melee previews")
{
    auto sword = entry("sword");
    sword["crouchIdleWhenMoving"] = true;
    CHECK_FALSE(parse_catalog(catalog({sword})).contains("sword"));
    Catalog previews;
    append_preview(previews, catalog({sword, entry("ordinary")}));
    REQUIRE(previews.size() == 2);
    CHECK(previews.at("sword").crouch_idle_when_moving);
    CHECK_FALSE(previews.at("ordinary").crouch_idle_when_moving);
    auto gun = sword; gun["id"] = "gun"; gun["weapon"] = "vandal"; gun["grip"] = "";
    auto wrong = sword; wrong["id"] = "wrong"; wrong["grip"] = "Tactical";
    auto malformed = sword; malformed["id"] = "malformed"; malformed["crouchIdleWhenMoving"] = 1;
    append_preview(previews, catalog({gun, wrong, malformed}));
    CHECK(previews.size() == 2);
    auto disabled = sword; disabled["id"] = "disabled"; disabled["crouchIdleWhenMoving"] = false;
    CHECK_FALSE(parse_catalog(catalog({disabled})).at("disabled").crouch_idle_when_moving);
}

TEST_CASE("Optional cosmetic catalog entries keep identity, source and class independent")
{
    auto sheet = entry("sheet");
    sheet["parts"][0]["blend"] = true;
    sheet["parts"][0]["color"] = {.25, .75, .18, .45};
    const auto flags = parse_catalog(catalog({entry("solid"), sheet}));
    REQUIRE(flags.size() == 2);
    CHECK_FALSE(flags.at("solid").parts.front().blend);
    CHECK(flags.at("sheet").parts.front().blend);
    CHECK(flags.at("sheet").parts.front().color[3] == .45f);

    auto chroma = entry("crowbar-chroma");
    chroma["source"]["stem"] = "prime-axe-crowbar-blue";
    chroma["sourceKey"] = std::uint64_t{43};
    const auto parsed = parse_catalog(catalog({entry(), chroma}));
    REQUIRE(parsed.size() == 2);
    CHECK(parsed.at("half-life-crowbar").source_stem == "prime-axe-crowbar");
    CHECK(parsed.at("crowbar-chroma").source_stem == "prime-axe-crowbar-blue");
    CHECK(parsed.at("half-life-crowbar").source_key == 42);
    CHECK(parsed.at("crowbar-chroma").source_key == 43);
    CHECK(parsed.at("half-life-crowbar").asset == parsed.at("crowbar-chroma").asset);

    auto variant = entry("l2-neo-frontier-axe--lv1");
    variant["source"] = {{"type","customOverride"},{"stem","l2-neo-frontier-axe"}};
    CHECK(parse_catalog(catalog({variant})).contains("l2-neo-frontier-axe--lv1"));
    variant["source"]["stem"] = "other-axe";
    CHECK(parse_catalog(catalog({variant})).empty());
    variant["source"]["stem"] = "l2-neo-frontier-axe";
    variant["sourceKey"] = std::uint64_t{0};
    CHECK(parse_catalog(catalog({variant})).empty());

    const auto valid = entry("valid");
    auto broken = entry("broken");
    broken["source"]["stem"] = "../foreign";
    CHECK(parse_catalog(catalog({broken, valid})).size() == 1);
    broken = entry("broken"); broken["source"]["type"] = "external";
    CHECK(parse_catalog(catalog({broken, valid})).contains("valid"));
    CHECK_FALSE(parse_catalog(catalog({broken, valid})).contains("broken"));
    broken = entry("broken"); broken["weapon"] = "vandal"; // grip belongs only to melee
    CHECK_FALSE(parse_catalog(catalog({broken, valid})).contains("broken"));
    broken = entry("broken"); broken["sourceKey"] = "42";
    CHECK_FALSE(parse_catalog(catalog({broken, valid})).contains("broken"));
    broken = entry("broken"); broken["sourceKey"] = -1;
    CHECK_FALSE(parse_catalog(catalog({broken, valid})).contains("broken"));
    broken = entry("broken"); broken["parts"][0]["map"]["albedo"] = "../elsewhere.png";
    CHECK_FALSE(parse_catalog(catalog({broken, valid})).contains("broken"));
    broken = entry("broken"); broken.erase("parts");
    const auto resilient = parse_catalog(catalog({nullptr, broken, valid}));
    CHECK(resilient.size() == 1);
    CHECK(resilient.contains("valid"));

    auto duplicate = entry("half-life-crowbar");
    duplicate["sourceKey"] = std::uint64_t{44};
    const auto duplicates = parse_catalog(catalog({entry(), duplicate, entry(), valid}));
    CHECK_FALSE(duplicates.contains("half-life-crowbar"));
    CHECK(duplicates.contains("valid"));
    auto bad_version = catalog({valid}); bad_version["version"] = 2;
    CHECK_THROWS(parse_catalog(bad_version));
    CHECK_THROWS(parse_catalog(json::array()));
    auto malformed = catalog({valid}); malformed["entries"] = json::object();
    CHECK_THROWS(parse_catalog(malformed));
}

TEST_CASE("A fallback firearm rig cannot present a melee cosmetic through its identical root joint")
{
    const auto skins = parse_catalog(catalog({entry()}));
    const auto& skin = skins.at("half-life-crowbar");
    // The local S0 melee and Vandal rigs both have gun/Root at index 118.
    std::array<std::string, 119> names{};
    names[118] = "gun/Root";
    CHECK(matches_equipment(skin, "melee", "melee", 117, names));
    CHECK_FALSE(matches_equipment(skin, "melee", "vandal", 117, names));
    CHECK_FALSE(matches_equipment(skin, "vandal", "vandal", 117, names));
    CHECK_FALSE(matches_equipment(skin, "melee", "melee", 119, names));
    CHECK_FALSE(matches_equipment(skin, "melee", "melee", 117, std::span(names).first(118)));
    names[118] = "gun/Slide";
    CHECK_FALSE(matches_equipment(skin, "melee", "melee", 117, names));
}

TEST_CASE("Cosmetic geometry validates weighted joints, finite vertices and exact index coverage")
{
    const auto skins = parse_catalog(catalog({entry()}));
    const auto& skin = skins.at("half-life-crowbar");
    const auto bytes = triangle();
    const auto geom = unpack_geometry(bytes, skin);
    REQUIRE(geom.vertices.size() == 3);
    CHECK(geom.indices == std::vector<std::uint16_t>{0,1,2});
    CHECK(geom.vertices[0].joints[0] == 118);
    CHECK(geom.vertices[0].weights[0] == 1.f);

    auto invalid = bytes;
    invalid[16 + 32] = std::byte{117};
    CHECK_THROWS(unpack_geometry(invalid, skin));
    invalid = bytes;
    invalid[16 + 36] = std::byte{254};
    CHECK_THROWS(unpack_geometry(invalid, skin));
    invalid = bytes;
    invalid[16 + 33] = std::byte{117};
    CHECK_NOTHROW(unpack_geometry(invalid, skin)); // unused joint slot: no influence
    invalid = bytes;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    std::memcpy(invalid.data() + 16, &nan, 4);
    CHECK_THROWS(unpack_geometry(invalid, skin));
    invalid = bytes;
    invalid[16 + 3 * 40] = std::byte{3};
    CHECK_THROWS(unpack_geometry(invalid, skin));
    invalid = bytes; invalid.pop_back();
    CHECK_THROWS(unpack_geometry(invalid, skin));
    invalid = bytes; invalid[0] = std::byte{0};
    CHECK_THROWS(unpack_geometry(invalid, skin));

    auto parts = skin; parts.parts[0].first = 1;
    CHECK_THROWS(unpack_geometry(bytes, parts));
    parts = skin; parts.parts[0].count = 6;
    CHECK_THROWS(unpack_geometry(bytes, parts));
    parts = skin; parts.parts[0].count = 2;
    CHECK_THROWS(unpack_geometry(bytes, parts));
    parts = skin; parts.parts.push_back(parts.parts.front());
    CHECK_THROWS(unpack_geometry(bytes, parts));
}
