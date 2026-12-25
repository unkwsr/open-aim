#include "av/sim/lobby_data.hpp"

#include "av/core/json.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <ctime>
#include <format>
#include <fstream>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace av::sim {
namespace {

namespace fs = std::filesystem;
using nlohmann::json;

std::string lower_ascii(std::string_view text)
{
    std::string out(text);
    std::ranges::transform(out, out.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

bool contains_ci(std::string_view haystack, std::string_view needle)
{
    if (needle.empty()) return true;
    const auto h = lower_ascii(haystack);
    const auto n = lower_ascii(needle);
    return h.find(n) != std::string::npos;
}

bool starts_with_ci(std::string_view text, std::string_view prefix)
{
    if (text.size() < prefix.size()) return false;
    return lower_ascii(text.substr(0, prefix.size())) == lower_ascii(prefix);
}

std::string trim(std::string_view text)
{
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) {
        text.remove_prefix(1);
    }
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) {
        text.remove_suffix(1);
    }
    return std::string(text);
}

std::string today_ymd()
{
    const auto now = std::chrono::system_clock::now();
    const std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &tt);
#else
    localtime_r(&tt, &tm);
#endif
    return std::format("{:04d}-{:02d}-{:02d}", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
}

void write_json_atomic(const fs::path& file, const json& doc)
{
    std::error_code ignored;
    fs::create_directories(file.parent_path(), ignored);
    auto temp = file;
    temp += ".tmp";
    {
        std::ofstream stream(temp, std::ios::binary | std::ios::trunc);
        stream << doc.dump(2) << '\n';
        stream.close();
        if (!stream) {
            fs::remove(temp, ignored);
            throw std::runtime_error("Cannot write " + file.filename().string());
        }
    }
    std::error_code rename_error;
    fs::rename(temp, file, rename_error);
    if (rename_error) {
        fs::remove(file, ignored);
        fs::rename(temp, file, rename_error);
        if (rename_error) {
            fs::remove(temp, ignored);
            throw std::runtime_error("Cannot replace " + file.filename().string());
        }
    }
}

json read_json_or_null(const fs::path& file)
{
    std::error_code error;
    if (!fs::is_regular_file(file, error)) {
        return json();
    }
    try {
        return av::read_json(file);
    } catch (const std::exception&) {
        return json();
    }
}

bool is_duel_code(std::string_view code)
{
    return code == "a17a0060000001c0" || code == "a17a0070000001c1" ||
           code == "b07c4a1e8d2f0612" || code == "b07c4a1e8d2f0613" ||
           code == "b07c4a1e8d2f0614" || code == "b07c4a1e8d2f0615";
}

// Port: app/match-lobby.js:211 ORDER @ 91eb5be.
constexpr std::array<std::string_view, 16> map_picker_order{
    "ascent", "bonsai", "triad", "plummet", "jam", "infinity", "rook", "duality",
    "juliett", "pitt", "port", "canyon", "aimrush1", "fastreflex", "duel", "range"
};

// Port: app/studio/map-solids.js MAP_SOLIDS @ 91eb5be (aimrush1, aimrush2, fastreflex).
struct ArenaSolidsDef {
    std::string_view id;
    std::array<double, 4> bounds;
    std::vector<std::array<double, 6>> solids;
    std::vector<std::array<double, 4>> holes;
};

const ArenaSolidsDef* find_arena_solids(std::string_view id)
{
    static const std::array<ArenaSolidsDef, 3> arenas{{
        {"aimrush1",
         {-15.6, 13.0, -16.1, 16.9},
         {{-11.776, 0.609, 1.029, 9.957, 1, 0}, {-9.55, -12.598, 1.219, 1.219, 1, 0},
          {9.55, -12.598, 1.219, 1.219, 1, 0}, {-2.083, -6.206, 1.39, 1.387, 0.259, 0.966},
          {2.081, -6.206, 1.387, 1.39, 0.966, 0.259}, {11.774, 0.61, 1.029, 9.957, 1, 0},
          {-1.498, -2.059, 1.072, 1.064, 0.966, 0.259}, {1.493, -2.059, 1.064, 1.072, 0.259, 0.966},
          {-1.499, 3.222, 1.064, 1.072, 0.259, 0.966}, {1.492, 3.222, 1.072, 1.064, 0.966, 0.259},
          {-2.083, 7.417, 1.387, 1.39, 0.966, 0.259}, {2.081, 7.417, 1.39, 1.387, 0.259, 0.966},
          {-9.55, 13.411, 1.219, 1.219, 1, 0}, {0, 15.635, 5.893, 1.029, 1, 0},
          {9.55, 13.411, 1.219, 1.219, 1, 0}},
         {}},
        {"aimrush2",
         {-15.8, 12.8, -16.2, 16.8},
         {{-9.804, -12.722, 1.168, 1.05, 1, 0}, {-9.753, 13.297, 1.219, 1.219, 1, 0},
          {9.382, -12.752, 1.157, 1.055, 1, 0}, {-2.285, -7.836, 1.372, 1.372, 0.259, 0.966},
          {1.879, -7.836, 1.372, 1.372, 0.966, 0.259}, {-2.437, 9.353, 1.527, 0.95, 1, 0},
          {1.932, 9.353, 1.527, 0.95, 1, 0}, {9.348, 13.297, 1.219, 1.219, 1, 0},
          {9.285, -12.418, 0.866, 0.509, 1, 0}, {-9.709, -12.418, 0.866, 0.509, 1, 0}},
         {}},
        {"fastreflex",
         {-26.74, 26.74, -26.74, 26.74},
         {{-16.053, -18.085, 0.813, 0.813, 1, 0}, {-16.662, 0, 0.406, 5.69, 1, 0},
          {-13.818, 2.032, 0.813, 0.813, 1, 0}, {-19.507, 19.304, 0.813, 0.813, 1, 0},
          {-11.582, -7.925, 0.813, 0.813, 1, 0}, {-10.627, -3.282, 0.813, 0.813, 1, 0},
          {-11.379, 9.957, 0.813, 0.813, 1, 0}, {-2.235, -12.802, 0.813, 0.813, 1, 0},
          {-4.064, 11.176, 0.813, 0.813, 1, 0}, {0, -16.662, 5.69, 0.406, 1, 0},
          {0, 16.662, 5.69, 0.406, 1, 0}, {0.229, 7.772, 0.813, 0.813, 1, 0},
          {1.651, -8.738, 0.813, 0.813, 1, 0}, {8.941, -8.941, 0.813, 0.813, 1, 0},
          {12.574, -4.674, 0.813, 0.813, 1, 0}, {6.909, -0.203, 0.813, 0.813, 1, 0},
          {6.681, 10.77, 0.813, 0.813, 1, 0}, {2.438, 13.411, 0.813, 0.813, 1, 0},
          {15.24, -14.224, 0.813, 0.813, 1, 0}, {14.63, 13.208, 0.813, 0.813, 1, 0},
          {16.662, 0, 0.406, 5.69, 1, 0}, {20.186, 20.899, 0.813, 0.813, 1, 0}},
         {{-3.25, -3.25, 3.25, 3.25}, {-1.63, -1.63, 1.63, 1.63}}},
    }};
    for (const auto& entry : arenas) {
        if (entry.id == id) return &entry;
    }
    return nullptr;
}

double round2(double value)
{
    return std::round(value * 100.0) / 100.0;
}

// Port: app/drill-plan.js simplify & wayOut @ 91eb5be.
std::vector<std::array<double, 2>> simplify_points(
    std::span<const std::array<double, 2>> pts, double tol)
{
    if (pts.size() < 3) {
        return {pts.begin(), pts.end()};
    }
    const auto a = pts.front();
    const auto b = pts.back();
    const double dx = b[0] - a[0];
    const double dz = b[1] - a[1];
    const double len = std::hypot(dx, dz);
    double far = 0.0;
    std::size_t at = 0;
    for (std::size_t i = 1; i + 1 < pts.size(); ++i) {
        const auto p = pts[i];
        const double d = len > 1e-6
            ? std::abs(dz * (p[0] - a[0]) - dx * (p[1] - a[1])) / len
            : std::hypot(p[0] - a[0], p[1] - a[1]);
        if (d > far) {
            far = d;
            at = i;
        }
    }
    if (far <= tol) {
        return {a, b};
    }
    auto left = simplify_points(pts.subspan(0, at + 1), tol);
    auto right = simplify_points(pts.subspan(at), tol);
    if (!left.empty()) left.pop_back();
    left.insert(left.end(), right.begin(), right.end());
    return left;
}

std::vector<std::array<double, 2>> way_out(std::span<const std::array<double, 2>> pts)
{
    if (pts.empty()) return {};
    double far = 0.0;
    std::size_t at = 0;
    for (std::size_t i = 0; i < pts.size(); ++i) {
        const double d = std::hypot(pts[i][0] - pts[0][0], pts[i][1] - pts[0][1]);
        if (d > far) {
            far = d;
            at = i;
        }
    }
    if (far < 0.8) {
        return {pts[0]};
    }
    return simplify_points(pts.subspan(0, at + 1), 0.5);
}

std::vector<std::array<double, 2>> convex_hull(std::vector<std::array<double, 2>> pts)
{
    std::ranges::sort(pts, [](const auto& a, const auto& b) {
        return a[0] < b[0] || (a[0] == b[0] && a[1] < b[1]);
    });
    if (pts.size() < 3) return pts;
    const auto cross = [](const std::array<double, 2>& o, const std::array<double, 2>& a,
                          const std::array<double, 2>& b) {
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
    };
    auto build_half = [&](auto begin, auto end) {
        std::vector<std::array<double, 2>> h;
        for (auto it = begin; it != end; ++it) {
            while (h.size() > 1 && cross(h[h.size() - 2], h.back(), *it) <= 0.0) {
                h.pop_back();
            }
            h.push_back(*it);
        }
        if (!h.empty()) h.pop_back();
        return h;
    };
    auto lower = build_half(pts.begin(), pts.end());
    auto upper = build_half(pts.rbegin(), pts.rend());
    lower.insert(lower.end(), upper.begin(), upper.end());
    return lower;
}

bool point_inside_poly(const std::vector<std::array<double, 2>>& poly,
                       const std::array<double, 2>& q)
{
    for (std::size_t i = 0; i < poly.size(); ++i) {
        const auto& a = poly[i];
        const auto& b = poly[(i + 1) % poly.size()];
        if ((b[0] - a[0]) * (q[1] - a[1]) - (b[1] - a[1]) * (q[0] - a[0]) < -0.3) {
            return false;
        }
    }
    return true;
}

std::vector<std::array<double, 2>> floor_of_boxes(
    const std::vector<DrillPlan::Box>& boxes,
    const std::vector<std::array<double, 2>>& people)
{
    if (boxes.empty() && people.empty()) return {};
    std::vector<std::array<double, 2>> pts;
    pts.reserve(boxes.size() * 4);
    for (const auto& box : boxes) {
        const double c = std::cos(box.yaw);
        const double s = std::sin(box.yaw);
        for (const int ix : {-1, 1}) {
            for (const int iz : {-1, 1}) {
                const double lx = ix * box.w * 0.5;
                const double lz = iz * box.d * 0.5;
                pts.push_back({box.x + lx * c + lz * s, box.z - lx * s + lz * c});
            }
        }
    }
    auto h = convex_hull(pts);
    if (h.size() > 2 && std::ranges::all_of(people, [&](const auto& q) {
            return point_inside_poly(h, q);
        })) {
        for (auto& q : h) {
            q[0] = round2(q[0]);
            q[1] = round2(q[1]);
        }
        return h;
    }
    std::vector<std::array<double, 2>> all = std::move(pts);
    all.insert(all.end(), people.begin(), people.end());
    if (all.empty()) return {};
    double x0 = all[0][0], x1 = all[0][0], z0 = all[0][1], z1 = all[0][1];
    for (const auto& q : all) {
        x0 = std::min(x0, q[0]);
        x1 = std::max(x1, q[0]);
        z0 = std::min(z0, q[1]);
        z1 = std::max(z1, q[1]);
    }
    constexpr double pad = 4.0;
    x0 = round2(x0 - pad);
    x1 = round2(x1 + pad);
    z0 = round2(z0 - pad);
    z1 = round2(z1 + pad);
    return {{x0, z0}, {x1, z0}, {x1, z1}, {x0, z1}};
}

std::string strip_difficulty_prefix(std::string_view full, int& level, std::string& label)
{
    if (full.size() > 5 && full.starts_with("Easy-") && !std::isspace(static_cast<unsigned char>(full[5]))) {
        level = 1;
        label = "Easy";
        return std::string(full.substr(5));
    }
    if (full.size() > 5 && full.starts_with("Hard-") && !std::isspace(static_cast<unsigned char>(full[5]))) {
        level = 3;
        label = "Hard";
        return std::string(full.substr(5));
    }
    level = 0;
    label.clear();
    return std::string(full);
}

std::string strip_map_prefix_for_group_name(std::string_view base)
{
    // Strip "<Map> - " prefix (up to 24 chars before " - ", matching match-lobby.js:138).
    const auto sep = base.find(" - ");
    std::string name;
    if (sep != std::string_view::npos && sep >= 2 && sep <= 24) {
        name = std::string(base.substr(sep + 3));
    } else {
        name = std::string(base);
    }
    // Strip trailing ",? pre-aim" or ",? pre-aim (...)"
    const auto lower = lower_ascii(name);
    if (lower.ends_with(" pre-aim")) {
        auto cut = name.size() - 8;
        if (cut > 0 && name[cut - 1] == ',') --cut;
        name = trim(std::string_view(name).substr(0, cut));
    } else {
        const auto pos = lower.rfind(" pre-aim (");
        if (pos != std::string::npos && name.back() == ')') {
            auto prefix = std::string_view(name).substr(0, pos);
            if (!prefix.empty() && prefix.back() == ',') prefix.remove_suffix(1);
            const auto suffix = std::string_view(name).substr(pos + 8); // " (...)"
            name = trim(prefix) + " " + std::string(suffix);
        }
    }
    return name;
}

} // namespace

double clamp_hours_round_seconds(double seconds)
{
    if (!std::isfinite(seconds) || seconds <= 0.0) {
        return 0.0;
    }
    return std::min(seconds, max_hours_round_seconds);
}

void add_round_hours(HoursPlayed& hours, std::string_view code, double seconds,
                     std::string_view day, bool complete, std::int64_t runId)
{
    if (!complete || code.empty()) {
        return;
    }
    if (runId > 0 && runId == hours.lastRunId) {
        return;
    }
    const double clamped = clamp_hours_round_seconds(seconds);
    if (clamped <= 0.0) {
        return;
    }
    const std::string dayKey = day.empty() ? today_ymd() : std::string(day.substr(0, std::min<std::size_t>(10, day.size())));
    hours.total += clamped;
    hours.days[dayKey] += clamped;
    hours.codes[std::string(code)] += clamped;
    if (runId > 0) {
        hours.lastRunId = runId;
    }
}

std::string format_hours_played(double seconds)
{
    if (!std::isfinite(seconds) || seconds <= 0.0) {
        return "<1 min";
    }
    if (seconds < 60.0) {
        return "<1 min";
    }
    if (seconds < 3600.0) {
        return std::format("{} min", std::llround(seconds / 60.0));
    }
    if (seconds < 360000.0) {
        return std::format("{:.1f} h", seconds / 3600.0);
    }
    return std::format("{:.0f} h", seconds / 3600.0);
}

HoursPlayed load_or_seed_hours_played(const fs::path& file, const DrillHistory* history)
{
    const auto doc = read_json_or_null(file);
    if (doc.is_object() && doc.contains("total") && doc["total"].is_number()) {
        HoursPlayed hours;
        hours.total = std::max(0.0, doc["total"].get<double>());
        if (doc.contains("days") && doc["days"].is_object()) {
            for (const auto& [k, v] : doc["days"].items()) {
                if (v.is_number() && v.get<double>() > 0.0) {
                    hours.days[k] = v.get<double>();
                }
            }
        }
        if (doc.contains("codes") && doc["codes"].is_object()) {
            for (const auto& [k, v] : doc["codes"].items()) {
                if (v.is_number() && v.get<double>() > 0.0) {
                    hours.codes[k] = v.get<double>();
                }
            }
        }
        hours.lastRunId = doc.value("lastRunId", std::int64_t{0});
        return hours;
    }

    HoursPlayed seeded;
    if (history) {
        for (const auto& run : history->all_runs()) {
            add_round_hours(seeded, run.drill, run.time, run.playedAt, true, run.id);
        }
    }
    if (!file.empty()) {
        save_hours_played(file, seeded);
    }
    return seeded;
}

void save_hours_played(const fs::path& file, const HoursPlayed& hours)
{
    json days = json::object();
    for (const auto& [k, v] : hours.days) {
        days[k] = v;
    }
    json codes = json::object();
    for (const auto& [k, v] : hours.codes) {
        codes[k] = v;
    }
    const json doc{
        {"total", hours.total},
        {"days", std::move(days)},
        {"codes", std::move(codes)},
        {"lastRunId", hours.lastRunId},
    };
    write_json_atomic(file, doc);
}

bool valid_drill_code(std::string_view code)
{
    if (code.empty() || code.size() > 64) return false;
    return std::ranges::all_of(code, [](unsigned char c) {
        return std::isalnum(c) || c == '-' || c == '_';
    });
}

TrackingKind tracking_kind(const SceneDoc& doc)
{
    if (!doc.rules.extras.value("trackNoFire", false) || doc.actors.size() != 1) {
        return TrackingKind::none;
    }
    for (const auto& b : doc.actors[0].behaviors) {
        const auto* st = b.as<StrafeBehavior>();
        if (!st) continue;
        if (st->extras.contains("airHop") && st->extras["airHop"].is_object()) {
            return TrackingKind::air;
        }
        if (st->extras.contains("orbit") && st->extras["orbit"].is_object()) {
            return TrackingKind::ring;
        }
        if (st->extras.contains("stopGo") && st->extras["stopGo"].is_object()) {
            return TrackingKind::lane;
        }
    }
    return TrackingKind::none;
}

bool heads_allowed(const SceneDoc& doc, std::string_view drill_name)
{
    if (doc.environment.map) {
        const auto& m = *doc.environment.map;
        if (m.starts_with("aimrush") || m.starts_with("fastreflex")) {
            return true;
        }
    }
    return starts_with_ci(drill_name, "Aim Rush") || starts_with_ci(drill_name, "Aim Reflex");
}

DrillTweaks clean_drill_tweaks(const DrillTweaks& input)
{
    DrillTweaks out;
    if (std::ranges::find(lobby_round_lengths, input.seconds) != lobby_round_lengths.end()) {
        out.seconds = input.seconds;
    }
    out.heads = input.heads;
    if (input.trSpeed == "slow" || input.trSpeed == "fast") {
        out.trSpeed = input.trSpeed;
    }
    if (input.trDist == "near" || input.trDist == "far") {
        out.trDist = input.trDist;
    }
    if (input.trMove == "smooth" || input.trMove == "erratic") {
        out.trMove = input.trMove;
    }
    if (input.trBots == "2" || input.trBots == "3" || input.trBots == "4" || input.trBots == "5") {
        out.trBots = input.trBots;
    }
    return out;
}

DrillTweaksMap load_drill_tweaks(const fs::path& file)
{
    DrillTweaksMap out;
    const auto doc = read_json_or_null(file);
    if (!doc.is_object()) return out;
    for (const auto& [code, val] : doc.items()) {
        if (!valid_drill_code(code) || !val.is_object()) continue;
        DrillTweaks raw;
        raw.seconds = val.value("seconds", 0);
        raw.heads = val.value("heads", false);
        raw.trSpeed = val.value("trSpeed", std::string());
        raw.trDist = val.value("trDist", std::string());
        raw.trMove = val.value("trMove", std::string());
        raw.trBots = val.value("trBots", std::string());
        const auto cleaned = clean_drill_tweaks(raw);
        if (cleaned != DrillTweaks{}) {
            out[code] = cleaned;
        }
    }
    return out;
}

void save_drill_tweaks(const fs::path& file, const DrillTweaksMap& map)
{
    json doc = json::object();
    for (const auto& [code, val] : map) {
        if (!valid_drill_code(code)) continue;
        const auto cleaned = clean_drill_tweaks(val);
        if (cleaned == DrillTweaks{}) continue;
        json entry = json::object();
        if (cleaned.seconds > 0) entry["seconds"] = cleaned.seconds;
        if (cleaned.heads) entry["heads"] = true;
        if (!cleaned.trSpeed.empty()) entry["trSpeed"] = cleaned.trSpeed;
        if (!cleaned.trDist.empty()) entry["trDist"] = cleaned.trDist;
        if (!cleaned.trMove.empty()) entry["trMove"] = cleaned.trMove;
        if (!cleaned.trBots.empty()) entry["trBots"] = cleaned.trBots;
        doc[code] = std::move(entry);
    }
    write_json_atomic(file, doc);
}

void smoke_to_round_end(SceneDoc& doc)
{
    auto it = doc.extras.find("props");
    if (it == doc.extras.end() || !it->is_array()) return;
    const double round = doc.rules.duration > 0.0 ? doc.rules.duration : max_hours_round_seconds;
    for (auto& prop : *it) {
        if (!prop.is_object() || prop.value("kind", std::string()) != "smoke") continue;
        const double at = prop.value("at", 0.0);
        const double need = std::min(max_hours_round_seconds, std::max(1.0, round - at + 1.0));
        const double life = prop.value("life", 0.0);
        if (!(life >= need)) {
            prop["life"] = need;
        }
    }
}

void apply_drill_tweaks(DrillFile& drill, const DrillTweaks& raw)
{
    const auto t = clean_drill_tweaks(raw);
    if (t.seconds > 0) {
        drill.doc.rules.duration = t.seconds;
    }
    smoke_to_round_end(drill.doc);
    if (t.heads && heads_allowed(drill.doc, drill.item.name)) {
        drill.doc.rules.extras["headshotOnly"] = true;
    }
    if (t.trSpeed.empty() && t.trDist.empty() && t.trMove.empty() && t.trBots.empty()) {
        return;
    }
    const auto kind = tracking_kind(drill.doc);
    if (kind == TrackingKind::none || drill.doc.actors.empty()) {
        return;
    }
    auto& actor = drill.doc.actors[0];
    StrafeBehavior* strafe = nullptr;
    for (auto& b : actor.behaviors) {
        if (b.kind == BehaviorKind::strafe) {
            strafe = &std::get<StrafeBehavior>(b.data);
            break;
        }
    }
    if (!strafe) return;

    if (kind == TrackingKind::air) {
        if (!t.trSpeed.empty()) {
            const std::array<double, 2> rng = t.trSpeed == "slow" ? std::array{7.0, 9.0}
                : t.trSpeed == "fast" ? std::array{11.0, 14.0} : std::array{9.0, 12.0};
            strafe->speed = {rng[0], rng[1]};
            strafe->extras["airHop"]["speed"] = json{rng[0], rng[1]};
        }
        if (!t.trBots.empty()) {
            const int count = std::clamp(std::stoi(t.trBots), 1, 5);
            const auto spIt = std::ranges::find_if(drill.doc.spawners, [&](const SceneSpawner& sp) {
                return sp.actorTemplateId == actor.id;
            });
            if (spIt != drill.doc.spawners.end()) {
                const SceneSpawner base = *spIt;
                static constexpr std::array<std::array<double, 2>, 4> airSpots{{
                    {-7.0, -3.0}, {-3.0, 7.0}, {7.0, 3.0}, {-3.0, -9.0}
                }};
                for (int i = 1; i < count; ++i) {
                    SceneSpawner copy = base;
                    copy.id = base.id + "-x" + std::to_string(i);
                    copy.name = base.name.value_or("Bot") + " " + std::to_string(i + 1);
                    copy.position.x = airSpots[i - 1][0];
                    copy.position.z = airSpots[i - 1][1];
                    drill.doc.spawners.push_back(std::move(copy));
                }
            }
        }
        return;
    }

    if (!t.trSpeed.empty()) {
        const double spd = t.trSpeed == "slow" ? 4.0 : t.trSpeed == "fast" ? 6.75 : 5.4;
        strafe->speed = {spd, spd};
    }
    if (!t.trDist.empty()) {
        const double dist = kind == TrackingKind::ring
            ? (t.trDist == "near" ? 4.0 : t.trDist == "far" ? 9.0 : 6.0)
            : (t.trDist == "near" ? 5.0 : t.trDist == "far" ? 12.0 : 8.0);
        auto spIt = std::ranges::find_if(drill.doc.spawners, [&](const SceneSpawner& sp) {
            return sp.actorTemplateId == actor.id;
        });
        if (kind == TrackingKind::ring) {
            auto& orbit = strafe->extras["orbit"];
            orbit["radius"] = dist;
            const double cx = orbit["center"].value("x", 0.0);
            const double cz = orbit["center"].value("z", 0.0);
            if (spIt != drill.doc.spawners.end()) {
                spIt->position.x = cx;
                spIt->position.z = cz - dist;
            }
            std::vector<SceneBlock*> ringBlocks;
            for (auto& blk : drill.doc.blocks) {
                if (blk.id.starts_with("ring-")) ringBlocks.push_back(&blk);
            }
            for (auto* blk : ringBlocks) {
                const double a = std::atan2(blk->position.z - cz, blk->position.x - cx);
                blk->position.x = cx + dist * std::cos(a);
                blk->position.z = cz + dist * std::sin(a);
                blk->size.x = (2.0 * 3.14159265358979323846 * dist) / ringBlocks.size() + 0.02;
            }
        } else {
            if (spIt != drill.doc.spawners.end()) {
                spIt->position.z = -dist;
            }
            for (auto& blk : drill.doc.blocks) {
                if (blk.id == "lane") blk.position.z = -dist;
            }
        }
    }
    if (!t.trMove.empty()) {
        const std::array<double, 2> mv = t.trMove == "smooth" ? std::array{30.0, 30.0}
            : t.trMove == "erratic" ? std::array{0.25, 0.8} : std::array{1.0, 2.2};
        const std::array<double, 2> st = t.trMove == "smooth" ? std::array{0.0, 0.0}
            : t.trMove == "erratic" ? std::array{0.08, 0.3} : std::array{0.35, 0.8};
        const double flip = t.trMove == "smooth" ? 0.0 : t.trMove == "erratic" ? 0.7 : 0.5;
        if (kind == TrackingKind::ring) {
            strafe->extras["orbit"]["move"] = json{mv[0], mv[1]};
            strafe->extras["orbit"]["stop"] = json{st[0], st[1]};
            strafe->extras["orbit"]["flip"] = flip;
        } else {
            strafe->extras["stopGo"] = json{{"move", {mv[0], mv[1]}}, {"stop", {st[0], st[1]}}};
        }
    }
}

bool is_aim_rush_card(std::string_view code)
{
    return code == "a17a005000000110" || code == "a17a005000000120" || code == "a17a008000000120";
}

AimRushPick clean_aim_rush_pick(AimRushPick pick)
{
    if (pick.bots < 1 || pick.bots > 5) pick.bots = 5;
    return pick;
}

AimRushMap load_aim_rush_picks(const fs::path& file)
{
    AimRushMap out;
    const auto doc = read_json_or_null(file);
    if (!doc.is_object()) return out;
    for (const auto& [code, val] : doc.items()) {
        if (!is_aim_rush_card(code) || !val.is_object()) continue;
        AimRushPick p;
        p.bots = val.value("bots", 5);
        p.mirror = val.value("mirror", false);
        out[code] = clean_aim_rush_pick(p);
    }
    return out;
}

void save_aim_rush_picks(const fs::path& file, const AimRushMap& map)
{
    json doc = json::object();
    for (const auto& [code, val] : map) {
        if (!is_aim_rush_card(code)) continue;
        const auto cleaned = clean_aim_rush_pick(val);
        doc[code] = {{"bots", cleaned.bots}, {"mirror", cleaned.mirror}};
    }
    write_json_atomic(file, doc);
}

void apply_aim_rush_picks(DrillFile& drill, const AimRushPick& raw)
{
    const auto pick = clean_aim_rush_pick(raw);
    if (pick.bots == 5 && !pick.mirror) {
        return;
    }
    auto dispIt = drill.doc.extras.find("dispatchers");
    auto wavesIt = drill.doc.extras.find("waves");
    if (dispIt == drill.doc.extras.end() || !dispIt->is_array() || dispIt->empty() ||
        wavesIt == drill.doc.extras.end() || !wavesIt->is_object() ||
        !wavesIt->contains("plans") || !(*wavesIt)["plans"].is_array()) {
        return;
    }

    const json baseDispatchers = *dispIt;
    std::unordered_map<std::string, SceneActor> actorsById;
    for (const auto& a : drill.doc.actors) {
        actorsById[a.id] = a;
    }
    json nextDispatchers = json::array();
    std::vector<std::string> nextDispatcherIds;
    for (int k = 0; k < pick.bots; ++k) {
        const auto& src = baseDispatchers[static_cast<std::size_t>(k) % baseDispatchers.size()];
        if (k < static_cast<int>(baseDispatchers.size())) {
            nextDispatcherIds.push_back(src.value("id", std::string()));
            nextDispatchers.push_back(src);
            continue;
        }
        json d = src;
        d["id"] = "dispatcher-" + std::to_string(k + 1);
        if (d.contains("routes") && d["routes"].is_array()) {
            for (auto& r : d["routes"]) {
                const auto tid = r.value("templateId", std::string());
                const auto found = actorsById.find(tid);
                if (found == actorsById.end()) continue;
                SceneActor copy = found->second;
                copy.id = "actor-" + std::to_string(k + 1);
                copy.body.look = (k % 2) ? "jett" : "sova";
                copy.body.weapon = (k % 2) ? "vandal" : "phantom";
                r["templateId"] = copy.id;
                actorsById[copy.id] = std::move(copy);
            }
        }
        nextDispatcherIds.push_back(d["id"].get<std::string>());
        nextDispatchers.push_back(std::move(d));
    }
    *dispIt = std::move(nextDispatchers);

    std::unordered_set<std::string> usedTemplates;
    for (const auto& d : *dispIt) {
        if (d.contains("routes") && d["routes"].is_array()) {
            for (const auto& r : d["routes"]) {
                if (r.contains("templateId") && r["templateId"].is_string()) {
                    usedTemplates.insert(r["templateId"].get<std::string>());
                }
            }
        }
    }
    std::vector<SceneActor> nextActors;
    for (const auto& id : usedTemplates) {
        if (const auto it = actorsById.find(id); it != actorsById.end()) {
            nextActors.push_back(it->second);
        }
    }
    drill.doc.actors = std::move(nextActors);

    for (auto& plan : (*wavesIt)["plans"]) {
        if (plan.contains("bots") && plan["bots"].is_array()) {
            const double at = plan["bots"].empty() ? 0.0 : plan["bots"][0].value("at", 0.0);
            json nextBots = json::array();
            for (const auto& id : nextDispatcherIds) {
                nextBots.push_back({{"d", id}, {"at", at}});
            }
            plan["bots"] = std::move(nextBots);
        }
    }

    if (pick.mirror) {
        for (auto& actor : drill.doc.actors) {
            for (auto& b : actor.behaviors) {
                if (b.kind != BehaviorKind::replay) continue;
                auto& r = std::get<ReplayBehavior>(b.data);
                if (r.live.value_or(0) != 2) continue;
                r.live = 1;
                r.fireWhen = "sees";
                r.hold = "move";
                r.tx = 0.0;
                r.tz = 1.0;
                r.side = -1.0;
                r.depth = -1.0;
                r.lag = 0.0;
                r.reach = 1.0;
                r.maxSpeed = 14.0;
                r.gridKey.reset();
                for (const char* k : {"holdRange", "runSpeed", "jiggle", "closeRange",
                                      "fight", "peekFrom", "peekDir", "peekDist",
                                      "leakRange", "leakBox"}) {
                    r.extras.erase(k);
                }
                r.extras["mimic"] = 1;
                r.extras["copy"] = 1;
            }
        }
    }
}

bool is_pistol_weapon(std::string_view weapon)
{
    return weapon == "classic" || weapon == "shorty" || weapon == "frenzy" ||
           weapon == "ghost" || weapon == "bandit" || weapon == "sheriff" ||
           weapon == "headhunter";
}

std::string lobby_weapon_name(std::string_view weapon)
{
    if (weapon.empty()) return {};
    if (weapon == "tourdeforce") return "Tour de Force";
    std::string out(weapon);
    out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}

StartGuns resolve_start_guns(std::string_view drill_weapon, const DrillLoadoutPick& pick)
{
    StartGuns out;
    if (is_pistol_weapon(drill_weapon)) {
        out.ownSide = std::string(drill_weapon);
    } else {
        out.ownMain = std::string(drill_weapon);
        out.ownSide = "classic";
    }
    std::vector<std::string> list;
    if (!pick.gun.empty()) list.push_back(pick.gun);
    if (!pick.other.empty()) list.push_back(pick.other);
    for (const auto& w : list) {
        if (!is_pistol_weapon(w) && !out.main) {
            out.main = w;
        }
    }
    if (!out.main) out.main = out.ownMain;
    // Wait: match-lobby.js:457 checks `list.find(w => !PISTOLS.has(w)) || own.main`.
    for (const auto& w : list) {
        if (!is_pistol_weapon(w)) {
            out.main = w;
            break;
        }
    }
    out.side = out.ownSide;
    for (const auto& w : list) {
        if (is_pistol_weapon(w)) {
            out.side = w;
            break;
        }
    }
    if (pick.gun.empty()) {
        out.first = std::string(drill_weapon);
    } else if (!pick.hold.empty()) {
        out.first = (pick.hold == "secondary") ? out.side : out.main.value_or(out.side);
    } else {
        out.first = pick.gun;
    }
    if (out.first.empty()) {
        out.first = out.main.value_or(out.side);
    }
    return out;
}

DrillLoadoutPick toggle_start_gun(std::string_view drill_weapon,
                                  const DrillLoadoutPick& current,
                                  std::string_view picked_or_reset)
{
    const auto now = resolve_start_guns(drill_weapon, current);
    auto main = now.main;
    auto side = now.side;
    if (picked_or_reset == "reset") {
        main = now.ownMain;
        side = now.ownSide;
    } else if (is_pistol_weapon(picked_or_reset)) {
        side = (side == picked_or_reset) ? now.ownSide : std::string(picked_or_reset);
    } else {
        main = (main && *main == picked_or_reset) ? now.ownMain : std::optional<std::string>(picked_or_reset);
    }
    DrillLoadoutPick e;
    const bool newMain = main.has_value() && main != now.ownMain;
    const bool newSide = side != now.ownSide;
    if (newMain) {
        e.gun = *main;
        if (newSide) e.other = side;
    } else if (newSide) {
        e.gun = side;
        if (now.ownMain) e.hold = "primary";
    }
    return e;
}

DrillLoadoutMap load_drill_loadouts(const fs::path& file)
{
    DrillLoadoutMap out;
    const auto doc = read_json_or_null(file);
    if (!doc.is_object() || doc.value("v", 0) != 1 || !doc.contains("projects") ||
        !doc["projects"].is_object()) {
        return out;
    }
    for (const auto& [code, val] : doc["projects"].items()) {
        if (!valid_drill_code(code) || !val.is_object()) continue;
        DrillLoadoutPick p;
        p.gun = val.value("gun", std::string());
        p.other = val.value("other", std::string());
        p.hold = val.value("hold", std::string());
        if (!p.gun.empty() || !p.other.empty() || !p.hold.empty()) {
            out[code] = std::move(p);
        }
    }
    return out;
}

void save_drill_loadouts(const fs::path& file, const DrillLoadoutMap& map)
{
    json projects = json::object();
    for (const auto& [code, p] : map) {
        if (!valid_drill_code(code)) continue;
        if (p.gun.empty() && p.other.empty() && p.hold.empty()) continue;
        json e = json::object();
        if (!p.gun.empty()) e["gun"] = p.gun;
        if (!p.other.empty()) e["other"] = p.other;
        if (!p.hold.empty()) e["hold"] = p.hold;
        projects[code] = std::move(e);
    }
    write_json_atomic(file, json{{"v", 1}, {"projects", std::move(projects)}});
}

bool is_lobby_rank(std::string_view id)
{
    return std::ranges::find(lobby_rank_ids, id) != lobby_rank_ids.end();
}

std::string lobby_rank_name(std::string_view id)
{
    for (std::size_t i = 0; i < lobby_rank_ids.size(); ++i) {
        if (lobby_rank_ids[i] == id) return std::string(lobby_rank_names[i]);
    }
    return "Iron";
}

std::string default_lobby_rank(const SceneDoc& doc)
{
    // Port: app/enemy-rank.js RANKS + defaultRank @ 91eb5be.
    struct RankDef {
        std::string_view id;
        double mid;
        bool heads;
    };
    static constexpr std::array<RankDef, 9> defs{{
        {"iron", 1.0, false}, {"bronze", 0.825, false}, {"silver", 0.675, false},
        {"gold", 0.56, false}, {"platinum", 0.47, true}, {"diamond", 0.39, true},
        {"ascendant", 0.32, true}, {"immortal", 0.26, true}, {"radiant", 0.20, true},
    }};
    std::array<int, 9> counts{};
    for (const auto& a : doc.actors) {
        if (a.body.shape != BodyShape::humanoid) continue;
        for (const auto& b : a.behaviors) {
            const auto* s = b.as<ShooterBehavior>();
            if (!s) continue;
            const double mid = (s->reaction.min + s->reaction.max) * 0.5;
            const bool heads = s->difficulty == "hard";
            std::size_t best = 0;
            double bestD = 1e9;
            for (std::size_t i = 0; i < defs.size(); ++i) {
                const double d = std::abs(defs[i].mid - mid) + (defs[i].heads == heads ? 0.0 : 0.03);
                if (d < bestD) {
                    bestD = d;
                    best = i;
                }
            }
            ++counts[best];
        }
    }
    std::string pick = "off";
    int maxCount = 0;
    for (std::size_t i = 0; i < counts.size(); ++i) {
        if (counts[i] > 0 && counts[i] >= maxCount) {
            maxCount = counts[i];
            pick = std::string(defs[i].id);
        }
    }
    return pick;
}

RankEligibility drill_rank_info(const SceneDoc& doc, std::string_view type,
                                std::string_view name, std::string_view picked_rank)
{
    RankEligibility info;
    if (doc.rules.extras.value("razeIntercept", false) ||
        doc.rules.extras.value("trackNoFire", false)) {
        return info;
    }
    int humanoids = 0;
    for (const auto& a : doc.actors) {
        if (a.body.shape == BodyShape::humanoid) ++humanoids;
    }
    if (humanoids == 0) {
        return info;
    }
    info.eligible = true;
    info.made = default_lobby_rank(doc);
    info.rank = is_lobby_rank(picked_rank) ? std::string(picked_rank) : info.made;
    bool holdSite = false;
    if ((type == "hold" || contains_ci(name, "hold")) && doc.environment.map &&
        *doc.environment.map != "range") {
        int n = humanoids;
        if (const auto it = doc.extras.find("aimShuffle");
            it != doc.extras.end() && it->is_object() &&
            it->contains("groups") && (*it)["groups"].is_array()) {
            n = static_cast<int>((*it)["groups"].size());
        }
        holdSite = (n >= 4 && n <= 5);
    }
    info.healFrom = holdSite ? "diamond" : "immortal";
    return info;
}

EnemyRankMap load_enemy_ranks(const fs::path& file)
{
    EnemyRankMap out;
    const auto doc = read_json_or_null(file);
    if (!doc.is_object()) return out;
    for (const auto& [code, val] : doc.items()) {
        if (!valid_drill_code(code) || !val.is_string()) continue;
        const auto rank = val.get<std::string>();
        if (is_lobby_rank(rank)) out[code] = rank;
    }
    return out;
}

void save_enemy_ranks(const fs::path& file, const EnemyRankMap& map)
{
    json doc = json::object();
    for (const auto& [code, rank] : map) {
        if (valid_drill_code(code) && is_lobby_rank(rank)) {
            doc[code] = rank;
        }
    }
    write_json_atomic(file, doc);
}

std::string normalize_lobby_title(std::string_view raw)
{
    std::string out;
    out.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(raw[i]);
        // Replace UTF-8 en dash (E2 80 93) and em dash (E2 80 94) with ASCII hyphen.
        if (c == 0xE2 && i + 2 < raw.size() &&
            static_cast<unsigned char>(raw[i + 1]) == 0x80 &&
            (static_cast<unsigned char>(raw[i + 2]) == 0x93 ||
             static_cast<unsigned char>(raw[i + 2]) == 0x94)) {
            out += '-';
            i += 2;
            continue;
        }
        out += static_cast<char>(c);
    }
    // Sentence-case ALL-CAPS upstream titles (Ryan UI rule: no ALL CAPS labels).
    if (out == "BOT TRACKING") return "Bot tracking";
    if (out == "BOT TRACKING 360") return "Bot tracking 360";
    if (out == "AIR TRACKING") return "Air tracking";
    if (out == "COUNTER RAZE ULT") return "Counter Raze ult";
    if (out == "ISO ULT - Kill Contract duel") return "Iso ult: Kill Contract duel";
    if (out == "ISO ULT: Kill Contract duel") return "Iso ult: Kill Contract duel";
    return out;
}

std::string lobby_type_label(std::string_view type)
{
    if (type == "aim") return "Pre-aim";
    if (type == "hold") return "Angle holding";
    if (type == "flash") return "Anti-flash";
    if (type == "moment") return "Scenarios";
    if (type == "basic") return "Fundamentals";
    return std::string(type);
}

std::string lobby_map_label(std::string_view map_id, std::string_view full_name,
                            std::string_view code, bool is_creator,
                            const std::map<std::string, std::string>& map_names)
{
    if (is_creator) return "My scenarios";
    if (map_id.starts_with("aimrush") || starts_with_ci(full_name, "Aim Rush")) {
        return "Aim Rush";
    }
    if (map_id == "fastreflex") return "Aim Reflex";
    if (is_duel_code(code) || starts_with_ci(full_name, "ISO") || starts_with_ci(full_name, "RAZE")) {
        return "Agent duels";
    }
    if (map_id.empty() || map_id == "range") return "My scenarios";
    if (const auto it = map_names.find(std::string(map_id)); it != map_names.end()) {
        return it->second;
    }
    return std::string(map_id);
}

std::string lobby_map_key(std::string_view map_label, std::string_view map_id)
{
    if (map_label == "My scenarios") return "range";
    if (map_label == "Aim Rush") return "aimrush1";
    if (map_label == "Agent duels") return "duel";
    return map_id.empty() ? "range" : std::string(map_id);
}

std::vector<LobbyDrillGroup> build_lobby_groups(
    const std::vector<LobbyDrillEntry>& entries,
    const std::map<std::string, std::string>& version_picks,
    const std::map<std::string, std::string>& opened_picks)
{
    std::vector<LobbyDrillGroup> out;
    std::unordered_map<std::string, std::size_t> indexByKey;
    std::unordered_map<std::string, const LobbyDrillEntry*> byCode;
    for (const auto& entry : entries) {
        byCode[entry.code] = &entry;
    }

    for (const auto& entry : entries) {
        const std::string mapIdKey = entry.mapId.empty() ? "range" : entry.mapId;
        int level = 0;
        std::string diffLabel;
        const std::string full = strip_difficulty_prefix(entry.fullName, level, diffLabel);
        const bool explore = (entry.code.starts_with("a17a") || entry.code.starts_with("fa57")) &&
                             (contains_ci(full, "(explore)") || lower_ascii(full).ends_with(" explore"));
        std::string base = full;
        if (explore) {
            const auto l = lower_ascii(base);
            if (l.ends_with(" - explore")) base = base.substr(0, base.size() - 10);
            else if (l.ends_with("(explore)")) base = trim(std::string_view(base).substr(0, base.size() - 9));
            else if (l.ends_with(" explore")) base = base.substr(0, base.size() - 8);
            if (!base.empty() && base.back() == '-') {
                base.pop_back();
                base = trim(base);
            }
        }
        if (mapIdKey == "fastreflex") {
            base = "Aim Reflex - Rush";
        }
        const std::string verLabel = explore ? "Explore" : (!diffLabel.empty() ? diffLabel : "Play");
        std::string key = mapIdKey + "|" + lower_ascii(base);
        if (const auto it = indexByKey.find(key); it != indexByKey.end()) {
            const auto& existing = out[it->second];
            const bool dupLabel = std::ranges::any_of(existing.versions, [&](const auto& v) {
                return v.label == verLabel;
            });
            if (dupLabel) {
                key += "|" + entry.code;
            }
        }

        auto it = indexByKey.find(key);
        if (it == indexByKey.end()) {
            LobbyDrillGroup g;
            g.key = key;
            g.order = out.size();
            g.name = normalize_lobby_title(strip_map_prefix_for_group_name(base));
            if (!entry.typeLabel.empty() && g.name.size() > entry.typeLabel.size() + 2 &&
                lower_ascii(g.name).ends_with(lower_ascii(entry.typeLabel))) {
                auto cut = std::string_view(g.name).substr(0, g.name.size() - entry.typeLabel.size());
                cut = trim(cut);
                if (!cut.empty() && cut.back() == ',') {
                    cut.remove_suffix(1);
                    g.name = trim(cut);
                }
            }
            if (starts_with_ci(base, "ISO") || starts_with_ci(base, "RAZE")) {
                g.name = normalize_lobby_title(base);
            }
            indexByKey[key] = out.size();
            out.push_back(std::move(g));
            it = indexByKey.find(key);
        }
        out[it->second].versions.push_back({verLabel, entry.code});
    }

    for (auto& g : out) {
        g.explore = std::ranges::any_of(g.versions, [](const auto& v) {
            return v.label == "Explore";
        });
        if (g.explore) {
            for (auto& v : g.versions) {
                if (v.label != "Explore") v.label = "Play";
            }
        }
        for (const auto& v : g.versions) {
            const auto* e = byCode[v.code];
            if (!e) continue;
            g.lastRunId = std::max(g.lastRunId, e->lastRunId);
            g.totalPlays += e->playCount;
            g.fav = g.fav || e->fav;
            g.played = g.played || e->lastRunId > 0 || e->bestScore.has_value();
        }
        std::string pickedCode;
        if (const auto op = opened_picks.find(g.key); op != opened_picks.end()) {
            pickedCode = op->second;
        } else if (g.explore) {
            if (const auto vp = version_picks.find(g.key); vp != version_picks.end()) {
                pickedCode = vp->second;
            }
        }
        auto pickIt = std::ranges::find_if(g.versions, [&](const auto& v) {
            return !pickedCode.empty() && v.code == pickedCode;
        });
        if (pickIt == g.versions.end() && g.lastRunId > 0) {
            pickIt = std::ranges::find_if(g.versions, [&](const auto& v) {
                const auto* e = byCode[v.code];
                return e && e->lastRunId == g.lastRunId;
            });
        }
        if (pickIt == g.versions.end()) {
            pickIt = std::ranges::find_if(g.versions, [&](const auto& v) {
                if (g.explore) return v.label == "Play";
                const auto* e = byCode[v.code];
                return e && e->difficultyLevel == 1;
            });
        }
        g.code = (pickIt != g.versions.end() ? pickIt->code : g.versions.front().code);
    }

    std::unordered_map<std::string, int> nameCounts;
    for (const auto& g : out) {
        const auto* e = byCode[g.code];
        if (!e) continue;
        ++nameCounts[e->mapLabel + "|" + lower_ascii(g.name)];
    }
    for (auto& g : out) {
        const auto* e = byCode[g.code];
        if (!e) continue;
        if (nameCounts[e->mapLabel + "|" + lower_ascii(g.name)] > 1) {
            int dummyLevel = 0;
            std::string dummyLabel;
            const auto stripped = strip_difficulty_prefix(e->fullName, dummyLevel, dummyLabel);
            const auto sep = stripped.find(" - ");
            const auto candidate = normalize_lobby_title(
                sep != std::string::npos && sep >= 2 && sep <= 24 ? stripped.substr(sep + 3) : stripped);
            if (candidate.size() > g.name.size()) {
                g.name = candidate;
            }
        }
    }
    return out;
}

std::vector<std::string> lobby_tabs_for_map(
    const std::vector<LobbyDrillGroup>& groups,
    const std::map<std::string, LobbyDrillEntry>& by_code,
    std::string_view selected_map)
{
    std::vector<std::string> tabs;
    for (const auto& g : groups) {
        const auto it = by_code.find(g.code);
        if (it == by_code.end()) continue;
        const auto& e = it->second;
        if (!selected_map.empty() && e.mapLabel != selected_map) continue;
        if (!e.typeLabel.empty() && std::ranges::find(tabs, e.typeLabel) == tabs.end()) {
            tabs.push_back(e.typeLabel);
        }
    }
    return tabs;
}

std::vector<const LobbyDrillGroup*> filter_and_sort_groups(
    const std::vector<LobbyDrillGroup>& groups,
    const std::map<std::string, LobbyDrillEntry>& by_code,
    std::string_view selected_map,
    std::string_view selected_type,
    std::string_view only_filter,
    std::string_view sort_mode,
    std::string_view search_query)
{
    std::vector<const LobbyDrillGroup*> list;
    const auto q = trim(search_query);
    for (const auto& g : groups) {
        const auto it = by_code.find(g.code);
        if (it == by_code.end()) continue;
        const auto& e = it->second;
        if (!selected_map.empty() && e.mapLabel != selected_map) continue;
        if (!selected_type.empty() && e.typeLabel != selected_type) continue;
        if (only_filter == "fav" && !g.fav) continue;
        if (only_filter == "new" && g.played) continue;
        if (!q.empty()) {
            const std::string hay = g.name + " " + e.fullName + " " + e.mapLabel + " " + e.typeLabel;
            if (!contains_ci(hay, q)) continue;
        }
        list.push_back(&g);
    }

    if (sort_mode == "pop") {
        std::ranges::stable_sort(list, [](const LobbyDrillGroup* a, const LobbyDrillGroup* b) {
            return a->totalPlays > b->totalPlays;
        });
    } else if (sort_mode == "az") {
        std::ranges::stable_sort(list, [](const LobbyDrillGroup* a, const LobbyDrillGroup* b) {
            return lower_ascii(a->name) < lower_ascii(b->name);
        });
    } else {
        std::ranges::stable_sort(list, [](const LobbyDrillGroup* a, const LobbyDrillGroup* b) {
            if (a->lastRunId != b->lastRunId) return a->lastRunId > b->lastRunId;
            return a->order < b->order;
        });
    }
    return list;
}

std::vector<LobbyMapItem> build_lobby_map_picker(
    const std::vector<LobbyDrillGroup>& groups,
    const std::map<std::string, LobbyDrillEntry>& by_code,
    bool playlists_available,
    int playlists_count)
{
    std::map<std::string, int> counts;
    std::map<std::string, std::string> ids;
    for (const auto& g : groups) {
        const auto it = by_code.find(g.code);
        if (it == by_code.end()) continue;
        ++counts[it->second.mapLabel];
        if (!ids.contains(it->second.mapLabel)) {
            ids[it->second.mapLabel] = it->second.mapKey;
        }
    }

    std::vector<LobbyMapItem> rows;
    rows.push_back({"all", "All maps", static_cast<int>(groups.size()), false, false});
    std::vector<LobbyMapItem> mapRows;
    for (const auto& [label, count] : counts) {
        mapRows.push_back({ids[label], label, count, false, false});
    }
    const auto order_index = [](std::string_view id) -> std::size_t {
        const auto it = std::ranges::find(map_picker_order, id);
        return it == map_picker_order.end() ? 999 : static_cast<std::size_t>(it - map_picker_order.begin());
    };
    std::ranges::sort(mapRows, [&](const LobbyMapItem& a, const LobbyMapItem& b) {
        const auto ia = order_index(a.id);
        const auto ib = order_index(b.id);
        return ia != ib ? ia < ib : a.label < b.label;
    });
    rows.insert(rows.end(), mapRows.begin(), mapRows.end());
    if (playlists_available) {
        rows.push_back({"playlists", "Playlists", playlists_count, true, false});
    }
    rows.push_back({"create", "Create", 0, false, true});
    return rows;
}

bool lobby_launch_picker(bool first_load, std::string_view capture_view)
{
    return first_load && capture_view.empty();
}

LobbyPicks load_lobby_picks(const fs::path& file)
{
    LobbyPicks picks;
    const auto doc = read_json_or_null(file);
    if (!doc.is_object()) return picks;
    picks.sel = doc.value("sel", std::string());
    picks.map = doc.value("map", std::string());
    picks.type = doc.value("type", std::string());
    picks.sort = doc.value("sort", std::string("rec"));
    if (picks.sort != "rec" && picks.sort != "pop" && picks.sort != "az") picks.sort = "rec";
    picks.only = doc.value("only", std::string());
    if (picks.only != "fav" && picks.only != "new") picks.only.clear();
    if (doc.contains("ver") && doc["ver"].is_object()) {
        for (const auto& [k, v] : doc["ver"].items()) {
            if (v.is_string()) picks.ver[k] = v.get<std::string>();
        }
    }
    if (doc.contains("at") && doc["at"].is_object()) {
        for (const auto& [k, v] : doc["at"].items()) {
            if (v.is_string()) picks.at[k] = v.get<std::string>();
        }
    }
    return picks;
}

void save_lobby_picks(const fs::path& file, const LobbyPicks& picks)
{
    json ver = json::object();
    for (const auto& [k, v] : picks.ver) ver[k] = v;
    json at = json::object();
    for (const auto& [k, v] : picks.at) at[k] = v;
    write_json_atomic(file, json{
        {"sel", picks.sel},
        {"map", picks.map},
        {"type", picks.type},
        {"sort", picks.sort},
        {"only", picks.only},
        {"ver", std::move(ver)},
        {"at", std::move(at)},
    });
}

DrillPlan build_drill_plan(const SceneDoc& doc)
{
    DrillPlan plan;
    std::unordered_map<std::string, std::vector<std::array<double, 2>>> places;
    auto put = [&](const std::string& id, const ScenePoint& p) {
        if (id.empty() || !std::isfinite(p.x) || !std::isfinite(p.z)) return;
        places[id].push_back({round2(p.x), round2(p.z)});
    };
    for (const auto& sp : doc.spawners) {
        put(sp.actorTemplateId, sp.position);
    }
    if (const auto dispIt = doc.extras.find("dispatchers");
        dispIt != doc.extras.end() && dispIt->is_array()) {
        for (const auto& q : *dispIt) {
            if (!q.contains("routes") || !q["routes"].is_array()) continue;
            for (const auto& r : q["routes"]) {
                if (r.contains("at") && r["at"].is_object()) {
                    put(r.value("templateId", std::string()),
                        ScenePoint{r["at"].value("x", 0.0), r["at"].value("y", 0.0),
                                   r["at"].value("z", 0.0)});
                }
            }
        }
    }

    for (const auto& actor : doc.actors) {
        if (actor.body.shape == BodyShape::humanoid) {
            plan.people = true;
        }
        std::vector<std::array<double, 2>> way;
        for (const auto& b : actor.behaviors) {
            if (const auto* rep = b.as<ReplayBehavior>(); rep && rep->frames.size() >= 6) {
                std::vector<std::array<double, 2>> pts;
                for (std::size_t i = 0; i + 5 < rep->frames.size(); i += 6) {
                    if (std::isfinite(rep->frames[i]) && std::isfinite(rep->frames[i + 2])) {
                        pts.push_back({round2(rep->frames[i]), round2(rep->frames[i + 2])});
                    }
                }
                if (!pts.empty()) {
                    way = simplify_points(pts, 0.9);
                    break;
                }
            } else if (const auto* cross = b.as<CrossBehavior>(); cross && !cross->waypoints.empty()) {
                std::vector<std::array<double, 2>> pts;
                for (const auto& w : cross->waypoints) {
                    pts.push_back({round2(w.x), round2(w.z)});
                }
                if (!pts.empty()) {
                    way = way_out(pts);
                    break;
                }
            } else if (const auto* path = b.as<PathBehavior>(); path && !path->waypoints.empty()) {
                std::vector<std::array<double, 2>> pts;
                for (const auto& w : path->waypoints) {
                    pts.push_back({round2(w.x), round2(w.z)});
                }
                if (!pts.empty()) {
                    way = way_out(pts);
                    break;
                }
            }
        }
        if (way.size() > 1) {
            if (way.size() > 200) way.resize(200);
            plan.bots.push_back(std::move(way));
        } else if (const auto it = places.find(actor.id); it != places.end()) {
            for (const auto& p : it->second) {
                plan.bots.push_back({p});
            }
        } else if (!way.empty()) {
            plan.bots.push_back(std::move(way));
        }
    }

    int fixed = 0;
    std::unordered_set<std::string> pool;
    if (doc.rules.spawnerPick) {
        pool.insert(doc.rules.spawnerPick->pool.begin(), doc.rules.spawnerPick->pool.end());
    }
    for (const auto& sp : doc.spawners) {
        if (!pool.contains(sp.id)) {
            fixed += std::max(1, static_cast<int>(sp.maxAlive));
        }
    }
    int sent = 0;
    if (const auto dispIt = doc.extras.find("dispatchers");
        dispIt != doc.extras.end() && dispIt->is_array()) {
        for (const auto& q : *dispIt) {
            sent += std::max(1, q.value("maxAlive", 1));
        }
    }
    const int pickCount = doc.rules.spawnerPick && doc.rules.spawnerPick->count > 0
        ? std::min(static_cast<int>(doc.rules.spawnerPick->count),
                   pool.empty() ? static_cast<int>(doc.rules.spawnerPick->count) : static_cast<int>(pool.size()))
        : 0;
    const int atOnce = fixed + pickCount + sent;

    std::unordered_set<std::string> seenStarts;
    auto push_start = [&](const PlayerSpawn& s) {
        if (!std::isfinite(s.position.x) || !std::isfinite(s.position.z)) return;
        const auto key = std::to_string(std::llround(s.position.x)) + "," +
                         std::to_string(std::llround(s.position.z));
        if (seenStarts.insert(key).second) {
            plan.starts.push_back({round2(s.position.x), round2(s.position.z), round2(s.yaw)});
        }
    };
    push_start(doc.playerSpawn);
    for (const auto& s : doc.playerSpawns) {
        push_start(s);
    }

    const ArenaSolidsDef* arena = doc.environment.map ? find_arena_solids(*doc.environment.map) : nullptr;
    if (arena) {
        for (const auto& s : arena->solids) {
            plan.boxes.push_back({round2(s[0]), round2(s[1]), round2(s[2] * 2.0), round2(s[3] * 2.0),
                                  round2(-std::atan2(s[5], s[4]))});
        }
        const auto& b = arena->bounds;
        plan.floor = {{b[0], b[2]}, {b[1], b[2]}, {b[1], b[3]}, {b[0], b[3]}};
        plan.holes = arena->holes;
    } else if (!doc.environment.map) {
        for (const auto& b : doc.blocks) {
            if (plan.boxes.size() >= 400) break;
            if (!std::isfinite(b.size.x) || !std::isfinite(b.size.z)) continue;
            if (b.position.y + b.size.y * 0.5 > 0.6 && b.position.y - b.size.y * 0.5 < 1.9 &&
                !(b.size.x > 30.0 && b.size.z > 30.0)) {
                plan.boxes.push_back({round2(b.position.x), round2(b.position.z),
                                      round2(b.size.x), round2(b.size.z), round2(b.rotationY)});
            }
        }
        std::vector<std::array<double, 2>> people;
        for (const auto& path : plan.bots) {
            people.insert(people.end(), path.begin(), path.end());
        }
        for (const auto& st : plan.starts) {
            people.push_back({st.x, st.z});
        }
        plan.floor = floor_of_boxes(plan.boxes, people);
    } else {
        plan.map = doc.environment.map;
    }

    plan.spots = static_cast<int>(plan.bots.size());
    plan.count = std::min(atOnce > 0 ? atOnce : plan.spots, std::max(plan.spots, 1));
    plan.moving = std::ranges::any_of(plan.bots, [](const auto& b) { return b.size() > 1; });
    if (doc.rules.duration > 0.0) {
        plan.seconds = doc.rules.duration;
    }
    plan.weapon = doc.rules.weapon;
    plan.buy = doc.rules.extras.value("buyMenu", true) && doc.rules.weapon != "melee";
    return plan;
}

} // namespace av::sim
