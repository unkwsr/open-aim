#pragma once

#include "av/sim/scene_doc.hpp"
#include "av/sim/studio.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <string>
#include <string_view>

// Shared helpers for the Creator (Studio) model and compiler. The layout and the
// rounding follow app/studio/drill.js and app/studio/arena.js @f74986c, where
// every written number goes through r2 (3 decimals) or round2 (2 decimals).
namespace av::sim::studio_detail {

using json = nlohmann::json;

inline double js_round(double value)
{
    return std::floor(value + 0.5);
}

inline double r2(double value)
{
    return js_round(value * 1000.0) / 1000.0;
}

inline double round2(double value)
{
    return js_round(value * 100.0) / 100.0;
}

inline double rad(double degrees)
{
    return degrees * 3.14159265358979323846 / 180.0;
}

inline double deg(double radians)
{
    return radians * 180.0 / 3.14159265358979323846;
}

inline double clamp(double value, double low, double high)
{
    return std::max(low, std::min(high, value));
}

inline double number(const json& object, std::string_view key, double fallback)
{
    const auto it = object.find(std::string(key));
    return it != object.end() && it->is_number() ? it->get<double>() : fallback;
}

inline double number_in(const json& object, std::string_view key, double fallback)
{
    const auto it = object.find(std::string(key));
    return it != object.end() && it->is_number() && std::isfinite(it->get<double>())
        ? it->get<double>()
        : fallback;
}

inline bool flag(const json& object, std::string_view key, bool fallback)
{
    const auto it = object.find(std::string(key));
    return it != object.end() && it->is_boolean() ? it->get<bool>() : fallback;
}

inline bool has(const json& object, std::string_view key)
{
    return object.find(std::string(key)) != object.end();
}

inline std::string text(const json& object, std::string_view key, std::string fallback = {})
{
    const auto it = object.find(std::string(key));
    return it != object.end() && it->is_string() ? it->get<std::string>() : std::move(fallback);
}

inline json point_json(double x, double y, double z)
{
    return json{{"x", r2(x)}, {"y", r2(y)}, {"z", r2(z)}};
}

inline json point2_json(double x, double z)
{
    return json{{"x", r2(x)}, {"z", r2(z)}};
}

// Uniform draws on [0, 1) from a seeded stream. Upstream uses Math.random;
// AimVal uses this stream so a Creator drill compiles to the same doc twice.
class Stream {
public:
    explicit Stream(std::uint64_t seed) : engine_(seed) {}

    double next()
    {
        return static_cast<double>(engine_() >> 11) * (1.0 / 9007199254740992.0);
    }

private:
    std::mt19937_64 engine_;
};

struct Vec2 {
    double x = 0.0;
    double z = 0.0;
};

inline Vec2 across_from(const Vec2& point, const Vec2& start)
{
    const double dx = start.x - point.x;
    const double dz = start.z - point.z;
    const double length = std::hypot(dx, dz) > 0.0 ? std::hypot(dx, dz) : 1.0;
    return {-dz / length, dx / length};
}

inline std::string to_lower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(),
        [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return value;
}

// Raw scene doc JSON of one compile, before the typed parse. Kept separate so the
// export path can bump rules and dispatchers without re-parsing. `floor_at` is
// upstream's optional map floor lookup; empty means the stored heights are used.
[[nodiscard]] json compile_doc_json(const StudioDrill& drill, std::uint64_t seed,
                                    std::string& type, const StudioFloor& floor_at = {},
                                    const StudioLevels* levels = nullptr);

// Upstream's ground(x, z, y): the map floor when there is a lookup, else y.
inline double ground_at(const StudioFloor& floor_at, double x, double z, double y)
{
    if (!floor_at) {
        return y;
    }
    return floor_at(x, z, y).value_or(y);
}

// tools/export-studio-drills.mjs @f74986c, and its file naming.
[[nodiscard]] json export_scenario_impl(const StudioDrill& drill, std::uint64_t seed,
                                        const StudioFloor& floor_at = {},
                                        const StudioLevels* levels = nullptr);
[[nodiscard]] std::string export_file_name_impl(const StudioDrill& drill);

// Item constructors used while importing a shipped drill.
[[nodiscard]] StudioDrill import_drill_impl(const DrillFile& drill);

} // namespace av::sim::studio_detail
