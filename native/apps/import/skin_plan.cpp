#include "skin_plan.hpp"

#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace av::import {
namespace fs = std::filesystem;

namespace {

bool has_viewmodel_sources(const av::FileLayers& layers, const std::string& id)
{
    const auto base = fs::path("aim-viewmodel") / id;
    auto json_path = base;
    json_path += ".json";
    auto bin_path = base;
    bin_path += ".bin";
    return layers.resolve(json_path).has_value() && layers.resolve(bin_path).has_value();
}

} // namespace

bool valid_id(std::string_view id)
{
    return !id.empty() && id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_") ==
                              std::string_view::npos;
}

SkinImportPlan plan_registry_skins(const fs::path& data_root, const fs::path& pack_root)
{
    SkinImportPlan plan;
    std::error_code ec;
    const auto registry_path = data_root / "data" / "skins" / "registry.json";
    if (!fs::is_regular_file(registry_path, ec)) {
        return plan;
    }

    std::ifstream input(registry_path, std::ios::binary);
    if (!input) {
        std::cerr << "Skipping skin registry " << registry_path.string()
                  << ": cannot open file\n";
        return plan;
    }
    const std::string raw((std::istreambuf_iterator<char>(input)),
                          std::istreambuf_iterator<char>());

    nlohmann::json doc;
    try {
        doc = nlohmann::json::parse(raw);
    } catch (const std::exception& e) {
        std::cerr << "Skipping skin registry " << registry_path.string()
                  << ": invalid skin registry json: " << e.what() << '\n';
        return plan;
    }

    if (!doc.is_object() || !doc.contains("skins") || !doc["skins"].is_array()) {
        std::cerr << "Skipping skin registry " << registry_path.string()
                  << ": missing skins array\n";
        return plan;
    }

    const auto layers = av::FileLayers::from_content(data_root);
    const auto& skins = doc["skins"];

    for (std::size_t entry_idx = 0; entry_idx < skins.size(); ++entry_idx) {
        const auto& entry = skins[entry_idx];
        if (!entry.is_object() ||
            !entry.contains("family") || !entry["family"].is_string() ||
            !entry.contains("weapon") || !entry["weapon"].is_string() ||
            !entry.contains("variants") || !entry["variants"].is_array() ||
            (entry.contains("name") && !entry["name"].is_null() && !entry["name"].is_string())) {
            std::cerr << "Skipping skin registry entry skins[" << entry_idx
                      << "]: invalid family, weapon, name or variants\n";
            continue;
        }

        const auto family = entry["family"].get<std::string>();
        const auto weapon = entry["weapon"].get<std::string>();
        if (family.empty() || weapon.empty()) {
            std::cerr << "Skipping skin registry entry skins[" << entry_idx
                      << "]: invalid family, weapon or name\n";
            continue;
        }

        const auto name = (entry.contains("name") && entry["name"].is_string())
            ? entry["name"].get<std::string>()
            : std::string{};

        SkinFamilyPlan family_plan;
        family_plan.family = family;
        family_plan.weapon = weapon;
        family_plan.name = name;

        const auto& variants = entry["variants"];
        for (std::size_t var_idx = 0; var_idx < variants.size(); ++var_idx) {
            const auto& var_val = variants[var_idx];
            if (!var_val.is_object() || !var_val.contains("id") || !var_val["id"].is_string()) {
                std::cerr << "Skipping skin registry entry skins[" << entry_idx
                          << "].variants[" << var_idx << "]: invalid id\n";
                continue;
            }
            const auto id = var_val["id"].get<std::string>();
            if (!valid_id(id)) {
                std::cerr << "Skipping skin registry entry skins[" << entry_idx
                          << "].variants[" << var_idx << "]: invalid id\n";
                continue;
            }
            const bool pack_exists =
                fs::is_regular_file(pack_root / "viewmodels" / (id + ".pack"), ec);
            const bool sources_available = has_viewmodel_sources(layers, id);
            if (pack_exists) {
                ++plan.ready_variants;
            } else if (sources_available) {
                ++plan.buildable_variants;
            } else {
                ++plan.missing_source_variants;
            }
            family_plan.variants.push_back(SkinVariantPlan{
                id,
                family_plan.family,
                family_plan.weapon,
                pack_exists,
                sources_available,
            });
        }

        if (!family_plan.variants.empty()) {
            plan.families.push_back(std::move(family_plan));
        }
    }

    return plan;
}

} // namespace av::import
