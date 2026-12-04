#include "av/net/transport.hpp"
#include "av_net_codec.h"

#include <openssl/rand.h>

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace av::net {
namespace {

void fill_random(char* buffer, int size)
{
    if (RAND_bytes(reinterpret_cast<unsigned char*>(buffer), size) != 1) {
        throw std::runtime_error("Could not generate secure network credentials");
    }
}

AvSlice to_slice(std::string_view sv)
{
    return {reinterpret_cast<const std::uint8_t*>(sv.data()), sv.size()};
}

AvTag to_av_tag(const Tag& tag)
{
    AvTag out{};
    std::memcpy(out.bytes, tag.data(), sizeof(out.bytes));
    return out;
}

Tag from_av_tag(const AvTag& tag)
{
    Tag out{};
    std::memcpy(out.data(), tag.bytes, sizeof(tag.bytes));
    return out;
}

std::string take_bytes(AvBytes bytes)
{
    std::string out;
    if (bytes.data && bytes.len > 0) {
        out.assign(reinterpret_cast<const char*>(bytes.data), bytes.len);
    }
    av_net_bytes_free(bytes);
    return out;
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
    return from_av_tag(av_net_mac(to_slice(key), to_slice(data)));
}

bool same_tag(const Tag& a, const Tag& b)
{
    return av_net_same_tag(to_av_tag(a), to_av_tag(b));
}

Writer message(Kind kind)
{
    Writer writer;
    writer.data = take_bytes(av_net_message(static_cast<std::uint8_t>(kind)));
    return writer;
}

std::optional<Kind> read_kind(Reader& reader)
{
    std::uint8_t kind = 0;
    std::size_t consumed = 0;
    if (!av_net_read_kind(to_slice(reader.rest), &kind, &consumed)) {
        return std::nullopt;
    }
    reader.rest.remove_prefix(consumed);
    return static_cast<Kind>(kind);
}

std::string hello(Kind kind, const Tag& nonce)
{
    return take_bytes(av_net_hello(static_cast<std::uint8_t>(kind), to_av_tag(nonce)));
}

std::optional<Challenge> read_challenge(Reader& body)
{
    AvChallenge c{};
    if (!av_net_read_challenge(to_slice(body.rest), &c)) {
        return std::nullopt;
    }
    body.rest = {};
    return Challenge{from_av_tag(c.nonce), from_av_tag(c.cookie)};
}

Tag Cookies::issue(UdpEndpoint peer, const Tag& nonce, Tick now, Kind kind) const
{
    return from_av_tag(av_net_cookies_issue(
        to_slice(key_), peer.ipv4, peer.port, to_av_tag(nonce), now,
        static_cast<std::uint8_t>(kind)));
}

bool Cookies::verify(UdpEndpoint peer, const Challenge& proof, Tick now, Kind kind) const
{
    return av_net_cookies_verify(
        to_slice(key_), peer.ipv4, peer.port, to_av_tag(proof.nonce),
        to_av_tag(proof.cookie), now, static_cast<std::uint8_t>(kind));
}

std::string seal(Kind kind, Header header, std::string_view body, const Tag& key)
{
    AvBytes packet{};
    const AvHeader avHeader{header.session, header.sequence, header.ack};
    if (!av_net_seal(static_cast<std::uint8_t>(kind), avHeader, to_slice(body),
                     to_av_tag(key), &packet)) {
        throw std::length_error("AimVal datagram exceeds the wire limit");
    }
    return take_bytes(packet);
}

bool open(Kind kind, std::string_view packet, const Tag& key, Header& header, Reader& body)
{
    AvHeader avHeader{};
    std::size_t bodyOffset = 0;
    std::size_t bodyLen = 0;
    if (!av_net_open(static_cast<std::uint8_t>(kind), to_slice(packet), to_av_tag(key),
                     &avHeader, &bodyOffset, &bodyLen)) {
        return false;
    }
    header = {avHeader.session, avHeader.sequence, avHeader.ack};
    body = Reader(packet.substr(bodyOffset, bodyLen));
    return true;
}

bool ReceiveWindow::accept(std::uint64_t sequence)
{
    AvReceiveWindow win{newest_, seen_};
    const bool accepted = av_net_receive_window_accept(&win, sequence);
    newest_ = win.newest;
    seen_ = win.seen;
    return accepted;
}

} // namespace av::net
