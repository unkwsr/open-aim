#include "map_pvs.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace av::map_detail {
namespace {

std::array<int, 3> parse_cell(std::string_view text)
{
    std::array<int, 3> cell{};
    for (unsigned axis = 0; axis < cell.size(); ++axis) {
        const auto comma = text.find(',');
        const auto token = text.substr(0, comma);
        const auto end = token.data() + token.size();
        const auto converted = std::from_chars(token.data(), end, cell[axis]);
        if (converted.ptr != end || converted.ec != std::errc{} ||
            (comma == text.npos) != (axis == 2)) {
            throw std::runtime_error("Invalid PVS cell coordinate");
        }
        if (comma != text.npos) {
            text.remove_prefix(comma + 1);
        }
    }
    return cell;
}

std::vector<unsigned char> decode(std::string_view text, std::size_t bytes)
{
    constexpr std::string_view alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<unsigned char> result;
    result.reserve(bytes);
    unsigned bits = 0;
    unsigned pending = 0;
    for (const char ch : text) {
        if (ch == '=') {
            break;
        }
        const auto digit = alphabet.find(ch);
        if (digit == alphabet.npos) {
            return {};
        }
        pending = (pending << 6) | static_cast<unsigned>(digit);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            result.push_back(static_cast<unsigned char>(pending >> bits));
        }
    }
    return result.size() == bytes ? std::move(result) : std::vector<unsigned char>{};
}

}

// openVaim app/site/next/js/BiMsX6Xn.js:4221 (f74986c), gU, mU and Wv.
// A null bake (upstream loads it with .catch(() => null)) has no cells, so nothing is culled.
Pvs::Pvs(const nlohmann::json& metadata)
    : cell_(metadata.is_null() ? 1.0f : metadata.at("cell").get<float>()),
      layer_(metadata.is_null() ? 1.0f : metadata.at("layer").get<float>()),
      eye_offset_(metadata.is_null() ? 0.0f : metadata.value("eyeOffset", 0.0f))
{
    if (metadata.is_null()) {
        return;
    }
    if (!(cell_ > 0 && layer_ > 0)) {
        throw std::runtime_error("Invalid PVS cell size");
    }
    const auto bytes = (metadata.at("batches").size() + 7) / 8;
    for (const auto& [key, bits] : metadata.at("cells").items()) {
        // An undecodable eye cell must act like a missing cell. Its neighbours alone
        // cannot establish what is visible from this position.
        const auto cell = parse_cell(key);
        auto mask = decode(bits.get_ref<const std::string&>(), bytes);
        if (!mask.empty()) cells_.emplace(cell, std::move(mask));
    }
}

std::span<const unsigned char> Pvs::mask(const std::array<float, 3>& eye) const
{
    const std::array cell{
        static_cast<int>(std::floor(eye[0] / cell_)),
        static_cast<int>(std::floor((eye[1] - eye_offset_) / layer_)),
        static_cast<int>(std::floor(eye[2] / cell_)),
    };
    if (cached_valid_ && cached_cell_ == cell) {
        return cached_mask_;
    }
    cached_cell_ = cell;
    cached_valid_ = true;
    cached_mask_.clear();
    if (!cells_.contains(cell)) {
        return cached_mask_;
    }
    // The bake already dilates by one cell. Joining the neighbours again keeps small props
    // and edge views that fall between sample points.
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            for (int z = -1; z <= 1; ++z) {
                const auto found = cells_.find({cell[0] + x, cell[1] + y, cell[2] + z});
                if (found == cells_.end()) {
                    continue;
                }
                cached_mask_.resize(std::max(cached_mask_.size(), found->second.size()));
                for (std::size_t i = 0; i < found->second.size(); ++i) {
                    cached_mask_[i] |= found->second[i];
                }
            }
        }
    }
    return cached_mask_;
}

std::vector<std::array<int, 3>> Pvs::keys() const
{
    std::vector<std::array<int, 3>> result;
    result.reserve(cells_.size());
    for (const auto& entry : cells_) {
        result.push_back(entry.first);
    }
    return result;
}

bool Pvs::visible(std::span<const unsigned char> mask, std::span<const unsigned> indices)
{
    return mask.empty() || indices.empty() || std::ranges::any_of(indices, [&](unsigned i) {
        return i / 8 >= mask.size() || ((mask[i / 8] >> (i % 8)) & 1);
    });
}

}
