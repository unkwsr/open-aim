#pragma once

#include "av/render/static_map.hpp"

#include <bitset>
#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <vector>

namespace av { struct InputSample; }

namespace aimval {

struct MapPose {
    av::MapCamera camera;
    av::MapEnvironment environment;
};

[[nodiscard]] std::filesystem::path map_pack(const std::filesystem::path& root,
                                              const std::wstring& map);
[[nodiscard]] av::MapSky map_sky(const std::filesystem::path& root,
                                 std::wstring_view map = {});
[[nodiscard]] std::filesystem::path map_collision_path(const std::filesystem::path& root,
                                                       std::string_view map);
[[nodiscard]] std::string viewmodel_id(const std::filesystem::path& pack, const std::wstring& selection);
[[nodiscard]] std::filesystem::path viewmodel_pack(const std::filesystem::path& root,
                                                   const std::wstring& id);
[[nodiscard]] std::vector<MapPose> map_poses(const std::filesystem::path& data,
                                            const std::wstring& map, double fov);
[[nodiscard]] nlohmann::json draw_counts(const av::MapDrawStats& counts);

class FreeCamera {
public:
    FreeCamera(const std::filesystem::path& data, const nlohmann::json& binds,
               const av::MapCamera& start);
    void step(const av::InputSample& input, double yaw_degrees, double pitch_degrees);
    [[nodiscard]] const av::MapCamera& camera() const { return camera_; }

private:
    av::MapCamera camera_;
    double speed_{};
    double fast_multiplier_{};
    std::optional<std::uint64_t> previous_;
    std::array<std::vector<unsigned>, 7> keys_;
    std::bitset<256> held_;
};

}
