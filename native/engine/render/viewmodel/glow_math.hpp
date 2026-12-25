#pragma once

// Weapon glow (viewmodel bloom): the D3D free parts, so tests can check them without a device.
// glow.cpp runs the passes; docs/SKINS_VFX.md "Weapon glow" describes the look.

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace av::glow {

// Settings > Video > Native engine "Weapon glow": 0 off, 1 low, 2 medium (default), 3 high.
inline constexpr int level_off = 0;
inline constexpr int level_default = 2;
inline constexpr int level_max = 3;

// Bloom strength multiplier of a level. Medium is 1, so a skin's own vfx.json bloom looks as
// authored at the default level.
[[nodiscard]] inline float level_strength(int level) noexcept
{
    constexpr std::array<float, 4> strengths{0.f, .55f, 1.f, 1.6f};
    return strengths[static_cast<std::size_t>(std::clamp(level, level_off, level_max))];
}

// Reads a saved level: 0..3, true/false (medium/off) or "off"/"low"/"medium"/"high". Anything
// else is not a level.
[[nodiscard]] inline std::optional<int> parse_level(const nlohmann::json& value)
{
    if (value.is_boolean()) return value.get<bool>() ? level_default : level_off;
    if (value.is_number_integer()) {
        const auto level = value.get<long long>();
        if (level >= level_off && level <= level_max) return static_cast<int>(level);
        return std::nullopt;
    }
    if (value.is_string()) {
        static constexpr std::array<const char*, 4> names{"off", "low", "medium", "high"};
        const auto& text = value.get_ref<const std::string&>();
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (text == names[i]) return static_cast<int>(i);
        }
    }
    return std::nullopt;
}

[[nodiscard]] inline const char* level_name(int level) noexcept
{
    constexpr std::array<const char*, 4> names{"off", "low", "medium", "high"};
    return names[static_cast<std::size_t>(std::clamp(level, level_off, level_max))];
}

struct Size {
    unsigned width{};
    unsigned height{};
    friend bool operator==(const Size&, const Size&) = default;
};

// Bloom mip chain of a width x height frame: the first level is half size (a quarter of the
// pixels), each next one half again, rounded up and never below 1x1. Stops early once a level is
// 1x1, so tiny targets get fewer levels.
inline constexpr int max_levels = 6;

[[nodiscard]] inline std::vector<Size> mip_chain(unsigned width, unsigned height,
                                                 int levels = max_levels)
{
    std::vector<Size> chain;
    if (width == 0 || height == 0) return chain;
    levels = std::clamp(levels, 1, 12);
    Size size{width, height};
    for (int i = 0; i < levels; ++i) {
        size = {(std::max)(1u, (size.width + 1) / 2), (std::max)(1u, (size.height + 1) / 2)};
        chain.push_back(size);
        if (size.width == 1 && size.height == 1) break;
    }
    return chain;
}

// Share of a pixel that goes into the bloom, with a soft knee: 0 well below the threshold, a
// quadratic ramp across threshold +- knee, then (peak - threshold) / peak. Same curve as
// ps_threshold in glow_shader.inc and the vfx layer's ps_threshold.
[[nodiscard]] inline float threshold_weight(float peak, float threshold, float knee) noexcept
{
    if (!(peak > 1e-4f)) return 0.f;
    knee = (std::max)(knee, 1e-4f);
    float soft = std::clamp(peak - threshold + knee, 0.f, 2 * knee);
    soft = soft * soft / (4 * knee);
    return (std::max)(soft, peak - threshold) / peak;
}

// How a viewmodel glows. A manifest can override any field in a root "glow" object:
// { "threshold": 0.5, "knee": 0.35, "strength": 0.8, "radius": 0.65, "fx": 0.6 }
struct Look {
    float threshold{.5f}; // emission (linear) where the bloom starts
    float knee{.35f};     // soft knee width around the threshold
    float strength{.8f};  // bloom added at Medium
    float radius{.65f};   // 0..1, how much each wider mip adds while upsampling (bloom size)
    float fx{.6f};        // share of the light added by effects (sprites, beams, flashes) that blooms
};

[[nodiscard]] inline Look parse_look(const nlohmann::json& glow, Look look = {})
{
    if (!glow.is_object()) return look;
    const auto read = [&](const char* key, float& out, float low, float high) {
        const auto it = glow.find(key);
        if (it == glow.end() || !it->is_number()) return;
        const float value = it->get<float>();
        if (std::isfinite(value)) out = std::clamp(value, low, high);
    };
    read("threshold", look.threshold, 0.f, 16.f);
    read("knee", look.knee, 0.f, 4.f);
    read("strength", look.strength, 0.f, 4.f);
    read("radius", look.radius, 0.f, 1.f);
    read("fx", look.fx, 0.f, 2.f);
    return look;
}

// A skin with a vfx layer blooms its emission in that layer (descriptor "bloom": threshold,
// strength, knee, size). When the manifest has its own "glow", the layer blooms at least as much as
// that look asks: the lower threshold, the stronger strength, the look's knee; the blur size stays.
[[nodiscard]] inline std::array<float, 4> effects_bloom(const Look& look,
                                                        const std::array<float, 4>& descriptor) noexcept
{
    return {(std::min)(descriptor[0], look.threshold), (std::max)(descriptor[1], look.strength),
            look.knee, descriptor[3]};
}

// Additive light parts (beams, screens, energy lines) join the glow only while it is on, so Off
// and captures keep their old pixels.
[[nodiscard]] inline bool blooms_additive(int level) noexcept { return level > level_off; }

// Animated emission of one material, from its skin json material entry:
//   "emissivePulse": { "hz": 0.8, "min": 0.4, "max": 1.0, "phase": 0.25 }
//   "emissivePan": [u, v]   (glow mask UV scroll per second)
// Both are optional; without them the emission is constant, as before.
struct EmissiveMotion {
    float hz{};
    float low{1.f};
    float high{1.f};
    float phase{};
    std::array<float, 2> pan{0.f, 0.f};

    [[nodiscard]] bool pulses() const noexcept { return hz > 0.f && low != high; }
    [[nodiscard]] bool pans() const noexcept { return pan[0] != 0.f || pan[1] != 0.f; }
};

[[nodiscard]] inline EmissiveMotion parse_emissive_motion(const nlohmann::json& material)
{
    EmissiveMotion motion;
    if (!material.is_object()) return motion;
    const auto number = [](const nlohmann::json& object, const char* key, float fallback) {
        const auto it = object.find(key);
        if (it == object.end() || !it->is_number()) return fallback;
        const float value = it->get<float>();
        return std::isfinite(value) ? value : fallback;
    };
    if (const auto pulse = material.find("emissivePulse");
        pulse != material.end() && pulse->is_object()) {
        motion.hz = std::clamp(number(*pulse, "hz", 0.f), 0.f, 30.f);
        motion.low = std::clamp(number(*pulse, "min", 1.f), 0.f, 16.f);
        motion.high = std::clamp(number(*pulse, "max", 1.f), 0.f, 16.f);
        motion.phase = number(*pulse, "phase", 0.f);
    }
    if (const auto pan = material.find("emissivePan");
        pan != material.end() && pan->is_array() && pan->size() >= 2 &&
        (*pan)[0].is_number() && (*pan)[1].is_number()) {
        const float u = (*pan)[0].get<float>();
        const float v = (*pan)[1].get<float>();
        if (std::isfinite(u) && std::isfinite(v)) {
            motion.pan = {std::clamp(u, -16.f, 16.f), std::clamp(v, -16.f, 16.f)};
        }
    }
    return motion;
}

// Emission multiplier at `seconds`: a sine between low and high, 1 when the material does not
// pulse.
[[nodiscard]] inline float emissive_pulse(const EmissiveMotion& motion, float seconds) noexcept
{
    if (!motion.pulses() || !std::isfinite(seconds)) return motion.hz > 0.f ? motion.low : 1.f;
    constexpr float tau = 6.28318530718f;
    // Wrap the cycle count so long sessions keep float precision.
    const float cycles = std::fmod(seconds * motion.hz + motion.phase, 1.f);
    const float wave = .5f - .5f * std::cos(tau * cycles);
    return motion.low + (motion.high - motion.low) * wave;
}

// Glow mask UV offset at `seconds`, wrapped to [0, 1) so the sample stays precise.
[[nodiscard]] inline std::array<float, 2> emissive_pan(const EmissiveMotion& motion,
                                                       float seconds) noexcept
{
    if (!motion.pans() || !std::isfinite(seconds)) return {0.f, 0.f};
    const auto wrap = [](float x) { return x - std::floor(x); };
    return {wrap(motion.pan[0] * seconds), wrap(motion.pan[1] * seconds)};
}

// "fresnelGlow" of a material entry: {"color": [r, g, b], "intensity": k, "exponent": e} -> rgb = color x k and the
// exponent; the shader adds rgb x (1 - facing)^e to the glow. Missing or bad data: off, so the look does not change.
struct FresnelGlow {
    std::array<float, 3> rgb{0.f, 0.f, 0.f};
    float exponent = 3.f;
    bool ramp = false; // "ramp": true -> the colour also follows the material's "fresnelRamp" picture along (1 - facing)
    bool on = false;
};
[[nodiscard]] inline FresnelGlow parse_fresnel_glow(const nlohmann::json& material)
{
    FresnelGlow f;
    const auto it = material.find("fresnelGlow");
    if (it == material.end() || !it->is_object()) return f;
    const auto c = it->find("color");
    if (c == it->end() || !c->is_array() || c->size() < 3) return f;
    for (const auto& v : *c) if (!v.is_number()) return f;
    const auto num = [&](const char* k, float d) { const auto v = it->find(k); return v != it->end() && v->is_number() ? v->get<float>() : d; };
    const float k = std::max(0.f, num("intensity", 1.f));
    for (int i = 0; i < 3; ++i) f.rgb[i] = std::max(0.f, (*c)[i].get<float>()) * k;
    f.exponent = std::clamp(num("exponent", 3.f), .01f, 64.f);
    if (const auto r = it->find("ramp"); r != it->end() && r->is_boolean()) f.ramp = r->get<bool>();
    f.on = f.rgb[0] > 0.f || f.rgb[1] > 0.f || f.rgb[2] > 0.f;
    return f;
}

// "env" of a glass "liveSurface": {"tint": [r, g, b]} -> the tint of the glass's own environment picture
// ("glassEnv"); nullopt when the glass has none.
[[nodiscard]] inline std::optional<std::array<float, 3>> parse_glass_env(const nlohmann::json& live)
{
    const auto env = live.find("env");
    if (env == live.end() || !env->is_object()) return std::nullopt;
    std::array<float, 3> t{1.f, 1.f, 1.f};
    if (const auto v = env->find("tint"); v != env->end() && v->is_array() && v->size() >= 3)
        for (int i = 0; i < 3; ++i) if ((*v)[i].is_number()) t[i] = std::max(0.f, (*v)[i].get<float>());
    return t;
}

// "logo" liveSurface: dark glass with a logo on planes inside it (docs/SKINS_VFX.md, logo_glass in shader.inc).
// What drives the Champions 2024 core (liquid_core in shader.inc) from the kills of the round, as the skin's script does:
// one step per three kills up to eight, a ring that runs out for 2.5 s after a kill, and gold from the 24th kill on, which
// spreads within .2 s. The liquid stands still in gold.
struct LiquidCore {
    float steps{};    // 0 to 8
    float pulse{};    // way of the ring ("PulseTime")
    float strength{1};
    float gold{};     // 0 to 1 while it spreads, 2 = done
    float flow{};     // seconds of the liquid
};
[[nodiscard]] inline LiquidCore liquid_core(unsigned kills, float since_kill, float seconds) noexcept
{
    constexpr unsigned gold_kills = 24;
    LiquidCore c;
    c.steps = static_cast<float>(std::min(8u, kills / 3));
    c.flow = seconds;
    const bool fresh = kills > 0 && since_kill >= 0.f && since_kill < 2.5f;
    if (kills > 0) c.pulse = 1.28f;
    if (fresh) {
        c.pulse = since_kill < 1.05f ? .46f * since_kill / 1.05f
            : .46f + (1.28f - .46f) * std::min(1.f, (since_kill - 1.05f) / 1.39f);
        c.strength = 2.f - since_kill / 2.5f;
    }
    if (kills >= gold_kills) {
        c.gold = kills == gold_kills && since_kill >= 0.f && since_kill < .3f
            ? std::clamp((since_kill - .1f) / .2f, 0.f, 1.f) : 2.f;
        if (c.gold > 1.5f) c.flow = 0.f;
    }
    return c;
}

struct LogoGlass {
    std::array<std::array<float, 4>, 8> data{};
    std::array<float, 3> near_color{}, far_color{};
    float flash = 0.f;
    float shards = -1.f; // light of a shard that no kill has lit yet, below 0 without shards
    bool reflection = false;
};
[[nodiscard]] inline std::optional<LogoGlass> parse_logo_glass(const nlohmann::json& live)
{
    LogoGlass g;
    const auto vec = [&](const char* key, auto& to, bool light = false) {
        const auto v = live.find(key);
        if (v == live.end() || !v->is_array() || v->size() < 3) return false;
        for (std::size_t i = 0; i < 3; ++i) {
            if (!(*v)[i].is_number()) return false;
            to[i] = (*v)[i].template get<float>();
            if (light) to[i] = std::max(0.f, to[i]);
        }
        return true;
    };
    const auto num = [&](const char* key, float d) {
        const auto v = live.find(key);
        return v != live.end() && v->is_number() ? v->get<float>() : d;
    };
    if (!vec("at", g.data[0]) || !vec("across", g.data[2]) || !vec("down", g.data[3]) || !vec("normal", g.data[4]) ||
        !vec("inner", g.data[5], true) || !vec("outer", g.data[6], true)) return std::nullopt;
    vec("step", g.data[1]);
    vec("near", g.near_color, true);
    vec("far", g.far_color, true);
    g.reflection = vec("reflection", g.data[7], true);
    if (const auto b = live.find("bothSides"); b != live.end() && b->is_boolean() && b->get<bool>()) g.data[7][3] = 1.f;
    g.data[0][3] = std::max(0.f, num("strength", 1.f));
    g.data[1][3] = std::max(0.f, num("killStrength", g.data[0][3]));
    if (const auto c = live.find("center"); c != live.end() && c->is_array() && c->size() >= 2 &&
        (*c)[0].is_number() && (*c)[1].is_number()) {
        g.data[2][3] = (*c)[0].get<float>();
        g.data[3][3] = (*c)[1].get<float>();
    }
    g.data[4][3] = 1.f / std::max(1e-4f, num("radius", 1.f));
    g.data[5][3] = std::max(0.f, num("hardness", 1.f));
    g.data[6][3] = std::max(0.f, num("outline", 0.f));
    g.flash = std::clamp(num("killSeconds", 0.f), 0.f, 60.f);
    if (live.contains("shards")) g.shards = std::clamp(num("shards", 0.f), 0.f, 1.f);
    return g;
}

}
