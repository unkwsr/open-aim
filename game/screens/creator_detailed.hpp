#pragma once

#include "av/render/static_map.hpp"
#include "agents/agent_renderer.hpp"

#include <filesystem>
#include <memory>
#include <span>
#include <string>

struct ID3D11ShaderResourceView;

namespace aimval {

// The Creator's offscreen scene shares the game map and agent renderers.
class CreatorDetailed {
public:
    CreatorDetailed(ID3D11Device*, const std::filesystem::path& root,
        const std::filesystem::path& map, std::string_view map_id);
    ~CreatorDetailed();
    [[nodiscard]] bool agents_available() const;
    [[nodiscard]] ID3D11ShaderResourceView* render(ID3D11DeviceContext*, unsigned width,
        unsigned height, const av::MapCamera&, std::span<const av::agents::Instance>);

private:
    struct Data;
    std::unique_ptr<Data> data_;
};

}
