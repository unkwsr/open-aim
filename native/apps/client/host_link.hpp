#pragma once

// Round-only mode: a host app (the Electron game) owns every menu and drives this
// process over a Windows named pipe. Messages are newline-delimited JSON objects with
// a "type" field. The host creates the pipe server; this process connects as a client.

#include <nlohmann/json.hpp>

#include <atomic>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace aimval {

class HostLink {
public:
    // name is the bare pipe name, or a full \\.\pipe\ path.
    explicit HostLink(std::wstring name);
    ~HostLink();
    HostLink(const HostLink&) = delete;
    HostLink& operator=(const HostLink&) = delete;

    // Next message from the host, if any. Never blocks.
    [[nodiscard]] std::optional<nlohmann::json> poll();
    // replay-controls-v1: removes and returns only the queued messages of this type (in order),
    // leaving the rest for poll(). Lets a playing round take its Watch controls.
    [[nodiscard]] std::vector<nlohmann::json> take(std::string_view type);
    // Sends {"type": type, ...body}. Safe from any thread; drops silently once disconnected.
    void send(std::string_view type, nlohmann::json body = nlohmann::json::object());
    [[nodiscard]] bool connected() const noexcept { return connected_.load(); }

private:
    void read_loop();

    void* pipe_{};
    void* stop_{};
    void* write_event_{};
    std::atomic_bool connected_{true};
    std::mutex queue_mutex_, write_mutex_;
    std::deque<nlohmann::json> queue_;
    std::thread reader_;
};

}
