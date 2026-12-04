#include "drill_audio.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace aimval {
namespace {

glm::vec3 position(av::sim::Vec3 value)
{
    return {float(value.x), float(value.y), float(value.z)};
}

}

DrillAudio::DrillAudio(const std::filesystem::path& root, bool playback, std::string skin)
    : mixer(playback), bank_(root), skin_(std::move(skin))
{
}

void DrillAudio::emit(av::audio::Cue cue, std::string_view weapon, unsigned stage)
{
    const auto skin = skins_.find(weapon);
    ++requested[static_cast<unsigned>(cue)];
    played[static_cast<unsigned>(cue)] += bank_.play(
        mixer, cue, weapon, skin != skins_.end() ? skin->second : skin_, stage);
}

void DrillAudio::preload(std::string_view weapon, std::string skin)
{
    bank_.preload(mixer, weapon, skin);
    skins_.insert_or_assign(std::string(weapon), std::move(skin));
}

void DrillAudio::set_volume(float master, float effects)
{
    mixer.volume(master * effects);
}

void DrillAudio::confirm_hit(std::string_view weapon, bool headshot)
{
    emit(headshot ? av::audio::Cue::head : av::audio::Cue::body, weapon);
}

void DrillAudio::confirm_kill(std::string_view weapon, std::string_view skin, unsigned stage)
{
    const auto cue = av::audio::Cue::kill;
    ++requested[static_cast<unsigned>(cue)];
    played[static_cast<unsigned>(cue)] += bank_.play(mixer, cue, weapon, skin, stage);
}

std::size_t DrillAudio::start_ambience(std::string_view map)
{
    return bank_.play_ambience(mixer, map);
}

void DrillAudio::stop_ambience()
{
    mixer.stop(av::audio::VoiceGroup::ambience);
}

void DrillAudio::reset_equip() noexcept
{
    equipped_ = false;
    step_time_ = 0;
}

// Upstream app/site/next/js/OkAdunfX.js:841 @ f74986c (shot dispatch).
void DrillAudio::step(const av::sim::PlayerState& player, const av::sim::MovementPose& pose,
                      const av::sim::WeaponDefinition& definition,
                      const av::sim::WeaponState& gun, std::uint64_t shots, bool alternate,
                      std::uint32_t swaps)
{
    using av::audio::Cue;
    const auto [yaw, pitch] = pose.view;
    const auto horizontal = std::cos(pitch);
    mixer.listener(position(pose.eye), {float(-std::sin(yaw) * horizontal),
                   float(std::sin(pitch)), float(-std::cos(yaw) * horizontal)});
    const auto& weapon = definition.id;
    if (!std::exchange(equipped_, true)) {
        emit(Cue::equip, weapon);
        airborne_ = !player.grounded;
        airborne_height_ = pose.feet.y;
    }
    // Upstream weapon state publishes equipAt from equipTick, so one cue per slot switch.
    // Source: app/site/next/js/OkAdunfX.js:433 @ f74986c.
    if (swaps != equip_count_) {
        emit(Cue::equip, weapon);
        ++equip_cues;
        equip_count_ = swaps;
    }
    // Upstream app/site/next/js/OkAdunfX.js:33,841 @ f74986c (t1 and Jp).
    const bool airborne = !player.grounded;
    if (airborne) {
        airborne_height_ = airborne_ ? std::max(airborne_height_, pose.feet.y) : pose.feet.y;
    } else {
        const bool landed = airborne_ && airborne_height_ - pose.feet.y >= 1.05;
        if (landed) {
            emit(Cue::land, weapon);
        }
        const auto speed = std::hypot(player.velocity.x, player.velocity.z);
        const auto run = definition.runSpeed;
        // Walk maxSpeed is 0.6 in the upstream movement rules.
        const auto walk = .6 * run;
        constexpr auto dt = av::sim::tick_seconds;
        if (speed >= .6 * run && player.crouchAmount <= .5) {
            step_time_ += dt;
        } else {
            step_time_ = std::max(0.0, step_time_ - (speed < .5 * walk ? dt : 2 * dt));
        }
        if (step_time_ >= .29) {
            step_time_ -= .29;
            if (!landed && speed >= (walk + run) * .5) {
                emit(Cue::step, weapon);
            }
        }
    }
    airborne_ = airborne;
    const auto reload = gun.reloadEndTick;
    if (reload && reload != reload_) {
        emit(Cue::reload, weapon);
    } else if (!reload && reload_) {
        mixer.stop(av::audio::VoiceGroup::action);
    }
    reload_ = reload;
    while (shots_ < shots) {
        emit(alternate ? Cue::alternate : Cue::fire, weapon);
        ++shots_;
    }
}

// Upstream app/site/aim-audio/hit-feedback.mjs:83-101 @ f74986c (per actor).
void DrillAudio::step(const av::sim::DrillRound& round, bool alternate)
{
    using av::audio::Cue;
    using av::sim::BodyShape;
    using av::sim::HitZone;
    const auto& result = round.result();
    const auto& weapon = round.weapon();
    step(round.player(), round.pose(), weapon, round.weapon_state(),
         result.shots, alternate, round.equip_count());
    const auto bot_for = [&](auto id) {
        return std::ranges::find(round.bots(), id, &av::sim::DrillBot::id);
    };
    std::map<std::uint32_t, bool> hit_parts;
    bool grid = false;
    for (const auto& hit : round.hits()) {
        const auto bot = bot_for(hit.id);
        if (bot == round.bots().end()) {
            continue;
        }
        if (bot->body->shape == BodyShape::sphere) {
            grid = true;
        } else {
            hit_parts[hit.id] |= hit.zone == HitZone::head;
        }
    }
    if (grid) {
        emit(Cue::grid, weapon.id);
    }
    for (const auto [id, head] : hit_parts) {
        if (!head || bot_for(id)->alive) {
            emit(head ? Cue::head : Cue::body, weapon.id);
        }
    }
    while (kills_ < result.kills) {
        emit(Cue::kill, weapon.id, static_cast<unsigned>(++kills_));
    }
    for (const auto& shot : round.enemy_shots()) {
        const auto bot = bot_for(shot.id);
        if (bot != round.bots().end()) {
            const auto& equipped = bot->body->weapon;
            ++requested[static_cast<unsigned>(Cue::enemy)];
            played[static_cast<unsigned>(Cue::enemy)] += bank_.play(
                mixer, Cue::enemy, equipped ? std::string_view(*equipped) : "vandal", {}, 1,
                position(bot->position + bot->offset), static_cast<float>(shot.distance));
        }
    }
}

}
