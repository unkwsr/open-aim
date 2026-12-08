#include "host_settings_crosshair.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

namespace aimval {
namespace {

using nlohmann::json;

struct StringHash {
    using is_transparent = void;
    std::size_t operator()(std::string_view sv) const noexcept
    {
        return std::hash<std::string_view>{}(sv);
    }
};

using SectionMap = std::unordered_map<std::string, std::string, StringHash, std::equal_to<>>;

struct CrosshairSections {
    SectionMap general;
    SectionMap primary;
    SectionMap ads;
    SectionMap sniper;
};

constexpr std::array<std::string_view, 8> crosshair_palette_hex{
    "#ffffff", "#00ff00", "#7fff00", "#dfff00",
    "#ffff00", "#00ffff", "#ff00ff", "#ff0000",
};
constexpr int custom_color_index = 8;

bool is_ascii_space(char ch) noexcept
{
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\v' || ch == '\f';
}

// port: app/site/next/js/BiMsX6Xn.js (hx)
std::optional<CrosshairSections> parse_sections(std::string_view raw)
{
    std::string cleaned;
    cleaned.reserve(raw.size());
    for (const char ch : raw) {
        if (!is_ascii_space(ch)) cleaned.push_back(ch);
    }

    std::vector<std::string_view> tokens;
    std::size_t pos = 0;
    while (pos <= cleaned.size()) {
        const auto semi = cleaned.find(';', pos);
        const auto end = semi == std::string::npos ? cleaned.size() : semi;
        if (end > pos) {
            tokens.emplace_back(cleaned.data() + pos, end - pos);
        }
        if (semi == std::string::npos) break;
        pos = semi + 1;
    }

    if (tokens.empty() || tokens[0] != "0") return std::nullopt;

    CrosshairSections sections;
    SectionMap* current = &sections.general;
    bool has_primary = false;
    std::optional<std::string_view> pending_key;

    for (std::size_t i = 1; i < tokens.size(); ++i) {
        const auto tok = tokens[i];
        if (tok == "P") {
            pending_key.reset();
            current = &sections.primary;
            has_primary = true;
        } else if (tok == "A") {
            pending_key.reset();
            current = &sections.ads;
        } else if (tok == "S") {
            pending_key.reset();
            current = &sections.sniper;
        } else if (!pending_key) {
            pending_key = tok;
        } else {
            (*current)[std::string(*pending_key)] = std::string(tok);
            pending_key.reset();
        }
    }

    if (!has_primary) return std::nullopt;
    return sections;
}

std::optional<double> parse_finite_number(std::string_view raw) noexcept
{
    if (raw.empty()) return std::nullopt;
    if (raw.size() > 1 && raw.front() == '+') raw.remove_prefix(1);
    // Reject text literals ("inf", "infinity", "nan") accepted by std::from_chars.
    const char first = raw.front();
    const char check = (first == '-' && raw.size() > 1) ? raw[1] : first;
    if (!((check >= '0' && check <= '9') || check == '.')) return std::nullopt;

    double value = 0.0;
    const auto* end = raw.data() + raw.size();
    const auto [ptr, ec] = std::from_chars(raw.data(), end, value, std::chars_format::general);
    if (ec != std::errc{} || ptr != end || !std::isfinite(value)) return std::nullopt;
    return value;
}

// port: app/site/next/js/BiMsX6Xn.js (Ic)
std::optional<double> num_field(const SectionMap& map, std::string_view key) noexcept
{
    const auto it = map.find(key);
    if (it == map.end() || it->second.empty()) return std::nullopt;
    return parse_finite_number(it->second);
}

// port: app/site/next/js/BiMsX6Xn.js (yA: Number(t) !== 0)
std::optional<bool> bool_field(const SectionMap& map, std::string_view key) noexcept
{
    const auto it = map.find(key);
    if (it == map.end()) return std::nullopt;
    if (it->second.empty()) return false;
    const auto value = parse_finite_number(it->second);
    return !value.has_value() || *value != 0.0;
}

double clamped_num(const SectionMap& map, std::string_view key, double fallback,
                   double low, double high) noexcept
{
    const double value = num_field(map, key).value_or(fallback);
    return std::clamp(value, low, high);
}

std::optional<unsigned> parse_hex6(std::string_view text) noexcept
{
    if (text.size() != 6) return std::nullopt;
    for (const char ch : text) {
        const bool hex = (ch >= '0' && ch <= '9') ||
                         (ch >= 'a' && ch <= 'f') ||
                         (ch >= 'A' && ch <= 'F');
        if (!hex) return std::nullopt;
    }
    unsigned rgb = 0;
    const auto [ptr, ec] = std::from_chars(text.data(), text.data() + 6, rgb, 16);
    if (ec != std::errc{} || ptr != text.data() + 6) return std::nullopt;
    return rgb;
}

std::string format_hex6(unsigned rgb)
{
    char buf[8];
    std::snprintf(buf, sizeof(buf), "#%06x", rgb & 0xffffffu);
    return buf;
}

struct DecodedColor {
    int index{};
    std::string color;
    std::string custom;
};

// port: app/site/next/js/BiMsX6Xn.js (Bg)
DecodedColor decode_color(const SectionMap& map, std::string_view hex_key,
                          int default_index, std::string_view default_custom)
{
    std::string custom(default_custom);
    if (const auto it = map.find(hex_key); it != map.end()) {
        const auto slice = std::string_view(it->second).substr(
            0, std::min<std::size_t>(6, it->second.size()));
        custom = format_hex6(parse_hex6(slice).value_or(0xffffffu));
    }
    const double raw_c = num_field(map, "c").value_or(static_cast<double>(default_index));
    const double rounded_c = std::floor(raw_c + 0.5);
    if (bool_field(map, "b") == true || rounded_c == static_cast<double>(custom_color_index)) {
        return {custom_color_index, custom, custom};
    }
    const int index = (rounded_c >= 0.0 && rounded_c < static_cast<double>(custom_color_index))
        ? static_cast<int>(rounded_c) : 0;
    return {index, std::string(crosshair_palette_hex[static_cast<std::size_t>(index)]), custom};
}

void decode_line_layer(const SectionMap& map, json& out, std::string_view name,
                       std::string_view prefix, double default_length, double max_length,
                       double default_offset, double max_offset, double default_opacity,
                       bool default_movement_error)
{
    const auto p = [&](const char* k) { return std::string(prefix) + k; };
    const auto f = [&](const char* suffix) { return std::string(name) + suffix; };

    out[f("Lines")] = bool_field(map, p("b")).value_or(true);
    out[f("Thickness")] = clamped_num(map, p("t"), 2.0, 0.0, 10.0);
    out[f("Length")] = clamped_num(map, p("l"), default_length, 0.0, max_length);
    out[f("VerticalLength")] = clamped_num(map, p("v"), default_length, 0.0, max_length);
    out[f("VerticalSeparate")] = bool_field(map, p("g")).value_or(false);
    out[f("Offset")] = clamped_num(map, p("o"), default_offset, 0.0, max_offset);
    out[f("Opacity")] = clamped_num(map, p("a"), default_opacity, 0.0, 1.0);
    out[f("MovementError")] = bool_field(map, p("m")).value_or(default_movement_error);
    out[f("FiringError")] = bool_field(map, p("f")).value_or(true);
    out[f("MovementErrorScale")] = clamped_num(map, p("s"), 1.0, 0.0, 3.0);
    out[f("FiringErrorScale")] = clamped_num(map, p("e"), 1.0, 0.0, 3.0);
}

// port: app/site/next/js/BiMsX6Xn.js (dx, ed, td)
json decode_sight(const SectionMap& map)
{
    const auto col = decode_color(map, "u", 0, "#ffffff");
    json out{
        {"colorIndex", col.index},
        {"color", col.color},
        {"customColor", col.custom},
        {"outlines", bool_field(map, "h").value_or(true)},
        {"outlineThickness", clamped_num(map, "t", 1.0, 1.0, 6.0)},
        {"outlineOpacity", clamped_num(map, "o", 0.5, 0.0, 1.0)},
        {"centerDot", bool_field(map, "d").value_or(false)},
        {"centerDotThickness", clamped_num(map, "z", 2.0, 1.0, 6.0)},
        {"centerDotOpacity", clamped_num(map, "a", 1.0, 0.0, 1.0)},
        {"overrideErrorOffset", bool_field(map, "m").value_or(false)},
    };

    decode_line_layer(map, out, "inner", "0", 6.0, 20.0, 3.0, 20.0, 0.8, false);
    decode_line_layer(map, out, "outer", "1", 2.0, 10.0, 10.0, 40.0, 0.35, true);

    const bool has_default_flag =
        bool_field(map, "0b") == true ||
        bool_field(map, "0m") == false ||
        bool_field(map, "0f") == true ||
        bool_field(map, "1b") == true ||
        bool_field(map, "1m") == true ||
        bool_field(map, "1f") == true;

    if (has_default_flag) {
        const auto fix_vertical = [&](std::string_view name, std::string_view prefix,
                                      double default_len) {
            const std::string g_key = std::string(prefix) + "g";
            const std::string v_key = std::string(prefix) + "v";
            const std::string l_key = std::string(prefix) + "l";
            const std::string sep_field = std::string(name) + "VerticalSeparate";
            const std::string vert_field = std::string(name) + "VerticalLength";
            bool separate = out[sep_field].get<bool>();
            if (!map.contains(g_key) && map.contains(v_key)) {
                separate = num_field(map, v_key).value_or(default_len) !=
                           num_field(map, l_key).value_or(default_len);
            }
            out[sep_field] = separate;
            if (!separate) {
                out[vert_field] = default_len;
            }
        };
        fix_vertical("inner", "0", 6.0);
        fix_vertical("outer", "1", 2.0);
    }

    return out;
}

}  // namespace

// port: app/site/next/js/BiMsX6Xn.js (Dg)
std::optional<json> decode_host_crosshair(std::string_view code)
{
    const auto sections = parse_sections(code);
    if (!sections) return std::nullopt;

    json profile = decode_sight(sections->primary);
    profile["adsUsePrimary"] = bool_field(sections->general, "p").value_or(true);
    profile["primaryOnShotguns"] = bool_field(sections->general, "c").value_or(false);
    profile["advancedOptions"] = bool_field(sections->general, "s").value_or(false);
    profile["fadeWithFiringError"] = bool_field(sections->primary, "f").value_or(true);
    profile["showSpectatedCrosshair"] = bool_field(sections->primary, "s").value_or(true);
    profile["ads"] = decode_sight(sections->ads);

    profile["sniperCenterDot"] = bool_field(sections->sniper, "d").value_or(true);
    profile["sniperDotThickness"] = clamped_num(sections->sniper, "s", 1.0, 0.0, 4.0);
    profile["sniperDotOpacity"] = clamped_num(sections->sniper, "o", 0.75, 0.0, 1.0);
    const auto sniper_col = decode_color(sections->sniper, "t", 7, "#ffffff");
    profile["sniperColorIndex"] = sniper_col.index;
    profile["sniperColor"] = sniper_col.color;
    profile["sniperCustomColor"] = sniper_col.custom;

    return profile;
}

}  // namespace aimval
