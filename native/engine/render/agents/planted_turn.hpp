#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>

namespace av::agents {

// Render-only. The simulation owns the aim heading; the planted heading belongs to the pose.
class PlantedTurn {
public:
    struct Sample {
        std::string_view clip{};
        float phase{}, feet{};
        unsigned transition{};
    };

    void reset(float yaw, double now) {
        last_ = std::isfinite(now) ? now : -1.;
        aim_ = feet_ = last_yaw_ = std::isfinite(yaw) ? yaw : 0.f;
        rate_ = previous_rate_ = sustained_rate_ = phase_ = extent_ = 0.f;
        direction_ = released_direction_ = 0;
        releasing_ = false;
        ++transition_;
    }

    Sample update(float yaw, bool crouch, bool idle, double now) {
        if (!std::isfinite(yaw) || !std::isfinite(now)) {
            const float fallback = last_ >= 0. ? last_yaw_ : 0.f;
            reset(fallback, last_);
            return {{}, 0.f, fallback, transition_};
        }
        if (last_ < 0. || now < last_ || now - last_ >= .25) reset(yaw, now);
        const float dt = static_cast<float>(now - last_);
        last_ = now;
        const float dy = std::remainder(yaw - last_yaw_, 2.f * pi);
        last_yaw_ = yaw;
        aim_ += dy;
        if (dt > 0) {
            const float sample = dy / dt;
            sustained_rate_ = sample * previous_rate_ > 0.f ?
                std::copysign(std::min(std::abs(sample), std::abs(previous_rate_)), sample) : 0.f;
            previous_rate_ = sample;
            rate_ += (sample - rate_) * (-std::expm1(-dt / .045f));
        }
        if (!idle) {
            if (direction_) stop();
            released_direction_ = 0;
            feet_ += (aim_ - feet_) * (-std::expm1(-dt * 22.f));
        } else {
            const float gap = static_cast<float>(aim_ - feet_);
            const bool returning = now <= recover_until_ && released_direction_ * gap < -rad(18);
            if (!direction_ && (std::abs(gap) >= threshold || returning)) begin(gap, crouch, returning);
            if (direction_) {
                const auto& p = profiles[index_];
                const float arc = direction_ * static_cast<float>(aim_ - start_);
                extent_ = std::max(extent_, arc);
                if (!releasing_ && (extent_ - arc > rad(12) || crouch != (index_ >= 8))) {
                    releasing_ = true;
                    release_at_ = phase_ < p.contact_a / 30.f ? p.contact_a / 30.f :
                                  phase_ < p.contact_b / 30.f ? p.contact_b / 30.f : 1.f;
                }
                const float speed = releasing_ ? 2.4f : pace_;
                const float next = std::min(releasing_ ? release_at_ : 1.f, phase_ + dt * speed);
                const float prev = progress(p, phase_);
                const float part = (progress(p, next) - prev) / std::max(.0001f, 1.f - prev);
                // Distribute the remaining *actual*, not predicted, turn over the remaining foot travel.
                // During a reversal stop driving the old direction; release at a low-motion ankle sample.
                if (!releasing_) feet_ += std::max(0.f, direction_ * gap) * direction_ * std::clamp(part, 0.f, 1.f);
                phase_ = next;
                if (phase_ >= (releasing_ ? release_at_ : 1.f)) {
                    const bool reversed = releasing_;
                    if (reversed) {
                        released_direction_ = direction_;
                        recover_until_ = now + .20;
                    }
                    stop();
                    const auto left = static_cast<float>(aim_ - feet_);
                    if (reversed && std::abs(left) > rad(18)) begin(left, crouch, true);
                }
            }
        }
        // A one-frame camera snap must not twist the pelvis through the spine.
        feet_ = aim_ - std::clamp(aim_ - feet_, -double(max_twist), double(max_twist));
        return {direction_ ? clips[index_] : std::string_view{}, phase_,
                yaw - static_cast<float>(aim_ - feet_), transition_};
    }

private:
    static constexpr float pi = std::numbers::pi_v<float>;
    static constexpr float rad(float d) { return d * (pi / 180.f); }
    static constexpr float threshold = pi / 4.f, max_twist = pi / 3.f;
    struct Profile { float q1, q2, q3; int contact_a, contact_b; };
    // Quartiles of cumulative ankle travel and two low-motion planted frames from the
    // 31-sample TP_Core_*_LB packs. No per-actor pose search or IK in the render loop.
    static constexpr std::array<Profile, 16> profiles{{
        // Stand E, 45/90/135/180 degrees.
        {.275f, .501f, .802f, 7, 17},
        {.197f, .516f, .834f, 6, 16},
        {.474f, .796f, .941f, 9, 24},
        {.264f, .756f, .939f, 14, 18},
        // Stand W, 45/90/135/180 degrees.
        {.223f, .466f, .746f, 13, 22},
        {.317f, .518f, .781f, 9, 24},
        {.322f, .572f, .733f, 14, 23},
        {.243f, .493f, .790f, 13, 23},
        // Crouch E, 45/90/135/180 degrees.
        {.286f, .574f, .840f, 6, 23},
        {.253f, .543f, .826f, 7, 21},
        {.394f, .678f, .899f, 12, 22},
        {.356f, .667f, .890f, 11, 20},
        // Crouch W, 45/90/135/180 degrees.
        {.230f, .484f, .779f, 13, 16},
        {.326f, .524f, .808f, 9, 20},
        {.242f, .508f, .792f, 8, 21},
        {.311f, .557f, .747f, 12, 17},
    }};
    static constexpr std::array<std::string_view,16> clips{
        "TP_Core_TurnE45_LB", "TP_Core_TurnE90_LB", "TP_Core_TurnE135_LB", "TP_Core_TurnE180_LB",
        "TP_Core_TurnW45_LB", "TP_Core_TurnW90_LB", "TP_Core_TurnW135_LB", "TP_Core_TurnW180_LB",
        "TP_Core_CrouchTurnE45_LB", "TP_Core_CrouchTurnE90_LB", "TP_Core_CrouchTurnE135_LB", "TP_Core_CrouchTurnE180_LB",
        "TP_Core_CrouchTurnW45_LB", "TP_Core_CrouchTurnW90_LB", "TP_Core_CrouchTurnW135_LB", "TP_Core_CrouchTurnW180_LB",
    };
    static float progress(const Profile& p, float t) {
        const std::array<float,5> w{0.f,p.q1,p.q2,p.q3,1.f};
        const int i = std::min(3, static_cast<int>(t * 4.f));
        return std::lerp(w[i], w[i+1], t * 4.f - i);
    }
    void begin(float gap, bool low, bool returning) {
        direction_ = gap >= 0.f ? 1 : -1;
        released_direction_ = 0;
        start_ = feet_; extent_ = std::abs(gap); phase_ = 0; releasing_ = false;
        // Look ahead only in the same direction. Collect rapid mouse motion in one authored step.
        const float predicted = std::max(direction_ * rate_ * .085f, direction_ * sustained_rate_ * .065f);
        const float ahead = returning ? 0.f : std::clamp(predicted, 0.f, rad(135));
        const int steps = std::clamp(static_cast<int>(std::round((extent_ + ahead) / threshold)), 1, 4);
        index_ = (low ? 8 : 0) + (direction_ > 0 ? 4 : 0) + steps - 1;
        pace_ = std::clamp(1.15f + std::abs(rate_) / rad(650), 1.15f, 2.35f);
        ++transition_;
    }
    void stop() { direction_ = 0; phase_ = 0.f; releasing_ = false; ++transition_; }

    double last_{-1.}, aim_{}, feet_{}, start_{}, recover_until_{};
    float last_yaw_{}, rate_{}, previous_rate_{}, sustained_rate_{}, phase_{}, extent_{}, release_at_{}, pace_{};
    int direction_{}, index_{}, released_direction_{};
    unsigned transition_{};
    bool releasing_{};
};
} // namespace av::agents
