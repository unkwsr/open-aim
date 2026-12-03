#pragma once

#include <cstdint>
#include <vector>

namespace av {
class D3D11Renderer;
class Latency;
}

namespace aimval {

class Overlay {
public:
    Overlay(const av::D3D11Renderer& renderer, unsigned history_size);
    ~Overlay();
    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    void draw(const av::D3D11Renderer& renderer, const av::Latency& latency,
              double frame_ms, std::int64_t dx, std::int64_t dy);

private:
    std::vector<float> history_;
    unsigned next_{};
    unsigned count_{};
    double pc_ms_{};
};

}
