#pragma once

#include "av/net/moves.hpp"
#include "av/net/rooms.hpp"
#include "av/net/snapshots.hpp"

#include <array>
#include <chrono>
#include <deque>
#include <functional>
#include <optional>
#include <set>

namespace av::net {

inline constexpr Tick remoteBufferTicks = 1;
inline constexpr std::size_t remoteRingSize = 32;
inline constexpr double maxExtrapolationSeconds = 0.050;
inline constexpr int correctionBlendTicks = 8;

enum class CorrectionMode : std::uint8_t { snap, blend };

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
    sim::Vec3 velocity{};
    double yaw = 0;
    double pitch = 0;
    bool grounded = true;
    WeaponSnapshot weapon{};
};

struct NetworkStats {
    std::optional<double> rttMs;
    std::optional<double> packetLossPercent;
};

class Client {
public:
    using Clock = std::chrono::steady_clock;
    enum class Status { joining, connected, timedOut };

    explicit Client(RoomToken token, PredictMove predict,
                    std::function<Clock::time_point()> now = Clock::now);
    // Supply the actual displayed views if render and input sampling are separate.
    [[nodiscard]] std::string step(Tick localTick, sim::PlayerInput input,
                                   const ShotViews* shotViews = nullptr);
    void receive(std::string_view packet, Tick localTick);
    [[nodiscard]] std::string leave();
    [[nodiscard]] std::vector<RoomEvent> take_events(Tick localTick);
    void map_ready(std::uint32_t loadId, bool success = true)
    {
        readyLoad_ = loadId;
        mapLoadResult_ = success ? DuelControl::mapReady : DuelControl::mapFailed;
    }
    void duel_control(DuelControl command);
    void set_remote_buffer_ticks(Tick ticks);
    void set_weapon_reconcile(std::function<void(const Snapshot&, const PlayerState&)> rebase)
    {
        rebaseWeapon_ = std::move(rebase);
    }
    void set_skins(SlotSkins skins) { skins_ = std::move(skins); }
    [[nodiscard]] Tick remote_buffer_ticks() const { return bufferTicks_; }
    void set_correction_mode(CorrectionMode mode) { correctionMode_ = mode; }
    [[nodiscard]] CorrectionMode correction_mode() const { return correctionMode_; }

    [[nodiscard]] Status status() const { return status_; }
    [[nodiscard]] std::uint64_t id() const { return session_; }
    [[nodiscard]] Tick next_move_tick() const { return nextMove_; }
    [[nodiscard]] std::uint64_t snapshot_count() const { return snapshots_; }
    [[nodiscard]] const Snapshot& latest() const { return latest_; }
    [[nodiscard]] const PlayerState& predicted() const { return predicted_; }
    [[nodiscard]] PlayerPose local_pose() const;
    [[nodiscard]] std::optional<RemoteView> remote_view(std::uint16_t fraction = 0) const;
    [[nodiscard]] std::uint64_t correction_count() const { return corrections_; }
    [[nodiscard]] const NetworkStats& network_stats() const { return networkStats_; }

private:
    void reconcile(const Snapshot& snapshot);
    void record_snapshot(const Header& header, Clock::time_point now);
    void update_network_stats(Clock::time_point now);

    struct PredictedMove {
        sim::PlayerInput input;
        PlayerState state;
    };

    struct PacketTime {
        std::uint64_t sequence = 0;
        Clock::time_point time;
    };

    struct RttSample {
        Clock::time_point time;
        double ms;
    };

    RoomToken token_;
    PredictMove predict_;
    std::function<void(const Snapshot&, const PlayerState&)> rebaseWeapon_;
    std::function<Clock::time_point()> now_;
    std::array<PacketTime, 256> inputSendTimes_{};
    std::uint64_t newestMeasuredAck_ = 0;
    std::deque<RttSample> rttSamples_;
    std::uint64_t lossBaseline_ = 0;
    std::uint64_t newestSnapshot_ = 0;
    std::deque<PacketTime> snapshotHighs_;
    std::set<std::uint64_t> receivedSnapshots_;
    std::optional<Clock::time_point> nextStatsUpdate_;
    NetworkStats networkStats_;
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
    std::uint64_t eventAck_ = 0;
    Tick eventClock_ = 0, localEventClock_ = 0;
    std::deque<RoomEvent> events_;
    std::uint64_t previousSequence_ = 0;
    std::uint64_t snapshots_ = 0;
    struct RingEntry {
        std::uint64_t sequence = 0;
        Snapshot snapshot;
    };
    Snapshot previous_;
    Snapshot latest_;
    std::deque<RingEntry> ring_;
    Tick bufferTicks_ = remoteBufferTicks;
    CorrectionMode correctionMode_ = CorrectionMode::snap;
    Tick currentLocalTick_ = 0;
    Tick lastSnapshotLocalTick_ = 0;
    SnapshotHistory history_;
    MoveBatch batch_;
    SlotSkins skins_;
    std::optional<std::pair<std::uint32_t, DuelControl>> duelControl_;
    std::uint32_t readyLoad_ = 0;
    DuelControl mapLoadResult_ = DuelControl::none;
    std::deque<PredictedMove> pending_;
    PlayerState predicted_;
    sim::Vec3 correction_{};
    int blendTicks_ = 0;
    bool spawned_ = false;
    std::uint64_t corrections_ = 0;
};

} // namespace av::net
