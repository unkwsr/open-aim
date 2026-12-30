#pragma once

#include <cmath>
#include <cstdint>
#include <deque>
#include <limits>
#include <span>

namespace av {

// Port of openVaim 1.5.0 smooth aim (mouse-retime-v1):
// app/site/local/worker-game-entry.mjs drainMouse and
// app/site/local/threaded-game-bridge.mjs smooth-aim-setting-v1 @91eb5be.
// When enabled, each mouse report is spread over the time since the previous
// report and a frame applies the movement up to (frame time - delay_ms), so
// turn per frame follows time instead of how many reports landed in a frame.
// Off: a report is applied as soon as it is read, unchanged.
class MouseRetimer {
public:
    static constexpr double delay_ms = 2.0;
    static constexpr double gap_ms = 8.0;
    static constexpr double first_span_ms = 1.0;

    struct Delta {
        std::int64_t dx = 0;
        std::int64_t dy = 0;
    };

    void set_enabled(bool enabled) noexcept
    {
        if (enabled == enabled_) return;
        if (!enabled) {
            // Upstream flushes everything already received before it applies the
            // switch (drainMouse 'flush'), so no movement is dropped.
            const Delta delta = emit_pending_(std::numeric_limits<double>::infinity());
            immediate_dx_ += delta.dx;
            immediate_dy_ += delta.dy;
        }
        last_at_ = std::numeric_limits<double>::lowest();
        last_drain_ = -1;
        enabled_ = enabled;
    }

    [[nodiscard]] bool enabled() const noexcept { return enabled_; }

    // A mouse report of integer counts at `at_ms` on the monotonic clock shared
    // with take(). When disabled the counts go straight to the next take().
    void feed(std::int64_t dx, std::int64_t dy, double at_ms) noexcept
    {
        if (!enabled_) {
            immediate_dx_ += dx;
            immediate_dy_ += dy;
            return;
        }
        if (!std::isfinite(at_ms)) return;
        double start = last_at_;
        // A report after a pause (or out of order) gets a short span instead of
        // the whole pause.
        if (!(at_ms - start <= gap_ms) || start > at_ms) {
            start = at_ms - first_span_ms;
        }
        pending_.push_back({start, at_ms, static_cast<double>(dx), static_cast<double>(dy)});
        if (at_ms > last_at_) last_at_ = at_ms;
    }

    // RAWINPUT does not timestamp individual buffered packets. Preserve their order and
    // estimate the intervals between consecutive drains, including at low frame rates.
    // A single report after an idle gap still uses the short first-report span.
    void feed_batch(std::span<const Delta> reports, double now_ms)
    {
        if (!enabled_ || !std::isfinite(now_ms)) return;
        const double previous = last_drain_;
        last_drain_ = now_ms;
        if (reports.empty()) return;
        const double step = previous >= 0 && previous < now_ms
            ? (now_ms - previous) / reports.size() : first_span_ms;
        for (std::size_t i = 0; i < reports.size(); ++i) {
            const auto& d = reports[i];
            feed(d.dx, d.dy, now_ms - (reports.size() - 1 - i) * step);
        }
    }

    // Movement to apply up to `until_ms`. With flush, everything read so far is
    // applied (a mouse press, pointer-lock loss, or disabling smooth aim).
    Delta take(double until_ms, bool flush = false) noexcept
    {
        if (!enabled_) {
            const Delta out{immediate_dx_, immediate_dy_};
            immediate_dx_ = 0;
            immediate_dy_ = 0;
            return out;
        }
        return emit_pending_(flush ? std::numeric_limits<double>::infinity() : until_ms);
    }

    // Discards all pending and immediate movement. Used when input is dropped,
    // such as losing capture to a menu.
    void clear() noexcept
    {
        pending_.clear();
        last_at_ = std::numeric_limits<double>::lowest();
        last_drain_ = -1;
        immediate_dx_ = 0;
        immediate_dy_ = 0;
        frac_dx_ = 0.0;
        frac_dy_ = 0.0;
    }

private:
    struct Report {
        double start;
        double end;
        double dx;
        double dy;
    };

    Delta emit_pending_(double until) noexcept
    {
        double sx = 0.0;
        double sy = 0.0;
        while (!pending_.empty()) {
            Report& report = pending_.front();
            if (report.end <= until) {
                sx += report.dx;
                sy += report.dy;
                pending_.pop_front();
                continue;
            }
            if (report.start >= until) break;
            const double fraction = (until - report.start) / (report.end - report.start);
            const double ux = report.dx * fraction;
            const double uy = report.dy * fraction;
            sx += ux;
            sy += uy;
            report.dx -= ux;
            report.dy -= uy;
            report.start = until;
            break;
        }
        frac_dx_ += sx;
        frac_dy_ += sy;
        // The entire stream sums to integer counts. Avoid a one-count rounding
        // residue after splitting fractional reports across multiple frames.
        if (pending_.empty()) {
            frac_dx_ = std::round(frac_dx_);
            frac_dy_ = std::round(frac_dy_);
        }
        Delta out;
        out.dx = static_cast<std::int64_t>(std::floor(frac_dx_));
        out.dy = static_cast<std::int64_t>(std::floor(frac_dy_));
        frac_dx_ -= static_cast<double>(out.dx);
        frac_dy_ -= static_cast<double>(out.dy);
        return out;
    }

    bool enabled_{false};
    double last_drain_ = -1;
    double last_at_{std::numeric_limits<double>::lowest()};
    double frac_dx_{0.0};
    double frac_dy_{0.0};
    std::int64_t immediate_dx_{0};
    std::int64_t immediate_dy_{0};
    std::deque<Report> pending_;
};

} // namespace av
