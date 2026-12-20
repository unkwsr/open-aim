#include "skin_plan.hpp"

#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"
#include "av_pack_ffi.h"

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

struct PlanGuard {
    AvPack pack{};
    ~PlanGuard() { av_pack_free(&pack); }
};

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

    PlanGuard guard;
    AvError err{};
    if (!av_skin_plan_validate(reinterpret_cast<const std::uint8_t*>(raw.data()), raw.size(),
                               &guard.pack, &err)) {
        const std::string msg = err.message ? err.message : "unknown error";
        av_error_free(&err);
        std::cerr << "Skipping skin registry " << registry_path.string() << ": " << msg << '\n';
        return plan;
    }

    if (guard.pack.blob_count == 0 || !guard.pack.blobs[0].data) {
        return plan;
    }

    const std::string_view validated_json(
        reinterpret_cast<const char*>(guard.pack.blobs[0].data),
        guard.pack.blobs[0].data_len);
    const auto doc = nlohmann::json::parse(validated_json);
    const auto layers = av::FileLayers::from_content(data_root);

    for (const auto& entry : doc["families"]) {
        SkinFamilyPlan family_plan;
        family_plan.family = entry["family"].get<std::string>();
        family_plan.weapon = entry["weapon"].get<std::string>();
        family_plan.name = entry["name"].get<std::string>();

        for (const auto& id_val : entry["variants"]) {
            const auto id = id_val.get<std::string>();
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
