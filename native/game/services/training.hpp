#pragma once
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace aimval {
struct TrainingOptions {
    bool enabled{}, dedicated{};
    int tolerance = 3;
    float scale = 1, opacity = .85f;
    std::string position = "bottom-left";
    std::vector<std::string> blocks;

    bool show(std::string_view id) const {
        return enabled && std::find(blocks.begin(), blocks.end(), id) != blocks.end();
    }
};

inline TrainingOptions training_options(const nlohmann::json& doc, bool movement_drill = false) {
    TrainingOptions out;
    if (!doc.is_object()) return out;
    try {
        out.dedicated = movement_drill || doc.value("dedicated", false);
        out.tolerance = std::clamp(doc.value("tolerance", 3), 0, 30);
        const auto active = doc.value("active", std::string("full"));
        const bool automatic = doc.value("auto", false) && !doc.value("locked", false);
        const auto selected = automatic ? (out.dedicated ? "movement" : "aim") : active;
        const auto& profiles = doc.at("profiles");
        if (!profiles.is_array()) return {};
        const auto find = [&](const std::string& id) {
            return std::find_if(profiles.begin(), profiles.end(), [&](const auto& p) {
                return p.is_object() && p.value("id", std::string{}) == id;
            });
        };
        auto profile = find(selected);
        if (profile == profiles.end()) profile = find(active);
        if (profile == profiles.end()) return {};
        out.enabled = doc.value("enabled", false);
        out.blocks = profile->at("blocks").get<std::vector<std::string>>();
        out.position = profile->value("position", out.position);
        out.scale = std::clamp(profile->value("scale", 1.f), .5f, 2.f);
        out.opacity = std::clamp(profile->value("opacity", .85f), .1f, 1.f);
    } catch (const nlohmann::json::exception&) { return {}; }
    return out;
}

struct JumpStats {
    int attempts{}, success{}, perfect{}, streak{}, best{}, last{};
    double landing_speed{}, takeoff_speed{}, average{}, squared{};
    std::int64_t first = -1, early = -1;
    std::array<int, 8> history{};
    bool accepted{};

    void interrupt() { first = early = -1; }
    void finish(int delta, bool jumped, int tolerance, double speed) {
        last = delta;
        accepted = jumped;
        takeoff_speed = jumped ? speed : 0;
        history[attempts % history.size()] = delta;
        ++attempts;
        const double change = delta - average;
        average += change / attempts;
        squared += change * (delta - average);
        if (jumped && delta >= 0 && delta <= tolerance) {
            ++success;
            if (delta == 0) ++perfect;
            best = std::max(best, ++streak);
        } else streak = 0;
        interrupt();
    }
    void step(std::int64_t tick, bool was_grounded, bool grounded, bool requested,
              bool jumped, int tolerance, double speed) {
        // Limit automatic detection to jump requests near the landing.
        constexpr int window = 32;
        if (!was_grounded) {
            if (requested) early = tick;
            if (grounded) {
                first = tick + 1;
                landing_speed = speed;
                if (first - early > window) early = -1;
            }
            return;
        }
        if (first < 0) return;
        if (tick - first > window) {
            if (early >= 0) finish(int(early - first), false, tolerance, speed);
            else interrupt();
        } else if (jumped) finish(int(tick - first), true, tolerance, speed);
        else if (!grounded) interrupt();
    }
};

struct TrainingHud {
    TrainingOptions options;
    JumpStats jumps;
    std::string keys, mouse, actions, history;
    double speed{}, move_error{}, fps{};
    int recovery_ticks = -1;
    float last_spread = -1;
};
} // namespace aimval
