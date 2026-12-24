// Standalone CPU comparison on the rig.json, models.bin and locomotion.json blobs of
// the same core-motion.pack. No device, renderer, game loop or simulation is launched.
#include "agents/agent_motion.hpp"
#include "av/core/hit_animation.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <new>
#include <set>
#include <stdexcept>
using namespace av::agents;
namespace
{
std::size_t allocations{};
bool counting{};
void check(bool ok, const char *message)
{
    if (!ok)
        throw std::runtime_error(message);
}
constexpr float dt = 1.f / 60.f, window = .12f;
struct Frame {
    Pose pose;
    bool cut{};
    MotionQuery query;
};
using Trace = std::vector<Frame>;
std::vector<std::byte> bytes(const std::filesystem::path &file)
{
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    check(bool(in), "Missing input blob");
    const auto len = static_cast<std::streamoff>(in.tellg());
    check(len > 0 && len < (1 << 27), "Invalid blob size");
    std::vector<std::byte> out(static_cast<std::size_t>(len));
    in.seekg(0);
    check(bool(in.read(reinterpret_cast<char *>(out.data()), len)), "Truncated input");
    return out;
}
Trace trace(const Rig &rig)
{
    Trace out;
    auto segment = [&](const char *name, int frames, glm::vec2 speed, float crouch, bool cycle) {
        check(rig.has_clip(name), "Trace clip missing");
        for (int i = 0; i < frames; ++i) {
            Frame f;
            f.pose = rig.rest();
            f.cut = !i;
            f.query.traj_02 = speed * .2f;
            f.query.traj_04 = speed * .4f;
            f.query.crouch = crouch;
            const double t = cycle ? out.size() * dt : std::min<double>(i * dt, rig.duration(name));
            rig.overlay(f.pose, name, t, Rig::Layer::locomotion, cycle);
            out.push_back(f);
        }
    };
    for (int i = 0; i < 32; ++i)
        segment(i % 2 ? "TP_Core_RunW_LB" : "TP_Core_RunE_LB", 3 + i % 4, {i % 2 ? -510.f : 510.f, 0}, 0,
                true);
    for (int i = 0; i < 3; ++i) {
        segment("TP_Core_WalkN_LB", 9, {0, 250}, 0, true);
        segment("TP_Core_RunN_LB", 12, {0, 520}, 0, true);
        segment("TP_Core_CrouchWalkN_LB", 12, {0, 145}, 1, true);
        for (int c = 0; c < 2; ++c) {
            segment(c ? "TP_Core_Crouch_Jump_LB" : "TP_Core_Jump_LB", 10, {}, float(c), false);
            segment(c ? "TP_Core_CrouchFalling_LB" : "TP_Core_Falling_LB", 12, {}, float(c), true);
            segment(c ? "TP_Core_CrouchPose_LB" : "TP_Core_JumpLand_LB", 12, {}, float(c), false);
            for (int j = 0; j < 12; ++j)
                rig.local_additive(out[out.size() - 12 + j].pose,
                                   c ? "TP_Core_Crouch_JumpLandAdd" : "TP_Core_JumpLandAdd_LB",
                                   c ? "TP_Core_CrouchPose" : "TP_Core_IdlePose_LB", j * dt,
                                   Rig::Layer::locomotion, .65f);
            segment(c ? "TP_Core_CrouchTurnW90_LB" : "TP_Core_TurnE90_LB", 4, {}, float(c), false);
            segment("TP_Core_RunE_LB", 12, {400, 0}, 0, true);
        }
    }
    return out;
}
// Hold outgoing pose/velocity, exponentially decay the velocity (60 ms half-life)
// and smoothstep to the incoming pose over the same 120 ms transition budget.
struct Dead {
    Pose start{};
    std::array<glm::vec3, max_bones> vel{}, av{};
    float t{1.f};
    void trigger(const Pose &a, const Pose &prev, std::span<const unsigned> bones)
    {
        start = a;
        t = 0;
        for (auto i : bones) {
            vel[i] = (a.joints[i].translation - prev.joints[i].translation) / dt;
            auto q = glm::normalize(a.joints[i].rotation * glm::inverse(prev.joints[i].rotation));
            if (q.w < 0.f)
                q = -q;
            const glm::vec3 v(q.x, q.y, q.z);
            const float l = glm::length(v);
            av[i] = l < 1e-6f ? glm::vec3{} : v * (2 * std::atan2(l, q.w) / (l * dt));
        }
    }
    void apply(Pose &p, std::span<const unsigned> bones)
    {
        t += dt;
        if (t >= window)
            return;
        const float u = t / window, w = u * u * (3.f - 2.f * u);
        constexpr float lambda = .69314718f / .06f;
        const float dx = -std::expm1(-lambda * t) / lambda;
        for (auto i : bones) {
            const auto v = av[i];
            const float l = glm::length(v);
            auto q = start.joints[i].rotation;
            if (l > 1e-6f)
                q = glm::angleAxis(l * dx, v / l) * q;
            auto &dst = p.joints[i];
            if (glm::dot(q, dst.rotation) < 0.f)
                q = -q;
            dst.rotation = glm::normalize(glm::slerp(q, dst.rotation, w));
            dst.translation = glm::mix(start.joints[i].translation + dx * vel[i], dst.translation, w);
        }
    }
};
struct Actor {
    Pose prev{}, last{};
    Inertializer inert;
    Dead dead;
    std::array<glm::vec3, 2> last_foot{}, step{};
    MotionMatch match{};
    std::array<glm::mat4, max_bones> world{};
};
struct Stats {
    std::vector<float> lag, accel, step, over;
};
float p95(std::vector<float> v)
{
    std::sort(v.begin(), v.end());
    return v[(v.size() - 1) * 95 / 100];
}
void run(const Rig &rig, const Trace &frames, const MotionMatcher &mm, int count, bool dead)
{
    std::vector<Actor> actors(count);
    for (auto &a : actors)
        a.last = a.prev = frames.front().pose;
    const auto names = rig.names();
    const auto index = [&](auto n) {
        auto i = std::ranges::find(names, n);
        check(i != names.end(), "Missing foot");
        return i - names.begin();
    };
    const std::array feet{index("L_Foot"), index("R_Foot")};
    Stats stats;
    using Clock = std::chrono::steady_clock;
    using US = std::chrono::duration<double, std::micro>;
    std::vector<double> times;
    times.reserve(frames.size());
    std::size_t growth{};
    for (int i = 0; i < int(frames.size()); ++i) {
        const auto &f = frames[i];
        const auto begin = Clock::now();
        auto prior = allocations;
        counting = true;
        for (auto &a : actors) {
            Pose out = f.pose;
            if (f.cut) {
                if (dead)
                    a.dead.trigger(a.last, a.prev, rig.animated());
                else
                    a.inert.trigger(a.last, a.prev, dt, out, window, rig.animated());
            }
            if (dead)
                a.dead.apply(out, rig.animated());
            else
                a.inert.apply(out, dt, rig.animated());
            if (i % 8 == 0)
                a.match = mm.match(f.query, a.match.clip, a.match.phase);
            rig.matrices(out, a.world);
            a.prev = a.last;
            a.last = out;
        }
        counting = false;
        growth += allocations - prior;
        times.push_back(US(Clock::now() - begin).count());
        auto &a = actors.front();
        std::array<glm::mat4, max_bones> target;
        rig.matrices(f.pose, target);
        for (std::size_t j = 0; j < feet.size(); ++j) {
            auto pos = glm::vec3(a.world[feet[j]][3]);
            auto d = pos - a.last_foot[j];
            if (i > 1) {
                const auto goal = glm::vec3(target[feet[j]][3]);
                const auto to_goal = goal - a.last_foot[j];
                const float len = glm::length(to_goal);
                stats.over.push_back(len > 1e-4f ? std::max(0.f, glm::dot(pos - goal, to_goal / len)) : 0.f);
                stats.lag.push_back(glm::length(pos - goal));
                stats.accel.push_back(glm::length(d - a.step[j]));
                stats.step.push_back(glm::length(d));
            }
            a.last_foot[j] = pos;
            a.step[j] = d;
        }
        for (unsigned b : rig.animated()) {
            float n = glm::length(a.last.joints[b].rotation);
            check(std::isfinite(n) && std::abs(n - 1.f) < .002f &&
                      std::isfinite(glm::length(a.last.joints[b].translation)),
                  "Nonfinite or invalid pose");
        }
    }
    std::sort(times.begin(), times.end());
    check(!growth, "Allocation in measured pose/match/FK loop");
    std::printf("%s actors=%d frames=%zu CPU us median=%.1f p95=%.1f; foot step/accel/lag p95 cm=%.3f %.3f "
                "%.3f; peak overshoot cm=%.3f; alloc=%zu\n",
                dead ? "dead" : "quintic", count, frames.size(), times[times.size() / 2],
                times[(times.size() - 1) * 95 / 100], p95(stats.step), p95(stats.accel), p95(stats.lag),
                *std::max_element(stats.over.begin(), stats.over.end()), growth);
}
} // namespace
void *operator new(std::size_t n)
{
    if (counting)
        ++allocations;
    if (auto *p = std::malloc(n ? n : 1))
        return p;
    throw std::bad_alloc();
}
void operator delete(void *p) noexcept
{
    std::free(p);
}
void operator delete(void *p, std::size_t) noexcept
{
    std::free(p);
}
int main(int argc, char **argv)
try {
    check(argc == 2, "Pass a directory with the extracted core-motion blobs");
    const std::filesystem::path root = argv[1];
    av::assets::Pack pack;
    for (auto name : {"rig.json", "models.bin"})
        pack.blobs.push_back({name, bytes(root / name)});
    Rig rig(pack);
    std::ifstream in(root / "locomotion.json");
    auto loco = Locomotion::from_json(nlohmann::json::parse(in));
    MotionMatcher mm;
    mm.build(loco.build_motion_features(rig));
    check(mm.size() > 0, "Empty motion database");
    std::printf("candidates=%zu bones=%zu\n", mm.size(), rig.names().size());
    const auto rest = rig.rest();
    const auto splitter = std::ranges::find(rig.names(), "Splitter") - rig.names().begin();
    auto masked = rest;
    rig.local_additive(masked, "TP_Core_Crouch_JumpAdd_UB", "TP_Core_CrouchPose_UB", .1, Rig::Layer::upper,
                       1.f);
    check(masked.joints[splitter].translation == rest.joints[splitter].translation &&
              masked.joints[splitter].rotation == rest.joints[splitter].rotation,
          "UB changed Splitter");
    auto neutral = rest;
    rig.local_additive(neutral, "TP_Core_CrouchPose", "TP_Core_CrouchPose", 0, Rig::Layer::locomotion, 1);
    for (auto i : rig.animated()) {
        check(glm::length(neutral.joints[i].translation - rest.joints[i].translation) < 1e-5f &&
                  std::abs(glm::dot(glm::normalize(neutral.joints[i].rotation),
                                    glm::normalize(rest.joints[i].rotation))) > .99999f,
              "Reference applied to itself is not neutral");
    }
    std::set<std::string_view> hits;
    for (int z = 0; z < 3; ++z)
        for (int d = 0; d < 4; ++d)
            for (unsigned v = 0; v < 3; ++v) {
                const auto clip =
                    av::anim::reaction(static_cast<av::anim::Region>(z), static_cast<av::anim::Side>(d), v);
                check(rig.has_clip(clip), "Missing reaction");
                hits.insert(clip);
                auto p = rig.rest();
                rig.overlay(p, clip, rig.duration(clip) * .4, Rig::Layer::reaction);
                for (auto i : rig.animated())
                    check(std::isfinite(glm::length(p.joints[i].rotation)), "Invalid hit");
            }
    check(hits.size() == 35, "Expected all 35 reactions");
    using namespace av::anim;
    check(side({1, Region::body, 0, 1}, 0) == Side::front && side({1, Region::leg, 1, 0}, 0) == Side::left &&
              side({1, Region::head, 0, -1}, 0) == Side::back &&
              side({1, Region::body, -1, 0}, 0) == Side::right &&
              side({1, Region::head, 1, 0}, 1.57079633f) == Side::front,
          "Yaw/zone mapping");
    const auto frames = trace(rig);
    std::size_t rigs = 0;
    for (const auto &item : std::filesystem::directory_iterator(root / "models")) {
        av::assets::Pack p;
        for (auto name : {"rig.json", "models.bin"})
            p.blobs.push_back({name, bytes(item.path() / name)});
        Rig model(p);
        model.map_from(rig);
        for (std::size_t i = 0; i < frames.size(); ++i) {
            auto original = frames[i].pose;
            const auto clip = av::anim::reaction(static_cast<av::anim::Region>(i % 3),
                                                 static_cast<av::anim::Side>((i / 3) % 4), unsigned(i / 12));
            rig.overlay(original, clip, rig.duration(clip) * .35, Rig::Layer::reaction);
            auto out = model.remap(original, true);
            std::array<glm::mat4, max_bones> palette;
            model.matrices(out, palette);
            model.plant_feet(palette, (i % 3 == 0 ? -.785398f : i % 3 == 1 ? .785398f : 0.f));
            for (std::size_t j = 0; j < model.names().size(); ++j) {
                check(std::isfinite(glm::length(out.joints[j].translation)) &&
                          std::abs(glm::length(out.joints[j].rotation) - 1.f) < .002f,
                      "Bad retargeted quaternion");
                for (unsigned c = 0; c < 4; ++c)
                    check(std::isfinite(glm::length(palette[j][c])), "Bad projected rig");
            }
        }
        ++rigs;
    }
    check(rigs == 8, "Expected eight local agents");
    std::printf("retarget=8 x %zu frames, all finite\n", frames.size());
    for (int n : {1, 20}) {
        run(rig, frames, mm, n, false);
        run(rig, frames, mm, n, true);
    }
    return 0;
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
