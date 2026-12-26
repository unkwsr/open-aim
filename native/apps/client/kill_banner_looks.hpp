#pragma once

#include "kill_banner_umg.hpp"

#include "av/core/json.hpp"
#include "av/core/kill_stage.hpp"
#include "av/core/skin_levels.hpp"

#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aimval::kill_banner_looks {

// Which kill banner family a skin uses and how many looks that family has. The banner and the
// kill sound both ask here, so they always count the same way.
struct Table {
    std::string fallback{"default"};
    std::vector<std::pair<std::string, std::string>> variants; // skin id -> family
    std::vector<std::pair<std::string, std::string>> skins;    // skin family prefix -> family
    nlohmann::json game; // killbanner-families.json

    // level-looks-v1: a lower look keeps its skin's banner; skin-levels-v1: below the kill
    // banner's level the standard one shows.
    [[nodiscard]] std::string family(std::string_view skin) const
    {
        skin = av::skin_levels::owner(skin);
        if (!av::skin_levels::locked(skin, av::skin_levels::Part::banner)) {
            for (const auto& [id, banner] : variants) {
                if (skin == id) {
                    return banner;
                }
            }
            for (const auto& [prefix, banner] : skins) {
                if (skin == prefix || (skin.size() > prefix.size() && skin.starts_with(prefix) &&
                                       skin[prefix.size()] == '-')) {
                    return banner;
                }
            }
        }
        return fallback;
    }

    [[nodiscard]] unsigned looks(std::string_view family_id) const
    {
        const auto found = kill_banner_umg::family_from(game, family_id);
        return found ? found->looks : av::kill_stage_count;
    }

    [[nodiscard]] unsigned look(std::string_view skin, std::uint64_t kill) const
    {
        return av::kill_look(kill, looks(family(skin)));
    }
};

inline void add_skins(Table& table, const nlohmann::json& banners)
{
    table.fallback = banners.value("defaultFamily", table.fallback);
    if (const auto it = banners.find("skins"); it != banners.end() && it->is_object()) {
        for (const auto& [id, banner] : it->items()) {
            if (banner.is_string() && !id.empty()) {
                table.variants.emplace_back(id, banner.get<std::string>());
            }
        }
    }
}

inline void add_registry(Table& table, const nlohmann::json& registry)
{
    for (const auto& entry : registry.value("skins", nlohmann::json::array())) {
        const auto family = entry.value("family", std::string{});
        const auto banner = entry.value("killBanner", std::string{});
        if (!family.empty() && !banner.empty()) {
            table.skins.emplace_back(family, banner);
        }
        for (const auto& variant : entry.value("variants", nlohmann::json::array())) {
            const auto id = variant.value("id", std::string{});
            const auto own = variant.value("killBanner", std::string{});
            if (!id.empty() && !own.empty()) {
                table.variants.emplace_back(id, own);
            }
        }
    }
}

// A file that is missing or broken leaves its part empty: every skin then counts to five.
[[nodiscard]] inline Table load(const std::filesystem::path& root)
{
    Table table;
    const auto read = [&](const char* name) {
        std::error_code error;
        const auto path = root / name;
        try {
            if (std::filesystem::is_regular_file(path, error)) {
                return av::read_json(path);
            }
        } catch (const std::exception&) {
        }
        return nlohmann::json(nlohmann::json::object());
    };
    add_skins(table, read("data/ui/killbanner.json"));
    add_skins(table, read("data/ui/killbanner-game.json"));
    add_registry(table, read("data/skins/registry.json"));
    table.game = read("data/ui/killbanner-families.json");
    return table;
}

} // namespace aimval::kill_banner_looks
