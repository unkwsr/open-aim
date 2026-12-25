#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace aimval {

// How light a place of a map is, for guns with the shaders of their game: a grid made once per map
// (AIMVAL_GUN_LIGHT_BAKE with --shot), looked up every frame and followed softly while the player walks.
class GunLight {
public:
    struct Spot {
        glm::vec3 eye{0};
        std::array<float, 4> light{1, 1, 1, -1}; // hue at brightness 1, then the brightness
    };
    static constexpr float cell = 2.f; // meters
    static constexpr std::array<float, 4> none{1, 1, 1, -1}; // no grid: the light all guns get

    // Quiet when the map has no grid.
    static GunLight load(const std::filesystem::path& root, std::string_view map);
    static void save(const std::filesystem::path& file, const std::vector<Spot>& spots);
    explicit GunLight(const std::vector<Spot>& spots = {});

    // Between the four columns around the eye, each at the height nearest to it.
    [[nodiscard]] std::array<float, 4> at(glm::vec3 eye) const;
    // The same, a third of a second behind; a jump of more than 8 meters is a new place at once.
    [[nodiscard]] std::array<float, 4> follow(glm::vec3 eye, double seconds);
    [[nodiscard]] bool empty() const { return columns_.empty(); }

private:
    struct Level {
        float height;
        glm::vec4 light;
    };
    static std::int64_t key(int x, int z) { return (static_cast<std::int64_t>(x) << 32) ^ static_cast<std::uint32_t>(z); }
    std::unordered_map<std::int64_t, std::vector<Level>> columns_;
    glm::vec3 last_eye_{0};
    double last_seconds_{-1};
    glm::vec4 now_{0};
};

}
