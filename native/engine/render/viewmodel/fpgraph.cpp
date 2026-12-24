#include "fpgraph.hpp"

#include <functional>
#include <numeric>

namespace av::vm {
using nlohmann::json;
namespace {

std::vector<int> indices(const json& names, const Rig& rig)
{
    std::vector<int> result;
    result.reserve(names.size());
    for (const auto& name : names) {
        result.push_back(rig.index(name.get<std::string>()));
    }
    return result;
}

glm::quat nlerp(glm::quat x, glm::quat y, float weight)
{
    return glm::normalize(x * (1 - weight) + y * (glm::dot(x, y) < 0 ? -weight : weight));
}

struct Axis {
    int cells;
    int base;
    float fraction;
};

Axis axis(const json& spec, float input)
{
    const auto cells = spec.at("grid").get<int>();
    const auto low = spec.at("min").get<float>();
    const auto high = spec.at("max").get<float>();
    if (cells <= 0 || cells > 1024 || !(high > low)) {
        throw std::runtime_error("Invalid fpgraph blend axis");
    }
    const auto scaled = (std::clamp(input, low, high) - low) / (high - low) * cells;
    const auto base = static_cast<int>(scaled);
    return {cells, base, scaled - base};
}

// port: app/site/aim-ads/graph-runtime.mjs:8 (x0) @f74986c
std::vector<std::pair<unsigned, float>> blend_weights(const json& space, glm::vec2 input)
{
    const auto& axes = space.at("axes");
    const auto x = axis(axes.at(0), input.x);
    const auto y = axis(axes.at(1), input.y);
    std::vector<std::pair<unsigned, float>> weights;
    const auto add = [&](int i, int j, float alpha) {
        if (i > x.cells || j > y.cells || alpha <= 0) {
            return;
        }
        for (const auto& sample : space.at("grid").at(j * (x.cells + 1) + i)) {
            const auto index = sample.at(0).get<unsigned>();
            const auto weight = sample.at(1).get<float>() * alpha;
            if (weight <= 0) {
                continue;
            }
            const auto it = std::ranges::find(weights, index, &std::pair<unsigned, float>::first);
            if (it == weights.end()) {
                weights.emplace_back(index, weight);
            } else {
                it->second += weight;
            }
        }
    };
    add(x.base, y.base + 1, (1 - x.fraction) * y.fraction);
    add(x.base + 1, y.base + 1, x.fraction * y.fraction);
    add(x.base, y.base, (1 - x.fraction) * (1 - y.fraction));
    add(x.base + 1, y.base, x.fraction * (1 - y.fraction));
    std::erase_if(weights, [](const auto& item) { return item.second < .00001f; });
    const auto total = std::accumulate(weights.begin(), weights.end(), 0.f,
        [](float sum, const auto& item) { return sum + item.second; });
    for (auto& item : weights) {
        item.second /= total;
    }
    return weights;
}

}

// port: app/site/aim-ads/graph-runtime.mjs:8 (en) @f74986c
// port: app/site/next/js/DXHU7cEs.js:17 (tn, Kn) @f74986c
PackedClip read_packed_clip(const json& manifest, std::span<const std::byte> bytes,
                            const std::string& key, const json& spec, const Rig& rig,
                            bool default_loop)
{
    PackedClip clip;
    clip.rate = spec.value("rateScale", spec.value("rate", 1.f));
    clip.blend_out = spec.value("blendOut", 0.f);
    clip.local = spec.value("space", "") == "local";
    clip.loop = spec.value("loop", default_loop);
    if (spec.value("format", "") == "trs32") {
        clip.tracks = read_clip(spec, section(manifest, bytes, key + ".anim"), rig);
        return clip;
    }
    clip.tracks.bones = indices(spec.at("bones"), rig);
    clip.held_bones = indices(spec.at("hold"), rig);
    clip.scale_bones = indices(spec.value("scaleBones", json::array()), rig);
    clip.tracks.count = spec.at("frames").get<std::size_t>();
    clip.tracks.duration = spec.at("duration").get<float>();
    const auto ts = manifest.at("tScale").get<float>();
    const auto qs = manifest.at("qScale").get<float>();
    if (!(ts > 0) || !(qs > 0) || clip.tracks.count == 0) {
        throw std::runtime_error("Invalid quantized viewmodel clip");
    }
    auto animated = section(manifest, bytes, key + ".anim");
    const auto frame_size = clip.tracks.bones.size() * 7;
    if (frame_size && clip.tracks.count > animated.size() / sizeof(std::int16_t) / frame_size) {
        throw std::runtime_error("Truncated quantized viewmodel frames");
    }
    const auto raw = take<std::int16_t>(animated, clip.tracks.count * frame_size);
    clip.tracks.values.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        clip.tracks.values.push_back(raw[i] / (i % 7 < 3 ? ts : qs));
    }
    auto held = section(manifest, bytes, key + ".hold");
    clip.held = take<float>(held, clip.held_bones.size() * 7);
    if (!clip.scale_bones.empty()) {
        auto scales = section(manifest, bytes, key + ".scale");
        if (clip.tracks.count > scales.size() / sizeof(glm::vec3) / clip.scale_bones.size()) {
            throw std::runtime_error("Truncated viewmodel scale frames");
        }
        clip.scales = take<glm::vec3>(scales, clip.tracks.count * clip.scale_bones.size());
    }
    return clip;
}

// port: app/site/aim-ads/graph-runtime.mjs:8 (en.sample) @f74986c
void PackedClip::sample(float time, Pose& pose) const
{
    if (tracks.stride == 10) {
        tracks.sample(time, loop, pose);
        return;
    }
    for (std::size_t i = 0; i < held_bones.size(); ++i) {
        if (held_bones[i] >= 0) {
            const auto* value = held.data() + i * 7;
            auto& bone = pose[held_bones[i]];
            bone.position = {value[0], value[1], value[2]};
            bone.rotation = quaternion({value[3], value[4], value[5], value[6]});
        }
    }
    const auto [a, b, alpha] = frames(time, tracks.duration, tracks.count, loop);
    for (std::size_t i = 0; i < tracks.bones.size(); ++i) {
        if (tracks.bones[i] < 0) {
            continue;
        }
        const auto* x = tracks.values.data() + (a * tracks.bones.size() + i) * 7;
        const auto* y = tracks.values.data() + (b * tracks.bones.size() + i) * 7;
        auto& bone = pose[tracks.bones[i]];
        bone.position = glm::mix(glm::vec3{x[0], x[1], x[2]}, glm::vec3{y[0], y[1], y[2]}, alpha);
        const glm::quat q0{x[6], x[3], x[4], x[5]};
        const glm::quat q1{y[6], y[3], y[4], y[5]};
        const auto q = q0 * (1 - alpha) + q1 * (glm::dot(q0, q1) < 0 ? -alpha : alpha);
        bone.rotation = glm::dot(q, q) > 0 ? glm::normalize(q) : glm::quat{1, 0, 0, 0};
    }
    for (std::size_t i = 0; i < scale_bones.size(); ++i) {
        if (scale_bones[i] >= 0) {
            const auto size = scale_bones.size();
            pose[scale_bones[i]].scale = glm::vec3{1} +
                glm::mix(scales[a * size + i], scales[b * size + i], alpha);
        }
    }
}

void blend_pose(Pose& pose, const Pose& target, float weight)
{
    for (std::size_t i = 0; i < pose.size(); ++i) {
        pose[i].position = glm::mix(pose[i].position, target[i].position, weight);
        pose[i].rotation = nlerp(pose[i].rotation, target[i].rotation, weight);
        pose[i].scale = glm::mix(pose[i].scale, target[i].scale, weight);
    }
}

// port: app/site/aim-ads/graph-runtime.mjs:8 (Pt, local additive) @f74986c
void apply_delta(Pose& pose, const Pose& delta, const Rig& rig, float weight, bool local)
{
    if (!(weight > 0)) {
        return;
    }
    std::vector<glm::quat> base(pose.size());
    std::vector<glm::quat> result(pose.size());
    const glm::quat identity{1, 0, 0, 0};
    for (std::size_t i = 0; i < pose.size(); ++i) {
        const auto parent = rig.parents[i];
        const auto q = nlerp(identity, delta[i].rotation, weight);
        if (local) {
            pose[i].rotation = q * pose[i].rotation;
        } else {
            base[i] = parent < 0 ? pose[i].rotation : base[parent] * pose[i].rotation;
            result[i] = q * base[i];
            pose[i].rotation = parent < 0 ? result[i]
                                          : glm::conjugate(result[parent]) * result[i];
        }
        pose[i].position += delta[i].position * weight;
        pose[i].scale *= glm::mix(glm::vec3{1}, delta[i].scale, weight);
    }
}

// port: app/site/next/js/DXHU7cEs.js:17 (equip playback) @f74986c
void apply_equip(Pose& pose, const PackedClip& clip, float seconds)
{
    const auto time = seconds * clip.rate;
    if (seconds < 0 || !(clip.rate > 0) || time >= clip.tracks.duration) {
        return;
    }
    auto target = pose;
    clip.sample(time, target);
    const auto weight = clip.blend_out > 0
        ? std::min(1.f, (clip.tracks.duration / clip.rate - seconds) / clip.blend_out) : 1.f;
    blend_pose(pose, target, weight);
}

FpGraph::FpGraph(const json& manifest, std::span<const std::byte> bytes, const Rig& rig,
                 bool locomotion_only)
    : spaces_(manifest.value("blendSpaces", json::object())), slots_(manifest.at("slots")),
      bones_(rig.bind.size())
{
    for (const auto& [name, spec] : manifest.at("clips").items()) {
        if (!spec.contains("absolute")) {
            clips_.emplace(name, read_packed_clip(manifest, bytes, name, spec, rig, locomotion_only));
        }
    }
    if (const auto fire = manifest.find("fire"); fire != manifest.end() && fire->is_string()) {
        fire_ = fire->get<std::string>();
    }
}

// port: app/site/aim-ads/graph-runtime.mjs (pn montage weight, _n.pose fireMontages) @f74986c
void FpGraph::apply_fire(Pose& pose, const Rig& rig, float seconds, float blend_in,
                         float blend_out) const
{
    const auto found = clips_.find(fire_);
    if (found == clips_.end() || !(seconds >= 0.0f) || !(found->second.rate > 0.0f)) {
        return;
    }
    const auto& clip = found->second;
    const float length = clip.tracks.duration / clip.rate;
    const auto ramp = [&](float t) {
        return blend_in > 0.0f ? std::clamp(t / blend_in, 0.0f, 1.0f) : 1.0f;
    };
    const float hold = std::max(0.0f, length - blend_out);
    const float weight = seconds < hold ? ramp(seconds)
        : blend_out > 0.0f ? ramp(hold) * std::max(0.0f, 1.0f - (seconds - hold) / blend_out)
                           : 0.0f;
    if (weight <= 1e-5f) {
        return;
    }
    Pose delta(bones_);
    clip.sample(std::min(seconds, length) * clip.rate, delta);
    apply_delta(pose, delta, rig, weight, clip.local);
}

Pose FpGraph::clip(std::string_view name, float seconds) const
{
    Pose delta(bones_);
    if (const auto found = clips_.find(std::string(name)); found != clips_.end()) {
        found->second.sample(seconds, delta);
    }
    return delta;
}

// port: app/site/aim-ads/graph-runtime.mjs:8 (wt, _n.aimPose) @f74986c
Pose FpGraph::aim(std::string_view space_name, glm::vec2 input) const
{
    const auto found = spaces_.find(space_name);
    Pose result(bones_);
    if (found == spaces_.end() || !std::isfinite(input.x) || !std::isfinite(input.y)) {
        return result;
    }
    const auto weights = blend_weights(*found, input);
    if (weights.empty()) {
        return result;
    }
    for (auto& bone : result) {
        bone = {{0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0}};
    }
    for (const auto& [index, weight] : weights) {
        const auto& name = found->at("samples").at(index);
        const auto sampled = clip(name.is_string() ? name.get<std::string>() : "", 0);
        for (std::size_t i = 0; i < sampled.size(); ++i) {
            auto& out = result[i];
            const auto& value = sampled[i];
            out.position += value.position * weight;
            out.rotation += glm::dot(out.rotation, value.rotation) < 0
                ? value.rotation * -weight : value.rotation * weight;
            out.scale += value.scale * weight;
        }
    }
    for (auto& bone : result) {
        bone.rotation = glm::normalize(bone.rotation);
    }
    return result;
}

namespace {

float step_towards(float current, float target, float dt, float duration)
{
    if (duration <= 0.0f || dt <= 0.0f) {
        return duration <= 0.0f ? target : current;
    }
    const float max_delta = dt / duration;
    if (target > current) {
        return std::min(target, current + max_delta);
    }
    return std::max(target, current - max_delta);
}

}

AirCurve::AirCurve(const json& curve) : hz_(curve.at("hz").get<float>())
{
    const auto& keys = curve.at("keys");
    if (!std::isfinite(hz_) || hz_ <= 0.f || hz_ > 240.f || !keys.is_array() ||
        keys.empty() || keys.size() > 1024) throw std::invalid_argument("Invalid air clip");
    keys_.reserve(keys.size());
    for (const auto& k : keys) {
        const auto v = k.get<std::array<float, 7>>();
        glm::vec3 p(v[0], v[1], v[2]);
        glm::quat q(v[6], v[3], v[4], v[5]);
        if (!std::isfinite(glm::length(p)) || glm::length(p) > 30.f ||
            !std::isfinite(glm::length(q)) || std::abs(glm::length(q) - 1.f) > .002f)
            throw std::invalid_argument("Invalid air key");
        keys_.push_back({p, glm::normalize(q)});
    }
}
glm::mat4 AirCurve::sample(float seconds, float weight, glm::vec3 pivot) const noexcept
{
    if (!(weight > 0) || !std::isfinite(seconds)) return glm::mat4(1);
    weight = std::min(weight, 1.f);
    const float t = std::clamp(seconds * hz_, 0.f, float(keys_.size() - 1));
    const auto i = static_cast<std::size_t>(t);
    const auto& a = keys_[i];
    const auto& b = keys_[std::min(i + 1, keys_.size() - 1)];
    const float u = t - float(i);
    const auto q = nlerp(glm::quat(1, 0, 0, 0), nlerp(a.rotation, b.rotation, u), weight);
    glm::mat4 transform = glm::mat4_cast(q);
    transform[3] = glm::vec4(weight * glm::mix(a.offset, b.offset, u) + pivot - q * pivot, 1.f);
    return transform;
}

bool InspectRestart::begin(std::int64_t tick, bool reset)
{
    if (reset || tick < 0 || previous_tick_ < 0) {
        restarting_ = false;
    } else if (tick != previous_tick_) {
        // Swap, not copy: this is the result of the previous blend, even after three quick presses.
        from_arms_.swap(shown_arms_);
        from_prop_.swap(shown_prop_);
        restarting_ = true;
    }
    previous_tick_ = tick;
    return restarting_;
}

void InspectRestart::finish(Pose& arms, Pose& prop, float elapsed, float blend_in)
{
    if (previous_tick_ < 0) return;
    if (restarting_) {
        // Zero-blend clips cut straight to frame zero normally; only bridge that cut on a restart.
        const float span = blend_in > 0.f ? blend_in : .12f;
        const float keep = 1.f - std::clamp(elapsed / span, 0.f, 1.f);
        if (keep > 0.f) {
            blend_pose(arms, from_arms_, keep);
            blend_pose(prop, from_prop_, keep);
        }
    }
    shown_arms_ = arms;
    shown_prop_ = prop;
}

float FpGraphState::begin_frame(float seconds, float previous, float equip_age)
{
    const bool first = previous < 0.f || seconds < previous;
    const float elapsed = seconds - previous;
    // A render hitch isn't a new equip. Clear a stale cached graph only if the
    // current equip actually began after this model was last drawn.
    if (first || (elapsed > .25f && equip_age >= 0.f && equip_age < elapsed)) *this = {};
    return first ? 0.f : std::min(.1f, elapsed);
}

void FpGraphState::update(float dt, float speed_mps, float run_speed_mps, bool grounded,
                          float crouch_alpha)
{
    const float clamped_dt = std::clamp(dt, 0.0f, 0.1f);
    const bool crouching = crouch_alpha > 0.5f;
    const bool moving = grounded && speed_mps > 0.05f;
    const float walk_threshold = run_speed_mps > 0.0f ? run_speed_mps * 0.65f : 3.5f;
    const bool running = moving && !crouching && speed_mps > walk_threshold;

    crouch_blend = step_towards(crouch_blend, crouching ? 1.0f : 0.0f, clamped_dt, 0.2f);
    move_blend = step_towards(move_blend, moving ? 1.0f : 0.0f, clamped_dt,
                              moving ? 0.3f : 0.2f);
    run_blend = step_towards(run_blend, running ? 1.0f : 0.0f, clamped_dt, 0.3f);

    if (!grounded) {
        if (was_grounded) {
            jump_time = 0.0f;
        } else {
            jump_time += clamped_dt;
        }
        jump_blend = step_towards(jump_blend, 1.0f, clamped_dt, 0.2f);
        land_blend = step_towards(land_blend, 0.0f, clamped_dt, 0.1f);
    } else {
        if (!was_grounded) {
            land_time = 0.0f;
            land_blend = std::max(land_blend, 0.5f);
        } else if (land_blend > 0.0f) {
            land_time += clamped_dt;
        }
        jump_blend = step_towards(jump_blend, 0.0f, clamped_dt, 0.1f);
        const bool keep_land = !was_grounded || (land_blend > 0.f && land_time < 0.3f && speed_mps < 1.5f);
        land_blend = step_towards(land_blend, keep_land ? 1.0f : 0.0f, clamped_dt,
                                  keep_land ? 0.1f : 0.5f);
    }
    was_grounded = grounded;
}

void StrideCycle::advance(float dt, float movement, float run, float crouch, float walk_seconds,
                          float run_seconds, bool ground_locomotion)
{
    if (!ground_locomotion) { weight = 0.f; return; }
    dt = std::clamp(dt, 0.f, .1f);
    // When there's no crouch clip use a quieter/slower walk, matching the
    // ratio between the game's crouched and walking speeds. Never change movement itself.
    const float gain = std::lerp(1.f, .35f / .6f, crouch);
    weight = step_towards(weight, movement * gain, dt, .12f);
    if (weight <= 0.f) { phase = 0.f; return; }
    const float hz = std::lerp(1.f / std::max(.05f, walk_seconds),
                               1.f / std::max(.05f, run_seconds), run);
    phase = std::fmod(phase + dt * hz * gain, 1.f);
}

StockStride::StockStride(const Clip& walk, const Clip& run, const Pose& rest)
    : walk_{walk, rest, rest}, run_{run, rest, rest}
{
    walk.sample(0.f, true, walk_.first);
    run.sample(0.f, true, run_.first);
    walk_.now = walk_.first;
    run_.now = run_.first;
}

void StockStride::apply(Pose& pose, const StrideCycle& cycle, float run)
{
    if (!(cycle.weight > 0.f)) return;
    if (run < 1.f) walk_.clip.sample(cycle.phase * seconds(false), true, walk_.now);
    if (run > 0.f) run_.clip.sample(cycle.phase * seconds(true), true, run_.now);
    for (std::size_t i = 0; i < pose.size(); ++i) {
        const auto rotation = [i](const Track& t) { return glm::conjugate(t.first[i].rotation) * t.now[i].rotation; };
        const auto shift = [i](const Track& t) { return t.now[i].position - t.first[i].position; };
        const auto q = run <= 0.f ? rotation(walk_) : run >= 1.f ? rotation(run_) :
            glm::slerp(rotation(walk_), rotation(run_), run);
        pose[i].position += glm::mix(shift(walk_), shift(run_), run) * cycle.weight;
        pose[i].rotation *= glm::slerp(glm::quat{1, 0, 0, 0}, q, cycle.weight);
    }
}

MeleeStride::MeleeStride(const json& manifest, std::span<const std::byte> bytes, const Rig& rig)
    : delta_(rig.bind.size()), other_(rig.bind.size()), base_world_(rig.bind.size()),
      result_world_(rig.bind.size())
{
    const auto load = [&](const char* key) {
        const auto& spec = manifest.at("additives").at(key);
        // This is the sparse component-space encoding used by the knife exporter.
        // Keep the existing raw walk fallback on unrelated custom animation formats.
        if (spec.value("space", "") == "local" || spec.value("format", "") == "trs32" ||
            !spec.value("scaleBones", json::array()).empty())
            throw std::invalid_argument("Unsupported melee stride encoding");
        Track track{read_packed_clip(manifest, bytes, key, spec,
                                     rig, true), std::vector<std::uint8_t>(rig.bind.size())};
        for (const auto& channel : {std::cref(track.clip.tracks.bones), std::cref(track.clip.held_bones)})
            for (int id : channel.get()) if (id >= 0) track.tracked[static_cast<std::size_t>(id)] = 1;
        if (!(std::isfinite(track.clip.tracks.duration) && track.clip.tracks.duration > 0.f &&
              std::isfinite(track.clip.rate) && track.clip.rate > 0.f) ||
            std::ranges::none_of(track.tracked, [](auto v) { return v != 0; }))
            throw std::invalid_argument("Invalid melee stride duration");
        return track;
    };
    walk_ = load("walkAdd");
    run_ = load("runAdd");
}

float MeleeStride::seconds(bool run) const noexcept
{
    const auto& c = (run ? run_ : walk_).clip;
    return c.tracks.duration / c.rate;
}

void MeleeStride::sample(Pose& pose, const Rig& rig, const Track& track, float phase, float weight)
{
    track.clip.sample(phase * track.clip.tracks.duration, delta_);
    // Melee packs store component-space rotation deltas for a sparse bone set.
    // Untracked children inherit the animated parent. Treating them as keyed
    // identities would undo Holoflare's single root track at the next bone.
    for (std::size_t i = 0; i < pose.size(); ++i) {
        auto& b = pose[i];
        const int parent = rig.parents[i];
        base_world_[i] = parent < 0 ? b.rotation : base_world_[parent] * b.rotation;
        if (!track.tracked[i]) {
            result_world_[i] = parent < 0 ? b.rotation : result_world_[parent] * b.rotation;
            continue;
        }
        const auto& d = delta_[i];
        result_world_[i] = nlerp(glm::quat(1, 0, 0, 0), d.rotation, weight) * base_world_[i];
        b.rotation = parent < 0 ? result_world_[i] : glm::conjugate(result_world_[parent]) * result_world_[i];
        b.position += d.position * weight;
    }
}

void MeleeStride::apply(Pose& pose, const Rig& rig, const StrideCycle& cycle, float run)
{
    if (!(cycle.weight > 0.f)) return;
    if (run <= 0.f || run >= 1.f) {
        sample(pose, rig, run <= 0.f ? walk_ : run_, cycle.phase, cycle.weight);
        return;
    }
    other_ = pose;
    sample(pose, rig, walk_, cycle.phase, cycle.weight);
    sample(other_, rig, run_, cycle.phase, cycle.weight);
    blend_pose(pose, other_, run);
}

void FpGraph::apply(Pose& pose, const Rig& rig, float seconds, float moving, float ads,
                    glm::vec2 aim_input, const FpGraphState* state, float loco_scale,
                    std::optional<glm::vec2> secondary_input, float secondary_alpha) const
{
    const auto& slots = slots_.contains("hip") ? slots_.at(ads > .5f ? "alt" : "hip") : slots_;
    const auto has_slot = [&](const char* slot) -> const PackedClip* {
        const auto name = slots.find(slot);
        if (name == slots.end() || !name->is_string()) {
            return nullptr;
        }
        const auto it = clips_.find(name->get<std::string>());
        return it != clips_.end() ? &it->second : nullptr;
    };
    const auto apply_slot = [&](const char* slot, float time_sec, float weight) {
        const float w = weight * loco_scale;
        if (w <= 1e-5f) {
            return;
        }
        if (const auto* found = has_slot(slot)) {
            Pose delta(bones_);
            found->sample(time_sec * found->rate, delta);
            apply_delta(pose, delta, rig, w, found->local);
        }
    };

    if (!state) {
        apply_slot("idleAdd", seconds, 1 - moving);
        apply_slot("walkAdd", seconds, moving);
    } else {
        const float idle_w = 1.0f - moving;
        const float crouch_w = state->crouch_blend;
        if (idle_w > 1e-5f) {
            if (has_slot("crouchIdleAdd")) {
                apply_slot("idleAdd", seconds, idle_w * (1.0f - crouch_w));
                apply_slot("crouchIdleAdd", seconds, idle_w * crouch_w);
            } else {
                apply_slot("idleAdd", seconds, idle_w);
            }
        }
        if (moving > 1e-5f) {
            const float stand_move_w = moving * (1.0f - crouch_w);
            const float crouch_move_w = moving * crouch_w;
            if (has_slot("runAdd")) {
                apply_slot("walkAdd", seconds, stand_move_w * (1.0f - state->run_blend));
                apply_slot("runAdd", seconds, stand_move_w * state->run_blend);
            } else {
                apply_slot("walkAdd", seconds, stand_move_w);
            }
            if (has_slot("crouchWalkAdd")) {
                apply_slot("crouchWalkAdd", seconds, crouch_move_w);
            } else {
                apply_slot("walkAdd", seconds, crouch_move_w);
            }
        }
        if (state->jump_blend > 1e-5f && has_slot("jumpAdd")) {
            apply_slot("jumpAdd", state->jump_time, state->jump_blend);
        }
        if (state->land_blend > 1e-5f && has_slot("jumpLandAdd")) {
            apply_slot("jumpLandAdd", state->land_time, state->land_blend);
        }
    }
    apply_delta(pose, aim(ads > .5f ? "aimPrimaryAlt" : "aimPrimary", aim_input), rig, 1);
    apply_delta(pose, aim(ads > .5f ? "aimSecondaryAlt" : "aimSecondary",
                          secondary_input.value_or(aim_input)),
                rig, secondary_alpha);
}

}
