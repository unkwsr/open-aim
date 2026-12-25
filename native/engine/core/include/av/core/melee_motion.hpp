#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <string_view>

namespace av::melee {

enum class NaruForm : std::uint8_t { katana, kunai };

// Holoflare's montage plays in the starting grip. Its return pose changes at
// the authored impact marker, even on a miss. An inspect never switches grip.
struct HoloflarePose {
    static constexpr double hit_seconds = .18000000715255737; // holoflare.motions.json, light and heavy
    bool start_alien{};
    double switch_at{-1.};

    [[nodiscard]] bool at(double seconds) const noexcept {
        return start_alien != (switch_at >= 0. && seconds >= switch_at);
    }
    void begin(double seconds, bool inspect) noexcept {
        start_alien = at(seconds);
        switch_at = inspect ? -1. : seconds + hit_seconds;
    }
    void holster(double seconds) noexcept {
        start_alien = at(seconds);
        switch_at = -1.;
    }
};

// port: app/site/next/js/OkAdunfX.js:948 (/^naru-kami/ match) @91eb5be
[[nodiscard]] inline bool is_naru_kami(std::string_view id) noexcept
{
    return id.starts_with("naru-kami");
}

// Imported melee skins have ids that start with "melee-". Each carries
// its own motion pack, and the renderer reports how many light attacks that pack holds.
[[nodiscard]] inline bool is_imported(std::string_view id) noexcept
{
    return id.starts_with("melee-");
}

class ImportedSwings {
public:
    void set(std::string_view id, unsigned count)
    {
        const std::scoped_lock lock(mutex_);
        counts_[std::string(id)] = count;
    }
    [[nodiscard]] unsigned get(std::string_view id) const noexcept
    {
        try {
            const std::scoped_lock lock(mutex_);
            const auto found = counts_.find(id);
            return found != counts_.end() && found->second ? found->second : 3u;
        } catch (...) {
            return 3u;
        }
    }

private:
    mutable std::mutex mutex_;
    std::map<std::string, unsigned, std::less<>> counts_;
};

[[nodiscard]] inline ImportedSwings& imported_swings()
{
    static ImportedSwings swings;
    return swings;
}

// port: app/site/next/js/DXHU7cEs.js:5 (Nt, melee motion pack selection) @91eb5be
// The base knife and every melee skin with authored first-person motion loads a montage
// manifest beside its viewmodel. Damascus Karambit is the one skin upstream skips.
[[nodiscard]] inline std::string motion_stem(std::string_view id)
{
    if (id == "damascus-karambit") {
        return {};
    }
    if (is_imported(id)) return std::string(id) + ".motions";
    if (id == "xenohunter-knife") {
        return "xenohunter-knife.motions";
    }
    if (id.starts_with("vct-2026-sigil-")) {
        return "vct-2026-sigil.motions";
    }
    if (id.starts_with("vct-2025-karambit-")) return "vct-2025-karambit.motions";
    if (id.starts_with("prime-kunai")) return "prime-kunai.motions";
    if (id.starts_with("phaseguard-splitter")) return "phaseguard-splitter.motions";
    // PR 43/44: sigilFamily() packs; Prime Karambit levels each carry their own.
    if (id.starts_with("reaver-karambit")) return "reaver-karambit.motions";
    if (id.starts_with("kogitsune")) return "kogitsune.motions";
    if (id == "prime-karambit" || id == "prime-karambit-lv1") return std::string(id) + ".motions";
    if (id == "holoflare") return "holoflare.motions";
    if (id.starts_with("naru-kami")) return "naru-kami.motions";
    if (id == "champions-2021-karambit" || id == "champions-2021-karambit-mvp") {
        return "champions-2021-karambit.motions";
    }
    if (id.starts_with("champions-2024-blade")) {
        return "champions-2024-blade.motions";
    }
    if (id == "kuronami" || id == "kuronami-jettview") {
        return "kuronami.motions";
    }
    if (id.starts_with("soulstrife")) {
        return "soulstrife.motions";
    }
    if (id.starts_with("prime-axe")) {
        return "prime-axe.motions";
    }
    if (id.starts_with("blackmarket-butterfly") || id.starts_with("orange-butterfly")) {
        return "blackmarket-butterfly.motions";
    }
    if (id == "silkleaf-fan") {
        return "silkleaf-fan.motions";
    }
    if (id == "knife" || id == "melee") {
        return "melee.knife.b996f03cc9";
    }
    return {};
}

// port: OkAdunfX.js:948 and BiMsX6Xn.js:19 @91eb5be
[[nodiscard]] inline unsigned swing_count(std::string_view id, bool naru_kunai = false) noexcept
{
    if (is_imported(id)) return imported_swings().get(id);
    if (id == "xenohunter-knife") return 7;
    if (id.starts_with("vct-2026-sigil-") || id.starts_with("phaseguard-splitter")) return 5;
    if (id.starts_with("naru-kami")) return naru_kunai ? 3 : 4;
    if (id.starts_with("vct-2025-karambit-") || id.starts_with("prime-kunai") ||
        id == "silkleaf-fan" || id == "damascus-karambit" ||
        id == "champions-2021-karambit-mvp") return 4;
    return 3;
}

// Port: app/site/next/js/DXHU7cEs.js:5 (bq, montage weight) @91eb5be
// A looping inspect keeps full weight after its blend in; one shot montages fade out before
// their length so the base pose returns without a snap.
[[nodiscard]] inline float montage_weight(float elapsed, float duration, float blend_in,
    float blend_out, bool looping) noexcept
{
    if (!(elapsed >= 0.f) || !(duration > 0.f)) {
        return 0.f;
    }
    if (looping) {
        return blend_in > 0.f ? std::min(1.f, elapsed / blend_in) : 1.f;
    }
    if (elapsed >= duration) {
        return 0.f;
    }
    const float in = blend_in > 0.f ? std::min(1.f, elapsed / blend_in) : 1.f;
    const float out = blend_out > 0.f ? std::min(1.f, (duration - elapsed) / blend_out) : 1.f;
    return std::min(in, out);
}

// Port: app/site/next/js/DXHU7cEs.js:5 (__aimTrsClip loopStart wrap) @91eb5be
[[nodiscard]] inline float montage_time(float elapsed, float duration, float loop_start,
    bool looping) noexcept
{
    if (!looping || !(duration > loop_start) || !(elapsed > duration)) {
        return elapsed;
    }
    return loop_start + std::fmod(elapsed - loop_start, duration - loop_start);
}

// The cancel rules the viewmodel applies once an inspect event is live: a shot, reload, equip or
// ADS after the event ends the montage. Each age is seconds since that input started.
[[nodiscard]] inline bool inspect_running(float elapsed, float duration, float fire_age,
    float reload_age, float equip_age, float ads, bool looping = false) noexcept
{
    if (!(elapsed >= 0.f) || (!looping && !(elapsed < duration))) {
        return false;
    }
    if (fire_age >= 0.f && fire_age < elapsed) {
        return false;
    }
    if (reload_age >= 0.f && reload_age < elapsed) {
        return false;
    }
    if (equip_age >= 0.f && equip_age < elapsed) {
        return false;
    }
    return !(ads > 0.f);
}

// Whether an inspect started during this draw and still runs: it then takes over from the draw clip.
[[nodiscard]] inline bool inspect_cuts_draw(float inspect_age, float equip_age, float fire_age) noexcept
{
    return inspect_age >= 0.f && inspect_age <= equip_age && !(fire_age >= 0.f && fire_age <= inspect_age);
}

// Seconds since something else took over from a swing (an inspect, a draw, a reload), below 0 while nothing has. Ages are
// seconds since each started, below 0 for never. The swing's effects follow the way the blade would have gone, so they
// must stop there too.
[[nodiscard]] inline float swing_cut(float fire_age, float inspect_age, float equip_age, float reload_age) noexcept
{
    float cut = -1.f;
    for (const float age : {inspect_age, equip_age, reload_age}) {
        if (age >= 0.f && age < fire_age && age > cut) cut = age;
    }
    return cut;
}

// knife-forms-v1: an imported knife with two shapes (Nocturnum Scythe). As in VALORANT, an inspect that gets as far as its
// timer changes the shape, which then stays, over draws too, until the next one. The other shape is a pack of its own beside
// the first (manifest "otherForm"), with its own moves, effects and sounds. NaruForm::kunai stands for that other shape.
struct Forms {
    std::string other;              // id of the other shape's pack
    std::array<double, 2> swap{};   // seconds into the inspect: out of the first shape, and back out of the other one
};

class ImportedForms {
public:
    void set(std::string_view id, Forms forms)
    {
        const std::scoped_lock lock(mutex_);
        if (forms.other.empty()) forms_.erase(std::string(id));
        else forms_[std::string(id)] = std::move(forms);
    }
    [[nodiscard]] Forms get(std::string_view id) const
    {
        const std::scoped_lock lock(mutex_);
        const auto found = forms_.find(id);
        return found == forms_.end() ? Forms{} : found->second;
    }

private:
    mutable std::mutex mutex_;
    std::map<std::string, Forms, std::less<>> forms_;
};

[[nodiscard]] inline ImportedForms& imported_forms()
{
    static ImportedForms forms;
    return forms;
}

// The pack and sound id of the shape in hand.
[[nodiscard]] inline std::string form_id(std::string_view id, NaruForm form)
{
    if (form == NaruForm::kunai && is_imported(id)) {
        if (auto other = imported_forms().get(id).other; !other.empty()) return other;
    }
    return std::string(id);
}

// Which shape shows: an inspect plays to its end in the shape it started from, anything else in the shape now in hand.
[[nodiscard]] inline NaruForm shown_form(NaruForm now, NaruForm inspected, bool inspecting) noexcept
{
    return inspecting ? inspected : now;
}

} // namespace av::melee
