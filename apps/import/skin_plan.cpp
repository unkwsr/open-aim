#include "skin_plan.hpp"

#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"

#include <exception>
#include <iostream>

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

std::string string_field(const nlohmann::json& object, const char* key, bool& valid)
{
    const auto entry = object.find(key);
    if (entry == object.end()) {
        return {};
    }
    if (!entry->is_string()) {
        valid = false;
        return {};
    }
    return entry->get<std::string>();
}

void log_skip(std::string_view entry, std::string_view reason)
{
    std::cerr << "Skipping skin registry entry " << entry << ": " << reason << '\n';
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

    nlohmann::json doc;
    try {
        doc = av::read_json(registry_path);
    } catch (const std::exception& error) {
        std::cerr << "Skipping skin registry " << registry_path.string() << ": "
                  << error.what() << '\n';
        return plan;
    }
    if (!doc.contains("skins") || !doc["skins"].is_array()) {
        std::cerr << "Skipping skin registry " << registry_path.string()
                  << ": missing skins array\n";
        return plan;
    }

    const auto layers = av::FileLayers::from_content(data_root);
    std::size_t entry_index = 0;
    for (const auto& entry : doc["skins"]) {
        const auto entry_label = "skins[" + std::to_string(entry_index++) + "]";
        if (!entry.is_object() || !entry.contains("variants") || !entry["variants"].is_array()) {
            log_skip(entry_label, "missing variants array");
            continue;
        }

        bool fields_valid = true;
        const auto family = string_field(entry, "family", fields_valid);
        const auto weapon = string_field(entry, "weapon", fields_valid);
        const auto name = string_field(entry, "name", fields_valid);
        if (!fields_valid || family.empty() || weapon.empty()) {
            log_skip(entry_label, "invalid family, weapon or name");
            continue;
        }

        SkinFamilyPlan family_plan;
        family_plan.family = family;
        family_plan.weapon = weapon;
        family_plan.name = name;

        std::size_t variant_index = 0;
        for (const auto& variant : entry["variants"]) {
            const auto variant_label =
                entry_label + ".variants[" + std::to_string(variant_index++) + "]";
            if (!variant.is_object()) {
                log_skip(variant_label, "not an object");
                continue;
            }
            bool id_valid = true;
            const auto id = string_field(variant, "id", id_valid);
            if (!id_valid || !valid_id(id)) {
                log_skip(variant_label, "invalid id");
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
