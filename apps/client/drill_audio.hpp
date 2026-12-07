#pragma once

#include "av/audio/bank.hpp"
#include "av/sim/drill_round.hpp"

namespace aimval {

class DrillAudio {
public:
    DrillAudio(const std::filesystem::path& root, bool playback, std::string skin = {});
    void step(const av::sim::DrillRound& round, bool alternate);
    void ability_step(const av::sim::AbilityState&, const av::sim::AbilityView&,
                      std::span<const av::sim::AbilityEvent>, std::uint64_t tick,
                      bool shot, bool alternate, unsigned pellets);
    void neon_foley(const av::sim::AbilityState&, const av::sim::AbilityView&,
                    const av::sim::PlayerState&, std::uint64_t tick);
    void step(const av::sim::PlayerState&, const av::sim::MovementPose&,
              const av::sim::WeaponDefinition&, const av::sim::WeaponState&,
              std::uint64_t shots, bool alternate = false, std::uint32_t swaps = 0,
              bool silent_movement = false, bool ability_weapon = false);
    void preload(std::string_view weapon, std::string skin);
    void set_volume(float master, float effects);
    void set_announcer_volume(float volume);
    bool announcer(std::string_view event);
    void listen(const av::sim::MovementPose&);
    void positioned(av::audio::Cue, std::string_view weapon, av::sim::Vec3 source, bool occluded = false);
    void enemy_fire(std::string_view weapon, av::sim::Vec3 source, av::sim::Vec3 direction,
                    bool occluded = false, bool drill = false);
    void round_cue(av::audio::Cue cue) { emit(cue, {}); }
    void confirm_hit(std::string_view weapon, bool headshot);
    void confirm_kill(std::string_view weapon, std::string_view skin, unsigned stage);
    std::size_t start_ambience(std::string_view map);
    void stop_ambience();
    // A new online scene restarts the draw and footstep cadence.
    void reset_equip() noexcept;
    [[nodiscard]] const av::audio::Bank& bank() const noexcept { return bank_; }
    av::audio::Mixer mixer;
    std::array<unsigned, static_cast<unsigned>(av::audio::Cue::count)> played{};
    // Cue requests also count when the sound bank has no clip.
    std::array<unsigned, static_cast<unsigned>(av::audio::Cue::count)> requested{};
    std::array<unsigned, static_cast<unsigned>(av::audio::Cue::count)> remote_requested{};
    std::map<std::string, unsigned, std::less<>> ability_requested;
    std::map<std::string, unsigned, std::less<>> ability_played;
    // Equip cue requests, one per successful slot switch. The bank may have no clip for a weapon.
    std::uint64_t equip_cues{};

private:
    void play_ability(unsigned group, float gain, unsigned variant = 0,
                      av::audio::VoiceGroup voice = av::audio::VoiceGroup::general, bool loop = false);
    void emit(av::audio::Cue, std::string_view weapon, unsigned stage = 1);
    void play(av::audio::Cue, std::string_view weapon, std::string_view skin, unsigned stage,
              std::optional<glm::vec3> source = {}, av::audio::SpatialMix mix = {});
    void trace(std::string message) const;
    av::audio::Bank bank_;
    std::string skin_;
    std::map<std::string, std::string, std::less<>> skins_;
    struct ActorFoley {
        std::uint64_t tick{}, born{};
        double step_time{};
        bool airborne{}, reloading{};
    };
    std::map<std::uint32_t, ActorFoley> actor_foley_;
    std::uint64_t shots_{}, kills_{};
    std::int64_t reload_{};
    bool equipped_{};
    std::uint32_t equip_count_{};
    bool airborne_{};
    double airborne_height_{}, step_time_{};
    glm::vec3 listener_{};
    std::optional<float> master_volume_;
    float effects_volume_{1};
    float announcer_volume_{1};
    bool trace_enabled_{};
    std::uint64_t ability_tick_ = UINT64_MAX;
    bool first_blade_equip_ = true, ability_sprinting_ = false, ability_sliding_ = false;
    int previous_tailwind_ = 0;
    unsigned ability_variant_ = 0;
    std::uint64_t foley_tick_ = UINT64_MAX;
    double neon_step_time_{};
    bool neon_airborne_{};
};

}
