#include "kayo_face.hpp"
#include "vfx/descriptor.hpp"

#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <string_view>

namespace av::agents {
namespace {

std::optional<std::filesystem::path> resolve_data_file(
    const std::filesystem::path& start, const std::filesystem::path& relative)
{
    namespace fs = std::filesystem;
    for (auto dir = start; !dir.empty(); dir = dir.parent_path()) {
        const auto direct = dir / relative;
        if (fs::is_regular_file(direct)) {
            return direct;
        }
        if (const auto layered = FileLayers::from_content(dir).resolve(relative)) {
            return layered;
        }
        if (dir == dir.root_path()) {
            break;
        }
    }
    return std::nullopt;
}

glm::vec3 read_vec3(const nlohmann::json& obj, std::string_view key)
{
    const auto arr = obj.at(key).get<std::array<float, 3>>();
    return {arr[0], arr[1], arr[2]};
}

FaceStateSpec read_state_spec(const nlohmann::json& entry)
{
    FaceStateSpec spec;
    spec.start_frame = entry.at("startFrame").get<unsigned>();
    spec.frame_count = std::max(1u, entry.at("frameCount").get<unsigned>());
    spec.fps = std::max(0.f, entry.at("fps").get<float>());
    spec.loop = entry.at("loop").get<bool>();
    spec.hold_seconds = std::max(0.f, entry.value("holdSeconds", 0.f));
    spec.glitch_min = std::max(0.f, entry.value("glitchMin", 0.f));
    spec.glitch_max = std::max(spec.glitch_min, entry.value("glitchMax", 0.f));
    spec.atlas_path = entry.value("atlas", std::string{});
    spec.columns = entry.value("columns", 0u);
    spec.rows = entry.value("rows", 0u);
    spec.visible = entry.value("visible", true);
    spec.pixel_blue = entry.value("pixelBlue", 0.f);
    if (entry.contains("colorA")) {
        spec.color_a = read_vec3(entry, "colorA");
        spec.color_b = read_vec3(entry, "colorB");
    }
    return spec;
}

std::uint32_t hash_u32(std::uint32_t x) noexcept
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

float hash_unit(std::uint32_t seed) noexcept
{
    return float(hash_u32(seed) & 0x00ffffffu) / float(0x01000000u);
}

}

std::optional<std::filesystem::path> find_kayo_face_file(const std::filesystem::path& start)
{
    return resolve_data_file(start, std::filesystem::path("data") / "render" / "agents" / "kayo-face.json");
}

std::optional<std::filesystem::path> find_kayo_face_atlas(
    const std::filesystem::path& start, const std::string& relative_path)
{
    return resolve_data_file(start, std::filesystem::path(relative_path));
}

KayoFaceConfig load_kayo_face_config(const std::filesystem::path& root)
{
    const auto file = find_kayo_face_file(root);
    if (!file) {
        throw std::runtime_error("Missing data/render/agents/kayo-face.json");
    }
    return read_kayo_face_config(*file);
}

KayoFaceConfig read_kayo_face_config(const std::filesystem::path& file)
{
    const auto doc = read_json(file);
    KayoFaceConfig config;
    config.atlas_path = doc.value("atlas", std::string{});
    config.mesh_path = doc.value("mesh", std::string{});
    config.pixel_mask_path = doc.value("pixelMask", std::string{});
    config.columns = std::max(1u, doc.value("columns", 1u));
    config.rows = std::max(1u, doc.value("rows", 1u));
    config.local_offset = read_vec3(doc, "localOffset");
    config.local_rotation_deg = read_vec3(doc, "localRotationDeg");
    config.emissive_gain = std::max(0.f, doc.value("emissiveGain", 1.6f));
    config.glitch_hz = std::max(0.1f, doc.value("glitchHz", 10.f));
    config.glitch_uv_scale = std::max(0.f, doc.value("glitchUvScale", 0.015f));

    const auto& states = doc.at("states");
    config.states[static_cast<std::size_t>(FaceState::idle)] = read_state_spec(states.at("idle"));
    config.states[static_cast<std::size_t>(FaceState::fire)] = read_state_spec(states.at("fire"));
    config.states[static_cast<std::size_t>(FaceState::ads)] = read_state_spec(states.at("ads"));
    config.states[static_cast<std::size_t>(FaceState::hit_react)] = read_state_spec(states.at("hit_react"));
    config.states[static_cast<std::size_t>(FaceState::death)] = read_state_spec(states.at("death"));
    config.has_ads_fire = states.contains("ads_fire");
    if (config.has_ads_fire) {
        config.states[static_cast<std::size_t>(FaceState::ads_fire)] = read_state_spec(states.at("ads_fire"));
    } else {
        config.states[static_cast<std::size_t>(FaceState::ads_fire)].visible = false;
    }

    for (auto& spec : config.states) {
        if (!spec.visible) {
            continue;
        }
        if (spec.atlas_path.empty()) {
            spec.atlas_path = config.atlas_path;
        }
        spec.columns = spec.columns ? spec.columns : config.columns;
        spec.rows = spec.rows ? spec.rows : config.rows;
        const auto total_cells = std::uint64_t(spec.columns) * spec.rows;
        if (spec.atlas_path.empty() || std::uint64_t(spec.start_frame) + spec.frame_count > total_cells) {
            throw std::runtime_error("kayo-face.json state frame range exceeds atlas grid");
        }
    }
    return config;
}

FaceState step_face_state(FaceRuntime& runtime, const KayoFaceConfig& config,
                          double seconds, std::uint64_t born, bool ads,
                          bool firing, bool hit, bool dead) noexcept
{
    if (!runtime.initialized || runtime.born != born) {
        runtime = FaceRuntime{};
        runtime.born = born;
        runtime.initialized = true;
        runtime.state_start = seconds;
    }

    FaceState next = FaceState::idle;
    if (dead) {
        next = FaceState::death;
    } else {
        if (hit && !runtime.was_hit) {
            runtime.hit_until = seconds + config.state(FaceState::hit_react).hold_seconds;
        }
        runtime.was_hit = hit;

        if (firing) {
            runtime.fire_until = seconds + config.state(FaceState::fire).hold_seconds;
        }
        runtime.was_firing = firing;

        if (seconds < runtime.hit_until) {
            next = FaceState::hit_react;
        } else if (seconds < runtime.fire_until) {
            next = ads && config.has_ads_fire ? FaceState::ads_fire : FaceState::fire;
        } else if (ads) {
            next = FaceState::ads;
        } else {
            next = FaceState::idle;
        }
    }

    if (next != runtime.state) {
        runtime.state = next;
        runtime.state_start = seconds;
    }
    return runtime.state;
}

unsigned face_frame_index(const FaceStateSpec& spec, double state_elapsed) noexcept
{
    if (spec.frame_count <= 1 || spec.fps <= 0.f) {
        return spec.start_frame;
    }
    const double clamped = std::max(0.0, state_elapsed);
    const unsigned step = static_cast<unsigned>(std::floor(clamped * spec.fps));
    const unsigned offset = spec.loop
        ? (step % spec.frame_count)
        : std::min(step, spec.frame_count - 1);
    return spec.start_frame + offset;
}

glm::vec2 face_frame_uv(unsigned frame, unsigned columns, unsigned rows) noexcept
{
    const unsigned cols = std::max(1u, columns);
    const unsigned rws = std::max(1u, rows);
    const unsigned col = frame % cols;
    const unsigned row = frame / cols;
    return {float(col) / float(cols), float(row) / float(rws)};
}

glm::vec2 face_glitch_uv(const FaceStateSpec& spec, float glitch_hz,
                         float glitch_uv_scale, double seconds,
                         unsigned actor_id) noexcept
{
    if (spec.glitch_max <= 0.f || glitch_uv_scale <= 0.f || glitch_hz <= 0.f) {
        return {};
    }
    const double clamped = std::max(0.0, seconds);
    const auto bucket = static_cast<std::uint32_t>(std::floor(clamped * glitch_hz));
    const std::uint32_t seed = bucket ^ (actor_id * 0x9e3779b9u);
    const float intensity = std::lerp(spec.glitch_min, spec.glitch_max, hash_unit(seed));
    const float dir_u = hash_unit(seed + 1u) * 2.f - 1.f;
    const float dir_v = hash_unit(seed + 2u) * 2.f - 1.f;
    const float jitter = intensity * glitch_uv_scale;
    return {dir_u * jitter, dir_v * jitter};
}

glm::mat4 face_local_transform(const KayoFaceConfig& config) noexcept
{
    if (!config.mesh_path.empty()) {
        vfx::Effect effect;
        effect.location = config.local_offset;
        effect.rotation = config.local_rotation_deg;
        return vfx::local_matrix(effect);
    }
    glm::mat4 m(1.f);
    m = glm::translate(m, config.local_offset);
    m = glm::rotate(m, glm::radians(config.local_rotation_deg.z), glm::vec3(0, 0, 1));
    m = glm::rotate(m, glm::radians(config.local_rotation_deg.y), glm::vec3(0, 1, 0));
    m = glm::rotate(m, glm::radians(config.local_rotation_deg.x), glm::vec3(1, 0, 0));
    return m;
}

bool face_vfx_enabled(bool instance_flag) noexcept
{
    if (!instance_flag) {
        return false;
    }
    if (const auto* env = std::getenv("agents.face_vfx")) {
        const std::string_view value(env);
        if (value == "0" || value == "false" || value == "off") {
            return false;
        }
    }
    return true;
}

}
