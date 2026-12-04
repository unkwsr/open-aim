#include "ground_shadows.hpp"

#include "av/core/json.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace av::agents {
namespace {

float read_number(const nlohmann::json& object, const char* key, float low, float high)
{
    const auto value = object.at(key).get<float>();
    if (!std::isfinite(value) || value < low || value > high) {
        throw std::runtime_error(std::string("Invalid agent shadow parameter: ") + key);
    }
    return value;
}

void require(HRESULT result, const char* operation)
{
    if (FAILED(result)) {
        throw std::runtime_error(operation);
    }
}

}

GroundShadowConfig load_ground_shadows(const std::filesystem::path& path)
{
    const auto doc = read_json(path);
    const auto& shadow = doc.at("lighting").at("agent_shadow");
    const auto& blob = shadow.at("blob");
    const auto& capsules = shadow.at("capsules");
    GroundShadowConfig config{};
    if (!capsules.is_array() || capsules.size() != config.capsules.size()) {
        throw std::runtime_error("Expected four agent shadow capsules");
    }
    for (unsigned i = 0; i < config.capsules.size(); ++i) {
        const auto& capsule = capsules.at(i);
        const auto radius = read_number(capsule, "radius", .01f, 1);
        config.capsules[i] = {read_number(capsule, "center_height", 0, 3),
                              read_number(capsule, "lateral_offset", -1, 1), radius,
                              read_number(capsule, "half_height", radius, 3)};
    }
    config.source_angle_degrees = read_number(shadow, "source_angle_degrees", 0, 10);
    const auto penumbra_min = read_number(shadow, "penumbra_min", 0.001f, 1);
    config.capsule_tuning = {read_number(shadow, "capsule_strength", 0, 1), penumbra_min,
                             read_number(shadow, "penumbra_max", penumbra_min, 1),
                             read_number(shadow, "minimum_sun_y", .01f, 1)};
    config.contact_strength = read_number(shadow, "contact_strength", 0, 1);
    config.blob_diameter = read_number(blob, "diameter", .01f, 4);
    config.blob_opacity = read_number(blob, "opacity", 0, 1);
    config.blob_soft_edge = read_number(blob, "soft_edge", .01f, 1);
    return config;
}

GroundShadows::GroundShadows(const std::filesystem::path& root)
{
    const auto path = root / "data/render/agent-shadow.json";
    if (std::filesystem::is_regular_file(path)) {
        config_ = load_ground_shadows(path);
    }
}

void GroundShadows::prepare(ID3D11DeviceContext* context, AgentShadowMode mode,
                            std::span<const Instance> instances, const std::array<float, 3>& eye)
{
    parameters_.count = 0;
    if (!config_ || mode == AgentShadowMode::off || instances.empty()) {
        return;
    }
    casters_.clear();
    for (const auto& instance : instances) {
        const auto& p = instance.position;
        const float dx = p.x - eye[0], dy = p.y - eye[1], dz = p.z - eye[2];
        if (dx * dx + dy * dy + dz * dz > 64 * 64) {
            continue;
        }
        const float scale = instance.scale;
        const float height = scale * std::lerp(1.f, .74f, std::clamp(instance.crouch, 0.f, 1.f));
        casters_.push_back({{p.x, p.y, p.z, scale},
                            {std::cos(instance.yaw), -std::sin(instance.yaw), height, 0}});
    }
    if (casters_.empty()) {
        return;
    }
    const auto count = static_cast<unsigned>(casters_.size());
    if (count > capacity_) {
        const auto capacity = std::max(16u, count);
        Microsoft::WRL::ComPtr<ID3D11Device> device;
        context->GetDevice(&device);
        constexpr UINT stride = sizeof(Caster);
        const D3D11_BUFFER_DESC desc{capacity * stride, D3D11_USAGE_DEFAULT,
            D3D11_BIND_SHADER_RESOURCE, 0,
            D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, stride};
        Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
        require(device->CreateBuffer(&desc, nullptr, &buffer), "Create agent shadow caster buffer");
        D3D11_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = DXGI_FORMAT_UNKNOWN;
        view.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        view.Buffer.NumElements = capacity;
        require(device->CreateShaderResourceView(buffer.Get(), &view, &srv),
                "Create agent shadow caster view");
        buffer_ = std::move(buffer);
        srv_ = std::move(srv);
        capacity_ = capacity;
    }
    const D3D11_BOX range{0, 0, 0, count * static_cast<UINT>(sizeof(Caster)), 1, 1};
    context->UpdateSubresource(buffer_.Get(), 0, &range, casters_.data(), 0, 0);

    const auto& config = *config_;
    parameters_.capsules = config.capsules;
    parameters_.capsule_tuning = config.capsule_tuning;
    parameters_.blob = {config.blob_diameter * .5f, config.blob_opacity, config.blob_soft_edge};
    parameters_.count = count;
    parameters_.mode = static_cast<unsigned>(mode);
    parameters_.source_angle_tan = std::tan(config.source_angle_degrees *
                                           std::numbers::pi_v<float> / 180);
    parameters_.contact_strength = config.contact_strength;
}

GroundShadowParams GroundShadows::parameters(float x, float y, float z) const
{
    auto result = parameters_;
    result.light = {x, y, z, 0};
    return result;
}

}
