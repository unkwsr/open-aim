#pragma once
// buy-menu-v2: where the buy menu's pieces are, in stage px. The drawing (buy_menu.hpp) and the click test
// (buy_menu_hit) both read it from here. No ImGui and no D3D, so the tests can run it.
//
// Two stages: the wide one is laid out for 1920x1080, the narrow one for 1280x960 (4:3 and 5:4), where the wide one
// would shrink its text below reading size.

#include <algorithm>
#include <array>
#include <string_view>
#include <vector>

namespace aimval {

struct BuyMenuTile {
    std::string_view id;
    bool gear{};
    float x{}, y{}, w{}, h{}; // Stage px.
};

struct BuyMenuStage {
    float left{}, top{}, scale{1.f}; // Screen px of the stage's top-left corner and its scale.
};

struct BuyMenuHead {
    std::string_view title;
    float x{}, y{}, w{}; // y = top of a 24 px line
};

struct BuyMenuLayout {
    bool wide{};
    float w{}, h{};               // Stage size.
    float screen_w{}, screen_h{}; // The screen it was laid out for.
    float title_y{}, foot_y{};
    std::vector<BuyMenuHead> heads;
    std::vector<BuyMenuTile> tiles;
    float detail_x{}, detail_y{}, detail_w{}, detail_h{};
};

struct BuyGroup {
    std::string_view title;
    std::vector<std::string_view> items;
};

// Dc2Dm9E6.js zi: groups and order. One list per column of weapons, then the armor row.
[[nodiscard]] inline const std::array<std::vector<BuyGroup>, 5>& buy_columns()
{
    static const std::array<std::vector<BuyGroup>, 5> columns{{
        {{"Sidearms", {"classic", "shorty", "frenzy", "ghost", "bandit", "sheriff", "headhunter"}}},
        {{"SMGs", {"stinger", "spectre"}}, {"Shotguns", {"bucky", "judge"}}},
        {{"Rifles", {"bulldog", "guardian", "warden", "phantom", "vandal"}}},
        {{"Snipers", {"marshal", "outlaw", "operator", "tourdeforce"}}, {"Machine guns", {"ares", "odin"}}},
        {{"Armor", {"light", "regen", "heavy"}}},
    }};
    return columns;
}

[[nodiscard]] constexpr bool buy_is_gear(std::string_view id)
{
    return id == "light" || id == "regen" || id == "heavy";
}

[[nodiscard]] inline std::string_view buy_category(std::string_view id)
{
    for (const auto& column : buy_columns())
        for (const auto& group : column)
            if (std::ranges::find(group.items, id) != group.items.end()) return group.title;
    return "Rifles";
}

// VALORANT's prices, as on the tiles. Only shown: buying is free here.
[[nodiscard]] inline std::string_view buy_price(std::string_view id)
{
    struct Price {
        std::string_view id, text;
    };
    static constexpr std::array<Price, 25> prices{{
        {"classic", "Free"}, {"shorty", "150"}, {"frenzy", "450"}, {"ghost", "500"}, {"bandit", "600"},
        {"sheriff", "800"}, {"headhunter", "600"}, {"stinger", "1,100"}, {"spectre", "1,600"}, {"bucky", "850"},
        {"judge", "1,850"}, {"bulldog", "2,050"}, {"guardian", "2,250"}, {"warden", "1,100"}, {"phantom", "2,900"},
        {"vandal", "2,900"}, {"marshal", "950"}, {"outlaw", "2,400"}, {"operator", "4,700"}, {"tourdeforce", "2,000"},
        {"ares", "1,600"}, {"odin", "3,200"}, {"light", "400"}, {"regen", "650"}, {"heavy", "1,000"}}};
    const auto it = std::ranges::find(prices, id, &Price::id);
    return it == prices.end() ? std::string_view{} : it->text;
}

[[nodiscard]] inline BuyMenuLayout make_buy_menu_layout(bool wide)
{
    BuyMenuLayout l;
    l.wide = wide;
    std::array<float, 4> widths;
    float gap, row_gap, top, bottom, armor_h, head_h;
    if (wide) {
        l.w = 1760, l.h = 940, l.screen_w = 1920, l.screen_h = 1080;
        widths = {270, 320, 350, 328};
        gap = 20, row_gap = 8, top = 142, bottom = 742, armor_h = 104, head_h = 34;
        l.detail_x = 1364, l.detail_w = 396;
        l.foot_y = 922;
    } else {
        l.w = 1212, l.h = 884, l.screen_w = 1280, l.screen_h = 960;
        widths = {196, 214, 236, 206};
        gap = 12, row_gap = 6, top = 116, bottom = 696, armor_h = 88, head_h = 32;
        l.detail_x = 904, l.detail_w = 308;
        l.foot_y = 866;
    }
    float x = 0;
    for (std::size_t c = 0; c < widths.size(); ++c) {
        const auto& groups = buy_columns()[c];
        std::size_t count = 0;
        for (const auto& g : groups) count += g.items.size();
        // Every tile of a column is the same height, whichever of its two groups it is in.
        const float between = head_h + 10.f;
        const float h = (bottom - top - between * static_cast<float>(groups.size() - 1) -
                         row_gap * static_cast<float>(count - groups.size())) / static_cast<float>(count);
        float y = top;
        for (std::size_t g = 0; g < groups.size(); ++g) {
            if (g) y += between - row_gap;
            l.heads.push_back({groups[g].title, x, y - head_h, widths[c]});
            for (const auto id : groups[g].items) {
                l.tiles.push_back({id, false, x, y, widths[c], h});
                y += h + row_gap;
            }
        }
        x += widths[c] + gap;
    }
    const float row_w = x - gap;
    const float armor_y = bottom + 12.f + head_h;
    const auto& armor = buy_columns()[4][0];
    const float n = static_cast<float>(armor.items.size()), armor_w = (row_w - gap * (n - 1)) / n;
    l.heads.push_back({armor.title, 0, armor_y - head_h, row_w});
    for (std::size_t i = 0; i < armor.items.size(); ++i)
        l.tiles.push_back({armor.items[i], true, static_cast<float>(i) * (armor_w + gap), armor_y, armor_w, armor_h});
    l.heads.push_back({"Details", l.detail_x, top - head_h, l.detail_w});
    l.detail_y = top;
    l.detail_h = armor_y + armor_h - top;
    return l;
}

[[nodiscard]] inline const BuyMenuLayout& buy_menu_layout(unsigned width, unsigned height)
{
    static const BuyMenuLayout wide = make_buy_menu_layout(true), narrow = make_buy_menu_layout(false);
    return static_cast<float>(width) >= static_cast<float>(height) * 1.5f ? wide : narrow;
}

[[nodiscard]] inline BuyMenuStage buy_menu_stage(unsigned width, unsigned height)
{
    const auto& l = buy_menu_layout(width, height);
    const float W = static_cast<float>(width), H = static_cast<float>(height);
    const float fit = std::min(W / l.screen_w, H / l.screen_h);
    const float scale = fit > 0.f ? fit : 1.f;
    return {(W - l.w * scale) * .5f, (H - l.h * scale) * .5f, scale};
}

// The items for sale; the ids are the same in both layouts.
[[nodiscard]] inline const std::vector<BuyMenuTile>& buy_menu_tiles()
{
    return buy_menu_layout(1920, 1080).tiles;
}

// Tile id under a client-area point, empty when none.
[[nodiscard]] inline std::string_view buy_menu_hit(unsigned width, unsigned height, float x, float y)
{
    const auto stage = buy_menu_stage(width, height);
    const float sx = (x - stage.left) / stage.scale, sy = (y - stage.top) / stage.scale;
    for (const auto& tile : buy_menu_layout(width, height).tiles) {
        if (sx >= tile.x && sx < tile.x + tile.w && sy >= tile.y && sy < tile.y + tile.h) return tile.id;
    }
    return {};
}

} // namespace aimval
