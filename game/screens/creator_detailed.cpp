#include "creator_detailed.hpp"

#include <d3d11.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include <nlohmann/json.hpp>

#include <cmath>
#include <algorithm>
#include <numbers>
#include <stdexcept>

namespace aimval {
using Microsoft::WRL::ComPtr;

float creator_agent_yaw(const nlohmann::json& item, const nlohmann::json& start)
{
    // port: app/studio/drill.js:1099-1102 and studio.js:1013-1028 @91eb5be.
    const auto move = item.value("move", std::string());
    const auto field = move == "peek" ? "peekFacing" :
        (move == "still" || move == "strafe") ? "facing" : "";
    if (*field && item.contains(field) && item[field].is_number()) {
        const auto degrees = item[field].get<float>();
        if (std::isfinite(degrees)) return degrees * std::numbers::pi_v<float> / 180.f;
    }
    const auto dx = start.value("x", 0.f) - item.value("x", 0.f);
    const auto dz = start.value("z", 0.f) - item.value("z", 0.f);
    return std::atan2(-dx, -dz);
}

void creator_fly(std::array<double, 3>& target, double yaw, int forward, int right,
    int up, bool fast, double seconds)
{
    // port: app/studio/studio.js:2980-2999 and view3d.js:875-880 @91eb5be.
    const double dt = std::clamp(seconds, 0.0, .05);
    const double multiplier = fast ? 3 : 1;
    const double length = std::hypot(double(forward), double(right));
    if (length > 0) {
        const double speed = 9 * multiplier * dt / length;
        target[0] += (-std::sin(yaw) * forward + std::cos(yaw) * right) * speed;
        target[2] += (-std::cos(yaw) * forward - std::sin(yaw) * right) * speed;
    }
    target[1] = std::clamp(target[1] + up * 7.8 * multiplier * dt, -50.0, 300.0);
}

std::optional<std::array<double, 3>> creator_stand_on(const CreatorSurface& surface,
    const av::sim::StudioLevels& levels, bool free,
    const std::function<bool(const std::array<double, 3>&)>& visible)
{
    // port: app/studio/studio.js:254-291 @91eb5be.
    const auto& p = surface.position;
    const auto& n = surface.normal;
    const double flat = std::hypot(n[0], n[2]);
    const auto round_to = [](double value, double factor) { return std::round(value * factor) / factor; };
    if ((std::abs(n[1]) < .5 && flat > 0) || n[1] < 0) {
        if (!levels.at || flat == 0) return std::nullopt;
        for (const double step : {.4, .8}) {
            for (const double factor : {free ? 100.0 : 10.0, 100.0}) {
                const double x = round_to(p[0] + n[0] / flat * step, factor);
                const double z = round_to(p[2] + n[2] / flat * step, factor);
                std::optional<double> highest;
                for (const auto y : levels.at(x, z)) {
                    if (y <= p[1] + .3 && (!highest || y > *highest)) highest = y;
                }
                if (highest) {
                    const std::array<double, 3> result{x, *highest, z};
                    if (!visible || visible(result)) return result;
                    return std::nullopt;
                }
            }
        }
        return std::nullopt;
    }
    return std::array<double, 3>{round_to(p[0], 100), round_to(p[1], 100), round_to(p[2], 100)};
}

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
    ComPtr<ID3D11Texture2D> depth_readback;
    av::MapCamera camera;
    bool capture_depth{};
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
        d.depth_readback.Reset();
    }
    av::MapEnvironment environment;
    environment.fog = false;
    av::MapVideo video;
    video.skybox = false;
    video.map_vfx = false;
    // port: app/studio/view3d.js:134-202, 425-427 @91eb5be.
    const auto draw_agents = [&](ID3D11RenderTargetView* target, ID3D11DepthStencilView* depth,
                                 unsigned w, unsigned h) {
        if (d.capture_depth) {
            ComPtr<ID3D11Resource> resource;
            ComPtr<ID3D11Texture2D> map_depth;
            depth->GetResource(&resource);
            if (FAILED(resource.As(&map_depth))) return;
            if (!d.depth_readback) {
                D3D11_TEXTURE2D_DESC desc{};
                map_depth->GetDesc(&desc);
                desc.Usage = D3D11_USAGE_STAGING;
                desc.BindFlags = 0;
                desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                desc.MiscFlags = 0;
                (void)d.gpu->CreateTexture2D(&desc, nullptr, &d.depth_readback);
            }
            if (d.depth_readback) {
                context->OMSetRenderTargets(0, nullptr, nullptr);
                context->CopyResource(d.depth_readback.Get(), map_depth.Get());
            }
        }
        d.agents.draw(context, target, depth, w, h, camera, environment, true, 0,
            instances, video.anisotropy, nullptr, true);
    };
    (void)d.map.draw(context, d.target.Get(), width, height, camera, environment, video,
        false, -1, draw_agents);
    d.camera = camera;
    return d.view.Get();
}

std::optional<CreatorSurface> CreatorDetailed::pick(ID3D11DeviceContext* context,
    unsigned x, unsigned y)
{
    auto& d = *data_;
    if (!d.width || !d.height || x >= d.width || y >= d.height) return std::nullopt;
    d.capture_depth = true;
    try {
        (void)render(context, d.width, d.height, d.camera, {});
    } catch (...) {
        d.capture_depth = false;
        throw;
    }
    d.capture_depth = false;
    if (!d.depth_readback) return std::nullopt;
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(d.depth_readback.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return std::nullopt;
    const auto depth_at = [&](unsigned px, unsigned py) {
        const auto* row = reinterpret_cast<const float*>(static_cast<const std::byte*>(mapped.pData) + py * mapped.RowPitch);
        return row[px];
    };
    const float depth = depth_at(x, y);
    const unsigned nx = x + 1 < d.width ? x + 1 : x > 0 ? x - 1 : x;
    const unsigned ny = y + 1 < d.height ? y + 1 : y > 0 ? y - 1 : y;
    const float depth_x = depth_at(nx, y), depth_y = depth_at(x, ny);
    context->Unmap(d.depth_readback.Get(), 0);
    if (!std::isfinite(depth) || depth < 0 || depth >= 1) return std::nullopt;

    // port: app/studio/view3d.js:728-797 @91eb5be. Read the visible map before agents draw.
    using namespace DirectX;
    const auto forward = av::map_forward(d.camera.yaw, d.camera.pitch);
    const auto view = XMMatrixLookToRH(XMVectorSet(d.camera.eye[0], d.camera.eye[1], d.camera.eye[2], 1),
        XMVectorSet(forward[0], forward[1], forward[2], 0), XMVectorSet(0, 1, 0, 0));
    const auto tan_y = std::tan(d.camera.fov_16_9 * (std::numbers::pi_v<float> / 360)) * 9 / 16;
    const auto projection = XMMatrixPerspectiveFovRH(std::atan(tan_y) * 2,
        float(d.width) / d.height, .1f, 200.f);
    const auto unproject = [&](unsigned px, unsigned py, float z) {
        return XMVector3Unproject(XMVectorSet(float(px) + .5f, float(py) + .5f, z, 1),
            0, 0, float(d.width), float(d.height), 0, 1, projection, view, XMMatrixIdentity());
    };
    const auto world = unproject(x, y, depth);
    XMVECTOR normal = XMVectorSet(0, 1, 0, 0);
    if (nx != x && ny != y && std::isfinite(depth_x) && depth_x < 1 &&
        std::isfinite(depth_y) && depth_y < 1) {
        const auto horizontal = unproject(nx, y, depth_x) - world;
        const auto vertical = unproject(x, ny, depth_y) - world;
        const auto cross = XMVector3Cross(horizontal, vertical);
        if (XMVectorGetX(XMVector3LengthSq(cross)) > 1e-12f) normal = XMVector3Normalize(cross);
        const auto eye = XMVectorSet(d.camera.eye[0], d.camera.eye[1], d.camera.eye[2], 1);
        if (XMVectorGetX(XMVector3Dot(normal, eye - world)) < 0) normal = XMVectorNegate(normal);
    }
    XMFLOAT3 point, normal_values;
    XMStoreFloat3(&point, world);
    XMStoreFloat3(&normal_values, normal);
    return CreatorSurface{{point.x, point.y, point.z},
        {normal_values.x, normal_values.y, normal_values.z}};
}

bool CreatorDetailed::visible(ID3D11DeviceContext* context, const std::array<double, 3>& position)
{
    auto& d = *data_;
    if (!d.width || !d.height) return false;
    using namespace DirectX;
    const auto forward = av::map_forward(d.camera.yaw, d.camera.pitch);
    const auto eye = XMVectorSet(d.camera.eye[0], d.camera.eye[1], d.camera.eye[2], 1);
    const auto view = XMMatrixLookToRH(eye, XMVectorSet(forward[0], forward[1], forward[2], 0),
        XMVectorSet(0, 1, 0, 0));
    const auto tan_y = std::tan(d.camera.fov_16_9 * (std::numbers::pi_v<float> / 360)) * 9 / 16;
    const auto projection = XMMatrixPerspectiveFovRH(std::atan(tan_y) * 2,
        float(d.width) / d.height, .1f, 200.f);
    const auto chest = XMVectorSet(float(position[0]), float(position[1] + .9), float(position[2]), 1);
    const auto screen = XMVector3Project(chest, 0, 0, float(d.width), float(d.height), 0, 1,
        projection, view, XMMatrixIdentity());
    const float x = XMVectorGetX(screen), y = XMVectorGetY(screen), z = XMVectorGetZ(screen);
    if (!(x >= 0 && y >= 0 && x < d.width && y < d.height && z >= 0 && z <= 1)) return false;
    const auto front = pick(context, unsigned(x), unsigned(y));
    if (!front) return true;
    const auto seen = XMVectorSet(front->position[0], front->position[1], front->position[2], 1);
    return XMVectorGetX(XMVector3Length(seen - eye)) >= XMVectorGetX(XMVector3Length(chest - eye)) - .5f;
}

}
