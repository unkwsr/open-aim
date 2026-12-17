#include "studio_sky.hpp"

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "av/core/log.hpp"

#include <DirectXMath.h>
#include <d3dcompiler.h>

#include <cmath>
#include <cstdlib>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace aimval {
namespace {

using Microsoft::WRL::ComPtr;
using namespace DirectX;

void require(HRESULT result, const char* what)
{
    if (FAILED(result)) throw std::runtime_error(std::string("Studio sky: ") + what);
}

// three.js equirectangular background: u = atan(d.z, d.x) / 2pi + .5, v = asin(d.y) / pi + .5,
// with the image's top row at v = 1.
constexpr char shader[] = R"(
cbuffer Sky : register(b0) {
    row_major float4x4 inverseViewProjection;
    float4 eye;
};
Texture2D sky : register(t0);
SamplerState skySampler : register(s0);
struct Vertex { float4 position : SV_POSITION; float2 ndc : TEXCOORD0; };
Vertex vs(uint id : SV_VertexID) {
    // Clockwise on screen (top-left, top-right, bottom-left) so default back-face culling keeps it.
    float2 p = float2((id << 1) & 2, id & 2) * float2(2, -2) + float2(-1, 1);
    Vertex v;
    v.position = float4(p, 1, 1);
    v.ndc = p;
    return v;
}
float4 ps(Vertex v) : SV_Target {
    float4 far = mul(float4(v.ndc, 1, 1), inverseViewProjection);
    float3 d = normalize(far.xyz / far.w - eye.xyz);
    const float pi = 3.14159265;
    float2 uv = float2(atan2(d.z, d.x) / (2 * pi) + .5, .5 - asin(clamp(d.y, -1, 1)) / pi);
    return float4(sky.SampleLevel(skySampler, uv, 0).rgb, 1);
}
)";

struct Constants {
    XMFLOAT4X4 inverse_view_projection;
    XMFLOAT4 eye;
};

ComPtr<ID3DBlob> compile(const char* entry, const char* profile)
{
    ComPtr<ID3DBlob> code, errors;
    if (FAILED(D3DCompile(shader, sizeof(shader) - 1, "studio_sky", nullptr, nullptr, entry,
                          profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors))) {
        throw std::runtime_error(errors ? static_cast<const char*>(errors->GetBufferPointer())
                                        : "Studio sky shader");
    }
    return code;
}

std::filesystem::path find_sky(const std::filesystem::path& root)
{
    constexpr auto file = "autumn-field-puresky-4k.jpg";
    std::vector<std::filesystem::path> dirs;
    if (const auto* upstream = _wgetenv(L"AIMVAL_UPSTREAM"); upstream && *upstream) {
        dirs.push_back(std::filesystem::path(upstream) / "app" / "site" / "local" / "skies");
        dirs.push_back(std::filesystem::path(upstream) / "site" / "local" / "skies");
    }
    dirs.push_back(root.parent_path() / "original" / "app" / "site" / "local" / "skies");
    dirs.push_back(root / "assets-local" / "skies");
    std::error_code ec;
    for (const auto& dir : dirs) {
        if (std::filesystem::is_regular_file(dir / file, ec)) return dir / file;
    }
    return {};
}

} // namespace

StudioSky::StudioSky(ID3D11Device* device, const std::filesystem::path& root)
{
    const auto file = find_sky(root);
    if (file.empty()) {
        av::log(av::LogLevel::warning, "Studio sky: autumn-field-puresky-4k.jpg not found");
        return;
    }
    const auto vs = compile("vs", "vs_5_0");
    const auto ps = compile("ps", "ps_5_0");
    require(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &vs_), "vs");
    require(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &ps_), "ps");
    const D3D11_BUFFER_DESC cdesc{sizeof(Constants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER};
    require(device->CreateBuffer(&cdesc, nullptr, &constants_), "constants");
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    require(device->CreateSamplerState(&sampler, &sampler_), "sampler");
    // The jpg holds display colors; the scene target takes display colors too (map sky_ps
    // encodes to sRGB before writing), so the bytes go up as plain UNORM.
    const auto decoded = av::assets::decode_image(av::assets::read_asset_bytes(file),
                                                  file.filename().string(),
                                                  av::assets::ImageUsage::linear);
    const auto& mip = decoded.mips.front();
    const D3D11_TEXTURE2D_DESC desc{mip.width, mip.height, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM,
        {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE};
    const D3D11_SUBRESOURCE_DATA data{mip.bytes.data(), mip.width * 4, 0};
    ComPtr<ID3D11Texture2D> texture;
    require(device->CreateTexture2D(&desc, &data, &texture), "texture");
    require(device->CreateShaderResourceView(texture.Get(), nullptr, &texture_), "view");
}

void StudioSky::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                     unsigned width, unsigned height, const av::MapCamera& camera)
{
    if (!texture_ || !target || width == 0 || height == 0) return;
    // Same camera as DrillDraw::draw_geometry.
    const auto direction = av::map_forward(camera.yaw, camera.pitch);
    auto view = XMMatrixLookToRH(XMVectorSet(camera.eye[0], camera.eye[1], camera.eye[2], 1),
        XMVectorSet(direction[0], direction[1], direction[2], 0), XMVectorSet(0, 1, 0, 0));
    if (camera.roll != 0) view = view * XMMatrixRotationZ(camera.roll);
    const auto tan_y = std::tan(camera.fov_16_9 * (std::numbers::pi_v<float> / 360)) * 9 / 16;
    const auto projection = XMMatrixPerspectiveFovRH(std::atan(tan_y) * 2,
                                                     float(width) / height, .1f, 200);
    Constants constants{};
    XMStoreFloat4x4(&constants.inverse_view_projection,
                    XMMatrixInverse(nullptr, view * projection));
    constants.eye = {camera.eye[0], camera.eye[1], camera.eye[2], 1};
    context->UpdateSubresource(constants_.Get(), 0, nullptr, &constants, 0, 0);
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->OMSetRenderTargets(1, &target, nullptr);
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->OMSetDepthStencilState(nullptr, 0);
    context->RSSetState(nullptr);
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vs_.Get(), nullptr, 0);
    context->PSSetShader(ps_.Get(), nullptr, 0);
    context->PSSetConstantBuffers(0, 1, constants_.GetAddressOf());
    context->PSSetShaderResources(0, 1, texture_.GetAddressOf());
    context->PSSetSamplers(0, 1, sampler_.GetAddressOf());
    context->Draw(3, 0);
    ID3D11ShaderResourceView* none = nullptr;
    context->PSSetShaderResources(0, 1, &none);
}

} // namespace aimval
