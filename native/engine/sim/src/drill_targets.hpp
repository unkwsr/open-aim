#pragma once

#include "drill_runtime.hpp"

#include <algorithm>
#include <span>
#include <vector>

namespace av::sim::drill_detail {

// Keep the pose the player aimed at, before this tick moves the bots. Only build
// skeletons when a shot actually fires or tracking needs a sample.
class DrillTargets {
    struct Snapshot {
        std::uint32_t id;
        std::uint64_t born;
        DrillBodies::Pose pose;
    };
    std::vector<Snapshot> poses_;
    std::vector<DrillBodies::Shapes> shapes_;
    std::vector<ShotTarget> targets_;

public:
    void snapshot(std::span<const Bot> actors)
    {
        poses_.clear();
        for (const auto& actor : actors) {
            const auto& bot = actor.view;
            if (bot.visible && bot.alive)
                poses_.push_back({bot.id, bot.bornTick, bot_pose(bot)});
        }
    }

    // The returned spans live until the next build. Match by life even if a
    // spawn changed the actor order. Damage and visibility always stay live.
    std::span<const ShotTarget> build(const DrillBodies& bodies, std::span<const Bot> actors)
    {
        targets_.clear();
        shapes_.resize(actors.size());
        std::size_t next = 0;
        for (const auto& actor : actors) {
            const auto& bot = actor.view;
            if (!bot.visible || !bot.alive || bot.ccDismiss) continue;
            const auto matches = [&](const Snapshot& s) {
                return s.id == bot.id && s.born == bot.bornTick;
            };
            const Snapshot* shown = nullptr;
            if (next < poses_.size() && matches(poses_[next])) {
                shown = &poses_[next++];
            } else if (const auto it = std::ranges::find_if(poses_, matches); it != poses_.end()) {
                shown = &*it;
                next = static_cast<std::size_t>(it - poses_.begin()) + 1;
            }
            const auto boxes = bodies.place(*bot.body, shown ? shown->pose : bot_pose(bot),
                                             shapes_[targets_.size()]);
            targets_.push_back({bot.id, boxes, bot.body->shape == BodyShape::humanoid});
        }
        return targets_;
    }

    void clear_snapshot() { poses_.clear(); }
};

} // namespace av::sim::drill_detail
