#include "av/audio/mixer.hpp"

#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c>
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>
#undef STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c>

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>

namespace av::audio {
namespace {

struct Voice {
    ma_sound sound{};
    std::uint64_t serial{};
    VoiceGroup group{};
    ma_uint64 start_ms{};
    bool paused{};
    float gain = 1;
    ma_uint64 cut_until{}; // engine time in ms at which a cut voice is silent, 0: not cut

    void reset()
    {
        if (serial) {
            ma_sound_uninit(&sound);
            serial = 0;
            paused = false;
            start_ms = 0;
        }
        cut_until = 0;
    }
};

}

struct Mixer::State {
    ma_engine engine{};
    bool ready{};
    float effects = 1, announcer = 1;
    std::uint64_t serial{};
    std::array<Voice, 64> voices;
    std::array<Voice, 64> ambience;
    std::map<std::filesystem::path, std::unique_ptr<ma_sound>> cached;

    float channel_gain(VoiceGroup group) const
    {
        if (group == VoiceGroup::announcer) return announcer;
        return effects * (group == VoiceGroup::local_player || group == VoiceGroup::action
                              ? .501187f : 1.f);
    }

    ~State()
    {
        for (auto& voice : voices) {
            voice.reset();
        }
        for (auto& voice : ambience) {
            voice.reset();
        }
        for (auto& [path, sound] : cached) {
            ma_sound_uninit(sound.get());
        }
        if (ready) {
            ma_engine_uninit(&engine);
        }
    }
};

Mixer::Mixer(bool playback) : state_(std::make_unique<State>())
{
    auto config = ma_engine_config_init();
    config.channels = channels;
    config.sampleRate = sample_rate;
    config.noDevice = !playback;
    state_->ready = ma_engine_init(&config, &state_->engine) == MA_SUCCESS;
}

Mixer::~Mixer() = default;

bool Mixer::playback_device_open() const
{
    return state_->ready && ma_engine_get_device(&state_->engine) != nullptr;
}

void Mixer::volume(float gain)
{
    if (state_->ready) {
        ma_engine_set_volume(&state_->engine, std::clamp(gain, 0.f, 1.f));
    }
}

void Mixer::channel_gains(float effects, float announcer)
{
    state_->effects = std::clamp(effects, 0.f, 1.f);
    state_->announcer = std::clamp(announcer, 0.f, 1.f);
    const auto apply = [this](auto& pool) {
        for (auto& voice : pool) {
            if (voice.serial)
                ma_sound_set_volume(&voice.sound, voice.gain * state_->channel_gain(voice.group));
        }
    };
    apply(state_->voices);
    apply(state_->ambience);
}

void Mixer::listener(glm::vec3 position, glm::vec3 direction)
{
    if (state_->ready) {
        auto* engine = &state_->engine;
        ma_engine_listener_set_position(engine, 0, position.x, position.y, position.z);
        ma_engine_listener_set_direction(engine, 0, direction.x, direction.y, direction.z);
    }
}

bool Mixer::preload(const std::filesystem::path& path)
{
    if (!state_->ready) return false;
    if (state_->cached.contains(path)) return true;
    auto sound = std::make_unique<ma_sound>();
    if (ma_sound_init_from_file_w(&state_->engine, path.c_str(),
        MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, nullptr, sound.get())
        != MA_SUCCESS) return false;
    // Keep a reference to decoded PCM even when the last playing voice finishes.
    state_->cached.emplace(path, std::move(sound));
    return true;
}

bool Mixer::play(const std::filesystem::path& path, float gain, float pitch,
                 std::optional<glm::vec3> position, VoiceGroup group, unsigned delay_ms,
                 bool looping, double offset_seconds, unsigned stop_after_ms)
{
    if (!state_->ready) {
        return false;
    }
    if (group == VoiceGroup::kill || group == VoiceGroup::announcer) {
        stop(group);
    }
    auto& pool = group == VoiceGroup::ambience ? state_->ambience : state_->voices;
    Voice* free = nullptr;
    Voice* oldest = nullptr;
    Voice* oldest_feedback = nullptr;
    unsigned active_feedback = 0;
    const auto now = ma_engine_get_time_in_milliseconds(&state_->engine);
    for (auto& voice : pool) {
        if (voice.serial && (ma_sound_at_end(&voice.sound) || (voice.cut_until && now >= voice.cut_until))) {
            voice.reset();
        }
        if (!voice.serial) {
            free = &voice;
        } else if (voice.group == VoiceGroup::feedback) {
            ++active_feedback;
            if (!oldest_feedback || voice.serial < oldest_feedback->serial) {
                oldest_feedback = &voice;
            }
        }
        if (!oldest || voice.serial < oldest->serial) {
            oldest = &voice;
        }
    }
    // Upstream app/site/aim-audio/hit-feedback.mjs:41-66 @ f74986c.
    auto& voice = *(group == VoiceGroup::feedback && active_feedback >= 16 ? oldest_feedback :
                    free ? free : oldest);
    voice.reset();
    auto* engine = &state_->engine;
    auto* sound = &voice.sound;
    const auto flags = MA_SOUND_FLAG_DECODE |
                       (position ? 0 : MA_SOUND_FLAG_NO_SPATIALIZATION);
    if (ma_sound_init_from_file_w(engine, path.c_str(), flags, nullptr, nullptr, sound)
        != MA_SUCCESS) {
        return false;
    }
    voice.serial = ++state_->serial;
    voice.group = group;
    voice.gain = gain;
    ma_sound_set_volume(sound, gain * state_->channel_gain(group));
    ma_sound_set_pitch(sound, pitch);
    ma_sound_set_looping(sound, looping ? MA_TRUE : MA_FALSE);
    if (offset_seconds > 0) {
        ma_uint32 rate = 0;
        ma_uint64 length = 0;
        if (ma_sound_get_data_format(sound, nullptr, nullptr, &rate, nullptr, 0) == MA_SUCCESS
            && ma_sound_get_length_in_pcm_frames(sound, &length) == MA_SUCCESS && length) {
            ma_sound_seek_to_pcm_frame(sound, static_cast<ma_uint64>(offset_seconds * rate) % length);
        }
    }
    if (position) {
        ma_sound_set_position(sound, position->x, position->y, position->z);
        if (group == VoiceGroup::ambience) {
            ma_sound_set_min_distance(sound, 3.f);
            ma_sound_set_max_distance(sound, 32.f);
            ma_sound_set_rolloff(sound, 1.f);
        } else {
            ma_sound_set_rolloff(sound, 0);
        }
    }
    if (delay_ms || stop_after_ms) {
        if (delay_ms) {
            voice.start_ms = now + delay_ms;
            ma_sound_set_start_time_in_milliseconds(sound, voice.start_ms);
        }
        if (stop_after_ms) ma_sound_set_stop_time_in_milliseconds(sound, now + stop_after_ms);
    }
    return ma_sound_start(sound) == MA_SUCCESS;
}

void Mixer::stop()
{
    for (auto& voice : state_->voices) {
        voice.reset();
    }
    for (auto& voice : state_->ambience) {
        voice.reset();
    }
}

void Mixer::pause_reload()
{
    if (!state_->ready) return;
    stop(VoiceGroup::ambience);
    const auto now = ma_engine_get_time_in_milliseconds(&state_->engine);
    for (auto& voice : state_->voices) {
        if (!voice.serial || voice.paused) continue;
        if (voice.group != VoiceGroup::action || voice.cut_until || ma_sound_at_end(&voice.sound)) {
            voice.reset();
            continue;
        }
        // Stop preserves the PCM cursor. Pending rows need their remaining delay, too.
        ma_sound_stop(&voice.sound);
        voice.start_ms = voice.start_ms > now ? voice.start_ms - now : 0;
        voice.paused = true;
    }
}

void Mixer::resume_reload()
{
    if (!state_->ready) return;
    const auto now = ma_engine_get_time_in_milliseconds(&state_->engine);
    for (auto& voice : state_->voices) {
        if (!voice.paused) continue;
        voice.paused = false;
        voice.start_ms += now;
        ma_sound_set_start_time_in_milliseconds(&voice.sound, voice.start_ms);
        if (ma_sound_start(&voice.sound) != MA_SUCCESS) voice.reset();
    }
}

void Mixer::stop(VoiceGroup group, std::span<const std::uint64_t> keep)
{
    auto& pool = group == VoiceGroup::ambience ? state_->ambience : state_->voices;
    for (auto& voice : pool) {
        if (voice.group == group && std::ranges::find(keep, voice.serial) == keep.end()) {
            voice.reset();
        }
    }
}

void Mixer::cut(VoiceGroup group, std::span<const std::uint64_t> keep)
{
    if (!state_->ready) return;
    constexpr ma_uint64 milliseconds = 60;
    const auto now = ma_engine_get_time_in_milliseconds(&state_->engine);
    for (auto& voice : state_->voices) {
        if (!voice.serial || voice.group != group || voice.cut_until ||
            std::ranges::find(keep, voice.serial) != keep.end()) continue;
        float played = 0;
        if (ma_sound_get_cursor_in_seconds(&voice.sound, &played) != MA_SUCCESS || played <= 0) {
            voice.reset();
            continue;
        }
        voice.cut_until = now + milliseconds;
        ma_sound_set_fade_in_milliseconds(&voice.sound, -1, 0, milliseconds);
        ma_sound_set_stop_time_in_milliseconds(&voice.sound, voice.cut_until);
    }
}

void Mixer::fade(VoiceGroup group, unsigned milliseconds)
{
    if (!state_->ready) return;
    for (auto& voice : state_->voices) {
        if (voice.serial && voice.group == group) {
            ma_sound_set_fade_in_milliseconds(&voice.sound, -1, 0, milliseconds);
            ma_sound_set_stop_time_in_milliseconds(&voice.sound,
                ma_engine_get_time_in_milliseconds(&state_->engine) + milliseconds + 20);
        }
    }
}

void Mixer::move(VoiceGroup group, glm::vec3 position, float gain)
{
    for (auto& voice : state_->voices) {
        if (voice.serial && voice.group == group) {
            ma_sound_set_position(&voice.sound, position.x, position.y, position.z);
            voice.gain = gain;
            ma_sound_set_volume(&voice.sound, gain * state_->channel_gain(group));
        }
    }
}

std::uint64_t Mixer::last_voice() const { return state_->serial; }

bool Mixer::voice_active(std::uint64_t id) const
{
    if (!id) return false;
    for (auto& voice : state_->voices) {
        if (voice.serial == id) return !voice.cut_until && !ma_sound_at_end(&voice.sound);
    }
    return false;
}

Mixer::VoiceTime Mixer::voice_time(std::uint64_t id) const
{
    VoiceTime time;
    if (!voice_active(id)) return time;
    for (auto& voice : state_->voices) {
        if (voice.serial != id) continue;
        (void)ma_sound_get_cursor_in_seconds(&voice.sound, &time.played);
        (void)ma_sound_get_length_in_seconds(&voice.sound, &time.length);
        break;
    }
    return time;
}

bool Mixer::move_voice(std::uint64_t id, glm::vec3 position, float gain)
{
    for (auto& voice : state_->voices) {
        if (voice.serial != id) continue;
        if (ma_sound_at_end(&voice.sound)) return false;
        ma_sound_set_position(&voice.sound, position.x, position.y, position.z);
        voice.gain = gain;
        ma_sound_set_volume(&voice.sound, gain * state_->channel_gain(voice.group));
        return true;
    }
    return false;
}

void Mixer::stop_voice(std::uint64_t id)
{
    if (!id) return;
    for (auto& voice : state_->voices) {
        if (voice.serial == id) {
            voice.reset();
            return;
        }
    }
}

bool Mixer::render(std::span<float> samples)
{
    if (!state_->ready || playback_device_open() || samples.size() % channels) {
        return false;
    }
    const auto frames = samples.size() / channels;
    ma_uint64 read{};
    return ma_engine_read_pcm_frames(&state_->engine, samples.data(), frames, &read)
        == MA_SUCCESS && read == frames;
}

bool decodes(const std::filesystem::path& path)
{
    ma_decoder decoder{};
    auto config = ma_decoder_config_init(ma_format_f32, Mixer::channels, Mixer::sample_rate);
    if (ma_decoder_init_file_w(path.c_str(), &config, &decoder) != MA_SUCCESS) {
        return false;
    }
    std::array<float, 4096> samples;
    ma_uint64 read{}, total{};
    ma_result result;
    do {
        result = ma_decoder_read_pcm_frames(&decoder, samples.data(),
                                            samples.size() / Mixer::channels, &read);
        total += read;
    } while (result == MA_SUCCESS && read);
    ma_decoder_uninit(&decoder);
    return total && (result == MA_AT_END || result == MA_SUCCESS);
}

bool write_wave(const std::filesystem::path& path, std::span<const float> samples)
{
    ma_encoder encoder{};
    const auto config = ma_encoder_config_init(ma_encoding_format_wav, ma_format_f32,
                                               Mixer::channels, Mixer::sample_rate);
    if (samples.size() % Mixer::channels ||
        ma_encoder_init_file_w(path.c_str(), &config, &encoder) != MA_SUCCESS) {
        return false;
    }
    const auto frames = samples.size() / Mixer::channels;
    ma_uint64 written{};
    const auto result = ma_encoder_write_pcm_frames(&encoder, samples.data(), frames, &written);
    ma_encoder_uninit(&encoder);
    return result == MA_SUCCESS && written == frames;
}

}
