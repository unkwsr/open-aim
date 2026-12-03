#include "../client/drill_session.hpp"
#include "../client/drill_draw.hpp"

#include "av/audio/bank.hpp"
#include "av/core/json.hpp"
#include "crosshair_presets.hpp"
#include "vfx/descriptor.hpp"

#include <doctest/doctest.h>
#include <algorithm>
#include <fstream>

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
