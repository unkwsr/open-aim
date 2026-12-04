#include "kayo_tints.hpp"

#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"

#include <algorithm>
#include <stdexcept>

namespace av::agents {
namespace {

std::array<float, 3> read_rgb(const nlohmann::json& entry, std::string_view key)
{
    const auto arr = entry.at(key).get<std::array<float, 3>>();
    return arr;
}

}

bool EnemyHighlightOption::is_yellow() const noexcept
{
    return index == 2 || index == 3;
}

EnemyOutline EnemyHighlightOption::outline(bool yellow_hdr) const noexcept
{
    if (yellow_hdr && is_yellow()) {
        return {source_linear, highlight_gain, true};
    }
    return {highlight_linear, 1.f, false};
}

const KayoTeamTint* KayoTintTable::find_team(int index) const noexcept
{
    const auto it = std::ranges::find(teams, index, &KayoTeamTint::index);
    return it == teams.end() ? nullptr : &*it;
}

const KayoTeamTint* KayoTintTable::find_team(std::string_view id) const noexcept
{
    const auto it = std::ranges::find(teams, id, &KayoTeamTint::id);
    return it == teams.end() ? nullptr : &*it;
}

const EnemyHighlightOption* KayoTintTable::find_highlight(int index) const noexcept
{
    const auto it = std::ranges::find(highlights, index, &EnemyHighlightOption::index);
    return it == highlights.end() ? nullptr : &*it;
}

std::optional<std::filesystem::path> find_kayo_tints_file(const std::filesystem::path& start)
{
    namespace fs = std::filesystem;
    const fs::path relative = fs::path("data") / "render" / "kayo-tints.json";
    for (auto dir = start; !dir.empty(); dir = dir.parent_path()) {
        const auto direct = dir / relative;
        if (fs::is_regular_file(direct)) {
            return direct;
        }
        if (const auto layered = FileLayers::from_content(dir).resolve(relative)) {
            return layered;
        }
        if (dir == dir.root_path()) {
            break;
        }
    }
    return std::nullopt;
}

KayoTintTable load_kayo_tints(const std::filesystem::path& root)
{
    const auto file = find_kayo_tints_file(root);
    if (!file) {
        throw std::runtime_error("Missing data/render/kayo-tints.json");
    }
    const auto doc = read_json(*file);
    KayoTintTable table;
    table.source_dataset = doc.at("sourceDataSet").get<std::string>();
    for (const auto& entry : doc.at("teams")) {
        KayoTeamTint team;
        team.index = entry.at("index").get<int>();
        team.team_key = entry.at("teamKey").get<std::string>();
        team.id = entry.at("id").get<std::string>();
        team.name = entry.at("name").get<std::string>();
        team.faction = entry.at("faction").get<std::string>();
        team.tint_1p = read_rgb(entry, "tint1p");
        team.hex_1p = entry.at("hex1p").get<std::string>();
        team.source_1p = entry.at("source1p").get<std::string>();
        team.tint_3p = read_rgb(entry, "tint3p");
        team.hex_3p = entry.at("hex3p").get<std::string>();
        team.source_3p = entry.at("source3p").get<std::string>();
        table.teams.push_back(std::move(team));
    }
    for (const auto& entry : doc.at("enemyHighlights")) {
        EnemyHighlightOption option;
        option.index = entry.at("index").get<int>();
        option.id = entry.at("id").get<std::string>();
        option.label = entry.at("label").get<std::string>();
        option.source_linear = read_rgb(entry, entry.contains("sourceLinear") ? "sourceLinear" : "linear");
        const auto default_highlight = option.is_yellow()
            ? std::array{1.f, .838799f, .00091f} : option.source_linear;
        option.highlight_linear = entry.value("highlightLinear", default_highlight);
        option.highlight_gain = entry.value("highlightGain", option.is_yellow() ? 6.f : 1.f);
        option.hex = entry.at("hex").get<std::string>();
        option.source = entry.at("source").get<std::string>();
        table.highlights.push_back(std::move(option));
    }
    if (table.teams.size() != 8) {
        throw std::runtime_error("Expected 8 KAY/O Vulcan teams in kayo-tints.json");
    }
    if (table.highlights.size() != 4) {
        throw std::runtime_error("Expected 4 enemy highlight options in kayo-tints.json");
    }
    return table;
}

}
