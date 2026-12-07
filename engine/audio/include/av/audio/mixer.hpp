#pragma once

#include <filesystem>
#include <glm/vec3.hpp>
#include <memory>
#include <optional>
#include <span>

namespace av::audio {

enum class VoiceGroup { general, feedback, kill, action, ambience, remote_action, announcer,
                        ability_loop, ability_slide, ability_air,
                        remote_ability_loop, remote_ability_slide, remote_ability_air };

class Mixer {
public:
    static constexpr unsigned channels = 2;
    static constexpr unsigned sample_rate = 48000;

    explicit Mixer(bool playback = false);
    ~Mixer();
    void volume(float gain);
    void channel_gains(float effects, float announcer);
    void listener(glm::vec3 position, glm::vec3 direction);
    bool preload(const std::filesystem::path& path);
    bool play(const std::filesystem::path& path, float gain = 1, float pitch = 1,
              std::optional<glm::vec3> position = {}, VoiceGroup group = VoiceGroup::general,
              unsigned delay_ms = 0, bool looping = false);
    void stop();
    void stop(VoiceGroup group);
    void fade(VoiceGroup group, unsigned milliseconds);
    bool render(std::span<float> samples);
    [[nodiscard]] bool playback_device_open() const;

private:
    struct State;
    std::unique_ptr<State> state_;
};

bool decodes(const std::filesystem::path& path);
bool write_wave(const std::filesystem::path& path, std::span<const float> samples);

}
