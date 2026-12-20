#pragma once

#include <array>
#include <map>
#include <span>
#include <vector>

#include <nlohmann/json_fwd.hpp>

namespace av::map_detail {

class Pvs {
public:
    explicit Pvs(const nlohmann::json& metadata);
    [[nodiscard]] std::span<const unsigned char> mask(const std::array<float, 3>& eye) const;
    [[nodiscard]] std::vector<std::array<int, 3>> keys() const;
    [[nodiscard]] float cell() const { return cell_; }
    [[nodiscard]] float layer() const { return layer_; }
    [[nodiscard]] float eye_offset() const { return eye_offset_; }
    [[nodiscard]] static bool visible(std::span<const unsigned char> mask,
                                      std::span<const unsigned> indices);

private:
    float cell_{};
    float layer_{};
    float eye_offset_{};
    std::map<std::array<int, 3>, std::vector<unsigned char>> cells_;
    // The mask of the eye cell joined with its 26 neighbours, kept for the last cell used.
    mutable std::array<int, 3> cached_cell_{};
    mutable std::vector<unsigned char> cached_mask_;
    mutable bool cached_valid_{};
};

}
