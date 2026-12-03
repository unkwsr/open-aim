#pragma once

#include "av/net/moves.hpp"
#include "av/net/rooms.hpp"
#include "av/net/snapshots.hpp"

#include <deque>

namespace av::net {

inline constexpr Tick remoteBufferTicks = 1;
inline constexpr int correctionBlendTicks = 8;

struct PlayerPose {
    std::uint64_t id = 0;
    double x = 0;
    double y = 0;
    double z = 0;
};

struct RemoteView {
    ShotView time;
    PlayerPose player;
    double crouch = 0;
};

class Client {
public:
    enum class Status { joining, connected, timedOut };

    explicit Client(RoomToken token, PredictMove predict);
    // Supply the actual displayed views if render and input sampling are separate.
    [[nodiscard]] std::string step(Tick localTick, sim::PlayerInput input,
                                   const ShotViews* shotViews = nullptr);
    void receive(std::string_view packet, Tick localTick);
    [[nodiscard]] std::string leave();

    [[nodiscard]] Status status() const { return status_; }
    [[nodiscard]] std::uint64_t id() const { return session_; }
    [[nodiscard]] std::uint64_t snapshot_count() const { return snapshots_; }
    [[nodiscard]] const Snapshot& latest() const { return latest_; }
    [[nodiscard]] const PlayerState& predicted() const { return predicted_; }
    [[nodiscard]] PlayerPose local_pose() const;
    [[nodiscard]] std::optional<RemoteView> remote_view(std::uint16_t fraction = 0) const;
    [[nodiscard]] std::uint64_t correction_count() const { return corrections_; }

private:
    void reconcile(const Snapshot& snapshot);

    struct PredictedMove {
        sim::PlayerInput input;
        PlayerState state;
    };

    RoomToken token_;
    PredictMove predict_;
    Tag nonce_ = random_tag();
    std::optional<Challenge> proof_;
    Tag key_{};
    Status status_ = Status::joining;
    std::optional<Tick> started_;
    Tick nextRetry_ = 0;
    Tick firstConnect_ = 0;
    Tick nextMove_ = 0;
    Tick lastPacket_ = 0;
    std::uint64_t session_ = 0;
    std::uint64_t sequence_ = 0;
    std::uint64_t snapshotAck_ = 0;
    std::uint64_t previousSequence_ = 0;
    std::uint64_t snapshots_ = 0;
    Snapshot previous_;
    Snapshot latest_;
    SnapshotHistory history_;
    MoveBatch batch_;
    std::deque<PredictedMove> pending_;
    PlayerState predicted_;
    sim::Vec3 correction_{};
    int blendTicks_ = 0;
    bool spawned_ = false;
    std::uint64_t corrections_ = 0;
};

} // namespace av::net
