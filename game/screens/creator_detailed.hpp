#pragma once

#include "av/render/static_map.hpp"
#include "agents/agent_renderer.hpp"

#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <nlohmann/json_fwd.hpp>

struct ID3D11ShaderResourceView;

namespace aimval {

[[nodiscard]] float creator_agent_yaw(const nlohmann::json& item, const nlohmann::json& start);
void creator_fly(std::array<double, 3>& target, double yaw, int forward, int right,
    int up, bool fast, double seconds);

// The Creator's offscreen scene shares the game map and agent renderers.
class CreatorDetailed {
public:
    CreatorDetailed(ID3D11Device*, const std::filesystem::path& root,
        const std::filesystem::path& map, std::string_view map_id);
    ~CreatorDetailed();
    [[nodiscard]] bool agents_available() const;
    [[nodiscard]] ID3D11ShaderResourceView* render(ID3D11DeviceContext*, unsigned width,
        unsigned height, const av::MapCamera&, std::span<const av::agents::Instance>);
    [[nodiscard]] std::optional<std::array<float, 3>> pick(ID3D11DeviceContext*, unsigned x, unsigned y);

private:
    struct Data;
    std::unique_ptr<Data> data_;
};

}
