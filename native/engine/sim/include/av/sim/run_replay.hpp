#pragma once

#include "av/sim/drill_round.hpp"

#include <stdexcept>
#include <string>
#include <vector>

namespace av::sim::replay {

// run-replay-v1: one tick's input, every field DrillRound::step reads.
inline nlohmann::json encode_input(const DrillInput& in)
{
    const auto& m = in.movement;
    return nlohmann::json::array({m.view.yaw, m.view.pitch, m.forward, m.strafe,
        (m.jump ? 1 : 0) | (m.crouch ? 2 : 0) | (m.walk ? 4 : 0) | (in.fire ? 8 : 0) | (in.reload ? 16 : 0)
            | (in.alternate ? 32 : 0) | (in.inspect ? 64 : 0) | (in.inspectHeld ? 128 : 0)
            | (in.naruKami ? 256 : 0) | (in.kuronamiMelee ? 512 : 0) | (in.ability1 ? 1024 : 0)
            | (in.ability1Held ? 2048 : 0) | (in.ability2 ? 4096 : 0) | (in.ability3 ? 8192 : 0)
            | (in.ultimate ? 16384 : 0) | (in.glide ? 32768 : 0) | (in.weaponSelect ? 65536 : 0)
            | (in.use ? 131072 : 0),
        in.zoom ? nlohmann::json(*in.zoom) : nlohmann::json(nullptr), in.meleeSwingCount});
}

inline DrillInput decode_input(const nlohmann::json& a)
{
    // Check bounds before accessing a const json array (operator[] asserts in debug).
    if (!a.is_array() || a.size() < 7 || !a[0].is_number() || !a[1].is_number() ||
        !a[2].is_number() || !a[3].is_number() || !a[4].is_number_integer() ||
        (!a[5].is_null() && !a[5].is_number_integer()) || !a[6].is_number_integer())
        throw std::invalid_argument("Invalid recorded input");
    DrillInput in;
    in.movement.view = {a[0].get<double>(), a[1].get<double>()};
    in.movement.forward = a[2].get<double>();
    in.movement.strafe = a[3].get<double>();
    const auto f = a[4].get<std::uint32_t>();
    in.movement.jump = f & 1; in.movement.crouch = f & 2; in.movement.walk = f & 4; in.fire = f & 8;
    in.reload = f & 16; in.alternate = f & 32; in.inspect = f & 64; in.inspectHeld = f & 128;
    in.naruKami = f & 256; in.kuronamiMelee = f & 512; in.ability1 = f & 1024; in.ability1Held = f & 2048;
    in.ability2 = f & 4096; in.ability3 = f & 8192; in.ultimate = f & 16384; in.glide = f & 32768;
    in.weaponSelect = f & 65536; in.use = f & 131072;
    if (!a[5].is_null()) in.zoom = a[5].get<int>();
    in.meleeSwingCount = a[6].get<unsigned>();
    return in;
}

enum class Action { timer, armor, equip, buy };
struct Event {
    std::size_t at;
    Action action;
    std::string item;
    bool paused = false;
};

// The native client and headless verifier consume the same validated event stream.
struct Tape {
    std::vector<DrillInput> inputs;
    std::vector<Event> events;
    nlohmann::json result;

    static Tape decode(const nlohmann::json& run)
    {
        Tape tape;
        const auto& rows = run.at("inputs");
        if (!rows.is_array() || rows.empty()) throw std::invalid_argument("Empty recording");
        tape.result = run.value("result", nlohmann::json::object());
        if (!tape.result.is_object()) throw std::invalid_argument("Invalid recorded result");
        for (auto key : {"ticks", "shots", "kills", "hits", "headshots"}) {
            if (tape.result.contains(key) && !tape.result.at(key).is_number_integer())
                throw std::invalid_argument("Invalid recorded counter");
        }
        if (tape.result.contains("score") && !tape.result.at("score").is_number())
            throw std::invalid_argument("Invalid recorded score");
        if (tape.result.contains("ticks") && tape.result.at("ticks") != rows.size())
            throw std::invalid_argument("Incomplete recording");
        tape.inputs.reserve(rows.size());
        for (const auto& row : rows) tape.inputs.push_back(decode_input(row));
        if (!run.contains("events")) return tape;
        const auto& events = run.at("events");
        if (!events.is_array()) throw std::invalid_argument("Invalid recorded events");
        for (const auto& e : events) {
            const auto& at = e.at("at");
            if (!at.is_number_integer() || at < 0 || at >= rows.size() ||
                (!tape.events.empty() && at < tape.events.back().at))
                throw std::invalid_argument("Invalid recorded event time");
            const auto tick = at.get<std::size_t>();
            const auto& kind = e.at("kind");
            if (kind == "timer") {
                tape.events.push_back({tick, Action::timer, {}, e.at("paused").get<bool>()});
            } else if (kind == "armor") {
                tape.events.push_back({tick, Action::armor, e.at("id").get<std::string>()});
            } else if (kind == "equip" || kind == "buy") {
                tape.events.push_back({tick, kind == "equip" ? Action::equip : Action::buy,
                                       e.at("weapon").get<std::string>()});
            } else {
                throw std::invalid_argument("Unknown recorded event");
            }
        }
        return tape;
    }
};

// Loadout ownership differs between the client and the headless verifier.
inline bool apply_round_event(DrillRound& round, const Event& e)
{
    if (e.action == Action::timer) round.set_timer_paused(e.paused);
    else if (e.action == Action::armor) round.buy_armor(e.item);
    else return false;
    return true;
}

} // namespace av::sim::replay
