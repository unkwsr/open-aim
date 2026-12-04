#include "kayo_face.hpp"

#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"
#include "av/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <queue>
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

glm::vec2 read_vec2(const nlohmann::json& obj, std::string_view key)
{
    const auto arr = obj.at(key).get<std::array<float, 2>>();
    return {arr[0], arr[1]};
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
    const auto doc = read_json(*file);
    KayoFaceConfig config;
    config.atlas_path = doc.at("atlas").get<std::string>();
    config.columns = std::max(1u, doc.at("columns").get<unsigned>());
    config.rows = std::max(1u, doc.at("rows").get<unsigned>());
    config.visor_uv_seed = read_vec2(doc, "visorUvSeed");
    config.visor_triangles = std::max(1u, doc.at("visorTriangles").get<unsigned>());
    config.visor_vertices = std::max(1u, doc.at("visorVertices").get<unsigned>());
    config.sphere_center = read_vec3(doc, "sphereCenter");
    config.sphere_radius = std::max(0.01f, doc.at("sphereRadius").get<float>());
    config.face_arc = read_vec2(doc, "faceArc");
    if (config.face_arc.x <= 0.f || config.face_arc.y <= 0.f) {
        throw std::runtime_error("kayo-face.json faceArc must be positive");
    }
    config.face_center = read_vec2(doc, "faceCenter");
    config.emissive_gain = std::max(0.f, doc.value("emissiveGain", 1.6f));
    config.glitch_hz = std::max(0.1f, doc.value("glitchHz", 10.f));
    config.glitch_uv_scale = std::max(0.f, doc.value("glitchUvScale", 0.015f));

    const auto& states = doc.at("states");
    config.states[static_cast<std::size_t>(FaceState::idle)] = read_state_spec(states.at("idle"));
    config.states[static_cast<std::size_t>(FaceState::fire)] = read_state_spec(states.at("fire"));
    config.states[static_cast<std::size_t>(FaceState::ads)] = read_state_spec(states.at("ads"));
    config.states[static_cast<std::size_t>(FaceState::hit_react)] = read_state_spec(states.at("hit_react"));
    config.states[static_cast<std::size_t>(FaceState::death)] = read_state_spec(states.at("death"));

    const unsigned total_cells = config.columns * config.rows;
    for (const auto& spec : config.states) {
        if (spec.start_frame + spec.frame_count > total_cells) {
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
            next = FaceState::fire;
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

std::optional<VisorFace> build_visor_face(
    const Mesh& mesh, unsigned head_bone, const KayoFaceConfig& config)
{
    if (mesh.vertices.empty() || mesh.indices.size() < 3 || mesh.indices.size() % 3 != 0 ||
        head_bone >= mesh.inverse_bind.size() || config.face_arc.x <= 0.f ||
        config.face_arc.y <= 0.f) {
        av::log(av::LogLevel::warning, "kayo.pack visor island skipped: invalid mesh or config");
        return std::nullopt;
    }
    const auto head_weight = [head_bone](const Vertex& v) noexcept {
        float total = 0.f;
        for (std::size_t k = 0; k < 4; ++k) {
            if (v.joints[k] == head_bone) {
                total += v.weights[k];
            }
        }
        return total;
    };
    const auto tri_count = static_cast<unsigned>(mesh.indices.size() / 3);
    const auto tri_is_head = [&](unsigned t) noexcept {
        for (unsigned k = 0; k < 3; ++k) {
            const auto idx = mesh.indices[t * 3 + k];
            if (idx >= mesh.vertices.size() || head_weight(mesh.vertices[idx]) < 0.99f) {
                return false;
            }
        }
        return true;
    };

    unsigned seed_tri = tri_count;
    float best_dist2 = std::numeric_limits<float>::infinity();
    for (unsigned t = 0; t < tri_count; ++t) {
        const auto i0 = mesh.indices[t * 3 + 0];
        const auto i1 = mesh.indices[t * 3 + 1];
        const auto i2 = mesh.indices[t * 3 + 2];
        if (i0 >= mesh.vertices.size() || i1 >= mesh.vertices.size() ||
            i2 >= mesh.vertices.size()) {
            continue;
        }
        const glm::vec2 centroid =
            (mesh.vertices[i0].uv + mesh.vertices[i1].uv + mesh.vertices[i2].uv) / 3.f;
        const glm::vec2 delta = centroid - config.visor_uv_seed;
        const float d2 = delta.x * delta.x + delta.y * delta.y;
        if (d2 < best_dist2) {
            best_dist2 = d2;
            seed_tri = t;
        }
    }
    if (seed_tri >= tri_count || !tri_is_head(seed_tri)) {
        av::log(av::LogLevel::warning,
                "kayo.pack visor island skipped: seed triangle lacks Head bone weight");
        return std::nullopt;
    }

    std::vector<std::vector<unsigned>> vert_tris(mesh.vertices.size());
    for (unsigned t = 0; t < tri_count; ++t) {
        for (unsigned k = 0; k < 3; ++k) {
            const auto idx = mesh.indices[t * 3 + k];
            if (idx < mesh.vertices.size()) {
                vert_tris[idx].push_back(t);
            }
        }
    }

    std::vector<std::uint8_t> visited(tri_count, 0);
    std::queue<unsigned> pending;
    visited[seed_tri] = 1;
    pending.push(seed_tri);
    unsigned accepted_tris = 0;
    while (!pending.empty()) {
        const unsigned t = pending.front();
        pending.pop();
        ++accepted_tris;
        for (unsigned k = 0; k < 3; ++k) {
            const auto idx = mesh.indices[t * 3 + k];
            for (const unsigned neighbor : vert_tris[idx]) {
                if (!visited[neighbor] && tri_is_head(neighbor)) {
                    visited[neighbor] = 1;
                    pending.push(neighbor);
                }
            }
        }
    }

    VisorFace result;
    result.indices.reserve(static_cast<std::size_t>(accepted_tris) * 3);
    std::vector<int> remap(mesh.vertices.size(), -1);
    for (unsigned t = 0; t < tri_count; ++t) {
        if (!visited[t]) {
            continue;
        }
        for (unsigned k = 0; k < 3; ++k) {
            const auto orig = mesh.indices[t * 3 + k];
            int mapped = remap[orig];
            if (mapped < 0) {
                mapped = static_cast<int>(result.vertices.size());
                remap[orig] = mapped;
                Vertex v = mesh.vertices[orig];
                const glm::vec3 p =
                    glm::vec3(mesh.inverse_bind[head_bone] * glm::vec4(v.position, 1.f));
                const glm::vec3 d = p - config.sphere_center;
                const float theta = std::atan2(d.x, d.z);
                const float phi = std::atan2(d.y, d.z);
                v.uv.x = (theta * config.sphere_radius - config.face_center.x) / config.face_arc.x +
                         0.5f;
                v.uv.y = (phi * config.sphere_radius - config.face_center.y) / config.face_arc.y +
                         0.5f;
                result.vertices.push_back(v);
            }
            result.indices.push_back(static_cast<std::uint16_t>(mapped));
        }
    }

    if (accepted_tris != config.visor_triangles || result.vertices.size() != config.visor_vertices) {
        av::log(av::LogLevel::warning,
                "kayo.pack visor island mismatch: got " + std::to_string(accepted_tris) +
                " triangles and " + std::to_string(result.vertices.size()) +
                " vertices, expected " + std::to_string(config.visor_triangles) + " and " +
                std::to_string(config.visor_vertices));
        return std::nullopt;
    }
    return result;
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
