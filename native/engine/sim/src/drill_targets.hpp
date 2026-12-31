#pragma once

#include "drill_runtime.hpp"

#include <algorithm>
#include <array>
#include <span>
#include <vector>

namespace av::sim::drill_detail {

// Keep the pose the player aimed at, before this tick moves the bots. Only build
// skeletons when a shot actually fires or tracking needs a sample.
class DrillTargets {
public:
    // iso-shield-hitbox-v1: the bot shapes, plus one for Iso's shield while it is up.
    using Shapes = std::array<HitShape, DrillBodies::shapeCount + 1>;

private:
    struct Snapshot {
        std::uint32_t id;
        std::uint64_t born;
        DrillBodies::Pose pose;
    };
    std::vector<Snapshot> poses_;
    std::vector<DrillBodies::Shapes> bodies_;
    std::vector<Shapes> shapes_;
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
    // shields: Iso's shield is as large as it looks, not only the body behind it.
    std::span<const ShotTarget> build(const DrillBodies& bodies, std::span<const Bot> actors,
                                      bool shields = false)
    {
        targets_.clear();
        bodies_.resize(actors.size());
        if (shields) shapes_.resize(actors.size());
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
            const auto pose = shown ? shown->pose : bot_pose(bot);
            std::span<const HitShape> boxes = bodies.place(*bot.body, pose, bodies_[targets_.size()]);
            if (shields && bot.isoShield && bot.body->shape == BodyShape::humanoid) {
                auto& all = shapes_[targets_.size()];
                std::ranges::copy(boxes, all.begin());
                all[boxes.size()] = shield_shape(pose);
                boxes = {all.data(), boxes.size() + 1};
            }
            targets_.push_back({bot.id, boxes, bot.body->shape == BodyShape::humanoid});
        }
        return targets_;
    }

    void clear_snapshot() { poses_.clear(); }

    // The shield mesh the client draws around the bot is 1.2 m wide, from the feet to 2.13 m,
    // and does not get lower with a crouch. A body zone: a ray that also crosses the head
    // still counts as a head hit.
    static HitShape shield_shape(const DrillBodies::Pose& pose)
    {
        constexpr double radius = .6, half = .465, centre = 1.065;
        return {HitShapeKind::capsule, HitZone::body,
                pose.position + Vec3{0, centre * pose.scale, 0}, {1, 0, 0, 0},
                radius * pose.scale, half * pose.scale};
    }
};

} // namespace av::sim::drill_detail
