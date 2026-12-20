#include "av/assets/scene.hpp"

namespace av::assets {

SceneCounts Scene::counts() const
{
    SceneCounts result{meshes.size(), nodes.size(), 0, materials.size()};
    for (const auto& mesh : meshes) {
        result.primitives += mesh.primitives.size();
    }
    return result;
}

}
