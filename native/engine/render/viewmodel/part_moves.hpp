#pragma once

#include "rig.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <random>
#include <utility>
#include <vector>

// What a skin's blueprints do with single gun parts and no clip has. Manifest:
//   "partMoves": {
//     "parts": [{ "bone": "Turbine", "axis": [1, 0, 0], "space": "bone", "on": { "kill": [[0, 0, 0, 1163], [1, 360, 87, 0]] } }],
//     "idle": { "bones": ["Turbine"], "rate": 1, "fire": { "add": 5.8, "hold": 0.1, "up": 0.125, "down": 0.5 } },
//     "crystals": { "fly": ["Crystal_02"], "far": 300, "speed": 600, "sink": ["Spike_01"], "rest": [-0.5, 0.2], "to": -1, "tilt": 5 } }
// parts: a curve per event (kill, equip, reload, inspect), keys of seconds, value, slope into and out of the key. The value
//   is degrees about the axis (one of the part, or of the gun with "space": "gun"), with "slide" centimeters along it. It
//   is 0 outside its event, but a kill's turn stays and the next one goes on from there. "rest" is added all the time.
// idle: these parts run through the gun's idle clip on a clock of their own: `rate` times as fast, "on" gives curves that
//   replace it during an event, and shots add up to `add`, risen within `up` s and gone within `down` s.
// crystals: a shot sends one of `fly` off and back to its place from `far` cm behind at `speed` cm/s, not while zoomed, and
//   pushes one or two of `sink` from their random place towards `to` cm; a full magazine pushes each one all the way.
//   "swap": it wears its other material ("gameShaderAway") until the first multiple of so many seconds at which it is home.
//   "springs": [{ "bone", "damping", "stiffness", "alpha" }]: the bone hangs on a spring at its parent. The flight comes before
//   the spring, so a crystal swings into its place. "pull": { bone: [[s, x, y, z]] }: how far (cm) every shot moves it.
//   "zoomHides": while zoomed they are put into their parent, inside the gun.
namespace av::vm {

struct PartMoves {
    // Ages in seconds, below 0 for never.
    struct Ages { float fire{-1}, kill{-1}, equip{-1}, reload{-1}, inspect{-1}; };

    struct Curve {
        std::vector<glm::vec4> keys;
        static Curve read(const nlohmann::json& spec)
        {
            Curve out;
            for (const auto& k : spec) out.keys.push_back({k.at(0).get<float>(), k.at(1).get<float>(), k.at(2).get<float>(), k.at(3).get<float>()});
            return out;
        }
        float end() const { return keys.empty() ? 0.f : keys.back().x; }
        float at(float time) const
        {
            if (keys.empty()) return 0.f;
            if (time <= keys.front().x) return keys.front().y;
            for (std::size_t i = 1; i < keys.size(); ++i) {
                const auto &a = keys[i - 1], &b = keys[i];
                if (time >= b.x) continue;
                const float span = b.x - a.x, x = (time - a.x) / span, x2 = x * x, x3 = x2 * x;
                return (2 * x3 - 3 * x2 + 1) * a.y + (x3 - 2 * x2 + x) * span * a.w + (3 * x2 - 2 * x3) * b.y + (x3 - x2) * span * b.z;
            }
            return keys.back().y;
        }
    };
    struct Events {
        std::optional<Curve> kill, equip, reload, inspect;
        static Events read(const nlohmann::json& spec)
        {
            Events out;
            for (const auto& [name, to] : {std::pair{"kill", &out.kill}, {"equip", &out.equip}, {"reload", &out.reload}, {"inspect", &out.inspect}})
                if (const auto curve = spec.find(name); curve != spec.end()) *to = Curve::read(*curve);
            return out;
        }
        // The value of the event that runs now. A newer action has ended an older one.
        std::optional<float> now(const Ages& ages) const
        {
            for (const auto& [curve, age] : {std::pair{&equip, ages.equip}, {&reload, ages.reload}, {&inspect, ages.inspect}}) {
                if (!*curve || age < 0.f || age > (*curve)->end()) continue;
                const auto newer = [age](float other) { return other >= 0.f && other < age; };
                if (newer(ages.fire) || newer(ages.equip) || newer(ages.reload) || newer(ages.inspect)) continue;
                return (*curve)->at(age);
            }
            return std::nullopt;
        }
    };
    struct Part {
        int bone{};
        glm::vec3 axis{1, 0, 0};
        bool gun{}, slide{};
        float rest{};
        Events on;
        float from{}, value{};
    };
    struct Idle {
        std::vector<int> bones;
        float rate{1}, add{}, hold{}, up{1}, down{1};
        Events on;
        float clock{}, level{}, held{};
    };
    struct Crystals {
        struct Spike { int bone{}; float rest{}, move{}, alpha{}; glm::quat turn{1, 0, 0, 0}; };
        std::vector<int> fly;
        std::vector<Spike> sink;
        float distance{}, speed{1}, near_cm{}, low{}, high{}, to{}, tilt{};
        struct Flight { int bone{}; float age{}; };
        // KawaiiPhysics with one bone, as a share of the pose. Places from the parent, cm.
        struct Spring { int bone{}, parent{}; float damping{}, stiffness{}, alpha{}; glm::vec3 at{}, was{}; bool set{}; };
        struct Pull { int bone{}; std::vector<glm::vec4> keys; };
        std::vector<Spring> springs;
        std::vector<Pull> pulls;
        float swap{};
        bool zoom_hides{};
        // How old a flight gets: home, and the time until the script looks.
        [[nodiscard]] float lasts() const
        {
            const float home = distance / speed;
            return swap > 0.f ? std::ceil(home / swap - 1e-3f) * swap : home;
        }
        std::vector<Flight> flights; // every shot's own
        std::minstd_rand random{1};
    };
    std::vector<Part> parts;
    std::optional<Idle> idle;
    std::optional<Crystals> crystals;

    [[nodiscard]] bool empty() const { return parts.empty() && !idle && !crystals; }

    static PartMoves read(const nlohmann::json& spec, const Rig& rig)
    {
        PartMoves out;
        out.up.assign(rig.parents.begin(), rig.parents.end());
        const auto bones = [&rig](const nlohmann::json& names) { // a lower level's model may lack some
            std::vector<int> found;
            for (const auto& name : names)
                if (const int bone = rig.index(name.get<std::string>()); bone >= 0) found.push_back(bone);
            return found;
        };
        for (const auto& one : spec.value("parts", nlohmann::json::array())) {
            Part part;
            part.bone = rig.index(one.at("bone").get<std::string>());
            if (part.bone < 0) continue;
            const auto axis = one.value("axis", std::array<float, 3>{1, 0, 0});
            part.axis = glm::normalize(glm::vec3{axis[0], axis[1], axis[2]});
            part.gun = one.value("space", std::string("bone")) == "gun";
            part.slide = one.value("slide", false);
            part.rest = one.value("rest", 0.f);
            part.on = Events::read(one.value("on", nlohmann::json::object()));
            out.parts.push_back(std::move(part));
        }
        std::ranges::sort(out.parts, {}, &Part::bone); // parents first
        if (const auto one = spec.find("idle"); one != spec.end()) {
            Idle read;
            read.bones = bones(one->at("bones"));
            read.rate = one->value("rate", 1.f);
            read.on = Events::read(one->value("on", nlohmann::json::object()));
            if (const auto fire = one->find("fire"); fire != one->end()) {
                read.add = fire->value("add", 0.f);
                read.hold = fire->value("hold", 0.f);
                read.up = std::max(1e-3f, fire->value("up", 1.f));
                read.down = std::max(1e-3f, fire->value("down", 1.f));
            }
            if (!read.bones.empty()) out.idle = std::move(read);
        }
        if (const auto one = spec.find("crystals"); one != spec.end()) {
            Crystals read;
            read.fly = bones(one->value("fly", nlohmann::json::array()));
            for (const int bone : bones(one->value("sink", nlohmann::json::array()))) read.sink.push_back({bone});
            read.distance = one->value("far", 0.f);
            read.speed = std::max(1.f, one->value("speed", 1.f));
            read.near_cm = one->value("near", 0.f);
            read.swap = one->value("swap", 0.f);
            read.zoom_hides = one->value("zoomHides", false);
            for (const auto& s : one->value("springs", nlohmann::json::array())) {
                const int bone = rig.index(s.at("bone").get<std::string>());
                if (bone < 0 || rig.parents[static_cast<std::size_t>(bone)] < 0) continue;
                read.springs.push_back({bone, rig.parents[static_cast<std::size_t>(bone)], std::clamp(s.value("damping", 0.f), 0.f, 1.f),
                                        std::clamp(s.value("stiffness", 0.f), 0.f, 1.f), std::clamp(s.value("alpha", 1.f), 0.f, 1.f)});
            }
            const auto pull = one->value("pull", nlohmann::json::object()); // kept: items() only points at it
            for (const auto& [name, keys] : pull.items()) {
                const int bone = rig.index(name);
                if (bone < 0 || keys.empty()) continue;
                Crystals::Pull moved{bone, {}};
                for (const auto& k : keys)
                    moved.keys.push_back({k.at(0).get<float>(), k.at(1).get<float>(), k.at(2).get<float>(), k.at(3).get<float>()});
                read.pulls.push_back(std::move(moved));
            }
            const auto rest = one->value("rest", std::array<float, 2>{0, 0});
            read.low = rest[0], read.high = rest[1];
            read.to = one->value("to", 0.f);
            read.tilt = one->value("tilt", 0.f);
            if (!read.fly.empty() || !read.sink.empty()) out.crystals = std::move(read);
        }
        return out;
    }

    void advance(float now, const Ages& ages, int magazine, bool zoomed)
    {
        const bool fresh = !primed || now < at;
        const float dt = fresh ? 0.f : now - at;
        primed = true;
        at = now;
        // An event is new when its age did not grow with the frame. Its age alone is not enough: one that began exactly on
        // the last frame is a frame old now, and rounding can put that just under dt, which counted it twice.
        const auto began = [&](float Ages::* event) {
            const float age = ages.*event, was = last.*event;
            return !fresh && age >= 0.f && age < dt && (was < 0.f || age < was + .5f * dt);
        };
        const bool shot = began(&Ages::fire), killed = began(&Ages::kill), equipped = began(&Ages::equip);
        last = ages;
        for (auto& p : parts) {
            if (fresh) p.from = 0.f;
            // The value before this kill is still last frame's.
            if (killed) p.from = std::remainder(p.value - p.rest, 360.f);
            p.value = p.rest + (p.on.kill ? p.from + (ages.kill >= 0.f ? p.on.kill->at(ages.kill) : 0.f)
                                          : p.on.now(ages).value_or(0.f));
        }
        if (idle) {
            auto& i = *idle;
            if (fresh) i.clock = now * i.rate, i.level = i.held = 0.f;
            const float before = shot ? dt - ages.fire : dt;
            float faster = run(i, before);
            if (shot) i.held = i.hold, faster += run(i, ages.fire);
            i.clock += i.on.now(ages).value_or(i.rate) * dt + i.add * faster;
        }
        if (crystals) {
            auto& c = *crystals;
            if (fresh || equipped || (ages.reload >= reload_grows && ages.reload - dt < reload_grows)) grow(c);
            if (fresh) {
                c.flights.clear();
                for (auto& s : c.springs) s.set = false;
            }
            hidden = zoomed && c.zoom_hides;
            pending = dt;
            for (auto& f : c.flights) f.age += dt;
            if (shot) {
                if (!zoomed && !c.fly.empty()) {
                    const int bone = c.fly[pick(c, c.fly.size())];
                    std::erase_if(c.flights, [bone](const auto& f) { return f.bone == bone; });
                    c.flights.push_back({bone, ages.fire});
                }
                for (std::size_t n = c.sink.empty() ? 0 : 1 + pick(c, 2); n--;) {
                    auto& s = c.sink[pick(c, c.sink.size())];
                    s.alpha = std::min(1.f, s.alpha + static_cast<float>(c.sink.size()) / static_cast<float>(std::max(1, magazine)));
                    s.move = std::lerp(s.rest, c.to, s.alpha);
                }
            }
            std::erase_if(c.flights, [&c](const auto& f) { return f.age >= c.lasts(); });
        }
    }

    // The idle parts at their own time. clip: samples the gun's idle clip into a pose.
    template <class Clip>
    void apply_idle(Pose& pose, const Clip& clip) const
    {
        if (!idle) return;
        Pose own = pose;
        clip(idle->clock, own);
        for (const int bone : idle->bones) pose[static_cast<std::size_t>(bone)] = own[static_cast<std::size_t>(bone)];
    }
    // The skin's script sets the idle's speed during this action, so its clip leaves those parts alone.
    [[nodiscard]] bool idle_runs(bool equip, bool reload, bool inspect) const
    {
        return idle && (!equip || idle->on.equip) && (!reload || idle->on.reload) && (!inspect || idle->on.inspect);
    }

    void apply(Pose& pose, const Rig& rig) const
    {
        const auto along = [&](int bone, const glm::vec3& axis, bool parent) { // a gun's axis in the frame of the bone or of its parent
            glm::quat above{1, 0, 0, 0};
            for (int b = parent ? rig.parents[static_cast<std::size_t>(bone)] : bone; b >= 0; b = rig.parents[static_cast<std::size_t>(b)])
                above = pose[static_cast<std::size_t>(b)].rotation * above;
            return glm::normalize(glm::conjugate(glm::normalize(above)) * axis);
        };
        for (const auto& p : parts) {
            auto& bone = pose[static_cast<std::size_t>(p.bone)];
            if (p.slide) {
                bone.position += p.gun ? along(p.bone, p.axis, true) * p.value : bone.rotation * p.axis * p.value;
            } else if (p.gun) {
                bone.rotation = glm::normalize(glm::angleAxis(glm::radians(p.value), along(p.bone, p.axis, true)) * bone.rotation);
            } else {
                bone.rotation = glm::normalize(bone.rotation * glm::angleAxis(glm::radians(p.value), p.axis));
            }
        }
        if (!crystals) return;
        for (const auto& p : crystals->pulls) {
            if (last.fire < 0.f || last.fire >= p.keys.back().x) continue;
            const auto next = std::ranges::find_if(p.keys, [&](const auto& k) { return k.x > last.fire; });
            if (next == p.keys.begin()) continue;
            const auto &a = *(next - 1), &b = *next;
            pose[static_cast<std::size_t>(p.bone)].position += glm::mix(glm::vec3{a.y, a.z, a.w}, glm::vec3{b.y, b.z, b.w}, (last.fire - a.x) / (b.x - a.x));
        }
        for (const auto& s : crystals->sink) {
            auto& bone = pose[static_cast<std::size_t>(s.bone)];
            bone.position += bone.rotation * glm::vec3{0, 0, s.move};
            bone.rotation = glm::normalize(bone.rotation * s.turn);
        }
    }

    // The crystals on their way home, along the line to what the camera looks at (`distance` is for the camera itself, nearer to that point it is less). Until it is home one wears a see-through
    // material that shows nothing nearer to the camera than `near`. mount: from the gun's space (cm) to the view (meters).
    void fly(std::vector<glm::mat4>& world, const glm::mat4& mount)
    {
        if (!crystals) return;
        for (const auto& f : crystals->flights) {
            auto& bone = world[static_cast<std::size_t>(f.bone)];
            const glm::vec3 home{mount * bone[3]};
            const auto ahead = glm::vec3{0, 0, -aim} - home;
            const float path = glm::length(ahead), away = crystals->distance * .01f * path / aim - crystals->speed * f.age * .01f;
            if (away <= 0.f) continue;
            const auto at = home - ahead / path * away;
            bone[3] = glm::inverse(mount) * glm::vec4{at, 1.f};
            if (glm::length(at) < crystals->near_cm * .01f)
                for (int i = 0; i < 3; ++i) bone[i] *= .001f;
        }
        const float dt = std::exchange(pending, 0.f);
        for (auto& s : crystals->springs) {
            const glm::vec3 parent{world[static_cast<std::size_t>(s.parent)][3]};
            auto& bone = world[static_cast<std::size_t>(s.bone)];
            const auto place = glm::vec3{bone[3]} - parent;
            if (!s.set) s.at = s.was = place, s.set = true;
            for (float left = std::min(dt, .25f); left > 1e-6f;) {
                const float step = std::min(left, 1.f / 60.f), frames = step * 60.f;
                left -= step;
                // The speed is kept per 60th of a second, so any frame rate gives the same swing.
                const auto speed = (s.at - s.was) * std::pow(1.f - s.damping, frames);
                auto to = s.at + speed * frames;
                to += (place - to) * (1.f - std::pow(1.f - s.stiffness, frames));
                if (const float length = glm::length(to); length > 1e-6f) to *= glm::length(place) / length;
                s.was = to - (to - s.at) / frames;
                s.at = to;
            }
            bone[3] = glm::vec4{parent + glm::mix(place, s.at, s.alpha), 1.f};
        }
        if (hidden)
            for (const int bone : crystals->fly)
                if (const int parent = up[static_cast<std::size_t>(bone)]; parent >= 0)
                    world[static_cast<std::size_t>(bone)][3] = world[static_cast<std::size_t>(parent)][3];
    }
    // Is it on its way, wearing its other material?
    [[nodiscard]] bool away(int bone) const
    {
        return crystals && std::ranges::any_of(crystals->flights, [bone](const auto& f) { return f.bone == bone; });
    }

private:
    static constexpr float reload_grows = .8f;
    static constexpr float aim = 15.f; // meters ahead of the camera

    // Seconds' worth of full extra speed within this time.
    static float run(Idle& i, float time)
    {
        const auto ramp = [&i](float span, float slope) {
            const float end = std::clamp(i.level + slope * span, 0.f, 1.f), took = slope != 0.f ? (end - i.level) / slope : 0.f;
            const float sum = (i.level + end) / 2.f * took + end * (span - took);
            i.level = end;
            return sum;
        };
        const float rising = std::min(time, i.held);
        i.held -= rising;
        return ramp(rising, 1.f / i.up) + ramp(time - rising, -1.f / i.down);
    }
    static std::size_t pick(Crystals& c, std::size_t count) { return c.random() % count; }
    static float between(Crystals& c, float low, float high) { return std::uniform_real_distribution<float>{low, high}(c.random); }
    static void grow(Crystals& c)
    {
        for (auto& s : c.sink) {
            s.rest = s.move = between(c, c.low, c.high);
            s.alpha = 0.f;
            s.turn = glm::angleAxis(glm::radians(between(c, -180.f, 180.f)), glm::vec3{0, 0, 1}) *
                glm::angleAxis(glm::radians(between(c, -c.tilt, c.tilt)), glm::vec3{0, 1, 0}) *
                glm::angleAxis(glm::radians(between(c, -c.tilt, c.tilt)), glm::vec3{1, 0, 0});
        }
    }

    bool primed{}, hidden{};
    Ages last; // of the frame before
    float at{}, pending{}; // time the springs have not run yet
    std::vector<int> up;   // the gun's parents
};

}
