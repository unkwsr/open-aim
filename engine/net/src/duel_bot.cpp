#include "av/net/duel_bot.hpp"
#include "av/net/duels.hpp"
#include "av/core/json.hpp"
#include "av/net/map_assets.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace av::net {
namespace {

constexpr auto pi = std::numbers::pi;

Tick ticks(double seconds)
{
    return static_cast<Tick>(std::ceil(seconds * tickRate));
}

double read_knob(const nlohmann::json& json, std::string_view key, double max)
{
    const auto value = json.at(key).get<double>();
    if (!std::isfinite(value) || value < 0 || value > max) {
        throw std::runtime_error("Invalid bot rank setting: " + std::string(key));
    }
    return value;
}

BotProfile::Range read_range(const nlohmann::json& json)
{
    return {read_knob(json, "mean", 60), read_knob(json, "spread", 60)};
}

sim::ViewAngles look(sim::Vec3 delta)
{
    return {std::atan2(-delta.x, -delta.z), std::atan2(delta.y, std::hypot(delta.x, delta.z))};
}

} // namespace

bool duel_bot_rank(std::string_view rank)
{
    constexpr std::array<std::string_view, 9> ranks{
        "iron", "bronze", "silver", "gold", "platinum", "diamond", "ascendant", "immortal",
        "radiant"};
    return std::ranges::find(ranks, rank) != ranks.end();
}

BotProfile BotProfile::load(const std::filesystem::path& path, std::string_view rank)
{
    if (!duel_bot_rank(rank)) throw std::runtime_error("Unknown duel bot rank");
    const auto doc = read_json(path);
    const auto& r = doc.at("ranks").at(rank);
    const auto& flick = r.at("flick");
    const auto tuning = read_json(path.parent_path().parent_path() / "rulesets/duels.json")
        .at("bot");
    const auto spray = read_knob(r, "sprayControlShots", 100);
    if (spray < 1 || std::floor(spray) != spray) throw std::runtime_error("Invalid spray length");
    return {read_range(r.at("reactionSeconds")), read_range(flick.at("overshootDegrees")),
            read_range(r.at("counterStrafeSeconds")), read_knob(flick, "baseSeconds", 10),
            read_knob(flick, "secondsPerRadian", 10), read_knob(flick, "overshootChance", 1),
            read_knob(r, "trackingErrorDegrees", 90), read_knob(r, "firstShotAccuracy", 1),
            read_knob(r, "crouchChance", 1), read_knob(r, "jigglePeekChance", 1),
            read_knob(r, "preAimErrorDegrees", 90), static_cast<int>(spray),
            read_knob(tuning, "headBelowEyeMeters", 1),
            read_knob(tuning, "waypointToleranceMeters", 5),
            read_knob(tuning, "defenderHoldSeconds", 10), read_knob(tuning, "jiggleSeconds", 10),
            read_knob(tuning, "jiggleOutSeconds", 10), read_knob(tuning, "jiggleOutFraction", 1),
            read_knob(tuning, "jiggleBackFraction", 1),
            read_knob(tuning, "shotIntervalSeconds", 10),
            read_knob(tuning, "burstRecoverySeconds", 10)};
}

DuelBot::DuelBot(BotProfile profile, std::uint32_t seed)
    : profile_(profile), random_(seed) {}

double DuelBot::uniform()
{
    return std::generate_canonical<double, 53>(random_);
}

double DuelBot::sample(BotProfile::Range range)
{
    return std::max(0.0, range.mean + (uniform() * 2 - 1) * range.spread);
}

void DuelBot::move_toward(sim::PlayerInput& input, sim::Vec3 delta, double yaw) const
{
    const double distance = std::hypot(delta.x, delta.z);
    if (distance <= profile_.waypointTolerance || distance == 0) return;
    const auto direction = delta / distance;
    const auto axis = [](double amount) {
        return static_cast<std::int8_t>(std::lround(std::clamp(amount, -1.0, 1.0) * 127));
    };
    input.moveAxes = {axis(-std::sin(yaw) * direction.x - std::cos(yaw) * direction.z),
                      axis(std::cos(yaw) * direction.x - std::sin(yaw) * direction.z)};
}

sim::PlayerInput DuelBot::input(const Client& client, Tick now,
                                  const sim::ProjectileWorld* world)
{
    constexpr double radians = pi / 180;
    constexpr double units = 65536 / (2 * pi);
    sim::PlayerInput input;
    const auto& snapshot = client.latest();
    if (!snapshot.duel || snapshot.duel->round == 0 || client.predicted().id == 0) return input;
    const auto& duel = *snapshot.duel;
    const auto& self = client.predicted().movement;
    if (round_ != duel.round) {
        round_ = duel.round;
        spawn_ = self.position;
        aim_ = self.view;
        aim_.yaw += (uniform() * 2 - 1) * profile_.preAim * radians;
        tracking_ = fighting_ = false;
        spray_ = 0;
        nextBurst_ = 0;
        crouch_ = uniform() < profile_.crouch;
        jiggle_ = uniform() < profile_.jiggle;
    }
    if (duel.phase == DuelPhase::fight) {
        if (!fighting_) {
            fighting_ = true;
            fightStart_ = now;
        }
        static const auto rules = network_movement_rules();
        const auto view = client.remote_view();
        sim::PlayerState opponent;
        bool canSee = false;
        if (view) {
            opponent.position = {view->player.x, view->player.y, view->player.z};
            opponent.crouchAmount = view->crouch;
            canSee = duel_can_see(world, rules, self, opponent);
        }
        if (canSee) {
            auto target = rules.interpolate(opponent, opponent, 1).eye;
            target.y -= profile_.headBelowEye;
            const auto wanted = look(target - rules.interpolate(self, self, 1).eye);
            if (!tracking_) {
                tracking_ = true;
                seen_ = now;
                reaction_ = ticks(sample(profile_.reaction));
                brake_ = ticks(sample(profile_.brake));
                flickFrom_ = aim_;
                const auto angle = std::hypot(std::remainder(wanted.yaw - aim_.yaw, 2 * pi),
                                              wanted.pitch - aim_.pitch);
                const auto flick = ticks(profile_.flickBase + angle * profile_.flickAngle);
                ready_ = seen_ + std::max(reaction_ + flick, brake_);
                overshoot_ = uniform() < profile_.overshootChance
                    ? sample(profile_.overshoot) * radians : 0;
                miss_ = uniform() < profile_.firstAccuracy ? 0 : profile_.tracking * radians;
                miss_ *= uniform() < 0.5 ? -1 : 1;
            }
            if (now >= seen_ + reaction_) {
                const double fraction = now >= ready_ ? 1
                    : double(now - seen_ - reaction_) / double(ready_ - seen_ - reaction_);
                const auto angle = std::remainder(wanted.yaw - flickFrom_.yaw, 2 * pi);
                aim_.yaw = flickFrom_.yaw + angle * fraction + std::sin(fraction * pi) * overshoot_;
                aim_.pitch = std::lerp(flickFrom_.pitch, wanted.pitch, fraction);
                if (now >= ready_ && now >= nextBurst_) {
                    const double error = profile_.tracking * radians * (uniform() * 2 - 1);
                    aim_.yaw += error + (spray_ == 0 ? miss_ : 0);
                    aim_.pitch += profile_.tracking * radians * (uniform() * 2 - 1);
                    if (crouch_) input.buttons = static_cast<std::uint32_t>(sim::MoveButton::crouch);
                    input.shotCount = 1;
                    // Rifle cadence is enforced by the server. Leave room for its 128 Hz rounding.
                    nextBurst_ = now + ticks(profile_.shotInterval);
                    if (++spray_ >= profile_.spray) {
                        spray_ = 0;
                        nextBurst_ = now + ticks(profile_.burstRecovery);
                    }
                } else if (now >= ready_ && nextBurst_ > now + ticks(profile_.shotInterval)) {
                    move_toward(input, spawn_ - self.position, aim_.yaw);
                }
            }
        } else {
            tracking_ = false;
            spray_ = 0;
            // Attackers swing first. Defenders hold the spawn angle, then clear the corner.
            const auto elapsed = now - fightStart_;
            const auto hold = duel.attacker ? 0 : ticks(profile_.defenderHold);
            if (elapsed >= hold) {
                sim::Vec3 goal(duel.peek[0] / 1000.0, self.position.y, duel.peek[1] / 1000.0);
                if (jiggle_ && elapsed < hold + ticks(profile_.jiggleTime)) {
                    const auto offset = elapsed < hold + ticks(profile_.jiggleOut)
                        ? profile_.jiggleOutFraction : profile_.jiggleBackFraction;
                    goal = spawn_ + (goal - spawn_) * offset;
                }
                move_toward(input, goal - self.position, aim_.yaw);
            }
        }
    } else if ((duel.phase == DuelPhase::death
                || (duel.phase == DuelPhase::result && duel.result.reason == DuelEnd::elimination))
               && client.predicted().weapon.health > 0) {
        input.moveAxes = {127, 0};
    }
    input.yaw = static_cast<std::uint16_t>(std::lround(aim_.yaw * units));
    input.pitch = static_cast<std::int16_t>(std::lround(std::clamp(aim_.pitch, -pi / 2, pi / 2)
                                                        * units));
    return input;
}

} // namespace av::net
