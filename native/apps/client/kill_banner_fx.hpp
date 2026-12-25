#pragma once

#include "kill_banner_umg.hpp"

// VALORANT's kill banner flipbooks (data/ui/killbanner-fx.json) and
// the widgets that play them: Tier1FireEffect on every kill, KillBanner_FX from the second kill,
// HeadShotParticles and Tier2Sparks on an ace. All start at TriggerFX, run once at their own
// speed, take the family's PrimaryColor and paint behind the frame. No D3D here, so tests can
// run it.
namespace aimval::kill_banner_fx {

struct Flipbook {
    double fps{40.};
    unsigned ticks{};
    // First tick of each frame and its texture (empty = blank).
    std::vector<std::pair<unsigned, std::string>> frames;

    [[nodiscard]] double seconds() const { return ticks / fps; }

    // The texture `elapsed` seconds in, or empty when blank or finished.
    [[nodiscard]] std::string_view at(double elapsed) const
    {
        if (!(elapsed >= 0.) || !(elapsed < seconds())) {
            return {};
        }
        // The nudge keeps a time that lands on a tick from rounding into the one before.
        const auto tick = static_cast<unsigned>(elapsed * fps + 1e-6);
        std::string_view shown;
        for (const auto& [first, texture] : frames) {
            if (first > tick) {
                break;
            }
            shown = texture;
        }
        return shown;
    }
};

struct Library {
    std::map<std::string, Flipbook> books; // by name
    std::map<std::string, std::string> by_asset; // UE asset name -> book name
};

[[nodiscard]] inline Library parse(const nlohmann::json& doc)
{
    namespace detail = kill_banner_umg::detail;
    Library out;
    const auto* books = detail::child(doc, "flipbooks");
    if (!books || !books->is_object()) {
        return out;
    }
    for (const auto& [name, value] : books->items()) {
        Flipbook book;
        book.fps = std::clamp(detail::number(&value, "fps", 40.), 1., 240.);
        const auto* frames = detail::child(value, "frames");
        if (!frames || !frames->is_array()) {
            continue;
        }
        for (const auto& frame : *frames) {
            const auto run = std::clamp(detail::number(&frame, "run", 1), 1, 10000);
            book.frames.emplace_back(book.ticks, detail::text(&frame, "texture", {}));
            book.ticks += static_cast<unsigned>(run);
        }
        if (book.ticks) {
            const auto source = detail::text(&value, "source", name);
            out.by_asset[kill_banner_umg::asset_name(source)] = name;
            out.books.emplace(name, std::move(book));
        }
    }
    return out;
}

// The KillBannerData flipbooks (tier 0, 1, 2) of one family entry, as book names. A family that
// lists none plays none; one the library does not have falls back to the base set.
[[nodiscard]] inline std::array<std::string, 3> tier_books(const Library& library,
                                                          const nlohmann::json* family)
{
    std::array<std::string, 3> out{"Tier0", "Tier1", "Tier2"};
    const auto* list = family ? kill_banner_umg::detail::child(*family, "flipbooks") : nullptr;
    if (!list || !list->is_array()) {
        return out;
    }
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (i >= list->size() || !(*list)[i].is_string()) {
            out[i].clear();
            continue;
        }
        const auto found = library.by_asset.find(
            kill_banner_umg::asset_name((*list)[i].get<std::string>()));
        if (found != library.by_asset.end()) {
            out[i] = found->second;
        }
    }
    return out;
}

// One flipbook image: centre and size in widget px from the banner centre, degrees clockwise.
struct Layer {
    std::string_view texture;
    float x{}, y{}, width{}, height{}, angle{};
    bool mirrored{};
};

// KillBanner_FX tier for a kill count: none, 0, 0, 1, 2, 2...
[[nodiscard]] inline int spark_tier(const kill_banner_umg::Spec& spec, unsigned kills)
{
    return kills <= 1 ? -1 : kills <= 3 ? 0 : kills < spec.ace_kills ? 1 : 2;
}

[[nodiscard]] inline std::vector<Layer> evaluate(const Library& library,
                                                 const kill_banner_umg::Spec& spec,
                                                 const kill_banner_umg::Banner& banner,
                                                 const std::array<std::string, 3>& tiers,
                                                 double now)
{
    std::vector<Layer> out;
    if (!kill_banner_umg::alive(spec, banner, now)) {
        return out;
    }
    const double elapsed = now - banner.trigger -
        kill_banner_umg::real_at(spec, banner.kills, spec.intro.event("TriggerFX", .15));
    const auto play = [&](const std::string& name, Layer layer) {
        const auto book = library.books.find(name);
        if (book == library.books.end()) {
            return;
        }
        layer.texture = book->second.at(elapsed);
        if (!layer.texture.empty()) {
            out.push_back(layer);
        }
    };
    const bool ace = banner.kills >= spec.ace_kills;
    if (ace) { // HeadShotParticles
        play("XSparks", {{}, -100.f, -100.f, 80.f, 250.f, -45.f});
        play("XSparks", {{}, 100.f, -100.f, 80.f, 250.f, 45.f});
        play("XSparks", {{}, 100.f, 100.f, 80.f, 250.f, 135.f});
        play("XSparks", {{}, -100.f, 100.f, 80.f, 250.f, -135.f});
    }
    play("HeroFlame", {{}, 0.f, -30.f, 199.f, 224.f}); // Tier1FireEffect
    if (const int tier = spark_tier(spec, banner.kills); tier >= 0) { // KillBanner_FX
        const auto& name = tiers[static_cast<std::size_t>(tier)];
        play(name, {{}, -128.f, 0.f, 256.f, 256.f, 0.f, true});
        play(name, {{}, 128.f, 0.f, 256.f, 256.f});
    }
    if (ace) { // Tier2Sparks
        play("LargeSparks", {{}, 0.f, 0.f, 300.f, 300.f});
    }
    return out;
}

} // namespace aimval::kill_banner_fx
