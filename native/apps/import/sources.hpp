#pragma once

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "av/core/file_layers.hpp"

#include <optional>
#include <set>

namespace av::import {

struct ImportFile {
    assets::SourceFile source;
    std::string name;
    std::optional<assets::ImageUsage> usage;
    std::uint32_t width{};
    std::uint32_t height{};
};

struct Inputs {
    std::optional<assets::SourceFile> glb;
    std::vector<ImportFile> files;
    std::vector<assets::PackedBlob> generated;
    std::vector<assets::SourceFile> dependencies;
    std::optional<assets::SourceFile> map_visual;
    std::vector<ImportFile> map_visual_textures;
    // baked-map-ao-v1 (xBambooz/aimval 7f6bb0de..b8ffa8e4): map packs bake an AO + sun
    // visibility atlas into the pack from the map render geometry.
    bool map_ao{};

    [[nodiscard]] std::uint64_t key() const;
    [[nodiscard]] assets::Pack build(std::uint64_t source_key) const;
    [[nodiscard]] assets::SceneCounts expected_scene_counts() const;
};

class Sources {
public:
    explicit Sources(const std::filesystem::path& repo);

    [[nodiscard]] Inputs map(const std::string& id) const;
    [[nodiscard]] Inputs viewmodel(const std::string& id) const;
    [[nodiscard]] std::set<std::string> viewmodels() const;
    [[nodiscard]] Inputs agent(const std::string& id) const;
    [[nodiscard]] std::set<std::string> agents() const;
    // Third-person weapon mesh and materials staged by a local skin import. Textures may live
    // beside the descriptor or in aim-viewmodel, so a skin pack never duplicates them.
    [[nodiscard]] Inputs skin3p(const std::string& id) const;
    [[nodiscard]] bool has_skin3p(const std::string& id) const;
    // skin-finishers-v1: aim-finishers/<id>.json, .bin and pictures.
    [[nodiscard]] std::set<std::string> finishers() const;
    [[nodiscard]] Inputs finisher(const std::string& id) const;
    // Local-only extracted mesh staging: tools/agents/import-kayo-rig.cjs writes these blobs.
    [[nodiscard]] Inputs staged_agent(const std::filesystem::path& folder) const;
    // Only the effect files of one skin: <id>.vfx.json, <id>.vfx.bin and the pictures they name, without `known` ones.
    [[nodiscard]] Inputs effects(const std::filesystem::path& folder, const std::string& id,
                                 const std::set<std::string>& known = {}) const;
    // Collection sight device packs (content/sights/<id>.pack). Every file a routed device
    // needs is copied into its own pack so the renderer never reads the upstream folder.
    [[nodiscard]] std::set<std::string> sights() const;
    [[nodiscard]] Inputs sight(const std::string& id) const;
    // Gun buddy (charm) packs (content/buddies/<id>.pack), listed by aim-viewmodel/gun-buddies.json.
    // port: app/site/aim-viewmodel/gun-buddy.mjs @ead0996 (unkwsr/open-aim PR 50)
    [[nodiscard]] std::set<std::string> buddies() const;
    [[nodiscard]] Inputs buddy(const std::string& id) const;

private:
    [[nodiscard]] std::set<std::string> names(const std::string& folder) const;
    [[nodiscard]] std::optional<assets::SourceFile> resolve(const std::string& name) const;
    [[nodiscard]] assets::SourceFile require(const std::string& name) const;

    FileLayers layers_;
    std::vector<std::filesystem::path> roots_;
};

}
