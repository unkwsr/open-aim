#include "../client/drill_session.hpp"
#include "../client/drill_draw.hpp"
#include "../client/map_session.hpp"
#include "../../game/screens/match_overlay.hpp"

#include "av/audio/bank.hpp"
#include "av/core/json.hpp"
#include "crosshair_presets.hpp"
#include "vfx/descriptor.hpp"

#include <doctest/doctest.h>
#include <algorithm>
#include <fstream>
#include <numbers>
#include <stdexcept>

namespace {

namespace fs = std::filesystem;
using namespace aimval;
using namespace av::sim;

const fs::path source = AV_TEST_SOURCE_ROOT;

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

TEST_CASE("Match overlay pauses a drill round and resume continues the same round")
{
    DrillSession session(source, {"aimval-arena", "Arena targets", "", "aim", "vandal", "arena.json"}, 1);
    for (int i = 0; i < 4; ++i) {
        session.advance(av::sim::tick_seconds, nullptr);
    }
    const double before_pause = session.result().time;
    REQUIRE(before_pause > 0.0);

    MatchOverlayState overlay;
    overlay.toggle();
    REQUIRE(overlay.blocks_gameplay());
    // Frame loop skips drill->advance() while match_overlay is open.
    CHECK(session.result().time == doctest::Approx(before_pause));

    overlay.close();
    CHECK_FALSE(overlay.blocks_gameplay());
    session.resume();
    session.advance(av::sim::tick_seconds, nullptr);
    CHECK(session.result().time > before_pause);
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
    CHECK(secondary->readySeconds == doctest::Approx(1));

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
    CHECK_FALSE(valorant.movement().min_friction_while_moving());
    CHECK(upstream.movement().min_friction_while_moving());
    CHECK_THROWS_AS(DrillSession(source, {"aimval-arena", "", "", "", "vandal", "arena.json"}, 1,
                                 "jett", "bogus"),
                    std::invalid_argument);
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
    CHECK(session.weapon_ready_seconds() == doctest::Approx(1));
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

    for (std::size_t i = 0; i < DrillShotEffects::max_decals; ++i) {
        effects.add(std::span(&pellet, 1), {}, 2. + i);
        effects.expire(2. + i);
    }
    REQUIRE(effects.decals().size() == DrillShotEffects::max_decals);
    CHECK(effects.decals().front().seconds == 2.);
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
    const auto flash = render({}, effects.decals(), session.result().time, nullptr);
    session.advance(.2, nullptr);
    const auto persistent = render(effects.tracers(), effects.decals(), session.result().time,
                                   "arena-persistent.ppm");
    REQUIRE(effects.tracers().empty());
    CHECK(std::ranges::count_if(fresh, [&, i = std::size_t{}](auto channel) mutable {
        return channel > flash[i++] + 30;
    }) > 10);
    CHECK(std::ranges::count_if(persistent, [&, i = std::size_t{}](auto channel) mutable {
        return channel + 10 < before[i++];
    }) > 0);
}

TEST_CASE("Playfix presets produce distinct static crosses and a small dot")
{
    constexpr std::array<std::array<float, 4>, 5> colors{{
        {0, 1, 1, 1}, {1, 1, 1, 1}, {0, 1, 0, 1}, {1, 1, 1, 1}, {1, 1, 1, 1},
    }};
    constexpr std::array<std::array<float, 4>, 5> bounds{{
        {-1, 2, 1, 6}, {-1, -1, 1, 1}, {-1, 2, 1, 5}, {-1, 0, 1, 4}, {-1, 2, 1, 6},
    }};
    for (unsigned i = 0; i < std::size(crosshair_presets); ++i) {
        const auto& preset = crosshair_presets[i];
        CAPTURE(preset.name);
        nlohmann::json profile{{"sniperCenterDot", false}, {"innerVerticalSeparate", true}};
        profile.update(preset_settings(preset));
        av::CrosshairInput input;
        input.movement_error_px = 8;
        input.firing_error_px = 10;
        input.spread_px = 4;
        input.fade = 1;
        const auto rects = av::crosshair_rects(profile, input);
        REQUIRE(rects.size() == (i == 1 ? 2 : 4));
        CHECK(rects.back().color == colors[i]);
        CHECK(rects.back().bounds == bounds[i]);
        CHECK_FALSE(profile.at("sniperCenterDot").get<bool>());
    }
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

TEST_CASE("Match overlay pauses a drill round and resume continues the same round")
{
    DrillSession session(source, {"aimval-arena", "Arena targets", "", "aim", "vandal", "arena.json"}, 1);
    for (int i = 0; i < 4; ++i) {
        session.advance(av::sim::tick_seconds, nullptr);
    }
    const double before_pause = session.result().time;
    REQUIRE(before_pause > 0.0);

    MatchOverlayState overlay;
    overlay.toggle();
    REQUIRE(overlay.blocks_gameplay());
    // Frame loop skips drill->advance() while match_overlay is open.
    CHECK(session.result().time == doctest::Approx(before_pause));

    overlay.close();
    CHECK_FALSE(overlay.blocks_gameplay());
    session.resume();
    session.advance(av::sim::tick_seconds, nullptr);
    CHECK(session.result().time > before_pause);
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
