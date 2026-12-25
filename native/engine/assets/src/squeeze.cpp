// The game keeps its pictures in 4x4 blocks: a few colors and an index per pixel (BC1, and BC4 for the two halves of a
// normal map). Our packs hold them unpacked to RGBA8, eight or four times as large, and Zstandard can't see the blocks.
// squeeze finds the blocks again. Nothing is rounded: a block that doesn't come out exactly is stored as it is.
//
// A squeezed picture is u8 how[4], one Plane per channel, then the streams of each.
#include "squeeze.hpp"

#include <zstd.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <optional>
#include <stdexcept>

namespace av::assets {
namespace {

using u8 = std::uint8_t;
using Buffer = std::vector<u8>;
using Color = std::array<u8, 3>;

enum Plane : u8 {
    plane_constant, // one byte
    plane_bc4,      // u8 kind per block, 2 ends per block of kind 0, 6 index bytes per block of kind 0, 16 bytes per block of kind 1
    plane_bc4_near, // the same, colors in between rounded to the nearest value instead of down
    plane_normal_z, // blue of a normal map, follows from red and green
    plane_rgb,      // red, green and blue together: u8 kind per block, 4 bytes of ends (kind 0), 4 index bytes (kinds 0 and 1),
                    // 4 colors (kind 1), 16 colors (kind 2)
    plane_none,     // part of the plane_rgb before it
};

[[noreturn]] void damaged() { throw std::runtime_error("damaged squeezed picture"); }

class Reader {
public:
    explicit Reader(std::span<const u8> bytes) : bytes_(bytes) {}
    std::span<const u8> take(std::uint64_t n)
    {
        if (n > bytes_.size() - at_) damaged();
        const auto out = bytes_.subspan(at_, static_cast<std::size_t>(n));
        at_ += static_cast<std::size_t>(n);
        return out;
    }
    template <class T> T number()
    {
        T value;
        std::memcpy(&value, take(sizeof(T)).data(), sizeof(T));
        return value;
    }
    bool done() const { return at_ == bytes_.size(); }

private:
    std::span<const u8> bytes_;
    std::size_t at_{};
};

template <class T> void append(Buffer& out, T value)
{
    const auto* bytes = reinterpret_cast<const u8*>(&value);
    out.insert(out.end(), bytes, bytes + sizeof(T));
}

void append(Buffer& out, const Buffer& more) { out.insert(out.end(), more.begin(), more.end()); }

// ---- the block formats

constexpr int widen5(int v) { return (v << 3) | (v >> 2); }
constexpr int widen6(int v) { return (v << 2) | (v >> 4); }
constexpr int widen(int channel, int v) { return channel == 1 ? widen6(v) : widen5(v); }
constexpr int narrow(int channel, int v) { return channel == 1 ? v >> 2 : v >> 3; }

constexpr std::array<int, 3> split565(unsigned v) { return {int(v >> 11), int(v >> 5 & 63), int(v & 31)}; }

std::array<Color, 4> bc1_palette(unsigned a, unsigned b)
{
    std::array<Color, 4> out{};
    const auto from = split565(a), to = split565(b);
    for (int c = 0; c < 3; ++c) {
        const int x = widen(c, from[c]), y = widen(c, to[c]);
        out[0][c] = u8(x);
        out[1][c] = u8(y);
        out[2][c] = u8(a > b ? (2 * x + y) / 3 : (x + y) / 2);
        out[3][c] = u8(a > b ? (x + 2 * y) / 3 : 0);
    }
    return out;
}

std::array<u8, 8> bc4_palette(int a, int b, bool near)
{
    std::array<u8, 8> out{u8(a), u8(b)};
    if (a > b) {
        for (int i = 1; i < 7; ++i) out[i + 1] = u8(((7 - i) * a + i * b + (near ? 3 : 0)) / 7);
    } else {
        for (int i = 1; i < 5; ++i) out[i + 1] = u8(((5 - i) * a + i * b + (near ? 2 : 0)) / 5);
        out[6] = 0;
        out[7] = 255;
    }
    return out;
}

// floor(127 * sqrt(1 - x * x - y * y)) + 128 with x and y in -1..1, in whole numbers so that every PC agrees.
const std::vector<u8>& normal_z()
{
    static const auto table = [] {
        std::vector<u8> out(65536);
        for (int r = 0; r < 256; ++r) {
            for (int g = 0; g < 256; ++g) {
                const int x = 2 * r - 255, y = 2 * g - 255;
                const std::int64_t left = std::max(0, 65025 - x * x - y * y) * std::int64_t{16129};
                std::int64_t z = 0;
                while ((z + 1) * (z + 1) * 65025 <= left) ++z;
                out[std::size_t(r) << 8 | std::size_t(g)] = u8(z + 128);
            }
        }
        return out;
    }();
    return table;
}

// ---- finding the blocks

struct Image {
    std::span<const u8> pixels;
    unsigned width, height;
    std::size_t blocks() const { return std::size_t{width / 4} * (height / 4); }
    const u8* pixel(std::size_t block, unsigned i) const
    {
        const auto across = width / 4;
        return pixels.data() + ((block / across * 4 + i / 4) * width + block % across * 4 + i % 4) * 4;
    }
};

struct Ends {
    unsigned a, b;
};

// Two ends whose BC1 palette holds all these colors (at most 4, sorted), if there are any.
std::optional<Ends> find_bc1(std::vector<Color> colors)
{
    const auto pack = [](const std::array<int, 3>& c) { return unsigned(c[0] << 11 | c[1] << 5 | c[2]); };
    const auto as_end = [&](const Color& color) -> std::optional<unsigned> {
        std::array<int, 3> out;
        for (int c = 0; c < 3; ++c) {
            out[c] = narrow(c, color[c]);
            if (widen(c, out[c]) != color[c]) return std::nullopt;
        }
        return pack(out);
    };
    const auto holds = [&](unsigned a, unsigned b) {
        const auto palette = bc1_palette(a, b);
        return std::ranges::all_of(colors, [&](const Color& c) { return std::ranges::find(palette, c) != palette.end(); });
    };
    // Both ends in the picture.
    for (std::size_t i = 0; i < colors.size(); ++i) {
        const auto a = as_end(colors[i]);
        if (!a) continue;
        for (std::size_t j = i; j < colors.size(); ++j) {
            const auto b = as_end(colors[j]);
            if (!b) continue;
            if (holds(std::max(*a, *b), std::min(*a, *b))) return Ends{std::max(*a, *b), std::min(*a, *b)};
            if (holds(std::min(*a, *b), std::max(*a, *b))) return Ends{std::min(*a, *b), std::max(*a, *b)};
        }
    }
    if (colors.size() < 2 || colors.size() > 3) return std::nullopt;
    // An end that no pixel uses: put the colors on the line in order and look each channel's ends up.
    using Pairs = std::vector<std::array<u8, 2>>;
    static const auto known = [] { // [green][first two places on the line][their values] -> ends
        auto out = std::make_unique<std::array<std::array<std::array<Pairs, 65536>, 6>, 2>>();
        for (int green = 0; green < 2; ++green)
            for (int a = 0; a < (green ? 64 : 32); ++a)
                for (int b = 0; b < (green ? 64 : 32); ++b) {
                    const int x = widen(green, a), y = widen(green, b);
                    const std::array<int, 4> line{x, (2 * x + y) / 3, (x + 2 * y) / 3, y};
                    for (int i = 0, pair = 0; i < 4; ++i)
                        for (int j = i + 1; j < 4; ++j, ++pair)
                            (*out)[green][pair][line[i] << 8 | line[j]].push_back({u8(a), u8(b)});
                }
        return out;
    }();
    int widest = 0, range = -1;
    for (int c = 0; c < 3; ++c) {
        const auto [low, high] = std::ranges::minmax(colors, {}, [&](const Color& v) { return v[c]; });
        if (high[c] - low[c] > range) range = high[c] - low[c], widest = c;
    }
    std::ranges::sort(colors, {}, [&](const Color& v) { return v[widest]; });
    struct Places { int pair, third; };
    static constexpr std::array<Places, 6> two{{{2, 0}, {0, 0}, {1, 0}, {4, 0}, {5, 0}, {3, 0}}};
    static constexpr std::array<Places, 4> three{{{0, 2}, {3, 3}, {0, 3}, {1, 3}}};
    const auto try_places = [&](const Places& places) -> std::optional<Ends> {
        std::array<int, 3> a{}, b{};
        for (int c = 0; c < 3; ++c) {
            bool found = false;
            for (const auto& [p, q] : (*known)[c == 1][places.pair][colors[0][c] << 8 | colors[1][c]]) {
                const int x = widen(c, p), y = widen(c, q);
                if (colors.size() == 3 && colors[2][c] != (places.third == 2 ? (x + 2 * y) / 3 : y)) continue;
                a[c] = p, b[c] = q, found = true;
                break;
            }
            if (!found) return std::nullopt;
        }
        const auto x = pack(a), y = pack(b);
        if (!holds(std::max(x, y), std::min(x, y))) return std::nullopt;
        return Ends{std::max(x, y), std::min(x, y)};
    };
    for (const auto& places : colors.size() == 2 ? std::span<const Places>(two) : std::span<const Places>(three))
        if (const auto ends = try_places(places)) return ends;
    return std::nullopt;
}

std::optional<Buffer> squeeze_rgb(const Image& image)
{
    Buffer kinds, ends, indices, few, many;
    std::size_t misses = 0;
    for (std::size_t block = 0; block < image.blocks(); ++block) {
        std::array<Color, 16> pixels;
        for (unsigned i = 0; i < 16; ++i) std::memcpy(pixels[i].data(), image.pixel(block, i), 3);
        std::vector<Color> colors(pixels.begin(), pixels.end());
        std::ranges::sort(colors);
        colors.erase(std::ranges::unique(colors).begin(), colors.end());
        std::array<Color, 4> palette{};
        if (colors.size() > 4) {
            kinds.push_back(2);
            for (const auto& c : pixels) many.insert(many.end(), c.begin(), c.end());
            if (++misses > image.blocks() / 4) return std::nullopt; // channel by channel is better
            continue;
        }
        if (const auto found = find_bc1(colors)) {
            kinds.push_back(0);
            append(ends, static_cast<std::uint16_t>(found->a));
            append(ends, static_cast<std::uint16_t>(found->b));
            palette = bc1_palette(found->a, found->b);
        } else {
            kinds.push_back(1);
            std::ranges::copy(colors, palette.begin());
            for (const auto& c : palette) few.insert(few.end(), c.begin(), c.end());
        }
        std::uint32_t bits = 0;
        for (unsigned i = 0; i < 16; ++i)
            bits |= std::uint32_t(std::ranges::find(palette, pixels[i]) - palette.begin()) << (2 * i);
        append(indices, bits);
    }
    for (const auto* more : {&ends, &indices, &few, &many}) append(kinds, *more);
    return kinds;
}

std::optional<Ends> find_bc4(std::span<const u8> values, bool near)
{
    if (values.size() > 8) return std::nullopt;
    using Mask = std::array<std::uint64_t, 4>; // one bit per value
    static const auto known = [] {
        std::array<std::vector<Mask>, 2> out;
        for (int mode = 0; mode < 2; ++mode) {
            out[mode].resize(65536);
            for (int i = 0; i < 65536; ++i)
                for (const u8 v : bc4_palette(i >> 8, i & 255, mode != 0)) out[mode][i][v >> 6] |= 1ull << (v & 63);
        }
        return out;
    }();
    Mask need{};
    for (const u8 v : values) need[v >> 6] |= 1ull << (v & 63);
    const auto holds = [&](int a, int b) {
        const auto& has = known[near][a << 8 | b];
        return !((need[0] & ~has[0]) | (need[1] & ~has[1]) | (need[2] & ~has[2]) | (need[3] & ~has[3]));
    };
    const int low = values.front(), high = values.back();
    if (low == high) return Ends{unsigned(low), unsigned(low)};
    // Neighbors on a line of so many steps are at least its length / steps apart, rounded down: a small gap between two
    // values means a short line, and longer ones need no try.
    const auto longest = [](std::span<const u8> on_line, int steps) {
        int gap = 255;
        for (std::size_t i = 1; i < on_line.size(); ++i) gap = std::min(gap, on_line[i] - on_line[i - 1]);
        return steps * gap + steps - 1;
    };
    // Ends that no pixel uses lie further out, so widen step by step.
    const int most = std::min(low + 255 - high, longest(values, 7) - (high - low));
    for (int extra = 0; extra <= most; ++extra)
        for (int up = std::max(0, extra - low); up <= std::min(extra, 255 - high); ++up)
            if (holds(high + up, low - (extra - up))) return Ends{unsigned(high + up), unsigned(low - (extra - up))};
    // The other kind has 0 and 255 on top of six values.
    std::vector<u8> inner;
    for (const u8 v : values)
        if (v != 0 && v != 255) inner.push_back(v);
    if (inner.empty()) return Ends{0, 255};
    const int first = inner.front(), last = inner.back();
    const int most_inner = std::min(first + 255 - last, longest(inner, 5) - (last - first));
    for (int extra = 0; extra <= most_inner; ++extra)
        for (int up = std::max(0, extra - first); up <= std::min(extra, 255 - last); ++up)
            if (holds(first - (extra - up), last + up)) return Ends{unsigned(first - (extra - up)), unsigned(last + up)};
    return std::nullopt;
}

// step: look at only every step-th block, to compare the two ways of rounding.
Buffer squeeze_channel(const Image& image, int channel, bool near, std::size_t step = 1)
{
    Buffer kinds, ends, indices, plain;
    for (std::size_t block = 0; block < image.blocks(); block += step) {
        std::array<u8, 16> pixels;
        for (unsigned i = 0; i < 16; ++i) pixels[i] = image.pixel(block, i)[channel];
        auto values = pixels;
        std::ranges::sort(values);
        const auto found = find_bc4({values.begin(), std::ranges::unique(values).begin()}, near);
        kinds.push_back(found ? 0 : 1);
        if (!found) {
            plain.insert(plain.end(), pixels.begin(), pixels.end());
            continue;
        }
        ends.push_back(u8(found->a));
        ends.push_back(u8(found->b));
        const auto palette = bc4_palette(int(found->a), int(found->b), near);
        std::uint64_t bits = 0;
        for (unsigned i = 0; i < 16; ++i)
            bits |= std::uint64_t(std::ranges::find(palette, pixels[i]) - palette.begin()) << (3 * i);
        for (int i = 0; i < 6; ++i) indices.push_back(u8(bits >> (8 * i)));
    }
    for (const auto* more : {&ends, &indices, &plain}) append(kinds, *more);
    return kinds;
}

std::size_t packed_size(std::span<const u8> bytes)
{
    Buffer out(ZSTD_compressBound(bytes.size()));
    const auto size = ZSTD_compress(out.data(), out.size(), bytes.data(), bytes.size(), 3);
    return ZSTD_isError(size) ? bytes.size() : size;
}

// ---- and back

void unsqueeze_rgb(Reader& in, const Image& image, u8* out)
{
    const auto blocks = image.blocks();
    const auto kinds = in.take(blocks);
    std::array<std::size_t, 3> amount{};
    for (const u8 kind : kinds) {
        if (kind > 2) damaged();
        ++amount[kind];
    }
    const auto* ends = in.take(amount[0] * 4).data();
    const auto* indices = in.take((amount[0] + amount[1]) * 4).data();
    const auto* few = in.take(amount[1] * 12).data();
    const auto* many = in.take(amount[2] * 48).data();
    for (std::size_t block = 0; block < blocks; ++block) {
        auto* to = out + (image.pixel(block, 0) - image.pixels.data());
        const auto row = std::size_t{image.width} * 4;
        if (kinds[block] == 2) {
            for (unsigned i = 0; i < 16; ++i, many += 3) std::memcpy(to + i / 4 * row + i % 4 * 4, many, 3);
            continue;
        }
        std::array<Color, 4> palette;
        if (kinds[block] == 0) {
            std::uint16_t pair[2];
            std::memcpy(pair, ends, 4);
            ends += 4;
            palette = bc1_palette(pair[0], pair[1]);
        } else {
            std::memcpy(palette.data(), few, 12);
            few += 12;
        }
        std::uint32_t bits;
        std::memcpy(&bits, indices, 4);
        indices += 4;
        for (unsigned i = 0; i < 16; ++i, bits >>= 2) {
            auto* p = to + i / 4 * row + i % 4 * 4;
            const auto& c = palette[bits & 3];
            p[0] = c[0], p[1] = c[1], p[2] = c[2];
        }
    }
}

void unsqueeze_channel(Reader& in, const Image& image, u8* out, bool near)
{
    const auto blocks = image.blocks();
    const auto kinds = in.take(blocks);
    std::array<std::size_t, 2> amount{};
    for (const u8 kind : kinds) {
        if (kind > 1) damaged();
        ++amount[kind];
    }
    const auto* ends = in.take(amount[0] * 2).data();
    const auto* indices = in.take(amount[0] * 6).data();
    const auto* plain = in.take(amount[1] * 16).data();
    for (std::size_t block = 0; block < blocks; ++block) {
        auto* to = out + (image.pixel(block, 0) - image.pixels.data());
        const auto row = std::size_t{image.width} * 4;
        if (kinds[block]) {
            for (unsigned i = 0; i < 16; ++i) to[i / 4 * row + i % 4 * 4] = *plain++;
            continue;
        }
        const auto palette = bc4_palette(ends[0], ends[1], near);
        ends += 2;
        std::uint64_t bits = 0;
        std::memcpy(&bits, indices, 6);
        indices += 6;
        for (unsigned i = 0; i < 16; ++i, bits >>= 3) to[i / 4 * row + i % 4 * 4] = palette[bits & 7];
    }
}

} // namespace

std::vector<std::uint8_t> squeeze(std::span<const std::uint8_t> pixels, unsigned width, unsigned height)
{
    if (width < 16 || height < 16 || width % 4 || height % 4 || pixels.size() != std::size_t{width} * height * 4) return {};
    const Image image{pixels, width, height};
    std::array<u8, 4> how{};
    std::array<Buffer, 4> streams;
    std::array<bool, 4> constant;
    bool is_normal = true;
    const auto& z = normal_z();
    constant.fill(true);
    for (std::size_t i = 0; i < pixels.size(); i += 4) {
        const auto* p = &pixels[i];
        for (int c = 0; c < 4; ++c) constant[c] = constant[c] && p[c] == pixels[c];
        is_normal = is_normal && p[2] == z[std::size_t(p[0]) << 8 | p[1]];
    }
    const auto channel = [&](int c) {
        if (constant[c]) {
            how[c] = plane_constant;
            streams[c] = {image.pixels[c]};
            return;
        }
        if (c == 2 && is_normal) {
            how[c] = plane_normal_z;
            streams[c].clear();
            return;
        }
        const auto step = image.blocks() / 4096 + 1;
        const bool near = squeeze_channel(image, c, true, step).size() < squeeze_channel(image, c, false, step).size();
        how[c] = near ? plane_bc4_near : plane_bc4;
        streams[c] = squeeze_channel(image, c, near);
    };
    channel(3);
    auto together = squeeze_rgb(image);
    // Almost every block fits as one: don't try the channels, they are bigger.
    std::size_t apart = 0;
    if (!together || packed_size(*together) > image.blocks() / 2) {
        for (int c = 0; c < 3; ++c) {
            channel(c);
            apart += packed_size(streams[c]);
        }
    }
    if (together && (!apart || packed_size(*together) <= apart)) {
        how[0] = plane_rgb;
        how[1] = how[2] = plane_none;
        streams[0] = std::move(*together);
        streams[1].clear();
        streams[2].clear();
    }
    Buffer out(how.begin(), how.end());
    for (const auto& stream : streams) append(out, stream);
    if (packed_size(out) >= packed_size(pixels)) return {};
    return out;
}

void unsqueeze(std::span<const std::uint8_t> squeezed, unsigned width, unsigned height, std::span<std::uint8_t> pixels)
{
    const auto count = std::size_t{width} * height;
    if (!count || width % 4 || height % 4 || pixels.size() != count * 4) damaged();
    Reader in(squeezed);
    const auto how = in.number<std::array<u8, 4>>();
    auto* out = pixels.data();
    const Image image{pixels, width, height};
    for (int c = 0; c < 4; ++c) {
        switch (how[c]) {
        case plane_constant: {
            const auto value = in.number<u8>();
            for (std::size_t i = 0; i < count; ++i) out[i * 4 + c] = value;
            break;
        }
        case plane_bc4:
        case plane_bc4_near: unsqueeze_channel(in, image, out + c, how[c] == plane_bc4_near); break;
        case plane_normal_z: {
            if (c != 2) damaged();
            const auto& z = normal_z();
            for (std::size_t i = 0; i < count; ++i) out[i * 4 + 2] = z[std::size_t(out[i * 4]) << 8 | out[i * 4 + 1]];
            break;
        }
        case plane_rgb:
            if (c != 0 || how[1] != plane_none || how[2] != plane_none) damaged();
            unsqueeze_rgb(in, image, out);
            break;
        case plane_none:
            if (how[0] != plane_rgb || c == 0 || c == 3) damaged();
            break;
        default: damaged();
        }
    }
    if (!in.done()) damaged();
}

} // namespace av::assets
