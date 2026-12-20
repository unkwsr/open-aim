#include "weapon_model.hpp"
#include "av/core/json.hpp"

#include <unordered_map>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace av::sim {

struct WeaponRules::Data {
    std::map<std::string, WeaponDefinition, std::less<>> weapons;
    WeaponCurve penetrationCurve;
    std::array<double, 8> resistance;
    double budget;
    double surfaceMergeMeters;
};

namespace {

using nlohmann::json;

WeaponCurve read_curve(const json& source)
{
    WeaponCurve result;
    if (source.is_null()) {
        return result;
    }
    for (const auto& key : source) {
        const auto& mode = key.at(2);
        const auto interpolation = mode == "Linear" ? CurveInterpolation::linear
            : mode == "Cubic" ? CurveInterpolation::cubic : CurveInterpolation::constant;
        result.push_back({key.at(0), key.at(1), interpolation, key.at(3), key.at(4)});
    }
    return result;
}

WeaponEase read_ease(const json& name)
{
    if (name == "Linear") {
        return WeaponEase::linear;
    }
    if (name == "QuadraticEaseIn") {
        return WeaponEase::quadraticIn;
    }
    if (name == "QuadraticEaseOut") {
        return WeaponEase::quadraticOut;
    }
    if (name == "QuadraticEaseInEaseOut") {
        return WeaponEase::quadraticInOut;
    }
    return WeaponEase::immediate;
}

DecayModel read_decay(const json& source)
{
    return {read_curve(source.at("curve")), source.at("add"), source.at("inc")};
}

SprayChannel read_channel(const json& source)
{
    return {read_curve(source.at("curve")), source.at("state"), source.at("adsMult"),
            source.at("adsAdd")};
}

FireModel read_fire(const json& source)
{
    const auto& yaw = source.at("yawDir");
    const auto& camera = source.at("cam");
    const auto& error = source.at("error");
    const auto optional_double = [&](const char* key) -> std::optional<double> {
        if (const auto it = camera.find(key); it != camera.end() && !it->is_null()) {
            return it->get<double>();
        }
        return std::nullopt;
    };
    return {
        read_channel(error), read_channel(source.at("pitch")), read_channel(source.at("yaw")),
        read_curve(error.value("adsCurve", json{})), read_curve(source.at("recovery")),
        source.at("errorPowers"), yaw.at("mult"),
        read_decay(source.at("pitchDecay")), read_decay(source.at("yawDecay")),
        read_ease(source.at("incInterp")), read_ease(source.at("recInterp")),
        read_ease(yaw.at("increaseInterp")), read_ease(yaw.at("recoveryInterp")),
        read_ease(yaw.at("overInterp")), source.at("recoveryEnabled"),
        yaw.at("baseChance"), yaw.at("timeToSwitch"), yaw.at("protected"),
        source.at("gunRecovery"), source.at("tapEff"), source.at("tapDeduct"),
        read_curve(camera.at("popPitch")), read_curve(camera.at("popYaw")),
        camera.at("followPitch"), camera.at("followYaw"),
        optional_double("adsFollowPitch"), optional_double("adsFollowYaw"),
        camera.at("pitchMinPop"), camera.at("pitchMaxPop"),
        camera.at("yawMinPop"), camera.at("yawMaxPop"),
    };
}

MovementErrorModel read_move_error(const json& source)
{
    MovementErrorModel result{};
    for (std::size_t i = 0; i < result.move.size(); ++i) {
        result.move[i] = read_curve(source.at("move").at(i));
        result.tag[i] = read_curve(source.at("tag").at(i));
    }
    result.land = read_curve(source.at("land"));
    result.decay = read_decay(source.at("decay"));
    result.tagMin = source.at("tagMin");
    return result;
}

std::array<double, 3> read_damage(const json& entry)
{
    return {entry.at("head"), entry.at("body"), entry.at("legs")};
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6239-6244) @f74986c
StanceValues movement_caps(const json& movement, double runSpeed, double ropeScale)
{
    const auto& base = movement.at("base");
    const auto& modes = movement.at("modes");
    const double baseSpeed = base.at("maxSpeed");
    const double scale = runSpeed / baseSpeed;
    StanceValues result{};
    const std::array names{"walk", "run", "air", "crouch"};
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto& mode = modes.at(names[i]);
        const double friction = base.at("friction").get<double>() * mode.at("friction").get<double>();
        const double terminal = friction > 0
            ? base.at("accel").get<double>() * mode.at("accel").get<double>() / friction
            : std::numeric_limits<double>::infinity();
        result[i] = scale * std::min(baseSpeed * mode.at("maxSpeed").get<double>(), terminal);
    }
    result[4] = runSpeed * ropeScale;
    result[5] = result[6] = result[1];
    return result;
}

WeaponDefinition read_weapon(const json& source, const json& shared, const json& movement)
{
    WeaponDefinition weapon;
    weapon.id = source.at("id");
    weapon.runSpeed = source.at("baseRunSpeedMetersPerSecond");
    weapon.canFire = source.at("canFire");
    const auto& penetration = source.at("penetration");
    weapon.penetration = {penetration.at("stopping"), penetration.at("power")};
    // port: app/site/aim-viewmodel/<weapon>.equip.json readySeconds @f74986c
    if (const auto& equip = source.at("viewmodelEquip"); !equip.is_null()) {
        weapon.equipReadySeconds = equip.at("readySeconds");
    }
    // web-equip-v1: the web game's own draw seconds (CnrSARj_.js AP, used by wC) win over the
    // older viewmodel data (classic/ghost/shorty were 1.0, operator 1.0, marshal had none).
    static const std::unordered_map<std::string_view, double> web_draw_seconds{
        {"bladestorm", 1.02}, {"tourdeforce", .6}, {"headhunter", .3}, {"vandal", 1}, {"phantom", 1},
        {"bulldog", 1}, {"classic", .75}, {"sheriff", 1}, {"operator", 1.5}, {"ares", 1.25},
        {"spectre", .75}, {"stinger", .75}, {"odin", 1.25}, {"frenzy", 1}, {"ghost", .75},
        {"guardian", 1}, {"warden", 1}, {"bandit", .75}, {"marshal", 1.25}, {"outlaw", 1.25},
        {"shorty", .75}, {"bucky", 1}, {"judge", 1}, {"melee", .6}};
    if (const auto it = web_draw_seconds.find(weapon.id); it != web_draw_seconds.end()) {
        weapon.equipReadySeconds = it->second;
    }
    if (!weapon.canFire) {
        return weapon;
    }
    weapon.magazineSize = source.at("magazineSize");
    weapon.reserveAmmo = source.at("reserveAmmo");
    weapon.reloadSeconds = source.at("reloadSeconds");
    weapon.fireRate = source.at("fireRatePerSecond");
    weapon.zoomFireRate = source.at("adsFireRatePerSecond");
    for (const auto& band : source.at("damageByDistance")) {
        weapon.damage.push_back({band.at("endMeters"), read_damage(band)});
    }
    auto model = std::make_shared<WeaponDefinition::Model>();
    model->hip = read_fire(source.at("hipFire"));
    if (const auto& zoom = source.at("zoomedFire"); !zoom.is_null()) {
        model->zoom = read_fire(zoom);
    }
    const auto& error = source.at("movementError");
    model->move = read_move_error(error);
    if (const auto& zoom = error.at("zoomed"); !zoom.is_null()) {
        model->zoomMove = read_move_error(zoom);
    }
    model->speedCaps = movement_caps(movement, weapon.runSpeed, shared.at("ropeSpeedScale"));
    model->walkSpeedEpsilon = shared.at("walkSpeedEpsilon");
    model->walkDelay = error.at("walkDelay");
    model->runTrigger = error.at("runTrigger");
    model->pellets = source.at("pelletsPerShot");
    model->retries = source.at("pelletErrorRetries");
    const auto& ads = source.at("ads");
    if (!ads.is_null()) {
        for (const auto& level : ads.at("levels")) {
            const double magnification = level.at("zoomMultiplier");
            const double fov = level.at("fov1PDegrees");
            if (!(magnification > 0)) {
                throw std::runtime_error("Invalid zoom level for " + weapon.id);
            }
            weapon.levels.push_back({magnification, fov,
                                     fov < shared.at("scopeFovThreshold").get<double>()});
        }
        weapon.zoomMoveRatio = ads.at("movementRatio");
        weapon.zoomInSeconds = ads.at("transitionSeconds");
        weapon.zoomOutSeconds = ads.at("zoomOutSeconds");
        weapon.successiveZoomSeconds = ads.at("zoomSuccessiveSeconds");
        weapon.zoomLockSeconds = ads.at("zoomLockAfterShotSeconds");
        weapon.unscopeAfterShot = ads.at("unscopeAfterShot");
        if (const auto& burst = ads.at("burst"); !burst.is_null()) {
            model->burstShots = burst.at("shotsPerEntry");
            model->burstRate = burst.at("internalRatePerSecond");
            model->burstRecovery = burst.at("recoverySeconds");
        }
    }
    if (const auto& alt = source.at("altFire"); !alt.is_null()) {
        model->altSpread = alt.at("spreadDegrees");
        model->knifeBurst = alt.contains("projectiles");
        if (!model->knifeBurst) {
            model->altPellets = alt.at("pellets");
            model->altRange = alt.at("maxRangeMeters");
            model->altWallOffset = shared.at("buckyWallOffset");
            model->altDamage = read_damage(alt.at("damageByZone"));
        }
    }
    if (weapon.id == "classic" && source.at("altFire").is_null()) {
        model->classicBurst = true;
        model->altPellets = 3;
        model->altSpread = 5;
    }
    constexpr auto maxPellets = static_cast<int>(std::tuple_size_v<decltype(WeaponShot::pellets)>);
    if (weapon.magazineSize <= 0 || !(weapon.fireRate > 0) || !(weapon.zoomFireRate > 0)
        || model->pellets < 1 || model->pellets > maxPellets || model->altPellets > maxPellets
        || (model->knifeBurst && weapon.magazineSize > maxPellets)) {
        throw std::runtime_error("Invalid weapon rules for " + weapon.id);
    }
    weapon.model = std::move(model);
    return weapon;
}

}

WeaponRules WeaponRules::load(const std::filesystem::path& weapons,
                             const std::filesystem::path& movement, int rulesVersion)
{
    const auto doc = read_json(weapons);
    const auto move = read_json(movement);
    const auto& shared = doc.at("simulation");
    auto data = std::make_shared<Data>();
    data->budget = shared.at("penetrationBudget");
    data->resistance = shared.at("surfaceResistance");
    data->penetrationCurve = read_curve(shared.at("penetrationCurve"));
    data->surfaceMergeMeters = shared.at("surfaceMergeMeters");
    for (const auto& entry : doc.at("weapons")) {
        auto weapon = read_weapon(entry, shared, move);
        auto id = weapon.id;
        // exact-fire-v1 (19 Dec 2026): VALORANT's listed rates (Vandal 9.75, Phantom 11, x0.9 aimed) are
        // not whole 1/128 s ticks. These guns carry the leftover fraction to the next shot, so the average
        // rate is exact. Every other gun still rounds its gap to whole ticks.
        weapon.exactFire = rulesVersion >= 2 && (id == "vandal" || id == "phantom");
        if (!data->weapons.emplace(std::move(id), std::move(weapon)).second) {
            throw std::runtime_error("Duplicate weapon id");
        }
    }
    return WeaponRules(std::move(data));
}

const WeaponDefinition& WeaponRules::weapon(std::string_view id) const
{
    const auto found = data_->weapons.find(id);
    if (found == data_->weapons.end()) {
        throw std::invalid_argument("Unknown weapon " + std::string(id));
    }
    return found->second;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 7268-7302, 7309-7371, 8353-8367) @f74986c
double WeaponRules::penetration_budget(Penetration profile) const
{
    return data_->budget * profile.stopping;
}

double WeaponRules::penetration_cost(unsigned surface, double meters) const
{
    return meters * data_->budget * data_->resistance.at(surface);
}

double WeaponRules::penetration_damage(Penetration profile, double used) const
{
    const double budget = penetration_budget(profile);
    const double percent = budget > 0 ? data_->budget * used / budget : 0;
    return std::min(1.0, sample_weapon_curve(data_->penetrationCurve, percent) * profile.power);
}

double WeaponRules::surface_merge_meters() const
{
    return data_->surfaceMergeMeters;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6982-6987) @f74986c
double weapon_damage(const WeaponDefinition& weapon, HitZone zone, double meters)
{
    if (weapon.damage.empty()) {
        return 0;
    }
    for (const auto& band : weapon.damage) {
        if (meters < band.endMeters) {
            return band.damage[static_cast<std::size_t>(zone)];
        }
    }
    return weapon.damage.back().damage[static_cast<std::size_t>(zone)];
}

}
