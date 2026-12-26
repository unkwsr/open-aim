#pragma once

// collection-large-v1: framing and matting maths of the Collection stills (--studio). The stage
// picture keeps the framing of the small Collection tiles (previews in /aim-ui/collection/): the
// gun's box fitted into 1120 x 460 of a 1200 x 520 canvas, centred, every colour of a gun at the
// scale of the family's tightest fit.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <vector>

namespace aimval::studio {

constexpr unsigned min_width = 256;
constexpr unsigned max_width = 4096;
constexpr unsigned default_width = 1600;

struct Canvas {
    unsigned width{};
    unsigned height{};
    float fit_width{};  // pixels the gun's box may use across
    float fit_height{}; // and down
};

inline Canvas canvas(unsigned width)
{
    if (width < min_width || width > max_width) {
        throw std::runtime_error("--studio-width must be between 256 and 4096");
    }
    Canvas c;
    c.width = width;
    c.height = static_cast<unsigned>(std::lround(width * 520.0 / 1200.0));
    c.fit_width = static_cast<float>(width * 1120.0 / 1200.0);
    c.fit_height = static_cast<float>(c.height * 460.0 / 520.0);
    return c;
}

// Pixels per metre that fit a box of this size (metres) into the canvas.
inline float fit_scale(const Canvas& c, float box_width, float box_height)
{
    if (!(box_width > 0) || !(box_height > 0)) {
        throw std::runtime_error("The gun has no visible pixels");
    }
    return std::min(c.fit_width / box_width, c.fit_height / box_height);
}

// Pixel box, x1 and y1 one past the last covered pixel.
struct Box {
    unsigned x0{}, y0{}, x1{}, y1{};
};

// The pixels whose alpha is above `threshold` (RGBA8 rows).
inline std::optional<Box> alpha_box(const std::vector<unsigned char>& rgba, unsigned w, unsigned h,
                                    unsigned char threshold = 16)
{
    Box box{w, h, 0, 0};
    for (unsigned y = 0; y < h; ++y) {
        for (unsigned x = 0; x < w; ++x) {
            if (rgba[(static_cast<std::size_t>(y) * w + x) * 4 + 3] > threshold) {
                box.x0 = std::min(box.x0, x);
                box.y0 = std::min(box.y0, y);
                box.x1 = std::max(box.x1, x + 1);
                box.y1 = std::max(box.y1, y + 1);
            }
        }
    }
    if (box.x1 <= box.x0) return std::nullopt;
    return box;
}

// The same frame drawn over black and over white gives colour and coverage: coverage is one minus
// how far the background shows through (the largest channel, so a coloured glow stays opaque in
// its own colour), colour is the black frame divided by it. `factor` x `factor` pixels average
// into one (premultiplied), which is the supersampling.
inline std::vector<unsigned char> matte(const std::vector<unsigned char>& black,
                                        const std::vector<unsigned char>& white,
                                        unsigned w, unsigned h, unsigned factor)
{
    if (!factor || w % factor || h % factor || black.size() != white.size() ||
        black.size() != static_cast<std::size_t>(w) * h * 4) {
        throw std::runtime_error("Studio matte needs two frames of the same size");
    }
    const unsigned ow = w / factor, oh = h / factor;
    std::vector<unsigned char> out(static_cast<std::size_t>(ow) * oh * 4);
    const float area = static_cast<float>(factor * factor);
    for (unsigned y = 0; y < oh; ++y) {
        for (unsigned x = 0; x < ow; ++x) {
            float sum[4]{};
            for (unsigned sy = 0; sy < factor; ++sy) {
                for (unsigned sx = 0; sx < factor; ++sx) {
                    const auto i = ((static_cast<std::size_t>(y) * factor + sy) * w + x * factor + sx) * 4;
                    float show = 0;
                    for (int k = 0; k < 3; ++k) {
                        show = std::max(show, static_cast<float>(white[i + k] - black[i + k]) / 255.f);
                    }
                    const float alpha = std::clamp(1.f - show, 0.f, 1.f);
                    for (int k = 0; k < 3; ++k) sum[k] += black[i + k] / 255.f;
                    sum[3] += alpha;
                }
            }
            const auto o = (static_cast<std::size_t>(y) * ow + x) * 4;
            const float alpha = sum[3] / area;
            for (int k = 0; k < 3; ++k) {
                const float c = alpha > 1e-4f ? sum[k] / area / alpha : 0.f;
                out[o + k] = static_cast<unsigned char>(std::lround(std::clamp(c, 0.f, 1.f) * 255));
            }
            out[o + 3] = static_cast<unsigned char>(std::lround(alpha * 255));
        }
    }
    return out;
}

}
