#pragma once

#include <glm/mat4x4.hpp>
#include <nlohmann/json_fwd.hpp>

#include <cstddef>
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

struct VandalFxFrame {
    glm::mat4 projection{1};
    glm::mat4 gun_mount{1};
    std::span<const std::string> gun_names;
    std::span<const glm::mat4> gun_world;
    float seconds{};
    float equip_seconds{-1.f};
    float inspect_seconds{-1.f};
    float fire_seconds{-1.f};
    bool melee_heavy{};
    float ads{};
    bool visible{true};
};

class VandalFx {
public:
    static std::unique_ptr<VandalFx> create(ID3D11Device* device, const assets::Pack& pack,
                                            const nlohmann::json& manifest,
                                            std::span<const std::byte> payload = {},
                                            const glm::mat4& root_inverse = glm::mat4{1});
    ~VandalFx();

    VandalFx(const VandalFx&) = delete;
    VandalFx& operator=(const VandalFx&) = delete;

    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              ID3D11DepthStencilView* depth, const VandalFxFrame& frame);

    [[nodiscard]] bool has_skin_flash() const noexcept;

    static float champions_blade_activity(const VandalFxFrame& frame);

private:
    struct Impl;
    explicit VandalFx(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace av
