#include "av/core/reload_timing.hpp"
#include "weapon_model.hpp"
#include "collision_math.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace av::sim {
namespace {

enum Stance : unsigned { walk, run, air, crouch, rope, special };

std::int64_t interval(double rate)
{
    return std::max<std::int64_t>(1, std::llround(tick_rate / rate));
}

std::int64_t duration_ticks(double seconds)
{
    return static_cast<std::int64_t>(std::ceil(seconds * tick_rate));
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6355-6369) @f74986c
double speed_ratio(const WeaponDefinition::Model& model, unsigned stance, double speed)
{
    const double cap = model.speedCaps[stance == air || stance == crouch || stance == special
        ? stance : run];
    return cap > 0 && speed < cap ? std::max(0.0, speed / cap) : 1;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6382-6456, 6789-6796) @f74986c
void update_movement_error(WeaponState& state, const WeaponDefinition::Model& model,
                           const WeaponInput& input, const PlayerState& player)
{
    const double now = state.tick * tick_seconds;
    const double speed = input.ropeSpeed ? std::abs(*input.ropeSpeed)
        : std::hypot(player.velocity.x, player.velocity.z);
    const unsigned rawStance = input.ropeSpeed ? rope : !player.grounded ? air
        : input.crouchHeld && player.crouchAmount >= 1 ? crouch
        : speed <= model.speedCaps[walk] + model.walkSpeedEpsilon ? walk : run;
    state.stance = rawStance;
    if (rawStance == walk && state.lastRun >= 0 && state.runStart >= 0
        && now - state.lastRun <= model.walkDelay
        && state.lastRun - state.runStart > model.runTrigger) {
        state.stance = run;
    }
    if (rawStance == run) {
        state.lastRun = now;
    }
    if (state.stance != run) {
        state.runStart = now;
    }
    if (!state.wasGrounded && player.grounded) {
        state.landingTime = now;
        state.landingSpeed = input.landingSpeed.value_or(speed);
    }
    state.wasGrounded = player.grounded;
    const double ratio = speed_ratio(model, state.stance, speed);
    const double landingElapsed = state.landingTime >= 0 ? now - state.landingTime : -1;
    const auto error_for = [&](WeaponDecay& decay, const MovementErrorModel& error,
                               const SprayState& spray) {
        double target = sample_weapon_curve(error.move[state.stance], ratio);
        if (input.taggedStance && *input.taggedStance < error.tag.size()) {
            const double taggedRatio = speed_ratio(model, *input.taggedStance, input.taggedSpeed);
            const double tagged = sample_weapon_curve(error.tag[state.stance], taggedRatio);
            if (tagged > 0 && ratio >= error.tagMin) {
                target = tagged;
            }
        }
        decay_weapon_value(decay, error.decay, target,
                           weapon_interpolation(spray.progress), now);
        const double landing = !error.land.empty() && landingElapsed >= 0
                && landingElapsed <= error.land.back().time
            ? sample_weapon_curve(error.land, landingElapsed)
                * sample_weapon_curve(error.move[air], state.landingSpeed * 100)
            : 0;
        return decay.value + landing;
    };
    const double hip = error_for(state.movementHip, model.move, state.hip);
    const double zoom = model.zoomMove
        ? error_for(state.movementZoom, *model.zoomMove, state.zoom) : hip;
    state.movementError = state.zoomLevel > 0 ? zoom : hip;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 8288-8299) @f74986c
ShotPellet uniform_cone(Vec3 aim, double degrees, ShotRandom& random)
{
    if (degrees <= 0) {
        return {aim};
    }
    const double radius = random.next();
    const double angle = random.next();
    return {powered_cone(aim, degrees, 0.5, angle, radius), angle, radius};
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 8300-8352) @f74986c
void spread_pellets(WeaponShot& shot, Vec3 aim, double power, int retries, ShotRandom& random)
{
    std::array<Vec3, 16> coverage{};
    for (std::size_t i = 0; i < shot.pelletCount; ++i) {
        if (shot.spreadDegrees <= 0) {
            shot.pellets[i] = {aim};
            continue;
        }
        double bestDistance = -1;
        for (int attempt = 0; attempt <= retries; ++attempt) {
            const double angular = random.next();
            const double radial = random.next();
            constexpr double radians = std::numbers::pi / 180;
            const double angle = angular * std::numbers::pi * 2;
            const double radius = std::pow(radial, power) * radians;
            const double sine = std::sin(radius);
            const Vec3 point{std::cos(radius), sine * std::cos(angle), sine * std::sin(angle)};
            double distance = i == 0 ? 0 : std::numeric_limits<double>::infinity();
            for (std::size_t prior = 0; prior < i; ++prior) {
                distance = std::min(distance, collision_math::square_length(point - coverage[prior]));
            }
            if (distance > bestDistance) {
                bestDistance = distance;
                shot.pellets[i].angleSample = angular;
                shot.pellets[i].radiusSample = radial;
                coverage[i] = point;
            }
        }
        auto& pellet = shot.pellets[i];
        pellet.direction = powered_cone(aim, shot.spreadDegrees, power,
                                        pellet.angleSample, pellet.radiusSample);
    }
}

// port: app/site/next/js/CnrSARj_.js (beautified 2382-2491) @f74986c
WeaponShot make_shot(WeaponState& state, const WeaponDefinition::Model& model,
                    const WeaponInput& input, ViewAngles view, Vec3 eye, double seconds,
                    ShotRandom& random)
{
    const bool ads = state.zoomLevel > 0;
    auto& spray = ads && model.zoom ? state.zoom : state.hip;
    const auto& fire = ads && model.zoom ? *model.zoom : model.hip;
    const bool altPellets = input.alternate && model.altPellets > 0;
    const bool bucky = altPellets && !model.classicBurst;
    const bool knife = model.knifeBurst;
    const bool knifeBurst = knife && input.alternate;
    WeaponShot shot;
    shot.origin = eye;
    shot.buckyAlternate = bucky;
    shot.knifeBurst = knifeBurst;
    shot.pelletCount = static_cast<std::size_t>(altPellets ? model.altPellets
        : knifeBurst ? state.magazine : model.pellets);
    if (altPellets && model.classicBurst && input.limitedAmmo) {
        shot.pelletCount = std::min(shot.pelletCount, static_cast<std::size_t>(state.magazine));
    }
    if (!input.perfectAccuracy && !knife) {
        const auto recoil = spray_recoil(spray);
        view.yaw += recoil.yaw;
        view.pitch += recoil.pitch;
        shot.firingDegrees = firing_error(spray, fire, state.stance, ads);
        begin_spray_shot(spray, fire, state.stance, seconds, random);
    }
    const double move = input.movable ? state.movementError : 0;
    shot.spreadDegrees = knife ? (knifeBurst ? model.altSpread : 0)
        : input.perfectAccuracy ? 0 : std::max(0.0, (altPellets ? model.altSpread : shot.firingDegrees) + move);
    const double horizontal = std::cos(view.pitch);
    const Vec3 aim{-std::sin(view.yaw) * horizontal, std::sin(view.pitch),
                   -std::cos(view.yaw) * horizontal};
    if (bucky) {
        shot.pellets[0] = uniform_cone(aim, input.perfectAccuracy ? 0 : move, random);
        for (std::size_t i = 1; i < shot.pelletCount; ++i) {
            shot.pellets[i] = uniform_cone(shot.pellets[0].direction, shot.spreadDegrees, random);
        }
    } else {
        const int retries = knife ? model.retries : shot.pelletCount > 1 ? model.retries : 0;
        const double power = knife ? 0.5 : fire.spreadPower[state.stance];
        spread_pellets(shot, aim, power, retries, random);
    }
    return shot;
}

}

WeaponState equip_weapon(const WeaponDefinition& weapon)
{
    WeaponState state;
    state.magazine = weapon.magazineSize;
    state.naru.was_melee = weapon.id == "melee";
    if (weapon.model) {
        state.hip = initial_spray(weapon.model->hip);
        if (weapon.model->zoom) {
            state.zoom = initial_spray(*weapon.model->zoom);
        }
    }
    return state;
}

// port: app/site/next/js/CnrSARj_.js (beautified 2851-2854),
// OkAdunfX.js (beautified 13079-13105) @f74986c
void update_weapon_zoom(WeaponState& state, const WeaponDefinition& weapon, std::optional<int> level)
{
    // ads-during-draw-v1: VALORANT lets you aim before the draw finishes (user-confirmed 16 Dec);
    // only firing waits for equipReadyTick. Was web-equip-v1 (OkAdunfX.js setEquipZoomBlocked).
    if (level && (*level <= 0 || state.tick + 1 > state.zoomUnlockTick)) {
        state.zoomLevel = std::clamp(*level, 0, static_cast<int>(weapon.levels.size()));
    }
    const bool ads = state.zoomLevel > 0;
    const double seconds = ads ? weapon.zoomInSeconds : weapon.zoomOutSeconds;
    const double amount = seconds > 0 ? tick_seconds / seconds : 1;
    state.adsAmount = std::clamp(state.adsAmount + (ads ? amount : -amount), 0.0, 1.0);
    const double target = ads ? weapon.levels[state.zoomLevel - 1].magnification : 1;
    if (target != state.zoomTarget) {
        state.zoomFrom = state.zoomMagnification;
        state.zoomTarget = target;
        state.zoomAmount = 0;
        state.zoomDuration = target <= 1 ? weapon.zoomOutSeconds
            : state.zoomFrom <= 1 ? weapon.zoomInSeconds : weapon.successiveZoomSeconds;
    }
    const double step = state.zoomDuration > 0 ? tick_seconds / state.zoomDuration : 1;
    state.zoomAmount = std::min(1.0, state.zoomAmount + step);
    state.zoomMagnification = state.zoomFrom
        + (state.zoomTarget - state.zoomFrom) * state.zoomAmount;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 257-262, 1477-1481) @f74986c
double weapon_sensitivity(const WeaponState& state, const WeaponDefinition& weapon,
                          double adsMultiplier, double scopedMultiplier)
{
    if (state.zoomLevel <= 0 || weapon.levels.empty()) {
        return 1;
    }
    const auto& level = weapon.levels[static_cast<std::size_t>(state.zoomLevel - 1)];
    return (level.scoped ? scopedMultiplier : adsMultiplier) / level.magnification;
}

double look_sensitivity(const WeaponState& state, const WeaponDefinition& weapon,
                        std::optional<int> requestedZoom, double adsMultiplier,
                        double scopedMultiplier)
{
    if (requestedZoom) {
        if (*requestedZoom <= 0) {
            return 1;
        }
        if (state.tick + 1 > state.zoomUnlockTick && !weapon.levels.empty()) {
            const auto index = static_cast<std::size_t>(
                std::clamp(*requestedZoom, 1, static_cast<int>(weapon.levels.size())) - 1);
            const auto& level = weapon.levels[index];
            return (level.scoped ? scopedMultiplier : adsMultiplier) / level.magnification;
        }
    }
    return weapon_sensitivity(state, weapon, adsMultiplier, scopedMultiplier);
}

// port: app/site/next/js/CnrSARj_.js (beautified 3178-3198) @f74986c
double weapon_movement_ratio(const WeaponState& state, const WeaponDefinition& weapon)
{
    return state.zoomLevel > 0 ? weapon.zoomMoveRatio : 1;
}

// port: app/site/next/js/CnrSARj_.js (beautified 1904-1911, 2680-2709, 2861-2869,
// 3050-3054, 3595-3645), OkAdunfX.js (beautified 13245-13259) @f74986c
std::optional<WeaponShot> step_weapon(WeaponState& state, const WeaponDefinition& weapon,
                                     const WeaponInput& input, const PlayerState& player,
                                     Vec3 eye, ShotRandom& random)
{
    ++state.tick;
    if (!weapon.canFire) {
        // Melee swings are viewmodel events. This ruleset does not simulate melee damage.
        if (weapon.id == "melee") {
            const bool pressed = input.fire && !state.firedThisPress;
            state.firedThisPress = input.fire && !input.blocked;
            if (!input.blocked && state.tick >= state.equipReadyTick && (pressed || input.alternate)) {
                state.viewmodel_burst = {state.tick, state.tick, 0, 0, input.alternate};
            }
        }
        // port: OkAdunfX.js:948 and BiMsX6Xn.js:19 @91eb5be
        auto& melee = state.melee;
        auto& naru = state.naru;
        if (weapon.id == "melee" && !naru.was_melee) {
            if (!naru.keeps) naru.form = av::melee::NaruForm::katana;
            naru.committed_tick = naru.keeps ? melee.tick : -1;
        }
        if (weapon.id == "melee") {
            const bool keeps = input.formSwap[0] > 0;
            if (naru.keeps && !keeps) naru.form = av::melee::NaruForm::katana; // another knife in its place
            naru.keeps = keeps;
        }
        naru.was_melee = weapon.id == "melee";
        constexpr auto light = tick_rate / 2;
        constexpr auto heavy = tick_rate;
        constexpr auto window = tick_rate / 4;
        const bool melee_ready = state.tick >= state.equipReadyTick &&
            state.tick - melee.light_tick >= light && state.tick - melee.heavy_tick >= heavy;
        // Inspect may start during the equip, so a switch followed by inspect plays at once.
        const bool melee_equipping = state.tick < state.equipReadyTick;
        if (weapon.id == "melee" && !input.blocked && (melee_ready || melee_equipping)) {
            const unsigned swings = input.naruKami
                ? av::melee::swing_count("naru-kami", naru.form == av::melee::NaruForm::kunai)
                : std::max(1u, input.meleeSwingCount);
            if (melee_ready && input.alternate) {
                melee.tick = melee.heavy_tick = state.tick;
                melee.heavy = true;
                melee.inspect = false;
                melee.transform = false;
                melee.form = naru.form;
            } else if (melee_ready && input.fire) {
                melee.combo = melee.light_tick > melee.heavy_tick &&
                    state.tick - melee.light_tick <= light + window
                    ? (melee.combo + 1) % swings : 0;
                melee.tick = melee.light_tick = state.tick;
                melee.heavy = false;
                melee.inspect = false;
                melee.transform = false;
                melee.form = naru.form;
            } else if (input.inspect && !(input.kuronamiMelee && melee.inspect)) {
                melee.tick = state.tick;
                melee.heavy = false;
                melee.inspect = true;
                melee.transform = false;
                melee.form = naru.form;
            }
        }
        // port: app/site/next/js/OkAdunfX.js:948 (/^naru-kami/ block) @91eb5be
        if (input.naruKami && weapon.id == "melee" && melee.inspect && !melee.transform &&
            naru.committed_tick != melee.tick && input.inspectHeld) {
            constexpr double katana_hold_seconds = 1.65;
            constexpr double kunai_hold_seconds = 1.03;
            const double hold = naru.form == av::melee::NaruForm::kunai
                ? kunai_hold_seconds : katana_hold_seconds;
            const double now = static_cast<double>(state.tick) * tick_seconds;
            const double inspect_at = static_cast<double>(melee.tick) * tick_seconds;
            if (now - inspect_at >= hold) {
                naru.committed_tick = melee.tick;
                const auto from = naru.form;
                const auto to = from == av::melee::NaruForm::kunai
                    ? av::melee::NaruForm::katana : av::melee::NaruForm::kunai;
                melee.tick = state.tick;
                melee.heavy = false;
                melee.inspect = true;
                melee.transform = true;
                melee.from = from;
                melee.form = to;
                naru.form = to;
            }
        }
        // knife-forms-v1: Melee_Coven_Lv2_Skin's timer. A tap is enough; any other move before it is due keeps the shape.
        if (weapon.id == "melee" && naru.keeps && melee.inspect && melee.tick >= 0 && naru.committed_tick != melee.tick) {
            const bool other = melee.form == av::melee::NaruForm::kunai;
            if (static_cast<double>(state.tick - melee.tick) * tick_seconds >= input.formSwap[other]) {
                naru.committed_tick = melee.tick;
                naru.form = other ? av::melee::NaruForm::katana : av::melee::NaruForm::kunai;
            }
        }
        return {};
    }
    state.naru.was_melee = false;
    const auto& model = *weapon.model;
    // port: app/site/next/js/CnrSARj_.js (wC: equipTick + AP draw seconds) - fire, reload and
    // knife wait for the draw after a switch or buy; ADS too (update_weapon_zoom).
    const bool equipping = state.tick < state.equipReadyTick;
    const bool finiteAmmo = input.limitedAmmo || model.knifeBurst;
    const auto clear_reload = [&] {
        state.reloadEndTick = 0;
        state.reloadRoundEndTick = 0;
        state.reloadDurationSeconds = 0;
        state.reloadEmpty = false;
        state.reloadPerRound = false;
    };
    const auto is_per_round_weapon = [](std::string_view id) {
        return id == "marshal" || id == "bucky";
    };
    const auto reload = [&] {
        const bool empty = state.magazine <= 0;
        const bool per_round = is_per_round_weapon(weapon.id);
        double duration = weapon.reloadSeconds;
        if (weapon.id == "outlaw") {
            // Doublesniper break-action: partial (1 round left) = 2.3 s, empty (0 left) = 3.8 s.
            duration = empty ? 3.8 : 2.3;
        } else if (per_round && weapon.magazineSize > 0) {
            const int missing = finiteAmmo ? std::max(0, weapon.magazineSize - state.magazine) : weapon.magazineSize;
            const int rounds = missing > 0 ? missing : weapon.magazineSize;
            duration = av::reload::shell_interval * rounds;
        }
        const auto cue = av::reload::timing(weapon.id, empty);
        const double insert = per_round ? av::reload::first_shell(weapon.id) : duration * cue.seat / cue.active_end;
        state.reloadRoundEndTick = state.tick + std::max<std::int64_t>(1, duration_ticks(insert));
        // Re-entering ADS after a reload must not resume a cancelled burst.
        state.burstRemaining = 0;
        state.reloadDurationSeconds = duration;
        state.reloadEmpty = empty;
        state.reloadPerRound = per_round;
        state.reloadEndTick = state.tick + std::max<std::int64_t>(1, duration_ticks(duration));
        state.zoomUnlockTick = state.reloadEndTick - 1;
        state.zoomLevel = 0;
    };
    // port: OkAdunfX.js requestReload (open-aim PR 44): with unlimited ammo R always
    // (re)starts the reload; with limited ammo it waits for a running reload or a non-full mag.
    if (input.reload && !input.blocked && !equipping
        && weapon.reloadSeconds > 0 && weapon.reserveAmmo > 0
        && (!finiteAmmo || (state.reloadEndTick == 0 && state.magazine < weapon.magazineSize))) {
        // The upstream reload request runs before incrementing the simulation tick.
        reload();
        --state.reloadEndTick;
        if (state.reloadRoundEndTick > 0) --state.reloadRoundEndTick;
        --state.zoomUnlockTick;
    }
    if (state.reloadEndTick != 0) {
        // A switch saves the live magazine only. Commit once on the insert tick,
        // keeping recovery, ADS, sound and the next legal shot on the original clock.
        if (state.reloadRoundEndTick && state.tick >= state.reloadRoundEndTick) {
            const auto inserted = state.reloadRoundEndTick;
            state.reloadRoundEndTick = 0;
            if (state.reloadPerRound) {
                if (state.magazine < weapon.magazineSize) ++state.magazine;
                const auto next = inserted + duration_ticks(av::reload::shell_interval);
                if (next <= state.reloadEndTick) state.reloadRoundEndTick = next;
            } else if (weapon.id == "outlaw" && state.reloadEmpty && state.magazine == 0) {
                state.magazine = 1;
                const auto cue = av::reload::timing(weapon.id, true);
                const auto start = state.reloadEndTick - duration_ticks(state.reloadDurationSeconds);
                state.reloadRoundEndTick = start + duration_ticks(state.reloadDurationSeconds * cue.second / cue.active_end);
            } else {
                state.magazine = weapon.magazineSize;
            }
        }
        if (state.tick >= state.reloadEndTick) clear_reload();
    }
    const bool ads = state.zoomLevel > 0;
    update_movement_error(state, model, input, player);
    advance_spray(state.hip, model.hip, state.stance, ads);
    if (model.zoom) {
        advance_spray(state.zoom, *model.zoom, state.stance, ads);
    }
    const bool firing = input.fire || (input.alternate && (model.altPellets > 0 || model.knifeBurst));
    if (!firing || input.blocked) {
        state.firedThisPress = false;
    }
    if (finiteAmmo && state.magazine <= 0 && state.reloadEndTick == 0 && !input.blocked
        && !equipping && weapon.reserveAmmo > 0) {
        reload();
    }
    const bool burst = ads && model.burstShots > 0;
    const bool continueBurst = burst && state.burstRemaining > 0;
    const auto cadence = interval(burst ? model.burstRate : ads ? weapon.zoomFireRate : weapon.fireRate);
    const auto trigger = trigger_rule(weapon.id);
    const bool needsCadence = burst || input.holdFire || trigger.semiAuto;
    const bool exactFire = !burst && weapon.exactFire;
    const double exactGap = tick_rate / (ads ? weapon.zoomFireRate : weapon.fireRate);
    const double fireDue = state.lastFireAt + exactGap;
    // A shot never leaves before it is due; the epsilon only absorbs floating-point error.
    const bool ready = !needsCadence
        || (exactFire ? static_cast<double>(state.tick) + 1e-6 >= fireDue
                      : state.tick - state.lastFireTick >= cadence);
    const bool heldRefire = trigger.semiAuto && trigger.heldRefireSeconds > 0 && input.fire &&
        !input.alternate && state.tick - state.lastFireTick >=
            std::max(cadence, duration_ticks(trigger.heldRefireSeconds));
    const bool newPress = trigger.semiAuto ? !state.firedThisPress || heldRefire
                                           : input.holdFire || !state.firedThisPress;
    std::optional<WeaponShot> result;
    if (!input.blocked && !equipping && ready &&
        (!state.reloadEndTick || (state.reloadPerRound && (!finiteAmmo || state.magazine > 0)))
        && (continueBurst || (firing && newPress))) {
        state.firedThisPress = true;
        state.burstRemaining = continueBurst ? state.burstRemaining - 1
            : burst ? model.burstShots - 1 : 0;
        state.lastFireTick = state.tick;
        if (burst && state.burstRemaining == 0) {
            state.lastFireTick +=
                std::llround(tick_rate * (1 / model.burstRate + model.burstRecovery)) - cadence;
        }
        std::int64_t shotGap = cadence;
        if (exactFire) {
            // Less than one tick late means the trigger was held: keep the fraction. Otherwise restart.
            const double late = static_cast<double>(state.tick) - fireDue;
            state.lastFireAt = late > -1e-6 && late < 1 - 1e-6
                ? fireDue : static_cast<double>(state.tick);
            // The recoil step lasts until the next held shot, so it neither stops short nor starts
            // recovering between two bullets.
            shotGap = std::max<std::int64_t>(1, static_cast<std::int64_t>(
                std::ceil(state.lastFireAt + exactGap - 1e-6)) - state.tick);
        }
        if (state.reloadEndTick != 0 && state.reloadPerRound && (!finiteAmmo || state.magazine > 0)) {
            // Per-round reload (Leversniper / PumpShotgun) is interruptible by firing.
            clear_reload();
            state.zoomUnlockTick = 0;
        }
        if (state.reloadEndTick == 0 && (!finiteAmmo || state.magazine > 0)) {
            result = make_shot(state, model, input, player.view, eye, shotGap * tick_seconds, random);
            // DXHU7cEs.js:114 and OkAdunfX.js:948 @91eb5be group the last 25 shot events.
            auto& shots = state.viewmodel_burst;
            const auto gap = state.tick - shots.last_tick;
            if (shots.last_tick >= 0 && gap * tick_seconds <= .25) {
                shots.interval_ticks = gap;
                shots.index = std::min(shots.index + 1, 24u);
                shots.last_tick = state.tick;
            } else {
                shots = {state.tick, state.tick, 0, 0};
            }
            shots.zoomed = ads; // muzzle-port-v1
            if (weapon.id == "bucky") shots.heavy = input.alternate;
            shots.spread_degrees = static_cast<float>(result->spreadDegrees);
            shots.firing_degrees = static_cast<float>(result->firingDegrees);
            shots.recovery_seconds = static_cast<float>(sample_weapon_curve(
                model.hip.recovery, (ads && model.zoom ? state.zoom : state.hip).progress.target));
            if (finiteAmmo) {
                state.magazine -= (model.knifeBurst || model.classicBurst) && input.alternate
                    ? static_cast<int>(result->pelletCount) : 1;
                if (state.magazine == 0 && weapon.reserveAmmo > 0 && !model.knifeBurst) {
                    reload();
                }
            }
        }
    }
    const bool zoomed = state.zoomLevel > 0 && model.zoom.has_value();
    const auto& spray = zoomed ? state.zoom : state.hip;
    const auto& fire = zoomed ? *model.zoom : model.hip;
    state.shotRecoil = input.perfectAccuracy ? ViewAngles{} : spray_recoil(spray);
    state.cameraRecoil = input.perfectAccuracy ? ViewAngles{} : camera_recoil(spray, fire, ads);
    if (result && ads && weapon.unscopeAfterShot) {
        state.zoomLevel = 0;
        state.zoomUnlockTick = state.tick + duration_ticks(weapon.zoomLockSeconds);
    }
    return result;
}

// port: app/site/next/js/CnrSARj_.js (beautified 2680-2692) @f74986c
void refill_weapon_on_kill(WeaponState& state, const WeaponDefinition& weapon, const WeaponShot& shot)
{
    if (weapon.model && weapon.model->knifeBurst && shot.pelletCount == 1 && !shot.knifeBurst) {
        state.magazine = weapon.magazineSize;
    }
}

}
