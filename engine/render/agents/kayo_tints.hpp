#pragma once

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace av::agents {

struct KayoTeamTint {
    int index{};
    std::string team_key;
    std::string id;
    std::string name;
    std::string faction;
    std::array<float, 3> tint_1p{};
    std::string hex_1p;
    std::string source_1p;
    std::array<float, 3> tint_3p{};
    std::string hex_3p;
    std::string source_3p;
};

struct EnemyHighlightOption {
    int index{};
    std::string id;
    std::string label;
    std::array<float, 3> linear{};
    std::string hex;
    std::string source;
};

struct KayoTintTable {
    std::string source_dataset;
    std::vector<KayoTeamTint> teams;
    std::vector<EnemyHighlightOption> highlights;

    [[nodiscard]] const KayoTeamTint* find_team(int index) const noexcept;
    [[nodiscard]] const KayoTeamTint* find_team(std::string_view id) const noexcept;
    [[nodiscard]] const EnemyHighlightOption* find_highlight(int index) const noexcept;
};

[[nodiscard]] std::optional<std::filesystem::path> find_kayo_tints_file(
    const std::filesystem::path& start);
[[nodiscard]] KayoTintTable load_kayo_tints(const std::filesystem::path& root);

}
