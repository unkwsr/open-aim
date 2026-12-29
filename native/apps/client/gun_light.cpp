#include "gun_light.hpp"

#include "av/core/log.hpp"
#include "av/core/path_text.hpp"
#include "map_session.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <format>
#include <fstream>
#include <stdexcept>
#include <string>

namespace aimval {
namespace fs = std::filesystem;
namespace {
constexpr char magic[8] = {'A', 'V', 'G', 'L', 'I', 'G', 'H', '1'};
}

GunLight::GunLight(const std::vector<Spot>& spots)
{
    for (const auto& spot : spots) {
        const int x = static_cast<int>(std::lround(spot.eye.x / cell)), z = static_cast<int>(std::lround(spot.eye.z / cell));
        columns_[key(x, z)].push_back({spot.eye.y, {spot.light[0], spot.light[1], spot.light[2], spot.light[3]}});
    }
}

GunLight GunLight::load(const fs::path& root, std::string_view map)
{
    try {
        const char* other = std::getenv("AIMVAL_GUN_LIGHTS");
        const fs::path file = other ? fs::path(other) / (std::string(map) + ".gunlight")
                                    : map_pack(root, std::wstring(map.begin(), map.end())).replace_extension(".gunlight");
        std::ifstream in(file, std::ios::binary | std::ios::ate);
        if (!in) return GunLight{};
        const auto size = static_cast<std::size_t>(in.tellg());
        if (size < sizeof magic || (size - sizeof magic) % sizeof(Spot) || size > (std::size_t{1} << 26)) throw std::runtime_error("bad size");
        char head[8]{};
        in.seekg(0);
        in.read(head, sizeof head);
        if (std::memcmp(head, magic, sizeof magic) != 0) throw std::runtime_error("bad header");
        std::vector<Spot> spots((size - sizeof magic) / sizeof(Spot));
        in.read(reinterpret_cast<char*>(spots.data()), static_cast<std::streamsize>(spots.size() * sizeof(Spot)));
        if (!in) throw std::runtime_error("cut short");
        return GunLight(spots);
    } catch (const std::exception& e) {
        av::log(av::LogLevel::warning, std::format("No light grid for {}: {}", map, e.what()));
        return GunLight{};
    }
}

void GunLight::save(const fs::path& file, const std::vector<Spot>& spots)
{
    std::ofstream out(file, std::ios::binary);
    out.write(magic, sizeof magic);
    out.write(reinterpret_cast<const char*>(spots.data()), static_cast<std::streamsize>(spots.size() * sizeof(Spot)));
    if (!out) throw std::runtime_error("Cannot write " + av::path_text(file));
}

std::array<float, 4> GunLight::at(glm::vec3 eye) const
{
    const float x = eye.x / cell, z = eye.z / cell;
    const int x0 = static_cast<int>(std::floor(x)), z0 = static_cast<int>(std::floor(z));
    glm::vec4 sum{0};
    float weights = 0;
    for (int i = 0; i < 4; ++i) {
        const int cx = x0 + (i & 1), cz = z0 + (i >> 1);
        const auto column = columns_.find(key(cx, cz));
        if (column == columns_.end()) continue;
        const auto level = std::ranges::min_element(column->second, {}, [&](const Level& l) { return std::abs(l.height - eye.y); });
        if (std::abs(level->height - eye.y) > 2.5f) continue;
        const float weight = (1 - std::abs(x - static_cast<float>(cx))) * (1 - std::abs(z - static_cast<float>(cz))) + 1e-4f;
        sum += weight * level->light;
        weights += weight;
    }
    if (weights <= 0) return none;
    sum /= weights;
    return {sum.x, sum.y, sum.z, sum.w};
}

std::array<float, 4> GunLight::follow(glm::vec3 eye, double seconds)
{
    if (columns_.empty()) return none;
    const auto light = at(eye);
    const bool jumped = last_seconds_ < 0 || seconds < last_seconds_ || seconds - last_seconds_ > 1 || glm::distance(eye, last_eye_) > 8.f;
    if (light[3] >= 0) { // off the grid (in the air, on a roof): what it was
        const glm::vec4 want{light[0], light[1], light[2], light[3]};
        now_ = jumped || now_.w <= 0 ? want : glm::mix(want, now_, static_cast<float>(std::exp((last_seconds_ - seconds) * 3)));
    }
    last_eye_ = eye;
    last_seconds_ = seconds;
    return now_.w > 0 ? std::array<float, 4>{now_.x, now_.y, now_.z, now_.w} : none;
}

}
