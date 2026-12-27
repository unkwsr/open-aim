#include "../client/drill_audio.hpp"
#include "av/audio/ability_cues.hpp"
#include "sim_drill_fixture.hpp"

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <set>
#include <tuple>

namespace {

using namespace av::sim;
using av::audio::Mixer;
namespace fs = std::filesystem;

bool have_upstream()
{
    if (fs::is_directory(test::upstream() / "app/site/aim-audio")) {
        return true;
    }
    std::cout << "Skipping audio asset checks: upstream audio clone unavailable\n";
    return false;
}

struct AssetsOverride {
    std::wstring previous;
    bool existed{};

    explicit AssetsOverride(const fs::path& path)
    {
        if (const auto* value = _wgetenv(L"AIMVAL_ASSETS")) {
            previous = value;
            existed = true;
        }
        _wputenv_s(L"AIMVAL_ASSETS", path.c_str());
    }
    ~AssetsOverride()
    {
        _wputenv_s(L"AIMVAL_ASSETS", existed ? previous.c_str() : L"");
    }
};

}

TEST_CASE("Ability audio catalog contains the upstream clips")
{
    const auto references = av::audio::ability_references();
    const std::set<std::string> unique(references.begin(), references.end());
    // Includes the later Reyna, Iso, Raze, Cloudburst and Cypher groups.
    CHECK(references.size() == 108);
    CHECK(unique.size() == references.size());
    const av::audio::Bank bank(test::root);
    const auto all = bank.references();
    for (const auto& reference : references) {
        CAPTURE(reference);
        CHECK(std::ranges::find(all, reference) != all.end());
        if (have_upstream()) {
            const auto path = bank.resolve(reference);
            REQUIRE(path);
            CHECK(av::audio::decodes(*path));
        }
    }
}

TEST_CASE("Skin action folders match upstream")
{
    using av::audio::Bank;
    CHECK(Bank::rifle_folder("vandal", "") == "default-vandal");
    CHECK(Bank::rifle_folder("vandal", "champions-vandal-mvp") == "champions-vandal");
    CHECK(Bank::rifle_folder("vandal", "rgx-vandal-blue") == "rgx-vandal-yellow");
    CHECK(Bank::rifle_folder("vandal", "gaia-vandal-blue") == "gaia-vandal-orange");
    CHECK(Bank::rifle_folder("vandal", "primordium-vandal-red") == "primordium-vandal");
    CHECK(Bank::rifle_folder("vandal", "kuronami-vandal-black") == "kuronami-vandal-white");
    CHECK(Bank::rifle_folder("phantom", "recon-phantom-red") == "recon-phantom");
    CHECK(Bank::rifle_folder("phantom", "blastx-phantom") == "blastx-phantom");
    CHECK(Bank::rifle_folder("operator", "rogue-operator") == "rogue-operator");
    CHECK(Bank::rifle_folder("sheriff", "") == "");
    CHECK(Bank::rifle_folder("sheriff", "kuronami-sheriff-white") == "kuronami-sheriff");
    CHECK(Bank::melee_pack("orange-butterfly") == "blackmarket-butterfly");
    CHECK(Bank::melee_pack("half-life-crowbar") == "prime-axe");
    Bank bank(test::root);
    if (have_upstream()) {
        for (const auto* folder : {"default-vandal", "champions-vandal", "rgx-vandal-yellow",
                                   "gaia-vandal-orange", "primordium-vandal", "kuronami-vandal-white",
                                   "default-phantom", "blastx-phantom", "recon-phantom",
                                   "helix-phantom-purple", "default-operator", "rogue-operator"}) {
            CHECK(bank.resolve(std::string("media/") + folder + "/equip.wav"));
        }
        Mixer mixer(false);
        for (const auto& [weapon, skin] : std::array{
                 std::pair{"vandal", ""}, std::pair{"vandal", "champions-vandal"},
                 std::pair{"vandal", "rgx-vandal-yellow"}, std::pair{"vandal", "gaia-vandal-orange"},
                 std::pair{"vandal", "primordium-vandal"}, std::pair{"vandal", "kuronami-vandal-white"},
                 std::pair{"phantom", ""}, std::pair{"phantom", "blastx-phantom"},
                 std::pair{"phantom", "recon-phantom"}, std::pair{"phantom", "helix-phantom-purple"},
                 std::pair{"operator", ""}, std::pair{"operator", "rogue-operator"}}) {
            CAPTURE(weapon);
            CAPTURE(skin);
            CHECK(bank.play(mixer, av::audio::Cue::equip, weapon, skin, 1, {}, {}, true));
            CHECK(bank.play(mixer, av::audio::Cue::reload, weapon, skin, 1, {}, {}, true));
        }
        for (const auto* weapon : {"sheriff", "guardian", "ghost"}) {
            bool stock = false;
            const auto equip = bank.play(mixer, av::audio::Cue::equip, weapon, "", 1, {}, {},
                                         true, true, {}, &stock);
            CHECK(equip == stock); // no legacy self-equip sound; actual local S0 is optional
            const auto reload = bank.play(mixer, av::audio::Cue::reload, weapon, "", 1, {}, {},
                                          true, true, {}, &stock);
            CHECK(reload == stock);
        }
        for (const auto& [weapon, skin] : std::array{
                 std::pair{"vandal", "champions-vandal"},
                 std::pair{"vandal", "primordium-vandal"},
                 std::pair{"sheriff", "arcane-sheriff"}}) {
            CAPTURE(weapon);
            CAPTURE(skin);
            CHECK(bank.play(mixer, av::audio::Cue::inspect, weapon, skin, 1, {}, {}, true));
        }
        for (const auto* skin : {"blackmarket-butterfly", "orange-butterfly", "half-life-crowbar"}) {
            CAPTURE(skin);
            CHECK(bank.play(mixer, av::audio::Cue::equip, "melee", skin, 1, {}, {}, true));
            CHECK(bank.play_melee(mixer, skin, false, false, false, 0,
                                  av::melee::NaruForm::katana, true));
        }
    }
}

TEST_CASE("Ability audio follows Jett and Neon simulation events once")
{
    aimval::DrillAudio audio(test::root, false);
    AbilityState state;
    AbilityView view;
    state.enabled = true;
    state.agent = AgentId::jett;
    std::vector<AbilityEvent> events;
    auto tick = [&](std::uint64_t t, bool shot = false, bool alternate = false, unsigned pellets = 1) {
        audio.ability_step(state, view, events, t, shot, alternate, pellets);
        audio.ability_step(state, view, events, t, shot, alternate, pellets);
        events.clear();
    };
    const auto count = [&](std::string_view path) {
        const auto it = audio.ability_requested.find(std::string("aim-audio/") + std::string(path) + ".wav");
        return it == audio.ability_requested.end() ? 0u : it->second;
    };
    events.push_back({AbilityEventType::accepted, AbilitySlot::e});
    tick(1);
    events.push_back({AbilityEventType::accepted, AbilitySlot::q});
    tick(2);
    state.bladestormActive = true;
    events.push_back({AbilityEventType::swap, AbilitySlot::x, 0, "equip"});
    tick(3);
    state.tailwindPhase = 3;
    events.push_back({AbilityEventType::start, AbilitySlot::e, 0, "dash"});
    tick(4);
    state.tailwindPhase = 0;
    tick(5);
    tick(6, true);
    tick(7, true, true, 3);
    events.push_back({AbilityEventType::swap, AbilitySlot::x, 0, "equip"});
    tick(8);
    CHECK(count("jett/prime") == 1);
    CHECK(count("jett/updraft") == 1);
    CHECK(count("jett/equip") == 1);
    CHECK(count("jett/equip-weapon") == 1);
    CHECK(count("jett/dash") == 1);
    CHECK(count("jett/equip-dash") == 1);
    CHECK(count("jett/throw") == 2);
    CHECK(count("jett/burst-3") == 1);
    CHECK(count("jett/burst-last") == 1);
    state.agent = AgentId::neon;
    events.push_back({AbilityEventType::start, AbilitySlot::e, 0, "high-gear"});
    tick(9);
    tick(10);
    CHECK(count("neon/equip") == 1);
    CHECK(count("neon/bar-1") == 0);
    view.sprinting = true;
    tick(11);
    tick(12);
    CHECK(count("neon/bar-1") == 1);
    CHECK(count("neon/bar-2") == 1);
    view.sprinting = false;
    view.sliding = true;
    tick(13);
    tick(14);
    CHECK(count("neon/slide-1") == 1);
    CHECK(count("neon/slide-whoosh-1") == 1);
    CHECK(count("neon/slide-concrete-1") == 1);
    CHECK(count("neon/slide-skid-1") == 1);
    view.sliding = false;
    tick(15);
    if (have_upstream()) CHECK(audio.ability_played == audio.ability_requested);
}

TEST_CASE("Cloudburst audio follows cast, flight, zone and equip")
{
    aimval::DrillAudio audio(test::root, false);
    AbilityState state;
    state.enabled = true;
    state.agent = AgentId::jett;
    state.bladestormActive = true;
    AbilityView view;
    std::vector<AbilityEvent> events{{AbilityEventType::accepted, AbilitySlot::c}};
    state.cloudburst.phase = 1;
    state.cloudburst.blockUntil = 4;
    audio.ability_step(state, view, events, 1, false, false, 0);
    events.clear();
    state.cloudburst.phase = 2;
    state.cloudburst.since = 2;
    audio.ability_step(state, view, events, 2, false, false, 0);
    audio.ability_step(state, view, events, 2, false, false, 0);
    state.cloudburst.phase = 0;
    state.cloudburst.zones[0].bornTick = 3;
    audio.ability_step(state, view, events, 3, false, false, 0);
    audio.ability_step(state, view, events, 4, false, false, 0);
    for (const auto* name : {"smoke-throw", "smoke-flight", "smoke-form", "smoke-loop", "equip-smoke"}) {
        CHECK(audio.ability_requested[std::string("aim-audio/jett/") + name + ".wav"] == 1);
    }
    CHECK(audio.remote_ability_requested.empty());
}

TEST_CASE("Neon foley follows movement transitions and step clock")
{
    aimval::DrillAudio audio(test::root, false);
    AbilityState state;
    state.enabled = state.highGear = true;
    state.agent = AgentId::neon;
    AbilityView view;
    PlayerState player;
    player.grounded = true;
    player.velocity.x = 5.4;
    const auto count = [&](std::string_view group) {
        unsigned total = 0;
        const auto prefix = std::string("aim-audio/neon/") + std::string(group) + "-";
        for (const auto& [path, n] : audio.ability_requested)
            if (path.starts_with(prefix)) total += n;
        return total;
    };
    for (unsigned tick = 1; tick <= 37; ++tick) audio.neon_foley(state, view, player, tick);
    CHECK(count("run") == 0);
    audio.neon_foley(state, view, player, 38);
    audio.neon_foley(state, view, player, 38);
    CHECK(count("run") == 1);
    // Below 0.6 * 5.4 (3.24 m/s) or crouched decays the step clock without firing.
    player.velocity.x = 3.2;
    for (unsigned tick = 39; tick <= 80; ++tick) audio.neon_foley(state, view, player, tick);
    CHECK(count("run") == 1);
    player.velocity.x = 5.4;
    player.crouchAmount = 1.0;
    for (unsigned tick = 81; tick <= 125; ++tick) audio.neon_foley(state, view, player, tick);
    CHECK(count("run") == 1);
    player.crouchAmount = 0.0;
    view.sprinting = true;
    for (unsigned tick = 126; tick <= 163; ++tick) audio.neon_foley(state, view, player, tick);
    CHECK(count("sprint") == 1);
    player.grounded = false;
    audio.neon_foley(state, view, player, 164);
    CHECK(count("jump") == 1);
    CHECK(count("air") == 1);
    player.grounded = true;
    audio.neon_foley(state, view, player, 165);
    CHECK(count("land") == 1);
    view.sliding = true;
    for (unsigned tick = 166; tick <= 240; ++tick) audio.neon_foley(state, view, player, tick);
    CHECK(count("sprint") == 1);
    state.highGear = false;
    audio.neon_foley(state, view, player, 241);
    CHECK(count("jump") == 1);
    if (have_upstream()) CHECK(audio.ability_played == audio.ability_requested);
}

TEST_CASE("Remote ability audio plays spatialized Jett and Neon cues and foley independently")
{
    aimval::DrillAudio audio(test::root, false);
    MovementPose listener;
    listener.eye = {0, 1.6, 0};
    listener.view = {0, 0};
    audio.listen(listener);

    AbilityState local_state;
    local_state.enabled = local_state.highGear = true;
    local_state.agent = AgentId::neon;
    AbilityView local_view;
    local_view.sprinting = true;
    PlayerState local_player;
    local_player.grounded = true;
    local_player.velocity.x = 5.4;

    AbilityState remote_state;
    remote_state.enabled = true;
    remote_state.agent = AgentId::jett;
    AbilityView remote_view;
    PlayerState remote_player;
    remote_player.position = {4, 0, -6};
    remote_player.grounded = true;
    remote_player.velocity.x = 5.4;

    const auto count_remote = [&](std::string_view prefix) {
        unsigned total = 0;
        for (const auto& [path, n] : audio.remote_ability_requested)
            if (path.starts_with(std::string("aim-audio/") + std::string(prefix))) total += n;
        return total;
    };
    const auto played_remote = [&](std::string_view prefix) {
        unsigned total = 0;
        for (const auto& [path, n] : audio.remote_ability_played)
            if (path.starts_with(std::string("aim-audio/") + std::string(prefix))) total += n;
        return total;
    };

    std::vector<AbilityEvent> events;
    events.push_back({AbilityEventType::accepted, AbilitySlot::e});
    audio.remote_ability_step(2, remote_state, remote_view, events, 1, remote_player, false, false, 1);
    audio.remote_ability_step(2, remote_state, remote_view, events, 1, remote_player, false, false, 1);
    events.clear();
    remote_state.tailwindPhase = 3;
    events.push_back({AbilityEventType::start, AbilitySlot::e, 0, "dash"});
    audio.remote_ability_step(2, remote_state, remote_view, events, 2, remote_player, false, false, 1);
    events.clear();
    remote_state.bladestormActive = true;
    events.push_back({AbilityEventType::swap, AbilitySlot::x, 0, "equip"});
    audio.remote_ability_step(2, remote_state, remote_view, events, 3, remote_player, false, false, 1);
    events.clear();
    audio.remote_ability_step(2, remote_state, remote_view, events, 4, remote_player, true, true, 4);
    CHECK(count_remote("jett/prime") == 1);
    CHECK(count_remote("jett/dash") == 1);
    CHECK(count_remote("jett/equip") == 1);
    CHECK(count_remote("jett/throw") == 1);
    CHECK(count_remote("jett/burst-4") == 1);
    CHECK(count_remote("jett/burst-last") == 1);

    // Switch remote actor to Neon High Gear while local Neon runs its own independent clock.
    remote_state = {};
    remote_state.enabled = remote_state.highGear = true;
    remote_state.agent = AgentId::neon;
    events.push_back({AbilityEventType::start, AbilitySlot::e, 0, "high-gear"});
    audio.remote_ability_step(2, remote_state, remote_view, events, 5, remote_player, false, false, 1);
    events.clear();
    audio.ability_step(local_state, local_view, events, 5, false, false, 1);
    audio.neon_foley(local_state, local_view, local_player, 5);

    remote_view.sprinting = true;
    for (unsigned tick = 6; tick <= 43; ++tick) {
        audio.remote_ability_step(2, remote_state, remote_view, events, tick, remote_player,
                                  false, false, 1);
    }
    remote_player.grounded = false;
    audio.remote_ability_step(2, remote_state, remote_view, events, 44, remote_player, false, false, 1);
    remote_player.grounded = true;
    audio.remote_ability_step(2, remote_state, remote_view, events, 45, remote_player, false, false, 1);
    remote_view.sprinting = false;
    remote_view.sliding = true;
    audio.remote_ability_step(2, remote_state, remote_view, events, 46, remote_player, false, false, 1);
    CHECK(count_remote("neon/equip") == 1);
    CHECK(count_remote("neon/bar-1") == 1);
    CHECK(count_remote("neon/bar-2") == 1);
    CHECK(count_remote("neon/sprint-") == 1);
    CHECK(count_remote("neon/jump-") == 1);
    CHECK(count_remote("neon/air-") == 1);
    CHECK(count_remote("neon/land-") == 1);
    CHECK(count_remote("neon/slide-") >= 4);
    if (have_upstream()) {
        CHECK(played_remote("neon/sprint-") == 1);
        CHECK(played_remote("neon/jump-") == 1);
        CHECK(played_remote("neon/land-") == 1);
    }

    // Beyond the 52.5 m movement range, remote cues are requested but muted before mixer playback.
    const auto played_before = played_remote("neon/jump-");
    remote_view.sliding = false;
    remote_player.position = {0, 0, -60};
    remote_player.grounded = false;
    audio.remote_ability_step(2, remote_state, remote_view, events, 47, remote_player, false, false, 1);
    CHECK(count_remote("neon/jump-") == 2);
    CHECK(played_remote("neon/jump-") == played_before);
}

TEST_CASE("Ability audio follows live drill ticks")
{
    DrillFile file;
    file.doc.rules.duration = 4;
    file.doc.rules.weapon = "vandal";
    file.doc.rules.fireMode = "hold";
    file.doc.rules.scoring = "clicking";
    file.doc.rules.playerMovable = true;
    SceneBlock floor;
    floor.id = "floor";
    floor.position = {0, -.5, 0};
    floor.size = {80, 1, 80};
    floor.collidable = true;
    floor.bulletCollidable = true;
    file.doc.blocks.push_back(floor);
    const test::DrillResources resources;
    const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(file, test::rules, resources.bodies, resources.movement, resources.weapons,
                     world.collision, world.projectiles, {.agent = AgentId::neon});
    aimval::DrillAudio audio(test::root, false);
    for (unsigned t = 1; t <= 110; ++t) {
        DrillInput input;
        input.ability3 = t == 1;
        input.movement.forward = t >= 2;
        input.alternate = t == 100;
        round.step(input);
        audio.step(round, input.alternate);
        const auto get = [&](const char* name) {
            const auto it = audio.ability_requested.find(std::string("aim-audio/neon/") + name + ".wav");
            return it == audio.ability_requested.end() ? 0u : it->second;
        };
        CHECK(get("equip") == 1);
        CHECK(get("bar-1") == (t >= 78 ? 1 : 0));
        CHECK(get("bar-2") == (t >= 78 ? 1 : 0));
        CHECK(get("slide-1") == (t >= 100 ? 1 : 0));
        CHECK(get("slide-whoosh-1") == (t >= 100 ? 1 : 0));
        CHECK(get("slide-concrete-1") == (t >= 100 ? 1 : 0));
        CHECK(get("slide-skid-1") == (t >= 100 ? 1 : 0));
    }
    CHECK(audio.requested[static_cast<unsigned>(av::audio::Cue::step)] == 0);
    CHECK(audio.requested[static_cast<unsigned>(av::audio::Cue::land)] == 0);
    unsigned neon_steps = 0;
    for (const auto& [path, n] : audio.ability_requested) {
        if (path.starts_with("aim-audio/neon/run-") || path.starts_with("aim-audio/neon/sprint-"))
            neon_steps += n;
    }
    CHECK(neon_steps > 0);
    if (have_upstream()) CHECK(audio.ability_played == audio.ability_requested);
}

TEST_CASE("Jett audio follows live drill events and shots")
{
    DrillFile file;
    file.doc.rules.duration = 4;
    file.doc.rules.weapon = "vandal";
    file.doc.rules.fireMode = "hold";
    file.doc.rules.scoring = "clicking";
    file.doc.rules.playerMovable = true;
    SceneBlock floor;
    floor.id = "floor";
    floor.position = {0, -.5, 0};
    floor.size = {80, 1, 80};
    floor.collidable = true;
    floor.bulletCollidable = true;
    file.doc.blocks.push_back(floor);
    const test::DrillResources resources;
    const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(file, test::rules, resources.bodies, resources.movement, resources.weapons,
                     world.collision, world.projectiles, {.agent = AgentId::jett});
    aimval::DrillAudio audio(test::root, false);
    for (unsigned t = 1; t <= 340; ++t) {
        DrillInput input;
        input.ultimate = t == 1;
        input.ability3 = t == 1 || t == 130;
        input.ability2 = t == 320;
        input.fire = t >= 170 && t < 200;
        input.alternate = t == 250;
        const auto before = audio.ability_requested;
        const auto old_shots = round.result().shots;
        round.step(input);
        audio.step(round, input.alternate);
        const auto changed = [&](const char* name) {
            const auto path = std::string("aim-audio/jett/") + name + ".wav";
            const auto get = [&](const auto& counts) {
                const auto it = counts.find(path);
                return it == counts.end() ? 0u : it->second;
            };
            return get(audio.ability_requested) - get(before);
        };
        const auto event = [&](AbilityEventType type, AbilitySlot slot, std::string_view reason = {}) {
            return std::ranges::any_of(round.ability_events(), [&](const auto& item) {
                return item.type == type && item.slot == slot && item.reason == reason;
            });
        };
        CHECK(changed("prime") == event(AbilityEventType::accepted, AbilitySlot::e));
        CHECK(changed("dash") == event(AbilityEventType::start, AbilitySlot::e, "dash"));
        CHECK(changed("updraft") == event(AbilityEventType::accepted, AbilitySlot::q));
        CHECK(changed("equip") == event(AbilityEventType::swap, AbilitySlot::x, "equip"));
        CHECK(changed("throw") == (round.result().shots > old_shots));
        CHECK(changed("burst-last") == (round.result().shots > old_shots && input.alternate));
    }
    CHECK(audio.ability_requested["aim-audio/jett/prime.wav"] == 1);
    CHECK(audio.ability_requested["aim-audio/jett/dash.wav"] == 1);
    CHECK(audio.ability_requested["aim-audio/jett/updraft.wav"] == 1);
    CHECK(audio.ability_requested["aim-audio/jett/equip.wav"] == 1);
    CHECK(audio.ability_requested["aim-audio/jett/equip-dash.wav"] == 1);
    CHECK(audio.ability_requested["aim-audio/jett/burst-last.wav"] == 1);
}

TEST_CASE("Audio bank references decode fully without a playback device")
{
    if (!have_upstream()) {
        return;
    }
    const av::audio::Bank bank(test::root);
    unsigned decoded = 0;
    for (const auto& reference : bank.references()) {
        CAPTURE(reference);
        const auto path = bank.resolve(reference);
        REQUIRE(path);
        CHECK(av::audio::decodes(*path));
        ++decoded;
    }
    CHECK(decoded >= 100);
    std::cout << "Decoded " << decoded << " referenced samples offline\n";
}

TEST_CASE("Audio scripted drill renders an offline WAV")
{
    if (!have_upstream()) {
        return;
    }
    const test::DrillResources resources;
    DrillFile file;
    file.doc.rules.duration = 7;
    file.doc.rules.weapon = "sheriff";
    file.doc.rules.fireMode = "single";
    file.doc.rules.scoring = "clicking";
    file.doc.rules.playerMovable = true;
    SceneBlock floor;
    floor.id = "floor";
    floor.position = {0, -.5, 0};
    floor.size = {40, 1, 40};
    floor.collidable = true;
    file.doc.blocks.push_back(floor);
    SceneActor actor;
    actor.id = "shooter";
    actor.health = 250;
    actor.body.weapon = "vandal";
    ShooterBehavior shooter;
    shooter.difficulty = "easy";
    shooter.reaction = {.1, .1};
    shooter.aimErrorDeg = 45;
    shooter.maxRangeM = 60;
    actor.behaviors.push_back({BehaviorKind::shooter, shooter});
    file.doc.actors.push_back(actor);
    SceneSpawner spawn;
    spawn.id = "spawn";
    spawn.actorTemplateId = actor.id;
    spawn.kind = SpawnerKind::fixed;
    spawn.maxAlive = 1;
    spawn.position = {0, 0, -8};
    spawn.faceTarget = true;
    file.doc.spawners.push_back(spawn);
    const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(file, test::rules, resources.bodies, resources.movement, resources.weapons,
                     world.collision, world.projectiles, {.seed = 7});
    aimval::DrillAudio audio(test::root, false, "arcane-sheriff");
    REQUIRE_FALSE(audio.mixer.playback_device_open());
    audio.mixer.volume(.65f);
    std::vector<float> mix;
    constexpr auto samples_per_tick = Mixer::channels * Mixer::sample_rate / 128;
    while (!round.result().complete && round.tick() < 128 * 8) {
        DrillInput input;
        const auto tick = round.tick();
        input.fire = tick == 160 || tick == 545 || tick == 625 || tick == 705;
        input.reload = tick == 256;
        input.movement.strafe = tick > 730 ? 1 : 0;
        // 1.5.0 posed hitboxes put every level shot on the head; aim the second shot at
        // the chest so the round still plays a body hit.
        if (tick >= 540 && tick <= 550) {
            input.movement.view.pitch = -.05;
        }
        round.step(input);
        audio.step(round, false);
        const auto start = mix.size();
        mix.resize(start + samples_per_tick);
        REQUIRE(audio.mixer.render(std::span(mix).subspan(start)));
    }
    REQUIRE(round.result().complete);
    const auto out = test::root / "build/validation/m4-audio";
    fs::create_directories(out);
    REQUIRE(av::audio::write_wave(out / "round.wav", mix));
    REQUIRE(av::audio::decodes(out / "round.wav"));
    nlohmann::json report{{"playback_device_open", audio.mixer.playback_device_open()},
                          {"device_peak", 0}, {"sim_hits", round.result().hits},
                          {"sim_headshots", round.result().headshots}};
    float peak = 0;
    for (float sample : mix) {
        peak = std::max(peak, std::abs(sample));
    }
    report["offline_peak"] = peak;
    constexpr std::array names{"fire", "alternate", "enemy", "equip", "reload", "body",
                               "head", "kill", "step", "land", "grid"};
    for (unsigned i = 0; i < names.size(); ++i) {
        report["events"][names[i]] = audio.played[i];
    }
    std::ofstream log(out / "round.json");
    log << report.dump(2) << '\n';
    REQUIRE(log.good());
    CHECK(audio.played[0] > 0);
    CHECK(audio.played[2] > 0);
    CHECK(audio.played[3] > 0);
    CHECK(audio.played[4] > 0);
    CHECK(audio.played[5] > 0);
    CHECK(audio.played[6] > 0);
    CHECK(audio.played[7] > 0);
    CHECK(audio.played[8] > 0);
    CHECK(peak > 0);
    std::cout << report.dump() << '\n';
}

TEST_CASE("Audio preloaded PCM survives stopped voices and a removed source file")
{
    const auto path = test::root / "build/validation/preload.wav";
    fs::create_directories(path.parent_path());
    std::vector<float> tone(Mixer::sample_rate * Mixer::channels / 10, .25f);
    REQUIRE(av::audio::write_wave(path, tone));
    Mixer mixer;
    REQUIRE(mixer.preload(path));
    REQUIRE(mixer.preload(path));
    fs::remove(path);
    for (int i = 0; i < 3; ++i) {
        REQUIRE(mixer.play(path));
        std::array<float, 1024> samples{};
        REQUIRE(mixer.render(samples));
        CHECK(std::ranges::any_of(samples, [](float value) { return std::abs(value) > .01f; }));
        mixer.stop();
    }
}

TEST_CASE("Audio mixer pans positions and applies master volume offline")
{
    if (!have_upstream()) {
        return;
    }
    const av::audio::Bank bank(test::root);
    const auto sound = bank.resolve("aim-audio/default-weapons/vandal.ogg");
    REQUIRE(sound);
    const auto energy = [&](float position, float volume) {
        Mixer mixer;
        REQUIRE_FALSE(mixer.playback_device_open());
        mixer.volume(volume);
        mixer.listener({}, {0, 0, -1});
        REQUIRE(mixer.play(*sound, 1, 1, glm::vec3(position, 0, 0)));
        std::vector<float> samples(Mixer::sample_rate * Mixer::channels);
        REQUIRE(mixer.render(samples));
        std::array<double, 2> channels{};
        for (std::size_t i = 0; i < samples.size(); ++i) {
            channels[i % 2] += std::abs(samples[i]);
        }
        return channels;
    };
    const auto left = energy(-6, 1);
    const auto right = energy(6, 1);
    CHECK(left[0] > left[1]);
    CHECK(right[1] > right[0]);
    const auto muted = energy(6, 0);
    CHECK(muted[0] == 0);
    CHECK(muted[1] == 0);
}

TEST_CASE("Local player bus is six dB below effects and follows volume settings")
{
    const auto path = test::root / "build/validation/local-bus.wav";
    fs::create_directories(path.parent_path());
    const std::vector<float> tone(Mixer::sample_rate * Mixer::channels / 2, .25f);
    REQUIRE(av::audio::write_wave(path, tone));
    const auto peak = [&](av::audio::VoiceGroup group, float effects, float master) {
        Mixer mixer;
        mixer.volume(master);
        mixer.channel_gains(effects, 1);
        REQUIRE(mixer.play(path, 1, 1, {}, group));
        std::array<float, 2048> samples{};
        REQUIRE(mixer.render(samples));
        float result = 0;
        for (const auto sample : samples) result = std::max(result, std::abs(sample));
        return result;
    };
    const auto world = peak(av::audio::VoiceGroup::general, 1, 1);
    const auto local = peak(av::audio::VoiceGroup::local_player, 1, 1);
    REQUIRE(world > 0);
    std::cout << "Local bus peaks: world=" << world << " local=" << local
              << " ratio=" << local / world << '\n';
    CHECK(local / world == doctest::Approx(.501187f).epsilon(.01));
    CHECK(peak(av::audio::VoiceGroup::action, 1, 1) / world ==
          doctest::Approx(.501187f).epsilon(.01));
    CHECK(peak(av::audio::VoiceGroup::local_player, .5f, .5f) / local ==
          doctest::Approx(.25f).epsilon(.01));
}

TEST_CASE("Audio session applies both sliders before ambience and during playback")
{
    const auto path = test::root / "build/validation/session-volume.wav";
    fs::create_directories(path.parent_path());
    const std::vector<float> tone(Mixer::sample_rate * Mixer::channels / 2, .25f);
    REQUIRE(av::audio::write_wave(path, tone));
    aimval::DrillAudio audio(test::root, false);
    audio.set_volume(.5f, .5f);
    REQUIRE(audio.mixer.play(path, 1, 1, {}, av::audio::VoiceGroup::ambience));
    const auto peak = [&] {
        std::array<float, 2048> samples{};
        REQUIRE(audio.mixer.render(samples));
        return *std::ranges::max_element(samples);
    };
    CHECK(peak() == doctest::Approx(.0625f));
    audio.set_volume(1, .5f);
    CHECK(peak() == doctest::Approx(.125f));
    audio.set_volume(1, .25f);
    CHECK(peak() == doctest::Approx(.0625f));
    audio.mixer.stop();
    fs::remove(path);
}

TEST_CASE("Positioned footstep mixer pans and fades to silence at the configured range")
{
    if (!have_upstream()) return;
    using av::audio::Cue;
    const auto energy = [&](glm::vec3 position) {
        aimval::DrillAudio audio(test::root, false);
        audio.listen({});
        const auto bed = audio.bank().resolve("aim-audio/default-weapons/vandal.ogg");
        REQUIRE(bed);
        REQUIRE(audio.mixer.play(*bed, 0, 1, {}, av::audio::VoiceGroup::ambience, 0, true));
        audio.positioned(Cue::step, "", Vec3(position.x, position.y, position.z));
        std::vector<float> samples(Mixer::sample_rate * Mixer::channels);
        REQUIRE(audio.mixer.render(samples));
        std::array<double, 2> channels{};
        for (std::size_t i = 0; i < samples.size(); ++i) channels[i % 2] += std::abs(samples[i]);
        return channels;
    };
    const auto config = av::read_json(test::root / "data/audio/duel-cues.json");
    const auto range = config.at("spatial").at("range_m").at("step").get<float>();
    const auto left = energy({-range / 4, 0, 0});
    const auto right = energy({range / 4, 0, 0});
    const auto farther = energy({range / 2, 0, 0});
    CHECK(left[0] > left[1]);
    CHECK(right[1] > right[0]);
    // step-falloff-v1: step gain is (1 - d / range) ^ 3, so half range is (2/3)^3 of quarter range.
    CHECK(farther[1] == doctest::Approx(right[1] * 8 / 27));
    CHECK(energy({range, 0, 0}) == std::array<double, 2>{});

    const av::audio::Bank bank(test::root);
    CHECK(bank.spatial_mix(Cue::step, {}, {0, 3, -6}, false).pitch > 1);
    CHECK(bank.spatial_mix(Cue::step, {}, {0, -3, -6}, false).pitch < 1);
    CHECK(bank.spatial_mix(Cue::equip, {}, {0, 0, -1}, false).gain == 0);
    CHECK(bank.spatial_mix(Cue::enemy, {}, {0, 0, -60}, false, "phantom").gain == 0);
    CHECK(bank.spatial_mix(Cue::enemy, {}, {0, 0, -60}, false, "vandal").gain > 0);
    const auto drill = bank.spatial_mix(Cue::enemy, {}, {0, 0, -112}, false, "phantom", true);
    CHECK(drill.gain == doctest::Approx(1.f / 9.f));
    CHECK(drill.pitch == 1.f);
}

TEST_CASE("Map ambience matches extracted clips and stays outside gameplay voices")
{
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() /
        ("aimval-map-ambience-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto wave = root / "assets-local/media/ambience/test-map/0001_Test_Bed_Loop (SFX).wav";
    fs::create_directories(wave.parent_path());
    fs::create_directories(root / "data");
    std::vector<float> tone(Mixer::sample_rate * Mixer::channels / 20, .2f);
    REQUIRE(av::audio::write_wave(wave, tone));
    {
        std::ofstream manifest(root / "data/map-ambience.json");
        manifest << R"({"maps":{"test-map":{"clips":[{"path":"media/ambience/test-map/0001_Test_Bed_Loop (SFX).wav"}],"emitters":[{"event":"Play_Test_Bed_Loop","mode":"2d","loop":true,"kind":"unknown"},{"event":"Play_Test_Bed_Loop","mode":"2d","loop":true,"kind":"unknown"},{"event":"Play_Test_Bed_Loop","mode":"3d","loop":true,"kind":"positional_loop","position":{"x":0,"y":0,"z":0}}]}}})";
    }

    {
        AssetsOverride override(root / "assets-local");
        av::audio::Bank bank(root);
        Mixer mixer;
        mixer.listener({}, {0, 0, -1});
        CHECK(bank.play_ambience(mixer, "missing-map") == 0);
        CHECK(bank.play_ambience(mixer, "test-map") == 2);
        for (int i = 0; i < 80; ++i) {
            REQUIRE(mixer.play(wave));
        }
        std::vector<float> samples(Mixer::sample_rate * Mixer::channels / 5);
        REQUIRE(mixer.render(samples));
        CHECK(std::ranges::any_of(samples, [](float sample) { return std::abs(sample) > .001f; }));
        mixer.stop(av::audio::VoiceGroup::ambience);
        samples.assign(Mixer::sample_rate * Mixer::channels / 5, 0);
        REQUIRE(mixer.render(samples));
        CHECK(std::ranges::none_of(samples, [](float sample) { return std::abs(sample) > .001f; }));
    }
    fs::remove_all(root);
}

TEST_CASE("Map ambience manifest starts extracted clips for every map")
{
    auto root = test::root;
    auto manifest_path = root / "data/map-ambience.json";
    if (!fs::is_regular_file(manifest_path)) {
        root /= "build/dev/apps/client";
        manifest_path = root / "data/map-ambience.json";
    }
    if (!fs::is_regular_file(manifest_path)) {
        MESSAGE("Skipping map ambience check: manifest unavailable");
        return;
    }

    const auto manifest = av::read_json(manifest_path);
    av::audio::Bank bank(root);
    bool have_assets = false;
    for (const auto& [map, entry] : manifest.at("maps").items()) {
        for (const auto& clip : entry.at("clips")) {
            if (bank.resolve(clip.at("path").get<std::string>())) {
                have_assets = true;
                break;
            }
        }
        if (have_assets) break;
    }
    if (!have_assets) {
        MESSAGE("Skipping map ambience check: local WAVs unavailable");
        return;
    }

    Mixer mixer;
    for (auto item = manifest.at("maps").begin(); item != manifest.at("maps").end(); ++item) {
        CAPTURE(item.key());
        std::set<std::string> global_events;
        std::set<std::string> spatial_emitters;
        for (const auto& emitter : item.value().at("emitters")) {
            const auto event = emitter.at("event").get<std::string>();
            if (emitter.value("mode", std::string{}) == "3d") {
                spatial_emitters.insert(event + emitter.at("position").dump());
            } else {
                global_events.insert(event);
            }
        }
        CHECK(bank.play_ambience(mixer, item.key()) ==
              spatial_emitters.size() + global_events.size());
    }
}

TEST_CASE("Announcer manifest maps Duel events and local clips play with a separate volume")
{
    namespace fs = std::filesystem;
    const auto manifest = av::read_json(test::root / "data/audio/announcer.json");
    const auto& events = manifest.at("events");
    for (const auto* name : {"session_start", "first_scene", "lead_taken", "lead_lost", "tied",
                             "ten_left", "last_scene", "victory", "defeat", "pause", "resume"}) {
        CAPTURE(name);
        REQUIRE(events.contains(name));
    }
    for (const auto* name : {"first_scene", "victory"}) {
        CAPTURE(name);
        CHECK_FALSE(events.at(name).at("line").get<std::string>().empty());
    }
    for (const auto* name : {"session_start", "ten_left", "last_scene", "lead_taken",
                             "lead_lost", "tied", "defeat", "pause", "resume"}) {
        CAPTURE(name);
        CHECK(events.at(name).at("line").get<std::string>().empty());
    }

    const auto root = fs::temp_directory_path() / ("aimval-announcer-" + std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root / "data/audio");
    fs::create_directories(root / "assets-local/media/announcer");
    std::ofstream(root / "data/audio/announcer.json") << manifest.dump(2) << '\n';
    const std::vector<float> tone(Mixer::sample_rate * Mixer::channels / 4, .25f);
    for (const auto* name : {"first_scene", "victory"}) {
        CAPTURE(name);
        REQUIRE(av::audio::write_wave(root / "assets-local/media/announcer" /
                                          (std::string(name) + ".wav"), tone));
    }

    // Keep the temp assets layer even when the test runner sets AIMVAL_ASSETS.
    AssetsOverride override_assets(root / "assets-local");
    aimval::DrillAudio audio(root, false);
    CHECK(audio.bank().announcer_lines().size() == 11);
    REQUIRE(audio.bank().announcer_line("first_scene"));
    CHECK(audio.bank().announcer_line("first_scene")->mapped());
    REQUIRE(audio.bank().announcer_line("lead_taken"));
    CHECK_FALSE(audio.bank().announcer_line("lead_taken")->mapped());
    CHECK_FALSE(audio.announcer("lead_taken"));

    const auto peak = [&] {
        std::array<float, 4096> samples{};
        REQUIRE(audio.mixer.render(samples));
        return *std::ranges::max_element(samples);
    };
    audio.set_announcer_volume(1);
    audio.set_volume(1, 0);
    REQUIRE(audio.announcer("first_scene"));
    const auto full = peak();
    CHECK(full > .1f);
    audio.set_announcer_volume(.5f);
    const auto half = peak();
    CHECK(half == doctest::Approx(full * .5f).epsilon(.05));
    audio.set_announcer_volume(0);
    const auto muted = peak();
    CHECK(muted == doctest::Approx(0).epsilon(.001));
    fs::remove_all(root);
}

TEST_CASE("Announcer local clips decode when the player has staged them")
{
    const av::audio::Bank bank(test::root);
    unsigned decoded = 0, missing = 0;
    for (const auto& line : bank.announcer_lines()) {
        if (!line.mapped()) continue;
        const auto path = bank.resolve(line.clip);
        if (!path) {
            ++missing;
            continue;
        }
        CAPTURE(line.event);
        CHECK(av::audio::decodes(*path));
        ++decoded;
    }
    if (!decoded) {
        MESSAGE("Skipping announcer local clip check: run tools/audio/extract-announcer.ps1");
    }
    CHECK(decoded + missing == 2);
}

TEST_CASE("Measured Wwise attenuation curves and directional gunfire follow the reference")
{
    namespace fs = std::filesystem;
    const auto reference = av::read_json(test::root / "data/audio/spatial-reference.json");
    const auto& measured = reference.at("curves").at("tac_f_5250");
    CHECK(measured.at("range_m").get<float>() == doctest::Approx(52.5f));
    REQUIRE(measured.at("points").size() == 4);
    CHECK(measured.at("points")[1][0].get<float>() == doctest::Approx(2.f));
    CHECK(measured.at("points")[2][1].get<float>() == doctest::Approx(.126f));
    CHECK(reference.at("cues").at("step") == "tac_f_5250");
    CHECK(reference.at("cues").at("land") == "tac_e_4250");
    CHECK(reference.at("cues").at("jump") == "tac_d_3250");
    CHECK(reference.at("cues").at("reload") == "tac_c_2250");
    CHECK(reference.at("cues").at("equip") == "tac_a_750");

    const auto root = fs::temp_directory_path() / ("aimval-spatial-" + std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root / "data/audio");
    auto cues = av::read_json(test::root / "data/audio/duel-cues.json");
    cues["spatial"]["reference_falloff"] = true;
    cues["spatial"]["occlusion_enabled"] = true;
    cues["spatial"]["directional_gunfire"] = true;
    std::ofstream(root / "data/audio/duel-cues.json") << cues.dump(2) << '\n';
    REQUIRE(fs::copy_file(test::root / "data/audio/spatial-reference.json",
                          root / "data/audio/spatial-reference.json"));

    using av::audio::Cue;
    using av::audio::GunfireAspect;
    av::audio::Bank reference_bank(root);
    CHECK(reference_bank.spatial_mix(Cue::step, {}, {0, 0, -2}, false).gain ==
          doctest::Approx(1));
    CHECK(reference_bank.spatial_mix(Cue::step, {}, {0, 0, -50}, false).gain ==
          doctest::Approx(.126f));
    CHECK(reference_bank.spatial_mix(Cue::step, {}, {0, 0, -52.5f}, false).gain == 0);
    const auto at_ten = reference_bank.spatial_mix(Cue::step, {}, {0, 0, -10}, false).gain;
    CHECK(at_ten == doctest::Approx(1 - (10.f - 2.f) / (50.f - 2.f) * (1 - .126f)));
    CHECK(reference_bank.spatial_mix(Cue::step, {}, {0, 0, -10}, true).gain ==
          doctest::Approx(at_ten * .55f));
    CHECK(reference_bank.spatial_mix(Cue::step, {}, {0, 3, -10}, false).pitch > 1);
    CHECK(reference_bank.spatial_mix(Cue::step, {}, {0, -3, -10}, false).pitch < 1);
    CHECK(reference_bank.spatial_mix(Cue::enemy, {}, {0, 0, -10}, false, "vandal").gain ==
          doctest::Approx(1 - 10.f / 90));

    const glm::vec3 source{0, 0, -10};
    CHECK(reference_bank.gunfire_aspect({}, source, {0, 0, 1}) == GunfireAspect::toward);
    CHECK(reference_bank.gunfire_aspect({}, source, {1, 0, 0}) == GunfireAspect::beside);
    CHECK(reference_bank.gunfire_aspect({}, source, {0, 0, -1}) == GunfireAspect::away);
    const auto toward = reference_bank.spatial_mix(Cue::enemy, {}, source, false, "vandal",
                                                  false, glm::vec3{0, 0, 1}).gain;
    const auto beside = reference_bank.spatial_mix(Cue::enemy, {}, source, false, "vandal",
                                                  false, glm::vec3{1, 0, 0}).gain;
    const auto away = reference_bank.spatial_mix(Cue::enemy, {}, source, false, "vandal",
                                                false, glm::vec3{0, 0, -1}).gain;
    CHECK(toward > beside);
    CHECK(beside > away);
    CHECK(toward == doctest::Approx(1 - 10.f / 90));
    CHECK(beside == doctest::Approx(toward * .8f));
    CHECK(away == doctest::Approx(toward * .62f));
    const auto suppressed_toward = reference_bank.spatial_mix(Cue::enemy, {}, source, false,
                                                              "phantom", false,
                                                              glm::vec3{0, 0, 1}).gain;
    const auto suppressed_beside = reference_bank.spatial_mix(Cue::enemy, {}, source, false,
                                                              "phantom", false,
                                                              glm::vec3{1, 0, 0}).gain;
    CHECK(suppressed_beside == doctest::Approx(suppressed_toward * .8f * .8f));

    av::audio::Bank legacy(test::root);
    CHECK(legacy.spatial_mix(Cue::step, {}, {0, 0, -10}, false).gain ==
          doctest::Approx(std::pow(1 - 10.f / 52.5f, 3.f)));
    CHECK(legacy.spatial_mix(Cue::enemy, {}, source, false, "vandal", false,
                             glm::vec3{0, 0, 1}).gain == doctest::Approx(1 - 10.f / 90));
    fs::remove_all(root);
}

TEST_CASE("Audio bank plays Warden and Bandit fire variants offline")
{
    if (!have_upstream()) {
        return;
    }
    av::audio::Bank bank(test::root);
    for (const auto* weapon : {"warden", "bandit"}) {
        CAPTURE(weapon);
        Mixer mixer;
        REQUIRE_FALSE(mixer.playback_device_open());
        mixer.volume(1);
        for (int shot = 0; shot < 5; ++shot) {
            REQUIRE(bank.play(mixer, av::audio::Cue::fire, weapon, "", 0));
        }
        std::array<float, 4096> samples{};
        REQUIRE(mixer.render(samples));
        CHECK(std::ranges::any_of(samples, [](float sample) { return std::abs(sample) > .01f; }));
    }
}

TEST_CASE("Naru Kami melee audio selects melee-naru-kami pack and kunai variants by event form")
{
    using av::audio::Bank;
    using av::melee::NaruForm;

    for (const char* skin : {"naru-kami", "naru-kami-purple", "naru-kami-white", "naru-kami-black"}) {
        CHECK(Bank::melee_pack(skin) == "melee-naru-kami");
    }
    CHECK(Bank::melee_pack("default") == "melee-tactical");
    CHECK(Bank::melee_pack("kuronami") == "melee-kuronami");
    CHECK(Bank::melee_pack("vct-2026-sigil-green") == "melee-vct-2026");

    // Katana form vs Kunai form vs Transform picks per app/fan-audio.js:56-60.
    CHECK(Bank::melee_action_name("melee-naru-kami", false, true, false, 0, NaruForm::katana, 4) ==
          "inspect");
    CHECK(Bank::melee_action_name("melee-naru-kami", false, true, false, 0, NaruForm::kunai, 4) ==
          "kunaiInspect");
    CHECK(Bank::melee_action_name("melee-naru-kami", false, false, true, 0, NaruForm::katana, 4) ==
          "heavy");
    CHECK(Bank::melee_action_name("melee-naru-kami", false, false, true, 0, NaruForm::kunai, 4) ==
          "kunaiHeavy");
    CHECK(Bank::melee_action_name("melee-naru-kami", false, false, false, 3, NaruForm::katana, 4) ==
          "attack4");
    CHECK(Bank::melee_action_name("melee-naru-kami", false, false, false, 0, NaruForm::kunai, 4) ==
          "kunaiAttack1");
    CHECK(Bank::melee_action_name("melee-naru-kami", false, false, false, 2, NaruForm::kunai, 4) ==
          "kunaiAttack3");
    CHECK(Bank::melee_action_name("melee-naru-kami", false, false, false, 3, NaruForm::kunai, 4) ==
          "kunaiAttack1");
    CHECK(Bank::melee_action_name("melee-naru-kami", true, true, false, 0, NaruForm::kunai, 4) ==
          "toKunai");
    CHECK(Bank::melee_action_name("melee-naru-kami", true, true, false, 0, NaruForm::katana, 4) ==
          "toKatana");

    const Bank bank(test::root);
    const auto have_naru_audio = bank.resolve("media/melee-naru-kami/equip.wav").has_value();

    aimval::DrillAudio audio(test::root, false);
    audio.preload("melee", "naru-kami-white");
    audio.mixer.volume(1);

    WeaponDefinition melee_def;
    melee_def.id = "melee";
    melee_def.canFire = false;
    melee_def.runSpeed = 6.75;
    PlayerState player;
    player.grounded = true;
    MovementPose pose;
    pose.eye = {0, 1.6, 0};
    WeaponState state;

    // Equip plays media/melee-naru-kami/equip.wav.
    state.tick = 1;
    audio.step(player, pose, melee_def, state, 0, false, 1);
    CHECK(audio.requested[static_cast<unsigned>(av::audio::Cue::equip)] == 1);
    if (have_naru_audio) {
        CHECK(audio.played[static_cast<unsigned>(av::audio::Cue::equip)] == 1);
    }

    auto step_melee = [&](std::int64_t tick, bool transform, bool inspect, bool heavy,
                          unsigned combo, NaruForm form, NaruForm from = NaruForm::katana) {
        state.tick = tick;
        state.melee.tick = tick;
        state.melee.transform = transform;
        state.melee.inspect = inspect;
        state.melee.heavy = heavy;
        state.melee.combo = combo;
        state.melee.form = form;
        state.melee.from = from;
        audio.step(player, pose, melee_def, state, 0, false, 1);
        // Stepping the same tick again must not retrigger.
        audio.step(player, pose, melee_def, state, 0, false, 1);
    };

    step_melee(10, false, true, false, 0, NaruForm::katana);
    step_melee(20, false, false, false, 0, NaruForm::katana);
    step_melee(30, false, false, false, 3, NaruForm::katana);
    step_melee(40, false, false, true, 0, NaruForm::katana);
    step_melee(50, true, true, false, 0, NaruForm::kunai, NaruForm::katana);
    step_melee(60, false, true, false, 0, NaruForm::kunai);
    step_melee(70, false, false, false, 0, NaruForm::kunai);
    step_melee(80, false, false, false, 2, NaruForm::kunai);
    step_melee(90, false, false, true, 0, NaruForm::kunai);
    step_melee(100, true, true, false, 0, NaruForm::katana, NaruForm::kunai);

    // Stale event (>= 0.15 s old) is suppressed.
    state.tick = 200;
    state.melee.tick = 170;
    state.melee.transform = false;
    state.melee.inspect = true;
    state.melee.form = NaruForm::kunai;
    audio.step(player, pose, melee_def, state, 0, false, 1);

    const std::array expected_clips{
        "media/melee-naru-kami/inspect.wav",
        "media/melee-naru-kami/attack1.wav",
        "media/melee-naru-kami/attack4.wav",
        "media/melee-naru-kami/heavy.wav",
        "media/melee-naru-kami/toKunai.wav",
        "media/melee-naru-kami/kunaiInspect.wav",
        "media/melee-naru-kami/kunaiAttack1.wav",
        "media/melee-naru-kami/kunaiAttack3.wav",
        "media/melee-naru-kami/kunaiHeavy.wav",
        "media/melee-naru-kami/toKatana.wav",
    };
    for (const char* clip : expected_clips) {
        CAPTURE(clip);
        CHECK(audio.melee_requested[clip] == 1);
    }
    CHECK(audio.melee_requested.size() == expected_clips.size());

    if (have_naru_audio) {
        CHECK(audio.melee_played == audio.melee_requested);
        for (const char* clip : expected_clips) {
            const auto path = bank.resolve(clip);
            REQUIRE(path);
            CHECK(av::audio::decodes(*path));
        }
        std::vector<float> samples(av::audio::Mixer::sample_rate * av::audio::Mixer::channels / 2);
        REQUIRE(audio.mixer.render(samples));
        CHECK(std::ranges::any_of(samples, [](float sample) { return std::abs(sample) > .005f; }));
    }
}

TEST_CASE("Remaining melee sound sets resolve every action and wrap the attack combo")
{
    using av::audio::Bank;
    using av::melee::NaruForm;

    struct Set {
        const char* pack;
        const char* skin;
        unsigned attacks;
        bool inspect;
    };
    const std::array<Set, 11> sets{{
        {"melee-tactical", "default", 4, false},
        {"melee-prime-axe", "prime-axe", 4, false},
        {"melee-soulstrife", "soulstrife", 4, true},
        {"melee-kuronami", "kuronami", 4, true},
        {"melee-prime-kunai", "prime-kunai-v1", 4, true},
        {"melee-xenohunter", "xenohunter-knife", 4, true},
        {"melee-champions-2024", "champions-2024-blade", 4, true},
        {"melee-champions-2024", "champions-2024-jade-sword", 4, true},
        {"melee-champions-2021", "champions-2021-karambit-mvp", 4, true},
        {"melee-vct-2025", "vct-2025-karambit-blue", 4, true},
        {"melee-vct-2026", "vct-2026-sigil-green", 5, true},
    }};

    const Bank bank(test::root);

    for (const auto& set : sets) {
        CAPTURE(set.pack);

        // Pure mapping and combo wrapping never touch the disk.
        CHECK(Bank::melee_pack(set.skin) == set.pack);
        for (unsigned combo = 0; combo <= set.attacks + 1; ++combo) {
            CAPTURE(combo);
            const auto expected = "attack" + std::to_string(combo % set.attacks + 1);
            CHECK(Bank::melee_action_name(set.pack, false, false, false, combo,
                                          NaruForm::katana, set.attacks) == expected);
        }

        // File-backed checks need the melee media layer (.upstream or the imported content).
        if (!bank.resolve("media/" + std::string(set.pack) + "/equip.wav")) {
            continue;
        }

        // Attack count follows the actions.json file, not a hard-coded list.
        CHECK(bank.melee_attack_count(set.pack) == set.attacks);

        const auto clips = bank.melee_clip_names(set.pack);
        REQUIRE_FALSE(clips.empty());
        CHECK(std::ranges::find(clips, std::string("equip")) != clips.end());
        CHECK(std::ranges::find(clips, std::string("heavy")) != clips.end());
        if (set.inspect) {
            CHECK(std::ranges::find(clips, std::string("inspect")) != clips.end());
        }
        for (unsigned i = 1; i <= set.attacks; ++i) {
            CAPTURE(i);
            CHECK(std::ranges::find(clips, "attack" + std::to_string(i)) != clips.end());
        }
        for (const auto& name : clips) {
            CAPTURE(name);
            const auto path = bank.resolve("media/" + std::string(set.pack) + "/" + name + ".wav");
            REQUIRE(path);
            CHECK(av::audio::decodes(*path));
        }
    }
}

TEST_CASE("Champions 2024 Jade Sword melee audio plays equip, light swings, heavy and inspect")
{
    using av::audio::Bank;
    CHECK(Bank::melee_pack("champions-2024-jade-sword") == "melee-champions-2024");

    const Bank bank(test::root);
    const bool have_champions_audio = bank.resolve("media/melee-champions-2024/equip.wav").has_value();

    aimval::DrillAudio audio(test::root, false);
    audio.preload("melee", "champions-2024-jade-sword");
    audio.mixer.volume(1);

    WeaponDefinition melee_def;
    melee_def.id = "melee";
    melee_def.canFire = false;
    melee_def.runSpeed = 6.75;
    PlayerState player;
    player.grounded = true;
    MovementPose pose;
    pose.eye = {0, 1.6, 0};
    WeaponState state;

    state.tick = 1;
    audio.step(player, pose, melee_def, state, 0, false, 1);
    CHECK(audio.requested[static_cast<unsigned>(av::audio::Cue::equip)] == 1);
    if (have_champions_audio) {
        CHECK(audio.played[static_cast<unsigned>(av::audio::Cue::equip)] == 1);
    }

    auto step_melee = [&](std::int64_t tick, bool inspect, bool heavy, unsigned combo) {
        state.tick = tick;
        state.melee.tick = tick;
        state.melee.transform = false;
        state.melee.inspect = inspect;
        state.melee.heavy = heavy;
        state.melee.combo = combo;
        audio.step(player, pose, melee_def, state, 0, false, 1);
        audio.step(player, pose, melee_def, state, 0, false, 1);
    };

    step_melee(10, false, false, 0);
    step_melee(20, false, false, 1);
    step_melee(30, false, true, 0);
    step_melee(40, true, false, 0);

    const std::array expected_clips{
        "media/melee-champions-2024/attack1.wav",
        "media/melee-champions-2024/attack2.wav",
        "media/melee-champions-2024/heavy.wav",
        "media/melee-champions-2024/inspect.wav",
    };
    for (const char* clip : expected_clips) {
        CAPTURE(clip);
        CHECK(audio.melee_requested[clip] == 1);
    }
    CHECK(audio.melee_requested.size() == expected_clips.size());

    if (have_champions_audio) {
        CHECK(audio.melee_played == audio.melee_requested);
        for (const char* clip : expected_clips) {
            const auto path = bank.resolve(clip);
            REQUIRE(path);
            CHECK(av::audio::decodes(*path));
        }
        std::vector<float> samples(av::audio::Mixer::sample_rate * av::audio::Mixer::channels / 2);
        REQUIRE(audio.mixer.render(samples));
        CHECK(std::ranges::any_of(samples, [](float sample) { return std::abs(sample) > .005f; }));
    }
}

TEST_CASE("Gun skins resolve fire variants and kill sequences 1..5")
{
    if (!fs::is_directory(test::root / "assets-local/content/audio/media")) {
        return;
    }
    AssetsOverride assets(test::root / "assets-local");
    av::audio::Bank bank(test::root);
    struct Case {
        const char* weapon;
        const char* skin;
        int fire_shots;
    };
    constexpr Case cases[] = {
        {"vandal", "rgx-vandal-yellow", 1},
        {"vandal", "gaia-vandal-blue", 1},
        {"vandal", "champions-vandal", 1},
        {"vandal", "champions-vandal-mvp", 1},
        {"vandal", "primordium-vandal", 1},
        {"vandal", "kuronami-vandal-white", 5},
        {"vandal", "kuronami-vandal-purple", 5},
        {"vandal", "prime-vandal", 5},
        {"vandal", "prime-vandal-orange", 5},
        {"vandal", "singularity-vandal", 5},
        {"vandal", "rogue-vandal", 5},
        {"vandal", "rogue-vandal-white", 5},
        {"vandal", "evori-vandal-pink", 5},
        {"vandal", "solarstride-vandal", 5},
        {"vandal", "solarstride-vandal-gold", 5},
        {"vandal", "prelude-vandal", 5},
        {"vandal", "vct-2025-vandal", 5},
        {"phantom", "blastx-phantom", 1},
        {"phantom", "recon-phantom", 1},
        {"phantom", "recon-phantom-red", 1},
        {"phantom", "helix-phantom-purple", 1},
        {"phantom", "oni-phantom", 1},
        {"phantom", "mystbloom-phantom", 5},
        {"phantom", "mystbloom-phantom-blue", 5},
        {"ghost", "phaseguard-ghost", 5},
        {"sheriff", "arcane-sheriff", 1},
        {"sheriff", "singularity-sheriff", 1},
        {"sheriff", "kuronami-sheriff-white", 5},
        {"sheriff", "kuronami-sheriff-black-red", 5},
        {"operator", "rogue-operator", 1},
        {"guardian", "prime-guardian", 1},
    };
    for (const auto& entry : cases) {
        const std::string_view weapon = entry.weapon;
        const std::string_view skin = entry.skin;
        CAPTURE(weapon);
        CAPTURE(skin);
        Mixer mixer;
        mixer.volume(1);
        for (int shot = 0; shot < entry.fire_shots; ++shot) {
            CHECK(bank.play(mixer, av::audio::Cue::fire, weapon, skin, 0));
        }
        for (unsigned stage = 1; stage <= 5; ++stage) {
            CAPTURE(stage);
            CHECK(bank.play(mixer, av::audio::Cue::kill, weapon, skin, stage));
        }
    }
}

TEST_CASE("Optional stock audio uses actual variants, aspect and action clocks without a fallback layer")
{
    using av::audio::Bank;
    using av::audio::Cue;
    using av::audio::GunfireAspect;
    using av::audio::StockCueContext;
    using av::audio::VoiceGroup;
    const auto root = fs::temp_directory_path() /
        ("aimval-stock-audio-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    // Keep an installed stock bank from shadowing the synthetic clips below.
    struct FixtureLayers {
        AssetsOverride assets;
        std::wstring old = _wgetenv(L"AIMVAL_PACK_ROOT") ? _wgetenv(L"AIMVAL_PACK_ROOT") : L"";
        explicit FixtureLayers(const fs::path& path) : assets(path) { _wputenv_s(L"AIMVAL_PACK_ROOT", L""); }
        ~FixtureLayers() { _wputenv_s(L"AIMVAL_PACK_ROOT", old.c_str()); }
    };
    std::optional<FixtureLayers> layers(std::in_place, root / "assets-local");
    const auto dir = root / "assets-local/content/audio/stock-s0";
    fs::create_directories(dir / "clips");
    fs::create_directories(root / "data/audio");
    REQUIRE(fs::copy_file(test::root / "data/audio/duel-cues.json", root / "data/audio/duel-cues.json"));
    REQUIRE(fs::copy_file(test::root / "data/audio/spatial-reference.json", root / "data/audio/spatial-reference.json"));
    const auto clip = [&](const char* name, float gain, unsigned delay = 0u) {
        const auto file = std::string(name) + ".wav";
        std::vector<float> samples(Mixer::sample_rate * Mixer::channels / 20, .25f);
        REQUIRE(av::audio::write_wave(dir / "clips" / file, samples));
        return nlohmann::json{{"path", "stock-s0/clips/" + file}, {"gain", gain}, {"delay_ms", delay}};
    };
    const auto row = [](const nlohmann::json& item) { return nlohmann::json::array({item}); };
    const auto timeline = [&](const nlohmann::json& item) { return nlohmann::json::array({row(item)}); };
    const auto fire = timeline(clip("fire", .5f));
    const auto alternate = timeline(clip("alt", .3f));
    const auto last = timeline(clip("last", .7f));
    const auto equip = timeline(clip("equip", .4f, 20));
    const auto initial = timeline(clip("materialize", .6f, 400));
    const auto inspect = timeline(clip("inspect", .3f, 20));
    const auto reload = nlohmann::json::array({row(clip("reload-start", .5f, 0)),
                                              row(clip("reload-middle", .5f, 400))});
    const auto reload_empty = timeline(clip("reload-empty", .7f, 1000));
    const auto shell = timeline(clip("shell", .5f, 200));
    const auto toward = timeline(clip("toward", .6f));
    const auto side = timeline(clip("side", .5f));
    const auto away = timeline(clip("away", .2f));
    const auto enemy = nlohmann::json{{"toward", toward}, {"beside", side}, {"away", away}};
    nlohmann::json weapons = nlohmann::json::object();
    for (const auto* id : {"vandal", "phantom", "classic", "ghost", "sheriff", "guardian",
                          "operator", "warden", "bulldog", "spectre", "stinger", "bandit", "marshal",
                          "outlaw", "ares", "odin", "bucky", "judge", "frenzy", "shorty", "headhunter",
                          "tourdeforce"}) {
        weapons[id] = {{"fire", fire}, {"alternate", alternate}, {"fire_last", last},
                       {"equip", equip}, {"inspect", inspect}, {"reload", reload}, {"reload_ms", 1000},
                       {"enemy", enemy}, {"enemy_equip", equip}, {"enemy_reload", reload},
                       {"reload_empty", reload_empty}, {"reload_empty_ms", 2000},
                       {"reload_1", shell}};
    }
    weapons["tourdeforce"]["equip_initial"] = initial;
    // Marshal's authored closing movement and Foley continue beyond ammo readiness.
    for (unsigned rounds = 1; rounds <= 5; ++rounds)
        weapons["marshal"]["reload_" + std::to_string(rounds)] = nlohmann::json::array({
            row(clip("marshal-start", .5f, 0)),
            row(clip(("marshal-tail-" + std::to_string(rounds)).c_str(), .5f, rounds * 500 + 200))
        });
    // A missing second event must reject the whole cue and preserve the ordinary bank.
    weapons["vandal"]["enemy_reload"][1][0]["path"] = "stock-s0/clips/absent.wav";
    std::ofstream(dir / "manifest.json") << nlohmann::json{{"version", 1}, {"weapons", weapons}};
    // The local S0 profile must not displace a skin's actual authored sound.
    const std::vector<float> legacy_tone(Mixer::sample_rate * Mixer::channels / 20, .1f);
    fs::create_directories(dir.parent_path() / "media/prime-vandal");
    for (unsigned i = 1; i <= 5; ++i) REQUIRE(av::audio::write_wave(
        dir.parent_path() / "media/prime-vandal" / ("fire" + std::to_string(i) + ".wav"), legacy_tone));
    fs::create_directories(dir.parent_path() / "media/prime-guardian");
    REQUIRE(av::audio::write_wave(dir.parent_path() / "media/prime-guardian/reload.wav", legacy_tone));
    // A clip may be overridden without overriding the manifest. The flat index must retain
    // FileLayers ordering and ordinary case-insensitive lookup for unexpectedly cased names.
    const auto overlay = root / "data/overrides/stock-s0/clips";
    fs::create_directories(overlay);
    const std::vector<float> overlay_tone(Mixer::sample_rate * Mixer::channels / 20, .2f);
    REQUIRE(av::audio::write_wave(overlay / "fire.wav", overlay_tone));
#ifdef _WIN32
    REQUIRE(av::audio::write_wave(overlay / "ALT.WAV", overlay_tone));
#endif
    Bank bank(root);
    CHECK(bank.resolve("stock-s0/clips/fire.wav") == overlay / "fire.wav");
    Mixer mixer(false);
    mixer.volume(1);
    bank.set_kill_volume(1);
    for (const auto& [weapon, entry] : weapons.items()) {
        for (const auto cue : {Cue::fire, Cue::alternate, Cue::equip, Cue::reload, Cue::inspect}) {
            bool stock = false;
            CHECK(bank.play(mixer, cue, weapon, "default", 1, {}, {}, true, false, {}, &stock));
            CAPTURE(weapon);
            CAPTURE(static_cast<unsigned>(cue));
            CHECK(stock);
        }
    }
    CHECK(bank.spatial_mix(Cue::equip, {}, {0, 0, -2}, false, "classic").gain == doctest::Approx(1));
    CHECK(bank.spatial_mix(Cue::equip, {}, {0, 0, -8}, false, "classic").gain == 0);
    CHECK(bank.spatial_mix(Cue::equip, {}, {0, 0, -2}, false, "melee").gain == 0);
    const auto shoot = [&](Cue cue, StockCueContext ctx, std::optional<glm::vec3> position = {}) {
        bool stock = false;
        mixer.stop();
        CHECK(bank.play(mixer, cue, "classic", "default", 1, position, {}, false, false, ctx, &stock));
        CHECK(stock);
        std::array<float, 4096> samples{};
        REQUIRE(mixer.render(samples));
        float peak = 0;
        for (float v : samples) peak = std::max(peak, std::abs(v));
        return peak;
    };
    CHECK(shoot(Cue::fire, {.last_shot = true}) > shoot(Cue::fire, {}));
    CHECK(shoot(Cue::fire, {}) > shoot(Cue::alternate, {}));
    CHECK(shoot(Cue::fire, {}) == doctest::Approx(.2f * .5f * .501187f * 1.4f).epsilon(.02));
#ifdef _WIN32
    CHECK(shoot(Cue::alternate, {}) == doctest::Approx(.2f * .3f * .501187f * 1.4f).epsilon(.02));
#endif
    CHECK(shoot(Cue::enemy, {.aspect = GunfireAspect::toward}, glm::vec3{0, 0, -1}) >
          shoot(Cue::enemy, {.aspect = GunfireAspect::away}, glm::vec3{0, 0, -1}));
    // One world bus controls own and enemy shots equally, not a local-fire-specific gain.
    const auto world_levels = [&](float gain) {
        mixer.channel_gains(gain, 1);
        return std::pair{shoot(Cue::fire, {}),
                         shoot(Cue::enemy, {.aspect = GunfireAspect::toward}, glm::vec3{0,0,-1})};
    };
    const auto full = world_levels(1);
    const auto half = world_levels(.5f);
    const auto muted = world_levels(0);
    CHECK(half.first == doctest::Approx(full.first * .5f).epsilon(.02));
    CHECK(half.second == doctest::Approx(full.second * .5f).epsilon(.02));
    CHECK(muted.first == 0);
    CHECK(muted.second == 0);
    mixer.channel_gains(1, 1);

    const auto block = [&](unsigned duration_ms) {
        // The device pulls short callback blocks, so advance offline time the same way.
        std::array<float, Mixer::sample_rate * Mixer::channels / 100> samples{};
        bool heard = false;
        for (unsigned ms = 0; ms < duration_ms; ms += 10) {
            REQUIRE(mixer.render(samples));
            heard |= std::ranges::any_of(samples, [](float v) { return std::abs(v) > .005f; });
        }
        return heard;
    };
    mixer.stop();
    REQUIRE(bank.play(mixer, Cue::equip, "tourdeforce", "", 1, {}, {}, false, false,
                      {.equip_initial = true}));
    CHECK_FALSE(block(250));
    CHECK(block(250));
    mixer.stop();
    REQUIRE(bank.play(mixer, Cue::equip, "tourdeforce", "", 1, {}, {}, false, false));
    CHECK(block(120)); // later draws use ordinary equipment cue, not materialization
    CHECK_FALSE(block(500));
    mixer.stop();
    REQUIRE(bank.play(mixer, Cue::reload, "classic", "", 1, {}, {}, false, false, {.reload_ms = 2000}));
    CHECK(block(120)); // start
    CHECK_FALSE(block(550)); // authored 400 ms event scaled to 800 ms
    CHECK(block(240)); // second event
    mixer.stop();
    REQUIRE(bank.play(mixer, Cue::reload, "outlaw", "", 1, {}, {}, false, false,
                      {.reload_empty = true, .reload_ms = 2000}));
    CHECK_FALSE(block(500));
    CHECK(block(600));
    mixer.stop();
    REQUIRE(bank.play(mixer, Cue::reload, "bucky", "", 1, {}, {}, false, false,
                      {.reload_rounds = 1, .reload_ms = 500}));
    CHECK_FALSE(block(100));
    mixer.stop(VoiceGroup::action); // canceled reload must not play future event
    CHECK_FALSE(block(400));
    mixer.stop();
    REQUIRE(bank.play(mixer, Cue::reload, "classic", "", 1, {}, {}, false, false, {.reload_ms = 1000}));
    CHECK(block(100));
    mixer.pause_reload();
    CHECK_FALSE(block(500)); // remaining delay is preserved
    mixer.resume_reload();
    CHECK_FALSE(block(200));
    CHECK(block(200));
    mixer.stop();
    bool stock = true;
    CHECK_FALSE(bank.play(mixer, Cue::reload, "vandal", "", 1, glm::vec3{0,0,-1}, {},
                          true, false, {}, &stock));
    CHECK_FALSE(stock);
    CHECK(bank.play(mixer, Cue::reload, "vandal", "", 1, glm::vec3{0,0,-1}, {},
                    true, true, {}, &stock)); // legacy fallback still available
    CHECK_FALSE(stock);
    CHECK(bank.play(mixer, Cue::fire, "vandal", "prime-vandal", 1, {}, {},
                    true, false, {}, &stock));
    CHECK_FALSE(stock); // preserve actual known skin audio
    CHECK(bank.play(mixer, Cue::fire, "vandal", "default-vandal", 1, {}, {},
                    true, false, {}, &stock));
    CHECK(stock); // own stock cue wins over default fallback
    // Remote Foley ownership: starting or canceling one actor's delayed sequence must not
    // interrupt the other actor's already scheduled closing sounds.
    std::vector<std::uint64_t> actor_a, actor_b;
    const auto remote_reload = [&](std::vector<std::uint64_t>& voices, glm::vec3 source) {
        REQUIRE(bank.play(mixer, Cue::reload, "classic", "", 1, source, {}, false, false,
                          {}, nullptr, &voices));
        REQUIRE(voices.size() == 2);
    };
    remote_reload(actor_a, {-1, 0, -2});
    const auto old_a = actor_a;
    remote_reload(actor_b, {1, 0, -2});
    CHECK(mixer.voice_active(old_a[1]));
    CHECK(mixer.voice_active(actor_b[1]));
    remote_reload(actor_a, {-1, 0, -2});
    CHECK_FALSE(mixer.voice_active(old_a[1])); // same actor restart
    CHECK(mixer.voice_active(actor_b[1]));
    for (const auto id : actor_a) mixer.stop_voice(id); // death or shot interrupts its own reload
    CHECK_FALSE(mixer.voice_active(actor_a[1]));
    CHECK(mixer.voice_active(actor_b[1]));
    mixer.stop(VoiceGroup::remote_action); // scene reset still clears both
    CHECK_FALSE(mixer.voice_active(actor_b[1]));
    // Use the real dispatcher, rather than calling Mixer::stop manually: ADS cuts the draw
    // pose on its first positive simulation tick and an accepted inspect starts a new pose.
    // Every delayed materialization event must be canceled, not only the most recent voice.
    const auto verify_equip_cuts = [](const fs::path& audio_root, std::size_t rows) {
        aimval::DrillAudio audio(audio_root, false);
        PlayerState player{};
        MovementPose pose{};
        WeaponDefinition weapon{};
        weapon.id = "tourdeforce";
        weapon.runSpeed = 5.4;
        WeaponState gun{};
        const auto initial = [&](unsigned count) {
            audio.reset_equip();
            gun.adsAmount = 0;
            gun.zoomLevel = 0;
            const auto before = audio.mixer.last_voice();
            audio.step(player, pose, weapon, gun, 0, false, count, false, false, false, true);
            const auto after = audio.mixer.last_voice();
            REQUIRE(after - before == rows);
            for (auto id = before + 1; id <= after; ++id) CHECK(audio.mixer.voice_active(id));
            return std::pair{before + 1, after};
        };
        auto [first, last] = initial(1);
        gun.adsAmount = .01;
        gun.zoomLevel = 1;
        audio.step(player, pose, weapon, gun, 0, false, 1, false, false, false, true);
        for (auto id = first; id <= last; ++id) CHECK_FALSE(audio.mixer.voice_active(id));
        std::tie(first, last) = initial(2);
        // Caller only issues this cue when the inspect becomes legal, on that same visual tick.
        audio.gun_inspect("tourdeforce");
        for (auto id = first; id <= last; ++id) CHECK_FALSE(audio.mixer.voice_active(id));
        CHECK(audio.mixer.last_voice() > last);
        CHECK(audio.mixer.voice_active(audio.mixer.last_voice()));
    };
    verify_equip_cuts(root, 1);
    // Bladestorm has its own ability equip cues and therefore does not enter Bank::play(equip).
    // A previous gun's delayed local reload must still be canceled on that slot transition.
    {
        aimval::DrillAudio audio(root, false);
        PlayerState player{};
        MovementPose pose{};
        WeaponDefinition weapon{};
        weapon.id = "bandit";
        weapon.reloadSeconds = 1.5;
        WeaponState gun{};
        gun.tick = 10;
        audio.step(player, pose, weapon, gun, 0, false, 1);
        gun.reloadDurationSeconds = 1.5;
        gun.reloadEndTick = gun.tick + 192;
        audio.step(player, pose, weapon, gun, 0, false, 1);
        const auto pending = audio.mixer.last_voice();
        REQUIRE(audio.mixer.voice_active(pending));
        weapon.id = "bladestorm";
        gun = {};
        gun.tick = 11;
        audio.step(player, pose, weapon, gun, 0, false, 2, false, true);
        CHECK_FALSE(audio.mixer.voice_active(pending));
    }
    // Exercise the real dispatcher at the natural sim end and after every visual
    // interrupt. The scheduled outro is retained until canceled, never restarted.
    const auto verify_marshal_outro = [&](const fs::path& audio_root, const nlohmann::json& manifest) {
        for (unsigned rounds = 1; rounds <= 5; ++rounds) {
            for (unsigned cut = 0; cut != 8; ++cut) {
                CAPTURE(rounds);
                CAPTURE(cut);
                aimval::DrillAudio audio(audio_root, false);
                PlayerState player{};
                MovementPose pose{};
                WeaponDefinition weapon{};
                weapon.id = "marshal";
                weapon.runSpeed = 5.4;
                weapon.reloadSeconds = 2.5;
                WeaponState gun{};
                gun.tick = 10;
                audio.step(player, pose, weapon, gun, 0, false, 1);
                const auto before = audio.mixer.last_voice();
                gun.reloadDurationSeconds = rounds * .5;
                gun.reloadEndTick = gun.tick + rounds * 64;
                gun.reloadPerRound = true;
                audio.step(player, pose, weapon, gun, 0, false, 1);
                const auto rows = manifest.at("weapons").at("marshal").at("reload_" + std::to_string(rounds)).size();
                REQUIRE(audio.mixer.last_voice() == before + rows);
                const auto tail = audio.mixer.last_voice();
                CHECK(audio.mixer.voice_active(tail));
                std::vector<float> samples(Mixer::sample_rate * Mixer::channels / 100);
                for (unsigned ms = 0; ms < rounds * 500; ms += 10) REQUIRE(audio.mixer.render(samples));
                gun.tick = gun.reloadEndTick;
                gun.reloadEndTick = 0;
                gun.reloadDurationSeconds = 0;
                audio.step(player, pose, weapon, gun, 0, false, 1);
                CHECK(audio.mixer.voice_active(tail));
                switch (cut) {
                case 0: break; // uninterrupted natural finish
                case 1: audio.step(player, pose, weapon, gun, 1, false, 1); break;
                case 2: gun.adsAmount = .01; audio.step(player, pose, weapon, gun, 0, false, 1); break;
                case 3: audio.gun_inspect("marshal"); break;
                case 4: weapon.id = "bucky"; audio.step(player, pose, weapon, gun, 0, false, 2); break;
                case 5: gun.reloadDurationSeconds = .5; gun.reloadEndTick = gun.tick + 64;
                    audio.step(player, pose, weapon, gun, 0, false, 1); break;
                case 6: audio.pause_round(); break;
                case 7: audio.reset_equip(); break;
                }
                CHECK(audio.mixer.voice_active(tail) == (cut == 0));
            }
        }
    };
    verify_marshal_outro(root, nlohmann::json{{"weapons", weapons}});
    layers.reset();
    const Bank local(test::root);
    if (const auto actual = local.resolve("stock-s0/manifest.json")) {
        const auto data = av::read_json(*actual);
        const auto rows = data.at("weapons").at("tourdeforce").at("equip_initial").size();
        REQUIRE(rows > 1);
        verify_equip_cuts(test::root, rows);
    }
    if (const auto actual = local.resolve("stock-s0/manifest.json")) {
        const auto data = av::read_json(*actual);
        // A partial or pre-outro optional bank remains compatible with the new runtime.
        if (data.contains("weapons") && data["weapons"].contains("marshal")) {
            const auto& marshal = data["weapons"]["marshal"];
            bool has_outros = true;
            for (unsigned rounds = 1; rounds <= 5; ++rounds) {
                const auto it = marshal.find("reload_" + std::to_string(rounds));
                has_outros &= it != marshal.end() && it->is_array() && !it->empty() &&
                    it->back().is_array() && !it->back().empty() &&
                    it->back().front().value("delay_ms", 0u) > rounds * 500;
            }
            if (has_outros) verify_marshal_outro(test::root, data);
        }
    }
    // Existence checks for references cover exposed bank clips, not every file in the import.
    for (const auto& reference : bank.references()) {
        if (reference.starts_with("stock-s0/")) {
            REQUIRE(bank.resolve(reference));
            CHECK(av::audio::decodes(*bank.resolve(reference)));
        }
    }
    // All files in this uniquely named fixture were created by the test.
    REQUIRE(fs::canonical(root).parent_path() == fs::canonical(fs::temp_directory_path()));
    REQUIRE(root.filename().string().starts_with("aimval-stock-audio-"));
    mixer.stop();
    fs::remove_all(root);
}

TEST_CASE("Generated stock profiles resolve and decode every local weapon cue")
{
    using av::audio::Bank;
    using av::audio::Cue;
    using av::audio::GunfireAspect;
    Bank bank(test::root);
    const auto manifest = bank.resolve("stock-s0/manifest.json");
    if (!manifest) return; // authenticated local assets are not Git contents
    const auto data = av::read_json(*manifest);
    REQUIRE(data.at("version") == 1);
    REQUIRE(data.at("weapons").size() == 22);
    std::set<std::string> seen;
    const auto test_rows = [&](const nlohmann::json& rows) {
        for (const auto& row : rows) for (const auto& clip : row) {
            const auto path = clip.at("path").get<std::string>();
            if (!seen.insert(path).second) continue;
            const auto file = bank.resolve(path);
            REQUIRE(file);
            CHECK(av::audio::decodes(*file));
        }
    };
    for (const auto& [weapon, entry] : data.at("weapons").items()) {
        CAPTURE(weapon);
        Mixer mixer;
        const auto check = [&](Cue cue, av::audio::StockCueContext context = {},
                               std::optional<glm::vec3> position = {}) {
            bool stock = false;
            CHECK(bank.play(mixer, cue, weapon, "default", 1, position, {}, true, false, context, &stock));
            CHECK(stock);
        };
        check(Cue::fire);
        check(Cue::equip);
        check(Cue::inspect);
        for (const auto aspect : {GunfireAspect::toward, GunfireAspect::beside, GunfireAspect::away}) {
            check(Cue::enemy, {.aspect = aspect}, glm::vec3{0,0,-1});
        }
        if (entry.contains("reload")) check(Cue::reload);
        if (entry.contains("reload_empty")) check(Cue::reload, {.reload_empty = true});
        if (entry.contains("reload_1")) for (unsigned n = 1; n <= 5; ++n)
            check(Cue::reload, {.reload_rounds = n});
        if (entry.contains("alternate")) check(Cue::alternate);
        if (entry.contains("fire_last")) check(Cue::fire, {.last_shot = true});
        if (entry.contains("equip_initial")) check(Cue::equip, {.equip_initial = true});
        if (entry.contains("enemy_reload")) check(Cue::reload, {}, glm::vec3{0,0,-1});
        for (const auto& [name, content] : entry.items()) {
            if (name == "enemy") {
                for (const auto& [aspect, rows] : content.items()) test_rows(rows);
            } else if (content.is_array()) test_rows(content);
        }
    }
    const auto refs = bank.references();
    for (const auto& path : seen) CHECK(std::ranges::find(refs, path) != refs.end());
    CHECK(seen.size() >= 100); // do not silently accept a truncated asset install
}
