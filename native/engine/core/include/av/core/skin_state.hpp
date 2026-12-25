#pragma once

// Per-skin runtime state and kill finishers (docs/SKINS_VFX.md, "Skin state and finishers").
// A skin's json carries a list of rules that read gameplay inputs (round kills, ammo, ADS, ...)
// and drive material parameters, mesh part visibility, VFX gain and sound file choice, plus an
// optional finisher played on the round's last kill. Everything here is pure data and math so it
// can be tested without a GPU or a sound device; the viewmodel and DrillAudio apply the outputs.

#include "av/core/kill_stage.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace av::skin_state {

enum class Source : unsigned {
    round_kills, kill_stage, total_kills, ammo, magazine_size, ammo_fraction, ads, firing,
    fire_seconds, reloading, reload_seconds, equip_seconds, inspecting, inspect_seconds,
    since_kill, seed, time, finisher_seconds, meter,
    meter_before, meter_after,
    attack_1, attack_2, attack_3, attack_4, attack_5, heavy, count // seconds since a knife's light strike of that place in the row, or its heavy one
};

inline constexpr std::array<std::string_view, static_cast<unsigned>(Source::count)> source_names{
    "roundKills", "killStage", "totalKills", "ammo", "magazineSize", "ammoFraction", "ads",
    "firing", "fireSeconds", "reloading", "reloadSeconds", "equipSeconds", "inspecting",
    "inspectSeconds", "sinceKill", "seed", "time", "finisherSeconds", "meter", "meterBefore", "meterAfter",
    "attack1Seconds", "attack2Seconds", "attack3Seconds", "attack4Seconds", "attack5Seconds", "heavySeconds"};

// Seconds after a shot that `firing` still reads 1.
inline constexpr float firing_window = .15f;

// What the skin can react to. Negative seconds mean "not happening"; ammo -1 means unknown.
struct Inputs {
    std::uint64_t round_kills{};  // kills this round, the ordinal the kill sound and banner use
    std::uint64_t total_kills{};  // kills since the game started
    int ammo{-1};                 // rounds in the magazine
    int magazine_size{-1};
    float ads{};                  // 0..1
    float fire_seconds{-1};
    float reload_seconds{-1};
    float equip_seconds{-1};
    float inspect_seconds{-1};
    std::array<float, 6> strikes{-1, -1, -1, -1, -1, -1}; // of a knife, the heavy one last
    float since_kill{-1};
    std::uint32_t seed{};         // one random value per round
    float time{};
    float finisher_seconds{-1};
    float meter{};                // the skin's own charge, see Meter
    float meter_before{};         // the charge right before the last shot changed it ...
    float meter_after{};          // ... and right after; both 0 before the first shot

    [[nodiscard]] float value(Source source) const noexcept
    {
        switch (source) {
        case Source::round_kills: return static_cast<float>(round_kills);
        case Source::kill_stage: return round_kills ? static_cast<float>(av::kill_stage(round_kills)) : 0.f;
        case Source::total_kills: return static_cast<float>(total_kills);
        case Source::ammo: return static_cast<float>(ammo);
        case Source::magazine_size: return static_cast<float>(magazine_size);
        case Source::ammo_fraction:
            return magazine_size > 0 && ammo >= 0
                ? std::clamp(static_cast<float>(ammo) / static_cast<float>(magazine_size), 0.f, 1.f) : 1.f;
        case Source::ads: return ads;
        case Source::firing: return fire_seconds >= 0.f && fire_seconds < firing_window ? 1.f : 0.f;
        case Source::fire_seconds: return fire_seconds;
        case Source::reloading: return reload_seconds >= 0.f ? 1.f : 0.f;
        case Source::reload_seconds: return reload_seconds;
        case Source::equip_seconds: return equip_seconds;
        case Source::inspecting: return inspect_seconds >= 0.f ? 1.f : 0.f;
        case Source::inspect_seconds: return inspect_seconds;
        case Source::since_kill: return since_kill;
        case Source::seed: {
            // 0..1, stable for the round. Knuth hash so seeds 1, 2, 3 do not read as neighbours.
            const auto mixed = static_cast<std::uint32_t>(seed * 2654435761u);
            return static_cast<float>(mixed >> 8) / 16777216.f;
        }
        case Source::time: return time;
        case Source::finisher_seconds: return finisher_seconds;
        case Source::meter: return meter;
        case Source::meter_before: return meter_before;
        case Source::meter_after: return meter_after;
        case Source::attack_1: case Source::attack_2: case Source::attack_3: case Source::attack_4: case Source::attack_5:
        case Source::heavy: return strikes[static_cast<unsigned>(source) - static_cast<unsigned>(Source::attack_1)];
        case Source::count: break;
        }
        return 0.f;
    }
};

[[nodiscard]] inline Source parse_source(std::string_view text)
{
    for (unsigned i = 0; i < source_names.size(); ++i) {
        if (source_names[i] == text) return static_cast<Source>(i);
    }
    throw std::runtime_error("skin state: unknown source " + std::string(text));
}

enum class Interp { linear, step, smooth };

// Piecewise curve over [[x, y], ...] sorted by x. Ends clamp. No points returns x unchanged.
struct Curve {
    std::vector<std::array<float, 2>> points;
    Interp interp{Interp::linear};

    [[nodiscard]] float sample(float x) const noexcept
    {
        if (points.empty()) return x;
        if (x <= points.front()[0]) return points.front()[1];
        if (x >= points.back()[0]) return points.back()[1];
        for (std::size_t i = 1; i < points.size(); ++i) {
            const auto& a = points[i - 1];
            const auto& b = points[i];
            if (x >= b[0]) continue;
            if (interp == Interp::step) return a[1];
            const float span = b[0] - a[0];
            float t = span > 0.f ? (x - a[0]) / span : 1.f;
            if (interp == Interp::smooth) t = t * t * (3.f - 2.f * t);
            return a[1] + (b[1] - a[1]) * t;
        }
        return points.back()[1];
    }
};

// A charge the skin keeps while it is held: it moves by `rate` per second, jumps with every shot and then rests
// for `wait` seconds. Frost that grows until a shot breaks it (rate > 0, shot < 0) and heat that shots build up
// and time takes away (rate < 0, shot > 0) are the same thing. Drawing and inspecting may run their own curves.
struct Meter {
    float start{};
    float rate{};
    float lo{0};
    float hi{1};
    float shot{};  // change per shot
    float wait{};  // seconds after a shot or a curve before `rate` counts again
    float cap_from{std::numeric_limits<float>::infinity()}; // a shot at or above this value ...
    float cap_to{};                                         // ... sets the meter to this one instead
    bool keep{};   // putting the weapon away pauses the meter instead of starting it over
    float fall{};  // seconds: what is shown follows a drop this slowly instead of at once
    // Something breaks at a shot that finds the charge at `gte` or above, at most every `cooldown` seconds: a sound
    // on top of the shot's own.
    struct Crack {
        std::vector<std::string> files; // one after the other
        float from{};
        float cooldown{};
        float gain{1};
    } crack;
    Curve draw;    // [seconds, value] while the weapon is drawn; the last value stays
    Curve inspect; // [seconds, change] while it is inspected, on top of the value at its start

    [[nodiscard]] float after(float value, float seconds) const noexcept
    {
        return std::clamp(value + rate * std::max(0.f, seconds), lo, hi);
    }
    [[nodiscard]] float shoot(float value) const noexcept
    {
        return std::clamp(value >= cap_from ? cap_to : value + shot, lo, hi);
    }
    // The value of a weapon that lies there: a picture in the Collection.
    [[nodiscard]] float rest() const noexcept { return draw.points.empty() ? start : draw.points.back()[1]; }
};

[[nodiscard]] inline Meter parse_meter(const nlohmann::json& spec)
{
    if (!spec.is_object()) throw std::runtime_error("skin state: meter must be an object");
    Meter m;
    const auto number = [&](const char* key, float& out) {
        out = spec.value(key, out);
        if (!std::isfinite(out)) throw std::runtime_error(std::string("skin state: meter ") + key + " must be a number");
    };
    number("start", m.start);
    number("rate", m.rate);
    number("min", m.lo);
    number("max", m.hi);
    number("shot", m.shot);
    number("wait", m.wait);
    if (spec.contains("cap")) {
        m.cap_from = spec.at("cap").at(0).get<float>();
        m.cap_to = spec.at("cap").at(1).get<float>();
    }
    m.keep = spec.value("keep", false);
    const auto keys = [&](const char* key, Curve& out) {
        for (const auto& point : spec.value(key, nlohmann::json::array()))
            out.points.push_back({point.at(0).get<float>(), point.at(1).get<float>()});
        if (!std::ranges::is_sorted(out.points, {}, [](const auto& p) { return p[0]; }))
            throw std::runtime_error(std::string("skin state: meter ") + key + " must be sorted by seconds");
    };
    number("fall", m.fall);
    if (spec.contains("crack")) {
        const auto& crack = spec.at("crack");
        m.crack.files = crack.at("files").get<std::vector<std::string>>();
        m.crack.from = crack.value("gte", 0.f);
        m.crack.cooldown = crack.value("cooldown", 0.f);
        m.crack.gain = crack.value("gain", 1.f);
        if (m.crack.files.empty()) throw std::runtime_error("skin state: meter crack needs files");
    }
    keys("draw", m.draw);
    keys("inspect", m.inspect);
    if (m.lo > m.hi) throw std::runtime_error("skin state: meter min is above max");
    if (m.wait < 0.f || m.fall < 0.f) throw std::runtime_error("skin state: meter wait and fall must be seconds");
    return m;
}

// Follows one weapon's meter over the frames. It works from the moments things happened, so the result does not
// depend on the frame rate. Seconds are ViewmodelInput's: negative = not happening.
class MeterState {
public:
    float update(const Meter& m, float now, float equip_seconds, float fire_seconds, std::int64_t fire_tick,
                 float inspect_seconds = -1.f) noexcept
    {
        constexpr float same = .02f; // two readings of one moment differ by rounding only
        const float drawn = equip_seconds >= 0.f ? now - equip_seconds : now;
        const bool restart = !running_ || now < last_;
        if (restart || drawn > drawn_ + same) {
            value_ = !restart && m.keep ? at(m, last_) : m.start;
            from_ = drawn_ = drawn_until_ = drawn;
            if (!m.draw.points.empty()) {
                drawn_until_ = drawn + m.draw.points.back()[0];
                value_ = m.draw.points.back()[1];
                from_ = drawn_until_ + m.wait;
            }
            running_ = true;
            inspecting_ = false;
            shot_ = inspect_ = -std::numeric_limits<float>::infinity();
            tick_ = -1;
            before_ = after_ = 0.f;
            shown_ = value_;
        }

        const float shot = now - fire_seconds, inspect = now - inspect_seconds;
        const bool shoots = fire_seconds >= 0.f && shot >= drawn_ - same &&
            (fire_tick >= 0 && tick_ >= 0 ? fire_tick != tick_ : shot > shot_ + same);
        const float end = m.inspect.points.empty() ? 0.f : m.inspect.points.back()[0];
        if (inspecting_ && (inspect_seconds < 0.f || inspect > inspect_ + same || shoots || now >= inspect_ + end)) {
            const float stop = shoots ? shot : inspect_seconds < 0.f || inspect > inspect_ + same ? last_ : inspect_ + end;
            value_ = at(m, std::min(stop, inspect_ + end));
            from_ = std::min(stop, inspect_ + end) + m.wait;
            inspecting_ = false;
        }
        if (end > 0.f && inspect_seconds >= 0.f && inspect_seconds < end && inspect >= drawn_ - same &&
            inspect > inspect_ + same && !(fire_seconds >= 0.f && fire_seconds <= inspect_seconds)) {
            base_ = at(m, inspect);
            inspect_ = inspect;
            drawn_until_ = std::min(drawn_until_, inspect);
            inspecting_ = true;
        }
        if (shoots) {
            before_ = at(m, shot);
            after_ = value_ = m.shoot(before_);
            from_ = shot + m.wait;
            drawn_until_ = std::min(drawn_until_, shot);
            shot_ = shot;
            tick_ = fire_tick;
            if (!m.crack.files.empty() && before_ >= m.crack.from && (shot < cracked_ || shot - cracked_ >= m.crack.cooldown)) {
                cracked_ = shot;
                ++cracks_;
            }
        }
        const float value = at(m, now);
        shown_ = m.fall > 0.f && value < shown_ ? value + (shown_ - value) * std::exp((last_ - now) / m.fall) : value;
        last_ = now;
        return shown_;
    }
    // How often it broke so far. It only counts up, so a listener compares it with the number it last saw.
    [[nodiscard]] unsigned cracks() const noexcept { return cracks_; }
    // Around the last shot, 0 before the first one.
    [[nodiscard]] float before() const noexcept { return before_; }
    [[nodiscard]] float after() const noexcept { return after_; }

private:
    [[nodiscard]] float at(const Meter& m, float time) const noexcept
    {
        if (inspecting_) return std::clamp(base_ + m.inspect.sample(time - inspect_), m.lo, m.hi);
        if (time < drawn_until_) return std::clamp(m.draw.sample(time - drawn_), m.lo, m.hi);
        return m.after(value_, time - from_);
    }

    bool running_{}, inspecting_{};
    float last_{}, drawn_{}, drawn_until_{}; // the last frame, the draw and the end of its curve
    float value_{}, from_{};                 // the charge and the moment `rate` starts to count
    float inspect_{}, base_{};               // the inspect's start and the charge then
    float shot_{}, before_{}, after_{};
    float shown_{};
    float cracked_{-std::numeric_limits<float>::infinity()};
    unsigned cracks_{};
    std::int64_t tick_{-1};
};

// {"source": "roundKills", "gte": 3, "lt": 6} (every bound must hold), with optional
// "all": [...] and "any": [...] lists of further conditions.
struct Condition {
    bool has_source{};
    Source source{Source::round_kills};
    float lo{-std::numeric_limits<float>::infinity()};
    float hi{std::numeric_limits<float>::infinity()};
    bool lo_inclusive{true};
    bool hi_inclusive{true};
    std::optional<float> eq;
    std::optional<float> ne;
    std::vector<Condition> all;
    std::vector<Condition> any;

    [[nodiscard]] bool test(const Inputs& inputs) const noexcept
    {
        if (has_source) {
            const float v = inputs.value(source);
            if (lo_inclusive ? v < lo : v <= lo) return false;
            if (hi_inclusive ? v > hi : v >= hi) return false;
            if (eq && std::abs(v - *eq) > 1e-4f) return false;
            if (ne && std::abs(v - *ne) <= 1e-4f) return false;
        }
        for (const auto& c : all) {
            if (!c.test(inputs)) return false;
        }
        if (!any.empty()) {
            return std::ranges::any_of(any, [&](const Condition& c) { return c.test(inputs); });
        }
        return true;
    }
};

[[nodiscard]] inline Condition parse_condition(const nlohmann::json& spec)
{
    if (!spec.is_object()) throw std::runtime_error("skin state: a condition must be an object");
    Condition c;
    if (spec.contains("source")) {
        c.has_source = true;
        c.source = parse_source(spec.at("source").get<std::string>());
    }
    const auto bound = [&](const char* key) -> std::optional<float> {
        if (!spec.contains(key)) return std::nullopt;
        if (!c.has_source) throw std::runtime_error(std::string("skin state: '") + key + "' needs a source");
        return spec.at(key).get<float>();
    };
    if (const auto v = bound("gte")) { c.lo = *v; c.lo_inclusive = true; }
    if (const auto v = bound("gt")) { c.lo = *v; c.lo_inclusive = false; }
    if (const auto v = bound("lte")) { c.hi = *v; c.hi_inclusive = true; }
    if (const auto v = bound("lt")) { c.hi = *v; c.hi_inclusive = false; }
    c.eq = bound("eq");
    c.ne = bound("ne");
    for (const auto& item : spec.value("all", nlohmann::json::array())) c.all.push_back(parse_condition(item));
    for (const auto& item : spec.value("any", nlohmann::json::array())) c.any.push_back(parse_condition(item));
    return c;
}

enum class Kind { param, part, swap, effect, sound };
// emissive: multiply emissive rgb by value.x. emissiveColor: multiply (or replace) emissive rgb by
// value.rgb. tint: multiply the base color tint by value.rgba. reveal: only the glow whose threshold
// (alpha of the emissive picture) is at or below value.x shows.
enum class Target { emissive, emissive_color, tint, reveal };

// How the second look of a swap comes and goes: along a line through the model, then as an even fade.
struct Sweep {
    std::array<float, 4> along{}; // xyz in the model's rest pose, w: u = dot(xyz, position) + w runs 0 to 1, 1 changes first
    float in{};                   // seconds
    float out{};
};

struct Rule {
    Kind kind{Kind::param};
    std::string name;                     // param name, part, effect name or sound cue
    Target target{Target::emissive};
    bool replace{};                       // emissiveColor "mode": "replace"
    std::vector<std::string> materials;   // param: material names (trailing * = prefix); empty = all
    std::vector<std::string> parts;       // swap: part or material names, one shown at a time
    std::optional<Sweep> sweep;           // swap of two looks by sinceKill: drawn over each other while it changes
    bool has_source{};
    Source source{Source::round_kills};
    float loop{};                         // seconds: the input repeats with this length; 0 = no repeat
    float ease{};                         // seconds a kill takes to move from the last kill's output to this one's
    Curve map;
    std::vector<std::array<float, 4>> values; // indexed by the mapped value, blended between
    std::optional<Condition> when;        // rule only applies while this holds
    std::optional<Condition> visible;     // part / effect: visibleWhen (hiddenWhen is negated)
    bool hidden_when{};
    std::vector<std::string> files;       // sound: files picked by the mapped index
    float gain{1};
    float rest{};                         // reveal: brightness 0..1 of the glow that is not revealed yet
    bool plain{};                         // effect: the first look's, shows while the rule is locked
    std::string level_part;               // levels.json part the rule belongs to ("killFx", ...)
    bool locked{};                        // the chosen level does not have that part: show the plain look

    [[nodiscard]] float raw(const Inputs& inputs) const noexcept
    {
        float x = has_source ? inputs.value(source) : 0.f;
        if (loop > 0.f && x >= 0.f) x = std::fmod(x, loop);
        const float y = map.sample(x);
        if (ease <= 0.f || inputs.since_kill < 0.f || inputs.since_kill >= ease) return y;
        Inputs before = inputs;
        if (before.round_kills) --before.round_kills;
        if (before.total_kills) --before.total_kills;
        const float from = map.sample(before.value(source));
        const float t = inputs.since_kill / ease;
        return from + (y - from) * t * t * (3.f - 2.f * t);
    }

    [[nodiscard]] std::array<float, 4> vector(const Inputs& inputs) const noexcept
    {
        const float y = raw(inputs);
        if (values.empty()) return {y, y, y, y};
        const float last = static_cast<float>(values.size() - 1);
        const float at = std::clamp(std::isfinite(y) ? y : 0.f, 0.f, last);
        const auto i = static_cast<std::size_t>(at);
        const float t = map.interp == Interp::step ? 0.f : at - static_cast<float>(i);
        if (t <= 0.f || i + 1 >= values.size()) return values[i];
        std::array<float, 4> out{};
        for (std::size_t k = 0; k < 4; ++k) out[k] = values[i][k] + (values[i + 1][k] - values[i][k]) * t;
        return out;
    }

    [[nodiscard]] bool shown(const Inputs& inputs) const noexcept
    {
        if (!visible) return true;
        return visible->test(inputs) != hidden_when;
    }
};

[[nodiscard]] inline bool name_matches(std::string_view pattern, std::string_view name) noexcept
{
    if (!pattern.empty() && pattern.back() == '*') {
        pattern.remove_suffix(1);
        return name.starts_with(pattern);
    }
    return pattern == name;
}

struct Program {
    std::vector<Rule> rules;
    std::optional<Meter> meter;
    [[nodiscard]] bool empty() const noexcept { return rules.empty() && !meter; }
    [[nodiscard]] bool has(Kind kind) const noexcept
    {
        return std::ranges::any_of(rules, [&](const Rule& r) { return r.kind == kind; });
    }
};

inline constexpr std::array<std::string_view, 5> sound_cues{"fire", "kill", "equip", "reload", "inspect"};

[[nodiscard]] inline Rule parse_rule(const nlohmann::json& spec)
{
    if (!spec.is_object()) throw std::runtime_error("skin state: a rule must be an object");
    Rule r;
    const auto strings = [&](const char* key) {
        std::vector<std::string> out;
        if (!spec.contains(key)) return out;
        const auto& v = spec.at(key);
        if (v.is_string()) out.push_back(v.get<std::string>());
        else out = v.get<std::vector<std::string>>();
        return out;
    };
    if (spec.contains("param")) {
        r.kind = Kind::param;
        r.name = spec.at("param").get<std::string>();
    } else if (spec.contains("part")) {
        r.kind = Kind::part;
        r.name = spec.at("part").get<std::string>();
    } else if (spec.contains("swap")) {
        r.kind = Kind::swap;
        r.parts = strings("swap");
        if (r.parts.empty()) throw std::runtime_error("skin state: swap needs at least one part");
        if (const auto it = spec.find("sweep"); it != spec.end()) {
            Sweep s;
            for (std::size_t k = 0; k < 4; ++k) s.along[k] = it->at("along").at(k).get<float>();
            s.in = it->at("in").get<float>();
            s.out = it->at("out").get<float>();
            if (r.parts.size() != 2 || spec.value("source", std::string()) != "sinceKill" || !(s.in > 0.f) || !(s.out > 0.f) ||
                !std::ranges::all_of(s.along, [](float v) { return std::isfinite(v); }))
                throw std::runtime_error("skin state: sweep needs two looks, sinceKill and times");
            r.sweep = s;
        }
    } else if (spec.contains("effect")) {
        r.kind = Kind::effect;
        r.name = spec.at("effect").get<std::string>();
        r.plain = spec.value("plain", false);
    } else if (spec.contains("sound")) {
        r.kind = Kind::sound;
        r.name = spec.at("sound").get<std::string>();
        if (std::ranges::find(sound_cues, r.name) == sound_cues.end())
            throw std::runtime_error("skin state: unknown sound cue " + r.name);
        r.files = strings("files");
        if (r.files.empty()) throw std::runtime_error("skin state: sound rule needs files");
        r.gain = spec.value("gain", 1.f);
    } else {
        throw std::runtime_error("skin state: rule needs param, part, swap, effect or sound");
    }
    if (spec.contains("source")) {
        r.has_source = true;
        r.source = parse_source(spec.at("source").get<std::string>());
    }
    const auto seconds = [&](const char* key) {
        const float v = spec.value(key, 0.f);
        if (!std::isfinite(v) || v < 0.f) throw std::runtime_error(std::string("skin state: ") + key + " must be seconds");
        return v;
    };
    r.loop = seconds("loop");
    r.ease = seconds("ease");
    if (r.loop > 0.f && !r.has_source) throw std::runtime_error("skin state: loop needs a source");
    if (r.ease > 0.f && (!r.has_source || (r.source != Source::round_kills && r.source != Source::kill_stage &&
                                           r.source != Source::total_kills)))
        throw std::runtime_error("skin state: ease needs a kill count source");
    if (spec.contains("map")) {
        for (const auto& point : spec.at("map")) {
            r.map.points.push_back({point.at(0).get<float>(), point.at(1).get<float>()});
        }
        if (!std::ranges::is_sorted(r.map.points, {}, [](const auto& p) { return p[0]; }))
            throw std::runtime_error("skin state: map points must be sorted by input");
    }
    const auto interp = spec.value("interp", std::string(r.kind == Kind::param || r.kind == Kind::effect
                                                             ? "linear" : "step"));
    r.map.interp = interp == "linear" ? Interp::linear : interp == "step" ? Interp::step
        : interp == "smooth" ? Interp::smooth
        : throw std::runtime_error("skin state: interp must be linear, step or smooth");
    for (const auto& value : spec.value("values", nlohmann::json::array())) {
        std::array<float, 4> v{1, 1, 1, 1};
        if (value.is_number()) v = {value.get<float>(), value.get<float>(), value.get<float>(), value.get<float>()};
        else for (std::size_t k = 0; k < std::min<std::size_t>(4, value.size()); ++k) v[k] = value.at(k).get<float>();
        r.values.push_back(v);
    }
    if (r.kind == Kind::param) {
        const auto target = spec.value("target", std::string(r.values.empty() ? "emissive" : "emissiveColor"));
        r.target = target == "emissive" ? Target::emissive
            : target == "emissiveColor" ? Target::emissive_color
            : target == "tint" ? Target::tint
            : target == "reveal" ? Target::reveal
            : throw std::runtime_error("skin state: unknown target " + target);
        const auto mode = spec.value("mode", std::string("multiply"));
        if (mode != "multiply" && mode != "replace") throw std::runtime_error("skin state: mode must be multiply or replace");
        r.replace = mode == "replace";
        r.materials = strings("materials");
        r.rest = spec.value("rest", 0.f);
        if (!std::isfinite(r.rest) || r.rest < 0.f || r.rest > 1.f) throw std::runtime_error("skin state: rest must be 0 to 1");
    }
    r.level_part = spec.value("levelPart", std::string());
    if (spec.contains("when")) r.when = parse_condition(spec.at("when"));
    if (spec.contains("visibleWhen")) {
        r.visible = parse_condition(spec.at("visibleWhen"));
    } else if (spec.contains("hiddenWhen")) {
        r.visible = parse_condition(spec.at("hiddenWhen"));
        r.hidden_when = true;
    }
    if (r.kind == Kind::part && !r.visible)
        throw std::runtime_error("skin state: part rule needs visibleWhen or hiddenWhen");
    return r;
}

// `state` is either the rule list or {"meter": {...}, "rules": [...]}.
[[nodiscard]] inline Program parse_program(const nlohmann::json& state)
{
    Program program;
    if (state.is_null()) return program;
    if (state.is_object() && state.contains("meter")) program.meter = parse_meter(state.at("meter"));
    const auto rules = !state.is_object() ? state : state.value("rules", nlohmann::json::array());
    if (!rules.is_array()) throw std::runtime_error("skin state: rules must be a list");
    for (const auto& rule : rules) program.rules.push_back(parse_rule(rule));
    return program;
}

struct SoundPick {
    std::string_view file;
    float gain{1};
};

// One frame's results. Refers to the Program's rules, so keep the Program alive while it is used.
struct Outputs {
    struct Param {
        const Rule* rule{};
        std::array<float, 4> value{1, 1, 1, 1};
    };
    std::vector<Param> params;
    std::vector<std::string_view> hidden;                  // part or material names
    std::vector<std::pair<std::string_view, float>> gains;  // effect name, gain (0 hides)

    // A look on its way in or out, drawn over the look before it.
    struct Blend {
        std::string_view look;
        const Sweep* sweep{};
        float amount{};  // 0 to 1
        bool fading{};   // even fade; otherwise it runs along the sweep
    };
    std::vector<Blend> blends;
    std::vector<float> held; // per rule: how far its look was last frame, so a kill in the middle doesn't start over

    void clear() noexcept { params.clear(); hidden.clear(); gains.clear(); blends.clear(); }

    [[nodiscard]] const Blend* blend(std::string_view material) const noexcept
    {
        for (const auto& b : blends) if (name_matches(b.look, material)) return &b;
        return nullptr;
    }

    // Emissive rgb of one material after every emissive and emissiveColor rule, in rule order.
    [[nodiscard]] std::array<float, 3> emission(std::string_view material, std::array<float, 3> rgb) const noexcept
    {
        for (const auto& p : params) {
            if (!applies(*p.rule, material)) continue;
            if (p.rule->target == Target::emissive) {
                for (auto& c : rgb) c *= p.value[0];
            } else if (p.rule->target == Target::emissive_color) {
                for (std::size_t k = 0; k < 3; ++k) rgb[k] = p.rule->replace ? p.value[k] : rgb[k] * p.value[k];
            }
        }
        return rgb;
    }

    [[nodiscard]] std::array<float, 4> tint(std::string_view material, std::array<float, 4> rgba) const noexcept
    {
        for (const auto& p : params) {
            if (p.rule->target != Target::tint || !applies(*p.rule, material)) continue;
            for (std::size_t k = 0; k < 4; ++k) rgba[k] = p.rule->replace ? p.value[k] : rgba[k] * p.value[k];
        }
        return rgba;
    }

    // Glow threshold 0..1 of one material, or -1 when no rule reveals it (all of its glow shows).
    [[nodiscard]] float reveal(std::string_view material) const noexcept
    {
        float out = -1.f;
        for (const auto& p : params) {
            if (p.rule->target != Target::reveal || !applies(*p.rule, material)) continue;
            const float v = std::isfinite(p.value[0]) ? std::clamp(p.value[0], 0.f, 1.f) : 0.f;
            out = out < 0.f || p.rule->replace ? v : out * v;
        }
        return out;
    }

    // How bright the glow shows that `reveal` has not reached yet: 0 = dark.
    [[nodiscard]] float reveal_rest(std::string_view material) const noexcept
    {
        float out = 0.f;
        for (const auto& p : params)
            if (p.rule->target == Target::reveal && applies(*p.rule, material)) out = p.rule->rest;
        return out;
    }

    // A mesh draws when neither its manifest part nor its material is hidden.
    [[nodiscard]] bool visible(std::string_view part, std::string_view material) const noexcept
    {
        return std::ranges::none_of(hidden, [&](std::string_view h) {
            return (!part.empty() && name_matches(h, part)) || (!material.empty() && name_matches(h, material));
        });
    }

    [[nodiscard]] float gain(std::string_view effect) const noexcept
    {
        float g = 1.f;
        for (const auto& [name, value] : gains) {
            if (name_matches(name, effect)) g *= value;
        }
        return g;
    }

private:
    [[nodiscard]] static bool applies(const Rule& rule, std::string_view material) noexcept
    {
        return rule.materials.empty() ||
            std::ranges::any_of(rule.materials, [&](const std::string& m) { return name_matches(m, material); });
    }
};

inline void evaluate(const Program& program, const Inputs& inputs, Outputs& out)
{
    out.clear();
    if (out.held.size() != program.rules.size()) out.held.assign(program.rules.size(), 0.f);
    for (const auto& rule : program.rules) {
        if (rule.locked) {
            // Leaving the rule out would show every look of a swap or every digit of a counter at once.
            if (rule.kind == Kind::part) out.hidden.push_back(rule.name);
            else if (rule.kind == Kind::effect) out.gains.emplace_back(rule.name, rule.plain ? 1.f : 0.f);
            else if (rule.kind == Kind::param && rule.target == Target::reveal)
                out.params.push_back({&rule, {0.f, 0.f, 0.f, 0.f}});
            else if (rule.kind == Kind::swap)
                for (std::size_t i = 1; i < rule.parts.size(); ++i) out.hidden.push_back(rule.parts[i]);
            continue;
        }
        if (rule.when && !rule.when->test(inputs)) continue;
        switch (rule.kind) {
        case Kind::param:
            out.params.push_back({&rule, rule.vector(inputs)});
            break;
        case Kind::part:
            if (!rule.shown(inputs)) out.hidden.push_back(rule.name);
            break;
        case Kind::swap: {
            const float y = rule.raw(inputs);
            const auto last = static_cast<float>(rule.parts.size() - 1);
            const auto shown = static_cast<std::size_t>(std::clamp(std::isfinite(y) ? std::floor(y + .5f) : 0.f, 0.f, last));
            if (rule.sweep) {
                auto& held = out.held[static_cast<std::size_t>(&rule - program.rules.data())];
                const float t = inputs.since_kill;
                float amount = 0.f;
                if (t >= 0.f && shown == 1) amount = std::max(held, std::min(1.f, t / rule.sweep->in));
                else if (t >= 0.f && !rule.map.points.empty())
                    amount = std::clamp(1.f - (t - rule.map.points.back()[0]) / rule.sweep->out, 0.f, held);
                held = amount;
                if (amount < 1.f && (amount > 0.f || shown == 1)) {
                    out.blends.push_back({rule.parts[1], &*rule.sweep, amount, shown != 1});
                    break;
                }
            }
            for (std::size_t i = 0; i < rule.parts.size(); ++i) {
                if (i != shown) out.hidden.push_back(rule.parts[i]);
            }
            break;
        }
        case Kind::effect: {
            float g = rule.shown(inputs) ? 1.f : 0.f;
            if (g > 0.f && (rule.has_source || !rule.map.points.empty())) g *= std::max(0.f, rule.raw(inputs));
            out.gains.emplace_back(rule.name, g);
            break;
        }
        case Kind::sound:
            break; // picked when the sound plays, see pick_sound
        }
    }
}

[[nodiscard]] inline Outputs evaluate(const Program& program, const Inputs& inputs)
{
    Outputs out;
    evaluate(program, inputs, out);
    return out;
}

// The file the skin plays instead of the stock sound for `cue`, or nothing for the stock sound.
// The first rule for the cue whose `when` holds and whose index lands on a file wins. Without a
// source or map the index is 0.
[[nodiscard]] inline std::optional<SoundPick> pick_sound(const Program& program, const Inputs& inputs,
                                                         std::string_view cue)
{
    for (const auto& rule : program.rules) {
        if (rule.locked || rule.kind != Kind::sound || rule.name != cue) continue;
        if (rule.when && !rule.when->test(inputs)) continue;
        if (!rule.shown(inputs)) continue;
        const float y = (rule.has_source || !rule.map.points.empty()) ? rule.raw(inputs) : 0.f;
        if (!std::isfinite(y) || y < 0.f) continue;
        const auto index = static_cast<std::size_t>(std::floor(y));
        if (index >= rule.files.size()) continue;
        return SoundPick{rule.files[index], rule.gain};
    }
    return std::nullopt;
}

// ---- Kill finishers --------------------------------------------------------------------------

// Screen-space flash drawn over the scene while the finisher plays.
struct Overlay {
    std::string texture;                       // optional, from the skin's pack; empty = flat color
    std::array<float, 4> color{1, 1, 1, .35f}; // linear rgb, peak alpha
    std::array<float, 2> fade_in{0, .15f};     // seconds after the finisher starts
    std::array<float, 2> fade_out{.6f, 1.2f};
    bool additive{true};

    [[nodiscard]] float alpha(float age) const noexcept
    {
        const auto window = [](const std::array<float, 2>& w, float x) {
            if (w[1] <= w[0]) return x >= w[0] ? 1.f : 0.f;
            const float t = std::clamp((x - w[0]) / (w[1] - w[0]), 0.f, 1.f);
            return t * t * (3.f - 2.f * t);
        };
        if (age < 0.f) return 0.f;
        return color[3] * window(fade_in, age) * (1.f - window(fade_out, age));
    }
};

struct Finisher {
    float duration{2.5f};       // seconds the finisher's effects and overlay may run
    unsigned min_kills{1};      // round kills needed for the finisher to play
    std::string sound;          // resolved like registry audio; empty = silent
    float sound_gain{1};
    std::optional<Overlay> overlay;
    std::vector<std::string> effects; // descriptor effect names ("finisher:<name>")

    [[nodiscard]] bool active(float age) const noexcept { return age >= 0.f && age <= duration; }
};

inline constexpr std::string_view finisher_effect_prefix = "finisher:";

[[nodiscard]] inline std::optional<Finisher> parse_finisher(const nlohmann::json& spec)
{
    if (spec.is_null()) return std::nullopt;
    if (!spec.is_object()) throw std::runtime_error("skin finisher must be an object");
    Finisher f;
    f.duration = std::max(0.f, spec.value("duration", f.duration));
    f.min_kills = std::max(1u, spec.value("minKills", 1u));
    f.sound = spec.value("sound", std::string{});
    f.sound_gain = spec.value("soundGain", 1.f);
    if (spec.contains("overlay")) {
        const auto& o = spec.at("overlay");
        Overlay overlay;
        overlay.texture = o.value("texture", std::string{});
        if (o.contains("color")) {
            const auto& c = o.at("color");
            for (std::size_t k = 0; k < std::min<std::size_t>(4, c.size()); ++k) overlay.color[k] = c.at(k).get<float>();
        }
        if (o.contains("fade")) {
            const auto& fade = o.at("fade");
            if (fade.contains("in")) overlay.fade_in = {fade.at("in").at(0).get<float>(), fade.at("in").at(1).get<float>()};
            if (fade.contains("out")) overlay.fade_out = {fade.at("out").at(0).get<float>(), fade.at("out").at(1).get<float>()};
        }
        overlay.additive = o.value("blend", std::string("additive")) != "alpha";
        f.overlay = std::move(overlay);
    }
    if (spec.contains("effects")) {
        for (const auto& [name, effect] : spec.at("effects").items()) {
            (void)effect;
            f.effects.push_back(std::string(finisher_effect_prefix) + name);
        }
    }
    return f;
}

// Copies the finisher's effects into the descriptor's "effects" table as "finisher:<name>",
// played on the finisher event, and enables them in levels.vfx so parse_descriptor reads them.
// Returns the number of effects added.
inline std::size_t merge_finisher_effects(nlohmann::json& descriptor)
{
    if (!descriptor.is_object() || !descriptor.contains("finisher")) return 0;
    const auto& finisher = descriptor.at("finisher");
    if (!finisher.is_object() || !finisher.contains("effects")) return 0;
    auto effects = finisher.at("effects");
    if (!effects.is_object()) throw std::runtime_error("finisher effects must be an object of named effects");
    auto& table = descriptor["effects"];
    if (table.is_null()) table = nlohmann::json::object();
    auto& enabled = descriptor["levels"]["vfx"];
    if (enabled.is_null()) enabled = nlohmann::json::array();
    if (!descriptor["levels"].contains("base")) descriptor["levels"]["base"] = nlohmann::json::array();
    std::size_t added = 0;
    for (auto& [name, spec] : effects.items()) {
        const auto key = std::string(finisher_effect_prefix) + name;
        spec["on"] = nlohmann::json::array({"finisher"});
        if (!spec.contains("lifetime")) spec["lifetime"] = finisher.value("duration", 2.5f);
        table[key] = spec;
        enabled.push_back(key);
        ++added;
    }
    return added;
}

// What one update of the round tells the finisher trigger.
struct RoundSignal {
    double now{};                 // seconds on a clock that only moves forward within a round
    std::uint64_t round_kills{};
    bool complete{};              // the round (drill) ended
    bool player_died{};
    bool cleared{};               // it ended because no target is left, not on the timer
};

// Starts a finisher once per round, on the update where the player's own kill clears the round:
// VALORANT's "last kill of the round". A round that ends on the timer (endless spawns), on the
// player's death or because the last target expired has no last kill and plays none. A new round (clock going back, kill count dropping or the round reopening) re-arms.
class FinisherTrigger {
public:
    bool update(const RoundSignal& s) noexcept
    {
        if (s.now < last_now_ || s.round_kills < last_kills_ || (fired_ && !s.complete)) {
            fired_ = false;
            start_ = -1;
        }
        const bool killed = s.round_kills > last_kills_;
        last_now_ = s.now;
        last_kills_ = s.round_kills;
        if (fired_ || !killed || !s.complete || !s.cleared || s.player_died) return false;
        fired_ = true;
        start_ = s.now;
        ++events_;
        return true;
    }

    // Seconds since this round's finisher started, -1 when none has.
    [[nodiscard]] double age(double now) const noexcept
    {
        return start_ < 0 ? -1.0 : std::max(0.0, now - start_);
    }
    // Finishers started so far; a change means a new one started.
    [[nodiscard]] unsigned events() const noexcept { return events_; }
    [[nodiscard]] bool fired() const noexcept { return fired_; }

private:
    bool fired_{};
    double start_{-1};
    double last_now_{-1};
    std::uint64_t last_kills_{};
    unsigned events_{};
};

}
