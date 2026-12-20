#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace aimval {

struct TracerLook {
    bool enabled{true};
    std::string color{"#ffd185"};
    double brightness{1.5}, width{.025}, length{12}, lifetime{.10}, chance{.5};
    int frequency{1};
    bool random{};
};

// app/site/aim-tracers/settings.mjs:4-9 at 91eb5be.
inline constexpr struct TracerSkin {
    const char* id;
    const char* label;
    const char* weapon;
    const char* color;
} tracer_skins[] = {
    {"rgx-vandal-yellow", "RGX Yellow", "Vandal", "#ffd21f"},
    {"rgx-vandal-blue", "RGX Blue", "Vandal", "#337cff"},
    {"gaia-vandal-orange", "Gaia Orange", "Vandal", "#ff7a1a"},
    {"gaia-vandal-white", "Gaia White", "Vandal", "#ffffff"},
    {"gaia-vandal-blue", "Gaia Blue", "Vandal", "#36bde9"},
    {"kuronami-vandal-standard", "Kuronami Standard", "Vandal", "#306a93"},
    {"kuronami-vandal-black-red", "Kuronami Black", "Vandal", "#8f343b"},
    {"blastx-phantom", "BlastX", "Phantom", "#3fc8ff"},
    {"helix-phantom-purple", "Helix Purple", "Phantom", "#ffc14d"},
    {"prime-guardian", "Prime", "Guardian", "#ffc14d"},
    {"rogue-operator", "Rogue", "Operator", "#ff5a5a"},
};

inline constexpr struct TracerRange {
    const char* key;
    const char* label;
    double TracerLook::*value;
    double min, max, step;
} tracer_ranges[] = {
    {"brightness", "Brightness", &TracerLook::brightness, .1, 5, .1},
    {"width", "Thickness", &TracerLook::width, .002, .12, .001},
    {"length", "Length", &TracerLook::length, .5, 50, .5},
    {"lifetime", "Fade duration", &TracerLook::lifetime, .025, .5, .005},
    {"chance", "Random chance", &TracerLook::chance, .05, 1, .05},
};

struct TracerSettings {
    bool enabled{true}, custom{};
    TracerLook player;
    TracerLook enemy{false, "#ff8066", 1.2, .02, 8};
    std::array<TracerLook, std::size(tracer_skins)> skins;

    TracerSettings()
    {
        for (std::size_t i = 0; i < skins.size(); ++i) skins[i].color = tracer_skins[i].color;
    }

    [[nodiscard]] const TracerLook& player_look(std::string_view skin) const
    {
        for (std::size_t i = 0; i < skins.size(); ++i) {
            if (skin == tracer_skins[i].id && skins[i].enabled) return skins[i];
        }
        return player;
    }

    TracerLook& look(int index)
    {
        if (index == 0) return player;
        if (index == 1) return enemy;
        return skins.at(static_cast<std::size_t>(index - 2));
    }
};

[[nodiscard]] inline bool valid_tracer_color(std::string_view value)
{
    return value.size() == 7 && value.front() == '#' &&
        value.substr(1).find_first_not_of("0123456789abcdefABCDEF") == std::string_view::npos;
}

// app/site/aim-tracers/renderer.mjs:14,18-19 at 91eb5be.
[[nodiscard]] inline bool select_tracer(const TracerLook& look, std::uint32_t count,
                                        std::uint32_t seed)
{
    if (!look.random) return count % look.frequency == 0;
    seed = (seed ^ 0x9e3779b9u) * 0x85ebca6bu;
    seed = (seed ^ (seed >> 13)) * 0xc2b2ae35u;
    return double(seed ^ (seed >> 16)) / 4294967296.0 < look.chance;
}

struct TracerSegment {
    double tail, head, opacity;
};

[[nodiscard]] inline TracerSegment tracer_segment(const TracerLook& look, double span, double age)
{
    const double head = std::min(span, (200 + look.length / look.lifetime) * age +
                                           std::min(span, look.length));
    const double fade = std::clamp(1 - age / look.lifetime, 0.0, 1.0);
    return {std::max(0.0, head - look.length), head, fade * fade};
}

}
