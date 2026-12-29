#include "descriptor.hpp"

#include "av/core/skin_state.hpp"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace av::vfx {
namespace {

using nlohmann::json;

template <typename T>
T read(const json& spec, const char* key, T fallback)
{
    return spec.contains(key) ? spec.at(key).get<T>() : fallback;
}

glm::vec3 vec3(const json& spec, const char* key, glm::vec3 fallback)
{
    if (!spec.contains(key)) {
        return fallback;
    }
    const auto v = spec.at(key).get<std::array<float, 3>>();
    return {v[0], v[1], v[2]};
}

glm::vec2 vec2(const json& spec, const char* key, glm::vec2 fallback)
{
    if (!spec.contains(key)) {
        return fallback;
    }
    const auto v = spec.at(key).get<std::array<float, 2>>();
    return {v[0], v[1]};
}

ColorSpec color(const json& spec, std::string_view chroma)
{
    // One value for every chroma, or an object keyed by chroma with an optional "default".
    json value = spec;
    if (spec.is_object() && !spec.contains("rgb") && !spec.contains("lut") &&
        !spec.contains("gradient")) {
        const auto found = spec.find(std::string(chroma));
        if (found != spec.end()) {
            value = *found;
        } else if (spec.contains("default")) {
            value = spec.at("default");
        } else {
            throw std::runtime_error("VFX color has no entry for chroma " + std::string(chroma));
        }
    }
    ColorSpec result;
    if (value.is_array()) {
        const auto v = value.get<std::array<float, 3>>();
        result.rgb = {v[0], v[1], v[2]};
        return result;
    }
    result.rgb = vec3(value, "rgb", glm::vec3{1});
    result.low_rgb = vec3(value, "lowRgb", glm::vec3{0});
    result.lut = read<std::string>(value, "lut", "");
    result.exponent = read(value, "exponent", 1.f);
    result.gradient = read<std::string>(value, "gradient", "");
    result.picture = read<std::string>(value, "picture", "");
    result.ramp_mask = read(value, "rampMask", false);
    result.gradient_scale = read(value, "gradientScale", 1.f);
    result.gradient_offset = read(value, "gradientOffset", 0.f);
    result.gradient_v = read(value, "gradientV", .5f);
    result.glow_intensity = read(value, "glowIntensity", 0.f);
    result.saturation = read(value, "saturation", 0.f);
    result.saturation_multiplier = read(value, "saturationMultiplier", 1.f);
    result.ramp_floor = read(value, "rampFloor", true);
    result.ramp_layer = read(value, "rampLayer", -1);
    result.ramp_along_mesh = read(value, "rampAlongMesh", false);
    result.ramp_age_scroll = read(value, "rampAgeScroll", 0.f);
    return result;
}

std::vector<glm::vec2> curve(const json& spec, const char* key)
{
    std::vector<glm::vec2> result;
    if (!spec.contains(key)) {
        return result;
    }
    for (const auto& point : spec.at(key)) {
        result.emplace_back(point.at(0).get<float>(), point.at(1).get<float>());
    }
    return result;
}

std::vector<glm::vec3> offsets(const json& spec, const char* key)
{
    std::vector<glm::vec3> result;
    if (spec.contains(key)) {
        for (const auto& point : spec.at(key)) {
            result.emplace_back(point.at(0).get<float>(), point.at(1).get<float>(),
                                point.size() > 2 ? point.at(2).get<float>() : 0.f);
        }
    }
    return result;
}

Layer layer(const json& spec)
{
    Layer result;
    result.texture = spec.at("texture").get<std::string>();
    result.scale = vec2(spec, "scale", {1, 1});
    result.offset = vec2(spec, "offset", {0, 0});
    result.scroll = vec2(spec, "scroll", {0, 0});
    result.age_scroll = vec2(spec, "ageScroll", {0, 0});
    result.offset_curve = offsets(spec, "offsetCurve");
    result.offset_curve_v = curve(spec, "offsetCurveV");
    result.rotate = read(spec, "rotate", 0.f);
    result.rotate_rate = read(spec, "rotateRate", 0.f);
    result.power = read(spec, "power", 1.f);
    result.bias = read(spec, "bias", 0.f);
    result.multiply = read(spec, "op", std::string("multiply")) != "add";
    result.clamp = read(spec, "clamp", false);
    result.clip = read(spec, "clip", false);
    result.center = read(spec, "center", true);
    result.second_uv = read(spec, "uvSet", 0) == 1;
    result.srgb = read(spec, "srgb", false);
    result.polar = read(spec, "polar", false);
    result.wave_x = vec3(spec, "waveX", {0, 0, 0});
    result.wave_y = vec3(spec, "waveY", {0, 0, 0});
    return result;
}

Kind kind(const std::string& name)
{
    if (name == "mesh") {
        return Kind::mesh;
    }
    if (name == "sprite") {
        return Kind::sprite;
    }
    if (name == "beam") {
        return Kind::beam;
    }
    if (name == "material") {
        return Kind::material;
    }
    throw std::runtime_error("Unknown VFX effect type: " + name);
}

}

float MaterialEffect::strength(float idle_pulse, float inspect_triangle, float equip_glow) const
{
    const auto inspect = smooth_inspect ? glm::smoothstep(0.f, 1.f, inspect_triangle)
                                        : inspect_triangle;
    return base + idle_gain * idle_pulse + inspect_gain * inspect + equip_gain * equip_glow;
}

float MaterialMotion::inspect_triangle(float progress) const
{
    return progress >= 0 && inspect_window.y > 0
        ? std::max(0.f, 1.f - std::abs(progress - inspect_window.x) / inspect_window.y)
        : 0.f;
}

float MaterialMotion::equip_envelope(float post_equip_seconds) const
{
    if (post_equip_seconds < 0.f || equip_glow.x + equip_glow.y <= 0.f) {
        return 0.f;
    }
    if (post_equip_seconds < equip_glow.x) {
        return equip_glow.x > 0.f
            ? glm::smoothstep(0.f, equip_glow.x, post_equip_seconds)
            : 1.f;
    }
    const float fall_elapsed = post_equip_seconds - equip_glow.x;
    if (equip_glow.y <= 0.f || fall_elapsed >= equip_glow.y) {
        return 0.f;
    }
    return 1.f - glm::smoothstep(0.f, equip_glow.y, fall_elapsed);
}

std::optional<SkinEntry> find_skin(const json& registry, std::string_view id)
{
    for (const auto& skin : registry.at("skins")) {
        for (const auto& variant : skin.at("variants")) {
            if (variant.at("id").get<std::string>() == id) {
                return SkinEntry{skin.at("family"), variant.at("chroma"), skin.value("vfx", ""),
                                 skin.value("state", json()), skin.value("finisher", json())};
            }
        }
    }
    return std::nullopt;
}

std::vector<bool> shot_starts(std::span<const Effect> effects, float at, float meter_before, float meter_after,
                              std::vector<float>& last)
{
    std::vector<bool> starts(effects.size(), true);
    const auto before = last; // effects of one timer start together
    for (std::size_t i = 0; i < effects.size(); ++i) {
        const auto& rule = effects[i].shot_rule;
        if (!rule.on) continue;
        if (last.size() <= rule.timer) last.resize(rule.timer + 1, -1e9f);
        // A clock that went back is a new round.
        const float since = rule.timer < before.size() ? at - before[rule.timer] : 1e9f;
        starts[i] = rule.allows(meter_before, meter_after) && (since < 0.f || since >= rule.cooldown);
        if (starts[i]) last[rule.timer] = at;
    }
    return starts;
}

bool shot_matches(const Effect& effect, bool heavy, unsigned swing)
{
    if (heavy) return effect.on_heavy_fire || (effect.on_fire && !effect.primary_only);
    return effect.on_fire && (!effect.swings || (swing < 32u && (effect.swings >> swing & 1u)));
}

int find_effect_bone(std::span<const std::string> names, std::string_view bone)
{
    const auto find = [&](std::string_view name) -> int {
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (names[i] == name) {
                return static_cast<int>(i);
            }
        }
        return -1;
    };
    if (const int index = find(bone); index >= 0) {
        return index;
    }
    // The end of a fitted silencer: Frame::muzzle_tip moves the plain muzzle bone there.
    if (bone == "MuzzlePoint_Silencer") bone = "Muzzle";
    // Muzzle effects ride the animated Muzzle bone; some rigs only carry MuzzlePoint.
    if (bone == "Muzzle") {
        if (const int index = find(bone); index >= 0) return index;
        return find("MuzzlePoint");
    }
    if (bone == "CameraSocket") {
        return find("Camera");
    }
    if (bone == "L_Palm_VFX") {
        const int fold = find("L_Palm_Fold");
        return fold >= 0 ? fold : find("L_Hand");
    }
    return -1;
}

// A sight's frame that never dies in the game was written with the length of the draw, 1.6 s, and went out while still aiming.
void let_sights_stay(std::span<Effect> effects)
{
    constexpr float draw_length = 1.6f;
    for (auto& effect : effects) {
        if (!effect.on_ads || !effect.game_shader.is_object() || !effect.particles || effect.particles->period > 0.f) continue;
        auto& life = effect.particles->life;
        if (std::abs(life.x - draw_length) < 1e-4f && std::abs(life.y - draw_length) < 1e-4f) life = {lasting_life, lasting_life};
    }
}

void bridge_gaps(std::span<Effect> effects)
{
    constexpr float longest_gap = .06f;
    const auto shader = [](const Effect& effect) {
        return effect.game_shader.is_object() ? effect.game_shader.value("ps", std::string{}) : std::string{};
    };
    for (auto& opening : effects) {
        if (!opening.on_ads || opening.mesh.empty() || !opening.particles || opening.particles->births.size() != 1 ||
            opening.particles->period > 0.f || opening.particles->life.x != opening.particles->life.y) continue;
        const float end = opening.particles->births[0] + opening.particles->life.x;
        for (const auto& next : effects) {
            if (&next == &opening || !next.on_ads || !next.particles || next.mesh != opening.mesh ||
                shader(next) != shader(opening) || next.particles->life.x <= opening.particles->life.x) continue;
            const float gap = next.particles->births[0] - end;
            if (gap > 0.f && gap <= longest_gap) opening.particles->hold = (std::max)(opening.particles->hold, gap);
        }
    }
}

Descriptor parse_descriptor(const json& source, std::string_view chroma)
{
    // A "finisher" block's effects play on the finisher event (docs/SKINS_VFX.md).
    json merged;
    const bool has_finisher = source.is_object() && source.contains("finisher") &&
        source.at("finisher").is_object() && source.at("finisher").contains("effects");
    if (has_finisher) {
        merged = source;
        av::skin_state::merge_finisher_effects(merged);
    }
    const json& document = has_finisher ? merged : source;
    Descriptor result;
    result.skin = document.at("skin").get<std::string>();
    result.idle_bones = read(document, "idleBones", std::vector<std::string>{});
    if (document.contains("materialMotion")) {
        const auto& motion = document.at("materialMotion");
        result.material_motion = {vec2(motion, "rise", {0, 0}), vec2(motion, "fall", {0, 0}),
            vec2(motion, "amplitude", {0, 0}), vec2(motion, "gap", {0, 0}),
            vec2(motion, "inspectWindow", {0, 0}), vec2(motion, "equipGlow", {0, 0})};
    }
    result.own_muzzle = read(document, "ownMuzzle", false);
    if (document.contains("tracer")) {
        const auto& tracer = document.at("tracer");
        result.tracer = TracerColor{vec3(tracer, "from", {15, 3, .3f}), vec3(tracer, "to", {1, 1, 1}),
                                    std::clamp(read(tracer, "halfWidth", .02f), .002f, .1f)};
    }
    if (document.contains("bloom")) {
        const auto& bloom = document.at("bloom");
        result.bloom = {read(bloom, "threshold", 1.f), read(bloom, "strength", .4f),
                        read(bloom, "smoothness", .1f), read(bloom, "size", .4f)};
        result.bloom_pass = read(bloom, "pass", false);
    }
    // Packs from before the field: only effects read from the game's files have particle emitters.
    const auto& all = document.at("effects");
    result.film = read(document, "film", std::ranges::any_of(all, [](const json& effect) {
        return effect.is_object() && effect.contains("particles");
    }));
    result.exposure = std::clamp(read(document, "exposure", 1.f), .01f, 10.f);
    // The levels block names which effects each level enables. Level "vfx" is the full set.
    const auto& levels = document.at("levels");
    const auto enabled = levels.at("vfx").get<std::vector<std::string>>();
    for (const auto& name : enabled) {
        json spec = document.at("effects").at(name);
        // "chroma": { "<key>": { fields } } overrides any field of the effect for that chroma.
        if (spec.contains("chroma")) {
            const auto overrides = spec.at("chroma");
            spec.erase("chroma");
            const auto found = overrides.find(std::string(chroma));
            if (found != overrides.end()) {
                spec.merge_patch(*found);
            }
        }
        Effect effect;
        effect.name = name;
        effect.kind = kind(spec.at("type").get<std::string>());
        if (effect.kind == Kind::material) {
            effect.material = {spec.at("group").get<std::string>(), read(spec, "base", 0.f),
                read(spec, "idleGain", 0.f), read(spec, "inspectGain", 0.f),
                read(spec, "equipGain", 0.f), read(spec, "smoothInspect", false)};
            result.effects.push_back(std::move(effect));
            continue;
        }
        effect.bone = spec.at("bone").get<std::string>();
        effect.mesh = read<std::string>(spec, "mesh", "");
        effect.location = vec3(spec, "location", {0, 0, 0});
        effect.rotation = vec3(spec, "rotation", {0, 0, 0});
        effect.size = vec3(spec, "size", {1, 1, 1});
        if (spec.contains("matrix")) {
            const auto rows = spec.at("matrix").get<std::array<std::array<float, 4>, 4>>();
            glm::mat4 matrix{1};
            for (int row = 0; row < 4; ++row) {
                for (int col = 0; col < 4; ++col) matrix[col][row] = rows[row][col];
            }
            effect.matrix = matrix;
        }
        effect.alpha = read(spec, "alpha", 1.f);
        effect.additive = read(spec, "additive", false);
        effect.fade_with_life = read(spec, "fadeWithLife", true);
        effect.pulse = vec3(spec, "pulse", {0, 0, 0});
        effect.ribbon = vec2(spec, "ribbon", {0, 0});
        effect.mote_loop = read(spec, "moteLoop", 0.f);
        effect.mote_offset = vec3(spec, "moteOffset", {0, 0, 0});
        effect.scale_curve = curve(spec, "scaleCurve");
        effect.texture_emission = read(spec, "textureEmission", false);
        effect.game_shader = spec.value("gameShader", json{});
        effect.dynamic = spec.value("dynamic", std::vector<std::array<float, 5>>{});
        for (const auto& item : spec.value("layers", json::array())) {
            effect.layers.push_back(layer(item));
        }
        if (spec.contains("distort")) {
            const auto& distort = spec.at("distort");
            effect.distort.texture = read<std::string>(distort, "texture", "");
            effect.distort.scale = vec2(distort, "scale", {1, 1});
            effect.distort.scroll = vec2(distort, "scroll", {0, 0});
            effect.distort.strength = read(distort, "strength", 0.f);
            effect.distort.srgb = read(distort, "srgb", false);
        }
        if (spec.contains("flow")) {
            const auto& flow = spec.at("flow");
            effect.flow = {layer(flow), vec3(flow, "white", {0, 0, 0}), read(flow, "width", 4.f),
                           read(flow, "strength", 1.f), read(flow, "opacity", 1.f)};
        }
        if (spec.contains("flame")) {
            const auto& flame = spec.at("flame");
            effect.flame = {layer(flame), (std::max)(read(flame, "power", 1.f), .05f),
                            read(flame, "height", 1.f), read(flame, "bias", 0.f), {0, 1}, {}};
            if (flame.contains("cut")) {
                effect.flame.cut = {flame.at("cut").at(0).get<float>(), flame.at("cut").at(1).get<float>()};
            }
            for (const auto& key : flame.value("curve", json::array())) {
                effect.flame.curve.push_back({key.at(0).get<float>(), key.at(1).get<float>(), key.at(2).get<float>()});
            }
        }
        if (spec.contains("erode")) {
            const auto& erode = spec.at("erode");
            effect.erode = {layer(erode), (std::max)(read(erode, "hardness", 4.f), .1f),
                            curve(erode, "curve"), vec3(erode, "edge", {0, 0, 0}),
                            read(erode, "edgeWidth", 0.f)};
        }
        if (spec.contains("rim")) {
            const auto& rim = spec.at("rim");
            effect.rim = {vec3(rim, "color", {0, 0, 0}), read(rim, "power", 2.f)};
        }
        const auto edge = [&](const char* key) {
            const auto v = spec.value(key, std::array<float, 4>{});
            return glm::vec4{v[0], v[1], v[2], v[3]};
        };
        effect.edge_u = edge("edgeU");
        effect.edge_v = edge("edgeV");
        effect.soft_fade = read(spec, "softFade", 0.f);
        effect.light = read(spec, "light", false);
        effect.after_shots = read(spec, "afterShots", 0u);
        effect.before_shots = read(spec, "beforeShots", 0u);
        effect.latest_shot = read(spec, "latestShot", false);
        if (spec.contains("trail")) {
            const auto& trail = spec.at("trail");
            effect.trail = {std::clamp(read(trail, "rate", 0.f), 0.f, 200.f), (std::max)(read(trail, "tile", 100.f), 1.f),
                            (std::max)(read(trail, "stop", 0.f), 0.f)};
        }
        if (spec.contains("shotRule")) {
            const auto& rule = spec.at("shotRule");
            const auto value = read<std::string>(rule, "meter", "before");
            if (value != "before" && value != "after") throw std::runtime_error("VFX shotRule meter must be before or after");
            auto& out = effect.shot_rule;
            out.on = true;
            out.after = value == "after";
            out.above_open = rule.contains("gt");
            out.below_open = rule.contains("lt");
            out.above = read(rule, out.above_open ? "gt" : "gte", -1e9f);
            out.below = read(rule, out.below_open ? "lt" : "lte", 1e9f);
            out.cooldown = read(rule, "cooldown", 0.f);
            out.timer = (std::min)(read(rule, "timer", 0u), 63u);
        }
        effect.pick = vec3(spec, "pick", {0, 0, 0});
        effect.fresnel = vec2(spec, "fresnel", {0, 1});
        effect.fresnel_schlick = read(spec, "fresnelSchlick", false);
        effect.gradient = vec2(spec, "gradient", {0, 1});
        effect.cull = read<std::string>(spec, "cull", "");
        effect.vertex_color = read(spec, "vertexColor", false);
        if (!effect.cull.empty() && effect.cull != "back" && effect.cull != "front") {
            throw std::runtime_error("VFX cull must be back or front");
        }
        if (spec.contains("radial")) {
            const auto& radial = spec.at("radial");
            effect.radial = {read(radial, "radius", 0.f), read(radial, "density", 1.f),
                             read(radial, "noiseRadius", 0.f), read(radial, "noiseDensity", 1.f)};
            effect.radial_shape = {read(radial, "mult", 1.f), read(radial, "power", 1.f)};
        }
        if (spec.contains("blades")) {
            const auto& blades = spec.at("blades");
            effect.blades = {read(blades, "inner", 0.f), read(blades, "outer", 0.f),
                             read(blades, "count", 4.f), read(blades, "depth", 0.f)};
            effect.blade_base = read(blades, "base", 1.f);
        }
        if (spec.contains("turbine")) {
            const auto& turbine = spec.at("turbine");
            effect.turbine.enabled = true;
            effect.turbine.blade_power = read(turbine, "bladePower", 1.f);
            effect.turbine.blade_add = read(turbine, "bladeAdd", 0.f);
            effect.turbine.blade_mult = read(turbine, "bladeMult", 1.f);
            effect.turbine.additive_power = read(turbine, "additivePower", 10.f);
            effect.turbine.additive_mult = read(turbine, "additiveMult", 5.f);
            effect.turbine.gradient_power = read(turbine, "gradientPower", 1.f);
            effect.turbine.gradient_mult = read(turbine, "gradientMult", 2.f);
            effect.turbine.add = read(turbine, "add", 0.f);
            effect.turbine.sub_power = read(turbine, "subPower", 50.f);
            effect.turbine.sub_mult = read(turbine, "subMult", 1.f);
            effect.turbine.square = read(turbine, "square", false);
        }
        effect.color = color(spec.at("color"), chroma);
        if (effect.color.ramp_layer < -1 || effect.color.ramp_layer >= 3 ||
            effect.color.ramp_layer >= static_cast<int>(effect.layers.size())) {
            throw std::runtime_error("VFX ramp layer must refer to one of the first three layers");
        }
        for (const auto& event : spec.at("on")) {
            const auto text = event.get<std::string>();
            effect.on_idle |= text == "idle";
            effect.on_fire |= text == "fire";
            effect.on_heavy_fire |= text == "heavyFire" || text == "heavy";
            // "fire2" is the second light attack of a melee combo.
            if (text.size() == 5 && text.starts_with("fire") && text[4] >= '1' && text[4] <= '9') {
                effect.on_fire = true;
                effect.swings |= 1u << (text[4] - '1');
            }
            effect.on_ads |= text == "ads";
            effect.on_equip |= text == "equip";
            effect.on_reload |= text == "reload";
            effect.on_inspect |= text == "inspect";
            effect.on_finisher |= text == "finisher";
            effect.on_kill |= text == "kill";
        }
        effect.primary_only = read(spec, "primaryOnly", effect.swings != 0);
        effect.no_depth = read(spec, "noDepth", false);
        effect.sky = read(spec, "sky", false);
        effect.ground = read(spec, "ground", false);
        effect.arms = read(spec, "arms", false);
        effect.lifetime = read(spec, "lifetime", 0.f);
        effect.delay = read(spec, "delay", 0.f);
        effect.dissolve = curve(spec, "dissolve");
        if (spec.contains("fade")) {
            const auto& fade = spec.at("fade");
            effect.fade_in = vec2(fade, "in", {0, 0});
            effect.fade_out = vec2(fade, "out", {0, 0});
        }
        effect.extent = vec2(spec, "extent", {1, 1});
        effect.pivot = read(spec, "pivot", 0.f);
        effect.picture_turn = read(spec, "pictureTurn", 0.f);
        effect.axis = read<std::string>(spec, "axis", "");
        effect.jitter = read(spec, "jitter", 0.f);
        effect.flipbook = vec2(spec, "flipbook", {0, 0});
        if (spec.contains("particles")) effect.particles = parse_particles(spec.at("particles"), name);
        for (const auto& item : spec.value("states", json::array())) {
            const auto text = item.get<std::string>();
            effect.states |= text == "idle" ? state::idle : text == "fire" ? state::fire
                : text == "equip" ? state::equip : text == "reload" ? state::reload
                : text == "inspect" ? state::inspect : text == "ads" ? state::ads : 0u;
        }
        result.effects.push_back(std::move(effect));
    }
    let_sights_stay(result.effects);
    bridge_gaps(result.effects);
    return result;
}

glm::quat unreal_rotator(float roll, float pitch, float yaw)
{
    // Port of Unreal's FRotator::Quaternion(), the same math as PreludeChaos-Work's uefx.ue_rotator.
    const auto half = [](float degrees) { return glm::radians(degrees) * .5f; };
    const float sr = std::sin(half(roll)), cr = std::cos(half(roll));
    const float sp = std::sin(half(pitch)), cp = std::cos(half(pitch));
    const float sy = std::sin(half(yaw)), cy = std::cos(half(yaw));
    return {cr * cp * cy + sr * sp * sy,           // w
            cr * sp * sy - sr * cp * cy,           // x
            -cr * sp * cy - sr * cp * sy,          // y
            cr * cp * sy - sr * sp * cy};          // z
}

glm::mat4 local_matrix(const Effect& effect)
{
    if (effect.matrix) return *effect.matrix;
    const glm::mat3 mirror{1, 0, 0, 0, -1, 0, 0, 0, 1};
    const auto rotation = glm::mat3_cast(unreal_rotator(effect.rotation.x, effect.rotation.y,
                                                         effect.rotation.z));
    glm::mat4 result{mirror * rotation * mirror};
    result = result * glm::scale(glm::mat4{1}, effect.size);
    result[3] = glm::vec4{mirror * effect.location, 1};
    return result;
}

PackedMesh read_mesh(const nlohmann::json& table, std::span<const std::byte> bytes,
                     std::string_view name)
{
    const auto& spec = table.at("meshes").at(std::string(name));
    const auto count = spec.at("verts").get<std::size_t>();
    const auto triangles = spec.at("tris").get<std::size_t>();
    const bool color = spec.value("color", false);
    const bool has_uv1 = spec.value("uv1", false);
    const auto range = table.at("offsets").at(std::string(name) + ".mesh")
                           .get<std::array<std::size_t, 2>>();
    // Positions, normals and uvs are float32; optional RGBA8 vertex color and float32 UV1 follow,
    // then 16 bit indices.
    const std::size_t color_bytes = color ? 4 : 0;
    const std::size_t stride = 32 + color_bytes + (has_uv1 ? 8 : 0);
    const bool more = spec.value("more", false); // the third and fourth set, behind the indices
    if (count > 65535 || range[0] > bytes.size() || range[1] > bytes.size() - range[0] ||
        range[1] < count * stride + triangles * 6 + (more ? count * 16 : 0)) {
        throw std::runtime_error("Invalid VFX mesh data: " + std::string(name));
    }
    const auto* base = bytes.data() + range[0];
    std::vector<glm::vec3> positions(count);
    std::vector<glm::vec3> normals(count);
    std::vector<glm::vec2> uvs(count);
    std::vector<glm::vec2> uv1s(has_uv1 ? count : 0);
    std::memcpy(positions.data(), base, count * 12);
    std::memcpy(normals.data(), base + count * 12, count * 12);
    std::memcpy(uvs.data(), base + count * 24, count * 8);
    if (has_uv1) {
        std::memcpy(uv1s.data(), base + count * (32 + color_bytes), count * 8);
    }
    PackedMesh result;
    result.vertices.resize(count);
    result.indices.resize(triangles * 3);
    std::memcpy(result.indices.data(), base + count * stride, triangles * 6);
    glm::vec3 min_p = positions.empty() ? glm::vec3{0} : positions[0];
    glm::vec3 max_p = min_p;
    for (std::size_t i = 0; i < count; ++i) {
        auto& vertex = result.vertices[i];
        vertex.position = positions[i];
        vertex.normal = normals[i];
        vertex.uv = uvs[i];
        vertex.uv1 = has_uv1 ? uv1s[i] : uvs[i];
        vertex.uv2 = vertex.uv3 = vertex.uv1;
        if (more) {
            std::array<glm::vec2, 2> sets;
            std::memcpy(sets.data(), base + count * stride + triangles * 6 + i * 16, 16);
            vertex.uv2 = sets[0];
            vertex.uv3 = sets[1];
        }
        if (color) {
            const auto* rgba = reinterpret_cast<const unsigned char*>(base + count * 32 + i * 4);
            vertex.color = {rgba[0] / 255.f, rgba[1] / 255.f, rgba[2] / 255.f, rgba[3] / 255.f};
        }
        min_p = (glm::min)(min_p, positions[i]);
        max_p = (glm::max)(max_p, positions[i]);
    }
    result.bounds_min = min_p;
    result.bounds_span = (glm::max)(max_p - min_p, glm::vec3{1e-5f});
    return result;
}

}
