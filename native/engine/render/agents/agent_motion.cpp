#include "agent_motion.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace av::agents {

void ReloadPosture::bind(std::span<const std::string> names)
{
    count_ = 0;
    reset();
    stance_at_ = -1.;
    delta_ = {};
    torso_chain_.clear();
    grip_chain_.clear();
    for (auto bone : {"Spine1", "Spine2", "Spine3", "Spine4", "Neck", "Head"}) {
        const auto it = std::ranges::find(names, bone);
        if (it != names.end() && static_cast<std::size_t>(it - names.begin()) < max_bones)
            spine_[count_++] = static_cast<unsigned>(it - names.begin());
    }
}

void ReloadPosture::prepare(const Rig& rig)
{
    bind(rig.names());
    if (!rig.has_clip("TP_idle") || !rig.has_clip("TP_crouch")) return;
    const auto names = rig.names();
    const auto joint = [&](std::string_view name) {
        const auto it = std::ranges::find(names, name);
        return it == names.end() ? -1 : static_cast<int>(it - names.begin());
    };
    const int split = joint("Splitter"), l = joint("L_Clavicle"), r = joint("R_Clavicle");
    const int socket = joint("R_WeaponPoint");
    const auto parents = rig.parents();
    if (split >= 0 && l >= 0 && r >= 0 && socket >= 0 && parents[l] == parents[r]) {
        const auto chain = [&](int leaf) {
            std::vector<unsigned> path;
            for (; leaf >= 0 && leaf != split; leaf = parents[leaf]) path.push_back(leaf);
            if (leaf != split) path.clear();
            std::ranges::reverse(path);
            return path;
        };
        torso_chain_ = chain(parents[r]);
        grip_chain_ = chain(socket);
        if (std::ranges::find(grip_chain_, unsigned(r)) == grip_chain_.end()) torso_chain_.clear();
        clavicles_ = {unsigned(l), unsigned(r)};
    }
    auto standing = rig.rest(), crouching = standing;
    rig.overlay(standing, "TP_idle", 0., Rig::Layer::upper);
    rig.overlay(crouching, "TP_crouch", 0., Rig::Layer::upper);
    bases(standing, crouching);
}

static glm::quat chain_rotation(const Pose& pose, std::span<const unsigned> chain)
{
    glm::quat q(1,0,0,0);
    for (auto i : chain) q = q * pose.joints[i].rotation;
    return glm::normalize(q);
}

void ReloadPosture::bases(const Pose& standing, const Pose& crouching)
{
    if (!torso_chain_.empty()) {
        grip_delta_ = glm::normalize(chain_rotation(crouching, grip_chain_) *
                                     glm::inverse(chain_rotation(standing, grip_chain_)));
        if (grip_delta_.w < 0.f) grip_delta_ = -grip_delta_;
    }
    for (unsigned j = 0; j < count_; ++j) {
        const auto& a = standing.joints[spine_[j]];
        const auto& b = crouching.joints[spine_[j]];
        auto q = glm::normalize(b.rotation * glm::inverse(a.rotation));
        if (q.w < 0.f) q = -q;
        delta_[j] = {b.translation - a.translation, q};
    }
}

float ReloadPosture::amount(float target, double now)
{
    target = std::isfinite(target) ? std::clamp(target, 0.f, 1.f) : 0.f;
    const double dt = now - stance_at_;
    // 95% of a step in 0.15 s; keep the intermediate value on another Ctrl edge.
    if (stance_at_ < 0. || dt < 0. || dt > .25) stance_ = target;
    else stance_ = std::lerp(stance_, target, static_cast<float>(-std::expm1(-dt / .05)));
    stance_at_ = now;
    return stance_;
}

void ReloadPosture::apply(Pose& pose, float weight) const
{
    if (!(weight > 0.f)) return;
    const auto before = chain_rotation(pose, torso_chain_);
    for (unsigned j = 0; j < count_; ++j) {
        auto& dst = pose.joints[spine_[j]];
        dst.translation += delta_[j].translation * weight;
        dst.rotation = glm::normalize(glm::slerp(glm::quat(1,0,0,0), delta_[j].rotation, weight) * dst.rotation);
    }
    if (!torso_chain_.empty()) {
        // Both arm chains share one rigid change about the shoulder centre. Keep the
        // authored stand-to-crouch grip direction, not the extra rotation of the spine.
        // Moving the hands independently here would break magazine contact.
        const auto aim = glm::slerp(glm::quat(1,0,0,0), grip_delta_, weight);
        const auto q = glm::normalize(glm::inverse(chain_rotation(pose, torso_chain_)) * aim * before);
        const auto mid = (pose.joints[clavicles_[0]].translation + pose.joints[clavicles_[1]].translation) * .5f;
        for (auto i : clavicles_) {
            auto& arm = pose.joints[i];
            arm.translation = mid + q * (arm.translation - mid);
            arm.rotation = glm::normalize(q * arm.rotation);
        }
    }
}

void ReloadPosture::capture(const Pose& pose, double now)
{
    for (unsigned i = 0; i < count_; ++i) last_[i] = pose.joints[spine_[i]];
    sampled_ = now;
}

void ReloadPosture::release(Pose& pose, double now)
{
    if (sampled_ < 0.) return;
    const auto t = float((now - sampled_) / .12);
    if (!(t >= 0.f && t < 1.f)) { reset(); return; }
    const float weight = t * t * (3.f - 2.f * t);
    for (unsigned i = 0; i < count_; ++i) {
        auto& dst = pose.joints[spine_[i]];
        dst.translation = glm::mix(last_[i].translation, dst.translation, weight);
        dst.rotation = glm::normalize(glm::slerp(last_[i].rotation, dst.rotation, weight));
    }
}

namespace {

bool finite_vec3(const glm::vec3& v) noexcept
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool finite_quat(const glm::quat& q) noexcept
{
    return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z);
}

glm::quat safe_normalize(const glm::quat& q) noexcept
{
    const float len2 = glm::dot(q, q);
    if (!(len2 > 1e-12f) || !std::isfinite(len2)) return glm::quat(1.f, 0.f, 0.f, 0.f);
    return q / std::sqrt(len2);
}

void quat_to_axis_angle(glm::quat q, glm::vec3& axis, float& angle) noexcept
{
    q = safe_normalize(q);
    if (q.w < 0.f) q = -q;
    const float sin_half = std::sqrt(std::max(0.f, q.x * q.x + q.y * q.y + q.z * q.z));
    if (sin_half < 1e-5f) {
        axis = glm::vec3(0.f, 1.f, 0.f);
        angle = 0.f;
        return;
    }
    axis = glm::vec3(q.x, q.y, q.z) / sin_half;
    angle = 2.f * std::atan2(sin_half, std::clamp(q.w, -1.f, 1.f));
}

float smoothstep01(float x) noexcept
{
    const float t = std::clamp(x, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

} // namespace

void Inertializer::reset() noexcept
{
    bones_ = {};
    active_ = false;
}

float Inertializer::quintic_decay(float x0, float v0, float t, float t1) noexcept
{
    if (!(t1 > 1e-5f) || !std::isfinite(t1) || !std::isfinite(x0) ||
        !std::isfinite(v0) || !std::isfinite(t) || x0 == 0.f || t >= t1) return 0.f;
    if (t <= 0.f) return x0;
    // Solve for a positive distance. Shorten the blend at high approach speed
    // instead of switching to a cubic with a discontinuous initial velocity.
    const float x = std::abs(x0);
    const float v = std::min(0.f, x0 < 0.f ? -v0 : v0);
    if (v < 0.f) t1 = std::min(t1, -5.f * x / v);
    if (t >= t1) return 0.f;
    const float u = t / t1, tail = 1.f - u;
    const float vt = v * t1;
    const float at2 = std::max(0.f, -8.f * vt - 20.f * x);
    const float out = tail * tail * tail *
        (x + u * (3.f*x + vt + u * (6.f*x + 3.f*vt + .5f*at2)));
    return std::isfinite(out) ? std::copysign(std::max(0.f, out), x0) : 0.f;
}

void Inertializer::trigger(const Pose& from, const Pose& prev_from, double from_dt,
                           const Pose& to, float duration_s,
                           std::span<const unsigned> bones) noexcept
{
    if (!std::isfinite(duration_s)) return reset();
    const float duration = std::clamp(duration_s, 0.04f, 0.35f);
    const float inv_dt = (from_dt > 1e-4 && from_dt < 0.25) ? float(1.0 / from_dt) : 0.f;
    bool any = false;
    for (const unsigned idx : bones) {
        if (idx >= max_bones) continue;
        const auto& a = from.joints[idx];
        const auto& p = prev_from.joints[idx];
        const auto& b = to.joints[idx];
        if (!finite_vec3(a.translation) || !finite_vec3(b.translation) ||
            !finite_quat(a.rotation) || !finite_quat(b.rotation)) {
            bones_[idx].active = false;
            continue;
        }
        auto& off = bones_[idx];
        off.x0 = a.translation - b.translation;
        if (inv_dt > 0.f && finite_vec3(p.translation)) {
            off.v0 = glm::clamp((a.translation - p.translation) * inv_dt,
                                glm::vec3(-400.f), glm::vec3(400.f));
        } else {
            off.v0 = {};
        }
        const glm::quat dq = safe_normalize(a.rotation * glm::inverse(safe_normalize(b.rotation)));
        quat_to_axis_angle(dq, off.axis, off.angle0);
        off.av0 = 0.f;
        if (inv_dt > 0.f && finite_quat(p.rotation)) {
            glm::vec3 axis{};
            float angle{};
            quat_to_axis_angle(a.rotation * glm::inverse(safe_normalize(p.rotation)), axis, angle);
            off.av0 = std::clamp(angle * glm::dot(axis, off.axis) * inv_dt, -20.f, 20.f);
        }
        const bool meaningful = glm::dot(off.x0, off.x0) > 1e-4f || off.angle0 > 1e-3f;
        off.elapsed = 0.f;
        off.duration = duration;
        off.active = meaningful;
        any |= meaningful;
    }
    active_ = any;
}

void Inertializer::apply(Pose& pose, double dt, std::span<const unsigned> bones) noexcept
{
    if (!active_) return;
    if (!(dt >= 0.0 && dt < 0.25)) {
        reset();
        return;
    }
    const float fdt = static_cast<float>(dt);
    bool any = false;
    for (const unsigned idx : bones) {
        if (idx >= max_bones) continue;
        auto& off = bones_[idx];
        if (!off.active) continue;
        off.elapsed += fdt;
        if (off.elapsed >= off.duration) {
            off.active = false;
            continue;
        }
        const glm::vec3 dx{
            quintic_decay(off.x0.x, off.v0.x, off.elapsed, off.duration),
            quintic_decay(off.x0.y, off.v0.y, off.elapsed, off.duration),
            quintic_decay(off.x0.z, off.v0.z, off.elapsed, off.duration),
        };
        const float da = quintic_decay(off.angle0, off.av0, off.elapsed, off.duration);
        if (finite_vec3(dx)) {
            pose.joints[idx].translation += dx;
        }
        if (std::isfinite(da) && std::abs(da) > 1e-5f) {
            const glm::quat dq = glm::angleAxis(da, off.axis);
            pose.joints[idx].rotation = safe_normalize(dq * pose.joints[idx].rotation);
        }
        any = true;
    }
    active_ = any;
}

float MotionMatcher::feature_cost(const MotionQuery& q, const MotionFeature& c) noexcept
{
    const auto sq = [](glm::vec2 d) { return glm::dot(d, d); };
    // Weighted pose cost (foot positions/velocities + crouch) and trajectory cost (+0.2s, +0.4s).
    const float pose_cost =
        0.75f * sq(q.foot_l - c.foot_l) +
        0.75f * sq(q.foot_r - c.foot_r) +
        0.04f * sq(q.foot_l_vel - c.foot_l_vel) +
        0.04f * sq(q.foot_r_vel - c.foot_r_vel) +
        0.08f * sq(q.pelvis_vel - c.pelvis_vel) +
        1800.f * (q.crouch - c.crouch) * (q.crouch - c.crouch);
    const float traj_cost =
        0.45f * sq(q.traj_02 - c.traj_02) +
        0.30f * sq(q.traj_04 - c.traj_04);
    const float total = pose_cost + traj_cost;
    return std::isfinite(total) ? total : 1e30f;
}

MotionMatch MotionMatcher::match(const MotionQuery& query,
                                 unsigned current_clip, float current_phase,
                                 float hysteresis, unsigned recently_left) const noexcept
{
    MotionMatch best{};
    if (features_.empty()) return best;
    float best_cost = 1e30f;
    float current_cost = 1e30f;
    const MotionFeature* current_feat = nullptr;
    for (const auto& f : features_) {
        if (f.clip == recently_left && f.clip != current_clip) continue;
        const float cost = feature_cost(query, f);
        if (cost < best_cost) {
            best_cost = cost;
            best = {true, f.clip, f.phase, cost};
        }
        if (f.clip == current_clip && std::abs(std::remainder(f.phase - current_phase, 1.f)) < 0.08f &&
            cost < current_cost) {
            current_cost = cost;
            current_feat = &f;
        }
    }
    if (current_feat && best.valid &&
        (best.clip != current_clip || std::abs(std::remainder(best.phase - current_phase, 1.f)) >= 0.08f)) {
        const float h = std::clamp(hysteresis, 0.f, 0.5f);
        if (best.cost >= current_cost * (1.f - h) - 10.f) {
            best = {true, current_feat->clip, current_feat->phase, current_cost};
        }
    }
    return best;
}

void apply_breathing(Pose& pose, std::span<const std::string> names,
                     double seconds, unsigned actor_id, float crouch,
                     float weight) noexcept
{
    if (!(weight > 1e-3f) || !std::isfinite(seconds)) return;
    const float w = std::clamp(weight, 0.f, 1.f);
    const float freq = crouch > 0.5f ? 0.34f : 0.28f;
    const float phase = float(seconds) * freq * 2.f * std::numbers::pi_v<float>
        + float(actor_id % 97) * 1.73f;
    const float breath = std::sin(phase);
    const float sway = std::sin(phase * 0.5f + 0.8f);
    const float deg = std::numbers::pi_v<float> / 180.f;
    for (std::size_t i = 0; i < names.size() && i < max_bones; ++i) {
        const auto& n = names[i];
        float pitch = 0.f, roll = 0.f;
        if (n == "Spine2") {
            pitch = breath * 0.65f * deg * w;
            roll = sway * 0.35f * deg * w;
        } else if (n == "Spine3") {
            pitch = breath * 0.55f * deg * w;
            roll = -sway * 0.25f * deg * w;
        } else if (n == "Head") {
            pitch = -breath * 0.40f * deg * w;
        } else {
            continue;
        }
        const glm::quat dq = glm::angleAxis(pitch, glm::vec3(0.f, 1.f, 0.f)) *
                             glm::angleAxis(roll, glm::vec3(1.f, 0.f, 0.f));
        pose.joints[i].rotation = safe_normalize(pose.joints[i].rotation * dq);
    }
}

float hit_react_weight(double elapsed, double duration) noexcept
{
    if (!(duration > 0.0) || elapsed < 0.0 || elapsed >= duration || !std::isfinite(elapsed)) {
        return 0.f;
    }
    const float t = static_cast<float>(elapsed / duration);
    return smoothstep01(t / 0.08f) * (1.f - smoothstep01((t - 0.55f) / 0.45f));
}

} // namespace av::agents
