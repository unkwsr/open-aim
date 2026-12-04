#pragma once

#include "av/net/simulation.hpp"

#include <functional>
#include <memory>

namespace av::net {

class DuelBot;
using SoloBotFactory = std::function<std::unique_ptr<DuelBot>(std::string_view rank)>;
using DuelHistory = std::function<void(const Tag&, std::string_view map, std::string_view setup,
                                       const DuelState&)>;
using DuelFlagSink = std::function<bool(const Tag&, std::string_view map, const DuelFlag&)>;

struct DuelStorage {
    std::size_t pvp = 0;
    std::size_t solo = 0;
};

inline constexpr Tick peerTimeout = 5 * tickRate;
inline constexpr Tick emptyRoomTimeout = 60 * tickRate;
inline constexpr std::uint64_t maxTokenLifetime = 60;

struct RoomToken {
    Tag room{};
    Tag nonce{};
    std::uint64_t expires = 0; // Unix seconds.
    Tag signature{};
};

void write_token(Writer& writer, const RoomToken& token);
[[nodiscard]] std::optional<RoomToken> read_token(Reader& reader);
[[nodiscard]] RoomToken issue_token(std::string_view secret, const Tag& room,
                                    std::uint64_t expires, const Tag& seat = {});
[[nodiscard]] Tag session_key(const Challenge& proof, const RoomToken& token);
void write_welcome(Writer& writer, Tick tick, std::uint8_t seat,
                   const std::array<SlotSkins, roomCapacity>& skins = {});
[[nodiscard]] std::string create_room_request(const Challenge& proof, std::string_view secret,
                                              std::string_view map, std::string_view mode,
                                              std::string_view bot = {},
                                              const std::array<Tag, roomCapacity>& seats = {},
                                              DuelTiming timing = {});

using SendPacket = std::function<void(UdpEndpoint, std::string_view)>;
enum class RewindMode { enabled, disabled };

class Rooms {
public:
    Rooms(std::size_t limit, std::string secret,
          SimulationFactory simulation = make_placeholder_simulation,
          RewindMode rewind = RewindMode::enabled, SoloBotFactory soloBot = {},
          DuelHistory history = {}, std::function<bool(std::string_view)> refreshScenes = {},
          DuelFlagSink flags = {});
    ~Rooms();

    void receive(UdpEndpoint from, std::string_view packet, Tick now, std::uint64_t unixSeconds,
                 const SendPacket& send);
    void admin(UdpEndpoint from, std::string_view packet, Tick now, const SendPacket& send);
    std::size_t step(Tick now, const SendPacket& send);
    [[nodiscard]] std::size_t room_count() const;
    [[nodiscard]] std::size_t peer_count() const;
    [[nodiscard]] std::uint64_t hit_count() const;
    [[nodiscard]] DuelStorage duel_storage() const;

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace av::net
