#include "studio_internal.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// Copycat runs: recording a take and replaying it. Ported from
// app/studio/drill.js @f74986c (trackFromTake, cutTrack, copycatFrames,
// copycatSmokes, recordingDrill, compileRecording).

namespace av::sim {
namespace {

using studio_detail::json;
using studio_detail::r2;
using studio_detail::round2;
using studio_detail::Vec2;

constexpr double track_stride = 6.0;
constexpr double track_hz = 30.0;
constexpr double record_seconds = 30.0;
constexpr double trim_min = 0.25;

json trim_range(const json& track)
{
    const double full = studio_detail::number(track, "secs", 0.0);
    if (!track.contains("cut") || !track["cut"].is_array() || track["cut"].size() != 2
        || !track["cut"][0].is_number() || !track["cut"][1].is_number()) {
        return json::array({0, full});
    }
    const double from = std::max(0.0, std::min(full - trim_min, track["cut"][0].get<double>()));
    return json::array({round2(from),
        round2(std::max(from + trim_min, std::min(full, track["cut"][1].get<double>()))) });
}

json cut_track(const json& source)
{
    if (!source.is_object() || !source.contains("p") || !source["p"].is_array()
        || !source.contains("cut")) {
        return source;
    }
    const auto range = trim_range(source);
    const double from = range[0].get<double>();
    const double to = range[1].get<double>();
    const double hz = studio_detail::number(source, "hz", track_hz);
    const auto& points = source["p"];
    const std::size_t count = points.size() / static_cast<std::size_t>(track_stride);
    const double seconds = studio_detail::number(source, "secs", 0.0);
    if (from <= 0 && to >= seconds) {
        return source;
    }
    const std::size_t a = static_cast<std::size_t>(std::max(0.0,
        std::min(static_cast<double>(count >= 2 ? count - 2 : 0), studio_detail::js_round(from * hz))));
    const std::size_t b = static_cast<std::size_t>(std::max(static_cast<double>(a + 1),
        std::min(static_cast<double>(count - 1), studio_detail::js_round(to * hz))));
    json out{{"hz", hz},
        {"secs", round2(static_cast<double>(b - a) / hz)},
        {"p", json::array()}};
    for (std::size_t i = a * static_cast<std::size_t>(track_stride);
         i < (b + 1) * static_cast<std::size_t>(track_stride) && i < points.size(); ++i) {
        out["p"].push_back(points[i]);
    }
    if (source.contains("name")) {
        out["name"] = source["name"];
    }
    const double start = static_cast<double>(a) / hz;
    const double end = static_cast<double>(b) / hz;
    if (source.contains("smokes") && source["smokes"].is_array()) {
        json smokes = json::array();
        for (const auto& smoke : source["smokes"]) {
            if (!smoke.is_array() || smoke.size() != 4 || !smoke[0].is_number()) {
                continue;
            }
            const double time = smoke[0].get<double>();
            if (time >= start && time <= end) {
                smokes.push_back(json::array(
                    {round2(time - start), smoke[1], smoke[2], smoke[3]}));
            }
        }
        if (!smokes.empty()) {
            out["smokes"] = smokes;
        }
    }
    return out;
}

std::pair<Vec2, Vec2> track_axes(const StudioDrill& bot, const ScenePoint& start)
{
    const double dx = start.x - studio_detail::number(bot, "x", 0.0);
    const double dz = start.z - studio_detail::number(bot, "z", 0.0);
    const double length = std::hypot(dx, dz) > 0.0 ? std::hypot(dx, dz) : 1.0;
    const Vec2 toward{dx / length, dz / length};
    return {toward, {-toward.z, toward.x}};
}

} // namespace

StudioDrill recording_drill(const StudioDrill& drill, const StudioDrill& bot)
{
    // Port: app/studio/drill.js recordingDrill @f74986c. Walls and buildings stay;
    // other bots do not. You start on the bot's spot facing your usual start.
    StudioDrill d = drill;
    d["name"] = "Recording: " + item_name(drill, bot);
    json items = json::array();
    for (const auto& item : drill["items"]) {
        const auto kind = studio_detail::text(item, "kind");
        if (kind == "wall" || kind == "block") {
            items.push_back(item);
        }
    }
    const auto start_point = drill["start"];
    const ScenePoint at{studio_detail::number(start_point, "x", 0.0),
        studio_detail::number(start_point, "y", 0.0),
        studio_detail::number(start_point, "z", 0.0)};
    json target = new_bot("still", at);
    target["look"] = "bot";
    target["shoots"] = "off";
    target["back"] = true;
    target["backAfter"] = 0.5;
    items.push_back(target);
    d["items"] = items;
    const double bx = studio_detail::number(bot, "x", 0.0);
    const double by = studio_detail::number(bot, "y", 0.0);
    const double bz = studio_detail::number(bot, "z", 0.0);
    const double facing = studio_detail::deg(std::atan2(-(at.x - bx), -(at.z - bz)));
    d["start"] = json{{"x", bx}, {"y", by}, {"z", bz}, {"facing", facing}};
    json round = drill.contains("round") ? drill["round"] : json::object();
    round["goal"] = "score";
    round["time"] = record_seconds;
    round["move"] = true;
    round["die"] = false;
    round["ammo"] = false;
    round["order"] = "together";
    round["par"] = 0;
    d["round"] = round;
    return d;
}

StudioCompiled compile_recording(const StudioDrill& drill, const StudioDrill& bot,
    std::uint64_t seed, const StudioFloor& floor_at)
{
    // Port: app/studio/drill.js compileRecording @f74986c.
    auto compiled = compile(recording_drill(drill, bot), seed, floor_at);
    compiled.doc.rules.extras["studioRecord"] = true;
    return compiled;
}

StudioDrill track_from_take(const nlohmann::json& take, const StudioDrill& bot,
    const ScenePoint& start)
{
    // Port: app/studio/drill.js trackFromTake @f74986c.
    if (!take.is_object() || !take.contains("ticks") || !take["ticks"].is_array()
        || !(studio_detail::number(take, "dt", 0.0) > 0)) {
        return nullptr;
    }
    const auto& ticks_all = take["ticks"];
    const std::size_t last = static_cast<std::size_t>(
        std::max(0.0, studio_detail::number_in(take, "last",
                          static_cast<double>(ticks_all.size()) - 1)));
    const std::size_t count = std::min(ticks_all.size(), last + 1);
    std::vector<std::size_t> tick_of;
    std::vector<const json*> ticks;
    for (std::size_t tick = 0; tick < count; ++tick) {
        if (ticks_all[tick].is_array()) {
            tick_of.push_back(tick);
            ticks.push_back(&ticks_all[tick]);
        }
    }
    if (ticks.size() < 2) {
        return nullptr;
    }
    const double dt = studio_detail::number(take, "dt", 0.0);
    const auto& origin = *ticks[0];
    const auto tick_value = [](const json& tick, std::size_t index, double fallback = 0.0) {
        return tick.size() > index && tick[index].is_number() ? tick[index].get<double>()
                                                              : fallback;
    };
    // smokes: { tick: [x, y, z] } -> [tick index, x, y, z] sorted by index.
    json smokes = json::array();
    if (take.contains("smokes") && take["smokes"].is_object()) {
        for (const auto& [key, at] : take["smokes"].items()) {
            long index = -1;
            try {
                index = std::stol(key);
            } catch (...) {
                continue;
            }
            const auto found = std::find(tick_of.begin(), tick_of.end(),
                static_cast<std::size_t>(std::max(0L, index)));
            if (found == tick_of.end() || !at.is_array() || at.size() != 3
                || !at[0].is_number() || !at[1].is_number() || !at[2].is_number()) {
                continue;
            }
            const auto position = static_cast<long>(std::distance(tick_of.begin(), found));
            smokes.push_back(json::array({position, at[0], at[1], at[2]}));
        }
        std::sort(smokes.begin(), smokes.end(),
            [](const json& a, const json& b) { return a[0].get<long>() < b[0].get<long>(); });
    }
    long first = -1;
    for (std::size_t i = 0; i < ticks.size(); ++i) {
        const auto& tick = *ticks[i];
        if (std::hypot(tick_value(tick, 0) - tick_value(origin, 0),
                tick_value(tick, 2) - tick_value(origin, 2)) > 0.02
            || tick_value(tick, 3) > 0 || tick_value(tick, 4) != 0 || tick_value(tick, 5) != 0) {
            first = static_cast<long>(i);
            break;
        }
    }
    if (!smokes.empty() && (first < 0 || smokes[0][0].get<long>() < first)) {
        first = smokes[0][0].get<long>();
    }
    if (first < 0) {
        return nullptr;
    }
    first = std::max(0L, first - static_cast<long>(studio_detail::js_round(0.25 / dt)));
    const std::size_t use_end = static_cast<std::size_t>(first)
        + static_cast<std::size_t>(studio_detail::js_round(record_seconds / dt)) + 1;
    const std::size_t used_count = std::min(ticks.size() - static_cast<std::size_t>(first),
        use_end - static_cast<std::size_t>(first));
    const double seconds = static_cast<double>(used_count > 0 ? used_count - 1 : 0) * dt;
    const long n = static_cast<long>(std::floor(seconds * track_hz)) + 1;
    const long last_used = static_cast<long>(used_count) - 1;
    const auto [toward, side] = track_axes(bot, start);
    const long window = static_cast<long>(studio_detail::js_round(0.12 / dt));
    json points = json::array();
    for (long j = 0; j < n; ++j) {
        const double k = static_cast<double>(j) / track_hz / dt;
        const long a = std::min(last_used, static_cast<long>(std::floor(k)));
        const long b = std::min(last_used, a + 1);
        const double w = k - static_cast<double>(a);
        const auto at = [&](std::size_t index) {
            const auto av = tick_value(*ticks[static_cast<std::size_t>(first + a)], index);
            const auto bv = tick_value(*ticks[static_cast<std::size_t>(first + b)], index);
            return av + (bv - av) * w;
        };
        const double dx = at(0) - tick_value(origin, 0);
        const double dz = at(2) - tick_value(origin, 2);
        long fired = 0;
        for (long i = std::max(0L, a - window); i <= std::min(last_used, b + window); ++i) {
            if (tick_value(*ticks[static_cast<std::size_t>(first + i)], 4) != 0) {
                fired = 1;
                break;
            }
        }
        points.push_back(round2(dx * side.x + dz * side.z));
        points.push_back(round2(at(1) - tick_value(origin, 1)));
        points.push_back(round2(dx * toward.x + dz * toward.z));
        points.push_back(round2(at(3)));
        points.push_back(fired);
        points.push_back(tick_value(
                            *ticks[static_cast<std::size_t>(first) + static_cast<std::size_t>(
                                std::min(last_used, static_cast<long>(studio_detail::js_round(k))))],
                            5)
                ? 1
                : 0);
    }
    json track{{"hz", track_hz},
        {"secs", round2(static_cast<double>(n - 1) / track_hz)}, {"p", points}};
    json run_smokes = json::array();
    for (const auto& smoke : smokes) {
        const long index = smoke[0].get<long>();
        const double t = static_cast<double>(index - first) * dt;
        const double seconds_in_run = studio_detail::number(track, "secs", 0.0);
        if (t < 0 || t > seconds_in_run) {
            continue;
        }
        const double dx = smoke[1].get<double>() - tick_value(origin, 0);
        const double dz = smoke[3].get<double>() - tick_value(origin, 2);
        run_smokes.push_back(json::array({round2(t), round2(dx * side.x + dz * side.z),
            round2(smoke[2].get<double>() - tick_value(origin, 1)),
            round2(dx * toward.x + dz * toward.z)}));
    }
    if (!run_smokes.empty()) {
        track["smokes"] = run_smokes;
    }
    return track;
}

std::vector<double> copycat_smokes(const StudioDrill& bot, const ScenePoint& start)
{
    // Port: app/studio/drill.js copycatSmokes @f74986c.
    std::vector<double> out;
    if (!bot.contains("track")) {
        return out;
    }
    const auto track = cut_track(bot["track"]);
    if (!track.is_object() || !track.contains("smokes") || !track["smokes"].is_array()) {
        return out;
    }
    const auto [toward, side] = track_axes(bot, start);
    const double flip = studio_detail::flag(bot, "mirror", false) ? -1.0 : 1.0;
    for (const auto& smoke : track["smokes"]) {
        if (!smoke.is_array() || smoke.size() != 4 || !smoke[0].is_number()
            || !smoke[1].is_number() || !smoke[2].is_number() || !smoke[3].is_number()) {
            continue;
        }
        const double at = smoke[0].get<double>();
        const double sd = smoke[1].get<double>();
        const double up = smoke[2].get<double>();
        const double w = smoke[3].get<double>();
        out.push_back(at);
        out.push_back(round2(studio_detail::number(bot, "x", 0.0) + side.x * sd * flip
            + toward.x * w));
        out.push_back(round2(studio_detail::number(bot, "y", 0.0) + up));
        out.push_back(round2(studio_detail::number(bot, "z", 0.0) + side.z * sd * flip
            + toward.z * w));
    }
    return out;
}

std::vector<double> copycat_frames(const StudioDrill& bot, const ScenePoint& start)
{
    // Port: app/studio/drill.js copycatFrames @f74986c.
    std::vector<double> out;
    if (!bot.contains("track")) {
        return out;
    }
    const auto track = cut_track(bot["track"]);
    if (!track.is_object() || !track.contains("p") || !track["p"].is_array()
        || track["p"].size() < static_cast<std::size_t>(track_stride)) {
        return out;
    }
    const auto [toward, side] = track_axes(bot, start);
    const double flip = studio_detail::flag(bot, "mirror", false) ? -1.0 : 1.0;
    const auto& points = track["p"];
    for (std::size_t i = 0; i + static_cast<std::size_t>(track_stride) <= points.size();
         i += static_cast<std::size_t>(track_stride)) {
        const double s = points[i].get<double>() * flip;
        const double u = points[i + 1].get<double>();
        const double w = points[i + 2].get<double>();
        out.push_back(round2(studio_detail::number(bot, "x", 0.0) + side.x * s + toward.x * w));
        out.push_back(round2(studio_detail::number(bot, "y", 0.0) + u));
        out.push_back(round2(studio_detail::number(bot, "z", 0.0) + side.z * s + toward.z * w));
        out.push_back(points[i + 3].get<double>());
        out.push_back(points[i + 4].get<double>());
        out.push_back(points[i + 5].get<double>());
    }
    return out;
}

} // namespace av::sim
