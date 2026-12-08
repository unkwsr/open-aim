#include "duel_announcer.hpp"

namespace aimval {
namespace {

using av::net::DuelPhase;

}

void DuelAnnouncer::reset() noexcept
{
    *this = {};
}

void DuelAnnouncer::emit(Event event, DrillAudio& audio)
{
    const auto index = static_cast<unsigned>(event);
    ++requested_[index];
    if (audio.announcer(names[index])) {
        ++played_[index];
    }
}

void DuelAnnouncer::update(const av::net::Snapshot& snapshot, DrillAudio& audio)
{
    if (!snapshot.duel || !snapshot.duel->round) return;
    const auto& duel = *snapshot.duel;
    if (!session_) {
        session_ = true;
        session_start_tick_ = snapshot.tick;
        previous_score_ = {static_cast<std::int32_t>(duel.score[duel.slot]),
                           static_cast<std::int32_t>(duel.score[1 - duel.slot])};
        have_score_ = true;
        emit(Event::session_start, audio);
    }
    // A short first freeze can end before the 1.5 s gap, so the line still plays once round
    // 1 starts fighting.
    if (!first_scene_ && duel.round == 1 &&
        ((duel.phase == DuelPhase::freeze &&
          snapshot.tick >= session_start_tick_ + av::net::tickRate * 3 / 2) ||
         duel.phase == DuelPhase::fight)) {
        first_scene_ = true;
        emit(Event::first_scene, audio);
    }
    const bool paused = duel.paused || duel.phase == DuelPhase::paused;
    if (paused != paused_) {
        paused_ = paused;
        emit(paused ? Event::pause : Event::resume, audio);
    }
    if (duel.result.round > last_result_round_) {
        last_result_round_ = duel.result.round;
        const auto own = static_cast<std::int32_t>(duel.score[duel.slot]);
        const auto enemy = static_cast<std::int32_t>(duel.score[1 - duel.slot]);
        if (have_score_) {
            const auto previous_own = previous_score_[0];
            const auto previous_enemy = previous_score_[1];
            if (own > enemy && previous_own <= previous_enemy) {
                emit(Event::lead_taken, audio);
            } else if (own < enemy && previous_own >= previous_enemy) {
                emit(Event::lead_lost, audio);
            } else if (own == enemy && previous_own != previous_enemy) {
                emit(Event::tied, audio);
            }
        }
        previous_score_ = {own, enemy};
        have_score_ = true;
    }
    if (duel.sceneLimit > 0 && duel.phase == DuelPhase::freeze) {
        const auto remaining = duel.sceneLimit >= duel.round
            ? duel.sceneLimit - duel.round + 1 : 0;
        if (!ten_left_ && remaining == 10) {
            ten_left_ = true;
            emit(Event::ten_left, audio);
        }
        if (!last_scene_ && duel.round == duel.sceneLimit) {
            last_scene_ = true;
            emit(Event::last_scene, audio);
        }
    }
    if (duel.phase == DuelPhase::complete && !victory_ && !defeat_) {
        const auto own = static_cast<std::int32_t>(duel.score[duel.slot]);
        const auto enemy = static_cast<std::int32_t>(duel.score[1 - duel.slot]);
        if (own > enemy) {
            victory_ = true;
            emit(Event::victory, audio);
        } else if (own < enemy) {
            defeat_ = true;
            emit(Event::defeat, audio);
        }
    }
}

}
