#include "av/net/udp_socket.hpp"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <limits>
#include <stdexcept>
#include <string>

namespace av::net {
namespace {

#ifdef _WIN32
using Socket = SOCKET;
using AddressLength = int;
using BufferLength = int;
constexpr Socket invalidSocket = INVALID_SOCKET;

class Winsock {
public:
    Winsock()
    {
        WSADATA data{};
        const int error = WSAStartup(MAKEWORD(2, 2), &data);
        if (error != 0) {
            throw std::runtime_error("WSAStartup failed: " + std::to_string(error));
        }
    }
    ~Winsock() { WSACleanup(); }
};

int socket_error() { return WSAGetLastError(); }
void close_socket(Socket socket) { closesocket(socket); }
bool set_nonblocking(Socket socket)
{
    u_long enabled = 1;
    return ioctlsocket(socket, FIONBIO, &enabled) == 0;
}
bool transient_receive_error(int error)
{
    return error == WSAEWOULDBLOCK || error == WSAEINTR
        || error == WSAECONNRESET;
}
#else
using Socket = int;
using AddressLength = socklen_t;
using BufferLength = std::size_t;
constexpr Socket invalidSocket = -1;

int socket_error() { return errno; }
void close_socket(Socket socket) { close(socket); }
bool set_nonblocking(Socket socket)
{
    const int flags = fcntl(socket, F_GETFL);
    return flags != -1 && fcntl(socket, F_SETFL, flags | O_NONBLOCK) != -1;
}
bool transient_receive_error(int error)
{
    return error == EAGAIN || error == EWOULDBLOCK || error == EINTR
        || error == ECONNREFUSED;
}
#endif

void initialize_sockets()
{
#ifdef _WIN32
    static const Winsock winsock;
#endif
}

[[noreturn]] void fail(std::string_view operation, int error)
{
    throw std::runtime_error(std::string(operation) + " failed: " + std::to_string(error));
}

sockaddr_in address(UdpEndpoint endpoint)
{
    sockaddr_in result{};
    result.sin_family = AF_INET;
    result.sin_addr.s_addr = endpoint.ipv4;
    result.sin_port = htons(endpoint.port);
    return result;
}

} // namespace

UdpSocket::UdpSocket()
{
    initialize_sockets();
    const Socket socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socket == invalidSocket) {
        fail("UDP socket", socket_error());
    }
    if (!set_nonblocking(socket)) {
        const int error = socket_error();
        close_socket(socket);
        fail("Nonblocking UDP", error);
    }
    handle_ = static_cast<std::uintptr_t>(socket);
}

UdpSocket::~UdpSocket()
{
    close_socket(static_cast<Socket>(handle_));
}

UdpEndpoint UdpSocket::resolve(const char* host, std::uint16_t port)
{
    initialize_sockets();
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* result = nullptr;
    const int error = getaddrinfo(host, nullptr, &hints, &result);
    if (error != 0) {
        fail("IPv4 hostname lookup", error);
    }
    const auto ipv4 = reinterpret_cast<const sockaddr_in*>(result->ai_addr)->sin_addr.s_addr;
    freeaddrinfo(result);
    return {ipv4, port};
}

void UdpSocket::bind(std::uint16_t port, bool loopback)
{
    bind({htonl(loopback ? INADDR_LOOPBACK : INADDR_ANY), port});
}

void UdpSocket::bind(UdpEndpoint endpoint)
{
    const auto local = address(endpoint);
#ifdef _WIN32
    const int enabled = 1;
    if (setsockopt(static_cast<Socket>(handle_), SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
                   reinterpret_cast<const char*>(&enabled), sizeof(enabled)) != 0) {
        fail("Exclusive UDP address", socket_error());
    }
#endif
    if (::bind(static_cast<Socket>(handle_), reinterpret_cast<const sockaddr*>(&local),
               sizeof(local)) != 0) {
        fail("UDP bind on port " + std::to_string(endpoint.port), socket_error());
    }
}

std::uint16_t UdpSocket::port() const
{
    sockaddr_in local{};
    AddressLength length = sizeof(local);
    if (getsockname(static_cast<Socket>(handle_), reinterpret_cast<sockaddr*>(&local),
                    &length) != 0) {
        fail("UDP socket address", socket_error());
    }
    return ntohs(local.sin_port);
}

bool UdpSocket::send(UdpEndpoint endpoint, std::string_view bytes) const
{
    if (bytes.size() > 65507) {
        return false;
    }
    const auto target = address(endpoint);
    const auto length = static_cast<BufferLength>(bytes.size());
    const auto sent = sendto(static_cast<Socket>(handle_), bytes.data(), length, 0,
                             reinterpret_cast<const sockaddr*>(&target), sizeof(target));
    return sent >= 0 && static_cast<std::size_t>(sent) == bytes.size();
}

std::optional<std::string_view> UdpSocket::receive(std::span<char> buffer,
                                                   UdpEndpoint& sender) const
{
    sockaddr_in remote{};
    AddressLength length = sizeof(remote);
#ifdef _WIN32
    constexpr int flags = 0;
#else
    constexpr int flags = MSG_TRUNC;
#endif
    const auto size = recvfrom(static_cast<Socket>(handle_), buffer.data(),
                               static_cast<BufferLength>(buffer.size()), flags,
                               reinterpret_cast<sockaddr*>(&remote), &length);
    if (size < 0) {
        const int error = socket_error();
#ifdef _WIN32
        if (error == WSAEMSGSIZE) {
            // Consumed an oversized datagram. An empty view is never a valid packet.
            return std::string_view{};
        }
#endif
        if (transient_receive_error(error)) {
            return std::nullopt;
        }
        fail("UDP receive", error);
    }
    if (static_cast<std::size_t>(size) > buffer.size()) {
        return std::string_view{};
    }
    sender = {remote.sin_addr.s_addr, ntohs(remote.sin_port)};
    return std::string_view(buffer.data(), static_cast<std::size_t>(size));
}

} // namespace av::net
