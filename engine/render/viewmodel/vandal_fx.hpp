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

struct VandalFxFrame {
    glm::mat4 projection{1};
    glm::mat4 root_world{1};
    float seconds{};
    float fire_seconds{-1.f};
    float ads{};
    bool visible{true};
};

class VandalFx {
public:
    static std::unique_ptr<VandalFx> create(ID3D11Device* device, const assets::Pack& pack,
                                            const nlohmann::json& manifest);
    ~VandalFx();

    VandalFx(const VandalFx&) = delete;
    VandalFx& operator=(const VandalFx&) = delete;

    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              ID3D11DepthStencilView* depth, const VandalFxFrame& frame);

private:
    struct Impl;
    explicit VandalFx(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace av
