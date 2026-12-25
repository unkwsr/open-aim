#include "av/assets/image.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <thread>
#include <vector>

namespace av::assets {
namespace {

float to_linear(float value) { return value <= .04045f ? value / 12.92f : std::pow((value + .055f) / 1.055f, 2.4f); }
float to_srgb(float value)
{
    return value <= .0031308f ? value * 12.92f : 1.055f * std::pow(value, 1.0f / 2.4f) - .055f;
}

// A byte as an amount of light and back. The way back looks up which byte's range an amount falls into: the same
// result as the formulas for every float, without a pow per pixel.
class Curve {
public:
    explicit Curve(bool color)
    {
        const auto level = [&](float value) { return static_cast<int>(std::lround((color ? to_srgb(value) : value) * 255)); };
        for (int i = 0; i < 256; ++i) {
            amounts[i] = color ? to_linear(i / 255.0f) : i / 255.0f;
            auto low = std::uint32_t{0}, high = std::bit_cast<std::uint32_t>(1.0f); // floats in order, as their bits
            while (low < high) {
                const auto middle = low + (high - low) / 2;
                if (level(std::bit_cast<float>(middle)) >= i) high = middle;
                else low = middle + 1;
            }
            starts_[i] = std::bit_cast<float>(low);
        }
        starts_[256] = 2;
        for (int i = 0, at = 0; i <= steps; ++i) {
            while (starts_[at + 1] <= static_cast<float>(i) / steps) ++at;
            near_[i] = static_cast<std::uint8_t>(at);
        }
    }
    std::uint8_t byte(float amount) const
    {
        unsigned at = near_[static_cast<unsigned>(std::clamp(amount, 0.0f, 1.0f) * steps)];
        return static_cast<std::uint8_t>(at + (starts_[at + 1] <= amount)); // a step is smaller than any byte's range
    }

    std::array<float, 256> amounts{};

private:
    static constexpr int steps = 65536;
    std::array<float, 257> starts_{}; // the smallest amount that rounds to this byte
    std::array<std::uint8_t, steps + 1> near_{};
};

// Half the size in both directions, the usual case: the same sums as below without the loops around them.
void halve_rows(const std::array<const Curve*, 4>& curves, const TextureMip& src, TextureMip& dst, unsigned first, unsigned last)
{
    const auto pitch = std::size_t{src.width} * 4;
    for (unsigned y = first; y < last; ++y) {
        const auto* a = src.bytes.data() + pitch * (std::size_t{y} * 2);
        const auto* b = a + pitch;
        auto* out = dst.bytes.data() + std::size_t{y} * dst.width * 4;
        const auto channel = [&](unsigned c) {
            const auto& amount = curves[c]->amounts;
            out[c] = curves[c]->byte((amount[a[c]] + amount[a[c + 4]] + amount[b[c]] + amount[b[c + 4]]) / 4);
        };
        for (unsigned x = 0; x < dst.width; ++x, a += 8, b += 8, out += 4) {
            channel(0);
            channel(1);
            channel(2);
            channel(3);
        }
    }
}

} // namespace

std::vector<TextureMip> smaller_mips(const TextureMip& picture, bool color)
{
    static const Curve light(true), plain(false);
    if (picture.bytes.size() != std::size_t{picture.width} * picture.height * 4) throw std::runtime_error("Mips need an RGBA8 picture");
    std::vector<TextureMip> mips;
    const std::array<const Curve*, 4> curves{color ? &light : &plain, color ? &light : &plain, color ? &light : &plain, &plain};
    while (true) {
        const auto& src = mips.empty() ? picture : mips.back();
        if (src.width <= 1 && src.height <= 1) return mips;
        TextureMip dst{std::max(1u, src.width / 2), std::max(1u, src.height / 2), {}};
        dst.bytes.resize(std::size_t{dst.width} * dst.height * 4);
        const bool even = src.width == dst.width * 2 && src.height == dst.height * 2;
        std::atomic<unsigned> next{0};
        const auto rows = [&] {
            constexpr unsigned some = 32;
            for (unsigned first = next.fetch_add(some); first < dst.height; first = next.fetch_add(some)) {
                if (even) { halve_rows(curves, src, dst, first, std::min(first + some, dst.height)); continue; }
                for (unsigned y = first; y < std::min(first + some, dst.height); ++y) {
                    const unsigned y0 = y * src.height / dst.height, y1 = (y + 1) * src.height / dst.height;
                    auto* out = dst.bytes.data() + std::size_t{y} * dst.width * 4;
                    for (unsigned x = 0; x < dst.width; ++x) {
                        const unsigned x0 = x * src.width / dst.width, x1 = (x + 1) * src.width / dst.width;
                        const auto count = static_cast<float>((x1 - x0) * (y1 - y0));
                        std::array<float, 4> sum{};
                        for (unsigned sy = y0; sy < y1; ++sy) {
                            const auto* in = src.bytes.data() + (std::size_t{sy} * src.width + x0) * 4;
                            for (unsigned sx = x0; sx < x1; ++sx, in += 4)
                                for (unsigned c = 0; c < 4; ++c) sum[c] += curves[c]->amounts[in[c]];
                        }
                        for (unsigned c = 0; c < 4; ++c) *out++ = curves[c]->byte(sum[c] / count);
                    }
                }
            }
        };
        {
            std::vector<std::jthread> workers;
            for (unsigned i = 1; i < std::min(4u, std::thread::hardware_concurrency()) && dst.height >= 128; ++i) workers.emplace_back(rows);
            rows();
        }
        mips.push_back(std::move(dst));
    }
}

void build_mips(Texture& texture, bool color)
{
    if (texture.format != TextureFormat::rgba8 || texture.mips.size() != 1) throw std::runtime_error("Mips need one RGBA8 level");
    auto smaller = smaller_mips(texture.mips.front(), color);
    std::ranges::move(smaller, std::back_inserter(texture.mips));
}

} // namespace av::assets
