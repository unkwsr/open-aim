#pragma once

#include <glm/vec3.hpp>

namespace av::agents {

struct HeadCapsule {
    glm::vec3 center{};
    glm::vec3 axis{};
    float radius{}, half_length{};
};

}
