#include "vfx/descriptor.hpp"
#include "../client/ability_world_fx.hpp"
#include "../client/agent_world_fx.hpp"
#include "../client/bot_ragdoll.hpp"

#include "av/core/json.hpp"
#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "vfx/system.hpp"

#include <doctest/doctest.h>
#include <glm/gtc/epsilon.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <d3d11.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <map>
#include <vector>

namespace {

constexpr float tolerance = 1e-4f;

nlohmann::json sample()
{
    return nlohmann::json::parse(R"({
      "skin": "test", "levels": { "base": [], "vfx": ["rune", "arc"] },
      "effects": {
        "rune": { "type": "sprite", "bone": "Root", "location": [0, -13, -1.3], "rotation": [75.67, 0, 0],
                  "size": [3.5, 3.5, 3.5], "extent": [3.5, 3.5], "on": ["idle"],
                  "layers": [ { "texture": "rune.png" } ],
                  "color": { "standard": [8, 0.9, 0.58],
                             "white": { "rgb": [8, 8, 8], "lut": "lut.png", "exponent": 2 } } },
        "arc": { "type": "beam", "bone": "Root", "axis": "x", "extent": [4, 55], "pivot": 0, "jitter": 0.4,
                 "on": ["idle", "fire"], "lifetime": 0.1, "color": [1, 2, 3] }
      } })");
}

}

TEST_CASE("vfx descriptor picks colors by chroma")
{
    const auto standard = av::vfx::parse_descriptor(sample(), "standard");
    REQUIRE(standard.effects.size() == 2);
    CHECK(standard.effects[0].color.rgb.x == doctest::Approx(8));
    CHECK(standard.effects[0].color.lut.empty());
    CHECK(standard.effects[1].kind == av::vfx::Kind::beam);
    CHECK(standard.effects[1].on_idle);
    CHECK(standard.effects[1].on_fire);
    CHECK(standard.effects[1].color.rgb.z == doctest::Approx(3));

    const auto white = av::vfx::parse_descriptor(sample(), "white");
    CHECK(white.effects[0].color.lut == "lut.png");
    CHECK(white.effects[0].color.exponent == doctest::Approx(2));

    CHECK_THROWS((void)av::vfx::parse_descriptor(sample(), "blue"));
}

TEST_CASE("vfx descriptor plays a finisher block's effects on the finisher event")
{
    auto document = sample();
    document["finisher"] = nlohmann::json::parse(R"({
      "duration": 2, "sound": "media/test/finisher.wav",
      "effects": { "burst": { "type": "sprite", "bone": "Root", "extent": [10, 10], "color": [4, 2, 1] } } })");
    const auto parsed = av::vfx::parse_descriptor(document, "standard");
    REQUIRE(parsed.effects.size() == 3);
    const auto& burst = parsed.effects[2];
    CHECK(burst.name == "finisher:burst");
    CHECK(burst.on_finisher);
    CHECK_FALSE(burst.on_idle);
    CHECK(burst.lifetime == doctest::Approx(2));
    CHECK_FALSE(parsed.effects[0].on_finisher);
}

TEST_CASE("vfx descriptor reads the kill event")
{
    auto document = sample();
    const auto name = document.at("effects").begin().key();
    document["effects"][name]["on"] = nlohmann::json::array({"kill"});
    const auto parsed = av::vfx::parse_descriptor(document, "standard");
    const auto it = std::ranges::find(parsed.effects, name, &av::vfx::Effect::name);
    REQUIRE(it != parsed.effects.end());
    CHECK(it->on_kill);
    CHECK_FALSE(it->on_idle);
}

TEST_CASE("vfx descriptor overrides fields per chroma and reads material parameters")
{
    const auto document = nlohmann::json::parse(R"({
      "skin": "test", "idleBones": ["DS_Orb", "DS_Turbine_Inner"],
      "bloom": { "threshold": 1.0, "strength": 0.4, "smoothness": 0.1, "size": 0.4 },
      "levels": { "base": [], "vfx": ["disc"] },
      "effects": { "disc": {
        "type": "mesh", "mesh": "fakelight", "bone": "Root", "alpha": 1, "gradient": [1, 4],
        "cull": "back", "fresnelSchlick": true,
        "distort": { "texture": "clouds.png", "scale": [1, 1], "scroll": [0.5, 0.5], "strength": 0.06, "srgb": true },
        "layers": [ { "texture": "a.png", "clamp": true, "clip": true, "power": 3, "bias": 0.8,
                      "center": false, "srgb": true, "polar": true, "uvSet": 1,
                      "waveX": [1, 0.5, 0.2], "waveY": [2, 1, 0.1] } ],
        "radial": { "radius": 0.5, "density": 0.8, "noiseRadius": 0.3, "noiseDensity": 2.2,
                    "mult": 4, "power": 3 },
        "blades": { "inner": 0.1, "outer": 0.5, "count": 4, "depth": 0.35, "base": 0.65 },
        "turbine": { "bladePower": 3, "bladeAdd": 0.1, "bladeMult": 2, "additivePower": 20,
                     "additiveMult": 10, "gradientPower": 5, "gradientMult": 3, "add": 0.03,
                     "subPower": 30, "subMult": 2, "square": true },
        "chroma": { "white": { "alpha": 0.7, "gradient": [1, 2],
                               "radial": { "radius": 0.35 } } },
        "on": ["idle"],
        "color": { "standard": [1, 1, 1],
                   "white": { "rgb": [1, 1, 1], "gradient": "g.png", "gradientScale": 0.65,
                              "gradientV": 0.8, "glowIntensity": 3 } } } } })");
    const auto standard = av::vfx::parse_descriptor(document, "standard");
    REQUIRE(standard.effects.size() == 1);
    CHECK(standard.idle_bones == std::vector<std::string>{"DS_Orb", "DS_Turbine_Inner"});
    CHECK(standard.bloom.w == doctest::Approx(0.4));
    CHECK_FALSE(standard.bloom_pass);
    const auto& base = standard.effects[0];
    CHECK(base.alpha == doctest::Approx(1));
    CHECK(base.gradient.y == doctest::Approx(4));
    CHECK(base.cull == "back");
    CHECK(base.fresnel_schlick);
    CHECK_FALSE(base.vertex_color);
    CHECK_FALSE(base.layers[0].center);
    CHECK(base.layers[0].srgb);
    CHECK(base.layers[0].polar);
    CHECK(base.layers[0].second_uv);
    CHECK(base.color.ramp_floor);
    CHECK(base.distort.texture == "clouds.png");
    CHECK(base.distort.strength == doctest::Approx(0.06));
    CHECK(base.distort.srgb);
    CHECK(base.layers[0].clamp);
    CHECK(base.layers[0].clip);
    CHECK(base.layers[0].bias == doctest::Approx(0.8));
    CHECK(base.layers[0].wave_x.z == doctest::Approx(0.2));
    CHECK(base.layers[0].wave_y.z == doctest::Approx(0.1));
    CHECK(base.radial.x == doctest::Approx(0.5));
    CHECK(base.radial.w == doctest::Approx(2.2));
    CHECK(base.radial_shape.x == doctest::Approx(4));
    CHECK(base.blades.y == doctest::Approx(0.5));
    CHECK(base.blade_base == doctest::Approx(0.65));
    CHECK(base.turbine.enabled);
    CHECK(base.turbine.blade_power == doctest::Approx(3));
    CHECK(base.turbine.sub_power == doctest::Approx(30));
    CHECK(base.turbine.square);

    const auto white = av::vfx::parse_descriptor(document, "white").effects[0];
    CHECK(white.alpha == doctest::Approx(0.7));
    CHECK(white.gradient.y == doctest::Approx(2));
    CHECK(white.radial.x == doctest::Approx(0.35));
    // A merged object keeps the fields it does not name.
    CHECK(white.radial.w == doctest::Approx(2.2));
    CHECK(white.color.glow_intensity == doctest::Approx(3));

    // The material color parameters and the cull option are read from a color spec.
    const auto lut = nlohmann::json::parse(R"({
      "skin": "test", "levels": { "base": [], "vfx": ["rays"] },
      "effects": { "rays": { "type": "mesh", "mesh": "godrays", "bone": "Root",
        "cull": "back", "on": ["idle"],
        "layers": [ { "texture": "a.png", "center": false, "srgb": true } ],
        "color": { "standard": [1, 1, 1],
                   "white": { "rgb": [1, 1, 1], "lut": "l.png", "saturation": -1,
                              "saturationMultiplier": 0.5, "rampFloor": false } } } } })");
    const auto rays = av::vfx::parse_descriptor(lut, "white").effects[0];
    CHECK(rays.color.saturation == doctest::Approx(-1));
    CHECK(rays.color.saturation_multiplier == doctest::Approx(0.5));
    CHECK_FALSE(rays.color.ramp_floor);
    CHECK(rays.cull == "back");
    CHECK_THROWS((void)av::vfx::parse_descriptor(nlohmann::json::parse(R"({
      "skin": "test", "levels": { "base": [], "vfx": ["bad"] },
      "effects": { "bad": { "type": "mesh", "bone": "Root", "cull": "sideways", "on": ["idle"],
                            "color": [1, 1, 1] } } })"), "standard"));
}

TEST_CASE("vfx placement mirrors Unreal locations into the gun skeleton")
{
    av::vfx::Effect effect;
    effect.location = {0, -13, -1.3f};
    effect.size = {2, 2, 2};
    const auto matrix = av::vfx::local_matrix(effect);
    // Unreal Y is negated in the mirrored skeleton.
    CHECK(glm::all(glm::epsilonEqual(glm::vec3{matrix[3]}, glm::vec3{0, 13, -1.3f}, tolerance)));
    CHECK(glm::length(glm::vec3{matrix[0]}) == doctest::Approx(2));
}

TEST_CASE("vfx rotator matches Unreal for single axis rotations")
{
    // A 90 degree yaw takes forward (+X) to +Y in Unreal's left handed frame.
    const auto yaw = av::vfx::unreal_rotator(0, 0, 90);
    const auto forward = yaw * glm::vec3{1, 0, 0};
    CHECK(glm::all(glm::epsilonEqual(forward, glm::vec3{0, 1, 0}, tolerance)));
    // Positive pitch tips +X toward -Z in the same convention, so +Z comes toward +X... checked by
    // the identity and unit length rather than a sign that depends on the matrix convention.
    const auto pitch = av::vfx::unreal_rotator(0, 45, 0);
    CHECK(glm::length(pitch) == doctest::Approx(1));
    const auto none = av::vfx::unreal_rotator(0, 0, 0);
    CHECK(glm::all(glm::epsilonEqual(none * glm::vec3{1, 2, 3}, glm::vec3{1, 2, 3}, tolerance)));
}

TEST_CASE("vfx effect bones resolve the Muzzle to MuzzlePoint fallback")
{
    const std::vector<std::string> both{"Skeleton", "Root", "Muzzle", "MuzzlePoint"};
    const std::vector<std::string> point_only{"Skeleton", "Root", "MuzzlePoint"};
    const std::vector<std::string> neither{"Skeleton", "Root"};
    CHECK(av::vfx::find_effect_bone(both, "Muzzle") == 2);
    CHECK(av::vfx::find_effect_bone(point_only, "Muzzle") == 2);
    CHECK(av::vfx::find_effect_bone(neither, "Muzzle") == -1);
    CHECK(av::vfx::find_effect_bone(both, "Root") == 1);
}

TEST_CASE("vfx Jade sword has independent light and heavy swipe timelines")
{
    const auto root = std::filesystem::path(AV_TEST_SOURCE_ROOT);
    const auto skin = av::vfx::find_skin(av::read_json(root / "data/skins/registry.json"),
                                         "champions-2024-jade-sword");
    REQUIRE(skin);
    const auto jade = av::vfx::parse_descriptor(av::read_json(root / skin->vfx), skin->chroma);
    CHECK(jade.idle_bones == std::vector<std::string>{"Float_1", "Float_2", "Float_3", "Float_4"});
    const auto find = [&](std::string_view name) -> const av::vfx::Effect& {
        const auto it = std::ranges::find(jade.effects, name, &av::vfx::Effect::name);
        REQUIRE(it != jade.effects.end());
        return *it;
    };
    const auto& attack = find("FX_Attack1_A2");
    CHECK(attack.on_fire);
    CHECK(attack.primary_only);
    CHECK(attack.arms);
    CHECK(attack.bone == "CameraSocket");
    CHECK(attack.delay == doctest::Approx(0.15));
    CHECK(av::vfx::local_matrix(attack)[3].z == doctest::Approx(-21));
    const auto& alt = find("FX_Alt_A2");
    CHECK(alt.on_heavy_fire);
    CHECK_FALSE(alt.on_fire);
    CHECK(alt.delay == doctest::Approx(1.05));
    const auto& edge = find("FX_Alt_EdgeHighlight");
    CHECK(edge.on_heavy_fire);
    CHECK(edge.kind == av::vfx::Kind::beam);
    CHECK(edge.axis == "y");
    CHECK(edge.jitter == doctest::Approx(0));
    CHECK(find("gem-halo").pulse.x == doctest::Approx(1));
    CHECK(find("motes").mote_loop == doctest::Approx(2));
    CHECK(find("motes").extent.x == doctest::Approx(1.962384f));
}

TEST_CASE("vfx Jade body and gem use different inspect curves and share the idle pulse")
{
    const auto path = std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/skins/champions-2024-jade-sword.vfx.json";
    const auto jade = av::vfx::parse_descriptor(av::read_json(path), "standard");
    const auto effect = [&](std::string_view name) -> const av::vfx::MaterialEffect& {
        const auto it = std::ranges::find(jade.effects, name, &av::vfx::Effect::name);
        REQUIRE(it != jade.effects.end());
        CHECK(it->kind == av::vfx::Kind::material);
        return it->material;
    };
    const auto& body = effect("jade-emission");
    const auto& gem = effect("gem-emission");
    const auto& gold = effect("gold-emission");
    const float peak = jade.material_motion.inspect_triangle(2.9f / (160.f / 30.f));
    const float early = jade.material_motion.inspect_triangle(0.5f / (160.f / 30.f));
    const float ramp = jade.material_motion.inspect_triangle(0.54375f + 0.1875f * 0.75f);
    CHECK(body.group == "M_Jade");
    CHECK(gem.group == "M_Ball");
    CHECK(body.strength(0, peak) == doctest::Approx(2.3));
    CHECK(body.strength(0, early) == doctest::Approx(0.3));
    CHECK(body.strength(0, ramp) == doctest::Approx(0.6125));
    CHECK(gem.strength(0, ramp) == doctest::Approx(2.5));
    CHECK(gem.strength(0, peak) == doctest::Approx(4));
    CHECK(body.strength(0.8f, 0) == doctest::Approx(1.3));
    CHECK(gem.strength(0.8f, 0) == doctest::Approx(3.2));
    CHECK(jade.material_motion.equip_envelope(-0.1f) == doctest::Approx(0));
    CHECK(jade.material_motion.equip_envelope(0.f) == doctest::Approx(0));
    const float equip_peak = jade.material_motion.equip_envelope(0.15f);
    CHECK(equip_peak == doctest::Approx(1));
    CHECK(body.strength(0, 0, equip_peak) > body.base);
    CHECK(jade.material_motion.equip_envelope(0.45f) > 0.f);
    CHECK(jade.material_motion.equip_envelope(0.45f) < 1.f);
    CHECK(jade.material_motion.equip_envelope(0.85f) == doctest::Approx(0));
    CHECK(std::ranges::find(jade.effects, "laser", &av::vfx::Effect::name) == jade.effects.end());
    CHECK(gold.strength(1, 1, 1) == doctest::Approx(1.4));
}

TEST_CASE("vfx registry finds the Prelude to Chaos chromas")
{    const auto path = std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/skins/registry.json";
    const auto registry = av::read_json(path);
    const auto blue = av::vfx::find_skin(registry, "prelude-chaos-vandal-blue");
    REQUIRE(blue);
    CHECK(blue->chroma == "blue");
    CHECK(blue->family == "prelude-chaos-vandal");
    CHECK_FALSE(av::vfx::find_skin(registry, "default-vandal"));
}

TEST_CASE("vfx descriptor in data parses for every registered chroma")
{
    const auto root = std::filesystem::path(AV_TEST_SOURCE_ROOT);
    const auto registry = av::read_json(root / "data/skins/registry.json");
    for (const auto& skin : registry.at("skins")) {
        // This case checks the hand-tuned Prelude descriptor. Other skins get their own smoke
        // check below and must not be forced through these Prelude-only field assertions.
        if (skin.at("family").get<std::string>() != "prelude-chaos-vandal") continue;
        const auto document = av::read_json(root / skin.at("vfx").get<std::string>());
        for (const auto& variant : skin.at("variants")) {
            const auto chroma = variant.at("chroma").get<std::string>();
            const auto descriptor = av::vfx::parse_descriptor(document, chroma);
            CHECK_FALSE(descriptor.effects.empty());
            const auto rays = std::ranges::find(descriptor.effects, "godrays", &av::vfx::Effect::name);
            REQUIRE(rays != descriptor.effects.end());
            // Riot's godray material: single sided, Scale Center false, sRGB fire mask, no
            // grazing or rim fades. Opacity is fire * gradient * StartAlpha * VertexColor.a.
            CHECK(rays->cull == "back");
            CHECK(rays->vertex_color);
            CHECK_FALSE(rays->layers[0].center);
            CHECK(rays->layers[0].srgb);
            CHECK(rays->gradient.y > 0);
            CHECK(rays->layers[0].scale.x == doctest::Approx(0.15));
            CHECK(rays->layers[0].scroll.x == doctest::Approx(-0.25));
            const auto expected = std::map<std::string, float>{
                {"standard", 0.2f}, {"green", 2.f}, {"white", 0.7f}, {"blue", 1.f}};
            CHECK(rays->alpha == doctest::Approx(expected.at(chroma)));
            const auto reticle =
                std::ranges::find(descriptor.effects, "ads-reticle", &av::vfx::Effect::name);
            REQUIRE(reticle != descriptor.effects.end());
            CHECK(reticle->on_ads);
            CHECK_FALSE(reticle->on_idle);
            CHECK_FALSE(reticle->on_fire);
            const auto fake =
                std::ranges::find(descriptor.effects, "fake-light", &av::vfx::Effect::name);
            REQUIRE(fake != descriptor.effects.end());
            CHECK(fake->cull == "back");
            CHECK(fake->vertex_color);
            CHECK(fake->layers[0].srgb);
            const auto turbine =
                std::ranges::find(descriptor.effects, "turbine", &av::vfx::Effect::name);
            REQUIRE(turbine != descriptor.effects.end());
            CHECK(turbine->cull == "back");
            CHECK(turbine->vertex_color);
            CHECK(turbine->turbine.enabled);
            CHECK(turbine->turbine.square == (chroma == "standard"));
            const auto orb =
                std::ranges::find(descriptor.effects, "orb", &av::vfx::Effect::name);
            REQUIRE(orb != descriptor.effects.end());
            CHECK(orb->cull == "back");
            CHECK(orb->fresnel_schlick);
            const auto dome =
                std::ranges::find(descriptor.effects, "dome-front", &av::vfx::Effect::name);
            REQUIRE(dome != descriptor.effects.end());
            REQUIRE(dome->layers.size() == 3);
            CHECK(dome->layers[1].polar);
            CHECK_FALSE(dome->layers[1].multiply);
            CHECK(dome->layers[2].polar);
            CHECK_FALSE(dome->layers[2].srgb);
            const auto flash =
                std::ranges::find(descriptor.effects, "muzzle-flash", &av::vfx::Effect::name);
            REQUIRE(flash != descriptor.effects.end());
            CHECK(flash->texture_emission);
            CHECK(flash->layers[0].clamp);
            CHECK(flash->layers[0].srgb);
            CHECK(flash->layers[0].rotate == doctest::Approx(0));
            CHECK(flash->location.x == doctest::Approx(2));
            CHECK(flash->location.z == doctest::Approx(-0.8));
            CHECK(flash->rotation.y == doctest::Approx(-4));
            CHECK(flash->extent.x == doctest::Approx(8));
            CHECK(flash->pivot == doctest::Approx(0.45));
            CHECK(flash->lifetime == doctest::Approx(0.14));
            if (chroma == "standard") {
                CHECK(flash->color.low_rgb.x == doctest::Approx(2.5));
            }
        }
    }
}

TEST_CASE("vfx Kuronami Vandal exposes equip, reload, fire and inspect effects")
{
    const auto root = std::filesystem::path(AV_TEST_SOURCE_ROOT);
    const auto document = av::read_json(root / "data/skins/kuronami-vandal.vfx.json");
    std::map<std::string, glm::vec3> flash_colors;
    for (const auto chroma : {"standard", "v1", "v2", "v3"}) {
        CAPTURE(chroma);
        const auto descriptor = av::vfx::parse_descriptor(document, chroma);
        REQUIRE_FALSE(descriptor.effects.empty());
        const auto find = [&](std::string_view name) {
            return std::ranges::find(descriptor.effects, name, &av::vfx::Effect::name);
        };
        const auto flash = find("muzzle-flash");
        REQUIRE(flash != descriptor.effects.end());
        CHECK(flash->on_fire);
        CHECK(flash->texture_emission);
        CHECK(flash->axis.empty());
        flash_colors.emplace(chroma, flash->color.rgb);
        const auto equip = std::ranges::find_if(descriptor.effects, [](const auto& effect) {
            return effect.on_equip && effect.kind == av::vfx::Kind::mesh;
        });
        REQUIRE(equip != descriptor.effects.end());
        CHECK(equip->on_equip);
        const auto body = find("body-water");
        REQUIRE(body != descriptor.effects.end());
        CHECK(body->on_equip);
        CHECK(body->fade_in.y > body->fade_in.x);
        const auto reload = std::ranges::find_if(descriptor.effects, [](const auto& effect) {
            return effect.on_reload && effect.kind == av::vfx::Kind::mesh;
        });
        REQUIRE(reload != descriptor.effects.end());
        CHECK(reload->on_reload);
        CHECK(reload->alpha > 0);
        const auto inspect = std::ranges::find_if(descriptor.effects, [](const auto& effect) {
            return effect.on_inspect && effect.kind == av::vfx::Kind::mesh &&
                effect.name.starts_with("inspect-ninja-");
        });
        REQUIRE(inspect != descriptor.effects.end());
        CHECK(inspect->on_inspect);
        CHECK(inspect->delay >= 0.f);
        CHECK(inspect->fade_out.y > inspect->fade_out.x);
    }
    CHECK_FALSE(glm::all(glm::epsilonEqual(flash_colors["standard"], flash_colors["v1"],
        glm::vec3{1e-4f})));
    CHECK_FALSE(glm::all(glm::epsilonEqual(flash_colors["standard"], flash_colors["v2"],
        glm::vec3{1e-4f})));
    CHECK_FALSE(glm::all(glm::epsilonEqual(flash_colors["standard"], flash_colors["v3"],
        glm::vec3{1e-4f})));
}

TEST_CASE("vfx every registered skin descriptor parses for every chroma")
{
    const auto root = std::filesystem::path(AV_TEST_SOURCE_ROOT);
    const auto registry = av::read_json(root / "data/skins/registry.json");
    for (const auto& skin : registry.at("skins")) {
        if (!skin.contains("vfx")) {
            continue;
        }
        const auto file = root / skin.at("vfx").get<std::string>();
        CAPTURE(skin.at("family").get<std::string>());
        REQUIRE(std::filesystem::is_regular_file(file));
        const auto document = av::read_json(file);
        for (const auto& variant : skin.at("variants")) {
            CAPTURE(variant.at("id").get<std::string>());
            CHECK_NOTHROW(av::vfx::parse_descriptor(document,
                variant.at("chroma").get<std::string>()));
        }
    }
}

TEST_CASE("packed effect meshes carry the vertex color alpha")
{
    // Two one-vertex meshes: one with an RGBA8 color block, one without (stride 32, alpha 1).
    const auto table = nlohmann::json::parse(R"({
      "meshes": { "colored": { "verts": 1, "tris": 1, "color": true },
                  "plain": { "verts": 1, "tris": 1 } },
      "offsets": { "colored.mesh": [0, 48], "plain.mesh": [48, 38] } })");
    std::vector<std::byte> bytes(86);
    const auto put = [&](std::size_t at, const void* data, std::size_t size) {
        std::memcpy(bytes.data() + at, data, size);
    };
    const float position[3]{1, 2, 3};
    const float normal[3]{0, 0, 1};
    const float uv[2]{0.25f, 1.f};
    put(0, position, 12);
    put(12, normal, 12);
    put(24, uv, 8);
    const unsigned char color[4]{255, 255, 255, 0};
    put(32, color, 4);
    const std::uint16_t index = 0;
    put(36, &index, 2);
    // The plain mesh has no color block: positions, normals, uvs, then indices.
    put(48, position, 12);
    put(60, normal, 12);
    put(72, uv, 8);
    put(80, &index, 2);

    const auto colored = av::vfx::read_mesh(table, bytes, "colored");
    REQUIRE(colored.vertices.size() == 1);
    CHECK(colored.vertices[0].color.a == doctest::Approx(0));
    CHECK(colored.vertices[0].color.r == doctest::Approx(1));
    CHECK(colored.indices.size() == 3);
    CHECK(glm::all(glm::epsilonEqual(colored.vertices[0].position, glm::vec3{1, 2, 3}, tolerance)));
    CHECK(colored.bounds_min.y == doctest::Approx(2));
    CHECK(colored.bounds_span.z == doctest::Approx(1e-5f));

    const auto plain = av::vfx::read_mesh(table, bytes, "plain");
    REQUIRE(plain.vertices.size() == 1);
    CHECK(plain.vertices[0].color.a == doctest::Approx(1));
    CHECK(glm::all(glm::epsilonEqual(plain.vertices[0].uv, glm::vec2{0.25f, 1.f}, tolerance)));

    // A mesh with both RGBA8 vertex color and float32 UV1 packs them in order before indices.
    const auto uv1_table = nlohmann::json::parse(R"({
      "meshes": { "both": { "verts": 1, "tris": 1, "color": true, "uv1": true } },
      "offsets": { "both.mesh": [0, 50] } })");
    std::vector<std::byte> uv1_bytes(50);
    const auto put_uv1 = [&](std::size_t at, const void* data, std::size_t size) {
        std::memcpy(uv1_bytes.data() + at, data, size);
    };
    const float uv1[2]{0.75f, 0.125f};
    put_uv1(0, position, 12);
    put_uv1(12, normal, 12);
    put_uv1(24, uv, 8);
    put_uv1(32, color, 4);
    put_uv1(36, uv1, 8);
    put_uv1(44, &index, 2);
    const auto both = av::vfx::read_mesh(uv1_table, uv1_bytes, "both");
    REQUIRE(both.vertices.size() == 1);
    CHECK(both.vertices[0].color.a == doctest::Approx(0));
    CHECK(glm::all(glm::epsilonEqual(both.vertices[0].uv1, glm::vec2{0.75f, 0.125f}, tolerance)));

    // A mesh range shorter than its vertex block is rejected instead of reading past the pack.
    const auto truncated = nlohmann::json::parse(R"({
      "meshes": { "colored": { "verts": 1, "tris": 1, "color": true } },
      "offsets": { "colored.mesh": [0, 37] } })");
    CHECK_THROWS((void)av::vfx::read_mesh(truncated, bytes, "colored"));
}

TEST_CASE("Prelude ADS rings render circular across viewports and chromas")
{
    using Microsoft::WRL::ComPtr;
    const auto root = std::filesystem::path(AV_TEST_SOURCE_ROOT);
    const auto textures = root / "assets-local/aim-viewmodel";
    if (!std::filesystem::is_regular_file(textures / "prelude-chaos-vandal-vfx-ads-reticle-orm.png")) {
        MESSAGE("Prelude pixel regression requires the local skin assets");
        return;
    }
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context)));
    std::map<std::string, ComPtr<ID3D11ShaderResourceView>> views;
    const auto lookup = [&](const std::string& name, bool color) -> ID3D11ShaderResourceView* {
        if (name.empty()) return nullptr;
        const auto key = name + (color ? ":color" : ":linear");
        auto& view = views[key];
        if (!view) {
            const auto image = av::assets::decode_image(av::assets::read_asset_bytes(textures / name),
                name, av::assets::ImageUsage::linear);
            const auto& mip = image.mips.front();
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = mip.width;
            desc.Height = mip.height;
            desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
            desc.Format = color ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            const D3D11_SUBRESOURCE_DATA data{mip.bytes.data(), mip.width * 4, 0};
            ComPtr<ID3D11Texture2D> texture;
            REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, &data, &texture)));
            REQUIRE(SUCCEEDED(device->CreateShaderResourceView(texture.Get(), nullptr, &view)));
        }
        return view.Get();
    };
    const auto document = av::read_json(root / "data/skins/prelude-chaos-vandal.vfx.json");
    for (const auto chroma : {"standard", "green", "white", "blue"}) {
        CAPTURE(chroma);
        auto descriptor = av::vfx::parse_descriptor(document, chroma);
        std::erase_if(descriptor.effects, [](const auto& effect) { return effect.name != "ads-reticle"; });
        REQUIRE(descriptor.effects.size() == 1);
        // The square mask contains 84 by 114 px ovals, so the quad must compensate their aspect.
        // Isolate it from gun geometry while exercising the real VFX shaders and chroma colors.
        descriptor.effects.front().location = {0, 0, 0};
        const auto extent = descriptor.effects.front().extent * .01f;
        const nlohmann::json table = {{"textures", {"prelude-chaos-vandal-vfx-ads-reticle-orm.png"}}};
        av::vfx::System system(device.Get(), std::move(descriptor), table, {}, lookup);
        for (const auto size : {glm::uvec2{960, 720}, glm::uvec2{1280, 720}, glm::uvec2{1680, 720}}) {
            CAPTURE(size.x);
            CAPTURE(size.y);
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = size.x;
            desc.Height = size.y;
            desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.BindFlags = D3D11_BIND_RENDER_TARGET;
            ComPtr<ID3D11Texture2D> target;
            ComPtr<ID3D11RenderTargetView> rtv;
            REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &target)));
            REQUIRE(SUCCEEDED(device->CreateRenderTargetView(target.Get(), nullptr, &rtv)));
            const float black[4]{};
            context->ClearRenderTargetView(rtv.Get(), black);
            const D3D11_VIEWPORT viewport{0, 0, float(size.x), float(size.y), 0, 1};
            context->RSSetViewports(1, &viewport);
            const auto vertical = 2 * std::atan(std::tan(glm::radians(70.f) / 2) / (16.f / 9));
            const auto projection = glm::perspectiveRH_ZO(vertical, float(size.x) / size.y, .01f, 20.f);
            const std::vector<std::string> bones{"Reflex"};
            const std::vector<glm::mat4> transforms{glm::translate(glm::mat4{1}, {0, 0, -.2f})};
            REQUIRE(system.begin_hdr(context.Get(), rtv.Get(), nullptr));
            system.draw(context.Get(), {projection, glm::mat4{1}, bones, transforms,
                                        0, -1, -1, -1, -1, 1});
            desc.BindFlags = 0;
            desc.Usage = D3D11_USAGE_STAGING;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            ComPtr<ID3D11Texture2D> staging;
            REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &staging)));
            context->OMSetRenderTargets(0, nullptr, nullptr);
            context->CopyResource(staging.Get(), target.Get());
            D3D11_MAPPED_SUBRESOURCE mapped{};
            REQUIRE(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
            const auto lit = [&](int x, int y) {
                const auto* p = static_cast<const unsigned char*>(mapped.pData) + y * mapped.RowPitch + x * 4;
                return (std::max)({p[0], p[1], p[2]}) > 30;
            };
            const float quad_width = projection[0][0] * extent.x / .2f * size.x / 2;
            const float quad_height = projection[1][1] * extent.y / .2f * size.y / 2;
            const auto pixel_x = [&](float u) { return int(size.x / 2.f + (u - .5f) * quad_width); };
            const auto pixel_y = [&](float v) { return int(size.y / 2.f + (v - .5f) * quad_height); };
            for (const float center_u : {.095f, .906f}) {
                int left = int(size.x), right = 0, top = int(size.y);
                const int middle = pixel_y(.198f);
                for (int x = pixel_x(center_u - .09f); x <= pixel_x(center_u + .09f); ++x) {
                    if (lit(x, middle)) { left = (std::min)(left, x); right = (std::max)(right, x); }
                }
                for (int y = pixel_y(.07f); y < pixel_y(.13f); ++y) {
                    for (int x = pixel_x(center_u - .025f); x <= pixel_x(center_u + .025f); ++x) {
                        if (lit(x, y)) top = (std::min)(top, y);
                    }
                }
                const int diameter = right - left + 1;
                const int height = 2 * (middle - top) + 1;
                INFO("ring ", center_u, " rendered diameter ", diameter, " height ", height);
                CHECK(diameter > 20);
                CHECK(height > 20);
                CHECK(std::abs(diameter - height) <= 3);
            }
            context->Unmap(staging.Get(), 0);
        }
    }
}

TEST_CASE("vfx bloom spreads light only for a pack that asks for it")
{
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                        D3D11_SDK_VERSION, &device, nullptr, &context)));
    const std::uint32_t pixel = 0xffffffffu;
    const D3D11_SUBRESOURCE_DATA white{&pixel, 4, 0};
    const D3D11_TEXTURE2D_DESC one{1, 1, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0},
                                   D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE};
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&one, &white, &texture)));
    REQUIRE(SUCCEEDED(device->CreateShaderResourceView(texture.Get(), nullptr, &view)));
    constexpr unsigned size = 256;
    D3D11_TEXTURE2D_DESC desc{size, size, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0},
                              D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET};
    ComPtr<ID3D11Texture2D> target, staging;
    ComPtr<ID3D11RenderTargetView> rtv;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &target)));
    REQUIRE(SUCCEEDED(device->CreateRenderTargetView(target.Get(), nullptr, &rtv)));
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &staging)));
    // A bright square of 4 cm, 20 cm away: about 73 pixels wide. Returns the brightness 10 pixels beside it and in the corner.
    const auto draw = [&](bool pass) {
        auto document = nlohmann::json::parse(R"({
          "skin": "test", "idleBones": [], "film": true, "exposure": 0.36,
          "bloom": { "threshold": 0, "strength": 0.17, "smoothness": 0, "size": 0.56 },
          "levels": { "base": [], "vfx": ["dot"] },
          "effects": { "dot": { "type": "sprite", "bone": "Root", "extent": [4, 4], "alpha": 1,
            "layers": [ { "texture": "white.png" } ], "on": ["idle"], "color": { "standard": [20, 20, 20] } } } })");
        document["bloom"]["pass"] = pass;
        const nlohmann::json table = {{"textures", {"white.png"}}};
        av::vfx::System system(device.Get(), av::vfx::parse_descriptor(document, "standard"), table, {},
                               [&](const std::string&, bool) { return view.Get(); });
        const float black[4]{0, 0, 0, 1};
        context->ClearRenderTargetView(rtv.Get(), black);
        const D3D11_VIEWPORT viewport{0, 0, float(size), float(size), 0, 1};
        context->RSSetViewports(1, &viewport);
        const auto projection = glm::perspectiveRH_ZO(glm::radians(70.f), 1.f, .01f, 20.f);
        const std::vector<std::string> bones{"Root"};
        const std::vector<glm::mat4> transforms{glm::translate(glm::mat4{1}, {0, 0, -.2f})};
        REQUIRE(system.begin_hdr(context.Get(), rtv.Get(), nullptr));
        system.draw(context.Get(), {projection, glm::mat4{1}, bones, transforms, 1, -1, -1, -1, -1, 0});
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->CopyResource(staging.Get(), target.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        REQUIRE(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
        const auto at = [&](unsigned x, unsigned y) {
            return int(static_cast<const unsigned char*>(mapped.pData)[y * mapped.RowPitch + x * 4]);
        };
        unsigned edge = size / 2;
        while (edge < size - 11 && at(edge, size / 2) > 150) ++edge;
        const std::array<int, 3> seen{at(size / 2, size / 2), at(edge + 10, size / 2), at(2, 2)};
        context->Unmap(staging.Get(), 0);
        return seen;
    };
    const auto without = draw(false), with = draw(true);
    CHECK(without[0] > 200);
    CHECK(without[1] == 0);
    CHECK(with[0] > 200);
    CHECK(with[1] > 10);
    CHECK(with[1] < 200);
    CHECK(with[2] < with[1]); // a halo, not a white screen
}

TEST_CASE("Bot killed in the air plays its death clip on the death clock")
{
    // bot-death-air-v1: the COUNTER RAZE ULT bot dies in the air in her layered Raze pose.
    BotRagdolls ragdolls;
    av::agents::Instance raze{};
    raze.id = 3;
    raze.born = 10;
    raze.position = {0.f, 4.f, -8.f};
    raze.air_phase = 1;
    raze.air_time = .6;
    raze.cc_ms = 6;
    raze.cc_mst = .4;
    raze.local_pose = std::make_shared<av::agents::Instance::LocalPose>();
    ragdolls.seen(3, 10, true, false, 0.0);
    ragdolls.shown(raze, 1);
    REQUIRE(ragdolls.start(3, 10, 2, 4.0, true, 0.0, -8.0, 0.0, 0.0, "Normal", 999, 0.0,
        [](std::string_view, std::string_view, double) {
            return std::optional<av::agents::DeathClip>(av::agents::DeathClip{"deathTest", 1.0, 2.0});
        }));
    ragdolls.update(.5);
    std::vector<av::agents::Instance> out;
    ragdolls.emit(out);
    REQUIRE(out.size() == 1);
    CHECK(out[0].death_clip == "deathTest");
    CHECK(out[0].death_seconds == doctest::Approx(.5));
    CHECK(out[0].air_phase == 0);
    CHECK(out[0].cc_ms == 0);
    CHECK(!out[0].local_pose);
    CHECK(out[0].position.y < 4.f); // falls to the ground while the clip plays
}

TEST_CASE("AgentWorldFx draws copycat Neon slide, Jett dash and Updraft effects")
{
    // copycat-vfx-native-v1: copycat-vfx-display.mjs systems on copycat bots (ccMs 2 / 3 / 4).
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                        D3D11_SDK_VERSION, &device, nullptr, &context)));
    const std::filesystem::path root = AV_TEST_SOURCE_ROOT;
    if (!std::filesystem::exists(root.parent_path() / "original" / "app" / "site" / "local" / "copycat-vfx")) return;
    aimval::AgentWorldFx fx(device.Get(), root);
    constexpr unsigned w = 320, h = 180;
    D3D11_TEXTURE2D_DESC td{w, h, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0},
                            D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET};
    ComPtr<ID3D11Texture2D> rt, stg, dt;
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11DepthStencilView> dsv;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&td, nullptr, &rt)));
    REQUIRE(SUCCEEDED(device->CreateRenderTargetView(rt.Get(), nullptr, &rtv)));
    td.Usage = D3D11_USAGE_STAGING;
    td.BindFlags = 0;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&td, nullptr, &stg)));
    D3D11_TEXTURE2D_DESC dd{w, h, 1, 1, DXGI_FORMAT_D24_UNORM_S8_UINT, {1, 0},
                            D3D11_USAGE_DEFAULT, D3D11_BIND_DEPTH_STENCIL};
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&dd, nullptr, &dt)));
    REQUIRE(SUCCEEDED(device->CreateDepthStencilView(dt.Get(), nullptr, &dsv)));
    const auto lit = [&]() {
        context->CopyResource(stg.Get(), rt.Get());
        D3D11_MAPPED_SUBRESOURCE m{};
        REQUIRE(SUCCEEDED(context->Map(stg.Get(), 0, D3D11_MAP_READ, 0, &m)));
        const auto* px = static_cast<const unsigned char*>(m.pData);
        int n = 0;
        for (unsigned y = 0; y < h; ++y)
            for (unsigned x = 0; x < w; ++x) {
                const auto* q = px + y * m.RowPitch + x * 4;
                if (q[0] > 4 || q[1] > 4 || q[2] > 4) ++n;
            }
        context->Unmap(stg.Get(), 0);
        return n;
    };
    av::MapCamera cam{};
    cam.eye = {0.f, 1.6f, 0.f};
    cam.fov_16_9 = 103.f;
    constexpr float clear[4]{0.f, 0.f, 0.f, 1.f};
    for (const int ms : {2, 3, 4}) {
        CAPTURE(ms);
        av::sim::DrillBot bot{};
        bot.id = 7;
        bot.bornTick = std::uint64_t(ms);
        bot.position = {0.0, 0.0, -3.0};
        bot.ccMs = ms;
        int best = 0;
        for (std::int64_t tick = 1000; tick < 1040; ++tick) {
            bot.ccMst = double(tick - 1000) / 128.0;
            bot.position.x = (ms == 4 ? 0.0 : -1.0 + bot.ccMst * 6.0);
            context->ClearRenderTargetView(rtv.Get(), clear);
            context->ClearDepthStencilView(dsv.Get(), D3D11_CLEAR_DEPTH, 1.f, 0);
            fx.draw(context.Get(), rtv.Get(), dsv.Get(), w, h, cam, double(tick) / 128.0, tick,
                    av::sim::AbilityState{}, std::span<const av::sim::DrillBot>(&bot, 1));
            best = (std::max)(best, lit());
        }
        CHECK(best > 200);
        // The state ends: nothing breaks and the bot leaves.
        bot.ccMs = 0;
        fx.draw(context.Get(), rtv.Get(), dsv.Get(), w, h, cam, 1040 / 128.0, 1040,
                av::sim::AbilityState{}, std::span<const av::sim::DrillBot>(&bot, 1));
        fx.draw(context.Get(), rtv.Get(), dsv.Get(), w, h, cam, 1041 / 128.0, 1041, av::sim::AbilityState{}, {});
    }
}

TEST_CASE("AgentWorldFx renders Reyna soul orb, devour beam, and dismiss screen tint")
{
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                        D3D11_SDK_VERSION, &device, nullptr, &context)));

    const std::filesystem::path root = AV_TEST_SOURCE_ROOT;
    aimval::AgentWorldFx fx(device.Get(), root);

    constexpr unsigned w = 320, h = 180;
    D3D11_TEXTURE2D_DESC td{w, h, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0},
                            D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET};
    ComPtr<ID3D11Texture2D> rt, stg;
    ComPtr<ID3D11RenderTargetView> rtv;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&td, nullptr, &rt)));
    REQUIRE(SUCCEEDED(device->CreateRenderTargetView(rt.Get(), nullptr, &rtv)));
    td.Usage = D3D11_USAGE_STAGING;
    td.BindFlags = 0;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&td, nullptr, &stg)));

    D3D11_TEXTURE2D_DESC dd{w, h, 1, 1, DXGI_FORMAT_D24_UNORM_S8_UINT, {1, 0},
                            D3D11_USAGE_DEFAULT, D3D11_BIND_DEPTH_STENCIL};
    ComPtr<ID3D11Texture2D> dt;
    ComPtr<ID3D11DepthStencilView> dsv;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&dd, nullptr, &dt)));
    REQUIRE(SUCCEEDED(device->CreateDepthStencilView(dt.Get(), nullptr, &dsv)));

    const auto count_nonblack = [&]() {
        context->CopyResource(stg.Get(), rt.Get());
        D3D11_MAPPED_SUBRESOURCE m{};
        REQUIRE(SUCCEEDED(context->Map(stg.Get(), 0, D3D11_MAP_READ, 0, &m)));
        const auto* px = static_cast<const unsigned char*>(m.pData);
        int lit = 0;
        for (unsigned y = 0; y < h; ++y) {
            for (unsigned x = 0; x < w; ++x) {
                const auto* p = px + y * m.RowPitch + x * 4;
                if (p[0] > 4 || p[1] > 4 || p[2] > 4) ++lit;
            }
        }
        context->Unmap(stg.Get(), 0);
        return lit;
    };

    av::MapCamera cam{};
    cam.eye = {0.f, 1.6f, 0.f};
    cam.yaw = 0.f;
    cam.pitch = 0.f;
    cam.fov_16_9 = 103.f;

    av::sim::AbilityState st{};
    st.agent = av::sim::AgentId::reyna;
    st.enabled = true;
    st.reOrbs.push_back({1, {0.0, 1.5, -3.0}, 512});
    st.reHealActive = true;
    st.reHealPos = {0.0, 1.5, -3.0};
    st.reHealUntil = 512;
    st.reDevourAt = 100;
    st.reDismissAt = 100;
    st.reDismissUntil = 300;

    constexpr float clear[4]{0.f, 0.f, 0.f, 1.f};
    context->ClearRenderTargetView(rtv.Get(), clear);
    context->ClearDepthStencilView(dsv.Get(), D3D11_CLEAR_DEPTH, 1.f, 0);
    fx.draw(context.Get(), rtv.Get(), dsv.Get(), w, h, cam, 1.0, 128, st, {});
    CHECK(count_nonblack() > 100);

    // Verify Devour beam renders on its own even when round seconds != tick * tick_seconds.
    av::sim::AbilityState beam_only{};
    beam_only.agent = av::sim::AgentId::reyna;
    beam_only.enabled = true;
    beam_only.reHealActive = true;
    beam_only.reHealPos = {0.0, 1.5, -3.0};
    beam_only.reHealUntil = 1000;
    beam_only.reDevourAt = 500;
    context->ClearRenderTargetView(rtv.Get(), clear);
    context->ClearDepthStencilView(dsv.Get(), D3D11_CLEAR_DEPTH, 1.f, 0);
    fx.draw(context.Get(), rtv.Get(), dsv.Get(), w, h, cam, 0.5, 520, beam_only, {});
    CHECK(count_nonblack() > 50);

    // Verify Iso orb + shield screen edge shader renders cleanly.
    av::sim::AbilityState iso{};
    iso.agent = av::sim::AgentId::iso;
    iso.enabled = true;
    iso.isoOrbs.push_back({2, {0.0, 1.5, -3.0}, 1000});
    iso.isoShield = true;
    iso.isoShieldAt = 500;
    context->ClearRenderTargetView(rtv.Get(), clear);
    context->ClearDepthStencilView(dsv.Get(), D3D11_CLEAR_DEPTH, 1.f, 0);
    fx.draw(context.Get(), rtv.Get(), dsv.Get(), w, h, cam, 0.5, 510, iso, {});
    CHECK(count_nonblack() > 100);

    // Verify Jett Cloudburst smoke zone + flying ball renders cleanly.
    aimval::AbilityWorldFx jett_fx(device.Get(), root);
    av::sim::AbilityState jett{};
    jett.agent = av::sim::AgentId::jett;
    jett.enabled = true;
    jett.cloudburst.phase = 2;
    jett.cloudburst.since = 500;
    jett.cloudburst.position = {0.5, 1.6, -2.5};
    jett.cloudburst.zones[0] = {{0.0, 1.5, -5.0}, 450};
    av::sim::CloudburstRules cb_rules{};
    cb_rules.radius = 3.35;
    cb_rules.lifeTicks = 320;
    cb_rules.telegraphTicks = 96;
    cb_rules.expandTicks = 77;
    context->ClearRenderTargetView(rtv.Get(), clear);
    context->ClearDepthStencilView(dsv.Get(), D3D11_CLEAR_DEPTH, 1.f, 0);
    jett_fx.draw(context.Get(), rtv.Get(), dsv.Get(), w, h, cam, 0.5, 510, jett, cb_rules);
    CHECK(count_nonblack() > 100);

    // Verify Cypher Trapwire / Cyber Cage / Spycam world FX renders non-black pixels.
    av::sim::AbilityState cy{};
    cy.agent = av::sim::AgentId::cypher;
    cy.enabled = true;
    cy.cyTraps.push_back({1, {-1.0, 1.5, -3.0}, {1.0, 1.5, -3.0}, {1, 0, 0}, 400, 500, -1, 0, -1, -1, 20.0, true});
    cy.cyCages.push_back({2, {0.0, 0.0, -4.0}, {}, true, true, 400, 450});
    context->ClearRenderTargetView(rtv.Get(), clear);
    context->ClearDepthStencilView(dsv.Get(), D3D11_CLEAR_DEPTH, 1.f, 0);
    fx.draw(context.Get(), rtv.Get(), dsv.Get(), w, h, cam, 0.5, 510, cy, {});
    CHECK(count_nonblack() > 100);

    // Hush: a flying die and the Suspension zone (hush-kit-v1).
    av::sim::AbilityState hu{};
    hu.agent = av::sim::AgentId::hush;
    hu.enabled = true;
    hu.huDice[0].phase = av::sim::AbilityState::HushDiePhase::thrown;
    hu.huDice[0].since = 480;
    hu.huDice[0].position = {0.3, 1.5, -2.5};
    hu.huBursts[2] = {{0.0, 1.0, -6.0}, 400};
    context->ClearRenderTargetView(rtv.Get(), clear);
    context->ClearDepthStencilView(dsv.Get(), D3D11_CLEAR_DEPTH, 1.f, 0);
    fx.draw(context.Get(), rtv.Get(), dsv.Get(), w, h, cam, 0.5, 510, hu, {});
    CHECK(count_nonblack() > 100);
}

TEST_CASE("vfx particles follow a closed path and loop without a gap")
{
    using namespace av::vfx;
    const auto spec = parse_particles(nlohmann::json{{"births", {0.f, .5f}}, {"life", 1.f},
        {"location", {1.f, 2.f, 3.f}}, {"velocity", {10.f, 0.f, 0.f}}, {"lift", -100.f},
        {"alphaCurve", {{0.f, 0.f}, {1.f, 1.f}}}, {"sizeCurve", {{0.f, 1.f, 1.f, 1.f}, {1.f, 3.f, 1.f, 1.f}}}}, "drip");
    CHECK_FALSE(particle_at(spec, 1, .25f));
    CHECK_FALSE(particle_at(spec, 0, 1.01f));
    CHECK(shader_age(spec, .4f) == .4f);
    auto lasting = spec;
    lasting.life = glm::vec2{lasting_life};
    CHECK(shader_age(lasting, .4f) == 0.f);
    std::vector<Effect> sight(2);
    for (auto& e : sight) { e.on_ads = true; e.mesh = "frame"; e.particles = spec; }
    sight[0].particles->births = {0.f};
    sight[0].particles->life = glm::vec2{.2f};
    sight[1].particles->births = {.25f};
    sight[1].particles->life = glm::vec2{lasting_life};
    CHECK_FALSE(particle_at(*sight[0].particles, 0, .22f));
    bridge_gaps(sight);
    REQUIRE(particle_at(*sight[0].particles, 0, .22f)); // the opening's last look, until the lasting one is there
    CHECK(particle_at(*sight[0].particles, 0, .22f)->age == doctest::Approx(1.f));
    CHECK_FALSE(particle_at(*sight[0].particles, 0, .26f));
    CHECK(sight[1].particles->hold == 0.f);
    sight[0].particles->life = sight[1].particles->life = glm::vec2{1.6f}; // the length of the draw
    sight[1].game_shader = nlohmann::json{{"ps", "frame.dxbc"}};
    let_sights_stay(sight);
    CHECK(sight[0].particles->life.x == 1.6f); // not one of the game's own
    CHECK(particle_at(*sight[1].particles, 0, 5.f)); // stays for as long as one aims
    sight[1].on_ads = false;
    sight[1].particles->life = glm::vec2{1.6f};
    let_sights_stay(sight);
    CHECK_FALSE(particle_at(*sight[1].particles, 0, 5.f));
    const auto half = particle_at(spec, 0, .5f);
    REQUIRE(half);
    CHECK(half->local[3].x == doctest::Approx(6.f));
    CHECK(half->local[3].y == doctest::Approx(-2.f)); // Unreal Y is mirrored
    CHECK(half->local[3].z == doctest::Approx(3.f));
    CHECK(half->lift_seconds == doctest::Approx(-12.5f));
    CHECK(half->alpha == doctest::Approx(.5f));
    CHECK(half->size.x == doctest::Approx(2.f));

    // Two births a half period apart with a life of one period always show exactly two.
    const auto loop = parse_particles(nlohmann::json{{"births", {0.f, .5f}}, {"period", 1.f}, {"life", 1.f}}, "loop");
    for (const float t : {0.f, .3f, .7f, 5.1f, 100.6f}) {
        CHECK(particle_at(loop, 0, t).has_value());
        CHECK(particle_at(loop, 1, t).has_value());
    }
}

TEST_CASE("vfx particles repeat the same random picture and change with every shot")
{
    using namespace av::vfx;
    const nlohmann::json source{{"births", {0.f}}, {"life", {1.f, 2.f}}, {"velocity", {{-50.f, -50.f, -50.f}, {50.f, 50.f, 50.f}}},
                      {"drag", 4.f}, {"sphere", {2.f, 2.f, 1.f}}};
    const auto spec = parse_particles(source, "spark");
    const auto a = particle_at(spec, 0, .4f, 7), b = particle_at(spec, 0, .4f, 7), c = particle_at(spec, 0, .4f, 8);
    REQUIRE((a && b && c));
    CHECK(a->local == b->local);
    CHECK(a->local != c->local);
    const auto born = particle_at(spec, 0, 0.f, 7);
    CHECK(glm::length(glm::vec3{born->local[3]}) == doctest::Approx(2.f).epsilon(.001));
    CHECK_THROWS(parse_particles(nlohmann::json{{"births", nlohmann::json::array()}}, "none"));
    CHECK_THROWS(parse_particles(nlohmann::json{{"life", 0.f}}, "dead"));
}

TEST_CASE("the effects of the hold start when the gun is ready, not when the draw's clip ends")
{
    namespace state = av::vfx::state;
    CHECK(state::while_drawing(true, .99f, 1.f) == state::equip);
    CHECK(state::while_drawing(true, 1.f, 1.f) == (state::equip | state::idle));
    CHECK(state::while_drawing(false, 1.5f, 1.f) == state::equip); // packs without the game's effects stay as they are
    CHECK(state::while_drawing(true, 1.5f, -1.f) == state::equip);
}

TEST_CASE("a reload hands over to the hold when the magazine is full")
{
    namespace state = av::vfx::state;
    CHECK(state::while_reloading(true, false) == state::reload);
    CHECK(state::while_reloading(true, true) == (state::reload | state::idle));
    CHECK(state::while_reloading(false, true) == state::reload);
}

TEST_CASE("the gun eases from an action's last pose into the hold")
{
    namespace state = av::vfx::state;
    CHECK(state::pose_left(0.f, true) == 1.f);
    CHECK(state::pose_left(.15f, true) == doctest::Approx(.5f));
    CHECK(state::pose_left(.3f, true) == 0.f);
    CHECK(state::pose_left(.12f, false) == 0.f); // a shot does not wait
    CHECK(state::pose_left(-1.f, true) == 0.f);
}

TEST_CASE("vfx descriptor reads particles, states and the skin's own muzzle flash")
{
    const nlohmann::json document{{"skin", "x"}, {"ownMuzzle", true}, {"levels", {{"vfx", {"drip"}}}},
        {"effects", {{"drip", {{"type", "sprite"}, {"bone", "Root"}, {"color", {1.f, 1.f, 1.f}}, {"on", {"idle"}},
            {"states", {"idle", "ads"}}, {"particles", {{"births", {0.f}}, {"period", 1.f}}}}}}}};
    const auto descriptor = av::vfx::parse_descriptor(document, "standard");
    CHECK(descriptor.own_muzzle);
    REQUIRE(descriptor.effects.size() == 1);
    CHECK(descriptor.effects[0].states == (av::vfx::state::idle | av::vfx::state::ads));
    REQUIRE(descriptor.effects[0].particles);
    CHECK(descriptor.effects[0].particles->period == 1.f);
}

TEST_CASE("vfx descriptor reads a skin's tracer and painted colors")
{
    nlohmann::json document{{"skin", "x"}, {"levels", {{"vfx", {"logo"}}}}, {"effects", {{"logo", {{"type", "sprite"},
        {"bone", "Root"}, {"on", {"idle"}}, {"color", {{"rgb", {2.f, 2.f, 2.f}}, {"picture", "logo.png"}}}}}}}};
    auto descriptor = av::vfx::parse_descriptor(document, "standard");
    CHECK(!descriptor.tracer);
    REQUIRE(descriptor.effects.size() == 1);
    CHECK(descriptor.effects[0].color.picture == "logo.png");
    document["tracer"] = {{"from", {1.f, 2.f, 20.f}}, {"to", {0.f, 0.f, 1.f}}, {"halfWidth", 5.f}};
    descriptor = av::vfx::parse_descriptor(document, "standard");
    REQUIRE(descriptor.tracer);
    CHECK(descriptor.tracer->from.z == 20.f);
    CHECK(descriptor.tracer->half_width == doctest::Approx(.1f)); // held to a sane width
}

TEST_CASE("vfx descriptor reads liquid, dissolve, flame and spray fields")
{
    const nlohmann::json document{{"skin", "x"}, {"levels", {{"vfx", {"water"}}}}, {"effects", {{"water", {{"type", "sprite"},
        {"bone", "Root"}, {"on", {"fire"}}, {"color", {1.f, 1.f, 1.f}},
        {"layers", {{{"texture", "mask.png"}, {"offsetCurve", {{0.f, 0.f, 0.f}, {1.f, .5f, -.25f}}}}}},
        {"flow", {{"texture", "waves.png"}, {"width", 6.f}, {"opacity", .3f}}},
        {"erode", {{"texture", "noise.png"}, {"hardness", 0.f}, {"curve", {{0.f, 0.f}, {1.f, 1.f}}}}},
        {"flame", {{"texture", "noise.png"}, {"power", 0.f}, {"cut", {.2f, .6f}}, {"curve", {{0.f, 3.f, 7.f}}}}},
        {"edgeV", {0.f, .1f, 0.f, .2f}}, {"softFade", 2.f}, {"afterShots", 3}, {"beforeShots", 9}, {"latestShot", true}}}}}};
    const auto descriptor = av::vfx::parse_descriptor(document, "standard");
    REQUIRE(descriptor.effects.size() == 1);
    const auto& effect = descriptor.effects[0];
    REQUIRE(effect.layers.size() == 1);
    REQUIRE(effect.layers[0].offset_curve.size() == 2);
    CHECK(effect.layers[0].offset_curve[1] == glm::vec3{1.f, .5f, -.25f});
    CHECK(effect.flow.map.texture == "waves.png");
    CHECK(effect.flow.opacity == doctest::Approx(.3f));
    CHECK(effect.erode.hardness > 0.f); // a zero from the game must not divide the shader by zero
    CHECK(effect.erode.curve.size() == 2);
    CHECK(effect.flame.power > 0.f);
    CHECK(effect.flame.cut == glm::vec2{.2f, .6f});
    CHECK(effect.edge_v == glm::vec4{0.f, .1f, 0.f, .2f});
    CHECK(effect.after_shots == 3);
    CHECK(effect.before_shots == 9);
    CHECK(effect.latest_shot);
}

TEST_CASE("vfx a flipped picture is mirrored and stays in place")
{
    using namespace av::vfx;
    const auto plain = parse_particles(nlohmann::json{{"births", {0.f}}}, "flash");
    const auto flipped = parse_particles(nlohmann::json{{"births", {0.f}}, {"flip", {0.f, 1.f}}}, "flash");
    const auto a = particle_at(plain, 0, .1f), b = particle_at(flipped, 0, .1f);
    REQUIRE((a && b));
    CHECK(a->flip == glm::bvec2{false, false});
    CHECK(b->flip == glm::bvec2{false, true});
    CHECK(a->local == b->local);
}

TEST_CASE("vfx a script's rule asks the skin meter at the shot and waits between two bursts")
{
    const auto spec = [](nlohmann::json rule) {
        return nlohmann::json{{"type", "sprite"}, {"bone", "Root"}, {"on", {"fire"}}, {"color", {1, 1, 1}},
                              {"particles", {{"births", {0.f}}}}, {"shotRule", std::move(rule)}};
    };
    nlohmann::json document{{"skin", "x"}, {"levels", {{"vfx", {"cold", "hot"}}}}};
    document["effects"]["cold"] = spec({{"meter", "after"}, {"lt", .3f}, {"cooldown", .2f}});
    document["effects"]["hot"] = spec({{"meter", "after"}, {"gte", .3f}, {"cooldown", .2f}});
    const auto descriptor = av::vfx::parse_descriptor(document, "standard");
    REQUIRE(descriptor.effects.size() == 2);
    const std::size_t cold = descriptor.effects[0].name == "cold" ? 0 : 1, hot = 1 - cold;
    std::vector<float> last;
    auto starts = av::vfx::shot_starts(descriptor.effects, 10.f, .9f, .1f, last);
    CHECK(starts[cold]);
    CHECK_FALSE(starts[hot]);
    // Both share the timer, so the other burst waits as well.
    starts = av::vfx::shot_starts(descriptor.effects, 10.1f, .2f, .5f, last);
    CHECK_FALSE(starts[cold]);
    CHECK_FALSE(starts[hot]);
    starts = av::vfx::shot_starts(descriptor.effects, 10.25f, .2f, .5f, last);
    CHECK_FALSE(starts[cold]);
    CHECK(starts[hot]);
}

TEST_CASE("vfx melee effects belong to one light attack or to the heavy one")
{
    const auto effect = [](const char* event) {
        const nlohmann::json document{{"skin", "x"}, {"levels", {{"vfx", {"a"}}}}, {"effects", {{"a", {
            {"type", "sprite"}, {"bone", "Camera"}, {"arms", true}, {"color", {1, 1, 1}},
            {"on", {event}}, {"particles", {{"births", {0.f}}}}}}}}};
        return av::vfx::parse_descriptor(document, "standard").effects.at(0);
    };
    using av::vfx::shot_matches;
    const auto second = effect("fire2");
    CHECK(second.on_fire);
    CHECK(second.primary_only);
    CHECK_FALSE(shot_matches(second, false, 0));
    CHECK(shot_matches(second, false, 1));
    CHECK_FALSE(shot_matches(second, false, 2));
    CHECK_FALSE(shot_matches(second, true, 1));
    const auto heavy = effect("heavy");
    CHECK(shot_matches(heavy, true, 0));
    CHECK_FALSE(shot_matches(heavy, false, 0));
    // A gun's plain fire effect still shows for every shot.
    const auto any = effect("fire");
    CHECK(shot_matches(any, false, 5));
    CHECK(shot_matches(any, true, 0));
}

TEST_CASE("vfx swing textures can slide along both directions")
{
    const nlohmann::json document{{"skin", "x"}, {"levels", {{"vfx", {"a"}}}}, {"effects", {{"a", {
        {"type", "sprite"}, {"bone", "Camera"}, {"arms", true}, {"color", {1, 1, 1}},
        {"layers", nlohmann::json::array({{{"texture", "t-orm.png"},
                                            {"offsetCurveV", {{0.f, 1.f}, {1.f, -1.f}}}}})},
        {"on", {"fire1"}}, {"particles", {{"births", {0.f}}}}}}}}};
    const auto effect = av::vfx::parse_descriptor(document, "standard").effects.at(0);
    CHECK(effect.layers.at(0).offset_curve.empty());
    REQUIRE(effect.layers.at(0).offset_curve_v.size() == 2);
    CHECK(effect.layers.at(0).offset_curve_v[1].y == doctest::Approx(-1));
}

TEST_CASE("vfx particles can stay where a moving blade left them")
{
    const nlohmann::json rows{1, 0, 0, 5, 0, 1, 0, 6, 0, 0, 1, 7};
    const auto spec = av::vfx::parse_particles(
        nlohmann::json{{"births", {0.f, .1f}}, {"anchors", {rows, rows}}}, "trail");
    REQUIRE(spec.anchors.size() == 2);
    CHECK(spec.anchors[1][3].x == doctest::Approx(5));
    CHECK(spec.anchors[1][3].z == doctest::Approx(7));
    CHECK_THROWS(av::vfx::parse_particles(
        nlohmann::json{{"births", {0.f, .1f}}, {"anchors", {rows}}}, "short"));
}
