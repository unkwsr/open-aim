#pragma once

#include "rig.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Gun parts a skin's animation blueprint turns with every shot (Cryostasis' cylinders): no clip has them.
// Manifest:
//   "shotTurn": { "axis": [1, 0, 0], "bones": { "Cylinder": 1, "Internal_Cylinder": -1 }, "zoomed": 2,
//                 "steps": [[.4, [[0, 0, 2104], [.4, 210, -79.5]]], [null, [[0, 1, 0], [.21, 10, 0]]]] }
// The axis is one of the gun, not of the bone. steps: up to which value of the skin's meter a shot runs which curve,
// keys of seconds, degrees and degrees per second. A shot starts its curve again from the angle the part has then.
// zoomed: how many times as far a zoomed shot turns. A bone with -1 runs the other way as the blueprint does it, from
// the negative of the angle it had, so its resting angle changes sides with every shot.
namespace av::vm {

struct ShotTurn {
    struct Part { int bone{}; float sign{1}; };
    struct Step { float below{}; std::vector<glm::vec3> keys; };
    struct Angles { float same{}, other{}; };
    std::vector<Part> parts;
    std::vector<Step> steps;
    glm::vec3 axis{1, 0, 0};
    float zoomed{1};

    static ShotTurn read(const nlohmann::json& spec, const Rig& rig)
    {
        ShotTurn out;
        for (const auto& [name, sign] : spec.at("bones").items()) {
            // A lower level's model may lack a part.
            if (const int bone = rig.index(name); bone >= 0) out.parts.push_back({bone, sign.get<float>()});
        }
        // Parents first: a part below another one turns with it.
        std::ranges::sort(out.parts, {}, &Part::bone);
        for (const auto& step : spec.at("steps")) {
            Step read{step.at(0).is_null() ? INFINITY : step.at(0).get<float>(), {}};
            for (const auto& key : step.at(1))
                read.keys.push_back({key.at(0).get<float>(), key.at(1).get<float>(), key.at(2).get<float>()});
            if (!read.keys.empty()) out.steps.push_back(std::move(read));
        }
        const auto axis = spec.value("axis", std::array<float, 3>{1, 0, 0});
        out.axis = glm::normalize(glm::vec3{axis[0], axis[1], axis[2]});
        out.zoomed = spec.value("zoomed", 1.f);
        return out;
    }

    // The angles in degrees at this moment, for the parts that turn along and those that turn the other way.
    // tick: the last shot, -1 for none; since: seconds since it.
    Angles advance(float now, std::int64_t tick, float since, float meter, bool zoom)
    {
        if (!primed || now < at) {
            primed = true;
            from = {};
            step = -1;
            shot = since >= 0.f && since < 1.f ? -1 : tick;
        }
        at = now;
        if (tick >= 0 && tick != shot && !steps.empty()) {
            const auto had = angles(now);
            from = {std::remainder(had.same, 360.f), std::remainder(had.other, 360.f)};
            step = 0;
            while (step + 1 < static_cast<int>(steps.size()) && meter >= steps[static_cast<std::size_t>(step)].below) ++step;
            scale = zoom ? zoomed : 1.f;
            start = now - std::max(since, 0.f);
        }
        shot = tick;
        return angles(now);
    }

    void apply(Pose& pose, const Rig& rig, const Angles& angles) const
    {
        for (const auto& part : parts) {
            glm::quat above{1, 0, 0, 0};
            for (int b = rig.parents[static_cast<std::size_t>(part.bone)]; b >= 0; b = rig.parents[static_cast<std::size_t>(b)])
                above = pose[static_cast<std::size_t>(b)].rotation * above;
            // The axis in the parent's frame, of the gun before this shot's turn: all parts share one axis, so a
            // parent's own turn about it changes nothing.
            const auto local = glm::normalize(glm::conjugate(glm::normalize(above)) * axis);
            auto& rotation = pose[static_cast<std::size_t>(part.bone)].rotation;
            rotation = glm::normalize(glm::angleAxis(glm::radians(part.sign < 0.f ? angles.other : angles.same), local) * rotation);
        }
    }

private:
    Angles angles(float now) const
    {
        if (step < 0) return from;
        const float turned = scale * curve(steps[static_cast<std::size_t>(step)].keys, now - start);
        return {from.same + turned, -(from.other + turned)};
    }
    // Cubic between the keys, still before the first and after the last.
    static float curve(const std::vector<glm::vec3>& keys, float time)
    {
        if (time <= keys.front().x) return keys.front().y;
        for (std::size_t i = 1; i < keys.size(); ++i) {
            const auto &a = keys[i - 1], &b = keys[i];
            if (time >= b.x) continue;
            const float span = b.x - a.x, x = (time - a.x) / span, x2 = x * x, x3 = x2 * x;
            return (2 * x3 - 3 * x2 + 1) * a.y + (x3 - 2 * x2 + x) * span * a.z + (3 * x2 - 2 * x3) * b.y +
                (x3 - x2) * span * b.z;
        }
        return keys.back().y;
    }

    bool primed{};
    float at{}, start{}, scale{1};
    Angles from;
    int step{-1};
    std::int64_t shot{-1};
};

}
