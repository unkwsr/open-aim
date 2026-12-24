#pragma once

#include "av/core/asset_trace.hpp"
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <utility>

namespace av {
// Weak after publication. Only work for the same key waits, including exception delivery.
template<class Key, class Value>
class AssetFlight {
    using Ptr = std::shared_ptr<Value>;
    struct Entry { std::weak_ptr<Value> ready; std::shared_future<Ptr> flight; };
    std::map<Key, Entry> entries_;
    std::mutex lock_;
    unsigned misses_{};
public:
    template<class Factory>
    Ptr get(const Key& key, Factory&& make, std::string_view type)
    {
        std::shared_ptr<std::promise<Ptr>> producer;
        std::shared_future<Ptr> flight;
        const auto start_lock = asset_trace::now();
        asset_trace::Clock::time_point acquired;
        {
            std::unique_lock lock(lock_);
            acquired = asset_trace::now();
            auto& e = entries_[key];
            if (auto held = e.ready.lock()) {
                lock.unlock();
                asset_trace::elapsed("cache.lock", start_lock, type, acquired);
                asset_trace::event("cache.hit", type);
                return held;
            }
            if (!e.flight.valid()) {
                producer = std::make_shared<std::promise<Ptr>>();
                e.flight = producer->get_future().share();
            }
            flight = e.flight;
            if (producer && ++misses_ % 128 == 0) {
                std::erase_if(entries_, [](const auto& pair) {
                    return pair.second.ready.expired() && !pair.second.flight.valid();
                });
            }
        }
        asset_trace::elapsed("cache.lock", start_lock, type, acquired);
        if (!producer) {
            asset_trace::event("cache.duplicate-in-flight", type);
            const auto start = asset_trace::now();
            auto result = flight.get();
            asset_trace::elapsed("cache.wait", start, type);
            return result;
        }
        asset_trace::event("cache.miss", type);
        try {
            auto result = make();
            {
                std::scoped_lock lock(lock_);
                auto& e = entries_.at(key);
                e.ready = result;
                producer->set_value(result);
                e.flight = {};
            }
            return result;
        } catch (...) {
            std::scoped_lock lock(lock_);
            producer->set_exception(std::current_exception());
            entries_.erase(key);
            throw;
        }
    }
};
}
