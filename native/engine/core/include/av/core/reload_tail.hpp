#pragma once

#include <algorithm>
#include <optional>

namespace av::vm {

// reload-tail-v1: VALORANT hands the gun back before its reload clip ends (Vandal: ready after 2.5 s, clip 2.93 s; Ghost
// 1.5 of 2.53 s). The rest of the clip plays on until something else takes the hands: a shot, aiming, an inspect or a draw.
// Measured on a recording of the game: the reload sounds run at the clip's own speed, so the clip isn't sped up to fit.
class ReloadTail {
public:
    // running: age of the reload while the gun is busy with it, below 0 otherwise. taken: something took the hands since.
    // Returns the age of the reload to show, below 0 for none.
    [[nodiscard]] float age(double now, float running, double reload_seconds, bool taken) noexcept
    {
        if (running >= 0.f) {
            start_ = now - running;
            last_ = running;
            return running;
        }
        if (!start_) return -1.f;
        const double age = now - *start_;
        // Cut short (thrown away, topped up): there is no rest to play.
        if (taken || age < 0 || last_ < reload_seconds - std::max(.06, reload_seconds * .06)) {
            start_.reset();
            return -1.f;
        }
        return static_cast<float>(age);
    }

private:
    std::optional<double> start_;
    float last_{};
};

}
