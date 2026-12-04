#include "skin_plan.hpp"

#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"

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

SkinImportPlan plan_registry_skins(const fs::path& data_root, const fs::path& pack_root)
{
    SkinImportPlan plan;
    std::error_code ec;
    const auto registry_path = data_root / "data" / "skins" / "registry.json";
    if (!fs::is_regular_file(registry_path, ec)) {
        return plan;
    }

    const auto doc = av::read_json(registry_path);
    if (!doc.contains("skins") || !doc["skins"].is_array()) {
        return plan;
    }

    const auto layers = av::FileLayers::from_content(data_root);
    for (const auto& entry : doc["skins"]) {
        if (!entry.is_object() || !entry.contains("variants") || !entry["variants"].is_array()) {
            continue;
        }
        SkinFamilyPlan family_plan;
        family_plan.family = entry.value("family", "");
        family_plan.weapon = entry.value("weapon", "");
        family_plan.name = entry.value("name", "");
        if (family_plan.family.empty() || family_plan.weapon.empty()) {
            continue;
        }

        for (const auto& variant : entry["variants"]) {
            if (!variant.is_object()) {
                continue;
            }
            const auto id = variant.value("id", "");
            if (id.empty()) {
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
