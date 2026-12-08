#include "av/net/client.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace av::net {

Client::Client(RoomToken token, PredictMove predict, std::function<Clock::time_point()> now)
    : token_(token), predict_(std::move(predict)), now_(std::move(now))
{
    if (!predict_) {
        throw std::invalid_argument("Client prediction requires a movement function");
    }
}

void Client::reconnect(RoomToken token)
{
    token_ = std::move(token);
    nonce_ = random_tag();
    proof_.reset();
    key_ = {};
    status_ = Status::joining;
    started_.reset();
    joinTimeout_ = rejoinTimeout;
    nextRetry_ = 0;
    firstConnect_ = 0;
    nextMove_ = 0;
    lastPacket_ = 0;
    session_ = 0;
    sequence_ = 0;
    snapshotAck_ = 0;
    eventAck_ = 0;
    eventClock_ = localEventClock_ = 0;
    events_.clear();
    previousSequence_ = 0;
    snapshots_ = 0;
    previous_ = {};
    latest_ = {};
    ring_.clear();
    history_ = {};
    batch_ = {};
    roomSkins_ = {};
    seat_ = 0;
    skinsSynced_ = false;
    skinsSeqMin_ = 0;
    duelControl_.reset();
    readyLoad_ = 0;
    mapLoadResult_ = DuelControl::none;
    pending_.clear();
    predicted_ = {};
    correction_ = {};
    blendTicks_ = 0;
    spawned_ = false;
    corrections_ = 0;
    currentLocalTick_ = 0;
    lastSnapshotLocalTick_ = 0;
    // A new connection measures its own round trip and loss from welcome.
    inputSendTimes_ = {};
    newestMeasuredAck_ = 0;
    rttSamples_.clear();
    lossBaseline_ = 0;
    newestSnapshot_ = 0;
    snapshotHighs_.clear();
    receivedSnapshots_.clear();
    nextStatsUpdate_.reset();
    networkStats_ = {};
}

void Client::record_snapshot(const Header& header, Clock::time_point now)
{
    // A late snapshot can fill a gap even if it is too old for reconciliation.
    if (header.sequence <= lossBaseline_ || !receivedSnapshots_.insert(header.sequence).second) {
        return;
    }
    if (header.sequence > newestSnapshot_) {
        newestSnapshot_ = header.sequence;
        snapshotHighs_.push_back({header.sequence, now});
    }
    if (header.ack > newestMeasuredAck_ && header.ack <= sequence_) {
        newestMeasuredAck_ = header.ack;
        const auto& sent = inputSendTimes_[header.ack % inputSendTimes_.size()];
        if (sent.sequence == header.ack) {
            const auto elapsed = std::chrono::duration<double, std::milli>(now - sent.time);
            rttSamples_.push_back({now, elapsed.count()});
        }
    }
}

void Client::update_network_stats(Clock::time_point now)
{
    using namespace std::chrono_literals;
    if (nextStatsUpdate_ && now < *nextStatsUpdate_) {
        return;
    }
    nextStatsUpdate_ = now + 500ms;
    while (!rttSamples_.empty() && rttSamples_.front().time <= now - 1s) {
        rttSamples_.pop_front();
    }
    networkStats_.rttMs.reset();
    if (!rttSamples_.empty()) {
        std::vector<double> samples;
        samples.reserve(rttSamples_.size());
        for (const auto& sample : rttSamples_) {
            samples.push_back(sample.ms);
        }
        std::ranges::sort(samples);
        const auto mid = samples.size() / 2;
        networkStats_.rttMs = (samples[(samples.size() - 1) / 2] + samples[mid]) / 2;
    }

    while (!snapshotHighs_.empty() && snapshotHighs_.front().time <= now - 5s) {
        lossBaseline_ = snapshotHighs_.front().sequence;
        snapshotHighs_.pop_front();
    }
    receivedSnapshots_.erase(receivedSnapshots_.begin(), receivedSnapshots_.upper_bound(lossBaseline_));
    const auto expected = newestSnapshot_ - lossBaseline_;
    networkStats_.packetLossPercent.reset();
    if (expected > 0) {
        networkStats_.packetLossPercent = 100.0 * (expected - receivedSnapshots_.size()) / expected;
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
        const bool matches = pending_.front().state.same_movement(*authoritative);
        pending_.pop_front();
        if (spawned_ && matches && !rebaseWeapon_) {
            predicted_.weapon = authoritative->weapon;
            return;
        }
    }
    const auto before = local_pose();
    auto corrected = *authoritative;
    if (rebaseWeapon_) rebaseWeapon_(snapshot, *authoritative);
    // A Duel survivor keeps moving and firing through death and result, so the
    // client must keep predicting those phases too, not just fight and freeze.
    const bool simulate = !snapshot.duel || snapshot.duel->phase == DuelPhase::fight ||
        (rebaseWeapon_ && (snapshot.duel->phase == DuelPhase::freeze ||
                           snapshot.duel->phase == DuelPhase::death ||
                           snapshot.duel->phase == DuelPhase::result));
    nextMove_ = std::max(nextMove_, snapshot.tick + 1);
    // Welcome budgets network lead before the first command. The server steps
    // idle movement during those ticks, including vertical motion and timers.
    const auto firstInput = pending_.empty() ? nextMove_ : pending_.front().input.tick;
    for (auto tick = snapshot.tick + 1; tick < firstInput; ++tick) {
        sim::PlayerInput idle;
        idle.tick = tick;
        if (simulate) {
            corrected = predict_(corrected, idle);
        }
    }
    for (auto& move : pending_) {
        if (simulate) {
            corrected = predict_(corrected, move.input);
        }
        move.state = corrected;
    }
    if (!spawned_) {
        predicted_ = corrected;
        spawned_ = true;
    } else if (!corrected.same_movement(predicted_)) {
        ++corrections_;
        predicted_ = corrected;
        if (correctionMode_ == CorrectionMode::blend) {
            correction_ = sim::Vec3(before.x, before.y, before.z) - corrected.movement.position;
            blendTicks_ = correctionBlendTicks;
        } else {
            correction_ = {};
            blendTicks_ = 0;
        }
    } else {
        predicted_.weapon = corrected.weapon;
    }
}

PlayerPose Client::local_pose() const
{
    const double weight = static_cast<double>(blendTicks_) / correctionBlendTicks;
    const auto position = predicted_.movement.position + correction_ * weight;
    return {predicted_.id, position.x, position.y, position.z};
}

void Client::set_remote_buffer_ticks(Tick ticks)
{
    bufferTicks_ = std::clamp<Tick>(ticks, 1, remoteRingSize - 1);
}

std::optional<RemoteView> Client::remote_view(std::uint16_t fraction) const
{
    const auto remote = std::ranges::find_if(latest_.players, [&](const auto& state) {
        return state.id != 0 && state.id != session_;
    });
    if (remote == latest_.players.end() || ring_.empty()) {
        return std::nullopt;
    }
    const double elapsedTicks = currentLocalTick_ > lastSnapshotLocalTick_
        ? static_cast<double>(currentLocalTick_ - lastSnapshotLocalTick_)
        : 0.0;
    const double targetTime = static_cast<double>(latest_.tick)
        - static_cast<double>(bufferTicks_) + elapsedTicks + std::ldexp(double(fraction), -16);
    if (targetTime > static_cast<double>(latest_.tick)) {
        const double extrapTicks = std::min(targetTime - static_cast<double>(latest_.tick),
                                            maxExtrapolationSeconds * tickRate);
        const double dt = extrapTicks / static_cast<double>(tickRate);
        const auto& b = remote->movement.position;
        const auto& v = remote->movement.velocity;
        return RemoteView{{latest_.tick, 0, snapshotAck_, snapshotAck_},
                          {remote->id, b.x + v.x * dt, b.y + v.y * dt, b.z + v.z * dt},
                          remote->movement.crouchAmount,
                          v,
                          remote->movement.view.yaw,
                          remote->movement.view.pitch,
                          remote->movement.grounded,
                          remote->weapon};
    }
    if (targetTime <= static_cast<double>(ring_.front().snapshot.tick)) {
        const auto& front = ring_.front();
        const auto p = std::ranges::find(front.snapshot.players, remote->id, &PlayerState::id);
        const auto& chosen = p != front.snapshot.players.end() ? *p : *remote;
        const auto chosenTick = p != front.snapshot.players.end() ? front.snapshot.tick : latest_.tick;
        const auto chosenSeq = p != front.snapshot.players.end() ? front.sequence : snapshotAck_;
        const auto& pos = chosen.movement.position;
        return RemoteView{{chosenTick, 0, chosenSeq, chosenSeq},
                          {chosen.id, pos.x, pos.y, pos.z},
                          chosen.movement.crouchAmount,
                          chosen.movement.velocity,
                          chosen.movement.view.yaw,
                          chosen.movement.view.pitch,
                          chosen.movement.grounded,
                          chosen.weapon};
    }
    auto newerIt = std::ranges::find_if(ring_, [&](const RingEntry& entry) {
        return static_cast<double>(entry.snapshot.tick) >= targetTime;
    });
    if (newerIt == ring_.end() || newerIt == ring_.begin()) {
        const auto& b = remote->movement.position;
        return RemoteView{{latest_.tick, 0, snapshotAck_, snapshotAck_},
                          {remote->id, b.x, b.y, b.z},
                          remote->movement.crouchAmount,
                          remote->movement.velocity,
                          remote->movement.view.yaw,
                          remote->movement.view.pitch,
                          remote->movement.grounded,
                          remote->weapon};
    }
    const auto olderIt = std::prev(newerIt);
    const auto older = std::ranges::find(olderIt->snapshot.players, remote->id, &PlayerState::id);
    const auto newer = std::ranges::find(newerIt->snapshot.players, remote->id, &PlayerState::id);
    if (newer == newerIt->snapshot.players.end() || older == olderIt->snapshot.players.end()
        || olderIt->snapshot.tick >= newerIt->snapshot.tick) {
        const auto& target = newer != newerIt->snapshot.players.end() ? *newer : *remote;
        const auto targetTick = newer != newerIt->snapshot.players.end() ? newerIt->snapshot.tick : latest_.tick;
        const auto targetSeq = newer != newerIt->snapshot.players.end() ? newerIt->sequence : snapshotAck_;
        const auto& b = target.movement.position;
        return RemoteView{{targetTick, 0, targetSeq, targetSeq},
                          {target.id, b.x, b.y, b.z},
                          target.movement.crouchAmount,
                          target.movement.velocity,
                          target.movement.view.yaw,
                          target.movement.view.pitch,
                          target.movement.grounded,
                          target.weapon};
    }
    const auto gap = static_cast<double>(newerIt->snapshot.tick - olderIt->snapshot.tick);
    const double alpha = (targetTime - static_cast<double>(olderIt->snapshot.tick)) / gap;
    const auto wholeTick = static_cast<Tick>(std::floor(targetTime));
    const auto subFraction = static_cast<std::uint16_t>(std::clamp(
        std::lround((targetTime - static_cast<double>(wholeTick)) * 65536.0), 0L, 65535L));
    const auto& a = older->movement.position;
    const auto& b = newer->movement.position;
    const auto& av = older->movement.velocity;
    const auto& bv = newer->movement.velocity;
    const double yaw = older->movement.view.yaw
        + std::remainder(newer->movement.view.yaw - older->movement.view.yaw, 2 * std::numbers::pi)
            * alpha;
    auto weapon = alpha < 0.5 ? older->weapon : newer->weapon;
    weapon.ads = static_cast<std::uint16_t>(std::clamp(
        std::lround(std::lerp(double(older->weapon.ads), double(newer->weapon.ads), alpha)),
        0L, 65535L));
    return RemoteView{{wholeTick, subFraction, newerIt->sequence, olderIt->sequence},
                      {newer->id, std::lerp(a.x, b.x, alpha), std::lerp(a.y, b.y, alpha),
                       std::lerp(a.z, b.z, alpha)},
                      std::lerp(older->movement.crouchAmount, newer->movement.crouchAmount, alpha),
                      {std::lerp(av.x, bv.x, alpha), std::lerp(av.y, bv.y, alpha),
                       std::lerp(av.z, bv.z, alpha)},
                      yaw,
                      std::lerp(older->movement.view.pitch, newer->movement.view.pitch, alpha),
                      alpha < 0.5 ? older->movement.grounded : newer->movement.grounded,
                      weapon};
}

void Client::duel_control(DuelControl command)
{
    if (!latest_.duel || command == DuelControl::none || command == DuelControl::mapReady
        || command == DuelControl::mapFailed) {
        return;
    }
    duelControl_ = PendingControl{latest_.duel->round, latest_.duel->mapGeneration, command, {}, 0};
}

void Client::request_map(std::string_view map)
{
    if (!latest_.duel || map.empty() || map.size() > maxDuelMapId || map == latest_.duel->map)
        return;
    duelControl_ = PendingControl{latest_.duel->round, latest_.duel->mapGeneration, DuelControl::changeMap,
                                  std::string(map), 0};
}

void Client::buy_weapon(std::string_view weapon)
{
    if (!latest_.duel || !latest_.duel->anyLoadout || latest_.duel->phase != DuelPhase::freeze
        || weapon.empty() || weapon.size() > maxDuelWeaponId) {
        return;
    }
    duelControl_ = PendingControl{latest_.duel->round, latest_.duel->mapGeneration, DuelControl::buyWeapon,
                                  std::string(weapon), 0};
}

std::string Client::step(Tick localTick, sim::PlayerInput input, const ShotViews* shotViews)
{
    constexpr Tick retryTicks = tickRate / 8;
    switch (status_) {
    case Status::joining: {
        if (!started_) {
            started_ = localTick;
        }
        if (localTick - *started_ >= joinTimeout_) {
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
        write_slot_skins(packet, skins_);
        return packet.data;
    }
    case Status::connected:
        if (localTick - lastPacket_ >= peerTimeout) {
            currentLocalTick_ = std::max(currentLocalTick_, localTick);
            status_ = Status::timedOut;
            return {};
        }
        break;
    case Status::timedOut:
        return {};
    }

    input.tick = nextMove_++;
    if (spawned_ && (!latest_.duel || latest_.duel->phase == DuelPhase::fight ||
                     (rebaseWeapon_ && (latest_.duel->phase == DuelPhase::freeze ||
                                        latest_.duel->phase == DuelPhase::death ||
                                        latest_.duel->phase == DuelPhase::result)))) {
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
    currentLocalTick_ = std::max(currentLocalTick_, localTick);
    batch_.moves.front() = input;
    if (batch_.count < moveRedundancy) {
        ++batch_.count;
    }
    batch_.eventAck = eventAck_;
    if (skinsSynced_) batch_.skins.reset();
    else batch_.skins = skins_;
    batch_.control = DuelControl::none;
    batch_.map.clear();
    batch_.weapon.clear();
    if (const auto& duel = latest_.duel) {
        if (duel->phase == DuelPhase::loading && readyLoad_ && readyLoad_ == duel->loadId) {
            batch_.control = mapLoadResult_;
        } else if (duelControl_) {
            auto& pending = *duelControl_;
            if (pending.since == 0) pending.since = localTick;
            const auto bit = 1u << duel->slot;
            const bool accepted = (pending.command == DuelControl::skip && (duel->votes & bit))
                || (is_flag_control(pending.command) && ((duel->flags | duel->flagFailures) & bit))
                || (pending.command == DuelControl::pause && duel->paused)
                || (pending.command == DuelControl::resume && (!duel->paused || duel->deadline))
                || (pending.command == DuelControl::changeMap
                    && duel->phase == DuelPhase::loading &&
                    (duel->loadingMap == pending.map || pending.map == "random"))
                || (pending.command == DuelControl::buyWeapon
                    && (duel->phase != DuelPhase::freeze || duel->weapon == pending.map))
                || (pending.command == DuelControl::endSession
                    && duel->phase == DuelPhase::complete);
            const bool expired = localTick >= pending.since
                && localTick - pending.since > 2 * tickRate;
            if (pending.round != duel->round || pending.mapGeneration != duel->mapGeneration ||
                accepted || expired) {
                duelControl_.reset();
            } else {
                batch_.control = pending.command;
                if (pending.command == DuelControl::changeMap) batch_.map = pending.map;
                if (pending.command == DuelControl::buyWeapon) batch_.weapon = pending.map;
            }
        }
    }
    auto packet = seal(Kind::input, {session_, ++sequence_, snapshotAck_}, encode_moves(batch_), key_);
    const auto now = now_();
    inputSendTimes_[sequence_ % inputSendTimes_.size()] = {sequence_, now};
    update_network_stats(now);
    return packet;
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
        std::uint8_t seat = 0;
        std::array<SlotSkins, roomCapacity> welcomeSkins{};
        if (!body.get(tick) || !body.get(seat) || seat >= roomCapacity) {
            return;
        }
        for (auto& slotSkins : welcomeSkins) {
            if (!read_slot_skins(body, slotSkins)) return;
        }
        if (!body.rest.empty()) {
            return;
        }
        status_ = Status::connected;
        session_ = header.session;
        seat_ = seat;
        roomSkins_ = std::move(welcomeSkins);
        skinsSynced_ = (roomSkins_[seat_] == skins_);
        skinsSeqMin_ = skinsSynced_ ? 0 : sequence_ + 1;
        lossBaseline_ = newestSnapshot_ = header.sequence;
        predicted_.id = session_;
        lastPacket_ = localTick;
        eventClock_ = tick;
        localEventClock_ = localTick;
        // The welcome tick predates one inbound leg. Budget one RTT plus four
        // redundant commands so loss can be repaired before a move is due.
        nextMove_ = tick + std::min(maxMoveLead - 1, localTick - firstConnect_ + moveRedundancy);
    } else if (status_ == Status::connected && kind == Kind::snapshot
               && open(*kind, packet, key_, header, body)
               && header.session == session_) {
        record_snapshot(header, now_());
        if (header.sequence <= snapshotAck_) {
            return;
        }
        if (!skinsSynced_ && header.ack >= skinsSeqMin_) {
            roomSkins_[seat_] = skins_;
            skinsSynced_ = true;
        }
        EventBatch batch;
        const auto snapshot = decode_snapshot(body, history_, &batch);
        if (!snapshot || (snapshots_ != 0 && snapshot->tick <= latest_.tick)) {
            return;
        }
        history_.save(header.sequence, *snapshot);
        previousSequence_ = snapshotAck_;
        snapshotAck_ = header.sequence;
        previous_ = latest_;
        latest_ = *snapshot;
        lastSnapshotLocalTick_ = localTick;
        currentLocalTick_ = std::max(currentLocalTick_, localTick);
        eventClock_ = std::max(eventClock_ + (localTick - localEventClock_), latest_.tick);
        localEventClock_ = localTick;
        eventAck_ = std::max(eventAck_, batch.through);
        for (auto& event : batch.events) {
            if (event.id <= eventAck_) continue;
            eventAck_ = event.id;
            if (const auto* skins = std::get_if<SkinsEvent>(&event.payload)) {
                roomSkins_[skins->seat] = skins->skins;
            }
            if (event.expiry && (event.expiry <= eventClock_ || event.generation != latest_.generation))
                continue;
            if (events_.size() == eventHistory) events_.pop_front();
            events_.push_back(std::move(event));
        }
        if (latest_.generation != previous_.generation
            || (latest_.duel && (!previous_.duel || latest_.duel->round != previous_.duel->round))) {
            pending_.clear();
            batch_ = {};
            spawned_ = false;
            correction_ = {};
            blendTicks_ = 0;
            ring_.clear();
        }
        if (ring_.size() == remoteRingSize) {
            ring_.pop_front();
        }
        ring_.push_back({header.sequence, latest_});
        reconcile(latest_);
        lastPacket_ = localTick;
        ++snapshots_;
    }
}

std::vector<RoomEvent> Client::take_events(Tick localTick)
{
    const auto now = eventClock_ + (localTick - localEventClock_);
    std::vector<RoomEvent> result;
    for (auto& event : events_) {
        // Hits have no expiry. A replay from an earlier scene must never count again.
        const bool wrongScene = event.generation != latest_.generation &&
            (event.expiry || std::holds_alternative<HitEvent>(event.payload));
        if (!wrongScene && (!event.expiry || event.expiry > now))
            result.push_back(std::move(event));
    }
    events_.clear();
    return result;
}

std::string Client::leave()
{
    if (status_ != Status::connected) {
        return {};
    }
    return seal(Kind::leave, {session_, ++sequence_, snapshotAck_}, {}, key_);
}

} // namespace av::net
