#pragma once

#include "av/core/stock_guns.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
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
    void failed() { ++generation; requested = false; } // retain visual-only fallback, not an in-flight job
    void clear() { failed(); model.reset(); weapon.clear(); }
};

// "default" is a preference sentinel, never a request to open a pack named default.
[[nodiscard]] inline std::string normalize_skin_selection(std::string selected) {
    if (selected == "default") selected.clear();
    return selected;
}

// Reject known cross-weapon selections. Unregistered optional packs retain the
// existing resolver/fallback behavior; the mounted custom registry is authoritative.
template<class Catalog>
[[nodiscard]] bool skin_selection_matches_weapon(std::string_view weapon, std::string_view selected,
                                                  const Catalog& catalog, std::string_view custom_weapon = {}) {
    if (selected.empty() || selected == "default") return true;
    if (weapon == "knife") weapon = "melee";
    if (custom_weapon == "knife") custom_weapon = "melee";
    if (!custom_weapon.empty()) return custom_weapon == weapon;
    if (selected == "knife" || selected == "melee") return weapon == "melee";
    if (selected == "headhunter" || selected == "tourdeforce" || selected == "bladestorm" ||
        std::ranges::find(av::stock_guns, selected) != std::end(av::stock_guns))
        return selected == weapon;
    bool known = false;
    for (const auto& entry : catalog) {
        if (entry.fallback_skin != selected &&
            std::ranges::none_of(entry.skins, [&](const auto& skin) { return skin.id == selected; })) continue;
        if (entry.id == weapon) return true;
        known = true;
    }
    return !known;
}
[[nodiscard]] inline bool skin_request_id(double id) {
    return id >= 1. && id <= 9007199254740991. && id == static_cast<std::uint64_t>(id);
}
template<class Skin>
[[nodiscard]] bool same_skin_identity(const Skin& a, const Skin& b) {
    if constexpr (requires { a.level; }) if (a.level != b.level) return false; // another level is another model
    return a.pack == b.pack && a.id == b.id;
}
[[nodiscard]] inline bool stock_skin_selection(std::string_view selected, std::string_view weapon) {
    return selected.empty() || selected == "default" || selected == weapon ||
           (weapon == "vandal" && selected == "default-vandal") ||
           ((weapon == "knife" || weapon == "melee") && (selected == "knife" || selected == "melee"));
}
[[nodiscard]] inline bool exact_skin_selection(std::string_view selected, std::string_view weapon,
                                                std::string_view resolved, bool available, bool stock_matches) {
    const bool stock = stock_skin_selection(selected, weapon);
    return available && (stock ? stock_matches : resolved == selected);
}
// Pause preparation owns only the latest request and up to one ready model per slot.
// Older tokens may populate the ordinary cache, but cannot reply or change a slot.
template<class Ptr> struct SkinPreparation {
    std::uint64_t generation{};
    std::uint64_t request{};
    std::string key;
    std::array<Ptr, 3> prepared_slots;
    int slot{-1};
    bool pending{};

    std::uint64_t begin(std::uint64_t id) {
        retire();
        request = id;
        pending = true;
        return generation;
    }
    bool matches(std::uint64_t token) const { return pending && token == generation; }
    std::optional<std::uint64_t> complete(std::uint64_t token, Ptr model = {}) {
        if (!matches(token)) return {};
        pending = false;
        if (model && slot >= 0 && slot < int(prepared_slots.size()))
            prepared_slots[std::size_t(slot)] = std::move(model);
        return request;
    }
    // Retire stale protocol work before resume, but keep ready slot pins until the
    // owner has bound the authoritative resume snapshot.
    void retire() {
        ++generation;
        request = 0;
        pending = false;
        key.clear();
        slot = -1;
    }
    void clear() { retire(); prepared_slots = {}; }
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
