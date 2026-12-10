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

struct KogitsuneFrame {
    glm::mat4 projection{1};
    glm::mat4 mount{1};
    glm::mat4 gun_mount{1};
    std::span<const std::string> gun_names;
    std::span<const glm::mat4> gun_world;
    std::span<const std::string> arms_names;
    std::span<const glm::mat4> arms_world;
    float seconds{};
    float equip_seconds{-1.f};
    float reload_seconds{-1.f};
    float inspect_seconds{-1.f};
    float fire_seconds{-1.f};
    int melee_combo{};
    bool melee_heavy{};
    bool is_melee{};
    bool visible{true};
};

class KogitsuneSim {
public:
    static std::unique_ptr<KogitsuneSim> create(ID3D11Device* device, const assets::Pack& pack,
                                                const nlohmann::json& manifest);
    ~KogitsuneSim();

    KogitsuneSim(const KogitsuneSim&) = delete;
    KogitsuneSim& operator=(const KogitsuneSim&) = delete;

    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              ID3D11DepthStencilView* depth, const KogitsuneFrame& frame);

private:
    struct Impl;
    explicit KogitsuneSim(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace av
