#include "particles.hpp"

#include "descriptor.hpp"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace av::vfx {
namespace {

using nlohmann::json;

glm::vec3 three(const json& value)
{
    return {value.at(0).get<float>(), value.at(1).get<float>(), value.at(2).get<float>()};
}

// "key": [x, y, z] for a constant, [[low], [high]] for a random value between both.
Range3 range3(const json& spec, const char* key, Range3 fallback = {})
{
    if (!spec.contains(key)) return fallback;
    const auto& value = spec.at(key);
    if (value.at(0).is_array()) return {three(value.at(0)), three(value.at(1))};
    const auto same = three(value);
    return {same, same};
}

// "key": number, or [low, high].
glm::vec2 range(const json& spec, const char* key, glm::vec2 fallback)
{
    if (!spec.contains(key)) return fallback;
    const auto& value = spec.at(key);
    if (value.is_number()) return glm::vec2{value.get<float>()};
    return {value.at(0).get<float>(), value.at(1).get<float>()};
}

std::vector<glm::vec2> curve2(const json& spec, const char* key)
{
    std::vector<glm::vec2> result;
    if (spec.contains(key)) {
        for (const auto& p : spec.at(key)) result.emplace_back(p.at(0).get<float>(), p.at(1).get<float>());
    }
    return result;
}

std::vector<glm::vec4> curve4(const json& spec, const char* key)
{
    std::vector<glm::vec4> result;
    if (spec.contains(key)) {
        for (const auto& p : spec.at(key)) {
            result.emplace_back(p.at(0).get<float>(), p.at(1).get<float>(), p.at(2).get<float>(),
                                p.at(3).get<float>());
        }
    }
    return result;
}

template <class Point>
Point sample(const std::vector<Point>& points, float t)
{
    if (t <= points.front().x) return points.front();
    for (std::size_t i = 1; i < points.size(); ++i) {
        if (t <= points[i].x) {
            const float span = points[i].x - points[i - 1].x;
            return glm::mix(points[i - 1], points[i],
                            span > 1e-6f ? (t - points[i - 1].x) / span : 0.f);
        }
    }
    return points.back();
}

struct Random {
    std::uint32_t state;
    float next()
    {
        state += 0x9e3779b9u;
        std::uint32_t z = state;
        z = (z ^ (z >> 16)) * 0x85ebca6bu;
        z = (z ^ (z >> 13)) * 0xc2b2ae35u;
        z ^= z >> 16;
        return static_cast<float>(z >> 8) / 16777216.f;
    }
    float between(glm::vec2 v) { return glm::mix(v.x, v.y, next()); }
    glm::vec3 between(const Range3& v)
    {
        const float x = next(), y = next(), z = next();
        return glm::mix(v.low, v.high, glm::vec3{x, y, z});
    }
};

glm::mat3 rotation_of(glm::vec3 turns)
{
    const auto degrees = turns * 360.f;
    return glm::mat3_cast(unreal_rotator(degrees.x, degrees.y, degrees.z));
}

}

ParticleSpec parse_particles(const json& spec, std::string_view name)
{
    ParticleSpec out;
    out.births = spec.value("births", std::vector<float>{0.f});
    if (out.births.empty() || out.births.size() > max_births) {
        throw std::runtime_error("VFX particles need 1 to " + std::to_string(max_births) + " births");
    }
    out.world = spec.value("world", false);
    out.period = spec.value("period", 0.f);
    out.life = range(spec, "life", glm::vec2{1});
    if (!(out.life.x > 0.f) || !(out.life.y > 0.f) || out.period < 0.f) {
        throw std::runtime_error("VFX particle life must be positive");
    }
    out.location = range3(spec, "location");
    out.velocity = range3(spec, "velocity");
    out.acceleration = range3(spec, "acceleration");
    out.lift = range(spec, "lift", glm::vec2{0});
    if (spec.contains("drift")) {
        const auto& d = spec.at("drift");
        out.drift = {d.at(0).at(0).get<float>(), d.at(0).at(1).get<float>(), d.at(1).at(0).get<float>(), d.at(1).at(1).get<float>()};
    }
    out.drag = range(spec, "drag", glm::vec2{0});
    if (spec.contains("sphere")) out.sphere = three(spec.at("sphere"));
    out.radial_velocity = range(spec, "radialVelocity", glm::vec2{0});
    out.size = range3(spec, "size", out.size);
    out.uniform_size = spec.value("uniformSize", false);
    out.rotation = range3(spec, "rotation");
    out.rotation_rate = range3(spec, "rotationRate");
    out.spin = range(spec, "spin", glm::vec2{0});
    out.spin_rate = range(spec, "spinRate", glm::vec2{0});
    if (spec.contains("orbit")) {
        const auto& orbit = spec.at("orbit");
        out.orbit_offset = range3(orbit, "offset");
        out.orbit_rotation = range3(orbit, "rotation");
        out.orbit_rate = range3(orbit, "rate");
    }
    if (spec.contains("meshPivot")) out.mesh_pivot = three(spec.at("meshPivot"));
    out.camera_lift = spec.value("cameraLift", 0.f);
    out.alpha = range(spec, "alpha", glm::vec2{1});
    out.size_curve = curve4(spec, "sizeCurve");
    out.color_curve = curve4(spec, "colorCurve");
    out.alpha_curve = curve2(spec, "alphaCurve");
    out.frame_curve = curve2(spec, "frameCurve");
    if (spec.contains("flip")) out.flip = {spec.at("flip").at(0).get<float>(), spec.at("flip").at(1).get<float>()};
    out.flip_together = spec.value("flipTogether", false);
    if (spec.contains("anchors")) {
        for (const auto& rows : spec.at("anchors")) {
            glm::mat4 anchor{1};
            for (int i = 0; i < 12; ++i) anchor[i % 4][i / 4] = rows.at(static_cast<std::size_t>(i)).get<float>();
            out.anchors.push_back(anchor);
        }
        if (out.anchors.size() != out.births.size()) {
            throw std::runtime_error("VFX particle anchors must match the births");
        }
    }
    out.along_velocity = spec.value("alongVelocity", false);
    out.random_frame = spec.value("randomFrame", false);
    out.frame_blend = spec.value("frameBlend", false);
    std::uint32_t hash = 2166136261u;
    for (const char c : name) hash = (hash ^ static_cast<unsigned char>(c)) * 16777619u;
    out.seed = hash;
    return out;
}

std::optional<ParticleState> particle_at(const ParticleSpec& spec, std::size_t index, float seconds,
                                         std::uint32_t shot)
{
    float local = seconds - spec.births.at(index);
    std::uint32_t turn = shot;
    if (spec.period > 0.f) {
        // A loop has always been running, so the first frame already shows it full.
        const float turns = std::floor(local / spec.period);
        local -= turns * spec.period;
        turn += static_cast<std::uint32_t>(static_cast<std::int64_t>(turns));
    }
    if (!(local >= 0.f)) return std::nullopt;
    Random random{spec.seed ^ (static_cast<std::uint32_t>(index) * 0x27d4eb2fu) ^ (turn * 0x165667b1u)};
    const float life = random.between(spec.life);
    if (local >= life + spec.hold) return std::nullopt;
    local = (std::min)(local, life);

    ParticleState out;
    out.age = local / life;
    glm::vec3 position = random.between(spec.location);
    glm::vec3 velocity = random.between(spec.velocity);
    if (spec.sphere.y > 0.f || spec.radial_velocity != glm::vec2{0}) {
        const float z = random.next() * 2.f - 1.f;
        const float angle = random.next() * glm::two_pi<float>();
        const float flat = std::sqrt((std::max)(0.f, 1.f - z * z));
        glm::vec3 direction{flat * std::cos(angle), flat * std::sin(angle), z};
        float radius = random.between(glm::vec2{spec.sphere});
        if (spec.sphere.z < .5f) radius *= std::cbrt(random.next());
        position += direction * radius;
        // Without a sphere the push follows the start point.
        if (spec.sphere.y <= 0.f && glm::length(position) > 1e-4f) direction = glm::normalize(position);
        velocity += direction * random.between(spec.radial_velocity);
    }
    const auto acceleration = random.between(spec.acceleration);
    const float drag = (std::max)(0.f, random.between(spec.drag));
    // Velocity decays by the drag; the acceleration uses the matching travel so it cannot run away.
    const float glide = drag > 1e-3f ? (1.f - std::exp(-drag * local)) / drag : local;
    const float push = drag > 1e-3f ? (local - glide) / drag : .5f * local * local;
    position += velocity * glide + acceleration * push;
    out.lift_seconds = random.between(spec.lift) * push;
    if (spec.drift != glm::vec4{0}) {
        out.drift_seconds.x = random.between(glm::vec2{spec.drift.x, spec.drift.z}) * push;
        out.drift_seconds.y = random.between(glm::vec2{spec.drift.y, spec.drift.w}) * push;
    }

    if (spec.uniform_size) {
        out.size = glm::mix(spec.size.low, spec.size.high, random.next());
    } else {
        out.size = random.between(spec.size);
    }
    if (!spec.size_curve.empty()) {
        const auto c = sample(spec.size_curve, out.age);
        out.size *= glm::vec3{c.y, c.z, c.w};
    }
    const auto turns = random.between(spec.rotation) + random.between(spec.rotation_rate) * local;
    out.spin = (random.between(spec.spin) + random.between(spec.spin_rate) * local) * glm::two_pi<float>();
    const auto orbit = random.between(spec.orbit_offset);
    const auto orbit_turns = random.between(spec.orbit_rotation) + random.between(spec.orbit_rate) * local;
    if (orbit != glm::vec3{0}) position += rotation_of(orbit_turns) * orbit;
    out.alpha = random.between(spec.alpha);
    if (!spec.alpha_curve.empty()) out.alpha *= sample(spec.alpha_curve, out.age).y;
    if (!spec.color_curve.empty()) {
        const auto c = sample(spec.color_curve, out.age);
        out.color = {c.y, c.z, c.w};
    }
    if (spec.random_frame) {
        out.frame = static_cast<int>(random.next() * 4096.f);
    } else if (!spec.frame_curve.empty()) {
        const float at = sample(spec.frame_curve, out.age).y;
        out.frame = static_cast<int>(at + .001f);
        if (spec.frame_blend) out.frame_part = std::clamp(at - static_cast<float>(out.frame), 0.f, 1.f);
    }

    if (spec.flip != glm::vec2{0}) {
        const float across = random.next();
        const float along = spec.flip_together ? across : random.next();
        out.flip = {across < spec.flip.x, along < spec.flip.y};
    }

    const auto flight = velocity * (drag > 1e-3f ? std::exp(-drag * local) : 1.f) + acceleration * local;
    if (glm::dot(flight, flight) > 1e-8f) {
        out.heading = glm::normalize(flight * glm::vec3{1, -1, 1});
        out.speed = glm::length(flight);
    }

    const glm::mat3 mirror{1, 0, 0, 0, -1, 0, 0, 0, 1};
    out.local = glm::mat4{mirror * rotation_of(turns) * mirror};
    out.local = out.local * glm::scale(glm::mat4{1}, out.size);
    out.local[3] = glm::vec4{mirror * position + glm::mat3{out.local} * (mirror * spec.mesh_pivot), 1};
    return out;
}

}
