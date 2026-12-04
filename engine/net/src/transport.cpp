#include "av/net/transport.hpp"

#include <openssl/crypto.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>

#include <algorithm>
#include <stdexcept>

namespace av::net {
namespace {

constexpr Tick cookiePeriod = tickRate * 4;

void fill_random(char* buffer, int size)
{
    if (RAND_bytes(reinterpret_cast<unsigned char*>(buffer), size) != 1) {
        throw std::runtime_error("Could not generate secure network credentials");
    }
}

} // namespace

bool Reader::get(Tag& tag)
{
    if (rest.size() < tag.size()) {
        return false;
    }
    std::copy_n(rest.begin(), tag.size(), tag.begin());
    rest.remove_prefix(tag.size());
    return true;
}

std::string random_secret()
{
    std::string key(32, '\0');
    fill_random(key.data(), 32);
    return key;
}

Tag random_tag()
{
    Tag tag;
    fill_random(tag.data(), static_cast<int>(tag.size()));
    return tag;
}

Tag mac(std::string_view key, std::string_view data)
{
    unsigned char digest[EVP_MAX_MD_SIZE];
    if (!HMAC(EVP_sha256(), key.data(), static_cast<int>(key.size()),
              reinterpret_cast<const unsigned char*>(data.data()), data.size(), digest, nullptr)) {
        throw std::runtime_error("Could not authenticate network packet");
    }
    Tag tag;
    std::copy_n(reinterpret_cast<const char*>(digest), tag.size(), tag.begin());
    return tag;
}

bool same_tag(const Tag& a, const Tag& b)
{
    return CRYPTO_memcmp(a.data(), b.data(), a.size()) == 0;
}

Writer message(Kind kind)
{
    Writer writer;
    writer.data = kind >= Kind::adminHello ? adminProtocolVersion : gameUdpVersion;
    writer.put(static_cast<std::uint8_t>(kind));
    return writer;
}

std::optional<Kind> read_kind(Reader& reader)
{
    if (reader.rest.size() > maxDatagram) {
        return std::nullopt;
    }
    const auto parse = [&](std::string_view version) -> std::optional<Kind> {
        if (reader.rest.size() < version.size() + 1
            || reader.rest.substr(0, version.size()) != version) {
            return std::nullopt;
        }
        Reader candidate(reader.rest.substr(version.size()));
        std::uint8_t kind = 0;
        if (!candidate.get(kind) || kind < static_cast<unsigned>(Kind::hello)
            || kind > static_cast<unsigned>(Kind::sceneReport)) {
            return std::nullopt;
        }
        const auto type = static_cast<Kind>(kind);
        if ((type >= Kind::adminHello) != (version == adminProtocolVersion)) {
            return std::nullopt;
        }
        reader.rest = candidate.rest;
        return type;
    };
    if (const auto kind = parse(gameUdpVersion)) {
        return kind;
    }
    return parse(adminProtocolVersion);
}

std::string hello(Kind kind, const Tag& nonce)
{
    auto writer = message(kind);
    writer.put(nonce);
    writer.put(Tag{});
    return writer.data;
}

std::optional<Challenge> read_challenge(Reader& body)
{
    Challenge proof;
    if (body.get(proof.nonce) && body.get(proof.cookie) && body.rest.empty()) {
        return proof;
    }
    return std::nullopt;
}

Tag Cookies::issue(UdpEndpoint peer, const Tag& nonce, Tick now, Kind kind) const
{
    auto writer = message(kind);
    writer.put(peer.ipv4);
    writer.put(peer.port);
    writer.put(nonce);
    writer.put(now / cookiePeriod);
    return mac(key_, writer.data);
}

bool Cookies::verify(UdpEndpoint peer, const Challenge& proof, Tick now, Kind kind) const
{
    return same_tag(proof.cookie, issue(peer, proof.nonce, now, kind))
        || (now >= cookiePeriod
            && same_tag(proof.cookie, issue(peer, proof.nonce, now - cookiePeriod, kind)));
}

std::string seal(Kind kind, Header header, std::string_view body, const Tag& key)
{
    if (body.size() > maxSealedBody) {
        throw std::length_error("AimVal datagram exceeds the wire limit");
    }
    auto writer = message(kind);
    writer.put(header.session);
    writer.put(header.sequence);
    writer.put(header.ack);
    writer.data.append(body);
    writer.put(mac(bytes(key), writer.data));
    return writer.data;
}

bool open(Kind kind, std::string_view packet, const Tag& key, Header& header, Reader& body)
{
    Tag expected;
    if (packet.size() < expected.size() || packet.size() > maxDatagram) {
        return false;
    }
    const auto signedData = packet.substr(0, packet.size() - expected.size());
    Reader signature(packet.substr(signedData.size()));
    signature.get(expected);
    body = Reader(signedData);
    return read_kind(body) == kind && body.get(header.session) && header.session != 0
        && body.get(header.sequence) && header.sequence != 0 && body.get(header.ack)
        && same_tag(expected, mac(bytes(key), signedData));
}

bool ReceiveWindow::accept(std::uint64_t sequence)
{
    if (sequence == 0) {
        return false;
    }
    if (sequence > newest_) {
        const auto advance = sequence - newest_;
        seen_ = advance < 64 ? (seen_ << advance) | 1 : 1;
        newest_ = sequence;
        return true;
    }
    const auto age = newest_ - sequence;
    if (age >= 64 || (seen_ & (std::uint64_t{1} << age)) != 0) {
        return false;
    }
    seen_ |= std::uint64_t{1} << age;
    return true;
}

} // namespace av::net
