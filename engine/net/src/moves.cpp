#include "av/net/moves.hpp"
#include "av/sim/movement.hpp"
#include "av_net_codec.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace av::net {
namespace {

template <typename AvStr>
void copy_to_av_str(std::string_view src, AvStr& dst)
{
    const auto n = std::min(src.size(), sizeof(dst.data));
    std::memcpy(dst.data, src.data(), n);
    dst.len = static_cast<std::uint8_t>(n);
}

template <typename AvStr>
std::string from_av_str(const AvStr& src)
{
    const auto n = std::min<std::size_t>(src.len, sizeof(src.data));
    return std::string(reinterpret_cast<const char*>(src.data), n);
}

} // namespace

std::string encode_moves(const MoveBatch& batch)
{
    if (batch.count == 0 || batch.count > moveRedundancy) {
        throw std::invalid_argument("Invalid move batch count");
    }
    AvMoveBatch avBatch{};
    avBatch.count = batch.count;
    avBatch.event_ack = batch.eventAck;
    avBatch.control = static_cast<std::uint8_t>(batch.control);
    avBatch.has_skins = batch.skins.has_value();
    if (batch.skins) {
        for (std::size_t i = 0; i < 3; ++i) {
            copy_to_av_str((*batch.skins)[i], avBatch.skins[i]);
        }
    }
    if (batch.control == DuelControl::changeMap) {
        if (batch.map.empty() || batch.map.size() > maxDuelMapId) {
            throw std::invalid_argument("Invalid map change");
        }
        copy_to_av_str(batch.map, avBatch.map);
    }
    if (batch.control == DuelControl::buyWeapon) {
        if (batch.weapon.empty() || batch.weapon.size() > maxDuelWeaponId) {
            throw std::invalid_argument("Invalid weapon choice");
        }
        copy_to_av_str(batch.weapon, avBatch.weapon);
    }
    for (std::size_t i = 0; i < batch.count; ++i) {
        const auto& m = batch.moves[i];
        if (m.shotCount > m.shots.size()) {
            throw std::invalid_argument("Invalid shot count");
        }
        auto& dst = avBatch.moves[i];
        dst.tick = m.tick;
        dst.buttons = m.buttons;
        dst.move_axes[0] = m.moveAxes[0];
        dst.move_axes[1] = m.moveAxes[1];
        dst.yaw = m.yaw;
        dst.pitch = m.pitch;
        dst.shot_count = m.shotCount;
        for (std::size_t shot = 0; shot < m.shotCount; ++shot) {
            dst.shot_fractions[shot] = m.shots[shot].fraction;
            if (const auto& view = batch.views[i][shot]) {
                avBatch.views[i][shot] = {
                    view->tick, view->fraction, view->snapshotSequence,
                    view->previousSequence, true
                };
            }
        }
    }
    AvBytes encoded{};
    if (!av_net_encode_moves(&avBatch, &encoded)) {
        throw std::invalid_argument("Invalid move batch");
    }
    std::string out;
    if (encoded.data && encoded.len > 0) {
        out.assign(reinterpret_cast<const char*>(encoded.data), encoded.len);
    }
    av_net_bytes_free(encoded);
    return out;
}

std::optional<MoveBatch> decode_moves(Reader& body)
{
    AvMoveBatch avBatch{};
    std::size_t consumed = 0;
    const AvSlice slice{reinterpret_cast<const std::uint8_t*>(body.rest.data()), body.rest.size()};
    if (!av_net_decode_moves(slice, &avBatch, &consumed)) {
        return std::nullopt;
    }
    body.rest.remove_prefix(consumed);
    MoveBatch batch;
    batch.eventAck = avBatch.event_ack;
    batch.control = static_cast<DuelControl>(avBatch.control);
    batch.count = avBatch.count;
    if (avBatch.has_skins) {
        auto& skins = batch.skins.emplace();
        for (std::size_t i = 0; i < 3; ++i) {
            skins[i] = from_av_str(avBatch.skins[i]);
        }
    }
    if (batch.control == DuelControl::changeMap) {
        batch.map = from_av_str(avBatch.map);
    }
    if (batch.control == DuelControl::buyWeapon) {
        batch.weapon = from_av_str(avBatch.weapon);
    }
    for (std::size_t i = 0; i < batch.count; ++i) {
        const auto& src = avBatch.moves[i];
        auto& dst = batch.moves[i];
        dst.tick = src.tick;
        dst.buttons = src.buttons;
        dst.moveAxes = {src.move_axes[0], src.move_axes[1]};
        dst.yaw = src.yaw;
        dst.pitch = src.pitch;
        dst.shotCount = src.shot_count;
        for (std::size_t shot = 0; shot < dst.shotCount; ++shot) {
            dst.shots[shot].fraction = src.shot_fractions[shot];
            const auto& v = avBatch.views[i][shot];
            if (v.present) {
                batch.views[i][shot] = ShotView{
                    v.tick, v.fraction, v.snapshot_sequence, v.previous_sequence
                };
            }
        }
    }
    return batch;
}

void MoveQueue::insert(Tick now, const MoveBatch& batch)
{
    for (std::size_t i = 0; i < batch.count; ++i) {
        const auto& move = batch.moves[i];
        if (move.tick >= now && move.tick - now < maxMoveLead) {
            auto& slot = future_[move.tick % future_.size()];
            if (!slot || slot->input.tick != move.tick) {
                slot = QueuedMove{move, batch.views[i]};
            }
        }
    }
}

sim::PlayerInput MoveQueue::take(Tick now, ShotViews* views)
{
    auto& slot = future_[now % future_.size()];
    if (slot && slot->input.tick == now) {
        const auto input = slot->input;
        held_ = input;
        held_.buttons &= ~(static_cast<std::uint32_t>(sim::MoveButton::jump) | reloadButton |
                           alternateButton);
        held_.shotCount = 0;
        if (views) *views = slot->views;
        slot.reset();
        return input;
    }
    held_.tick = now;
    if (views) *views = {};
    return held_;
}

} // namespace av::net
