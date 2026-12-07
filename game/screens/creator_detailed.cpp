#include "creator_detailed.hpp"

#include <d3d11.h>
#include <wrl/client.h>

#include <stdexcept>

namespace aimval {
using Microsoft::WRL::ComPtr;

struct CreatorDetailed::Data {
    Data(ID3D11Device* device, const std::filesystem::path& root,
        const std::filesystem::path& pack, std::string_view map_id)
        : gpu(device), map(device, pack), agents(device, root)
    {
        agents.set_map(map_id);
    }

    ComPtr<ID3D11Device> gpu;
    av::StaticMap map;
    av::agents::Renderer agents;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11ShaderResourceView> view;
    unsigned width{}, height{};
};

CreatorDetailed::CreatorDetailed(ID3D11Device* device, const std::filesystem::path& root,
    const std::filesystem::path& map, std::string_view map_id)
    : data_(std::make_unique<Data>(device, root, map, map_id)) {}

CreatorDetailed::~CreatorDetailed() = default;

bool CreatorDetailed::agents_available() const { return data_->agents.available(); }

ID3D11ShaderResourceView* CreatorDetailed::render(ID3D11DeviceContext* context,
    unsigned width, unsigned height, const av::MapCamera& camera,
    std::span<const av::agents::Instance> instances)
{
    if (!width || !height) return nullptr;
    auto& d = *data_;
    if (width != d.width || height != d.height) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> texture;
        ComPtr<ID3D11RenderTargetView> target;
        ComPtr<ID3D11ShaderResourceView> view;
        if (FAILED(d.gpu->CreateTexture2D(&desc, nullptr, &texture)) ||
            FAILED(d.gpu->CreateRenderTargetView(texture.Get(), nullptr, &target)) ||
            FAILED(d.gpu->CreateShaderResourceView(texture.Get(), nullptr, &view))) {
            throw std::runtime_error("Could not create Creator detailed render target");
        }
        d.texture = std::move(texture);
        d.target = std::move(target);
        d.view = std::move(view);
        d.width = width;
        d.height = height;
    }
    av::MapEnvironment environment;
    environment.fog = false;
    av::MapVideo video;
    video.skybox = false;
    video.map_vfx = false;
    // port: app/studio/view3d.js:134-202, 425-427 @91eb5be.
    const auto draw_agents = [&](ID3D11RenderTargetView* target, ID3D11DepthStencilView* depth,
                                 unsigned w, unsigned h) {
        d.agents.draw(context, target, depth, w, h, camera, environment, true, 0,
            instances, video.anisotropy, nullptr, true);
    };
    (void)d.map.draw(context, d.target.Get(), width, height, camera, environment, video,
        false, -1, draw_agents);
    return d.view.Get();
}

}
