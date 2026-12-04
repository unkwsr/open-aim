#pragma once

#include "av/net/client.hpp"

#include <filesystem>
#include <random>

namespace av::net {

[[nodiscard]] bool duel_bot_rank(std::string_view rank);

struct BotProfile {
    struct Range {
        double mean, spread;
    };
    Range reaction, overshoot, brake;
    double flickBase, flickAngle, overshootChance;
    double tracking, firstAccuracy, crouch, jiggle, preAim;
    int spray;
    double headBelowEye, waypointTolerance, defenderHold, jiggleTime, jiggleOut;
    double jiggleOutFraction, jiggleBackFraction, shotInterval, burstRecovery;

    [[nodiscard]] static BotProfile load(const std::filesystem::path& path, std::string_view rank);
};

class DuelBot {
public:
    DuelBot(BotProfile profile, std::uint32_t seed);
    void set_skins(SlotSkins skins) { skins_ = std::move(skins); }
    [[nodiscard]] const SlotSkins& skins() const { return skins_; }
    [[nodiscard]] sim::PlayerInput input(const Client& client, Tick now,
                                         const sim::ProjectileWorld* world = nullptr);

private:
    [[nodiscard]] double uniform();
    [[nodiscard]] double sample(BotProfile::Range range);
    void move_toward(sim::PlayerInput& input, sim::Vec3 delta, double yaw) const;

    BotProfile profile_;
    std::mt19937 random_;
    SlotSkins skins_{};
    std::uint32_t round_ = 0;
    sim::Vec3 spawn_{};
    sim::ViewAngles aim_{}, flickFrom_{};
    Tick fightStart_ = 0, seen_ = 0, reaction_ = 0, brake_ = 0, ready_ = 0, nextBurst_ = 0;
    int spray_ = 0;
    double overshoot_ = 0, miss_ = 0;
    bool fighting_ = false, tracking_ = false, crouch_ = false, jiggle_ = false;
};

} // namespace av::net
