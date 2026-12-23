#pragma once

#include <algorithm>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aimval::assets {
// The last displayable model has its own identity, unrelated to the newly selected skin.
// A second cold request keeps the original fallback instead of relabelling it as the first request.
template<class Ptr> struct SlotTransition {
    Ptr model{};
    std::string weapon;
    std::uint64_t generation{};
    bool requested{};

    void offer(std::string_view id, Ptr ready) {
        if (ready) { weapon = id; model = std::move(ready); }
    }
    std::uint64_t request(std::string_view old_weapon, Ptr old_model) {
        offer(old_weapon, std::move(old_model));
        requested = true;
        return ++generation;
    }
    bool matches(std::uint64_t id) const { return requested && id == generation; }
    bool arms_only(std::string_view active) const { return weapon != active; }
    void clear() { ++generation; requested = false; model.reset(); weapon.clear(); }
};

// Owner-thread only. Replanning replaces only *pending* work; an already running job may finish.
// Entries are consumed once per plan, never continuously refilled from an evicting cache.
template<class Item> class WarmQueue {
    std::deque<Item> pending_;
public:
    bool empty() const { return pending_.empty(); }
    void replace(std::vector<Item> wanted) {
        pending_.clear();
        for (auto& item : wanted) {
            if (std::none_of(pending_.begin(), pending_.end(),
                [&](const auto& queued) { return item.key == queued.key; }))
                pending_.push_back(std::move(item));
        }
    }
    void cancel(std::string_view key) {
        std::erase_if(pending_, [&](const auto& item) { return item.key == key; });
    }
    std::optional<Item> next(bool user_waiting, bool pressure) {
        if (user_waiting || pressure || empty()) return {};
        auto item = std::move(pending_.front());
        pending_.pop_front();
        return item;
    }
};
}
