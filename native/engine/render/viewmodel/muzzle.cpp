// muzzle-port-v1: copied from xBambooz/aimval 58e0800 (openVaim muzzle particles port).
#include "muzzle.hpp"
#include "skin_controller.hpp"
#include "av/core/log.hpp"
#include "viewmodel.hpp"

#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"

#include <d3d11.h>
#include "shader_bytecode.hpp"
#include <wrl/client.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/ext/matrix_clip_space.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <numbers>
#include <random>
#include <ranges>
#include <stdexcept>
#include <utility>

namespace av {
namespace {

using Microsoft::WRL::ComPtr;
using nlohmann::json;
using glm::vec2;
using glm::vec3;
using glm::vec4;
constexpr float turn = 2.f * std::numbers::pi_v<float>;

void require(HRESULT result, const char* operation)
{
    if (FAILED(result)) throw std::runtime_error(operation);
}

float random(std::mt19937& rng)
{
    return std::generate_canonical<float, 24>(rng);
}

template<int N>
glm::vec<N, float> read_vec(const json& value)
{
    glm::vec<N, float> out{};
    for (int i = 0; i < N; ++i) out[i] = value.at(i).get<float>();
    return out;
}

struct Distribution {
    struct Point {
        float time, value, arrive, leave;
        std::string mode;
    };
    std::optional<float> constant;
    std::optional<vec3> constant_vector;
    std::vector<Point> curve;
    std::vector<float> values;
    float time_base{}, time_scale{};
    int count{}, stride{}, offset{}, operation{}, lock{};

    Distribution() = default;
    explicit Distribution(const json& d)
        : time_base(d.value("tb", 0.f)), time_scale(d.value("ts", 0.f)),
          count(d.value("n", 0)), stride(d.value("st", 0)), offset(d.value("sub", 0)),
          operation(d.value("op", 0)), lock(d.value("lock", 0))
    {
        if (d.contains("c")) constant = d.at("c").get<float>();
        if (d.contains("c3")) constant_vector = read_vec<3>(d.at("c3"));
        if (d.contains("v")) values = d.at("v").get<std::vector<float>>();
        if (d.contains("curve")) {
            for (const auto& p : d.at("curve")) {
                curve.push_back({p.at(0).get<float>(), p.at(1).get<float>(),
                    p.at(3).get<float>(), p.at(4).get<float>(), p.at(2).get<std::string>()});
            }
        }
    }

    float scalar(float time, std::mt19937& rng) const
    {
        if (constant) return *constant;
        if (curve.empty()) return sample<1>(time, rng)[0];
        if (time <= curve.front().time) return curve.front().value;
        for (std::size_t i = 1; i < curve.size(); ++i) {
            const auto& a = curve[i - 1];
            const auto& b = curve[i];
            if (time >= b.time) continue;
            if (a.mode == "CIM_Constant") return a.value;
            const float span = b.time - a.time;
            const float t = (time - a.time) / span;
            if (a.mode == "CIM_Linear") return std::lerp(a.value, b.value, t);
            return std::lerp(a.value, b.value, t * t * (3 - 2 * t)) +
                span * t * (1 - t) * ((1 - t) * a.leave - t * b.arrive);
        }
        return curve.back().value;
    }

    vec3 vector(float time, std::mt19937& rng) const
    {
        if (constant_vector) return *constant_vector;
        if (constant) return vec3(*constant);
        return sample<3>(time, rng);
    }

    template<int N>
    glm::vec<N, float> sample(float time, std::mt19937& rng) const
    {
        if (values.empty()) return {};
        const float frame = std::clamp((time - time_base) * time_scale, 0.f,
                                       float(std::max(0, count - 1)));
        const int first = static_cast<int>(frame);
        const int step = stride ? stride : N;
        const int second = std::min(first + 1, std::max(0, count - 1));
        glm::vec<N, float> weights{};
        if (operation == 2) {
            for (int i = 0; i < N; ++i) weights[i] = random(rng);
            if constexpr (N == 3) {
                if (lock == 1 || lock == 4) weights.y = weights.x;
                if (lock == 2 || lock == 4) weights.z = weights.x;
                if (lock == 3) weights.z = weights.y;
            }
        }
        const int side = operation == 3 && random(rng) > .5f ? offset : 0;
        const auto channel = [&](int i) {
            return std::lerp(values.at(first * step + i), values.at(second * step + i),
                             frame - first);
        };
        glm::vec<N, float> result{};
        for (int i = 0; i < N; ++i) {
            result[i] = channel(i + side);
            if (operation == 2) {
                result[i] = std::lerp(result[i], channel(i + offset), weights[i]);
            }
        }
        return result;
    }
};

enum class ModuleKind {
    life, size, color, rotation, rotation_rate, location, velocity, sphere, color_life,
    color_scale, size_life, subuv, camera_offset, drag, acceleration, mesh_rotation
};

struct Module {
    ModuleKind kind;
    Distribution value, alpha, radial, location, speed;
    vec3 axes{1}, positive{}, negative{};
    bool emitter_time{}, clamp{}, spawn_only{}, surface{}, velocity{};

    static std::optional<Module> read(const json& j)
    {
        static const std::map<std::string, ModuleKind> names{
            {"life", ModuleKind::life}, {"size", ModuleKind::size}, {"color", ModuleKind::color},
            {"rot", ModuleKind::rotation}, {"rotrate", ModuleKind::rotation_rate},
            {"loc", ModuleKind::location}, {"vel", ModuleKind::velocity},
            {"sphere", ModuleKind::sphere}, {"col_life", ModuleKind::color_life},
            {"colscale_life", ModuleKind::color_scale}, {"sml", ModuleKind::size_life},
            {"subuv", ModuleKind::subuv}, {"camoff", ModuleKind::camera_offset},
            {"drag", ModuleKind::drag}, {"accel", ModuleKind::acceleration},
            {"meshrot", ModuleKind::mesh_rotation}};
        const auto it = names.find(j.at("t").get<std::string>());
        if (it == names.end()) return {};
        const auto distribution = [&](const char* key) {
            return j.contains(key) && j.at(key).is_object() ? Distribution(j.at(key))
                                                             : Distribution{};
        };
        Module out{it->second};
        out.value = distribution(j.contains("c") ? "c" : j.contains("radius") ? "radius" : "d");
        out.alpha = distribution("a");
        out.radial = distribution("r");
        out.location = distribution("loc");
        out.speed = distribution("velScale");
        out.axes = {j.value("x", false), j.value("y", false), j.value("z", false)};
        out.positive = {j.value("px", false), j.value("py", false), j.value("pz", false)};
        out.negative = {j.value("nx", false), j.value("ny", false), j.value("nz", false)};
        out.emitter_time = j.value("emitterTime", false);
        out.clamp = j.value("clamp", true);
        out.spawn_only = j.value("spawnOnly", false);
        out.surface = j.value("surface", false);
        out.velocity = j.value("velocity", false);
        return out;
    }
};

enum class MaterialKind { muzzle, generic, silenced, light, radial_smoke, smoke, folder_flash };

struct MaterialConstants {
    glm::mat4 projection{1};
    vec4 mode{};      // Material kind, Unreal tonemap, game time, camera falloff.
    vec4 flags{};
    vec4 params{};
    vec4 color{};
    std::array<vec4, 6> uv{};
};

struct Material {
    MaterialKind kind{};
    MaterialConstants constants{};
    std::array<ComPtr<ID3D11ShaderResourceView>, 2> textures;
    std::array<ComPtr<ID3D11SamplerState>, 2> samplers;
};

struct Vertex {
    vec3 position;
    vec2 uv;
    vec4 color;
};

struct Mesh {
    std::vector<vec3> positions;
    std::vector<vec2> uv;
    std::vector<unsigned> indices;
    bool camera_facing{};
};

struct Emitter {
    const Material* material{};
    std::optional<Mesh> mesh;
    std::vector<Module> modules;
    std::vector<vec3> bursts;
    Distribution rate, burst_scale;
    float delay{}, duration{};
    int loops{}, detail{};
    bool local{}, square{}, velocity_aligned{}, random_cell{};
    std::string flip, lock;
    vec2 pivot{}, cells{1};
};

struct Trigger {
    enum class Error { firing, movement, total };
    Error error{};
    float low{}, high{};
    bool low_inclusive{}, high_inclusive{}, freeze{}, silencer{};
    std::vector<Emitter> emitters;
};

struct Particle {
    vec3 location{}, world{}, velocity{}, world_velocity{}, size{}, color{1};
    vec3 base_size{}, base_color{1}, mesh_turns{};
    float alpha{1}, base_alpha{1}, age{}, inverse_life{}, spin{}, spin_rate{}, camera_offset{};
    int cell{};
    bool flip_u{}, flip_v{};
};

struct EmitterState {
    const Emitter* emitter;
    std::vector<Particle> particles;
    std::vector<bool> fired;
    float time{}, accumulated{};
    bool done{};
};

struct ShotSystem {
    const Trigger* trigger;
    glm::mat4 spawn_matrix;
    std::vector<EmitterState> emitters;
    float age{};
};

vec3 unit(vec3 value)
{
    const auto length = glm::length(value);
    return length > 0.f ? value / length : value;
}

glm::mat4 shift(glm::mat4 mount, float fov_ratio)
{
    mount[3].x *= fov_ratio;
    mount[3].y *= fov_ratio;
    return mount;
}

glm::mat4 attachment(glm::mat4 mount, const Trigger& trigger, vec3 silencer_offset)
{
    if (trigger.silencer) mount = glm::translate(mount, silencer_offset);
    mount[1] = -mount[1];
    return mount;
}

void sample_life(Particle& p, const Module& m, float time, std::mt19937& rng)
{
    switch (m.kind) {
    case ModuleKind::color_life:
        p.color = m.value.vector(p.age, rng);
        p.alpha = m.alpha.scalar(p.age, rng);
        break;
    case ModuleKind::color_scale: {
        const auto t = m.emitter_time ? time : p.age;
        p.color *= m.value.vector(t, rng);
        p.alpha *= m.alpha.scalar(t, rng);
        break;
    }
    case ModuleKind::size_life:
        p.size *= glm::mix(vec3(1), m.value.vector(p.age, rng), m.axes);
        break;
    case ModuleKind::subuv:
        p.cell = static_cast<int>(m.value.scalar(p.age, rng));
        break;
    default:
        break;
    }
}

Particle spawn(const Emitter& emitter, float time, const glm::mat4& mount,
               const glm::mat4& inverse_view, std::mt19937& rng)
{
    Particle p;
    const auto& flip = emitter.flip;
    p.flip_u = flip == "FlipUV" || flip == "FlipUOnly";
    p.flip_v = flip == "FlipUV" || flip == "FlipVOnly";
    if (flip == "RandomFlipUV") p.flip_u = p.flip_v = random(rng) < .5f;
    if (flip == "RandomFlipUOnly" || flip == "RandomFlipUVIndependent") p.flip_u = random(rng) < .5f;
    if (flip == "RandomFlipVOnly" || flip == "RandomFlipUVIndependent") p.flip_v = random(rng) < .5f;
    for (const auto& m : emitter.modules) {
        switch (m.kind) {
        case ModuleKind::life: {
            const float life = m.value.scalar(time, rng);
            p.inverse_life = life > 0 ? 1.f / life : 0.f;
            break;
        }
        case ModuleKind::size:
            p.base_size += m.value.vector(time, rng);
            p.size = p.base_size;
            break;
        case ModuleKind::color:
            p.base_color = p.color = m.value.vector(time, rng);
            p.alpha = m.alpha.scalar(time, rng);
            p.base_alpha = p.alpha = m.clamp ? std::clamp(p.alpha, 0.f, 1.f) : p.alpha;
            break;
        case ModuleKind::rotation: p.spin += turn * m.value.scalar(time, rng); break;
        case ModuleKind::rotation_rate: p.spin_rate += turn * m.value.scalar(time, rng); break;
        case ModuleKind::location: p.location += m.value.vector(time, rng); break;
        case ModuleKind::velocity:
            p.velocity += m.value.vector(time, rng);
            p.velocity += unit(p.location) * m.radial.scalar(time, rng);
            break;
        case ModuleKind::sphere: {
            vec3 point{};
            for (int i = 0; i < 3; ++i) {
                if (m.positive[i] && m.negative[i]) point[i] = random(rng) * 2.f - 1.f;
                else if (m.positive[i]) point[i] = random(rng);
                else if (m.negative[i]) point[i] = -random(rng);
            }
            const auto direction = unit(point);
            const float radius = m.value.scalar(time, rng);
            p.location += m.location.vector(time, rng) +
                (m.surface || glm::length(point) > 1 ? direction : point) * radius;
            if (m.velocity) p.velocity += direction * m.speed.scalar(time, rng) * radius;
            break;
        }
        case ModuleKind::camera_offset: p.camera_offset = m.value.scalar(time, rng); break;
        case ModuleKind::mesh_rotation: p.mesh_turns += m.value.vector(time, rng); break;
        default:
            sample_life(p, m, time, rng);
            if (m.kind == ModuleKind::color_life) {
                p.base_color = p.color;
                p.base_alpha = p.alpha;
            }
            break;
        }
    }
    if (emitter.random_cell) p.cell = static_cast<int>(random(rng) * emitter.cells.x * emitter.cells.y);
    if (!emitter.local) {
        p.world = vec3(inverse_view * mount * vec4(p.location, 1));
        p.world_velocity = vec3(inverse_view * mount * vec4(p.velocity, 0));
    }
    return p;
}

void update(EmitterState& state, float dt, const glm::mat4& mount,
            const glm::mat4& spawn_to_world, const glm::mat4& inverse_view, std::mt19937& rng)
{
    const auto& em = *state.emitter;
    state.time += dt;
    for (auto& p : state.particles) p.age += dt * p.inverse_life;
    std::erase_if(state.particles, [](const Particle& p) { return p.age > 1.f; });
    for (auto& p : state.particles) {
        p.size = p.base_size;
        p.color = p.base_color;
        p.alpha = p.base_alpha;
        for (const auto& m : em.modules) {
            if (m.kind == ModuleKind::drag) {
                p.velocity *= std::max(0.f, 1.f - m.value.scalar(p.age, rng) * dt);
            } else if (m.kind == ModuleKind::acceleration) {
                p.velocity += m.value.vector(p.age, rng) * dt;
            } else if (m.kind == ModuleKind::camera_offset && !m.spawn_only) {
                p.camera_offset = m.value.scalar(p.age, rng);
            } else if (m.kind != ModuleKind::subuv || !em.random_cell) {
                sample_life(p, m, state.time, rng);
            }
        }
        if (em.local) p.location += p.velocity * dt;
        else p.world += vec3(spawn_to_world * vec4(p.velocity, 0)) * dt;
        p.spin += p.spin_rate * dt;
    }
    const float time = state.time - em.delay;
    if (state.done || time < 0) return;
    const auto add_particle = [&] {
        state.particles.push_back(spawn(em, time, mount, inverse_view, rng));
    };
    for (std::size_t i = 0; i < em.bursts.size(); ++i) {
        const auto burst = em.bursts[i];
        if (state.fired[i] || time < burst.z * em.duration) continue;
        state.fired[i] = true;
        const float count = burst.y >= 0
            ? burst.y + std::floor(random(rng) * (burst.x - burst.y + 1)) : burst.x;
        const float scale = em.burst_scale.values.empty() && !em.burst_scale.constant &&
            em.burst_scale.curve.empty() ? 1.f : em.burst_scale.scalar(time, rng);
        for (int j = 0; j < std::round(count * scale); ++j) add_particle();
    }
    state.accumulated += std::max(0.f, em.rate.scalar(time, rng)) * dt;
    while (state.accumulated >= 1.f) {
        --state.accumulated;
        add_particle();
    }
    state.done = time >= (em.loops > 0 ? em.duration * em.loops : 3.f);
}

void axes(const Emitter& em, const glm::mat3& basis, const vec3& facing,
          const vec3& velocity, vec3& x, vec3& y)
{
    if (em.velocity_aligned) {
        const auto direction = unit(velocity);
        x = -unit(glm::cross(facing, direction));
        y = -direction;
        return;
    }
    const auto& lock = em.lock;
    if (lock == "X" || lock == "NEGATIVE_X") {
        x = (lock == "X" ? -1.f : 1.f) * basis[1];
        y = -basis[2];
    } else if (lock == "Y" || lock == "NEGATIVE_Y") {
        x = (lock == "Y" ? 1.f : -1.f) * basis[0];
        y = -basis[2];
    } else if (lock == "Z" || lock == "NEGATIVE_Z") {
        x = (lock == "Z" ? 1.f : -1.f) * basis[1];
        y = -basis[0];
    } else if (lock == "ROTATE_X" || lock == "ROTATE_Y" || lock == "ROTATE_Z") {
        x = basis[lock == "ROTATE_X" ? 0 : lock == "ROTATE_Y" ? 1 : 2];
        y = unit(glm::cross(x, facing));
    } else {
        x = {1, 0, 0};
        y = {0, -1, 0};
    }
}

glm::mat3 mesh_angles(const vec3& turns)
{
    const auto t = turns * turn;
    const float pitch = std::sin(t.y), cp = std::cos(t.y);
    const float yaw = std::sin(t.z), cy = std::cos(t.z);
    const float roll = std::sin(t.x), cr = std::cos(t.x);
    return {{cp * cy, cp * yaw, pitch},
            {roll * pitch * cy - cr * yaw, roll * pitch * yaw + cr * cy, -roll * cp},
            {-(cr * pitch * cy + roll * yaw), cy * roll - cr * pitch * yaw, cr * cp}};
}

void append_particles(std::vector<Vertex>& vertices, const EmitterState& state,
                      const glm::mat4& mount, const glm::mat4& view)
{
    const auto& em = *state.emitter;
    const auto scale = glm::length(vec3(mount[0]));
    const glm::mat3 basis{unit(vec3(mount[0])), unit(vec3(mount[1])), unit(vec3(mount[2]))};
    constexpr std::array<vec2, 6> quad{{{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}}};
    for (const auto& p : state.particles) {
        auto center = vec3(em.local ? mount * vec4(p.location, 1) : view * vec4(p.world, 1));
        const auto facing = unit(-center);
        if (p.camera_offset != 0) {
            center += facing * p.camera_offset * scale;
            if (-center.z < .1f) continue;
        }
        const auto color = vec4(p.color, p.alpha);
        const auto size = glm::abs(p.size) * scale;
        if (em.mesh) {
            auto mesh_basis = basis;
            if (em.mesh->camera_facing) {
                mesh_basis[0] = facing;
                const auto right = unit(glm::cross(vec3(0, 1, 0), facing));
                const auto up = glm::cross(facing, right);
                mesh_basis[1] = std::cos(p.spin) * right + std::sin(p.spin) * up;
                mesh_basis[2] = std::cos(p.spin) * up - std::sin(p.spin) * right;
            } else {
                mesh_basis *= mesh_angles(p.mesh_turns);
            }
            for (auto i : em.mesh->indices) {
                vertices.push_back({center + mesh_basis * (em.mesh->positions[i] * size),
                                    em.mesh->uv[i], color});
            }
            continue;
        }
        vec3 x{}, y{};
        const auto velocity = em.local ? vec3(mount * vec4(p.velocity, 0)) : p.world_velocity;
        axes(em, basis, facing, velocity, x, y);
        const float rotation = em.velocity_aligned ? 0.f : p.spin +
            (em.lock == "ROTATE_Z" ? turn * .25f : 0.f);
        const auto horizontal = (std::cos(rotation) * x + std::sin(rotation) * y) * size.x;
        const auto vertical = (std::cos(rotation) * y - std::sin(rotation) * x) *
            (em.square ? size.x : size.y);
        const int cols = static_cast<int>(em.cells.x);
        const int cell = std::clamp(p.cell, 0, static_cast<int>(em.cells.x * em.cells.y) - 1);
        const vec2 tile{cell % cols, cell / cols};
        for (const auto& corner : quad) {
            const auto uv = vec2(p.flip_u ? 1 - corner.x : corner.x,
                                 p.flip_v ? 1 - corner.y : corner.y);
            const auto offset = corner + em.pivot - vec2(.5f);
            vertices.push_back({center + horizontal * offset.x + vertical * offset.y,
                                (tile + uv) / em.cells, color});
        }
    }
}

std::optional<Material> read_material(ID3D11Device* device, const json& material,
                                      const json& textures, const vfx::TextureLookup& load)
{
    Material out;
    const auto kind = material.at("kind").get<std::string>();
    auto& c = out.constants;
    const auto supply = [&](unsigned slot, const char* property, bool gradient = false) {
        if (!material.contains(property)) return false;
        const auto key = material.at(property).get<std::string>();
        const auto& t = textures.at(key);
        const auto file = t.at("file").get<std::string>();
        out.textures[slot] = load(file, t.value("srgb", true) && !gradient);
        if (!out.textures[slot]) return false;
        D3D11_SAMPLER_DESC sampler{};
        sampler.Filter = gradient || t.value("nearest", false)
            ? D3D11_FILTER_MIN_MAG_MIP_POINT : D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        const auto address = [&](const char* axis) {
            return gradient || t.value(axis, false)
                ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
        };
        sampler.AddressU = address("clampX");
        sampler.AddressV = address("clampY");
        sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler.MaxLOD = gradient ? 0.f : D3D11_FLOAT32_MAX;
        require(device->CreateSamplerState(&sampler, &out.samplers[slot]),
                "Create muzzle texture sampler");
        return true;
    };
    if (kind == "mf") {
        if (!supply(0, "tex") || (material.contains("lut") && !supply(1, "lut", true))) return {};
        out.kind = MaterialKind::muzzle;
        c.flags = {material.value("rot90", false), material.value("useLut", false),
                   material.value("useAlpha", true), material.value("texColor", false)};
        c.params = {material.value("lutMin", 0.f), material.value("lutMix", 1.f),
                    material.value("emissiveMult", 1.f), material.value("nLuts", 4.f)};
        c.color = {material.value("lutVariant", 0.f), material.value("errorFix", .05f),
                   material.value("particleColor", true), 0};
    } else if (kind == "generic") {
        if (!supply(0, "tex")) return {};
        out.kind = MaterialKind::generic;
        const auto& spec = textures.at(material.at("tex").get<std::string>());
        const bool opaque = spec.value("alphaConst", false);
        c.flags = {opaque, opaque || material.value("softCircle", false), 0, 0};
    } else if (kind == "uberlerp") {
        if (!supply(0, "tex")) return {};
        out.kind = MaterialKind::silenced;
        c.color = {glm::mix(read_vec<3>(material.at("colA")),
                            read_vec<3>(material.at("colB")), .5f), 0.f};
    } else if (kind == "fakelight") {
        if (!supply(0, "lut", true)) return {};
        out.kind = MaterialKind::light;
        c.params.x = material.at("lutPos").get<float>();
    } else if (kind == "radialsmoke" || kind == "generica") {
        const bool radial = kind == "radialsmoke";
        if (!supply(0, radial ? "texE" : "tex") || !supply(1, "texO")) return {};
        out.kind = radial ? MaterialKind::radial_smoke : MaterialKind::smoke;
        const auto coordinates = [&](unsigned slot, const json& spec) {
            const auto scroll = spec.contains("scroll") ? read_vec<2>(spec.at("scroll")) : vec2(0);
            c.uv[slot] = {spec.at("rot").get<float>(), spec.at("rate").get<float>(),
                          scroll.x, scroll.y};
            const auto scale = read_vec<2>(spec.at("scale"));
            const auto offset = read_vec<2>(spec.at("offset"));
            c.uv[slot + 1] = {scale.x, scale.y, offset.x, offset.y};
        };
        coordinates(0, material.at("e"));
        coordinates(2, material.at("o"));
        if (radial) coordinates(4, material.at("o1"));
        else {
            c.params = {material.at("alphaPow").get<float>(), material.at("alphaMult").get<float>(),
                        material.at("emisPow").get<float>(), 0};
            c.color = {read_vec<3>(material.at("emisCol")), 0.f};
        }
        c.mode.w = 100.f / std::max(material.at("camFadeRadius").get<float>(), 1e-5f);
        c.params.w = 1.f / std::max(1.f - material.at("camFadeHardness").get<float>(), 1e-5f);
    } else {
        return {};
    }
    c.mode.x = static_cast<float>(out.kind);
    return out;
}

Emitter read_emitter(const json& e, const Material* material, const json& meshes)
{
    Emitter out;
    out.material = material;
    out.detail = e.at("detail").get<int>();
    out.delay = e.at("delay").get<float>();
    out.duration = e.at("duration").get<float>();
    out.loops = e.at("loops").get<int>();
    out.local = e.at("local").get<bool>();
    const auto align = e.at("align").get<std::string>();
    out.square = align == "Square";
    out.velocity_aligned = align == "Velocity";
    const auto interp = e.at("interp").get<std::string>();
    out.random_cell = interp == "Random" || interp == "Random_Blend";
    out.flip = e.at("uvFlip").get<std::string>();
    out.lock = e.at("lock").get<std::string>();
    out.pivot = read_vec<2>(e.at("pivot"));
    out.cells = read_vec<2>(e.at("sub"));
    for (const auto& burst : e.at("burst")) out.bursts.push_back(read_vec<3>(burst));
    if (e.at("rate").is_object()) out.rate = Distribution(e.at("rate"));
    if (e.at("burstScale").is_object()) out.burst_scale = Distribution(e.at("burstScale"));
    for (const auto& m : e.at("mods")) {
        if (auto module = Module::read(m)) out.modules.push_back(std::move(*module));
    }
    if (!e.at("mesh").is_null()) {
        const auto& spec = e.at("mesh");
        const auto& data = meshes.at(spec.at("name").get<std::string>());
        auto& mesh = out.mesh.emplace();
        mesh.camera_facing = spec.value("cameraFacing", false) || align == "TypeSpecific";
        const auto& p = data.at("v");
        const auto& uv = data.at("uv");
        for (std::size_t i = 0; i < p.size() / 3; ++i) {
            mesh.positions.emplace_back(p.at(i * 3).get<float>(), p.at(i * 3 + 1).get<float>(),
                                        p.at(i * 3 + 2).get<float>());
            mesh.uv.emplace_back(uv.at(i * 2).get<float>(), uv.at(i * 2 + 1).get<float>());
        }
        mesh.indices = data.at("i").get<std::vector<unsigned>>();
    }
    return out;
}

constexpr char shader[] =
#include "muzzle_shader.inc"
;

ComPtr<ID3D11BlendState> blend(ID3D11Device* device, D3D11_BLEND source, D3D11_BLEND destination,
                              D3D11_BLEND source_alpha, D3D11_BLEND destination_alpha)
{
    D3D11_BLEND_DESC desc{};
    desc.RenderTarget[0] = {TRUE, source, destination, D3D11_BLEND_OP_ADD,
                           source_alpha, destination_alpha, D3D11_BLEND_OP_ADD,
                           D3D11_COLOR_WRITE_ENABLE_ALL};
    ComPtr<ID3D11BlendState> state;
    require(device->CreateBlendState(&desc, &state), "Create muzzle blend state");
    return state;
}

ComPtr<ID3D11DepthStencilState> depth_state(ID3D11Device* device, bool depth, bool stencil)
{
    D3D11_DEPTH_STENCIL_DESC desc{};
    desc.DepthEnable = depth;
    desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    desc.StencilEnable = stencil;
    desc.StencilReadMask = D3D11_DEFAULT_STENCIL_READ_MASK;
    desc.FrontFace = desc.BackFace = {D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP,
                                     D3D11_STENCIL_OP_KEEP, D3D11_COMPARISON_EQUAL};
    ComPtr<ID3D11DepthStencilState> state;
    require(device->CreateDepthStencilState(&desc, &state), "Create muzzle depth state");
    return state;
}

}

struct MuzzleFlash::Impl {
    std::map<std::string, std::optional<Material>> materials;
    std::array<std::vector<Trigger>, 2> triggers;
    std::vector<ShotSystem> systems;
    struct FolderBurst {
        Material material;
        std::array<float,2> life;
        std::array<float,4> span;
        std::string program;
        std::array<ComPtr<ID3D11ShaderResourceView>, 6> maps;
    };
    std::unique_ptr<FolderBurst> folder_burst;
    struct Batch {
        const Material* material;
        UINT start, count;
    };
    std::vector<Vertex> vertices;
    std::vector<Batch> batches;
    std::mt19937 rng{std::random_device{}()};
    std::int64_t last_fire_tick{-1};
    float last_fire_time{-1.f}, last_time{-1.f}, last_equip{-1.f};
    bool destroy_previous{}, over_gun{}, unreal_tone{};

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11VertexShader> particle_vs, screen_vs;
    ComPtr<ID3D11PixelShader> particle_ps, composite_ps, light_ps;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> constants, buffer;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11DepthStencilState> clip_gun, over_depth, mask_gun;
    ComPtr<ID3D11BlendState> premultiplied, multiply, combine_light;
    ComPtr<ID3D11Texture2D> scratch, resolved;
    ComPtr<ID3D11RenderTargetView> scratch_target;
    ComPtr<ID3D11ShaderResourceView> scratch_view;
    UINT width{}, height{}, samples{}, quality{}, capacity{};

    void prepare_gpu();
    void resize(UINT w, UINT h, ID3D11DepthStencilView*);
    void draw(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
              unsigned, unsigned, const ViewmodelInput&, const glm::mat4&, vec3);
};

void MuzzleFlash::Impl::prepare_gpu()
{
    auto* gpu = device.Get();
    static ShaderBytecode bytecode(shader, "muzzle");
    const auto vs = bytecode.get("particle_vs", "vs_5_0");
    const auto ps = folder_burst ? ShaderBytecode(folder_burst->program,"folder flash").get("particle_ps","ps_5_0")
                              : bytecode.get("particle_ps", "ps_5_0");
    const auto screen = bytecode.get("screen_vs", "vs_5_0");
    const auto composite = bytecode.get("composite_ps", "ps_5_0");
    const auto light = bytecode.get("light_ps", "ps_5_0");
    require(gpu->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr,
                                    &particle_vs), "Create muzzle vertex shader");
    require(gpu->CreateVertexShader(screen->GetBufferPointer(), screen->GetBufferSize(), nullptr,
                                    &screen_vs), "Create muzzle composite vertex shader");
    require(gpu->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr,
                                   &particle_ps), "Create muzzle material shader");
    require(gpu->CreatePixelShader(composite->GetBufferPointer(), composite->GetBufferSize(),
                                   nullptr, &composite_ps), "Create muzzle composite shader");
    require(gpu->CreatePixelShader(light->GetBufferPointer(), light->GetBufferSize(), nullptr,
                                   &light_ps), "Create muzzle light shader");
    const D3D11_INPUT_ELEMENT_DESC elements[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, position),
         D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, uv),
         D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex, color),
         D3D11_INPUT_PER_VERTEX_DATA, 0}};
    require(gpu->CreateInputLayout(elements, static_cast<UINT>(std::size(elements)),
                                   vs->GetBufferPointer(), vs->GetBufferSize(), &layout),
            "Create muzzle layout");
    const D3D11_BUFFER_DESC cb{sizeof(MaterialConstants), D3D11_USAGE_DEFAULT,
                              D3D11_BIND_CONSTANT_BUFFER};
    require(gpu->CreateBuffer(&cb, nullptr, &constants), "Create muzzle constants");
    D3D11_RASTERIZER_DESC rasterizer{};
    rasterizer.FillMode = D3D11_FILL_SOLID;
    rasterizer.CullMode = D3D11_CULL_NONE;
    rasterizer.DepthClipEnable = TRUE;
    rasterizer.MultisampleEnable = TRUE;
    rasterizer.ScissorEnable = TRUE;
    require(gpu->CreateRasterizerState(&rasterizer, &raster), "Create muzzle rasterizer");
    clip_gun = depth_state(gpu, true, false);
    over_depth = depth_state(gpu, false, false);
    mask_gun = depth_state(gpu, true, true);
    premultiplied = blend(gpu, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA,
                          D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA);
    multiply = blend(gpu, D3D11_BLEND_DEST_COLOR, D3D11_BLEND_ZERO,
                     D3D11_BLEND_ZERO, D3D11_BLEND_ONE);
    combine_light = blend(gpu, D3D11_BLEND_DEST_COLOR, D3D11_BLEND_ONE,
                          D3D11_BLEND_ZERO, D3D11_BLEND_ONE);
}

constexpr auto scratch_format = DXGI_FORMAT_R16G16B16A16_FLOAT;

void MuzzleFlash::Impl::resize(UINT w, UINT h, ID3D11DepthStencilView* depth)
{
    ComPtr<ID3D11Resource> resource;
    depth->GetResource(&resource);
    ComPtr<ID3D11Texture2D> depth_texture;
    require(resource.As(&depth_texture), "Read muzzle depth texture");
    D3D11_TEXTURE2D_DESC ds{};
    depth_texture->GetDesc(&ds);
    if (scratch && width == w && height == h &&
        samples == ds.SampleDesc.Count && quality == ds.SampleDesc.Quality) return;
    width = w;
    height = h;
    samples = ds.SampleDesc.Count;
    quality = ds.SampleDesc.Quality;
    D3D11_TEXTURE2D_DESC color{width, height, 1, 1, scratch_format, ds.SampleDesc,
        D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE};
    require(device->CreateTexture2D(&color, nullptr, scratch.ReleaseAndGetAddressOf()),
            "Create muzzle HDR texture");
    require(device->CreateRenderTargetView(scratch.Get(), nullptr, scratch_target.ReleaseAndGetAddressOf()),
            "Create muzzle HDR target");
    resolved.Reset();
    if (samples > 1) {
        color.SampleDesc = {1, 0};
        require(device->CreateTexture2D(&color, nullptr, &resolved), "Create muzzle resolve texture");
    }
    require(device->CreateShaderResourceView(resolved ? resolved.Get() : scratch.Get(), nullptr,
                                              scratch_view.ReleaseAndGetAddressOf()),
            "Create muzzle HDR view");
}

void MuzzleFlash::Impl::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                            ID3D11DepthStencilView* depth, unsigned w, unsigned h,
                            const ViewmodelInput& input, const glm::mat4& mount, vec3 silencer)
{
    const auto& camera = input.world_camera;
    const auto fwd = map_forward(camera.yaw, camera.pitch);
    const vec3 eye{camera.eye[0], camera.eye[1], camera.eye[2]};
    const vec3 forward{fwd[0], fwd[1], fwd[2]};
    const auto view = glm::rotate(glm::mat4(1), camera.roll, vec3(0, 0, 1)) *
        glm::lookAtRH(eye, eye + forward, vec3(0, 1, 0));
    const auto inverse_view = glm::inverse(view);
    const auto fov = [](float degrees) {
        return std::tan(glm::radians(std::clamp(degrees, 10.f, 170.f)) * .5f);
    };
    const float world_fov = fov(camera.fov_16_9);
    const float ratio = world_fov / fov(input.fov_horizontal);
    const auto projection = glm::perspectiveRH_ZO(2.f * std::atan(world_fov * 9.f / 16.f),
                                                  float(w) / h, .01f, 20.f);
    const bool reset = input.seconds < last_time ||
        (input.equip_seconds >= 0 && input.equip_seconds < last_equip) ||
        (input.fire_tick >= 0 && input.fire_tick < last_fire_tick);
    if (reset) {
        systems.clear();
        last_fire_tick = -1;
        last_fire_time = -1.f;
    }
    const float dt = last_time >= 0 && !reset && !input.fixed_fire_pose
        ? std::min(.1f, input.seconds - last_time) : 0.f;
    last_time = input.seconds;
    last_equip = input.equip_seconds;
    const auto current_mount = [&](const ShotSystem& system) {
        return shift(system.trigger->freeze ? system.spawn_matrix
                     : attachment(mount, *system.trigger, silencer), ratio);
    };
    const auto advance = [&](ShotSystem& system, float step) {
        system.age += step;
        const auto position = current_mount(system);
        const auto spawn_to_world = inverse_view * system.spawn_matrix;
        for (auto& state : system.emitters) {
            update(state, step, position, spawn_to_world, inverse_view, rng);
        }
    };
    if (dt > 0) {
        for (auto& system : systems) advance(system, dt);
        std::erase_if(systems, [](const ShotSystem& system) {
            return system.age > .05f && std::ranges::all_of(system.emitters, [](const auto& state) {
                return state.done && state.particles.empty();
            });
        });
    }
    const float time = input.seconds - input.fire_seconds;
    const bool new_shot = input.fire_tick >= 0 ? input.fire_tick != last_fire_tick
                                               : std::abs(time - last_fire_time) > 1e-4f;
    if (new_shot && input.fire_seconds >= 0) {
        last_fire_tick = input.fire_tick;
        last_fire_time = time;
        // Loading or switching to a viewmodel can expose a shot from before the equip.
        if (input.fire_seconds <= .25f &&
            (input.equip_seconds < 0 || input.fire_seconds <= input.equip_seconds)) {
            if (destroy_previous) systems.clear();
            const bool zoomed = input.muzzle_zoomed.value_or(input.ads > 0);
            for (const auto& trigger : triggers[zoomed ? 1 : 0]) {
                const auto error = trigger.error == Trigger::Error::firing ? input.muzzle_firing_error
                    : trigger.error == Trigger::Error::total ? input.muzzle_spread
                    : std::max(0.f, input.muzzle_spread - input.muzzle_firing_error);
                if (trigger.low_inclusive ? error < trigger.low : error <= trigger.low) continue;
                if (trigger.high_inclusive ? error > trigger.high : error >= trigger.high) continue;
                ShotSystem system{&trigger, attachment(mount, trigger, silencer), {}, 0};
                for (const auto& e : trigger.emitters) {
                    system.emitters.push_back({&e, {}, std::vector<bool>(e.bursts.size())});
                }
                advance(system, input.fire_seconds);
                systems.push_back(std::move(system));
            }
        }
    }

    vertices.clear();
    batches.clear();
    for (const auto& system : systems) {
        const auto position = current_mount(system);
        for (const auto& state : system.emitters) {
            const auto first = static_cast<UINT>(vertices.size());
            append_particles(vertices, state, position, view);
            if (vertices.size() > first) {
                batches.push_back({state.emitter->material, first,
                                   static_cast<UINT>(vertices.size()) - first});
            }
        }
    }
    // A folder flash uses the animated socket and a single camera-facing sheet.
    // Scale in reference pixels at 1080p, independent of the world FOV.
    if (folder_burst) {
        const bool ads = input.muzzle_zoomed.value_or(input.ads > .5f);
        const float life = folder_burst->life[ads ? 1 : 0];
        const float age = input.fire_seconds;
        if (input.hidden || age < 0.f || age >= life ||
            (input.equip_seconds >= 0.f && age > input.equip_seconds)) return;
        const vec3 center = vec3(shift(mount, ratio)[3]);
        if (center.z >= -.01f) return;
        const float unit = -center.z / (540.f * projection[1][1]);
        const auto& dims = folder_burst->span;
        const vec2 span = ads ? vec2(dims[2],dims[3]) : vec2(dims[0],dims[1]);
        const auto id = static_cast<std::uint32_t>(std::llround(double(time)*1000.));
        const auto hash = (id ^ (id >> 11)) * 0x9e3779b1u;
        auto& mat = folder_burst->material;
        mat.constants.params = {age/life, ads ? 1.f : 0.f, float(hash)/2147483648.f-1.f,
                                float((std::uint64_t(hash)*3u) >> 32)};
        for (const vec2 corner : {vec2(-1,-1), vec2(1,-1), vec2(1,1),
                                  vec2(-1,-1), vec2(1,1), vec2(-1,1)}) {
            const vec2 q = corner * span;
            vertices.push_back({center + vec3(q*unit,0.f),
                                vec2(input.left_handed ? -q.x : q.x, q.y), vec4(1.f)});
        }
        batches.push_back({&mat,0,6});
    }
    if (batches.empty()) return;
    vec2 low{1.f}, high{-1.f};
    for (const auto& vertex : vertices) {
        const auto clip = projection * vec4(vertex.position, 1);
        if (clip.w <= 1e-6f) {
            low = vec2(-1);
            high = vec2(1);
            break;
        }
        const vec2 projected{clip.x / clip.w, -clip.y / clip.w};
        low = glm::min(low, projected);
        high = glm::max(high, projected);
    }
    const vec2 size{w, h};
    const auto low_px = glm::clamp(glm::floor((low + 1.f) * size * .5f) - 2.f, vec2(0), size);
    const auto high_px = glm::clamp(glm::ceil((high + 1.f) * size * .5f) + 2.f, vec2(0), size);
    const D3D11_RECT bounds{LONG(low_px.x), LONG(low_px.y), LONG(high_px.x), LONG(high_px.y)};
    if (bounds.right <= bounds.left || bounds.bottom <= bounds.top) return;
    resize(w, h, depth);
    if (vertices.size() > capacity) {
        capacity = static_cast<UINT>(vertices.size() * 2);
        const D3D11_BUFFER_DESC desc{capacity * static_cast<UINT>(sizeof(Vertex)),
            D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE};
        require(device->CreateBuffer(&desc, nullptr, buffer.ReleaseAndGetAddressOf()),
                "Create muzzle vertex buffer");
    }
    D3D11_MAPPED_SUBRESOURCE mapping{};
    require(context->Map(buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapping),
            "Map muzzle vertices");
    std::memcpy(mapping.pData, vertices.data(), vertices.size() * sizeof(Vertex));
    context->Unmap(buffer.Get(), 0);
    context->RSSetState(raster.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    const D3D11_VIEWPORT viewport{0, 0, float(w), float(h), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->RSSetScissorRects(1, &bounds);
    context->VSSetConstantBuffers(0, 1, constants.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
    constexpr UINT stride = sizeof(Vertex), offset = 0;
    context->IASetVertexBuffers(0, 1, buffer.GetAddressOf(), &stride, &offset);
    for (const bool light : {true, false}) {
        const auto in_pass = [light](const Batch& b) {
            return (b.material->kind == MaterialKind::light) == light;
        };
        if (std::ranges::none_of(batches, in_pass)) continue;
        const float clear = light ? 1.f : 0.f;
        const float clear_color[]{clear, clear, clear, clear};
        context->ClearRenderTargetView(scratch_target.Get(), clear_color);
        context->OMSetRenderTargets(1, scratch_target.GetAddressOf(), depth);
        context->OMSetDepthStencilState(light ? mask_gun.Get()
                                            : over_gun ? over_depth.Get() : clip_gun.Get(), 1);
        context->OMSetBlendState(light ? multiply.Get() : premultiplied.Get(), nullptr, UINT_MAX);
        context->IASetInputLayout(layout.Get());
        context->VSSetShader(particle_vs.Get(), nullptr, 0);
        context->PSSetShader(particle_ps.Get(), nullptr, 0);
        for (const auto& batch : batches | std::views::filter(in_pass)) {
            auto data = batch.material->constants;
            data.projection = projection;
            data.mode.y = unreal_tone ? 1.f : 0.f;
            data.mode.z = std::fmod(std::fmod(input.seconds, 60.f) + 60.f, 60.f);
            context->UpdateSubresource(constants.Get(), 0, nullptr, &data, 0, 0);
            ID3D11ShaderResourceView* textures[]{batch.material->textures[0].Get(),
                                                 batch.material->textures[1].Get()};
            ID3D11SamplerState* samplers[]{batch.material->samplers[0].Get(),
                                          batch.material->samplers[1].Get()};
            if (folder_burst) {
                ID3D11ShaderResourceView* maps[6]{};
                for (unsigned i=0; i<6; ++i) maps[i] = folder_burst->maps[i].Get();
                context->PSSetShaderResources(0, 6, maps);
            } else {
                context->PSSetShaderResources(0, 2, textures);
            }
            context->PSSetSamplers(0, 2, samplers);
            context->Draw(batch.count, batch.start);
        }
        context->OMSetRenderTargets(1, &target, nullptr);
        if (resolved) context->ResolveSubresource(resolved.Get(), 0, scratch.Get(), 0, scratch_format);
        context->OMSetDepthStencilState(over_depth.Get(), 0);
        context->OMSetBlendState(light ? combine_light.Get() : premultiplied.Get(), nullptr, UINT_MAX);
        context->IASetInputLayout(nullptr);
        context->VSSetShader(screen_vs.Get(), nullptr, 0);
        context->PSSetShader(light ? light_ps.Get() : composite_ps.Get(), nullptr, 0);
        context->PSSetShaderResources(0, 1, scratch_view.GetAddressOf());
        context->Draw(3, 0);
        ID3D11ShaderResourceView* none[6]{};
        context->PSSetShaderResources(0, folder_burst ? 6 : 2, none);
    }
    context->RSSetState(nullptr);
}

std::unique_ptr<MuzzleFlash> MuzzleFlash::load(ID3D11Device* device,
    const std::filesystem::path& root, std::string_view weapon, const vfx::TextureLookup& textures)
{
    if (const auto* skin = custom_skins::find(weapon); skin && skin->has('m')) {
        try {
        auto out = std::make_unique<Impl>();
        out->device = device;
        out->folder_burst = std::make_unique<Impl::FolderBurst>();
        auto& fx = *out->folder_burst;
        const auto cfg = read_json(skin->asset("effects/controller.json")).at("flash");
        fx.life = cfg.at("life").get<std::array<float,2>>();
        fx.span = cfg.at("span").get<std::array<float,4>>();
        const auto names = cfg.at("textures").get<std::array<std::string,6>>();
        fx.program = shader;
        custom_skins::insert_shader(fx.program,"// @folder_flash",
            "#define SKIN_FLASH\n" + custom_skins::shader_text(skin->asset("effects/flash.hlsl")));
        bool ready = true;
        for (unsigned i=0; i<6; ++i) {
            if (names[i].find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.") != std::string::npos ||
                !names[i].ends_with(".png")) throw std::runtime_error("Invalid flash filename");
            fx.maps[i] = textures(names[i],false);
            if (!fx.maps[i]) { ready = false; break; }
        }
        if (ready) {
            fx.material.kind = MaterialKind::folder_flash;
            fx.material.constants.mode.x = static_cast<float>(fx.material.kind);
            D3D11_SAMPLER_DESC s{};
            s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            s.ComparisonFunc = D3D11_COMPARISON_NEVER;
            s.MaxLOD = D3D11_FLOAT32_MAX;
            require(device->CreateSamplerState(&s,&fx.material.samplers[0]),"Folder flash sampler");
            out->over_gun = true;
            out->prepare_gpu();
            return std::unique_ptr<MuzzleFlash>(new MuzzleFlash(std::move(out)));
        }
        } catch (const std::exception& e) {
            av::log(LogLevel::warning, std::string("Optional flash disabled: ") + e.what());
        }
        weapon = skin->weapon;
    }
    const auto file = FileLayers::upward(root).resolve("aim-viewmodel/muzzle.5073054cbb.json");
    if (!file) return {};
    const auto doc = read_json(*file);
    const auto& guns = doc.at("guns");
    auto gun = guns.find(std::string(weapon));
    if (gun == guns.end()) {
        // skin-muzzle-v1: most skin packs are not in data/skins/registry.json, so the key is the
        // pack id ("gaia-vandal-orange"). Use the gun named in it, or the two ids that name none.
        const std::string id(weapon);
        const auto alias = id == "headhunter" ? std::string("sheriff")
            : id == "tourdeforce" ? std::string("operator") : std::string();
        if (!alias.empty()) gun = guns.find(alias);
        for (auto it = guns.begin(); gun == guns.end() && it != guns.end(); ++it) {
            const auto token = "-" + it.key() + "-";
            if (("-" + id + "-").find(token) != std::string::npos) gun = it;
        }
    }
    if (gun == guns.end()) return {};
    auto out = std::make_unique<Impl>();
    out->device = device;
    out->destroy_previous = gun->value("prev", "") == std::string_view("DestroyPrevious");
    out->over_gun = gun->value("overGun", false);
    out->unreal_tone = gun->value("tonemap", "") == std::string_view("ue");
    for (std::size_t zoom = 0; zoom < out->triggers.size(); ++zoom) {
        const auto& entries = gun->at(zoom && !gun->at("ads").empty() ? "ads" : "hip");
        for (const auto& ref : entries) {
            const auto type = ref.at("err").get<std::string>();
            Trigger trigger;
            trigger.error = type == "total" ? Trigger::Error::total
                : type == "movement" ? Trigger::Error::movement : Trigger::Error::firing;
            trigger.low = ref.at("lo").get<float>();
            trigger.high = ref.at("hi").get<float>();
            trigger.low_inclusive = ref.at("loInc").get<bool>();
            trigger.high_inclusive = ref.at("hiInc").get<bool>();
            trigger.freeze = ref.at("cam").get<bool>();
            trigger.silencer = ref.at("attach").get<std::string>() == "MuzzlePoint_Silencer";
            const auto& system = doc.at("systems").at(ref.at("sys").get<std::string>());
            for (const auto& emitter : system.at("emitters")) {
                constexpr int standard_detail = 4;
                if (!emitter.at("enabled").get<bool>() ||
                    !(emitter.at("detail").get<int>() & standard_detail) ||
                    emitter.at("mat").is_null()) continue;
                const auto id = emitter.at("mat").get<std::string>();
                auto [it, inserted] = out->materials.try_emplace(id);
                if (inserted) {
                    it->second = read_material(device, doc.at("materials").at(id),
                                               doc.at("textures"), textures);
                }
                if (it->second) {
                    trigger.emitters.push_back(read_emitter(emitter, &*it->second, doc.at("meshes")));
                }
            }
            out->triggers[zoom].push_back(std::move(trigger));
        }
    }
    out->prepare_gpu();
    return std::unique_ptr<MuzzleFlash>(new MuzzleFlash(std::move(out)));
}

MuzzleFlash::MuzzleFlash(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
MuzzleFlash::~MuzzleFlash() = default;

bool MuzzleFlash::live(const ViewmodelInput& input) const
{
    const auto& s = *impl_;
    // Impl::draw starts a flash up to .25 s after its shot; a folder flash has its own life.
    const float start = s.folder_burst ? std::max(s.folder_burst->life[0], s.folder_burst->life[1]) : .25f;
    return !s.systems.empty() || (input.fire_seconds >= 0.f && input.fire_seconds <= start);
}

void MuzzleFlash::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                       ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                       const ViewmodelInput& input, const glm::mat4& mount, vec3 silencer)
{
    impl_->draw(context, target, depth, width, height, input, mount, silencer);
}

}
