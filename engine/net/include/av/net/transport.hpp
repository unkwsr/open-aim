#pragma once

#include "av/net/udp_socket.hpp"

#include <array>
#include <bit>
#include <concepts>
#include <string>
#include <string_view>
#include <type_traits>

namespace av::net {

inline constexpr std::size_t maxDatagram = 1024;
inline constexpr int tickRate = 128;
// AV12 carries the combined Duel controls, result and player presentation schema.
inline constexpr std::string_view gameUdpVersion = "AV12";
inline constexpr std::string_view adminProtocolVersion = "AV3";
inline constexpr std::size_t sealedOverhead = gameUdpVersion.size() + sizeof(std::uint8_t)
    + 3 * sizeof(std::uint64_t) + 16;
inline constexpr std::size_t maxSealedBody = maxDatagram - sealedOverhead;
using Tick = std::uint64_t;
using Tag = std::array<char, 16>;

enum class Kind : std::uint8_t {
    hello = 1, challenge, connect, welcome, input, snapshot, leave,
    adminHello, adminChallenge, createRoom, roomCreated, lookupRoom, roomStatus,
    sessionStatus, sessionReport, endSession, loadRoomMap, refreshScenes,
    roomError, sessionScene, sceneReport,
};

enum class RoomError : std::uint8_t {
    none = 0,
    noPlayableScenes = 1,
    mapBusy = 2,
    rulesetMissing = 3,
};

inline bool is_admin_request(std::optional<Kind> kind)
{
    return kind == Kind::adminHello || kind == Kind::createRoom || kind == Kind::lookupRoom
        || kind == Kind::sessionStatus || kind == Kind::endSession || kind == Kind::loadRoomMap
        || kind == Kind::refreshScenes || kind == Kind::sessionScene;
}

inline std::string_view bytes(const Tag& tag) { return {tag.data(), tag.size()}; }

// Integers are little endian. All reads consume complete fields or fail.
class Writer {
public:
    template <std::integral T>
    void put(T field)
    {
        using U = std::make_unsigned_t<T>;
        auto value = std::bit_cast<U>(field);
        for (std::size_t i = 0; i < sizeof(T); ++i) {
            data.push_back(static_cast<char>(value & 0xff));
            value >>= 8;
        }
    }

    void put(const Tag& tag) { data.append(bytes(tag)); }
    std::string data;
};

class Reader {
public:
    explicit Reader(std::string_view data) : rest(data) {}

    template <std::integral T>
    bool get(T& field)
    {
        if (rest.size() < sizeof(T)) {
            return false;
        }
        using U = std::make_unsigned_t<T>;
        U value{};
        for (std::size_t i = 0; i < sizeof(T); ++i) {
            value |= static_cast<U>(static_cast<unsigned char>(rest[i])) << (i * 8);
        }
        field = std::bit_cast<T>(value);
        rest.remove_prefix(sizeof(T));
        return true;
    }

    bool get(Tag& tag);
    std::string_view rest;
};

[[nodiscard]] std::string random_secret();
[[nodiscard]] Tag random_tag();
[[nodiscard]] Tag mac(std::string_view key, std::string_view data);
[[nodiscard]] bool same_tag(const Tag& a, const Tag& b);

[[nodiscard]] Writer message(Kind kind);
[[nodiscard]] std::optional<Kind> read_kind(Reader& reader);

struct Challenge {
    Tag nonce{};
    Tag cookie{};
};

[[nodiscard]] std::string hello(Kind kind, const Tag& nonce);
[[nodiscard]] std::optional<Challenge> read_challenge(Reader& body);

class Cookies {
public:
    [[nodiscard]] Tag issue(UdpEndpoint peer, const Tag& nonce, Tick now, Kind kind) const;
    [[nodiscard]] bool verify(UdpEndpoint peer, const Challenge& proof, Tick now, Kind kind) const;

private:
    std::string key_ = random_secret();
};

struct Header {
    std::uint64_t session = 0;
    std::uint64_t sequence = 0;
    std::uint64_t ack = 0;
};

[[nodiscard]] std::string seal(Kind kind, Header header, std::string_view body, const Tag& key);
[[nodiscard]] bool open(Kind kind, std::string_view packet, const Tag& key, Header& header,
                        Reader& body);

class ReceiveWindow {
public:
    [[nodiscard]] bool accept(std::uint64_t sequence);
    [[nodiscard]] std::uint64_t newest() const { return newest_; }

private:
    std::uint64_t newest_ = 0;
    std::uint64_t seen_ = 0;
};

} // namespace av::net
