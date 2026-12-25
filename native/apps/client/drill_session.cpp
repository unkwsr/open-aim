#include "drill_session.hpp"

#include "av/core/path_text.hpp"
#include "av/core/custom_skins.hpp"
#include "av/core/skin_levels.hpp"
#include "map_session.hpp"

#include "av/core/log.hpp"
#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"
#include "av/core/kill_stage.hpp"
#include "av/core/melee_motion.hpp"
#include "crouch_toggle.hpp"
#include "scroll_input.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <format>
#include <numbers>
#include <stdexcept>
#include <glm/geometric.hpp>
#include <chrono>
#include <fstream>

namespace aimval {
namespace {

// track-moves-v1: the abilities (C, Q, E, X) that only move the player: Flow, Updraft, Tailwind, High Gear.
std::array<bool, 4> moving_slots(av::sim::AgentId agent)
{
    switch (agent) {
    case av::sim::AgentId::hush: return {true, false, false, false};
    case av::sim::AgentId::jett: return {false, true, true, false};
    case av::sim::AgentId::neon: return {false, false, true, false};
    default: return {};
    }
}

// Kills since the game started, across rounds (skin state source totalKills). Replays do not count.
std::uint64_t& session_total_kills()
{
    static std::uint64_t kills = 0;
    return kills;
}

// contrail-v1: OkAdunfX.js Ir/Zc, contrailBolt (Operator), contrailLever (Marshal),
// contrailDs (Outlaw). Seconds match contrail_lifetime in contrail_vfx.cpp.
std::uint8_t contrail_class(std::string_view weapon)
{
    if (weapon == "operator") return 1;
    if (weapon == "marshal") return 2;
    if (weapon == "outlaw") return 3;
    return 0;
}

double contrail_life(std::uint8_t kind)
{
    return kind == 1 ? 1.5 : kind ? 1.0 : 0.0;
}

namespace fs = std::filesystem;
using namespace av::sim;
constexpr double radians = std::numbers::pi / 180;
std::atomic<std::uint64_t> next_effects_epoch{1};

// utf8-paths-v1: JSON text must be UTF-8; path::string() is not on every PC.
static std::string utf8_text(const fs::path& path)
{
    const auto text = path.generic_u8string();
    return {text.begin(), text.end()};
}

fs::path scenario_path(const fs::path& root, const fs::path& name)
{
    if (name.has_parent_path() || name.extension() != ".json") {
        throw std::runtime_error("Invalid scenario filename");
    }
    // Creator exports are saved beside the player's settings and play through
    // the same drill loader as the shipped scenarios.
    if (const auto* appdata = _wgetenv(L"APPDATA"); appdata && *appdata) {
        const auto creator = fs::path(appdata) / "AimVal" / "creator" / name;
        std::error_code error;
        if (fs::is_regular_file(creator, error)) {
            return creator;
        }
    }
    for (auto dir = root; !dir.empty(); dir = dir.parent_path()) {
        const auto upstream = _wgetenv(L"AIMVAL_UPSTREAM");
        const auto folder = upstream && *upstream ? fs::path(upstream)
                                                   : dir / ".upstream/open-aim";
        const auto candidate = folder / "scenarios" / name;
        if (fs::is_regular_file(candidate)) {
            return candidate;
        }
        if (dir == dir.root_path()) {
            break;
        }
    }
    throw std::runtime_error("Missing scenario: " + av::path_text(name));
}

DrillFile load_client_drill(const fs::path& root, const Drill& drill)
{
    if (drill.id != "aimval-arena") {
        return load_drill(scenario_path(root, drill.file));
    }
    DrillFile local;
    local.item.shareCode = drill.id;
    local.doc = parse_scene_doc(av::read_json(root / "data/drills/arena.json"), drill.file);
    local.warnings = validate_scene_doc(local.doc, drill.file);
    return local;
}

DrillFile apply_client_launch(DrillFile loaded, const DrillLaunchOptions& launch)
{
    if (launch.aim_rush) {
        apply_aim_rush_picks(loaded, *launch.aim_rush);
    }
    if (launch.tweaks) {
        apply_drill_tweaks(loaded, *launch.tweaks);
    }
    if (!launch.start_weapon.empty() && loaded.doc.rules.weapon != "melee") {
        loaded.doc.rules.weapon = launch.start_weapon;
    }
    return loaded;
}

// run-replay-v1: one tick's input, every field DrillRound::step reads.
nlohmann::json encode_run_input(const DrillInput& in)
{
    const auto& m = in.movement;
    auto row = nlohmann::json::array({m.view.yaw, m.view.pitch, m.forward, m.strafe,
        (m.jump ? 1 : 0) | (m.crouch ? 2 : 0) | (m.walk ? 4 : 0) | (in.fire ? 8 : 0) | (in.reload ? 16 : 0)
            | (in.alternate ? 32 : 0) | (in.inspect ? 64 : 0) | (in.inspectHeld ? 128 : 0)
            | (in.naruKami ? 256 : 0) | (in.kuronamiMelee ? 512 : 0) | (in.ability1 ? 1024 : 0)
            | (in.ability1Held ? 2048 : 0) | (in.ability2 ? 4096 : 0) | (in.ability3 ? 8192 : 0)
            | (in.ultimate ? 16384 : 0) | (in.glide ? 32768 : 0) | (in.weaponSelect ? 65536 : 0)
            | (in.use ? 131072 : 0),
        in.zoom ? nlohmann::json(*in.zoom) : nlohmann::json(nullptr), in.meleeSwingCount});
    if (in.formSwap[0] > 0) row.push_back(in.formSwap); // knife-forms-v1
    return row;
}

DrillInput decode_run_input(const nlohmann::json& a)
{
    DrillInput in;
    in.movement.view = {a[0].get<double>(), a[1].get<double>()};
    in.movement.forward = a[2].get<double>();
    in.movement.strafe = a[3].get<double>();
    const auto f = a[4].get<std::uint32_t>();
    in.movement.jump = f & 1; in.movement.crouch = f & 2; in.movement.walk = f & 4; in.fire = f & 8;
    in.reload = f & 16; in.alternate = f & 32; in.inspect = f & 64; in.inspectHeld = f & 128;
    in.naruKami = f & 256; in.kuronamiMelee = f & 512; in.ability1 = f & 1024; in.ability1Held = f & 2048;
    in.ability2 = f & 4096; in.ability3 = f & 8192; in.ultimate = f & 16384; in.glide = f & 32768;
    in.weaponSelect = f & 65536; in.use = f & 131072;
    if (!a[5].is_null()) in.zoom = a[5].get<int>();
    in.meleeSwingCount = a[6].get<unsigned>();
    if (a.size() > 7) in.formSwap = a[7].get<std::array<double, 2>>();
    return in;
}

DrillFile prepare_client_drill(const fs::path& root, const Drill& drill,
                               const DrillLaunchOptions& launch)
{
    return apply_client_launch(load_client_drill(root, drill), launch);
}

ProjectileWorld projectile_world(const fs::path& collision, std::span<const Triangle> blocks)
{
    if (!collision.empty()) {
        return ProjectileWorld::load_map(collision, blocks);
    }
    std::vector<ProjectileTriangle> triangles;
    for (const auto& block : blocks) {
        triangles.push_back({block, ShotSurface::impenetrable});
    }
    return ProjectileWorld(triangles);
}

// port: app/site/next/js/Dc2Dm9E6.js:9 (default equip keybinds) @f74986c
constexpr const char* equip_action(DrillWeaponSlot slot)
{
    switch (slot) {
    case DrillWeaponSlot::primary: return "equipPrimary";
    case DrillWeaponSlot::secondary: return "equipSecondary";
    case DrillWeaponSlot::melee: return "equipMelee";
    }
    return "equipPrimary";
}

}

DrillSkin select_drill_skin(const fs::path& root, const std::wstring& weapon,
                            const std::wstring& selected)
{
    const auto find = [&](const std::wstring& id) -> fs::path {
        if (id.empty() || id.size() > 64 ||
            id.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789_-") != id.npos) {
            return {};
        }
        try {
            return viewmodel_pack(root, id);
        } catch (const std::runtime_error&) {
            const auto name = id == L"vandal" ? L"default-vandal" : id;
            const auto relative = fs::path("content/viewmodels") / (name + L".pack");
            for (auto dir = root; !dir.empty(); dir = dir.parent_path()) {
                std::error_code error;
                if (fs::is_regular_file(dir / relative, error)) {
                    return dir / relative;
                }
                if (auto local = av::FileLayers::from_content(dir).resolve(relative)) {
                    return *local;
                }
                if (dir == dir.root_path()) {
                    break;
                }
            }
            return {};
        }
    };
    auto pack = find(selected);
    if (pack.empty() && selected != weapon) {
        pack = find(weapon);
    }
    const auto id = viewmodel_id(pack, selected);
    return {pack, id, av::skin_levels::level(id)};
}

DrillLoadout::DrillLoadout(const WeaponRules& weapons, const DrillLoadoutRules& rules,
                           const std::string& start, const std::string& secondary_override,
                           const std::string& primary_override)
    : weapons_(&weapons), rules_(rules)
{
    slots_[static_cast<int>(DrillWeaponSlot::secondary)].weapon =
        secondary_override.empty() ? rules_.secondaryWeapon : secondary_override;
    slots_[static_cast<int>(DrillWeaponSlot::melee)].weapon = rules_.meleeWeapon;
    const int slot = rules_.slot_for(start);
    if (!primary_override.empty()) {
        slots_[static_cast<int>(DrillWeaponSlot::primary)].weapon = primary_override;
    } else if (slot != static_cast<int>(DrillWeaponSlot::primary)) {
        // A sidearm start leaves the primary slot empty, as upstream fromDrill does.
        slots_[static_cast<int>(DrillWeaponSlot::primary)].weapon.clear();
    }
    slots_[slot].weapon = start;
    active_ = slot;
    for (auto& entry : slots_) {
        if (!entry.weapon.empty()) {
            entry.state = equip_weapon(weapons_->weapon(entry.weapon));
        }
    }
}

const std::string& DrillLoadout::active_weapon() const { return slots_[active_].weapon; }

const std::string& DrillLoadout::weapon(int slot) const
{
    if (slot < 0 || slot >= static_cast<int>(slots_.size())) {
        throw std::out_of_range("Drill weapon slot");
    }
    return slots_[slot].weapon;
}

std::string DrillLoadout::skin_key() const
{
    return skin_key(active_);
}

std::string DrillLoadout::skin_key(int slot) const
{
    return slot == static_cast<int>(DrillWeaponSlot::melee) ? rules_.meleeSkin : weapon(slot);
}

std::string DrillLoadout::viewmodel_weapon() const
{
    return viewmodel_weapon(active_);
}

std::string DrillLoadout::viewmodel_weapon(int slot) const
{
    return slot == static_cast<int>(DrillWeaponSlot::melee) ? rules_.meleeViewmodel : weapon(slot);
}

double DrillLoadout::ready_seconds() const
{
    return rules_.ready_seconds(active_, weapons_->weapon(active_weapon()));
}

std::optional<DrillLoadout::Selection> DrillLoadout::select(int slot,
                                                           const WeaponState& live)
{
    if (slot < 0 || slot >= static_cast<int>(slots_.size())) {
        return std::nullopt;
    }
    slots_[active_].state = live;
    if (slot == active_ || slots_[slot].weapon.empty()) {
        return std::nullopt;
    }
    active_ = slot;
    const auto& definition = weapons_->weapon(slots_[slot].weapon);
    // switch-fresh-v1: port weapon-loadout.mjs select/store. The web keeps only the ammo of a
    // put-away gun; the drawn gun starts with no spray or camera kick. Keeping the whole state
    // brought the old recoil back on the draw and the view jumped up or down on a switch.
    auto drawn = equip_weapon(definition);
    drawn.magazine = slots_[slot].state.magazine;
    drawn.naru = slots_[slot].state.naru; // the Naru Kami knife keeps its form
    return Selection{slot, slots_[slot].weapon, drawn, rules_.ready_seconds(slot, definition)};
}

std::optional<DrillLoadout::Selection> DrillLoadout::buy(const std::string& weapon,
                                                        const WeaponState& live)
{
    const int slot = rules_.slot_for(weapon);
    if (slot == static_cast<int>(DrillWeaponSlot::melee) || slots_[slot].weapon == weapon) {
        return std::nullopt;
    }
    const WeaponDefinition* definition = nullptr;
    try {
        definition = &weapons_->weapon(weapon);
    } catch (const std::exception&) {
        return std::nullopt;
    }
    if (!definition->canFire) return std::nullopt;
    slots_[active_].state = live;
    slots_[slot].weapon = weapon;
    slots_[slot].state = equip_weapon(*definition);
    active_ = slot;
    return Selection{slot, weapon, slots_[slot].state, rules_.ready_seconds(slot, *definition)};
}

DrillShotEffects::DrillShotEffects() : clear_epoch_(next_effects_epoch.fetch_add(1)) {}

void DrillShotEffects::configure(const nlohmann::json& headshot)
{
    burst_life_ = std::clamp(headshot.value("lifeSeconds", .18), .01, 2.);
    burst_variants_ = std::max(1u, static_cast<unsigned>(
        headshot.value("variants", nlohmann::json::array()).size()));
    max_bursts_ = std::max(1u, headshot.value("maxLive", 24u));
}

void DrillShotEffects::set_bullet_holes(
    std::string_view mode, std::string_view tint, float scale, float seconds)
{
    bullet_holes_ = (mode == "off" || mode == "tinted") ? std::string(mode) : "game";
    bullet_hole_scale_ = std::clamp(scale, 0.5f, 2.0f);
    bullet_hole_seconds_ = std::clamp(static_cast<double>(seconds), 0.5, 5.0);
    bullet_hole_tint_.reset();
    if (bullet_holes_ == "tinted" && tint.size() == 7 && tint[0] == '#') {
        unsigned rgb = 0;
        const auto [ptr, ec] = std::from_chars(tint.data() + 1, tint.data() + 7, rgb, 16);
        if (ec == std::errc{} && ptr == tint.data() + 7) {
            bullet_hole_tint_ = Vec3{
                static_cast<double>((rgb >> 16) & 0xffu) / 255.0,
                static_cast<double>((rgb >> 8) & 0xffu) / 255.0,
                static_cast<double>(rgb & 0xffu) / 255.0,
            };
        }
    }
}

void DrillShotEffects::expire(double seconds)
{
    std::erase_if(decals_, [seconds](const DrillDecal& decal) {
        return seconds - decal.seconds >= decal.duration;
    });
    std::erase_if(tracers_, [seconds](const DrillTracer& tracer) {
        const double life = tracer.contrail ? contrail_life(tracer.contrail)
            : tracer.tourdeforce ? 1.2
            : tracer.bladestorm ? 0.4
            // bot-tracer-3p-v1: flight at 300 m/s plus .1 s post impact.
            : tracer.bot_alpha >= 0 ? glm::length(tracer.end - tracer.start) / 300 + .1
            : (tracer.look ? tracer.look->lifetime : tracer_lifetime);
        return seconds - tracer.seconds >= life;
    });
    std::erase_if(bursts_, [this, seconds](const DrillHitBurst& burst) {
        return seconds - burst.seconds >= burst_life_;
    });
    sync_bursts();
    std::erase_if(blood_impacts_, [seconds](const DrillBloodImpact& impact) {
        return seconds - impact.seconds >= 1.0;
    });
}

void DrillShotEffects::clear()
{
    tracers_.clear();
    tracer_counts_.clear();
    bot_shot_counts_.clear();
    original_skips_.clear();
    spray_shot_ = 0;
    decals_.clear();
    bursts_.clear();
    sync_bursts();
    blood_impacts_.clear();
    damage_.reset();
    hurt_ = {};
    clear_epoch_ = next_effects_epoch.fetch_add(1);
}

void DrillShotEffects::set_tracer_settings(const TracerSettings& settings)
{
    if (settings.custom != tracer_settings_.custom || settings.enabled != tracer_settings_.enabled) {
        tracers_.clear();
        tracer_counts_.clear();
    }
    tracer_settings_ = settings;
}

void DrillShotEffects::set_ability_vfx(const av::sim::AbilityView& av,
                                       const av::sim::AbilityState& as,
                                       const av::sim::CloudburstRules& cb,
                                       std::int64_t tick, double seconds,
                                       std::optional<av::sim::DrillHoldDot> hold_dot,
                                       std::span<const av::sim::DrillBot> bots,
                                       std::span<const av::sim::Vec3> cc_rockets,
                                       std::span<const std::pair<av::sim::Vec3, std::int64_t>> cc_booms,
                                       std::span<const av::sim::Vec3> intercept_satchels)
{
    ability_bursts_.clear();
    if (av.agent == av::sim::AgentId::jett) {
        if (as.cloudburst.phase == 2) {
            ability_bursts_.push_back({as.cloudburst.position, 0, seconds, false,
                                       DrillHitBurst::Kind::cloud_ball, 0.24f});
        }
        for (const auto& zone : as.cloudburst.zones) {
            if (zone.bornTick < 0) continue;
            const double scale = av::sim::cloudburst_scale(cb, tick - zone.bornTick);
            if (scale <= 0.002) continue;
            ability_bursts_.push_back({zone.position, 0, seconds, false,
                                       DrillHitBurst::Kind::cloud_zone,
                                       static_cast<float>(cb.radius * scale)});
        }
    }
    for (const auto& orb : av.isoOrbs) {
        ability_bursts_.push_back({orb.position, static_cast<unsigned>(orb.id), seconds, false,
                                   DrillHitBurst::Kind::iso_orb, 1.f});
    }
    if (av.razeSatchelPos) {
        ability_bursts_.push_back({*av.razeSatchelPos, 0, seconds, false,
                                   DrillHitBurst::Kind::raze_satchel, 1.f});
    }
    if (av.razeRocketPos) {
        ability_bursts_.push_back({*av.razeRocketPos, 0, seconds, false,
                                   DrillHitBurst::Kind::raze_rocket, 1.f});
    }
    if (av.razeSatchelBoomPos && av.razeSatchelBoomTick >= 0) {
        ability_bursts_.push_back({*av.razeSatchelBoomPos, 0,
                                   static_cast<double>(av.razeSatchelBoomTick) * av::sim::tick_seconds,
                                   false, DrillHitBurst::Kind::raze_boom, 1.5f});
    }
    if (av.razeRocketBoomPos && av.razeRocketBoomTick >= 0) {
        ability_bursts_.push_back({*av.razeRocketBoomPos, 0,
                                   static_cast<double>(av.razeRocketBoomTick) * av::sim::tick_seconds,
                                   false, DrillHitBurst::Kind::raze_boom, 2.5f});
    }
    if (hold_dot && hold_dot->visible) {
        ability_bursts_.push_back({hold_dot->position, 0, seconds, hold_dot->go,
                                   DrillHitBurst::Kind::hold_dot, static_cast<float>(hold_dot->deg)});
    }
    for (const auto& bot : bots) {
        if (!bot.alive || !bot.visible) continue;
        if (bot.isoShield) {
            ability_bursts_.push_back({bot.position + bot.offset + av::sim::Vec3{0.0, 1.0, 0.0},
                                       bot.id, seconds, false, DrillHitBurst::Kind::iso_shield, 1.0f});
        }
        if (bot.ccDismiss) {
            ability_bursts_.push_back({bot.position + bot.offset + av::sim::Vec3{0.0, 1.0, 0.0},
                                       bot.id, seconds, false, DrillHitBurst::Kind::reyna_orb, 1.0f});
        }
    }
    for (const auto& pos : cc_rockets) {
        ability_bursts_.push_back({pos, 0, seconds, false, DrillHitBurst::Kind::raze_rocket, 1.0f});
    }
    for (const auto& [pos, boom_tick] : cc_booms) {
        ability_bursts_.push_back({pos, 0, static_cast<double>(boom_tick) * av::sim::tick_seconds,
                                   false, DrillHitBurst::Kind::raze_boom, 2.5f});
    }
    for (const auto& pos : intercept_satchels) {
        ability_bursts_.push_back({pos, 0, seconds, false, DrillHitBurst::Kind::raze_satchel, 1.0f});
    }
    sync_bursts();
}

void DrillShotEffects::sync_bursts()
{
    combined_bursts_ = bursts_;
    combined_bursts_.insert(combined_bursts_.end(), ability_bursts_.begin(), ability_bursts_.end());
}

namespace {
// tracer1p-v1: app/site/next/js/OkAdunfX.js qc/v1/Ir (the Original first-person tracer).
struct BeamClass {
    float forward;
    bool cycle; // intensityCycle [1, .1, .02, .02], else [1]
    int skip;   // roundsBetweenTracers (hip fire)
};

// Use the full selection ID: all four finishes share the same model pack.
constexpr std::uint32_t rose_beam_color(std::string_view skin)
{
    if (skin == "l4-rose-vandal") return 0xff1540;
    if (skin == "l4-rose-vandal--v1") return 0xffa638;
    if (skin == "l4-rose-vandal--v2") return 0x19ffcd;
    if (skin == "l4-rose-vandal--v3") return 0xb66aff;
    return 0;
}

std::optional<BeamClass> beam_class(std::string_view weapon)
{
    if (weapon == "classic") return BeamClass{.1f, false, 0};
    if (weapon == "phantom" || weapon == "spectre") return BeamClass{.2f, true, 0};
    if (weapon == "ghost") return BeamClass{1.f, true, 0};
    if (weapon == "bucky") return BeamClass{.1f, true, 2};
    if (weapon == "judge") return BeamClass{.1f, true, 1};
    for (const auto* name : {"ares", "bulldog", "frenzy", "warden", "bandit", "guardian", "odin",
                             "headhunter", "sheriff", "shorty", "stinger", "vandal"}) {
        if (weapon == name) return BeamClass{.1f, true, 0};
    }
    return std::nullopt; // Operator, Marshal, Outlaw use contrails.
}


// OkAdunfX.js E1: startAlpha [.8, 1] picked by a hash of the shot seed.
float beam_start_alpha(std::uint32_t seed)
{
    std::uint32_t n = seed * 2654435761u ^ 2135587861u;
    n = (n ^ (n >> 15)) * 2246822507u;
    n = (n ^ (n >> 13)) * 3266489909u;
    n ^= n >> 16;
    return .8f + .2f * static_cast<float>(n / 4294967296.0);
}
} // namespace

bool DrillShotEffects::tracer_selected(bool enemy, std::string key,
                                      std::optional<std::uint32_t> seed)
{
    if (!tracer_settings_.enabled) return false;
    if (!tracer_settings_.custom) return true;
    const auto& look = enemy ? tracer_settings_.enemy : tracer_settings_.player;
    if (!look.enabled) return false;
    if (tracer_counts_.size() >= 256 && !tracer_counts_.contains(key))
        tracer_counts_.erase(tracer_counts_.begin());
    auto& count = tracer_counts_[std::move(key)];
    const bool selected = select_tracer(look, count, seed.value_or(count));
    ++count;
    return selected;
}

void DrillShotEffects::add_tracer(DrillTracer tracer)
{
    if (tracer.look && tracers_.size() >= 96) tracers_.erase(tracers_.begin());
    tracers_.push_back(std::move(tracer));
}

float DrillDecal::opacity(double now) const
{
    return static_cast<float>(std::clamp((duration - (now - seconds)) / .25, 0., 1.));
}

void DrillShotEffects::add_decal(const WallImpact& impact, const Vec3& origin, double seconds,
                                 std::optional<std::uint32_t> prediction)
{
    if (bullet_holes_ == "off") {
        return;
    }
    const double distance = glm::length(impact.point - origin);
    const double size = .22 * std::lerp(1., 2.5, std::clamp((distance - 7.) / 30., 0., 1.))
        * static_cast<double>(bullet_hole_scale_);
    const double duration = bullet_hole_seconds_ > 0.0 ? bullet_hole_seconds_ : DrillDecal::lifetime;
    decals_.push_back({impact, seconds, size, prediction, bullet_hole_tint_, duration});
}

void DrillShotEffects::add_knife_mark(Vec3 point, Vec3 normal, bool heavy, double seconds)
{
    if (bullet_holes_ == "off" || glm::length(normal) < 1e-9) return;
    const auto n = glm::normalize(normal);
    int kind = 2;
    if (!heavy) {
        knife_slash_b_ = !knife_slash_b_;
        kind = knife_slash_b_ ? 1 : 0;
    }
    const double size = (kind == 2 ? .22 : .32) * static_cast<double>(bullet_hole_scale_);
    const double duration = std::max(
        bullet_hole_seconds_ > 0.0 ? bullet_hole_seconds_ : DrillDecal::lifetime, 4.0);
    DrillDecal decal{{point + n * .003, n, av::sim::ShotSurface::concrete}, seconds, size,
                     std::nullopt, std::nullopt, duration};
    decal.knife = kind;
    decals_.push_back(decal);
}

void DrillShotEffects::add(std::span<const PelletResult> pellets, ViewAngles aim, double seconds,
                           bool predicted, std::span<const DrillBot> bots,
                           std::string_view weapon, std::string_view skin, std::uint32_t shot_id,
                           bool blade_burst, int blade_throw_index)
{
    const Vec3 right{std::cos(aim.yaw), 0, -std::sin(aim.yaw)};
    const auto view = av::map_forward(float(aim.yaw), float(aim.pitch));
    const Vec3 forward{view[0], view[1], view[2]};
    const auto up = glm::cross(right, forward);
    const auto spawn_hit = [&](const ShotImpact& hit, const Vec3& direction) {
        if (!hit.actor || !hit.zone) {
            return;
        }
        bool human = false;
        if (!bots.empty()) {
            const auto bot = std::ranges::find(bots, *hit.actor, &DrillBot::id);
            if (bot != bots.end() && bot->body) {
                human = bot->body->shape == BodyShape::humanoid;
                // dot-no-fx-v1: OkAdunfX.js __aimIsGridTargetActor: dots (sphere targets) get no
                // blood or hit burst.
                if (bot->body->shape == BodyShape::sphere) return;
            }
        }
        note_hurt(*hit.actor, *hit.zone, direction, seconds);
        confirm_hit(hit.point, *hit.zone, direction, human, seconds, *hit.actor);
    };
    const bool is_bladestorm = weapon == "bladestorm";
    const bool is_tour = weapon == "tourdeforce";
    const bool draw_tracer = !pellets.empty() &&
        (is_bladestorm || is_tour || tracer_selected(false, std::string(weapon)));
    const auto tint = draw_tracer && weapon == "vandal" ? rose_beam_color(skin) : 0u;
    std::optional<TracerLook> look;
    if (draw_tracer && tracer_settings_.custom && !is_bladestorm && !is_tour) {
        look = tracer_settings_.player_look(skin);
        if (tint) {
            constexpr char hex[] = "0123456789abcdef";
            look->color = "#000000";
            for (unsigned i = 0; i < 6; ++i)
                look->color[1 + i] = hex[(tint >> (20 - i * 4)) & 15];
        }
    }
    // tracer1p-v1: Original tracers draw VALORANT's first-person beam. The web picks the
    // brightness from floor(recoil stability) % 4; native has no stability value, so the shot
    // index in the current spray stands in for it (a pause over .35 s starts a new spray).
    std::optional<BeamClass> beam;
    float beam_intensity = 1;
    bool skip_tracer = false;
    if (!is_bladestorm && !is_tour && !pellets.empty()) {
        spray_shot_ = seconds - last_shot_seconds_ < .35 ? spray_shot_ + 1 : 0;
        last_shot_seconds_ = seconds;
    }
    if (draw_tracer && !look && !is_bladestorm && !is_tour) {
        beam = beam_class(weapon);
        if (beam && beam->skip > 0) {
            auto& left = original_skips_[std::string(weapon)];
            if (left > 0) {
                --left;
                skip_tracer = true;
            } else {
                left = beam->skip;
            }
        }
        if (beam && beam->cycle) {
            constexpr std::array cycle{1.f, .1f, .02f, .02f};
            beam_intensity = cycle[static_cast<std::size_t>(spray_shot_) % cycle.size()];
        }
    }
    const auto tick = static_cast<std::uint32_t>(std::llround(seconds / av::sim::tick_seconds));
    int pellet_idx = 0;
    for (const auto& pellet : pellets) {
        const auto offset = forward * .42 + right * .17 - up * .18;
        const auto contrail = draw_tracer && !look && !is_bladestorm && !is_tour
            ? contrail_class(weapon) : std::uint8_t{0};
        // B1.add: a contrail that misses runs 200 m.
        const auto end = pellet.first ? pellet.first->point
            : pellet.origin + pellet.direction *
                  (look || contrail ? 200.0 : std::min(pellet.range, 100.0));
        // Keep the start on the player's side of surfaces hit at point-blank range.
        const auto scale = std::min(1.0, glm::length(end - pellet.origin) / .6);
        if (draw_tracer && !skip_tracer) {
            DrillTracer tr{next_tracer_id_++, pellet.origin + offset * scale, end, seconds, look};
            if (is_bladestorm) {
                tr.bladestorm = true;
                tr.blade_burst = blade_burst;
                tr.knife_index = blade_burst ? std::clamp(pellet_idx, 0, 4)
                                             : std::clamp(5 - blade_throw_index, 0, 4);
            } else if (is_tour) {
                tr.tourdeforce = true;
            } else if (contrail) {
                tr.contrail = contrail;
                tr.contrail_hit = pellet.first.has_value();
            } else if (beam) {
                tr.beam_alpha = beam_start_alpha(tick * 64 + pellet_idx) * beam_intensity;
                tr.beam_forward = beam->forward;
                tr.beam_rgb = tint;
            }
            add_tracer(std::move(tr));
        }
        ++pellet_idx;
        for (const auto& impact : pellet.holes) {
            add_decal(impact, pellets.front().origin, seconds, predicted ? std::optional{shot_id}
                                                                         : std::nullopt);
        }
        if (!predicted && pellet.first) {
            spawn_hit(*pellet.first, pellet.direction);
        }
        if (!predicted) {
            for (const auto& impact : pellet.additional) {
                spawn_hit(impact, pellet.direction);
            }
        }
    }
}

void DrillShotEffects::add_remote(const PelletResult& shot, double seconds, std::uint32_t shooter)
{
    if (tracer_selected(true, "enemy:" + std::to_string(shooter))) {
        const auto look = tracer_settings_.custom ? std::optional{tracer_settings_.enemy} : std::nullopt;
        const auto end = shot.first ? shot.first->point :
            shot.origin + shot.direction * (look ? 200.0 : std::min(shot.range, 100.0));
        DrillTracer tracer{next_tracer_id_++, shot.origin, end, seconds, look, shooter};
        if (!look) {
            // bot-tracer-3p-v1: app/site/aim-tracers/bot-3p.mjs shoot(): per-shot alpha
            // .5-.8 (hashed seed) times the per-bot cycle [1, .45, .75, .45].
            constexpr std::array cycle{1.0, .45, .75, .45};
            const auto n = bot_shot_counts_[shooter]++;
            std::uint32_t h = (static_cast<std::uint32_t>(tracer.id * 64 + shooter) ^ 0x9e3779b9u) * 2654435761u;
            h ^= h >> 15;
            h *= 2246822519u;
            h ^= h >> 13;
            const double r = h / 4294967296.0;
            tracer.bot_alpha = float((.5 + .3 * r) * cycle[n % cycle.size()]);
        }
        add_tracer(std::move(tracer));
    }
}

void DrillShotEffects::damage_from(Vec3 origin, double seconds)
{
    damage_ = std::pair{origin, seconds};
}

std::optional<float> DrillShotEffects::damage_angle(const av::MapCamera& camera, double seconds) const
{
    if (!damage_ || seconds - damage_->second >= .45) return {};
    const auto offset = damage_->first - Vec3(camera.eye[0], camera.eye[1], camera.eye[2]);
    return static_cast<float>(std::atan2(-offset.x, -offset.z) - camera.yaw);
}

void DrillShotEffects::confirm_hit(Vec3 point, bool headshot, double seconds)
{
    confirm_hit(point, headshot ? HitZone::head : HitZone::body, std::nullopt, true, seconds);
}

void DrillShotEffects::note_hurt(std::uint32_t actor, HitZone zone, Vec3 travel, double seconds)
{
    using av::anim::Region;
    const auto region = zone == HitZone::head ? Region::head : zone == HitZone::legs ? Region::leg : Region::body;
    const auto serial = ++hurt_serial_;
    hurt_[serial % hurt_.size()] = {actor, seconds, {serial, region, float(-travel.x), float(-travel.z)}};
}

av::anim::HitCue DrillShotEffects::recent_hurt(std::uint32_t actor, double seconds) const
{
    for (std::size_t n = 0; n < hurt_.size() && n < hurt_serial_; ++n) {
        const auto& hit = hurt_[(hurt_serial_ - n) % hurt_.size()];
        if (!hit.cue.serial || seconds - hit.time > .20) break;
        if (hit.actor == actor && seconds >= hit.time) return hit.cue;
    }
    return {};
}

void DrillShotEffects::confirm_hit(Vec3 point, HitZone zone, std::optional<Vec3> direction,
                                   bool human, double seconds, std::uint32_t actor)
{
    if (!hit_bursts_) return;
    const ImpactRoute route = route_impact_effect(headshot_effect_, zone, human);
    if (route == ImpactRoute::blood_headshot || route == ImpactRoute::blood_body ||
        route == ImpactRoute::blood_leg) {
        if (blood_impacts_.size() >= 128) {
            blood_impacts_.erase(blood_impacts_.begin());
        }
        blood_impacts_.push_back({next_blood_impact_id_++, point, direction, zone, seconds, actor});
        return;
    }
    const bool headshot = route == ImpactRoute::headshot_flipbook;
    // Random variant without an immediate repeat, as upstream does.
    auto index = std::uniform_int_distribution<unsigned>(0, burst_variants_ - 1)(burst_random_);
    if (burst_variants_ > 1 && static_cast<int>(index) == previous_burst_) {
        index = (index + 1) % burst_variants_;
    }
    previous_burst_ = static_cast<int>(index);
    if (bursts_.size() >= max_bursts_) {
        bursts_.erase(bursts_.begin());
    }
    bursts_.push_back({point, index, seconds, headshot});
    sync_bursts();
}

std::optional<av::sim::Vec3> parse_block_hex_color(std::string_view hex)
{
    if (hex.size() != 7 || hex.front() != '#') return std::nullopt;
    auto digit = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
        if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
        return -1;
    };
    int v[6]{};
    for (int i = 0; i < 6; ++i) {
        v[i] = digit(hex[i + 1]);
        if (v[i] < 0) return std::nullopt;
    }
    return av::sim::Vec3{(v[0] * 16 + v[1]) / 255.0,
                         (v[2] * 16 + v[3]) / 255.0,
                         (v[4] * 16 + v[5]) / 255.0};
}

// floor-marks-native-v1: visual triangles for non-collidable, non-transparent blocks (Studio paint/arrow/wall marks).
void append_visual_mark_blocks(const av::sim::SceneDoc& doc, std::vector<av::sim::Triangle>& out,
                               std::vector<std::optional<BlockSurface>>& colors)
{
    colors.resize(out.size(), std::nullopt);
    constexpr double pi = 3.14159265358979323846;
    for (const auto& block : doc.blocks) {
        if (block.collidable || block.transparent.value_or(false)) {
            continue;
        }
        std::optional<av::sim::Vec3> mark_color;
        if (const auto it = block.extras.find("surfaceColor");
            it != block.extras.end() && it->is_string()) {
            mark_color = parse_block_hex_color(it->get_ref<const std::string&>());
        }
        if (!mark_color) {
            mark_color = parse_block_hex_color(block.color);
        }
        const av::sim::Vec3 position{block.position.x, block.position.y, block.position.z};
        const av::sim::Vec3 half{block.size.x * 0.5, block.size.y * 0.5, block.size.z * 0.5};
        const double sine = std::sin(block.rotationY);
        const double cosine = std::cos(block.rotationY);
        const auto vertex = [&](av::sim::Vec3 p) -> glm::vec3 {
            return position + av::sim::Vec3(p.x * cosine + p.z * sine, p.y, p.z * cosine - p.x * sine);
        };
        const auto push_tri = [&](const av::sim::Triangle& tri) {
            out.push_back(tri);
            colors.push_back(mark_color ? std::optional<BlockSurface>(BlockSurface{
                                              .color = *mark_color, .seam = *mark_color})
                                        : std::nullopt);
        };
        const auto face = [&](av::sim::Vec3 a, av::sim::Vec3 b, av::sim::Vec3 c, av::sim::Vec3 d) {
            push_tri({vertex(a), vertex(b), vertex(c)});
            push_tri({vertex(a), vertex(c), vertex(d)});
        };
        if (block.shape == av::sim::BlockShape::box) {
            if (half.x <= 0 || half.y <= 0 || half.z <= 0) continue;
            const double a = -half.x, b = half.x, c = -half.y, d = half.y, e = -half.z, f = half.z;
            face({b,c,e}, {b,d,e}, {b,d,f}, {b,c,f});
            face({a,c,e}, {a,c,f}, {a,d,f}, {a,d,e});
            face({a,d,e}, {a,d,f}, {b,d,f}, {b,d,e});
            face({a,c,e}, {b,c,e}, {b,c,f}, {a,c,f});
            face({a,c,f}, {b,c,f}, {b,d,f}, {a,d,f});
            face({a,c,e}, {a,d,e}, {b,d,e}, {b,c,e});
        } else if (block.shape == av::sim::BlockShape::cylinder) {
            const double radius = std::min(half.x, half.z);
            if (radius <= 0 || half.y <= 0) continue;
            constexpr int segments = 16;
            for (int i = 0; i < segments; ++i) {
                const double a = 2.0 * pi * static_cast<double>(i) / segments;
                const double b = 2.0 * pi * static_cast<double>(i + 1) / segments;
                const av::sim::Vec3 low_a{radius * std::cos(a), -half.y, radius * std::sin(a)};
                const av::sim::Vec3 low_b{radius * std::cos(b), -half.y, radius * std::sin(b)};
                const av::sim::Vec3 high_a{low_a.x, half.y, low_a.z};
                const av::sim::Vec3 high_b{low_b.x, half.y, low_b.z};
                face(low_a, low_b, high_b, high_a);
                push_tri({vertex({0, half.y, 0}), vertex(high_a), vertex(high_b)});
                push_tri({vertex({0, -half.y, 0}), vertex(low_b), vertex(low_a)});
            }
        }
    }
}

struct DrillSession::InitState {
    fs::path rules;
    DrillFile drill;
    DrillBodies bodies;
    MovementRules movement;
    WeaponRules weapons;
    fs::path collision_path;
    std::vector<Triangle> blocks, projectile_blocks;
    CollisionWorld collision;
    ProjectileWorld projectiles, ground;
};

DrillSession::InitState DrillSession::make_client_init_state(
    const fs::path& root, const Drill& drill, const std::string& movement_ruleset,
    const DrillLaunchOptions& launch)
{
    auto rules = root / "data/rulesets";
    auto loaded = prepare_client_drill(root, drill, launch);
    if (loaded.item.shareCode != drill.id ||
        loaded.doc.environment.map.value_or("") != drill.map) {
        throw std::runtime_error("Scenario differs from the drill catalog");
    }
    auto bodies = DrillBodies::load(rules / "upstream-drills.json");
    auto movement = MovementRules::load_ruleset(rules, movement_ruleset);
    auto weapons = WeaponRules::load(rules / "upstream-weapons.json", rules / "upstream.json",
                                     launch.rules_version);
    if (launch.rules_version < 2) movement.remove_hit_slow(); // replay-rules-v1
    auto collision_path = loaded.doc.environment.map
        ? map_collision_path(root, *loaded.doc.environment.map) : fs::path{};
    auto blocks = drill_blocks(loaded.doc, false);
    auto projectile_blocks = drill_blocks(loaded.doc, true);
    if (collision_path.empty()) {
        auto collision = CollisionWorld(blocks);
        auto projectiles = projectile_world(collision_path, projectile_blocks);
        auto ground = drill_ground(collision_path, blocks, movement.capsule().walkableNormal);
        return {std::move(rules), std::move(loaded), std::move(bodies), std::move(movement),
                std::move(weapons), std::move(collision_path), std::move(blocks),
                std::move(projectile_blocks), std::move(collision), std::move(projectiles),
                std::move(ground)};
    }
    auto worlds = load_drill_map_worlds(
        collision_path, blocks, projectile_blocks, movement.capsule().walkableNormal);
    return {std::move(rules), std::move(loaded), std::move(bodies), std::move(movement),
            std::move(weapons), std::move(collision_path), std::move(blocks),
            std::move(projectile_blocks), std::move(worlds.collision),
            std::move(worlds.projectiles), std::move(worlds.ground)};
}

DrillSession::InitState DrillSession::make_synthetic_init_state(
    const fs::path& root, DrillFile drill, CollisionWorld collision,
    ProjectileWorld projectiles, ProjectileWorld ground,
    const std::string& movement_ruleset, const DrillLaunchOptions& launch)
{
    auto rules = root / "data/rulesets";
    auto loaded = apply_client_launch(std::move(drill), launch);
    auto bodies = DrillBodies::load(rules / "upstream-drills.json");
    auto movement = MovementRules::load_ruleset(rules, movement_ruleset);
    auto weapons = WeaponRules::load(rules / "upstream-weapons.json", rules / "upstream.json",
                                     launch.rules_version);
    if (launch.rules_version < 2) movement.remove_hit_slow(); // replay-rules-v1
    auto collision_path = loaded.doc.environment.map
        ? fs::path("synthetic:" + *loaded.doc.environment.map) : fs::path{};
    auto blocks = drill_blocks(loaded.doc, false);
    auto projectile_blocks = drill_blocks(loaded.doc, true);
    return {std::move(rules), std::move(loaded), std::move(bodies), std::move(movement),
            std::move(weapons), std::move(collision_path), std::move(blocks),
            std::move(projectile_blocks), std::move(collision), std::move(projectiles),
            std::move(ground)};
}

DrillSession::DrillSession(const fs::path& root, const Drill& drill, int rank,
                           std::string agent, std::string movement_ruleset,
                           DrillLaunchOptions launch)
    : DrillSession(make_client_init_state(root, drill, movement_ruleset, launch),
                   root, rank, std::move(agent), launch)
{
    run_record_["ruleset"] = movement_ruleset;
    build_ruleset_ = movement_ruleset;
}

DrillSession::DrillSession(const fs::path& root, DrillFile drill, int rank,
                           CollisionWorld collision, ProjectileWorld projectiles,
                           ProjectileWorld ground, std::string agent,
                           std::string movement_ruleset, DrillLaunchOptions launch)
    : DrillSession(make_synthetic_init_state(
                       root, std::move(drill), std::move(collision), std::move(projectiles),
                       std::move(ground), movement_ruleset, launch),
                   root, rank, std::move(agent), launch)
{
    run_record_["ruleset"] = movement_ruleset;
    build_ruleset_ = movement_ruleset;
}

DrillSession::DrillSession(InitState init, const fs::path& root, int rank,
                           std::string agent, const DrillLaunchOptions& launch)
    : rules_(std::move(init.rules)),
      drill_(std::move(init.drill)),
      bodies_(std::move(init.bodies)),
      movement_(std::move(init.movement)),
      weapons_(std::move(init.weapons)),
      collision_path_(std::move(init.collision_path)),
      blocks_(std::move(init.blocks)),
      projectile_blocks_(std::move(init.projectile_blocks)),
      collision_(std::move(init.collision)),
      projectiles_(std::move(init.projectiles)),
      ground_(std::move(init.ground)),
      agent_(std::move(agent)),
      round_(drill_, rules_ / "upstream-drills.json", bodies_, movement_, weapons_,
             collision_, projectiles_,
             {.rank = launch.scene_rank ? std::nullopt
                      : std::optional<std::string>((launch.rank_id && !launch.rank_id->empty())
                          ? *launch.rank_id : std::string(rank_ids.at(rank))),
              .botGround = &ground_,
              .agent = av::sim::agent_from_string(agent_)}),
      loadout_(weapons_, DrillLoadoutRules::load(rules_ / "player-loadout.json"),
               drill_.doc.rules.weapon, launch.secondary_weapon, launch.primary_weapon),
      previous_time_(fx_time()),
      previous_(round_.player()),
      previous_weapon_(round_.weapon_state())
{
    build_rank_ = rank;
    build_launch_ = launch;
    {
        const auto* dir = _wgetenv(L"AIMVAL_RECORD_DIR");
        const auto folder = dir && *dir ? fs::path(dir) : fs::temp_directory_path() / "aimval-runs";
        run_record_ = {{"version", 1}, {"rules", launch.rules_version}, {"recordDir", utf8_text(folder)}, {"shareCode", drill_.item.shareCode},
            {"source", drill_.source}, {"collision", utf8_text(collision_path_)},
            {"rank", launch.scene_rank ? nlohmann::json(nullptr)
                     : nlohmann::json((launch.rank_id && !launch.rank_id->empty())
                          ? *launch.rank_id : std::string(rank_ids.at(rank)))},
            {"agent", agent_}, {"doc", av::sim::to_json(drill_.doc)},
            {"launch", {{"start", launch.start_weapon}, {"secondary", launch.secondary_weapon},
                        {"primary", launch.primary_weapon}}},
            {"inputs", nlohmann::json::array()}, {"events", nlohmann::json::array()}};
    }
    // transparent-walls-v1 (aimval 8850798): transparent drill walls keep pawn collision but are
    // never drawn (and get no head-wall lines). Their triangles collapse in place so the
    // per-triangle colour and drop-block ranges keep their indices.
    {
        std::size_t offset = 0;
        av::sim::SceneDoc single;
        single.blocks.resize(1);
        block_colors_.assign(blocks_.size(), std::nullopt);
        for (const auto& block : drill_.doc.blocks) {
            if (!block.collidable) continue;
            single.blocks[0] = block;
            const auto count = av::sim::drill_blocks(single, false).size();
            // studio-surface-native-v1: the block's own color and tile joints (web block material).
            if (const auto color = parse_block_hex_color(block.color)) {
                BlockSurface look{.color = *color, .seam = *color};
                if (block.surface) {
                    look.seam = block.surfaceSeam
                        ? parse_block_hex_color(*block.surfaceSeam).value_or(*color * .6)
                        : *color * .6;
                    look.scale = static_cast<float>(std::max(.05, block.surfaceScale.value_or(1.2)));
                    const auto style = block.surfaceStyle.value_or("");
                    look.simple = style == "squares";
                    // studio-industrial-native-v1, studio-crates-native-v1
                    const int kind = style == "industrial-grid" ? 2
                        : style.starts_with("industrial")       ? 1
                        : style == "crates-floor"               ? 4
                        : style == "crates-wall"                ? 5
                        : style.starts_with("crates")           ? 3
                                                                : 0;
                    if (kind) {
                        look.style = kind;
                        look.center = {block.position.x, block.position.y, block.position.z};
                        look.half = av::sim::Vec3{block.size.x, block.size.y, block.size.z} * .5;
                        look.yaw = block.rotationY;
                    }
                }
                for (std::size_t i = offset; i < offset + count && i < block_colors_.size(); ++i) {
                    block_colors_[i] = look;
                }
            }
            if (block.transparent.value_or(false)) {
                for (std::size_t i = offset; i < offset + count && i < blocks_.size(); ++i) {
                    blocks_[i] = {blocks_[i][0], blocks_[i][0], blocks_[i][0]};
                }
            }
            offset += count;
        }
    }
    append_visual_mark_blocks(drill_.doc, blocks_, block_colors_);
    // studio-light-native-v1: port of BiMsX6Xn.js r0 for drills without a map. Constants: sky
    // light #f9fcff x .93, sun #ffe3c6 x 2.24 from azimuth 30 deg, elevation 60 deg, fills at
    // the sun azimuth + 180 deg (elevation .44, sky color, x .3) and + 90 deg (.26, #b9c6d4,
    // x .15), bounce #b0a08c from below x .12. Legacy lighting scales ambient 1.55, key 2.2.
    if (!drill_.doc.environment.map || drill_.doc.environment.map->empty()) {
        const auto& env = drill_.doc.environment;
        const auto linear = [](const std::string& hex, av::sim::Vec3 fallback) {
            const auto c = parse_block_hex_color(hex).value_or(fallback);
            const auto one = [](double v) {
                return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4);
            };
            return av::sim::Vec3{one(c.x), one(c.y), one(c.z)};
        };
        const double ambient = env.ambientIntensity * (env.legacy_lighting() ? 1.55 : 1.0);
        const double key = env.keyLightIntensity * (env.legacy_lighting() ? 2.2 : 1.0);
        const double sun_power = 2.24 * key;
        const auto sky = linear(env.skyLightColor.value_or("#f9fcff"), {1, 1, 1});
        StudioLight light;
        constexpr double pi = 3.14159265358979323846;
        av::sim::Vec3 dir{std::sin(pi / 6) * std::cos(pi / 3), std::sin(pi / 3),
                          std::cos(pi / 6) * std::cos(pi / 3)};
        if (env.sunDirection) dir = {env.sunDirection->x, env.sunDirection->y, env.sunDirection->z};
        if (glm::length(dir) < 1e-6) dir = {0, 1, 0};
        light.sun_direction = glm::normalize(dir);
        light.sun = linear(env.sunColor.value_or("#ffe3c6"), {1, 1, 1}) * sun_power;
        light.sky = sky * (.93 * ambient);
        const double azimuth = std::atan2(light.sun_direction.x, light.sun_direction.z);
        const auto toward = [&](double turn, double elevation) {
            const double s = azimuth + turn, c = std::cos(elevation);
            return av::sim::Vec3{std::sin(s) * c, std::sin(elevation), std::cos(s) * c};
        };
        light.fill_back_direction = toward(pi, .44);
        light.fill_back = sky * (sun_power * .3);
        light.fill_side_direction = toward(pi / 2, .26);
        light.fill_side = linear("#b9c6d4", {1, 1, 1}) * (sun_power * .15);
        light.bounce = linear(env.bounceColor.value_or("#b0a08c"), {1, 1, 1}) *
                       (sun_power * env.bounceIntensity.value_or(.12));
        light.sky_color = parse_block_hex_color(env.skyColor);
        studio_light_ = light;
    }
    // studio-crates-native-v1: contact shadow boxes, as updateCrateOcclusion picks them: large
    // floors and walls first, then the nearest to the player spawn, at most 128.
    if (std::ranges::any_of(drill_.doc.blocks, [](const auto& b) {
            return b.surface && b.surfaceStyle.value_or("").starts_with("crates");
        })) {
        const auto& spawn = drill_.doc.playerSpawn.position;
        std::vector<std::pair<double, CrateOccluder>> ranked;
        for (const auto& b : drill_.doc.blocks) {
            if (b.shape != av::sim::BlockShape::box || b.transparent.value_or(false)) continue;
            if (b.size.x <= 0 || b.size.y <= 0 || b.size.z <= 0) continue;
            const double hx = b.size.x / 2, hz = b.size.z / 2;
            const double dx = b.position.x - spawn.x, dz = b.position.z - spawn.z;
            const double rank = hx > 8 || hz > 8 ? -1e9 : dx * dx + dz * dz;
            ranked.push_back({rank, CrateOccluder{
                {float(b.position.x), float(b.position.y), float(b.position.z), float(b.size.y / 2)},
                {float(hx), float(hz), float(std::cos(b.rotationY)), float(-std::sin(b.rotationY))}}});
        }
        std::ranges::stable_sort(ranked, {}, &std::pair<double, CrateOccluder>::first);
        for (std::size_t i = 0; i < ranked.size() && i < 128; ++i) {
            crate_occluders_.push_back(ranked[i].second);
        }
    }
    if (const auto file = root / "data/render/hit-fx.json"; fs::is_regular_file(file)) {
        const auto fx = av::read_json(file);
        if (const auto it = fx.find("headshot"); it != fx.end()) {
            shot_effects_.configure(*it);
        }
    }
    view_.yaw = previous_.view.yaw / radians;
    view_.pitch = previous_.view.pitch / radians;
    last_spring_yaw_ = view_.yaw;
    last_spring_pitch_ = view_.pitch;
    tour_presentation_.purchase(round_.weapon().id, round_.equip_count());
}

void DrillSession::resume()
{
    held_.reset();
    click_ = jump_ = reload_ = alternate_ = inspect_ = release_fire_ = false;
    ads_held_ = false;
    zoom2_held_ = false;
    crouch_last_pressed_ = crouch_toggled_ = false;
    ability_edge_.fill(false);
    use_edge_ = false;
    pending_slot_.reset();
    queued_inspect_.reset();
    inspect_start_.reset();
    intent_.inspectHeld = false;
    intent_.zoom = 0;
    aim_spring_.reset();
    land_shake_.reset();
    last_spring_yaw_ = view_.yaw;
    last_spring_pitch_ = view_.pitch;
}

void DrillSession::apply_input(const av::InputSample& sample, const PlayerSettings& player,
                               const Settings& settings)
{
    shot_effects_.set_headshot_effect(player.headshot_effect);
    auto_strongest_ = player.auto_equip_strongest; // auto-equip-v1
    auto_skip_melee_ = player.auto_equip_skip_melee;
    skip_death_cam_ = player.skip_death_cam; // skip-death-anim-v1
    shot_effects_.set_bullet_holes(player.bullet_holes, player.bullet_hole_tint,
                                  player.bullet_hole_scale, player.bullet_hole_seconds);
    shot_effects_.set_hit_bursts(player.hit_bursts);
    shot_effects_.set_tracer_settings(player.tracers);
    viewmodel_fov_ = player.viewmodel_fov; // OkAdunfX.js:853 Ue.setFovHorizontal(viewModelFov)
    viewmodel_visible_ = player.viewmodel_visible; // OkAdunfX.js:853 !viewModel -> hide viewmodel
    // app/site/next/js/OkAdunfX.js:950 at 91eb5be.
    angle_aids_ = active_angle_aids(player);
    minimap_bots_gated_ = player.minimap_bots_configured;
    if (playback_) return; // run-replay-v1: watching, the recording plays
    used_unranked_aids_ |= !easy_aids() && angle_aids_.any();
    const auto& binds = player.binds;
    slot_keys_ = {
        hud_keybind_label(binds, "equipPrimary", "1"),
        hud_keybind_label(binds, "equipSecondary", "2"),
        hud_keybind_label(binds, "equipMelee", "3"),
    };
    ability_keys_ = {
        hud_keybind_label(binds, "ability1", "C"),
        hud_keybind_label(binds, "ability2", "Q"),
        hud_keybind_label(binds, "ability3", "E"),
        hud_keybind_label(binds, "ultimate", "X"),
    };
    const auto bound = [&](const char* action, unsigned key) {
        return key && std::ranges::any_of(binds.at(action), [key](const auto& slot) {
            return slot == key;
        });
    };
    bool ads_down = false;
    bool zoom2_down = false;
    const bool zoom2_bound = scope_zoom_key_bound(player);
    bool inspect_down = false;
    // wheel-binds-v1: a wheel notch is a key press of WheelUp (255) / WheelDown (256), as in the web
    // keybinds, so actions bound to the wheel (jump, weapons, abilities) fire. Press and release
    // in the same sample, like a tap.
    auto edges = sample.edges;
    if (sample.wheel != 0) {
        const unsigned wheel_key = sample.wheel > 0 ? 255u : 256u;
        edges.push_back({wheel_key, true});
        edges.push_back({wheel_key, false});
    }
    for (const auto& edge : edges) {
        if (edge.key >= held_.size()) {
            continue;
        }
        const bool fresh_down = edge.down && !held_[edge.key];
        held_.set(edge.key, edge.down);
        if (edge.down) {
            click_ |= bound("fire", edge.key);
            inspect_down |= fresh_down && bound("inspect", edge.key);
            jump_ |= bound("jump", edge.key);
            reload_ |= bound("reload", edge.key);
            alternate_ |= bound("ads", edge.key);
            if (fresh_down && bound("ads", edge.key)) {
                ads_down = true;
            }
            if (fresh_down && zoom2_bound && bound("adsZoom2", edge.key)) zoom2_down = true;
            // Ability edges latch for the next simulation tick. A render frame can
            // advance zero or several ticks, so a press must not be lost or repeated.
            if (fresh_down) {
                ability_edge_[0] = ability_edge_[0] || bound("ability1", edge.key);
                ability_edge_[1] = ability_edge_[1] || bound("ability2", edge.key);
                ability_edge_[2] = ability_edge_[2] || bound("ability3", edge.key);
                ability_edge_[3] = ability_edge_[3] || bound("ultimate", edge.key);
                use_edge_ = use_edge_ || bound("use", edge.key);
                for (const auto slot : {DrillWeaponSlot::primary, DrillWeaponSlot::secondary,
                                        DrillWeaponSlot::melee}) {
                    ability_edge_[4] = ability_edge_[4] || bound(equip_action(slot), edge.key);
                }
            }
            // port: app/site/next/js/OkAdunfX.js (beautified 433, equip slot actions) @f74986c
            // An edge request, never a held-key repeat, keeps rebinding through player.binds.
            for (const auto slot : {DrillWeaponSlot::primary, DrillWeaponSlot::secondary,
                                    DrillWeaponSlot::melee}) {
                if (bound(equip_action(slot), edge.key)) {
                    pending_slot_ = static_cast<int>(slot);
                }
            }
            // equip-last-v1: VALORANT "Equip Last Used Weapon" (Controls > Combat "Equip last used item",
            // equipLast). With an ability gun or hands busy it gives the gun back like auto-equip; else it
            // swaps to the slot held before, or to the strongest one first when "Auto-equip prioritizes"
            // is Strongest (EquipmentSetting_ToggleReturnToStrongest_Description), never to melee when
            // "Don't auto-equip melee" is on.
            if (fresh_down && binds.contains("equipLast") && bound("equipLast", edge.key)) {
                const int now = active_slot();
                const auto has = [&](int s) { return s >= 0 && s < 3 && !slot_weapon(s).empty(); };
                int target = now;
                if (gun_taken_) {
                    target = auto_equip_slot(now);
                } else {
                    int strongest = -1;
                    for (const int s : {0, 1, 2}) if (has(s)) { strongest = s; break; }
                    if (auto_strongest_ && strongest >= 0 && strongest != now) target = strongest;
                    else if (has(last_slot_) && last_slot_ != now) target = last_slot_;
                    else for (const int s : {0, 1, 2}) if (has(s) && s != now) { target = s; break; }
                    if (auto_skip_melee_ && target == 2) {
                        for (const int s : {0, 1}) if (has(s) && s != now) { target = s; break; }
                        if (target == 2) target = now;
                    }
                }
                if (target != now || gun_taken_) {
                    pending_slot_ = target;
                    ability_edge_[4] = true;
                }
            }
        }
    }
    const auto scroll = scroll_action(sample.wheel, player.scroll_jump, player.scroll_cycle);
    jump_ |= scroll.jump;
    if (scroll.cycle != 0) {
        const int from = pending_slot_.value_or(active_slot());
        const int to = cycle_slot(from, scroll.cycle, 3,
            [&](int slot) { return !slot_weapon(slot).empty(); });
        if (to != from) {
            pending_slot_ = to;
            ability_edge_[4] = true;
        }
    }
    const auto pressed = [&](const char* action) {
        return std::ranges::any_of(binds.at(action), [&](const auto& slot) {
            const auto key = slot.template get<unsigned>();
            return key && key < held_.size() && held_[key];
        });
    };
    const auto& gun = round_.weapon_state();
    const auto& definition = weapon();
    // port: app/site/next/js/OkAdunfX.js:540 (inspectHeld) and 948 (inspect edge) @91eb5be
    inspect_ |= inspect_down;
    // port: openVaim 1.5.0 (crouchToggle) the toggle setting flips on each rising edge;
    // with it off the crouch key simply follows the held state.
    if (player.crouch_toggle) {
        intent_.movement.crouch = crouch_toggle_step(true, pressed("crouch"),
                                                      crouch_last_pressed_, crouch_toggled_);
    } else {
        crouch_last_pressed_ = pressed("crouch");
        crouch_toggled_ = false;
        intent_.movement.crouch = crouch_last_pressed_;
    }
    ads_toggle_mode_ = player.ads_toggle;
    if (player.ads_toggle) {
        ads_held_ = false;
        if (ads_down && !definition.levels.empty()) {
            const int levels = static_cast<int>(definition.levels.size());
            const int current = intent_.zoom.value_or(gun.zoomLevel);
            intent_.zoom = scope_click_zoom(current, levels, player.scope_zoom_key_only && zoom2_bound,
                                            fx_time(), scope_opened_at_);
        }
        if (zoom2_down && !definition.levels.empty()) {
            intent_.zoom = scope_second_zoom(intent_.zoom.value_or(gun.zoomLevel),
                                             static_cast<int>(definition.levels.size()), true);
        }
    } else {
        const bool ads = pressed("ads");
        const bool zoom2 = zoom2_bound && pressed("adsZoom2");
        if (ads_down) {
            intent_.zoom = definition.levels.empty() ? 0 : 1;
            scope_opened_at_ = fx_time();
        }
        if (zoom2_down && !definition.levels.empty()) {
            const int current = intent_.zoom.value_or(gun.zoomLevel);
            intent_.zoom = scope_second_zoom(current, static_cast<int>(definition.levels.size()),
                                             false);
        }
        if (ads_held_ && !ads) intent_.zoom = zoom2 ? std::min(2, static_cast<int>(definition.levels.size())) : 0;
        if (zoom2_held_ && !zoom2) intent_.zoom = ads && intent_.zoom.value_or(gun.zoomLevel) > 0 ? 1 : 0;
        ads_held_ = ads;
        zoom2_held_ = zoom2;
    }
    const auto zoom = look_sensitivity(gun, definition, intent_.zoom, player.ads, player.scope);
    view_.apply_look(sample, settings.yaw_per_count * player.sensitivity,
                     settings.pitch_limit, zoom, player.invert_mouse_y);
    aim_spring_.configure(weapon().id);
    if (last_spring_yaw_ && last_spring_pitch_) {
        // Upstream feeds the spring -yaw (AdsSession yawDeg): a turn to the right is negative.
        const auto d_yaw = static_cast<float>(std::remainder(view_.yaw - *last_spring_yaw_, 360.0));
        const auto d_pitch = static_cast<float>(*last_spring_pitch_ - view_.pitch);
        aim_spring_.add_delta(d_yaw, d_pitch);
    }
    last_spring_yaw_ = view_.yaw;
    last_spring_pitch_ = view_.pitch;
    intent_.movement.view = {view_.yaw * radians, view_.pitch * radians};
    intent_.movement.forward = int(pressed("moveForward")) - int(pressed("moveBack"));
    intent_.movement.strafe = int(pressed("moveRight")) - int(pressed("moveLeft"));
    intent_.movement.walk = player.default_to_walk ? !pressed("walk") : pressed("walk");
    intent_.movement.crouch = pressed("crouch");
    intent_.fire = pressed("fire");
    intent_.inspectHeld = pressed("inspect");
    intent_.glide = binds.contains("glide") ? pressed("glide") : pressed("jump");
    intent_.ability1Held = pressed("ability1");
}

int DrillSession::auto_equip_slot(int from) const
{
    const auto has = [&](int s) { return !slot_weapon(s).empty(); };
    int target = from;
    if (auto_strongest_) {
        for (const int s : {0, 1, 2}) if (has(s)) { target = s; break; }
    }
    if (auto_skip_melee_ && target == 2) {
        for (const int s : {0, 1}) if (has(s)) { target = s; break; }
    }
    return target;
}

bool DrillSession::buy(const std::string& id)
{
    if (id == "light" || id == "heavy" || id == "regen") { record_run_event("armor", {{"id", id}}); return round_.buy_armor(id); }
    for (int slot = 0; slot < 2; ++slot) {
        if (loadout_.weapon(slot) == id) {
            // Already carried: switch to it (the web refuses this buy with "Detained").
            if (slot != loadout_.active()) pending_slot_ = slot;
            return true;
        }
    }
    round_.cancel_ability_weapon();
    auto selection = loadout_.buy(id, round_.weapon_state());
    if (!selection) return false;
    pending_slot_.reset();
    record_run_event("buy", {{"weapon", selection->weapon}});
    round_.equip(selection->weapon, selection->state, selection->readySeconds);
    tour_presentation_.purchase(selection->weapon, round_.equip_count());
    equip_start_ = fx_time();
    equip_ready_ = equip_start_ + selection->readySeconds;
    seen_equip_count_ = round_.equip_count();
    return true;
}

bool DrillSession::set_playback(const nlohmann::json& run)
{
    if (!run.is_object() || !run.contains("inputs") || !run["inputs"].is_array()) return false;
    try {
        std::vector<DrillInput> inputs;
        inputs.reserve(run["inputs"].size());
        for (const auto& a : run["inputs"]) inputs.push_back(decode_run_input(a));
        playback_inputs_ = std::move(inputs);
    } catch (const std::exception&) {
        return false;
    }
    playback_events_ = run.value("events", nlohmann::json::array());
    playback_result_ = run.value("result", nlohmann::json::object());
    playback_ = true;
    playback_pos_ = playback_event_ = 0;
    if (const char* dbg = std::getenv("AIMVAL_WATCH_DEBUG"); dbg && *dbg && run_record_.is_object()) {
        // run-replay-v1 (debug): what this watch round was actually built from, to diff with the recording.
        auto built = run_record_;
        built.erase("inputs");
        built.erase("events");
        std::ofstream(fs::path(dbg), std::ios::binary | std::ios::app) << built.dump() << "\n";
    }
    run_record_ = nullptr;
    intent_ = {};
    return true;
}

std::string DrillSession::save_run()
{
    if (playback_ || run_record_.is_null() || !result().complete) return {};
    if (run_record_saved_) return run_file_;
    run_record_saved_ = true;
    const auto& r = result();
    run_record_["result"] = {{"score", r.score}, {"kills", r.kills}, {"hits", r.hits}, {"shots", r.shots},
        {"headshots", r.headshots}, {"time", r.time}, {"endReason", r.endReason}, {"ticks", round_.tick()},
        {"rank", r.rank}};
    const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const auto dir_text = run_record_["recordDir"].get<std::string>();
    const fs::path dir(std::u8string(dir_text.begin(), dir_text.end()));
    std::error_code ec;
    fs::create_directories(dir, ec);
    const auto code = run_record_.value("shareCode", "");
    const auto path = dir / std::format("run-{}-{}.json", code.empty() ? "local" : code, stamp);
    std::ofstream out(path, std::ios::binary);
    out << run_record_.dump();
    if (!out) return {};
    run_file_ = utf8_text(path);
    av::log(av::LogLevel::info, std::format("run-replay: saved {} ({} ticks)", run_file_, run_record_["inputs"].size()));
    return run_file_;
}

void DrillSession::record_run_event(std::string_view kind, nlohmann::json detail)
{
    if (run_record_.is_null()) return;
    detail["kind"] = kind;
    detail["at"] = run_record_["inputs"].size();
    run_record_["events"].push_back(std::move(detail));
}

// pause-timer-native-v1. The switch goes into the recording, or a replay would end at the normal time.
// A watched run follows its recording, not the viewer's switch.
void DrillSession::set_timer_paused(bool on)
{
    if (playback_ || on == round_.timer_paused()) return;
    record_run_event("timer", {{"paused", on}});
    round_.set_timer_paused(on);
}

void DrillSession::advance(double elapsed, DrillAudio* audio)
{
    if (death_age_) *death_age_ += elapsed;
    if (skip_fade_age_) *skip_fade_age_ += elapsed; // skip-death-fade-v1
    previous_shots_ = result().shots;
    hit_feedback_ = std::max(0.0, hit_feedback_ - elapsed);
    aim_spring_.step(static_cast<float>(elapsed));
    land_shake_.advance(static_cast<float>(elapsed));
    kill_events_.clear();
    bot_deaths_.clear();
    tick_budget_ += elapsed;
    // Borrow at most one fixed tick so a fresh click can use this frame's eye and aim.
    const bool urgent = (click_ || alternate_) && tick_budget_ >= 0;
    while (!result().complete && (tick_budget_ >= tick_seconds || urgent)) {
        // port: app/site/local/weapon-loadout.mjs (select) @f74986c
        // port: app/site/next/js/CnrSARj_.js (switch request at the tick boundary) @f74986c
        if (playback_) {
            // run-replay-v1: the recorded switches and buys, at the tick they were made.
            while (playback_event_ < playback_events_.size() &&
                   playback_events_[playback_event_].value("at", std::size_t{0}) <= playback_pos_) {
                const auto& e = playback_events_[playback_event_++];
                const auto kind = e.value("kind", "");
                if (kind == "armor") { round_.buy_armor(e.value("id", "")); continue; }
                if (kind == "timer") { round_.set_timer_paused(e.value("paused", false)); continue; }
                const auto name = e.value("weapon", "");
                if (kind == "buy") { buy(name); continue; }
                bool slotted = false;
                for (int slot = 0; slot < 3; ++slot) if (slot_weapon(slot) == name) { pending_slot_ = slot; slotted = true; }
                // The viewer's loadout may not hold the recorded gun (runs saved before "launch" was
                // recorded): equip it anyway, as a fresh draw, like the headless replay does.
                if (!slotted && !name.empty()) buy(name);
            }
            if (playback_pos_ >= playback_inputs_.size()) break;
        }
        if (track_no_fire_) pending_slot_.reset(); // bot-tracking-nogun-v1: no weapon switch
        bool picked = false; // auto-equip-v1: the player chose a slot this tick
        if (const auto requested = std::exchange(pending_slot_, std::nullopt)) {
            picked = true;
            round_.cancel_ability_weapon();
            if (auto selection = loadout_.select(*requested, round_.weapon_state())) {
                record_run_event("equip", {{"weapon", selection->weapon}});
                round_.equip(selection->weapon, selection->state, selection->readySeconds);
                equip_start_ = fx_time();
                equip_ready_ = equip_start_ + selection->readySeconds;
                ads_after_draw_ = ads_held_;
                inspect_start_.reset();
                seen_equip_count_ = round_.equip_count();
            } else if (round_.equip_count() != seen_equip_count_) {
                // ability-equip-v2: the slot key of the slot already held (3 with the knife out under
                // Headhunter) only puts the ability gun away; the returning gun still draws from the start.
                seen_equip_count_ = round_.equip_count();
                equip_start_ = fx_time();
                equip_ready_ = equip_start_ + round_.weapon().equipReadySeconds;
                ads_after_draw_ = ads_held_;
            }
        }
        auto input = intent_;
        const auto& melee_skin = tracer_skins_[static_cast<std::size_t>(DrillWeaponSlot::melee)];
        input.naruKami = av::melee::is_naru_kami(melee_skin);
        input.kuronamiMelee = melee_skin == "kuronami";
        // level-looks-v1: a chosen lower level is a pack of its own, with one shape unless it says otherwise.
        const auto level_look = av::skin_levels::look(melee_skin);
        const std::string held_knife(level_look.empty() ? std::string_view{melee_skin} : level_look);
        const auto held_form = round_.weapon_state().naru.form;
        if (av::melee::is_imported(held_knife)) input.formSwap = av::melee::imported_forms().get(held_knife).swap;
        input.meleeSwingCount = input.formSwap[0] > 0
            ? av::melee::swing_count(av::melee::form_id(held_knife, held_form))
            : av::melee::swing_count(melee_skin, held_form == av::melee::NaruForm::kunai);
        if (const auto* folder = av::custom_skins::find(melee_skin); folder && folder->weapon == "melee") {
            const unsigned count = folder->playback->attacks.load();
            if (count) input.meleeSwingCount = count;
        }
        input.ability1 = std::exchange(ability_edge_[0], false);
        input.ability2 = std::exchange(ability_edge_[1], false);
        input.ability3 = std::exchange(ability_edge_[2], false);
        input.ultimate = std::exchange(ability_edge_[3], false);
        // iso-duel-no-abilities-v1 (17 Dec 2026, user): inside Iso's Kill Contract duel no ability
        // or ultimate casts, as in VALORANT's arena. Presses are dropped, not queued for later.
        if (round_.iso_duel()) {
            input.ability1 = input.ability2 = input.ability3 = input.ultimate = false;
            input.ability1Held = false;
        }
        input.weaponSelect = std::exchange(ability_edge_[4], false);
        input.use = std::exchange(use_edge_, false);
        input.fire = !release_fire_ && (click_ || intent_.fire);
        input.movement.jump = std::exchange(jump_, false);
        input.reload = std::exchange(reload_, false);
        input.alternate = std::exchange(alternate_, false);
        input.inspect = std::exchange(inspect_, false);
        if (track_no_fire_) {
            // bot-tracking-nogun-v1: no abilities, weapon switch, reload, alt fire or inspect.
            // track-moves-v1: except dashes and jumps where the drill allows them.
            const auto moves = track_moves_ ? moving_slots(round_.abilities().agent) : std::array<bool, 4>{};
            input.ability1 = input.ability1 && moves[0];
            input.ability2 = input.ability2 && moves[1];
            input.ability3 = input.ability3 && moves[2];
            input.ultimate = false;
            input.weaponSelect = false;
            input.reload = input.alternate = input.inspect = false;
            pending_slot_.reset();
        }
        const auto& inspect_gun = round_.weapon_state();
        const bool gun = weapon().id != "melee";
        const bool can_inspect = !track_no_fire_ && !input.fire && !input.alternate &&
            (!gun || (!input.reload && !inspect_gun.reloadEndTick && !inspect_gun.zoomLevel &&
                      inspect_gun.adsAmount <= 0));
        if (!can_inspect || queued_inspect_ != round_.equip_count()) queued_inspect_.reset();
        if (can_inspect && input.inspect) queued_inspect_ = round_.equip_count();
        if (!gun) input.inspect = false;
        // The melee event is consumed by the upcoming step; gun visuals start on this tick.
        const auto inspect_tick = inspect_gun.tick + (gun ? 0 : 1);
        if (queued_inspect_ && inspect_tick >= inspect_gun.equipReadyTick) {
            queued_inspect_.reset();
            if (gun) {
                if (audio) audio->gun_inspect(weapon().id);
                inspect_start_ = fx_time();
            } else {
                input.inspect = true;
            }
        }
        // kuronami-vandal-inspect: a reload, ADS or zoom drops the running gun inspect. Shots
        // after the inspect start end it in the viewmodel (fire_seconds <= inspect_seconds).
        if (gun && inspect_start_ && (inspect_gun.reloadEndTick || inspect_gun.zoomLevel ||
                                      inspect_gun.adsAmount > 0))
            inspect_start_.reset();
        intent_.zoom.reset();
        // aim-ads-abilities port (OkAdunfX.js __aimKitBlock): no ADS during Jett's dash or Updraft,
        // while Neon's High Gear has the gun away or she slides, during Reyna's Dismiss, or while
        // Raze's launcher / satchel throw has the hands. Hold ADS comes back when the block ends.
        const auto& kit = round_.abilities();
        const auto& kit_state = round_.ability_state();
        const double kit_now = static_cast<double>(round_.weapon_state().tick) * av::sim::tick_seconds;
        const auto kit_at = [](std::int64_t t) { return static_cast<double>(t) * av::sim::tick_seconds; };
        const bool kit_block = kit.tailwindDashing || kit.updraftActive || kit.holstered || kit.sliding
            || kit.reynaHandsBusy || kit.cypherHandsBusy || kit.hushHandsBusy
            || (kit_state.agent == av::sim::AgentId::raze
                && (kit.razeLauncher
                    || (kit_state.rzThrowAt >= 0 && kit_now - kit_at(kit_state.rzThrowAt) < .7)
                    || (kit_state.rzAwayAt >= 0 && kit_at(kit_state.rzAwayAt) > kit_now)));
        if (kit_block) {
            input.zoom = 0;
            if (ads_held_) intent_.zoom = std::max(1, intent_.zoom.value_or(1));
            else intent_.zoom.reset();
        } else {
            intent_.zoom.reset();
            // ads-after-draw-v3 + ads-during-draw-v1: a right click held through a switch (hold ADS)
            // aims the new gun right away, during its draw; firing still waits for the ready time.
            // Toggle ADS resets on a switch, as in VALORANT.
            const auto& levels = round_.weapon().levels;
            if (ads_after_draw_) {
                ads_after_draw_ = false;
                if (ads_held_ && !input.zoom && !levels.empty() && round_.weapon_state().zoomLevel == 0)
                    input.zoom = zoom2_held_ ? std::min(2, static_cast<int>(levels.size())) : 1;
            }
            if (!ads_held_) ads_after_draw_ = false;
        }
        if (release_fire_) {
            release_fire_ = false;
        } else {
            release_fire_ = std::exchange(click_, false) && !intent_.fire;
        }
        previous_ = round_.player();
        previous_weapon_ = round_.weapon_state();
        previous_time_ = fx_time();
        previous_bot_poses_.clear();
        for (const auto& bot : round_.bots()) {
            previous_bot_poses_.emplace(bot.id, av::sim::bot_pose(bot));
        }
        const auto kills = result().kills;
        // bot-tracking-nogun-v1: no gun means no ADS (setEquipZoomBlocked(__aimNoGun)).
        if (track_no_fire_) input.zoom = 0;
        if (playback_) {
            input = playback_inputs_[playback_pos_++];
            view_.yaw = input.movement.view.yaw / radians;
            view_.pitch = input.movement.view.pitch / radians;
        } else if (!run_record_.is_null()) {
            run_record_["inputs"].push_back(encode_run_input(input));
        }
        round_.step(input);
        previous_holoflare_ = holoflare_;
        const auto& held = round_.weapon_state();
        if (melee_skin != "holoflare") {
            holoflare_ = previous_holoflare_ = {};
        } else if (weapon().id != "melee" || held.melee.tick < 0) {
            // Freeze the grip at the switch, not when the knife is drawn again.
            holoflare_.holster(previous_weapon_.tick * tick_seconds);
            previous_holoflare_ = holoflare_;
        } else if (held.melee.tick == held.tick && held.melee.tick != previous_weapon_.melee.tick) {
            holoflare_.begin(held.tick * tick_seconds, held.melee.inspect);
        }
        if (playback_ && result().kills > kills) playback_kill_ticks_.push_back(playback_pos_);
        {
            // auto-equip-v1 (VALORANT EquipmentSetting_AutoEquipPrioritization / IgnoresMelee): when an
            // ability gives the gun back (ability gun over, hands free again), the sim redraws the gun held
            // last; switch to the strongest slot and/or away from the knife if the player asked for it.
            const auto& k = round_.abilities();
            const bool taken = k.holstered || k.reynaHandsBusy || k.cypherHandsBusy || k.isoHandsBusy ||
                k.razeHandsBusy || k.razeLauncher || weapon().id != slot_weapon(active_slot());
            // run-replay-v1: not while watching; the recording already holds the player's own switches.
            if (gun_taken_ && !taken && !picked && !pending_slot_ && !playback_ && (auto_strongest_ || auto_skip_melee_)) {
                const int target = auto_equip_slot(active_slot());
                if (target != active_slot()) pending_slot_ = target;
            }
            gun_taken_ = taken;
            // equip-last-v1: remember the slot held before the current one.
            if (active_slot() != held_slot_) {
                if (held_slot_ >= 0) last_slot_ = held_slot_;
                held_slot_ = active_slot();
            }
        }
        // iso-duel-result-native-v1: each new duel after the first puts you back at the spawn,
        // facing the spawn's way (CnrSARj_.js isoDuelStart); the result goes on the session record.
        if (const auto duel = round_.iso_duel()) {
            auto& rec = iso_session_;
            if (duel->duels != rec.seen_duel) {
                if (rec.seen_duel > 0) {
                    view_.yaw = drill_.doc.playerSpawn.yaw / radians;
                    view_.pitch = 0;
                    last_spring_yaw_ = view_.yaw;
                    last_spring_pitch_ = view_.pitch;
                }
                rec.seen_duel = duel->duels;
                rec.seen_result.clear();
            }
            if (!duel->result.empty() && rec.seen_result.empty()) {
                rec.seen_result = duel->result;
                if (duel->result == "win") {
                    ++rec.w;
                    ++rec.streak;
                    if (const double k = duel->resultAt - duel->dropAt; k >= 0) rec.kills.push_back(k);
                } else {
                    duel->result == "loss" ? ++rec.l : ++rec.t;
                    rec.streak = 0;
                }
                rec.best = std::max(rec.best, rec.streak);
            }
        }
        // ability-equip-v1: ability guns (Chamber Headhunter / Tour de Force, Blade Storm) and putting
        // them away swap the gun inside the sim (equipCount); restart the equip clip like a slot switch.
        if (round_.equip_count() != seen_equip_count_) {
            tour_presentation_.ability_equip(round_.abilities().abilityWeapon, round_.equip_count());
            seen_equip_count_ = round_.equip_count();
            inspect_start_.reset();
            equip_start_ = fx_time();
            equip_ready_ = equip_start_ + round_.weapon().equipReadySeconds;
            ads_after_draw_ = ads_held_;
        }
        if (round_.has_drop_blocks()) {
            auto hidden = round_.hidden_block_ranges();
            if (hidden != hidden_blocks_) {
                hidden_blocks_ = std::move(hidden);
                visible_blocks_.clear();
                visible_block_colors_.clear();
                if (!hidden_blocks_.empty()) {
                    visible_blocks_.reserve(blocks_.size());
                    visible_block_colors_.reserve(block_colors_.size());
                    for (std::size_t i = 0; i < blocks_.size(); ++i) {
                        const bool skip = std::ranges::any_of(hidden_blocks_, [&](const auto& r) {
                            return i >= r.first && i < r.second;
                        });
                        if (!skip) {
                            visible_blocks_.push_back(blocks_[i]);
                            if (i < block_colors_.size()) {
                                visible_block_colors_.push_back(block_colors_[i]);
                            }
                        }
                    }
                }
            }
            auto hidden_proj = round_.hidden_projectile_block_ranges();
            if (hidden_proj != hidden_proj_blocks_) {
                hidden_proj_blocks_ = std::move(hidden_proj);
                projectiles_.set_block_range_enabled(0, projectile_blocks_.size(), true);
                for (const auto& r : hidden_proj_blocks_) {
                    projectiles_.set_block_range_enabled(r.first, r.second, false);
                }
            }
        }
        body_air_.tick(previous_.grounded, round_.player().grounded, float(round_.player().velocity.y), fx_time());
        if (!previous_.grounded && round_.player().grounded) {
            land_shake_.trigger(static_cast<float>(std::max(0.0, -previous_.velocity.y)));
        }
        if (const auto pellets = round_.pellets(); !pellets.empty()) {
            const auto av = round_.abilities();
            shot_effects_.add(pellets, round_.player().view, fx_time(), false, round_.bots(),
                              weapon().id, weapon().id == loadout_.active_weapon()
                                  ? std::string_view{tracer_skins_[loadout_.active()]} : std::string_view{},
                              0, av.bladeBurst, av.bladeThrowIndex);
        }
        // melee-hits-v1: OkAdunfX.js melee-feedback-v1: blood at the knife point on a bot,
        // knife mark + surface sound on a wall (the body hit sound comes from round_.hits()).
        for (const auto& melee : round_.melee_hits()) {
            if (melee.actor) {
                shot_effects_.note_hurt(*melee.actor, HitZone::body, melee.direction, fx_time());
                shot_effects_.confirm_hit(melee.point, HitZone::body, std::nullopt, true,
                                          fx_time(), *melee.actor);
            } else if (melee.wall) {
                if (audio) audio->melee_wall();
                shot_effects_.add_knife_mark(melee.point, melee.normal, melee.heavy, fx_time());
            }
        }
        const auto bot_row = [&](std::uint32_t id) {
            CombatParticipantReport row;
            const auto bot = std::ranges::find(round_.bots(), id, &DrillBot::id);
            row.player_name = "Bot";
            if (bot != round_.bots().end()) {
                const auto& actors = drill_.doc.actors;
                const auto actor = std::ranges::find(actors, bot->templateId, &SceneActor::id);
                if (actor != actors.end() && !actor->name.empty()) row.player_name = actor->name;
                const auto& spawners = drill_.doc.spawners;
                const auto spawner = std::ranges::find(spawners, bot->spawnerId, &SceneSpawner::id);
                if (spawner != spawners.end() && spawner->name && !spawner->name->empty())
                    row.player_name = *spawner->name;
                row.agent_id = bot->body->look.value_or("");
                row.agent_name = combat_display_name(row.agent_id);
                row.weapon_id = bot->body->weapon.value_or(bot->armed ? "vandal" : "");
                row.weapon_name = combat_display_name(row.weapon_id);
            }
            return row;
        };
        const auto participant = [&](std::uint32_t id) -> CombatParticipantReport& {
            const auto known = combat_participants_.find(id);
            return known != combat_participants_.end() ? known->second
                                                       : combat_participants_.emplace(id, bot_row(id)).first->second;
        };
        if (drill_.doc.rules.playerDeath == "endRound") {
            for (const auto& hit : round_.hits())
                participant(hit.id).record(true, hit.zone, hit.damage);
        }
        for (const auto& shot : round_.enemy_shots()) {
            if (shot.trace) shot_effects_.add_remote(*shot.trace, fx_time(), shot.id);
            if (!shot.hit || shot.damage <= 0) continue;
            shot_effects_.note_hurt(0x7fffff01u, shot.zone, shot.direction, fx_time());
            shot_effects_.damage_from(shot.origin, fx_time());
            if (shot.healthAfter <= 0 && !player_death_.from) {
                player_death_.region = shot.zone == HitZone::head ? "Headshot"
                    : shot.zone == HitZone::legs ? "Legshot" : "Normal";
                add_to_kill_feed(bot_row(shot.id), false, shot.zone == HitZone::head);
                player_death_.damage = shot.damage;
                player_death_.from = std::array<float, 3>{static_cast<float>(shot.origin.x),
                    static_cast<float>(shot.origin.y), static_cast<float>(shot.origin.z)};
            }
            if (drill_.doc.rules.playerDeath == "endRound") {
                auto& row = participant(shot.id);
                row.record(false, shot.zone, shot.damage);
                if (shot.healthAfter <= 0 && !killer_id_) {
                    killer_id_ = shot.id;
                    row.is_killer = true;
                    const auto bot = std::ranges::find(round_.bots(), shot.id, &DrillBot::id);
                    combat_report_.set_killer(row, bot == round_.bots().end() ? 0 : bot->health,
                                              bot == round_.bots().end() ? 0 : bot->armor);
                }
            }
        }
        // skip-death-anim-v1 (19 Dec 2026): Settings "Skip death animation" ends the round at once
        // (no death_age_ -> frame_loop shows the results the same frame), like before player-death-cam-v2.
        // skip-death-fade-v1 (19 Dec 2026, user: "weird hitch after respawning"): an auto-restart keeps the
        // engine's last frame up while the next round loads (~.4 s). Without the death camera that frame was
        // live gameplay, frozen, then a jump to spawn; a short fade to black hides the load like before.
        if (result().playerDied && skip_death_cam_ && !skip_fade_age_) skip_fade_age_ = 0.0;
        if (result().playerDied && !death_age_ && !skip_death_cam_) {
            // player-death-cam-v2: VALORANT's death camera instead of the web's instant end:
            // the view pulls back over the player's own body (its death clip) for ~2 s, then
            // the round ends (frame_loop waits for fade). d3f15a6 had turned this off.
            death_age_ = 0;
            combat_report_.active = true;
            if (!killer_id_) combat_report_.killer_player_name = "Environment";
            for (const auto& [id, row] : combat_participants_) combat_report_.opponents.push_back(row);
            std::ranges::stable_sort(combat_report_.opponents, std::greater{}, &CombatParticipantReport::is_killer);
        }
        // bot-tracking-blip-v2 / bot-tracking-glow-v1 (OkAdunfX.js av, track-blip.mjs): only in
        // no-gun tracking drills (rules.trackNoFire).
        if (track_no_fire_) {
            const auto on = round_.track_on();
            const double now = static_cast<double>(round_.tick()) * av::sim::tick_seconds;
            if (!on) {
                blip_was_ = false;
            } else {
                if (!(blip_was_ && now < blip_next_)) {
                    blip_was_ = true;
                    blip_next_ = now + .14;
                    if (audio) audio->track_blip();
                }
                track_last_tick_ = static_cast<double>(round_.tick());
                track_last_ = *on;
            }
        }
        if (audio) {
            audio->step(round_, input.alternate, tourdeforce_initial_equip());
        }
        tick_budget_ -= tick_seconds;
        if (result().fell) {
            previous_ = round_.player();
            previous_weapon_ = round_.weapon_state();
            previous_time_ = fx_time();
        }
        if (!round_.hits().empty() || result().kills != kills) {
            hit_feedback_ = .16;
        }
        // Kill finisher: only a kill that clears the drill starts it, never the timer.
        const bool cleared = finisher_.update({fx_time(), result().kills, result().complete, result().playerDied,
                                               result().endReason == "cleared"});
        if (result().kills > kills) {
            const auto& log = result().killLog;
            for (auto i = static_cast<std::size_t>(kills); i < log.size(); ++i) {
                const auto& kill = log[i];
                const bool headshot = std::ranges::any_of(round_.hits(), [&](const DrillHit& hit) {
                    return hit.id == kill.id && hit.zone == HitZone::head;
                });
                // kill-stage-sync-v1: the banner stage is the kill sound's stage (round kill
                // count wrapped to 1..5, av/core/kill_stage.hpp), so kill 6 shows stage 1 again.
                last_kill_time_ = fx_time();
                kill_events_.push_back({fx_time(), headshot, av::kill_stage(i + 1), {},
                                        static_cast<unsigned>(i + 1)});
                if (!playback()) ++session_total_kills();
                const auto fallen = std::ranges::find(round_.bots(), kill.id, &DrillBot::id);
                if (fallen != round_.bots().end() && fallen->body->shape == BodyShape::humanoid)
                    add_to_kill_feed(bot_row(kill.id), true, headshot); // not for ball targets
                // port: app/site/local/bot-ragdoll.mjs (start): the killing shot's hit part
                // picks the region; shot events carry no damage (999, the Large rows), a knife
                // hit is a body hit with its melee damage.
                bool head = false, leg = false;
                double melee_damage = -1;
                for (const auto& hit : round_.hits()) {
                    if (hit.id != kill.id) continue;
                    head = head || hit.zone == HitZone::head;
                    leg = leg || hit.zone == HitZone::legs;
                    melee_damage = std::max(melee_damage, hit.damage);
                }
                const bool last = cleared && i + 1 == log.size(); // two bots with one bullet: only the last
                if (weapon().id == "melee") {
                    bot_deaths_.push_back({kill.id, "Normal", melee_damage >= 0 ? melee_damage : 999, last});
                } else {
                    bot_deaths_.push_back({kill.id, head ? "Headshot" : leg ? "Legshot" : "Normal", 999, last});
                }
            }
        }
        if (tick_budget_ < tick_seconds) {
            break;
        }
    }
    // win-coast-v1: after the last kill the player keeps looking and walking for
    // win_coast_seconds (no shots); frame_loop shows the results after it.
    if (result().complete && !result().playerDied) {
        if (!win_age_) win_age_ = 0.0;
        else *win_age_ += elapsed;
        // A click or jump skips the rest of a finisher; the last shot itself does not count.
        if (!intent_.fire && !jump_) win_released_ = true;
        else if (win_released_ && *win_age_ > win_coast_seconds) win_hold_ = std::min(win_hold_, *win_age_ + .3);
        while (*win_age_ < win_hold_ && tick_budget_ >= tick_seconds) {
            auto input = intent_;
            input.fire = false;
            input.movement.jump = std::exchange(jump_, false);
            previous_ = round_.player();
            previous_weapon_ = round_.weapon_state();
            previous_time_ = fx_time();
            previous_bot_poses_.clear();
            for (const auto& bot : round_.bots()) {
                previous_bot_poses_.emplace(bot.id, av::sim::bot_pose(bot));
            }
            round_.coast(input);
            tick_budget_ -= tick_seconds;
        }
    }
    if (result().complete) save_run();
    shot_effects_.expire(fx_time());
    const auto cc_rockets = round_.copycat_rockets();
    const auto cc_booms = round_.copycat_booms();
    const auto satchels = round_.intercept_satchels();
    shot_effects_.set_ability_vfx(round_.abilities(), round_.ability_state(),
                                  round_.cloudburst_rules(),
                                  static_cast<std::int64_t>(round_.tick()), fx_time(),
                                  round_.hold_dot(), round_.bots(), cc_rockets, cc_booms, satchels);
}

double DrillSession::alpha() const
{
    return std::clamp(tick_budget_ < 0 ? 1.0 + tick_budget_ / tick_seconds
                                       : tick_budget_ / tick_seconds,
                      0.0, 1.0);
}

// bot-render-pose-v1: port of aimval ff76063.
av::sim::DrillBodies::Pose interpolate_bot_pose(const av::sim::DrillBodies::Pose& previous,
                                                const av::sim::DrillBodies::Pose& current,
                                                double alpha, double teleport_m)
{
    const double t = std::clamp(alpha, 0.0, 1.0);
    const auto delta = current.position - previous.position;
    if (glm::dot(delta, delta) > teleport_m * teleport_m) return current;
    auto pose = current;
    pose.position = previous.position + delta * t;
    pose.yaw = previous.yaw + std::remainder(current.yaw - previous.yaw, 2 * std::numbers::pi) * t;
    pose.crouch = std::lerp(previous.crouch, current.crouch, t);
    pose.pitch = std::lerp(previous.pitch, current.pitch, t);
    if (current.walkTime >= previous.walkTime) {
        pose.walkTime = std::lerp(previous.walkTime, current.walkTime, t);
    }
    return pose;
}

av::sim::DrillBodies::Pose DrillSession::bot_draw_pose(const av::sim::DrillBot& bot,
                                                       double alpha) const
{
    const auto current = av::sim::bot_pose(bot);
    // AIMVAL_BOT_TICK_POSE=1 draws bots at the tick pose again (A/B).
    static const bool tick_pose = std::getenv("AIMVAL_BOT_TICK_POSE") != nullptr;
    const auto previous = previous_bot_poses_.find(bot.id);
    if (tick_pose || previous == previous_bot_poses_.end()) return current;
    return interpolate_bot_pose(previous->second, current, alpha);
}

// A sniper's scope picture is gone the moment it is off, so its zoom may not fade: else the gun stands
// in the middle of the still zoomed view for a tick or two (also after a scoped shot).
static bool scope_just_off(const WeaponState& gun, const WeaponDefinition& weapon)
{
    return gun.zoomLevel <= 0 && !weapon.levels.empty() && weapon.levels.front().scoped;
}

av::MapCamera DrillSession::camera(double fov) const
{
    return camera(fov, alpha());
}

av::MapCamera DrillSession::camera(double fov, double a) const
{
    const double interp = std::clamp(a, 0.0, 1.0);
    const auto pose = movement_.interpolate(previous_, round_.player(), interp);
    const auto& gun = round_.weapon_state();
    const double cam_yaw = std::lerp(previous_weapon_.cameraRecoil.yaw, gun.cameraRecoil.yaw, interp);
    const double cam_pitch = std::lerp(previous_weapon_.cameraRecoil.pitch, gun.cameraRecoil.pitch, interp);
    const double zoom_mag = scope_just_off(gun, weapon()) ? 1.0
        : std::lerp(previous_weapon_.zoomMagnification, gun.zoomMagnification, interp);
    const double zoom_fov = 2 * std::atan(std::tan(fov * radians / 2) / zoom_mag) / radians;
    const auto shake = land_shake_.sample();
    return {{float(pose.eye.x), float(pose.eye.y) + shake.eye_y_m, float(pose.eye.z)},
            float(view_.yaw * radians + cam_yaw),
            float(view_.pitch * radians + cam_pitch), float(zoom_fov), shake.roll_rad};
}

void set_viewmodel_fire(av::ViewmodelInput& view, const WeaponState& previous,
                       const WeaponState& current, double alpha, const WeaponDefinition& weapon)
{
    const auto render_tick = current.tick - 1 + alpha;
    if (weapon.id == "melee") {
        const auto& event = current.melee.tick > render_tick ? previous.melee : current.melee;
        if (event.tick >= 0) {
            if (event.inspect) {
                view.melee_inspect_tick = event.tick;
                view.inspect_seconds = static_cast<float>((render_tick - event.tick) * tick_seconds);
                view.melee_transform = event.transform;
                view.melee_from_kunai = event.from == av::melee::NaruForm::kunai;
                view.melee_kunai = event.form == av::melee::NaruForm::kunai;
            } else {
                view.fire_tick = event.tick;
                view.fire_seconds = static_cast<float>((render_tick - event.tick) * tick_seconds);
                view.melee_combo = event.combo;
                view.melee_heavy = event.heavy;
                view.fire_heavy = event.heavy;
                view.melee_kunai = event.form == av::melee::NaruForm::kunai;
            }
        } else {
            view.melee_kunai = current.naru.form == av::melee::NaruForm::kunai;
        }
        view.melee_form_now = current.naru.form == av::melee::NaruForm::kunai;
        return;
    }
    const auto& shots = current.viewmodel_burst.last_tick > render_tick
        ? previous.viewmodel_burst : current.viewmodel_burst;
    if (shots.last_tick < 0) {
        return;
    }
    view.fire_tick = shots.last_tick;
    view.fire_seconds = static_cast<float>((render_tick - shots.last_tick) * tick_seconds);
    view.fire_burst_span = static_cast<float>((shots.last_tick - shots.first_tick) * tick_seconds);
    view.fire_burst_index = shots.index;
    view.fire_heavy = shots.heavy;
    view.muzzle_zoomed = shots.zoomed; // muzzle-port-v1
    view.muzzle_spread = shots.spread_degrees;
    view.muzzle_firing_error = shots.firing_degrees;
    view.fire_recovery_seconds = shots.recovery_seconds; // ads-recoil-v1
    const double rate = current.zoomLevel > 0 ? weapon.zoomFireRate : weapon.fireRate;
    view.fire_interval_seconds = shots.interval_ticks > 0
        ? static_cast<float>(shots.interval_ticks * tick_seconds)
        : rate > 0 ? static_cast<float>(1.0 / rate) : 0.f;
}

// The kick of the gun and the view, the spread and the zoomed picture at a moment between two ticks. After `ads` is set.
void set_viewmodel_recoil(av::ViewmodelInput& view, const WeaponState& previous,
                          const WeaponState& current, double alpha, const WeaponDefinition& weapon)
{
    // Upstream hands the viewmodel -recoilYaw, matching the spring's yaw sign.
    view.recoil_yaw = static_cast<float>(
        -std::lerp(previous.shotRecoil.yaw, current.shotRecoil.yaw, alpha) / radians);
    view.recoil_pitch = static_cast<float>(
        std::lerp(previous.shotRecoil.pitch, current.shotRecoil.pitch, alpha) / radians);
    // ads-recoil-v1: ads-session.mjs hands camRecoilYawDeg = -camRecoilYaw like recoilYawDeg.
    view.cam_recoil_yaw = static_cast<float>(
        -std::lerp(previous.cameraRecoil.yaw, current.cameraRecoil.yaw, alpha) / radians);
    view.cam_recoil_pitch = static_cast<float>(
        std::lerp(previous.cameraRecoil.pitch, current.cameraRecoil.pitch, alpha) / radians);
    view.world_fov_ratio = scope_just_off(current, weapon) ? 1.f : static_cast<float>(1.0 / std::max(1e-3, std::lerp(
        previous.zoomMagnification, current.zoomMagnification, alpha)));
    const auto& spray = current.zoomLevel > 0 ? current.zoom : current.hip;
    const auto& spread = spray.spread;
    const double progress = spread.duration > 0 ? 1.0 - spread.remaining / spread.duration : 1.0;
    view.firing_error = static_cast<float>(std::lerp(spread.start, spread.target, progress));
    if (weapon.id == "headhunter") {
        // OkAdunfX.js:289631: Headhunter ADS scales viewModelFov by (1 - 0.44286 * ads).
        view.fov_horizontal *= (1.f - 0.44286f * view.ads);
    } else if (current.zoomLevel > 0) {
        const auto fov = weapon.levels.at(current.zoomLevel - 1).viewmodelFovDegrees;
        // ads-session.mjs viewFov: the setting scales by fov1PDegrees / 70 (BiMsX6Xn.js defaultViewFov).
        if (fov > 0) {
            view.fov_horizontal *= std::lerp(1.f, float(fov) / 70.f, view.ads);
        }
    }
}

av::ViewmodelInput DrillSession::weapon_view() const
{
    return weapon_view(alpha());
}

av::ViewmodelInput DrillSession::weapon_view(double a) const
{
    const double interp = std::clamp(a, 0.0, 1.0);
    const auto& gun = round_.weapon_state();
    const auto& current_player = round_.player();
    const Vec3 vel{
        std::lerp(previous_.velocity.x, current_player.velocity.x, interp),
        std::lerp(previous_.velocity.y, current_player.velocity.y, interp),
        std::lerp(previous_.velocity.z, current_player.velocity.z, interp),
    };
    av::ViewmodelInput model;
    model.fov_horizontal = viewmodel_fov_;
    const double seconds = std::lerp(previous_time_, fx_time(), interp);
    const auto av = round_.abilities();
    model.player_arms = agent_parts(av.agent).arms;
    model.tourdeforce_initial_equip = tourdeforce_initial_equip();
    // agent-kits-v1: port DXHU7cEs.js __aimReynaClip / __aimIsoClip / __aimRazeClip.
    if (av.agent == av::sim::AgentId::reyna) {
        constexpr double inSec = 0.08, outSec = 0.15;
        double bestAt = -1.0;
        auto pick = [&](std::int64_t atTick, std::string name, double clipLen) {
            if (atTick < 0) return;
            const double at = static_cast<double>(atTick) * av::sim::tick_seconds;
            const double t = seconds - at;
            if (t < 0 || t >= clipLen + outSec || at <= bestAt) return;
            bestAt = at;
            const double w = std::min({1.0, t / inSec, t < clipLen ? 1.0 : 1.0 - (t - clipLen) / outSec});
            model.ability_kit = "reyna-kit";
            model.ability_clip = std::move(name);
            model.ability_clip_time = static_cast<float>(std::min(t, clipLen));
            model.ability_clip_weight = static_cast<float>(std::clamp(w, 0.0, 1.0));
        };
        pick(av.reynaDevourAt, "devour", 0.90);
        if (av.reynaDismissAt >= 0 && av.reynaDismissUntil > av.reynaDismissAt) {
            const double at = static_cast<double>(av.reynaDismissAt) * av::sim::tick_seconds;
            const double until = static_cast<double>(av.reynaDismissUntil) * av::sim::tick_seconds;
            if (seconds >= at && seconds < until && at > bestAt) {
                bestAt = at;
                const double t = seconds - at;
                model.ability_kit = "reyna-kit";
                model.ability_clip = "dismiss";
                model.ability_clip_time = static_cast<float>(t);
                model.ability_clip_weight = static_cast<float>(std::min(1.0, t / inSec));
            } else if (seconds >= until) {
                pick(av.reynaDismissUntil, "dismissEnd", 0.65041);
            }
        }
    } else if (av.agent == av::sim::AgentId::iso && av.isoCastAt >= 0) {
        const double t = seconds - static_cast<double>(av.isoCastAt) * av::sim::tick_seconds;
        constexpr double len = 1.1, outSec = 0.15;
        if (t >= 0 && t < len + outSec) {
            model.ability_kit = "iso-kit";
            model.ability_clip = "cast";
            model.ability_clip_time = static_cast<float>(std::min(t, len));
            model.ability_clip_weight = static_cast<float>(t < len ? 1.0 : 1.0 - (t - len) / outSec);
        }
    } else if (av.agent == av::sim::AgentId::raze) {
        if (av.razeFireAt >= 0 && seconds >= static_cast<double>(av.razeFireAt) * av::sim::tick_seconds) {
            const double t = seconds - static_cast<double>(av.razeFireAt) * av::sim::tick_seconds;
            model.ability_kit = "raze-kit";
            model.ability_clip = "fire";
            model.ability_clip_time = static_cast<float>(std::min(t, 0.81699));
            model.ability_clip_weight = 1.f;
        } else if (av.razeEquipAt >= 0
                   && seconds >= static_cast<double>(av.razeEquipAt) * av::sim::tick_seconds) {
            const double t = seconds - static_cast<double>(av.razeEquipAt) * av::sim::tick_seconds;
            const double eqLen = av.razeQuick ? 0.48387 : 1.90014;
            model.ability_kit = "raze-kit";
            if (t < eqLen) {
                model.ability_clip = av.razeQuick ? "quick" : "equip";
                model.ability_clip_time = static_cast<float>(t);
            } else {
                model.ability_clip = "idle";
                model.ability_clip_time = static_cast<float>(t - eqLen);
            }
            model.ability_clip_weight = 1.f;
        } else if (av.razeThrowAt >= 0) {
            const double t = seconds - static_cast<double>(av.razeThrowAt) * av::sim::tick_seconds;
            constexpr double len = 0.7352833, outSec = 0.15;
            if (t >= 0 && t < len + outSec) {
                model.ability_kit = "raze-kit";
                model.ability_clip = "throw";
                model.ability_clip_time = static_cast<float>(
                    t < 0.23529412 ? t * 0.85 : std::min(0.5, 0.2 + (t - 0.23529412) * 0.6));
                model.ability_clip_weight = static_cast<float>(t < len ? 1.0 : 1.0 - (t - len) / outSec);
            }
        }
    } else if (av.agent == av::sim::AgentId::cypher && !av.cypherCamPossessed) {
        constexpr double outSec = 0.15;
        auto play_once = [&](std::int64_t atTick, const char* clip, double clipLen, double playDur) -> bool {
            if (atTick < 0) return false;
            const double t = seconds - static_cast<double>(atTick) * av::sim::tick_seconds;
            if (t < 0 || t >= playDur + outSec) return false;
            model.ability_kit = "cypher-kit";
            model.ability_clip = clip;
            const double mapped = playDur > 1e-4 ? std::min(clipLen, (t / playDur) * clipLen) : 0.0;
            model.ability_clip_time = static_cast<float>(mapped);
            model.ability_clip_weight = static_cast<float>(t < playDur ? 1.0 : 1.0 - (t - playDur) / outSec);
            return true;
        };
        if (av.cypherEquipping == 1 && av.cypherEquipAt >= 0) {
            const double t = std::max(0.0, seconds - static_cast<double>(av.cypherEquipAt) * av::sim::tick_seconds);
            model.ability_kit = "cypher-kit";
            if (t < 0.80) {
                model.ability_clip = "trapEquip";
                model.ability_clip_time = static_cast<float>((t / 0.80) * 1.63399);
            } else {
                model.ability_clip = "trapIdle";
                model.ability_clip_time = static_cast<float>(std::fmod(t - 0.80, 0.13889));
            }
            model.ability_clip_weight = 1.f;
        } else if (av.cypherEquipping == 3 && av.cypherEquipAt >= 0) {
            const double t = std::max(0.0, seconds - static_cast<double>(av.cypherEquipAt) * av::sim::tick_seconds);
            model.ability_kit = "cypher-kit";
            if (t < 0.80) {
                model.ability_clip = "camEquip";
                model.ability_clip_time = static_cast<float>((t / 0.80) * 2.63374);
            } else {
                model.ability_clip = "camIdle";
                model.ability_clip_time = 0.f;
            }
            model.ability_clip_weight = 1.f;
        } else {
            // Most recent one-shot cast wins (Trapwire place, Spycam place, Cyber Cage throw).
            const std::int64_t best = std::max({av.cypherTrapPlaceAt, av.cypherCamPlaceAt, av.cypherCageThrowAt});
            if (best >= 0) {
                if (best == av.cypherTrapPlaceAt) (void)play_once(av.cypherTrapPlaceAt, "trapFire", 0.93444, 0.90);
                else if (best == av.cypherCamPlaceAt) (void)play_once(av.cypherCamPlaceAt, "camFire", 1.30081, 0.90);
                else (void)play_once(av.cypherCageThrowAt, "cageThrow", 0.50052, 0.55);
            }
        }
    } else if (av.agent == av::sim::AgentId::hush) {
        // hush-kit-v1: her own clips. Without them on this PC the hands stay empty.
        using Act = av::sim::AbilityState::HushAct;
        const auto& hu = round_.ability_state();
        constexpr double in_seconds = 0.08, out_seconds = 0.15;
        const auto since = [&](std::int64_t tick) { return seconds - static_cast<double>(tick) * av::sim::tick_seconds; };
        // `over`: seconds since the hands were free again, negative while they are not.
        const auto show = [&](const char* kit, const char* clip, double t, double over, const char* effect,
                              bool from_gun = true) {
            // The picture runs up to a tick behind the round: a clip that began in this tick shows its first
            // frame, or the hands were gone for one picture.
            if (t < 0 && t >= -2 * av::sim::tick_seconds) t = 0;
            if (t < 0 || over >= out_seconds) return;
            model.ability_kit = kit;
            model.ability_clip = clip;
            model.ability_clip_time = static_cast<float>(t);
            model.ability_clip_weight = static_cast<float>(
                std::clamp(std::min(from_gun ? t / in_seconds : 1.0, 1.0 - over / out_seconds), 0.01, 1.0));
            if (effect) model.ability_effects.push_back({effect, static_cast<float>(t)});
        };
        if (hu.huEquip == 3) {
            show("hush-kit", "ultEquip", since(hu.huEquipAt), -1, "hush-hands-x");
        } else if (hu.huEquip != 0) {
            const bool flash = hu.huEquip == 1;
            show(flash ? "hush-q-kit" : "hush-e-kit", "diceEquip", since(hu.huEquipAt), -1,
                 flash ? "hush-hands-q" : "hush-hands-e");
        } else if (hu.huAct != Act::none) {
            const double t = since(hu.huActAt), over = av.hushHandsBusy ? -1 : since(hu.huHandsFreeTick);
            const char* dice = hu.huActDie == 0 ? "hush-q-kit" : "hush-e-kit";
            switch (hu.huAct) {
            case Act::flow: show("hush-kit", "flow", t, over, "hush-hands-flow"); break;
            case Act::dash:
                show("hush-kit", "flowDash", t, hu.huFlow == av::sim::AbilityState::HushFlowPhase::dash
                    ? -1 : since(hu.huFlowSince), "hush-hands-dash");
                break;
            case Act::toss: show(dice, "diceThrow", t, over, nullptr, false); break;
            case Act::hold: show(dice, "diceHold", t, over, nullptr, false); break;
            case Act::redirect: show(dice, "diceRedirect", t, over, nullptr); break;
            case Act::fire: show("hush-kit", "ultFire", t, hu.huOrb ? -1 : over, "hush-hands-x-fire", false); break;
            case Act::pop: show("hush-kit", "ultPop", t, over, nullptr, false); break;
            case Act::none: break;
            }
        }
        model.hidden_without_kit = av.hushHandsBusy;
    }
    model.bladestorm_knives = av.blades;
    model.bladestorm_throw_index = av.bladeThrowIndex;
    model.bladestorm_burst = av.bladeBurst;
    model.hidden = !viewmodel_visible_ || av.cypherCamPossessed || (model.ability_kit.empty()
        && (av.reynaHandsBusy || av.isoHandsBusy || av.razeHandsBusy || av.hushHandsBusy));
    model.seconds = static_cast<float>(seconds);
    model.eliminations = result().kills;
    if (model.eliminations)
        model.elimination_seconds = static_cast<float>(std::max(0., seconds - last_kill_time_));
    // Skin state inputs (av/core/skin_state.hpp).
    model.total_kills = session_total_kills();
    model.ammo = gun.magazine;
    model.magazine_size = weapon().magazineSize;
    model.round_seed = round_seed_;
    if (const double age = finisher_.age(seconds); age >= 0) model.finisher_seconds = static_cast<float>(age);
    model.finisher_event = finisher_.events();
    // Upstream publishes equipAt from equipTick; the clip age starts at the last switch.
    model.equip_seconds = static_cast<float>(std::max(0.0, seconds - equip_start_));
    if (inspect_start_) model.inspect_seconds = static_cast<float>(seconds - *inspect_start_);
    const bool scope_off = scope_just_off(gun, weapon());
    model.ads = scope_off ? 0.f
        : static_cast<float>(std::lerp(previous_weapon_.adsAmount, gun.adsAmount, interp));
    model.moving = av::vm::movement_alpha(static_cast<float>(std::hypot(vel.x, vel.z)),
        static_cast<float>(weapon().runSpeed), intent_.movement.crouch, intent_.movement.walk,
        static_cast<float>(gun.zoomLevel > 0 ? weapon().zoomMoveRatio : 1.0));
    const auto fwd = av::map_forward(float(view_.yaw * radians), 0.f);
    const auto right = av::map_forward(float(view_.yaw * radians - std::numbers::pi / 2), 0.f);
    model.forward_speed = static_cast<float>(vel.x * fwd[0] + vel.z * fwd[2]);
    model.right_speed = static_cast<float>(vel.x * right[0] + vel.z * right[2]);
    model.vertical_speed = static_cast<float>(vel.y);
    model.camera_yaw = static_cast<float>(view_.yaw * radians);
    model.camera_pitch = static_cast<float>(view_.pitch * radians);
    model.grounded = current_player.grounded;
    model.crouch_alpha = static_cast<float>(
        std::lerp(previous_.crouchAmount, current_player.crouchAmount, interp));
    model.aim_yaw = aim_spring_.primary().aim_yaw();
    model.aim_pitch = aim_spring_.primary().aim_pitch();
    model.aim_yaw2 = aim_spring_.secondary().aim_yaw();
    model.aim_pitch2 = aim_spring_.secondary().aim_pitch();
    model.run_speed = static_cast<float>(weapon().runSpeed);
    model.zoomable = !weapon().levels.empty();
    model.is_melee = weapon().id == "melee";
    model.native_graph_frame = !model.is_melee;
    set_viewmodel_fire(model, previous_weapon_, gun, interp, weapon());
    if (model.is_melee) {
        const double render_tick = gun.tick - 1 + interp;
        const auto& form = gun.melee.tick > render_tick ? previous_holoflare_ : holoflare_;
        model.holoflare_alien = form.at(render_tick * tick_seconds);
        model.holoflare_event_alien = form.start_alien;
    }
    if (gun.reloadEndTick) {
        const double total_reload = gun.reloadDurationSeconds > 0
            ? gun.reloadDurationSeconds : weapon().reloadSeconds;
        model.empty_reload = gun.reloadEmpty || gun.magazine == 0;
        model.reload_per_round = gun.reloadPerRound;
        model.reload_duration_seconds = static_cast<float>(total_reload);
        model.reload_seconds = static_cast<float>(std::max(0.0,
            total_reload - (gun.reloadEndTick - (gun.tick - 1 + interp)) * tick_seconds));
    }
    // reload-tail-v1: the frame loop ends it with the skin's own clip (Viewmodel::reload_tail).
    const auto newer = [&](float age) { return age >= 0.f && (model.reload_seconds < 0.f || age < model.reload_seconds); };
    const float reload_running = model.reload_seconds;
    model.reload_seconds = reload_tail_.age(seconds, reload_running, weapon().reloadSeconds, model.ads > 0.f);
    if (reload_running < 0.f && model.reload_seconds >= 0.f) {
        model.reload_done = true;
        if (newer(model.fire_seconds) || newer(model.inspect_seconds) || newer(model.equip_seconds)) {
            reload_tail_ = {};
            model.reload_done = false;
            model.reload_seconds = -1.f;
        }
    }
    model.view_pitch = static_cast<float>(view_.pitch);
    set_viewmodel_recoil(model, previous_weapon_, gun, interp, weapon());
    jett_neon_hands(model, seconds, std::hypot(vel.x, vel.z), current_player.grounded);
    return model;
}

// jett-neon-hands-v1: port of DXHU7cEs.js aV (Jett kit clip pick) + __aimNeonClip, with the
// dash/smoke records from OkAdunfX.js k(). Clip lengths are the jett-kit / neon-kit anim lengths.
void DrillSession::jett_neon_hands(av::ViewmodelInput& model, double seconds, double speed,
                                   bool grounded) const
{
    using av::sim::tick_seconds;
    const auto& st = round_.ability_state();
    const double now = result().time;
    const auto loop = [](double t, double len) { return std::fmod(std::max(0.0, t), len); };
    if (st.agent == av::sim::AgentId::jett && st.enabled) {
        auto& J = jett_hands_;
        if (st.bladestormActive) {
            if (J.blade_equip < 0 || seconds < J.blade_equip) J.blade_equip = equip_start_;
            model.bladestorm_quick = equip_start_ > J.blade_equip;
        }
        if (st.tailwindPhase == 3) {
            const double at = static_cast<double>(st.tailwindSince) * tick_seconds;
            if (std::abs(J.dashAt - at) > 1e-6) {
                const double yaw = view_.yaw * radians;
                const double n = -st.tailwindDirX * std::sin(yaw) - st.tailwindDirZ * std::cos(yaw);
                const double e = st.tailwindDirX * std::cos(yaw) - st.tailwindDirZ * std::sin(yaw);
                J.dashAt = at;
                J.dashDir = std::abs(n) >= std::abs(e) ? (n >= 0 ? 'N' : 'S') : (e >= 0 ? 'E' : 'W');
            }
        }
        const auto& cb = st.cloudburst;
        if (cb.phase == 1) {
            const double at = static_cast<double>(cb.since) * tick_seconds;
            if (std::abs(J.smokeAt - at) > 1e-6) {
                J.smokeAt = at;
                J.smokeReleased = -1;
            }
        }
        if (J.smokeAt >= 0 && J.smokeReleased < 0 && (!cb.bending || cb.phase == 2)) {
            J.smokeReleased = now;
        }
        if (J.dashAt > now) J.dashAt = -1;
        if (J.smokeAt > now) J.smokeAt = -1;

        const auto weight = [](double a, double b, double in, double out) {
            return (in > 0 ? std::min(1.0, a / in) : 1.0)
                * (b > 0 ? (out > 0 ? std::max(0.0, 1.0 - b / out) : 0.0) : 1.0);
        };
        struct Pick { double at; const char* clip; double time; double weight; };
        std::optional<Pick> pick;
        const double updraftAt = st.updraftAt >= 0 ? static_cast<double>(st.updraftAt) * tick_seconds : -1;
        if (updraftAt >= 0) {
            constexpr double len = 0.8333333;
            const double t = seconds - updraftAt;
            if (t >= 0 && t < len) pick = Pick{updraftAt, "updraft", t, 1.0};
        }
        if (J.dashAt >= 0) {
            const double len = J.dashDir == 'W' ? 0.8 : J.dashDir == 'E' ? 0.63333 : 0.61667;
            static constexpr const char* names[] = {"dashN", "dashS", "dashE", "dashW"};
            const char* name = names[J.dashDir == 'N' ? 0 : J.dashDir == 'S' ? 1 : J.dashDir == 'E' ? 2 : 3];
            const double t = seconds - J.dashAt;
            if (t >= 0 && t < len + 0.05) {
                pick = Pick{J.dashAt, name, std::min(t, len), weight(t, t - len, 0, 0.05)};
            }
        }
        if (J.smokeAt >= 0 && (!pick || J.smokeAt > pick->at)) {
            constexpr double intro = 0.15, loopLen = 1.0, outro = 0.5;
            const double h = seconds - J.smokeAt;
            const double introEnd = J.smokeAt + intro;
            const double release = std::max(introEnd, J.smokeReleased >= 0 ? J.smokeReleased : 1e300);
            const double end = release + outro;
            if (h >= 0 && seconds < end) {
                pick = seconds < introEnd ? Pick{J.smokeAt, "smokeIntro", h, 1.0}
                    : seconds < release ? Pick{J.smokeAt, "smokeLoop", loop(seconds - introEnd, loopLen), 1.0}
                    : Pick{J.smokeAt, "smokeOutro", seconds - release, 1.0};
            }
        }
        if (st.bladestormActive && !pick) {
            const double after = std::max({J.dashAt >= 0 ? J.dashAt +
                (J.dashDir == 'W' ? .85 : J.dashDir == 'E' ? .68333 : .66667) : -1.,
                J.smokeReleased >= 0 ? std::max(J.smokeAt + .15, J.smokeReleased) + .5 : -1.,
                updraftAt >= 0 ? updraftAt + .8333333 : -1.});
            if (after > equip_start_ && seconds >= after && seconds - after < 1. &&
                (model.fire_seconds < 0 || model.fire_seconds > seconds - after))
                model.bladestorm_return = static_cast<float>(seconds - after);
        }
        if (pick) {
            // A shot or weapon draw after the cast ends the hand clip once it is "ready".
            const double ready = pick->at == updraftAt ? 0.6 : pick->at == J.dashAt ? 0.45 : 0.4;
            double action = equip_start_;
            if (model.fire_seconds >= 0) action = std::max(action, seconds - model.fire_seconds);
            if (!(action > pick->at && seconds - pick->at >= ready)) {
                model.ability_kit = "jett-kit";
                model.ability_clip = pick->clip;
                model.ability_clip_time = static_cast<float>(pick->time);
                model.ability_clip_weight = static_cast<float>(std::clamp(pick->weight, 0.0, 1.0));
            }
        }
    } else if (st.agent == av::sim::AgentId::neon && st.enabled) {
        // __aimNeonClip. Not ported: sprintAdd (additive layer) and the 0.1 s clip crossfade.
        constexpr double equipLen = 1.05026, idleLen = 1.98347, walkLen = 0.85031, jumpLen = 2.48344,
                         landLen = 0.81699, crouchLen = 0.51717, unequip = 0.2;
        const double equipAt = static_cast<double>(st.highGearAt) * tick_seconds;
        const double jumpAt = st.jumpAt >= 0 ? static_cast<double>(st.jumpAt) * tick_seconds : -1;
        const double landAt = st.landAt >= 0 ? static_cast<double>(st.landAt) * tick_seconds : -1;
        const double crouchAt = st.crouchAt >= 0 ? static_cast<double>(st.crouchAt) * tick_seconds : -1;
        const auto pose = [&](const char*& clip, double& time) {
            const double t = seconds - equipAt;
            if (t < equipLen) { clip = "equip"; time = t; return; }
            if (!grounded && jumpAt >= 0) { clip = "jump"; time = std::min(jumpLen, std::max(0.0, seconds - jumpAt)); return; }
            if (landAt >= 0 && seconds - landAt < landLen && !(jumpAt > landAt)) {
                clip = "land"; time = std::max(0.0, seconds - landAt); return;
            }
            if (st.crouchHeld && crouchAt >= 0) {
                clip = "crouchIn"; time = std::min(crouchLen, std::max(0.0, seconds - crouchAt)); return;
            }
            const bool moving = speed > 1;
            clip = moving ? "walk" : "idle";
            time = loop(t - equipLen, moving ? walkLen : idleLen);
        };
        const char* clip = nullptr;
        double time = 0, w = 0;
        if (st.highGear) {
            if (seconds >= equipAt) { pose(clip, time); w = 1; }
        } else {
            const double awayAt = static_cast<double>(st.highGearAwayAt) * tick_seconds;
            const double t = seconds - awayAt;
            if (awayAt >= equipAt && t >= 0 && t < unequip) { pose(clip, time); w = 1 - t / unequip; }
        }
        if (clip) {
            model.ability_kit = "neon-kit";
            model.ability_clip = clip;
            model.ability_clip_time = static_cast<float>(time);
            model.ability_clip_weight = static_cast<float>(w);
        }
    }
}

double DrillSession::equip_seconds() const
{
    return std::max(0.0, fx_time() - equip_start_);
}

static av::CrosshairInput weapon_crosshair(const WeaponDefinition& weapon, const WeaponState& gun,
                                           unsigned height)
{
    av::CrosshairInput crosshair;
    const auto level = gun.zoomLevel;
    crosshair.ads = level > 0;
    crosshair.scope = crosshair.ads && weapon.levels.at(level - 1).scoped ? 1.f : 0.f;
    crosshair.warden_scope = crosshair.scope > 0 && weapon.id == "warden";
    crosshair.tour_scope = crosshair.scope > 0 && weapon.id == "tourdeforce";
    const auto pixels = [height](double angle) {
        return static_cast<float>(height * std::tan(angle * radians));
    };
    crosshair.movement_error_px = pixels(gun.movementError);
    const auto& spray = crosshair.ads ? gun.zoom : gun.hip;
    const auto& spread = spray.spread;
    const double progress = spread.duration > 0 ? 1 - spread.remaining / spread.duration : 1;
    crosshair.firing_error_px = pixels(std::lerp(spread.start, spread.target, progress));
    return crosshair;
}

av::CrosshairInput DrillSession::crosshair(unsigned height) const
{
    return weapon_crosshair(weapon(), round_.weapon_state(), height);
}

SessionPresentation::SessionPresentation(const WeaponDefinition& weapon, const WeaponState& gun,
                                         int active_slot)
    : crosshair(weapon_crosshair(weapon, gun, 1)), slot(active_slot)
{
    hud.active = true;
    hud.show_scores = true;
    hud.is_melee = weapon.id == "melee" || slot == static_cast<int>(DrillWeaponSlot::melee);
    hud.magazine = gun.magazine;
    hud.reserve = weapon.reserveAmmo;
    const std::array<std::string_view, 4> keys{"C", "Q", "E", "X"};
    for (std::size_t i = 0; i < keys.size(); ++i) {
        hud.abilities[i].key = keys[i];
    }
}

void DrillSession::write_minimap_markers(std::vector<MinimapMarker>& markers, bool with_order) const
{
    markers.clear();
    for (const auto& bot : bots()) {
        if (!bot.alive || !bot.visible) continue;
        const int order = with_order && route_session_
            ? route_session_->number_of(bot.spawnerId)
            : 0;
        markers.push_back({static_cast<float>(bot.position.x + bot.offset.x),
                           static_cast<float>(bot.position.z + bot.offset.z),
                           true, order});
    }
}

bool DrillSession::easy_aids() const
{
    // aim-aids-native-v1: Electron rounds get the page's own answer; otherwise the name test.
    if (easy_aids_) return *easy_aids_;
    std::string_view name = drill_.item.name;
    while (!name.empty() && std::isspace(static_cast<unsigned char>(name.front()))) name.remove_prefix(1);
    return drill_.source.ends_with("-easy.json") ||
        (name.size() > 5 && name.starts_with("Easy-") && !std::isspace(static_cast<unsigned char>(name[5])));
}

AngleAidSettings DrillSession::active_angle_aids(const PlayerSettings& player) const
{
    // aim-aids-rules-v1 (port: OkAdunfX.js ng / Dr / tg): the easy side is used when the drill's
    // name has the Easy difficulty ("Easy-<title>", data-labels.mjs difficultyPrefix level 1);
    // aim drills get every aid, the other drill types only "Bots on minimap".
    const auto& side = easy_aids() ? player.easy_angle_aids : player.angle_aids;
    if (drill_.item.type == DrillType::aim) return side;
    AngleAidSettings only{};
    only.minimap_bots = side.minimap_bots;
    return only;
}

bool DrillSession::advance_route_session(bool running)
{
    // port: app/site/next/js/OkAdunfX.js:948,950 (botOrderWanted = ds && ut !== null) @91eb5be
    const bool has_map = drill_.doc.environment.map.has_value() &&
        !drill_.doc.environment.map->empty();
    const bool bot_order_wanted = angle_aids_.any() && has_map;
    if (result().complete || result().playerDied || !bot_order_wanted) {
        return false;
    }

    if (!route_session_ && !route_session_attempted_) {
        route_session_attempted_ = true;
        if (auto planner = cached_route_planner(
                drill_.doc, collision_, projectiles_, bodies_, movement_, weapons_,
                utf8_text(collision_path_))) {
            route_session_.emplace(
                std::move(planner), select_route_spawners(drill_.doc),
                &collision_, &projectiles_);
        }
    }
    if (!route_session_) {
        return false;
    }

    // port: app/site/next/js/OkAdunfX.js:841,948 (Oy = 3 ms running, Dy = 8 ms otherwise) @91eb5be
    constexpr double kRouteBudgetRunningMs = 3.0;
    constexpr double kRouteBudgetIdleMs = 8.0;
    route_session_->advance(running ? kRouteBudgetRunningMs : kRouteBudgetIdleMs);
    return true;
}

void DrillSession::advance_angle_aids(const PlayerSettings& player, bool running)
{
    angle_aids_ = active_angle_aids(player);
    minimap_bots_gated_ = player.minimap_bots_configured;
    (void)advance_route_session(running);
}

void DrillSession::apply_angle_aids(
    IngameHudData& hud, const av::MapCamera& camera, float aspect)
{
    auto reset_aids = [&] {
        hud.bot_order = {};
        hud.order_total = 0;
        hud.order_done = 0;
        hud.height_tick.reset();
        hud.guide_ndc.reset();
        hud.guide_alpha = 0.f;
        // aim-aids-rules-v1: bots on the minimap only while "Bots on minimap" is on.
        if (angle_aids_.minimap_bots) write_minimap_markers(hud.markers, false);
        else hud.markers.clear();
    };

    const bool has_map = drill_.doc.environment.map.has_value() &&
        !drill_.doc.environment.map->empty();
    const bool bot_order_wanted = angle_aids_.any() && has_map;
    if (result().complete || result().playerDied || !bot_order_wanted || !route_session_) {
        reset_aids();
        return;
    }

    const auto raw = av::map_forward(camera.yaw, camera.pitch);
    const Vec3 forward{raw[0], raw[1], raw[2]};
    const Vec3 eye{camera.eye[0], camera.eye[1], camera.eye[2]};
    const Vec3 right{std::cos(camera.yaw), 0, -std::sin(camera.yaw)};
    const auto up = glm::cross(right, forward);
    const auto tan_y = std::tan(camera.fov_16_9 * radians / 2) * 9 / 16;

    std::vector<RouteBotSnapshot> snapshots;
    snapshots.reserve(bots().size());
    DrillBodies::Shapes buffer;
    for (const auto& bot : bots()) {
        RouteBotSnapshot snap;
        snap.id = bot.id;
        snap.spawnerId = std::string(bot.spawnerId);
        snap.alive = bot.alive;
        snap.visible = bot.visible;
        if (bot.alive && bot.visible && bot.body) {
            // port: app/site/next/js/OkAdunfX.js:39 (da simple pose sight sample points) @91eb5be
            const auto shapes = bodies_.place(*bot.body,
                {bot.position + bot.offset, bot.yaw, bot.scale, bot.crouch}, buffer);
            const auto head = std::ranges::find(shapes, HitZone::head, &HitShape::zone);
            if (head != shapes.end()) {
                snap.head = head->center;
                if (bot.body->shape == BodyShape::sphere) {
                    snap.sightPoints.push_back(head->center);
                } else {
                    const Vec3 feet = bot.position + bot.offset;
                    const double dy = head->center.y - feet.y;
                    const double chest_y = feet.y + dy * 0.72;
                    const double horiz = std::hypot(head->center.x - eye.x, head->center.z - eye.z);
                    const double sx = horiz > 1e-6 ? -(head->center.z - eye.z) / horiz : 1.0;
                    const double sz = horiz > 1e-6 ? (head->center.x - eye.x) / horiz : 0.0;
                    snap.sightPoints = {
                        head->center,
                        {feet.x, chest_y, feet.z},
                        {feet.x, feet.y + dy * 0.5, feet.z},
                        {feet.x, feet.y + dy * 0.2, feet.z},
                        {feet.x + sx * 0.22, chest_y, feet.z + sz * 0.22},
                        {feet.x - sx * 0.22, chest_y, feet.z - sz * 0.22},
                    };
                }
            } else {
                snap.visible = false;
            }
        }
        snapshots.push_back(std::move(snap));
    }

    const auto route_out = route_session_->update(
        result().time, round_.player().position, eye, forward, snapshots, projectiles_);

    if (!route_out.ready) {
        reset_aids();
        return;
    }

    hud.bot_order = {};
    hud.bot_order.ready = route_out.ready;
    hud.bot_order.numbers_on = angle_aids_.kill_order;
    hud.bot_order.total = route_out.total;
    hud.bot_order.left = route_out.left;
    hud.bot_order.next = route_out.nextOrder;
    hud.bot_order.next_id = route_out.nextActorId;

    // port: app/angle-aids.js:41-52 (drawPips) @91eb5be
    if (route_out.ready && angle_aids_.kill_order) {
        hud.order_total = kill_order_pips(
            static_cast<std::uint64_t>(std::max(0, route_out.total)));
        hud.order_done = hud.order_total > 0
            ? static_cast<unsigned>(std::clamp(route_out.total - route_out.left, 0,
                                               static_cast<int>(hud.order_total)))
            : 0;
    } else {
        hud.order_total = 0;
        hud.order_done = 0;
    }

    hud.height_tick.reset();
    hud.guide_ndc.reset();
    hud.guide_alpha = 0.f;
    // port: app/site/next/js/OkAdunfX.js:841,948 (y() + aimLine gate) @91eb5be
    if (route_out.ready && route_out.nextActorId && route_out.aim) {
        const auto next_it = std::ranges::find(
            snapshots, *route_out.nextActorId, &RouteBotSnapshot::id);
        if (next_it != snapshots.end()) {
            const Vec3 delta = next_it->head - eye;
            const double depth = glm::dot(delta, forward);
            const float safe_aspect = aspect > 0.f ? aspect : 1.f;
            if (depth > 1e-6 && tan_y > 1e-6) {
                const double x = glm::dot(delta, right);
                const double y = glm::dot(delta, up);
                const double cosine = std::cos(camera.roll);
                const double sine = std::sin(camera.roll);
                const float ndc_x = static_cast<float>(
                    (x * cosine - y * sine) / (depth * tan_y * safe_aspect));
                const float ndc_y = static_cast<float>((x * sine + y * cosine) / (depth * tan_y));
                hud.bot_order.aim.shown = angle_aids_.height_tick;
                hud.bot_order.aim.x = ndc_x;
                hud.bot_order.aim.y = ndc_y;
                hud.bot_order.aim.delta_m = route_out.aim->deltaM;
                hud.bot_order.aim.dist_h = route_out.aim->distH;
                if (angle_aids_.height_tick) {
                    hud.height_tick = head_height_tick(
                        route_out.aim->deltaM, route_out.aim->distH);
                    hud.guide_ndc = std::array{ndc_x, ndc_y};
                    hud.guide_alpha = static_cast<float>(
                        .15 + .7 * std::min(1.0, std::abs(route_out.aim->deltaM)));
                }
            }
        }
    }

    if (angle_aids_.minimap_bots) write_minimap_markers(hud.markers, route_out.ready && angle_aids_.kill_order);
    else hud.markers.clear(); // aim-aids-rules-v1
}

std::shared_ptr<const std::vector<HeadWallLine>> DrillSession::head_wall_lines()
{
    // Upstream never draws the head-height wall lines: OkAdunfX.js gates headLines() with
    // `Ln&&!1&&...`, so they are always off there. Match it.
    if (true) return {};
    if (!angle_aids_.wall_lines || result().complete || result().playerDied) return {};
    const bool has_map = drill_.doc.environment.map.has_value() &&
        !drill_.doc.environment.map->empty();
    if (has_map) {
        return route_session_ ? route_session_->head_lines() : nullptr;
    }
    if (blocks_.empty()) return {};
    auto feet = local_feet();
    const Vec3 floor_probe{feet[0], feet[1] + .1, feet[2]};
    const double floor_drop = collision_.floor_distance(
        floor_probe, 4.0, movement_.capsule().walkableNormal);
    if (floor_drop < 4.0) feet[1] = float(floor_probe.y - floor_drop);
    const std::array<double, 3> view{std::floor(feet[0] / 8), feet[1], std::floor(feet[2] / 8)};
    if (head_wall_lines_ && view[0] == wall_lines_view_[0] && view[2] == wall_lines_view_[2] &&
        std::abs(view[1] - wall_lines_view_[1]) < .3) return head_wall_lines_;
    wall_lines_view_ = view;
    auto lines = std::make_shared<std::vector<HeadWallLine>>();
    DrillBodies::Shapes buffer;
    ActorBody reference;
    reference.weapon = "vandal";
    const auto shapes = bodies_.place(reference, {}, buffer);
    const auto head = std::ranges::find(shapes, HitZone::head, &HitShape::zone);
    if (head == shapes.end()) return {};
    const double height = head->center.y;
    for (const auto& triangle : blocks_) {
        const Vec3 a = triangle[0], b = triangle[1], c = triangle[2];
        const auto center = (a + b + c) / 3.0;
        constexpr double cell = 32;
        constexpr double reach = 48 + cell * .71;
        const double cx = (std::floor(center.x / cell) + .5) * cell;
        const double cz = (std::floor(center.z / cell) + .5) * cell;
        if (std::hypot(cx - feet[0], cz - feet[2]) > reach) continue;
        const auto surface = glm::cross(b - a, c - a);
        const double length = glm::length(surface);
        if (length < 1e-6 || std::abs(surface.y) > length * .35) continue;
        const auto normal = glm::normalize(Vec3{surface.x, 0, surface.z});
        for (const auto side : {normal, -normal}) {
            const auto near_wall = center + side * .25;
            const Vec3 origin{near_wall.x, std::max(near_wall.y, feet[1] + height), near_wall.z};
            const double drop = collision_.floor_distance(origin, 6.0, movement_.capsule().walkableNormal);
            if (drop >= 6.0) continue;
            if (const auto line = slice_head_wall(triangle, origin.y - drop, height, side))
                lines->push_back(*line);
        }
    }
    head_wall_lines_ = std::move(lines);
    return head_wall_lines_;
}

void DrillSession::add_to_kill_feed(const CombatParticipantReport& bot, bool by_player, bool headshot)
{
    const double now = fx_time();
    std::erase_if(kill_feed_, [&](const kill_feed::Entry& e) { return now - e.age >= kill_feed::lifetime; });
    if (kill_feed_.size() >= kill_feed::max_rows) kill_feed_.erase(kill_feed_.begin());
    const auto agent = round_.abilities().agent;
    const std::string me(agent == av::sim::AgentId::none ? "jett" : av::sim::agent_name(agent));
    // A plain bot has no name of its own: VALORANT shows the agent then.
    const auto& name = bot.player_name == "Bot" && !bot.agent_name.empty() ? bot.agent_name : bot.player_name;
    kill_feed::Entry e;
    e.killer_name = by_player ? combat_display_name(me) : name;
    e.killer_agent = by_player ? me : bot.agent_id;
    e.victim_name = by_player ? name : combat_display_name(me);
    e.victim_agent = by_player ? bot.agent_id : me;
    e.weapon = by_player ? std::string(weapon().id) : bot.weapon_id;
    e.headshot = headshot;
    e.by_player = by_player;
    e.age = now;
    kill_feed_.push_back(std::move(e));
}

SessionPresentation DrillSession::presentation() const
{
    SessionPresentation out(weapon(), round_.weapon_state(), active_slot());
    out.crosshair.hit = hit_feedback();
    out.effects = &shot_effects_;
    out.damage_angle = shot_effects_.damage_angle(camera(103), fx_time());
    out.kills = kill_events_;
    out.result.emplace(id(), result());
    out.win_coast = result().complete && !result().playerDied &&
                    (!win_age_ || *win_age_ < win_hold_);
    // win-fade-v1: the death camera's fade (0 -> 1 over its last .4 s), here over the last
    // .3 s of the win moment, so the results come in from the same dark frame.
    if (win_age_) out.fade = std::clamp((*win_age_ - (win_hold_ - .3)) / .3, 0., 1.);
    if (skip_fade_age_) { // skip-death-fade-v1: results wait for the fade (frame_loop gate on win_coast)
        out.fade = std::clamp(*skip_fade_age_ / skip_fade_seconds, 0., 1.);
        out.win_coast = *skip_fade_age_ < skip_fade_seconds;
    }
    if (death_age_) {
        out.death_age = death_age_;
        out.fade = std::clamp((*death_age_ - .6) / .4, 0., 1.); // death-cam-fast-v1: 1 s total (was 2 s)
        out.killer_id = killer_id_;
        out.combat_report = combat_report_;
    }
    auto& h = out.hud;
    const auto errors = std::span(result().shootingErrors);
    for (const auto& shot : errors.last(std::min(errors.size(), ShotErrorGraph::capacity)))
        h.shot_errors.push(shot);
    const auto& r = round();
    const auto& p = r.player();
    const auto& av = r.abilities();
    const auto& as = r.ability_state();
    const auto& df = drill_file();
    h.map_id = df.doc.environment.map.value_or("");
    h.player_x = static_cast<float>(p.position.x);
    h.player_z = static_cast<float>(p.position.z);
    h.player_yaw = static_cast<float>(p.view.yaw);
    h.health = static_cast<int>(std::ceil(r.health()));
    if (const auto armor = r.armor()) {
        h.armor = static_cast<int>(std::ceil(*armor));
        h.armor_type = r.armor_max() >= 50.0 ? IngameHudData::ArmorType::heavy
                     : r.armor_max() > 0.0   ? IngameHudData::ArmorType::light
                                             : IngameHudData::ArmorType::none;
    }
    const double dur = df.doc.rules.duration;
    // pause-timer-native-v1: held ticks do not count (web "Timer paused" chip keeps the time left).
    h.timer_seconds = dur > 0.0 ? std::max(0.0, dur - (r.result().time - r.paused_seconds())) : r.result().time;
    h.waves = r.wave_state();
    if (const auto duel = r.iso_duel()) { // iso-duel-hud-native-v1 (iso-duel-hud.mjs update)
        const auto& rec = iso_session_;
        IngameHudData::IsoDuelHud d;
        const bool pre = duel->t < duel->dropAt;
        const bool done = !duel->result.empty();
        d.label = done ? "" : pre ? "COVERS DROP" : "DUEL";
        d.clock = done ? "" : std::format("{:.1f}", pre ? duel->dropAt - duel->t
                                                         : std::max(0.0, duel->timeout - duel->t));
        std::string avg = "-";
        if (!rec.kills.empty()) {
            double sum = 0;
            for (const double k : rec.kills) sum += k;
            avg = std::format("{:.2f} s", sum / double(rec.kills.size()));
        }
        d.score = std::format("W {} \xc2\xb7 L {}{} \xc2\xb7 STREAK {} \xc2\xb7 BEST {} \xc2\xb7 AVG KILL {}",
            rec.w, rec.l, rec.t ? std::format(" \xc2\xb7 T {}", rec.t) : std::string{}, rec.streak, rec.best, avg);
        if (duel->result == "win") {
            d.banner = "win";
            d.title = "WIN";
            d.sub = std::format("{:.2f} s after the drop \xc2\xb7 next duel...",
                                std::max(0.0, duel->resultAt - duel->dropAt));
        } else if (duel->result == "loss") {
            d.banner = "loss";
            d.title = "DEAD";
            d.sub = "next duel...";
        } else if (duel->result == "timeout") {
            d.banner = "timeout";
            d.title = "TIME";
            d.sub = "both die at 13 s \xc2\xb7 next duel...";
        }
        h.iso_duel = std::move(d);
        h.waves.reset(); // the wave chip is hidden on this card (iso-duel-hud-v2)
    }
    for (auto e : kill_feed_) {
        e.age = fx_time() - e.age;
        if (e.age >= 0 && e.age < kill_feed::lifetime) h.kill_feed.push_back(std::move(e));
    }
    h.left_score = static_cast<int>(r.result().kills);
    h.right_score = r.result().targetsTotal
        ? static_cast<int>(*r.result().targetsTotal)
        : static_cast<int>(r.result().expired);
    const auto player_portrait = portrait_for_agent(
        av.agent == av::sim::AgentId::none ? av::sim::AgentId::jett : av.agent);
    h.ally_portraits.push_back({player_portrait, !r.result().playerDied && r.health() > 0.0});
    const int alive_bots = static_cast<int>(
        std::ranges::count_if(r.bots(), &av::sim::DrillBot::alive));
    const bool has_bots = !r.bots().empty();
    const bool unlimited_spawns = !r.result().targetsTotal.has_value();
    const bool any_target_remains = !r.result().complete &&
        (!r.result().targetsTotal || (r.result().kills + r.result().expired) < *r.result().targetsTotal);
    const int enemy_count = drill_enemy_portrait_count(
        alive_bots, has_bots, unlimited_spawns, any_target_remains);
    h.enemy_portraits.assign(static_cast<std::size_t>(enemy_count),
                             {HudPortraitKind::bot, true});
    // alive-strip-v1: only where the bots are a counted set, not targets that keep coming.
    if (!unlimited_spawns) {
        std::vector<SideFace> bots;
        for (const auto& bot : r.bots()) {
            if (bot.body && bot.body->shape == BodyShape::humanoid) bots.push_back({bot.body->look.value_or(""), bot.alive});
        }
        if (!bots.empty()) {
            h.their_side = pick_side_faces(std::move(bots));
            h.my_side.shown.push_back({std::string(av.agent == av::sim::AgentId::none ? "jett" : av::sim::agent_name(av.agent)),
                                       !r.result().playerDied && r.health() > 0.0});
        }
    }
    h.agent = av.agent;
    h.abilities_enabled = av.enabled;
    h.hud_time_seconds = r.result().time;
    h.last_slot_change_seconds = equip_start_;
    for (const int slot : {2, 1, 0}) {
        const auto& wid = slot_weapon(slot);
        if (wid.empty()) continue;
        h.weapons.push_back({
            wid,
            combat_display_name(wid),
            {},
            slot_keys_[static_cast<std::size_t>(slot)],
            slot == active_slot(),
        });
    }
    if (av.agent == av::sim::AgentId::jett) {
        h.abilities[0] = {as.cloudburst.charges, round_.cloudburst_rules().maxCharges,
                          av.enabled && as.cloudburst.charges > 0,
                          as.cloudburst.phase != 0, false, "C"};
        h.abilities[1] = {as.updraftCharges, 1, av.enabled && as.updraftCharges > 0,
                          av.updraftActive, false, "Q"};
        h.abilities[2] = {as.tailwindCharges, 1, av.enabled && as.tailwindCharges > 0,
                          av.tailwindDashing, av.tailwindPrimed, "E"};
        h.abilities[3] = {av.blades, 5, av.enabled && av.blades > 0,
                          av.bladestormActive, false, "X"};
        h.abilities[2].progress = av.tailwindRing; // ability-ring-v1
        h.abilities[2].progress_warn = av.tailwindRingWarn;
    } else if (av.agent == av::sim::AgentId::neon) {
        h.abilities[0] = {0, 1, false, false, false, "C"};
        h.abilities[1] = {0, 1, false, false, false, "Q"};
        h.abilities[2] = {1, 1, av.enabled, av.highGear || av.sprinting, av.sliding, "E"};
        h.abilities[3] = {0, 1, false, false, false, "X"};
        h.abilities[2].progress = av.highGearRing; // ability-ring-v1
    } else if (av.agent == av::sim::AgentId::chamber) {
        h.abilities[0] = {0, 1, false, false, false, "C"};
        h.abilities[1] = {as.headhunterAmmo, 8, av.enabled && as.headhunterAmmo > 0,
                          av.chamberWeapon == "headhunter", false, "Q"};
        h.abilities[2] = {0, 1, false, false, false, "E"};
        h.abilities[3] = {as.tourdeforceAmmo, 5, av.enabled && as.tourdeforceAmmo > 0,
                          av.chamberWeapon == "tourdeforce", false, "X"};
    } else if (av.agent == av::sim::AgentId::reyna) {
        // agent-kits-v1: reyna-hud.mjs (Q Devour, E Dismiss).
        h.abilities[0] = {0, 1, false, false, false, "C"};
        h.abilities[1] = {av.reynaCharges, 2,
                          av.enabled && av.reynaCharges > 0 && av.reynaOrbCount > 0,
                          av.reynaDevouring, false, "Q"};
        h.abilities[2] = {1, 1,
                          av.enabled && av.reynaOrbCount > 0 && !av.reynaDismissing,
                          av.reynaDismissing, false, "E"};
        h.abilities[3] = {0, 1, false, false, false, "X"};
        h.reyna_orbs = av.reynaOrbCount;
        h.reyna_soonest_orb = av.reynaSoonestOrbSeconds;
        h.reyna_dismiss_seconds = av.reynaDismissSeconds;
        h.reyna_overheal = av.reynaOverheal;
    } else if (av.agent == av::sim::AgentId::iso) {
        // agent-kits-v1: iso-hud.mjs (E Double Tap).
        h.abilities[0] = {0, 1, false, false, false, "C"};
        h.abilities[1] = {0, 1, false, false, false, "Q"};
        h.abilities[2] = {av.isoCharges, 1, av.enabled && av.isoCharges > 0 && av.isoFocusSeconds <= 0.f,
                          av.isoFocusSeconds > 0.f, false, "E"};
        h.abilities[3] = {0, 1, false, false, false, "X"};
        h.iso_focus_seconds = av.isoFocusSeconds;
        h.iso_focus_total = av.isoFocusTotalSeconds;
        h.iso_shield = av.isoShield;
        h.iso_orbs = av.isoOrbCount;
    } else if (av.agent == av::sim::AgentId::raze) {
        // agent-kits-v1: raze-kit.mjs (Q Blast Pack, X Showstopper).
        h.abilities[0] = {0, 1, false, false, false, "C"};
        h.abilities[1] = {av.razeCharges, 2, av.enabled && (av.razeCharges > 0 || av.razeSatchelActive),
                          av.razeSatchelActive, av.razeSatchelArmed, "Q"};
        h.abilities[2] = {0, 1, false, false, false, "E"};
        h.abilities[3] = {av.razeUltUsed ? 0 : 1, 1, av.enabled && !av.razeUltUsed,
                          av.razeLauncher || av.razeUltSeconds > 0.f, false, "X"};
        h.raze_ult_seconds = av.razeUltSeconds;
        h.raze_satchel_active = av.razeSatchelActive;
    } else if (av.agent == av::sim::AgentId::cypher) {
        h.abilities[0] = {av.cypherTrapCharges, 2, av.enabled && av.cypherTrapCharges > 0,
                          av.cypherEquipping == 1, false, "C"};
        h.abilities[1] = {av.cypherCageCharges, 2, av.enabled && av.cypherCageCharges > 0,
                          false, false, "Q"};
        h.abilities[2] = {av.cypherCamReady || av.cypherCamPlaced ? 1 : 0, 1,
                          av.enabled && (av.cypherCamReady || av.cypherCamPlaced),
                          av.cypherCamPossessed || av.cypherEquipping == 3, av.cypherCamPlaced, "E"};
        h.abilities[3] = {0, 1, false, false, false, "X"};
        h.cypher_cam_cooldown = av.cypherCamCooldownSeconds;
        h.cypher_cam_possessed = av.cypherCamPossessed;
        h.cypher_dart_cooldown = av.cypherCamDartCooldownSeconds;
    } else if (av.agent == av::sim::AgentId::hush) {
        // hush-kit-v1: C Flow, Q Flashbulb, E Displacement, X Suspension. A die in the air or beside her
        // stays lit: its key sends it to the crosshair.
        h.abilities[0] = {av.hushFlowCharges, 1, av.enabled && av.hushFlowCharges > 0, av.hushFlowActive, false, "C"};
        h.abilities[0].progress = av.hushFlowRing;
        h.abilities[1] = {av.hushDiceCharges[0], 1, av.enabled && (av.hushDiceCharges[0] > 0 || av.hushDiceOut[0]),
                          av.hushEquipping == 1, av.hushDiceOut[0], "Q"};
        h.abilities[2] = {av.hushDiceCharges[1], 1, av.enabled && (av.hushDiceCharges[1] > 0 || av.hushDiceOut[1]),
                          av.hushEquipping == 2, av.hushDiceOut[1], "E"};
        h.abilities[3] = {av.hushUltCharges, 1, av.enabled && (av.hushUltCharges > 0 || av.hushUltSeconds > 0.f),
                          av.hushUltOut, false, "X"};
        h.hush_ult_seconds = av.hushUltSeconds;
    }
    // ability-key-labels-v1 (18 Dec 2026): show the player's own keys (Settings > Controls agent tabs).
    for (std::size_t i = 0; i < h.abilities.size(); ++i) h.abilities[i].key = ability_keys_[i];
    // iso-duel-no-abilities-v1: abilities do nothing in the Kill Contract duel, so the bar shows them off.
    if (r.iso_duel()) {
        for (auto& slot : h.abilities) {
            slot.locked = true;
            slot.available = slot.active = slot.primed = false;
            slot.progress = -1.f;
        }
    }
    if (track_moves_) { // track-moves-v1: the other abilities are off here
        const auto moves = moving_slots(av.agent);
        for (std::size_t i = 0; i < h.abilities.size(); ++i) {
            if (moves[i]) continue;
            h.abilities[i].locked = true;
            h.abilities[i].available = h.abilities[i].active = h.abilities[i].primed = false;
        }
    }
    // aim-aids-rules-v1: the minimap shows bots only while "Bots on minimap" is on (Hwnlm6zD.js
    // show-bots = workshopBotsShown, the aid for this drill), in every drill type.
    const bool show_minimap_bots = angle_aids_.minimap_bots;
    if (show_minimap_bots) {
        const bool show_minimap_order = route_session_ && route_session_->ready() &&
            angle_aids_.kill_order && !result().complete && !result().playerDied;
        write_minimap_markers(h.markers, show_minimap_order);
    } else {
        h.markers.clear();
    }
    return out;
}

av::InputSample DrillSession::scripted_input(const PlayerSettings& player,
                                             const Settings& settings)
{
    av::InputSample sample;
    const auto edge = [&](const char* action, bool down, bool& previous) {
        if (down != previous) {
            sample.edges.push_back({player.binds.at(action).at(0).get<unsigned>(), down, 0});
            previous = down;
        }
    };
    const auto eye = round_.pose().eye;
    std::optional<Vec3> target;
    auto closest = std::numeric_limits<double>::infinity();
    for (const auto& bot : bots()) {
        if (!bot.alive || !bot.visible) {
            continue;
        }
        DrillBodies::Shapes buffer;
        const auto shapes = bodies_.place(*bot.body, av::sim::bot_pose(bot), buffer);
        for (const auto& shape : shapes) {
            if (shape.zone != HitZone::head) {
                continue;
            }
            const auto delta = shape.center - eye;
            const auto distance = glm::length(delta);
            if (distance >= closest || distance <= 0) {
                continue;
            }
            const auto crossings = projectiles_.crossings(eye, delta / distance, distance);
            if (std::ranges::none_of(crossings, [](const auto& hit) {
                    return hit.surface != ShotSurface::ignored && hit.surface != ShotSurface::free;
                })) {
                closest = distance;
                target = delta;
            }
        }
    }
    const auto& gun = round_.weapon_state();
    if (target) {
        if (!script_target_since_) {
            script_target_since_ = result().time;
        }
        const double scale = settings.yaw_per_count * player.sensitivity * radians;
        const double yaw = std::atan2(-target->x, -target->z) - gun.shotRecoil.yaw;
        const double pitch = std::atan2(target->y, std::hypot(target->x, target->z)) -
                             gun.shotRecoil.pitch;
        sample.dx = std::llround(std::remainder(view_.yaw * radians - yaw,
                                               2 * std::numbers::pi) / scale);
        sample.dy = std::llround((view_.pitch * radians - pitch) / scale);
    } else {
        script_target_since_.reset();
    }
    const bool walk = result().time < .23 || (!target && result().hits == 0);
    edge("moveForward", walk, script_walk_);
    const auto velocity = round_.player().velocity;
    const bool ready = gun.tick - gun.lastFireTick > av::sim::tick_rate / 4;
    const bool framed = script_target_since_ && result().time - *script_target_since_ > .35;
    edge("fire", framed && !walk && !script_fire_ && ready && result().time > 1.1 &&
         std::hypot(velocity.x, velocity.z) < .5, script_fire_);
    return sample;
}

DrillResult save_drill_result(std::string_view id, const av::sim::DrillResult& result,
                              const fs::path& history_dir)
{
    DrillResult summary{result.time, result.score, result.hit_rate()};
    summary.kills = result.kills;
    summary.shots = result.shots;
    summary.hits = result.hits;
    summary.headshots = result.headshots;
    summary.end_reason = result.endReason;
    for (std::size_t i = 0; i < rank_ids.size(); ++i) {
        if (rank_ids[i] == result.rank) {
            summary.rank = static_cast<int>(i);
            break;
        }
    }
    DrillHistory history(history_dir);
    fs::path profile_dir = history_dir;
    if (profile_dir.empty()) {
        if (const auto* base = _wgetenv(L"APPDATA"); base && *base) {
            profile_dir = fs::path(base) / "AimVal";
        }
    }
    const auto hours_file = profile_dir.empty() ? fs::path{} : profile_dir / "hours-played.json";
    HoursPlayed hours = hours_file.empty() ? HoursPlayed{} : load_or_seed_hours_played(hours_file, &history);
    if (result.complete) {
        history.append(id, result);
        if (!hours_file.empty()) {
            const auto recent = history.drill_runs(id, 1);
            const auto run_id = recent.empty() ? std::int64_t{0} : recent.front().id;
            std::string day;
            if (!recent.empty() && recent.front().playedAt.size() >= 10) {
                day = recent.front().playedAt.substr(0, 10);
            }
            add_round_hours(hours, id, result.time, day, result.complete, run_id);
            save_hours_played(hours_file, hours);
        }
    }
    for (std::size_t i = 0; i < rank_ids.size(); ++i) {
        if (const auto best = history.record(id, rank_ids[i])) {
            summary.best_scores[i] = best->score;
        }
    }
    return summary;
}

}
