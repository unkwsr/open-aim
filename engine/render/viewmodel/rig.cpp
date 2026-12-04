#include "rig.hpp"

#include <glm/gtc/matrix_transform.hpp>

namespace av::vm {
using nlohmann::json;

glm::quat quaternion(const glm::vec4& q)
{
    const glm::quat rotation{q.w, q.x, q.y, q.z};
    return glm::dot(rotation, rotation) > 0 ? glm::normalize(rotation) : glm::quat{1, 0, 0, 0};
}

// port: app/site/next/js/DXHU7cEs.js:17 (un) @f74986c
Rig read_rig(const json& spec)
{
    Rig rig;
    rig.names = spec.at("names").get<std::vector<std::string>>();
    rig.parents = spec.at("parents").get<std::vector<int>>();
    const auto size = rig.names.size();
    if (size == 0 || size > 256 || rig.parents.size() != size ||
        spec.at("t").size() != size * 3 || spec.at("q").size() != size * 4) {
        throw std::runtime_error("Invalid viewmodel skeleton");
    }
    auto vec = [](const json& a, std::size_t i) {
        return glm::vec3{a.at(i).get<float>(), a.at(i + 1).get<float>(), a.at(i + 2).get<float>()};
    };
    for (std::size_t i = 0; i < size; ++i) {
        if (rig.parents[i] < -1 || rig.parents[i] >= static_cast<int>(i)) {
            throw std::runtime_error("Viewmodel rig parents must precede their children");
        }
        rig.bind.push_back({vec(spec.at("t"), i * 3),
            quaternion({vec(spec.at("q"), i * 4), spec.at("q").at(i * 4 + 3).get<float>()})});
    }
    rig.inverse = rig.world(rig.bind);
    for (auto& matrix : rig.inverse) {
        matrix = glm::inverse(matrix);
    }
    return rig;
}

int Rig::index(std::string_view name) const
{
    const auto found = std::ranges::find(names, name);
    return found == names.end() ? -1 : static_cast<int>(found - names.begin());
}

std::vector<glm::mat4> Rig::world(const Pose& pose) const
{
    std::vector<glm::mat4> matrices(pose.size());
    for (std::size_t i = 0; i < pose.size(); ++i) {
        const auto& bone = pose[i];
        const auto local = glm::translate(glm::mat4{1}, bone.position) *
            glm::mat4_cast(bone.rotation) * glm::scale(glm::mat4{1}, bone.scale);
        const auto parent = parents[i];
        matrices[i] = parent < 0 ? local : matrices[parent] * local;
    }
    return matrices;
}

std::span<const std::byte> section(const json& manifest, std::span<const std::byte> bytes,
                                    const std::string& key)
{
    const auto range = manifest.at("offsets").at(key).get<std::array<std::size_t, 2>>();
    if (range[0] > bytes.size() || range[1] > bytes.size() - range[0]) {
        throw std::runtime_error("Invalid viewmodel binary range: " + key);
    }
    return bytes.subspan(range[0], range[1]);
}

// port: app/site/next/js/DXHU7cEs.js:17 (gn) @f74986c
Frames frames(float seconds, float duration, std::size_t count, bool loop)
{
    if (!(duration > 0) || count < 2) {
        return {};
    }
    if (!std::isfinite(seconds)) {
        seconds = 0;
    }
    const auto time = loop ? std::fmod(std::fmod(seconds, duration) + duration, duration)
                           : std::clamp(seconds, 0.0f, duration);
    const auto frame = time / duration * static_cast<float>(count - 1);
    const auto a = std::min(static_cast<std::size_t>(frame), count - 1);
    return {a, std::min(a + 1, count - 1), frame - static_cast<float>(a)};
}

// port: app/site/next/js/DXHU7cEs.js:17 (fe, __aimTrsClip) @f74986c
Clip read_clip(const json& spec, std::span<const std::byte> data, const Rig& rig)
{
    Clip clip;
    clip.count = spec.at("frames").get<std::size_t>();
    clip.duration = spec.value("sampleDuration", spec.at("duration").get<float>());
    clip.stride = spec.value("format", "") == "trs32" ? 10 : 7;
    for (const auto& bone : spec.at("bones")) {
        const auto i = bone.is_string() ? rig.index(bone.get<std::string>()) : bone.get<int>();
        if (i < -1 || i >= static_cast<int>(rig.bind.size())) {
            throw std::runtime_error("Viewmodel clip bone outside rig");
        }
        clip.bones.push_back(i);
    }
    const auto frame_size = clip.bones.size() * clip.stride;
    if (!frame_size || !clip.count || clip.count > data.size() / sizeof(float) / frame_size) {
        throw std::runtime_error("Invalid viewmodel clip");
    }
    clip.values = take<float>(data, clip.count * frame_size);
    return clip;
}

void Clip::sample(float time, bool loop, Pose& pose) const
{
    const auto [a, b, alpha] = frames(time, duration, count, loop);
    for (std::size_t i = 0; i < bones.size(); ++i) {
        if (bones[i] < 0) {
            continue;
        }
        const auto* x = values.data() + (a * bones.size() + i) * stride;
        const auto* y = values.data() + (b * bones.size() + i) * stride;
        auto& out = pose[bones[i]];
        out.position = glm::mix(glm::vec3{x[0], x[1], x[2]}, glm::vec3{y[0], y[1], y[2]}, alpha);
        const glm::quat q0{x[6], x[3], x[4], x[5]};
        const glm::quat q1{y[6], y[3], y[4], y[5]};
        if (stride == 10) {
            out.rotation = glm::slerp(glm::normalize(q0), glm::normalize(q1), alpha);
        } else {
            const auto q = q0 * (1 - alpha) + q1 * (glm::dot(q0, q1) < 0 ? -alpha : alpha);
            out.rotation = glm::dot(q, q) > 0 ? glm::normalize(q) : glm::quat{1, 0, 0, 0};
        }
        if (stride == 10) {
            out.scale = glm::mix(glm::vec3{x[7], x[8], x[9]}, glm::vec3{y[7], y[8], y[9]}, alpha);
        }
    }
}

std::vector<int> map_arm_bones(const Rig& target, const Rig& source)
{
    std::vector<int> map;
    map.reserve(target.names.size());
    for (const auto& name : target.names) {
        map.push_back(source.index(name));
    }
    return map;
}

Pose remap_arm_pose(const Rig& target, const Rig& source, const Pose& source_pose,
                   std::span<const int> bone_map)
{
    Pose pose = target.bind;
    const auto count = std::min(pose.size(), bone_map.size());
    const auto source_count = std::min(source.bind.size(), source_pose.size());
    for (std::size_t i = 0; i < count; ++i) {
        const int src = bone_map[i];
        if (src >= 0 && static_cast<std::size_t>(src) < source_count) {
            const auto index = static_cast<std::size_t>(src);
            pose[i].rotation = source_pose[index].rotation;
            // Matching offsets can use the clip's motion without replacing the target bone length.
            if (glm::length(pose[i].position - source.bind[index].position) < .001f) {
                pose[i].position += source_pose[index].position - source.bind[index].position;
            }
        }
    }
    return pose;
}

}
