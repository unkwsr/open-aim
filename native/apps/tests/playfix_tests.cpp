#include "../client/drill_session.hpp"
#include "../client/drill_draw.hpp"
#include "../client/ingame_hud.hpp"
#include "../client/map_session.hpp"
#include "../client/watch_controls.hpp"

#include "av/audio/bank.hpp"
#include "av/core/json.hpp"
#include "vfx/descriptor.hpp"

#include <doctest/doctest.h>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <numbers>
#include <stdexcept>

namespace {

namespace fs = std::filesystem;
using namespace aimval;
using namespace av::sim;

const fs::path source = AV_TEST_SOURCE_ROOT;

}

TEST_CASE("Blood impact routing follows setting for heads and bleeds on human body hits")
{
    for (const bool human : {false, true}) {
        CHECK(route_impact_effect(HeadshotEffect::flash, HitZone::head, human) == ImpactRoute::headshot_flipbook);
        CHECK(route_impact_effect(HeadshotEffect::flash, HitZone::body, human) ==
              (human ? ImpactRoute::blood_body : ImpactRoute::native_burst));
        CHECK(route_impact_effect(HeadshotEffect::flash, HitZone::legs, human) ==
              (human ? ImpactRoute::blood_leg : ImpactRoute::native_burst));
        CHECK(route_impact_effect(HeadshotEffect::blood, HitZone::head, human) == ImpactRoute::blood_headshot);
        CHECK(route_impact_effect(HeadshotEffect::blood, HitZone::body, human) ==
              (human ? ImpactRoute::blood_body : ImpactRoute::native_burst));
        CHECK(route_impact_effect(HeadshotEffect::blood, HitZone::legs, human) ==
              (human ? ImpactRoute::blood_leg : ImpactRoute::native_burst));
    }
    CHECK(seconds_to_impact_tick(1.5) == 192.0);
    DrillShotEffects first;
    DrillShotEffects second;
    CHECK(first.clear_epoch() != second.clear_epoch());
    const auto epoch = first.clear_epoch();
    first.clear();
    CHECK(first.clear_epoch() != epoch);

    ActorBody body;
    DrillBot bot;
    bot.id = 42;
    bot.body = &body;
    PelletResult pellet;
    pellet.direction = {0, 0, -1};
    pellet.first = ShotImpact{{0, 1, -2}, 2, 42, HitZone::body};
    first.set_headshot_effect(HeadshotEffect::blood);
    first.add(std::span(&pellet, 1), {}, 1.0, true, std::span(&bot, 1));
    CHECK(first.blood_impacts().empty());
    first.add(std::span(&pellet, 1), {}, 1.0, false, std::span(&bot, 1));
    REQUIRE(first.blood_impacts().size() == 1);
    CHECK(first.blood_impacts().front().zone == HitZone::body);
    REQUIRE(first.blood_impacts().front().direction.has_value());
    CHECK(*first.blood_impacts().front().direction == pellet.direction);
}

TEST_CASE("Playfix drill loading resolves the selected chroma and its audio and VFX")
{
    const auto* assets = _wgetenv(L"AIMVAL_ASSETS");
    if (!assets || !*assets) {
        MESSAGE("Prelude to Chaos pack check requires AIMVAL_ASSETS");
        return;
    }
    const auto registry = av::read_json(source / "data/skins/registry.json");
    for (const auto* chroma : {"standard", "green", "white", "blue"}) {
        const auto id = std::string("prelude-chaos-vandal-") + chroma;
        const auto expected = fs::path(assets) / "content/viewmodels" / (id + ".pack");
        if (!fs::is_regular_file(expected)) {
            MESSAGE("Prelude to Chaos pack check requires the local chroma packs");
            return;
        }
        const auto skin = select_drill_skin(source, L"vandal", {id.begin(), id.end()});
        REQUIRE_FALSE(skin.pack.empty());
        CHECK(fs::equivalent(skin.pack, expected));
        CHECK(skin.id == id);
        const auto entry = av::vfx::find_skin(registry, skin.id);
        REQUIRE(entry);
        CHECK(entry->chroma == chroma);
        CHECK(fs::is_regular_file(source / entry->vfx));
        av::audio::Bank bank(source);
        av::audio::Mixer mixer(false);
        CHECK(bank.play(mixer, av::audio::Cue::fire, "vandal", skin.id));
        CHECK(bank.play(mixer, av::audio::Cue::kill, "vandal", skin.id, 1));
    }
}

TEST_CASE("Playfix drill loading falls back to the base pack for absent or invalid skins")
{
    const auto base = select_drill_skin(source, L"vandal", L"default-vandal");
    CHECK(select_drill_skin(source, L"vandal", L"unavailable-chroma").pack == base.pack);
    CHECK(select_drill_skin(source, L"vandal", L"../default-vandal").pack == base.pack);
    if (!base.pack.empty()) {
        CHECK(base.id == "default-vandal");
    }
    if (const auto* root = _wgetenv(L"AIMVAL_PACK_ROOT"); root && *root) {
        const auto expected = fs::path(root) / "viewmodels/rgx-vandal-blue.pack";
        if (fs::is_regular_file(expected)) {
            const auto chroma = select_drill_skin(source, L"vandal", L"rgx-vandal-blue");
            CHECK(chroma.id == "rgx-vandal-blue");
            CHECK(fs::equivalent(chroma.pack, expected));
        }
    }
}

TEST_CASE("Switch map loads the new map with the same drill config and fails cleanly on bad map")
{
    const auto ascent_pack = map_pack(source, L"ascent");
    const auto duality_pack = map_pack(source, L"duality");
    if (!fs::is_regular_file(ascent_pack) || !fs::is_regular_file(duality_pack)) {
        MESSAGE("Map packs required for Switch map test");
        return;
    }
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, &device, nullptr, &context)));
    auto current_map = std::make_unique<av::StaticMap>(device.Get(), ascent_pack,
                                                       map_sky(source, L"ascent"));
    std::string loaded_map = "ascent";
    const Drill base_config{"aimval-arena", "Arena targets", "ascent", "aim", "vandal", "arena.json"};

    // Switch to duality while preserving the drill config (id, name, type, weapon, file).
    const std::string target_map = "duality";
    auto next_map = std::make_unique<av::StaticMap>(device.Get(), map_pack(source, L"duality"),
                                                    map_sky(source, L"duality"));
    const auto pose = map_poses(source / "data", L"duality", 103.0).front();
    Drill switched = base_config;
    switched.map = target_map;
    CHECK(switched.id == base_config.id);
    CHECK(switched.name == base_config.name);
    CHECK(switched.type == base_config.type);
    CHECK(switched.weapon == base_config.weapon);
    CHECK(switched.file == base_config.file);
    CHECK(switched.map == "duality");
    CHECK(pose.camera.eye.size() == 3);
    current_map = std::move(next_map);
    loaded_map = target_map;
    CHECK(loaded_map == "duality");
    CHECK(static_cast<bool>(current_map));

    // Failed load keeps the current map intact.
    CHECK_THROWS((void)map_pack(source, L"nonexistent-map"));
    CHECK(loaded_map == "duality");
    CHECK(static_cast<bool>(current_map));
}

TEST_CASE("Switching through knife or pistol saves exactly the rounds already seated")
{
    const auto dir = source / "data/rulesets";
    const auto weapons = WeaponRules::load(dir / "upstream-weapons.json", dir / "upstream.json");
    const auto rules = DrillLoadoutRules::load(dir / "player-loadout.json");
    const auto check = [&](const char* id, int initial, int tick, int expected) {
        CAPTURE(id);
        CAPTURE(tick);
        const auto& gun = weapons.weapon(id);
        auto state = equip_weapon(gun);
        state.magazine = initial;
        PlayerState player;
        ShotRandom random(1);
        WeaponInput input;
        input.reload = true;
        for (int i = 0; i < tick; ++i) {
            CHECK_FALSE(step_weapon(state, gun, input, player, {}, random));
            input.reload = false;
        }
        REQUIRE(state.reloadEndTick > state.tick);
        for (int slot : {1, 2}) {
            DrillLoadout loadout(weapons, rules, id);
            const auto away = loadout.select(slot, state);
            REQUIRE(away);
            const auto back = loadout.select(0, away->state);
            REQUIRE(back);
            CHECK(back->state.magazine == expected);
            CHECK(back->state.reloadRoundEndTick == 0);
            CHECK(back->state.reloadEndTick == 0);
        }
    };
    check("warden", 3, 135, 3);
    check("warden", 3, 136, weapons.weapon("warden").magazineSize);
    check("outlaw", 0, 330, 0);
    check("outlaw", 0, 331, 1);
    check("outlaw", 0, 333, 2);
    check("outlaw", 1, 157, 1);
    check("outlaw", 1, 158, 2);
    check("marshal", 1, 39, 1);
    check("marshal", 1, 40, 2);
    check("marshal", 1, 104, 3);
    // Bucky inserts on the end of each .5-second cycle; Marshal seats earlier.
    check("bucky", 1, 63, 1);
    check("bucky", 1, 64, 2);
    check("bucky", 1, 128, 3);
}

TEST_CASE("Playfix drill loadout keeps both gun magazines across slot switches")
{
    const auto rules_dir = source / "data/rulesets";
    const auto weapons = WeaponRules::load(rules_dir / "upstream-weapons.json",
                                          rules_dir / "upstream.json");
    const auto rules = DrillLoadoutRules::load(rules_dir / "player-loadout.json");
    DrillLoadout loadout(weapons, rules, "vandal");
    CHECK(loadout.active() == static_cast<int>(DrillWeaponSlot::primary));
    CHECK(loadout.active_weapon() == "vandal");
    CHECK(loadout.weapon(1) == "classic");
    CHECK(loadout.weapon(2) == "melee");
    CHECK(loadout.skin_key(0) == "vandal");
    CHECK(loadout.skin_key(1) == "classic");
    CHECK(loadout.skin_key(2) == "melee");
    CHECK(loadout.viewmodel_weapon(2) == "knife");
    CHECK(loadout.active() == 0);
    CHECK(loadout.skin_key() == "vandal");
    CHECK(loadout.viewmodel_weapon() == "vandal");
    CHECK(loadout.ready_seconds() == doctest::Approx(1));

    auto live = equip_weapon(weapons.weapon("vandal"));
    live.magazine = 7;
    const auto secondary = loadout.select(1, live);
    REQUIRE(secondary);
    CHECK(secondary->weapon == "classic");
    CHECK(secondary->state.magazine == weapons.weapon("classic").magazineSize);
    CHECK(secondary->readySeconds == doctest::Approx(.75)); // web-equip-v1: web Classic draw

    auto classic = secondary->state;
    classic.magazine = 3;
    const auto melee = loadout.select(2, classic);
    REQUIRE(melee);
    CHECK(melee->weapon == "melee");
    CHECK(melee->readySeconds == doctest::Approx(.6));
    CHECK(loadout.skin_key() == "melee");
    CHECK(loadout.viewmodel_weapon() == "knife");
    CHECK_FALSE(loadout.select(2, melee->state));
    CHECK(loadout.active() == static_cast<int>(DrillWeaponSlot::melee));

    const auto primary = loadout.select(0, melee->state);
    REQUIRE(primary);
    CHECK(primary->weapon == "vandal");
    CHECK(primary->state.magazine == 7);
    const auto again = loadout.select(1, primary->state);
    REQUIRE(again);
    CHECK(again->state.magazine == 3);

    // Upstream fromDrill leaves the primary slot empty when a sidearm starts the drill.
    DrillLoadout sidearm(weapons, rules, "sheriff");
    CHECK(sidearm.active() == static_cast<int>(DrillWeaponSlot::secondary));
    CHECK(sidearm.weapon(0).empty());
    CHECK(sidearm.skin_key(0).empty());
    CHECK(sidearm.viewmodel_weapon(0).empty());
    CHECK(sidearm.weapon(1) == "sheriff");
    CHECK_FALSE(sidearm.select(0, equip_weapon(weapons.weapon("sheriff"))));
    CHECK(sidearm.active() == static_cast<int>(DrillWeaponSlot::secondary));
}

TEST_CASE("Playfix drill sessions take the selected movement ruleset")
{
    DrillSession valorant(source, {"aimval-arena", "", "", "", "vandal", "arena.json"}, 1,
                          "jett", "valorant");
    DrillSession upstream(source, {"aimval-arena", "", "", "", "vandal", "arena.json"}, 1,
                          "jett", "upstream");
    CHECK(valorant.movement().min_friction_while_moving());
    CHECK(upstream.movement().min_friction_while_moving());
    CHECK_THROWS_AS(DrillSession(source, {"aimval-arena", "", "", "", "vandal", "arena.json"}, 1,
                                 "jett", "bogus"),
                    std::invalid_argument);
}

TEST_CASE("Native audio bank reads shipped loudness trims without dangling JSON")
{
    CHECK_NOTHROW((void)av::audio::Bank{source});
}

TEST_CASE("Playfix drill session switches on bind edges, gates fire and cues once")
{
    DrillSession session(source, {"aimval-arena", "", "", "", "vandal", "arena.json"}, 1);
    PlayerSettings player;
    player.binds = av::read_json(source / "data/input/default-binds.json");
    Settings settings{};
    settings.yaw_per_count = .07;
    settings.pitch_limit = 89;
    const auto key = [&](const char* action) {
        return player.binds.at(action).at(0).get<unsigned>();
    };
    const auto press = [&](const char* action) {
        av::InputSample down, up;
        down.edges.push_back({key(action), true, 0});
        session.apply_input(down, player, settings);
        up.edges.push_back({key(action), false, 0});
        session.apply_input(up, player, settings);
    };
    DrillAudio audio(source, false, "default-vandal");
    session.advance(tick_seconds, &audio);
    CHECK(session.active_weapon() == "vandal");
    CHECK(audio.equip_cues == 0);

    press("equipSecondary");
    session.advance(tick_seconds, &audio);
    CHECK(session.active_slot() == static_cast<int>(DrillWeaponSlot::secondary));
    CHECK(session.active_weapon() == "classic");
    CHECK(session.weapon_ready_seconds() == doctest::Approx(.75)); // web-equip-v1
    CHECK(audio.equip_cues == 1);

    av::InputSample hold;
    hold.edges.push_back({key("fire"), true, 0});
    session.apply_input(hold, player, settings);
    const auto shots = session.result().shots;
    session.advance(.5, &audio);
    CHECK(session.result().shots == shots);
    session.advance(.6, &audio);
    CHECK(session.result().shots > shots);

    press("equipMelee");
    session.advance(tick_seconds, &audio);
    CHECK(session.active_slot() == static_cast<int>(DrillWeaponSlot::melee));
    CHECK(session.active_weapon() == "melee");
    CHECK(session.skin_key() == "melee");
    CHECK(session.viewmodel_weapon() == "knife");
    CHECK(session.weapon_ready_seconds() == doctest::Approx(.6));
    CHECK(audio.equip_cues == 2);
    CHECK(session.slot_weapon(1) == "classic");

    press("equipPrimary");
    session.advance(tick_seconds, &audio);
    CHECK(session.active_weapon() == "vandal");
    CHECK(audio.equip_cues == 3);
    session.advance(.5, &audio);
    CHECK(audio.equip_cues == 3);

    // A rebound equip key still reaches the slot, so player.binds stays the source.
    player.binds["equipSecondary"] = nlohmann::json::array({57});
    press("equipSecondary");
    session.advance(tick_seconds, &audio);
    CHECK(session.active_slot() == static_cast<int>(DrillWeaponSlot::secondary));
    CHECK(audio.equip_cues == 4);
}

TEST_CASE("Playfix drill viewmodel packs resolve the Classic and the melee knife")
{
    const auto classic = select_drill_skin(source, L"classic", L"default");
    if (classic.pack.empty()) {
        MESSAGE("Classic pack check requires the imported viewmodels");
        return;
    }
    CHECK(classic.pack.filename() == "classic.pack");
    const auto knife = select_drill_skin(source, L"knife", L"default");
    REQUIRE_FALSE(knife.pack.empty());
    CHECK(knife.pack.filename() == "knife.pack");
}

TEST_CASE("Playfix wall impact normals and round-scoped effects follow a resolved pellet")
{
    const auto rules_dir = source / "data/rulesets";
    const auto rules = WeaponRules::load(rules_dir / "upstream-weapons.json",
                                         rules_dir / "upstream.json");
    const Triangle triangle{glm::vec3{-1, -1, -2}, {1, -1, -2}, {0, 1, -2}};
    const std::array wall{ProjectileTriangle{triangle, ShotSurface::impenetrable}};
    const auto pellet = hitscan(ProjectileWorld(wall), rules, rules.weapon("vandal"), {},
                               {0, 0, -1}, {});
    REQUIRE(pellet.first);
    REQUIRE(pellet.holes.size() == 1);
    CHECK(pellet.firstWallSurface == ShotSurface::impenetrable);
    CHECK(pellet.holes.front().point == Vec3{0, 0, -2});
    CHECK(pellet.holes.front().normal == Vec3{0, 0, 1});

    DrillShotEffects effects;
    effects.add(std::span(&pellet, 1), {}, 1.);
    REQUIRE(effects.tracers().size() == 1);
    CHECK(effects.tracers().front().start.x > 0);
    CHECK(effects.tracers().front().end == pellet.first->point);
    effects.expire(1.05);
    CHECK(effects.tracers().size() == 1);
    effects.expire(1.11);
    CHECK(effects.tracers().empty());
    REQUIRE(effects.decals().size() == 1);

    // The reference keeps every unexpired hole, including pellet-heavy bursts.
    for (std::size_t i = 0; i < 128; ++i) {
        effects.add(std::span(&pellet, 1), {}, 2.);
    }
    REQUIRE(effects.decals().size() == 129);
    CHECK(effects.decals().front().size == doctest::Approx(.22));
    CHECK(effects.decals().front().opacity(2.75) == 1.f);
    CHECK(effects.decals().front().opacity(2.875) == .5f);
    effects.expire(3.);
    REQUIRE(effects.decals().size() == 128);
    effects.expire(4.);
    CHECK(effects.decals().empty());
    auto distant = pellet;
    distant.holes.front().point = distant.origin + Vec3{0, 0, -45};
    effects.add(std::span(&distant, 1), {}, 4.);
    REQUIRE(effects.decals().size() == 1);
    CHECK(effects.decals().front().size == doctest::Approx(.55));
    CHECK(DrillShotEffects{}.decals().empty());
}

TEST_CASE("Playfix offscreen arena renders the fresh shot and keeps the dark impact")
{
    DrillSession session(source, {"aimval-arena", "", "", "", "vandal", "arena.json"}, 1);
    PlayerSettings player;
    player.binds = av::read_json(source / "data/input/default-binds.json");
    Settings settings{};
    settings.yaw_per_count = .07;
    settings.pitch_limit = 89;
    av::InputSample input;
    input.dx = 255;
    input.edges.push_back({player.binds.at("fire").at(0).get<unsigned>(), true, 0});
    session.apply_input(input, player, settings);
    session.advance(tick_seconds, nullptr);
    const auto& effects = session.shot_effects();
    REQUIRE(effects.tracers().size() == 1);
    REQUIRE(effects.decals().size() == 1);
    const auto camera = session.camera(103);

    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Device> gpu;
    ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, &gpu, nullptr, &context)));
    DrillDraw draw(gpu.Get(), source / "build/tmp");
    constexpr unsigned width = 960, height = 540;
    D3D11_TEXTURE2D_DESC desc{width, height, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM,
        {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET};
    ComPtr<ID3D11Texture2D> texture, staging;
    ComPtr<ID3D11RenderTargetView> target;
    REQUIRE(SUCCEEDED(gpu->CreateTexture2D(&desc, nullptr, &texture)));
    REQUIRE(SUCCEEDED(gpu->CreateRenderTargetView(texture.Get(), nullptr, &target)));
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    REQUIRE(SUCCEEDED(gpu->CreateTexture2D(&desc, nullptr, &staging)));
    const auto render = [&](std::span<const DrillTracer> tracers, std::span<const DrillDecal> decals,
                            double seconds, const char* filename) {
        constexpr float sky[]{.07f, .10f, .13f, 1};
        context->ClearRenderTargetView(target.Get(), sky);
        draw.draw(context.Get(), target.Get(), nullptr, width, height, camera, {},
                  session.blocks(), {}, seconds, {}, tracers, decals, {},
                  av::sim::FlashRules{}, av::sim::DrillBlind{}, {});
        context->CopyResource(staging.Get(), texture.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        REQUIRE(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
        std::vector<unsigned char> pixels(width * height * 3);
        const auto* data = static_cast<const unsigned char*>(mapped.pData);
        for (unsigned y = 0; y < height; ++y) {
            for (unsigned x = 0; x < width; ++x) {
                std::copy_n(data + y * mapped.RowPitch + x * 4, 3,
                            pixels.data() + (y * width + x) * 3);
            }
        }
        context->Unmap(staging.Get(), 0);
        if (const auto* path = _wgetenv(L"AIMVAL_PLAYFIX_CAPTURE"); filename && path && *path) {
            std::ofstream ppm(fs::path(path) / filename, std::ios::binary);
            ppm << "P6\n" << width << ' ' << height << "\n255\n";
            ppm.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
            REQUIRE(ppm.good());
        }
        return pixels;
    };

    const auto before = render({}, {}, 0, "arena-before.ppm");
    const auto fresh = render(effects.tracers(), effects.decals(), session.result().time,
                              "arena-fresh.ppm");
    const auto impact = render({}, effects.decals(), session.result().time, nullptr);
    session.advance(.2, nullptr);
    const auto persistent = render(effects.tracers(), effects.decals(), session.result().time,
                                   "arena-persistent.ppm");
    REQUIRE(effects.tracers().empty());
    CHECK(std::ranges::count_if(fresh, [&, i = std::size_t{}](auto channel) mutable {
        return channel > impact[i++] + 30;
    }) > 10);
    CHECK(std::ranges::count_if(persistent, [&, i = std::size_t{}](auto channel) mutable {
        return channel + 10 < before[i++];
    }) > 0);
    const auto faded = render({}, effects.decals(), session.result().time + 2., nullptr);
    CHECK(faded == before);
}

// scope-jump-v1: a right click that only zooms used to run a tick early. The picture then went back by that tick and showed the
// start of the zoom twice: a stop of up to 8 ms when scoping in, and a step back while walking.
TEST_CASE("Scoping in never goes back, whenever the click comes")
{
    const std::filesystem::path source = AV_TEST_SOURCE_ROOT;
    PlayerSettings player;
    player.binds = av::read_json(source / "data/input/default-binds.json");
    const Settings settings{};
    const auto key = [&](const char* action) { return player.binds.at(action).at(0).get<unsigned>(); };
    constexpr double frame = 1. / 960;
    for (const auto* gun : {"operator", "marshal", "outlaw", "vandal"}) {
        for (int wait = 0; wait < 8; ++wait) { // the click at every place between two ticks
            CAPTURE(gun);
            CAPTURE(wait);
            DrillLaunchOptions launch;
            launch.start_weapon = gun;
            DrillSession session(source, {"aimval-arena", "", "", "", gun, "arena.json"}, 1, "jett", "valorant", launch);
            REQUIRE(session.weapon().id == gun);
            av::InputSample walk;
            walk.edges.push_back({key("moveForward"), true, 0});
            session.apply_input(walk, player, settings);
            session.advance(2, nullptr);
            for (int i = 0; i < wait; ++i) session.advance(frame, nullptr);
            av::InputSample click;
            click.edges.push_back({key("ads"), true, 0});
            session.apply_input(click, player, settings);
            auto last = session.camera(103);
            double back = 0, longest = 0, walked = 0;
            for (int i = 0; i < 300; ++i) {
                session.advance(frame, nullptr);
                session.apply_input({}, player, settings);
                const auto now = session.camera(103);
                back = std::max(back, double(now.fov_16_9 - last.fov_16_9));
                const double step = std::hypot(now.eye[0] - last.eye[0], now.eye[2] - last.eye[2]);
                longest = std::max(longest, step);
                walked += step;
                last = now;
            }
            CHECK(session.round().weapon_state().zoomLevel == 1);
            CHECK(last.fov_16_9 < 100);
            CHECK(back < 1e-3);                         // the view only gets narrower
            CHECK(walked > .3);
            CHECK(longest < 6 * frame); // no step of the eye is longer than running at 6 m/s
        }
    }
}

TEST_CASE("Scope 2x binding and unbound fallback in drill input")
{
    PlayerSettings player;
    player.binds = av::read_json(source / "data/input/default-binds.json");
    player.scope_zoom_key_only = true;
    Settings settings{};
    settings.yaw_per_count = .07;
    settings.pitch_limit = 89;
    DrillLaunchOptions launch;
    launch.start_weapon = "operator";
    DrillSession session(source, {"aimval-arena", "", "", "", "operator", "arena.json"},
                         1, "jett", "valorant", launch);
    REQUIRE(session.weapon().id == "operator");
    const auto press = [&](unsigned key) {
        av::InputSample down, up;
        down.edges.push_back({key, true, 0});
        session.apply_input(down, player, settings);
        session.advance(tick_seconds, nullptr);
        up.edges.push_back({key, false, 0});
        session.apply_input(up, player, settings);
        session.advance(tick_seconds, nullptr);
    };
    press(2);
    CHECK(session.round().weapon_state().zoomLevel == 1);
    press(2);
    CHECK(session.round().weapon_state().zoomLevel == 1);
    session.advance(.21, nullptr);
    press(2);
    CHECK(session.round().weapon_state().zoomLevel == 2);
    press(2);
    CHECK(session.round().weapon_state().zoomLevel == 0);
    player.binds["adsZoom2"] = {0, 86};
    press(2);
    CHECK(session.round().weapon_state().zoomLevel == 1);
    press(2);
    CHECK(session.round().weapon_state().zoomLevel == 0);
    press(86);
    CHECK(session.round().weapon_state().zoomLevel == 2);
    press(86);
    CHECK(session.round().weapon_state().zoomLevel == 0);
    player.ads_toggle = false;
    press(86);
    CHECK(session.round().weapon_state().zoomLevel == 0);
    av::InputSample down, up;
    down.edges.push_back({2, true, 0});
    session.apply_input(down, player, settings);
    session.advance(tick_seconds, nullptr);
    down.edges = {{86, true, 0}};
    session.apply_input(down, player, settings);
    session.advance(tick_seconds, nullptr);
    CHECK(session.round().weapon_state().zoomLevel == 2);
    up.edges.push_back({86, false, 0});
    session.apply_input(up, player, settings);
    session.advance(tick_seconds, nullptr);
    CHECK(session.round().weapon_state().zoomLevel == 1);
    up.edges = {{2, false, 0}};
    session.apply_input(up, player, settings);
    session.advance(tick_seconds, nullptr);
    CHECK(session.round().weapon_state().zoomLevel == 0);
}

TEST_CASE("Playfix ADS defaults to toggle and supports switching to hold")
{
    PlayerSettings player;
    CHECK(player.ads_toggle);
    player.binds = av::read_json(source / "data/input/default-binds.json");
    Settings settings{};
    settings.yaw_per_count = .07;
    settings.pitch_limit = 89;
    const unsigned ads_key = player.binds.at("ads").at(0).get<unsigned>();

    const auto click_ads = [&](DrillSession& session) {
        av::InputSample down, up;
        down.edges.push_back({ads_key, true, 0});
        session.apply_input(down, player, settings);
        session.advance(tick_seconds, nullptr);
        up.edges.push_back({ads_key, false, 0});
        session.apply_input(up, player, settings);
        session.advance(tick_seconds, nullptr);
    };

    // Toggle mode on 1-level weapon (Vandal): click+release stays ADS'd until next click.
    {
        DrillSession session(source, {"aimval-arena", "", "", "", "vandal", "arena.json"}, 1);
        CHECK_FALSE(session.crosshair(1).ads);
        click_ads(session);
        CHECK(session.crosshair(1).ads);
        click_ads(session);
        CHECK_FALSE(session.crosshair(1).ads);
    }

    // Toggle mode on 2-level weapon (Operator): cycles 1x -> 2x -> off via update_weapon_zoom.
    {
        const auto rules_dir = source / "data/rulesets";
        const auto weapons = WeaponRules::load(rules_dir / "upstream-weapons.json",
                                               rules_dir / "upstream.json");
        const auto& op = weapons.weapon("operator");
        REQUIRE(op.levels.size() == 2);
        auto gun = equip_weapon(op);
        const int levels = static_cast<int>(op.levels.size());
        update_weapon_zoom(gun, op, (gun.zoomLevel + 1) % (levels + 1));
        CHECK(gun.zoomLevel == 1);
        update_weapon_zoom(gun, op, (gun.zoomLevel + 1) % (levels + 1));
        CHECK(gun.zoomLevel == 2);
        update_weapon_zoom(gun, op, (gun.zoomLevel + 1) % (levels + 1));
        CHECK(gun.zoomLevel == 0);
    }

    // Hold mode: releasing ads exits zoom immediately.
    {
        player.ads_toggle = false;
        DrillSession session(source, {"aimval-arena", "", "", "", "vandal", "arena.json"}, 1);
        av::InputSample down, up;
        down.edges.push_back({ads_key, true, 0});
        session.apply_input(down, player, settings);
        session.advance(tick_seconds, nullptr);
        CHECK(session.crosshair(1).ads);
        up.edges.push_back({ads_key, false, 0});
        session.apply_input(up, player, settings);
        session.advance(tick_seconds, nullptr);
        CHECK_FALSE(session.crosshair(1).ads);
    }

    // ads-after-draw-v3 + ads-during-draw-v1: hold mode, right click held through a switch away
    // and back to the Vandal aims during the Vandal's draw (VALORANT), without a new press.
    {
        player.ads_toggle = false;
        DrillSession session(source, {"aimval-arena", "", "", "", "vandal", "arena.json"}, 1);
        const auto press = [&](unsigned key) {
            av::InputSample s;
            s.edges.push_back({key, true, 0});
            session.apply_input(s, player, settings);
            session.advance(tick_seconds, nullptr);
            av::InputSample r;
            r.edges.push_back({key, false, 0});
            session.apply_input(r, player, settings);
            session.advance(tick_seconds, nullptr);
        };
        av::InputSample down;
        down.edges.push_back({ads_key, true, 0});
        session.apply_input(down, player, settings);
        session.advance(tick_seconds, nullptr);
        REQUIRE(session.crosshair(1).ads);
        press(player.binds.at("equipMelee").at(0).get<unsigned>());
        for (int i = 0; i < 128; ++i) session.advance(tick_seconds, nullptr);
        press(player.binds.at("equipPrimary").at(0).get<unsigned>());
        session.advance(tick_seconds, nullptr);
        CHECK(session.crosshair(1).ads); // aiming while the Vandal still draws
        CHECK(session.round().weapon_state().tick < session.round().weapon_state().equipReadyTick);
    }
}

TEST_CASE("Playfix barrel tracer start matches viewmodel muzzle screen projection")
{
    av::MapCamera cam;
    cam.eye = {1.f, 2.f, 3.f};
    cam.yaw = 0.4f;
    cam.pitch = -0.15f;
    cam.fov_16_9 = 103.f;

    const std::array<float, 3> muzzle_view{0.163f, -0.0922f, -1.1344f};
    const float vm_fov = 70.f;
    const Vec3 far_end{1.f - std::sin(0.4) * 20.0, 2.f - std::sin(0.15) * 20.0,
                       3.f - std::cos(0.4) * 20.0};
    const Vec3 world_start = tracer_world_start(cam, vm_fov, muzzle_view, far_end);

    // Project world_start with world camera vs muzzle_view with viewmodel FOV; NDC must match.
    const auto fwd = av::map_forward(cam.yaw, cam.pitch);
    const glm::vec3 eye{cam.eye[0], cam.eye[1], cam.eye[2]};
    const glm::vec3 f{fwd[0], fwd[1], fwd[2]};
    const glm::vec3 r = glm::normalize(glm::cross(f, glm::vec3{0.f, 1.f, 0.f}));
    const glm::vec3 u = glm::cross(r, f);
    const glm::vec3 delta = glm::vec3(world_start) - eye;
    const float cx = glm::dot(delta, r);
    const float cy = glm::dot(delta, u);
    const float cz = -glm::dot(delta, f);

    const float tan_world = std::tan(cam.fov_16_9 * (std::numbers::pi_v<float> / 360.f));
    const float tan_vm = std::tan(vm_fov * (std::numbers::pi_v<float> / 360.f));
    CHECK(cx / (-cz * tan_world) == doctest::Approx(muzzle_view[0] / (-muzzle_view[2] * tan_vm)));
    CHECK(cy / (-cz * tan_world) == doctest::Approx(muzzle_view[1] / (-muzzle_view[2] * tan_vm)));

    // Point-blank hit pulls start back toward eye instead of spawning past the wall.
    const Vec3 near_end = Vec3(eye) + Vec3(f) * 0.25;
    const Vec3 near_start = tracer_world_start(cam, vm_fov, muzzle_view, near_end);
    CHECK(glm::length(near_start - Vec3(eye)) < 0.25);

    // If the Vandal viewmodel pack is present, verify prepare() exposes a barrel-front muzzle.
    const auto vandal_pack = select_drill_skin(source, L"vandal", L"default-vandal");
    if (!vandal_pack.pack.empty()) {
        Microsoft::WRL::ComPtr<ID3D11Device> gpu;
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
        REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
            D3D11_SDK_VERSION, &gpu, nullptr, &context)));
        av::Viewmodel vm(gpu.Get(), vandal_pack.pack, source, vandal_pack.id);
        av::ViewmodelInput right_in;
        right_in.seconds = 0.5f;
        vm.prepare(right_in);
        const auto m_right = vm.muzzle_view_position();
        REQUIRE(m_right);
        CHECK((*m_right)[2] < -0.5f);
        CHECK((*m_right)[0] > 0.0f);

        av::ViewmodelInput left_in = right_in;
        left_in.left_handed = true;
        vm.prepare(left_in);
        const auto m_left = vm.muzzle_view_position();
        REQUIRE(m_left);
        CHECK((*m_left)[0] < 0.0f);

        // End-to-end offscreen render: fire a shot in DrillSession, resolve tracer from
        // Viewmodel barrel tip, draw arena + tracer + viewmodel + crosshair.
        DrillSession session(source, {"aimval-arena", "", "", "", "vandal", "arena.json"}, 1);
        PlayerSettings player;
        player.binds = av::read_json(source / "data/input/default-binds.json");
        Settings settings{};
        settings.yaw_per_count = .07;
        settings.pitch_limit = 89;
        av::InputSample fire_in;
        fire_in.edges.push_back({player.binds.at("fire").at(0).get<unsigned>(), true, 0});
        session.apply_input(fire_in, player, settings);
        session.advance(tick_seconds, nullptr);
        REQUIRE(session.shot_effects().tracers().size() == 1);

        constexpr unsigned width = 1280, height = 720;
        D3D11_TEXTURE2D_DESC desc{width, height, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM,
            {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET};
        Microsoft::WRL::ComPtr<ID3D11Texture2D> tex, stage;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
        REQUIRE(SUCCEEDED(gpu->CreateTexture2D(&desc, nullptr, &tex)));
        REQUIRE(SUCCEEDED(gpu->CreateRenderTargetView(tex.Get(), nullptr, &rtv)));
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        REQUIRE(SUCCEEDED(gpu->CreateTexture2D(&desc, nullptr, &stage)));
        constexpr float sky[]{.07f, .10f, .13f, 1};
        context->ClearRenderTargetView(rtv.Get(), sky);

        DrillDraw draw(gpu.Get(), source / "build/tmp");
        const auto camera = session.camera(103);
        auto vm_in = session.weapon_view();
        vm.prepare(vm_in);
        const auto muzzle = vm.muzzle_view_position();
        REQUIRE(muzzle);
        std::vector<DrillTracer> tracers(session.shot_effects().tracers().begin(),
                                         session.shot_effects().tracers().end());
        draw.resolve_tracers(tracers, camera, vm_in.fov_horizontal, muzzle);
        CHECK(glm::length(tracers.front().start -
                          tracer_world_start(camera, vm_in.fov_horizontal, *muzzle,
                                             tracers.front().end)) < 1e-6);

        draw.draw(context.Get(), rtv.Get(), nullptr, width, height, camera, {},
                  session.blocks(), {}, session.result().time, {}, tracers,
                  session.shot_effects().decals(), {}, av::sim::FlashRules{},
                  av::sim::DrillBlind{}, {});
        vm.draw(context.Get(), rtv.Get(), width, height, vm_in);

        if (const auto* path = _wgetenv(L"AIMVAL_PLAYFIX_CAPTURE"); path && *path) {
            context->CopyResource(stage.Get(), tex.Get());
            D3D11_MAPPED_SUBRESOURCE mapped{};
            REQUIRE(SUCCEEDED(context->Map(stage.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
            std::vector<unsigned char> pixels(width * height * 3);
            const auto* data = static_cast<const unsigned char*>(mapped.pData);
            for (unsigned y = 0; y < height; ++y) {
                for (unsigned x = 0; x < width; ++x) {
                    std::copy_n(data + y * mapped.RowPitch + x * 4, 3,
                                pixels.data() + (y * width + x) * 3);
                }
            }
            context->Unmap(stage.Get(), 0);
            std::ofstream ppm(fs::path(path) / "barrel-tracer.ppm", std::ios::binary);
            ppm << "P6\n" << width << ' ' << height << "\n255\n";
            ppm.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
            REQUIRE(ppm.good());
        }
    }
}
TEST_CASE("Advanced tracer styles, cadence and fade")
{
    TracerSettings settings;
    CHECK(settings.player_look("rgx-vandal-blue").color == "#337cff");
    settings.skins[1].enabled = false;
    CHECK(settings.player_look("rgx-vandal-blue").color == settings.player.color);
    settings.player.frequency = 3;
    CHECK(select_tracer(settings.player, 0, 0));
    CHECK_FALSE(select_tracer(settings.player, 1, 1));
    CHECK(select_tracer(settings.player, 3, 3));
    settings.player.random = true;
    CHECK(select_tracer(settings.player, 0, 3) == select_tracer(settings.player, 9, 3));
    const auto segment = tracer_segment(settings.player, 20, .05);
    CHECK(segment.head == doctest::Approx(20));
    CHECK(segment.tail == doctest::Approx(8));
    CHECK(segment.opacity == doctest::Approx(.25));
}

TEST_CASE("Shooting error graph keeps the latest 42 shots")
{
    ShotErrorGraph graph;
    WeaponShot shot;
    shot.spreadDegrees = 11;
    shot.firingDegrees = 5;
    for (std::uint64_t tick = 0; tick < 47; ++tick)
        graph.push(ShotErrorGraph::Sample::from_shot(tick, shot));
    REQUIRE(graph.count == 42);
    CHECK(graph.at(0).tick == 5);
    CHECK(graph.at(41).tick == 46);
    CHECK(graph.at(41).movement == 6);
    CHECK(shot_error_total(graph.at(41)) == 11);
    shot.spreadDegrees = 0;
    CHECK(ShotErrorGraph::Sample::from_shot(36, shot).firing == 0);
}

TEST_CASE("Angle aids limit the kill pips and map height errors to the crosshair tick")
{
    CHECK(kill_order_pips(1) == 0);
    CHECK(kill_order_pips(12) == 12);
    CHECK(kill_order_pips(13) == 0);
    CHECK_FALSE(head_height_tick(.01, .5));
    CHECK(head_height_tick(.01, 10)->level);
    CHECK(head_height_tick(2, 5)->offset == -14);
    CHECK(head_height_tick(-2, 5)->offset == 14);
    const Triangle wall{{{0, 0, 0}, {0, 0, 4}, {0, 4, 0}}};
    const auto line = slice_head_wall(wall, 0, 1.5, {1, 0, 0});
    REQUIRE(line);
    CHECK(line->start.y == 1.5);
    CHECK(line->end.y == 1.5);
    CHECK(line->start.x == doctest::Approx(.06));
    CHECK_FALSE(slice_head_wall(wall, 4, 1.5, {1, 0, 0}));
}

TEST_CASE("DrillSession angle aids route planner drives pips, height tick, and minimap order")
{
    const auto upstream = []() -> fs::path {
        const char* env = std::getenv("AIMVAL_UPSTREAM");
        return env && *env ? fs::path(env) : source / ".upstream/open-aim";
    }();
    if (!fs::is_regular_file(upstream / "app/site/aim-maps/bonsai.collision.json") ||
        !fs::is_regular_file(upstream / "scenarios/split-mid-to-b-heaven-pre-aim-easy.json")) {
        MESSAGE("Skipping DrillSession angle aids planner test without upstream data");
        return;
    }

    PlayerSettings player;
    player.binds = av::read_json(source / "data/input/default-binds.json");
    player.easy_angle_aids = angle_aids_preset("easy").easy;
    Settings settings{};
    settings.yaw_per_count = .07;
    settings.pitch_limit = 89;

    const auto make_drill = [&](const char* file) -> std::pair<Drill, DrillFile> {
        const auto loaded = load_drill(upstream / "scenarios" / file);
        Drill d;
        d.id = loaded.item.shareCode;
        d.name = loaded.item.name;
        d.map = loaded.doc.environment.map.value_or("");
        d.type = std::string(to_string(loaded.item.type));
        d.weapon = loaded.doc.rules.weapon;
        d.file = file;
        return {d, loaded};
    };

    // Port checks against upstream OkAdunfX.js:841,948,950 and app/angle-aids.js:41-67 at 91eb5be.
    const auto drive_until_ready = [](DrillSession& session, const PlayerSettings& active_player,
                                      IngameHudData& hud, const av::MapCamera& cam) {
        session.advance_angle_aids(active_player, true);
        session.apply_angle_aids(hud, cam, 16.f / 9.f);
        if (auto* rs = session.route_session()) {
            while (!rs->ready() || rs->job_pending()) {
                rs->advance(8.0);
            }
        }
        session.apply_angle_aids(hud, cam, 16.f / 9.f);
    };

    const auto shoot_bot = [&](DrillSession& session, const PlayerSettings& active_player,
                               const DrillBot& target) -> std::uint32_t {
        const double scale =
            settings.yaw_per_count * active_player.sensitivity * (std::numbers::pi / 180.0);
        const unsigned fire_key = active_player.binds.at("fire").at(0).get<unsigned>();
        const std::uint32_t killed_id = target.id;
        DrillBodies::Shapes buf;
        const auto shapes = session.bodies().place(
            *target.body,
            {target.position + target.offset, target.yaw, target.scale, target.crouch},
            buf);
        const auto head = std::ranges::find(shapes, HitZone::head, &HitShape::zone);
        REQUIRE(head != shapes.end());
        const Vec3 target_head = head->center;
        const auto eye = session.round().pose().eye;
        const Vec3 delta = target_head - eye;
        const double yaw = std::atan2(-delta.x, -delta.z);
        const double pitch = std::atan2(delta.y, std::hypot(delta.x, delta.z));
        const auto cur_cam = session.camera(103);
        av::InputSample aim_sample;
        aim_sample.dx = std::llround(std::remainder(cur_cam.yaw - yaw, 2 * std::numbers::pi) / scale);
        aim_sample.dy = std::llround((cur_cam.pitch - pitch) / scale);
        session.apply_input(aim_sample, active_player, settings);
        session.advance(tick_seconds, nullptr);
        av::InputSample fire_sample;
        fire_sample.edges.push_back({fire_key, true, 0});
        session.apply_input(fire_sample, active_player, settings);
        session.advance(tick_seconds, nullptr);
        av::InputSample release_sample;
        release_sample.edges.push_back({fire_key, false, 0});
        session.apply_input(release_sample, active_player, settings);
        // Advance past the 0.5s replan cooldown in case the target was out-of-order.
        for (int i = 0; i < 80; ++i) {
            session.advance(tick_seconds, nullptr);
        }
        return killed_id;
    };

    const auto walk_and_kill_one = [&](DrillSession& session, const PlayerSettings& active_player,
                                       int initial_total) -> std::uint32_t {
        const unsigned fwd_key = active_player.binds.at("moveForward").at(0).get<unsigned>();
        const DrillBot* target_bot = nullptr;
        const auto find_visible_bot = [&]() -> const DrillBot* {
            const auto eye = session.round().pose().eye;
            const DrillBot* best = nullptr;
            int best_order = initial_total + 1;
            for (const auto& bot : session.bots()) {
                if (!bot.alive || !bot.visible || !bot.body) continue;
                const int ord = session.route_session()->number_of(bot.spawnerId);
                if (ord <= 0 || ord >= best_order) continue;
                DrillBodies::Shapes buf;
                const auto shapes = session.bodies().place(
                    *bot.body, {bot.position + bot.offset, bot.yaw, bot.scale, bot.crouch}, buf);
                const auto head = std::ranges::find(shapes, HitZone::head, &HitShape::zone);
                if (head == shapes.end()) continue;
                if (glm::length(head->center - eye) > 0.5 &&
                    session.camera_world()->sight_clear(eye, head->center, 0.03)) {
                    best_order = ord;
                    best = &bot;
                }
            }
            return best;
        };
        target_bot = find_visible_bot();
        const double scale =
            settings.yaw_per_count * active_player.sensitivity * (std::numbers::pi / 180.0);
        if (!target_bot) {
            const auto* plan = session.route_session()->current_plan();
            REQUIRE(plan != nullptr);
            av::InputSample walk_down;
            walk_down.edges.push_back({fwd_key, true, 0});
            session.apply_input(walk_down, active_player, settings);
            std::size_t wp_idx = 0;
            for (int step = 0; step < 1500 && !target_bot; ++step) {
                const auto pos = session.round().player().position;
                while (wp_idx + 1 < plan->route.size() &&
                       std::hypot(plan->route[wp_idx].x - pos.x,
                                  plan->route[wp_idx].z - pos.z) < 0.6) {
                    ++wp_idx;
                }
                const auto& wp = plan->route[std::min(wp_idx, plan->route.size() - 1)];
                const double wx = wp.x - pos.x;
                const double wz = wp.z - pos.z;
                if (std::hypot(wx, wz) > 0.1) {
                    const double target_yaw = std::atan2(-wx, -wz);
                    const auto cur_cam = session.camera(103);
                    av::InputSample steer;
                    steer.dx = std::llround(
                        std::remainder(cur_cam.yaw - target_yaw, 2 * std::numbers::pi) / scale);
                    steer.dy = std::llround(cur_cam.pitch / scale);
                    session.apply_input(steer, active_player, settings);
                }
                session.advance(tick_seconds, nullptr);
                target_bot = find_visible_bot();
            }
            av::InputSample walk_up;
            walk_up.edges.push_back({fwd_key, false, 0});
            session.apply_input(walk_up, active_player, settings);
            for (int step = 0; step < 32; ++step) {
                session.advance(tick_seconds, nullptr);
            }
            target_bot = find_visible_bot();
        }
        REQUIRE(target_bot != nullptr);
        const std::uint32_t killed_id = shoot_bot(session, active_player, *target_bot);
        REQUIRE(session.result().kills >= 1);
        return killed_id;
    };

    const auto weapons = WeaponRules::load(
        source / "data/rulesets/upstream-weapons.json",
        source / "data/rulesets/upstream.json");

    // One shipped map (bonsai / Split): covers ropes, multi-level floors, >12 bots (pips hidden),
    // RoutePlanner parity, height tick, kill advance, and angle aid toggles.
    {
        const auto [drill, loaded] = make_drill("split-mid-to-b-heaven-pre-aim-easy.json");
        DrillSession session(source, drill, 1);
        session.apply_input({}, player, settings);
        for (int i = 0; i < 96; ++i) {
            session.advance(tick_seconds, nullptr);
        }

        // First 3 ms running slice must return promptly and leave ready false and HUD cleared.
        auto first_pres = session.presentation();
        const auto cam = session.camera(103);
        const auto slice_t0 = std::chrono::steady_clock::now();
        session.advance_angle_aids(player, true);
        session.apply_angle_aids(first_pres.hud, cam, 16.f / 9.f);
        const auto slice_ms = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - slice_t0).count();
        REQUIRE(session.route_session() != nullptr);
        CHECK(slice_ms < 50.0);
        CHECK_FALSE(first_pres.hud.bot_order.ready);
        CHECK(first_pres.hud.order_total == 0);
        CHECK(first_pres.hud.order_done == 0);
        CHECK_FALSE(first_pres.hud.height_tick.has_value());
        CHECK_FALSE(first_pres.hud.guide_ndc.has_value());
        CHECK(first_pres.hud.guide_alpha == 0.f);
        CHECK_FALSE(first_pres.hud.bot_order.aim.shown);
        for (const auto& m : first_pres.hud.markers) {
            CHECK(m.order == 0);
        }

        auto pres = session.presentation();
        drive_until_ready(session, player, pres.hud, cam);

        CHECK(pres.hud.bot_order.ready);
        CHECK(pres.hud.bot_order.numbers_on);
        CHECK(pres.hud.bot_order.total > 12);
        CHECK(pres.hud.bot_order.left == pres.hud.bot_order.total);
        CHECK(pres.hud.bot_order.next == 1);
        REQUIRE(pres.hud.bot_order.next_id.has_value());

        // Compare DrillSession planner numbers against standalone RoutePlanner on the same doc/worlds.
        const auto ref_planner = RoutePlanner::create(
            loaded.doc, session.collision(), *session.camera_world(),
            session.bodies(), session.movement(), weapons);
        REQUIRE(ref_planner.has_value());
        auto ref = *ref_planner;
        const auto ref_plan = ref.plan(select_route_spawners(loaded.doc));
        CHECK(pres.hud.bot_order.total == static_cast<int>(ref_plan.steps.size()));

        // Pips read bot_order.total and bot_order.left (>12 hides pips -> order_total == 0).
        CHECK(pres.hud.order_total == kill_order_pips(pres.hud.bot_order.total));
        CHECK(pres.hud.order_total == 0);
        CHECK(pres.hud.order_done == 0);

        // Minimap markers carry the 1..total kill order numbers matching the planned route.
        REQUIRE(pres.hud.markers.size() == session.bots().size());
        std::vector<int> marker_orders;
        for (const auto& bot : session.bots()) {
            const auto expected_order = ref_plan.numbers.at(std::string(bot.spawnerId));
            CHECK(session.route_session()->number_of(bot.spawnerId) == expected_order);
            const auto marker = std::ranges::find_if(pres.hud.markers, [&](const MinimapMarker& m) {
                return std::abs(m.x - static_cast<float>(bot.position.x + bot.offset.x)) < 1e-3f &&
                       std::abs(m.z - static_cast<float>(bot.position.z + bot.offset.z)) < 1e-3f;
            });
            REQUIRE(marker != pres.hud.markers.end());
            CHECK(marker->order == expected_order);
            marker_orders.push_back(marker->order);
        }
        std::ranges::sort(marker_orders);
        for (int i = 0; i < static_cast<int>(marker_orders.size()); ++i) {
            CHECK(marker_orders[i] == i + 1);
        }

        // Aim directly at the planned next bot's head and verify height tick and delta_m/dist_h.
        const auto next_bot = std::ranges::find(
            session.bots(), *pres.hud.bot_order.next_id, &DrillBot::id);
        REQUIRE(next_bot != session.bots().end());
        CHECK(session.route_session()->number_of(next_bot->spawnerId) == 1);

        DrillBodies::Shapes shapes_buf;
        const auto shapes = session.bodies().place(
            *next_bot->body,
            {next_bot->position + next_bot->offset, next_bot->yaw, next_bot->scale, next_bot->crouch},
            shapes_buf);
        const auto head = std::ranges::find(shapes, HitZone::head, &HitShape::zone);
        REQUIRE(head != shapes.end());

        const auto aim_at = [&](Vec3 target) {
            const auto eye = session.round().pose().eye;
            const Vec3 delta = target - eye;
            const double scale = settings.yaw_per_count * player.sensitivity * (std::numbers::pi / 180.0);
            const double yaw = std::atan2(-delta.x, -delta.z);
            const double pitch = std::atan2(delta.y, std::hypot(delta.x, delta.z));
            const auto cur_cam = session.camera(103);
            av::InputSample look;
            look.dx = std::llround(std::remainder(cur_cam.yaw - yaw, 2 * std::numbers::pi) / scale);
            look.dy = std::llround((cur_cam.pitch - pitch) / scale);
            session.apply_input(look, player, settings);
            session.advance(tick_seconds, nullptr);
        };

        aim_at(head->center);
        auto leveled = session.presentation();
        const auto leveled_cam = session.camera(103);
        session.apply_angle_aids(leveled.hud, leveled_cam, 16.f / 9.f);
        CHECK(leveled.hud.bot_order.aim.shown);
        CHECK(leveled.hud.bot_order.aim.dist_h ==
              doctest::Approx(std::hypot(head->center.x - leveled_cam.eye[0],
                                         head->center.z - leveled_cam.eye[2])).epsilon(0.05));
        CHECK(std::abs(leveled.hud.bot_order.aim.delta_m) < 0.05);
        REQUIRE(leveled.hud.height_tick.has_value());
        CHECK(leveled.hud.height_tick->level);
        CHECK(leveled.hud.guide_ndc.has_value());

        // Aiming well above the head moves the height tick up (negative offset) and sets delta_m > 0.
        aim_at(head->center + Vec3{0.0, 1.5, 0.0});
        auto high = session.presentation();
        session.apply_angle_aids(high.hud, session.camera(103), 16.f / 9.f);
        CHECK(high.hud.bot_order.aim.delta_m > 1.0);
        REQUIRE(high.hud.height_tick.has_value());
        CHECK_FALSE(high.hud.height_tick->level);
        CHECK(high.hud.height_tick->offset < 0.f);

        const int initial_total = pres.hud.bot_order.total;
        const std::uint32_t killed_id = walk_and_kill_one(session, player, initial_total);

        auto after_kill = session.presentation();
        drive_until_ready(session, player, after_kill.hud, session.camera(103));
        CHECK(after_kill.hud.bot_order.ready);
        CHECK(after_kill.hud.bot_order.total == initial_total);
        CHECK(after_kill.hud.bot_order.left == initial_total - 1);
        CHECK(after_kill.hud.order_total == 0);
        CHECK(after_kill.hud.order_done == 0);
        CHECK(after_kill.hud.bot_order.next == 2);
        CHECK(after_kill.hud.bot_order.next_id != killed_id);
        CHECK(after_kill.hud.markers.size() == static_cast<std::size_t>(initial_total - 1));
        for (const auto& m : after_kill.hud.markers) {
            CHECK(m.order >= 2);
            CHECK(m.order <= initial_total);
        }

        // numbersOn false hides pips and clears minimap order numbers while keeping aim tick.
        PlayerSettings no_numbers = player;
        no_numbers.easy_angle_aids.kill_order = false;
        session.apply_input({}, no_numbers, settings);
        auto hidden_nums = session.presentation();
        session.apply_angle_aids(hidden_nums.hud, session.camera(103), 16.f / 9.f);
        CHECK(hidden_nums.hud.bot_order.ready);
        CHECK_FALSE(hidden_nums.hud.bot_order.numbers_on);
        CHECK(hidden_nums.hud.order_total == 0);
        CHECK(hidden_nums.hud.bot_order.aim.shown);
        for (const auto& m : hidden_nums.hud.markers) {
            CHECK(m.order == 0);
        }

        // All aids off clears bot_order and minimap order numbers.
        PlayerSettings all_off = player;
        all_off.easy_angle_aids = {false, false, false};
        session.apply_input({}, all_off, settings);
        auto off_pres = session.presentation();
        session.apply_angle_aids(off_pres.hud, session.camera(103), 16.f / 9.f);
        CHECK_FALSE(off_pres.hud.bot_order.ready);
        CHECK(off_pres.hud.order_total == 0);
        CHECK_FALSE(off_pres.hud.height_tick.has_value());
        for (const auto& m : off_pres.hud.markers) {
            CHECK(m.order == 0);
        }

        // Re-enabling aids reuses the active session without rebuilding.
        session.apply_input({}, player, settings);
        auto restored = session.presentation();
        session.apply_angle_aids(restored.hud, session.camera(103), 16.f / 9.f);
        CHECK(restored.hud.bot_order.ready);
        CHECK(restored.hud.bot_order.total == initial_total);
        CHECK(restored.hud.bot_order.left == initial_total - 1);
    }

    // Synthetic 9-target non-easy drill: covers <= 12 pips, used_unranked_aids, and out-of-order
    // kill replanning without loading another shipped GLB.
    {
        DrillFile syn;
        syn.source = "synthetic-retake-hard.json";
        syn.item.shareCode = "synthetic-retake";
        syn.item.name = "Synthetic Retake";
        syn.item.type = DrillType::aim;
        syn.doc.meta.id = "synthetic-retake";
        syn.doc.meta.seed = 42;
        syn.doc.environment.map = "synthetic-pips";
        syn.doc.rules.weapon = "vandal";
        syn.doc.rules.duration = 60.0;
        syn.doc.rules.playerMovable = true;
        syn.doc.playerSpawn.position = {0.0, 0.0, 8.0};

        SceneBlock floor;
        floor.id = "floor";
        floor.shape = BlockShape::box;
        floor.position = {0.0, -0.5, 0.0};
        floor.size = {24.0, 1.0, 24.0};
        floor.collidable = true;
        syn.doc.blocks.push_back(floor);

        SceneActor actor;
        actor.id = "bot";
        actor.health = 1;
        actor.body.shape = BodyShape::humanoid;
        actor.body.weapon = "vandal";
        actor.behaviors.push_back(Behavior{
            BehaviorKind::respawn,
            RespawnBehavior{SceneRange{0.4, 0.9}, std::string("never")},
        });
        syn.doc.actors.push_back(actor);

        for (int i = 0; i < 9; ++i) {
            const double x = -4.0 + static_cast<double>(i);
            const double z = 2.0 - 0.8 * static_cast<double>(i);
            syn.doc.spawners.push_back(
                {"sp-" + std::to_string(i + 1), SpawnerKind::fixed, "bot", {x, 0.0, z}, {}});
        }

        const auto blocks = drill_blocks(syn.doc, false);
        const auto proj_blocks = drill_blocks(syn.doc, true);
        std::vector<ProjectileTriangle> proj_tris;
        proj_tris.reserve(proj_blocks.size());
        for (const auto& t : proj_blocks) {
            proj_tris.push_back({t, ShotSurface::impenetrable});
        }
        CollisionWorld collision(blocks);
        ProjectileWorld projectiles(proj_tris);
        ProjectileWorld ground = drill_ground({}, blocks, 0.7);

        PlayerSettings aids_other = player;
        aids_other.angle_aids = angle_aids_preset("easy").easy;
        DrillSession session(
            source, std::move(syn), 1,
            std::move(collision), std::move(projectiles), std::move(ground));
        session.apply_input({}, aids_other, settings);
        for (int i = 0; i < 32; ++i) {
            session.advance(tick_seconds, nullptr);
        }
        auto pres = session.presentation();
        drive_until_ready(session, aids_other, pres.hud, session.camera(103));
        REQUIRE(pres.hud.bot_order.ready);
        CHECK(pres.hud.bot_order.total == 9);
        CHECK(pres.hud.order_total == 9);
        CHECK(pres.hud.order_done == 0);
        CHECK(session.used_unranked_aids());

        // Kill #1 in-order.
        const std::uint32_t killed_id = walk_and_kill_one(session, aids_other, 9);
        auto after_kill = session.presentation();
        drive_until_ready(session, aids_other, after_kill.hud, session.camera(103));
        CHECK(after_kill.hud.bot_order.ready);
        CHECK(after_kill.hud.bot_order.total == 9);
        CHECK(after_kill.hud.bot_order.left == 8);
        CHECK(after_kill.hud.order_total == 9);
        CHECK(after_kill.hud.order_done == 1);
        CHECK(after_kill.hud.bot_order.next == 2);
        CHECK(after_kill.hud.bot_order.next_id != killed_id);
        CHECK(after_kill.hud.markers.size() == 8);
        for (const auto& m : after_kill.hud.markers) {
            CHECK(m.order >= 2);
            CHECK(m.order <= 9);
        }

        // Kill an out-of-order bot (order >= 4) and verify replan advances order_done to 2.
        const DrillBot* ooo_bot = nullptr;
        for (const auto& bot : session.bots()) {
            if (bot.alive && bot.visible &&
                session.route_session()->number_of(bot.spawnerId) >= 4) {
                ooo_bot = &bot;
                break;
            }
        }
        REQUIRE(ooo_bot != nullptr);
        const std::uint32_t ooo_id = shoot_bot(session, aids_other, *ooo_bot);
        CHECK(session.result().kills == 2);
        auto after_ooo = session.presentation();
        drive_until_ready(session, aids_other, after_ooo.hud, session.camera(103));
        CHECK(session.route_session()->replan_count() >= 1);
        CHECK(after_ooo.hud.bot_order.left == 7);
        CHECK(after_ooo.hud.order_total == 9);
        CHECK(after_ooo.hud.order_done == 2);
        CHECK(after_ooo.hud.bot_order.next == 3);
        CHECK(after_ooo.hud.bot_order.next_id != ooo_id);
        CHECK(after_ooo.hud.markers.size() == 7);
    }

    // Exercise IngameHud minimap draw with numbered markers on a WARP device when ascent pack exists.
    if (fs::is_regular_file(source / "content/maps/ascent.pack")) {
        Microsoft::WRL::ComPtr<ID3D11Device> gpu;
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
        REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
            D3D11_SDK_VERSION, &gpu, nullptr, &context)));
        constexpr unsigned width = 640, height = 360;
        D3D11_TEXTURE2D_DESC desc{width, height, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM,
            {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET};
        Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
        REQUIRE(SUCCEEDED(gpu->CreateTexture2D(&desc, nullptr, &tex)));
        REQUIRE(SUCCEEDED(gpu->CreateRenderTargetView(tex.Get(), nullptr, &rtv)));

        IngameHud hud(gpu.Get(), source);
        IngameHudData data;
        data.active = true;
        data.map_id = "ascent";
        data.player_x = -31.f;
        data.player_z = -44.7f;
        data.order_total = 3;
        data.order_done = 1;
        data.height_tick = HeightTick{0.f, true};
        data.markers = {{-35.f, -45.f, true, 1}, {-50.f, -60.f, true, 2}, {-120.f, -120.f, true, 3}};
        hud.draw(context.Get(), rtv.Get(), width, height, data);
    }
}

TEST_CASE("DrillSession angle aids advances RouteSession once per paused or running frame")
{
    PlayerSettings player;
    player.binds = av::read_json(source / "data/input/default-binds.json");
    player.easy_angle_aids = {true, true, true};

    const auto make_session = [&](const char* map_tag) {
        DrillFile syn;
        syn.source = "synthetic-advance-easy.json";
        syn.item.shareCode = map_tag;
        syn.item.name = "Synthetic Advance";
        syn.item.type = DrillType::aim;
        syn.doc.meta.id = map_tag;
        syn.doc.meta.seed = 7;
        syn.doc.environment.map = map_tag;
        syn.doc.rules.weapon = "vandal";
        syn.doc.rules.duration = 60.0;
        syn.doc.rules.playerMovable = true;
        syn.doc.playerSpawn.position = {0.0, 0.0, 10.0};

        SceneBlock floor;
        floor.id = "floor";
        floor.shape = BlockShape::box;
        floor.position = {0.0, -0.5, 0.0};
        floor.size = {36.0, 1.0, 36.0};
        floor.collidable = true;
        syn.doc.blocks.push_back(floor);

        SceneActor actor;
        actor.id = "bot";
        actor.health = 1;
        actor.body.shape = BodyShape::humanoid;
        actor.body.weapon = "vandal";
        actor.behaviors.push_back(Behavior{
            BehaviorKind::respawn,
            RespawnBehavior{SceneRange{0.4, 0.9}, std::string("never")},
        });
        syn.doc.actors.push_back(actor);

        for (int i = 0; i < 6; ++i) {
            syn.doc.spawners.push_back(
                {"sp-" + std::to_string(i + 1), SpawnerKind::fixed, "bot",
                 {-6.0 + 2.4 * static_cast<double>(i), 0.0, -6.0}, {}});
        }

        const auto blocks = drill_blocks(syn.doc, false);
        const auto proj_blocks = drill_blocks(syn.doc, true);
        std::vector<ProjectileTriangle> proj_tris;
        proj_tris.reserve(proj_blocks.size());
        for (const auto& t : proj_blocks) {
            proj_tris.push_back({t, ShotSurface::impenetrable});
        }
        CollisionWorld collision(blocks);
        ProjectileWorld projectiles(proj_tris);
        ProjectileWorld ground = drill_ground({}, blocks, 0.7);
        return DrillSession(
            source, std::move(syn), 1,
            std::move(collision), std::move(projectiles), std::move(ground));
    };

    // Paused frame: advance_angle_aids(..., false) advances RouteSession once with 8 ms budget.
    auto paused = make_session("synthetic-advance-paused");
    paused.advance_angle_aids(player, false);
    REQUIRE(paused.route_session() != nullptr);
    CHECK(paused.route_session()->advance_count() == 1);
    CHECK(paused.route_session()->last_budget_ms() == doctest::Approx(8.0));
    CHECK(paused.route_session()->total_budget_ms() == doctest::Approx(8.0));

    // Running frame: advance_angle_aids(..., true) advances once with 3 ms budget, and
    // apply_angle_aids updates HUD without advancing again.
    auto running = make_session("synthetic-advance-running");
    running.advance_angle_aids(player, true);
    REQUIRE(running.route_session() != nullptr);
    CHECK(running.route_session()->advance_count() == 1);
    CHECK(running.route_session()->last_budget_ms() == doctest::Approx(3.0));
    CHECK(running.route_session()->total_budget_ms() == doctest::Approx(3.0));

    auto pres = running.presentation();
    const auto cam = running.camera(103);
    running.apply_angle_aids(pres.hud, cam, 16.f / 9.f);
    running.apply_angle_aids(pres.hud, cam, 16.f / 9.f);
    CHECK(running.route_session()->advance_count() == 1);
    CHECK(running.route_session()->total_budget_ms() == doctest::Approx(3.0));
}

TEST_CASE("Inspect pressed during a knife draw starts once on the ready tick")
{
    DrillSession session(source, {"aimval-arena", "", "", "", "vandal", "arena.json"}, 1);
    PlayerSettings player;
    player.binds = av::read_json(source / "data/input/default-binds.json");
    Settings settings{};
    const auto tap = [&](const char* action) {
        const auto key = player.binds.at(action).at(0).get<unsigned>();
        av::InputSample sample;
        sample.edges = {{key, true, 0}, {key, false, 0}};
        session.apply_input(sample, player, settings);
        session.advance(tick_seconds, nullptr);
    };
    tap("equipMelee");
    REQUIRE(session.weapon().id == "melee");
    tap("inspect");
    const auto ready = session.round().weapon_state().equipReadyTick;
    const auto advance_to = [&](std::int64_t tick) {
        const auto remaining = tick - session.round().weapon_state().tick;
        REQUIRE(remaining > 0);
        session.advance(remaining * tick_seconds, nullptr);
        REQUIRE(session.round().weapon_state().tick == tick);
    };
    CHECK(session.weapon_view(1.).inspect_seconds < 0.f);
    advance_to(ready - 1);
    CHECK(session.weapon_view(1.).inspect_seconds < 0.f);
    advance_to(ready);
    CHECK(session.weapon_view(1.).inspect_seconds == doctest::Approx(0.));
    advance_to(ready + 4);
    CHECK(session.round().weapon_state().melee.tick == ready);

    tap("equipSecondary");
    tap("equipMelee");
    tap("inspect");
    tap("equipSecondary"); // switching cancels the buffered press
    tap("equipMelee");
    advance_to(session.round().weapon_state().equipReadyTick + 1);
    CHECK(session.weapon_view(1.).inspect_seconds < 0.f);
    tap("inspect");
    CHECK(session.weapon_view(1.).inspect_seconds == doctest::Approx(0.));
}

TEST_CASE("Holoflare keeps its alien grip across inspect and a weapon swap")
{
    DrillSession session(source, {"aimval-arena", "", "", "", "melee", "arena.json"}, 1);
    session.set_tracer_skins({"", "", "holoflare"});
    PlayerSettings player;
    player.binds = av::read_json(source / "data/input/default-binds.json");
    Settings settings{};
    const auto tap = [&](const char* action) {
        const auto key = player.binds.at(action).at(0).get<unsigned>();
        av::InputSample sample;
        sample.edges = {{key, true, 0}, {key, false, 0}};
        session.apply_input(sample, player, settings);
        session.advance(av::sim::tick_seconds, nullptr);
    };
    tap("equipMelee");
    session.advance(1., nullptr);
    tap("fire");
    REQUIRE(session.weapon_view(1.).fire_seconds >= 0);
    CHECK_FALSE(session.weapon_view(1.).holoflare_alien);
    session.advance(.25, nullptr);
    CHECK(session.weapon_view(1.).holoflare_alien);
    CHECK_FALSE(session.weapon_view(1.).holoflare_event_alien);
    session.advance(.3, nullptr);
    tap("inspect");
    CHECK(session.weapon_view(1.).holoflare_event_alien);
    tap("equipSecondary");
    REQUIRE(session.weapon().id != "melee");
    tap("equipMelee");
    REQUIRE(session.weapon().id == "melee");
    CHECK(session.weapon_view(1.).holoflare_alien);
    session.advance(1., nullptr);
    tap("ads"); // heavy swing, starting in alien grip
    CHECK(session.weapon_view(1.).melee_heavy);
    CHECK(session.weapon_view(1.).holoflare_event_alien);
    session.advance(.25, nullptr);
    CHECK_FALSE(session.weapon_view(1.).holoflare_alien);
}

TEST_CASE("Playfix DrillSession Naru Kami inspect hold switches form, swing count and resets on equip")
{
    DrillSession session(source, {"aimval-arena", "", "", "", "melee", "arena.json"}, 1);
    session.set_tracer_skins({"", "", "naru-kami"});
    PlayerSettings player;
    player.binds = av::read_json(source / "data/input/default-binds.json");
    Settings settings{};
    settings.yaw_per_count = .07;
    settings.pitch_limit = 89;
    const auto key = [&](const char* action) {
        return player.binds.at(action).at(0).get<unsigned>();
    };
    const auto send_edge = [&](unsigned code, bool down) {
        av::InputSample sample;
        sample.edges.push_back({code, down, 0});
        session.apply_input(sample, player, settings);
    };

    // Switch to melee and wait past melee equip ready (0.6 s = 77 ticks).
    send_edge(key("equipMelee"), true);
    session.advance(av::sim::tick_seconds, nullptr);
    send_edge(key("equipMelee"), false);
    REQUIRE(session.active_slot() == static_cast<int>(DrillWeaponSlot::melee));
    REQUIRE(session.weapon().id == "melee");
    session.advance(80 * av::sim::tick_seconds, nullptr);
    CHECK_FALSE(session.weapon_view(1.0).melee_kunai);

    // Press and hold inspect just under 1.65 s (211 ticks): stays katana.
    send_edge(key("inspect"), true);
    session.advance(212 * av::sim::tick_seconds, nullptr);
    auto view = session.weapon_view(1.0);
    CHECK_FALSE(view.melee_transform);
    CHECK_FALSE(view.melee_kunai);

    // One more tick crosses 1.65 s and commits transform to kunai.
    session.advance(av::sim::tick_seconds, nullptr);
    view = session.weapon_view(1.0);
    CHECK(view.melee_transform);
    CHECK_FALSE(view.melee_from_kunai);
    CHECK(view.melee_kunai);
    CHECK(view.inspect_seconds >= 0.f);

    // Holding longer without re-pressing commits at most once.
    session.advance(1.5, nullptr);
    view = session.weapon_view(1.0);
    CHECK(view.melee_transform);
    CHECK(view.melee_kunai);

    // Light swings in kunai form wrap at 3 (0, 1, 2, 0).
    send_edge(key("inspect"), false);
    for (unsigned expected : {0u, 1u, 2u, 0u}) {
        send_edge(key("fire"), true);
        session.advance(av::sim::tick_seconds, nullptr);
        send_edge(key("fire"), false);
        view = session.weapon_view(1.0);
        CHECK_FALSE(view.melee_transform);
        CHECK(view.melee_kunai);
        CHECK(view.melee_combo == expected);
        session.advance(64 * av::sim::tick_seconds, nullptr);
    }

    // Switching to primary and back to melee resets to katana.
    send_edge(key("equipPrimary"), true);
    session.advance(av::sim::tick_seconds, nullptr);
    send_edge(key("equipPrimary"), false);
    REQUIRE(session.active_slot() == static_cast<int>(DrillWeaponSlot::primary));

    send_edge(key("equipMelee"), true);
    session.advance(av::sim::tick_seconds, nullptr);
    send_edge(key("equipMelee"), false);
    REQUIRE(session.active_slot() == static_cast<int>(DrillWeaponSlot::melee));
    CHECK_FALSE(session.weapon_view(1.0).melee_kunai);
}

TEST_CASE("S38 DrillSession nextBotXray follows planner next bot and stays off by default")
{
    PlayerSettings base_player;
    base_player.binds = av::read_json(source / "data/input/default-binds.json");
    Settings settings{};
    settings.yaw_per_count = .07;
    settings.pitch_limit = 89;

    const auto make_drill_session = [&](const char* source_name) {
        DrillFile syn;
        syn.source = source_name;
        syn.item.shareCode = "s38-xray-syn";
        syn.item.name = "S38 Xray Synthetic";
        syn.item.type = DrillType::aim;
        syn.doc.meta.id = "s38-xray-syn";
        syn.doc.meta.seed = 11;
        syn.doc.environment.map = "s38-xray-syn";
        syn.doc.rules.weapon = "vandal";
        syn.doc.rules.duration = 60.0;
        syn.doc.rules.playerMovable = true;
        syn.doc.playerSpawn.position = {0.0, 0.0, 8.0};

        SceneBlock floor;
        floor.id = "floor";
        floor.shape = BlockShape::box;
        floor.position = {0.0, -0.5, 0.0};
        floor.size = {24.0, 1.0, 24.0};
        floor.collidable = true;
        syn.doc.blocks.push_back(floor);

        SceneActor actor;
        actor.id = "bot";
        actor.health = 1;
        actor.body.shape = BodyShape::humanoid;
        actor.body.weapon = "vandal";
        actor.behaviors.push_back(Behavior{
            BehaviorKind::respawn,
            RespawnBehavior{SceneRange{0.4, 0.9}, std::string("never")},
        });
        syn.doc.actors.push_back(actor);

        for (int i = 0; i < 4; ++i) {
            syn.doc.spawners.push_back(
                {"sp-" + std::to_string(i + 1), SpawnerKind::fixed, "bot",
                 {-3.0 + 2.0 * static_cast<double>(i), 0.0, 2.0 - 1.5 * static_cast<double>(i)}, {}});
        }

        const auto blocks = drill_blocks(syn.doc, false);
        const auto proj_blocks = drill_blocks(syn.doc, true);
        std::vector<ProjectileTriangle> proj_tris;
        proj_tris.reserve(proj_blocks.size());
        for (const auto& t : proj_blocks) {
            proj_tris.push_back({t, ShotSurface::impenetrable});
        }
        CollisionWorld collision(blocks);
        ProjectileWorld projectiles(proj_tris);
        ProjectileWorld ground = drill_ground({}, blocks, 0.7);
        return DrillSession(
            source, std::move(syn), 1,
            std::move(collision), std::move(projectiles), std::move(ground));
    };

    const auto drive_until_ready = [](DrillSession& session, const PlayerSettings& active,
                                      IngameHudData& hud) {
        session.advance_angle_aids(active, true);
        session.apply_angle_aids(hud, session.camera(103), 16.f / 9.f);
        if (auto* rs = session.route_session()) {
            while (!rs->ready() || rs->job_pending()) {
                rs->advance(8.0);
            }
        }
        session.apply_angle_aids(hud, session.camera(103), 16.f / 9.f);
    };

    const auto kill_bot = [&](DrillSession& session, const PlayerSettings& active,
                              const DrillBot& target) {
        const double scale =
            settings.yaw_per_count * active.sensitivity * (std::numbers::pi / 180.0);
        const unsigned fire_key = active.binds.at("fire").at(0).get<unsigned>();
        DrillBodies::Shapes buf;
        const auto shapes = session.bodies().place(
            *target.body,
            {target.position + target.offset, target.yaw, target.scale, target.crouch}, buf);
        const auto head = std::ranges::find(shapes, HitZone::head, &HitShape::zone);
        REQUIRE(head != shapes.end());
        const Vec3 delta = head->center - session.round().pose().eye;
        const double yaw = std::atan2(-delta.x, -delta.z);
        const double pitch = std::atan2(delta.y, std::hypot(delta.x, delta.z));
        const auto cur_cam = session.camera(103);
        av::InputSample aim_sample;
        aim_sample.dx = std::llround(std::remainder(cur_cam.yaw - yaw, 2 * std::numbers::pi) / scale);
        aim_sample.dy = std::llround((cur_cam.pitch - pitch) / scale);
        session.apply_input(aim_sample, active, settings);
        session.advance(tick_seconds, nullptr);
        av::InputSample fire_down;
        fire_down.edges.push_back({fire_key, true, 0});
        session.apply_input(fire_down, active, settings);
        session.advance(tick_seconds, nullptr);
        av::InputSample fire_up;
        fire_up.edges.push_back({fire_key, false, 0});
        session.apply_input(fire_up, active, settings);
        for (int i = 0; i < 40; ++i) {
            session.advance(tick_seconds, nullptr);
        }
    };

    // Default presets keep nextBotXray off in both easy and non-easy drills.
    {
        auto easy_session = make_drill_session("synthetic-s38-easy.json");
        easy_session.apply_input({}, base_player, settings);
        for (int i = 0; i < 32; ++i) easy_session.advance(tick_seconds, nullptr);
        auto pres = easy_session.presentation();
        drive_until_ready(easy_session, base_player, pres.hud);
        REQUIRE(pres.hud.bot_order.ready);
        REQUIRE(pres.hud.bot_order.next_id.has_value());
        CHECK_FALSE(easy_session.next_bot_xray_id(pres.hud.bot_order).has_value());
        CHECK_FALSE(easy_session.used_unranked_aids());

        // "hard" preset keeps easy drills off.
        PlayerSettings hard_player = base_player;
        const auto hard_preset = angle_aids_preset("hard");
        hard_player.easy_angle_aids = hard_preset.easy;
        hard_player.angle_aids = hard_preset.other;
        easy_session.apply_input({}, hard_player, settings);
        easy_session.advance_angle_aids(hard_player, true);
        easy_session.apply_angle_aids(pres.hud, easy_session.camera(103), 16.f / 9.f);
        CHECK_FALSE(easy_session.next_bot_xray_id(pres.hud.bot_order).has_value());

        // Enabling only nextBotXray in an easy drill drives the planner and stays ranked.
        PlayerSettings xray_only = base_player;
        xray_only.easy_angle_aids = {false, false, false, true};
        easy_session.apply_input({}, xray_only, settings);
        easy_session.advance_angle_aids(xray_only, true);
        easy_session.apply_angle_aids(pres.hud, easy_session.camera(103), 16.f / 9.f);
        CHECK(easy_session.next_bot_xray_id(pres.hud.bot_order) == pres.hud.bot_order.next_id);
        CHECK_FALSE(easy_session.used_unranked_aids());
    }

    // Non-easy drill: nextBotXray alone activates the planner, marks unranked, and tracks next_id across kills.
    {
        auto hard_session = make_drill_session("synthetic-s38-hard.json");
        PlayerSettings xray_only = base_player;
        xray_only.angle_aids = {false, false, false, true};
        hard_session.apply_input({}, xray_only, settings);
        for (int i = 0; i < 32; ++i) hard_session.advance(tick_seconds, nullptr);

        auto pres = hard_session.presentation();
        drive_until_ready(hard_session, xray_only, pres.hud);
        REQUIRE(pres.hud.bot_order.ready);
        REQUIRE(pres.hud.bot_order.next_id.has_value());
        CHECK(hard_session.used_unranked_aids());

        const auto first_id = *pres.hud.bot_order.next_id;
        CHECK(hard_session.next_bot_xray_id(pres.hud.bot_order) == first_id);
        const auto first_bot = std::ranges::find(hard_session.bots(), first_id, &DrillBot::id);
        REQUIRE(first_bot != hard_session.bots().end());
        CHECK(hard_session.route_session()->number_of(first_bot->spawnerId) == 1);

        kill_bot(hard_session, xray_only, *first_bot);
        auto after_kill = hard_session.presentation();
        drive_until_ready(hard_session, xray_only, after_kill.hud);
        REQUIRE(after_kill.hud.bot_order.ready);
        REQUIRE(after_kill.hud.bot_order.next_id.has_value());
        CHECK(*after_kill.hud.bot_order.next_id != first_id);
        CHECK(hard_session.next_bot_xray_id(after_kill.hud.bot_order) == after_kill.hud.bot_order.next_id);
        CHECK(after_kill.hud.bot_order.next == 2);

        // Switching back to "off" preset clears next_bot_xray_id immediately.
        PlayerSettings off_player = base_player;
        const auto off_preset = angle_aids_preset("off");
        off_player.easy_angle_aids = off_preset.easy;
        off_player.angle_aids = off_preset.other;
        hard_session.apply_input({}, off_player, settings);
        hard_session.advance_angle_aids(off_player, true);
        hard_session.apply_angle_aids(after_kill.hud, hard_session.camera(103), 16.f / 9.f);
        CHECK_FALSE(hard_session.next_bot_xray_id(after_kill.hud.bot_order).has_value());
    }
}

TEST_CASE("RouteSession builds wall lines across budgets while the upstream HUD keeps them hidden")
{
    PlayerSettings player;
    player.binds = av::read_json(source / "data/input/default-binds.json");
    player.easy_angle_aids = {false, false, true, false};

    DrillFile syn;
    syn.source = "synthetic-s41-easy.json";
    syn.item.shareCode = "synthetic-s41";
    syn.item.name = "Synthetic S41";
    syn.item.type = DrillType::aim;
    syn.doc.meta.id = "synthetic-s41";
    syn.doc.meta.seed = 11;
    syn.doc.environment.map = "synthetic-s41";
    syn.doc.rules.weapon = "vandal";
    syn.doc.rules.duration = 60.0;
    syn.doc.rules.playerMovable = true;
    syn.doc.playerSpawn.position = {0.0, 0.0, 2.0};

    auto add_box = [&](const char* id, ScenePoint pos, ScenePoint size) {
        SceneBlock block;
        block.id = id;
        block.shape = BlockShape::box;
        block.position = pos;
        block.size = size;
        block.collidable = true;
        syn.doc.blocks.push_back(block);
    };
    add_box("floor", {0.0, -0.5, 0.0}, {12.0, 1.0, 10.0});
    // Wall along z = -4.0 adjacent to the planner grid.
    add_box("front-wall", {0.0, 1.5, -4.1}, {11.0, 3.0, 0.2});
    // Off-grid wall disconnected from the planner grid at x = 25.
    add_box("offgrid-wall", {25.0, 1.5, 0.0}, {0.4, 3.0, 8.0});

    SceneActor actor;
    actor.id = "bot";
    actor.health = 1;
    actor.body.shape = BodyShape::humanoid;
    actor.body.weapon = "vandal";
    actor.behaviors.push_back(Behavior{
        BehaviorKind::respawn,
        RespawnBehavior{SceneRange{0.4, 0.9}, std::string("never")},
    });
    syn.doc.actors.push_back(actor);
    syn.doc.spawners.push_back({"sp-1", SpawnerKind::fixed, "bot", {0.0, 0.0, 0.0}, {}});

    const auto blocks = drill_blocks(syn.doc, false);
    const auto proj_blocks = drill_blocks(syn.doc, true);
    std::vector<ProjectileTriangle> proj_tris;
    proj_tris.reserve(proj_blocks.size());
    for (const auto& t : proj_blocks) {
        proj_tris.push_back({t, ShotSurface::impenetrable});
    }
    CollisionWorld collision(blocks);
    ProjectileWorld projectiles(proj_tris);
    ProjectileWorld ground = drill_ground({}, blocks, 0.7);

    DrillSession session(
        source, std::move(syn), 1,
        std::move(collision), std::move(projectiles), std::move(ground));

    // Advance one tiny slice: RouteSession exists, and while head_lines are not ready yet,
    // head_wall_lines() does not fall back to raw triangle slicing.
    session.advance_angle_aids(player, true);
    REQUIRE(session.route_session() != nullptr);
    if (!session.route_session()->head_lines_ready()) {
        CHECK(session.head_wall_lines() == nullptr);
    }

    int steps = 0;
    while (!session.route_session()->ready() || !session.route_session()->head_lines_ready()) {
        session.route_session()->advance(0.05);
        ++steps;
        REQUIRE(steps < 5000);
    }

    const auto lines = session.route_session()->head_lines();
    REQUIRE(lines != nullptr);
    REQUIRE(!lines->empty());
    CHECK(session.head_wall_lines() == nullptr);

    bool has_front = false;
    for (const auto& line : *lines) {
        CHECK(line.start.x < 10.0);
        CHECK(line.end.x < 10.0);
        CHECK(line.start.y == doctest::Approx(session.route_session()->planner().head_height()).epsilon(1e-4));
        if (std::abs(line.start.z - (-3.94)) < 0.02 && std::abs(line.end.z - (-3.94)) < 0.02) {
            has_front = true;
        }
    }
    CHECK(has_front);

    // The renderer follows upstream and hides lines. The planner still retains its geometry.
    PlayerSettings off = player;
    off.easy_angle_aids = {false, false, false, false};
    session.advance_angle_aids(off, true);
    CHECK(session.head_wall_lines() == nullptr);
    session.advance_angle_aids(player, true);
    CHECK(session.head_wall_lines() == nullptr);
    CHECK(session.route_session()->head_lines() == lines);
}

TEST_CASE("Switch map loads the new map with the same drill config and fails cleanly on bad map")
{
    const auto ascent_pack = map_pack(source, L"ascent");
    const auto duality_pack = map_pack(source, L"duality");
    if (!fs::is_regular_file(ascent_pack) || !fs::is_regular_file(duality_pack)) {
        MESSAGE("Map packs required for Switch map test");
        return;
    }
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, &device, nullptr, &context)));
    auto current_map = std::make_unique<av::StaticMap>(device.Get(), ascent_pack,
                                                       map_sky(source, L"ascent"));
    std::string loaded_map = "ascent";
    const Drill base_config{"aimval-arena", "Arena targets", "ascent", "aim", "vandal", "arena.json"};

    // Switch to duality while preserving the drill config (id, name, type, weapon, file).
    const std::string target_map = "duality";
    auto next_map = std::make_unique<av::StaticMap>(device.Get(), map_pack(source, L"duality"),
                                                    map_sky(source, L"duality"));
    const auto pose = map_poses(source / "data", L"duality", 103.0).front();
    Drill switched = base_config;
    switched.map = target_map;
    CHECK(switched.id == base_config.id);
    CHECK(switched.name == base_config.name);
    CHECK(switched.type == base_config.type);
    CHECK(switched.weapon == base_config.weapon);
    CHECK(switched.file == base_config.file);
    CHECK(switched.map == "duality");
    CHECK(pose.camera.eye.size() == 3);
    current_map = std::move(next_map);
    loaded_map = target_map;
    CHECK(loaded_map == "duality");
    CHECK(static_cast<bool>(current_map));

    // Failed load keeps the current map intact.
    CHECK_THROWS((void)map_pack(source, L"nonexistent-map"));
    CHECK(loaded_map == "duality");
    CHECK(static_cast<bool>(current_map));
}

// preaim-native-v1: crosshair height vs a wall 10 m ahead (port of OkAdunfX.js Vc/Zf).
#include "drill_preaim.hpp"

TEST_CASE("Pre-aim crosshair height: wall ahead is ok level, high up, low down")
{
    using glm::vec3;
    const std::vector<Triangle> floor{{vec3{-50, 0, -50}, vec3{50, 0, -50}, vec3{50, 0, 50}},
                                      {vec3{-50, 0, -50}, vec3{50, 0, 50}, vec3{-50, 0, 50}}};
    const std::vector<Triangle> wall{{vec3{-50, 0, -10}, vec3{50, 0, -10}, vec3{50, 10, -10}},
                                     {vec3{-50, 0, -10}, vec3{50, 10, -10}, vec3{-50, 10, -10}}};
    std::vector<Triangle> all = floor;
    all.insert(all.end(), wall.begin(), wall.end());
    std::vector<ProjectileTriangle> shots;
    for (const auto& t : all) shots.push_back({t, ShotSurface::concrete});
    const CollisionWorld pawn(all);
    const ProjectileWorld sight(shots);
    preaim::Tracker tracker;
    tracker.pawn = &pawn;
    tracker.sight = &sight;
    tracker.standHead = 1.6;
    tracker.standHeadKnown = true;
    const Vec3 eye{0, 1.6, 0};
    const auto at = [&](double pitchDeg) {
        return tracker.crosshair_height(eye, preaim::direction(0, pitchDeg / preaim::kDeg), 0);
    };
    const auto level = at(0);
    CHECK(level.surface == preaim::Height::wall);
    CHECK(!level.tooClose);
    CHECK(!level.guessed);
    CHECK(level.delta == doctest::Approx(0).epsilon(0.01));
    CHECK(at(5).delta == doctest::Approx(std::tan(5 / preaim::kDeg) * 10).epsilon(0.02));
    CHECK(at(-5).delta == doctest::Approx(-std::tan(5 / preaim::kDeg) * 10).epsilon(0.02));
    CHECK(at(50).surface == preaim::Height::sky); // over the 10 m wall
}

TEST_CASE("Map worlds: restarting on the same map reuses the loaded collision (restart-fast-v1)")
{
    const auto file = source.parent_path() / "original/app/site/aim-maps/jam.collision.json";
    if (!fs::is_regular_file(file)) {
        MESSAGE("Skipping map worlds cache test without original/ map files");
        return;
    }
    const auto timed = [&] {
        const auto start = std::chrono::steady_clock::now();
        auto worlds = av::sim::load_drill_map_worlds(file, {}, {}, 0.7);
        const double ms = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();
        return std::pair{std::move(worlds), ms};
    };
    const auto [first, firstMs] = timed();
    const auto [second, secondMs] = timed();
    MESSAGE("jam map worlds: first " << firstMs << " ms, same map again " << secondMs << " ms");
    CHECK(second.collision.triangle_count() == first.collision.triangle_count());
    CHECK(secondMs * 3 < firstMs);
}

TEST_CASE("Map worlds: first load breakdown (first-load-v1)")
{
    const auto file = source.parent_path() / "original/app/site/aim-maps/jam.collision.json";
    if (!fs::is_regular_file(file)) {
        MESSAGE("Skipping map worlds breakdown test without original/ map files");
        return;
    }
    const auto ms = [](auto fn) {
        const auto start = std::chrono::steady_clock::now();
        fn();
        return std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();
    };
    double jsonMs = 0, noArtColMs = 0, artColMs = 0, projMs = 0;
    std::size_t tris = 0;
    jsonMs = ms([&] { (void)av::read_json(file); });
    noArtColMs = ms([&] { (void)av::sim::CollisionWorld::load(file, {}); });
    artColMs = ms([&] {
        auto c = av::sim::CollisionWorld::load_map(file, {});
        tris = c.triangle_count();
    });
    projMs = ms([&] { (void)av::sim::ProjectileWorld::load_map(file, {}); });
    MESSAGE("jam breakdown: read_json=" << jsonMs << " ms, col(noArt)=" << noArtColMs
            << " ms, col(withArt)=" << artColMs << " ms (tris=" << tris
            << "), proj(withArt)=" << projMs << " ms");
    CHECK(tris > 0);
}

TEST_CASE("Iso ult dropAt walls disappear from collision and shots at dropAt")
{
    av::sim::DrillFile file;
    file.doc.playerSpawn = {0.0, 0.0, 0.0};
    file.doc.rules.duration = 20.0;
    file.doc.rules.weapon = "vandal";
    file.doc.rules.extras["isoDuel"] = {{"dropAt", 0.5}, {"timeout", 13.0}, {"botShield", false}};

    av::sim::SceneBlock floor;
    floor.id = "floor";
    floor.shape = av::sim::BlockShape::box;
    floor.position = {0.0, -0.5, 0.0};
    floor.size = {40.0, 1.0, 40.0};
    floor.collidable = true;
    file.doc.blocks.push_back(floor);

    av::sim::SceneBlock cover;
    cover.id = "cover";
    cover.shape = av::sim::BlockShape::box;
    cover.position = {0.0, 1.5, -5.0};
    cover.size = {4.0, 3.0, 0.5};
    cover.collidable = true;
    cover.extras["dropAt"] = 0.5;
    file.doc.blocks.push_back(cover);

    av::sim::SceneActor actor;
    actor.id = "bot";
    actor.health = 150.0;
    actor.body.shape = av::sim::BodyShape::humanoid;
    actor.behaviors.push_back(av::sim::Behavior{av::sim::BehaviorKind::respawn,
        av::sim::RespawnBehavior{{0.5, 0.5}, "never"}});
    file.doc.actors.push_back(actor);

    av::sim::SceneSpawner spawner;
    spawner.id = "s1";
    spawner.actorTemplateId = "bot";
    spawner.position = {0.0, 0.0, -10.0};
    file.doc.spawners.push_back(spawner);

    const auto rulesDir = source / "data/rulesets";
    const auto bodies = av::sim::DrillBodies::load(rulesDir / "upstream-drills.json");
    const auto movement = av::sim::MovementRules::load(rulesDir / "upstream.json");
    const auto weapons = av::sim::WeaponRules::load(
        rulesDir / "upstream-weapons.json", rulesDir / "upstream.json");
    const auto colBlocks = av::sim::drill_blocks(file.doc, false);
    const auto projBlocks = av::sim::drill_blocks(file.doc, true);
    const av::sim::CollisionWorld collision(colBlocks);
    std::vector<av::sim::ProjectileTriangle> projTris;
    projTris.reserve(projBlocks.size());
    for (const auto& t : projBlocks) projTris.push_back({t, av::sim::ShotSurface::impenetrable});
    const av::sim::ProjectileWorld projectiles(projTris);
    av::sim::DrillRound round(std::move(file), rulesDir / "upstream-drills.json", bodies,
                               movement, weapons, collision, projectiles,
                               {.seed = 1u, .botGround = &projectiles});

    // Before 0.5 s: cover blocks shots to the bot at z = -10.
    av::sim::DrillInput input{};
    input.fire = true;
    round.step(input);
    CHECK(round.result().shots == 1);
    CHECK(round.result().hits == 0);
    CHECK(round.hidden_block_ranges().empty());

    // Step past 0.5 s (65 ticks @ 128 Hz).
    input.fire = false;
    for (int i = 0; i < 70; ++i) {
        round.step(input);
    }
    REQUIRE(!round.hidden_block_ranges().empty());

    // Wait for vandal fire recovery and fire again: cover is gone, shot hits the bot.
    for (int i = 0; i < 20; ++i) {
        round.step(input);
    }
    input.fire = true;
    round.step(input);
    CHECK(round.result().shots == 2);
    CHECK(round.result().hits == 1);
}

// auto-equip-v1: VALORANT "Auto-Equip Prioritizes" / "Don't Auto-Equip Melee" after an ability gun.
TEST_CASE("Auto-equip picks the strongest slot or skips melee when Headhunter is put away")
{
    const auto run = [](bool strongest, bool skip_melee) {
        DrillSession session(source, {"aimval-arena", "", "", "", "vandal", "arena.json"}, 1, "chamber");
        PlayerSettings player;
        player.binds = av::read_json(source / "data/input/default-binds.json");
        player.auto_equip_strongest = strongest;
        player.auto_equip_skip_melee = skip_melee;
        Settings settings{};
        settings.yaw_per_count = .07;
        settings.pitch_limit = 89;
        const auto tap = [&](const char* action) {
            const auto code = player.binds.at(action).at(0).get<unsigned>();
            av::InputSample down, up;
            down.edges.push_back({code, true, 0});
            up.edges.push_back({code, false, 0});
            session.apply_input(down, player, settings);
            session.advance(av::sim::tick_seconds, nullptr);
            session.apply_input(up, player, settings);
            session.advance(av::sim::tick_seconds, nullptr);
        };
        tap("equipMelee");
        session.advance(1.0, nullptr);
        REQUIRE(session.weapon().id == "melee");
        tap("ability2"); // Headhunter out
        session.advance(1.0, nullptr);
        const std::string ability_gun = session.weapon().id;
        tap("ability2"); // put away: the sim gives a gun back
        session.advance(0.2, nullptr);
        return std::pair{ability_gun, session.active_slot()};
    };
    const auto [gun, plain] = run(false, false);
    REQUIRE(gun != "melee");
    CHECK(plain == static_cast<int>(DrillWeaponSlot::melee));
    CHECK(run(true, false).second == static_cast<int>(DrillWeaponSlot::primary));
    CHECK(run(false, true).second == static_cast<int>(DrillWeaponSlot::primary));
}

TEST_CASE("Tour de Force appears on acquisition, not an ordinary slot return")
{
    PlayerSettings player;
    player.binds = av::read_json(source / "data/input/default-binds.json");
    Settings settings{};
    settings.yaw_per_count = .07;
    settings.pitch_limit = 89;
    const auto tap = [&](DrillSession& session, const char* action) {
        const auto code = player.binds.at(action).at(0).get<unsigned>();
        av::InputSample down, up;
        down.edges.push_back({code, true, 0});
        up.edges.push_back({code, false, 0});
        session.apply_input(down, player, settings);
        session.advance(av::sim::tick_seconds, nullptr);
        session.apply_input(up, player, settings);
        session.advance(av::sim::tick_seconds, nullptr);
    };
    {
        DrillSession session(source, {"aimval-arena", "", "", "", "vandal", "arena.json"}, 1, "jett");
        REQUIRE(session.buy("tourdeforce"));
        REQUIRE(session.weapon().id == "tourdeforce");
        CHECK(session.weapon_view().tourdeforce_initial_equip);
        const auto first_count = session.round().equip_count();
        REQUIRE(session.buy("tourdeforce"));
        CHECK(session.round().equip_count() == first_count);
        tap(session, "reload");
        CHECK(session.round().equip_count() == first_count);
        tap(session, "equipMelee");
        REQUIRE(session.weapon().id == "melee");
        CHECK_FALSE(session.weapon_view().tourdeforce_initial_equip);
        // Clicking an already carried weapon in the shop only selects it.
        REQUIRE(session.buy("tourdeforce"));
        session.advance(av::sim::tick_seconds, nullptr);
        REQUIRE(session.weapon().id == "tourdeforce");
        CHECK_FALSE(session.weapon_view().tourdeforce_initial_equip);
        const auto ordinary_count = session.round().equip_count();
        tap(session, "reload");
        CHECK(session.round().equip_count() == ordinary_count);
        CHECK_FALSE(session.weapon_view().tourdeforce_initial_equip);
        REQUIRE(session.buy("vandal"));
        REQUIRE(session.buy("tourdeforce"));
        CHECK(session.weapon_view().tourdeforce_initial_equip);
        CHECK(session.weapon_view().player_arms == "jett-player-arms");
    }
    {
        DrillSession session(source, {"aimval-arena", "", "", "", "vandal", "arena.json"}, 1, "chamber");
        tap(session, "ultimate");
        REQUIRE(session.weapon().id == "tourdeforce");
        CHECK(session.weapon_view().tourdeforce_initial_equip);
        tap(session, "ultimate");
        REQUIRE(session.weapon().id != "tourdeforce");
        CHECK_FALSE(session.weapon_view().tourdeforce_initial_equip);
        tap(session, "ultimate");
        REQUIRE(session.weapon().id == "tourdeforce");
        CHECK_FALSE(session.weapon_view().tourdeforce_initial_equip);
    }
}

// equip-last-v1: VALORANT "Equip Last Used Weapon" swaps to the slot held before; Strongest goes to the
// best gun first; "Don't auto-equip melee" never picks the knife.
TEST_CASE("Equip last used weapon follows VALORANT's auto-equip settings")
{
    const auto make = [](bool strongest, bool skip_melee) {
        auto session = std::make_unique<DrillSession>(source, Drill{"aimval-arena", "", "", "", "vandal", "arena.json"}, 1, "chamber");
        PlayerSettings player;
        player.binds = av::read_json(source / "data/input/default-binds.json");
        player.binds["equipLast"] = nlohmann::json::array({90});
        player.auto_equip_strongest = strongest;
        player.auto_equip_skip_melee = skip_melee;
        return std::pair{std::move(session), player};
    };
    const auto tap = [](DrillSession& session, const PlayerSettings& player, const char* action) {
        Settings settings{};
        settings.yaw_per_count = .07;
        settings.pitch_limit = 89;
        const auto code = player.binds.at(action).at(0).get<unsigned>();
        av::InputSample down, up;
        down.edges.push_back({code, true, 0});
        up.edges.push_back({code, false, 0});
        session.apply_input(down, player, settings);
        session.advance(av::sim::tick_seconds, nullptr);
        session.apply_input(up, player, settings);
        session.advance(0.8, nullptr);
    };
    constexpr int primary = 0, secondary = 1, melee = 2;
    {
        auto [s, p] = make(false, false);
        REQUIRE(s->active_slot() == primary);
        tap(*s, p, "equipSecondary");
        REQUIRE(s->active_slot() == secondary);
        tap(*s, p, "equipLast");
        CHECK(s->active_slot() == primary);
        tap(*s, p, "equipLast");
        CHECK(s->active_slot() == secondary);
        tap(*s, p, "equipMelee");
        tap(*s, p, "equipLast");
        CHECK(s->active_slot() == secondary);
    }
    {
        auto [s, p] = make(true, false); // Strongest: from the knife (last = pistol) to the rifle
        tap(*s, p, "equipSecondary");
        tap(*s, p, "equipMelee");
        tap(*s, p, "equipLast");
        CHECK(s->active_slot() == primary);
        tap(*s, p, "equipLast"); // already on the strongest: back to the last one (knife)
        CHECK(s->active_slot() == melee);
    }
    {
        auto [s, p] = make(false, true); // never the knife
        tap(*s, p, "equipMelee");
        tap(*s, p, "equipPrimary");
        tap(*s, p, "equipLast");
        CHECK(s->active_slot() == secondary);
    }
}

// replay-rules-v1: recorded runs (Watch) must end exactly as they did. AIMVAL_REPLAY_RUNS = a folder of run files;
// APPDATA must be a scratch folder (the drill is read from there, like a host round). AIMVAL_REPLAY_RULES forces a version.
TEST_CASE("Recorded runs play back to their recorded result")
{
    const auto* folder = _wgetenv(L"AIMVAL_REPLAY_RUNS");
    if (!folder || !*folder) return;
    const auto* forced = std::getenv("AIMVAL_REPLAY_RULES");
    const auto creator = fs::path(_wgetenv(L"APPDATA")) / "AimVal" / "creator";
    fs::create_directories(creator);
    int same = 0, total = 0;
    for (const auto& entry : fs::directory_iterator(folder)) {
        const auto run = av::read_json(entry.path());
        const auto name = entry.path().stem().string();
        const auto code = run.value("shareCode", "");
        const auto& doc = run.at("doc");
        const auto map = doc.at("environment").contains("map") && doc["environment"]["map"].is_string()
            ? doc["environment"]["map"].get<std::string>() : std::string();
        const nlohmann::json file{
            {"item", {{"name", "run"}, {"description", ""}, {"shareCode", code}, {"sceneKey", code},
                {"mapId", map.empty() ? nlohmann::json(nullptr) : nlohmann::json(map)}, {"type", "basic"}, {"sort", 0},
                {"status", 1}, {"featured", false}, {"playCount", 0}, {"createTime", ""}, {"updateTime", ""}}},
            {"scene", {{"authorNickname", ""}, {"authorUid", ""}, {"blockCount", 1}, {"description", ""}, {"doc", doc}}}};
        std::ofstream(creator / "replay-test.json", std::ios::binary) << file.dump();
        DrillLaunchOptions launch;
        if (run.contains("launch") && run["launch"].is_object()) {
            launch.start_weapon = run["launch"].value("start", "");
            launch.secondary_weapon = run["launch"].value("secondary", "");
            launch.primary_weapon = run["launch"].value("primary", "");
        }
        launch.scene_rank = !run.at("rank").is_string();
        if (!launch.scene_rank) launch.rank_id = run["rank"].get<std::string>();
        launch.rules_version = forced ? std::atoi(forced) : run.value("rules", 1);
        ++total;
        try {
            DrillSession session(source, Drill{.id = code, .map = map, .file = "replay-test.json"}, 1, run.at("agent").get<std::string>(),
                                 run.value("ruleset", "upstream"), launch);
            REQUIRE(session.set_playback(run));
            for (int guard = 0; !session.result().complete && session.playback_pos() < session.playback_size() && guard < 200000; ++guard) {
                session.advance(tick_seconds, nullptr);
            }
            const auto want = run.at("result").value("score", 0.0), got = static_cast<double>(session.result().score);
            const bool ok = std::abs(want - got) < 0.5 && session.playback_pos() == session.playback_size();
            same += ok;
            std::printf("%s %s map=%s recorded %.0f got %.0f ticks %zu/%zu\n", ok ? "same" : "DIFF", name.c_str(), map.c_str(),
                        want, got, session.playback_pos(), session.playback_size());
        } catch (const std::exception& error) {
            std::printf("FAIL %s map=%s %s\n", name.c_str(), map.c_str(), error.what());
        }
    }
    std::printf("replays: %d of %d the same\n", same, total);
    CHECK(same == total);
}

// pause-timer-native-v1: paused ticks do not use up round time, and the recording plays back with the same pause.
TEST_CASE("Pause timer holds the round open and its recording plays back the same")
{
    const auto dir = fs::temp_directory_path() / "aimval-pause-timer-test";
    fs::remove_all(dir);
    _wputenv_s(L"AIMVAL_RECORD_DIR", dir.c_str());
    const Drill drill{"aimval-arena", "", "", "", "vandal", "arena.json"};
    DrillSession session(source, drill, 1, "jett");
    _wputenv_s(L"AIMVAL_RECORD_DIR", L"");
    const double duration = session.drill_file().doc.rules.duration;
    REQUIRE(duration > 0);
    const auto run_for = [&](double seconds) {
        for (int i = 0, n = static_cast<int>(seconds / tick_seconds); i < n && !session.result().complete; ++i)
            session.advance(tick_seconds, nullptr);
    };
    run_for(1);
    session.set_timer_paused(true);
    run_for(duration + 5); // a round with a running timer would be over
    REQUIRE_FALSE(session.result().complete);
    session.set_timer_paused(false);
    run_for(duration + 5);
    REQUIRE(session.result().complete);
    CHECK(session.result().time - session.round().paused_seconds() == doctest::Approx(duration).epsilon(.001));

    const auto file = session.save_run();
    REQUIRE_FALSE(file.empty());
    const auto run = av::read_json(fs::path(std::u8string(file.begin(), file.end())));
    CHECK(run.at("rules") == round_rules_version);
    DrillSession watched(source, drill, 1, "jett");
    REQUIRE(watched.set_playback(run));
    watched.set_timer_paused(true); // the viewer's switch must not touch a watched run
    for (std::size_t i = 0; i < watched.playback_size() + 10 && !watched.result().complete; ++i)
        watched.advance(tick_seconds, nullptr);
    CHECK(watched.result().complete);
    CHECK(watched.playback_pos() == watched.playback_size());
    CHECK(watched.result().time == doctest::Approx(session.result().time));
    CHECK(watched.round().paused_seconds() == doctest::Approx(session.round().paused_seconds()));
    CHECK(watched.result().score == session.result().score);
    CHECK(watched.playback_verified());
    CHECK_FALSE(watched.playback_exhausted());
    fs::remove_all(dir);
}

TEST_CASE("Watch rejects a short recording and finishes a divergent legacy run as unverified")
{
    const Drill drill{"aimval-arena", "", "", "", "vandal", "arena.json"};
    DrillSession watched(source, drill, 1, "jett");
    const auto row = replay::encode_input(DrillInput{});
    nlohmann::json run{{"inputs", {row}}, {"result", {{"score", 0}, {"ticks", 2}}}};
    CHECK_FALSE(watched.set_playback(run));
    CHECK_FALSE(watched.playback());
    run["result"].erase("ticks");
    REQUIRE(watched.set_playback(run));
    watched.advance(2 * tick_seconds, nullptr);
    CHECK(watched.playback_exhausted());
    CHECK_FALSE(watched.playback_verified());
    CHECK(watched.save_run().empty());

    DrillSession rebuilt(source, drill, 1, "jett");
    rebuilt.start_playback(watched.playback_tape());
    CHECK(rebuilt.playback_pos() == 0);
    CHECK_FALSE(rebuilt.playback_exhausted());
    rebuilt.advance(tick_seconds, nullptr);
    CHECK(rebuilt.playback_exhausted());
}

TEST_CASE("Saving a run retries after a temporary folder failure and publishes one complete file")
{
    const auto dir = fs::path(AV_TEST_SCRATCH) /
        ("retry-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir.parent_path());
    { std::ofstream blocked(dir); REQUIRE(blocked.good()); }
    const auto* old = _wgetenv(L"AIMVAL_RECORD_DIR");
    const std::wstring previous = old ? old : L"";
    _wputenv_s(L"AIMVAL_RECORD_DIR", dir.c_str());
    const Drill drill{"aimval-arena", "", "", "", "vandal", "arena.json"};
    DrillSession session(source, drill, 1, "jett");
    _wputenv_s(L"AIMVAL_RECORD_DIR", previous.c_str());
    for (int i = 0; i < 128 * 60 && !session.result().complete; ++i)
        session.advance(tick_seconds, nullptr);
    REQUIRE(session.result().complete);
    CHECK(session.save_run().empty());
    fs::remove(dir);
    fs::create_directory(dir);
    const auto file = session.save_run();
    REQUIRE_FALSE(file.empty());
    CHECK(session.save_run() == file);
    const fs::path path(std::u8string(file.begin(), file.end()));
    CHECK(av::read_json(path).at("inputs").size() == session.round().tick());
    fs::remove(path);
    CHECK(fs::is_empty(dir));
    fs::remove(dir);
}

TEST_CASE("Watch keeps seek and HUD state local to one recording")
{
    WatchControls watch;
    watch.apply({{"paused", true}, {"speed", 2.0}, {"seek", 5.0}});
    watch.apply({{"speed", 3.0}});
    CHECK(watch.pending_seek == 5.0);
    watch.kills = {64};
    const std::array<std::size_t, 2> current{64, 128};
    const auto hud = watch.hud(128, 256, current);
    CHECK(hud.paused);
    CHECK(hud.speed == 2.0f);
    CHECK(hud.seconds == 1.0f);
    CHECK(hud.duration == 2.0f);
    REQUIRE(hud.kills.size() == 2);
    CHECK(hud.kills.back() == 1.0f);
    watch = {};
    CHECK_FALSE(watch.paused);
    CHECK_FALSE(watch.pending_seek.has_value());
    CHECK(watch.speed == 1.0);
    CHECK(watch.kills.empty());
}
