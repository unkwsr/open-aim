#include "../../engine/render/viewmodel/tangents.hpp"

#include <doctest/doctest.h>

#include <array>

using av::render::tangents::Builder;

namespace {
void near(glm::vec3 a, glm::vec3 b)
{
    for (int k = 0; k < 3; ++k) CHECK(a[k] == doctest::Approx(b[k]).epsilon(1e-4));
}
constexpr std::array<std::uint16_t, 6> square{0, 1, 2, 2, 1, 3};
} // namespace

TEST_CASE("Tangents run along the picture, the third axis against its rows")
{
    // A square looking at +z, the picture's u to the right and its rows downwards, and the same one mirrored.
    const std::array<glm::vec3, 4> at{{{0, 0, 0}, {1, 0, 0}, {0, -1, 0}, {1, -1, 0}}};
    const std::array<glm::vec3, 4> up{{{0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}}};
    for (const float side : {1.f, -1.f}) {
        const std::array<glm::vec2, 4> uv{{{0, 0}, {side, 0}, {0, 1}, {side, 1}}};
        Builder frame(at, up, uv);
        frame.add(square);
        for (std::size_t i = 0; i < 4; ++i) {
            const auto t = frame.at(i);
            near(glm::vec3{t}, {side, 0, 0});
            near(glm::cross(up[i], glm::vec3{t}) * t.w, {0, 1, 0});
        }
    }
}

TEST_CASE("Tangents stay across the vertex normal and zero without a usable picture")
{
    const std::array<glm::vec3, 4> at{{{0, 0, 0}, {1, 0, 0}, {0, -1, 0}, {1, -1, 0}}};
    const auto lean = glm::normalize(glm::vec3{.5f, 0, 1});
    const std::array<glm::vec3, 4> normal{{lean, lean, lean, lean}};
    const std::array<glm::vec2, 4> uv{{{0, 0}, {1, 0}, {0, 1}, {1, 1}}}, flat{};
    Builder frame(at, normal, uv);
    frame.add(square);
    CHECK(glm::dot(glm::vec3{frame.at(0)}, lean) == doctest::Approx(0).epsilon(1e-4));
    CHECK(glm::length(glm::vec3{frame.at(0)}) == doctest::Approx(1));
    Builder none(at, normal, flat);
    none.add(square);
    CHECK(none.at(1) == glm::vec4{0});
}
