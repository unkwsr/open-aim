#pragma once

#include "rig.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// Gun parts a skin's animation blueprint keeps turning (a turbine): no clip has them.
// Manifest:
//   "partSpin": [{ "bone": "HZ_Turbine", "axis": [1, 0, 0], "space": "bone", "speed": 90,
//                  "fire": { "times": 2.2, "most": 4.5, "gain": 0.9, "drop": 0.7, "slowdown": 1 } }]
// speed: degrees per second. axis: one of the part itself ("bone") or of the gun ("gun").
// fire: for `hold` seconds after a shot the part turns `times` as fast, then eases back like Unreal's FInterpTo with that
// speed (0: at once). Without `hold` that is the time to the next shot, so it stays fast while the gun keeps firing.
// While fast, `times` grows by `gain` a second up to `most`; otherwise it falls back by `drop` a second.
namespace av::vm {

struct PartSpin {
    struct Part {
        int bone{};
        glm::vec3 axis{1, 0, 0};
        bool gun{};
        float speed{}, times{1}, most{1}, gain{}, drop{}, hold{-1}, slowdown{};
        // Degrees now, speed now as a share of `speed`, seconds it stays fast, how fast a shot makes it now.
        float angle{}, rate{1}, held{}, reach{1};
    };
    std::vector<Part> parts;

    static PartSpin read(const nlohmann::json& spec, const Rig& rig)
    {
        PartSpin out;
        for (const auto& one : spec) {
            Part part;
            part.bone = rig.index(one.at("bone").get<std::string>());
            if (part.bone < 0) continue; // a lower level's model may lack it
            const auto axis = one.value("axis", std::array<float, 3>{1, 0, 0});
            part.axis = glm::normalize(glm::vec3{axis[0], axis[1], axis[2]});
            part.gun = one.value("space", std::string("bone")) == "gun";
            part.speed = one.at("speed").get<float>();
            if (const auto fire = one.find("fire"); fire != one.end()) {
                part.times = fire->value("times", 1.f);
                part.most = std::max(part.times, fire->value("most", part.times));
                part.gain = std::max(0.f, fire->value("gain", 0.f));
                part.drop = std::max(0.f, fire->value("drop", 0.f));
                part.hold = fire->value("hold", -1.f);
                part.slowdown = std::max(0.f, fire->value("slowdown", 0.f));
            }
            out.parts.push_back(part);
        }
        std::ranges::sort(out.parts, {}, &Part::bone); // parents first
        return out;
    }

    // since: seconds since the last shot, below 0 for none. interval: seconds between two shots of this gun.
    void advance(float now, float since, float interval)
    {
        const float dt = primed && now >= at ? now - at : 0.f;
        if (!primed || now < at) for (auto& p : parts) p.angle = 0.f, p.rate = 1.f, p.held = 0.f, p.reach = p.times;
        primed = true;
        at = now;
        // A shot within this step: the time before it runs on as it was.
        const bool shot = since >= 0.f && since < dt;
        for (auto& p : parts) {
            float turned = run(p, shot ? dt - since : dt);
            if (shot) {
                p.rate = p.reach;
                p.held = p.hold < 0.f ? interval : p.hold;
                turned += run(p, since);
            }
            p.angle = std::remainder(p.angle + p.speed * turned, 360.f);
        }
    }

    void apply(Pose& pose, const Rig& rig) const
    {
        for (const auto& p : parts) {
            auto& rotation = pose[static_cast<std::size_t>(p.bone)].rotation;
            if (!p.gun) {
                rotation = glm::normalize(rotation * glm::angleAxis(glm::radians(p.angle), p.axis));
                continue;
            }
            glm::quat above{1, 0, 0, 0};
            for (int b = rig.parents[static_cast<std::size_t>(p.bone)]; b >= 0; b = rig.parents[static_cast<std::size_t>(b)])
                above = pose[static_cast<std::size_t>(b)].rotation * above;
            const auto local = glm::normalize(glm::conjugate(glm::normalize(above)) * p.axis);
            rotation = glm::normalize(glm::angleAxis(glm::radians(p.angle), local) * rotation);
        }
    }

private:
    // Seconds' worth of turning at rest speed in this time. Closed form, so that the angle doesn't depend on the frame rate.
    static float run(Part& p, float time)
    {
        const float fast = std::min(time, p.held), rest = time - fast;
        float turned = rest;
        if (fast > 0.f) {
            p.held -= fast;
            const float growing = p.gain > 0.f ? std::min(fast, (p.most - p.reach) / p.gain) : 0.f;
            turned += p.reach * growing + p.gain * growing * growing / 2.f;
            p.reach += p.gain * growing;
            turned += p.reach * (fast - growing);
            p.rate = p.reach;
        }
        if (rest > 0.f) {
            p.reach = std::max(p.times, p.reach - p.drop * rest);
            const float left = p.slowdown > 0.f ? std::exp(-p.slowdown * rest) : 0.f;
            if (p.slowdown > 0.f) turned += (p.rate - 1.f) * (1.f - left) / p.slowdown;
            p.rate = 1.f + (p.rate - 1.f) * left;
        }
        return turned;
    }

    bool primed{};
    float at{};
};

}
