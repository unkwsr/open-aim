#pragma once

#include <glm/mat4x4.hpp>
#include <nlohmann/json_fwd.hpp>

#include <memory>
#include <span>
#include <string>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11RenderTargetView;
struct ID3D11DepthStencilView;

namespace av::assets {
struct Pack;
}

namespace av {

// Native D3D11 port of reaver-fx-material.mjs + prime-kunai.mjs for Reaver Karambit
// (Cascade shader mesh sets: idle, equip, attack1..N, heavy, inspect).
class ReaverFx {
public:
    struct Frame {
        glm::mat4 projection{1};
        glm::mat4 arms_mount{1};
        glm::mat4 gun_mount{1};
        std::span<const std::string> gun_bones;
        std::span<const glm::mat4> gun_world;
        std::span<const std::string> arms_bones;
        std::span<const glm::mat4> arms_world;
        float seconds{0.f};
        float equip_seconds{-1.f};
        float inspect_seconds{-1.f};
        float fire_seconds{-1.f};
        int melee_combo{0};
        bool melee_heavy{false};
        bool srgb_target{true};
    };

    ~ReaverFx();

    [[nodiscard]] static std::unique_ptr<ReaverFx> create(
        ID3D11Device* device, const assets::Pack& pack, const nlohmann::json& manifest);

    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              ID3D11DepthStencilView* depth, const Frame& frame);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace av
