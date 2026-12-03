#pragma once

#include "av/audio/bank.hpp"
#include "av/sim/drill_round.hpp"

namespace aimval {

class DrillAudio {
public:
    DrillAudio(const std::filesystem::path& root, bool playback, std::string skin = {});
    void step(const av::sim::DrillRound& round, bool alternate);
    void fire(std::string_view weapon);
    void preload(std::string_view weapon, std::string skin);
    std::size_t start_ambience(std::string_view map);
    void stop_ambience();
    // The drill draws its one weapon on the first step. A weapon swap calls this so the next step
    // emits the equip cue for the new gun.
    void reset_equip() noexcept;
    [[nodiscard]] const av::audio::Bank& bank() const noexcept { return bank_; }
    av::audio::Mixer mixer;
    std::array<unsigned, static_cast<unsigned>(av::audio::Cue::count)> played{};
    // Equip cue requests, one per successful slot switch. The bank may have no clip for a weapon.
    std::uint64_t equip_cues{};

private:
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
