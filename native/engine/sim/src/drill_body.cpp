#include "av/sim/drill_body.hpp"

#include "av/core/path_text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <glm/gtc/matrix_transform.hpp>
#include <numbers>
#include <span>
#include <stdexcept>

namespace av::sim {
namespace {

using nlohmann::json;

Vec3 vector(const json& value)
{
    return {value.at(0), value.at(1), value.at(2)};
}

std::vector<std::uint8_t> decode_base64(std::string_view encoded)
{
    constexpr std::string_view alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<std::uint8_t> bytes;
    bytes.reserve((encoded.size() * 3) / 4);
    unsigned value = 0;
    unsigned available = 0;
    for (const char c : encoded) {
        if (c == '=') {
            break;
        }
        const auto digit = alphabet.find(c);
        if (digit == alphabet.npos) {
            throw std::runtime_error("Invalid rig base64");
        }
        value = value * 64 + static_cast<unsigned>(digit);
        available += 6;
        if (available >= 8) {
            available -= 8;
            bytes.push_back(static_cast<std::uint8_t>((value >> available) & 0xff));
        }
    }
    return bytes;
}

template <class JointType>
std::vector<JointType> decode_joints(std::string_view posEncoded, std::string_view rotEncoded)
{
    const auto pos = decode_base64(posEncoded);
    const auto rot = decode_base64(rotEncoded);
    if (pos.size() % 6 != 0 || rot.size() % 8 != 0 || pos.size() / 6 != rot.size() / 8) {
        throw std::runtime_error("Invalid rig joint arrays");
    }
    const std::size_t count = pos.size() / 6;
    std::vector<JointType> result(count);
    for (std::size_t i = 0; i < count; ++i) {
        std::int16_t t[3]{};
        std::int16_t q[4]{};
        std::memcpy(t, pos.data() + i * 6, 6);
        std::memcpy(q, rot.data() + i * 8, 8);
        result[i].translation = {static_cast<double>(t[0]), static_cast<double>(t[1]),
                                 static_cast<double>(t[2])};
        result[i].orientation = {
            static_cast<double>(q[3]) / 32767.0,
            static_cast<double>(q[0]) / 32767.0,
            static_cast<double>(q[1]) / 32767.0,
            static_cast<double>(q[2]) / 32767.0,
        };
    }
    return result;
}

glm::dquat nlerp(const glm::dquat& a, const glm::dquat& b, double t)
{
    const auto oriented = glm::dot(a, b) < 0.0 ? -b : b;
    return glm::normalize(a + (oriented - a) * t);
}

bool is_loop_seam_track(std::string_view name)
{
    return name.starts_with("walk") || name.starts_with("run") || name.starts_with("crouchWalk");
}

bool is_native_motion(std::string_view motion)
{
    for (std::string_view prefix : {"stand", "crouch", "walk", "run", "jump", "fall", "land"}) {
        if (motion.starts_with(prefix)) {
            return true;
        }
    }
    return false;
}

std::string resolve_clip(const auto& clips, std::string_view base, std::string_view suffix)
{
    if (!suffix.empty()) {
        std::string key(base);
        key += suffix;
        if (clips.contains(key)) {
            return key;
        }
    }
    return std::string(base);
}

std::string crouch_motion(std::string_view key)
{
    const auto colon = key.find(':');
    const auto motion = key.substr(0, colon);
    const auto suffix = colon == key.npos ? std::string_view{} : key.substr(colon);
    std::string next = (motion == "stand" || motion == "crouch") ? "crouch" : "crouchWalk";
    if (!motion.empty() && motion != "stand" && motion != "crouch") {
        const char last = motion.back();
        if (last == 'E' || last == 'W' || last == 'S') {
            next += last;
        }
    }
    next += suffix;
    return next;
}

void decompose_world(const glm::dmat4& m, Vec3& center, glm::dquat& orientation)
{
    center = Vec3(m[3]);
    const Vec3 c0(m[0]);
    const Vec3 c1(m[1]);
    const Vec3 c2(m[2]);
    double sx = glm::length(c0);
    const double sy = glm::length(c1);
    const double sz = glm::length(c2);
    if (glm::determinant(glm::dmat3(m)) < 0.0) {
        sx = -sx;
    }
    const glm::dmat3 rot(c0 / sx, c1 / sy, c2 / sz);
    orientation = glm::normalize(glm::quat_cast(rot));
}

}

DrillBodies DrillBodies::load(const std::filesystem::path& file)
{
    std::ifstream stream(file);
    if (!stream) {
        throw std::runtime_error("Cannot open drill rules: " + av::path_text(file));
    }
    const auto data = json::parse(stream).at("hitboxes");
    DrillBodies result;
    result.sphereRadius_ = data.at("sphereRadius");
    const auto& shapes = data.at("shapes");
    if (shapes.size() != shapeCount) {
        throw std::runtime_error("Invalid humanoid hitbox count");
    }
    for (std::size_t i = 0; i < shapeCount; ++i) {
        const auto& shape = shapes.at(i);
        const auto& kind = shape.at("kind");
        const auto& zone = shape.at("zone");
        auto& local = result.shapes_[i];
        local.kind = kind == "sphere" ? HitShapeKind::sphere
            : kind == "capsule" ? HitShapeKind::capsule : HitShapeKind::box;
        local.zone = zone == "head" ? HitZone::head
            : zone == "body" ? HitZone::body : HitZone::legs;
        local.radius = shape.value("radius", 0.0);
        local.halfLength = shape.value("halfLength", 0.0);
        if (shape.contains("half")) {
            local.halfExtents = vector(shape.at("half"));
        }
    }

    const auto& rig = data.at("rig");
    const auto names = rig.at("names").get<std::vector<std::string>>();
    result.parents_ = rig.at("parents").get<std::vector<int>>();
    result.animated_ = rig.at("animated").get<std::vector<std::uint16_t>>();
    const auto& bind = rig.at("bind");
    result.bind_ = decode_joints<Joint>(bind.at("t").get<std::string>(),
                                        bind.at("q").get<std::string>());
    if (result.parents_.size() != names.size() || result.bind_.size() != names.size()) {
        throw std::runtime_error("Invalid rig skeleton sizes");
    }
    for (std::size_t i = 0; i < result.parents_.size(); ++i) {
        if (result.parents_[i] >= static_cast<int>(i) || result.parents_[i] < -1) {
            throw std::runtime_error("Invalid rig parent index");
        }
    }
    for (const auto index : result.animated_) {
        if (index >= result.parents_.size()) {
            throw std::runtime_error("Invalid rig animated bone index");
        }
    }

    for (const auto& [key, entry] : rig.at("bases").items()) {
        auto joints = decode_joints<Joint>(entry.at("t").get<std::string>(),
                                           entry.at("q").get<std::string>());
        if (joints.size() != result.animated_.size()) {
            throw std::runtime_error("Invalid rig base pose size");
        }
        result.bases_.emplace(key, std::move(joints));
    }
    for (const auto& [key, entry] : rig.at("tracks").items()) {
        Track track;
        track.loopSeam = is_loop_seam_track(key);
        track.moving = entry.at("moving").get<std::vector<std::uint16_t>>();
        for (const auto idx : track.moving) {
            if (idx >= result.animated_.size()) {
                throw std::runtime_error("Invalid rig track bone index");
            }
        }
        track.frames = decode_joints<Joint>(entry.at("t").get<std::string>(),
                                            entry.at("q").get<std::string>());
        result.tracks_.emplace(key, std::move(track));
    }
    for (const auto& [key, entry] : rig.at("clips").items()) {
        Clip clip;
        clip.frames = entry.at("frames").get<unsigned>();
        clip.duration = entry.at("duration").get<double>();
        clip.ground = entry.at("ground").get<double>();
        clip.base = &result.bases_.at(entry.at("base").get<std::string>());
        if (entry.contains("track") && entry.at("track").is_string()) {
            const auto trackName = entry.at("track").get<std::string>();
            if (!trackName.empty()) {
                clip.track = &result.tracks_.at(trackName);
                if (clip.track->frames.size()
                    != static_cast<std::size_t>(clip.frames) * clip.track->moving.size()) {
                    throw std::runtime_error("Invalid rig track frame count");
                }
            }
        }
        result.clips_.emplace(key, clip);
    }
    for (const auto& entry : rig.at("pitchBones")) {
        const auto bone = entry.at(0).get<std::uint16_t>();
        if (bone >= result.parents_.size()) {
            throw std::runtime_error("Invalid rig pitch bone index");
        }
        result.pitchBones_.push_back({bone, entry.at(1).get<double>()});
    }

    const auto& attachments = data.at("attachments");
    if (attachments.size() != shapeCount) {
        throw std::runtime_error("Invalid hitbox attachment count");
    }
    constexpr double halfPi = std::numbers::pi / 2.0;
    for (std::size_t i = 0; i < shapeCount; ++i) {
        const auto& att = attachments.at(i);
        const auto boneIt = std::ranges::find(names, att.at("bone").get<std::string>());
        if (boneIt == names.end()) {
            throw std::runtime_error("Unknown attachment bone");
        }
        result.attachments_[i].bone = static_cast<std::uint16_t>(boneIt - names.begin());
        result.skull_[i] = att.at("bone").get<std::string>() == "Head";
        const auto centerCm = vector(att.at("centerCm"));
        const auto& q = att.at("quaternion");
        glm::dquat rot(q.at(3).get<double>(), q.at(0).get<double>(),
                       q.at(1).get<double>(), q.at(2).get<double>());
        if (att.at("kind").get<std::string>() == "capsule") {
            rot = rot * glm::angleAxis(halfPi, Vec3{1, 0, 0});
        }
        result.attachments_[i].frame = glm::translate(glm::dmat4(1.0), centerCm)
            * glm::mat4_cast(rot)
            * glm::scale(glm::dmat4(1.0), Vec3{-100.0, 100.0, 100.0});
    }
    result.load_copycat_clips(file);
    result.raze_ = RazeClips::find(file);
    return result;
}

// port: app/site/next/js/CnrSARj_.js (122-145, 732-746, 1029-1076, 1120-1154) @91eb5be
// port: app/site/next/js/BiMsX6Xn.js (4276-4304, _S / aimActorPose) @91eb5be
// copycat-hitbox-v1 (port: copycat-anim-v1 "used by the renderer and the hitboxes alike"):
// registers the copycat clips of app/site/local/copycat-anims/body-clips.mjs like the renderer
// does (engine/render/agents/agent_renderer.cpp copycat_clip: entry base + track, ground -.02).
// Without them a sliding or Dismissing copycat was hit (and its drawn head pulled) as standing.
void DrillBodies::load_copycat_clips(const std::filesystem::path& rules)
{
    namespace fs = std::filesystem;
    std::vector<fs::path> candidates;
    const fs::path relative = fs::path("app") / "site" / "local" / "copycat-anims" / "body-clips.mjs";
    if (const auto upstream = av::env_path("AIMVAL_UPSTREAM"); !upstream.empty()) {
        candidates.push_back(fs::path(upstream) / relative);
        // installed-layout-v1: an installed game has resources/site, not app/site.
        candidates.push_back(fs::path(upstream) / relative.lexically_relative("app"));
    }
    std::error_code error;
    for (auto dir = fs::absolute(rules, error).parent_path(); !dir.empty(); dir = dir.parent_path()) {
        candidates.push_back(dir / "original" / relative);
        if (dir == dir.root_path()) break;
    }
    for (const auto& file : candidates) {
        if (!fs::is_regular_file(file, error)) continue;
        try {
            std::ifstream in(file, std::ios::binary);
            const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            const auto open = text.find('{', text.find("copycatAnimClips"));
            const auto close = text.rfind('}');
            if (open == std::string::npos || close == std::string::npos || close < open) return;
            const auto pack = json::parse(text.substr(open, close - open + 1));
            const auto& tracks = pack.at("tracks");
            for (const auto& [name, entry] : pack.at("entries").items()) {
                const auto trackName = entry.at("track").get<std::string>();
                const auto& track = tracks.at(trackName);
                auto base = decode_joints<Joint>(entry.at("base").at("t").get<std::string>(),
                                                 entry.at("base").at("q").get<std::string>());
                if (base.size() != animated_.size()) continue;
                Track decoded;
                decoded.moving = track.at("moving").get<std::vector<std::uint16_t>>();
                if (std::ranges::any_of(decoded.moving, [&](auto i) { return i >= animated_.size(); })) continue;
                decoded.frames = decode_joints<Joint>(track.at("t").get<std::string>(),
                                                      track.at("q").get<std::string>());
                Clip clip;
                clip.frames = track.at("frames").get<unsigned>();
                clip.duration = track.at("duration").get<double>();
                clip.ground = -0.02;
                if (decoded.frames.size() != static_cast<std::size_t>(clip.frames) * decoded.moving.size()) continue;
                const std::string key = "cc:" + name;
                clip.base = &bases_.insert_or_assign(key, std::move(base)).first->second;
                clip.track = &tracks_.insert_or_assign(key, std::move(decoded)).first->second;
                clips_.insert_or_assign(name, clip);
                ccLength_[name] = track.value("length", clip.duration);
            }
        } catch (const std::exception&) {
            // The web's file is optional: without it copycats keep the walk-pose hitboxes.
        }
        return;
    }
}

// Same choice as agent_renderer.cpp copycat_clip (web aimCopycatMotion): "" = not a copycat clip.
std::string DrillBodies::copycat_motion(const Pose& pose, std::string_view suffix, double& seconds) const
{
    const int ms = pose.ccMs;
    if (ccLength_.empty() || ms < 1 || ms > 10 || ms == 7) return {};
    constexpr double pi = std::numbers::pi;
    const double mst = std::max(0.0, pose.ccMst);
    const double vx = pose.hasVelocity ? pose.velocity.x : 0.0;
    const double vz = pose.hasVelocity ? pose.velocity.z : 0.0;
    const double sp = std::isfinite(vx) && std::isfinite(vz) ? std::hypot(vx, vz) : 0.0;
    const double sn = std::sin(pose.yaw), cs = std::cos(pose.yaw);
    const double angle = sp > .3 ? std::atan2(vz * sn - vx * cs, vx * sn + vz * cs) : 0.0;
    struct Dir { double angle; const char* tag; };
    static constexpr std::array<Dir, 9> dir8{{{-pi, "S"}, {-pi * .75, "SW"}, {-pi * .5, "W"},
        {-pi * .25, "NW"}, {0, ""}, {pi * .25, "NE"}, {pi * .5, "E"}, {pi * .75, "SE"}, {pi, "S"}}};
    static constexpr std::array<Dir, 5> dir4{{{-pi, "S"}, {-pi * .5, "W"}, {0, ""}, {pi * .5, "E"}, {pi, "S"}}};
    const auto named = [&](const std::string& key) {
        const std::string full = key + std::string(suffix);
        return !suffix.empty() && ccLength_.contains(full) ? full : key;
    };
    const auto pick = [&](const char* family, std::span<const Dir> dirs) {
        std::size_t j = 0;
        while (j < dirs.size() - 2 && angle > dirs[j + 1].angle) ++j;
        const double w = (angle - dirs[j].angle) / (dirs[j + 1].angle - dirs[j].angle);
        return named(std::string(family) + (w < .5 ? dirs[j].tag : dirs[j + 1].tag));
    };
    const auto end = [&](const std::string& name) {
        const auto it = ccLength_.find(name);
        return std::max(0.0, (it != ccLength_.end() ? it->second : 0.0) - 1e-4);
    };
    std::string clip;
    if (ms == 1) {
        if (sp < 1 || !pose.moving) return {};
        clip = pick("ccSprint", dir8);
        seconds = pose.walkTime * 5.4 / 7.8;
    } else if (ms == 2) {
        clip = pick("ccSlide", dir8);
        seconds = std::min({mst, .75, end(clip)});
    } else if (ms == 3) {
        clip = pick("ccDash", dir8);
        seconds = std::min(mst, end(clip));
    } else if (ms == 4) {
        clip = named("ccUpdraft");
        seconds = std::min(mst, end(clip));
    } else if (ms == 5) {
        clip = named(pose.crouch >= .5 ? "ccCrouchGlide" : "ccGlide");
        seconds = mst;
    } else if (ms == 6) {
        clip = pick("ccJump", dir4);
        seconds = std::min(mst + .05, end(clip));
    } else if (ms == 8) {
        const auto it = ccLength_.find("ccDismissStart");
        const double s0 = it != ccLength_.end() ? it->second : 1.43;
        if (sp > 1.5) { clip = pick("ccDismiss", dir4); seconds = std::min(mst, end(clip)); }
        else if (mst < s0) { clip = named("ccDismissStart"); seconds = mst; }
        else { clip = named("ccDismissIdle"); seconds = mst - s0; }
    } else if (ms == 9) {
        clip = named("ccDismissEnd");
        seconds = std::min(mst, end(clip));
    } else if (ms == 10) {
        if (sp > 1) return {};
        clip = named("ccIsoCast");
        seconds = std::min(mst, end(clip));
    }
    return clips_.contains(clip) ? clip : std::string{};
}

std::span<const HitShape> DrillBodies::place(const ActorBody& body, const Pose& pose,
                                             Shapes& output) const
{
    if (body.shape == BodyShape::sphere) {
        output[0] = {HitShapeKind::sphere, HitZone::head, pose.position};
        output[0].radius = body.radius.value_or(sphereRadius_ * body.headSize) * pose.scale;
        return std::span(output).first(1);
    }

    constexpr double pi = std::numbers::pi;
    constexpr double halfPi = pi / 2.0;
    constexpr double aimAirJumpLead = 0.05;

    std::string suffix;
    if (body.weapon && !body.weapon->empty() && *body.weapon != "melee") {
        suffix = body.weaponPose == "ads" ? ":vandal:ads" : ":vandal";
    }
    const double amount = std::clamp(pose.crouch, 0.0, 1.0);
    double crouchBlend = amount;
    double seconds = pose.walkTime;
    std::string motion;
    std::string m2;
    double w = 0.0;

    const bool motionValid = !body.motion || body.motion->empty() || is_native_motion(*body.motion);
    const bool template_low = body.motion && body.motion->starts_with("crouch");
    std::string copycat;
    if (motionValid) {
        double ccSeconds = 0.0;
        copycat = copycat_motion(pose, suffix, ccSeconds);
        if (!copycat.empty()) seconds = ccSeconds;
    }
    if (!motionValid) {
        motion = resolve_clip(clips_, "stand", suffix);
        crouchBlend = 0.0;
    } else if (pose.raze && raze_) {
        motion = resolve_clip(clips_, "stand", "");
        crouchBlend = 0.0;
    } else if (!copycat.empty()) {
        motion = std::move(copycat);
        crouchBlend = 0.0;
    } else if (pose.airPhase != 0) {
        const bool low = amount > 0.5 || (body.motion && body.motion->starts_with("crouch"));
        const std::string_view name = pose.airPhase == 1 ? (low ? "crouchJump" : "jump")
            : pose.airPhase == 2 ? (low ? "crouchFall" : "fall") : "land";
        motion = resolve_clip(clips_, name, suffix);
        if (!clips_.contains(motion)) {
            motion = std::string(name);
        }
        const double duration = clips_.at(motion).duration;
        seconds = pose.airTime + (pose.airPhase == 1 ? aimAirJumpLead : 0.0);
        if (pose.airPhase != 2) {
            seconds = std::min(seconds, std::max(0.0, duration - 1e-3));
        }
        crouchBlend = 0.0;
    } else if (!pose.moving) {
        // crouch-template-hitbox-v1: BiMsX6Xn.js BA/hS takes body.motion, so a "crouch"
        // template bot is hit as crouched, like it is drawn.
        const bool low = amount >= 1.0 || template_low;
        const std::string_view base = low ? "crouch" : "stand";
        motion = resolve_clip(clips_, base, suffix);
        crouchBlend = low ? 0.0 : amount;
    } else {
        const bool low = amount >= 1.0 || template_low;
        const std::string family = low ? "crouchWalk" : pose.running ? "run" : "walk";
        crouchBlend = low ? 0.0 : amount;
        double vx = pose.velocity.x;
        double vz = pose.velocity.z;
        if (!pose.hasVelocity || !std::isfinite(vx) || !std::isfinite(vz)
            || std::hypot(vx, vz) < 0.01) {
            const double dirAngle = pose.moveDir == "right" ? halfPi
                : pose.moveDir == "left" ? -halfPi
                : pose.moveDir == "back" ? pi : 0.0;
            vx = std::sin(pose.yaw - dirAngle);
            vz = std::cos(pose.yaw - dirAngle);
        }
        const double sn = std::sin(pose.yaw);
        const double cs = std::cos(pose.yaw);
        const double f = vx * sn + vz * cs;
        const double r = vz * sn - vx * cs;
        const double angle = std::atan2(r, f);

        struct DirKey {
            double angle;
            const char* tag;
        };
        static constexpr std::array<DirKey, 11> walkDirs{{
            {-pi, "S"}, {-pi * 0.75, "SW"}, {-pi * 0.625, "WSW"}, {-pi * 0.5, "W"},
            {-pi * 0.25, "NW"}, {0.0, ""}, {pi * 0.25, "NE"}, {pi * 0.5, "E"},
            {pi * 0.625, "ESE"}, {pi * 0.75, "SE"}, {pi, "S"},
        }};
        static constexpr std::array<DirKey, 5> runDirs{{
            {-pi, "S"}, {-pi * 0.5, "W"}, {0.0, ""}, {pi * 0.5, "E"}, {pi, "S"},
        }};
        const auto dirs = family == "walk" ? std::span<const DirKey>(walkDirs)
                                           : std::span<const DirKey>(runDirs);
        std::size_t j = 0;
        while (j < dirs.size() - 2 && angle > dirs[j + 1].angle) {
            ++j;
        }
        const auto& a = dirs[j];
        const auto& b = dirs[j + 1];
        motion = resolve_clip(clips_, family + a.tag, suffix);
        m2 = resolve_clip(clips_, family + b.tag, suffix);
        w = (angle - a.angle) / (b.angle - a.angle);
    }

    if (crouchBlend >= 1.0) {
        motion = crouch_motion(motion);
        crouchBlend = 0.0;
    }

    const auto sample_clip = [&](std::string_view clipName, double t, std::vector<Joint>& out) {
        const auto& clip = clips_.at(std::string(clipName));
        out = *clip.base;
        if (clip.frames <= 1 || clip.duration <= 0.0 || !clip.track) {
            return;
        }
        const auto& track = *clip.track;
        const unsigned n = track.loopSeam ? clip.frames - 1 : clip.frames;
        const double wrapped = std::fmod(std::fmod(t, clip.duration) + clip.duration,
                                         clip.duration);
        const double pos = (wrapped / clip.duration) * static_cast<double>(n);
        const unsigned f0 = static_cast<unsigned>(std::floor(pos)) % n;
        const unsigned f1 = (f0 + 1) % n;
        const double alpha = pos - std::floor(pos);
        const std::size_t stride = track.moving.size();
        for (std::size_t s = 0; s < stride; ++s) {
            const std::uint16_t animIdx = track.moving[s];
            const auto& a = track.frames[f0 * stride + s];
            const auto& b = track.frames[f1 * stride + s];
            out[animIdx].translation = a.translation + (b.translation - a.translation) * alpha;
            out[animIdx].orientation = nlerp(a.orientation, b.orientation, alpha);
        }
    };

    std::vector<Joint> anim;
    std::vector<Joint> mix;
    sample_clip(motion, seconds, anim);

    if (!m2.empty() && w > 0.001 && clips_.contains(m2)) {
        const double d1 = clips_.at(motion).duration;
        const double d2 = clips_.at(m2).duration;
        const double g2 = (d1 > 0.0 && d2 > 0.0)
            ? (std::fmod(std::fmod(seconds, d1) + d1, d1) / d1) * d2 : seconds;
        sample_clip(m2, g2, mix);
        for (std::size_t k = 0; k < anim.size(); ++k) {
            anim[k].translation += (mix[k].translation - anim[k].translation) * w;
            anim[k].orientation = nlerp(anim[k].orientation, mix[k].orientation, w);
        }
    }

    double stageY = -clips_.at(motion).ground;
    if (crouchBlend > 0.0) {
        const auto crouchKey = crouch_motion(motion);
        if (clips_.contains(crouchKey)) {
            sample_clip(crouchKey, seconds, mix);
            for (std::size_t k = 0; k < anim.size(); ++k) {
                anim[k].translation += (mix[k].translation - anim[k].translation) * crouchBlend;
                anim[k].orientation = nlerp(anim[k].orientation, mix[k].orientation, crouchBlend);
            }
            stageY = -(clips_.at(motion).ground * (1.0 - crouchBlend)
                       + clips_.at(crouchKey).ground * crouchBlend);
        }
    }

    // raze-bot-anim-v1: the Raze bot's hitboxes hang off the same layered pose its body is drawn with
    // (web pose-sampler.mjs). anim-clips.mjs SLOT_BONE is this rig's animated list, stage +.02 m.
    const bool raze = pose.raze && raze_ && animated_.size() == RazeClips::slots;
    if (raze) {
        std::array<Vec3, RazeClips::slots> rt{};
        std::array<glm::dquat, RazeClips::slots> rq{};
        raze_->local_pose(*pose.raze, 0.0, rt, rq);
        for (std::size_t k = 0; k < RazeClips::slots; ++k) anim[k] = {rt[k], rq[k]};
        stageY = 0.02;
    }

    std::vector<Joint> local = bind_;
    for (std::size_t k = 0; k < animated_.size(); ++k) {
        local[animated_[k]] = anim[k];
    }

    if (!raze && std::abs(pose.pitch) > 1e-4) {
        for (const auto& [bi, frac] : pitchBones_) {
            double ax = 0.0, ay = 0.0, az = 0.0, aw = 1.0;
            for (int n = parents_[bi]; n >= 0; n = parents_[n]) {
                const auto& q = local[n].orientation;
                const double x = q.x * aw + q.w * ax + q.y * az - q.z * ay;
                const double y = q.y * aw + q.w * ay + q.z * ax - q.x * az;
                const double z = q.z * aw + q.w * az + q.x * ay - q.y * ax;
                aw = q.w * aw - q.x * ax - q.y * ay - q.z * az;
                ax = x;
                ay = y;
                az = z;
            }
            const double X = -ax, Y = -ay, Z = -az;
            const double cx = -2.0 * Z, cz = 2.0 * X;
            double vx = aw * cx + Y * cz;
            double vy = 1.0 + Z * cx - X * cz;
            double vz = aw * cz - Y * cx;
            const double vl = std::hypot(vx, vy, vz);
            if (vl > 0.0) {
                vx /= vl;
                vy /= vl;
                vz /= vl;
            }
            const double ang = -pose.pitch * frac;
            const double hs = std::sin(ang / 2.0);
            const double hc = std::cos(ang / 2.0);
            const double rx = vx * hs, ry = vy * hs, rz = vz * hs;
            auto& q = local[bi].orientation;
            const double x = q.x, y = q.y, z = q.z, qw = q.w;
            q = {
                hc * qw - rx * x - ry * y - rz * z,
                hc * x + rx * qw + ry * z - rz * y,
                hc * y + ry * qw + rz * x - rx * z,
                hc * z + rz * qw + rx * y - ry * x,
            };
        }
    }

    const glm::dquat wq = glm::angleAxis(-halfPi, Vec3{0, 1, 0})
        * glm::angleAxis(-halfPi, Vec3{1, 0, 0});
    const glm::dmat4 stageMat = glm::translate(glm::dmat4(1.0), Vec3{0.0, stageY, 0.0})
        * glm::mat4_cast(wq)
        * glm::scale(glm::dmat4(1.0), Vec3{0.01, -0.01, 0.01});

    std::vector<glm::dmat4> world(local.size());
    for (std::size_t i = 0; i < local.size(); ++i) {
        const glm::dmat4 m = glm::translate(glm::dmat4(1.0), local[i].translation)
            * glm::mat4_cast(local[i].orientation);
        world[i] = (parents_[i] >= 0 ? world[parents_[i]] : stageMat) * m;
    }

    const double scale = pose.scale * body.hitbox_scale();
    const glm::dquat yawQuat = glm::angleAxis(pose.yaw, Vec3{0, 1, 0});
    output = shapes_;
    for (std::size_t i = 0; i < shapeCount; ++i) {
        Vec3 localCenter;
        glm::dquat localOrientation;
        decompose_world(world[attachments_[i].bone] * attachments_[i].frame,
                        localCenter, localOrientation);
        auto& shape = output[i];
        shape.center = pose.position + yawQuat * (localCenter * scale);
        shape.orientation = yawQuat * localOrientation;
        shape.radius *= scale;
        shape.halfLength *= scale;
        shape.halfExtents *= scale;
    }
    return output;
}

}
