#include "av/net/client.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace av::net {

Client::Client(RoomToken token, PredictMove predict) : token_(token), predict_(std::move(predict))
{
    if (!predict_) {
        throw std::invalid_argument("Client prediction requires a movement function");
    }
}

void Client::reconcile(const Snapshot& snapshot)
{
    const auto authoritative = std::ranges::find(snapshot.players, session_, &PlayerState::id);
    if (authoritative == snapshot.players.end()) {
        return;
    }
    while (!pending_.empty() && pending_.front().input.tick < snapshot.tick) {
        pending_.pop_front();
    }
    if (!pending_.empty() && pending_.front().input.tick == snapshot.tick) {
        const bool matches = pending_.front().state == *authoritative;
        pending_.pop_front();
        if (spawned_ && matches) {
            return;
        }
    }
    const auto before = local_pose();
    auto corrected = *authoritative;
    nextMove_ = std::max(nextMove_, snapshot.tick + 1);
    // Welcome budgets network lead before the first command. The server steps
    // idle movement during those ticks, including vertical motion and timers.
    const auto firstInput = pending_.empty() ? nextMove_ : pending_.front().input.tick;
    for (auto tick = snapshot.tick + 1; tick < firstInput; ++tick) {
        sim::PlayerInput idle;
        idle.tick = tick;
        if (!snapshot.duel || snapshot.duel->phase == DuelPhase::fight) {
            corrected = predict_(corrected, idle);
        }
    }
    for (auto& move : pending_) {
        if (!snapshot.duel || snapshot.duel->phase == DuelPhase::fight) {
            corrected = predict_(corrected, move.input);
        }
        move.state = corrected;
    }
    if (!spawned_) {
        predicted_ = corrected;
        spawned_ = true;
    } else if (corrected != predicted_) {
        ++corrections_;
        predicted_ = corrected;
        correction_ = sim::Vec3(before.x, before.y, before.z) - corrected.movement.position;
        blendTicks_ = correctionBlendTicks;
    }
}

PlayerPose Client::local_pose() const
{
    const double weight = static_cast<double>(blendTicks_) / correctionBlendTicks;
    const auto position = predicted_.movement.position + correction_ * weight;
    return {predicted_.id, position.x, position.y, position.z};
}

std::optional<RemoteView> Client::remote_view(std::uint16_t fraction) const
{
    const auto remote = std::ranges::find_if(latest_.players, [&](const auto& state) {
        return state.id != 0 && state.id != session_;
    });
    if (remote == latest_.players.end()) {
        return std::nullopt;
    }
    const auto older = std::ranges::find(previous_.players, remote->id, &PlayerState::id);
    const auto& b = remote->movement.position;
    if (older == previous_.players.end() || previous_.tick >= latest_.tick) {
        return RemoteView{{latest_.tick, 0, snapshotAck_, snapshotAck_},
                          {remote->id, b.x, b.y, b.z}, remote->movement.crouchAmount};
    }
    const auto tick = latest_.tick - remoteBufferTicks;
    const auto gap = static_cast<double>(latest_.tick - previous_.tick);
    const double alpha = (gap - remoteBufferTicks + std::ldexp(double(fraction), -16)) / gap;
    const auto& a = older->movement.position;
    return RemoteView{{tick, fraction, snapshotAck_, previousSequence_}, {remote->id,
        std::lerp(a.x, b.x, alpha), std::lerp(a.y, b.y, alpha), std::lerp(a.z, b.z, alpha)},
        std::lerp(older->movement.crouchAmount, remote->movement.crouchAmount, alpha)};
}

std::string Client::step(Tick localTick, sim::PlayerInput input, const ShotViews* shotViews)
{
    constexpr Tick retryTicks = tickRate / 8;
    switch (status_) {
    case Status::joining: {
        if (!started_) {
            started_ = localTick;
        }
        if (localTick - *started_ >= peerTimeout) {
            status_ = Status::timedOut;
            return {};
        }
        if (localTick < nextRetry_) {
            return {};
        }
        nextRetry_ = localTick + retryTicks;
        if (!proof_) {
            return hello(Kind::hello, nonce_);
        }
        auto packet = message(Kind::connect);
        packet.put(proof_->nonce);
        packet.put(proof_->cookie);
        write_token(packet, token_);
        return packet.data;
    }
    case Status::connected:
        if (localTick - lastPacket_ >= peerTimeout) {
            status_ = Status::timedOut;
            return {};
        }
        break;
    case Status::timedOut:
        return {};
    }

    input.tick = nextMove_++;
    if (spawned_ && (!latest_.duel || latest_.duel->phase == DuelPhase::fight)) {
        predicted_ = predict_(predicted_, input);
    }
    if (pending_.size() == peerTimeout + maxMoveLead) {
        pending_.pop_front();
    }
    pending_.push_back({input, predicted_});
    if (blendTicks_ > 0) {
        --blendTicks_;
    }
    std::shift_right(batch_.moves.begin(), batch_.moves.end(), 1);
    std::shift_right(batch_.views.begin(), batch_.views.end(), 1);
    auto& views = batch_.views.front();
    views = shotViews ? *shotViews : ShotViews{};
    if (!shotViews) {
        for (std::size_t i = 0; i < std::min<std::size_t>(input.shotCount, views.size()); ++i) {
            if (const auto view = remote_view(input.shots[i].fraction)) {
                views[i] = view->time;
            }
        }
    }
    batch_.moves.front() = input;
    if (batch_.count < moveRedundancy) {
        ++batch_.count;
    }
    return seal(Kind::input, {session_, ++sequence_, snapshotAck_}, encode_moves(batch_), key_);
}

void Client::receive(std::string_view packet, Tick localTick)
{
    Reader body(packet);
    const auto kind = read_kind(body);
    Header header;
    if (status_ == Status::joining && kind == Kind::challenge && !proof_) {
        const auto proof = read_challenge(body);
        if (proof && proof->nonce == nonce_) {
            proof_ = proof;
            key_ = session_key(*proof_, token_);
            firstConnect_ = nextRetry_ = localTick;
        }
    } else if (status_ == Status::joining && kind == Kind::welcome && proof_
               && open(*kind, packet, key_, header, body)) {
        Tick tick = 0;
        if (!body.get(tick) || !body.rest.empty()) {
            return;
        }
        status_ = Status::connected;
        session_ = header.session;
        predicted_.id = session_;
        lastPacket_ = localTick;
        // The welcome tick predates one inbound leg. Budget one RTT plus four
        // redundant commands so loss can be repaired before a move is due.
        nextMove_ = tick + std::min(maxMoveLead - 1, localTick - firstConnect_ + moveRedundancy);
    } else if (status_ == Status::connected && kind == Kind::snapshot
               && open(*kind, packet, key_, header, body)
               && header.session == session_ && header.sequence > snapshotAck_) {
        const auto snapshot = decode_snapshot(body, history_);
        if (!snapshot || (snapshots_ != 0 && snapshot->tick <= latest_.tick)) {
            return;
        }
        history_.save(header.sequence, *snapshot);
        previousSequence_ = snapshotAck_;
        snapshotAck_ = header.sequence;
        previous_ = latest_;
        latest_ = *snapshot;
        if (latest_.duel && (!previous_.duel || latest_.duel->round != previous_.duel->round)) {
            pending_.clear();
            batch_ = {};
            spawned_ = false;
            correction_ = {};
            blendTicks_ = 0;
        }
        reconcile(latest_);
        lastPacket_ = localTick;
        ++snapshots_;
    }
}

std::string Client::leave()
{
    if (status_ != Status::connected) {
        return {};
    }
    return seal(Kind::leave, {session_, ++sequence_, snapshotAck_}, {}, key_);
}

} // namespace av::net
