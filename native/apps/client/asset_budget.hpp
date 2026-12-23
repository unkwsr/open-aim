#pragma once

#include <d3d11.h>
#include <dxgi1_4.h>
#include <psapi.h>
#include <wrl/client.h>
#include "av/core/asset_trace.hpp"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <format>
#include <limits>
#include <map>
#include <memory>
#include <string>

namespace aimval::assets {
inline constexpr std::uint64_t mib = 1024 * 1024;
struct Memory {
    std::uint64_t budget{}, used{}, private_bytes{}, peak_commit{}, peak_ws{}, ws{};
    bool pressure() const { return (budget && used > budget - budget/8) || private_bytes > 9*1024*mib; }
};
inline Memory memory(ID3D11Device* device)
{
    using Microsoft::WRL::ComPtr;
    Memory result;
    PROCESS_MEMORY_COUNTERS_EX p{};
    p.cb = sizeof(p);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&p), sizeof(p))) {
        result.private_bytes = p.PrivateUsage; result.peak_commit = p.PeakPagefileUsage;
        result.ws = p.WorkingSetSize; result.peak_ws = p.PeakWorkingSetSize;
    }
    ComPtr<IDXGIDevice> dx;
    ComPtr<IDXGIAdapter> base;
    ComPtr<IDXGIAdapter3> adapter;
    DXGI_QUERY_VIDEO_MEMORY_INFO info{};
    if (device && SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&dx))) &&
        SUCCEEDED(dx->GetAdapter(&base)) && SUCCEEDED(base.As(&adapter)) &&
        SUCCEEDED(adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info))) {
        result.budget = info.Budget; result.used = info.CurrentUsage;
    }
    return result;
}
inline void report_memory(ID3D11Device* d)
{
    if (!av::asset_trace::enabled()) return;
    const auto m = memory(d);
    av::asset_trace::event("memory.bytes", std::format("private={} peakCommit={} ws={} peakWS={} dxgiUsed={} dxgiBudget={}",
        m.private_bytes, m.peak_commit, m.ws, m.peak_ws, m.used, m.budget));
}

// Owner thread only. Gameplay/frames retain independent shared_ptrs, so in-use entries are pinned.
template<class T> class WarmCache {
    using Ptr = std::shared_ptr<T>;
    using Clock = std::chrono::steady_clock;
    struct Entry { Ptr model; std::uint64_t cost{}, use{}; Clock::time_point hot{}; };
    std::map<std::string, Entry> data_;
    std::uint64_t total_{}, clock_{};
    std::chrono::steady_clock::time_point sampled_{};
    Memory mem_{};
public:
    bool contains(const std::string& k) const { return data_.contains(k); }
    Ptr get(const std::string& k)
    {
        const auto i = data_.find(k);
        if (i == data_.end()) { av::asset_trace::event("buy.miss"); return {}; }
        i->second.use = ++clock_;
        i->second.hot = Clock::now();
        av::asset_trace::event("buy.hit");
        return i->second.model;
    }
    void put(const std::string& k, Ptr v)
    {
        if (!v) return;
        auto& e = data_[k];
        total_ -= e.cost;
        e = {v, v->estimated_cache_bytes(), ++clock_, Clock::now()};
        total_ += e.cost;
    }
    void trim(ID3D11Device* device)
    {
        const auto at = std::chrono::steady_clock::now();
        if (data_.empty() || at-sampled_ < std::chrono::seconds(1)) return;
        sampled_ = at;
        mem_ = memory(device);
        const auto cap = mem_.pressure() ? 128*mib :
            (mem_.budget ? std::clamp<std::uint64_t>(mem_.budget/8, 192*mib, 768*mib) : 384*mib);
        while (total_ > cap) {
            auto old = data_.end();
            for (auto i=data_.begin(); i!=data_.end(); ++i)
                if (i->second.model.use_count() == 1 &&
                    (mem_.pressure() || at-i->second.hot >= std::chrono::seconds(1)) &&
                    (old==data_.end() || i->second.use < old->second.use))
                    old=i;
            if (old==data_.end()) break;
            total_ -= old->second.cost;
            data_.erase(old);
            av::asset_trace::event("buy.evict");
        }
    }
};
}
