#pragma once

#include "agents/agent_renderer.hpp"
#include "finisher/finisher.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// port: app/site/local/bot-ragdoll.mjs (bot-ragdoll-v1 / bot-death-anims-v1, createBotRagdolls)
// A killed agent bot plays VALORANT's own death reaction (BaseDeathReactions picks the clip from
// the hit region, the side the damage came from and the damage), then vanishes 0.5 s after the
// clip's OnDeadAndSettled mark. The gun is hidden while it plays. A bot killed in the air drops to
// its last ground height with gravity while its clip plays.
class BotRagdolls {
public:
    static constexpr double linger = .5, max_life = 4, gravity = 9.81;

    // side the damage came from, relative to the way the bot faces (model faces +Z turned by yaw)
    [[nodiscard]] static std::string_view damage_side(double yaw, double from_x, double from_z)
    {
        double a = std::atan2(from_x, from_z) - yaw;
        a = std::atan2(std::sin(a), std::cos(a));
        const double d = std::abs(a);
        constexpr double pi = std::numbers::pi;
        return d <= pi / 4 ? "Front" : d >= pi * 3 / 4 ? "Rear" : a > 0 ? "Left" : "Right";
    }

    // update(): end settled bodies and advance the rest, before the frame's actors are read.
    void update(double now)
    {
        for (auto it = corpses_.begin(); it != corpses_.end();) {
            auto& c = it->second;
            const double age = now - c.t0;
            if (c.finisher ? age >= c.finisher->length
                           : (age >= c.settle + linger && c.y <= c.floor) || age >= max_life) {
                it = corpses_.erase(it);
                continue;
            }
            draw(c, age);
            ++it;
        }
    }

    // seen(actor): true while this actor's body is dying here (the live draw skips it).
    bool seen(std::uint32_t id, std::uint64_t born, bool alive, bool air, double feet_y)
    {
        if (alive && !air) ground_[id] = feet_y;
        const auto c = corpses_.find(id);
        return c != corpses_.end() && c->second.born == born && !alive;
    }

    // The bot's live model as drawn this frame (entry.wasShown).
    void shown(const av::agents::Instance& drawn, std::uint64_t frame)
    {
        live_[drawn.id] = {drawn, frame};
    }

    // start(entry, actor, ...): the actor flipped from alive to dead this frame.
    template<class PickClip>
    bool start(std::uint32_t id, std::uint64_t born, std::uint64_t frame, double tick_y, bool air,
               double tick_x, double tick_z, double player_x, double player_z,
               std::string_view region, double damage, double now, PickClip&& pick)
    {
        return start(id, born, frame, tick_y, air, tick_x, tick_z, player_x, player_z,
                     region, damage, now, std::nullopt, std::forward<PickClip>(pick));
    }

    template<class PickClip>
    bool start(std::uint32_t id, std::uint64_t born, std::uint64_t frame, double tick_y, bool air,
               double tick_x, double tick_z, double player_x, double player_z,
               std::string_view region, double damage, double now,
               std::optional<double> world_floor, PickClip&& pick)
    {
        const auto live = live_.find(id);
        if (live == live_.end() || live->second.frame + 1 != frame
            || live->second.drawn.born != born || corpses_.contains(id)) {
            return false;
        }
        const auto& drawn = live->second.drawn;
        const auto side = damage_side(drawn.yaw, player_x - tick_x, player_z - tick_z);
        std::optional<av::agents::DeathClip> clip = pick(region, side, damage);
        if (!clip) return false;
        // Prefer the actual floor below the bot so bots spawned/killed in the air or over lower
        // ground always fall to the ground instead of freezing mid-air.
        const double fallback_floor = (air && ground_.contains(id)) ? ground_.at(id) : tick_y;
        const double floor_y = (world_floor && *world_floor <= tick_y + 0.05)
            ? std::min(tick_y, *world_floor) : fallback_floor;
        const double start_y = std::max(tick_y, static_cast<double>(drawn.position.y));
        // The key outlives the corpse: a drawn frame may still hold its name.
        const std::string_view key = *keys_.insert(std::move(clip->key)).first;
        Corpse c{drawn, born, key, now, start_y, 0, floor_y, clip->hold, clip->settle};
        c.drawn.dead = true;
        c.drawn.xray = false;
        c.drawn.firing = c.drawn.hit = c.drawn.reloading = c.drawn.equipping = false;
        c.drawn.crouch = 0;
        c.drawn.pitch = 0;
        c.drawn.head = {};
        c.drawn.has_velocity = false;
        c.drawn.velocity = {};
        // bot-death-air-v1: the death clip plays on its own clock. A bot killed in the air (COUNTER
        // RAZE ULT Raze, copycat jumps) kept its air phase / move state / Raze layers, so the clip
        // was sampled on the air clock and stood still in its first (standing) frame.
        c.drawn.air_phase = 0;
        c.drawn.air_time = 0;
        c.drawn.cc_ms = 0;
        c.drawn.cc_mst = 0;
        c.drawn.cc_has_velocity = false;
        c.drawn.local_pose.reset();
        c.drawn.ghost = -1.f;
        auto& stored = corpses_.insert_or_assign(id, std::move(c)).first->second;
        draw(stored, 0);
        return true;
    }

    // finish(): a body that just started dying plays a finisher instead. With a clip the victim
    // faces its killer, as VALORANT turns it; without one it keeps its own death clip.
    struct Finish {
        glm::vec3 feet;
        float yaw;
    };
    std::optional<Finish> finish(std::uint32_t id, std::shared_ptr<const av::finisher::Script> script,
                                 std::string clip, double player_x, double player_z)
    {
        const auto found = corpses_.find(id);
        if (found == corpses_.end()) return std::nullopt;
        auto& c = found->second;
        const auto yaw = static_cast<float>(std::atan2(player_x - c.drawn.position.x, player_z - c.drawn.position.z));
        if (!clip.empty()) {
            c.key = *keys_.insert(std::move(clip)).first;
            const double frames = script->clip.at("frames").get<double>();
            c.hold = std::max(0.0, (frames - 1) / frames * script->clip.at("duration").get<double>() - 1e-4);
            c.drawn.yaw = yaw;
        }
        c.drawn.outline = false;
        c.y = c.floor; // the effect stands on the ground, so an airborne victim does too
        c.drawn.position.y = static_cast<float>(c.y);
        c.finisher = std::move(script);
        c.finish_yaw = yaw;
        c.feet = c.drawn.position;
        return Finish{c.feet, yaw};
    }

    void emit(std::vector<av::agents::Instance>& out) const
    {
        for (const auto& [id, c] : corpses_) {
            auto instance = c.drawn;
            if (c.finisher) {
                const auto body = c.finisher->body(static_cast<float>(c.last_t));
                if (body.hidden) continue;
                const float s = std::sin(c.finish_yaw), k = std::cos(c.finish_yaw);
                instance.position = c.feet + glm::vec3{k * body.offset.x + s * body.offset.z, body.offset.y,
                                                       -s * body.offset.x + k * body.offset.z};
                instance.burn = body.burn;
                instance.burn_color = body.color;
            }
            instance.death_clip = c.key;
            instance.death_seconds = c.shown;
            out.push_back(instance);
        }
    }

    void end_frame(std::uint64_t frame)
    {
        std::erase_if(live_, [frame](const auto& pair) { return pair.second.frame + 1 < frame; });
    }

    void clear()
    {
        corpses_.clear();
        ground_.clear();
        live_.clear();
    }

    [[nodiscard]] bool empty() const { return corpses_.empty(); }

private:
    struct Corpse {
        av::agents::Instance drawn;
        std::uint64_t born{};
        std::string_view key;
        double t0{}, y{}, vy{}, floor{}, hold{}, settle{};
        double last_t{}, shown{};
        std::shared_ptr<const av::finisher::Script> finisher;
        float finish_yaw{};
        glm::vec3 feet{};
    };
    struct Live {
        av::agents::Instance drawn;
        std::uint64_t frame{};
    };

    static void draw(Corpse& c, double t)
    {
        if (c.y > c.floor) { // killed in the air: fall to the last ground height
            const double dt = std::min(.05, std::max(0.0, t - c.last_t));
            c.vy -= gravity * dt;
            c.y = std::max(c.floor, c.y + c.vy * dt);
            c.drawn.position.y = static_cast<float>(c.y);
        }
        c.last_t = t;
        c.shown = std::min(t, c.hold);
    }

    std::unordered_map<std::uint32_t, Corpse> corpses_;
    std::unordered_map<std::uint32_t, double> ground_;
    std::unordered_map<std::uint32_t, Live> live_;
    std::set<std::string, std::less<>> keys_;
};
