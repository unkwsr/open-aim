#include "av/sim/raze_anim.hpp"

#include "av/core/path_text.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <numbers>

namespace av::sim {
namespace {

using nlohmann::json;

std::vector<std::int16_t> i16(std::string_view encoded)
{
    constexpr std::string_view alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<std::uint8_t> bytes;
    bytes.reserve(encoded.size() * 3 / 4);
    unsigned value = 0, available = 0;
    for (const char c : encoded) {
        if (c == '=') break;
        const auto digit = alphabet.find(c);
        if (digit == alphabet.npos) throw std::runtime_error("Invalid Raze clip base64");
        value = value * 64 + static_cast<unsigned>(digit);
        available += 6;
        if (available >= 8) {
            available -= 8;
            bytes.push_back(static_cast<std::uint8_t>((value >> available) & 0xff));
        }
    }
    std::vector<std::int16_t> out(bytes.size() / 2);
    std::memcpy(out.data(), bytes.data(), out.size() * 2);
    return out;
}

std::vector<Vec3> positions(std::string_view encoded, double scale)
{
    const auto raw = i16(encoded);
    std::vector<Vec3> out(raw.size() / 3);
    for (std::size_t i = 0; i < out.size(); ++i) {
        out[i] = Vec3{raw[i * 3], raw[i * 3 + 1], raw[i * 3 + 2]} / scale;
    }
    return out;
}

std::vector<glm::dquat> rotations(std::string_view encoded)
{
    const auto raw = i16(encoded);
    std::vector<glm::dquat> out(raw.size() / 4);
    for (std::size_t i = 0; i < out.size(); ++i) {
        out[i] = glm::dquat(raw[i * 4 + 3] / 32767.0, raw[i * 4] / 32767.0, raw[i * 4 + 1] / 32767.0,
                            raw[i * 4 + 2] / 32767.0);
    }
    return out;
}

// anim.mjs mix(): nlerp the short way round.
glm::dquat mix(const glm::dquat& a, const glm::dquat& b, double w)
{
    const double g = glm::dot(a, b) < 0 ? -w : w, v = 1 - w;
    const glm::dquat x(a.w * v + b.w * g, a.x * v + b.x * g, a.y * v + b.y * g, a.z * v + b.z * g);
    const double l = glm::length(x);
    return l > 0 ? x / l : x;
}

json js_value(std::string_view text, std::string_view name, char open, char close)
{
    const auto at = text.find(std::string(name) + "=");
    if (at == text.npos) throw std::runtime_error("Raze clips: no " + std::string(name));
    const auto begin = text.find(open, at);
    if (open == '\'') {
        const auto end = text.find('\'', begin + 1);
        return std::string(text.substr(begin + 1, end - begin - 1));
    }
    const auto end = close == '}' ? text.rfind(close) : text.find(close, begin);
    return json::parse(text.substr(begin, end - begin + 1));
}

} // namespace

std::shared_ptr<const RazeClips> RazeClips::find(const std::filesystem::path& near)
{
    namespace fs = std::filesystem;
    const fs::path relative = fs::path("app") / "site" / "local" / "raze-intercept" / "anim-clips.mjs";
    std::vector<fs::path> candidates;
    if (const auto upstream = av::env_path("AIMVAL_UPSTREAM"); !upstream.empty()) {
        candidates.push_back(fs::path(upstream) / relative);
        // installed-layout-v1: an installed game has resources/site, not app/site.
        candidates.push_back(fs::path(upstream) / relative.lexically_relative("app"));
    }
    std::error_code error;
    for (auto dir = fs::absolute(near, error).parent_path(); !dir.empty(); dir = dir.parent_path()) {
        candidates.push_back(dir / "original" / relative);
        if (dir == dir.root_path()) break;
    }
    for (const auto& file : candidates) {
        if (!fs::is_regular_file(file, error)) continue;
        try {
            std::ifstream in(file, std::ios::binary);
            const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            return parse(text);
        } catch (const std::exception&) {
            return nullptr;
        }
    }
    return nullptr;
}

std::shared_ptr<const RazeClips> RazeClips::parse(std::string_view text)
{
    auto out = std::make_shared<RazeClips>();
    out->lb_ = js_value(text, "LB", '[', ']').get<std::vector<int>>();
    out->ub_ = js_value(text, "UB", '[', ']').get<std::vector<int>>();
    out->slotBone_ = js_value(text, "SLOT_BONE", '[', ']').get<std::vector<int>>();
    if (out->slotBone_.size() != slots) throw std::runtime_error("Raze clips: slot count");
    for (int i = 0; i < static_cast<int>(slots); ++i) out->all_.push_back(i);
    const auto bindT = positions(js_value(text, "BIND_T", '\'', '\'').get<std::string>(), 1.0);
    const auto bindQ = rotations(js_value(text, "BIND_Q", '\'', '\'').get<std::string>());
    for (const int bone : out->slotBone_) {
        if (bone < 0 || static_cast<std::size_t>(bone) >= bindT.size() || bindT.size() != bindQ.size()) {
            throw std::runtime_error("Raze clips: bind pose");
        }
        out->bindT_.push_back(bindT[bone]);
        out->bindQ_.push_back(bindQ[bone]);
    }
    const auto clips = js_value(text.substr(text.find("export const clips")), "clips", '{', '}');
    for (const auto& [key, r] : clips.items()) {
        Clip c;
        const auto layer = r.value("layer", std::string("F"));
        c.layer = layer.empty() ? 'F' : layer[0];
        c.loop = r.value("loop", false);
        c.frames = r.at("frames").get<unsigned>();
        c.duration = r.at("duration").get<double>();
        c.moving = r.at("moving").get<std::vector<std::uint16_t>>();
        c.t = positions(r.at("t").get<std::string>(), 100.0);
        c.q = rotations(r.at("q").get<std::string>());
        c.bt = positions(r.at("base").at("t").get<std::string>(), 100.0);
        c.bq = rotations(r.at("base").at("q").get<std::string>());
        const auto n = out->layer_slots(c).size();
        if (c.bt.size() != n || c.bq.size() != n ||
            (c.frames >= 2 && (c.t.size() != c.frames * c.moving.size() || c.q.size() != c.t.size())) ||
            std::ranges::any_of(c.moving, [&](auto m) { return m >= n; })) {
            throw std::runtime_error("Raze clips: bad clip " + key);
        }
        out->clips_.emplace(key, std::move(c));
    }
    for (const char* need : {"l.idle", "u.rest", "u.aim0", "u.aimN", "u.aimS", "f.fire"}) {
        if (!out->clips_.contains(need)) throw std::runtime_error(std::string("Raze clips: no ") + need);
    }
    return out;
}

const RazeClips::Clip* RazeClips::clip(std::string_view key) const
{
    const auto it = clips_.find(key);
    return it == clips_.end() ? nullptr : &it->second;
}

double RazeClips::duration(std::string_view key) const
{
    const auto* c = clip(key);
    return c ? c->duration : 0.0;
}

std::span<const int> RazeClips::layer_slots(const Clip& c) const
{
    return c.layer == 'L' ? std::span<const int>(lb_) : c.layer == 'U' ? std::span<const int>(ub_)
                                                                       : std::span<const int>(all_);
}

// anim.mjs sample(): one clip into T/Q (only its layer's slots are written).
void RazeClips::sample(const Clip& c, double time, std::span<Vec3> T, std::span<glm::dquat> Q) const
{
    const auto slots = layer_slots(c);
    for (std::size_t j = 0; j < slots.size(); ++j) {
        T[slots[j]] = c.bt[j];
        Q[slots[j]] = c.bq[j];
    }
    if (c.frames < 2 || c.duration <= 0) return;
    const std::size_t m = c.moving.size();
    const double u = c.loop ? std::fmod(std::fmod(time, c.duration) + c.duration, c.duration)
                            : std::clamp(time, 0.0, c.duration * (1 - 1.0 / c.frames));
    const double x = u / c.duration * c.frames;
    const unsigned a = std::min(c.frames - 1, static_cast<unsigned>(std::floor(x)));
    const unsigned b = c.loop ? (a + 1) % c.frames : std::min(c.frames - 1, a + 1);
    const double w = x - a;
    for (std::size_t j = 0; j < m; ++j) {
        const int s = slots[c.moving[j]];
        T[s] = c.t[a * m + j] + (c.t[b * m + j] - c.t[a * m + j]) * w;
        Q[s] = mix(c.q[a * m + j], c.q[b * m + j], w);
    }
}

void RazeClips::local_pose(const RazeAnim& state, double dt, std::span<Vec3> T,
                           std::span<glm::dquat> Q) const
{
    for (std::size_t s = 0; s < slots; ++s) {
        T[s] = bindT_[s];
        Q[s] = bindQ_[s];
    }
    std::array<Vec3, slots> ST{}, AT{}, BT{};
    std::array<glm::dquat, slots> SQ{}, AQ{}, BQ{};
    const auto blend = [&](std::span<const Vec3> t, std::span<const glm::dquat> q,
                           std::span<const int> layer, double w) {
        if (w <= 0) return;
        for (const int s : layer) {
            T[s] += (t[s] - T[s]) * w;
            Q[s] = mix(Q[s], q[s], w);
        }
    };
    double sum = 0;
    for (const auto& [key, time, w] : state.lower) {
        const auto* c = clip(key);
        if (w <= 0 || !c) continue;
        sum += w;
        if (sum == w) {
            sample(*c, time + dt, T, Q);
        } else {
            sample(*c, time + dt, ST, SQ);
            blend(ST, SQ, lb_, w / sum);
        }
    }
    if (const auto* a = clip(state.from.clip)) sample(*a, state.from.time + dt, T, Q);
    if (const auto* b = clip(state.to.clip); b && state.upperWeight > 0) {
        sample(*b, state.to.time + dt, AT, AQ);
        blend(AT, AQ, ub_, state.upperWeight);
    }
    // aim(): the launcher aim set's N / S poses against its base, as local rotations on the upper body.
    if (state.pitch != 0) {
        const double pitch = state.pitch * (state.fullFire ? 1 - state.fireWeight : 1);
        const double w = std::min(1.0, std::abs(pitch) / (std::numbers::pi / 2));
        if (w >= .003) {
            const auto& base = *clip("u.aim0");
            const auto& to = *clip(pitch > 0 ? "u.aimN" : "u.aimS");
            for (std::size_t j = 0; j < ub_.size(); ++j) {
                glm::dquat d = to.bq[j] * glm::conjugate(base.bq[j]);
                if (d.w < 0) d = -d;
                glm::dquat scaled(1 + (d.w - 1) * w, d.x * w, d.y * w, d.z * w);
                scaled = glm::normalize(scaled);
                Q[ub_[j]] = scaled * Q[ub_[j]];
            }
        }
    }
    if (state.fullFire && state.fireWeight > 0) {
        sample(*clip("f.fire"), state.fireTime + dt, BT, BQ);
        blend(BT, BQ, all_, state.fireWeight);
    }
}

} // namespace av::sim
