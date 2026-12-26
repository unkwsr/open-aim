#pragma once
// buy-menu-v2 (21 Dec 2026): the buy menu's drawing, after VALORANT's shop: weapons in columns by class, armor in a
// row under them, one big panel for the gun under the cursor. ImDrawList only, no D3D. Places: buy_menu_layout.hpp.
// A text size is ImGui's, the full line height: 18 here is 15 px in CSS.

#include "buy_menu_layout.hpp"
#include "hud_text.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace aimval {

struct BuyMenuHud {
    std::string weapon;        // Gun in use ("In use" chip).
    std::string armor;         // light / heavy / regen, empty for none ("Equipped" chip).
    std::string original_gun;  // The drill's own gun ("Default" chip).
    std::string original_armor;
    std::string hovered;       // Tile under the cursor; the details panel shows it.
    std::string key_label{"B"};
    std::string notice;        // Red footer line (a refused buy).
};

struct BuyStats {
    std::string name;
    double rate{}, reload{}, run{};
    int magazine{}, pellets{1};
    std::vector<std::array<double, 5>> ranges; // start, end, head, body, legs
};
struct BuyArmor {
    double points{}, absorb{}, pool{};
};

namespace buy_menu {

inline std::string_view item_name(std::string_view id)
{
    static const std::unordered_map<std::string_view, std::string_view> names{
        {"classic", "Classic"}, {"shorty", "Shorty"}, {"frenzy", "Frenzy"}, {"ghost", "Ghost"},
        {"sheriff", "Sheriff"}, {"headhunter", "Headhunter"}, {"stinger", "Stinger"},
        {"spectre", "Spectre"}, {"bucky", "Bucky"}, {"judge", "Judge"}, {"bulldog", "Bulldog"},
        {"guardian", "Guardian"}, {"warden", "Warden"}, {"bandit", "Bandit"},
        {"phantom", "Phantom"}, {"vandal", "Vandal"}, {"marshal", "Marshal"},
        {"outlaw", "Outlaw"}, {"tourdeforce", "Tour de Force"}, {"operator", "Operator"},
        {"ares", "Ares"}, {"odin", "Odin"}, {"light", "Light armor"},
        {"regen", "Regen armor"}, {"heavy", "Heavy armor"}, {"melee", "Knife"}};
    const auto it = names.find(id);
    return it == names.end() ? id : it->second;
}

inline std::string upper(std::string_view s)
{
    std::string out(s);
    for (auto& ch : out) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return out;
}

// Mp: integers as they are, else two decimals at most.
inline std::string number(double v)
{
    if (v == std::floor(v)) return std::format("{}", static_cast<long long>(v));
    auto text = std::format("{:.2f}", std::round(v * 100) / 100);
    while (!text.empty() && text.back() == '0') text.pop_back();
    if (!text.empty() && text.back() == '.') text.pop_back();
    return text;
}

// Greedy word wrap at a pixel width.
inline std::vector<std::string> wrap(const WebText& text, float size, std::string_view s, float width)
{
    std::vector<std::string> lines;
    std::string line;
    std::size_t at = 0;
    while (at < s.size()) {
        const auto next = s.find(' ', at);
        const auto word = s.substr(at, next == s.npos ? s.npos : next - at);
        const auto trial = line.empty() ? std::string(word) : line + " " + std::string(word);
        if (!line.empty() && text.width(size, trial) > width) {
            lines.push_back(line);
            line = std::string(word);
        } else {
            line = trial;
        }
        if (next == s.npos) break;
        at = next + 1;
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

using Stats = std::unordered_map<std::string, BuyStats>;
using Armors = std::unordered_map<std::string, BuyArmor>;

// picture(id) gives a HudPicture for a weapon or armor id.
template <class PictureOf>
void draw(ImDrawList& dl, const HudFonts& fonts, float W, float H, const BuyMenuHud& menu, const Stats& stats,
          const Armors& armors, const PictureOf& picture)
{
    using namespace hud_shape;
    const WebText body{&dl, fonts.body}, display{&dl, fonts.display};
    const auto uw = static_cast<unsigned>(W), uh = static_cast<unsigned>(H);
    const auto& lay = buy_menu_layout(uw, uh);
    const auto stage = buy_menu_stage(uw, uh);
    const float k = stage.scale, hair = std::max(1.f, std::round(k));
    const bool wide = lay.wide;
    const auto P = [&](float x, float y) { return ImVec2{std::round(stage.left + x * k), std::round(stage.top + y * k)}; };

    const ImU32 paper = web_rgba(236, 232, 225, 1.f), dim = web_rgba(172, 180, 188, 1.f);
    const ImU32 line = web_rgba(236, 232, 225, .16f);
    const ImU32 coral_text = web_rgba(255, 112, 122, 1.f);
    const ImU32 gold = web_rgba(214, 190, 122, 1.f), navy = web_rgba(15, 25, 35, 1.f);
    const ImU32 ink = web_rgba(23, 32, 43, 1.f), soft = web_rgba(236, 232, 225, .86f); // on gold; small text on lit steel

    // Stage px; y = top of a text box of the given size.
    const auto put = [&](const WebText& t, float size, float x, float y, ImU32 color, std::string_view s, bool bold = false) {
        t.draw(size * k, P(x, y), color, s, 0.f, bold);
    };
    const auto wide_of = [&](const WebText& t, float size, std::string_view s, bool bold = false) {
        return t.width(size * k, s, 0.f, bold) / k;
    };
    const auto put_right = [&](const WebText& t, float size, float right, float y, ImU32 color, std::string_view s, bool bold = false) {
        put(t, size, right - wide_of(t, size, s, bold), y, color, s, bold);
    };
    const auto rule = [&](float x0, float x1, float y, ImU32 color, float thick = 1.f) {
        const auto a = P(x0, y);
        dl.AddRectFilled(a, {P(x1, y).x, a.y + std::max(1.f, std::round(thick * k))}, color);
    };
    const auto icon = [&](std::string_view id, float x, float y, float w, float h, float alpha, float align, ImU32 rgb = IM_COL32_WHITE) {
        const HudPicture p = picture(id);
        hud_shape::picture(dl, p, P(x, y), P(x + w, y + h),
                           (rgb & ~IM_COL32_A_MASK) | (static_cast<ImU32>(alpha * 255.f) << IM_COL32_A_SHIFT), align, p.faces_right);
        if (rgb == IM_COL32_WHITE && p.light != ImTextureID{}) {
            HudPicture light = p;
            light.id = p.light;
            hud_shape::picture(dl, light, P(x, y), P(x + w, y + h), web_rgba(255, 255, 255, .34f * alpha), align, p.faces_right);
        }
    };
    const auto owned = [&](std::string_view id) { return buy_is_gear(id) ? menu.armor == id : menu.weapon == id; };
    const auto original = [&](std::string_view id) {
        return buy_is_gear(id) ? menu.original_armor == id : menu.original_gun == id;
    };
    const auto stats_of = [&](std::string_view id) -> const BuyStats* {
        const auto it = stats.find(std::string(id));
        return it == stats.end() ? nullptr : &it->second;
    };
    const auto armor_of = [&](std::string_view id) -> const BuyArmor* {
        const auto it = armors.find(std::string(id));
        return it == armors.end() ? nullptr : &it->second;
    };

    // The frozen round stays visible as a dark picture behind the menu.
    dl.AddRectFilledMultiColor({0, 0}, {W, H}, web_rgba(12, 20, 29, .93f), web_rgba(12, 20, 29, .93f),
                               web_rgba(8, 13, 20, .97f), web_rgba(8, 13, 20, .97f));

    // Headline, and what you carry right now.
    {
        const float title = wide ? 84.f : 62.f;
        put(display, title, -2.f, lay.title_y - (wide ? 6.f : 4.f), paper, "ARSENAL");
        const float slot_h = wide ? 64.f : 52.f, slot_y = lay.title_y + (wide ? 8.f : 6.f);
        float right = lay.w;
        const auto carried = [&](std::string_view label, std::string_view id, std::string_view none) {
            const auto name = upper(id.empty() ? none : item_name(id));
            const float name_px = wide ? 26.f : 22.f, pic_w = wide ? 96.f : 70.f;
            const float w = std::ceil(std::max(wide_of(display, name_px, name), wide_of(body, 17.f, label)) + pic_w + 44.f);
            const float x = right - w;
            dl.AddRectFilled(P(x, slot_y), P(x + 3.f, slot_y + slot_h), id.empty() ? line : gold);
            const auto a = P(x + 3.f, slot_y), b = P(right, slot_y + slot_h);
            dl.AddRectFilledMultiColor(a, b, web_rgba(236, 232, 225, .10f), web_rgba(236, 232, 225, .02f),
                                       web_rgba(236, 232, 225, .02f), web_rgba(236, 232, 225, .10f));
            if (!id.empty()) icon(id, x + 14.f, slot_y + 9.f, pic_w, slot_h - 18.f, 1.f, .5f);
            const float tx = x + 14.f + pic_w + 14.f;
            put(body, 17.f, tx, slot_y + (wide ? 9.f : 5.f), dim, label);
            put(display, name_px, tx, slot_y + (wide ? 29.f : 23.f), paper, name);
            right = x - 14.f;
        };
        carried("Armor", menu.armor, "None");
        carried("In your hands", menu.weapon.empty() ? std::string_view("melee") : std::string_view(menu.weapon), "");
    }

    // Class names, each on a hairline as wide as its column.
    for (const auto& head : lay.heads) {
        const auto t = upper(head.title);
        put(body, 19.f, head.x, head.y + 4.f, paper, t, true);
        rule(head.x + wide_of(body, 19.f, t, true) + 12.f, head.x + head.w, head.y + 15.f, line);
    }

    for (const auto& tile : lay.tiles) {
        const bool own = owned(tile.id), hover = menu.hovered == tile.id;
        const auto a = P(tile.x, tile.y), b = P(tile.x + tile.w, tile.y + tile.h);
        const float cut = std::round(10.f * k);
        // Lit steel; solid gold only for what you carry.
        if (own) {
            notched_fill(dl, a, b, cut, web_rgba(232, 209, 147, 1.f), web_rgba(184, 148, 74, 1.f), true);
        } else {
            notched_fill(dl, a, b, cut, web_rgba(43, 64, 85, 1.f), web_rgba(24, 38, 53, 1.f), true);
        }
        notched_glow(dl, a, b, cut, {tile.gear ? .78f : .66f, .3f}, {tile.w * k * .63f, tile.h * k * .84f},
                     own ? web_rgba(255, 246, 214, .75f) : web_rgba(198, 220, 240, .26f));
        if (hover && !own) notched_fill(dl, a, b, cut, web_rgba(255, 70, 85, .62f), web_rgba(255, 70, 85, .16f));
        dl.AddRectFilled({a.x + cut, a.y}, {b.x, a.y + hair * 2.f}, web_rgba(236, 232, 225, own ? .5f : .26f));
        if (hover) notched_line(dl, a, b, cut, paper, hair * 2.f);

        const float pad = wide ? 16.f : 12.f, name_px = wide ? 32.f : 26.f;
        const float name_y = tile.y + tile.h - (wide ? 57.f : 51.f), stat_y = tile.y + tile.h - (wide ? 26.f : 25.f);
        const bool tall = tile.h > 100.f;
        const auto name = upper(item_name(tile.id));

        // Price plate in the top right corner.
        const float plate_h = wide ? 26.f : 22.f, price_px = wide ? 19.f : 17.f;
        if (const auto price = buy_price(tile.id); !price.empty()) {
            const float right = tile.x + tile.w, coin = 5.f;
            const float text_x = right - 10.f - wide_of(body, price_px, price, true), coin_x = text_x - 6.f - coin;
            const float left = coin_x - coin - 8.f;
            dl.AddQuadFilled(P(left, tile.y), P(right, tile.y), P(right, tile.y + plate_h), P(left - 8.f, tile.y + plate_h),
                             own ? ink : web_rgba(9, 14, 20, .62f));
            const auto c = P(coin_x, tile.y + plate_h * .5f);
            dl.AddCircle(c, coin * k, IM_COL32_WHITE, 16, hair * 1.25f);
            dl.AddLine({c.x, c.y - 2.f * k}, {c.x, c.y + 2.f * k}, IM_COL32_WHITE, hair * 1.25f);
            put(body, price_px, text_x, tile.y + (plate_h - price_px) * .5f, IM_COL32_WHITE, price, true);
        }

        // The picture keeps right, under the plate and clear of the name; dark on gold.
        {
            const float top = tile.y + plate_h + 4.f, right = tile.x + tile.w - pad + 4.f;
            const float bottom = tile.y + tile.h - (tall ? 12.f : 6.f);
            const float left = tile.gear ? right - (bottom - top)
                                         : std::max(tile.x + tile.w * .4f, tile.x + pad + wide_of(display, name_px, name) + 10.f);
            if (!own) icon(tile.id, left, top + 3.f, right - left, bottom - top, .4f, 1.f, web_rgba(5, 9, 14, 1.f));
            icon(tile.id, left, top, right - left, bottom - top, 1.f, 1.f, own ? web_rgba(66, 62, 58, 1.f) : IM_COL32_WHITE);
        }
        put(display, name_px, tile.x + pad, name_y, own ? ink : IM_COL32_WHITE, name);
        std::string fact;
        if (const auto* s = tile.gear ? nullptr : stats_of(tile.id); s && !s->ranges.empty()) {
            fact = s->pellets > 1 ? std::format("Head {}\xC3\x97{}", std::lround(s->ranges.front()[2]), s->pellets)
                                  : std::format("Head {}", std::lround(s->ranges.front()[2]));
        } else if (const auto* r = tile.gear ? armor_of(tile.id) : nullptr) {
            fact = std::format("{} points, absorbs {}%", number(r->points), std::lround(r->absorb * 100));
        }
        put(body, 17.f, tile.x + pad, stat_y, own ? ink : hover ? paper : soft, fact);

        float chip_x = tile.x + pad;
        const float chip_y = tile.y + 5.f;
        const auto chip = [&](std::string_view label, bool solid) {
            const float cw = std::ceil(wide_of(body, 17.f, label, true)) + 12.f;
            const auto c0 = P(chip_x, chip_y), c1 = P(chip_x + cw, chip_y + 19.f);
            dl.AddRectFilled(c0, c1, solid ? ink : web_rgba(12, 20, 29, .85f));
            if (!solid) dl.AddRect(c0, c1, web_rgba(236, 232, 225, .5f), 0.f, 0, hair);
            put(body, 17.f, chip_x + 6.f, chip_y + 1.f, solid ? IM_COL32_WHITE : paper, label, true);
            chip_x += cw + 5.f;
        };
        if (own) chip(tile.gear ? "Equipped" : "In use", true);
        if (original(tile.id)) chip("Default", false);
    }

    // Details: the tile under the cursor, else the gun in use (else Vandal).
    const std::string shown = !menu.hovered.empty() ? menu.hovered : stats.contains(menu.weapon) ? menu.weapon : "vandal";
    const bool gear = buy_is_gear(shown), now = owned(shown);
    {
        const float x0 = lay.detail_x, y0 = lay.detail_y, w = lay.detail_w, h = lay.detail_h;
        const auto a = P(x0, y0), b = P(x0 + w, y0 + h);
        const float cut = std::round(22.f * k);
        notched_fill(dl, a, b, cut, web_rgba(34, 53, 74, 1.f), web_rgba(19, 31, 44, 1.f), true);
        notched_glow(dl, a, b, cut, {.5f, .24f}, {w * k * .6f, h * k * .26f}, web_rgba(198, 220, 240, .24f));
        notched_line(dl, a, b, cut, now ? gold : line, hair);
        const float pad = wide ? 24.f : 18.f, x = x0 + pad, right = x0 + w - pad, inner = w - 2 * pad;
        float y = y0 + (wide ? 22.f : 16.f);
        put(body, 19.f, x, y, now ? gold : coral_text, now ? (gear ? "Equipped" : "In use")
                                                          : gear ? std::string_view("Armor") : buy_category(shown), true);
        y += 22.f;
        float name_px = wide ? 72.f : 52.f;
        const auto name = upper(item_name(shown));
        if (const float nw = wide_of(display, name_px, name); nw > inner) name_px *= inner / nw;
        put(display, name_px, x - 2.f, y, IM_COL32_WHITE, name);
        y += wide ? 78.f : 56.f;
        const float pic_h = wide ? 140.f : 108.f;
        icon(shown, x, y + 5.f, inner, pic_h, .4f, .5f, web_rgba(5, 9, 14, 1.f));
        icon(shown, x, y, inner, pic_h, 1.f, .5f);
        y += pic_h + (wide ? 20.f : 14.f);

        // Value rows. `mine` = the same value of what you carry, as a gold mark on the bar.
        const float row_px = 19.f, value_px = wide ? 28.f : 24.f, step = wide ? 50.f : 42.f;
        const auto bar = [&](std::string_view label, std::string_view value, double fill, std::optional<double> mine) {
            put(body, row_px, x, y + (value_px - row_px) * .75f, soft, label);
            put_right(display, value_px, right, y, paper, value);
            const float by = y + value_px + 5.f, bh = 4.f;
            const auto at = [&](double f) { return x + inner * static_cast<float>(std::clamp(f, 0., 1.)); };
            dl.AddRectFilled(P(x, by), P(right, by + bh), web_rgba(236, 232, 225, .13f));
            dl.AddRectFilled(P(x, by), P(at(fill), by + bh), paper);
            if (mine) {
                const auto m = P(at(*mine), by);
                dl.AddRectFilled({m.x - hair * 2.f, m.y - 3.f * k}, {m.x + hair * 2.f, m.y + (bh + 3.f) * k}, navy);
                dl.AddRectFilled({m.x - hair, m.y - 3.f * k}, {m.x + hair, m.y + (bh + 3.f) * k}, gold);
            }
            y += step;
        };
        const auto note = [&](const std::string& s, ImU32 color) {
            for (const auto& l : wrap(body, 18.f * k, s, inner * k)) {
                put(body, 18.f, x, y, color, l);
                y += 21.f;
            }
        };
        const std::string carried = gear ? menu.armor : menu.weapon;
        const bool compare = !now && !carried.empty();
        if (gear) {
            const auto* r = armor_of(shown);
            const auto* own = compare ? armor_of(carried) : nullptr;
            if (r) {
                bar("Armor", std::format("{} points", number(r->points)), r->points / 50., own ? std::optional(own->points / 50.) : std::nullopt);
                bar("Damage absorbed", std::format("{}%", std::lround(r->absorb * 100)), r->absorb, own ? std::optional(own->absorb) : std::nullopt);
                y += 2.f;
                note(r->pool > 0
                    ? std::format("Armor takes damage first; 3 s after leaving combat it refills from a {}-point regeneration pool.",
                                  number(r->pool))
                    : std::format("Armor absorbs {}% of each hit and breaks after absorbing {} points.",
                                  std::lround(r->absorb * 100), number(r->points)), soft);
                y += 8.f;
            }
            if (own) note(std::format("Gold mark: {}, equipped now", item_name(carried)), gold);
        } else if (const auto* g = stats_of(shown)) {
            const auto* own = compare ? stats_of(carried) : nullptr;
            const auto body_of = [](const BuyStats& s) { return (s.ranges.empty() ? 0. : s.ranges.front()[3]) * s.pellets; };
            const auto mine = [&](double v) { return own ? std::optional(v) : std::nullopt; };
            // $p maxima: rate 16, body 150, magazine 50, run 5.74. Reload: a longer bar is a longer wait.
            bar("Fire rate", std::format("{} rounds/s", number(g->rate)), g->rate / 16., mine(own ? own->rate / 16. : 0.));
            bar("Body damage", g->pellets > 1 ? std::format("{}\xC3\x97{}", std::lround(body_of(*g) / g->pellets), g->pellets)
                                              : std::format("{}", std::lround(body_of(*g))),
                body_of(*g) / 150., mine(own ? body_of(*own) / 150. : 0.));
            bar("Magazine", std::format("{} rounds", g->magazine), g->magazine / 50., mine(own ? own->magazine / 50. : 0.));
            bar("Run speed", std::format("{:.2f} m/s", g->run), g->run / 5.74, mine(own ? own->run / 5.74 : 0.));
            bar("Reload", std::format("{} s", number(g->reload)), g->reload / 5., mine(own ? own->reload / 5. : 0.));
            y += 4.f;
            // Damage by distance and hit zone.
            const std::array<float, 4> col{0.f, inner * .56f, inner * .79f, inner};
            const auto cell = [&](int c, const WebText& t, float size, float cy, ImU32 color, std::string_view s) {
                if (c == 0) put(t, size, x, cy, color, s);
                else put_right(t, size, x + col[static_cast<std::size_t>(c)], cy, color, s);
            };
            cell(0, body, 17.f, y, soft, g->pellets > 1 ? "Damage per pellet" : "Damage at");
            cell(1, body, 17.f, y, coral_text, "Head");
            cell(2, body, 17.f, y, soft, "Body");
            cell(3, body, 17.f, y, soft, "Legs");
            y += 21.f;
            for (const auto& r : g->ranges) {
                rule(x, right, y, line);
                y += wide ? 5.f : 4.f;
                const float v = wide ? 24.f : 21.f;
                cell(0, body, 18.f, y + (v - 18.f) * .6f, paper, std::format("{}\xE2\x80\x93{} m", number(r[0]), number(r[1])));
                cell(1, display, v, y, coral_text, std::format("{}", std::lround(r[2])));
                cell(2, display, v, y, paper, std::format("{}", std::lround(r[3])));
                cell(3, display, v, y, soft, std::format("{}", std::lround(r[4])));
                y += v + (wide ? 4.f : 3.f);
            }
            y += 6.f;
            if (own) note(std::format("Gold mark: {}, in use now", item_name(carried)), gold);
        }
        // What a click does, pinned to the panel's foot.
        const float fy = y0 + h - (wide ? 46.f : 40.f);
        rule(x, right, fy, line);
        put(body, 18.f, x, fy + (wide ? 12.f : 10.f), now ? gold : paper,
            now ? (gear ? "Already equipped" : "Using this one") : gear ? "Click a slot to equip" : "Click a slot to switch", now);
    }

    // Foot: what clicking does and the keys, or why a buy was refused.
    {
        const float px = 18.f, y = lay.foot_y;
        if (!menu.notice.empty()) {
            const float w = wide_of(body, 19.f, menu.notice, true);
            dl.AddRectFilled(P(0, y - 6.f), P(w + 32.f, y + 22.f), web_rgba(180, 34, 50, 1.f));
            put(body, 19.f, 16.f, y - 1.f, IM_COL32_WHITE, menu.notice, true);
        } else {
            put(body, px, 0, y, dim, "Clicking a gun equips it and resumes play; buying armor keeps the menu open");
        }
        float x = P(lay.w, 0).x;
        const float cy = P(0, y + px * .5f + 1.f).y;
        const auto action = [&](std::string_view key, std::string_view what) {
            x -= body.width(px * k, what);
            body.draw(px * k, {x, cy - px * k * .5f}, paper, what);
            x -= key_cap(body, 0, 0, px * k, key, true) + 8.f * k;
            key_cap(body, x, cy, px * k, key);
            x -= 24.f * k;
        };
        action("Esc", "Back to pause");
        action(menu.key_label, "Close");
    }
}

} // namespace buy_menu
} // namespace aimval
