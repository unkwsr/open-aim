#pragma once

#include <chrono>
#include <d3d11.h>
#include <wrl/client.h>

namespace aimval {

// The host needs a full-resolution image for a pause or the frozen start preview.
// Only the render owner updates this texture. Read it after the worker has joined.
class HostSnapshot {
public:
    using Clock = std::chrono::steady_clock;

    ID3D11Texture2D* texture() const { return image_.Get(); }

    bool capture(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11Texture2D* back,
                 bool preview, Clock::time_point now = Clock::now())
    {
        D3D11_TEXTURE2D_DESC desc{};
        back->GetDesc(&desc);
        if (!image_ || desc.Width != width_ || desc.Height != height_ || desc.Format != format_) {
            image_.Reset();
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = desc.CPUAccessFlags = desc.MiscFlags = 0;
            if (FAILED(device->CreateTexture2D(&desc, nullptr, &image_))) return false;
            width_ = desc.Width;
            height_ = desc.Height;
            format_ = desc.Format;
        } else if (!preview && now < next_) {
            return false;
        }
        context->CopyResource(image_.Get(), back);
        // Keep both the exact preview and the first gameplay frame after it.
        next_ = preview ? now : now + std::chrono::nanoseconds(1'000'000'000 / 60);
        return true;
    }

private:
    Microsoft::WRL::ComPtr<ID3D11Texture2D> image_;
    UINT width_{}, height_{};
    DXGI_FORMAT format_{};
    Clock::time_point next_{};
};

} // namespace aimval
