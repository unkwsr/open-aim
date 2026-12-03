#pragma once

#include "head_capsule.hpp"
#include "av/render/static_map.hpp"

#include <glm/vec3.hpp>

#include <span>
#include <string_view>

namespace av::agents {

struct Instance {
    unsigned id{};
    std::uint64_t born{};
    glm::vec3 position{};
    float yaw{}, scale{1}, crouch{};
    std::string_view look, motion, weapon;
    bool ads{}, outline{true};
    // 0 = the game's default red, 1 = the colorblind yellow upstream ships. Actor option z.
    unsigned outline_color{};
    std::array<HeadCapsule, 3> head{};
};

class Renderer {
public:
    Renderer(ID3D11Device*, const std::filesystem::path& root);
    ~Renderer();

    [[nodiscard]] bool available() const;
    void reset();
    void set_map(std::string_view id);
    void draw(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
              unsigned width, unsigned height, const MapCamera&, const MapEnvironment&,
              bool mapped, double seconds, std::span<const Instance>, unsigned anisotropy = 1);

private:
    struct Data;
    std::unique_ptr<Data> data_;
};

}
