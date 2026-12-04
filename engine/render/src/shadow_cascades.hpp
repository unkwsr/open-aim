#pragma once

#include <DirectXCollision.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace av::map_detail {

using namespace DirectX;

inline constexpr unsigned cascade_size = 2048;
inline constexpr float camera_near = .1f;
inline constexpr std::array cascade_splits{8.f, 24.f, 60.f};

inline float cascade_blend_start(unsigned index)
{
    const float start = index == 0 ? camera_near : cascade_splits[index - 1];
    return std::lerp(cascade_splits[index], start, .1f);
}

struct ShadowCascade {
    XMFLOAT4X4 matrix;
    BoundingOrientedBox casters;
};

inline ShadowCascade fit_shadow_cascade(unsigned index, FXMMATRIX view, CXMMATRIX projection,
                                         FXMVECTOR sun, const BoundingBox& map_bounds)
{
    BoundingFrustum slice;
    BoundingFrustum::CreateFromMatrix(slice, projection, true);
    slice.Near = index == 0 ? camera_near : cascade_blend_start(index - 1);
    slice.Far = cascade_splits[index];
    const auto up = std::abs(XMVectorGetY(sun)) > .95f ? XMVectorSet(0, 0, 1, 0)
                                                       : XMVectorSet(0, 1, 0, 0);
    const auto light = XMMatrixLookToRH(XMVectorZero(), XMVectorNegate(sun), up);
    const auto camera_to_light = XMMatrixInverse(nullptr, view) * light;
    std::array<XMFLOAT3, 8> corners;
    slice.GetCorners(corners.data());
    auto low = XMVectorReplicate(1e30f);
    auto high = XMVectorNegate(low);
    for (const auto& corner : corners) {
        const auto p = XMVector3TransformCoord(XMLoadFloat3(&corner), camera_to_light);
        low = XMVectorMin(low, p);
        high = XMVectorMax(high, p);
    }
    constexpr float margin = 2;
    XMFLOAT3 lo, hi;
    XMStoreFloat3(&lo, low - XMVectorReplicate(margin));
    XMStoreFloat3(&hi, high + XMVectorReplicate(margin));
    BoundingBox light_bounds;
    map_bounds.Transform(light_bounds, light);
    // Keep upstream casters in range even when they are outside the camera slice.
    hi.z = std::max(hi.z, light_bounds.Center.z + light_bounds.Extents.z + margin);
    const float texel_x = (hi.x - lo.x) / cascade_size;
    const float texel_y = (hi.y - lo.y) / cascade_size;
    const float dx = std::round(lo.x / texel_x) * texel_x - lo.x;
    const float dy = std::round(lo.y / texel_y) * texel_y - lo.y;
    lo.x += dx;
    hi.x += dx;
    lo.y += dy;
    hi.y += dy;
    ShadowCascade result;
    // Offset the light origin so the orthographic near/far distances are positive.
    const auto light_view = light * XMMatrixTranslation(0, 0, -hi.z - 1);
    XMStoreFloat4x4(&result.matrix, light_view *
        XMMatrixOrthographicOffCenterRH(lo.x, hi.x, lo.y, hi.y, 1, hi.z - lo.z + 1));
    BoundingOrientedBox light_box;
    light_box.Center = {(lo.x + hi.x) * .5f, (lo.y + hi.y) * .5f, (lo.z + hi.z) * .5f};
    light_box.Extents = {(hi.x - lo.x) * .5f, (hi.y - lo.y) * .5f, (hi.z - lo.z) * .5f};
    light_box.Transform(result.casters, XMMatrixInverse(nullptr, light));
    return result;
}

} // namespace av::map_detail
