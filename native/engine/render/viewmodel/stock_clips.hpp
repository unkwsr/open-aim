#pragma once

// Below the animation level a skin moves like the plain gun. Its clips come from the plain gun's
// own pack and are put on the skin's rig by bone name.

#include "fpgraph.hpp"
#include "rig.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace av::vm {

struct StockGun {
    nlohmann::json manifest;
    std::vector<std::byte> bytes;
    nlohmann::json equip; // null when the pack has none
    std::vector<std::byte> equip_bytes;
    Rig arms;
    Rig gun;

    [[nodiscard]] bool has(const std::string& key) const;
    [[nodiscard]] std::string source(const std::string& key) const;
};

// One clip of the anims table on another rig. Mounts and the base axis keep the skin's own pose.
// A clip of the plain gun for a skin with the same skeleton, without the bones that sit where the skin's own model has
// them (sight, buddy, ejection, barrel): they stay in the pose they are in.
[[nodiscard]] nlohmann::json without_places(const nlohmann::json& spec, const Rig& target);
[[nodiscard]] Clip borrow_clip(const StockGun& stock, const std::string& key, const Rig& target,
                               bool arms);
// "arms" or "gun" of the equip clips.
[[nodiscard]] PackedClip borrow_equip(const StockGun& stock, const std::string& key,
                                      const Rig& target);

// Reads a pack once and keeps its clips for the session. Null when it is missing or broken.
[[nodiscard]] std::shared_ptr<const StockGun> stock_gun(const std::filesystem::path& pack);

}
