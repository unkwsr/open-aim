#include "host_link.hpp"

#include "av/core/log.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <chrono>
#include <stdexcept>

namespace aimval {

HostLink::HostLink(std::wstring name)
{
    if (!name.starts_with(LR"(\\.\pipe\)")) {
        name = LR"(\\.\pipe\)" + name;
    }
    // The host may still be creating its server; retry for a few seconds.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    for (;;) {
        pipe_ = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                            OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (pipe_ != INVALID_HANDLE_VALUE) break;
        const auto error = GetLastError();
        if (std::chrono::steady_clock::now() >= deadline ||
            (error != ERROR_FILE_NOT_FOUND && error != ERROR_PIPE_BUSY)) {
            pipe_ = nullptr;
            throw std::runtime_error("Cannot connect to host pipe (error " +
                                     std::to_string(error) + ")");
        }
        if (error == ERROR_PIPE_BUSY) WaitNamedPipeW(name.c_str(), 250);
        else Sleep(100);
    }
    stop_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    write_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stop_ || !write_event_) {
        throw std::runtime_error("CreateEventW failed for host pipe");
    }
    reader_ = std::thread([this] { read_loop(); });
}

HostLink::~HostLink()
{
    if (stop_) SetEvent(stop_);
    if (reader_.joinable()) reader_.join();
    if (pipe_) CloseHandle(pipe_);
    if (stop_) CloseHandle(stop_);
    if (write_event_) CloseHandle(write_event_);
}

std::optional<nlohmann::json> HostLink::poll()
{
    std::scoped_lock lock(queue_mutex_);
    if (queue_.empty()) return std::nullopt;
    auto message = std::move(queue_.front());
    queue_.pop_front();
    return message;
}

std::vector<nlohmann::json> HostLink::take(std::string_view type)
{
    std::vector<nlohmann::json> taken;
    std::scoped_lock lock(queue_mutex_);
    for (auto it = queue_.begin(); it != queue_.end();) {
        if (it->is_object() && it->value("type", std::string()) == type) {
            taken.push_back(std::move(*it));
            it = queue_.erase(it);
        } else {
            ++it;
        }
    }
    return taken;
}

void HostLink::send(std::string_view type, nlohmann::json body)
{
    if (!connected_) return;
    if (!body.is_object()) body = nlohmann::json::object();
    body["type"] = type;
    const auto line = body.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace) + '\n';
    std::scoped_lock lock(write_mutex_);
    OVERLAPPED overlapped{};
    ResetEvent(write_event_);
    overlapped.hEvent = write_event_;
    DWORD written = 0;
    if (!WriteFile(pipe_, line.data(), static_cast<DWORD>(line.size()), nullptr, &overlapped) &&
        GetLastError() != ERROR_IO_PENDING) {
        connected_ = false;
        return;
    }
    if (!GetOverlappedResult(pipe_, &overlapped, &written, TRUE) || written != line.size()) {
        connected_ = false;
    }
}

void HostLink::read_loop()
{
    HANDLE read_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::string pending;
    char buffer[16384];
    while (read_event) {
        OVERLAPPED overlapped{};
        ResetEvent(read_event);
        overlapped.hEvent = read_event;
        DWORD got = 0;
        if (!ReadFile(pipe_, buffer, sizeof(buffer), nullptr, &overlapped)) {
            const auto error = GetLastError();
            if (error != ERROR_IO_PENDING && error != ERROR_MORE_DATA) break;
        }
        const HANDLE waits[]{read_event, stop_};
        if (WaitForMultipleObjects(2, waits, FALSE, INFINITE) != WAIT_OBJECT_0) {
            CancelIoEx(pipe_, &overlapped);
            GetOverlappedResult(pipe_, &overlapped, &got, TRUE);
            break;
        }
        if (!GetOverlappedResult(pipe_, &overlapped, &got, FALSE) &&
            GetLastError() != ERROR_MORE_DATA) {
            break;
        }
        pending.append(buffer, got);
        for (auto end = pending.find('\n'); end != pending.npos; end = pending.find('\n')) {
            const auto line = pending.substr(0, end);
            pending.erase(0, end + 1);
            if (line.find_first_not_of(" \r\t") == line.npos) continue;
            auto message = nlohmann::json::parse(line, nullptr, false);
            if (message.is_discarded() || !message.is_object() || !message.contains("type") ||
                !message["type"].is_string()) {
                av::log(av::LogLevel::warning, "Host pipe: ignored malformed message");
                // odd-pcs-v1: an unreadable drill must fail, not leave the loading screen waiting forever.
                if (line.find(R"("type":"load")") != line.npos) {
                    send("error", {{"msg", "This drill contains text the game cannot read."}, {"for", "load"}});
                }
                continue;
            }
            std::scoped_lock lock(queue_mutex_);
            queue_.push_back(std::move(message));
        }
    }
    if (read_event) CloseHandle(read_event);
    connected_ = false;
}

}
