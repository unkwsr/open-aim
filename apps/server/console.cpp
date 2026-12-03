#include "console.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <cerrno>
#include <poll.h>
#include <unistd.h>
#endif

#include <array>
#include <span>

namespace av::server {
namespace {

int read_available(std::span<char> buffer)
{
#ifdef _WIN32
    const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    switch (GetFileType(input)) {
    case FILE_TYPE_CHAR: {
        DWORD count = 0;
        if (!GetNumberOfConsoleInputEvents(input, &count)) {
            return -1;
        }
        if (count == 0) {
            return 0;
        }
        std::array<INPUT_RECORD, 32> records{};
        if (!ReadConsoleInputW(input, records.data(),
                               static_cast<DWORD>(records.size()), &count)) {
            return -1;
        }
        std::size_t used = 0;
        for (DWORD i = 0; i < count; ++i) {
            const auto& event = records[i];
            if (event.EventType == KEY_EVENT && event.Event.KeyEvent.bKeyDown) {
                const auto key = event.Event.KeyEvent.uChar.UnicodeChar;
                if (key > 0 && key <= 127) {
                    buffer[used++] = key == '\r' ? '\n' : static_cast<char>(key);
                }
            }
        }
        return static_cast<int>(used);
    }
    case FILE_TYPE_PIPE: {
        DWORD available = 0;
        if (!PeekNamedPipe(input, nullptr, 0, nullptr, &available, nullptr)) {
            return -1;
        }
        if (available == 0) {
            return 0;
        }
        if (available < buffer.size()) {
            buffer = buffer.first(available);
        }
        break;
    }
    case FILE_TYPE_DISK:
        break;
    default:
        return -1;
    }
    DWORD count = 0;
    if (!ReadFile(input, buffer.data(), static_cast<DWORD>(buffer.size()), &count, nullptr)
        || count == 0) {
        return -1;
    }
    return static_cast<int>(count);
#else
    pollfd input{STDIN_FILENO, POLLIN, 0};
    const auto ready = poll(&input, 1, 0);
    if (ready == 0 || (ready < 0 && errno == EINTR)) {
        return 0;
    }
    if (ready < 0 || (input.revents & (POLLERR | POLLNVAL))) {
        return -1;
    }
    const auto count = read(STDIN_FILENO, buffer.data(), buffer.size());
    if (count < 0 && (errno == EINTR || errno == EAGAIN)) {
        return 0;
    }
    return count > 0 ? static_cast<int>(count) : -1;
#endif
}

} // namespace

std::vector<std::string> Console::read_lines()
{
    std::vector<std::string> lines;
    if (closed_) {
        return lines;
    }
    std::array<char, 256> buffer{};
    const auto count = read_available(buffer);
    closed_ = count < 0;
    for (int i = 0; i < count; ++i) {
        const char c = buffer[i];
        if (c == '\n') {
            if (!discard_ && !pending_.empty()) {
                lines.push_back(pending_);
            }
            pending_.clear();
            discard_ = false;
        } else if (!discard_ && c == '\b' && !pending_.empty()) {
            pending_.pop_back();
        } else if (!discard_ && c != '\r' && c != '\b') {
            pending_.push_back(c);
            discard_ = pending_.size() > 64;
        }
    }
    return lines;
}

} // namespace av::server
