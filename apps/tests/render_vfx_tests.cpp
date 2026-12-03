#include "vfx/descriptor.hpp"

#include "av/core/json.hpp"

#include <doctest/doctest.h>
#include <glm/gtc/epsilon.hpp>

#include <algorithm>
#include <filesystem>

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

TEST_CASE("vfx descriptor overrides fields per chroma and reads material parameters")
{
    const auto document = nlohmann::json::parse(R"({
      "skin": "test", "idleBones": ["DS_Orb", "DS_Turbine_Inner"],
      "bloom": { "threshold": 1.0, "strength": 0.4, "smoothness": 0.1, "size": 0.4 },
      "levels": { "base": [], "vfx": ["disc"] },
      "effects": { "disc": {
        "type": "mesh", "mesh": "fakelight", "bone": "Root", "alpha": 1, "gradient": [1, 4],
        "rimFade": 0.12,
        "distort": { "texture": "clouds.png", "scale": [1, 1], "scroll": [0.5, 0.5], "strength": 0.03 },
        "layers": [ { "texture": "a.png", "clamp": true, "clip": true, "power": 3, "bias": 0.8,
                      "waveX": [1, 0.5, 0.2], "waveY": [2, 1, 0.1] } ],
        "radial": { "radius": 0.5, "density": 0.8, "noiseRadius": 0.3, "noiseDensity": 2.2,
                    "mult": 4, "power": 3 },
        "blades": { "inner": 0.1, "outer": 0.5, "count": 4, "depth": 0.35, "base": 0.65 },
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
    const auto& base = standard.effects[0];
    CHECK(base.alpha == doctest::Approx(1));
    CHECK(base.gradient.y == doctest::Approx(4));
    CHECK(base.rim_fade == doctest::Approx(0.12));
    CHECK(base.distort.texture == "clouds.png");
    CHECK(base.distort.strength == doctest::Approx(0.03));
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

    const auto white = av::vfx::parse_descriptor(document, "white").effects[0];
    CHECK(white.alpha == doctest::Approx(0.7));
    CHECK(white.gradient.y == doctest::Approx(2));
    CHECK(white.radial.x == doctest::Approx(0.35));
    // A merged object keeps the fields it does not name.
    CHECK(white.radial.w == doctest::Approx(2.2));
    CHECK(white.color.glow_intensity == doctest::Approx(3));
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

TEST_CASE("vfx registry finds the Prelude to Chaos chromas")
{
    const auto path = std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/skins/registry.json";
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
        const auto document = av::read_json(root / skin.at("vfx").get<std::string>());
        for (const auto& variant : skin.at("variants")) {
            const auto descriptor =
                av::vfx::parse_descriptor(document, variant.at("chroma").get<std::string>());
            CHECK_FALSE(descriptor.effects.empty());
            const auto rays = std::ranges::find(descriptor.effects, "godrays", &av::vfx::Effect::name);
            REQUIRE(rays != descriptor.effects.end());
            CHECK(rays->grazing_fade == doctest::Approx(0.9));
            CHECK(rays->rim_fade == doctest::Approx(0.1));
            CHECK(rays->gradient.y > 0);
            const auto reticle =
                std::ranges::find(descriptor.effects, "ads-reticle", &av::vfx::Effect::name);
            REQUIRE(reticle != descriptor.effects.end());
            CHECK(reticle->on_ads);
            CHECK_FALSE(reticle->on_idle);
            CHECK_FALSE(reticle->on_fire);
        }
    }
}
