#pragma once

#include "av/assets/scene.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace av::assets {

inline constexpr std::array visual_slots{
    std::pair{"normal", &Material::normal_texture},
    std::pair{"mra", &Material::metallic_roughness_texture},
    std::pair{"emissive", &Material::emissive_texture},
};
inline constexpr std::array<std::string_view, 4> visual_channels{
    "baseColor", "normal", "mra", "emissive",
};

inline std::string visual_image_name(const nlohmann::json& object, const char* key)
{
    const auto name = object.at(key).get<std::string>();
    if (name.empty() || name.find_first_not_of(
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_.") !=
            std::string::npos || name == "." || name == "..") {
        throw std::runtime_error("Invalid map visual image name " + name);
    }
    return name;
}

inline float visual_number(const nlohmann::json& object, const char* key, float fallback,
                           float min, float max)
{
    if (!object.contains(key)) {
        return fallback;
    }
    const auto& number = object.at(key);
    if (!number.is_number()) {
        throw std::runtime_error(std::string("Map visual entry requires a number for ") + key);
    }
    const auto value = number.get<float>();
    if (!std::isfinite(value) || value < min || value > max) {
        throw std::runtime_error(std::string("Map visual entry has out of range ") + key);
    }
    return value;
}

inline Material visual_material(Material material, const nlohmann::json& visual)
{
    for (const auto& [key, slot] : visual_slots) {
        if (visual.contains(key)) {
            material.*slot = TextureSlot{visual.at(key).get<std::uint32_t>()};
        }
    }
    if (visual.contains("emissive")) {
        material.emissive = {1, 1, 1};
    }
    if (visual.contains("alphaMode")) {
        const auto mode = visual.at("alphaMode").get<std::string>();
        if (mode == "OPAQUE") {
            material.alpha_mode = AlphaMode::opaque;
        } else if (mode == "MASK") {
            material.alpha_mode = AlphaMode::mask;
        } else if (mode == "BLEND") {
            material.alpha_mode = AlphaMode::blend;
        } else {
            throw std::runtime_error("Unknown map visual alphaMode " + mode);
        }
    }
    material.roughness = visual_number(visual, "roughness",
        visual.contains("mra") ? 1.0f : material.roughness, 0, 1);
    material.metallic = visual_number(visual, "metallic",
        visual.contains("mra") ? 1.0f : material.metallic, 0, 1);
    auto extras = nlohmann::json::parse(material.extras, nullptr, false);
    if (!extras.is_object()) {
        extras = nlohmann::json::object();
    }
    extras.erase("aimvalVisual");
    for (const auto* key : {"panner", "emissiveGain"}) {
        if (visual.contains(key)) {
            extras[key] = visual.at(key);
        }
    }
    material.extras = extras.dump();
    return material;
}

struct MapVfxLayer {
    std::string texture;
    std::array<float, 2> scale{1, 1};
    std::array<float, 2> speed{};
};

struct MapVfxEmitter {
    std::string mesh;
    std::array<float, 3> position{};
    std::array<float, 3> size{1, 1, 1};
    std::array<float, 3> velocity{};
    std::array<float, 4> color{1, 1, 1, 1};
    std::array<MapVfxLayer, 2> layers;
    float depth_fade{};
    float displacement{};
    float frequency{};
    float rate{};
    float lifetime{};
};

template<std::size_t N>
inline std::array<float, N> visual_vector(const nlohmann::json& entry, const char* key,
                                          std::array<float, N> fallback)
{
    if (!entry.contains(key)) {
        return fallback;
    }
    const auto& values = entry.at(key);
    if (!values.is_array() || values.size() != N) {
        throw std::runtime_error(std::string("Invalid map VFX vector ") + key);
    }
    for (std::size_t i = 0; i < N; ++i) {
        if (!values.at(i).is_number()) {
            throw std::runtime_error(std::string("Invalid map VFX vector ") + key);
        }
        fallback[i] = values.at(i).get<float>();
        if (!std::isfinite(fallback[i]) || std::abs(fallback[i]) > 10000) {
            throw std::runtime_error(std::string("Out of range map VFX vector ") + key);
        }
    }
    return fallback;
}

inline MapVfxEmitter read_map_emitter(const nlohmann::json& entry)
{
    MapVfxEmitter emitter;
    const auto kind = entry.at("kind").get<std::string>();
    if (kind == "particle") {
        emitter.mesh = entry.at("mesh").get<std::string>();
        if (emitter.mesh.empty()) {
            throw std::runtime_error("Map VFX particle requires a named mesh");
        }
        emitter.rate = visual_number(entry, "rate", 1, 0.01f, 512);
        emitter.lifetime = visual_number(entry, "lifetime", 1, 0.01f, 60);
        if (emitter.rate * emitter.lifetime > 256) {
            throw std::runtime_error("Map VFX emitter exceeds 256 live particles");
        }
    } else if (kind != "card") {
        throw std::runtime_error("Unknown map VFX kind " + kind);
    }
    emitter.position = visual_vector(entry, "position", emitter.position);
    emitter.size = visual_vector(entry, "size", emitter.size);
    emitter.velocity = visual_vector(entry, "velocity", emitter.velocity);
    emitter.color = visual_vector(entry, "color", emitter.color);
    emitter.depth_fade = visual_number(entry, "depthFade", 0, 0, 200);
    emitter.displacement = visual_number(entry, "displacement", 0, -100, 100);
    emitter.frequency = visual_number(entry, "frequency", 0, 0, 100);
    const auto& layers = entry.at("layers");
    if (!layers.is_array() || layers.empty() || layers.size() > emitter.layers.size()) {
        throw std::runtime_error("Map VFX requires one or two texture layers");
    }
    for (std::size_t i = 0; i < layers.size(); ++i) {
        const auto& layer = layers.at(i);
        auto& dest = emitter.layers[i];
        dest.texture = visual_image_name(layer, "texture");
        dest.scale = visual_vector(layer, "scale", dest.scale);
        dest.speed = visual_vector(layer, "speed", dest.speed);
    }
    return emitter;
}

inline std::vector<MapVfxEmitter> read_map_emitters(const nlohmann::json& visual)
{
    std::vector<MapVfxEmitter> emitters;
    if (!visual.contains("vfx")) {
        return emitters;
    }
    const auto& effects = visual.at("vfx");
    if (!effects.is_array() || effects.size() > 256) {
        throw std::runtime_error("Map visual sidecar requires up to 256 VFX emitters");
    }
    unsigned max_draws{};
    for (const auto& row : effects) {
        auto emitter = read_map_emitter(row);
        max_draws += emitter.mesh.empty() ? 1u :
            static_cast<unsigned>(std::ceil(emitter.rate * emitter.lifetime));
        if (max_draws > 1024) {
            throw std::runtime_error("Map visual sidecar exceeds 1024 simultaneous VFX draws");
        }
        emitters.push_back(std::move(emitter));
    }
    return emitters;
}

}
