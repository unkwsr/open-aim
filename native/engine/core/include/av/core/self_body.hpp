#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string_view>

namespace av::self_body {
// Project the camera body a little farther away without sliding its feet off the shadow.
inline constexpr int distance_cm = 22;
inline constexpr float eye_clip_radius = .18f;
inline constexpr unsigned shadow_size = 512;

// Select by the mesh actually loaded, not just the requested look. A missing
// local pack can fall back to a different stock mesh with an unverified seam.
inline constexpr bool has_waist_profile(std::string_view look, bool local_mesh) {
    if (!local_mesh) return look == "sova";
    return look == "chamber" || look == "cypher" || look == "iso" || look == "jett" ||
           look == "neon" || look == "raze" || look == "reyna" || look == "smonk";
}
inline constexpr float waist_offset_m = .09f;
inline float waist_offset(float pitch) {
    if (!std::isfinite(pitch)) return 0.f;
    const float down = -pitch * (180.f / std::numbers::pi_v<float>);
    const float u = std::clamp((down - 45.f) / 35.f, 0.f, 1.f);
    return waist_offset_m * u * u * (3.f - 2.f * u);
}
// Presentation time within the current phase, not time since leaving the ground.
// A ledge drop starts in Fall without inventing a takeoff.
struct AirClock {
    struct Sample { int phase; double age; };
    void tick(bool was_grounded, bool grounded, float vertical, double now)
    {
        if (now < since_) { since_ = -1.; falling_ = false; }
        if (grounded != was_grounded || (!grounded && since_ < 0.)) {
            since_ = now;
            falling_ = false;
        }
        if (!grounded && !falling_ && (vertical <= 0.f || now - since_ >= .32)) {
            since_ = now;
            falling_ = true;
        }
    }
    [[nodiscard]] Sample sample(bool grounded, double now) const
    {
        const double age = now > since_ ? now - since_ : 0.;
        return {grounded ? (since_ >= 0. && age < .22 ? 3 : 0) : (falling_ ? 2 : 1), age};
    }
private:
    double since_{-1.};
    bool falling_{};
};
}
