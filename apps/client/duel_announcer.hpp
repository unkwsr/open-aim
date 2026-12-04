#pragma once

#include "av/net/snapshots.hpp"
#include "drill_audio.hpp"

#include <array>
#include <cstdint>
#include <string_view>

namespace aimval {

// Maps Duel session and scene state to the local announcer bank. Events without a fitted
// official line still count as requested and stay silent in the bank.
class DuelAnnouncer {
public:
    enum class Event : unsigned {
        session_start, first_scene, lead_taken, lead_lost, tied, ten_left, last_scene,
        victory, defeat, pause, resume, count
    };
    static constexpr std::array<std::string_view, static_cast<unsigned>(Event::count)> names{
        "session_start", "first_scene", "lead_taken", "lead_lost", "tied", "ten_left",
        "last_scene", "victory", "defeat", "pause", "resume"
    };

    void update(const av::net::Snapshot&, DrillAudio&);
    void reset() noexcept;
    [[nodiscard]] unsigned requested(Event event) const noexcept
    {
        return requested_[static_cast<unsigned>(event)];
    }
    [[nodiscard]] unsigned played(Event event) const noexcept
    {
        return played_[static_cast<unsigned>(event)];
    }
    [[nodiscard]] static constexpr std::string_view name(Event event) noexcept
    {
        return names[static_cast<unsigned>(event)];
    }

private:
    void emit(Event, DrillAudio&);
    bool session_{}, first_scene_{}, ten_left_{}, last_scene_{}, victory_{}, defeat_{};
    bool paused_{}, have_score_{};
    std::array<std::int32_t, 2> previous_score_{};
    std::uint32_t last_result_round_{};
    std::uint32_t session_start_tick_{};
    std::array<unsigned, static_cast<unsigned>(Event::count)> requested_{};
    std::array<unsigned, static_cast<unsigned>(Event::count)> played_{};
};

}
