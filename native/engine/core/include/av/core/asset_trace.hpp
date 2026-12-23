#pragma once

#include "av/core/log.hpp"
#include <chrono>
#include <atomic>
#include <memory>
#include <string>
#include <cstdlib>
#include <format>
#include <string_view>

namespace av::asset_trace {
using Clock = std::chrono::steady_clock;
inline bool enabled()
{
    static const bool on = [] {
        const auto* value = std::getenv("AIMVAL_ASSET_TRACE");
        return value && std::string_view(value) == "1";
    }();
    return on;
}
inline void event(std::string_view name, std::string_view detail = {}) noexcept
{
    if (!enabled()) return;
    try { log(LogLevel::info, std::format("asset {} {}", name, detail)); } catch (...) {}
}
inline void elapsed(std::string_view stage, Clock::time_point start, std::string_view detail = {},
                    Clock::time_point end = {}) noexcept
{
    if (!enabled() || start == Clock::time_point{}) return;
    try {
        log(LogLevel::info, std::format("asset {} {:.3f}ms {}", stage,
            std::chrono::duration<double, std::milli>((end == Clock::time_point{} ? Clock::now() : end) - start).count(), detail));
    } catch (...) {}
}
inline Clock::time_point now() { return enabled() ? Clock::now() : Clock::time_point{}; }
inline Clock::time_point process_start;
struct Request {
    Clock::time_point start;
    std::string kind, target;
    std::atomic<bool> finished{false};
    Request(Clock::time_point t, std::string k, std::string id)
        : start(t), kind(std::move(k)), target(std::move(id)) {}
    bool presented() {
        if (finished.exchange(true)) return false;
        elapsed(kind, start, target);
        return true;
    }
};
using Ticket = std::shared_ptr<Request>;
inline void request(Ticket& ticket, Clock::time_point at, std::string kind, std::string target = {})
{
    if (!enabled()) return;
    if (ticket) ticket->finished = true;
    ticket = std::make_shared<Request>(at, std::move(kind), std::move(target));
}
struct Span {
    std::string_view stage;
    Clock::time_point start = now();
    ~Span() { elapsed(stage, start); }
};
}
