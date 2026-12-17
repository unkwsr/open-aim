#pragma once

#include "av/input/raw_input.hpp"

#include <array>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>
#include <unordered_map>
#include <vector>

namespace aimval {

struct SceneStep {
    enum class Kind { press, hold, look, wheel, shot, end };

    Kind kind{};
    double at{};
    std::string action;
    double duration{};
    unsigned vk{};
    double yaw{};
    double pitch{};
    int wheel{};
    std::string name;
    bool end_flag{};
};

struct SceneScript {
    std::array<unsigned, 2> size{1920, 1080};
    std::vector<SceneStep> steps;
};

[[nodiscard]] SceneScript load_scene_script(const std::filesystem::path& path);

class SceneScriptRunner {
public:
    SceneScriptRunner(SceneScript script, const nlohmann::json& binds);

    [[nodiscard]] av::InputSample step_input(double now, double degrees_per_count);
    [[nodiscard]] std::vector<std::string> take_shots(double now);
    [[nodiscard]] bool should_end(double now);

private:
    struct StepState {
        SceneStep step;
        bool pressed{};
        bool done{};
        double release_at{};
    };

    std::vector<StepState> steps_;
    std::unordered_map<unsigned, unsigned> held_counts_;
};

}
