#include "drill_runtime.hpp"

#include <algorithm>
#include <limits>
#include <numbers>
#include <glm/geometric.hpp>

namespace av::sim::drill_detail {

Vec3 point(const nlohmann::json& object)
{
    return {object.at("x"), object.at("y"), object.at("z")};
}

SceneRange range(const nlohmann::json& array)
{
    return {array.at(0), array.at(1)};
}

namespace {

const SceneActor& actor(const SceneDoc& doc, std::string_view id)
{
    const auto it = std::ranges::find(doc.actors, id, &SceneActor::id);
    if (it == doc.actors.end()) {
        throw std::runtime_error("Unknown drill actor: " + std::string(id));
    }
    return *it;
}

template<class Behavior>
const Behavior* behavior_of(const SceneActor& actor)
{
    for (const auto& entry : actor.behaviors) {
        if (const auto* behavior = entry.as<Behavior>()) {
            return behavior;
        }
    }
    return nullptr;
}

bool is_latched(const SceneActor& actor)
{
    return behavior_of<RespawnBehavior>(actor) || behavior_of<CrossBehavior>(actor);
}

double orient(Vec3 a, Vec3 b, Vec3 c)
{
    return (b.x - a.x) * (c.z - a.z) - (b.z - a.z) * (c.x - a.x);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 47882-47936) @f74986c
bool gate_open(SpawnGate& gate, std::span<const Bot> bots, std::string_view id,
               Random& rng, SceneRange delay, double& nextAt, const Frame& frame)
{
    if (gate.trigger && !gate.crossed) {
        const auto line = *gate.trigger;
        const Vec3 a{line.ax, 0, line.az};
        const Vec3 b{line.bx, 0, line.bz};
        const Vec3 current{frame.eye.x, 0, frame.eye.z};
        const auto previous = gate.lastEye;
        gate.lastEye = current;
        if (!previous || *previous == current
            || orient(a, b, *previous) * orient(a, b, current) > 0
            || orient(*previous, current, a) * orient(*previous, current, b) > 0) {
            return false;
        }
        gate.crossed = true;
        nextAt = frame.elapsed + rng.range(delay);
    }
    if (gate.crosshair.config) {
        if (std::ranges::any_of(bots, [&](const Bot& b) {
                return b.view.spawnerId == id && b.view.alive;
            })) {
            return false;
        }
        if (!step_crosshair_sensor(gate.crosshair, rng, bots, frame, true)) {
            return false;
        }
        if (gate.afterKill.empty()) {
            nextAt = frame.elapsed;
            return true;
        }
    }
    if (gate.afterKill.empty()) {
        return true;
    }
    if (!gate.initialized) {
        gate.initialized = true;
        if (gate.firstKillDelay) {
            gate.killWait = frame.elapsed + rng.range(*gate.firstKillDelay);
        }
    }
    if (std::ranges::any_of(bots, [&](const Bot& b) {
            return b.view.spawnerId == id && b.view.alive;
        })) {
        return false;
    }
    if (!gate.killWait) {
        auto seen = gate.killSeen;
        for (const auto& bot : bots) {
            if (bot.killedTick > seen
                && std::ranges::find(gate.afterKill, bot.view.templateId) != gate.afterKill.end()) {
                seen = bot.killedTick;
            }
        }
        if (seen == gate.killSeen) {
            return false;
        }
        gate.killSeen = seen;
        gate.killWait = frame.elapsed + rng.range(delay);
    }
    if (frame.elapsed < *gate.killWait) {
        return false;
    }
    gate.killWait.reset();
    nextAt = frame.elapsed;
    return true;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6992-7011, 47656-47666, 47761-47790) @f74986c
Vec3 spawn_position(Spawner& spawner, const Frame& frame)
{
    const auto& node = *spawner.node;
    Vec3 position = point(node.position);
    if (node.kind == SpawnerKind::area) {
        const Vec3 offset{spawner.rng.range({-0.5, 0.5}) * node.size.x,
                          spawner.rng.range({-0.5, 0.5}) * node.size.y,
                          spawner.rng.range({-0.5, 0.5}) * node.size.z};
        const double yaw = node.rotationY.value_or(0);
        const double sine = std::sin(yaw);
        const double cosine = std::cos(yaw);
        position += Vec3{offset.x * cosine + offset.z * sine, offset.y,
                         offset.z * cosine - offset.x * sine};
    }
    if (node.groundSnap.value_or(false)) {
        const auto& s = frame.settings;
        position.y = ground(frame, position, s.groundUp, s.groundDown).value_or(position.y);
    }
    return position;
}

// port: app/site/next/js/BiMsX6Xn.js J0
double view_cosine(Vec3 eye, Vec3 a, Vec3 b)
{
    a -= eye;
    b -= eye;
    const double lengths = glm::length(a) * glm::length(b);
    return lengths == 0 ? 1 : std::clamp(glm::dot(a, b) / lengths, -1.0, 1.0);
}

// port: app/site/next/js/BiMsX6Xn.js j0: draws again while the spot is too close, seen from the
// player's eye, to this spawner's other targets or to the target's previous spot. The last of the
// eight draws is kept either way.
Vec3 spaced_position(Spawner& spawner, std::span<const Vec3> others,
                     const std::optional<Vec3>& previous, const Frame& frame)
{
    const double gap = others.empty() ? 0 : spawner.node->minAngularGap.value_or(0);
    const double step = previous ? spawner.node->minAngularGapFromPrevious.value_or(0) : 0;
    const auto close = [&](Vec3 position, Vec3 other, double degrees) {
        return view_cosine(frame.eye, position, other) > std::cos(degrees * std::numbers::pi / 180);
    };
    auto position = spawn_position(spawner, frame);
    for (int draw = 1; draw < 8; ++draw) {
        if (!(gap > 0 && std::ranges::any_of(others, [&](Vec3 other) {
                return close(position, other, gap);
            })) && !(step > 0 && close(position, *previous, step))) {
            break;
        }
        position = spawn_position(spawner, frame);
    }
    return position;
}

Bot make_bot(const SceneActor& actor, std::string_view spawner, std::uint32_t id,
             Vec3 position, double yaw, Random rng, const Frame& frame)
{
    Bot bot;
    bot.actor = &actor;
    bot.rng = rng;
    bot.fullHealth = actor.health.value_or(actor.body.shape == BodyShape::sphere
                                         ? 0 : frame.settings.botHealth);
    bot.homeYaw = yaw;
    bot.view = {id, actor.id, spawner, &actor.body, position, position, {},
                yaw, 1, 0, bot.fullHealth, actor.armor.value_or(0), true, true,
                static_cast<std::uint64_t>(frame.tick)};
    return bot;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 47841-47990) @f74986c
void step_spawner(Spawner& spawner, std::vector<Bot>& bots, std::uint32_t& lastId,
                  std::vector<DrillSpawn>& events, const Frame& frame)
{
    const auto& node = *spawner.node;
    const auto can_show = [&] {
        return spawner.lastShow < 0
            || frame.elapsed - spawner.lastShow >= node.minShowGap.value_or(0);
    };
    // Where this spawner's targets are now, without the one being moved.
    const auto shown = [&](const Bot* self) {
        std::vector<Vec3> positions;
        for (const auto& bot : bots) {
            if (&bot != self && bot.view.spawnerId == node.id && bot.view.alive && bot.view.visible) {
                positions.push_back(bot.view.position);
            }
        }
        return positions;
    };
    for (auto& bot : bots) {
        if (bot.view.spawnerId == node.id && bot.relocate && can_show()) {
            bot.view.position = spaced_position(spawner, shown(&bot), bot.view.position, frame);
            bot.view.home = bot.view.position;
            bot.relocate = false;
            bot.view.visible = bot.view.alive;
            spawner.lastShow = frame.elapsed;
            initialize(bot, frame);
        }
    }
    if (!gate_open(spawner.gate, bots, node.id, spawner.rng, node.spawnDelay,
                   spawner.nextAt, frame)) {
        return;
    }

    const bool latched = is_latched(*spawner.actor);
    const auto belongs = [&](const Bot& bot) { return bot.view.spawnerId == node.id; };
    if (latched && !spawner.gate.afterKill.empty()) {
        // The previous dead actor is released when a trade gate opens.
        for (auto& bot : bots) {
            if (belongs(bot) && !bot.view.alive) {
                bot.view.spawnerId = {};
            }
        }
    }
    const auto count = std::ranges::count_if(bots, [&](const Bot& bot) {
        return belongs(bot) && (bot.view.alive || latched);
    });
    if (count >= node.maxAlive) {
        spawner.nextAt = -1;
        return;
    }
    if (spawner.nextAt < 0) {
        spawner.nextAt = frame.elapsed + spawner.rng.range(node.spawnDelay);
        return;
    }
    if (frame.elapsed < spawner.nextAt || !can_show()) {
        return;
    }
    const auto capacity = node.maxAlive - count;
    const auto batch = node.pacing == "one" || node.minShowGap.value_or(0) > 0 ? 1 : capacity;
    for (std::int64_t index = 0; index < batch; ++index) {
        const auto position = spaced_position(spawner, shown(nullptr), std::nullopt, frame);
        auto bot = make_bot(*spawner.actor, node.id, ++lastId, position,
            node.rotationY.value_or(0),
            spawner.rng.fork(static_cast<std::uint32_t>(frame.tick * 1000 + index)), frame);
        bot.face = node.faceTarget.value_or(false);
        bot.snap = node.groundSnap.value_or(false);
        initialize(bot, frame);
        events.push_back({bot.view.id, bot.view.templateId, bot.view.position});
        bots.push_back(std::move(bot));
        spawner.lastShow = frame.elapsed;
    }
    const double delay = spawner.rng.range(node.spawnDelay);
    spawner.nextAt = batch == capacity ? -1 : frame.elapsed + delay;
}

void start_streak(Dispatcher& node, int choice)
{
    node.current = choice;
    const auto streak = node.routes[choice].streak;
    node.remaining = static_cast<int>(streak.min + node.pick.index(
        static_cast<std::size_t>(streak.max - streak.min + 1))) - 1;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 47465-47493) @f74986c
int pick_route(Dispatcher& node, std::vector<int> choices)
{
    int choice;
    if (node.order == "sequence") {
        const auto next = std::ranges::upper_bound(choices, node.current);
        choice = next == choices.end() ? choices.front() : *next;
    } else if (node.repeat) {
        choice = choices[node.pick.index(choices.size())];
    } else if (node.order == "shuffle") {
        std::erase_if(node.bag, [&](int item) {
            return std::ranges::find(choices, item) == choices.end();
        });
        if (node.bag.empty()) {
            node.bag = choices;
            for (auto i = node.bag.size() - 1; i > 0; --i) {
                std::swap(node.bag[i], node.bag[node.pick.index(i + 1)]);
            }
            if (node.bag.size() > 1 && node.bag.front() == node.current) {
                std::swap(node.bag.front(), node.bag[1 + node.pick.index(node.bag.size() - 1)]);
            }
        }
        choice = node.bag.front();
        node.bag.erase(node.bag.begin());
    } else {
        if (choices.size() > 1) {
            std::erase(choices, node.current);
        }
        choice = choices[node.pick.index(choices.size())];
    }
    start_streak(node, choice);
    return choice;
}

// port: app/site/next/js/BiMsX6Xn.js hb (aim-dispatch-group): routes sharing a group are versions of
// one spot. They count as one choice, then one of the versions is drawn.
int choose_route(Dispatcher& node, std::vector<int> choices)
{
    if (node.remaining > 0 && std::ranges::find(choices, node.current) != choices.end()) {
        --node.remaining;
        return node.current;
    }
    const auto group = [&](int route) -> const std::string& { return node.routes[route].group; };
    if (std::ranges::all_of(choices, [&](int route) { return group(route).empty(); })) {
        return pick_route(node, std::move(choices));
    }
    // The first free version stands for its group.
    const auto first = [&](int route) {
        return group(route).empty() ? route
                                    : *std::ranges::find(choices, group(route), group);
    };
    std::vector<int> spots;
    std::ranges::copy_if(choices, std::back_inserter(spots),
                         [&](int route) { return first(route) == route; });
    if (std::ranges::find(choices, node.current) != choices.end()) {
        node.current = first(node.current);
    }
    int choice = pick_route(node, std::move(spots));
    if (!group(choice).empty()) {
        std::vector<int> versions;
        std::ranges::copy_if(choices, std::back_inserter(versions),
                             [&](int route) { return group(route) == group(choice); });
        choice = versions[node.pick.index(versions.size())];
    }
    start_streak(node, choice);
    return choice;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 47512-47650) @f74986c
void step_dispatcher(Dispatcher& node, std::vector<Bot>& bots, std::uint32_t& lastId,
                     std::vector<DrillSpawn>& events, const Frame& frame)
{
    Bot* dead = nullptr;
    int alive = 0;
    for (auto& bot : bots) {
        if (bot.view.spawnerId != node.id) {
            continue;
        }
        if (bot.view.alive && bot.leaveAt >= 0 && frame.elapsed >= bot.leaveAt) {
            bot.view.alive = bot.view.visible = false;
            bot.expiredTick = frame.tick;
        }
        if (bot.view.alive) {
            ++alive;
        } else if (!dead) {
            dead = &bot;
        }
    }
    if (!gate_open(node.gate, bots, node.id, node.time, node.spawnDelay, node.nextAt, frame)) {
        return;
    }
    // port: BiMsX6Xn.js X8 aim-dispatch-first: firstDelay sets when the first appearance comes
    // (a copycat with spots runs from the round start).
    if (node.firstDelay && node.emitted == 0 && node.nextAt < 0) {
        node.nextAt = frame.elapsed + node.time.range(*node.firstDelay);
        return;
    }
    if (alive >= node.maxAlive || node.emitted >= node.total || node.routes.empty()) {
        node.nextAt = -1;
        return;
    }
    if (node.nextAt < 0) {
        const bool killed = dead && dead->killedTick >= static_cast<std::int64_t>(
            dead->view.bornTick);
        node.nextAt = frame.elapsed + node.time.range(
            killed ? node.killDelay.value_or(node.interval) : node.interval);
        return;
    }
    if (frame.elapsed < node.nextAt) {
        return;
    }
    std::vector<int> choices;
    for (std::size_t i = 0; i < node.routes.size(); ++i) {
        const auto& route = node.routes[i];
        if (!route.point || !std::ranges::any_of(bots, [&](const Bot& b) {
            return b.view.alive && b.view.spawnerId == node.id && b.view.home == route.position;
        })) {
            choices.push_back(static_cast<int>(i));
        }
    }
    if (choices.empty()) {
        node.nextAt = -1;
        return;
    }
    node.nextAt = -1;
    const auto& route = node.routes[choose_route(node, std::move(choices))];
    auto bot = make_bot(*route.actor, node.id, dead ? dead->view.id : ++lastId, route.position,
                        route.yaw, node.time.fork(++node.emitted), frame);
    bot.dispatch = true;
    bot.face = node.face;
    if (route.stay) {
        bot.leaveAt = frame.elapsed + bot.rng.range(*route.stay);
    }
    initialize(bot, frame);
    events.push_back({bot.view.id, bot.view.templateId, bot.view.position});
    if (dead) {
        *dead = std::move(bot);
    } else {
        bots.push_back(std::move(bot));
    }
}

}

// port: app/site/next/js/CnrSARj_.js (beautified 580-600, 1950-1959) @f74986c
std::vector<Spawner> make_spawners(const SceneDoc& doc, Random random)
{
    std::vector<bool> selected(doc.spawners.size(), true);
    if (const auto& pick = doc.rules.spawnerPick) {
        std::vector<std::size_t> pool;
        for (std::size_t i = 0; i < doc.spawners.size(); ++i) {
            if (std::ranges::find(pick->pool, doc.spawners[i].id) != pick->pool.end()) {
                pool.push_back(i);
                selected[i] = false;
            }
        }
        auto rng = random.fork(24301);
        const auto count = std::min(pool.size(), static_cast<std::size_t>(pick->count));
        for (std::size_t i = 0; i < count; ++i) {
            std::swap(pool[i], pool[i + rng.index(pool.size() - i)]);
            selected[pool[i]] = true;
        }
    }
    std::vector<Spawner> spawners;
    for (std::size_t i = 0; i < doc.spawners.size(); ++i) {
        if (selected[i]) {
            const auto& node = doc.spawners[i];
            auto rng = random.fork(static_cast<std::uint32_t>(i + 1));
            const double start = rng.range(node.spawnDelay);
            SpawnGate gate;
            gate.trigger = node.trigger;
            gate.afterKill = node.afterKill;
            gate.firstKillDelay = node.afterKillFirst;
            gate.crosshair.config = node.crosshairTrigger;
            gate.crosshair.owner = node.id; // bait-before-spawn-v1
            spawners.push_back({&node, &actor(doc, node.actorTemplateId), rng,
                                std::move(gate), start});
        }
    }
    return spawners;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 47341-47426, 47512-47521) @f74986c
std::vector<Dispatcher> make_dispatchers(const SceneDoc& doc, Random random)
{
    std::vector<Dispatcher> result;
    if (!doc.extras.contains("dispatchers")) {
        return result;
    }
    for (const auto& node : doc.extras.at("dispatchers")) {
        const auto salt = 1024786432u + static_cast<std::uint32_t>(result.size() * 2);
        Dispatcher state;
        state.id = node.at("id");
        state.order = node.value("order", "random");
        state.pick = random.fork(salt);
        state.time = random.fork(salt + 1);
        state.interval = range(node.at("interval"));
        state.spawnDelay = node.contains("spawnDelay") ? range(node.at("spawnDelay"))
                                                       : state.interval;
        state.maxAlive = std::clamp(node.value("maxAlive", 1), 1, 8);
        state.total = node.value("total", std::numeric_limits<int>::max());
        state.face = node.value("faceTarget", false);
        state.repeat = node.value("repeat", false);
        state.wave = node.value("wave", false);
        state.tradeDispatcher = node.value("tradeD", std::string{});
        if (node.contains("firstDelay")) {
            state.firstDelay = range(node.at("firstDelay"));
        }
        if (node.contains("killDelay")) {
            state.killDelay = range(node.at("killDelay"));
        }
        if (node.contains("trigger")) {
            const auto& a = node.at("trigger").at("a");
            const auto& b = node.at("trigger").at("b");
            state.gate.trigger = SpawnerTrigger{a.at("x"), a.at("z"), b.at("x"), b.at("z")};
        }
        if (node.contains("afterKill")) {
            state.gate.afterKill = node.at("afterKill").get<std::vector<std::string>>();
        }
        if (node.contains("afterKillFirst")) {
            const auto& delay = node.at("afterKillFirst");
            if (delay.is_array()) {
                state.gate.firstKillDelay = range(delay);
            } else if (delay == true) {
                state.gate.firstKillDelay = SceneRange{};
            }
        }
        for (const auto& route : node.at("routes")) {
            const auto& model = actor(doc, route.at("templateId").get<std::string>());
            const auto* cross = behavior_of<CrossBehavior>(model);
            if ((!cross || cross->waypoints.size() < 2) && !route.contains("at")) {
                continue;
            }
            const auto pos = cross && cross->waypoints.size() >= 2
                ? point(cross->waypoints.front()) : point(route.at("at"));
            const auto stay = route.contains("stay") ? std::optional(range(route.at("stay")))
                                                    : std::nullopt;
            auto streak = route.contains("streak") ? range(route.at("streak")) : SceneRange{1, 1};
            streak.min = std::clamp(std::floor(streak.min), 1.0, 20.0);
            streak.max = std::clamp(std::floor(streak.max), 1.0, 20.0);
            if (streak.min > streak.max) {
                std::swap(streak.min, streak.max);
            }
            state.routes.push_back({&model, pos, route.value("rotationY", 0.0), streak,
                                    stay, route.value("point", false),
                                    route.contains("group") ? route.at("group").dump() : ""});
        }
        result.push_back(std::move(state));
    }
    return result;
}

namespace {

// port: app/site/next/js/BiMsX6Xn.js (beautified 47826-47840) @f74986c
bool respawns_after_kill(const SceneActor& template_)
{
    return std::ranges::any_of(template_.behaviors, [](const Behavior& entry) {
        const auto* respawn = entry.as<RespawnBehavior>();
        const auto* cross = entry.as<CrossBehavior>();
        return (respawn && respawn->respawns()) || (cross && cross->respawn);
    });
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 47826-47840) @f74986c
bool counts_when_dead(const SceneActor& template_)
{
    return std::ranges::any_of(template_.behaviors, [](const Behavior& entry) {
        return entry.as<RespawnBehavior>() || entry.as<CrossBehavior>();
    });
}

// port: app/site/next/js/CnrSARj_.js (beautified 2820-2831) @f74986c
bool trade_pending(const SpawnGate& gate, const std::vector<Bot>& bots)
{
    if (gate.afterKill.empty()) {
        return false;
    }
    if (gate.killSeen < 0 || gate.killWait) {
        return true;
    }
    return std::ranges::any_of(bots, [&](const Bot& bot) {
        return std::ranges::find(gate.afterKill, bot.view.templateId) != gate.afterKill.end()
            && (bot.view.alive || bot.killedTick > gate.killSeen);
    });
}

}

// port: app/site/next/js/OkAdunfX.js (beautified 10190-10207) @f74986c
std::optional<std::uint64_t> targets_total(const SceneDoc& doc,
                                           const std::vector<Dispatcher>& dispatchers)
{
    std::uint64_t total = 0;
    for (const auto& node : doc.spawners) {
        const auto found = std::ranges::find(doc.actors, node.actorTemplateId, &SceneActor::id);
        if (found == doc.actors.end()) {
            continue;
        }
        if (!counts_when_dead(*found) || respawns_after_kill(*found)) {
            return {};
        }
        total += static_cast<std::uint64_t>(std::max<std::int64_t>(0, node.maxAlive));
    }
    for (const auto& dispatcher : dispatchers) {
        if (dispatcher.routes.empty()) {
            continue;
        }
        if (dispatcher.total == std::numeric_limits<int>::max()) {
            return {};
        }
        total += static_cast<std::uint64_t>(std::max(0, dispatcher.total));
    }
    return total > 0 ? std::optional(total) : std::nullopt;
}

// port: app/site/next/js/CnrSARj_.js (beautified 2812-2846), BiMsX6Xn.js (beautified
// 47651-47655, 47826-47840) @f74986c
bool targets_exhausted(const std::vector<Bot>& bots, const std::vector<Spawner>& spawners,
                       const std::vector<Dispatcher>& dispatchers, bool skipWaves)
{
    if (spawners.empty() && dispatchers.empty()) {
        return false;
    }
    for (const auto& spawner : spawners) {
        if (trade_pending(spawner.gate, bots)) {
            return false;
        }
        const auto& id = spawner.node->id;
        const bool counts = counts_when_dead(*spawner.actor);
        std::int64_t held = 0;
        bool any = false, alive = false;
        for (const auto& bot : bots) {
            if (bot.view.spawnerId != id) {
                continue;
            }
            any = true;
            alive |= bot.view.alive;
            held += bot.view.alive || counts;
        }
        if (held < spawner.node->maxAlive || alive
            || (respawns_after_kill(*spawner.actor) && any)) {
            return false;
        }
    }
    for (const auto& dispatcher : dispatchers) {
        if (skipWaves && dispatcher.wave) {
            continue;
        }
        if (trade_pending(dispatcher.gate, bots)) {
            return false;
        }
        const bool alive = std::ranges::any_of(bots, [&](const Bot& bot) {
            return bot.view.spawnerId == dispatcher.id && bot.view.alive;
        });
        if ((!dispatcher.routes.empty() && dispatcher.emitted < dispatcher.total) || alive) {
            return false;
        }
    }
    return true;
}

// port: app/site/next/js/CnrSARj_.js (beautified 3298-3459) @f74986c
void spawn_bots(std::vector<Bot>& bots, std::vector<Spawner>& spawners,
                std::vector<Dispatcher>& dispatchers, std::uint32_t& lastId,
                std::vector<DrillSpawn>& events, const Frame& frame,
                const std::vector<std::string>& armedWaves)
{
    for (auto& bot : bots) {
        update_facing(bot, frame);
    }
    for (auto& spawner : spawners) {
        step_spawner(spawner, bots, lastId, events, frame);
    }
    for (auto& dispatcher : dispatchers) {
        if (dispatcher.wave && std::ranges::find(armedWaves, dispatcher.id) == armedWaves.end()) {
            continue;
        }
        step_dispatcher(dispatcher, bots, lastId, events, frame);
    }
}

namespace {

// bait-before-spawn-v1: hit = the aim counts; killed = it counts because this dead target's kill was not
// used by this Baiter yet (marked used when the Baiter swings).
struct AimHit {
    bool hit = false;
    const Bot* killed = nullptr;
};

AimHit crosshair_hits_target(const CrosshairTrigger& cfg, std::span<const Bot> bots,
                             const Frame& frame, std::string_view owner)
{
    if (!frame.bodies) {
        return {};
    }
    const double cosPitch = std::cos(frame.playerPitch);
    const Vec3 dir{-std::sin(frame.playerYaw) * cosPitch, std::sin(frame.playerPitch),
                   -std::cos(frame.playerYaw) * cosPitch};
    std::optional<double> wallDist;
    auto wall_distance = [&]() -> double {
        if (!wallDist) {
            const auto hit = frame.projectiles.raycast_solid(frame.eye, dir);
            wallDist = hit ? hit->distance : std::numeric_limits<double>::infinity();
        }
        return *wallDist;
    };
    const bool useCone = cfg.coneDeg > 0.0;
    const double cosThresh = useCone ? std::cos(cfg.coneDeg * (std::numbers::pi / 180.0)) : 1.0;

    DrillBodies::Shapes shapes;
    for (const auto& bot : bots) {
        if (std::ranges::find(cfg.targets, bot.view.templateId) == cfg.targets.end()) {
            continue;
        }
        // bait-fast-kill-v1 (18 Dec 2026, player report): a bait killed on the tick the crosshair reached it was
        // never "aimed at" (it is dead before the sensor looks), so the Baiter never swung.
        // bait-before-spawn-v1 (18 Dec 2026, Thom's E8E2EE): a kill made before the Baiter spawned was missed too
        // (the Baiter came 1 s after the Holder). A kill of the bait counts as aiming at it until this Baiter
        // swings off it, so it is used once per Baiter slot, also across Baiter respawns.
        if (!bot.view.alive) {
            if (bot.killedTick >= static_cast<std::int64_t>(bot.view.bornTick)
                && std::ranges::find(bot.baitUsed, std::pair{owner, bot.killedTick}) == bot.baitUsed.end()) {
                return {true, &bot};
            }
            continue;
        }
        if (!bot.view.body) {
            continue;
        }
        const auto placed = frame.bodies->place(*bot.view.body, bot_pose(bot.view), shapes);
        for (const auto& shape : placed) {
            if (cfg.zone == CrosshairZone::head && shape.zone != HitZone::head) {
                continue;
            }
            if (cfg.zone == CrosshairZone::body && shape.zone == HitZone::head) {
                continue;
            }
            if (!useCone) {
                const auto hit = ray_hit_shape(frame.eye, dir, shape);
                if (!hit || *hit < 0.0) {
                    continue;
                }
                if (cfg.requireSight) {
                    if (*hit > wall_distance() + 1e-4) {
                        continue;
                    }
                    if (smoke_blocks(frame.eye, frame.eye + dir * (*hit), frame)) {
                        continue;
                    }
                }
                return {true, nullptr};
            } else {
                const Vec3 toShape = shape.center - frame.eye;
                const double dist = glm::length(toShape);
                if (dist <= 1e-6) {
                    continue;
                }
                const double cosAngle = glm::dot(dir, toShape / dist);
                if (cosAngle < cosThresh) {
                    continue;
                }
                if (cfg.requireSight) {
                    if (!frame.projectiles.sight_clear(frame.eye, shape.center)
                        || smoke_blocks(frame.eye, shape.center, frame)) {
                        continue;
                    }
                }
                return {true, nullptr};
            }
        }
    }
    return {};
}

} // namespace

bool step_crosshair_sensor(Bot::CrosshairSensor& state, Random& rng,
                           std::span<const Bot> bots, const Frame& frame,
                           bool consume)
{
    if (!state.config) {
        return true;
    }
    const auto& cfg = *state.config;
    if (state.fired) {
        return !consume;
    }
    if (state.readyAt) {
        if (frame.elapsed < *state.readyAt) {
            return false;
        }
        state.readyAt.reset();
        state.dwellAccum = 0.0;
        state.dwellTarget.reset();
        state.fired = !(consume && cfg.repeatable);
        return true;
    }
    if (const auto aim = crosshair_hits_target(cfg, bots, frame, state.owner); aim.hit) {
        if (!state.dwellTarget) {
            state.dwellTarget = rng.range(cfg.dwell);
        }
        state.dwellAccum += tick_seconds;
        if (state.dwellAccum >= *state.dwellTarget) {
            if (aim.killed) { // bait-before-spawn-v1: this kill is used now
                aim.killed->baitUsed.emplace_back(state.owner, aim.killed->killedTick);
            }
            const double delay = rng.range(cfg.delay);
            if (delay <= 0.0) {
                state.dwellAccum = 0.0;
                state.dwellTarget.reset();
                state.fired = !(consume && cfg.repeatable);
                return true;
            }
            state.readyAt = frame.elapsed + delay;
        }
    } else if (cfg.resetOnLeave) {
        state.dwellAccum = 0.0;
        state.dwellTarget.reset();
    }
    return false;
}

}
