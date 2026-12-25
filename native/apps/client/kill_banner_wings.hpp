#pragma once

#include "kill_banner_curve.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <map>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Kill banner "wings": the per-kill tail sprites some families (Yokai) animate around the
// emblem, read from data/ui/killbanner-wings/<family>.json (from
// VALORANT's Yokai_KB_Anim_1..6 widgets). Pure layout and keyframe logic, no D3D, so the
// tests can run it; kill_banner.cpp loads the textures and draws the placed layers.
namespace aimval::kill_banner_wings {

using kill_banner_curve::Curve;
using kill_banner_curve::Interp;
using kill_banner_curve::Key;

// UMG FWidgetTransform: translation, scale and angle (degrees, clockwise on screen).
struct Transform {
    float x{}, y{};
    float scale_x{1.f}, scale_y{1.f};
    float angle{};
};

// An Image in a CanvasPanelSlot. Offsets with the default point anchors: left/top is the
// position, right/bottom the size. UMG leaves default values out of the export, so absent
// offsets read as the CanvasPanelSlot defaults (0, 0, 100, 30).
struct Layer {
    std::string name;
    std::string file;
    std::string texture;
    std::string parent;
    float left{0.f}, top{0.f}, width{100.f}, height{30.f};
    float pivot_x{.5f}, pivot_y{.5f};
    float opacity{1.f};
    Transform transform;
};

struct Container {
    std::string parent;
    Transform transform;
};

// One animated widget property. Absent channels keep the layer's own value.
struct Track {
    std::string target;
    std::optional<Curve> x, y, scale_x, scale_y, angle;
    std::optional<Curve> red, green, blue, alpha;
    std::optional<Curve> opacity;
};

struct Animation {
    double start{};
    double end{};
    std::vector<Track> tracks;
    [[nodiscard]] double length() const { return std::max(0., end - start); }
};

struct Tier {
    unsigned tier{};
    std::vector<Layer> layers; // drawable layers only, in widget order
    std::map<std::string, Container> containers;
    Animation intro;
    Animation outro;
};

struct Wings {
    std::vector<Tier> tiers; // sorted by tier, one per look
    // The widget's frame square: its center is the banner center and its placed height maps
    // to the family's frame.png height. Taken from the "Frame" layer (Yokai_Frame, 100 x 100
    // canvas units at 3x), else the canvas center (50, 50) and 3 x 100.
    std::array<float, 2> origin{50.f, 50.f};
    float frame_extent{300.f};
};

// One layer ready to draw, in frame units: the frame is 1 tall and (0, 0) is its center.
struct Placed {
    std::size_t layer{};
    float center_x{}, center_y{};
    float width{}, height{};
    float rotation{}; // radians, clockwise on screen
    std::array<float, 4> color{1.f, 1.f, 1.f, 1.f};
};

// Leftover template layers (Scale X 0 in every tier) that carry no art.
[[nodiscard]] inline bool skipped(std::string_view name, std::string_view texture)
{
    return name == "wingmove" || texture == "FantasySovereign_Wings" ||
           name == "FantasySovereign_Wings";
}

using kill_banner_curve::evaluate;

namespace detail {

[[nodiscard]] inline float number(const nlohmann::json& object, const char* key, float fallback)
{
    if (!object.is_object()) {
        return fallback;
    }
    const auto it = object.find(key);
    return it != object.end() && it->is_number() ? it->get<float>() : fallback;
}

[[nodiscard]] inline std::string text(const nlohmann::json& object, const char* key)
{
    if (!object.is_object()) {
        return {};
    }
    const auto it = object.find(key);
    return it != object.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

[[nodiscard]] inline Transform transform(const nlohmann::json& value)
{
    Transform out;
    if (!value.is_object()) {
        return out;
    }
    if (const auto it = value.find("Translation"); it != value.end()) {
        out.x = number(*it, "X", 0.f);
        out.y = number(*it, "Y", 0.f);
    }
    if (const auto it = value.find("Scale"); it != value.end()) {
        out.scale_x = number(*it, "X", 1.f);
        out.scale_y = number(*it, "Y", 1.f);
    }
    out.angle = number(value, "Angle", 0.f);
    return out;
}

[[nodiscard]] inline std::optional<Curve> curve(const nlohmann::json& channels, const char* key)
{
    return kill_banner_curve::parse(channels, key);
}

[[nodiscard]] inline Animation animation(const nlohmann::json& animations, const char* name)
{
    Animation out;
    if (!animations.is_object()) {
        return out;
    }
    const auto it = animations.find(name);
    if (it == animations.end() || !it->is_object()) {
        return out;
    }
    if (const auto start = it->find("start"); start != it->end() && start->is_number()) {
        out.start = start->get<double>();
    }
    if (const auto end = it->find("end"); end != it->end() && end->is_number()) {
        out.end = std::max(out.start, end->get<double>());
    }
    const auto tracks = it->find("tracks");
    if (tracks == it->end() || !tracks->is_array()) {
        return out;
    }
    for (const auto& value : *tracks) {
        const auto channels = value.is_object() ? value.find("channels") : value.end();
        if (!value.is_object() || channels == value.end() || !channels->is_object()) {
            continue;
        }
        Track track;
        track.target = text(value, "target");
        const auto kind = text(value, "kind");
        if (kind == "2DTransform") {
            track.x = curve(*channels, "Translation");
            track.y = curve(*channels, "Translation[1]");
            track.scale_x = curve(*channels, "Scale");
            track.scale_y = curve(*channels, "Scale[1]");
            track.angle = curve(*channels, "Rotation");
            if (!track.angle) {
                track.angle = curve(*channels, "Angle");
            }
        } else if (kind == "Color") {
            track.red = curve(*channels, "RedCurve");
            track.green = curve(*channels, "GreenCurve");
            track.blue = curve(*channels, "BlueCurve");
            track.alpha = curve(*channels, "AlphaCurve");
        } else if (kind == "Float" && text(value, "property") == "RenderOpacity" &&
                   !channels->empty()) {
            track.opacity = curve(*channels, channels->begin().key().c_str());
        } else {
            continue; // Byte visibility tracks (Show/Hide) and the rest change nothing drawn.
        }
        if (!track.target.empty()) {
            out.tracks.push_back(std::move(track));
        }
    }
    return out;
}

// Product of the uniform container scales from `parent` up to the root.
[[nodiscard]] inline float container_scale(const Tier& tier, std::string parent)
{
    float scale = 1.f;
    for (int depth = 0; !parent.empty() && depth < 16; ++depth) {
        const auto it = tier.containers.find(parent);
        if (it == tier.containers.end()) {
            break;
        }
        scale *= std::abs(it->second.transform.scale_y);
        parent = it->second.parent;
    }
    return scale;
}

} // namespace detail

// Nullopt when the document holds no usable tier.
[[nodiscard]] inline std::optional<Wings> parse(const nlohmann::json& doc)
{
    if (!doc.is_object()) {
        return std::nullopt;
    }
    const auto tiers = doc.find("tiers");
    if (tiers == doc.end() || !tiers->is_array()) {
        return std::nullopt;
    }
    Wings out;
    std::optional<Layer> frame;
    std::optional<Tier> frame_tier;
    for (std::size_t index = 0; index < tiers->size(); ++index) {
        const auto& value = (*tiers)[index];
        if (!value.is_object()) {
            continue; // build-yokai.cjs writes null for a widget it could not export
        }
        Tier tier;
        tier.tier = static_cast<unsigned>(std::clamp<long long>(
            value.contains("tier") && value["tier"].is_number_integer()
                ? value["tier"].get<long long>() : static_cast<long long>(index + 1),
            1, 16));
        const auto layers = value.find("layers");
        if (layers == value.end() || !layers->is_array()) {
            continue;
        }
        for (const auto& layer : *layers) {
            if (!layer.is_object()) {
                continue;
            }
            const auto name = detail::text(layer, "name");
            if (name.empty()) {
                continue;
            }
            if (layer.contains("container")) {
                tier.containers[name] = {detail::text(layer, "parent"),
                                         detail::transform(layer.value("renderTransform",
                                                                       nlohmann::json{}))};
                continue;
            }
            Layer image;
            image.name = name;
            image.file = detail::text(layer, "file");
            image.texture = detail::text(layer, "texture");
            image.parent = detail::text(layer, "parent");
            const auto offsets = layer.value("offsets", nlohmann::json::object());
            image.left = detail::number(offsets, "Left", 0.f);
            image.top = detail::number(offsets, "Top", 0.f);
            image.width = detail::number(offsets, "Right", 100.f);
            image.height = detail::number(offsets, "Bottom", 30.f);
            // The slot's alignment is the point of the widget that sits on that position.
            const auto alignment = layer.value("alignment", nlohmann::json::object());
            image.left -= detail::number(alignment, "X", 0.f) * image.width;
            image.top -= detail::number(alignment, "Y", 0.f) * image.height;
            const auto pivot = layer.value("pivot", nlohmann::json::object());
            image.pivot_x = detail::number(pivot, "X", .5f);
            image.pivot_y = detail::number(pivot, "Y", .5f);
            image.opacity = std::clamp(detail::number(layer, "opacity", 1.f), 0.f, 1.f);
            image.transform = detail::transform(layer.value("renderTransform", nlohmann::json{}));
            if (image.texture.find("Frame") != std::string::npos) {
                // The frame square sets the origin and extent; the banner draws the frame.
                if (!frame) {
                    frame = image;
                }
                continue;
            }
            if (image.file.empty() || skipped(image.name, image.texture)) {
                // Emblem and template layers: the banner itself draws those.
                continue;
            }
            tier.layers.push_back(std::move(image));
        }
        const auto animations = value.value("animations", nlohmann::json::object());
        if (frame && !frame_tier) {
            frame_tier = tier;
        }
        // Tiers 1-4 name the outro Yokai_Blade_Animation_Outro, tiers 5-6 Yokai_Animation_Outro.
        const auto first = [&](std::initializer_list<const char*> names) {
            for (const auto* name : names) {
                if (animations.contains(name)) {
                    return detail::animation(animations, name);
                }
            }
            return Animation{};
        };
        tier.intro = first({"Yokai_Animation_Intro", "Intro"});
        tier.outro = first({"Yokai_Blade_Animation_Outro", "Yokai_Animation_Outro", "Outro"});
        out.tiers.push_back(std::move(tier));
    }
    if (out.tiers.empty()) {
        return std::nullopt;
    }
    std::stable_sort(out.tiers.begin(), out.tiers.end(),
                     [](const Tier& a, const Tier& b) { return a.tier < b.tier; });
    if (frame && frame_tier) {
        out.origin = {frame->left + frame->width * .5f, frame->top + frame->height * .5f};
        const auto scale = detail::container_scale(*frame_tier, frame->parent);
        if (frame->height * scale > 0.f) {
            out.frame_extent = frame->height * scale;
        }
    }
    return out;
}

// Widget tier for a banner look (av::kill_look): look n uses widget n, a look past the last
// widget uses the last one. Nullptr when the look's own widget could not be exported.
[[nodiscard]] inline const Tier* tier_for_look(const Wings& wings, unsigned look)
{
    if (wings.tiers.empty()) {
        return nullptr;
    }
    const unsigned wanted = std::clamp(look, 1u, wings.tiers.back().tier);
    for (const auto& tier : wings.tiers) {
        if (tier.tier == wanted) {
            return &tier;
        }
    }
    return nullptr;
}

// Times inside the two widget animations for a banner of `age` seconds that lives
// `banner_seconds`. The intro plays from the kill. The outro is played backwards (the export
// holds the intro's keys under the outro name for tiers 5-6, so forwards would snap the tails
// back to their start pose) and ends with the banner. Before the outro starts, outro_time is
// nullopt and the intro holds its last keys.
struct Timeline {
    double intro_time{};
    std::optional<double> outro_time;
};

[[nodiscard]] inline Timeline timeline(const Tier& tier, double age, double banner_seconds)
{
    Timeline out;
    age = std::isfinite(age) ? std::max(0., age) : 0.;
    out.intro_time = std::min(tier.intro.start + age, tier.intro.end);
    if (tier.outro.tracks.empty()) {
        return out;
    }
    const double length = tier.outro.length();
    const double outro_start = std::max(tier.intro.length(), banner_seconds - length);
    if (age >= outro_start) {
        out.outro_time = std::max(tier.outro.start, tier.outro.end - (age - outro_start));
    }
    return out;
}

namespace detail {

inline void apply(const Track& track, double time, Transform& transform,
                  std::array<float, 4>& color, float& opacity)
{
    if (track.x) transform.x = evaluate(*track.x, time, transform.x);
    if (track.y) transform.y = evaluate(*track.y, time, transform.y);
    if (track.scale_x) transform.scale_x = evaluate(*track.scale_x, time, transform.scale_x);
    if (track.scale_y) transform.scale_y = evaluate(*track.scale_y, time, transform.scale_y);
    if (track.angle) transform.angle = evaluate(*track.angle, time, transform.angle);
    if (track.red) color[0] = evaluate(*track.red, time, color[0]);
    if (track.green) color[1] = evaluate(*track.green, time, color[1]);
    if (track.blue) color[2] = evaluate(*track.blue, time, color[2]);
    if (track.alpha) color[3] = evaluate(*track.alpha, time, color[3]);
    if (track.opacity) opacity = evaluate(*track.opacity, time, opacity);
}

} // namespace detail

// Every drawable layer of `tier` at `time`, in frame units around the frame center. Layers
// whose alpha, opacity or size is zero are left out.
[[nodiscard]] inline std::vector<Placed> place(const Wings& wings, const Tier& tier,
                                               const Timeline& time)
{
    std::vector<Placed> out;
    const float unit = wings.frame_extent > 0.f ? 1.f / wings.frame_extent : 0.f;
    for (std::size_t index = 0; index < tier.layers.size(); ++index) {
        const auto& layer = tier.layers[index];
        auto transform = layer.transform;
        std::array<float, 4> color{1.f, 1.f, 1.f, 1.f};
        float opacity = layer.opacity;
        for (const auto& track : tier.intro.tracks) {
            if (track.target == layer.name) {
                detail::apply(track, time.intro_time, transform, color, opacity);
            }
        }
        if (time.outro_time) {
            for (const auto& track : tier.outro.tracks) {
                if (track.target == layer.name) {
                    detail::apply(track, *time.outro_time, transform, color, opacity);
                }
            }
        }
        for (auto& channel : color) {
            channel = std::clamp(channel, 0.f, 1.f);
        }
        color[3] *= std::clamp(opacity, 0.f, 1.f);
        if (color[3] <= 1e-3f) {
            continue;
        }
        // Slate render transform: scale and rotate about the pivot, then translate.
        const float pivot_x = layer.left + layer.width * layer.pivot_x;
        const float pivot_y = layer.top + layer.height * layer.pivot_y;
        const float rect_x = layer.left + layer.width * .5f - pivot_x;
        const float rect_y = layer.top + layer.height * .5f - pivot_y;
        const float radians = transform.angle * std::numbers::pi_v<float> / 180.f;
        const float cs = std::cos(radians), sn = std::sin(radians);
        const float sx = rect_x * transform.scale_x, sy = rect_y * transform.scale_y;
        float center_x = pivot_x + sx * cs - sy * sn + transform.x;
        float center_y = pivot_y + sx * sn + sy * cs + transform.y;
        float width = layer.width * std::abs(transform.scale_x);
        float height = layer.height * std::abs(transform.scale_y);
        float rotation = radians;
        // Containers: scale and rotate about the frame center (the canvas pivot), translate.
        std::string parent = layer.parent;
        for (int depth = 0; !parent.empty() && depth < 16; ++depth) {
            const auto it = tier.containers.find(parent);
            if (it == tier.containers.end()) {
                break;
            }
            const auto& c = it->second.transform;
            const float cr = c.angle * std::numbers::pi_v<float> / 180.f;
            const float ccs = std::cos(cr), csn = std::sin(cr);
            const float dx = (center_x - wings.origin[0]) * c.scale_x;
            const float dy = (center_y - wings.origin[1]) * c.scale_y;
            center_x = wings.origin[0] + dx * ccs - dy * csn + c.x;
            center_y = wings.origin[1] + dx * csn + dy * ccs + c.y;
            width *= std::abs(c.scale_x);
            height *= std::abs(c.scale_y);
            rotation += cr;
            parent = it->second.parent;
        }
        if (width <= 0.f || height <= 0.f) {
            continue;
        }
        out.push_back({index, (center_x - wings.origin[0]) * unit,
                       (center_y - wings.origin[1]) * unit, width * unit, height * unit,
                       rotation, color});
    }
    return out;
}

} // namespace aimval::kill_banner_wings
