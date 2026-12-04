#pragma once

#include "av/audio/bank.hpp"
#include "av/sim/drill_round.hpp"

namespace aimval {

class DrillAudio {
public:
    DrillAudio(const std::filesystem::path& root, bool playback, std::string skin = {});
    void step(const av::sim::DrillRound& round, bool alternate);
    void step(const av::sim::PlayerState&, const av::sim::MovementPose&,
              const av::sim::WeaponDefinition&, const av::sim::WeaponState&,
              std::uint64_t shots, bool alternate = false, std::uint32_t swaps = 0);
    void preload(std::string_view weapon, std::string skin);
    void set_volume(float master, float effects);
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
    // Equip cue requests, one per successful slot switch. The bank may have no clip for a weapon.
    std::uint64_t equip_cues{};

private:
    void emit(av::audio::Cue, std::string_view weapon, unsigned stage = 1);
    av::audio::Bank bank_;
    std::string skin_;
    std::map<std::string, std::string, std::less<>> skins_;
    std::uint64_t shots_{}, kills_{};
    std::int64_t reload_{};
    bool equipped_{};
    std::uint32_t equip_count_{};
    bool airborne_{};
    double airborne_height_{}, step_time_{};
};

}
