#include "scene_script.hpp"

#include "av/core/json.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string_view>

namespace aimval {
namespace {

double finite_number(const nlohmann::json& value, const char* field)
{
    if (!value.is_number()) {
        throw std::runtime_error(std::string("Scene script field must be a number: ") + field);
    }
    const double number = value.get<double>();
    if (!std::isfinite(number)) {
        throw std::runtime_error(std::string("Scene script field must be finite: ") + field);
    }
    return number;
}

std::string non_empty_string(const nlohmann::json& value, const char* field)
{
    if (!value.is_string()) {
        throw std::runtime_error(std::string("Scene script field must be a string: ") + field);
    }
    const auto text = value.get<std::string>();
    if (text.empty()) {
        throw std::runtime_error(std::string("Scene script field must be non-empty: ") + field);
    }
    return text;
}

void validate_shot_name(std::string_view name)
{
    if (name.find('/') != std::string_view::npos ||
        name.find('\\') != std::string_view::npos ||
        name.find(':') != std::string_view::npos ||
        name.find("..") != std::string_view::npos) {
        throw std::runtime_error("Scene script shot name must be a plain file stem: " +
                                 std::string(name));
    }
}

SceneStep parse_step(const nlohmann::json& item)
{
    if (!item.is_object()) {
        throw std::runtime_error("Scene script step must be a JSON object");
    }
    if (!item.contains("at")) {
        throw std::runtime_error("Scene script step missing 'at'");
    }
    SceneStep step;
    step.at = finite_number(item.at("at"), "at");
    if (step.at < 0.0) {
        throw std::runtime_error("Scene script step 'at' must be >= 0");
    }

    int actions = 0;
    if (item.contains("press")) {
        ++actions;
        step.kind = SceneStep::Kind::press;
        step.action = non_empty_string(item.at("press"), "press");
        step.duration = 0.1;
    }
    if (item.contains("hold")) {
        ++actions;
        step.kind = SceneStep::Kind::hold;
        step.action = non_empty_string(item.at("hold"), "hold");
        if (!item.contains("for")) {
            throw std::runtime_error("Scene script 'hold' step requires 'for'");
        }
        step.duration = finite_number(item.at("for"), "for");
        if (step.duration <= 0.0) {
            throw std::runtime_error("Scene script 'for' must be > 0");
        }
    }
    if (item.contains("look")) {
        ++actions;
        step.kind = SceneStep::Kind::look;
        const auto& look = item.at("look");
        if (!look.is_object()) {
            throw std::runtime_error("Scene script 'look' must be an object");
        }
        for (const auto& [key, val] : look.items()) {
            if (key == "yaw") {
                step.yaw = finite_number(val, "look.yaw");
            } else if (key == "pitch") {
                step.pitch = finite_number(val, "look.pitch");
            } else {
                throw std::runtime_error("Unknown scene script 'look' field: " + key);
            }
        }
    }
    if (item.contains("wheel")) {
        // Mouse wheel notches, positive for wheel up (InputSample::wheel).
        ++actions;
        step.kind = SceneStep::Kind::wheel;
        const auto notches = finite_number(item.at("wheel"), "wheel");
        if (notches == 0.0 || notches != std::trunc(notches) || std::abs(notches) > 10.0) {
            throw std::runtime_error("Scene script 'wheel' must be a whole number of notches (-10..10, not 0)");
        }
        step.wheel = static_cast<int>(notches);
    }
    if (item.contains("shot")) {
        ++actions;
        step.kind = SceneStep::Kind::shot;
        step.name = non_empty_string(item.at("shot"), "shot");
        validate_shot_name(step.name);
    }
    if (item.contains("end")) {
        ++actions;
        step.kind = SceneStep::Kind::end;
        if (!item.at("end").is_boolean()) {
            throw std::runtime_error("Scene script 'end' must be a boolean");
        }
        step.end_flag = item.at("end").get<bool>();
    }

    if (actions != 1) {
        throw std::runtime_error("Scene script step must specify exactly one action");
    }
    for (const auto& [key, _] : item.items()) {
        if (key == "at" || key == "press" || key == "hold" || key == "for" ||
            key == "look" || key == "wheel" || key == "shot" || key == "end") {
            if (key == "for" && step.kind != SceneStep::Kind::hold) {
                throw std::runtime_error("Scene script 'for' is only valid with 'hold'");
            }
            continue;
        }
        throw std::runtime_error("Unknown scene script step field: " + key);
    }
    return step;
}

}

SceneScript load_scene_script(const std::filesystem::path& path)
{
    const auto doc = av::read_json(path);
    if (!doc.is_object()) {
        throw std::runtime_error("Scene script must be a JSON object");
    }
    SceneScript script;
    if (doc.contains("size")) {
        const auto& size = doc.at("size");
        if (!size.is_array() || size.size() != 2 ||
            !size[0].is_number_integer() || !size[1].is_number_integer()) {
            throw std::runtime_error("Scene script 'size' must be [width, height]");
        }
        const auto w = size[0].get<long long>();
        const auto h = size[1].get<long long>();
        if (w < 640 || w > 7680 || h < 480 || h > 4320) {
            throw std::runtime_error("Scene script 'size' is outside the supported range (640x480..7680x4320)");
        }
        script.size = {static_cast<unsigned>(w), static_cast<unsigned>(h)};
    }
    if (!doc.contains("steps") || !doc.at("steps").is_array()) {
        throw std::runtime_error("Scene script must contain a 'steps' array");
    }
    for (const auto& item : doc.at("steps")) {
        script.steps.push_back(parse_step(item));
    }
    std::stable_sort(script.steps.begin(), script.steps.end(), [](const SceneStep& a, const SceneStep& b) {
        return a.at < b.at;
    });
    return script;
}

SceneScriptRunner::SceneScriptRunner(SceneScript script, const nlohmann::json& binds)
{
    steps_.reserve(script.steps.size());
    for (auto& step : script.steps) {
        if (step.kind == SceneStep::Kind::press || step.kind == SceneStep::Kind::hold) {
            const auto it = binds.find(step.action);
            if (it == binds.end() || !it->is_array() || it->empty()) {
                throw std::runtime_error("Unknown bind action in scene script: " + step.action);
            }
            step.vk = it->at(0).get<unsigned>();
        }
        steps_.push_back({std::move(step)});
    }
}

av::InputSample SceneScriptRunner::step_input(double now, double degrees_per_count)
{
    av::InputSample sample;
    double yaw_delta = 0.0;
    double pitch_delta = 0.0;
    for (auto& state : steps_) {
        if (state.done || now < state.step.at) {
            continue;
        }
        if (state.step.kind == SceneStep::Kind::press ||
            state.step.kind == SceneStep::Kind::hold) {
            if (!state.pressed) {
                state.pressed = true;
                state.release_at = state.step.at + state.step.duration;
                if (++held_counts_[state.step.vk] == 1) {
                    sample.edges.push_back({state.step.vk, true, 0});
                }
            }
        } else if (state.step.kind == SceneStep::Kind::look) {
            yaw_delta += state.step.yaw;
            pitch_delta += state.step.pitch;
            state.done = true;
        } else if (state.step.kind == SceneStep::Kind::wheel) {
            sample.wheel += state.step.wheel;
            state.done = true;
        }
    }
    for (auto& state : steps_) {
        if (state.done || !state.pressed) {
            continue;
        }
        if (now >= state.release_at) {
            auto& count = held_counts_[state.step.vk];
            if (count > 0 && --count == 0) {
                sample.edges.push_back({state.step.vk, false, 0});
            }
            state.done = true;
        }
    }
    if ((yaw_delta != 0.0 || pitch_delta != 0.0) && degrees_per_count > 0.0) {
        sample.dx = -std::llround(yaw_delta / degrees_per_count);
        sample.dy = -std::llround(pitch_delta / degrees_per_count);
    }
    return sample;
}

std::vector<std::string> SceneScriptRunner::take_shots(double now)
{
    std::vector<std::string> shots;
    for (auto& state : steps_) {
        if (state.done || now < state.step.at) {
            continue;
        }
        if (state.step.kind == SceneStep::Kind::shot) {
            shots.push_back(state.step.name);
            state.done = true;
        }
    }
    return shots;
}

bool SceneScriptRunner::should_end(double now)
{
    for (auto& state : steps_) {
        if (state.done || now < state.step.at) {
            continue;
        }
        if (state.step.kind == SceneStep::Kind::end) {
            state.done = true;
            if (state.step.end_flag) {
                return true;
            }
        }
    }
    return std::ranges::all_of(steps_, [](const StepState& s) { return s.done; });
}

}
