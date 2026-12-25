// hush-kit-v2: Hush's kit, rebuilt from the game's own ability scripts and tuning (Paprika's force
// modules, projectiles and areas). What the files do not hold is
// listed in data/rulesets/upstream.json under "abilities.hush._estimates".
#include "av/sim/abilities.hpp"
#include "av/sim/hitscan.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string_view>
#include <utility>

namespace av::sim {
namespace {

using Die = AbilityState::HushDiePhase;
using Flow = AbilityState::HushFlowPhase;

constexpr double body_center = 0.98;
constexpr double floor_normal = 0.7; // steeper than about 45 degrees is a wall

std::int64_t ticks(double seconds)
{
    return static_cast<std::int64_t>(std::llround(seconds / tick_seconds));
}

Vec3 aim_of(ViewAngles view)
{
    const double c = std::cos(view.pitch);
    return {-std::sin(view.yaw) * c, std::sin(view.pitch), -std::cos(view.yaw) * c};
}

Vec3 against(Vec3 normal, Vec3 direction)
{
    return glm::dot(normal, direction) > 0 ? -normal : normal;
}

constexpr double degrees = std::numbers::pi / 180;

Vec3 turn_to(Vec3 from, Vec3 to, double limit)
{
    const double dot = std::clamp(glm::dot(from, to), -1.0, 1.0);
    const double angle = std::acos(dot);
    if (angle <= limit || angle < 1e-6) return to;
    Vec3 side = to - from * dot;
    if (glm::length(side) < 1e-6) side = glm::cross(from, Vec3{0, 1, 0});
    if (glm::length(side) < 1e-6) side = {1, 0, 0};
    return glm::normalize(from * std::cos(limit) + glm::normalize(side) * std::sin(limit));
}

double angle_between(Vec3 a, Vec3 b)
{
    return std::acos(std::clamp(glm::dot(a, b), -1.0, 1.0));
}

double map_range(double value, double in0, double in1, double out0, double out1)
{
    return out0 + (out1 - out0) * std::clamp((value - in0) / (in1 - in0), 0.0, 1.0);
}

Vec3 body(const PlayerState& player)
{
    return player.position + Vec3{0, body_center, 0};
}

double concuss_age(const AbilityState& s, const HushRules& r, std::int64_t tick)
{
    return 1 - static_cast<double>(s.huConcussUntil - tick) * tick_seconds / r.concussSeconds;
}

// The dice hover beside her: Flashbulb left, Displacement right.
Vec3 held_position(std::size_t die, Vec3 eye, ViewAngles view, const ProjectileWorld& world)
{
    const Vec3 forward = aim_of({view.yaw, 0});
    const Vec3 right{std::cos(view.yaw), 0, -std::sin(view.yaw)};
    const Vec3 offset = forward * 0.75 + right * (die == 0 ? -0.55 : 0.55) + Vec3{0, -0.12, 0};
    const double length = glm::length(offset);
    const Vec3 direction = offset / length;
    const auto wall = world.raycast_solid(eye, direction, length + 0.12);
    return eye + direction * (wall ? std::max(0.0, wall->distance - 0.12) : length);
}

void throw_die(AbilityState::HushDie& die, const HushRules& r, std::int64_t tick, Vec3 eye, ViewAngles view,
               const ProjectileWorld& world)
{
    const Vec3 aim = aim_of(view);
    const auto wall = world.raycast_solid(eye, aim, 0.5);
    die = {};
    die.phase = Die::thrown;
    die.since = tick;
    die.position = eye + aim * (wall ? std::max(0.0, wall->distance - r.diceSetback[0]) : 0.4);
    die.velocity = aim_of({view.yaw, view.pitch + r.diceThrowArcDeg * degrees}) * r.diceThrowSpeed;
}

// The second press sends it in a straight line at a point on her aim line. That point lies diceAimScale
// times as far from her eye as the die does, whatever stands in between.
Vec3 redirect_point(const AbilityState::HushDie& die, const HushRules& r, std::size_t which, Vec3 eye, Vec3 aim)
{
    const auto& range = die.phase == Die::held ? r.diceHeldAimRange[which] : r.diceAimRange;
    return eye + aim * std::clamp(glm::length(die.position - eye) * r.diceAimScale, range[0], range[1]);
}

void send_die(AbilityState::HushDie& die, const HushRules& r, std::size_t which, std::int64_t tick, Vec3 eye,
              Vec3 aim)
{
    const Vec3 to = redirect_point(die, r, which, eye, aim) - die.position;
    const double length = glm::length(to);
    die.sentSeconds = (die.phase == Die::held ? r.diceHeldSentSeconds : r.diceSentSeconds)[which];
    die.phase = Die::directed;
    die.since = tick;
    die.velocity = (length > 1e-3 ? to / length : aim) * r.diceSentSpeed;
}

void guide_die(AbilityState::HushDie& die, const HushRules& r, std::size_t which, Vec3 eye, Vec3 aim,
               const ProjectileWorld& world)
{
    die.guide = redirect_point(die, r, which, eye, aim);
    die.guideWall = -1;
    const Vec3 to = die.guide - die.position;
    const double length = glm::length(to);
    if (length < 1e-3) return;
    if (const auto wall = world.raycast_solid(die.position, to / length, length)) die.guideWall = wall->distance;
}

bool touches(std::span<const CypherBotTarget> bots, Vec3 at, double radius)
{
    return std::any_of(bots.begin(), bots.end(), [&](const auto& bot) {
        const double low = bot.feet.y + bot.radius, high = std::max(low, bot.feet.y + bot.height - bot.radius);
        return glm::length(at - Vec3{bot.feet.x, std::clamp(at.y, low, high), bot.feet.z}) <= bot.radius + radius;
    });
}

// Moves a flying die. True when it goes off now: a sent die when its time is up or on its first contact,
// a thrown one when its fuse is up or it comes to rest.
bool fly_die(AbilityState::HushDie& die, const HushRules& r, std::size_t which, std::int64_t tick,
             const ProjectileWorld& world, std::span<const CypherBotTarget> bots)
{
    const bool sent = die.phase == Die::directed;
    if (!sent) die.velocity.y -= r.diceGravity * tick_seconds;
    const Vec3 delta = die.velocity * tick_seconds;
    const double length = glm::length(delta);
    if (length > 1e-9) {
        const Vec3 direction = delta / length;
        if (const auto hit = world.raycast_solid(die.position, direction, length + r.diceRadius)) {
            const Vec3 normal = against(hit->normal, direction);
            die.position += direction * std::max(0.0, hit->distance - r.diceRadius);
            if (sent) {
                die.position -= direction * r.diceSetback[which];
                return true;
            }
            const Vec3 into = normal * glm::dot(die.velocity, normal);
            die.velocity = (die.velocity - into) * (1 - r.diceFriction) - into * r.diceBounciness;
            if (glm::length(die.velocity) < r.diceStopSpeed) return true;
        } else {
            die.position += delta;
        }
    }
    return sent ? tick - die.since >= ticks(die.sentSeconds) || touches(bots, die.position, r.diceRadius)
                : tick - die.since >= ticks(r.diceFuseSeconds);
}

// The press: the anchor is set at once, on the first wall along her view or flowTraceDistance ahead. She
// loses her gravity while it charges, and falling she stops dead.
void start_flow(AbilityState& s, const HushRules& r, std::int64_t tick, PlayerState& player, Vec3 eye,
                ViewAngles view, const ProjectileWorld& world)
{
    const Vec3 aim = aim_of(view);
    const auto wall = world.raycast_solid(eye, aim, r.flowTraceDistance);
    s.huFlow = Flow::windup;
    s.huFlowSince = tick;
    s.huFlowAnchor = eye + aim * (wall ? wall->distance : r.flowTraceDistance);
    s.huFlowJumpChecked = false;
    s.huFlowHandsUntil = tick + ticks(r.flowHandsSeconds);
    s.huHandsFreeTick = std::max(s.huHandsFreeTick, s.huFlowHandsUntil);
    if (!player.grounded) player.velocity = {};
}

// One tick of the push: her speed along the dash goes to its target, whatever she did before stays
// sideways, and falling is kept up only as far as the game does it.
void push_flow(AbilityState& s, const HushRules& r, double age, PlayerState& player)
{
    const bool blocked = player.hitWall && age > 0;
    const double base = r.flowSpeed * sample_curve(r.flowSpeedCurve, age) * (blocked ? r.flowBlockedSpeedScale : 1);
    Vec3 target = s.huFlowWay * base;
    target.y = std::min(target.y + r.flowLiftSpeed * sample_curve(r.flowLiftCurve, age), r.flowMaxClimbSpeed);
    double speed = glm::length(target);
    if (speed < 1e-6) return;
    Vec3 way = target / speed;
    const double flat = std::hypot(way.x, way.z);
    const Vec3 side = flat > 1e-6 ? Vec3{-way.z / flat, 0, way.x / flat} : Vec3{1, 0, 0};
    speed *= map_range(std::abs(glm::dot(side, player.velocity)), r.flowSpeed / 4, r.flowSpeed, 1, 1 - r.flowSideDamping);
    if (blocked) { // along the wall, with what is left of the push in that direction
        way -= player.wallNormal * glm::dot(way, player.wallNormal);
        const double left = glm::length(way);
        if (left < 1e-6) return;
        speed *= left;
        way /= left;
    }
    const Vec3 up = glm::cross(side, way);
    const double ahead = glm::dot(way, player.velocity), across = glm::dot(side, player.velocity);
    const double above = glm::dot(up, player.velocity), most = r.flowAccel * tick_seconds;
    const double floor = player.grounded ? map_range(way.y, -1, 0, 0, 1) : 1;
    player.velocity = way * (ahead + std::clamp(speed - ahead, -most, most) * floor) + side * across
        + up * (above + std::clamp(std::min(above, r.flowMaxUpSpeed) - above, -most, most));
}

void step_flow(AbilityState& s, const HushRules& r, std::int64_t tick, bool pressed, bool blocked,
               bool jumpHeld, PlayerState& player, Vec3 eye, ViewAngles view, const ProjectileWorld& world,
               AbilityStep& step)
{
    if (pressed) {
        if (s.huFlow != Flow::none || blocked || s.huFlowCharges <= 0) {
            step.events.push_back({AbilityEventType::rejected, AbilitySlot::c, 0,
                                   s.huFlowCharges <= 0 ? "charges" : "blocked"});
        } else {
            --s.huFlowCharges;
            if (s.huEquip == 1 || s.huEquip == 2) s.huEquip = 0;
            start_flow(s, r, tick, player, eye, view, world);
            step.events.push_back({AbilityEventType::accepted, AbilitySlot::c, s.huFlowCharges, "flow"});
        }
    }
    if (s.huFlow == Flow::windup) {
        const std::int64_t age = tick - s.huFlowSince;
        if (age >= ticks(r.flowWindupSeconds)) {
            const Vec3 to = s.huFlowAnchor - body(player);
            const double length = glm::length(to);
            s.huFlow = Flow::dash;
            s.huFlowSince = tick;
            s.huFlowFrom = body(player);
            s.huFlowWay = length > 1e-6 ? to / length : aim_of(view);
            step.events.push_back({AbilityEventType::start, AbilitySlot::c, 0, "flowDash"});
        } else {
            // A jump during the charge carries her up without gravity until the key comes up or the
            // next check lets go of it: then she hangs there.
            const bool check = age > 0 && age % ticks(r.flowJumpCheckSeconds) == 0;
            if (!player.grounded && player.velocity.y > 0 && (!jumpHeld || (check && !s.huFlowJumpChecked))) {
                player.velocity = {};
                s.huFlowJumpChecked = jumpHeld;
            }
            step.gravityScale = 0;
        }
    }
    if (s.huFlow != Flow::dash) return;
    if (tick - s.huFlowSince >= ticks(r.flowDriveSeconds)) {
        // The push ends, her speed does not: she flies on under the normal rules of movement.
        s.huFlow = Flow::none;
        s.huFlowSince = tick;
        step.events.push_back({AbilityEventType::end, AbilitySlot::c, 0, "flow"});
        return;
    }
    const double age = static_cast<double>(tick - s.huFlowSince) * tick_seconds;
    push_flow(s, r, age, player);
    if (player.grounded && player.velocity.y > 0) {
        player.grounded = false;
        player.jumpStartY = player.jumpHighY = player.position.y;
    }
    step.forceSlide = player.grounded;
    step.aboveMaxDecay = 0;
    step.gravityScale = sample_curve(r.flowGravityCurve, age);
    step.blockJump = true;
}

void step_dice(AbilityState& s, const HushRules& r, std::int64_t tick, const AbilityInput& input,
               bool cast, bool prepare, Vec3 eye, ViewAngles view, const ProjectileWorld& world,
               std::span<const CypherBotTarget> bots, std::vector<HushBlast>& blasts,
               std::vector<AbilityEvent>& events)
{
    const Vec3 aim = aim_of(view);
    const std::array<bool, 2> pressed{input.qPressed, input.ePressed};
    for (std::size_t i = 0; i < s.huDice.size(); ++i) {
        auto& die = s.huDice[i];
        const auto slot = i == 0 ? AbilitySlot::q : AbilitySlot::e;
        const int hand = static_cast<int>(i) + 1;
        if (pressed[i] && !s.huOrb && tick >= s.huFlowHandsUntil) {
            if (die.phase == Die::thrown || die.phase == Die::held) {
                send_die(die, r, i, tick, eye, aim);
                s.huHandsFreeTick = std::max(s.huHandsFreeTick, tick + ticks(r.diceRedirectUnequipSeconds));
                events.push_back({AbilityEventType::start, slot, 0, "diceRedirect"});
            } else if (die.phase == Die::none && s.huEquip == hand) {
                s.huEquip = 0;
            } else if (die.phase == Die::none && s.huDiceCharges[i] > 0 && tick >= s.huHandsFreeTick) {
                s.huEquip = hand;
                s.huQueued = 0;
                s.huEquipAt = tick;
                events.push_back({AbilityEventType::accepted, slot, s.huDiceCharges[i], "diceEquip"});
            } else {
                events.push_back({AbilityEventType::rejected, slot, 0, "charges"});
            }
        } else if (s.huEquip == hand && (cast || prepare) && tick - s.huEquipAt >= ticks(r.diceEquipSeconds)) {
            --s.huDiceCharges[i];
            if (cast) {
                throw_die(die, r, tick, eye, view, world);
            } else {
                die = {};
                die.phase = Die::held;
                die.since = tick;
            }
            s.huEquip = 0;
            s.huWaitRelease = true;
            s.huHandsFreeTick = tick + ticks(r.diceThrowUnequipSeconds);
            events.push_back({AbilityEventType::start, slot, s.huDiceCharges[i], cast ? "diceThrow" : "diceHold"});
        }

        switch (die.phase) {
        case Die::none:
            break;
        case Die::held:
            die.position = held_position(i, eye, view, world);
            if (tick - die.since >= ticks(r.diceHoverSeconds)) {
                die = {};
                events.push_back({AbilityEventType::end, slot, 0, "diceExpired"});
            }
            break;
        case Die::thrown:
        case Die::directed:
            if (fly_die(die, r, i, tick, world, bots)) {
                die.phase = Die::windup;
                die.since = tick;
                die.velocity = {};
                events.push_back({AbilityEventType::charge, slot, 0, i == 0 ? "flashWindup" : "pullWindup"});
            } else if (die.phase == Die::thrown) {
                guide_die(die, r, i, eye, aim, world);
            }
            break;
        case Die::windup:
            if (tick - die.since >= ticks(i == 0 ? r.flashWindupSeconds : r.pullWindupSeconds)) {
                blasts.push_back({i == 0 ? HushBlastKind::flash : HushBlastKind::pull, die.position});
                s.huBursts[i] = {die.position, tick};
                die = {};
                events.push_back({AbilityEventType::shot, slot, 0, i == 0 ? "flashPop" : "pullPop"});
            }
            break;
        }
    }
}

// The orb keeps its speed and turns toward where she looks. A wall ahead bends it along the wall and slows
// it down; a floor or an enemy sets it off. True when it goes off now.
bool fly_orb(AbilityState::HushOrb& orb, const HushRules& r, std::int64_t tick, Vec3 aim,
             const ProjectileWorld& world, std::span<const CypherBotTarget> bots)
{
    const double age = static_cast<double>(tick - orb.born) * tick_seconds;
    orb.velocity.y -= r.ultGravity * tick_seconds;
    double speed = glm::length(orb.velocity);
    Vec3 way = speed > 1e-6 ? orb.velocity / speed : aim;
    if (age >= r.ultCommitSeconds) {
        const double off = angle_between(way, aim) / degrees;
        way = turn_to(way, aim, std::min(off * r.ultTurnRate, r.ultTurnDegPerSec) * degrees * tick_seconds);
    }
    const auto near = world.raycast_solid(orb.position, way, r.ultWallDistance + r.ultWallProbeRadius);
    const Vec3 normal = near ? against(near->normal, way) : Vec3{};
    if (!near) {
        const double most = r.ultSpeedRecovery * tick_seconds;
        speed += std::clamp(r.ultSpeed - speed, -most, most);
    } else if (normal.y < floor_normal) {
        const double left = std::max(0.0, near->distance - r.ultWallProbeRadius);
        const Vec3 along = turn_to(aim, normal, angle_between(aim, normal) * r.ultWallNormalShare);
        way = turn_to(way, along, angle_between(way, along) * map_range(left, 0, r.ultWallDistance, 1, 0));
        speed = r.ultSpeed * map_range(left, 0, r.ultWallDistance, r.ultWallSpeedScale, 1)
            * sample_curve(r.ultSpeedByAngle, angle_between(way, aim) / degrees);
    }
    orb.velocity = way * speed;
    const double length = speed * tick_seconds;
    if (const auto hit = world.raycast_solid(orb.position, way, length + r.ultOrbRadius)) {
        orb.position += way * std::max(0.0, hit->distance - r.ultOrbRadius);
        const Vec3 face = against(hit->normal, way);
        if (face.y >= floor_normal) return true;
        orb.velocity -= face * (2 * glm::dot(orb.velocity, face));
    } else {
        orb.position += way * length;
    }
    return age >= r.ultTravelSeconds || touches(bots, orb.position, r.ultHitRadius);
}

void step_suspension(AbilityState& s, const HushRules& r, std::int64_t tick, bool pressed, bool cast,
                     Vec3 eye, ViewAngles view, const ProjectileWorld& world,
                     std::span<const CypherBotTarget> bots, std::vector<HushBlast>& blasts,
                     std::vector<AbilityEvent>& events)
{
    const Vec3 aim = aim_of(view);
    if (s.huOrb) {
        auto& orb = *s.huOrb;
        const bool committed = tick - orb.born >= ticks(r.ultCommitSeconds);
        if (((pressed || cast) && committed) || fly_orb(orb, r, tick, aim, world, bots)) {
            blasts.push_back({HushBlastKind::lift, orb.position});
            s.huBursts[2] = {orb.position, tick};
            s.huOrb.reset();
            s.huWaitRelease = true;
            s.huHandsFreeTick = tick + ticks(r.ultUnequipSeconds);
            events.push_back({AbilityEventType::shot, AbilitySlot::x, 0, "suspensionPop"});
        }
        return;
    }
    if (s.huUltUntil >= 0 && tick >= s.huUltUntil) {
        s.huUltUntil = -1;
        if (s.huEquip == 3) {
            s.huEquip = 0;
            s.huHandsFreeTick = tick + ticks(r.ultTimeoutUnequipSeconds);
        }
        events.push_back({AbilityEventType::end, AbilitySlot::x, 0, "suspensionTimeout"});
    }
    if (pressed && tick >= s.huFlowHandsUntil) {
        if (s.huEquip == 3) {
            // Already out.
        } else if (s.huUltUntil >= 0 || s.huUltCharges > 0) {
            s.huEquipAt = tick;
            if (s.huUltUntil < 0) {
                --s.huUltCharges;
                s.huUltUntil = tick + ticks(r.ultSeconds);
            } else { // taken out again: quicker, counted as if it had begun earlier
                s.huEquipAt -= ticks(r.ultEquipSeconds) - ticks(r.ultReequipSeconds);
            }
            s.huEquip = 3;
            s.huQueued = 0;
            events.push_back({AbilityEventType::accepted, AbilitySlot::x, s.huUltCharges, "suspensionEquip"});
        } else {
            events.push_back({AbilityEventType::rejected, AbilitySlot::x, 0, "charges"});
        }
    } else if (s.huEquip == 3 && cast && tick >= s.huFlowHandsUntil
               && tick - s.huEquipAt >= ticks(r.ultEquipSeconds)) {
        const auto wall = world.raycast_solid(eye, aim, 0.6);
        s.huOrb = AbilityState::HushOrb{eye + aim * (wall ? std::max(0.0, wall->distance - 0.15) : 0.5), aim * r.ultSpeed, tick};
        s.huEquip = 0;
        s.huUltUntil = -1;
        events.push_back({AbilityEventType::start, AbilitySlot::x, 0, "suspensionFire"});
    }
}

// The newest thing her hands did this tick, from what the kit reported.
void note_act(AbilityState& s, std::int64_t tick, std::span<const AbilityEvent> events)
{
    using Act = AbilityState::HushAct;
    static constexpr std::pair<std::string_view, Act> acts[]{
        {"flow", Act::flow}, {"flowDash", Act::dash}, {"diceThrow", Act::toss}, {"diceHold", Act::hold},
        {"diceRedirect", Act::redirect}, {"suspensionFire", Act::fire}, {"suspensionPop", Act::pop}};
    for (const auto& event : events) {
        if (event.type == AbilityEventType::rejected || event.type == AbilityEventType::end) continue;
        for (const auto& [reason, act] : acts) {
            if (event.reason != reason) continue;
            s.huAct = act;
            s.huActAt = tick;
            s.huActDie = event.slot == AbilitySlot::e ? 1 : 0;
            if (act == Act::dash) s.huFlowDashAt = tick;
        }
    }
}

// Her own Displacement drags her like everyone else: a steady speed to the middle, her own walking only
// counts sideways and away from it.
void step_own_pull(AbilityState& s, const HushRules& r, std::int64_t tick, const MovementInput& move,
                   double runSpeed, PlayerState& player, const ProjectileWorld& world, AbilityStep& step)
{
    if (tick >= s.huPullUntil || s.huPullDone || s.huFlow == Flow::dash) return;
    Vec3 to = s.huPullTo - body(player);
    to.y = player.grounded ? 0 : std::min(to.y, 0.0);
    const double left = glm::length(to);
    if (left <= r.pullCenterDistance || player.hitWall) {
        s.huPullDone = true;
        player.velocity = {};
        if (hush_slammed(r, body(player), s.huPullTo, 0.42, world)) hush_concuss(s, r, tick, step.events);
        else s.huPullTagUntil = tick + ticks(r.pullTagSeconds);
        return;
    }
    const Vec3 way = to / left;
    const Vec3 ahead = aim_of({move.view.yaw, 0});
    Vec3 wish = ahead * move.forward + Vec3{-ahead.z, 0, ahead.x} * move.strafe;
    if (const double size = glm::length(wish); size > 1e-6) wish *= runSpeed / size;
    const double toward = glm::dot(wish, way);
    player.velocity = way * r.pullSpeed + (wish - way * toward) * r.pullSideMove;
    if (toward < 0) player.velocity += way * (toward * sample_curve(r.pullBackMove, runSpeed));
    if (player.grounded) player.velocity.y = 0;
    step.forceSlide = true;
    step.gravityScale = 0;
    step.blockJump = true;
}

} // namespace

bool hush_hands_busy(const AbilityState& s, std::int64_t tick)
{
    return s.huEquip != 0 || s.huOrb || s.huFlow == Flow::dash || s.huWaitRelease || tick < s.huHandsFreeTick;
}

bool hush_slammed(const HushRules& r, Vec3 center, Vec3 to, double bodyRadius, const ProjectileWorld& world)
{
    Vec3 way{to.x - center.x, 0, to.z - center.z};
    const double length = glm::length(way);
    if (length < 1e-6) return false;
    // From the upper body, so a step or a kerb does not count.
    return world.raycast_solid(center + Vec3{0, 0.25 * body_center, 0}, way / length,
                               bodyRadius + r.pullSlamDistance).has_value();
}

void hush_concuss(AbilityState& s, const HushRules& r, std::int64_t tick, std::vector<AbilityEvent>& events)
{
    s.huConcussUntil = tick + ticks(r.concussSeconds);
    events.push_back({AbilityEventType::start, AbilitySlot::e, 0, "concussed"});
}

void hush_refill(AbilityState& s)
{
    s.huFlowCharges = 1;
    s.huDiceCharges = {1, 1};
    s.huUltCharges = 1;
}

void step_hush(AbilityState& s, const AbilityRules& rules, std::int64_t tick, const AbilityInput& input,
               const MovementInput& move, double runSpeed, bool limited, PlayerState& player, Vec3 eye,
               const ProjectileWorld& world, std::span<const CypherBotTarget> bots,
               std::vector<HushBlast>& blasts, AbilityStep& step)
{
    if (!s.enabled || s.agent != AgentId::hush) return;
    const ViewAngles view = move.view;
    const auto& r = rules.hush;
    if (!limited) hush_refill(s); // trainer rounds: every ability is ready again once it is done
    const bool fire = input.fireHeld || input.alternateHeld;
    if (!fire) s.huWaitRelease = false;
    const bool can_cast = !s.huWaitRelease;
    bool cast = can_cast && input.fireHeld;
    bool prepare = can_cast && !cast && input.alternateHeld;
    if (input.weaponKeyPressed) s.huEquip = 0;
    // A click during the equip counts once she is ready. The client sends alternate for one tick only,
    // so without this an early right click would be lost.
    if (s.huEquip == 0) {
        s.huQueued = 0;
    } else if (tick - s.huEquipAt < ticks(s.huEquip == 3 ? r.ultEquipSeconds : r.diceEquipSeconds)) {
        if (cast && !s.huFireLast) s.huQueued = 1;
        else if (prepare && s.huEquip != 3) s.huQueued = 2;
    } else if (s.huQueued != 0) {
        cast = s.huQueued == 1;
        prepare = !cast;
        s.huQueued = 0;
    }

    step_suspension(s, r, tick, input.xPressed, s.huOrb ? cast && !s.huFireLast : cast, eye, view, world, bots,
                    blasts, step.events);
    s.huFireLast = input.fireHeld;
    step_dice(s, r, tick, input, cast, prepare, eye, view, world, bots, blasts, step.events);
    const bool pulled = tick < s.huPullUntil && !s.huPullDone;
    step_flow(s, r, tick, input.cPressed, s.huOrb.has_value() || pulled, move.jump, player, eye, view, world, step);
    step_own_pull(s, r, tick, move, runSpeed, player, world, step);
    note_act(s, tick, step.events);

    if (tick < s.huConcussUntil) step.runSpeedMultiplier *= sample_curve(r.concussMoveCurve, concuss_age(s, r, tick));
    else if (tick < s.huPullTagUntil) step.runSpeedMultiplier *= r.pullTagMoveScale;
    step.blockFire = hush_hands_busy(s, tick);
}

} // namespace av::sim
