#pragma once

#include <filesystem>
#include <memory>
#include <string_view>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11RenderTargetView;

namespace av {

struct ViewmodelInput {
    float seconds{};
    float moving{};
    float ads{};
    float fire_seconds{-1};
    float reload_seconds{-1};
    float equip_seconds{-1};
    bool left_handed{};
    float fov_horizontal{70};
    float aim_yaw{};
    float aim_pitch{};
};

class Viewmodel {
public:
    Viewmodel(ID3D11Device* device, const std::filesystem::path& pack,
              const std::filesystem::path& root, std::string_view id);
    ~Viewmodel();

    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              unsigned width, unsigned height, const ViewmodelInput& input);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
