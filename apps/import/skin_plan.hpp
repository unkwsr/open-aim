#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace av::import {

struct SkinVariantPlan {
    std::string id;
    std::string family;
    std::string weapon;
    bool pack_exists = false;
    bool sources_available = false;
};

struct SkinFamilyPlan {
    std::string family;
    std::string weapon;
    std::string name;
    std::vector<SkinVariantPlan> variants;
};

struct SkinImportPlan {
    std::vector<SkinFamilyPlan> families;
    std::size_t ready_variants = 0;
    std::size_t buildable_variants = 0;
    std::size_t missing_source_variants = 0;
};

[[nodiscard]] SkinImportPlan plan_registry_skins(const std::filesystem::path& data_root,
                                                 const std::filesystem::path& pack_root);

} // namespace av::import
