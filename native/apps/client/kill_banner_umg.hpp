#pragma once

#include "kill_banner_curve.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// VALORANT's kill banner as data: the KillBanner_Base / KillBanner_Wheel / KillPip widgets
// (data/ui/killbanner-umg.json) and the per-family
// KillBannerData (data/ui/killbanner-families.json).
// Parsing, keyframe evaluation, pip layout, the wheel spin and the one-widget retrigger state
// machine live here without D3D so the tests can run them; kill_banner.cpp only draws a Pose.
//
// Units: seconds and widget pixels at the 256 px design size; angles in degrees, 0 = up,
// positive = clockwise on screen.
namespace aimval::kill_banner_umg {

using kill_banner_curve::Curve;

struct Track {
    std::string target;
    std::string property;
    std::map<std::string, Curve> channels;
};

struct Animation {
    double start{};
    double end{};
    std::vector<Track> tracks;
    std::vector<std::pair<double, std::string>> events;

    [[nodiscard]] bool empty() const { return tracks.empty(); }

    [[nodiscard]] const Curve* curve(std::string_view target, std::string_view property,
                                     std::string_view channel) const
    {
        for (const auto& track : tracks) {
            if (track.target != target || track.property != property) {
                continue;
            }
            if (const auto it = track.channels.find(std::string(channel));
                it != track.channels.end()) {
                return &it->second;
            }
        }
        return nullptr;
    }

    // The channel at `time`, or `fallback` when the animation does not drive it.
    [[nodiscard]] float value(std::string_view target, std::string_view property,
                              std::string_view channel, double time, float fallback) const
    {
        const auto* found = curve(target, property, channel);
        return found ? kill_banner_curve::evaluate(*found, time, fallback) : fallback;
    }

    [[nodiscard]] double event(std::string_view name, double fallback) const
    {
        for (const auto& [time, id] : events) {
            if (id == name) {
                return time;
            }
        }
        return fallback;
    }
};

// Everything the renderer needs from killbanner-umg.json. Defaults are the 13.09 values, so a
// partial document still lays out; parse() refuses a document without the IntroAnimation.
struct Spec {
    Animation intro;    // KillBanner_Base IntroAnimation (one per kill, restarted on retrigger)
    Animation flicker;  // KillBanner_Base HeadshotFlicker (played at TriggerFX on a headshot)
    Animation pip_lit;  // KillPip State2_CurrentlyLit (played at TriggerPieSliceFadeIn)

    // Announcement widget: BannerScaleBox anchor and BannerHolder scale.
    float anchor_x{.5f};
    float anchor_y{.8f};
    float holder_scale{.85f};

    // AnimatedMaterialWidget dissolves (seconds) and their default masks.
    double frame_fade_in{.3};
    double ring_fade_in{.5};
    double emblem_fade_in{.02};
    double emblem_fade_out{.3};
    std::string frame_dissolve{"Base_Badge_Dissolve"};
    std::string ring_dissolve{"T_Mask_Ramp_TopDown"};
    std::string emblem_dissolve{"Base_Badge_Dissolve"};

    // HeadShot_Base: the Base_headshot image box and its render scale, on the emblem.
    float mark_box{128.f};
    float mark_scale{.3f};
    std::array<float, 2> mark_offset{0.f, -15.f};

    // Shadow vignette behind everything.
    float shadow_size{512.f};
    std::string shadow{"UI_Hud_Killbanner_VignetteFlat"};

    // Rules read from the widgets' blueprint bytecode ("rules" in the json).
    unsigned ace_kills{5};       // kills >= this: ace speed and ace spin
    // IntroAnimation play rate for an ace. VALORANT uses 0.3, so an ace stays 7 s: there the round
    // is over. A drill goes on, so here the ace leaves as fast as every other kill.
    double ace_speed{1.};
    float spin_speed{8.f};       // FInterpTo speed, goal -360 / kills
    float ace_spin_speed{5.f};   // FInterpTo speed for an ace
    float ace_spin_goal{720.f};
    float spin_snap{.1f};        // degrees
    double spin_step{1. / 60.};  // FInterpTo tick used to sample the spin
    unsigned angle_slices{6};    // pip angle divisor cap
    unsigned max_pips{7};        // visible slice cap
    float glow_mix{.25f};        // pip glow tint = lerp(white, PrimaryColor, glow_mix)
};

namespace detail {

[[nodiscard]] inline const nlohmann::json* child(const nlohmann::json& value, const char* key)
{
    if (!value.is_object()) {
        return nullptr;
    }
    const auto it = value.find(key);
    return it == value.end() ? nullptr : &*it;
}

[[nodiscard]] inline const nlohmann::json* child(const nlohmann::json* value, const char* key)
{
    return value ? child(*value, key) : nullptr;
}

template <class T>
[[nodiscard]] T number(const nlohmann::json* value, const char* key, T fallback)
{
    const auto* found = value ? child(*value, key) : nullptr;
    if (!found || !found->is_number()) {
        return fallback;
    }
    const auto out = found->get<double>();
    return std::isfinite(out) ? static_cast<T>(out) : fallback;
}

[[nodiscard]] inline std::string text(const nlohmann::json* value, const char* key,
                                      std::string fallback)
{
    const auto* found = value ? child(*value, key) : nullptr;
    return found && found->is_string() ? found->get<std::string>() : fallback;
}

// Depth-first search of a widget tree node by its name.
[[nodiscard]] inline const nlohmann::json* node(const nlohmann::json& tree, std::string_view name)
{
    if (!tree.is_object()) {
        return nullptr;
    }
    if (const auto it = tree.find("name"); it != tree.end() && it->is_string() &&
                                           it->get<std::string>() == name) {
        return &tree;
    }
    if (const auto children = tree.find("children");
        children != tree.end() && children->is_array()) {
        for (const auto& item : *children) {
            if (const auto* found = node(item, name)) {
                return found;
            }
        }
    }
    return nullptr;
}

[[nodiscard]] inline const nlohmann::json* widget_node(const nlohmann::json& doc, const char* widget,
                                                       std::string_view name)
{
    const auto* widgets = child(doc, "widgets");
    const auto* entry = widgets ? child(*widgets, widget) : nullptr;
    const auto* tree = entry ? child(*entry, "tree") : nullptr;
    return tree ? node(*tree, name) : nullptr;
}

[[nodiscard]] inline const nlohmann::json* props(const nlohmann::json* value)
{
    return value ? child(*value, "props") : nullptr;
}

[[nodiscard]] inline Animation animation(const nlohmann::json& doc, const char* widget,
                                         const char* name)
{
    Animation out;
    const auto* widgets = child(doc, "widgets");
    const auto* entry = widgets ? child(*widgets, widget) : nullptr;
    const auto* animations = entry ? child(*entry, "animations") : nullptr;
    const auto* value = animations ? child(*animations, name) : nullptr;
    if (!value || !value->is_object()) {
        return out;
    }
    out.start = number(value, "start", 0.);
    out.end = std::max(out.start, number(value, "end", out.start));
    if (const auto* tracks = child(*value, "tracks"); tracks && tracks->is_array()) {
        for (const auto& item : *tracks) {
            const auto* channels = child(item, "channels");
            if (!channels || !channels->is_object()) {
                continue;
            }
            Track track{text(&item, "target", {}), text(&item, "property", {}), {}};
            for (const auto& [key, ignored] : channels->items()) {
                if (auto curve = kill_banner_curve::parse(*channels, key.c_str())) {
                    track.channels.emplace(key, std::move(*curve));
                }
            }
            if (!track.target.empty() && !track.channels.empty()) {
                out.tracks.push_back(std::move(track));
            }
        }
    }
    if (const auto* events = child(*value, "events"); events && events->is_array()) {
        for (const auto& item : *events) {
            if (item.is_array() && item.size() >= 2 && item[0].is_number() &&
                item[1].is_string()) {
                out.events.emplace_back(item[0].get<double>(), item[1].get<std::string>());
            }
        }
    }
    return out;
}

} // namespace detail

// Nullopt when the document has no usable KillBanner_Base IntroAnimation.
[[nodiscard]] inline std::optional<Spec> parse(const nlohmann::json& doc)
{
    if (!doc.is_object()) {
        return std::nullopt;
    }
    Spec spec;
    spec.intro = detail::animation(doc, "base", "IntroAnimation");
    if (spec.intro.empty() || spec.intro.end <= spec.intro.start) {
        return std::nullopt;
    }
    spec.flicker = detail::animation(doc, "base", "HeadshotFlicker");
    spec.pip_lit = detail::animation(doc, "pip", "State2_CurrentlyLit");

    if (const auto* box = detail::widget_node(doc, "announcement", "BannerScaleBox")) {
        const auto* slot = detail::child(*box, "slot");
        const auto* layout = slot ? detail::child(*slot, "LayoutData") : nullptr;
        const auto* anchors = layout ? detail::child(*layout, "Anchors") : nullptr;
        const auto* minimum = anchors ? detail::child(*anchors, "Minimum") : nullptr;
        spec.anchor_x = std::clamp(detail::number(minimum, "X", spec.anchor_x), 0.f, 1.f);
        spec.anchor_y = std::clamp(detail::number(minimum, "Y", spec.anchor_y), 0.f, 1.f);
    }
    if (const auto* holder = detail::widget_node(doc, "announcement", "BannerHolder")) {
        const auto* transform = detail::child(detail::props(holder), "RenderTransform");
        const auto* scale = transform ? detail::child(*transform, "Scale") : nullptr;
        spec.holder_scale = std::clamp(detail::number(scale, "Y", spec.holder_scale), .05f, 4.f);
    }
    const auto material = [&](const char* widget, const char* name, double& fade_in,
                              double* fade_out, std::string& dissolve) {
        const auto* found = detail::props(detail::widget_node(doc, widget, name));
        fade_in = std::clamp(detail::number(found, "FadeInDuration", fade_in), 0., 5.);
        if (fade_out) {
            *fade_out = std::clamp(detail::number(found, "FadeOutDuration", *fade_out), 0., 5.);
        }
        dissolve = detail::text(found, "DissolveTexture", dissolve);
    };
    material("base", "FrameMaterial", spec.frame_fade_in, nullptr, spec.frame_dissolve);
    material("wheel", "AnimatedMaterialWidget", spec.ring_fade_in, nullptr, spec.ring_dissolve);
    material("base", "KillBadgeMaterial", spec.emblem_fade_in, &spec.emblem_fade_out,
             spec.emblem_dissolve);
    if (const auto* mark = detail::props(detail::widget_node(doc, "base", "HeadShot_Base"))) {
        const auto* transform = detail::child(*mark, "RenderTransform");
        const auto* scale = transform ? detail::child(*transform, "Scale") : nullptr;
        const auto* move = transform ? detail::child(*transform, "Translation") : nullptr;
        spec.mark_scale = std::clamp(detail::number(scale, "Y", spec.mark_scale), .01f, 4.f);
        spec.mark_offset = {detail::number(move, "X", spec.mark_offset[0]),
                            detail::number(move, "Y", spec.mark_offset[1])};
    }
    if (const auto* image = detail::props(detail::widget_node(doc, "headshotMark", "Image_116"))) {
        const auto* brush = detail::child(*image, "Brush");
        const auto* size = brush ? detail::child(*brush, "ImageSize") : nullptr;
        spec.mark_box = std::clamp(detail::number(size, "Y", spec.mark_box), 1.f, 2048.f);
    }
    if (const auto* shadow = detail::props(detail::widget_node(doc, "base", "Shadow"))) {
        const auto* brush = detail::child(*shadow, "Brush");
        const auto* size = brush ? detail::child(*brush, "ImageSize") : nullptr;
        spec.shadow_size = std::clamp(detail::number(size, "Y", spec.shadow_size), 1.f, 4096.f);
        spec.shadow = detail::text(brush, "ResourceObject", spec.shadow);
    }
    return spec;
}

// One KillBannerData family, the parts the widget reads.
struct Family {
    std::array<float, 3> primary{1.f, 1.f, 1.f}; // PrimaryColor, sRGB
    float slice_radius{138.f};                    // KillWheel_Slice_Radius
    std::array<float, 2> headshot_offset{0.f, -20.f}; // Badge_HeadshotOffset, px
    bool has_ring{true};
    // Asset names (UE paths) of the optional art; their file name is a lookup candidate.
    std::string pip_glow, frame_dissolve, emblem_dissolve, headshot_emblem;
    unsigned looks{5}; // looks the kill count runs through (perKill entries, at least five)
};

// killbanner.json family id -> KillBannerData key: case, '-' and '_' ignored, default = Base.
[[nodiscard]] inline std::string normalized(std::string_view id)
{
    std::string out;
    for (const char c : id) {
        if (c != '-' && c != '_') {
            out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        }
    }
    return out == "default" ? std::string("base") : out;
}

// The last path segment of a UE asset path ("UI/.../Base_KillPip_Hover" -> "Base_KillPip_Hover").
[[nodiscard]] inline std::string asset_name(std::string_view path)
{
    const auto slash = path.find_last_of('/');
    return std::string(slash == std::string_view::npos ? path : path.substr(slash + 1));
}

// The KillBannerData entry for a killbanner.json family, from killbanner-families.json.
[[nodiscard]] inline std::optional<Family> family_from(const nlohmann::json& families,
                                                       std::string_view id)
{
    if (!families.is_object()) {
        return std::nullopt;
    }
    const auto wanted = normalized(id);
    for (const auto& [key, value] : families.items()) {
        if (normalized(key) != wanted || !value.is_object()) {
            continue;
        }
        Family out;
        if (const auto* color = detail::child(value, "primarySrgb");
            color && color->is_array() && color->size() >= 3 && (*color)[0].is_number() &&
            (*color)[1].is_number() && (*color)[2].is_number()) {
            for (std::size_t i = 0; i < 3; ++i) {
                out.primary[i] = std::clamp((*color)[i].get<float>(), 0.f, 1.f);
            }
        }
        out.slice_radius = std::clamp(detail::number(&value, "sliceRadius", out.slice_radius),
                                      0.f, 2048.f);
        if (const auto* offset = detail::child(value, "headshotOffset");
            offset && offset->is_array() && offset->size() >= 2 && (*offset)[0].is_number() &&
            (*offset)[1].is_number()) {
            out.headshot_offset = {(*offset)[0].get<float>(), (*offset)[1].get<float>()};
        }
        const auto ring = detail::text(&value, "ring", {});
        out.has_ring = !ring.empty() &&
            !(ring.size() >= 10 && ring.compare(ring.size() - 10, 10, "ring_blank") == 0);
        out.pip_glow = detail::text(&value, "pipGlow", {});
        out.frame_dissolve = detail::text(&value, "frameDissolve", {});
        out.emblem_dissolve = detail::text(&value, "emblemDissolve", {});
        out.headshot_emblem = detail::text(&value, "headshotEmblem", {});
        if (const auto* own = detail::child(value, "perKill"); own && own->is_array()) {
            out.looks = std::clamp(static_cast<unsigned>(own->size()), 5u, 16u);
        }
        return out;
    }
    return std::nullopt;
}

// ---- pips and spin ---------------------------------------------------------------------------

[[nodiscard]] inline unsigned pip_count(const Spec& spec, unsigned kills)
{
    return std::min(std::max(kills, 1u), std::max(spec.max_pips, 1u));
}

// KillBanner_Wheel: slice i of `kills` at -(i * 360 / min(kills, 6)), turned +90 for 2 kills.
[[nodiscard]] inline float pip_angle(const Spec& spec, unsigned index, unsigned kills)
{
    const unsigned slices = std::clamp(kills, 1u, std::max(spec.angle_slices, 1u));
    float angle = -static_cast<float>(index) * 360.f / static_cast<float>(slices);
    if (kills == 2) {
        angle += 90.f;
    }
    return angle;
}

// SpinHolder angle `elapsed` seconds after TriggerWheelSpin: FInterpTo(current, goal, dt, speed)
// from 0, ticked at spec.spin_step, snapping within spec.spin_snap degrees. 0 for one kill.
[[nodiscard]] inline float spin_angle(const Spec& spec, unsigned kills, double elapsed)
{
    if (kills <= 1 || !(elapsed > 0.)) {
        return 0.f;
    }
    const bool ace = kills >= spec.ace_kills;
    const double goal = ace ? spec.ace_spin_goal : -360. / static_cast<double>(kills);
    const double speed = ace ? spec.ace_spin_speed : spec.spin_speed;
    const double step = std::clamp(spec.spin_step, 1e-3, .5);
    double angle = 0.;
    double left = std::min(elapsed, 60.);
    while (left > 0.) {
        const double dt = std::min(step, left);
        left -= dt;
        angle += (goal - angle) * std::clamp(dt * speed, 0., 1.);
        if (std::abs(goal - angle) < spec.spin_snap) {
            return static_cast<float>(goal);
        }
    }
    return static_cast<float>(angle);
}

// ---- one reused widget -----------------------------------------------------------------------

// The live banner. A kill while it is up re-triggers the same widget (new data, intro restarted
// from 0, pips redistributed and spun again) instead of replacing it, which is what makes
// consecutive kills flow into each other in VALORANT.
struct Banner {
    bool active{};
    unsigned kills{1};
    bool headshot{};
    double shown{};   // when the widget appeared (frame and ring dissolve in once)
    double trigger{}; // last kill: IntroAnimation restart
};

[[nodiscard]] inline double play_rate(const Spec& spec, unsigned kills)
{
    return kills >= spec.ace_kills ? std::clamp(spec.ace_speed, .01, 10.) : 1.;
}

// Real seconds from a trigger until the intro reaches anim time `time`.
[[nodiscard]] inline double real_at(const Spec& spec, unsigned kills, double time)
{
    return std::max(0., time - spec.intro.start) / play_rate(spec, kills);
}

[[nodiscard]] inline double lifetime(const Spec& spec, unsigned kills)
{
    return real_at(spec, kills, spec.intro.end);
}

[[nodiscard]] inline bool alive(const Spec& spec, const Banner& banner, double now)
{
    return banner.active && now >= banner.trigger &&
        now - banner.trigger < lifetime(spec, banner.kills);
}

// Starts or re-triggers the banner. Returns true when the live widget was reused.
inline bool trigger(const Spec& spec, Banner& banner, unsigned kills, bool headshot, double now)
{
    const bool reuse = alive(spec, banner, now);
    if (!reuse) {
        banner.shown = now;
    }
    banner.active = true;
    banner.kills = std::max(kills, 1u);
    banner.headshot = headshot;
    banner.trigger = now;
    return reuse;
}

// ---- pose ------------------------------------------------------------------------------------

struct PipPose {
    float angle{};     // slice angle + spin, degrees clockwise from up
    float radius{};    // KillWheel_Slice_Radius / 2: pip centre distance from the wheel centre
    float offset{};    // Pips translation along the slice (negative = outward)
    float scale_x{1.f}, scale_y{1.f};
    float up_opacity{1.f};
    float glow_opacity{};
};

struct Pose {
    bool visible{};
    double intro_time{};
    // GlobalHolder
    float x{}, y{};
    float opacity{1.f};
    float shadow_opacity{};
    // FrameMaterial dissolve, 0..1 (1 = fully in)
    float frame_dissolve{1.f};
    // KillBanner_Wheel
    float wheel_scale_x{1.f}, wheel_scale_y{1.f};
    float wheel_opacity{1.f};
    float ring_dissolve{1.f};
    float spin{};
    std::vector<PipPose> pips;
    std::array<float, 3> glow_tint{1.f, 1.f, 1.f};
    // KillBadgeMaterial (emblem and headshot mark)
    float badge_scale_x{1.f}, badge_scale_y{1.f};
    float badge_dissolve{1.f};
    std::array<float, 4> emblem_color{1.f, 1.f, 1.f, 1.f};
    // HeadshotReticleHolder and HeadShot_Base
    bool headshot{};
    float reticle_opacity{};
    float reticle_scale_x{1.f}, reticle_scale_y{1.f};
    std::array<float, 4> mark_color{1.f, 0.f, 0.f, 1.f};
    std::array<float, 2> mark_offset{}; // px from the emblem centre, before the reticle scale
    float mark_size{};                  // px, before the reticle scale
};

[[nodiscard]] inline float ramp(double elapsed, double seconds)
{
    if (!(seconds > 0.)) {
        return elapsed >= 0. ? 1.f : 0.f;
    }
    return static_cast<float>(std::clamp(elapsed / seconds, 0., 1.));
}

[[nodiscard]] inline Pose evaluate(const Spec& spec, const Banner& banner, const Family& family,
                                   double now)
{
    Pose pose;
    if (!alive(spec, banner, now)) {
        return pose;
    }
    pose.visible = true;
    const auto& intro = spec.intro;
    const double rate = play_rate(spec, banner.kills);
    const double age = now - banner.trigger;
    const double t = std::min(intro.start + age * rate, intro.end);
    pose.intro_time = t;

    pose.x = intro.value("GlobalHolder", "RenderTransform", "Translation", t, 0.f);
    pose.y = intro.value("GlobalHolder", "RenderTransform", "Translation[1]", t, 0.f);
    pose.opacity = std::clamp(intro.value("GlobalHolder", "RenderOpacity", "FloatCurve", t, 1.f),
                              0.f, 1.f);
    pose.shadow_opacity =
        std::clamp(intro.value("Shadow", "RenderOpacity", "FloatCurve", t, 1.f), 0.f, 1.f);
    pose.frame_dissolve = ramp(now - banner.shown, spec.frame_fade_in);
    pose.ring_dissolve = ramp(now - banner.shown, spec.ring_fade_in);

    pose.wheel_scale_x = intro.value("KillBanner_Wheel", "RenderTransform", "Scale", t, 1.f);
    pose.wheel_scale_y = intro.value("KillBanner_Wheel", "RenderTransform", "Scale[1]", t, 1.f);
    pose.wheel_opacity = std::clamp(
        intro.value("KillBanner_Wheel", "RenderOpacity", "FloatCurve", t, 1.f), 0.f, 1.f);

    const double spin_at = real_at(spec, banner.kills, intro.event("TriggerWheelSpin", .75));
    pose.spin = spin_angle(spec, banner.kills, age - spin_at);

    // Pips: State2_CurrentlyLit from TriggerPieSliceFadeIn, at the widget's own 1x rate.
    const double lit_at = real_at(spec, banner.kills, intro.event("TriggerPieSliceFadeIn", .15));
    const double lit = std::clamp(age - lit_at, 0., spec.pip_lit.end);
    const auto& pip = spec.pip_lit;
    PipPose base;
    base.radius = family.slice_radius * .5f;
    base.offset = pip.value("Pips", "RenderTransform", "Translation[1]", lit, 0.f);
    base.scale_x = pip.value("Pips", "RenderTransform", "Scale", lit, 1.f);
    base.scale_y = pip.value("Pips", "RenderTransform", "Scale[1]", lit, 1.f);
    base.up_opacity = std::clamp(pip.value("Up", "RenderOpacity", "FloatCurve", lit, 1.f), 0.f, 1.f);
    base.glow_opacity =
        std::clamp(pip.value("hover", "RenderOpacity", "FloatCurve", lit, 0.f), 0.f, 1.f);
    const unsigned count = pip_count(spec, banner.kills);
    for (unsigned i = 0; i < count; ++i) {
        auto slice = base;
        slice.angle = pip_angle(spec, i, banner.kills) + pose.spin;
        pose.pips.push_back(slice);
    }
    for (std::size_t i = 0; i < 3; ++i) {
        pose.glow_tint[i] = 1.f + (family.primary[i] - 1.f) * spec.glow_mix;
    }

    pose.badge_scale_x = intro.value("KillBadgeMaterial", "RenderTransform", "Scale", t, 1.f);
    pose.badge_scale_y = intro.value("KillBadgeMaterial", "RenderTransform", "Scale[1]", t, 1.f);
    const double fade_at = real_at(spec, banner.kills, intro.event("TriggerEmblemFadeout", 1.80327));
    pose.badge_dissolve = std::min(ramp(age, spec.emblem_fade_in),
                                   1.f - ramp(age - fade_at, spec.emblem_fade_out));

    pose.mark_offset = family.headshot_offset;
    pose.mark_size = spec.mark_box * spec.mark_scale;
    pose.headshot = banner.headshot;
    if (banner.headshot) {
        // HeadshotFlicker at TriggerFX, 1x, holding its last keys (mark red, emblem white).
        const double fx_at = real_at(spec, banner.kills, intro.event("TriggerFX", .15));
        const double h = age - fx_at;
        if (h >= 0.) {
            const auto& f = spec.flicker;
            const double ft = std::min(f.start + h, f.end);
            pose.badge_scale_x *= f.value("KillBadgeMaterial", "RenderTransform", "Scale", ft, 1.f);
            pose.badge_scale_y *=
                f.value("KillBadgeMaterial", "RenderTransform", "Scale[1]", ft, 1.f);
            pose.reticle_opacity = std::clamp(
                f.value("HeadshotReticleHolder", "RenderOpacity", "FloatCurve", ft, 1.f), 0.f, 1.f);
            pose.reticle_scale_x =
                f.value("HeadshotReticleHolder", "RenderTransform", "Scale", ft, 1.f);
            pose.reticle_scale_y =
                f.value("HeadshotReticleHolder", "RenderTransform", "Scale[1]", ft, 1.f);
            const char* channels[] = {"RedCurve", "GreenCurve", "BlueCurve", "AlphaCurve"};
            const std::array<float, 4> mark_rest{1.f, 0.f, 0.f, 1.f};
            for (std::size_t i = 0; i < 4; ++i) {
                pose.emblem_color[i] = std::clamp(
                    f.value("BadgeDefault", "ColorAndOpacity", channels[i], ft, 1.f), 0.f, 1.f);
                pose.mark_color[i] = std::clamp(
                    f.value("HeadShot_Base", "ColorAndOpacity", channels[i], ft, mark_rest[i]),
                    0.f, 1.f);
            }
        }
    }
    return pose;
}

} // namespace aimval::kill_banner_umg
