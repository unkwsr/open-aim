#include "av/net/moves.hpp"
#include "av/sim/movement.hpp"

#include <limits>
#include <stdexcept>

namespace av::net {
namespace {

constexpr Tick noView = std::numeric_limits<Tick>::max();

} // namespace

std::string encode_moves(const MoveBatch& batch)
{
    if (batch.count == 0 || batch.count > moveRedundancy) {
        throw std::invalid_argument("Invalid move batch count");
    }
    Writer writer;
    writer.put(batch.eventAck);
    writer.put(static_cast<std::uint8_t>(batch.control));
    writer.put(batch.count);
    writer.put(batch.moves.front().tick);
    writer.put(static_cast<std::uint8_t>(batch.skins.has_value()));
    if (batch.skins) {
        write_slot_skins(writer, *batch.skins);
    }
    for (std::size_t i = 0; i < batch.count; ++i) {
        const auto& move = batch.moves[i];
        if (move.shotCount > move.shots.size()) {
            throw std::invalid_argument("Invalid shot count");
        }
        writer.put(move.buttons);
        writer.put(move.moveAxes[0]);
        writer.put(move.moveAxes[1]);
        writer.put(move.yaw);
        writer.put(move.pitch);
        writer.put(move.shotCount);
        for (std::size_t shot = 0; shot < move.shotCount; ++shot) {
            writer.put(move.shots[shot].fraction);
            const auto& view = batch.views[i][shot];
            writer.put(view ? view->tick : noView);
            if (view) {
                writer.put(view->fraction);
                writer.put(view->snapshotSequence);
                writer.put(view->previousSequence);
            }
        }
    }
    if (batch.control == DuelControl::changeMap) {
        if (batch.map.empty() || batch.map.size() > maxDuelMapId) {
            throw std::invalid_argument("Invalid map change");
        }
        writer.put(static_cast<std::uint8_t>(batch.map.size()));
        writer.data.append(batch.map);
    }
    return writer.data;
}

std::optional<MoveBatch> decode_moves(Reader& body)
{
    MoveBatch batch;
    Tick newest = 0;
    std::uint8_t control = 0;
    if (!body.get(batch.eventAck) || !body.get(control)
        || control > static_cast<std::uint8_t>(DuelControl::endSession)
        || !body.get(batch.count) || batch.count == 0 || batch.count > moveRedundancy
        || !body.get(newest) || newest < batch.count - 1u) {
        return std::nullopt;
    }
    batch.control = static_cast<DuelControl>(control);
    std::uint8_t hasSkins = 0;
    if (!body.get(hasSkins) || hasSkins > 1) {
        return std::nullopt;
    }
    if (hasSkins) {
        auto& skins = batch.skins.emplace();
        if (!read_slot_skins(body, skins)) {
            return std::nullopt;
        }
    }
    for (std::size_t i = 0; i < batch.count; ++i) {
        auto& move = batch.moves[i];
        move.tick = newest - i;
        if (!body.get(move.buttons) || !body.get(move.moveAxes[0])
            || !body.get(move.moveAxes[1]) || move.moveAxes[0] < -127 || move.moveAxes[1] < -127
            || !body.get(move.yaw) || !body.get(move.pitch)
            || !body.get(move.shotCount) || move.shotCount > move.shots.size()) {
            return std::nullopt;
        }
        for (std::size_t shot = 0; shot < move.shotCount; ++shot) {
            ShotView view;
            if (!body.get(move.shots[shot].fraction) || !body.get(view.tick)
                || (view.tick != noView && (!body.get(view.fraction)
                    || !body.get(view.snapshotSequence) || !body.get(view.previousSequence)))) {
                return std::nullopt;
            }
            if (view.tick != noView) batch.views[i][shot] = view;
        }
    }
    if (batch.control == DuelControl::changeMap) {
        std::uint8_t length = 0;
        if (!body.get(length) || length == 0 || length > maxDuelMapId
            || length > body.rest.size()) {
            return std::nullopt;
        }
        batch.map.assign(body.rest.substr(0, length));
        body.rest.remove_prefix(length);
    }
    return body.rest.empty() ? std::optional(batch) : std::nullopt;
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
